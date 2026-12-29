/* Copyright (C) 2006-2014 Rafael Diniz
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <gio/gio.h>

/* Keep the on-disk order for older versions that read fields by position. */
typedef enum {
    SERVER, PORT, MOUNTPOINT, PASSWORD, ENCODED_FILE, RAW_FILE,
    STREAM_NAME, DESCRIPTION, URL, GENRE, AUDIO_BITRATE, VIDEO_BITRATE,
    INPUT, FORMAT, CHANNELS, SAMPLE_RATE, FPS, SIZE, VIDEO_DEVICE,
    AUDIO_DEVICE, PUBLIC, ADD_DATE, RECONNECT, PREVIEW, USERNAME, USE_TLS, N_FIELDS
} Field;

/* These strings are stored in 0.6 profiles. */
#define INPUT_ALSA  "V4L2 + Alsa"
#define INPUT_PULSE "V4L2 + Pulse"
#define INPUT_OSS   "V4L2 + OSS"
#define FORMAT_OGG "Ogg/Theora/Vorbis"
#define FORMAT_VP8 "WebM/VP8/Vorbis"
#define FORMAT_AV1 "WebM/AV1/Opus"
#define FORMAT_AAC "Matroska/AV1/AAC"
#define FORMAT_VVC "Matroska/VVC/AAC"

static inline gboolean format_is_matroska(const char *format)
{
    return g_str_equal(format, FORMAT_AAC) || g_str_equal(format, FORMAT_VVC);
}

extern const char *const inputs[];
extern const char *const formats[];
extern const char *const channels[];

GStrv config_new(void);
GStrv config_load(GFile *file, GError **error);
gboolean config_save(GStrv values, GFile *file, GError **error);
