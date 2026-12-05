/* Optional stereoscopic presentation. SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef XEMU_STEREO_H
#define XEMU_STEREO_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Field order is also the display shader's packed float parameter order. */
#define XEMU_STEREO_EFFECTS(X)                                \
    X(shift, "Shift", -30, 30)                                \
    X(tilt, "Tilt", -10, 10)                                  \
    X(vignette_size, "Vignette Size", 0, 1)                   \
    X(vignette_x, "Vignette X Strength", 0, 2)                \
    X(vignette_y, "Vignette Y Strength", 0, 2)                \
    X(extend_edges, "Extend Edges", 0, 1)                     \
    X(extend_border, "Extend Border", 0, 0.1)                 \
    X(cut_offset, "Cut Border", 0, 200)                       \
    X(vignette_offset, "Vignette Offset", 0, 250)             \
    X(enable_auto_gamma, "Enable Luminance Contrast", 0, 1)   \
    X(contrast_intensity, "Contrast Intensity", 0.01, 1)      \
    X(midpoint_focus, "Contrast Focus", 1, 8)                 \
    X(contrast_midpoint, "Luminance Midpoint", 0.5, 1.5)      \
    X(gamma_comp_strength, "Gamma Compensation", 0, 1)        \
    X(enable_luminance_blend, "Enable Luminance Blend", 0, 1) \
    X(opacity, "Blend Strength", 0, 1)                        \
    X(midpoint_focus2, "Blend Focus", 1, 8)                   \
    X(luminance_midpoint, "Blend Midpoint", 0.4, 0.5)         \
    X(enable_levels, "Enable Levels", 0, 1)                   \
    X(black_level, "Black Level", 0, 16)                      \
    X(white_level, "White Level", 0, 32)                      \
    X(temperature, "Temperature", -1, 1)

enum XemuStereoEffect {
#define X(name, label, lo, hi) XEMU_STEREO_FX_##name,
    XEMU_STEREO_EFFECTS(X)
#undef X
        XEMU_STEREO_FX_COUNT
};

typedef struct XemuStereoSettings {
    uint64_t generation;
    int mode, dominant_eye, ui_detection;
    int downsampling;
    bool swap_eyes, mono_reflections, projected_texture_depth;
    bool normalize_projection_depth, mono_auxiliary_targets, shadow_map_depth;
    float separation, convergence, ui_depth, second_layer_parallax,
        ui_threshold;
    float effects[XEMU_STEREO_FX_COUNT];
} XemuStereoSettings;

/* Publish on the UI thread; consume a coherent copy on the renderer thread. */
void xemu_stereo_publish(void);
XemuStereoSettings xemu_stereo_get(void);
/* Copies/interns the infrequent status reason; callers may free their string. */
void xemu_stereo_set_available(bool available, const char *reason);
bool xemu_stereo_available(void);
const char *xemu_stereo_unavailable_reason(void);
bool xemu_stereo_enabled(void);
bool xemu_stereo_capture_input(void);
void xemu_stereo_set_capture_input(bool capture);

#ifdef __cplusplus
}
#endif
#endif
