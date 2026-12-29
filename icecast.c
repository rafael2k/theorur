/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "icecast.h"
#include <glib/gi18n.h>
#include <shout/shout.h>

/* shout2send lacks TLS and Matroska support. Let libshout handle the
 * Icecast protocol directly and use appsink's clock to pace the muxed data. */
typedef struct {
    shout_t *client;
    gboolean connected;
} Icecast;

static void icecast_free(gpointer data)
{
    Icecast *ice = data;
    shout_close(ice->client);
    shout_free(ice->client);
    g_free(ice);
}

static gboolean connect_source(GstElement *sink, Icecast *ice)
{
    gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
    int status = shout_open(ice->client);
    while (status == SHOUTERR_BUSY || status == SHOUTERR_RETRY) {
        if (g_get_monotonic_time() >= deadline) {
            GST_ELEMENT_ERROR(sink, RESOURCE, OPEN_WRITE,
                              ("%s", _("Icecast connection timed out.")), (NULL));
            return FALSE;
        }
        g_usleep(10000);
        status = shout_get_connected(ice->client);
    }
    if (status != SHOUTERR_CONNECTED && status != SHOUTERR_SUCCESS) {
        GST_ELEMENT_ERROR(sink, RESOURCE, OPEN_WRITE,
                          (_("Icecast connection failed — %s"), shout_get_error(ice->client)),
                          (NULL));
        return FALSE;
    }
    ice->connected = TRUE;
    gst_element_post_message(sink, gst_message_new_application(GST_OBJECT(sink),
        gst_structure_new_empty("theorur-icecast-connected")));
    return TRUE;
}

/* Called on the GStreamer streaming thread. Never wait for network I/O
 * on the GTK thread or let a slow connection queue unlimited video. */
static GstFlowReturn send_sample(GstElement *sink, gpointer data)
{
    Icecast *ice = data;
    g_autoptr(GstSample) sample = NULL;
    g_signal_emit_by_name(sink, "pull-sample", &sample);
    if (!sample)
        return GST_FLOW_FLUSHING;
    if (!ice->connected && !connect_source(sink, ice))
        return GST_FLOW_ERROR;

    GstBuffer *buffer = gst_sample_get_buffer(sample);
    GstMapInfo map;
    if (!gst_buffer_map(buffer, &map, GST_MAP_READ))
        return GST_FLOW_ERROR;
    /* GStreamer already handles container framing and timestamps. Send
     * each complete buffer without passing it through a second mux parser. */
    gsize length = map.size;
    ssize_t written = length ? shout_send_raw(ice->client, map.data, length) : 0;
    gst_buffer_unmap(buffer, &map);
    if (written < 0 || (gsize)written != length) {
        GST_ELEMENT_ERROR(sink, RESOURCE, WRITE,
                          (_("Icecast write failed — %s"), shout_get_error(ice->client)),
                          (NULL));
        return GST_FLOW_ERROR;
    }
    if (shout_queuelen(ice->client) > 4 * 1024 * 1024) {
        GST_ELEMENT_ERROR(sink, RESOURCE, WRITE,
                          ("%s", _("Icecast cannot keep up with the stream.")), (NULL));
        return GST_FLOW_ERROR;
    }
    return GST_FLOW_OK;
}

gboolean icecast_configure(GstElement *sink, GStrv v, int port, const char *mount,
                           const char *username, gboolean tls, GError **error)
{
    static gsize initialized;
    if (g_once_init_enter(&initialized)) {
        shout_init();
        g_once_init_leave(&initialized, 1);
    }
    shout_t *client = shout_new();
    unsigned int format = g_str_equal(v[FORMAT], FORMAT_OGG) ? SHOUT_FORMAT_OGG :
                          format_is_matroska(v[FORMAT]) ? SHOUT_FORMAT_MATROSKA :
                          SHOUT_FORMAT_WEBM;
    /* Require direct TLS when requested. Never retry a failed handshake in cleartext. */
    if (!client || shout_set_tls(client, tls ? SHOUT_TLS_RFC2818 : SHOUT_TLS_DISABLED) ||
        shout_set_protocol(client, SHOUT_PROTOCOL_HTTP) ||
        shout_set_nonblocking(client, SHOUT_BLOCKING_NONE) ||
        shout_set_host(client, v[SERVER]) || shout_set_port(client, port) ||
        shout_set_mount(client, mount) || shout_set_user(client, username) ||
        shout_set_password(client, v[PASSWORD]) ||
        shout_set_content_format(client, format,
                                 SHOUT_USAGE_AUDIO | SHOUT_USAGE_VISUAL, NULL) ||
        shout_set_public(client, g_str_equal(v[PUBLIC], "yes")) ||
        shout_set_meta(client, SHOUT_META_NAME, v[STREAM_NAME]) ||
        shout_set_meta(client, SHOUT_META_DESCRIPTION, v[DESCRIPTION]) ||
        shout_set_meta(client, SHOUT_META_URL, v[URL]) ||
        shout_set_meta(client, SHOUT_META_GENRE, v[GENRE])) {
        if (client)
            shout_free(client);
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                            _("Could not configure Icecast. Check the format and TLS support in libshout."));
        return FALSE;
    }
    Icecast *ice = g_new0(Icecast, 1);
    ice->client = client;
    g_object_set_data_full(G_OBJECT(sink), "icecast-connection", ice, icecast_free);
    g_signal_connect(sink, "new-sample", G_CALLBACK(send_sample), ice);
    return TRUE;
}
