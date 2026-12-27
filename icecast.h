/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <gst/gst.h>
#include "config_files.h"

gboolean icecast_tls_configure(GstElement *sink, GStrv values, int port, const char *mount,
                               const char *username, gboolean webm, GError **error);
