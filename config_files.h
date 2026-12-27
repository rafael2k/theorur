/* Copyright (C) 2006-2014 Rafael Diniz
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <gio/gio.h>

/* Keep the on-disk order for older versions that read fields by position. */
typedef enum {
    SERVER, PORT, MOUNTPOINT, PASSWORD, ENCODED_FILE, RAW_FILE,
    STREAM_NAME, DESCRIPTION, URL, GENRE, AUDIO_BITRATE, VIDEO_BITRATE,
    INPUT, FORMAT, CHANNELS, SAMPLE_RATE, FPS, SIZE, VIDEO_DEVICE,
    AUDIO_DEVICE, PUBLIC, ADD_DATE, RECONNECT, PREVIEW, N_FIELDS
} Field;

extern const char *const inputs[];
extern const char *const formats[];
extern const char *const channels[];

GStrv config_new(void);
GStrv config_load(GFile *file, GError **error);
gboolean config_save(GStrv values, GFile *file, GError **error);
