/*
 * Software drawing for the SDL front end: 32-bit surfaces (0xAARRGGBB),
 * rectangles, rounded rectangles, alpha blits and antialiased text.
 *
 * Everything is drawn by the program itself, so it looks and works the same
 * on MS-DOS (SDL3's DOS port: a VESA framebuffer and nothing else) and on
 * Linux/Windows.
 */
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct FontData;

struct Rect {
  int x = 0, y = 0, w = 0, h = 0;
  Rect() {}
  Rect(int x_, int y_, int w_, int h_) : x(x_), y(y_), w(w_), h(h_) {}
  bool empty() const { return w <= 0 || h <= 0; }
  bool contains(int px, int py) const {
    return px >= x && py >= y && px < x + w && py < y + h;
  }
  Rect intersect(const Rect &o) const;
  Rect unite(const Rect &o) const;   // bounding box (an empty one is ignored)
  int area() const { return empty() ? 0 : w * h; }
};

static inline uint32_t rgb(int r, int g, int b) {
  return 0xFF000000u | (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
}
static inline uint32_t rgba(int r, int g, int b, int a) {
  return (uint32_t)a << 24 | (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
}

struct Surface {
  int w = 0, h = 0;
  std::vector<uint32_t> px;
  Rect clip;   // drawing is limited to this (set by resize to the whole surface)

  Surface() {}
  Surface(int w_, int h_) { resize(w_, h_); }
  void resize(int w_, int h_);
  uint32_t *row(int y) { return &px[(size_t)y * w]; }
  const uint32_t *row(int y) const { return &px[(size_t)y * w]; }
  void resetClip() { clip = Rect(0, 0, w, h); }
};

namespace gfx {

void fill(Surface &s, Rect r, uint32_t color);
// color's alpha blends it over what is there
void fillBlend(Surface &s, Rect r, uint32_t color);
// Vertical gradient from top to bottom colour
void fillGradient(Surface &s, Rect r, uint32_t top, uint32_t bottom);
void frame(Surface &s, Rect r, uint32_t color, int thickness = 1);
// Antialiased rounded rectangle, filled (blended by color's alpha)
void fillRound(Surface &s, Rect r, int radius, uint32_t color);
// Antialiased rounded outline
void frameRound(Surface &s, Rect r, int radius, uint32_t color, int thickness = 1);
// Copy src (with its alpha) onto s at x,y; alpha 0-255 fades the whole picture
void blit(Surface &s, const Surface &src, int x, int y, int alpha = 255);
// Draw the part 'from' of src turned by angle (radians) around its centre,
// which lands at (cx, cy). Returns the area it may have touched.
Rect blitRotated(Surface &s, const Surface &src, Rect from, float cx, float cy, float angle);
// Copy a part of src without blending
void copy(Surface &s, const Surface &src, Rect from, int x, int y);
// Darken/lighten/tint the area: color's alpha is the strength
inline void tint(Surface &s, Rect r, uint32_t color) { fillBlend(s, r, color); }

// Text. Fonts: ui, uib (bold), big (bold, larger). Characters 1-4 are the
// suit symbols (clubs, diamonds, hearts, spades). '\n' starts a new line.
const FontData &fontUI();
const FontData &fontBold();
const FontData &fontBig();
int textWidth(const FontData &f, const std::string &text);
int lineHeight(const FontData &f);
// Returns the width drawn. y is the top of the line.
int text(Surface &s, const FontData &f, int x, int y, const std::string &str, uint32_t color);
void textCentered(Surface &s, const FontData &f, Rect r, const std::string &str, uint32_t color);
// Draws str scaled up by an integer factor (for big rank letters on drawn cards)
void textScaled(Surface &s, const FontData &f, int x, int y, const std::string &str,
                uint32_t color, int scale);
// Words wrapped to width; returns the height used (draws nothing if !draw)
int textWrapped(Surface *s, const FontData &f, int x, int y, int width,
                const std::string &str, uint32_t color);

// Box-filter resize of an RGBA picture (straight alpha) to w x h
void resample(const uint32_t *src, int sw, int sh, Surface &dst, int w, int h);

}  // namespace gfx
