/* Copyright (C) 2006-2014 Rafael Diniz
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <gtk/gtk.h>
#include "pipeline.h"

typedef struct {
    GtkWindow *window;
    GtkWidget *fields[N_FIELDS];
    GtkWidget *settings, *open, *start, *stop;
    GtkLabel *status;
    GtkTextBuffer *details;
    GstElement *pipeline;
    guint bus_watch, retry, stop_timeout;
    gboolean quitting;
} App;

void show_window(GtkApplication *application, App *app);
GStrv read_fields(App *app);
void report(App *app, const char *message);
void start_stream(App *app);
void stop_stream(App *app);
