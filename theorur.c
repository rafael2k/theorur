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

static void clear_stream(App *app)
{
    g_clear_handle_id(&app->retry, g_source_remove);
    g_clear_handle_id(&app->bus_watch, g_source_remove);
    g_clear_handle_id(&app->stop_timeout, g_source_remove);
    if (app->pipeline) {
        gst_element_set_state(app->pipeline, GST_STATE_NULL);
        gst_clear_object(&app->pipeline);
    }
}

static gboolean retry_stream(gpointer data)
{
    App *app = data;
    app->retry = 0;
    start_stream(app);
    return G_SOURCE_REMOVE;
}

static void finished(App *app, gboolean unexpected)
{
    gboolean retry = unexpected && !app->stop_timeout && !app->quitting &&
        gtk_check_button_get_active(GTK_CHECK_BUTTON(app->fields[RECONNECT]));
    clear_stream(app);
    if (app->quitting) {
        gtk_window_destroy(app->window);
    } else if (retry) {
        report(app, _("Reconnecting in 5 seconds…"));
        app->retry = g_timeout_add_seconds(5, retry_stream, app);
    } else {
        controls(app, FALSE);
        if (!unexpected)
            report(app, _("Stopped"));
    }
}

static void report_error(App *app, GstMessage *msg)
{
    g_autoptr(GError) error = NULL;
    gst_message_parse_error(msg, &error, NULL);
    GstObject *source = GST_MESSAGE_SRC(msg);
    GstElementFactory *factory = GST_IS_ELEMENT(source)
        ? gst_element_get_factory(GST_ELEMENT(source)) : NULL;
    g_autofree char *message = g_strdup_printf("%s — %s",
        factory ? GST_OBJECT_NAME(factory) : GST_OBJECT_NAME(source), error->message);
    report(app, message);
}

static gboolean message_received(GstBus *bus G_GNUC_UNUSED, GstMessage *msg, gpointer data)
{
    App *app = data;
    switch (GST_MESSAGE_TYPE(msg)) {
    case GST_MESSAGE_ERROR: {
        report_error(app, msg);
        app->bus_watch = 0;
        finished(app, TRUE);
        return G_SOURCE_REMOVE;
    }
    case GST_MESSAGE_EOS:
        app->bus_watch = 0;
        finished(app, FALSE);
        return G_SOURCE_REMOVE;
    case GST_MESSAGE_APPLICATION:
        if (!app->stop_timeout && gst_message_has_name(msg, "theorur-icecast-connected"))
            report(app, _("Streaming over TLS"));
        break;
    case GST_MESSAGE_STATE_CHANGED:
        if (GST_MESSAGE_SRC(msg) == GST_OBJECT(app->pipeline) && !app->stop_timeout) {
            GstState state;
            gst_message_parse_state_changed(msg, NULL, &state, NULL);
            if (state == GST_STATE_PLAYING) {
                const char *server = gtk_editable_get_text(GTK_EDITABLE(app->fields[SERVER]));
                if (!*server)
                    report(app, _("Running locally"));
                else if (!gtk_check_button_get_active(GTK_CHECK_BUTTON(app->fields[USE_TLS])))
                    report(app, _("Streaming"));
            }
        }
        break;
    default:
        break;
    }
    return G_SOURCE_CONTINUE;
}

void start_stream(App *app)
{
    if (app->pipeline || app->retry)
        return;
    g_auto(GStrv) values = read_fields(app);
    g_autoptr(GError) error = NULL;
    app->pipeline = pipeline_new(values, &error);
    if (!app->pipeline) {
        controls(app, FALSE);
        report(app, error->message);
        return;
    }
    controls(app, TRUE);
    report(app, _("Starting…"));
    g_autoptr(GstBus) bus = gst_element_get_bus(app->pipeline);
    app->bus_watch = gst_bus_add_watch(bus, message_received, app);
    if (gst_element_set_state(app->pipeline, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
        g_autoptr(GstMessage) msg = gst_bus_pop_filtered(bus, GST_MESSAGE_ERROR);
        if (msg)
            report_error(app, msg);
        else
            report(app, _("Could not start the pipeline."));
        finished(app, TRUE);
    }
}

static gboolean stop_expired(gpointer data)
{
    App *app = data;
    app->stop_timeout = 0;
    finished(app, FALSE);
    return G_SOURCE_REMOVE;
}

static void send_eos(GstElement *pipeline, gpointer data G_GNUC_UNUSED)
{
    gst_element_send_event(pipeline, gst_event_new_eos());
}

void stop_stream(App *app)
{
    if (!app->pipeline) {
        finished(app, FALSE);
        return;
    }
    if (app->stop_timeout)
        return;
    gtk_widget_set_sensitive(app->stop, FALSE);
    report(app, _("Stopping…"));
    /* Let muxers flush their last buffers without blocking GTK on the sink. */
    app->stop_timeout = g_timeout_add_seconds(5, stop_expired, app);
    gst_element_call_async(app->pipeline, send_eos, NULL, NULL);
}

int main(int argc, char **argv)
{
    setlocale(LC_ALL, "");
    bindtextdomain("theorur", LOCALEDIR);
    bind_textdomain_codeset("theorur", "UTF-8");
    textdomain("theorur");
    gst_init(NULL, NULL);
    App app = {0};
    g_autoptr(GtkApplication) application =
        gtk_application_new("io.github.rafael2k.Theorur", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(application, "activate", G_CALLBACK(show_window), &app);
    int status = g_application_run(G_APPLICATION(application), argc, argv);
    clear_stream(&app);
    return status;
}
