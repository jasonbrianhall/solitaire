#include "gfx.h"
#include "font_data.h"

#include <algorithm>
#include <cmath>
#include <cstring>

Rect Rect::intersect(const Rect &o) const {
  int x0 = std::max(x, o.x), y0 = std::max(y, o.y);
  int x1 = std::min(x + w, o.x + o.w), y1 = std::min(y + h, o.y + o.h);
  if (x1 <= x0 || y1 <= y0) return Rect();
  return Rect(x0, y0, x1 - x0, y1 - y0);
}

Rect Rect::unite(const Rect &o) const {
  if (o.empty()) return *this;
  if (empty()) return o;
  int x0 = std::min(x, o.x), y0 = std::min(y, o.y);
  int x1 = std::max(x + w, o.x + o.w), y1 = std::max(y + h, o.y + o.h);
  return Rect(x0, y0, x1 - x0, y1 - y0);
}

void Surface::resize(int w_, int h_) {
  w = w_ > 0 ? w_ : 0;
  h = h_ > 0 ? h_ : 0;
  px.assign((size_t)w * h, 0);
  resetClip();
}

namespace gfx {

// src (straight alpha a, 0-255) over dst
static inline uint32_t over(uint32_t dst, uint32_t src, unsigned a) {
  if (a == 0) return dst;
  if (a >= 255) return src | 0xFF000000u;
  unsigned da = dst >> 24;
  if (da == 255) {
    unsigned ia = 255 - a;
    unsigned rb = ((src & 0xFF00FF) * a + (dst & 0xFF00FF) * ia + 0x800080) >> 8;
    unsigned g = ((src & 0x00FF00) * a + (dst & 0x00FF00) * ia + 0x008000) >> 8;
    return 0xFF000000u | (rb & 0xFF00FF) | (g & 0x00FF00);
  }
  // general case (drawing onto a picture with transparent parts)
  unsigned oa = a + da * (255 - a) / 255;
  if (oa == 0) return 0;
  unsigned dw = da * (255 - a) / 255;
  unsigned r = (((src >> 16) & 255) * a + ((dst >> 16) & 255) * dw) / oa;
  unsigned g = (((src >> 8) & 255) * a + ((dst >> 8) & 255) * dw) / oa;
  unsigned b = ((src & 255) * a + (dst & 255) * dw) / oa;
  return oa << 24 | r << 16 | g << 8 | b;
}

void fill(Surface &s, Rect r, uint32_t color) {
  r = r.intersect(s.clip);
  if (r.empty()) return;
  for (int y = r.y; y < r.y + r.h; ++y) {
    uint32_t *p = s.row(y) + r.x;
    std::fill(p, p + r.w, color);
  }
}

void fillBlend(Surface &s, Rect r, uint32_t color) {
  unsigned a = color >> 24;
  if (a >= 255) { fill(s, r, color); return; }
  r = r.intersect(s.clip);
  if (r.empty() || a == 0) return;
  for (int y = r.y; y < r.y + r.h; ++y) {
    uint32_t *p = s.row(y) + r.x;
    for (int x = 0; x < r.w; ++x) p[x] = over(p[x], color, a);
  }
}

void fillGradient(Surface &s, Rect r, uint32_t top, uint32_t bottom) {
  Rect c = r.intersect(s.clip);
  if (c.empty()) return;
  int span = r.h > 1 ? r.h - 1 : 1;
  for (int y = c.y; y < c.y + c.h; ++y) {
    int t = (y - r.y) * 256 / span;
    int R = (((top >> 16) & 255) * (256 - t) + ((bottom >> 16) & 255) * t) >> 8;
    int G = (((top >> 8) & 255) * (256 - t) + ((bottom >> 8) & 255) * t) >> 8;
    int B = ((top & 255) * (256 - t) + (bottom & 255) * t) >> 8;
    uint32_t *p = s.row(y) + c.x;
    std::fill(p, p + c.w, rgb(R, G, B));
  }
}

void frame(Surface &s, Rect r, uint32_t color, int t) {
  fillBlend(s, Rect(r.x, r.y, r.w, t), color);
  fillBlend(s, Rect(r.x, r.y + r.h - t, r.w, t), color);
  fillBlend(s, Rect(r.x, r.y + t, t, r.h - 2 * t), color);
  fillBlend(s, Rect(r.x + r.w - t, r.y + t, t, r.h - 2 * t), color);
}

// Signed distance from pixel centre to the rounded rectangle's edge
static inline float roundDist(float px, float py, float hw, float hh, float rad) {
  float qx = std::fabs(px) - (hw - rad), qy = std::fabs(py) - (hh - rad);
  float mx = qx > 0 ? qx : 0, my = qy > 0 ? qy : 0;
  float inside = std::min(std::max(qx, qy), 0.0f);
  return std::sqrt(mx * mx + my * my) + inside - rad;
}

static void roundShape(Surface &s, Rect r, int radius, uint32_t color, int thickness) {
  if (r.empty()) return;
  radius = std::max(0, std::min(radius, std::min(r.w, r.h) / 2));
  Rect c = r.intersect(s.clip);
  if (c.empty()) return;
  unsigned ca = color >> 24;
  float hw = r.w * 0.5f, hh = r.h * 0.5f;
  float cx = r.x + hw, cy = r.y + hh;
  int edge = std::max(radius, thickness) + 1;
  for (int y = c.y; y < c.y + c.h; ++y) {
    uint32_t *p = s.row(y);
    bool bandY = (y - r.y) < edge || (r.y + r.h - 1 - y) < edge;
    for (int x = c.x; x < c.x + c.w; ++x) {
      bool near = bandY || (x - r.x) < edge || (r.x + r.w - 1 - x) < edge;
      float cov;
      if (!near) {
        if (thickness > 0) continue;   // inside of an outline
        cov = 1.0f;
      } else {
        float d = roundDist(x + 0.5f - cx, y + 0.5f - cy, hw, hh, (float)radius);
        float outer = 0.5f - d;
        cov = outer < 0 ? 0 : (outer > 1 ? 1 : outer);
        if (thickness > 0) {
          float inner = 0.5f - (d + thickness);
          inner = inner < 0 ? 0 : (inner > 1 ? 1 : inner);
          cov -= inner;
        }
      }
      if (cov <= 0) continue;
      unsigned a = (unsigned)(cov * ca + 0.5f);
      p[x] = over(p[x], color, a);
    }
  }
}

void fillRound(Surface &s, Rect r, int radius, uint32_t color) { roundShape(s, r, radius, color, 0); }
void frameRound(Surface &s, Rect r, int radius, uint32_t color, int t) {
  roundShape(s, r, radius, color, t < 1 ? 1 : t);
}

void blit(Surface &s, const Surface &src, int x, int y, int alpha) {
  Rect r = Rect(x, y, src.w, src.h).intersect(s.clip);
  if (r.empty() || alpha <= 0) return;
  for (int yy = r.y; yy < r.y + r.h; ++yy) {
    const uint32_t *sp = src.row(yy - y) + (r.x - x);
    uint32_t *dp = s.row(yy) + r.x;
    if (alpha >= 255) {
      for (int i = 0; i < r.w; ++i) {
        uint32_t c = sp[i];
        unsigned a = c >> 24;
        if (a == 255) dp[i] = c;
        else if (a) dp[i] = over(dp[i], c, a);
      }
    } else {
      for (int i = 0; i < r.w; ++i) {
        uint32_t c = sp[i];
        unsigned a = ((c >> 24) * (unsigned)alpha) / 255;
        if (a) dp[i] = over(dp[i], c, a);
      }
    }
  }
}

Rect blitRotated(Surface &s, const Surface &src, Rect from, float cx, float cy, float angle) {
  from = from.intersect(Rect(0, 0, src.w, src.h));
  if (from.empty()) return Rect();
  float c = std::cos(angle), sn = std::sin(angle);
  float hw = from.w * 0.5f, hh = from.h * 0.5f;
  float ex = std::fabs(hw * c) + std::fabs(hh * sn), ey = std::fabs(hw * sn) + std::fabs(hh * c);
  Rect box((int)std::floor(cx - ex), (int)std::floor(cy - ey), (int)(2 * ex) + 2, (int)(2 * ey) + 2);
  Rect r = box.intersect(s.clip);
  for (int y = r.y; y < r.y + r.h; ++y) {
    uint32_t *dp = s.row(y);
    float dy = y + 0.5f - cy;
    for (int x = r.x; x < r.x + r.w; ++x) {
      float dx = x + 0.5f - cx;
      // back from the screen into the picture
      float sx = dx * c + dy * sn + hw, sy = -dx * sn + dy * c + hh;
      if (sx < 0 || sy < 0 || sx >= from.w || sy >= from.h) continue;
      uint32_t px = src.row(from.y + (int)sy)[from.x + (int)sx];
      unsigned a = px >> 24;
      if (a) dp[x] = over(dp[x], px, a);
    }
  }
  return box;
}

void copy(Surface &s, const Surface &src, Rect from, int x, int y) {
  from = from.intersect(Rect(0, 0, src.w, src.h));
  Rect r = Rect(x, y, from.w, from.h).intersect(s.clip);
  if (r.empty()) return;
  for (int yy = r.y; yy < r.y + r.h; ++yy) {
    const uint32_t *sp = src.row(from.y + yy - y) + from.x + (r.x - x);
    memcpy(s.row(yy) + r.x, sp, r.w * 4);
  }
}

// ---------------------------------------------------------------- text
const FontData &fontUI() { return font_ui; }
const FontData &fontBold() { return font_uib; }
const FontData &fontBig() { return font_big; }

static const FontGlyph *glyph(const FontData &f, unsigned char c) {
  if (c >= 1 && c <= 4) return &f.glyphs[c - 1];
  if (c >= 32 && c <= 126) return &f.glyphs[c - 32 + 4];
  return &f.glyphs['?' - 32 + 4];
}

int lineHeight(const FontData &f) { return f.height + 2; }

int textWidth(const FontData &f, const std::string &t) {
  int w = 0, best = 0;
  for (unsigned char c : t) {
    if (c == '\n') { best = std::max(best, w); w = 0; continue; }
    w += glyph(f, c)->adv;
  }
  return std::max(best, w);
}

static void drawGlyph(Surface &s, const FontData &f, const FontGlyph *g, int x, int y,
                      uint32_t color, int scale) {
  unsigned ca = color >> 24;
  const uint8_t *bits = f.bits + g->off;
  for (int gy = 0; gy < g->h; ++gy)
    for (int sy = 0; sy < scale; ++sy) {
      int py = y + (g->y + gy) * scale + sy;
      if (py < s.clip.y || py >= s.clip.y + s.clip.h) continue;
      uint32_t *p = s.row(py);
      for (int gx = 0; gx < g->w; ++gx) {
        unsigned a = bits[gy * g->w + gx];
        if (!a) continue;
        a = a * ca / 255;
        for (int sx = 0; sx < scale; ++sx) {
          int pxx = x + (g->x + gx) * scale + sx;
          if (pxx < s.clip.x || pxx >= s.clip.x + s.clip.w) continue;
          p[pxx] = over(p[pxx], color, a);
        }
      }
    }
}

int text(Surface &s, const FontData &f, int x, int y, const std::string &str, uint32_t color) {
  int cx = x, best = 0;
  for (unsigned char c : str) {
    if (c == '\n') { best = std::max(best, cx - x); cx = x; y += lineHeight(f); continue; }
    const FontGlyph *g = glyph(f, c);
    if (g->w) drawGlyph(s, f, g, cx, y, color, 1);
    cx += g->adv;
  }
  return std::max(best, cx - x);
}

void textScaled(Surface &s, const FontData &f, int x, int y, const std::string &str,
                uint32_t color, int scale) {
  for (unsigned char c : str) {
    const FontGlyph *g = glyph(f, c);
    if (g->w) drawGlyph(s, f, g, x, y, color, scale);
    x += g->adv * scale;
  }
}

void textCentered(Surface &s, const FontData &f, Rect r, const std::string &str, uint32_t color) {
  int w = textWidth(f, str);
  text(s, f, r.x + (r.w - w) / 2, r.y + (r.h - f.height) / 2, str, color);
}

int textWrapped(Surface *s, const FontData &f, int x, int y, int width,
                const std::string &str, uint32_t color) {
  int lh = lineHeight(f);
  int cy = y;
  size_t pos = 0;
  while (pos <= str.size()) {
    size_t nl = str.find('\n', pos);
    std::string para = str.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
    // break the paragraph into lines
    std::string line;
    size_t i = 0;
    if (para.empty()) cy += lh;
    while (i < para.size()) {
      size_t sp = para.find(' ', i);
      std::string word = para.substr(i, sp == std::string::npos ? std::string::npos : sp - i);
      std::string trial = line.empty() ? word : line + " " + word;
      if (!line.empty() && textWidth(f, trial) > width) {
        if (s) text(*s, f, x, cy, line, color);
        cy += lh;
        line = word;
      } else {
        line = trial;
      }
      if (sp == std::string::npos) break;
      i = sp + 1;
    }
    if (!line.empty()) {
      if (s) text(*s, f, x, cy, line, color);
      cy += lh;
    }
    if (nl == std::string::npos) break;
    pos = nl + 1;
  }
  return cy - y;
}

// ---------------------------------------------------------------- resample
// Area-averaging resize (separable box filter). Colour is weighted by alpha
// (premultiplied while filtering) so transparent corners don't bleed.
struct Tap { int i; float w; };

static void taps(int sn, int dn, std::vector<std::vector<Tap>> &out) {
  out.assign(dn, {});
  double scale = (double)sn / dn;
  for (int d = 0; d < dn; ++d) {
    double a = d * scale, b = (d + 1) * scale;
    if (scale < 1) { a = (d + 0.5) * scale - 0.5; b = a + 1; }   // enlarging: linear
    if (scale < 1) {
      int i0 = (int)std::floor(a);
      double f = a - i0;
      int i1 = i0 + 1;
      if (i0 < 0) i0 = 0;
      if (i1 >= sn) i1 = sn - 1;
      out[d].push_back({i0, (float)(1 - f)});
      out[d].push_back({i1, (float)f});
      continue;
    }
    double total = b - a;
    for (int i = (int)a; i < (int)std::ceil(b) && i < sn; ++i) {
      double w = std::min(b, (double)i + 1) - std::max(a, (double)i);
      if (w > 0) out[d].push_back({i, (float)(w / total)});
    }
  }
}

void resample(const uint32_t *src, int sw, int sh, Surface &dst, int w, int h) {
  dst.resize(w, h);
  if (sw <= 0 || sh <= 0 || w <= 0 || h <= 0) return;
  std::vector<std::vector<Tap>> tx, ty;
  taps(sw, w, tx);
  taps(sh, h, ty);
  // horizontal pass: sh rows of w premultiplied pixels
  std::vector<float> tmp((size_t)sh * w * 4);
  for (int y = 0; y < sh; ++y) {
    const uint32_t *row = src + (size_t)y * sw;
    float *o = &tmp[(size_t)y * w * 4];
    for (int x = 0; x < w; ++x, o += 4) {
      float r = 0, g = 0, b = 0, a = 0;
      for (const Tap &t : tx[x]) {
        uint32_t c = row[t.i];
        float ca = (c >> 24) * t.w;
        r += ((c >> 16) & 255) * ca;
        g += ((c >> 8) & 255) * ca;
        b += (c & 255) * ca;
        a += ca;
      }
      o[0] = r; o[1] = g; o[2] = b; o[3] = a;
    }
  }
  for (int y = 0; y < h; ++y) {
    uint32_t *out = dst.row(y);
    for (int x = 0; x < w; ++x) {
      float r = 0, g = 0, b = 0, a = 0;
      for (const Tap &t : ty[y]) {
        const float *p = &tmp[((size_t)t.i * w + x) * 4];
        r += p[0] * t.w; g += p[1] * t.w; b += p[2] * t.w; a += p[3] * t.w;
      }
      unsigned A = (unsigned)(a + 0.5f), R = 0, G = 0, B = 0;
      if (a > 0.01f) {
        R = (unsigned)(r / a + 0.5f); G = (unsigned)(g / a + 0.5f); B = (unsigned)(b / a + 0.5f);
      }
      if (A > 255) A = 255;
      if (R > 255) R = 255;
      if (G > 255) G = 255;
      if (B > 255) B = 255;
      out[x] = A << 24 | R << 16 | G << 8 | B;
    }
  }
}

}  // namespace gfx
