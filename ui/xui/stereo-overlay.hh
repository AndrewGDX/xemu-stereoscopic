// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <SDL3/SDL.h>

bool StereoOverlayProcessEvent(const SDL_Event *event);
void StereoOverlayUpdate();
struct ImDrawData;
struct ImDrawList;
void StereoPopupMapMouse(bool active);
void StereoPopupRender(void (*render)(ImDrawData *), ImDrawData *source,
                       bool (*is_popup_list)(const ImDrawList *));
void StereoOverlayRender(void (*render)(ImDrawData *));
void StereoOverlayShutdown();
bool StereoOverlayOpen();
void StereoOverlayShow();
