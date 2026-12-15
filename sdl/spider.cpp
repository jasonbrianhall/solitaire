/*
 * Spider for the SDL front end: one, two or four suits, and the relaxed
 * rule (deal with empty columns). The rules are those of src_spider.
 */
#include <SDL3/SDL_main.h>

#include <algorithm>

#include "app.h"

class Spider : public CardApp {
public:
  Spider() : CardApp("Spider Solitaire", "spider") {
    piles_.assign(12, Pile());
    geo_.assign(12, PileGeo());
  }

private:
  enum { STOCK = 10, DONE = 11 };
  int suits_ = 1;
  bool relaxed_ = false;

  void layout(int w, int top, int bottom) override {
    int s = std::max(5, w / 90);
    int cw = (w - 11 * s) / 10;
    int byHeight = (int)((bottom - top - 3 * s) / 3.2f / 1.452f);
    setCardWidth(std::min(cw, byHeight));
    int x0 = (w - (10 * cw_ + 9 * s)) / 2;
    int lowY = bottom - ch_ - s;
    for (int i = 0; i < 10; ++i) {
      PileGeo &g = geo_[i];
      g = PileGeo();
      g.x = x0 + i * (cw_ + s);
      g.y = top + s;
      g.fan = FAN_DOWN;
      g.maxBottom = lowY - s;
    }
    // stock bottom right: one card back per deal left
    PileGeo &st = geo_[STOCK];
    st = PileGeo();
    st.fan = FAN_DEALS;
    st.dealGroup = 10;
    st.gap = std::max(8, cw_ / 5);
    st.x = x0 + 10 * cw_ + 9 * s - cw_ - 4 * st.gap;
    st.y = lowY;
    st.dropTarget = false;
    // finished runs bottom left: their kings side by side
    PileGeo &d = geo_[DONE];
    d = PileGeo();
    d.fan = FAN_DEALS;
    d.dealGroup = 13;
    d.gap = std::max(10, cw_ / 3);
    d.x = x0;
    d.y = lowY;
    d.dropTarget = false;
  }

  void deal() override {
    std::vector<int> suits;
    if (suits_ == 1) suits = {SPADES};
    else if (suits_ == 2) suits = {SPADES, HEARTS};
    else suits = {CLUBS, DIAMONDS, HEARTS, SPADES};
    std::vector<Card> cards = makeDecks(8 / (int)suits.size(), suits);   // always 104 cards
    shuffleCards(cards, seed_);
    // 54 cards: six in each of the first four columns, five in the others
    int counts[10] = {6, 6, 6, 6, 5, 5, 5, 5, 5, 5};
    Rect from = cardRect(STOCK, 0);
    for (int r = 0; r < 6; ++r)
      for (int i = 0; i < 10; ++i) {
        if (r >= counts[i]) continue;
        dealCard(PCard(cards.back(), r == counts[i] - 1), i, from.x, from.y);
        cards.pop_back();
      }
    while (!cards.empty()) {
      piles_[STOCK].push_back(PCard(cards.back(), false));
      cards.pop_back();
    }
  }

  // index..end: same suit, each one lower than the one before
  bool isRun(int p, int i) const {
    const Pile &pile = piles_[p];
    if (i < 0 || i >= (int)pile.size() || !pile[i].up) return false;
    for (int k = i; k + 1 < (int)pile.size(); ++k) {
      const Card &a = pile[k].c, &b = pile[k + 1].c;
      if (a.suit != b.suit || a.rank != b.rank + 1) return false;
    }
    return true;
  }

  bool canDrag(int p, int i) override { return p < 10 && isRun(p, i); }

  bool drop(int from, int i, int to) override {
    if (to >= 10) return false;
    Pile &src = piles_[from], &dst = piles_[to];
    if (!dst.empty() && dst.back().c.rank != src[i].c.rank + 1) return false;
    dst.insert(dst.end(), src.begin() + i, src.end());
    src.erase(src.begin() + i, src.end());
    return true;
  }

  bool dealRow() {
    Pile &stock = piles_[STOCK];
    if (stock.empty()) return false;
    if (!relaxed_)
      for (int i = 0; i < 10; ++i)
        if (piles_[i].empty()) {
          message("Spider", "Every column needs at least one card before dealing another row.\n\n"
                            "(Game > Relaxed Rules allows it.)");
          return false;
        }
    Rect from = cardRect(STOCK, (int)stock.size() - 1);
    for (int i = 0; i < 10 && !stock.empty(); ++i) {
      PCard pc(stock.back().c, true);
      stock.pop_back();
      flyCard(pc, from.x, from.y, i, i * 35, 200, i == 0 ? SND_DEAL : SND_COUNT);
    }
    return true;
  }

  bool click(int p, int i) override {
    (void)i;
    return p == STOCK && dealRow();
  }
  bool stockAction() override { return dealRow(); }

  // A whole suit from King down to Ace at the end of a column goes away
  bool takeRuns() {
    for (int p = 0; p < 10; ++p) {
      const Pile &pile = piles_[p];
      int n = (int)pile.size();
      if (n < 13) continue;
      if (pile[n - 13].c.rank == 13 && pile.back().c.rank == 1 && isRun(p, n - 13)) {
        moveAnimated(p, n - 13, DONE, 0, SND_FIREWORK);
        return true;
      }
    }
    return false;
  }

  void afterMove() override {
    if (animating()) return;
    if (takeRuns()) return;   // afterMove comes again when they've landed
    for (int p = 0; p < 10; ++p) {
      Pile &pile = piles_[p];
      if (!pile.empty() && !pile.back().up) {
        pile.back().up = true;
        play(SND_FLIP);
      }
    }
    if (takeRuns()) return;
  }

  bool won() override { return piles_[DONE].size() == 104; }

  void winCards(std::vector<WinCard> &out) override {
    const Pile &d = piles_[DONE];
    for (int g = (int)d.size() / 13 - 1; g >= 0; --g)
      for (int k = 0; k < 13; ++k) {
        Rect r = cardRect(DONE, g * 13);
        out.push_back({d[g * 13 + k].c, r.x, r.y});
      }
  }

  void setSuits(int n) {
    if (n == suits_) return;
    confirmNewGame([this, n] {
      suits_ = n;
      settings().setInt("suits", n);
    });
  }

  void buildGameMenu(ui::Menu &m) override {
    const int opts[3] = {1, 2, 4};
    const char *names[3] = {"Easy (1 Suit)", "Medium (2 Suits)", "Hard (4 Suits)"};
    for (int k = 0; k < 3; ++k) {
      ui::MenuItem it;
      int n = opts[k];
      it.label = names[k];
      it.radio = true;
      it.action = [this, n] { setSuits(n); };
      it.checked = [this, n] { return suits_ == n; };
      m.items.push_back(it);
    }
    m.items.push_back(ui::MenuItem::sep());
    ui::MenuItem r;
    r.label = "Relaxed Rules";
    r.action = [this] { relaxed_ = !relaxed_; settings().setInt("relaxed", relaxed_); };
    r.checked = [this] { return relaxed_; };
    m.items.push_back(r);
  }

  bool gameKey(SDL_Keycode k, SDL_Keymod mod) override {
    if (k == SDLK_D && !(mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT))) {
      pushUndo();
      if (dealRow()) { countMove(); } else dropUndo();
      return true;
    }
    return false;
  }

  void loadOptions(const Settings &s) override {
    suits_ = s.getInt("suits", 1);
    if (suits_ != 1 && suits_ != 2 && suits_ != 4) suits_ = 1;
    relaxed_ = s.getInt("relaxed", 0) != 0;
  }
  void saveOptions(Settings &s) override {
    s.setInt("suits", suits_);
    s.setInt("relaxed", relaxed_ ? 1 : 0);
  }

  std::string modeName() override {
    std::string m = suits_ == 1 ? "1 suit" : (suits_ == 2 ? "2 suits" : "4 suits");
    m += ", " + std::to_string(piles_[STOCK].size() / 10) + " deals left";
    if (relaxed_) m += ", relaxed";
    return m;
  }

  std::string howToPlay() override {
    return "Make runs of one suit from King down to Ace in the columns; a finished run is "
           "taken off the table. Take off all eight to win.\n\n"
           "Any card can go on a card one higher, whatever its suit: a 7 on any 8. But only a "
           "run of one suit can be moved together. Any card or run can go into an empty column.\n\n"
           "Click the stock (bottom right), or press Space or D, to deal one more card onto every "
           "column. All columns need a card first, unless Game > Relaxed Rules is on.\n\n"
           "Easy uses only spades, Medium spades and hearts, Hard all four suits.";
  }

  std::string keysHelp() override { return "D or Space: deal a row."; }
};

int main(int argc, char **argv) {
  Spider game;
  return game.run(argc, argv);
}
