/*
 * The "falling cards" win animation: the cards leave the foundations one
 * after another, fall, bounce along the bottom of the window and leave a
 * trail of copies behind them, until they go off the side.
 *
 * Shared by the four GTK games. The game gives the cards and where they
 * start; this keeps the physics and the trail. With Cairo the trail is a
 * picture that the new copies are painted into, so it costs the same however
 * long it gets. With OpenGL, where the window is drawn again from nothing
 * each frame, the copies are kept in a list (stamps()) for the game to draw.
 *
 * Which win animation is used is a setting: random, exploding or falling.
 */
#pragma once

// Include the game's own cardlib.h first.
#include <cairo.h>

#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace falling_cards {

enum Style { STYLE_RANDOM = 0, STYLE_EXPLODING = 1, STYLE_FALLING = 2 };

inline const char *styleName(int s) {
  return s == STYLE_EXPLODING ? "exploding" : s == STYLE_FALLING ? "falling" : "random";
}
inline int styleFromName(const std::string &n) {
  return n == "exploding" ? STYLE_EXPLODING : n == "falling" ? STYLE_FALLING : STYLE_RANDOM;
}
// The style to play for one win
inline bool pickFalling(int style) {
  return style == STYLE_FALLING || (style == STYLE_RANDOM && (rand() & 1));
}

struct Stamp {
  cardlib::Card card;
  int x, y;
};

class Animation {
public:
  Animation() = default;
  Animation(const Animation &) = delete;
  Animation &operator=(const Animation &) = delete;
  ~Animation() { reset(); }

  // piles: the cards of each foundation, the top card last; starts: where
  // each pile is drawn. Cards are taken from the top of the piles in turn.
  void start(const std::vector<std::vector<cardlib::Card>> &piles,
             const std::vector<std::pair<double, double>> &starts) {
    reset();
    std::vector<std::vector<cardlib::Card>> left = piles;
    for (bool any = true; any;) {
      any = false;
      for (size_t p = 0; p < left.size() && p < starts.size(); ++p) {
        if (left[p].empty()) continue;
        any = true;
        queue_.push_back({left[p].back(), starts[p].first, starts[p].second, 0, 0});
        left[p].pop_back();
      }
    }
    running_ = true;
  }

  void reset() {
    queue_.clear();
    flying_.clear();
    pending_.clear();
    stamps_.clear();
    next_ = 0;
    counter_ = 0;
    running_ = false;
    if (trail_) {
      cairo_surface_destroy(trail_);
      trail_ = nullptr;
    }
  }

  bool running() const { return running_; }
  bool finished() const { return running_ && next_ >= queue_.size() && flying_.empty(); }

  // One step (the games tick every 16 ms). width/height: the playing area;
  // card_w/card_h: the size cards are drawn at.
  void step(double width, double height, double card_w, double card_h) {
    if (!running_) return;
    double scale = height / 600.0;
    if (scale < 0.5) scale = 0.5;
    // a new card every 10 steps, no more than 4 in the air
    if (++counter_ >= 10 && next_ < queue_.size() && flying_.size() < 4) {
      counter_ = 0;
      Flyer f = queue_[next_++];
      double speed = (2.0 + (rand() % 400) / 100.0) * scale;
      f.vx = (rand() & 1) ? speed : -speed;
      if (f.x < width / 4) f.vx = speed;
      if (f.x > width * 3 / 4) f.vx = -speed;
      f.vy = -((rand() % 600) / 100.0) * scale;
      flying_.push_back(f);
    }
    for (size_t i = 0; i < flying_.size();) {
      Flyer &f = flying_[i];
      f.vy += 0.45 * scale;
      f.x += f.vx;
      f.y += f.vy;
      if (f.y + card_h > height) {   // bounce, losing a quarter of the speed
        f.y = height - card_h;
        f.vy = -f.vy * 0.75;
        if (f.vy > -4 * scale) f.vy = -4 * scale;   // keep it hopping until it leaves
      }
      if (f.x + card_w < 0 || f.x > width) {
        flying_.erase(flying_.begin() + i);
        continue;
      }
      Stamp s{f.card, (int)f.x, (int)f.y};
      pending_.push_back(s);
      stamps_.push_back(s);
      ++i;
    }
    // OpenGL draws every copy every frame: keep that bounded
    if (stamps_.size() > MAX_STAMPS) stamps_.erase(stamps_.begin(), stamps_.begin() + (stamps_.size() - MAX_STAMPS));
  }

  // Cairo: paint the new copies into the trail and the trail onto cr.
  // draw_card(cr, card, x, y) draws a face-up card.
  void drawCairo(cairo_t *cr, int width, int height,
                 const std::function<void(cairo_t *, const cardlib::Card &, int, int)> &draw_card) {
    if (!running_) return;
    if (trail_ && (cairo_image_surface_get_width(trail_) != width ||
                   cairo_image_surface_get_height(trail_) != height)) {
      cairo_surface_destroy(trail_);   // window resized: start the trail again
      trail_ = nullptr;
    }
    if (!trail_) trail_ = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
    if (!pending_.empty()) {
      cairo_t *t = cairo_create(trail_);
      for (const Stamp &s : pending_) draw_card(t, s.card, s.x, s.y);
      cairo_destroy(t);
      pending_.clear();
    }
    cairo_save(cr);
    cairo_set_source_surface(cr, trail_, 0, 0);
    cairo_paint(cr);
    cairo_restore(cr);
  }

  // OpenGL: every copy, oldest first
  const std::vector<Stamp> &stamps() const {
    pending_.clear();
    return stamps_;
  }

private:
  struct Flyer {
    cardlib::Card card;
    double x, y, vx, vy;
  };
  static const size_t MAX_STAMPS = 6000;
  std::vector<Flyer> queue_, flying_;
  mutable std::vector<Stamp> pending_;
  std::vector<Stamp> stamps_;
  size_t next_ = 0;
  int counter_ = 0;
  bool running_ = false;
  cairo_surface_t *trail_ = nullptr;
};

}  // namespace falling_cards
