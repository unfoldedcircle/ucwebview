/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Unfolded Circle ApS
 *
 * Host unit test for uc_sound.c (GLib only): run with `make check`. The ALSA side is a fake that records the calls.
 * With WebKitGTK on the host also the feature behind uc_webview_global_set_background_playback() in WebKit's own
 * feature list (GModule, no build dependency).
 */
#include "uc_sound.h"

#include <errno.h>
#include <gmodule.h>
#include <math.h>

/* the softvol plugin's default range: 256 steps from -51 dB to 0 dB */
static const UcSoundRange softvol = { 0, 255, TRUE, -5100, 0 };

static void
test_configured (void)
{
    g_assert_true (uc_sound_configured ("pages", "pages_control", "Page Playback Volume"));
    g_assert_cmpuint (uc_sound_configured_count ("pages", "pages_control", "Page Playback Volume"), ==, 3);
    g_assert_false (uc_sound_configured (NULL, NULL, NULL));
    g_assert_cmpuint (uc_sound_configured_count (NULL, NULL, NULL), ==, 0);
    g_assert_cmpuint (uc_sound_configured_count ("", "", ""), ==, 0);
    g_assert_false (uc_sound_configured ("pages", "pages_control", NULL));
    g_assert_false (uc_sound_configured ("pages", "", "Page Playback Volume"));
    g_assert_false (uc_sound_configured (NULL, "pages_control", "Page Playback Volume"));
    g_assert_cmpuint (uc_sound_configured_count ("pages", NULL, ""), ==, 1);
    g_assert_cmpuint (uc_sound_configured_count (NULL, "pages_control", "Page Playback Volume"), ==, 2);
    /* the web process gets the variable only for a complete configuration */
    g_assert_cmpstr (uc_sound_page_pcm ("pages", "pages_control", "Page Playback Volume"), ==, "pages");
    g_assert_null (uc_sound_page_pcm ("pages", NULL, "Page Playback Volume"));
    g_assert_null (uc_sound_page_pcm ("pages", "pages_control", ""));
    g_assert_null (uc_sound_page_pcm (NULL, "pages_control", "Page Playback Volume"));
    g_assert_null (uc_sound_page_pcm (NULL, NULL, NULL));
}

static void
test_value_softvol (void)
{
    g_assert_cmpfloat (UC_SOUND_DEFAULT_VOLUME, ==, 0.8);
    g_assert_cmpint (uc_sound_value (0.0, &softvol), ==, 0);
    g_assert_cmpint (uc_sound_value (1.0, &softvol), ==, 255);
    /* the default: -1.94 dB, 245 is -2.0 dB */
    g_assert_cmpint (uc_sound_value (0.8, &softvol), ==, 245);
    /* -6.02 dB, the plugin's step is 0.2 dB: 225 is -6.0 dB */
    g_assert_cmpint (uc_sound_value (0.5, &softvol), ==, 225);
    /* -40 dB */
    g_assert_cmpint (uc_sound_value (0.01, &softvol), ==, 55);
    /* -20 dB, -12.04 dB, -2.5 dB */
    g_assert_cmpint (uc_sound_value (0.1, &softvol), ==, 155);
    g_assert_cmpint (uc_sound_value (0.25, &softvol), ==, 195);
    g_assert_cmpint (uc_sound_value (0.75, &softvol), ==, 243);
    /* -0.09 dB is nearer to the 0 dB step than to -0.2 dB */
    g_assert_cmpint (uc_sound_value (0.99, &softvol), ==, 255);
    g_assert_cmpint (uc_sound_value (0.98, &softvol), ==, 254);
    /* below the range: the lowest step that still sounds, never silence */
    g_assert_cmpint (uc_sound_value (0.001, &softvol), ==, 1);
    g_assert_cmpint (uc_sound_value (1e-12, &softvol), ==, 1);
    g_assert_cmpint (uc_sound_value (0.0028, &softvol), ==, 1);
    g_assert_cmpint (uc_sound_value (0.003, &softvol), ==, 3);
}

static void
test_value_monotonic (void)
{
    long last = 0;

    for (int percent = 0; percent <= 100; percent++) {
        long value = uc_sound_value (percent / 100.0, &softvol);

        g_assert_cmpint (value, >=, last);
        g_assert_cmpint (value, <=, 255);
        if (percent > 0)
            g_assert_cmpint (value, >, 0);
        last = value;
    }
    g_assert_cmpint (last, ==, 255);
}

static void
test_value_out_of_range (void)
{
    g_assert_cmpint (uc_sound_value (-0.5, &softvol), ==, 0);
    g_assert_cmpint (uc_sound_value (-INFINITY, &softvol), ==, 0);
    g_assert_cmpint (uc_sound_value (NAN, &softvol), ==, 0);
    g_assert_cmpint (uc_sound_value (1.5, &softvol), ==, 255);
    g_assert_cmpint (uc_sound_value (INFINITY, &softvol), ==, 255);
}

static void
test_value_other_ranges (void)
{
    /* a range with gain: 1.0 is its 0 dB, not its highest value */
    const UcSoundRange gain = { 0, 100, TRUE, -8000, 2000 };
    /* a range that ends below 0 dB: 1.0 is the highest value */
    const UcSoundRange low = { 0, 255, TRUE, -8000, -95 };
    /* no dB information: the factor in the integer range */
    const UcSoundRange plain = { 10, 110, FALSE, 0, 0 };
    /* a switch */
    const UcSoundRange toggle = { 0, 1, FALSE, 0, 0 };
    /* nothing to set */
    const UcSoundRange fixed = { 7, 7, FALSE, 0, 0 };
    const UcSoundRange broken = { 0, 255, TRUE, 0, 0 };

    g_assert_cmpint (uc_sound_value (1.0, &gain), ==, 80);
    g_assert_cmpint (uc_sound_value (0.5, &gain), ==, 74);
    g_assert_cmpint (uc_sound_value (0.0, &gain), ==, 0);
    g_assert_cmpint (uc_sound_value (1.0, &low), ==, 255);
    g_assert_cmpint (uc_sound_value (0.0, &low), ==, 0);
    g_assert_cmpint (uc_sound_value (0.5, &plain), ==, 60);
    g_assert_cmpint (uc_sound_value (1.0, &plain), ==, 110);
    g_assert_cmpint (uc_sound_value (0.0, &plain), ==, 10);
    g_assert_cmpint (uc_sound_value (0.001, &plain), ==, 11);
    g_assert_cmpint (uc_sound_value (0.0, &toggle), ==, 0);
    g_assert_cmpint (uc_sound_value (0.01, &toggle), ==, 1);
    g_assert_cmpint (uc_sound_value (1.0, &toggle), ==, 1);
    g_assert_cmpint (uc_sound_value (0.5, &fixed), ==, 7);
    /* a dB range of no width counts as none */
    g_assert_cmpint (uc_sound_value (0.5, &broken), ==, 128);
}

/* ---- the controller against a fake of the ALSA side ------------------------------------------------------------ */

typedef struct {
    GString *log;
    gboolean exists;        /* the control */
    int create_error;       /* what create() returns instead of creating */
    int write_error;        /* what write() returns for a control that exists */
    double written;         /* the control's level */
} Fake;

static int
fake_create (const char *control_pcm, gpointer data)
{
    Fake *fake = data;

    g_string_append_printf (fake->log, "create %s;", control_pcm);
    if (fake->create_error != 0)
        return fake->create_error;
    if (!fake->exists) {
        fake->exists = TRUE;
        fake->written = 1.0;    /* a new control starts at 0 dB */
    }
    return 0;
}

static int
fake_write (const char *control, double volume, long *value, long *max, gpointer data)
{
    Fake *fake = data;

    g_string_append_printf (fake->log, "write %s %g;", control, volume);
    if (!fake->exists)
        return -ENOENT;
    if (fake->write_error != 0)
        return fake->write_error;
    fake->written = volume;
    *value = uc_sound_value (volume, &softvol);
    *max = softvol.max;
    return 0;
}

static const UcSoundBackend fake_backend = { fake_create, fake_write };

static UcSound *
fake_new (Fake *fake)
{
    *fake = (Fake) { .log = g_string_new (NULL), .written = -1.0 };
    return uc_sound_new ("pages", "pages_control", "Page Playback Volume", &fake_backend, fake);
}

static void
fake_expect (Fake *fake, const char *log)
{
    g_assert_cmpstr (fake->log->str, ==, log);
    g_string_truncate (fake->log, 0);
}

/* without the variables, or with a part of them, nothing is touched and the setter fails */
static void
test_not_configured (void)
{
    static const char *const sets[][3] = {
        { NULL, NULL, NULL }, { "", "", "" }, { "pages", NULL, NULL }, { "pages", "pages_control", NULL },
        { NULL, "pages_control", "Page Playback Volume" }, { "pages", "", "Page Playback Volume" },
    };

    for (gsize i = 0; i < G_N_ELEMENTS (sets); i++) {
        Fake fake = { .log = g_string_new (NULL) };
        UcSound *sound = uc_sound_new (sets[i][0], sets[i][1], sets[i][2], &fake_backend, &fake);
        gboolean from_host = TRUE;
        long value = -1, max = -1;

        g_assert_cmpint (uc_sound_set_volume (sound, 0.3), ==, -1);
        g_assert_cmpint (uc_sound_start (sound), ==, UC_SOUND_OFF);
        g_assert_cmpint (uc_sound_retry (sound), ==, UC_SOUND_OFF);
        g_assert_cmpint (uc_sound_set_volume (sound, 1.0), ==, -1);
        g_assert_cmpint (uc_sound_get_state (sound), ==, UC_SOUND_OFF);
        g_assert_cmpint (uc_sound_get_error (sound), ==, 0);
        uc_sound_get_written (sound, &value, &max);
        g_assert_cmpint (value, ==, 0);
        g_assert_cmpint (max, ==, 0);
        /* the value is kept all the same */
        g_assert_cmpfloat (uc_sound_get_volume (sound, &from_host), ==, 1.0);
        g_assert_true (from_host);
        fake_expect (&fake, "");
        uc_sound_free (sound);
        g_string_free (fake.log, TRUE);
    }
}

/* a build without ALSA has no page volume whatever the environment says */
static void
test_no_backend (void)
{
    UcSound *sound = uc_sound_new ("pages", "pages_control", "Page Playback Volume", NULL, NULL);

    g_assert_cmpint (uc_sound_set_volume (sound, 0.3), ==, -1);
    g_assert_cmpint (uc_sound_start (sound), ==, UC_SOUND_OFF);
    g_assert_cmpint (uc_sound_get_state (sound), ==, UC_SOUND_OFF);
    uc_sound_free (sound);
    uc_sound_free (NULL);
}

/* a host that never sets a level: the start creates the control and writes the default, never the plugin's 0 dB */
static void
test_start_default (void)
{
    Fake fake;
    UcSound *sound = fake_new (&fake);
    gboolean from_host = TRUE;
    long value, max;

    g_assert_cmpfloat (uc_sound_get_volume (sound, &from_host), ==, 0.8);
    g_assert_false (from_host);
    g_assert_cmpint (uc_sound_start (sound), ==, UC_SOUND_APPLIED);
    fake_expect (&fake, "create pages_control;write Page Playback Volume 0.8;");
    g_assert_cmpfloat (fake.written, ==, 0.8);
    uc_sound_get_written (sound, &value, &max);
    g_assert_cmpint (value, ==, 245);
    g_assert_cmpint (max, ==, 255);
    /* every start opens the control PCM and writes again: the control keeps the last value of any earlier host */
    fake.written = 1.0;
    g_assert_cmpint (uc_sound_start (sound), ==, UC_SOUND_APPLIED);
    fake_expect (&fake, "create pages_control;write Page Playback Volume 0.8;");
    g_assert_cmpfloat (fake.written, ==, 0.8);
    /* nothing to try again */
    g_assert_cmpint (uc_sound_retry (sound), ==, UC_SOUND_APPLIED);
    fake_expect (&fake, "");
    uc_sound_free (sound);
    g_string_free (fake.log, TRUE);
}

/* the host's level before the start: written at once (the control is created for it) and again by the start */
static void
test_set_before_start (void)
{
    Fake fake;
    UcSound *sound = fake_new (&fake);
    gboolean from_host = FALSE;

    g_assert_cmpint (uc_sound_set_volume (sound, 0.2), ==, 0);
    fake_expect (&fake, "write Page Playback Volume 0.2;create pages_control;write Page Playback Volume 0.2;");
    g_assert_cmpfloat (fake.written, ==, 0.2);
    g_assert_cmpfloat (uc_sound_get_volume (sound, &from_host), ==, 0.2);
    g_assert_true (from_host);
    g_assert_cmpint (uc_sound_start (sound), ==, UC_SOUND_APPLIED);
    fake_expect (&fake, "create pages_control;write Page Playback Volume 0.2;");
    g_assert_cmpfloat (fake.written, ==, 0.2);
    uc_sound_free (sound);
    g_string_free (fake.log, TRUE);
}

/* changes after the start are one write each; the level is clamped, NaN refused */
static void
test_set_after_start (void)
{
    Fake fake;
    UcSound *sound = fake_new (&fake);

    g_assert_cmpint (uc_sound_start (sound), ==, UC_SOUND_APPLIED);
    fake_expect (&fake, "create pages_control;write Page Playback Volume 0.8;");
    g_assert_cmpint (uc_sound_set_volume (sound, 0.5), ==, 0);
    fake_expect (&fake, "write Page Playback Volume 0.5;");
    g_assert_cmpint (uc_sound_set_volume (sound, 0.0), ==, 0);
    fake_expect (&fake, "write Page Playback Volume 0;");
    g_assert_cmpfloat (fake.written, ==, 0.0);
    g_assert_cmpint (uc_sound_set_volume (sound, 7.0), ==, 0);
    fake_expect (&fake, "write Page Playback Volume 1;");
    g_assert_cmpint (uc_sound_set_volume (sound, -1.0), ==, 0);
    fake_expect (&fake, "write Page Playback Volume 0;");
    g_assert_cmpint (uc_sound_set_volume (sound, NAN), ==, -1);
    fake_expect (&fake, "");
    g_assert_cmpfloat (uc_sound_get_volume (sound, NULL), ==, 0.0);
    /* the control went away (removed by a tool): created again, with the host's level */
    fake.exists = FALSE;
    g_assert_cmpint (uc_sound_set_volume (sound, 0.4), ==, 0);
    fake_expect (&fake, "write Page Playback Volume 0.4;create pages_control;write Page Playback Volume 0.4;");
    g_assert_cmpfloat (fake.written, ==, 0.4);
    uc_sound_free (sound);
    g_string_free (fake.log, TRUE);
}

/* the control PCM cannot be opened (not in the ALSA configuration): a failure, not a crash, and later tries work */
static void
test_create_fails (void)
{
    Fake fake;
    UcSound *sound = fake_new (&fake);

    fake.create_error = -ENOENT;
    g_assert_cmpint (uc_sound_start (sound), ==, UC_SOUND_FAILED);
    fake_expect (&fake, "create pages_control;write Page Playback Volume 0.8;");
    g_assert_cmpint (uc_sound_get_error (sound), ==, -ENOENT);
    g_assert_cmpint (uc_sound_get_state (sound), ==, UC_SOUND_FAILED);
    g_assert_cmpint (uc_sound_set_volume (sound, 0.3), ==, -1);
    fake_expect (&fake, "write Page Playback Volume 0.3;create pages_control;write Page Playback Volume 0.3;");
    fake.create_error = -EACCES;
    g_assert_cmpint (uc_sound_retry (sound), ==, UC_SOUND_FAILED);
    g_assert_cmpint (uc_sound_get_error (sound), ==, -EACCES);
    g_string_truncate (fake.log, 0);
    /* the configuration is there now */
    fake.create_error = 0;
    g_assert_cmpint (uc_sound_retry (sound), ==, UC_SOUND_APPLIED);
    fake_expect (&fake, "create pages_control;write Page Playback Volume 0.3;");
    g_assert_cmpfloat (fake.written, ==, 0.3);
    g_assert_cmpint (uc_sound_get_error (sound), ==, 0);
    uc_sound_free (sound);
    g_string_free (fake.log, TRUE);
}

/* a control that exists is written even when the control PCM fails; a failed write is reported */
static void
test_write_fails (void)
{
    Fake fake;
    UcSound *sound = fake_new (&fake);

    fake.exists = TRUE;
    fake.create_error = -ENOENT;
    g_assert_cmpint (uc_sound_start (sound), ==, UC_SOUND_APPLIED);
    g_assert_cmpfloat (fake.written, ==, 0.8);
    g_string_truncate (fake.log, 0);
    fake.write_error = -EPERM;
    g_assert_cmpint (uc_sound_set_volume (sound, 0.9), ==, -1);
    fake_expect (&fake, "write Page Playback Volume 0.9;");
    g_assert_cmpint (uc_sound_get_error (sound), ==, -EPERM);
    g_assert_cmpint (uc_sound_get_state (sound), ==, UC_SOUND_FAILED);
    g_assert_cmpfloat (fake.written, ==, 0.8);
    fake.write_error = 0;
    g_assert_cmpint (uc_sound_retry (sound), ==, UC_SOUND_APPLIED);
    g_assert_cmpfloat (fake.written, ==, 0.9);
    uc_sound_free (sound);
    g_string_free (fake.log, TRUE);
}

/* the setter from other threads while the start runs: the last level wins, nothing is lost or torn */
static gpointer
setter_thread (gpointer data)
{
    for (int i = 0; i < 2000; i++)
        uc_sound_set_volume (data, (i % 100) / 100.0);
    uc_sound_set_volume (data, 0.6);
    return NULL;
}

static void
test_threads (void)
{
    Fake fake;
    UcSound *sound = fake_new (&fake);
    GThread *threads[4];

    for (gsize i = 0; i < G_N_ELEMENTS (threads); i++)
        threads[i] = g_thread_new ("setter", setter_thread, sound);
    for (int i = 0; i < 200; i++)
        uc_sound_start (sound);
    for (gsize i = 0; i < G_N_ELEMENTS (threads); i++)
        g_thread_join (threads[i]);
    g_assert_cmpfloat (uc_sound_get_volume (sound, NULL), ==, 0.6);
    g_assert_cmpfloat (fake.written, ==, 0.6);
    g_assert_cmpint (uc_sound_get_state (sound), ==, UC_SOUND_APPLIED);
    uc_sound_free (sound);
    g_string_free (fake.log, TRUE);
}

/* ---- the feature against WebKitGTK, when the host has it ------------------------------------------------------- */

typedef struct _WebKitFeature WebKitFeature;
typedef struct _WebKitFeatureList WebKitFeatureList;

static void
test_webkit_feature (void)
{
    static const char *const names[] = { "libwebkit2gtk-4.1.so.0", "libwebkitgtk-6.0.so.4", NULL };
    GModule *module = NULL;
    const char *name = NULL;
    WebKitFeatureList *(*get_all_features) (void);
    WebKitFeature *(*list_find) (WebKitFeatureList *, const char *);
    void (*list_unref) (WebKitFeatureList *);
    gboolean (*get_default_value) (WebKitFeature *);
    const char *(*get_identifier) (WebKitFeature *);
    WebKitFeatureList *features;
    WebKitFeature *feature;

    for (int i = 0; names[i] != NULL && module == NULL; i++) {
        module = g_module_open (names[i], G_MODULE_BIND_LAZY | G_MODULE_BIND_LOCAL);
        name = names[i];
    }
    /* webkit_feature_list_find() is new in 2.54 */
    if (module == NULL
        || !g_module_symbol (module, "webkit_settings_get_all_features", (gpointer *) &get_all_features)
        || !g_module_symbol (module, "webkit_feature_list_find", (gpointer *) &list_find)
        || !g_module_symbol (module, "webkit_feature_list_unref", (gpointer *) &list_unref)
        || !g_module_symbol (module, "webkit_feature_get_default_value", (gpointer *) &get_default_value)
        || !g_module_symbol (module, "webkit_feature_get_identifier", (gpointer *) &get_identifier)) {
        g_test_skip ("no WebKitGTK 2.54 on this host");
        return;
    }
    g_test_message ("feature list of %s", name);
    features = get_all_features ();
    feature = list_find (features, UC_SOUND_FEATURE_VISIBILITY);
    g_assert_nonnull (feature);
    g_assert_cmpstr (get_identifier (feature), ==, UC_SOUND_FEATURE_VISIBILITY);
    /* off by default: without the library's switch a hidden page keeps playing */
    g_assert_false (get_default_value (feature));
    list_unref (features);
}

int
main (int argc, char **argv)
{
    g_test_init (&argc, &argv, NULL);
    g_test_add_func ("/sound/configured", test_configured);
    g_test_add_func ("/sound/value-softvol", test_value_softvol);
    g_test_add_func ("/sound/value-monotonic", test_value_monotonic);
    g_test_add_func ("/sound/value-out-of-range", test_value_out_of_range);
    g_test_add_func ("/sound/value-other-ranges", test_value_other_ranges);
    g_test_add_func ("/sound/not-configured", test_not_configured);
    g_test_add_func ("/sound/no-backend", test_no_backend);
    g_test_add_func ("/sound/start-default", test_start_default);
    g_test_add_func ("/sound/set-before-start", test_set_before_start);
    g_test_add_func ("/sound/set-after-start", test_set_after_start);
    g_test_add_func ("/sound/create-fails", test_create_fails);
    g_test_add_func ("/sound/write-fails", test_write_fails);
    g_test_add_func ("/sound/threads", test_threads);
    g_test_add_func ("/sound/webkit-feature", test_webkit_feature);
    return g_test_run ();
}
