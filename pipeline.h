/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "config_files.h"
#include <gst/gst.h>

extern const int sample_rates[]; /* zero-terminated, highest first */
gboolean audio_rate_supported(const char *format, int channels_count, int rate, int kbps);

GstElement *pipeline_new(GStrv values, GError **error);
