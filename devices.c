/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "devices.h"
#include <gst/gst.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#ifdef HAVE_SYS_SOUNDCARD_H
#include <sys/soundcard.h>
#endif

#ifdef HAVE_ALSA
#include <alsa/asoundlib.h>

/* Include named PCMs such as "pulse" even on machines without ALSA cards. */
static void alsa_devices(GHashTable *devices)
{
    void **hints;
    if (snd_device_name_hint(-1, "pcm", &hints) < 0)
        return;
    for (void **hint = hints; *hint; hint++) {
        g_autofree char *direction = snd_device_name_get_hint(*hint, "IOID");
        if (direction && !g_str_equal(direction, "Input"))
            continue;
        g_autofree char *id = snd_device_name_get_hint(*hint, "NAME");
        if (!id || !*id || g_hash_table_contains(devices, id))
            continue;
        g_autofree char *name = snd_device_name_get_hint(*hint, "DESC");
        if (name)
            g_strdelimit(name, "\n", ' ');
        g_hash_table_insert(devices, g_strdup(id), g_utf8_make_valid(name ? name : id, -1));
    }
    snd_device_name_free_hint(hints);
}
#endif

/* The GStreamer OSS provider may only know about legacy /dev/dsp nodes.
 * Ask OSS4 for enabled capture and duplex devices without opening a stream. */
static void oss_devices(GHashTable *devices)
{
#if defined(SNDCTL_SYSINFO) && defined(SNDCTL_AUDIOINFO) && defined(PCM_CAP_INPUT)
    int mixer = open("/dev/mixer", O_RDONLY);
    if (mixer < 0)
        return;
    oss_sysinfo system_info = {0};
    if (ioctl(mixer, SNDCTL_SYSINFO, &system_info) == 0) {
        for (int i = 0; i < system_info.numaudios; i++) {
            oss_audioinfo info = { .dev = i };
            if (ioctl(mixer, SNDCTL_AUDIOINFO, &info) == 0 && info.enabled &&
                (info.caps & PCM_CAP_INPUT) && *info.devnode)
                g_hash_table_insert(devices, g_strdup(info.devnode),
                                    g_utf8_make_valid(info.name, -1));
        }
    }
    close(mixer);
#else
    (void)devices;
#endif
}

GHashTable *capture_devices(DeviceType type)
{
    static const char *const providers[] = {
        [DEVICE_VIDEO] = "v4l2deviceprovider",
        [DEVICE_ALSA] = "alsadeviceprovider",
        [DEVICE_PULSE] = "pulsedeviceprovider",
        [DEVICE_OSS] = "ossdeviceprovider"
    };
    GHashTable *devices = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    if (type == DEVICE_OSS) {
        oss_devices(devices);
        if (g_hash_table_size(devices))
            return devices;
    }

    g_autoptr(GstDeviceProvider) provider = gst_device_provider_factory_get_by_name(providers[type]);
    if (provider) {
        GList *list = gst_device_provider_get_devices(provider);
        for (GList *item = list; item; item = item->next) {
            GstDevice *device = item->data;
            if (!gst_device_has_classes(device, type == DEVICE_VIDEO ? "Video/Source" : "Audio/Source"))
                continue;
            g_autoptr(GstElement) source = gst_device_create_element(device, NULL);
            if (!source || !g_object_class_find_property(G_OBJECT_GET_CLASS(source), "device"))
                continue;
            g_autofree char *id = NULL;
            g_object_get(source, "device", &id, NULL);
            if (id && *id)
                g_hash_table_insert(devices, g_steal_pointer(&id), gst_device_get_display_name(device));
        }
        g_list_free_full(list, gst_object_unref);
    }
#ifdef HAVE_ALSA
    if (type == DEVICE_ALSA)
        alsa_devices(devices);
#endif
    return devices;
}
