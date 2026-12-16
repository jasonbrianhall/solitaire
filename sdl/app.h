/*
 * CardApp: the SDL3 front end shared by Klondike, FreeCell, Spider and
 * Pyramid (sdl/klondike.cpp, ...). It runs the main loop and owns the
 * screen, menus, dialogs, card pictures, sound, settings, undo, dragging,
 * the keyboard cursor, card animations and the bouncing-cards win.
 *
 * A game keeps its cards in piles_ (one vector of cards per pile) and says
 * where each pile is and how it fans out in geo_. It answers what may be
 * dragged (canDrag) and what may be dropped where (drop); this class does
 * the rest. Built for MS-DOS (DJGPP, SDL3's DOS port, VESA) and for Linux
 * and Windows from the same source.
 */
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "cards.h"
#include "gfx.h"
#include "sound.h"
#include "ui.h"

struct PCard {
  Card c;
  bool up = true;   // face up
  PCard() {}
  PCard(const Card &c_, bool up_) : c(c_), up(up_) {}
};
typedef std::vector<PCard> Pile;

enum Fan {
  FAN_NONE,    // a stack: only the top card shows
  FAN_DOWN,    // a column fanned downwards (squeezed to fit above maxBottom)
  FAN_RIGHT,   // fanned to the right; showLast > 0: only the last few spread
  FAN_DEALS,   // Spider's stock: one back per dealGroup cards, side by side
};

struct PileGeo {
  int x = 0, y = 0;
  Fan fan = FAN_NONE;
  int maxBottom = 0;      // FAN_DOWN: the column stays above this (0: screen bottom)
  int showLast = 0;       // FAN_RIGHT
  int dealGroup = 10;     // FAN_DEALS
  int gap = 0;            // FAN_RIGHT / FAN_DEALS spacing (0: automatic)
  bool slot = true;       // outline when empty
  bool visible = true;
  bool dropTarget = true; // may be a drop target at all
  std::string label;      // in the empty slot ("A", "K", ...)
};

class Settings {
public:
  bool load(const std::string &file);
  bool save(const std::string &file) const;
  std::string get(const std::string &key, const std::string &def = "") const;
  int getInt(const std::string &key, int def) const;
  void set(const std::string &key, const std::string &value) { values_[key] = value; }
  void setInt(const std::string &key, int v) { values_[key] = std::to_string(v); }

private:
  std::map<std::string, std::string> values_;
};

class CardApp {
public:
  // title: "Klondike Solitaire"; shortName: "klondike" (settings and
  // card cache files: KLONDIKE.INI, KLONDIKE.CAC on DOS)
  CardApp(const char *title, const char *shortName);
  virtual ~CardApp();
  int run(int argc, char **argv);

protected:
  // ------------------------------------------------ what a game provides
  virtual void deal() = 0;                         // piles_ are sized and empty; seed_ is set
  virtual void layout(int width, int top, int bottom) = 0;   // fill geo_, call setCardWidth
  virtual bool canDrag(int pile, int index) = 0;   // cards index..end of pile
  // Move cards index..end of pile 'from' onto 'to' if the rules allow:
  // change piles_ and return true. (An undo point is already made.)
  virtual bool drop(int from, int index, int to) = 0;
  virtual bool won() = 0;
  // A click that wasn't a drag (stock, Pyramid's kings and pairs...).
  // index -1: the empty slot was clicked. Return true if it did something.
  virtual bool click(int pile, int index) { (void)pile; (void)index; return false; }
  virtual bool doubleClick(int pile, int index) { (void)pile; (void)index; return false; }
  // Right-click on a card: true if the game moved something. The default
  // (Klondike's) finishes the game automatically.
  virtual bool rightClick(int pile, int index) { (void)pile; (void)index; autoFinish(); return false; }
  // One automatic move to a foundation (with an animation); false: none left
  virtual bool autoStep() { return false; }
  // After a move or animation: turn up cards, take off finished runs, ...
  virtual void afterMove() {}
  // Space bar: the stock
  virtual bool stockAction() { return false; }
  virtual void buildGameMenu(ui::Menu &game) { (void)game; }   // extra items (modes)
  virtual void buildOptionsMenu(ui::Menu &opts) { (void)opts; }
  virtual bool gameKey(SDL_Keycode key, SDL_Keymod mod) { (void)key; (void)mod; return false; }
  virtual void loadOptions(const Settings &s) { (void)s; }
  virtual void saveOptions(Settings &s) { (void)s; }
  virtual std::string modeName() { return ""; }    // in the status bar ("Draw 3")
  virtual std::string howToPlay() = 0;
  virtual std::string keysHelp() { return ""; }    // game-specific keys
  // Extra state for undo besides piles_ (redeal count, ...)
  virtual void saveExtra(std::vector<int> &v) { (void)v; }
  virtual void loadExtra(const std::vector<int> &v) { (void)v; }
  // Draw on top of the piles (highlights); the table is otherwise drawn here
  virtual void drawExtra(Surface &s) { (void)s; }
  // Piles the keyboard cursor visits, left to right then top to bottom
  virtual std::vector<int> keyboardPiles();
  // Arrow keys: return true if the game moved the cursor itself
  virtual bool keyboardMove(int dx, int dy) { (void)dx; (void)dy; return false; }
  // Where the win animation's cards start (default: tops of all piles)
  struct WinCard { Card c; int x, y; };
  virtual void winCards(std::vector<WinCard> &out);
  // Card is drawn but can't be picked (Pyramid's covered cards)
  virtual bool hitTestable(int pile, int index) { (void)pile; (void)index; return true; }

  // ------------------------------------------------ for the games
  std::vector<Pile> piles_;
  std::vector<PileGeo> geo_;
  uint32_t seed_ = 1;
  int cw_ = 80, ch_ = 116;     // card size
  int moves_ = 0;

  void setCardWidth(int w);    // sets cw_ and ch_ (the deck's proportions)
  int width() const { return fb_.w; }
  int height() const { return fb_.h; }
  int tableTop() const;        // below the menu bar
  int tableBottom() const;     // above the status bar
  void newGame(uint32_t seed); // clears piles_ (keeps their count), deal()
  void newRandomGame();
  void restartGame();
  // Ask before starting a new game in the middle of one (for mode changes)
  void confirmNewGame(const std::function<void()> &change);
  void pushUndo();             // before a game changes piles_ by itself
  void dropUndo();             // that change didn't happen after all
  void countMove() { ++moves_; if (!clockRunning_) { clockRunning_ = true; startTicks_ = SDL_GetTicks(); } }
  void redraw() { dirty_ = true; }
  void message(const std::string &title, const std::string &text);
  void showDialog(ui::Dialog *d);
  void play(SoundId id) { sound::play(id); }
  Settings &settings() { return settings_; }

  // Card positions
  Rect cardRect(int pile, int index) const;     // index == size: where the next card goes
  Rect cardRectN(int pile, int index, int size) const;   // as if the pile had size cards
  Rect pileRect(int pile) const;                // slot plus all its cards
  void fanSteps(int pile, int &down, int &up) const;   // FAN_DOWN offsets in use
  int drawFrom(int pile) const;                 // first card that shows
  void drawCard(Surface &s, const PCard &pc, int x, int y);
  void drawSlot(Surface &s, Rect r, const std::string &label);

  // Animations: cards fly to the end of a pile. moveAnimated takes the cards
  // off 'from' now; they join 'to' when they land. delay in ms.
  void moveAnimated(int from, int index, int to, int delay = 0, SoundId snd = SND_PLACE);
  void flyCard(const PCard &pc, int x, int y, int to, int delay, int duration, SoundId landSound = SND_COUNT);
  bool animating() const { return !flies_.empty(); }
  void autoFinish();           // autoStep until there's nothing left
  bool autoFinishing() const { return autoFinish_; }
  // The deal: cards fly from (x, y) to their piles one after another
  void dealCard(const PCard &pc, int to, int x, int y);
  void checkWin();

private:
  struct Fly {
    PCard pc;
    float x0, y0, x1 = 0, y1 = 0;
    int to;
    uint32_t start, dur;
    bool aimed = false;
    SoundId snd;
  };
  struct Snapshot {
    std::vector<Pile> piles;
    std::vector<int> extra;
    int moves;
  };
  struct Bouncer {
    Card c;
    float x, y, vx, vy;
  };
  // The exploding win (as in the GTK version): spinning cards that burst
  // into 4 x 4 pieces
  struct Spark {
    Card c;
    Rect src;          // the part of the card picture (whole card or a piece)
    bool whole;
    float x, y, vx, vy, rot, vrot;   // x, y: top left of the unturned part
  };

  std::string title_, short_;
  std::string exeDir_, configDir_;
  Settings settings_;
  CardArt art_;
  Surface fb_;                  // what is on the screen
  bool dirty_ = true;
  bool running_ = true;
  ui::MenuBar menu_;
  std::vector<std::unique_ptr<ui::Dialog>> dialogs_;
  std::vector<Snapshot> undo_;
  std::vector<Fly> flies_;
  bool autoFinish_ = false;
  bool autoMoved_ = false;
  uint32_t dealNext_ = 0;       // when the next dealt card leaves
  uint32_t firstSeed_ = 0;
  bool clockRunning_ = false;
  uint32_t startTicks_ = 0, elapsed_ = 0;

  // dragging
  int pressPile_ = -1, pressIndex_ = -1;
  int pressX_ = 0, pressY_ = 0, mouseX_ = -100, mouseY_ = -100;
  bool dragging_ = false;
  int grabDX_ = 0, grabDY_ = 0;
  bool mouseShown_ = false;
  uint32_t lastMouseMove_ = 0;

  // keyboard cursor
  bool kbActive_ = false;
  int kbPile_ = -1, kbIndex_ = -1;
  int selPile_ = -1, selIndex_ = -1;

  // winning
  bool winning_ = false, winDone_ = false;
  std::vector<WinCard> winQueue_;
  size_t winNext_ = 0;
  std::vector<Bouncer> bouncers_;
  std::vector<Spark> sparks_;
  bool drawnCards_ = false;   // the player chose the drawn cards over the pictures
  int winSetting_ = 0;   // 0 random, 1 bouncing cards, 2 exploding cards
  bool exploding_ = false;
  uint32_t launchTimer_ = 0;
  void updateExplode(uint32_t now);
  void launchSpark();
  void explode(const Spark &card);
  uint32_t winTick_ = 0;
  bool winDrawnBanner_ = false;

  // sprites drawn over the table each frame: saved pixels to put back
  struct Under { Rect r; std::vector<uint32_t> px; };
  std::vector<Under> under_;
  std::vector<Rect> damage_;

  // test scripts (SOLITAIRE_SCRIPT=file): see runScript in app.cpp
  std::vector<std::string> script_;
  size_t scriptPos_ = 0;
  uint32_t scriptWait_ = 0;
  void loadScript();
  void runScript();
  void screenshot(const std::string &file);
  void dumpState(const std::string &file);

  // setup
  void findPaths(const char *argv0);
  std::string findFile(const std::vector<std::string> &names) const;
  std::vector<std::string> searchDirs() const;
  void loadSettings();
  void saveSettings();
  void buildMenus();
  void relayout();
  void ensureCards();
  void loadingScreen(int done, int total);

  // frame
  void renderTable();
  void drawStatus(Surface &s);
  void frame();
  void restoreUnder();
  void saveUnderAndDraw(Rect r, const std::function<void()> &draw);
  void drawSprites();
  void drawCursor(int x, int y);
  void updateFlies(uint32_t now);
  void updateWin(uint32_t now);

  // input
  void handleEvent(const SDL_Event &e);
  void mouseDown(int x, int y, int button, int clicks);
  void mouseUp(int x, int y, int button);
  void mouseMotion(int x, int y);
  void keyDown(SDL_Keycode key, SDL_Keymod mod);
  bool hitTest(int x, int y, int &pile, int &index);
  int dropTargetFor(int from, int index);
  void finishDrag(bool accept);
  void cancelAnimations();      // finish them at once (a click while cards fly)

  // keyboard cursor
  void kbStart();
  void kbMoveH(int dir);
  void kbMoveV(int dir);
  void kbEnter();
  void kbFixIndex();

  // undo
  void doUndo();
  Snapshot snapshot();

  // win
  void startWin();
  void stopWin();

  // dialogs
  void showHelp();
  void showKeys();
  void showAbout();
  void chooseDeck();
  void setDrawnCards(bool on);
  void chooseBack();
  void chooseMode();
  void askGameNumber();
  std::vector<std::string> findFiles(const std::string &ext) const;
};
