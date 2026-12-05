/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "qemu/osdep.h"
#include "ui/xemu-notifications.h"
#include "ui/xemu-settings.h"
#include "ui/xemu-stereo.h"
#include "hw/xbox/nv2a/pgraph/glsl/vsh-prog.h"
#include <math.h>

struct config g_config;

void xemu_queue_notification(const char *message)
{
}

static void test_settings(void)
{
    g_config.display.stereoscopy.mode =
        CONFIG_DISPLAY_STEREOSCOPY_MODE_HALF_SBS;
    g_config.display.stereoscopy.separation = 20;
    g_config.display.stereoscopy.convergence = 20;
    g_config.display.stereoscopy.ui_depth = -25;
    g_config.display.stereoscopy.second_layer_parallax = 75;
    g_config.display.stereoscopy.ui_threshold = 500;
    g_config.display.stereoscopy.mono_reflections = true;
    g_config.display.stereoscopy.projected_texture_depth = true;
    g_config.display.stereoscopy.normalize_projection_depth = true;
    g_config.display.stereoscopy.mono_auxiliary_targets = true;
    g_config.display.stereoscopy.shadow_map_depth = true;
    xemu_stereo_publish();
    XemuStereoSettings s = xemu_stereo_get();
    g_assert_cmpfloat_with_epsilon(s.separation, 0.02, 1e-6);
    g_assert_cmpfloat_with_epsilon(s.convergence, 2, 1e-6);
    g_assert_cmpfloat(s.ui_depth, ==, -0.25);
    g_assert_cmpfloat(s.second_layer_parallax, ==, 0.75);
    g_assert_cmpfloat(s.ui_threshold, ==, 0.5);
    g_assert_true(s.mono_reflections);
    g_assert_true(s.projected_texture_depth);
    g_assert_true(s.normalize_projection_depth);
    g_assert_true(s.mono_auxiliary_targets);
    g_assert_true(s.shadow_map_depth);
    xemu_stereo_set_available(true, NULL);
    g_assert_true(xemu_stereo_enabled());
    g_config.display.stereoscopy.mode = CONFIG_DISPLAY_STEREOSCOPY_MODE_OFF;
    g_config.display.stereoscopy.mono_reflections = false;
    g_config.display.stereoscopy.projected_texture_depth = false;
    g_config.display.stereoscopy.normalize_projection_depth = false;
    g_config.display.stereoscopy.mono_auxiliary_targets = false;
    g_config.display.stereoscopy.shadow_map_depth = false;
    xemu_stereo_publish();
    g_assert_false(xemu_stereo_enabled());
    g_assert_false(xemu_stereo_get().mono_reflections);
    g_assert_false(xemu_stereo_get().projected_texture_depth);
    g_assert_false(xemu_stereo_get().normalize_projection_depth);
    g_assert_false(xemu_stereo_get().mono_auxiliary_targets);
    g_assert_false(xemu_stereo_get().shadow_map_depth);
    g_assert_cmpuint(xemu_stereo_get().generation, >, s.generation);
}

static void test_invalid_settings(void)
{
    g_config.display.stereoscopy.separation = INFINITY;
    g_config.display.stereoscopy.convergence = -1;
    g_config.display.stereoscopy.ui_depth = NAN;
    g_config.display.stereoscopy.second_layer_parallax = 10000;
    g_config.display.stereoscopy.ui_threshold = 10000;
    g_config.display.stereoscopy.extend_border = 100;
    xemu_stereo_publish();
    XemuStereoSettings s = xemu_stereo_get();
    g_assert_cmpfloat(s.separation, ==, 0);
    g_assert_cmpfloat(s.convergence, ==, 0);
    g_assert_cmpfloat(s.ui_depth, ==, 0);
    g_assert_cmpfloat(s.second_layer_parallax, ==, 1);
    g_assert_cmpfloat(s.ui_threshold, ==, 1);
    g_assert_cmpfloat_with_epsilon(s.effects[XEMU_STEREO_FX_extend_border], 0.1,
                                   1e-6);
    xemu_stereo_set_available(false, "test");
    g_assert_false(xemu_stereo_available());
    g_assert_cmpstr(xemu_stereo_unavailable_reason(), ==, "test");
    xemu_stereo_set_capture_input(true);
    g_assert_true(xemu_stereo_capture_input());
    xemu_stereo_set_capture_input(false);
    g_assert_false(xemu_stereo_capture_input());
}

static void test_downsampling_settings(void)
{
    for (int method = CONFIG_DISPLAY_QUALITY_DOWNSAMPLING_OFF;
         method < CONFIG_DISPLAY_QUALITY_DOWNSAMPLING__COUNT; method++) {
        g_config.display.quality.downsampling = method;
        xemu_stereo_publish();
        g_assert_cmpint(xemu_stereo_get().downsampling, ==, method);
    }
    g_config.display.quality.downsampling = -1;
    xemu_stereo_publish();
    g_assert_cmpint(xemu_stereo_get().downsampling, ==,
                    CONFIG_DISPLAY_QUALITY_DOWNSAMPLING_OFF);
    g_config.display.quality.downsampling =
        CONFIG_DISPLAY_QUALITY_DOWNSAMPLING__COUNT;
    xemu_stereo_publish();
    g_assert_cmpint(xemu_stereo_get().downsampling, ==,
                    CONFIG_DISPLAY_QUALITY_DOWNSAMPLING_OFF);
}

static void test_availability_reason(void)
{
    char *reason = g_strdup("The driver supports 128 bytes; 256 are required.");
    xemu_stereo_set_available(false, reason);
    memset(reason, 'x', strlen(reason));
    g_free(reason);
    g_assert_false(xemu_stereo_available());
    g_assert_cmpstr(xemu_stereo_unavailable_reason(), ==,
                    "The driver supports 128 bytes; 256 are required.");

    xemu_stereo_set_available(true, NULL);
    g_assert_cmpstr(xemu_stereo_unavailable_reason(), ==, "");
    xemu_stereo_set_available(false, NULL);
    g_assert_nonnull(strstr(xemu_stereo_unavailable_reason(), "Vulkan"));
    g_assert_null(strstr(xemu_stereo_unavailable_reason(), "128 bytes"));
}

static void test_projection_depth(void)
{
    /* DPH oPos.w, v0, c[3]; then a viewport MAD writing only XYZ. */
    uint32_t program[][4] = {
        { 0, 0x00C0601B, 0x0836186C, 0x20701800 },
        { 0, 0x0081601A, 0xC5FE286A, 0xF0B0E801 },
    };
    g_assert_cmpint(pgraph_glsl_get_projection_constant(program[0], 2), ==, 3);

    /* A later nonprojection W write, including through R12, invalidates it. */
    program[1][3] |= 0x1000;
    g_assert_cmpint(pgraph_glsl_get_projection_constant(program[0], 2), ==, -1);
    program[1][3] = 0x01C00001;
    g_assert_cmpint(pgraph_glsl_get_projection_constant(program[0], 2), ==, -1);

    program[0][3] |= 1; /* Stop at FINAL, even with trailing instructions. */
    g_assert_cmpint(pgraph_glsl_get_projection_constant(program[0], 2), ==, 3);
    program[0][3] ^= 2; /* Relative constants cannot supply a stable row. */
    g_assert_cmpint(pgraph_glsl_get_projection_constant(program[0], 1), ==, -1);
    program[0][3] ^= 2;
    program[0][2] ^= 1u << 19; /* Reject nonidentity constant XYZ swizzles. */
    g_assert_cmpint(pgraph_glsl_get_projection_constant(program[0], 1), ==, -1);
    program[0][2] ^= 1u << 19;

    /* DP4 with the constant as either operand, and W through R12. */
    program[0][1] = 0x00E0601B;
    g_assert_cmpint(pgraph_glsl_get_projection_constant(program[0], 1), ==, 3);
    program[0][2] = 0x0C36106C;
    g_assert_cmpint(pgraph_glsl_get_projection_constant(program[0], 1), ==, 3);
    program[0][2] = 0x0836186C;
    program[0][3] = 0x01C00001;
    g_assert_cmpint(pgraph_glsl_get_projection_constant(program[0], 1), ==, 3);
    /* A paired ILU still writes R1; it must not hide the MAC's R12 write. */
    program[0][1] |= 3u << 25;
    program[0][3] |= 1u << 16;
    g_assert_cmpint(pgraph_glsl_get_projection_constant(program[0], 1), ==, 3);
    /* A simultaneous ILU output to W overrides the recognized dot product. */
    program[0][3] |= 0x1804;
    g_assert_cmpint(pgraph_glsl_get_projection_constant(program[0], 1), ==, -1);

    /* Other projection banks are recognized without a fixed constant index. */
    program[0][1] = 0x00D6801B;
    program[0][2] = 0x08369800;
    program[0][3] = 0x20B01801;
    g_assert_cmpint(pgraph_glsl_get_projection_constant(program[0], 1), ==, 180);
    g_assert_cmpint(pgraph_glsl_get_projection_constant(program[0], 0), ==, -1);
}

static void test_position_passthrough(void)
{
    /* MOV oPos, v0; MOV oT0, v1. */
    uint32_t program[][4] = {
        { 0, 0x0020001b, 0x0836106c, 0x2070f800 },
        { 0, 0x0020021b, 0x0836106c, 0x2070f849 },
    };
    g_assert_true(pgraph_glsl_vsh_position_passthrough(program[0], 2));
    g_assert_false(pgraph_glsl_vsh_position_passthrough(program[0], 0));

    /* A different input, negation, swizzle or partial position is not enough
     * to infer the output rectangle from the original vertex positions. */
    program[0][1] ^= 1 << 9;
    g_assert_false(pgraph_glsl_vsh_position_passthrough(program[0], 2));
    program[0][1] ^= (1 << 9) | (1 << 8);
    g_assert_false(pgraph_glsl_vsh_position_passthrough(program[0], 2));
    program[0][1] ^= (1 << 8) | 1;
    g_assert_false(pgraph_glsl_vsh_position_passthrough(program[0], 2));
    program[0][1] ^= 1;
    program[0][3] ^= 1 << 12;
    g_assert_false(pgraph_glsl_vsh_position_passthrough(program[0], 2));
    program[0][3] ^= 1 << 12;

    /* A later output write or R12 temporary write invalidates the match. */
    program[1][3] = 0x20701801;
    g_assert_false(pgraph_glsl_vsh_position_passthrough(program[0], 2));
    program[1][3] = 0x21c00001;
    g_assert_false(pgraph_glsl_vsh_position_passthrough(program[0], 2));

    /* Instructions beyond FINAL do not execute. */
    program[0][3] |= 1;
    g_assert_true(pgraph_glsl_vsh_position_passthrough(program[0], 2));
}

static gint published;

static gpointer read_snapshots(gpointer data)
{
    uint64_t previous = 0;
    do {
        XemuStereoSettings s = xemu_stereo_get();
        g_assert_cmpuint(s.generation, >=, previous);
        g_assert_cmpfloat_with_epsilon(s.convergence, s.separation * 200, 2e-6);
        previous = s.generation;
    } while (!g_atomic_int_get(&published));
    return NULL;
}

static void test_coherent_snapshots(void)
{
    g_config.display.stereoscopy.separation = 1;
    g_config.display.stereoscopy.convergence = 2;
    xemu_stereo_publish();
    GThread *reader = g_thread_new("stereo-reader", read_snapshots, NULL);
    for (int i = 0; i < 10000; i++) {
        g_config.display.stereoscopy.separation = i % 100;
        g_config.display.stereoscopy.convergence = (i % 100) * 2;
        xemu_stereo_publish();
    }
    g_atomic_int_set(&published, 1);
    g_thread_join(reader);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/stereoscopy/settings", test_settings);
    g_test_add_func("/stereoscopy/availability-reason", test_availability_reason);
    g_test_add_func("/stereoscopy/downsampling", test_downsampling_settings);
    g_test_add_func("/stereoscopy/projection-depth", test_projection_depth);
    g_test_add_func("/stereoscopy/position-passthrough", test_position_passthrough);
    g_test_add_func("/stereoscopy/invalid-settings", test_invalid_settings);
    g_test_add_func("/stereoscopy/coherent-snapshots", test_coherent_snapshots);
    return g_test_run();
}
