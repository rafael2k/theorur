/* Copyright (C) 2006-2014 Rafael Diniz
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "stream.h"
#include <glib/gi18n.h>

static void connect_stream(Stream *stream);

gboolean stream_active(const Stream *stream)
{
    return stream->values != NULL;
}

static void disconnect_stream(Stream *stream)
{
    g_clear_handle_id(&stream->retry, g_source_remove);
    g_clear_handle_id(&stream->bus_watch, g_source_remove);
    g_clear_handle_id(&stream->stop_timeout, g_source_remove);
    if (stream->pipeline) {
        gst_element_set_state(stream->pipeline, GST_STATE_NULL);
        gst_clear_object(&stream->pipeline);
    }
}

static gboolean retry_stream(gpointer data)
{
    Stream *stream = data;
    stream->retry = 0;
    connect_stream(stream);
    return G_SOURCE_REMOVE;
}

void stream_clear(Stream *stream)
{
    disconnect_stream(stream);
    g_clear_pointer(&stream->values, g_strfreev);
}

static void finished(Stream *stream, gboolean failed)
{
    if (failed && !stream->stop_timeout && g_str_equal(stream->values[RECONNECT], "1")) {
        disconnect_stream(stream);
        stream->report(stream->data, _("Reconnecting in 5 seconds…"));
        stream->retry = g_timeout_add_seconds(5, retry_stream, stream);
        return;
    }
    stream_clear(stream);
    if (!failed)
        stream->report(stream->data, _("Stopped"));
    stream->done(stream->data, !failed);
}

static void report_error(Stream *stream, GstMessage *msg)
{
    g_autoptr(GError) error = NULL;
    gst_message_parse_error(msg, &error, NULL);
    GstObject *source = GST_MESSAGE_SRC(msg);
    GstElementFactory *factory = GST_IS_ELEMENT(source)
        ? gst_element_get_factory(GST_ELEMENT(source)) : NULL;
    g_autofree char *message = g_strdup_printf("%s — %s",
        factory ? GST_OBJECT_NAME(factory) : GST_OBJECT_NAME(source), error->message);
    stream->report(stream->data, message);
}

static gboolean message_received(GstBus *bus G_GNUC_UNUSED, GstMessage *msg, gpointer data)
{
    Stream *stream = data;
    switch (GST_MESSAGE_TYPE(msg)) {
    case GST_MESSAGE_ERROR: {
        report_error(stream, msg);
        stream->bus_watch = 0;
        finished(stream, TRUE);
        return G_SOURCE_REMOVE;
    }
    case GST_MESSAGE_EOS:
        stream->bus_watch = 0;
        finished(stream, FALSE);
        return G_SOURCE_REMOVE;
    case GST_MESSAGE_APPLICATION:
        if (!stream->stop_timeout && gst_message_has_name(msg, "theorur-icecast-connected"))
            stream->report(stream->data, g_str_equal(stream->values[USE_TLS], "1") ?
                           _("Streaming over TLS") : _("Streaming"));
        break;
    case GST_MESSAGE_STATE_CHANGED:
        if (GST_MESSAGE_SRC(msg) == GST_OBJECT(stream->pipeline) && !stream->stop_timeout) {
            GstState state;
            gst_message_parse_state_changed(msg, NULL, &state, NULL);
            if (state == GST_STATE_PLAYING) {
                const char *server = stream->values[SERVER];
                if (!*server)
                    stream->report(stream->data, _("Running locally"));
                else if (!g_str_equal(stream->values[USE_TLS], "1") &&
                         !format_is_matroska(stream->values[FORMAT]))
                    stream->report(stream->data, _("Streaming"));
            }
        }
        break;
    default:
        break;
    }
    return G_SOURCE_CONTINUE;
}

void stream_start(Stream *stream, GStrv values)
{
    g_return_if_fail(!stream_active(stream));
    stream->values = values;
    connect_stream(stream);
}

static void connect_stream(Stream *stream)
{
    g_autoptr(GError) error = NULL;
    stream->pipeline = pipeline_new(stream->values, &error);
    if (!stream->pipeline) {
        /* Invalid settings and unavailable output files cannot be retried. */
        stream->report(stream->data, error->message);
        stream_clear(stream);
        stream->done(stream->data, FALSE);
        return;
    }
    stream->report(stream->data, _("Starting…"));
    g_autoptr(GstBus) bus = gst_element_get_bus(stream->pipeline);
    stream->bus_watch = gst_bus_add_watch(bus, message_received, stream);
    if (gst_element_set_state(stream->pipeline, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
        g_autoptr(GstMessage) msg = gst_bus_pop_filtered(bus, GST_MESSAGE_ERROR);
        if (msg)
            report_error(stream, msg);
        else
            stream->report(stream->data, _("Could not start the pipeline."));
        finished(stream, TRUE);
    }
}

static gboolean stop_expired(gpointer data)
{
    Stream *stream = data;
    stream->stop_timeout = 0;
    stream->report(stream->data, _("Timed out while stopping the stream."));
    stream_clear(stream);
    stream->done(stream->data, FALSE);
    return G_SOURCE_REMOVE;
}

static void send_eos(GstElement *pipeline, gpointer data G_GNUC_UNUSED)
{
    gst_element_send_event(pipeline, gst_event_new_eos());
}

void stream_stop(Stream *stream)
{
    if (!stream_active(stream))
        return;
    if (!stream->pipeline) {
        finished(stream, FALSE);
        return;
    }
    if (stream->stop_timeout)
        return;
    stream->report(stream->data, _("Stopping…"));
    /* Let muxers flush their last buffers without blocking the main loop on the sink. */
    stream->stop_timeout = g_timeout_add_seconds(5, stop_expired, stream);
    gst_element_call_async(stream->pipeline, send_eos, NULL, NULL);
}
