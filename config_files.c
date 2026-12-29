/* Copyright (C) 2006-2014 Rafael Diniz
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "config_files.h"
#include <glib/gi18n.h>
#include <string.h>

const char *const inputs[] = {
    "Test", INPUT_ALSA, INPUT_PULSE, INPUT_OSS, "DVB", "Firewire", "Blackmagic", NULL
};
const char *const formats[] = {
    FORMAT_OGG, FORMAT_VP8, FORMAT_AV1, FORMAT_AAC,
#ifdef HAVE_VVENC
    FORMAT_VVC,
#endif
    NULL
};
const char *const channels[] = { "2 - Stereo", "1 - Mono", NULL };

static const char *const keys[] = {
    "server", "port", "mountpoint", "pass", "localdump_enc", "localdump_raw",
    "streamname", "description", "url", "genre", "aquality", "vquality",
    "input", "streamingtype", "achannel", "asamplerate", "vfps", "vsize",
    "v4ldevice", "adevice", "public", "adddate", "reconnect", "showpreview",
    "username", "tls"
};
G_STATIC_ASSERT(G_N_ELEMENTS(keys) == N_FIELDS);

GStrv config_new(void)
{
    const char *defaults[] = {
        "", "8000", "live.ogv", "", "", "", "", "", "", "", "96", "1000",
        inputs[0], formats[0], channels[0], "48000", "30", "640x480",
        "/dev/video0", "default", "no", "0", "0", "1", "source", "0", NULL
    };
    G_STATIC_ASSERT(G_N_ELEMENTS(defaults) == N_FIELDS + 1);
    GStrv values = g_new0(char *, N_FIELDS + 1);
    for (int i = 0; i < N_FIELDS; i++)
        values[i] = g_strdup(defaults[i]);
    return values;
}

GStrv config_load(GFile *file, GError **error)
{
    g_autofree char *data = NULL;
    gsize length;
    if (!g_file_load_contents(file, NULL, &data, &length, NULL, error))
        return NULL;
    if (!g_utf8_validate(data, length, NULL)) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                            _("Configuration must be UTF-8 text."));
        return NULL;
    }

    g_auto(GStrv) values = config_new();
    g_auto(GStrv) lines = g_strsplit_set(data, "\r\n", -1);
    gboolean found = FALSE;
    for (char **line = lines; *line; line++) {
        if (!**line || **line == '#')
            continue;
        char *sep = strchr(*line, '=');
        if (!sep) {
            g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                                _("Expected a key=value line."));
            return NULL;
        }
        *sep = '\0';
        for (int i = 0; i < N_FIELDS; i++) {
            if (g_str_equal(*line, keys[i])) {
                g_free(values[i]);
                values[i] = g_strdup(sep + 1);
                found = TRUE;
                break;
            }
        }
    }

    /* Old Portuguese profiles stored translated values. */
    if (g_str_equal(values[PUBLIC], "sim") || g_str_equal(values[PUBLIC], "nao") ||
        g_str_equal(values[PUBLIC], "não")) {
        gboolean yes = g_str_equal(values[PUBLIC], "sim");
        g_free(values[PUBLIC]);
        values[PUBLIC] = g_strdup(yes ? "yes" : "no");
    }
    if (!g_str_equal(values[USE_TLS], "0") && !g_str_equal(values[USE_TLS], "1")) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                            _("Invalid TLS setting. Use 1 for TLS or 0 for plain HTTP."));
        return NULL;
    }
#ifndef HAVE_VVENC
    if (g_str_equal(values[FORMAT], FORMAT_VVC)) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
                            _("VVenC is unavailable in this build."));
        return NULL;
    }
#endif
    if (!found || !g_strv_contains(inputs, values[INPUT]) ||
        !g_strv_contains(formats, values[FORMAT]) ||
        !g_strv_contains(channels, values[CHANNELS])) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                            _("Unsupported Theorur configuration."));
        return NULL;
    }
    return g_steal_pointer(&values);
}

gboolean config_save(GStrv values, GFile *file, GError **error)
{
    g_autoptr(GString) data = g_string_new(NULL);
    for (int i = 0; i < N_FIELDS; i++) {
        if (strpbrk(values[i], "\r\n")) {
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                        _("Line break in field %s."), keys[i]);
            return FALSE;
        }
        g_string_append_printf(data, "%s=%s\n", keys[i], values[i]);
    }
    return g_file_replace_contents(file, data->str, data->len, NULL, FALSE,
                                   G_FILE_CREATE_PRIVATE | G_FILE_CREATE_REPLACE_DESTINATION,
                                   NULL, NULL, error);
}
