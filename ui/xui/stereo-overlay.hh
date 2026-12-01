// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <SDL3/SDL.h>

bool StereoOverlayProcessEvent(const SDL_Event *event);
void StereoOverlayUpdate();
struct ImDrawData;
void StereoOverlayRender(void (*render)(ImDrawData *));
void StereoOverlayShutdown();
bool StereoOverlayOpen();
