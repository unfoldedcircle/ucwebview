/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Unfolded Circle ApS
 *
 * The ALSA side of the page volume (library 0.12.0, uc_sound.h): creates the volume control by opening the control
 * PCM and writes the level to the control with alsa-lib's control API. It never opens the PCM the pages play to, so
 * it never starts the sound hardware, and it installs no alsa-lib error handler (that one is process-wide and the
 * host's).
 *
 * Compiled with UC_WEBVIEW_WITH_ALSA (the Makefile's WITH_ALSA) it links alsa-lib; without, the library has no page
 * volume.
 */
#ifndef UC_SOUND_ALSA_H
#define UC_SOUND_ALSA_H

#include "uc_sound.h"

G_BEGIN_DECLS

/* The backend for uc_sound_new() (its data argument is not used: NULL); NULL in a build without ALSA. Its functions
 * are called under the lock of the UcSound that uses them. */
const UcSoundBackend *uc_sound_alsa_backend (void);

G_END_DECLS

#endif /* UC_SOUND_ALSA_H */
