/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "pipeline.h"

/* Runs on the default GLib main context. Both callbacks may run during start. */
typedef struct {
    void (*report)(gpointer data, const char *message);
    void (*done)(gpointer data, gboolean success);
    gpointer data;

    GStrv values;
    GstElement *pipeline;
    guint bus_watch, retry, stop_timeout;
} Stream;

gboolean stream_active(const Stream *stream);
void stream_start(Stream *stream, GStrv values); /* takes ownership of values */
void stream_stop(Stream *stream);
void stream_clear(Stream *stream);
