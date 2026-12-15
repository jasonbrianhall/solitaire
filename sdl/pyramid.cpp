/*
 * Pyramid for the SDL front end. The rules are those of src_pyramid:
 * pairs adding up to 13 are taken off (Jack 11, Queen 12, King 13 alone),
 * the stock can be gone through three times.
 */
#include <SDL3/SDL_main.h>

#include <algorithm>

#include "app.h"

class Pyramid : public CardApp {
public:
  Pyramid() : CardApp("Pyramid Solitaire", "pyramid") {
    piles_.assign(31, Pile());
    geo_.assign(31, PileGeo());
  }

private:
  enum { STOCK = 28, WASTE = 29, DISCARD = 30 };
  static const int REDEALS = 2;   // three times through the stock
  int redeals_ = 0;
  int picked_ = -1;               // first card of a pair, clicked

  static int pos(int row, int k) { return row * (row + 1) / 2 + k; }
  static int rowOf(int p) { int r = 0; while (pos(r + 1, 0) <= p) ++r; return r; }
  bool isPyr(int p) const { return p < 28; }

  // Not covered by the two cards below it
  bool exposed(int p) const {
    if (!isPyr(p)) return true;
    int r = rowOf(p), k = p - pos(r, 0);
    if (r == 6) return true;
    return piles_[pos(r + 1, k)].empty() && piles_[pos(r + 1, k + 1)].empty();
  }

  // A card that may be used now: an uncovered pyramid card or the waste's top
  bool free(int p, int i) const {
    if (i < 0 || i >= (int)piles_[p].size() || i != (int)piles_[p].size() - 1) return false;
    return (isPyr(p) && exposed(p)) || p == WASTE;
  }

  // The pyramid in the middle; stock and waste on the left, the discard
  // pile on the right
  void layout(int w, int top, int bottom) override {
    int s = std::max(6, w / 70);
    int h = bottom - top;
    // 9 cards across (pyramid 7, a column each side); 4 cards high
    int cw = (w - 10 * s) / 9;
    int byHeight = (int)((h - 2 * s) / 4.0f / 1.452f);
    setCardWidth(std::min(cw, byHeight));
    int step = cw_ + s / 2;
    int rowStep = ch_ / 2;
    int pyrW = 6 * step + cw_;
    int y0 = top + s + std::max(0, (h - 2 * s - (ch_ + 6 * rowStep)) / 4);
    int left = std::max(s, (w - pyrW) / 2 - cw_ - 2 * s);
    geo_[STOCK] = PileGeo();
    geo_[STOCK].x = left;
    geo_[STOCK].y = y0;
    geo_[STOCK].dropTarget = false;
    geo_[WASTE] = PileGeo();
    geo_[WASTE].x = left;
    geo_[WASTE].y = y0 + ch_ + s;
    geo_[DISCARD] = PileGeo();
    geo_[DISCARD].x = std::min(w - s - cw_, (w + pyrW) / 2 + 2 * s);
    geo_[DISCARD].y = y0;
    geo_[DISCARD].label = "K";
    for (int r = 0; r < 7; ++r)
      for (int k = 0; k <= r; ++k) {
        PileGeo &g = geo_[pos(r, k)];
        g = PileGeo();
        g.x = w / 2 - cw_ / 2 - r * step / 2 + k * step;
        g.y = y0 + r * rowStep;
        g.slot = false;
      }
  }

  void deal() override {
    std::vector<Card> cards = makeDecks(1);
    shuffleCards(cards, seed_);
    redeals_ = 0;
    picked_ = -1;
    for (int p = 0; p < 28; ++p) {
      dealCard(PCard(cards.back(), true), p, geo_[STOCK].x, geo_[STOCK].y);
      cards.pop_back();
    }
    while (!cards.empty()) {
      piles_[STOCK].push_back(PCard(cards.back(), false));
      cards.pop_back();
    }
  }

  bool hitTestable(int p, int i) override {
    (void)i;
    return !isPyr(p) || exposed(p);
  }

  bool canDrag(int p, int i) override { return free(p, i); }

  void discard(int p) {
    piles_[DISCARD].push_back(piles_[p].back());
    piles_[p].pop_back();
  }

  bool pair(int a, int b) {
    if (a == b || piles_[a].empty() || piles_[b].empty()) return false;
    if (piles_[a].back().c.rank + piles_[b].back().c.rank != 13) return false;
    discard(a);
    discard(b);
    return true;
  }

  bool drop(int from, int i, int to) override {
    picked_ = -1;
    if (!free(from, i)) return false;
    if (to == DISCARD) {
      if (piles_[from].back().c.rank != 13) return false;
      discard(from);
      return true;
    }
    if (!free(to, (int)piles_[to].size() - 1)) return false;
    return pair(from, to);
  }

  bool turnStock() {
    picked_ = -1;
    Pile &stock = piles_[STOCK], &waste = piles_[WASTE];
    if (stock.empty()) {
      if (waste.empty()) return false;
      if (redeals_ >= REDEALS) {
        message("Pyramid", "The stock has been gone through three times: no more redeals.\n\n"
                           "Undo (Ctrl+Z) or start a new game (F2).");
        return false;
      }
      while (!waste.empty()) {
        stock.push_back(PCard(waste.back().c, false));
        waste.pop_back();
      }
      ++redeals_;
      play(SND_REFILL);
      return true;
    }
    PCard pc(stock.back().c, true);
    stock.pop_back();
    flyCard(pc, geo_[STOCK].x, geo_[STOCK].y, WASTE, 0, 140, SND_FLIP);
    return true;
  }

  // Kings go at once; other cards are paired by clicking one, then the other
  bool click(int p, int i) override {
    if (p == STOCK) return turnStock();
    if (!free(p, i)) {
      if (picked_ >= 0) { picked_ = -1; redraw(); }
      return false;
    }
    if (piles_[p].back().c.rank == 13) {
      picked_ = -1;
      moveAnimated(p, i, DISCARD);
      return true;
    }
    if (picked_ >= 0 && picked_ != p && free(picked_, (int)piles_[picked_].size() - 1) &&
        piles_[picked_].back().c.rank + piles_[p].back().c.rank == 13) {
      int a = picked_;
      picked_ = -1;
      moveAnimated(a, (int)piles_[a].size() - 1, DISCARD);
      moveAnimated(p, i, DISCARD, 60);
      return true;
    }
    picked_ = picked_ == p ? -1 : p;
    redraw();
    return false;
  }

  bool stockAction() override { return turnStock(); }

  // Keyboard: Enter on a card picks it up; Enter on its partner pairs them
  // (drop), Enter on a King takes it off (click)
  std::vector<int> keyboardPiles() override {
    std::vector<int> v = {STOCK, WASTE, DISCARD};
    for (int p = 0; p < 28; ++p)
      if (!piles_[p].empty() && exposed(p)) v.push_back(p);
    std::stable_sort(v.begin(), v.end(), [this](int a, int b) {
      if (geo_[a].y != geo_[b].y) return geo_[a].y < geo_[b].y;
      return geo_[a].x < geo_[b].x;
    });
    return v;
  }

  bool autoStep() override { return false; }

  void afterMove() override {
    if (picked_ >= 0 && (piles_[picked_].empty() || !free(picked_, (int)piles_[picked_].size() - 1))) picked_ = -1;
  }

  bool won() override {
    for (int p = 0; p < 28; ++p)
      if (!piles_[p].empty()) return false;
    return true;
  }

  void drawExtra(Surface &s) override {
    if (picked_ >= 0 && !piles_[picked_].empty()) {
      Rect r = cardRect(picked_, (int)piles_[picked_].size() - 1);
      gfx::fillRound(s, r, std::max(2, cw_ / 14), rgba(255, 210, 40, 80));
      gfx::frameRound(s, Rect(r.x - 2, r.y - 2, r.w + 4, r.h + 4), std::max(2, cw_ / 14) + 2,
                      rgb(255, 210, 40), 3);
    }
  }

  void saveExtra(std::vector<int> &v) override { v.push_back(redeals_); }
  void loadExtra(const std::vector<int> &v) override {
    redeals_ = v.empty() ? 0 : v[0];
    picked_ = -1;
  }

  std::string modeName() override {
    int left = REDEALS - redeals_;
    return left == 1 ? "1 redeal left" : std::to_string(left) + " redeals left";
  }

  std::string howToPlay() override {
    return "Take the whole pyramid off the table.\n\n"
           "Cards are taken off in pairs that add up to 13: Ace (1) and Queen (12), 2 and Jack "
           "(11), 3 and 10, 4 and 9, 5 and 8, 6 and 7. A King (13) is taken off by itself.\n\n"
           "Only cards that aren't covered by a card in the row below can be used, and the top "
           "card of the waste pile.\n\n"
           "Click one card of a pair, then the other (or drag one onto the other). Click a King, "
           "or drag it to the discard pile (top right).\n\n"
           "Click the stock (top left) to turn a card onto the waste below it. You can go through the "
           "stock three times.";
  }
};

int main(int argc, char **argv) {
  Pyramid game;
  return game.run(argc, argv);
}
