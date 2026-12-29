/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Unfolded Circle ApS
 *
 * The ALSA side of the page volume, see uc_sound_alsa.h.
 */
#include "uc_sound_alsa.h"

#ifdef UC_WEBVIEW_WITH_ALSA

#include <alsa/asoundlib.h>
#include <errno.h>

/* The card that has the control, found by the first write; -1 before. One control for the process, so one card. */
static int control_card = -1;

/* The plugin of the control PCM looks for its control when the PCM is opened and adds it to the sound card when it
 * is missing or has other parameters (pcm_softvol.c:799-834 of alsa-lib 1.2.11). The PCM's slave needs no sound
 * card, so nothing is played and no hardware starts. */
static int
alsa_create (const char *control_pcm, gpointer data)
{
    snd_pcm_t *pcm = NULL;
    int err;

    (void) data;
    err = snd_pcm_open (&pcm, control_pcm, SND_PCM_STREAM_PLAYBACK, SND_PCM_NONBLOCK);
    if (err < 0)
        return err;
    snd_pcm_close (pcm);
    return 0;
}

/* -ENOENT: the card has no such control, or cannot be opened */
static int
write_card (int card, const char *control, double volume, long *value, long *max)
{
    char device[32];
    snd_ctl_t *ctl = NULL;
    snd_ctl_elem_info_t *info;
    snd_ctl_elem_id_t *id;
    snd_ctl_elem_value_t *elem;
    snd_ctl_elem_type_t type;
    UcSoundRange range = { 0, 1, FALSE, 0, 0 };
    unsigned int count;
    long raw;
    int err;

    g_snprintf (device, sizeof device, "hw:%d", card);
    if (snd_ctl_open (&ctl, device, 0) < 0)
        return -ENOENT;
    snd_ctl_elem_info_alloca (&info);
    snd_ctl_elem_id_alloca (&id);
    snd_ctl_elem_value_alloca (&elem);
    /* a mixer element, the plugin's default interface (pcm_misc.c:777) */
    snd_ctl_elem_info_set_interface (info, SND_CTL_ELEM_IFACE_MIXER);
    snd_ctl_elem_info_set_name (info, control);
    err = snd_ctl_elem_info (ctl, info);
    if (err < 0) {
        snd_ctl_close (ctl);
        return err;
    }
    type = snd_ctl_elem_info_get_type (info);
    count = snd_ctl_elem_info_get_count (info);
    snd_ctl_elem_info_get_id (info, id);
    if (type == SND_CTL_ELEM_TYPE_INTEGER) {
        range.min = snd_ctl_elem_info_get_min (info);
        range.max = snd_ctl_elem_info_get_max (info);
        range.has_db = snd_ctl_get_dB_range (ctl, id, &range.min_cdb, &range.max_cdb) == 0;
    } else if (type != SND_CTL_ELEM_TYPE_BOOLEAN) {
        /* a plugin with two steps has a switch (pcm_softvol.c:730-732); anything else is not a volume */
        snd_ctl_close (ctl);
        return -EINVAL;
    }
    raw = uc_sound_value (volume, &range);
    snd_ctl_elem_value_set_id (elem, id);
    for (unsigned int i = 0; i < count; i++) {
        if (type == SND_CTL_ELEM_TYPE_INTEGER)
            snd_ctl_elem_value_set_integer (elem, i, raw);
        else
            snd_ctl_elem_value_set_boolean (elem, i, raw != 0);
    }
    err = snd_ctl_elem_write (ctl, elem);   /* 1: the value changed */
    snd_ctl_close (ctl);
    if (err < 0)
        return err;
    *value = raw;
    *max = range.max;
    return 0;
}

static int
alsa_write (const char *control, double volume, long *value, long *max, gpointer data)
{
    int card = -1;
    int err;

    (void) data;
    if (control_card >= 0) {
        err = write_card (control_card, control, volume, value, max);
        if (err != -ENOENT)
            return err;
        control_card = -1;
    }
    while (snd_card_next (&card) == 0 && card >= 0) {
        err = write_card (card, control, volume, value, max);
        if (err != -ENOENT) {
            if (err == 0)
                control_card = card;
            return err;
        }
    }
    return -ENOENT;
}

static const UcSoundBackend alsa_backend = { alsa_create, alsa_write };

const UcSoundBackend *
uc_sound_alsa_backend (void)
{
    return &alsa_backend;
}

#else /* !UC_WEBVIEW_WITH_ALSA */

const UcSoundBackend *
uc_sound_alsa_backend (void)
{
    return NULL;
}

#endif
