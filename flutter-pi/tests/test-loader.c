/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Unfolded Circle ApS
 *
 * Host unit test of core/ucfl_loader.c (GLib's test framework only) against the fakes of tests/fake-ucwebview.c,
 * whose paths the Makefile passes: a missing library, one of another API version, one without a required function,
 * one without the optional functions and one with an incomplete feature give "unavailable" or fewer features, never a
 * crash.
 */
#include "ucfl_loader.h"

#include <string.h>

#include <glib.h>

/* the loader writes the type of uc_webview_library_version() (library 0.11.0) out (ucfl_loader.h): the header's */
_Static_assert(__builtin_types_compatible_p(__typeof__(&uc_webview_library_version),
                                            __typeof__(((struct ucfl_lib *) 0)->library_version)),
               "ucfl_lib.library_version does not have the type of uc_webview_library_version()");

static void test_missing(void)
{
    struct ucfl_lib lib;
    char reason[256];

    g_assert_false(ucfl_lib_load(&lib, FAKE_DIR "/no-such-libucwebview.so.1", reason, sizeof(reason)));
    g_assert_nonnull(strstr(reason, "no-such-libucwebview.so.1"));
    g_assert_null(lib.handle);
}

static void test_complete(void)
{
    struct ucfl_lib lib;
    char reason[256];
    const char *names[UCFL_FEATURE_COUNT];
    size_t n;

    g_assert_true(ucfl_lib_load(&lib, FAKE_DIR "/fake-ok.so", reason, sizeof(reason)));
    g_assert_cmpstr(reason, ==, "");
    g_assert_cmpint(lib.api_version(), ==, UC_WEBVIEW_API_VERSION);
    g_assert_nonnull(lib.create_sized);
    g_assert_nonnull(lib.global_set_refresh_rate);
    g_assert_cmpint(lib.global_set_refresh_rate(48.61), ==, 0);
    g_assert_cmpstr(lib.library_version(), ==, "9.9.9-fake");
    g_assert_nonnull(lib.create(1, 1, NULL, NULL));
    g_assert_cmpuint(lib.features, ==, (1u << UCFL_FEATURE_COUNT) - 1);
    n = ucfl_feature_names(lib.features, names, G_N_ELEMENTS(names));
    g_assert_cmpuint(n, ==, UCFL_FEATURE_COUNT);
    g_assert_cmpstr(names[0], ==, "refreshRate");
    g_assert_cmpstr(names[4], ==, "pinchZoom");
    g_assert_cmpstr(names[5], ==, "requests");
    g_assert_cmpstr(names[13], ==, "deviceApi");
    g_assert_cmpstr(names[14], ==, "volume");
    g_assert_cmpstr(names[UCFL_FEATURE_COUNT - 1], ==, "backgroundPlayback");
    g_assert_cmpint(lib.global_set_volume(0.5), ==, 0);
    g_assert_cmpint(lib.global_set_background_playback(1), ==, 0);
    g_assert_cmpstr(ucfl_feature_name(UCFL_FEATURE_COOKIES), ==, "cookies");
    g_assert_null(ucfl_feature_name(UCFL_FEATURE_COOKIES | UCFL_FEATURE_USER_AGENT));
    g_assert_null(ucfl_feature_name(0));
    g_assert_cmpuint(ucfl_feature_names(lib.features, names, 1), ==, 1);
}

static void test_old(void)
{
    struct ucfl_lib lib;
    char reason[256];

    g_assert_true(ucfl_lib_load(&lib, FAKE_DIR "/fake-old.so", reason, sizeof(reason)));
    g_assert_null(lib.create_sized);
    g_assert_null(lib.global_set_refresh_rate);
    g_assert_null(lib.library_version);
    g_assert_null(lib.request_reply);
    g_assert_null(lib.global_set_volume);
    g_assert_null(lib.global_set_background_playback);
    g_assert_nonnull(lib.load_html); /* required */
    g_assert_cmpuint(lib.features, ==, 0);
}

static int volume_stub(double volume)
{
    (void) volume;
    return 0;
}

/* a library before 0.12.0: everything but the two page sound features */
static void test_no_sound(void)
{
    struct ucfl_lib lib;
    char reason[256];

    g_assert_true(ucfl_lib_load(&lib, FAKE_DIR "/fake-no-sound.so", reason, sizeof(reason)));
    g_assert_null(lib.global_set_volume);
    g_assert_null(lib.global_set_background_playback);
    g_assert_nonnull(lib.library_version);
    g_assert_cmpuint(lib.features, ==,
                     ((1u << UCFL_FEATURE_COUNT) - 1) & ~(UCFL_FEATURE_VOLUME | UCFL_FEATURE_BACKGROUND_PLAYBACK));
    /* each of the two is a feature of its own */
    lib.global_set_volume = volume_stub;
    g_assert_true(ucfl_lib_features(&lib) & UCFL_FEATURE_VOLUME);
    g_assert_false(ucfl_lib_features(&lib) & UCFL_FEATURE_BACKGROUND_PLAYBACK);
}

/* the device API needs all three functions, as remote-ui's WebViewLibrary::deviceApiAvailable() */
static void test_partial_feature(void)
{
    struct ucfl_lib lib;
    char reason[256];

    g_assert_true(ucfl_lib_load(&lib, FAKE_DIR "/fake-no-device-state.so", reason, sizeof(reason)));
    g_assert_nonnull(lib.set_device_api);
    g_assert_null(lib.set_device_state);
    g_assert_false(lib.features & UCFL_FEATURE_DEVICE_API);
    g_assert_true(lib.features & UCFL_FEATURE_REQUESTS);

    /* the composite features need every part */
    lib.create_sized = NULL;
    g_assert_false(ucfl_lib_features(&lib) & UCFL_FEATURE_PINCH_ZOOM);
    g_assert_false(ucfl_lib_features(&lib) & UCFL_FEATURE_REQUESTS);
    g_assert_true(ucfl_lib_features(&lib) & UCFL_FEATURE_WHEN_RENDERED);
}

static void test_other_api_version(void)
{
    struct ucfl_lib lib;
    char reason[256];

    g_assert_false(ucfl_lib_load(&lib, FAKE_DIR "/fake-abi2.so", reason, sizeof(reason)));
    g_assert_nonnull(strstr(reason, "API version 2"));
    g_assert_null(lib.handle);
}

static void test_incomplete(void)
{
    struct ucfl_lib lib;
    char reason[256];

    g_assert_false(ucfl_lib_load(&lib, FAKE_DIR "/fake-incomplete.so", reason, sizeof(reason)));
    g_assert_nonnull(strstr(reason, "lacks uc_webview_key"));
    g_assert_null(lib.handle);
    g_assert_null(lib.touch);

    /* a reason buffer too small for the list stays terminated */
    g_assert_false(ucfl_lib_load(&lib, FAKE_DIR "/fake-incomplete.so", reason, 8));
    g_assert_cmpuint(strlen(reason), ==, 7);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/loader/missing", test_missing);
    g_test_add_func("/loader/complete", test_complete);
    g_test_add_func("/loader/old", test_old);
    g_test_add_func("/loader/no-sound", test_no_sound);
    g_test_add_func("/loader/partial-feature", test_partial_feature);
    g_test_add_func("/loader/other-api-version", test_other_api_version);
    g_test_add_func("/loader/incomplete", test_incomplete);
    return g_test_run();
}
