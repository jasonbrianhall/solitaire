/*
 * Card pictures drawn by the program, for when there is no cards.zip.
 *
 * The same design as the SDL version's drawn cards (sdl/cards.cpp): corner
 * index, pips laid out on a 3 x 7 grid, a big suit on the aces, a framed
 * letter on the picture cards, and a blue lattice back. Drawn with Cairo as
 * vector shapes at the size of the cards.zip pictures (500 x 726) and handed
 * to cardlib as PNG files, so the Cairo and OpenGL renderers use them like
 * the pictures from the zip. The suit symbols are shapes, not font glyphs,
 * so they look the same on every system.
 */
#pragma once

#include <cairo.h>

#include <cmath>
#include <string>
#include <vector>

namespace generated_cards {

static const int WIDTH = 500, HEIGHT = 726;
static const double kPi = 3.14159265358979323846;

// suit: 0 clubs, 1 diamonds, 2 hearts, 3 spades (cardlib's order)
inline void suitShape(cairo_t *cr, int suit, double cx, double cy, double size) {
  auto circle = [&](double x, double y, double r) {
    cairo_new_path(cr);
    cairo_arc(cr, cx + x * size, cy + y * size, r * size, 0, 2 * kPi);
    cairo_fill(cr);
  };
  auto poly = [&](std::initializer_list<double> pts) {
    cairo_new_path(cr);
    const double *p = pts.begin();
    cairo_move_to(cr, cx + p[0] * size, cy + p[1] * size);
    for (size_t i = 2; i + 1 < pts.size(); i += 2) cairo_line_to(cr, cx + p[i] * size, cy + p[i + 1] * size);
    cairo_close_path(cr);
    cairo_fill(cr);
  };
  switch (suit) {
    case 1:   // diamond
      poly({0, -0.5, 0.37, 0, 0, 0.5, -0.37, 0});
      break;
    case 2:   // heart: two lobes and a point
      circle(-0.235, -0.17, 0.25);
      circle(0.235, -0.17, 0.25);
      poly({-0.475, -0.1, 0.475, -0.1, 0, 0.48});
      break;
    case 3:   // spade: an upside-down heart on a stem
      circle(-0.235, 0.1, 0.25);
      circle(0.235, 0.1, 0.25);
      poly({-0.475, 0.03, 0.475, 0.03, 0, -0.5});
      poly({0, 0.12, -0.16, 0.5, 0.16, 0.5});
      break;
    default:  // club: three leaves on a stem
      circle(0, -0.25, 0.215);
      circle(-0.25, 0.07, 0.215);
      circle(0.25, 0.07, 0.215);
      circle(0, 0, 0.12);
      poly({0, 0.0, -0.16, 0.5, 0.16, 0.5});
      break;
  }
}

inline void roundedRect(cairo_t *cr, double x, double y, double w, double h, double r) {
  cairo_new_path(cr);
  cairo_arc(cr, x + w - r, y + r, r, -kPi / 2, 0);
  cairo_arc(cr, x + w - r, y + h - r, r, 0, kPi / 2);
  cairo_arc(cr, x + r, y + h - r, r, kPi / 2, kPi);
  cairo_arc(cr, x + r, y + r, r, kPi, 3 * kPi / 2);
  cairo_close_path(cr);
}

inline void centeredText(cairo_t *cr, const std::string &t, double cx, double cy, double size) {
  cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
  cairo_set_font_size(cr, size);
  cairo_text_extents_t e;
  cairo_text_extents(cr, t.c_str(), &e);
  cairo_move_to(cr, cx - e.width / 2 - e.x_bearing, cy - e.height / 2 - e.y_bearing);
  cairo_show_text(cr, t.c_str());
}

// The rank and suit in the top left corner (drawn again turned round for
// the bottom right)
inline void cornerIndex(cairo_t *cr, const std::string &rank, int suit) {
  double cx = 52;
  centeredText(cr, rank, cx, 62, rank == "10" ? 58 : 66);
  suitShape(cr, suit, cx, 128, 52);
}

// Pip positions in a 3 x 7 grid (column, row) for 2 to 10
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

// rank 1-13
inline void drawFace(cairo_t *cr, int suit, int rank) {
  static const char *const RANKS[] = {"", "A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"};
  bool red = suit == 1 || suit == 2;
  double ir = red ? 0.78 : 0.08, ig = red ? 0.08 : 0.08, ib = red ? 0.12 : 0.08;
  const double W = WIDTH, H = HEIGHT, R = 30;

  roundedRect(cr, 2, 2, W - 4, H - 4, R);
  cairo_set_source_rgb(cr, 0.99, 0.99, 0.973);
  cairo_fill_preserve(cr);
  cairo_set_source_rgb(cr, 0.55, 0.55, 0.55);
  cairo_set_line_width(cr, 4);
  cairo_stroke(cr);

  cairo_set_source_rgb(cr, ir, ig, ib);
  std::string rs = RANKS[rank];
  cornerIndex(cr, rs, suit);
  cairo_save(cr);
  cairo_translate(cr, W, H);
  cairo_rotate(cr, kPi);
  cornerIndex(cr, rs, suit);
  cairo_restore(cr);

  // the middle of the card
  double ix = W * 0.22, iy = H * 0.12, iw = W * 0.56, ih = H * 0.76;
  if (rank >= 2 && rank <= 10) {
    double pip = W * 0.17;
    for (int i = 0; i < rank; ++i) {
      int col = PIPS[rank][i][0], row = PIPS[rank][i][1];
      double x = ix + pip / 2 + col * (iw - pip) / 2;
      double y = iy + pip / 2 + row * (ih - pip) / 6;
      if (row > 3) {   // the lower pips stand on their heads, as on real cards
        cairo_save(cr);
        cairo_translate(cr, x, y);
        cairo_rotate(cr, kPi);
        suitShape(cr, suit, 0, 0, pip);
        cairo_restore(cr);
      } else {
        suitShape(cr, suit, x, y, pip);
      }
    }
  } else if (rank == 1) {
    suitShape(cr, suit, W / 2, H / 2, W * 0.46);
  } else {
    // picture cards: a framed letter with the suit in two corners
    roundedRect(cr, ix, iy, iw, ih, 12);
    if (red) cairo_set_source_rgba(cr, 0.78, 0.08, 0.12, 0.11);
    else cairo_set_source_rgba(cr, 0.12, 0.24, 0.63, 0.11);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, ir, ig, ib);
    cairo_set_line_width(cr, 4);
    cairo_stroke(cr);
    centeredText(cr, rs, W / 2, H / 2, W * 0.5);
    suitShape(cr, suit, ix + 34, iy + 36, 46);
    suitShape(cr, suit, ix + iw - 34, iy + ih - 36, 46);
  }
}

inline void drawBack(cairo_t *cr) {
  const double W = WIDTH, H = HEIGHT, R = 30, M = 30;
  roundedRect(cr, 2, 2, W - 4, H - 4, R);
  cairo_set_source_rgb(cr, 0.98, 0.98, 0.98);
  cairo_fill_preserve(cr);
  cairo_set_source_rgb(cr, 0.55, 0.55, 0.55);
  cairo_set_line_width(cr, 4);
  cairo_stroke(cr);
  // blue panel with a diagonal lattice
  cairo_save(cr);
  roundedRect(cr, M, M, W - 2 * M, H - 2 * M, 12);
  cairo_clip_preserve(cr);
  cairo_pattern_t *g = cairo_pattern_create_linear(0, M, 0, H - M);
  cairo_pattern_add_color_stop_rgb(g, 0, 40 / 255.0, 80 / 255.0, 170 / 255.0);
  cairo_pattern_add_color_stop_rgb(g, 1, 20 / 255.0, 40 / 255.0, 110 / 255.0);
  cairo_set_source(cr, g);
  cairo_fill(cr);
  cairo_pattern_destroy(g);
  cairo_set_source_rgb(cr, 110 / 255.0, 150 / 255.0, 230 / 255.0);
  cairo_set_line_width(cr, 4);
  for (double d = -H; d < W + H; d += 42) {
    cairo_move_to(cr, d, 0);
    cairo_line_to(cr, d + H, H);
    cairo_move_to(cr, d, H);
    cairo_line_to(cr, d + H, 0);
  }
  cairo_stroke(cr);
  cairo_restore(cr);
  roundedRect(cr, M, M, W - 2 * M, H - 2 * M, 12);
  cairo_set_source_rgb(cr, 200 / 255.0, 210 / 255.0, 240 / 255.0);
  cairo_set_line_width(cr, 4);
  cairo_stroke(cr);
}

inline cairo_status_t appendPng(void *closure, const unsigned char *data, unsigned int length) {
  auto *out = static_cast<std::vector<unsigned char> *>(closure);
  out->insert(out->end(), data, data + length);
  return CAIRO_STATUS_SUCCESS;
}

// suit 0-3 and rank 1-13 for a face, suit -1 for the back
inline std::vector<unsigned char> makePng(int suit, int rank) {
  cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, WIDTH, HEIGHT);
  cairo_t *cr = cairo_create(s);
  cairo_set_antialias(cr, CAIRO_ANTIALIAS_BEST);
  if (suit < 0) drawBack(cr);
  else drawFace(cr, suit, rank);
  cairo_destroy(cr);
  std::vector<unsigned char> png;
  cairo_surface_write_to_png_stream(s, appendPng, &png);
  cairo_surface_destroy(s);
  return png;
}

// The cards.zip file names: "ace_of_spades.png", "10_of_hearts.png", ...
inline std::string fileName(int suit, int rank) {
  static const char *const R[] = {"", "ace", "2", "3", "4", "5", "6", "7", "8", "9", "10", "jack", "queen", "king"};
  static const char *const S[] = {"clubs", "diamonds", "hearts", "spades"};
  return std::string(R[rank]) + "_of_" + S[suit] + ".png";
}

}  // namespace generated_cards
