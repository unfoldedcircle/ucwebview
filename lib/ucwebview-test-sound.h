/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Unfolded Circle ApS
 *
 * --sound-test of ucwebview-test (library 0.12.0): sound of hidden pages (uc_webview_global_set_background_playback())
 * and the page's fullscreen mode at uc_webview_set_mapped(0), end to end in WebKit. A page from uc_webview_load_html()
 * (no server, no network) has a <video> and an <audio> element that play a sound it makes itself: digital silence, so
 * the test is inaudible on any system, and WebKit still counts it as playback with sound (it looks at the tracks and
 * the element's volume, not at the samples). The page reports in its title whether each element is paused and whether
 * its time moves, and the events it saw. Steps: play, hide the view (both pause), play() while hidden (rejected), show
 * (both go on), the video in fullscreen and the view hidden (fullscreen ends, the video pauses), background playback
 * allowed while the page is open (its elements keep their rule), a page loaded after it (plays on while hidden),
 * and switched back (a page loaded after it pauses). PASS/FAIL per step, a summary, exit 0 only when all pass.
 * --volume and --background-playback are plain options for the other modes.
 */
#ifndef UCWEBVIEW_TEST_SOUND_H
#define UCWEBVIEW_TEST_SOUND_H

#include <glib.h>

G_BEGIN_DECLS

extern const GOptionEntry sound_test_entries[];

/* --sound-test was given */
gboolean sound_test_mode            (void);
/* the default --timeout of the test in seconds */
int      sound_test_default_timeout (void);
/* --volume and --background-playback, for every mode: FALSE with a message for a value out of range */
gboolean sound_check_options        (void);
/* Before uc_webview_global_init(), as a host sends its settings: --volume and --background-playback to the library.
 * Prints what the library returned. */
void     sound_apply_options        (void);
/* After uc_webview_global_init(): runs the steps in a view of width x height at scale in a main loop of its own, prints
 * the results and returns the exit code: 0 every step passed, 1 a step failed or the web process died, 2 timeout or
 * the view could not be created. */
int      sound_test_run             (int width, int height, double scale, int timeout_s);

G_END_DECLS

#endif /* UCWEBVIEW_TEST_SOUND_H */
