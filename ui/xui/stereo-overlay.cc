// SPDX-License-Identifier: GPL-2.0-or-later
#include "common.hh"
#include "stereo-overlay.hh"
#include "xemu-hud.h"
#include "viewport-manager.hh"
#include "ui/xemu-input.h"
#include "ui/xemu-stereo.h"
#include <algorithm>
#include <cmath>
#include <type_traits>


static ImGuiContext *overlay_context;
static bool is_open, release_pending, chord_down;
static int selected_tab;
static ImVec2 host_size, host_scale;
static constexpr float canvas_width = 960, canvas_height = 540;

struct EyeRect {
    ImVec2 offset, scale;
};

static EyeRect eye_rect(int eye)
{
    bool stereo = xemu_stereo_enabled();
    float aspect = stereo && xemu_stereo_get().mode ==
                                 CONFIG_DISPLAY_STEREOSCOPY_MODE_FULL_SBS ?
                       32.0f / 9.0f :
                       16.0f / 9.0f;
    float width = host_size.x, height = width / aspect;
    if (height > host_size.y) {
        height = host_size.y;
        width = height * aspect;
    }
    float slot = width / (stereo ? 2 : 1);
    return { ImVec2((host_size.x - width) * 0.5f + eye * slot,
                    (host_size.y - height) * 0.5f),
             ImVec2(slot / canvas_width, height / canvas_height) };
}

static void toggle_overlay()
{
    if (!is_open && !xemu_stereo_available()) {
        return;
    }
    is_open = !is_open;
    release_pending = !is_open;
    xemu_stereo_set_capture_input(true);
    xemu_release_guest_keys();
    if (is_open) {
        SDL_StartTextInput(xemu_get_window());
    } else {
        SDL_StopTextInput(xemu_get_window());
        xemu_settings_save();
    }
}

bool StereoOverlayOpen()
{
    return is_open;
}

bool StereoOverlayProcessEvent(const SDL_Event *event)
{
    if (event->type == SDL_EVENT_KEY_DOWN && !event->key.repeat &&
        event->key.scancode == SDL_SCANCODE_F1 &&
        (event->key.mod & SDL_KMOD_CTRL) && (event->key.mod & SDL_KMOD_SHIFT)) {
        toggle_overlay();
        return true;
    }
    if (!is_open || !overlay_context) {
        return false;
    }
    ImGuiContext *previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(overlay_context);
    if (event->type == SDL_EVENT_TEXT_INPUT) {
        ImGui::GetIO().AddInputCharactersUTF8(event->text.text);
    } else if (event->type == SDL_EVENT_MOUSE_WHEEL) {
        ImGui::GetIO().AddMouseWheelEvent(event->wheel.x, event->wheel.y);
    }
    ImGui::SetCurrentContext(previous);
    return event->type == SDL_EVENT_KEY_DOWN ||
           event->type == SDL_EVENT_KEY_UP ||
           event->type == SDL_EVENT_TEXT_INPUT;
}

template <typename T>
static bool combo(const char *label, T &value, const char *items)
{
    int selected = value;
    if (!ImGui::Combo(label, &selected, items)) {
        return false;
    }
    value = static_cast<T>(selected);
    return true;
}

static bool number(const char *label, float &value, float lo, float hi)
{
    bool changed = ImGui::InputFloat(label, &value, 0.1f, 1.0f, "%.1f");
    if (changed) {
        value = std::isfinite(value) ? std::clamp(value, lo, hi) : lo;
    }
    return changed;
}

template <typename T>
static bool effect(const char *label, T &value, float lo, float hi)
{
    if constexpr (std::is_same_v<T, bool>) {
        return ImGui::Checkbox(label, &value);
    } else {
        return ImGui::SliderFloat(label, &value, lo, hi,
                                  hi >= 10   ? "%.0f" :
                                  hi <= 0.1f ? "%.4f" :
                                               "%.3f");
    }
}

static void draw_settings()
{
    auto &config = g_config.display.stereoscopy;
    bool changed = false;

    ImGui::SetNextWindowPos(ImVec2(
        config.placement == CONFIG_DISPLAY_STEREOSCOPY_PLACEMENT_LEFT  ? 20 :
        config.placement == CONFIG_DISPLAY_STEREOSCOPY_PLACEMENT_RIGHT ? 480 :
                                                                         250,
        12));
    ImGui::SetNextWindowSize(ImVec2(460, 516));
    ImGui::SetNextWindowBgAlpha(0.75f);
    ImGui::Begin("Stereo & Video", nullptr,
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoCollapse);
    if (!xemu_stereo_available())
        ImGui::TextWrapped("%s", xemu_stereo_unavailable_reason());
    ImGui::TextUnformatted("Ctrl+Shift+F1 / L1+L2+L3 to close");
    changed |= combo("Placement", config.placement, "Left\0Center\0Right\0");
    if (ImGui::Button("Video & Stereo (L1)"))
        selected_tab = 0;
    ImGui::SameLine();
    if (ImGui::Button("Shader (R1)"))
        selected_tab = 1;
    ImGui::Separator();
    ImGui::BeginChild("Settings", ImVec2(0, 0), false);
    ImGui::PushItemWidth(205);
    if (!selected_tab) {
        static const float scales[] = { 0.25f, 0.5f, 0.75f, 1, 2, 3, 4 };
        int scale = 3;
        for (unsigned i = 0; i < std::size(scales); i++) {
            if (scales[i] == g_config.display.quality.surface_scale)
                scale = i;
        }
        if (ImGui::Combo("Resolution Scale", &scale,
                         "0.25x\0"
                         "0.5x\0"
                         "0.75x\0"
                         "1x\0"
                         "2x\0"
                         "3x\0"
                         "4x\0")) {
            nv2a_set_surface_scale_factor(scales[scale]);
            changed = true;
        }
        changed |= combo("Downsampling", g_config.display.quality.downsampling,
                         "Off\0Box (SSAA)\0Nearest\0Bilinear\0");
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Vulkan: reduce to native resolution before the "
                              "window Filter. Inactive at 1x or below.\n"
                              "Box averages all samples for antialiasing; "
                              "Nearest does not average samples.\n"
                              "Active downsampling bypasses MetalFX and "
                              "frame interpolation.");
        }
        changed |= combo("Aspect Ratio", g_config.display.ui.aspect_ratio,
                         "Native\0Auto\0004:3\00016:9\0");
        changed |= combo("Filter", g_config.display.filtering,
                         "Linear\0Nearest\0FSR\0Bicubic\0Lanczos\0");
        ImGui::Separator();
        changed |= combo("Stereoscopic 3D Mode", config.mode,
                         "Off\0Half SBS\0Full SBS\0");
        changed |=
            combo("Dominant Eye", config.dominant_eye, "None\0Left\0Right\0");
        changed |= ImGui::Checkbox("Swap Eyes", &config.swap_eyes);
        changed |= ImGui::Checkbox("Mono Reflections", &config.mono_reflections);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Use the same cubemap reflection image "
                              "for both eyes.");
        }
        changed |= ImGui::Checkbox("Correct Projected Texture Depth",
                                   &config.projected_texture_depth);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Correct the depth of screen-space lighting "
                              "and reflections projected onto the scene.");
        }
        changed |= ImGui::Checkbox("Mono Auxiliary Render Targets",
                                   &config.mono_auxiliary_targets);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Keep smaller targets without depth testing or "
                              "depth writes in light space. Fixes projected "
                              "shadows; disable if an offscreen view loses depth.");
        }
        changed |= ImGui::Checkbox("Correct Shadow Map Depth",
                                   &config.shadow_map_depth);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Keep light-space shadow maps independent of the "
                              "viewing eye, including depth-tested maps.");
        }
        changed |= ImGui::Checkbox("Normalize Projection Depth",
                                   &config.normalize_projection_depth);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Keep convergence usable when a game's projection "
                              "scales vertex depth. Applies to recognized "
                              "perspective shaders; disable if depth looks wrong.");
        }
        changed |= number("Separation", config.separation, 0, 100);
        changed |= number("Convergence", config.convergence, 0, 1000);
        changed |= combo("UI Detection", config.ui_detection,
                         "Off\0Safe\0Advanced\0Unsafe\0");
        ImGui::BeginDisabled(config.ui_detection ==
                             CONFIG_DISPLAY_STEREOSCOPY_UI_DETECTION_OFF);
        changed |=
            ImGui::SliderFloat("UI Depth", &config.ui_depth, -100, 100, "%.0f");
        changed |= ImGui::SliderFloat("Second Layer Parallax",
                                      &config.second_layer_parallax, -100, 100,
                                      "%.0f");
        ImGui::EndDisabled();
        bool uses_ui_threshold =
            config.ui_detection == CONFIG_DISPLAY_STEREOSCOPY_UI_DETECTION_ADVANCED ||
            config.ui_detection == CONFIG_DISPLAY_STEREOSCOPY_UI_DETECTION_UNSAFE;
        ImGui::BeginDisabled(!uses_ui_threshold);
        changed |= ImGui::SliderFloat("UI Detection Threshold",
                                      &config.ui_threshold, 0, 1000, "%.0f");
        ImGui::EndDisabled();
        if (config.mode != CONFIG_DISPLAY_STEREOSCOPY_MODE_OFF) {
            ImGui::TextWrapped("MetalFX and frame interpolation are bypassed "
                               "while stereo is active.");
        }
    } else {
#define X(name, label, lo, hi) changed |= effect(label, config.name, lo, hi);
        XEMU_STEREO_EFFECTS(X)
#undef X
    }
    ImGui::PopItemWidth();
    ImGui::EndChild();
    ImGui::End();
    if (changed)
        xemu_stereo_publish();
}

static void feed_keyboard(ImGuiIO &io, const bool *keys)
{
    static const struct {
        ImGuiKey key;
        SDL_Scancode code;
    } map[] = {
        { ImGuiKey_Tab, SDL_SCANCODE_TAB },
        { ImGuiKey_LeftArrow, SDL_SCANCODE_LEFT },
        { ImGuiKey_RightArrow, SDL_SCANCODE_RIGHT },
        { ImGuiKey_UpArrow, SDL_SCANCODE_UP },
        { ImGuiKey_DownArrow, SDL_SCANCODE_DOWN },
        { ImGuiKey_Enter, SDL_SCANCODE_RETURN },
        { ImGuiKey_Escape, SDL_SCANCODE_ESCAPE },
        { ImGuiKey_Backspace, SDL_SCANCODE_BACKSPACE },
        { ImGuiKey_Delete, SDL_SCANCODE_DELETE },
        { ImGuiKey_Home, SDL_SCANCODE_HOME },
        { ImGuiKey_End, SDL_SCANCODE_END },
        { ImGuiKey_Space, SDL_SCANCODE_SPACE },
        { ImGuiKey_A, SDL_SCANCODE_A },
        { ImGuiKey_C, SDL_SCANCODE_C },
        { ImGuiKey_V, SDL_SCANCODE_V },
        { ImGuiKey_X, SDL_SCANCODE_X },
    };
    for (const auto &key : map)
        io.AddKeyEvent(key.key, keys[key.code]);
    io.AddKeyEvent(ImGuiMod_Ctrl,
                   keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_RCTRL]);
    io.AddKeyEvent(ImGuiMod_Shift,
                   keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]);
}

void StereoOverlayUpdate()
{
    ImGuiContext *host = ImGui::GetCurrentContext();
    host_size = ImGui::GetIO().DisplaySize;
    host_scale = ImGui::GetIO().DisplayFramebufferScale;
    ControllerState pad = {};
    if (bound_controllers[0]) {
        pad = *bound_controllers[0];
        if (pad.type == INPUT_DEVICE_SDL_GAMEPAD)
            xemu_input_update_sdl_controller_state(&pad);
        else if (pad.type == INPUT_DEVICE_SDL_KEYBOARD)
            xemu_input_update_sdl_kbd_controller_state(&pad);
    }
    bool chord = (pad.buttons & CONTROLLER_BUTTON_WHITE) &&
                 (pad.buttons & CONTROLLER_BUTTON_LSTICK) &&
                 pad.axis[CONTROLLER_AXIS_LTRIG] > 16000;
    if (chord && !chord_down)
        toggle_overlay();
    chord_down = chord;
    const bool *keys = SDL_GetKeyboardState(nullptr);
    if (!is_open) {
        bool neutral = !pad.buttons;
        for (int value : pad.axis)
            neutral &= std::abs(value) < 8000;
        for (int i = 0; i < SDL_SCANCODE_COUNT; i++)
            neutral &= !keys[i];
        if (release_pending && neutral) {
            release_pending = false;
            xemu_stereo_set_capture_input(false);
        }
        return;
    }
    if (!overlay_context) {
        overlay_context = ImGui::CreateContext(ImGui::GetIO().Fonts);
        ImGui::SetCurrentContext(overlay_context);
        ImGui::GetStyle() = host->Style;
        // A fixed canvas keeps both output encodings identical after decoding.
        ImGui::GetStyle().ScaleAllSizes(1.0f /
                                        std::max(1.0f, g_viewport_mgr.m_scale));
        ImGuiIO &io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.ConfigFlags = ImGuiConfigFlags_NavEnableKeyboard |
                         ImGuiConfigFlags_NavEnableGamepad;
        io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    }
    ImGui::SetCurrentContext(overlay_context);
    ImGuiIO &io = ImGui::GetIO();
    io.DisplaySize = ImVec2(canvas_width, canvas_height);
    io.DisplayFramebufferScale = ImVec2(1, 1);
    io.DeltaTime = std::max(host->IO.DeltaTime, 0.001f);
    feed_keyboard(io, keys);
    uint32_t buttons = pad.buttons;
    // Keyboard controller mappings use the same logical controls as a gamepad.
    ControllerState keyboard = {};
    keyboard.type = INPUT_DEVICE_SDL_KEYBOARD;
    xemu_input_update_sdl_kbd_controller_state(&keyboard);
    buttons |= keyboard.buttons;
#define BUTTON(key, mask) io.AddKeyEvent(key, !!(buttons & mask))
    BUTTON(ImGuiKey_GamepadFaceDown, CONTROLLER_BUTTON_A);
    BUTTON(ImGuiKey_GamepadFaceRight, CONTROLLER_BUTTON_B);
    BUTTON(ImGuiKey_GamepadDpadUp, CONTROLLER_BUTTON_DPAD_UP);
    BUTTON(ImGuiKey_GamepadDpadDown, CONTROLLER_BUTTON_DPAD_DOWN);
    BUTTON(ImGuiKey_GamepadDpadLeft, CONTROLLER_BUTTON_DPAD_LEFT);
    BUTTON(ImGuiKey_GamepadDpadRight, CONTROLLER_BUTTON_DPAD_RIGHT);
    BUTTON(ImGuiKey_GamepadL1, CONTROLLER_BUTTON_WHITE);
    BUTTON(ImGuiKey_GamepadR1, CONTROLLER_BUTTON_BLACK);
#undef BUTTON
    int x = pad.axis[CONTROLLER_AXIS_LSTICK_X] +
            keyboard.axis[CONTROLLER_AXIS_LSTICK_X];
    int y = pad.axis[CONTROLLER_AXIS_LSTICK_Y] +
            keyboard.axis[CONTROLLER_AXIS_LSTICK_Y];
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickLeft, x < -8000,
                         std::clamp(-x / 32768.0f, 0.0f, 1.0f));
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickRight, x > 8000,
                         std::clamp(x / 32767.0f, 0.0f, 1.0f));
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickUp, y > 8000,
                         std::clamp(y / 32767.0f, 0.0f, 1.0f));
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickDown, y < -8000,
                         std::clamp(-y / 32768.0f, 0.0f, 1.0f));
    float mouse_x, mouse_y;
    SDL_MouseButtonFlags mouse = SDL_GetMouseState(&mouse_x, &mouse_y);
    EyeRect rect = eye_rect(
        xemu_stereo_enabled() && mouse_x >= host_size.x * 0.5f ? 1 : 0);
    io.AddMousePosEvent((mouse_x - rect.offset.x) / rect.scale.x,
                        (mouse_y - rect.offset.y) / rect.scale.y);
    io.AddMouseButtonEvent(0, mouse & SDL_BUTTON_LMASK);
    io.AddMouseButtonEvent(1, mouse & SDL_BUTTON_RMASK);
    ImGui::NewFrame();
    if (!chord && ImGui::IsKeyPressed(ImGuiKey_GamepadL1))
        selected_tab = 0;
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadR1))
        selected_tab = 1;
    draw_settings();
    if ((ImGui::IsKeyPressed(ImGuiKey_Escape) ||
         ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight)) &&
        !ImGui::IsAnyItemActive())
        toggle_overlay();
    ImGui::Render();
    ImGui::SetCurrentContext(host);
}

void StereoOverlayRender(void (*render)(ImDrawData *))
{
    if (!is_open || !overlay_context)
        return;
    ImGuiContext *host = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(overlay_context);
    ImDrawData *source = ImGui::GetDrawData();
    ImGui::SetCurrentContext(host);
    if (!source || !source->Valid)
        return;
    ImDrawData data;
    data.Valid = true;
    data.DisplayPos = ImVec2(0, 0);
    data.DisplaySize = host_size;
    data.FramebufferScale = host_scale;
    int eyes = xemu_stereo_enabled() ? 2 : 1;
    for (int eye = 0; eye < eyes; eye++) {
        EyeRect rect = eye_rect(eye);
        for (ImDrawList *list : source->CmdLists) {
            ImDrawList *copy = list->CloneOutput();
            for (ImDrawVert &vertex : copy->VtxBuffer)
                vertex.pos = vertex.pos * rect.scale + rect.offset;
            for (ImDrawCmd &command : copy->CmdBuffer) {
                command.ClipRect =
                    ImVec4(command.ClipRect.x * rect.scale.x + rect.offset.x,
                           command.ClipRect.y * rect.scale.y + rect.offset.y,
                           command.ClipRect.z * rect.scale.x + rect.offset.x,
                           command.ClipRect.w * rect.scale.y + rect.offset.y);
            }
            data.CmdLists.push_back(copy);
            data.CmdListsCount++;
            data.TotalVtxCount += copy->VtxBuffer.Size;
            data.TotalIdxCount += copy->IdxBuffer.Size;
        }
    }
    render(&data);
    for (ImDrawList *list : data.CmdLists)
        IM_DELETE(list);
}

void StereoOverlayShutdown()
{
    if (is_open)
        xemu_settings_save();
    if (overlay_context) {
        ImGui::DestroyContext(overlay_context);
        overlay_context = nullptr;
    }
    is_open = release_pending = false;
    xemu_stereo_set_capture_input(false);
}
