// SPDX-License-Identifier: GPL-2.0-or-later
#include "ui/xui/common.hh"
#include "ui/xui/stereo-overlay.hh"
#include "ui/xui/viewport-manager.hh"
#include "ui/xui/xemu-hud.h"
#include "ui/xemu-input.h"
#include "ui/xemu-stereo.h"
#include "ui/xemu-notifications.h"

#include <cnode.h>
#define DEFINE_CONFIG_TREE
#include "xemu-config.h"
#undef DEFINE_CONFIG_TREE

struct config g_config;
ControllerState *bound_controllers[4];
ViewportManager g_viewport_mgr;
static SDL_Window *window;
static int saves, renders;
static ControllerState pad;
void xemu_release_guest_keys()
{
}

ViewportManager::ViewportManager() : m_scale(1), m_pixel_density(1)
{
}
SDL_Window *xemu_get_window()
{
    return window;
}
void xemu_settings_save()
{
    saves++;
}
void xemu_queue_notification(const char *)
{
}
void xemu_input_update_sdl_controller_state(ControllerState *)
{
}
void xemu_input_update_sdl_kbd_controller_state(ControllerState *)
{
}
void nv2a_set_surface_scale_factor(float value)
{
    g_config.display.quality.surface_scale = value;
}

static void check_pair(ImDrawData *data)
{
    g_assert_true(data->Valid);
    g_assert_cmpint(data->CmdLists.Size, >, 0);
    g_assert_cmpint(data->CmdLists.Size % 2, ==, 0);
    int half = data->CmdLists.Size / 2;
    for (int i = 0; i < half; i++) {
        ImDrawList *left = data->CmdLists[i], *right = data->CmdLists[i + half];
        g_assert_cmpint(left->VtxBuffer.Size, ==, right->VtxBuffer.Size);
        for (int j = 0; j < left->VtxBuffer.Size; j++) {
            int mode = g_config.display.stereoscopy.mode;
            bool tab = mode == CONFIG_DISPLAY_STEREOSCOPY_MODE_HALF_TAB ||
                       mode == CONFIG_DISPLAY_STEREOSCOPY_MODE_FULL_TAB;
            g_assert_cmpfloat_with_epsilon(right->VtxBuffer[j].pos.x -
                                               left->VtxBuffer[j].pos.x,
                                           tab ? 0 : 840, 0.001);
            g_assert_cmpfloat_with_epsilon(right->VtxBuffer[j].pos.y -
                                               left->VtxBuffer[j].pos.y,
                                           tab ? 472.5f : 0, 0.001);
        }
    }
    renders++;
}

static void overlay_frame()
{
    ImGui::NewFrame();
    ImGui::Render();
    StereoOverlayUpdate();
}

static void press(uint32_t button)
{
    pad.buttons = button;
    overlay_frame();
    pad.buttons = 0;
    overlay_frame();
}

static void check_navigation()
{
    bound_controllers[0] = &pad;
    pad.type = INPUT_DEVICE_SDL_GAMEPAD;
    // The first setting has focus immediately. The analog stick has no effect.
    pad.axis[CONTROLLER_AXIS_LSTICK_Y] = -32768;
    overlay_frame();
    pad.axis[CONTROLLER_AXIS_LSTICK_Y] = 0;
    press(CONTROLLER_BUTTON_DPAD_RIGHT);
    g_assert_cmpfloat(g_config.display.quality.surface_scale, ==, 2.0f);
    press(CONTROLLER_BUTTON_DPAD_DOWN);
    press(CONTROLLER_BUTTON_DPAD_RIGHT);
    g_assert_cmpint(g_config.display.quality.downsampling, ==,
                    CONFIG_DISPLAY_QUALITY_DOWNSAMPLING_BOX);

    press(CONTROLLER_BUTTON_BLACK);
    press(CONTROLLER_BUTTON_DPAD_UP);
    press(CONTROLLER_BUTTON_DPAD_RIGHT);
    g_assert_cmpfloat_with_epsilon(g_config.display.stereoscopy.temperature,
                                  0.02f, 0.0001f);
    press(CONTROLLER_BUTTON_DPAD_DOWN);
    press(CONTROLLER_BUTTON_DPAD_RIGHT);
    g_assert_cmpfloat(g_config.display.stereoscopy.shift, ==, 1.0f);
    press(CONTROLLER_BUTTON_DPAD_LEFT);
    g_assert_cmpfloat(g_config.display.stereoscopy.shift, ==, 0.0f);
    press(CONTROLLER_BUTTON_A);
    press(CONTROLLER_BUTTON_DPAD_DOWN);
    press(CONTROLLER_BUTTON_DPAD_RIGHT);
    g_assert_cmpfloat(g_config.display.stereoscopy.tilt, ==, 1.0f);
    press(CONTROLLER_BUTTON_WHITE);
    press(CONTROLLER_BUTTON_DPAD_RIGHT);
    g_assert_cmpfloat(g_config.display.quality.surface_scale, ==, 3.0f);

    for (int i = 0; i < 7; i++) {
        press(CONTROLLER_BUTTON_DPAD_DOWN);
    }
    g_config.display.stereoscopy.separation = 20.0f;
    press(CONTROLLER_BUTTON_DPAD_RIGHT);
    g_assert_cmpfloat(g_config.display.stereoscopy.separation, ==, 21.0f);
    press(CONTROLLER_BUTTON_DPAD_DOWN);
    g_config.display.stereoscopy.convergence = 150.0f;
    press(CONTROLLER_BUTTON_DPAD_RIGHT);
    g_assert_cmpfloat(g_config.display.stereoscopy.convergence, ==, 160.0f);
    press(CONTROLLER_BUTTON_Y);
    SDL_Event text = {};
    text.type = SDL_EVENT_TEXT_INPUT;
    text.text.text = "37.5";
    g_assert_true(StereoOverlayProcessEvent(&text));
    overlay_frame();
    g_assert_cmpfloat(g_config.display.stereoscopy.convergence, ==, 37.5f);
    press(CONTROLLER_BUTTON_Y);
    press(CONTROLLER_BUTTON_DPAD_DOWN);
    press(CONTROLLER_BUTTON_DPAD_RIGHT);
    press(CONTROLLER_BUTTON_DPAD_RIGHT);
    g_assert_cmpint(g_config.display.stereoscopy.ui_detection, ==,
                    CONFIG_DISPLAY_STEREOSCOPY_UI_DETECTION_ADVANCED);
    press(CONTROLLER_BUTTON_DPAD_DOWN);
    press(CONTROLLER_BUTTON_DPAD_RIGHT);
    g_assert_cmpfloat(g_config.display.stereoscopy.ui_depth, ==, 2.0f);
    press(CONTROLLER_BUTTON_DPAD_DOWN);
    press(CONTROLLER_BUTTON_DPAD_LEFT);
    g_assert_cmpfloat(g_config.display.stereoscopy.second_layer_parallax, ==,
                      -2.0f);
    press(CONTROLLER_BUTTON_DPAD_DOWN);
    press(CONTROLLER_BUTTON_DPAD_RIGHT);
    g_assert_cmpfloat(g_config.display.stereoscopy.ui_threshold, ==, 10.0f);
    press(CONTROLLER_BUTTON_DPAD_DOWN);
    press(CONTROLLER_BUTTON_A);
    g_assert_true(g_config.display.stereoscopy.mono_reflections);

    press(CONTROLLER_BUTTON_BLACK);
    press(CONTROLLER_BUTTON_WHITE);
    press(CONTROLLER_BUTTON_DPAD_UP);
    press(CONTROLLER_BUTTON_DPAD_RIGHT);
    g_assert_cmpint(g_config.display.stereoscopy.placement, ==,
                    CONFIG_DISPLAY_STEREOSCOPY_PLACEMENT_CENTER);
    press(CONTROLLER_BUTTON_DPAD_DOWN);
    press(CONTROLLER_BUTTON_DPAD_RIGHT);
    g_assert_cmpfloat(g_config.display.quality.surface_scale, ==, 4.0f);
    bound_controllers[0] = nullptr;
}

static bool is_popup_list(const ImDrawList *list)
{
    return list->_OwnerName && strncmp(list->_OwnerName, "Popup", 5) == 0;
}

static void check_popup_pair(ImDrawData *data)
{
    // Only the popup and its button hints are duplicated.
    g_assert_cmpint(data->CmdListsCount, ==, 5);
    g_assert_cmpstr(data->CmdLists[0]->_OwnerName, ==, "HUD");
    for (int i = 1; i < data->CmdListsCount; i += 2) {
        ImDrawList *left = data->CmdLists[i], *right = data->CmdLists[i + 1];
        g_assert_cmpint(left->VtxBuffer.Size, >, 0);
        g_assert_cmpint(left->VtxBuffer.Size, ==, right->VtxBuffer.Size);
        for (int j = 0; j < left->VtxBuffer.Size; j++) {
            int mode = g_config.display.stereoscopy.mode;
            bool tab = mode == CONFIG_DISPLAY_STEREOSCOPY_MODE_HALF_TAB ||
                       mode == CONFIG_DISPLAY_STEREOSCOPY_MODE_FULL_TAB;
            g_assert_cmpfloat_with_epsilon(right->VtxBuffer[j].pos.x -
                                               left->VtxBuffer[j].pos.x,
                                           tab ? 0 : 840, 0.001);
            g_assert_cmpfloat_with_epsilon(right->VtxBuffer[j].pos.y -
                                               left->VtxBuffer[j].pos.y,
                                           tab ? 472.5f : 0, 0.001);
        }
    }
}

static void check_popup()
{
    ImGui::NewFrame();
    const char *names[] = { "HUD", "Popup Menu", "Popup Hints" };
    for (const char *name : names) {
        ImGui::SetNextWindowPos(ImVec2(500, 500));
        ImGui::SetNextWindowSize(ImVec2(200, 100));
        ImGui::Begin(name);
        ImGui::TextUnformatted(name);
        ImGui::End();
    }
    ImGui::Render();
    StereoPopupRender(check_popup_pair, ImGui::GetDrawData(), is_popup_list);
}

static void check_config_roundtrip()
{
    config_tree.store_to_struct(&g_config);
    g_assert_cmpint(g_config.display.quality.downsampling, ==,
                    CONFIG_DISPLAY_QUALITY_DOWNSAMPLING_OFF);
    g_assert_false(g_config.display.stereoscopy.normalize_projection_depth);
    g_assert_true(g_config.display.stereoscopy.mono_auxiliary_targets);
    g_assert_true(g_config.display.stereoscopy.shadow_map_depth);
    g_config.display.stereoscopy.mono_auxiliary_targets = false;
    g_config.display.stereoscopy.shadow_map_depth = false;
    g_config.display.stereoscopy.normalize_projection_depth = true;
    config_tree.update_from_struct(&g_config);
    std::string projection_saved = config_tree.generate_delta_toml();
    g_assert_true(projection_saved.find("normalize_projection_depth = true") !=
                  std::string::npos);
    g_assert_true(projection_saved.find("mono_auxiliary_targets = false") !=
                  std::string::npos);
    g_assert_true(projection_saved.find("shadow_map_depth = false") !=
                  std::string::npos);
    config_tree.update_from_table(toml::parse(
        "[display.stereoscopy]\nnormalize_projection_depth = false\n"
        "mono_auxiliary_targets = true\nshadow_map_depth = true\n"));
    config_tree.update_from_table(toml::parse(projection_saved));
    config_tree.free_allocations(&g_config);
    config_tree.store_to_struct(&g_config);
    g_assert_true(g_config.display.stereoscopy.normalize_projection_depth);
    g_assert_false(g_config.display.stereoscopy.mono_auxiliary_targets);
    g_assert_false(g_config.display.stereoscopy.shadow_map_depth);
    const char *methods[] = { "off", "box", "nearest", "bilinear" };
    for (int method = 0; method < 4; method++) {
        g_config.display.quality.downsampling = method;
        config_tree.update_from_struct(&g_config);
        std::string saved = config_tree.generate_delta_toml();
        config_tree.update_from_table(toml::parse(
            "[display.quality]\ndownsampling = 'off'\n"));
        config_tree.update_from_table(toml::parse(saved));
        config_tree.free_allocations(&g_config);
        config_tree.store_to_struct(&g_config);
        g_assert_cmpint(g_config.display.quality.downsampling, ==, method);
        if (method) {
            g_assert_true(saved.find(methods[method]) != std::string::npos);
        }
    }
    const char *modes[] = { "off", "half_sbs", "full_sbs", "half_tab", "full_tab" };
    for (int mode = 0; mode < 5; mode++) {
        g_config.display.stereoscopy.mode =
            static_cast<decltype(g_config.display.stereoscopy.mode)>(mode);
        config_tree.update_from_struct(&g_config);
        std::string saved = config_tree.generate_delta_toml();
        config_tree.update_from_table(toml::parse(
            "[display.stereoscopy]\nmode = 'half_sbs'\n"));
        config_tree.update_from_table(toml::parse(saved));
        config_tree.free_allocations(&g_config);
        config_tree.store_to_struct(&g_config);
        g_assert_cmpint(g_config.display.stereoscopy.mode, ==, mode);
        if (mode != CONFIG_DISPLAY_STEREOSCOPY_MODE_HALF_SBS) {
            g_assert_true(saved.find(modes[mode]) != std::string::npos);
        }
    }
    config_tree.free_allocations(&g_config);
    g_config = {};
}

static void check_mono_overlay(ImDrawData *data)
{
    g_assert_true(data->Valid);
    g_assert_cmpint(data->CmdLists.Size, ==, 1);
    g_assert_cmpint(data->TotalVtxCount, >, 0);
}

static void check_unavailable_overlay(const SDL_Event &shortcut)
{
    xemu_stereo_set_available(false,
        "The driver supports 128 bytes of push constants; at least 256 are "
        "required. Stereo rendering is unavailable, but video settings "
        "remain accessible. See the log for all GPU capabilities.");
    g_assert_false(xemu_stereo_enabled());
    int saved = saves;
    StereoOverlayShow();
    StereoOverlayShow();
    g_assert_true(StereoOverlayOpen());
    g_assert_true(xemu_stereo_capture_input());
    overlay_frame();
    overlay_frame();
    StereoOverlayRender(check_mono_overlay);
    g_assert_cmpint(saves, ==, saved);

    SDL_Event wheel = {};
    wheel.type = SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.y = -1;
    g_assert_true(StereoOverlayProcessEvent(&wheel));
    overlay_frame();
    StereoOverlayProcessEvent(&shortcut);
    overlay_frame();
    g_assert_false(StereoOverlayOpen());
    g_assert_false(xemu_stereo_capture_input());
    saved++;
    g_assert_cmpint(saves, ==, saved);

    StereoOverlayProcessEvent(&shortcut);
    g_assert_true(StereoOverlayOpen());
    overlay_frame();
    StereoOverlayProcessEvent(&shortcut);
    overlay_frame();
    g_assert_false(xemu_stereo_capture_input());
    saved++;
    g_assert_cmpint(saves, ==, saved);

    bound_controllers[0] = &pad;
    pad.buttons = CONTROLLER_BUTTON_WHITE | CONTROLLER_BUTTON_LSTICK;
    pad.axis[CONTROLLER_AXIS_LTRIG] = 20000;
    overlay_frame();
    g_assert_true(StereoOverlayOpen());
    pad.buttons = 0;
    pad.axis[CONTROLLER_AXIS_LTRIG] = 0;
    overlay_frame();
    press(CONTROLLER_BUTTON_B);
    g_assert_false(StereoOverlayOpen());
    g_assert_false(xemu_stereo_capture_input());
    saved++;
    g_assert_cmpint(saves, ==, saved);
    bound_controllers[0] = nullptr;
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    check_config_roundtrip();
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    g_assert_true(SDL_Init(SDL_INIT_VIDEO));
    window = SDL_CreateWindow("stereo test", 1680, 945, SDL_WINDOW_HIDDEN);
    g_assert_nonnull(window);
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1680, 945);
    io.DeltaTime = 1.0f / 60;
    unsigned char *pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    io.Fonts->SetTexID((ImTextureID)1);
    g_config.display.stereoscopy.mode =
        CONFIG_DISPLAY_STEREOSCOPY_MODE_HALF_SBS;
    g_config.display.quality.surface_scale = 1;
    xemu_stereo_publish();
    xemu_stereo_set_available(true, nullptr);
    SDL_Event chord = {};
    chord.type = SDL_EVENT_KEY_DOWN;
    chord.key.scancode = SDL_SCANCODE_F1;
    chord.key.mod = SDL_KMOD_CTRL | SDL_KMOD_SHIFT;
    g_assert_true(StereoOverlayProcessEvent(&chord));
    g_assert_true(StereoOverlayOpen());
    g_assert_true(xemu_stereo_capture_input());
    for (int frame = 0; frame < 8; frame++) {
        ImGui::NewFrame();
        ImGui::Render();
        if (frame % 2 == 0) {
            g_config.display.stereoscopy.mode =
                static_cast<decltype(g_config.display.stereoscopy.mode)>(
                    CONFIG_DISPLAY_STEREOSCOPY_MODE_HALF_SBS + frame / 2);
            xemu_stereo_publish();
        }
        StereoOverlayUpdate();
        StereoOverlayRender(check_pair);
        check_popup();
        g_assert_cmpint(saves, ==, 0);
    }
    g_assert_cmpint(renders, ==, 8);
    check_navigation();
    bound_controllers[0] = &pad;
    press(CONTROLLER_BUTTON_DPAD_DOWN);
    StereoOverlayProcessEvent(&chord);
    g_assert_false(StereoOverlayOpen());
    g_assert_cmpint(saves, ==, 1);
    StereoOverlayUpdate();
    g_assert_false(xemu_stereo_capture_input());

    StereoOverlayProcessEvent(&chord);
    overlay_frame();
    press(CONTROLLER_BUTTON_DPAD_RIGHT);
    g_assert_cmpint(g_config.display.quality.downsampling, ==,
                    CONFIG_DISPLAY_QUALITY_DOWNSAMPLING_NEAREST);
    pad.buttons = CONTROLLER_BUTTON_B;
    overlay_frame();
    g_assert_false(StereoOverlayOpen());
    g_assert_true(xemu_stereo_capture_input());
    pad.buttons = CONTROLLER_BUTTON_A;
    pad.axis[CONTROLLER_AXIS_LSTICK_X] = 12000;
    overlay_frame();
    g_assert_false(xemu_stereo_capture_input());
    g_assert_cmpint(saves, ==, 2);
    pad.buttons = 0;
    StereoOverlayProcessEvent(&chord);
    overlay_frame();
    press(CONTROLLER_BUTTON_DPAD_RIGHT);
    g_assert_cmpint(g_config.display.quality.downsampling, ==,
                    CONFIG_DISPLAY_QUALITY_DOWNSAMPLING_BILINEAR);
    bound_controllers[0] = nullptr;

    StereoOverlayProcessEvent(&chord);
    overlay_frame();
    check_unavailable_overlay(chord);
    StereoOverlayShutdown();
    ImGui::DestroyContext();
    SDL_DestroyWindow(window);
    SDL_Quit();
    g_print("overlay: paired menus, navigation, text editing, input release "
            "and deferred save passed\n");
}
