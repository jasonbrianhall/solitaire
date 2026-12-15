/*
 * Cards for the SDL front end: card values, shuffling, and the card
 * pictures (from cards.zip, scaled to the size the layout wants, or drawn
 * by the program when there is no deck).
 */
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "gfx.h"

enum Suit : uint8_t { CLUBS = 0, DIAMONDS = 1, HEARTS = 2, SPADES = 3 };

struct Card {
  uint8_t suit = 0;   // Suit
  uint8_t rank = 1;   // 1 = ace ... 11 jack, 12 queen, 13 king
  Card() {}
  Card(int s, int r) : suit((uint8_t)s), rank((uint8_t)r) {}
  bool red() const { return suit == DIAMONDS || suit == HEARTS; }
  bool operator==(const Card &o) const { return suit == o.suit && rank == o.rank; }
  std::string name() const;   // "Queen of Hearts"
};

// n standard 52-card decks (clubs, diamonds, hearts, spades; ace to king)
std::vector<Card> makeDecks(int n, const std::vector<int> &suits = {CLUBS, DIAMONDS, HEARTS, SPADES});
// Same seed, same order, on every platform this front end runs on
void shuffleCards(std::vector<Card> &cards, uint32_t seed);

class CardArt {
public:
  // Card pictures from a ZIP of PNGs named like the GTK version's cards.zip
  // (ace_of_spades.png, 10_of_hearts.png, king_of_clubs.png, back.png).
  // Returns false (and uses drawn cards) if it can't be read.
  bool loadDeck(const std::string &zipPath);
  // A PNG file for the back instead of the deck's own; "" for the deck's
  bool setCustomBack(const std::string &pngPath);
  const std::string &deckPath() const { return deckPath_; }
  const std::string &customBack() const { return backPath_; }
  bool hasImages() const { return !png_.empty(); }

  // Make the pictures at w x h. progress(done, total) is called while PNGs
  // are being decoded. cacheFile: where scaled pictures are kept between runs
  // ("" for none).
  void build(int w, int h, const std::string &cacheFile,
             const std::function<void(int, int)> &progress = nullptr);
  bool built(int w, int h) const { return w == w_ && h == h_ && !faces_.empty(); }
  int width() const { return w_; }
  int height() const { return h_; }
  int radius() const { return radius_; }

  const Surface &face(const Card &c) const { return faces_[c.suit * 13 + c.rank - 1]; }
  const Surface &back() const { return faces_[52]; }

private:
  std::string deckPath_, backPath_;
  std::vector<std::vector<uint8_t>> png_;   // 53 PNG files (52 faces + back); empty: drawn
  std::vector<uint8_t> customBackPng_;
  std::vector<Surface> faces_;
  int w_ = 0, h_ = 0, radius_ = 4;
  uint32_t signature() const;
  bool loadCache(const std::string &file);
  void saveCache(const std::string &file) const;
  void drawFace(Surface &s, const Card &c) const;
  void drawBack(Surface &s) const;
  void finish(Surface &s) const;   // rounded corners and an edge
};
