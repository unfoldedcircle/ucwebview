/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Unfolded Circle ApS
 *
 * Host test for uc_sound_alsa.c against the host's alsa-lib: `make check` builds and runs it when alsa-lib's
 * development files are installed. It uses an ALSA configuration of its own with one PCM that needs no sound card,
 * and a control name no sound card has, so it runs without a sound card and changes nothing on a host that has one:
 * what it covers is the open and close of the control PCM, the search for the control and the failures. The write
 * of a control that exists needs a sound card and is a check on a device (README.md, "Checks on a device").
 */
#include "uc_sound_alsa.h"

#include <errno.h>
#include <glib/gstdio.h>

#define TEST_PCM     "uc_webview_test_null"
#define TEST_CONTROL "UC Webview Unit Test No Such Control"

static void
test_backend (void)
{
    const UcSoundBackend *backend = uc_sound_alsa_backend ();
    long value = -1, max = -1;

    g_assert_nonnull (backend);
    /* a PCM of the configuration opens and closes */
    g_assert_cmpint (backend->create (TEST_PCM, NULL), ==, 0);
    g_assert_cmpint (backend->create (TEST_PCM, NULL), ==, 0);
    /* one that is not in the configuration is an error (alsa-lib prints its own line) */
    g_assert_cmpint (backend->create ("uc_webview_test_missing", NULL), <, 0);
    /* no sound card has the control */
    g_assert_cmpint (backend->write (TEST_CONTROL, 0.5, &value, &max, NULL), ==, -ENOENT);
    g_assert_cmpint (value, ==, -1);
    g_assert_cmpint (max, ==, -1);
}

/* a control PCM whose plugin creates no control: the start fails, nothing crashes, the web view goes on */
static void
test_sound (void)
{
    UcSound *sound = uc_sound_new ("pages", TEST_PCM, TEST_CONTROL, uc_sound_alsa_backend (), NULL);

    g_assert_cmpint (uc_sound_start (sound), ==, UC_SOUND_FAILED);
    g_assert_cmpint (uc_sound_get_error (sound), ==, -ENOENT);
    g_assert_cmpint (uc_sound_set_volume (sound, 0.25), ==, -1);
    g_assert_cmpint (uc_sound_retry (sound), ==, UC_SOUND_FAILED);
    uc_sound_free (sound);

    /* a control PCM the configuration lacks: its error is reported */
    sound = uc_sound_new ("pages", "uc_webview_test_missing", TEST_CONTROL, uc_sound_alsa_backend (), NULL);
    g_assert_cmpint (uc_sound_start (sound), ==, UC_SOUND_FAILED);
    g_assert_cmpint (uc_sound_get_error (sound), <, 0);
    uc_sound_free (sound);
}

int
main (int argc, char **argv)
{
    GError *error = NULL;
    char *dir, *conf;
    int status;

    g_test_init (&argc, &argv, NULL);
    /* before the first alsa-lib call: the test's configuration instead of the host's */
    dir = g_dir_make_tmp ("ucwebview-test-sound-XXXXXX", &error);
    g_assert_no_error (error);
    conf = g_build_filename (dir, "alsa.conf", NULL);
    g_file_set_contents (conf, "pcm." TEST_PCM " {\n    type null\n}\n", -1, &error);
    g_assert_no_error (error);
    g_setenv ("ALSA_CONFIG_PATH", conf, TRUE);

    g_test_add_func ("/sound-alsa/backend", test_backend);
    g_test_add_func ("/sound-alsa/sound", test_sound);
    status = g_test_run ();
    g_remove (conf);
    g_rmdir (dir);
    g_free (conf);
    g_free (dir);
    return status;
}
