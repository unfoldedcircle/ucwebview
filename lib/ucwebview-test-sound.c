/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Unfolded Circle ApS
 *
 * --sound-test of ucwebview-test (library 0.12.0), see ucwebview-test-sound.h. The page reports itself in its title
 * whenever its report changes (an interval of 500 ms compares, once a second while the page is hidden):
 * "snd:<document>:<n>:<video> <audio> hidden:<0|1> fs:<0|1> |<events>", each element as "<paused|playing>/<still|
 * moving>" (its paused property, and whether its currentTime moved since the last look), the events as
 * "<element><name>" in order: 0 is the video, 1 the audio; pause, play, playing, ended, error of the elements, "ok" and
 * "rejected:<error name>" for the promise of a play() the tool asked for, "fs" and "fsrejected" for
 * requestFullscreen(). The tool starts playback and fullscreen with uc_webview_run_javascript(), which counts as a
 * user gesture: WebKit starts neither without one.
 */
#include "ucwebview-test-sound.h"

#include "uc_webview.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---- options ----------------------------------------------------------------------------------------------- */

static gboolean opt_sound_test;
static gboolean opt_no_fullscreen;
static double opt_volume = -1.0;
static int opt_background_playback = -1;

const GOptionEntry sound_test_entries[] = {
    { "sound-test", 0, 0, G_OPTION_ARG_NONE, &opt_sound_test,
      "Check the sound of hidden pages (library 0.12.0): audio and video with sound pause while the view is unmapped "
      "and go on when it is mapped, also a video in fullscreen; play() of a hidden page is rejected; "
      "uc_webview_global_set_background_playback() for pages loaded after it (a page of the tool's own that plays "
      "silence, no network)", NULL },
    { "sound-no-fullscreen", 0, 0, G_OPTION_ARG_NONE, &opt_no_fullscreen,
      "--sound-test without the fullscreen steps (a host that cannot show a page in fullscreen)", NULL },
    { "volume", 0, 0, G_OPTION_ARG_DOUBLE, &opt_volume,
      "Call uc_webview_global_set_volume(F) before the library starts and print what it returned (0..1; the system "
      "must provide the page volume, see the README)", "F" },
    { "background-playback", 0, 0, G_OPTION_ARG_INT, &opt_background_playback,
      "Call uc_webview_global_set_background_playback(N) before the library starts (0: pause the sound of hidden "
      "pages, the default; 1: let it play)", "N" },
    { NULL }
};

gboolean
sound_test_mode (void)
{
    return opt_sound_test;
}

int
sound_test_default_timeout (void)
{
    /* three loads and about 3 s per step; the remote at its low power clock is slow */
    return 120;
}

gboolean
sound_check_options (void)
{
    if (opt_volume != -1.0 && !(opt_volume >= 0.0 && opt_volume <= 1.0)) {
        g_printerr ("ucwebview-test: bad --volume, expected 0..1\n");
        return FALSE;
    }
    if (opt_background_playback != -1 && opt_background_playback != 0 && opt_background_playback != 1) {
        g_printerr ("ucwebview-test: bad --background-playback, expected 0 or 1\n");
        return FALSE;
    }
    if (opt_sound_test && opt_background_playback != -1) {
        g_printerr ("ucwebview-test: --sound-test sets the background playback itself\n");
        return FALSE;
    }
    return TRUE;
}

void
sound_apply_options (void)
{
    if (opt_volume != -1.0)
        g_print ("page volume %.2f: uc_webview_global_set_volume() returned %d\n", opt_volume,
                 uc_webview_global_set_volume (opt_volume));
    if (opt_background_playback != -1)
        g_print ("background playback %d: uc_webview_global_set_background_playback() returned %d\n",
                 opt_background_playback, uc_webview_global_set_background_playback (opt_background_playback));
}

/* ---- the page ----------------------------------------------------------------------------------------------- */

#define BASE_URI "http://sound-test.invalid/"

/* The sound: a file the page builds itself, two minutes of uncompressed 8 bit samples at 8 kHz, every sample 128,
 * which is silence. */
static const char page_html[] =
    "<!doctype html><html><head><meta name=viewport content='width=device-width'><title>sound-test</title>"
    "</head><body style='background:#fff'><p>sound-test</p><script>"
    "var log = [], els = [], prev = [], moving = [], seq = 0, last = '', doc = Math.random().toString(36).slice(2, 10);"
    "function sound () {"
    " var n = 8000 * 120, b = new Uint8Array(44 + n).fill(128), v = new DataView(b.buffer);"
    " function tag (at, s) { for (var i = 0; i < 4; i++) b[at + i] = s.charCodeAt(i); }"
    " tag(0, 'RIFF'); v.setUint32(4, 36 + n, true); tag(8, 'WAVE'); tag(12, 'fmt '); v.setUint32(16, 16, true);"
    " v.setUint16(20, 1, true); v.setUint16(22, 1, true); v.setUint32(24, 8000, true); v.setUint32(28, 8000, true);"
    " v.setUint16(32, 1, true); v.setUint16(34, 8, true); tag(36, 'data'); v.setUint32(40, n, true);"
    " return URL.createObjectURL(new Blob([b], { type: 'audio/wav' }));"
    "}"
    "var url = sound();"
    "['video', 'audio'].forEach(function (name, i) {"
    " var e = document.createElement(name);"
    " ['pause', 'play', 'playing', 'ended', 'error'].forEach(function (t) {"
    "  e.addEventListener(t, function () { log.push(i + t); report(); });"
    " });"
    " e.preload = 'auto'; e.src = url; document.body.appendChild(e); els.push(e);"
    "});"
    "function start (i) {"
    " els[i].play().then(function () { log.push(i + 'ok'); report(); },"
    "                    function (x) { log.push(i + 'rejected:' + x.name); report(); });"
    "}"
    "function full (i) {"
    " var e = els[i], r = e.requestFullscreen ? e.requestFullscreen() : e.webkitRequestFullscreen();"
    " if (r && r.then) r.then(function () { log.push(i + 'fs'); report(); },"
    "                         function () { log.push(i + 'fsrejected'); report(); });"
    "}"
    "function report () {"
    " var fs = document.fullscreenElement || document.webkitFullscreenElement;"
    " var s = els.map(function (e, i) {"
    "  return (e.paused ? 'paused' : 'playing') + '/' + (moving[i] ? 'moving' : 'still');"
    " }).join(' ') + ' hidden:' + (document.hidden ? 1 : 0) + ' fs:' + (fs ? 1 : 0) + ' |' + log.join(',');"
    " if (s !== last) { last = s; document.title = 'snd:' + doc + ':' + (++seq) + ':' + s; }"
    "}"
    "setInterval(function () {"
    " els.forEach(function (e, i) {"
    "  moving[i] = e.currentTime > (prev[i] || 0) + 0.05 ? 1 : 0; prev[i] = e.currentTime;"
    " });"
    " report();"
    "}, 500);"
    "document.addEventListener('visibilitychange', report);"
    "report();"
    "</script></body></html>";

/* ---- steps -------------------------------------------------------------------------------------------------- */

#define PAUSED  "paused/still paused/still"
#define PLAYING "playing/moving playing/moving"

typedef struct {
    const char *name;
    const char *what;
    void (*act) (void);
    gboolean load;          /* act starts a new document: only its reports count */
    gboolean fullscreen;    /* left out with --sound-no-fullscreen */
    const char *expect;     /* the report up to " |" */
    const char *need;       /* events of this step, each must be there (separated by spaces); NULL: none */
    const char *forbid;     /* an event of this step that must not be there; NULL: none */
} Step;

/* a step is judged from this long after its act on: a hidden page reports once a second and a pause can follow late */
#define OBSERVE_MS 2800
#define STEP_MS 12000

static struct {
    GMainLoop *loop;
    uc_webview *wv;
    void *held;
    guint step;
    char *doc;              /* the reporting document */
    char *step_doc;         /* the reporting document when the step started */
    char *state;            /* its latest report up to " |" */
    char **events;          /* and its events */
    guint events_at_start;  /* how many of them the step found */
    gint64 step_start;
    guint source, observe_source;
    int pass, fail, skipped;
    gboolean finished;
    int exit_code;
    GString *calls;         /* return values that were not the expected ones */
} st;

static void
call_rc (const char *what, int rc, int expected)
{
    if (rc != expected)
        g_string_append_printf (st.calls, "%s%s returned %d, expected %d", st.calls->len > 0 ? "; " : "", what, rc,
                                expected);
}

static void act_load (void)       { uc_webview_load_html (st.wv, page_html, BASE_URI); }
static void act_play (void)       { uc_webview_run_javascript (st.wv, "start(0); start(1);"); }
static void act_play_audio (void) { uc_webview_run_javascript (st.wv, "start(1);"); }
static void act_hide (void)       { uc_webview_set_mapped (st.wv, 0); }
static void act_show (void)       { uc_webview_set_mapped (st.wv, 1); }
static void act_fullscreen (void) { uc_webview_run_javascript (st.wv, "full(0);"); }

static void
act_first_load (void)
{
    /* the default, said aloud: a host may have allowed it before */
    call_rc ("set_background_playback(0)", uc_webview_global_set_background_playback (0), 0);
    act_load ();
}

static void
act_allow_and_hide (void)
{
    call_rc ("set_background_playback(1)", uc_webview_global_set_background_playback (1), 0);
    act_hide ();
}

static void
act_refuse_and_load (void)
{
    call_rc ("set_background_playback(0)", uc_webview_global_set_background_playback (0), 0);
    act_load ();
}

static const Step steps[] = {
    { "load", "a page with a video and an audio element, sound of hidden pages paused (the default)", act_first_load,
      TRUE, FALSE, PAUSED " hidden:0 fs:0", NULL, NULL },
    { "play", "both play", act_play, FALSE, FALSE, PLAYING " hidden:0 fs:0", "0ok 1ok 0playing 1playing", NULL },
    { "hide", "the view is unmapped: both pause", act_hide, FALSE, FALSE, PAUSED " hidden:1 fs:0", "0pause 1pause",
      NULL },
    { "play-hidden", "play() of the hidden page is rejected", act_play_audio, FALSE, FALSE, PAUSED " hidden:1 fs:0",
      "1rejected:NotAllowedError", "1playing" },
    { "show", "the view is mapped: both go on by themselves", act_show, FALSE, FALSE, PLAYING " hidden:0 fs:0",
      "0playing 1playing", NULL },
    { "fullscreen", "the video in the page's fullscreen mode", act_fullscreen, FALSE, TRUE, PLAYING " hidden:0 fs:1",
      "0fs", "0pause" },
    { "hide-fullscreen", "unmapped in fullscreen: the fullscreen mode ends and the video pauses too", act_hide, FALSE,
      TRUE, PAUSED " hidden:1 fs:0", "0pause 1pause", NULL },
    { "show-again", "mapped: both go on, the video back in the page", act_show, FALSE, TRUE, PLAYING " hidden:0 fs:0",
      "0playing 1playing", NULL },
    { "allow-open-page", "background playback allowed, view unmapped: the elements of the open page keep their rule",
      act_allow_and_hide, FALSE, FALSE, PAUSED " hidden:1 fs:0", "0pause 1pause", NULL },
    { "show-open-page", "mapped: both go on", act_show, FALSE, FALSE, PLAYING " hidden:0 fs:0", "0playing 1playing",
      NULL },
    { "load-allowed", "a page loaded after the change", act_load, TRUE, FALSE, PAUSED " hidden:0 fs:0", NULL, NULL },
    { "play-allowed", "both play", act_play, FALSE, FALSE, PLAYING " hidden:0 fs:0", "0ok 1ok", NULL },
    { "hide-allowed", "unmapped: both keep playing", act_hide, FALSE, FALSE, PLAYING " hidden:1 fs:0", NULL, "pause" },
    { "show-allowed", "mapped: still playing", act_show, FALSE, FALSE, PLAYING " hidden:0 fs:0", NULL, "pause" },
    { "load-refused", "background playback switched off again, a page loaded after it", act_refuse_and_load, TRUE,
      FALSE, PAUSED " hidden:0 fs:0", NULL, NULL },
    { "play-refused", "both play", act_play, FALSE, FALSE, PLAYING " hidden:0 fs:0", "0ok 1ok", NULL },
    { "hide-refused", "unmapped: both pause", act_hide, FALSE, FALSE, PAUSED " hidden:1 fs:0", "0pause 1pause", NULL },
    { "show-refused", "mapped: both go on", act_show, FALSE, FALSE, PLAYING " hidden:0 fs:0", "0playing 1playing",
      NULL },
};

static void start_step (void);

static void
finish (int code)
{
    st.finished = TRUE;
    st.exit_code = code;
    g_main_loop_quit (st.loop);
}

/* the events since the step began, for the result line */
static char *
step_events (void)
{
    guint n = st.events != NULL ? g_strv_length (st.events) : 0;

    if (n <= st.events_at_start)
        return g_strdup ("");
    return g_strjoinv (",", st.events + st.events_at_start);
}

static gboolean
has_event (const char *name, gboolean any_element)
{
    for (guint i = st.events_at_start; st.events != NULL && st.events[i] != NULL; i++) {
        if (strcmp (st.events[i], name) == 0 || (any_element && strcmp (st.events[i] + 1, name) == 0))
            return TRUE;
    }
    return FALSE;
}

/* 1 the step's expectation holds, 0 not (yet), -1 it cannot hold any more */
static int
step_holds (void)
{
    const Step *step = &steps[st.step];
    gboolean current = !step->load || g_strcmp0 (st.doc, st.step_doc) != 0;
    char **needs;
    int result = 1;

    if (st.calls->len > 0)
        return -1;
    if (!current || st.state == NULL)
        return 0;
    if (step->forbid != NULL && has_event (step->forbid, strlen (step->forbid) > 1 && !g_ascii_isdigit (*step->forbid)))
        return -1;
    if (strcmp (st.state, step->expect) != 0)
        return 0;
    needs = g_strsplit (step->need != NULL ? step->need : "", " ", -1);
    for (guint i = 0; needs[i] != NULL; i++) {
        if (*needs[i] != '\0' && !has_event (needs[i], FALSE))
            result = 0;
    }
    g_strfreev (needs);
    return result;
}

static void
end_step (gboolean pass)
{
    const Step *step = &steps[st.step];
    char *events = step_events ();

    if (st.source != 0)
        g_source_remove (st.source);
    if (st.observe_source != 0)
        g_source_remove (st.observe_source);
    st.source = st.observe_source = 0;
    g_print ("sound-test: %s %s (%" G_GINT64_FORMAT " ms): %s, events: %s%s%s\n", pass ? "PASS" : "FAIL", step->name,
             (g_get_monotonic_time () - st.step_start) / 1000, st.state != NULL ? st.state : "no report",
             *events != '\0' ? events : "none", st.calls->len > 0 ? "; " : "", st.calls->str);
    if (!pass)
        g_print ("sound-test:   expected: %s%s%s%s%s\n", step->expect, step->need != NULL ? ", events " : "",
                 step->need != NULL ? step->need : "", step->forbid != NULL ? ", without " : "",
                 step->forbid != NULL ? step->forbid : "");
    g_free (events);
    if (pass)
        st.pass++;
    else
        st.fail++;
    st.step++;
    start_step ();
}

static void
check (void)
{
    int holds;

    if (st.finished || st.observe_source != 0 || st.step >= G_N_ELEMENTS (steps))
        return;
    holds = step_holds ();
    if (holds != 0)
        end_step (holds > 0);
}

static gboolean
observed (gpointer user_data)
{
    (void) user_data;
    st.observe_source = 0;
    check ();
    return G_SOURCE_REMOVE;
}

static gboolean
step_timeout (gpointer user_data)
{
    (void) user_data;
    st.source = 0;
    end_step (FALSE);
    return G_SOURCE_REMOVE;
}

static void
start_step (void)
{
    const Step *step;

    if (st.finished)
        return;
    while (st.step < G_N_ELEMENTS (steps) && steps[st.step].fullscreen && opt_no_fullscreen) {
        g_print ("sound-test: step %s left out (--sound-no-fullscreen)\n", steps[st.step].name);
        st.skipped++;
        st.step++;
    }
    if (st.step >= G_N_ELEMENTS (steps)) {
        g_print ("sound-test: %d passed, %d failed, %d left out: %s\n", st.pass, st.fail, st.skipped,
                 st.fail == 0 ? "ok" : "FAILED");
        finish (st.fail == 0 ? 0 : 1);
        return;
    }
    step = &steps[st.step];
    g_print ("sound-test: step %s: %s\n", step->name, step->what);
    g_string_truncate (st.calls, 0);
    g_free (st.step_doc);
    st.step_doc = g_strdup (st.doc);
    st.events_at_start = step->load || st.events == NULL ? 0 : g_strv_length (st.events);
    st.step_start = g_get_monotonic_time ();
    step->act ();
    st.observe_source = g_timeout_add (step->load ? 1 : OBSERVE_MS, observed, NULL);
    st.source = g_timeout_add (STEP_MS, step_timeout, NULL);
}

/* "snd:<document>:<n>:<state> |<events>" */
static void
on_title (uc_webview *wv, const char *title, void *user)
{
    char **parts;
    const char *bar;

    (void) wv; (void) user;
    if (st.finished || title == NULL || !g_str_has_prefix (title, "snd:"))
        return;
    parts = g_strsplit (title + strlen ("snd:"), ":", 3);
    if (g_strv_length (parts) == 3 && (bar = strstr (parts[2], " |")) != NULL) {
        if (g_strcmp0 (st.doc, parts[0]) != 0 && st.step < G_N_ELEMENTS (steps) && steps[st.step].load)
            st.events_at_start = 0;
        g_free (st.doc);
        st.doc = g_strdup (parts[0]);
        g_free (st.state);
        st.state = g_strndup (parts[2], (gsize) (bar - parts[2]));
        g_strfreev (st.events);
        st.events = g_strsplit (bar + 2, ",", -1);
        if (st.events[0] != NULL && *st.events[0] == '\0') {
            g_strfreev (st.events);
            st.events = g_new0 (char *, 1);
        }
    }
    g_strfreev (parts);
    check ();
}

static void
on_load (uc_webview *wv, int event, const char *uri, void *user)
{
    (void) wv; (void) uri; (void) user;
    if (!st.finished && event == UC_WEBVIEW_LOAD_FAILED) {
        g_printerr ("sound-test: load failed\n");
        st.fail++;
        finish (1);
    }
}

static void
on_frame (uc_webview *wv, const uc_webview_frame *frame, void *user)
{
    (void) user;
    uc_webview_frame_rendered (wv, frame->handle);
    if (st.held != NULL)
        uc_webview_frame_release (wv, st.held);
    st.held = frame->handle;
}

static void
on_terminated (uc_webview *wv, int reason, void *user)
{
    (void) wv; (void) user;
    g_printerr ("sound-test: web process terminated (reason %d)\n", reason);
    st.fail++;
    finish (1);
}

static guint run_timeout_source;

static gboolean
run_timeout (gpointer user_data)
{
    int timeout_s = GPOINTER_TO_INT (user_data);

    run_timeout_source = 0;
    g_printerr ("sound-test: timeout after %d s in step %s (%d passed, %d failed so far)\n", timeout_s,
                st.step < G_N_ELEMENTS (steps) ? steps[st.step].name : "-", st.pass, st.fail);
    finish (2);
    return G_SOURCE_REMOVE;
}

static gboolean
first_step (gpointer user_data)
{
    (void) user_data;
    st.source = 0;
    start_step ();
    return G_SOURCE_REMOVE;
}

int
sound_test_run (int width, int height, double scale, int timeout_s)
{
    uc_webview_callbacks cb;

    st.loop = g_main_loop_new (NULL, FALSE);
    st.calls = g_string_new (NULL);

    memset (&cb, 0, sizeof cb);
    cb.frame_ready = on_frame;
    cb.load_changed = on_load;
    cb.title_changed = on_title;
    cb.web_process_terminated = on_terminated;
    st.wv = uc_webview_new_sized (width, height, &cb, sizeof cb, NULL);
    if (st.wv == NULL) {
        g_printerr ("sound-test: uc_webview_new_sized failed\n");
        g_string_free (st.calls, TRUE);
        g_main_loop_unref (st.loop);
        return 2;
    }
    uc_webview_set_scale (st.wv, scale);
    uc_webview_set_mapped (st.wv, 1);
    uc_webview_set_focused (st.wv, 1);

    g_print ("sound-test: %u steps, pages from load_html() with base " BASE_URI ", the sound is silence\n",
             (unsigned) G_N_ELEMENTS (steps));
    run_timeout_source = g_timeout_add_seconds ((guint) timeout_s, run_timeout, GINT_TO_POINTER (timeout_s));
    st.source = g_idle_add (first_step, NULL);
    g_main_loop_run (st.loop);

    if (run_timeout_source != 0)
        g_source_remove (run_timeout_source);
    run_timeout_source = 0;
    if (st.source != 0)
        g_source_remove (st.source);
    if (st.observe_source != 0)
        g_source_remove (st.observe_source);
    st.source = st.observe_source = 0;
    if (st.held != NULL)
        uc_webview_frame_release (st.wv, st.held);
    st.held = NULL;
    uc_webview_free (st.wv);
    st.wv = NULL;
    /* the library's default again, for whatever the process does next */
    uc_webview_global_set_background_playback (0);
    g_clear_pointer (&st.doc, g_free);
    g_clear_pointer (&st.step_doc, g_free);
    g_clear_pointer (&st.state, g_free);
    g_clear_pointer (&st.events, g_strfreev);
    g_string_free (st.calls, TRUE);
    g_main_loop_unref (st.loop);
    return st.exit_code;
}
