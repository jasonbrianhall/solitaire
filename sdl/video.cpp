#include "video.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace video {

static SDL_Window *win;
static int lastW, lastH;
static bool fullscreen;

#ifdef __DJGPP__
static const bool DOS = true;
#else
static const bool DOS = false;
#endif

SDL_Window *window() { return win; }

static SDL_Surface *surface() { return win ? SDL_GetWindowSurface(win) : nullptr; }

int width() {
  SDL_Surface *s = surface();
  return s ? s->w : 0;
}
int height() {
  SDL_Surface *s = surface();
  return s ? s->h : 0;
}

bool sizeChanged() {
  int w = width(), h = height();
  if (w != lastW || h != lastH) {
    lastW = w;
    lastH = h;
    return true;
  }
  return false;
}

bool drawsOwnCursor() { return DOS; }
bool canFullscreen() { return !DOS; }

void toggleFullscreen() {
  if (DOS || !win) return;
  fullscreen = !fullscreen;
  SDL_SetWindowFullscreen(win, fullscreen);
  SDL_SyncWindow(win);
}

// ---------------------------------------------------------------- modes
static int bppRank(int bpp) {
  switch (bpp) {
    case 16: return 4;   // least to copy
    case 32: return 3;
    case 15: return 2;
    case 24: return 1;
    default: return 0;
  }
}

static std::vector<Mode> modeList;
static std::vector<SDL_DisplayMode> sdlModes;

static void listModes() {
  modeList.clear();
  sdlModes.clear();
  if (!DOS) {
    static const int sizes[][2] = {{640, 480}, {800, 600}, {1024, 768}, {1280, 960}, {1600, 1200}};
    for (auto &s : sizes) {
      Mode m = {s[0], s[1], 32, ""};
      char buf[64];
      snprintf(buf, sizeof buf, "%dx%d window", s[0], s[1]);
      m.name = buf;
      modeList.push_back(m);
    }
    return;
  }
  int count = 0;
  SDL_DisplayMode **ms = SDL_GetFullscreenDisplayModes(SDL_GetPrimaryDisplay(), &count);
  if (!ms) return;
  for (int i = 0; i < count; ++i) {
    const SDL_DisplayMode *d = ms[i];
    if (SDL_ISPIXELFORMAT_INDEXED(d->format)) continue;   // hicolor only
    if (d->w < 640 || d->h < 480) continue;
    int bpp = SDL_BITSPERPIXEL(d->format);
    bool dup = false;
    for (const Mode &m : modeList)
      if (m.w == d->w && m.h == d->h && m.bpp == bpp) dup = true;
    if (dup) continue;
    char buf[64];
    snprintf(buf, sizeof buf, "%dx%d, %d-bit", d->w, d->h, bpp);
    modeList.push_back({d->w, d->h, bpp, buf});
    sdlModes.push_back(*d);
  }
  SDL_free(ms);
  // size, then depth
  for (size_t i = 1; i < modeList.size(); ++i)
    for (size_t k = i; k > 0; --k) {
      Mode &a = modeList[k - 1], &b = modeList[k];
      long sa = (long)a.w * a.h, sb = (long)b.w * b.h;
      if (sa > sb || (sa == sb && a.bpp > b.bpp)) {
        std::swap(a, b);
        std::swap(sdlModes[k - 1], sdlModes[k]);
      } else {
        break;
      }
    }
}

std::vector<Mode> modes() {
  if (modeList.empty()) listModes();
  return modeList;
}

// Index of the best mode for "WxHxB" (any part may be 0), or the default
static int pickMode(const char *want) {
  int ww = 0, wh = 0, wb = 0;
  if (want && *want) sscanf(want, "%dx%dx%d", &ww, &wh, &wb);
  int best = -1;
  long bestScore = -1;
  for (size_t i = 0; i < modeList.size(); ++i) {
    const Mode &m = modeList[i];
    long score;
    if (ww > 0) {
      score = 1000000 - labs((long)m.w * m.h - (long)ww * wh) / 4;
      if (m.w == ww && m.h == wh) score += 1000000;
      if (wb && m.bpp == wb) score += 500000;
      score += bppRank(m.bpp);
    } else {
      // 800x600 (room for the cards, little to copy), then 1024x768, then
      // the smallest that's at least 640x480
      score = 0;
      if (m.w == 800 && m.h == 600) score += 3000000;
      else if (m.w == 1024 && m.h == 768) score += 2000000;
      score += 1000000 - ((long)m.w * m.h) / 4;
      score += bppRank(m.bpp) * 10;
    }
    if (score > bestScore) { bestScore = score; best = (int)i; }
  }
  return best;
}

bool open(const char *title, const std::string &preferred) {
  if (DOS) {
    // straight copies to video memory, no vsync wait: the game only sends
    // the parts of the screen that changed
#ifdef SDL_HINT_DOS_ALLOW_DIRECT_FRAMEBUFFER   // WarpNES's SDL3 (DOS port) only
    SDL_SetHint(SDL_HINT_DOS_ALLOW_DIRECT_FRAMEBUFFER, "1");
#endif
    listModes();
    const char *env = getenv("SOLITAIRE_VIDEO");
    int idx = pickMode(env && *env ? env : preferred.c_str());
    if (idx < 0) {
      SDL_SetError("no VESA hicolor mode of 640x480 or more (a VESA BIOS or UniVBE is needed)");
      return false;
    }
    const Mode &m = modeList[idx];
    win = SDL_CreateWindow(title, m.w, m.h, SDL_WINDOW_FULLSCREEN);
    if (!win) return false;
    SDL_SetWindowFullscreenMode(win, &sdlModes[idx]);
    SDL_SyncWindow(win);
    SDL_HideCursor();   // the game draws its own
  } else {
    int w = 1024, h = 768;
    if (!preferred.empty()) sscanf(preferred.c_str(), "%dx%d", &w, &h);
    if (w < 640) w = 640;
    if (h < 480) h = 480;
    win = SDL_CreateWindow(title, w, h, SDL_WINDOW_RESIZABLE);
    if (!win) return false;
  }
  SDL_Surface *s = surface();
  if (!s) return false;
  printf("Video: %dx%d, %d bits\n", s->w, s->h, SDL_BITSPERPIXEL(s->format));
  return true;
}

void close() {
  if (win) SDL_DestroyWindow(win);
  win = nullptr;
}

int currentMode() {
  modes();
  SDL_Surface *s = surface();
  if (!s) return -1;
  int bpp = DOS ? SDL_BITSPERPIXEL(s->format) : 32;
  for (size_t i = 0; i < modeList.size(); ++i)
    if (modeList[i].w == s->w && modeList[i].h == s->h && modeList[i].bpp == bpp) return (int)i;
  return -1;
}

bool setMode(int index) {
  modes();
  if (index < 0 || index >= (int)modeList.size()) return false;
  if (!DOS) {
    if (fullscreen) toggleFullscreen();
    SDL_SetWindowSize(win, modeList[index].w, modeList[index].h);
    SDL_SyncWindow(win);
    return true;
  }
  if (!SDL_SetWindowFullscreenMode(win, &sdlModes[index])) return false;
  SDL_SyncWindow(win);
  SDL_Surface *s = surface();
  return s && s->w == modeList[index].w && s->h == modeList[index].h;
}

std::string modeId() {
  SDL_Surface *s = surface();
  if (!s) return "";
  char buf[48];
  snprintf(buf, sizeof buf, "%dx%dx%d", s->w, s->h, DOS ? (int)SDL_BITSPERPIXEL(s->format) : 32);
  return buf;
}

// ---------------------------------------------------------------- present
static void convertRect(const Surface &fb, SDL_Surface *s, Rect r) {
  Uint8 *base = (Uint8 *)s->pixels;
  int bpp = SDL_BYTESPERPIXEL(s->format);
  for (int y = r.y; y < r.y + r.h; ++y) {
    const uint32_t *src = fb.row(y) + r.x;
    Uint8 *dst = base + (size_t)y * s->pitch + (size_t)r.x * bpp;
    switch (s->format) {
      case SDL_PIXELFORMAT_XRGB8888:
      case SDL_PIXELFORMAT_ARGB8888:
        memcpy(dst, src, r.w * 4);
        break;
      case SDL_PIXELFORMAT_RGB565: {
        Uint16 *d = (Uint16 *)dst;
        for (int x = 0; x < r.w; ++x) {
          uint32_t c = src[x];
          d[x] = (Uint16)(((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F));
        }
      } break;
      case SDL_PIXELFORMAT_XRGB1555: {
        Uint16 *d = (Uint16 *)dst;
        for (int x = 0; x < r.w; ++x) {
          uint32_t c = src[x];
          d[x] = (Uint16)(((c >> 9) & 0x7C00) | ((c >> 6) & 0x03E0) | ((c >> 3) & 0x001F));
        }
      } break;
      case SDL_PIXELFORMAT_RGB24:   // R, G, B in memory
      case SDL_PIXELFORMAT_BGR24: { // B, G, R in memory
        bool bgr = s->format == SDL_PIXELFORMAT_BGR24;
        for (int x = 0; x < r.w; ++x, dst += 3) {
          uint32_t c = src[x];
          Uint8 R = (Uint8)(c >> 16), G = (Uint8)(c >> 8), B = (Uint8)c;
          dst[0] = bgr ? B : R; dst[1] = G; dst[2] = bgr ? R : B;
        }
      } break;
      default:
        SDL_ConvertPixels(r.w, 1, SDL_PIXELFORMAT_XRGB8888, src, r.w * 4, s->format, dst, s->pitch);
        break;
    }
  }
}

void present(const Surface &fb, const std::vector<Rect> &rects) {
  SDL_Surface *s = surface();
  if (!s || rects.empty()) return;
  if (SDL_MUSTLOCK(s)) SDL_LockSurface(s);
  std::vector<SDL_Rect> out;
  Rect bounds(0, 0, std::min(s->w, fb.w), std::min(s->h, fb.h));
  for (Rect r : rects) {
    r = r.intersect(bounds);
    if (r.empty()) continue;
    convertRect(fb, s, r);
    out.push_back({r.x, r.y, r.w, r.h});
  }
  if (SDL_MUSTLOCK(s)) SDL_UnlockSurface(s);
  if (!out.empty()) SDL_UpdateWindowSurfaceRects(win, out.data(), (int)out.size());
}

}  // namespace video
