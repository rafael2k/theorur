/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "vvc.h"
#ifdef HAVE_VVENC
#include <gst/video/gstvideoencoder.h>
#include <vvenc/vvenc.h>

#if G_BYTE_ORDER == G_LITTLE_ENDIAN
#define VVC_RAW_FORMAT "I420_10LE"
#else
#define VVC_RAW_FORMAT "I420_10BE"
#endif

/* Internal GStreamer element. VVenC consumes planar 10-bit samples and
 * returns Annex B access units in decoding order, potentially many input
 * frames later. Keep the original timestamps on the queued codec frames. */
typedef struct {
    GstVideoEncoder parent;
    GstVideoInfo info;
    vvencEncoder *encoder;
    vvencAccessUnit *unit;
} VvcEncoder;

typedef GstVideoEncoderClass VvcEncoderClass;
G_DEFINE_TYPE(VvcEncoder, vvc_encoder, GST_TYPE_VIDEO_ENCODER)

static gboolean stop(GstVideoEncoder *base)
{
    VvcEncoder *self = (VvcEncoder *)base;
    if (self->encoder)
        vvenc_encoder_close(self->encoder);
    if (self->unit)
        vvenc_accessUnit_free(self->unit, true);
    self->encoder = NULL;
    self->unit = NULL;
    return TRUE;
}

static gboolean set_format(GstVideoEncoder *base, GstVideoCodecState *state)
{
    VvcEncoder *self = (VvcEncoder *)base;
    stop(base);
    self->info = state->info;
    int w = self->info.width, h = self->info.height;
    int n = self->info.fps_n, d = self->info.fps_d;
    int bitrate = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(base), "bitrate"));
    vvenc_config config;
    if (vvenc_init_default(&config, w, h, (n + d / 2) / d, bitrate,
                           VVENC_AUTO_QP, VVENC_FASTER) != VVENC_OK)
        return FALSE;
    config.m_FrameRate = n;
    config.m_FrameScale = d;
    config.m_TicksPerSecond = -1; /* one tick per frame */
    config.m_inputBitDepth[0] = config.m_inputBitDepth[1] = 10;
    config.m_RCNumPasses = 1;
    config.m_GOPSize = 16;
    config.m_DecodingRefreshType = VVENC_DRT_IDR_NO_RADL;
    config.m_verbosity = VVENC_ERROR;
    self->encoder = vvenc_encoder_create();
    if (!self->encoder || vvenc_encoder_open(self->encoder, &config) != VVENC_OK) {
        GST_ELEMENT_ERROR(base, LIBRARY, INIT, ("Cannot start VVenC: %s",
            self->encoder ? vvenc_get_last_error(self->encoder) : "allocation failed"), (NULL));
        return FALSE;
    }
    self->unit = vvenc_accessUnit_alloc();
    if (!self->unit)
        return FALSE;
    vvenc_accessUnit_alloc_payload(self->unit, w * h * 3 + 65536);
    if (!self->unit->payload)
        return FALSE;

    GstCaps *caps = gst_caps_from_string("video/x-h266,stream-format=byte-stream,alignment=au");
    GstVideoCodecState *output = gst_video_encoder_set_output_state(base, caps, state);
    gst_video_codec_state_unref(output);
    /* Allow negative decoding times at the start of a reordered sequence. */
    gst_video_encoder_set_min_pts(base, 3600 * GST_SECOND);
    GstClockTime latency = gst_util_uint64_scale(3 * config.m_GOPSize, GST_SECOND * d, n);
    gst_video_encoder_set_latency(base, latency, GST_CLOCK_TIME_NONE);
    return TRUE;
}

static GstFlowReturn encode(VvcEncoder *self, vvencYUVBuffer *image, bool *done)
{
    GstVideoEncoder *base = GST_VIDEO_ENCODER(self);
    vvencAccessUnit *unit = self->unit;
    vvenc_accessUnit_reset(unit);
    if (vvenc_encode(self->encoder, image, unit, done) != VVENC_OK) {
        GST_ELEMENT_ERROR(base, STREAM, ENCODE, ("VVenC: %s", vvenc_get_last_error(self->encoder)), (NULL));
        return GST_FLOW_ERROR;
    }
    if (!unit->payloadUsedSize)
        return GST_FLOW_OK;
    GstVideoCodecFrame *frame = gst_video_encoder_get_frame(base, unit->cts);
    if (!frame) {
        GST_ELEMENT_ERROR(base, STREAM, ENCODE, ("VVenC returned an unknown frame"), (NULL));
        return GST_FLOW_ERROR;
    }
    if (unit->rap)
        GST_VIDEO_CODEC_FRAME_SET_SYNC_POINT(frame);
    if (unit->dtsValid) {
        gint64 offset = unit->dts - unit->cts;
        GstClockTime delta = gst_util_uint64_scale(ABS(offset), GST_SECOND * self->info.fps_d,
                                                   self->info.fps_n);
        frame->dts = offset < 0 ? frame->pts - delta : frame->pts + delta;
    }
    frame->output_buffer = gst_buffer_new_memdup(unit->payload, unit->payloadUsedSize);
    return gst_video_encoder_finish_frame(base, frame);
}

static GstFlowReturn handle_frame(GstVideoEncoder *base, GstVideoCodecFrame *frame)
{
    VvcEncoder *self = (VvcEncoder *)base;
    GstVideoFrame mapped;
    if (!gst_video_frame_map(&mapped, &self->info, frame->input_buffer, GST_MAP_READ)) {
        gst_video_codec_frame_unref(frame);
        return GST_FLOW_ERROR;
    }
    vvencYUVBuffer image;
    vvenc_YUVBuffer_default(&image);
    for (int i = 0; i < 3; i++) {
        image.planes[i].ptr = GST_VIDEO_FRAME_PLANE_DATA(&mapped, i);
        image.planes[i].stride = GST_VIDEO_FRAME_PLANE_STRIDE(&mapped, i) / 2;
        image.planes[i].width = GST_VIDEO_FRAME_COMP_WIDTH(&mapped, i);
        image.planes[i].height = GST_VIDEO_FRAME_COMP_HEIGHT(&mapped, i);
    }
    image.sequenceNumber = image.cts = frame->system_frame_number;
    image.ctsValid = true;
    bool done = false;
    GstFlowReturn result = encode(self, &image, &done);
    gst_video_frame_unmap(&mapped);
    gst_video_codec_frame_unref(frame);
    return result;
}

static GstFlowReturn finish(GstVideoEncoder *base)
{
    VvcEncoder *self = (VvcEncoder *)base;
    bool done = false;
    GstFlowReturn result = GST_FLOW_OK;
    while (self->encoder && !done && result == GST_FLOW_OK)
        result = encode(self, NULL, &done);
    return result;
}

static void vvc_encoder_init(VvcEncoder *self G_GNUC_UNUSED) {}

static void vvc_encoder_class_init(VvcEncoderClass *klass)
{
    GstElementClass *element = GST_ELEMENT_CLASS(klass);
    gst_element_class_set_static_metadata(element, "Theorur VVenC", "Codec/Encoder/Video",
                                          "Encode H.266 video", "Theorur");
    static GstStaticPadTemplate sink = GST_STATIC_PAD_TEMPLATE("sink", GST_PAD_SINK, GST_PAD_ALWAYS,
        GST_STATIC_CAPS("video/x-raw,format=" VVC_RAW_FORMAT));
    static GstStaticPadTemplate src = GST_STATIC_PAD_TEMPLATE("src", GST_PAD_SRC, GST_PAD_ALWAYS,
        GST_STATIC_CAPS("video/x-h266,stream-format=byte-stream,alignment=au"));
    gst_element_class_add_static_pad_template(element, &sink);
    gst_element_class_add_static_pad_template(element, &src);
    klass->set_format = set_format;
    klass->handle_frame = handle_frame;
    klass->finish = finish;
    klass->stop = stop;
}

gboolean vvc_register(void)
{
    static gsize result;
    if (g_once_init_enter(&result)) {
        gboolean ok = gst_element_register(NULL, "theorurvvenc", GST_RANK_NONE, vvc_encoder_get_type());
        g_once_init_leave(&result, ok ? 1 : 2);
    }
    return result == 1;
}
#else
gboolean vvc_register(void)
{
    return FALSE;
}
#endif
