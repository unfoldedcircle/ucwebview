/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Unfolded Circle ApS
 *
 * Page volume of libucwebview (library 0.12.0): one level for the sound of all web pages. GLib only, so that the
 * rules are unit-testable on a host without WPE and without a sound card; uc_sound_alsa.c is the ALSA side.
 *
 * WebKit has no volume for a web view that covers everything a page plays, so the level lives outside WebKit: the
 * system's ALSA configuration gives the web processes a playback PCM of their own with a volume control in front of
 * the system's playback chain (a softvol plugin), and the library sets that control. The page cannot see or change it,
 * and the sound of the host application itself is not touched. Three environment variables, set by the system for
 * the host, describe the configuration:
 *
 *   UC_WEBVIEW_AUDIO_PCM             the PCM the pages play to
 *   UC_WEBVIEW_AUDIO_CONTROL_PCM     a PCM with the same volume control on a slave that needs no sound card ("null").
 *                                    Opening it makes the plugin create the control when it is missing
 *                                    (pcm_softvol.c:799-804 of alsa-lib 1.2.11), with the plugin's own parameters and
 *                                    without starting the sound hardware
 *   UC_WEBVIEW_AUDIO_VOLUME_CONTROL  the name of the control (a mixer element of a sound card)
 *
 * Only all three together mean "this system has a page volume". With one of them missing nothing changes anywhere:
 * the pages play to the default PCM as before, and uc_webview_global_set_volume() returns -1.
 *
 * The web processes find the PCM through a fourth variable, UC_WEBVIEW_PAGE_PCM, which the system's ALSA
 * configuration reads for its default playback PCM. The library's web process extension sets it in each web process
 * (uc_extension.c); the host process does not have it, so its own sound keeps the system's default PCM.
 *
 * The level: a new control starts at the plugin's 0 dB (pcm_softvol.c:745-748), and the system restores the last value
 * after a boot, so the library writes the level itself at every start: the host's value, or UC_SOUND_DEFAULT_VOLUME
 * until the host sets one.
 */
#ifndef UC_SOUND_H
#define UC_SOUND_H

#include <glib.h>

G_BEGIN_DECLS

#define UC_SOUND_ENV_PCM         "UC_WEBVIEW_AUDIO_PCM"
#define UC_SOUND_ENV_CONTROL_PCM "UC_WEBVIEW_AUDIO_CONTROL_PCM"
#define UC_SOUND_ENV_CONTROL     "UC_WEBVIEW_AUDIO_VOLUME_CONTROL"
/* what the system's ALSA configuration reads in a web process */
#define UC_SOUND_ENV_PAGE_PCM    "UC_WEBVIEW_PAGE_PCM"

/* the level until the host sets one: a linear factor (-1.94 dB) */
#define UC_SOUND_DEFAULT_VOLUME 0.8

/* WebKit's setting behind uc_webview_global_set_background_playback() (UnifiedWebPreferences.yaml, status embedder,
 * default false): while it is on, a media element with sound pauses when its page is hidden and goes on when the
 * page is shown (MediaElementSession.cpp:316-337), and play() of a hidden page is refused (:533). */
#define UC_SOUND_FEATURE_VISIBILITY "RequiresPageVisibilityToPlayAudio"

/* TRUE when the three values (of UC_SOUND_ENV_PCM, _CONTROL_PCM and _CONTROL) are all set and not empty. */
gboolean uc_sound_configured (const char *pcm, const char *control_pcm, const char *control);

/* How many of the three values are set and not empty: 0 none (a system without a page volume), 3 complete, 1 or 2 an
 * incomplete configuration, which the library reports once and treats like none. */
guint uc_sound_configured_count (const char *pcm, const char *control_pcm, const char *control);

/* The value UC_SOUND_ENV_PAGE_PCM gets in a web process: pcm when the configuration is complete, else NULL (the
 * variable is left alone). */
const char *uc_sound_page_pcm (const char *pcm, const char *control_pcm, const char *control);

/* The range of a volume control: its integer values and, when the control has them (a TLV), the gain of the lowest
 * and the highest value in 1/100 dB. */
typedef struct {
    long min, max;
    gboolean has_db;
    long min_cdb, max_cdb;
} UcSoundRange;

/*
 * The control value for volume, a linear factor: 1.0 is the control's 0 dB (its highest value when the range ends
 * below 0 dB), 0.5 is -6.02 dB, 0.01 is -40 dB, 0 is the lowest value, which the softvol plugin plays as silence
 * (pcm_softvol.c:328-331). A volume above 0 never gives the lowest value: only 0 is silent. volume is clamped to
 * 0..1; NaN counts as 0. Without dB information the factor is applied to the integer range. With the softvol
 * plugin's default range (-51 dB .. 0 dB in 256 steps) 0.8 gives 245, 0.5 gives 225 and 0.01 gives 55.
 */
long uc_sound_value (double volume, const UcSoundRange *range);

/* The ALSA side (uc_sound_alsa.c), or a fake of it in the unit test. Both return 0 or a negative errno. */
typedef struct {
    /* opens and closes the PCM whose plugin creates the control */
    int (*create) (const char *control_pcm, gpointer data);
    /* sets the control to volume (uc_sound_value()); -ENOENT when no sound card has a control of that name. *value
     * and *max get what was written and the control's highest value, for the log */
    int (*write) (const char *control, double volume, long *value, long *max, gpointer data);
} UcSoundBackend;

typedef struct _UcSound UcSound;

/* The three values as read from the environment (copied; NULL and "" are "not set"). backend NULL: a build without
 * ALSA, which has no page volume whatever the environment says. */
UcSound *uc_sound_new  (const char *pcm, const char *control_pcm, const char *control, const UcSoundBackend *backend,
                        gpointer data);
void     uc_sound_free (UcSound *sound);

typedef enum {
    UC_SOUND_OFF = 0,       /* no page volume on this system: nothing was touched */
    UC_SOUND_APPLIED,       /* the control has the level */
    UC_SOUND_FAILED,        /* configured, but the control could not be created or written */
} UcSoundState;

/*
 * The host's level (uc_webview_global_set_volume()), any time: kept, and written to the control at once; a missing
 * control is created first. Returns 0 when the control has the level, -1 otherwise (no page volume on this system, a
 * volume that is not a number, or the control cannot be created or written). Thread-safe.
 */
int uc_sound_set_volume (UcSound *sound, double volume);

/*
 * The start of the library (uc_webview_global_init()), at every start: opens the control PCM, so that the plugin
 * creates the control or checks the one that exists, and writes the level, the host's or UC_SOUND_DEFAULT_VOLUME.
 * Thread-safe.
 */
UcSoundState uc_sound_start (UcSound *sound);

/* Tries again what uc_sound_start() could not do (before a view is created); nothing when it worked or the system
 * has no page volume. Thread-safe. */
UcSoundState uc_sound_retry (UcSound *sound);

/* For the log. The level in use, and whether the host set it; the last written control value and the control's
 * highest value (0 and 0 before the first write); the errno (negative) of the last failure, 0 for none. */
double       uc_sound_get_volume (UcSound *sound, gboolean *from_host);
void         uc_sound_get_written (UcSound *sound, long *value, long *max);
int          uc_sound_get_error  (UcSound *sound);
UcSoundState uc_sound_get_state  (UcSound *sound);

G_END_DECLS

#endif /* UC_SOUND_H */
