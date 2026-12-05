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
static bool is_open, chord_down;
enum class CloseControl { None, Shortcut, Chord, Escape, Back };
static CloseControl close_control;
static constexpr uint32_t chord_buttons =
    CONTROLLER_BUTTON_WHITE | CONTROLLER_BUTTON_LSTICK;
static int selected_tab;
static bool focus_first_setting, restore_focus_on_open;
static ImVec2 host_size, host_scale;
static constexpr float canvas_width = 960, canvas_height = 540;

struct EyeRect {
    ImVec2 offset, scale;
};

static EyeRect eye_rect(int eye, ImVec2 canvas)
{
    bool stereo = xemu_stereo_enabled();
    int mode = xemu_stereo_get().mode;
    bool tab = stereo && (mode == CONFIG_DISPLAY_STEREOSCOPY_MODE_HALF_TAB ||
                          mode == CONFIG_DISPLAY_STEREOSCOPY_MODE_FULL_TAB);
    bool full = stereo && (mode == CONFIG_DISPLAY_STEREOSCOPY_MODE_FULL_SBS ||
                           mode == CONFIG_DISPLAY_STEREOSCOPY_MODE_FULL_TAB);
    float aspect = 16.0f / 9.0f;
    if (full) {
        aspect *= tab ? 0.5f : 2.0f;
    }
    float width = host_size.x, height = width / aspect;
    if (height > host_size.y) {
        height = host_size.y;
        width = height * aspect;
    }
    float slot_x = width / (stereo && !tab ? 2 : 1);
    float slot_y = height / (tab ? 2 : 1);
    ImVec2 squeeze(stereo && !tab && !full ? 0.5f : 1.0f,
                   tab && !full ? 0.5f : 1.0f);
    float scale = std::min(slot_x / (canvas.x * squeeze.x),
                           slot_y / (canvas.y * squeeze.y));
    ImVec2 extent = canvas * squeeze * scale;
    float center_x = host_size.x * 0.5f +
                     (stereo && !tab ? (eye - 0.5f) * slot_x : 0);
    float center_y = host_size.y * 0.5f + (tab ? (eye - 0.5f) * slot_y : 0);
    return { ImVec2(center_x - extent.x * 0.5f,
                    center_y - extent.y * 0.5f),
             squeeze * scale };
}

static ImVec2 map_mouse(ImVec2 pos, ImVec2 canvas)
{
    if (pos.x == -FLT_MAX || host_size.x <= 0 || host_size.y <= 0) {
        return pos;
    }
    int mode = xemu_stereo_get().mode;
    bool tab = mode == CONFIG_DISPLAY_STEREOSCOPY_MODE_HALF_TAB ||
               mode == CONFIG_DISPLAY_STEREOSCOPY_MODE_FULL_TAB;
    int eye = xemu_stereo_enabled() &&
                      (tab ? pos.y >= host_size.y * 0.5f :
                             pos.x >= host_size.x * 0.5f) ? 1 : 0;
    EyeRect rect = eye_rect(eye, canvas);
    return (pos - rect.offset) / rect.scale;
}

void StereoPopupMapMouse(bool active)
{
    static bool was_stereo;
    static ImU32 last_mapped_event;
    bool stereo = active && xemu_stereo_enabled();
    if (stereo || was_stereo) {
        ImGuiContext &context = *ImGui::GetCurrentContext();
        host_size = context.IO.DisplaySize;
        bool have_position = false;
        for (ImGuiInputEvent &event : context.InputEventsQueue) {
            if (event.Type == ImGuiInputEventType_MousePos) {
                have_position = true;
                // Input trickling can leave already mapped events queued.
                if (stereo && event.EventId > last_mapped_event) {
                    last_mapped_event = event.EventId;
                    ImVec2 pos = map_mouse(
                        ImVec2(event.MousePos.PosX, event.MousePos.PosY),
                        host_size);
                    event.MousePos.PosX = pos.x;
                    event.MousePos.PosY = pos.y;
                }
            }
        }
        if (!have_position && SDL_GetMouseFocus() == xemu_get_window()) {
            ImVec2 pos;
            SDL_GetMouseState(&pos.x, &pos.y);
            if (stereo) {
                pos = map_mouse(pos, host_size);
            }
            context.IO.AddMousePosEvent(pos.x, pos.y);
            last_mapped_event = context.InputEventsNextEventId - 1;
        }
    }
    was_stereo = stereo;
}

static void toggle_overlay(CloseControl control)
{
    is_open = !is_open;
    bool available = xemu_stereo_available();
    fprintf(stderr, "stereo: overlay %s (rendering %s, mode=%d)%s%s\n",
            is_open ? "opened" : "closed",
            available ? "available" : "unavailable", xemu_stereo_get().mode,
            available ? "" : ": ",
            available ? "" : xemu_stereo_unavailable_reason());
    close_control = is_open ? CloseControl::None : control;
    xemu_stereo_set_capture_input(true);
    xemu_release_guest_keys();
    if (is_open) {
        restore_focus_on_open = true;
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

void StereoOverlayShow()
{
    if (!is_open) {
        toggle_overlay(CloseControl::None);
    }
}

bool StereoOverlayProcessEvent(const SDL_Event *event)
{
    if (event->type == SDL_EVENT_KEY_DOWN && !event->key.repeat &&
        event->key.scancode == SDL_SCANCODE_F1 &&
        (event->key.mod & SDL_KMOD_CTRL) && (event->key.mod & SDL_KMOD_SHIFT)) {
        toggle_overlay(CloseControl::Shortcut);
        return true;
    }
    if (!is_open) {
        return false;
    }
    if (overlay_context) {
        ImGuiContext *previous = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(overlay_context);
        if (event->type == SDL_EVENT_TEXT_INPUT) {
            ImGui::GetIO().AddInputCharactersUTF8(event->text.text);
        } else if (event->type == SDL_EVENT_MOUSE_WHEEL) {
            ImGui::GetIO().AddMouseWheelEvent(-event->wheel.x, event->wheel.y);
        } else if (event->type == SDL_EVENT_WINDOW_FOCUS_GAINED ||
                   event->type == SDL_EVENT_WINDOW_FOCUS_LOST) {
            ImGui::GetIO().AddFocusEvent(event->type ==
                                        SDL_EVENT_WINDOW_FOCUS_GAINED);
        }
        ImGui::SetCurrentContext(previous);
    }
    // The host ImGui context still needs releases for controls held on entry.
    return event->type == SDL_EVENT_KEY_DOWN ||
           event->type == SDL_EVENT_TEXT_INPUT ||
           event->type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
           event->type == SDL_EVENT_MOUSE_WHEEL;
}

static int horizontal_adjustment()
{
    if (!ImGui::IsItemFocused() || ImGui::IsAnyItemActive() ||
        (ImGui::GetItemFlags() & ImGuiItemFlags_Disabled)) {
        return 0;
    }
    bool left = ImGui::IsKeyPressed(ImGuiKey_LeftArrow) ||
                ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft);
    bool right = ImGui::IsKeyPressed(ImGuiKey_RightArrow) ||
                 ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight);
    if (left || right) {
        ImGui::NavMoveRequestCancel();
    }
    return right - left;
}

template <typename T, size_t N>
static bool combo(const char *label, T &value, const char *const (&items)[N])
{
    int selected = value;
    ImGui::Combo(label, &selected, items, N);
    selected = std::clamp(selected + horizontal_adjustment(), 0, int(N) - 1);
    if (selected == value) {
        return false;
    }
    value = static_cast<T>(selected);
    return true;
}

static bool number(const char *label, float &value, float lo, float hi)
{
    bool changed = ImGui::InputFloat(label, &value, 0, 0, "%.1f");
    int direction = horizontal_adjustment();
    if (direction) {
        float magnitude = direction < 0 ? std::nextafter(value, 0.0f) : value;
        float step = magnitude >= 100 ? 10 : magnitude >= 10 ? 1 : 0.1f;
        float next = std::round((value + direction * step) * 10) / 10;
        changed |= next != value;
        value = next;
    }
    if (changed) {
        value = std::isfinite(value) ? std::clamp(value, lo, hi) : lo;
    }
    return changed;
}

static void focus_setting()
{
    if (focus_first_setting) {
        ImGui::SetFocusID(ImGui::GetItemID(), ImGui::GetCurrentWindow());
        ImGui::SetNavCursorVisible(true);
        focus_first_setting = false;
    }
}

static bool slider(const char *label, float &value, float lo, float hi,
                   const char *format, float units)
{
    ImGuiContext &context = *ImGui::GetCurrentContext();
    ImGuiID activate_id = context.NavActivateId;
    // Skip the slider's modal tweak mode. Keep mouse dragging and text entry.
    if (activate_id == ImGui::GetID(label) &&
        (context.NavActivateFlags & ImGuiActivateFlags_PreferTweak)) {
        context.NavActivateId = 0;
    }
    bool changed = ImGui::SliderFloat(label, &value, lo, hi, format,
                                      ImGuiSliderFlags_AlwaysClamp);
    context.NavActivateId = activate_id;
    int direction = horizontal_adjustment();
    if (direction) {
        float step = std::max(1.0f, std::round((hi - lo) * units / 100));
        float next = std::clamp(
            std::round(value * units + direction * step) / units, lo, hi);
        changed |= next != value;
        value = next;
    }
    return changed;
}

template <typename T>
static bool effect(const char *label, T &value, float lo, float hi)
{
    if constexpr (std::is_same_v<T, bool>) {
        return ImGui::Checkbox(label, &value);
    } else {
        if (hi >= 10) {
            return slider(label, value, lo, hi, "%.0f", 1);
        }
        if (hi <= 0.1f) {
            return slider(label, value, lo, hi, "%.4f", 10000);
        }
        return slider(label, value, lo, hi, "%.3f", 1000);
    }
}

static void draw_settings()
{
    auto &config = g_config.display.stereoscopy;
    bool changed = false;

    constexpr float width = 460 * 0.7f * 0.85f;
    float x = (canvas_width - width) * 0.5f;
    if (config.placement == CONFIG_DISPLAY_STEREOSCOPY_PLACEMENT_LEFT) {
        x = 20;
    } else if (config.placement == CONFIG_DISPLAY_STEREOSCOPY_PLACEMENT_RIGHT) {
        x = canvas_width - width - 20;
    }
    ImGui::SetNextWindowPos(ImVec2(x, 12));
    ImGui::SetNextWindowSize(ImVec2(width, 516));
    ImGui::SetNextWindowBgAlpha(0.75f);
    if (focus_first_setting || restore_focus_on_open) {
        ImGui::ClosePopupsOverWindow(nullptr, false);
        ImGui::ClearActiveID();
    }
    if (focus_first_setting) {
        ImGui::SetNextWindowFocus();
    }
    ImGui::Begin("Stereo & Video", nullptr,
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoCollapse);
    if (restore_focus_on_open || !ImGui::GetCurrentContext()->NavWindow) {
        // FocusWindow restores the last item without reinitializing navigation.
        ImGui::FocusWindow(ImGui::GetCurrentWindow());
        focus_first_setting |= ImGui::GetCurrentContext()->NavId == 0;
        ImGui::SetNavCursorVisible(true);
        restore_focus_on_open = false;
    }
    if (!xemu_stereo_available()) {
        ImGui::TextUnformatted("Stereo rendering unavailable");
        ImGui::TextWrapped("%s", xemu_stereo_unavailable_reason());
        ImGui::Separator();
    }
    ImGui::TextColored(ImGui::GetStyleColorVec4(selected_tab == 0 ?
                           ImGuiCol_Text : ImGuiCol_TextDisabled),
                      "Video & Stereo (L1)");
    ImGui::SameLine();
    ImGui::TextColored(ImGui::GetStyleColorVec4(selected_tab == 1 ?
                           ImGuiCol_Text : ImGuiCol_TextDisabled),
                      "Shader (R1)");
    ImGui::Separator();
    ImGui::PushID(selected_tab);
    ImGui::PushItemWidth(90);
    if (!selected_tab) {
        static const float scales[] = { 0.25f, 0.5f, 0.75f, 1, 2, 3, 4 };
        int scale = 3;
        for (unsigned i = 0; i < std::size(scales); i++) {
            if (scales[i] == g_config.display.quality.surface_scale)
                scale = i;
        }
        if (combo("Resolution Scale", scale,
                  { "0.25x", "0.5x", "0.75x", "1x", "2x", "3x", "4x" })) {
            nv2a_set_surface_scale_factor(scales[scale]);
            changed = true;
        }
        focus_setting();
        changed |= combo("Downsampling", g_config.display.quality.downsampling,
                         { "Off", "Box (SSAA)", "Nearest", "Bilinear" });
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Vulkan: reduce to native resolution before the "
                              "window Filter. Inactive at 1x or below.\n"
                              "Box averages all samples for antialiasing; "
                              "Nearest does not average samples.\n"
                              "Active downsampling bypasses MetalFX and "
                              "frame interpolation.");
        }
        changed |= combo("Aspect Ratio", g_config.display.ui.aspect_ratio,
                         { "Native", "Auto", "4:3", "16:9" });
        changed |= combo("Filter", g_config.display.filtering,
                         { "Linear", "Nearest", "FSR", "Bicubic", "Lanczos" });
        ImGui::Separator();
        changed |= combo("Stereoscopic 3D Mode", config.mode,
                         { "Off", "Half SBS (Side-by-Side)",
                           "Full SBS (Side-by-Side)", "Half TAB (Top-and-Bottom)",
                           "Full TAB (Top-and-Bottom)" });
        changed |= combo("Dominant Eye", config.dominant_eye,
                         { "None", "Left", "Right" });
        changed |= ImGui::Checkbox("Swap Eyes", &config.swap_eyes);
        changed |= number("Separation", config.separation, 0, 100);
        changed |= number("Convergence", config.convergence, 0, 1000);
        changed |= combo("UI Detection", config.ui_detection,
                         { "Off", "Safe", "Advanced", "Unsafe" });
        ImGui::BeginDisabled(config.ui_detection ==
                             CONFIG_DISPLAY_STEREOSCOPY_UI_DETECTION_OFF);
        changed |= slider("UI Depth", config.ui_depth, -100, 100, "%.0f", 1);
        changed |= slider("Second Layer Parallax",
                          config.second_layer_parallax, -100, 100, "%.0f", 1);
        ImGui::EndDisabled();
        bool uses_ui_threshold =
            config.ui_detection == CONFIG_DISPLAY_STEREOSCOPY_UI_DETECTION_ADVANCED ||
            config.ui_detection == CONFIG_DISPLAY_STEREOSCOPY_UI_DETECTION_UNSAFE;
        ImGui::BeginDisabled(!uses_ui_threshold);
        changed |= slider("UI Detection Threshold", config.ui_threshold,
                          0, 1000, "%.0f", 1);
        ImGui::EndDisabled();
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
        if (xemu_stereo_enabled()) {
            ImGui::TextWrapped("MetalFX and frame interpolation are bypassed "
                               "while stereo is active.");
        }
        changed |= combo("Placement", config.placement,
                         { "Left", "Center", "Right" });
    } else {
#define X(name, label, lo, hi)                                    \
    changed |= effect(label, config.name, lo, hi);                \
    focus_setting();
        XEMU_STEREO_EFFECTS(X)
#undef X
    }
    ImGui::PopItemWidth();
    ImGui::PopID();
    ImGui::NavMoveRequestTryWrapping(ImGui::GetCurrentWindow(),
                                    ImGuiNavMoveFlags_LoopY);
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
    bool chord = (pad.buttons & chord_buttons) == chord_buttons &&
                 pad.axis[CONTROLLER_AXIS_LTRIG] > 16000;
    if (chord && !chord_down)
        toggle_overlay(CloseControl::Chord);
    chord_down = chord;
    const bool *keys = SDL_GetKeyboardState(nullptr);
    uint32_t buttons = pad.buttons;
    if (is_open || close_control == CloseControl::Back) {
        // Keyboard controller mappings use the same logical controls.
        ControllerState keyboard = {};
        keyboard.type = INPUT_DEVICE_SDL_KEYBOARD;
        xemu_input_update_sdl_kbd_controller_state(&keyboard);
        buttons |= keyboard.buttons;
    }
    if (!is_open) {
        bool held;
        switch (close_control) {
        case CloseControl::None:
            return;
        case CloseControl::Shortcut:
            held = keys[SDL_SCANCODE_F1];
            break;
        case CloseControl::Chord:
            held = (pad.buttons & chord_buttons) ||
                   pad.axis[CONTROLLER_AXIS_LTRIG] > 8000;
            break;
        case CloseControl::Escape:
            held = keys[SDL_SCANCODE_ESCAPE];
            break;
        case CloseControl::Back:
            held = buttons & CONTROLLER_BUTTON_B;
            break;
        }
        if (!held) {
            close_control = CloseControl::None;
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
        ImGui::GetStyle().FramePadding.y = 2;
        ImGui::GetStyle().ItemSpacing.y = 2;
        ImGuiIO &io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.ConfigFlags = ImGuiConfigFlags_NavEnableKeyboard |
                         ImGuiConfigFlags_NavEnableGamepad;
        io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
        io.ConfigNavEscapeClearFocusItem = false;
        focus_first_setting = true;
    }
    ImGui::SetCurrentContext(overlay_context);
    ImGuiIO &io = ImGui::GetIO();
    io.FontGlobalScale = 15.0f / ImGui::GetDefaultFont()->FontSize;
    io.DisplaySize = ImVec2(canvas_width, canvas_height);
    io.DisplayFramebufferScale = ImVec2(1, 1);
    io.DeltaTime = std::max(host->IO.DeltaTime, 0.001f);
    feed_keyboard(io, keys);
#define BUTTON(key, mask) io.AddKeyEvent(key, !!(buttons & mask))
    BUTTON(ImGuiKey_GamepadFaceDown, CONTROLLER_BUTTON_A);
    BUTTON(ImGuiKey_GamepadFaceRight, CONTROLLER_BUTTON_B);
    BUTTON(ImGuiKey_GamepadFaceUp, CONTROLLER_BUTTON_Y);
    BUTTON(ImGuiKey_GamepadDpadUp, CONTROLLER_BUTTON_DPAD_UP);
    BUTTON(ImGuiKey_GamepadDpadDown, CONTROLLER_BUTTON_DPAD_DOWN);
    BUTTON(ImGuiKey_GamepadDpadLeft, CONTROLLER_BUTTON_DPAD_LEFT);
    BUTTON(ImGuiKey_GamepadDpadRight, CONTROLLER_BUTTON_DPAD_RIGHT);
    BUTTON(ImGuiKey_GamepadL1, CONTROLLER_BUTTON_WHITE);
    BUTTON(ImGuiKey_GamepadR1, CONTROLLER_BUTTON_BLACK);
#undef BUTTON
    float mouse_x, mouse_y;
    SDL_MouseButtonFlags mouse = SDL_GetMouseState(&mouse_x, &mouse_y);
    ImVec2 pos = map_mouse(ImVec2(mouse_x, mouse_y),
                          ImVec2(canvas_width, canvas_height));
    io.AddMousePosEvent(pos.x, pos.y);
    io.AddMouseButtonEvent(0, mouse & SDL_BUTTON_LMASK);
    io.AddMouseButtonEvent(1, mouse & SDL_BUTTON_RMASK);
    bool was_editing = ImGui::IsAnyItemActive() ||
                       ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
    ImGui::NewFrame();
    int tab = selected_tab;
    if (!chord && ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false)) {
        tab = 0;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false)) {
        tab = 1;
    }
    focus_first_setting |= tab != selected_tab;
    selected_tab = tab;
    draw_settings();
    if (!was_editing) {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            toggle_overlay(CloseControl::Escape);
        } else if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
            toggle_overlay(CloseControl::Back);
        }
    }
    ImGui::Render();
    ImGui::SetCurrentContext(host);
}

static ImDrawList *copy_for_eye(const ImDrawList *list, const EyeRect &rect)
{
    ImDrawList *copy = list->CloneOutput();
    for (ImDrawVert &vertex : copy->VtxBuffer) {
        vertex.pos = vertex.pos * rect.scale + rect.offset;
    }
    for (ImDrawCmd &command : copy->CmdBuffer) {
        command.ClipRect =
            ImVec4(command.ClipRect.x * rect.scale.x + rect.offset.x,
                   command.ClipRect.y * rect.scale.y + rect.offset.y,
                   command.ClipRect.z * rect.scale.x + rect.offset.x,
                   command.ClipRect.w * rect.scale.y + rect.offset.y);
    }
    return copy;
}

static void add_draw_list(ImDrawData &data, ImDrawList *list)
{
    data.CmdLists.push_back(list);
    data.CmdListsCount++;
    data.TotalVtxCount += list->VtxBuffer.Size;
    data.TotalIdxCount += list->IdxBuffer.Size;
}

void StereoPopupRender(void (*render)(ImDrawData *), ImDrawData *source,
                       bool (*is_popup_list)(const ImDrawList *))
{
    if (!xemu_stereo_enabled() || source->DisplaySize.x <= 0 ||
        source->DisplaySize.y <= 0) {
        render(source);
        return;
    }
    ImDrawData data;
    data.Valid = source->Valid;
    data.DisplayPos = source->DisplayPos;
    data.DisplaySize = source->DisplaySize;
    data.FramebufferScale = source->FramebufferScale;
    data.OwnerViewport = source->OwnerViewport;
    host_size = data.DisplaySize;
    EyeRect eyes[] = { eye_rect(0, host_size), eye_rect(1, host_size) };
    ImVector<ImDrawList *> copies;
    for (ImDrawList *list : source->CmdLists) {
        if (is_popup_list(list)) {
            for (const EyeRect &eye : eyes) {
                ImDrawList *copy = copy_for_eye(list, eye);
                copies.push_back(copy);
                add_draw_list(data, copy);
            }
        } else {
            add_draw_list(data, list);
        }
    }
    render(&data);
    for (ImDrawList *copy : copies) {
        IM_DELETE(copy);
    }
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
        EyeRect rect = eye_rect(eye, ImVec2(canvas_width, canvas_height));
        for (ImDrawList *list : source->CmdLists) {
            add_draw_list(data, copy_for_eye(list, rect));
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
    is_open = chord_down = false;
    close_control = CloseControl::None;
    xemu_stereo_set_capture_input(false);
}
