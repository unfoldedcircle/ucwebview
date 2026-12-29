/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Unfolded Circle ApS
 *
 * Page volume of libucwebview, see uc_sound.h.
 */
#include "uc_sound.h"

#include <errno.h>
#include <math.h>

struct _UcSound {
    GMutex lock;
    char *control_pcm;
    char *control;
    const UcSoundBackend *backend;  /* NULL: no page volume (built without ALSA, or an incomplete configuration) */
    gpointer data;
    double volume;                  /* the level in use */
    gboolean from_host;             /* set by uc_sound_set_volume() */
    UcSoundState state;
    long value, max;                /* the last write */
    int error;                      /* the last failure */
};

static gboolean
is_set (const char *value)
{
    return value != NULL && *value != '\0';
}

guint
uc_sound_configured_count (const char *pcm, const char *control_pcm, const char *control)
{
    return (is_set (pcm) ? 1 : 0) + (is_set (control_pcm) ? 1 : 0) + (is_set (control) ? 1 : 0);
}

gboolean
uc_sound_configured (const char *pcm, const char *control_pcm, const char *control)
{
    return uc_sound_configured_count (pcm, control_pcm, control) == 3;
}

const char *
uc_sound_page_pcm (const char *pcm, const char *control_pcm, const char *control)
{
    return uc_sound_configured (pcm, control_pcm, control) ? pcm : NULL;
}

long
uc_sound_value (double volume, const UcSoundRange *range)
{
    double position;    /* 0..1 in the control's range */
    long value;

    if (range->max <= range->min)
        return range->min;
    if (isnan (volume) || volume <= 0.0)
        return range->min;
    if (volume > 1.0)
        volume = 1.0;
    if (range->has_db && range->max_cdb > range->min_cdb) {
        double cdb = 2000.0 * log10 (volume);

        position = (cdb - (double) range->min_cdb) / (double) (range->max_cdb - range->min_cdb);
    } else {
        position = volume;
    }
    if (position > 1.0)
        position = 1.0;
    if (position < 0.0)
        position = 0.0;
    value = range->min + lround (position * (double) (range->max - range->min));
    /* the lowest value is silence, which only volume 0 asks for */
    return MAX (value, range->min + 1);
}

UcSound *
uc_sound_new (const char *pcm, const char *control_pcm, const char *control, const UcSoundBackend *backend,
              gpointer data)
{
    UcSound *sound = g_new0 (UcSound, 1);

    g_mutex_init (&sound->lock);
    sound->volume = UC_SOUND_DEFAULT_VOLUME;
    if (backend != NULL && uc_sound_configured (pcm, control_pcm, control)) {
        sound->control_pcm = g_strdup (control_pcm);
        sound->control = g_strdup (control);
        sound->backend = backend;
        sound->data = data;
    }
    return sound;
}

void
uc_sound_free (UcSound *sound)
{
    if (sound == NULL)
        return;
    g_mutex_clear (&sound->lock);
    g_free (sound->control_pcm);
    g_free (sound->control);
    g_free (sound);
}

/* locked. create_first: open the control PCM before the write, not only when the control is missing. */
static UcSoundState
apply (UcSound *sound, gboolean create_first)
{
    int err;

    if (sound->backend == NULL)
        return sound->state = UC_SOUND_OFF;
    err = create_first ? -ENOENT : sound->backend->write (sound->control, sound->volume, &sound->value, &sound->max,
                                                          sound->data);
    if (err == -ENOENT) {
        /* a failed open is not the end: a control of an earlier start may be there */
        int create_err = sound->backend->create (sound->control_pcm, sound->data);

        err = sound->backend->write (sound->control, sound->volume, &sound->value, &sound->max, sound->data);
        if (err == -ENOENT && create_err < 0)
            err = create_err;
    }
    sound->error = err < 0 ? err : 0;
    return sound->state = err < 0 ? UC_SOUND_FAILED : UC_SOUND_APPLIED;
}

int
uc_sound_set_volume (UcSound *sound, double volume)
{
    UcSoundState state;

    if (isnan (volume))
        return -1;
    g_mutex_lock (&sound->lock);
    sound->volume = CLAMP (volume, 0.0, 1.0);
    sound->from_host = TRUE;
    state = apply (sound, FALSE);
    g_mutex_unlock (&sound->lock);
    return state == UC_SOUND_APPLIED ? 0 : -1;
}

UcSoundState
uc_sound_start (UcSound *sound)
{
    UcSoundState state;

    g_mutex_lock (&sound->lock);
    state = apply (sound, TRUE);
    g_mutex_unlock (&sound->lock);
    return state;
}

UcSoundState
uc_sound_retry (UcSound *sound)
{
    UcSoundState state;

    g_mutex_lock (&sound->lock);
    state = sound->state == UC_SOUND_FAILED ? apply (sound, TRUE) : sound->state;
    g_mutex_unlock (&sound->lock);
    return state;
}

double
uc_sound_get_volume (UcSound *sound, gboolean *from_host)
{
    double volume;

    g_mutex_lock (&sound->lock);
    volume = sound->volume;
    if (from_host != NULL)
        *from_host = sound->from_host;
    g_mutex_unlock (&sound->lock);
    return volume;
}

void
uc_sound_get_written (UcSound *sound, long *value, long *max)
{
    g_mutex_lock (&sound->lock);
    *value = sound->value;
    *max = sound->max;
    g_mutex_unlock (&sound->lock);
}

int
uc_sound_get_error (UcSound *sound)
{
    int error;

    g_mutex_lock (&sound->lock);
    error = sound->error;
    g_mutex_unlock (&sound->lock);
    return error;
}

UcSoundState
uc_sound_get_state (UcSound *sound)
{
    UcSoundState state;

    g_mutex_lock (&sound->lock);
    state = sound->state;
    g_mutex_unlock (&sound->lock);
    return state;
}
