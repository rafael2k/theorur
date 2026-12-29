/* Copyright (C) 2006-2014 Rafael Diniz
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <gtk/gtk.h>
#include "stream.h"

typedef struct {
    GtkWindow *window;
    GtkWidget *fields[N_FIELDS];
    GtkWidget *settings, *open, *start, *stop;
    GtkLabel *status;
    GtkTextView *details;
    Stream stream;
    gboolean quitting;
} App;

void show_window(GtkApplication *application, App *app);
GStrv read_fields(App *app);
void report(App *app, const char *message);
void start_stream(App *app);
void stop_stream(App *app);
