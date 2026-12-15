/*
 * Klondike (classic Solitaire) for the SDL front end: draw one or three,
 * one, two or three decks. The rules are those of src_klondike.
 */
#include <SDL3/SDL_main.h>

#include <algorithm>

#include "app.h"

class Klondike : public CardApp {
public:
  Klondike() : CardApp("Klondike Solitaire", "klondike") { setup(); }

private:
  int decks_ = 1;
  bool drawThree_ = false;

  enum { STOCK = 0, WASTE = 1, FOUND = 2 };
  int found() const { return 4 * decks_; }
  int tab(int i) const { return FOUND + found() + i; }
  bool isFound(int p) const { return p >= FOUND && p < FOUND + found(); }
  bool isTab(int p) const { return p >= FOUND + found() && p < FOUND + found() + 7; }

  void setup() { piles_.assign(FOUND + found() + 7, Pile()); geo_.assign(piles_.size(), PileGeo()); }

  void layout(int w, int top, int bottom) override {
    int h = bottom - top;
    int rows = decks_;   // foundations: one row of four per deck, overlapping
    int s = std::max(6, w / 70);
    int cw = (w - 8 * s) / 7;
    // the top row and a few cards of tableau must fit
    float rowOff = 0.42f;
    int byHeight = (int)((h - 3 * s) / ((1 + (rows - 1) * rowOff) + 0.9f + 1.0f) / 1.452f);
    cw = std::min(cw, byHeight);
    setCardWidth(cw);
    int x0 = (w - (7 * cw_ + 6 * s)) / 2;
    auto colX = [&](int c) { return x0 + c * (cw_ + s); };
    int y = top + s;
    geo_[STOCK].x = colX(0); geo_[STOCK].y = y;
    geo_[STOCK].label = "";
    geo_[STOCK].dropTarget = false;
    geo_[WASTE].x = colX(1); geo_[WASTE].y = y;
    geo_[WASTE].fan = FAN_RIGHT;
    geo_[WASTE].showLast = drawThree_ ? 3 : 1;
    geo_[WASTE].gap = std::max(10, cw_ * 22 / 100);
    geo_[WASTE].slot = false;
    geo_[WASTE].dropTarget = false;
    int off = (int)(ch_ * rowOff);
    for (int f = 0; f < found(); ++f) {
      PileGeo &g = geo_[FOUND + f];
      g = PileGeo();
      g.x = colX(3 + f % 4);
      g.y = y + (f / 4) * off;
      g.label = "A";
    }
    int ty = y + ch_ + (rows - 1) * off + s;
    for (int i = 0; i < 7; ++i) {
      PileGeo &g = geo_[tab(i)];
      g = PileGeo();
      g.x = colX(i);
      g.y = ty;
      g.fan = FAN_DOWN;
      g.label = "K";
    }
  }

  void deal() override {
    std::vector<Card> cards = makeDecks(decks_);
    shuffleCards(cards, seed_);
    // row by row, the last card of each column face up
    for (int r = 0; r < 7; ++r)
      for (int i = r; i < 7; ++i) {
        PCard pc(cards.back(), i == r);
        cards.pop_back();
        dealCard(pc, tab(i), geo_[STOCK].x, geo_[STOCK].y);
      }
    while (!cards.empty()) {
      piles_[STOCK].push_back(PCard(cards.back(), false));
      cards.pop_back();
    }
  }

  bool fitsFoundation(const Card &c, int f) const {
    const Pile &p = piles_[f];
    if (p.empty()) return c.rank == 1;
    return p.back().c.suit == c.suit && p.back().c.rank + 1 == c.rank;
  }

  bool fitsTableau(const Card &c, int t) const {
    const Pile &p = piles_[t];
    if (p.empty()) return c.rank == 13;
    const Card &top = p.back().c;
    return top.red() != c.red() && top.rank == c.rank + 1 && p.back().up;
  }

  bool canDrag(int p, int i) override {
    const Pile &pile = piles_[p];
    if (i < 0 || i >= (int)pile.size()) return false;
    if (p == STOCK) return false;
    if (p == WASTE || isFound(p)) return i == (int)pile.size() - 1;
    return pile[i].up;
  }

  bool drop(int from, int i, int to) override {
    Pile &src = piles_[from];
    const Card &c = src[i].c;
    int n = (int)src.size() - i;
    if (isFound(to)) {
      if (n != 1 || !fitsFoundation(c, to)) return false;
    } else if (isTab(to)) {
      if (!fitsTableau(c, to)) return false;
    } else {
      return false;
    }
    Pile &dst = piles_[to];
    dst.insert(dst.end(), src.begin() + i, src.end());
    src.erase(src.begin() + i, src.end());
    return true;
  }

  bool drawFromStock() {
    Pile &stock = piles_[STOCK], &waste = piles_[WASTE];
    if (stock.empty()) {
      if (waste.empty()) return false;
      while (!waste.empty()) {
        stock.push_back(PCard(waste.back().c, false));
        waste.pop_back();
      }
      play(SND_REFILL);
      return true;
    }
    int n = std::min<int>(drawThree_ ? 3 : 1, (int)stock.size());
    for (int k = 0; k < n; ++k) {
      PCard pc(stock.back().c, true);
      stock.pop_back();
      flyCard(pc, geo_[STOCK].x, geo_[STOCK].y, WASTE, k * 60, 150, k == 0 ? SND_FLIP : SND_COUNT);
    }
    return true;
  }

  bool click(int p, int i) override {
    (void)i;
    if (p == STOCK) return drawFromStock();
    return false;
  }

  bool stockAction() override { return drawFromStock(); }

  bool toFoundation(int p) {
    const Pile &pile = piles_[p];
    if (pile.empty() || !pile.back().up) return false;
    for (int f = FOUND; f < FOUND + found(); ++f)
      if (fitsFoundation(pile.back().c, f)) {
        moveAnimated(p, (int)pile.size() - 1, f);
        return true;
      }
    return false;
  }

  bool doubleClick(int p, int i) override {
    if ((p == WASTE || isTab(p)) && i == (int)piles_[p].size() - 1) return toFoundation(p);
    return false;
  }

  bool autoStep() override {
    if (toFoundation(WASTE)) return true;
    for (int t = 0; t < 7; ++t)
      if (toFoundation(tab(t))) return true;
    return false;
  }

  void afterMove() override {
    for (int t = 0; t < 7; ++t) {
      Pile &p = piles_[tab(t)];
      if (!p.empty() && !p.back().up) {
        p.back().up = true;
        play(SND_FLIP);
      }
    }
  }

  bool won() override {
    for (int f = FOUND; f < FOUND + found(); ++f)
      if (piles_[f].size() != 13) return false;
    return true;
  }

  void winCards(std::vector<WinCard> &out) override {
    // kings first, foundation by foundation, like the old Windows game
    for (int r = 12; r >= 0; --r)
      for (int f = FOUND; f < FOUND + found(); ++f)
        if (r < (int)piles_[f].size()) out.push_back({piles_[f][r].c, geo_[f].x, geo_[f].y});
  }

  void setDrawThree(bool on) {
    drawThree_ = on;
    geo_[WASTE].showLast = on ? 3 : 1;
    saveSettingsSoon();
    redraw();
  }

  void setDecks(int n) {
    confirmNewGame([this, n] {
      decks_ = n;
      setup();
    });
  }

  void saveSettingsSoon() {
    settings().setInt("draw", drawThree_ ? 3 : 1);
    settings().setInt("decks", decks_);
  }

  void buildGameMenu(ui::Menu &m) override {
    auto radio = [](const std::string &l, const std::string &sc, std::function<void()> a, std::function<bool()> c) {
      ui::MenuItem it;
      it.label = l; it.shortcut = sc; it.action = std::move(a); it.checked = std::move(c); it.radio = true;
      return it;
    };
    m.items.push_back(radio("Draw One", "1", [this] { setDrawThree(false); }, [this] { return !drawThree_; }));
    m.items.push_back(radio("Draw Three", "3", [this] { setDrawThree(true); }, [this] { return drawThree_; }));
    m.items.push_back(ui::MenuItem::sep());
    m.items.push_back(radio("One Deck", "", [this] { if (decks_ != 1) setDecks(1); }, [this] { return decks_ == 1; }));
    m.items.push_back(radio("Two Decks", "", [this] { if (decks_ != 2) setDecks(2); }, [this] { return decks_ == 2; }));
    m.items.push_back(radio("Three Decks", "", [this] { if (decks_ != 3) setDecks(3); }, [this] { return decks_ == 3; }));
  }

  bool gameKey(SDL_Keycode k, SDL_Keymod mod) override {
    if (mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT)) return false;
    if (k == SDLK_1) { setDrawThree(false); return true; }
    if (k == SDLK_3) { setDrawThree(true); return true; }
    return false;
  }

  void loadOptions(const Settings &s) override {
    drawThree_ = s.getInt("draw", 1) == 3;
    decks_ = std::max(1, std::min(3, s.getInt("decks", 1)));
    setup();
  }
  void saveOptions(Settings &s) override { (void)s; saveSettingsSoon(); }

  std::string modeName() override {
    std::string m = drawThree_ ? "Draw Three" : "Draw One";
    if (decks_ > 1) m += decks_ == 2 ? ", two decks" : ", three decks";
    return m;
  }

  std::string howToPlay() override {
    return "Build the four foundations (top right) up by suit from Ace to King.\n\n"
           "In the seven columns, build down in alternating colours: a red 6 on a black 7. "
           "Move a card, or a run of face-up cards, by dragging it. Only a King (or a run "
           "starting with a King) can go into an empty column. A face-down card turns over "
           "when it is uncovered.\n\n"
           "Click the stock (top left) to turn over one card, or three in Draw Three, onto "
           "the waste; when it runs out, click it again to turn the waste back over.\n\n"
           "Double-click a card to send it to a foundation. Right-click or F moves everything "
           "it can to the foundations.\n\n"
           "With two or three decks there are 8 or 12 foundations.";
  }

  std::string keysHelp() override { return "1: draw one.   3: draw three."; }
};

int main(int argc, char **argv) {
  Klondike game;
  return game.run(argc, argv);
}
