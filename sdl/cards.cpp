#include "cards.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <random>

#include "../src_klondike/stb_image.h"
#include "font_data.h"
#include "zipfile.h"

static const char *const RANK_NAMES[] = {"", "Ace", "2", "3", "4", "5", "6", "7",
                                         "8", "9", "10", "Jack", "Queen", "King"};
static const char *const SUIT_NAMES[] = {"Clubs", "Diamonds", "Hearts", "Spades"};
static const char *const RANK_FILE[] = {"", "ace", "2", "3", "4", "5", "6", "7",
                                        "8", "9", "10", "jack", "queen", "king"};
static const char *const SUIT_FILE[] = {"clubs", "diamonds", "hearts", "spades"};
static const char *const RANK_SHORT[] = {"", "A", "2", "3", "4", "5", "6", "7",
                                         "8", "9", "10", "J", "Q", "K"};

std::string Card::name() const {
  return std::string(RANK_NAMES[rank]) + " of " + SUIT_NAMES[suit];
}

std::vector<Card> makeDecks(int n, const std::vector<int> &suits) {
  std::vector<Card> v;
  for (int d = 0; d < n; ++d)
    for (int s : suits)
      for (int r = 1; r <= 13; ++r) v.push_back(Card(s, r));
  return v;
}

void shuffleCards(std::vector<Card> &cards, uint32_t seed) {
  // Fisher-Yates with our own range reduction: std::shuffle's distribution
  // is library-specific, this is the same everywhere.
  std::mt19937 gen(seed);
  for (size_t i = cards.size(); i > 1; --i) {
    uint32_t limit = (uint32_t)(0xFFFFFFFFu - 0xFFFFFFFFu % i);
    uint32_t r;
    do r = gen(); while (r >= limit);
    std::swap(cards[i - 1], cards[r % i]);
  }
}

// ---------------------------------------------------------------- loading
bool CardArt::loadDeck(const std::string &zipPath) {
  png_.clear();
  faces_.clear();
  w_ = h_ = 0;
  deckPath_ = zipPath;
  ZipFile zip;
  if (zipPath.empty() || !zip.open(zipPath)) return false;
  std::vector<std::vector<uint8_t>> files(53);
  for (int s = 0; s < 4; ++s)
    for (int r = 1; r <= 13; ++r) {
      std::string name = std::string(RANK_FILE[r]) + "_of_" + SUIT_FILE[s] + ".png";
      if (!zip.read(name, files[s * 13 + r - 1])) return false;
    }
  if (!zip.read("back.png", files[52])) files[52].clear();   // drawn back then
  png_.swap(files);
  return true;
}

bool CardArt::setCustomBack(const std::string &pngPath) {
  backPath_.clear();
  customBackPng_.clear();
  faces_.clear();
  w_ = h_ = 0;
  if (pngPath.empty()) return true;
  FILE *f = fopen(pngPath.c_str(), "rb");
  if (!f) return false;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  std::vector<uint8_t> buf(n > 0 ? n : 0);
  bool ok = n > 0 && fread(buf.data(), 1, n, f) == (size_t)n;
  fclose(f);
  int w, h, comp;
  if (!ok || !stbi_info_from_memory(buf.data(), (int)buf.size(), &w, &h, &comp)) return false;
  backPath_ = pngPath;
  customBackPng_.swap(buf);
  return true;
}

// FNV-1a over what the pictures are made from
uint32_t CardArt::signature() const {
  uint32_t h = 2166136261u;
  auto mix = [&](const uint8_t *p, size_t n) {
    for (size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 16777619u; }
  };
  for (const auto &f : png_) {
    uint32_t n = (uint32_t)f.size();
    mix((const uint8_t *)&n, 4);
    if (!f.empty()) mix(f.data(), std::min<size_t>(f.size(), 256));
  }
  uint32_t n = (uint32_t)customBackPng_.size();
  mix((const uint8_t *)&n, 4);
  if (!customBackPng_.empty()) mix(customBackPng_.data(), std::min<size_t>(customBackPng_.size(), 4096));
  uint32_t v = 3;   // version of the drawing code
  mix((const uint8_t *)&v, 4);
  return h;
}

struct CacheHeader {
  char magic[8];
  uint32_t sig, w, h, count;
};

// Cache file: header, then each picture packed in runs of 32-bit pixels:
// a 16-bit count (top bit set: one pixel repeated, else that many literal
// pixels). Card faces are mostly plain white, so this is a fraction of raw.
bool CardArt::loadCache(const std::string &file) {
  if (file.empty()) return false;
  FILE *f = fopen(file.c_str(), "rb");
  if (!f) return false;
  CacheHeader hd;
  bool ok = fread(&hd, sizeof hd, 1, f) == 1 && memcmp(hd.magic, "SOLCARD2", 8) == 0 &&
            hd.sig == signature() && (int)hd.w == w_ && (int)hd.h == h_ && hd.count == 53;
  if (ok) {
    faces_.assign(53, Surface());
    for (auto &s : faces_) {
      s.resize(w_, h_);
      size_t i = 0, n = s.px.size();
      while (ok && i < n) {
        uint16_t c;
        if (fread(&c, 2, 1, f) != 1) { ok = false; break; }
        size_t k = c & 0x7FFF;
        if (k == 0 || i + k > n) { ok = false; break; }
        if (c & 0x8000) {
          uint32_t v;
          if (fread(&v, 4, 1, f) != 1) { ok = false; break; }
          std::fill(s.px.begin() + i, s.px.begin() + i + k, v);
        } else if (fread(&s.px[i], 4, k, f) != k) {
          ok = false;
        }
        i += k;
      }
      if (!ok) break;
    }
  }
  fclose(f);
  if (!ok) faces_.clear();
  return ok;
}

void CardArt::saveCache(const std::string &file) const {
  if (file.empty() || png_.empty()) return;   // drawn cards are quick to make
  FILE *f = fopen(file.c_str(), "wb");
  if (!f) return;
  CacheHeader hd;
  memcpy(hd.magic, "SOLCARD2", 8);
  hd.sig = signature();
  hd.w = w_; hd.h = h_; hd.count = 53;
  bool ok = fwrite(&hd, sizeof hd, 1, f) == 1;
  for (const auto &s : faces_) {
    const uint32_t *p = s.px.data();
    size_t n = s.px.size(), i = 0;
    while (ok && i < n) {
      size_t r = 1;
      while (i + r < n && r < 0x7FFF && p[i + r] == p[i]) ++r;
      if (r >= 3) {
        uint16_t c = (uint16_t)(0x8000 | r);
        ok = fwrite(&c, 2, 1, f) == 1 && fwrite(&p[i], 4, 1, f) == 1;
        i += r;
        continue;
      }
      // literal pixels until a run of three starts
      size_t k = 0;
      while (i + k < n && k < 0x7FFF &&
             !(i + k + 2 < n && p[i + k] == p[i + k + 1] && p[i + k] == p[i + k + 2]))
        ++k;
      if (k == 0) k = 1;
      uint16_t c = (uint16_t)k;
      ok = fwrite(&c, 2, 1, f) == 1 && fwrite(&p[i], 4, k, f) == k;
      i += k;
    }
  }
  fclose(f);
  if (!ok) remove(file.c_str());
}

static bool decodePng(const std::vector<uint8_t> &png, int w, int h, Surface &out) {
  int sw, sh, comp;
  unsigned char *pix = stbi_load_from_memory(png.data(), (int)png.size(), &sw, &sh, &comp, 4);
  if (!pix) return false;
  // stb gives R,G,B,A bytes; make 0xAARRGGBB
  std::vector<uint32_t> argb((size_t)sw * sh);
  for (size_t i = 0; i < argb.size(); ++i) {
    const unsigned char *p = pix + i * 4;
    argb[i] = (uint32_t)p[3] << 24 | p[0] << 16 | p[1] << 8 | p[2];
  }
  stbi_image_free(pix);
  gfx::resample(argb.data(), sw, sh, out, w, h);
  return true;
}

void CardArt::build(int w, int h, const std::string &cacheFile,
                    const std::function<void(int, int)> &progress) {
  if (w < 8) w = 8;
  if (h < 12) h = 12;
  w_ = w; h_ = h;
  radius_ = std::max(2, w / 14);
  if (loadCache(cacheFile)) return;
  faces_.assign(53, Surface());
  int total = 53;
  for (int i = 0; i < 53; ++i) {
    if (progress) progress(i, total);
    Surface &s = faces_[i];
    bool ok = false;
    if (i == 52 && !customBackPng_.empty()) ok = decodePng(customBackPng_, w, h, s);
    if (!ok && !png_.empty() && !png_[i].empty()) ok = decodePng(png_[i], w, h, s);
    if (!ok) {
      s.resize(w, h);
      if (i == 52) drawBack(s);
      else drawFace(s, Card(i / 13, i % 13 + 1));
    }
    finish(s);
  }
  if (progress) progress(total, total);
  saveCache(cacheFile);
}

// Round the corners (keeping what the picture had) and draw a thin edge, so
// cards stay apart when they overlap.
void CardArt::finish(Surface &s) const {
  Surface mask(s.w, s.h);
  gfx::fillRound(mask, Rect(0, 0, s.w, s.h), radius_, 0xFFFFFFFFu);
  for (size_t i = 0; i < s.px.size(); ++i) {
    unsigned a = (s.px[i] >> 24) * (mask.px[i] >> 24) / 255;
    s.px[i] = (s.px[i] & 0xFFFFFF) | a << 24;
  }
  gfx::frameRound(s, Rect(0, 0, s.w, s.h), radius_, rgba(60, 60, 60, 200), 1);
}

// ---------------------------------------------------------------- drawn cards
// Pip positions (in a 3 x 7 grid: column 0-2, row 0-6) for 2 to 10
static const signed char PIPS[11][10][2] = {
    {}, {},
    {{1, 0}, {1, 6}},
    {{1, 0}, {1, 3}, {1, 6}},
    {{0, 0}, {2, 0}, {0, 6}, {2, 6}},
    {{0, 0}, {2, 0}, {1, 3}, {0, 6}, {2, 6}},
    {{0, 0}, {2, 0}, {0, 3}, {2, 3}, {0, 6}, {2, 6}},
    {{0, 0}, {2, 0}, {1, 1}, {0, 3}, {2, 3}, {0, 6}, {2, 6}},
    {{0, 0}, {2, 0}, {1, 1}, {0, 3}, {2, 3}, {1, 5}, {0, 6}, {2, 6}},
    {{0, 0}, {2, 0}, {0, 2}, {2, 2}, {1, 3}, {0, 4}, {2, 4}, {0, 6}, {2, 6}},
    {{0, 0}, {2, 0}, {1, 1}, {0, 2}, {2, 2}, {0, 4}, {2, 4}, {1, 5}, {0, 6}, {2, 6}},
};

void CardArt::drawFace(Surface &s, const Card &c) const {
  gfx::fill(s, Rect(0, 0, s.w, s.h), rgb(252, 252, 248));
  uint32_t ink = c.red() ? rgb(200, 20, 30) : rgb(20, 20, 20);
  std::string suit(1, (char)(c.suit + 1));
  const FontData &f = gfx::fontBold();
  std::string rank = RANK_SHORT[c.rank];
  int m = std::max(2, s.w / 20);
  // corner index, top left and bottom right
  gfx::text(s, f, m, m - 2, rank, ink);
  gfx::text(s, f, m, m + f.height - 4, suit, ink);
  int rw = gfx::textWidth(f, rank);
  gfx::text(s, f, s.w - m - rw, s.h - m - 2 * f.height + 4, rank, ink);
  gfx::text(s, f, s.w - m - gfx::textWidth(f, suit), s.h - m - f.height + 2, suit, ink);

  Rect inner(s.w * 22 / 100, s.h * 12 / 100, s.w * 56 / 100, s.h * 76 / 100);
  if (c.rank >= 2 && c.rank <= 10) {
    const FontData &pf = s.w >= 90 ? gfx::fontBig() : gfx::fontBold();
    int gw = gfx::textWidth(pf, suit), gh = pf.height;
    for (int i = 0; i < c.rank; ++i) {
      int col = PIPS[c.rank][i][0], row = PIPS[c.rank][i][1];
      int x = inner.x + col * (inner.w - gw) / 2;
      int y = inner.y + row * (inner.h - gh) / 6;
      gfx::text(s, pf, x, y, suit, ink);
    }
  } else {
    // ace: one big suit; picture cards: a framed letter with the suit
    std::string big = c.rank == 1 ? suit : rank;
    const FontData &bf = gfx::fontBig();
    int scale = std::max(1, s.w / 40);
    int bw = gfx::textWidth(bf, big) * scale, bh = bf.height * scale;
    if (c.rank > 10) {
      gfx::fillRound(s, inner, 3, c.red() ? rgba(200, 20, 30, 28) : rgba(30, 60, 160, 28));
      gfx::frameRound(s, inner, 3, ink, 1);
    }
    gfx::textScaled(s, bf, inner.x + (inner.w - bw) / 2, inner.y + (inner.h - bh) / 2, big, ink, scale);
    if (c.rank > 10) {
      gfx::text(s, f, inner.x + 3, inner.y + 2, suit, ink);
      gfx::text(s, f, inner.x + inner.w - 3 - gfx::textWidth(f, suit),
                inner.y + inner.h - f.height - 1, suit, ink);
    }
  }
}

void CardArt::drawBack(Surface &s) const {
  gfx::fill(s, Rect(0, 0, s.w, s.h), rgb(250, 250, 250));
  int m = std::max(3, s.w / 14);
  Rect in(m, m, s.w - 2 * m, s.h - 2 * m);
  gfx::fillGradient(s, in, rgb(40, 80, 170), rgb(20, 40, 110));
  // diagonal lattice
  for (int y = in.y; y < in.y + in.h; ++y) {
    uint32_t *p = s.row(y);
    for (int x = in.x; x < in.x + in.w; ++x) {
      int u = (x - in.x + y - in.y) % 10, v = (x - in.x - (y - in.y) + 1000) % 10;
      if (u == 0 || v == 0) p[x] = rgb(110, 150, 230);
    }
  }
  gfx::frame(s, in, rgb(200, 210, 240), 1);
}
