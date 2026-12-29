/* Copyright (C) 2006-2014 Rafael Diniz
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "interface.h"
#include <glib/gi18n.h>
#include <locale.h>

static void controls(App *app, gboolean active)
{
    gtk_widget_set_sensitive(app->start, !active);
    gtk_widget_set_sensitive(app->open, !active);
    gtk_widget_set_sensitive(app->settings, !active);
    gtk_widget_set_sensitive(app->stop, active);
}

static void stream_report(gpointer data, const char *message)
{
    report(data, message);
}

static void stream_done(gpointer data, gboolean success G_GNUC_UNUSED)
{
    App *app = data;
    if (app->quitting)
        gtk_window_destroy(app->window);
    else
        controls(app, FALSE);
}

void start_stream(App *app)
{
    if (stream_active(&app->stream))
        return;
    controls(app, TRUE);
    stream_start(&app->stream, read_fields(app));
}

void stop_stream(App *app)
{
    if (!stream_active(&app->stream)) {
        stream_done(app, TRUE);
        return;
    }
    gtk_widget_set_sensitive(app->stop, FALSE);
    stream_stop(&app->stream);
}

int main(int argc, char **argv)
{
    setlocale(LC_ALL, "");
    bindtextdomain("theorur", LOCALEDIR);
    bind_textdomain_codeset("theorur", "UTF-8");
    textdomain("theorur");
    gst_init(NULL, NULL);
    App app = { .stream = { .report = stream_report, .done = stream_done, .data = &app } };
    g_autoptr(GtkApplication) application =
        gtk_application_new("io.github.rafael2k.Theorur", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(application, "activate", G_CALLBACK(show_window), &app);
    int status = g_application_run(G_APPLICATION(application), argc, argv);
    stream_clear(&app.stream);
    return status;
}
