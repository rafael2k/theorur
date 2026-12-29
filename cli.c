/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "devices.h"
#include "stream.h"
#include <glib/gi18n.h>
#include <glib-unix.h>
#include <locale.h>
#include <signal.h>
#include <string.h>

typedef struct {
    GMainLoop *loop;
    Stream stream;
    guint timer;
    gboolean success;
} Console;

static void status(gpointer data G_GNUC_UNUSED, const char *message)
{
    g_printerr("%s\n", message);
}

static void done(gpointer data, gboolean success)
{
    Console *console = data;
    console->success = success;
    g_main_loop_quit(console->loop);
}

static gboolean interrupt(gpointer data)
{
    stream_stop(data);
    return G_SOURCE_CONTINUE;
}

static gboolean duration_elapsed(gpointer data)
{
    Console *console = data;
    console->timer = 0;
    stream_stop(&console->stream);
    return G_SOURCE_REMOVE;
}

static int run(GStrv values, guint seconds)
{
    g_autoptr(GMainLoop) loop = g_main_loop_new(NULL, FALSE);
    Console console = {
        .loop = loop,
        .stream = { .report = status, .done = done, .data = &console }
    };
    guint sigint = g_unix_signal_add(SIGINT, interrupt, &console.stream);
    guint sigterm = g_unix_signal_add(SIGTERM, interrupt, &console.stream);
    if (seconds)
        console.timer = g_timeout_add(seconds * 1000, duration_elapsed, &console);
    stream_start(&console.stream, values);
    if (stream_active(&console.stream))
        g_main_loop_run(loop);
    g_clear_handle_id(&console.timer, g_source_remove);
    g_source_remove(sigint);
    g_source_remove(sigterm);
    return console.success ? 0 : 1;
}

static void list_devices(void)
{
    const char *const labels[] = {
        [DEVICE_VIDEO] = "v4l2", [DEVICE_ALSA] = "alsa",
        [DEVICE_PULSE] = "pulse", [DEVICE_OSS] = "oss"
    };
    for (guint i = 0; i < G_N_ELEMENTS(labels); i++) {
        g_autoptr(GHashTable) devices = capture_devices(i);
        g_autoptr(GList) ids = g_list_sort(g_hash_table_get_keys(devices), (GCompareFunc)g_strcmp0);
        g_print("%s\n", labels[i]);
        for (GList *p = ids; p; p = p->next)
            g_print("  %s\t%s\n", (char *)p->data, (char *)g_hash_table_lookup(devices, p->data));
    }
}

static void set_field(GStrv values, Field field, const char *value)
{
    g_free(values[field]);
    values[field] = g_strdup(value);
}

static gboolean select_choice(GStrv values, Field field, const char *option,
                              const char *const names[], const char *const choices[])
{
    for (int i = 0; names[i] && choices[i]; i++) {
        if (!g_ascii_strcasecmp(values[field], names[i]) ||
            !g_ascii_strcasecmp(values[field], choices[i])) {
            set_field(values, field, choices[i]);
            return TRUE;
        }
    }
    g_printerr("Invalid --%s. See --help for choices.\n", option);
    return FALSE;
}

static gboolean read_password(GStrv values, const char *path, GError **error)
{
    g_autofree char *password = NULL;
    gsize length;
    if (!g_file_get_contents(path, &password, &length, error))
        return FALSE;
    if (length && password[length - 1] == '\n') {
        password[--length] = '\0';
        if (length && password[length - 1] == '\r')
            password[--length] = '\0';
    }
    if (!g_utf8_validate(password, length, NULL) || strpbrk(password, "\r\n")) {
        g_set_error_literal(error, G_OPTION_ERROR, G_OPTION_ERROR_BAD_VALUE,
                            "The password file must contain one line of UTF-8 text.");
        return FALSE;
    }
    set_field(values, PASSWORD, password);
    return TRUE;
}

static int command_line(int argc, char **argv, char **options)
{
    g_autofree char *config = NULL, *duration = NULL, *password_file = NULL;
    gboolean version = FALSE, list = FALSE, preview = FALSE, local = FALSE;
    gboolean tls = FALSE, timestamp = FALSE, publish = FALSE;
    gboolean reconnect = -1;
    GOptionEntry entries[] = {
        { "version", 'V', 0, G_OPTION_ARG_NONE, &version, "Show version", NULL },
        { "config", 'c', 0, G_OPTION_ARG_FILENAME, &config, "Load a Theorur profile", "FILE" },
        { "list-devices", 'l', 0, G_OPTION_ARG_NONE, &list, "List capture device IDs", NULL },
        { "input", 'i', 0, G_OPTION_ARG_STRING, &options[INPUT], "test (default), pulse, alsa, oss, dvb, firewire or blackmagic", "TYPE" },
        { "video-device", 0, 0, G_OPTION_ARG_STRING, &options[VIDEO_DEVICE], "V4L2 camera", "PATH" },
        { "audio-device", 0, 0, G_OPTION_ARG_STRING, &options[AUDIO_DEVICE], "Audio source for the selected backend", "ID" },
        { "size", 0, 0, G_OPTION_ARG_STRING, &options[SIZE], "Video dimensions", "WIDTHxHEIGHT" },
        { "fps", 0, 0, G_OPTION_ARG_STRING, &options[FPS], "Frame rate, e.g. 25 or 30000/1001", "RATE" },
        { "channels", 0, 0, G_OPTION_ARG_STRING, &options[CHANNELS], "1 (mono) or 2 (stereo)", "N" },
        { "sample-rate", 0, 0, G_OPTION_ARG_STRING, &options[SAMPLE_RATE], "Audio sample rate", "HZ" },
        { "audio-bitrate", 0, 0, G_OPTION_ARG_STRING, &options[AUDIO_BITRATE], "Audio bitrate", "KBIT/S" },
        { "video-bitrate", 0, 0, G_OPTION_ARG_STRING, &options[VIDEO_BITRATE], "Video bitrate", "KBIT/S" },
        { "format", 'f', 0, G_OPTION_ARG_STRING, &options[FORMAT], "ogg, webm, av1, av1-aac or vvc (see below)", "FORMAT" },
        { "record", 'o', 0, G_OPTION_ARG_FILENAME, &options[ENCODED_FILE], "Save encoded audio and video", "FILE" },
        { "raw", 0, 0, G_OPTION_ARG_FILENAME, &options[RAW_FILE], "Save raw I420 video", "FILE" },
        { "timestamp", 0, 0, G_OPTION_ARG_NONE, &timestamp, "Add date and time to filenames", NULL },
        { "preview", 0, 0, G_OPTION_ARG_NONE, &preview, "Show video in a window (off by default)", NULL },
        { "duration", 'd', 0, G_OPTION_ARG_STRING, &duration, "Stop automatically after this many seconds", "SEC" },
        { "local", 0, 0, G_OPTION_ARG_NONE, &local, "Disable Icecast for a saved profile", NULL },
        { "server", 's', 0, G_OPTION_ARG_STRING, &options[SERVER], "Icecast hostname", "HOST" },
        { "port", 'p', 0, G_OPTION_ARG_STRING, &options[PORT], "Icecast source port", "PORT" },
        { "mount", 'm', 0, G_OPTION_ARG_STRING, &options[MOUNTPOINT], "Icecast mount point", "PATH" },
        { "username", 'u', 0, G_OPTION_ARG_STRING, &options[USERNAME], "Icecast username (default source)", "USER" },
        { "password-file", 0, 0, G_OPTION_ARG_FILENAME, &password_file, "Read the source password from a file", "FILE" },
        { "tls", 0, 0, G_OPTION_ARG_NONE, &tls, "Connect to Icecast over HTTPS", NULL },
        { "reconnect", 0, 0, G_OPTION_ARG_NONE, &reconnect, "Retry after a streaming error", NULL },
        { "no-reconnect", 0, G_OPTION_FLAG_REVERSE, G_OPTION_ARG_NONE, &reconnect, "Disable automatic retries", NULL },
        { "name", 0, 0, G_OPTION_ARG_STRING, &options[STREAM_NAME], "Stream name", "TEXT" },
        { "description", 0, 0, G_OPTION_ARG_STRING, &options[DESCRIPTION], "Stream description", "TEXT" },
        { "genre", 0, 0, G_OPTION_ARG_STRING, &options[GENRE], "Stream genre", "TEXT" },
        { "url", 0, 0, G_OPTION_ARG_STRING, &options[URL], "Stream website", "URL" },
        { "public", 0, 0, G_OPTION_ARG_NONE, &publish, "Request a public directory listing", NULL },
        { NULL }
    };

    g_autoptr(GOptionContext) context = g_option_context_new("[PROFILE]");
    g_option_context_set_summary(context, "Record locally or stream to Icecast. Options override the profile.");
    g_option_context_set_description(context,
        "Formats: ogg = Theora/Vorbis, webm = VP8/Vorbis, av1 = WebM/AV1/Opus,\n"
        "av1-aac = Matroska/AV1/AAC, vvc = Matroska/VVC/AAC "
#ifdef HAVE_VVENC
        "(enabled).\n"
#else
        "(disabled in this build).\n"
#endif
        "Example: theorur-cli --input test --record demo.ogv --duration 10\n"
        "Press Ctrl+C to finish recording and exit.");
    g_option_context_add_main_entries(context, entries, NULL);
    g_autoptr(GError) error = NULL;
    if (!g_option_context_parse(context, &argc, &argv, &error)) {
        g_printerr("%s\n", error->message);
        return 2;
    }
    if (version) {
        g_print("theorur-cli %s\n", VERSION);
        return 0;
    }
    if (argc > 2 || (argc == 2 && config) || (local && options[SERVER])) {
        g_printerr("Specify at most one profile and only one of --local and --server.\n");
        return 2;
    }
    if (list) {
        gst_init(NULL, NULL);
        list_devices();
        return 0;
    }
    guint64 seconds = 0;
    if (duration && !g_ascii_string_to_unsigned(duration, 10, 1, G_MAXUINT / 1000, &seconds, NULL)) {
        g_printerr("--duration requires a positive whole number of seconds (maximum %u).\n", G_MAXUINT / 1000);
        return 2;
    }

    g_auto(GStrv) values = NULL;
    if (config || argc == 2) {
        g_autoptr(GFile) file = g_file_new_for_path(config ? config : argv[1]);
        values = config_load(file, &error);
        if (!values) {
            g_printerr("%s\n", error->message);
            return 1;
        }
    } else {
        values = config_new();
    }
#ifndef HAVE_VVENC
    if (options[FORMAT] && (!g_ascii_strcasecmp(options[FORMAT], "vvc") ||
                            !g_ascii_strcasecmp(options[FORMAT], FORMAT_VVC))) {
        g_printerr("%s\n", _("VVenC is unavailable in this build."));
        return 2;
    }
#endif
    g_autofree char *original_input = g_strdup(values[INPUT]);
    for (int i = 0; i < N_FIELDS; i++)
        if (options[i])
            set_field(values, i, options[i]);
    const char *const sources[] = { "test", "alsa", "pulse", "oss", "dvb", "firewire", "blackmagic", NULL };
    const char *const containers[] = { "ogg", "webm", "av1", "av1-aac", "vvc", NULL };
    const char *const counts[] = { "2", "1", NULL };
    if (!select_choice(values, INPUT, "input", sources, inputs) ||
        !select_choice(values, FORMAT, "format", containers, formats) ||
        !select_choice(values, CHANNELS, "channels", counts, channels))
        return 2;
    if ((options[VIDEO_DEVICE] || options[AUDIO_DEVICE]) && !g_str_has_prefix(values[INPUT], "V4L2")) {
        g_printerr("Device options require --input pulse, alsa or oss.\n");
        return 2;
    }
    if (!g_str_equal(original_input, values[INPUT]) && !options[AUDIO_DEVICE])
        set_field(values, AUDIO_DEVICE, "default");
    set_field(values, PREVIEW, preview ? "1" : "0");
    if (!config && argc == 1 && !options[MOUNTPOINT] && !g_str_equal(values[FORMAT], FORMAT_OGG))
        set_field(values, MOUNTPOINT, format_is_matroska(values[FORMAT]) ?
                  "live.mkv" : "live.webm");
    if (local)
        set_field(values, SERVER, "");
    if (tls)
        set_field(values, USE_TLS, "1");
    if (publish)
        set_field(values, PUBLIC, "yes");
    if (timestamp)
        set_field(values, ADD_DATE, "1");
    if (reconnect != -1)
        set_field(values, RECONNECT, reconnect ? "1" : "0");
    if (!*values[SERVER] && !*values[ENCODED_FILE] && !*values[RAW_FILE] && !preview) {
        g_printerr("Choose --record, --raw, --server or --preview. See --help for examples.\n");
        return 2;
    }
    if (password_file && !read_password(values, password_file, &error)) {
        g_printerr("%s\n", error->message);
        return 1;
    }
    gst_init(NULL, NULL);
    return run(g_steal_pointer(&values), seconds);
}

int main(int argc, char **argv)
{
    setlocale(LC_ALL, "");
    bindtextdomain("theorur", LOCALEDIR);
    bind_textdomain_codeset("theorur", "UTF-8");
    textdomain("theorur");
    char *options[N_FIELDS] = {0};
    int result = command_line(argc, argv, options);
    for (int i = 0; i < N_FIELDS; i++)
        g_free(options[i]);
    return result;
}
