/* Optional stereoscopic presentation. SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "qemu/osdep.h"
#include "qemu/atomic.h"
#include "xemu-settings.h"
#include "xemu-notifications.h"
#include "xemu-stereo.h"
#include <math.h>

static GMutex settings_lock;
static XemuStereoSettings settings;
static bool available;
static bool capture_input;
static const char default_unavailable_reason[] =
    "Select a compatible Vulkan renderer in Settings > Display and restart "
    "xemu. See the log for GPU capabilities and initialization errors.";
/* Interned reasons remain valid while the UI reads them on another thread. */
static const char *unavailable_reason = default_unavailable_reason;

static float finite_clamp(double value, float lo, float hi)
{
    return isfinite(value) ? MIN(MAX(value, lo), hi) : MIN(MAX(0, lo), hi);
}

void xemu_stereo_publish(void)
{
    g_mutex_lock(&settings_lock);
    settings.generation++;
    int downsampling = g_config.display.quality.downsampling;
    settings.downsampling =
        downsampling >= CONFIG_DISPLAY_QUALITY_DOWNSAMPLING_OFF &&
                downsampling <= CONFIG_DISPLAY_QUALITY_DOWNSAMPLING_BILINEAR ?
            downsampling : CONFIG_DISPLAY_QUALITY_DOWNSAMPLING_OFF;
    settings.mode = g_config.display.stereoscopy.mode;
    settings.dominant_eye = g_config.display.stereoscopy.dominant_eye;
    settings.swap_eyes = g_config.display.stereoscopy.swap_eyes;
    settings.mono_reflections = g_config.display.stereoscopy.mono_reflections;
    settings.projected_texture_depth =
        g_config.display.stereoscopy.projected_texture_depth;
    settings.normalize_projection_depth =
        g_config.display.stereoscopy.normalize_projection_depth;
    settings.mono_auxiliary_targets =
        g_config.display.stereoscopy.mono_auxiliary_targets;
    settings.shadow_map_depth =
        g_config.display.stereoscopy.shadow_map_depth;
    settings.ui_detection = g_config.display.stereoscopy.ui_detection;
    settings.separation =
        finite_clamp(g_config.display.stereoscopy.separation, 0, 100) / 1000;
    settings.convergence =
        finite_clamp(g_config.display.stereoscopy.convergence, 0, 1000) / 10;
    settings.ui_depth =
        finite_clamp(g_config.display.stereoscopy.ui_depth, -100, 100) / 100;
    settings.second_layer_parallax =
        finite_clamp(g_config.display.stereoscopy.second_layer_parallax, -100,
                     100) /
        100;
    settings.ui_threshold =
        finite_clamp(g_config.display.stereoscopy.ui_threshold, 0, 1000) / 1000;
#define X(name, label, lo, hi)                \
    settings.effects[XEMU_STEREO_FX_##name] = \
        finite_clamp(g_config.display.stereoscopy.name, lo, hi);
    XEMU_STEREO_EFFECTS(X)
#undef X
    g_mutex_unlock(&settings_lock);
}

XemuStereoSettings xemu_stereo_get(void)
{
    g_mutex_lock(&settings_lock);
    XemuStereoSettings result = settings;
    g_mutex_unlock(&settings_lock);
    return result;
}

void xemu_stereo_set_available(bool value, const char *reason)
{
    const char *message = value ? "" : g_intern_string(
        reason ? reason : default_unavailable_reason);
    fprintf(stderr, "stereo: rendering %s%s%s\n",
            value ? "available" : "unavailable", value ? "" : ": ", message);
    qatomic_set(&unavailable_reason, message);
    if (!value && qatomic_read(&available) && reason) {
        xemu_queue_notification(message);
    }
    qatomic_set(&available, value);
}

bool xemu_stereo_available(void)
{
    return qatomic_read(&available);
}

const char *xemu_stereo_unavailable_reason(void)
{
    return qatomic_read(&unavailable_reason);
}

bool xemu_stereo_enabled(void)
{
    return xemu_stereo_available() && xemu_stereo_get().mode != 0;
}

bool xemu_stereo_capture_input(void)
{
    return qatomic_read(&capture_input);
}

void xemu_stereo_set_capture_input(bool capture)
{
    qatomic_set(&capture_input, capture);
}
