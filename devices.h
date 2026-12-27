/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <glib.h>

typedef enum { DEVICE_VIDEO, DEVICE_ALSA, DEVICE_PULSE, DEVICE_OSS } DeviceType;

/* Maps the source element's device property to its human-readable name. */
GHashTable *capture_devices(DeviceType type);
