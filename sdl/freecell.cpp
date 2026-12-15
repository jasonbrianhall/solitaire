/*
 * FreeCell for the SDL front end: classic (4 cells, 8 columns) and
 * Double FreeCell (two decks, 6 cells, 10 columns, each foundation built
 * twice from Ace to King). The rules are those of src_freecell.
 */
#include <SDL3/SDL_main.h>

#include <algorithm>

#include "app.h"

class FreeCell : public CardApp {
public:
  FreeCell() : CardApp("FreeCell", "freecell") { setup(); }

private:
  bool double_ = false;

  int cells() const { return double_ ? 6 : 4; }
  int cols() const { return double_ ? 10 : 8; }
  int found(int i) const { return cells() + i; }
  int tab(int i) const { return cells() + 4 + i; }
  bool isCell(int p) const { return p < cells(); }
  bool isFound(int p) const { return p >= cells() && p < cells() + 4; }
  bool isTab(int p) const { return p >= cells() + 4; }
  int foundFull() const { return double_ ? 26 : 13; }

  void setup() { piles_.assign(cells() + 4 + cols(), Pile()); geo_.assign(piles_.size(), PileGeo()); }

  void layout(int w, int top, int bottom) override {
    int n = cols();
    int s = std::max(5, w / 80);
    int cw = (w - (n + 1) * s) / n;
    int byHeight = (int)((bottom - top - 3 * s) / 2.7f / 1.452f);
    setCardWidth(std::min(cw, byHeight));
    int x0 = (w - (n * cw_ + (n - 1) * s)) / 2;
    int y = top + s;
    for (int i = 0; i < cells(); ++i) {
      PileGeo &g = geo_[i];
      g = PileGeo();
      g.x = x0 + i * (cw_ + s);
      g.y = y;
    }
    for (int i = 0; i < 4; ++i) {
      PileGeo &g = geo_[found(i)];
      g = PileGeo();
      g.x = x0 + (cells() + i) * (cw_ + s);
      g.y = y;
      g.label = "A";
    }
    for (int i = 0; i < n; ++i) {
      PileGeo &g = geo_[tab(i)];
      g = PileGeo();
      g.x = x0 + i * (cw_ + s);
      g.y = y + ch_ + 2 * s;
      g.fan = FAN_DOWN;
    }
  }

  void deal() override {
    std::vector<Card> cards = makeDecks(double_ ? 2 : 1);
    shuffleCards(cards, seed_);
    int sx = (width() - cw_) / 2, sy = height();
    for (size_t i = 0; !cards.empty(); ++i) {
      dealCard(PCard(cards.back(), true), tab((int)(i % cols())), sx, sy);
      cards.pop_back();
    }
  }

  bool fitsFoundation(const Card &c, int f) const {
    const Pile &p = piles_[f];
    if (p.empty()) return c.rank == 1;
    if ((int)p.size() >= foundFull()) return false;
    const Card &t = p.back().c;
    if (t.suit != c.suit) return false;
    // Double FreeCell: after the King the same suit starts again at the Ace
    return t.rank + 1 == c.rank || (double_ && t.rank == 13 && c.rank == 1);
  }

  bool validRun(int p, int i) const {
    const Pile &pile = piles_[p];
    for (int k = i; k + 1 < (int)pile.size(); ++k) {
      const Card &a = pile[k].c, &b = pile[k + 1].c;
      if (a.red() == b.red() || a.rank != b.rank + 1) return false;
    }
    return true;
  }

  // How many cards may move at once: (free cells + 1) * 2^(empty columns)
  int maxMovable(int target) const {
    int freeCells = 0, emptyCols = 0;
    for (int i = 0; i < cells(); ++i)
      if (piles_[i].empty()) ++freeCells;
    for (int i = 0; i < cols(); ++i)
      if (tab(i) != target && piles_[tab(i)].empty()) ++emptyCols;
    return (freeCells + 1) << emptyCols;
  }

  bool canDrag(int p, int i) override {
    const Pile &pile = piles_[p];
    if (i < 0 || i >= (int)pile.size()) return false;
    if (isCell(p)) return true;
    if (isFound(p)) return false;
    return validRun(p, i);
  }

  bool drop(int from, int i, int to) override {
    Pile &src = piles_[from];
    int n = (int)src.size() - i;
    const Card &c = src[i].c;
    if (isCell(to)) {
      if (n != 1 || !piles_[to].empty()) return false;
    } else if (isFound(to)) {
      if (n != 1 || !fitsFoundation(c, to)) return false;
    } else {
      const Pile &dst = piles_[to];
      if (!dst.empty()) {
        const Card &t = dst.back().c;
        if (t.red() == c.red() || t.rank != c.rank + 1) return false;
      }
      if (n > maxMovable(to)) {
        message("FreeCell", "Not enough free cells and empty columns to move " + std::to_string(n) +
                                " cards at once (" + std::to_string(maxMovable(to)) + " can move).");
        return false;
      }
    }
    Pile &dst = piles_[to];
    dst.insert(dst.end(), src.begin() + i, src.end());
    src.erase(src.begin() + i, src.end());
    return true;
  }

  bool toFoundation(int p) {
    const Pile &pile = piles_[p];
    if (pile.empty()) return false;
    for (int f = 0; f < 4; ++f)
      if (fitsFoundation(pile.back().c, found(f))) {
        moveAnimated(p, (int)pile.size() - 1, found(f));
        return true;
      }
    return false;
  }

  // Double-click: to a foundation, or else to a free cell
  bool doubleClick(int p, int i) override {
    if (i != (int)piles_[p].size() - 1 || isFound(p)) return false;
    if (toFoundation(p)) return true;
    if (isTab(p))
      for (int c = 0; c < cells(); ++c)
        if (piles_[c].empty()) {
          moveAnimated(p, i, c);
          return true;
        }
    return false;
  }

  // Right-click, as in the GTK version: the card to a foundation, or
  // (from a column) to the first empty free cell
  bool rightClick(int p, int i) override {
    if (i < 0 || isFound(p)) return false;
    return doubleClick(p, (int)piles_[p].size() - 1);
  }

  bool autoStep() override {
    for (int c = 0; c < cells(); ++c)
      if (toFoundation(c)) return true;
    for (int t = 0; t < cols(); ++t)
      if (toFoundation(tab(t))) return true;
    return false;
  }

  bool anyMoves() const {
    for (int p = 0; p < (int)piles_.size(); ++p) {
      if (isFound(p) || piles_[p].empty()) continue;
      const Card &c = piles_[p].back().c;
      for (int f = 0; f < 4; ++f)
        if (fitsFoundation(c, found(f))) return true;
      if (isTab(p))
        for (int c2 = 0; c2 < cells(); ++c2)
          if (piles_[c2].empty()) return true;
      for (int t = 0; t < cols(); ++t) {
        const Pile &d = piles_[tab(t)];
        if (tab(t) == p) continue;
        if (d.empty()) {
          if (isCell(p) || piles_[p].size() > 1) return true;
          continue;
        }
        // any card of the movable run that fits
        const Pile &s = piles_[p];
        for (int k = (int)s.size() - 1; k >= 0; --k) {
          if (isTab(p) && !const_cast<FreeCell *>(this)->validRun(p, k)) break;
          const Card &m = s[k].c, &top = d.back().c;
          if (m.red() != top.red() && m.rank + 1 == top.rank) return true;
          if (isCell(p)) break;
        }
      }
    }
    return false;
  }

  void afterMove() override {
    if (!animating() && !autoFinishing() && !won() && !anyMoves())
      message("FreeCell", "No more moves are possible.\n\nUndo (Ctrl+Z) to try something else, or start a new game (F2).");
  }

  bool won() override {
    for (int f = 0; f < 4; ++f)
      if ((int)piles_[found(f)].size() != foundFull()) return false;
    return true;
  }

  void winCards(std::vector<WinCard> &out) override {
    for (int r = foundFull() - 1; r >= 0; --r)
      for (int f = 0; f < 4; ++f) {
        const Pile &p = piles_[found(f)];
        if (r < (int)p.size()) out.push_back({p[r].c, geo_[found(f)].x, geo_[found(f)].y});
      }
  }

  void setDouble(bool on) {
    if (on == double_) return;
    confirmNewGame([this, on] {
      double_ = on;
      settings().setInt("double", on ? 1 : 0);
      setup();
    });
  }

  void buildGameMenu(ui::Menu &m) override {
    ui::MenuItem a, b;
    a.label = "Classic FreeCell";
    a.radio = true;
    a.action = [this] { setDouble(false); };
    a.checked = [this] { return !double_; };
    b.label = "Double FreeCell";
    b.radio = true;
    b.action = [this] { setDouble(true); };
    b.checked = [this] { return double_; };
    m.items.push_back(a);
    m.items.push_back(b);
  }

  void loadOptions(const Settings &s) override {
    double_ = s.getInt("double", 0) != 0;
    setup();
  }
  void saveOptions(Settings &s) override { s.setInt("double", double_ ? 1 : 0); }

  std::string modeName() override { return double_ ? "Double FreeCell" : "Classic FreeCell"; }

  std::string howToPlay() override {
    return "Build the four foundations (top right) up by suit from Ace to King.\n\n"
           "All cards are dealt face up into the columns. Build down in alternating colours: "
           "a red 9 on a black 10. Any card can go into an empty column.\n\n"
           "The free cells (top left) each hold one card for a while.\n\n"
           "A run of cards can be moved together if there's room to have moved it one card at "
           "a time: (free cells + 1) x 2 for each empty column.\n\n"
           "Double-click or right-click a card to send it to a foundation, or else to a free "
           "cell. F moves everything it can to the foundations.\n\n"
           "Double FreeCell: two decks, six free cells, ten columns; each foundation goes from "
           "Ace to King twice.";
  }
};

int main(int argc, char **argv) {
  FreeCell game;
  return game.run(argc, argv);
}
