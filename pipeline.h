/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "config_files.h"
#include <gst/gst.h>

GstElement *pipeline_new(GStrv values, GError **error);
