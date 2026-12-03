/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "qemu/osdep.h"
#include "ui/xemu-notifications.h"
#include "ui/xemu-settings.h"
#include "ui/xemu-stereo.h"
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
    xemu_stereo_publish();
    XemuStereoSettings s = xemu_stereo_get();
    g_assert_cmpfloat_with_epsilon(s.separation, 0.02, 1e-6);
    g_assert_cmpfloat_with_epsilon(s.convergence, 2, 1e-6);
    g_assert_cmpfloat(s.ui_depth, ==, -0.25);
    g_assert_cmpfloat(s.second_layer_parallax, ==, 0.75);
    g_assert_cmpfloat(s.ui_threshold, ==, 0.5);
    g_assert_true(s.mono_reflections);
    g_assert_true(s.projected_texture_depth);
    xemu_stereo_set_available(true, NULL);
    g_assert_true(xemu_stereo_enabled());
    g_config.display.stereoscopy.mode = CONFIG_DISPLAY_STEREOSCOPY_MODE_OFF;
    g_config.display.stereoscopy.mono_reflections = false;
    g_config.display.stereoscopy.projected_texture_depth = false;
    xemu_stereo_publish();
    g_assert_false(xemu_stereo_enabled());
    g_assert_false(xemu_stereo_get().mono_reflections);
    g_assert_false(xemu_stereo_get().projected_texture_depth);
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
    g_test_add_func("/stereoscopy/downsampling", test_downsampling_settings);
    g_test_add_func("/stereoscopy/invalid-settings", test_invalid_settings);
    g_test_add_func("/stereoscopy/coherent-snapshots", test_coherent_snapshots);
    return g_test_run();
}
