/* Copyright (C) 2006-2014 Rafael Diniz
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "pipeline.h"
#include "icecast.h"
#include "vvc.h"
#include <glib/gi18n.h>
#include <glib/gstdio.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include <vorbis/vorbisenc.h>

static gboolean number(const char *text, int min, int max, int *out)
{
    guint64 value;
    if (!g_ascii_string_to_unsigned(text, 10, min, max, &value, NULL))
        return FALSE;
    *out = value;
    return TRUE;
}

/* vorbisenc accepts a wide range of bitrates as a property, but libvorbis
 * can only initialize some combinations of bitrate, rate and channels. */
gboolean audio_rate_supported(const char *format, int channels_count, int rate, int kbps)
{
    if (g_str_equal(format, FORMAT_AV1))
        return rate == 8000 || rate == 12000 || rate == 16000 || rate == 24000 || rate == 48000;

    if (format_is_matroska(format))
        return rate == 64000 || rate == 88200 || rate == 96000 ||
               rate == 8000 || rate == 11025 || rate == 12000 || rate == 16000 ||
               rate == 22050 || rate == 24000 || rate == 32000 || rate == 44100 || rate == 48000;

    vorbis_info info;
    vorbis_info_init(&info);
    int status = vorbis_encode_setup_managed(&info, channels_count, rate, -1, kbps * 1000, -1);
    vorbis_info_clear(&info);
    return status == 0;
}

const int sample_rates[] = { 48000, 44100, 32000, 24000, 22050, 16000, 12000, 11025, 8000, 0 };

static gboolean validate_audio(const char *format, int count, int rate, int kbps, GError **error)
{
    if (audio_rate_supported(format, count, rate, kbps))
        return TRUE;
    if (g_str_equal(format, FORMAT_AV1)) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                            _("Opus requires 8000, 12000, 16000, 24000 or 48000 Hz."));
        return FALSE;
    }

    if (format_is_matroska(format)) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                            _("Unsupported AAC sample rate. Try 48000 Hz."));
        return FALSE;
    }
    for (guint i = 0; sample_rates[i]; i++) {
        if (audio_rate_supported(format, count, sample_rates[i], kbps)) {
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                        _("Vorbis cannot encode %d kbit/s at %d Hz with these channels. "
                          "Try %d Hz."), kbps, rate, sample_rates[i]);
            return FALSE;
        }
    }
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                _("Unsupported Vorbis settings. Try 96 kbit/s at 48000 Hz."));
    return FALSE;
}

static void close_output(gpointer data)
{
    close(GPOINTER_TO_INT(data) - 1);
}

/* Reserve a new file for each recording. Reconnecting must never truncate
 * footage from an earlier connection. The sink borrows the descriptor. */
static gboolean set_output(GstElement *pipeline, const char *name,
                           const char *path, const char *stamp, GError **error)
{
    if (!*path)
        return TRUE;
    const char *base = strrchr(path, '/');
    const char *dot = strrchr(base ? base + 1 : path, '.');
    if (!dot)
        dot = path + strlen(path);
    g_autofree char *stem = g_strndup(path, dot - path);
    g_autofree char *filename = g_strconcat(stem, stamp, dot, NULL);
    int fd = g_open(filename, O_CREAT | O_EXCL | O_WRONLY, 0600);
    if (fd < 0) {
        int saved = errno;
        g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(saved),
                    "%s — %s", filename, g_strerror(saved));
        return FALSE;
    }
    g_autoptr(GstElement) sink = gst_bin_get_by_name(GST_BIN(pipeline), name);
    g_object_set(sink, "fd", fd, NULL);
    g_object_set_data_full(G_OBJECT(sink), "recording", GINT_TO_POINTER(fd + 1), close_output);
    return TRUE;
}

GstElement *pipeline_new(GStrv v, GError **error)
{
    int width, height, fps, denominator = 1, rate, audio, video, port = 0;
    g_auto(GStrv) size = g_strsplit(v[SIZE], "x", 2);
    g_auto(GStrv) speed = g_strsplit(v[FPS], "/", 2);
    gboolean stream = *v[SERVER] != '\0';
    gboolean tls = g_str_equal(v[USE_TLS], "1");
    gboolean preview = g_str_equal(v[PREVIEW], "1");
    gboolean opus = g_str_equal(v[FORMAT], FORMAT_AV1);
    gboolean vvc = g_str_equal(v[FORMAT], FORMAT_VVC);
    gboolean mkv = format_is_matroska(v[FORMAT]);
    gboolean vp8 = g_str_equal(v[FORMAT], FORMAT_VP8);
    const char *mount = v[MOUNTPOINT] + strspn(v[MOUNTPOINT], " /");
    if (stream && (!number(v[PORT], 1, 65535, &port) || !*mount)) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                            _("Enter a port from 1 to 65535 and a mount point."));
        return NULL;
    }
    if (!stream && !*v[ENCODED_FILE] && !*v[RAW_FILE] && !preview) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                            _("Choose a server, a recording file or a preview."));
        return NULL;
    }
    if (!size[0] || !size[1] || !number(size[0], 16, 8192, &width) ||
        !number(size[1], 16, 8192, &height) || !speed[0] ||
        !number(speed[0], 1, 1000000, &fps) ||
        (speed[1] && !number(speed[1], 1, 1000000, &denominator)) ||
        fps > 240 * denominator || !number(v[SAMPLE_RATE], 8000, 96000, &rate) ||
        !number(v[AUDIO_BITRATE], 8, 250, &audio) ||
        !number(v[VIDEO_BITRATE], 1, 100000, &video) ||
        !g_strv_contains(channels, v[CHANNELS]) || !g_strv_contains(formats, v[FORMAT])) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                            _("Check the video size, frame rate, audio settings and bitrates."));
        return NULL;
    }

    if (!validate_audio(v[FORMAT], v[CHANNELS][0] - '0', rate, audio, error))
        return NULL;

    if (vvc && (width % 2 || height % 2 || width < 64 || height < 64 || fps < denominator)) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                            _("VVC requires even dimensions of at least 64x64 and at least 1 fps."));
        return NULL;
    }
    if (vvc && !vvc_register()) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
                            _("VVenC is unavailable in this build."));
        return NULL;
    }

    /* Only constant fragments and validated integers enter the launch grammar.
     * Text from the profile is assigned to element properties below. */
    const char *camera, *mic;
    if (g_str_equal(v[INPUT], "Test")) {
        camera = "videotestsrc name=testvideo is-live=true pattern=ball";
        mic = "audiotestsrc name=testaudio is-live=true wave=ticks";
    } else if (g_str_equal(v[INPUT], INPUT_ALSA) || g_str_equal(v[INPUT], INPUT_PULSE) ||
               g_str_equal(v[INPUT], INPUT_OSS)) {
        camera = "v4l2src name=camera";
        if (g_str_equal(v[INPUT], INPUT_OSS)) {
            g_autoptr(GstElementFactory) oss4 = gst_element_factory_find("oss4src");
            mic = oss4 && g_str_has_prefix(v[AUDIO_DEVICE], "/dev/oss/")
                ? "oss4src name=mic" : "osssrc name=mic";
        } else {
            mic = g_str_equal(v[INPUT], INPUT_ALSA) ? "alsasrc name=mic" : "pulsesrc name=mic";
        }
    } else if (g_str_equal(v[INPUT], "DVB")) {
        camera = "filesrc location=/tmp/fifo.ts ! tsdemux name=ts ts. ! queue ! h264parse ! avdec_h264";
        mic = "ts. ! queue ! avdec_aac_latm";
    } else if (g_str_equal(v[INPUT], "Firewire")) {
        camera = "dv1394src ! dvdemux name=dv dv. ! queue ! dvdec";
        mic = "dv.";
    } else if (g_str_equal(v[INPUT], "Blackmagic")) {
        camera = "decklinkvideosrc";
        mic = "decklinkaudiosrc";
    } else {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, _("Unknown input."));
        return NULL;
    }

    g_autoptr(GString) spec = g_string_new(camera);
    g_string_append_printf(spec,
        " ! queue ! videoconvert ! videoscale ! videorate ! "
        "video/x-raw,format=I420,width=%d,height=%d,framerate=%d/%d ! ",
        width, height, fps, denominator);
    if (preview)
        g_string_append(spec, "tee name=screen ! queue leaky=downstream ! videoconvert ! "
                              "autovideosink screen. ! queue ! ");
    if (*v[RAW_FILE])
        g_string_append(spec, "tee name=frames ! queue ! fdsink name=raw frames. ! queue ! ");
    /* av1enc and theoraenc take kbit/s, vp8enc takes bit/s. */
    if (vvc)
        g_string_append(spec, "videoconvert ! theorurvvenc name=vvc ! h266parse ! ");
    else if (opus || g_str_equal(v[FORMAT], FORMAT_AAC))
        g_string_append_printf(spec, "av1enc usage-profile=realtime cpu-used=8 threads=4 "
                                    "lag-in-frames=0 target-bitrate=%d ! ", video);
    else if (vp8)
        g_string_append_printf(spec, "vp8enc deadline=1 target-bitrate=%d ! ", video * 1000);
    else
        g_string_append_printf(spec, "theoraenc bitrate=%d ! ", video);
    g_string_append(spec, mkv ? "queue ! matroskamux streamable=true name=mux " :
                          (vp8 || opus) ? "queue ! webmmux streamable=true name=mux " :
                                 "queue ! oggmux name=mux ");
    /* Buffer audio through VVenC lookahead and frame reordering. */
    const char *audio_queue = vvc
        ? "queue max-size-time=0 max-size-bytes=0 max-size-buffers=4096" : "queue";
    g_string_append_printf(spec,
        "%s ! queue ! audioconvert ! audioresample ! audio/x-raw,channels=%c,rate=%d "
        "! %s bitrate=%d ! %s ! mux. mux. ! queue ! ",
        mic, v[CHANNELS][0], rate,
        mkv ? "voaacenc" : opus ? "opusenc" : "vorbisenc", audio * 1000, audio_queue);
    if (*v[ENCODED_FILE])
        g_string_append(spec, "tee name=copy ! queue ! fdsink name=encoded copy. ! queue ! ");
    if (!stream)
        g_string_append(spec, "fakesink");
    else if (tls || mkv)
        g_string_append(spec, "appsink name=icecast emit-signals=true sync=true enable-last-sample=false");
    else
        g_string_append(spec, "shout2send name=icecast timeout=4000");

    g_autoptr(GstElement) pipeline = gst_parse_launch_full(
        spec->str, NULL, GST_PARSE_FLAG_FATAL_ERRORS, error);
    if (!pipeline) {
        if (error && g_error_matches(*error, GST_PARSE_ERROR, GST_PARSE_ERROR_NO_SUCH_ELEMENT))
            g_prefix_error(error, _("Missing GStreamer plugin for %s: "), v[FORMAT]);
        return NULL;
    }
    if (vvc) {
        g_autoptr(GstElement) encoder = gst_bin_get_by_name(GST_BIN(pipeline), "vvc");
        g_object_set_data(G_OBJECT(encoder), "bitrate", GINT_TO_POINTER(video * 1000));
    }
    g_autoptr(GstElement) source = gst_bin_get_by_name(GST_BIN(pipeline), "camera");
    if (source) {
        g_autoptr(GstElement) sound = gst_bin_get_by_name(GST_BIN(pipeline), "mic");
        g_object_set(source, "device", v[VIDEO_DEVICE], NULL);
        if (*v[AUDIO_DEVICE] && !g_str_equal(v[AUDIO_DEVICE], "default"))
            g_object_set(sound, "device", v[AUDIO_DEVICE], NULL);
    }
    if (stream) {
        g_autoptr(GstElement) sink = gst_bin_get_by_name(GST_BIN(pipeline), "icecast");
        g_autofree char *path = g_strconcat("/", mount, NULL);
        const char *username = *v[USERNAME] ? v[USERNAME] : "source";
        if (tls || mkv) {
            if (!icecast_configure(sink, v, port, path, username, tls, error))
                return NULL;
        } else {
            g_object_set(sink, "ip", v[SERVER], "port", port, "mount", path,
                         "username", username, "password", v[PASSWORD],
                         "streamname", v[STREAM_NAME], "description", v[DESCRIPTION],
                         "url", v[URL], "genre", v[GENRE],
                         "public", g_str_equal(v[PUBLIC], "yes"), NULL);
        }
    }
    g_autoptr(GDateTime) now = g_date_time_new_now_local();
    g_autofree char *stamp = g_str_equal(v[ADD_DATE], "1") || g_str_equal(v[RECONNECT], "1")
        ? g_date_time_format(now, "-%Y.%m.%d-%H.%M.%S") : g_strdup("");
    if (!set_output(pipeline, "encoded", v[ENCODED_FILE], stamp, error) ||
        !set_output(pipeline, "raw", v[RAW_FILE], stamp, error))
        return NULL;
    return g_steal_pointer(&pipeline);
}
