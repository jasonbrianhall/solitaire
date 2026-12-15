/*
 * The screen for the SDL front end. The game draws into a 32-bit Surface;
 * video::present copies the changed parts to the window surface in whatever
 * format it has (15/16/24/32-bit).
 *
 * MS-DOS (SDL3's DOS port): the window is the whole screen in a VESA mode,
 * chosen from SOLITAIRE_VIDEO (e.g. SET SOLITAIRE_VIDEO=800x600x16), else the
 * saved choice, else 800x600 (or the nearest hicolor mode). Elsewhere: a
 * resizable window (F11: full screen).
 */
#pragma once

#include <SDL3/SDL.h>

#include <string>
#include <vector>

#include "gfx.h"

namespace video {

bool open(const char *title, const std::string &preferredMode);
void close();
SDL_Window *window();
// Size of the screen (window); changes on resize or mode change
int width();
int height();
// true: the screen size changed since the last call
bool sizeChanged();
void present(const Surface &fb, const std::vector<Rect> &rects);

// Display modes offered in Options > Display Mode
struct Mode { int w, h, bpp; std::string name; };
std::vector<Mode> modes();
int currentMode();                 // index in modes(), or -1
bool setMode(int index);           // false: SDL_GetError() says why
std::string modeId();              // "800x600x16" (saved in the settings)

bool canFullscreen();              // desktop builds
void toggleFullscreen();
bool drawsOwnCursor();             // DOS: no hardware/OS mouse pointer

}  // namespace video
