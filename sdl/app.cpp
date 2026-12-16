#include "app.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <sys/stat.h>

#include "../src_klondike/stb_image.h"
#include "font_data.h"
#include "video.h"
#include "zipfile.h"

static const float CARD_ASPECT = 726.0f / 500.0f;   // the cards.zip pictures
static const uint32_t TABLE_TOP = rgb(20, 110, 52);
static const uint32_t TABLE_BOTTOM = rgb(10, 70, 32);

// SOLITAIRE_TRACE=file: startup steps and script commands, for finding
// where something stops on a machine without a debugger
static void trace(const char *what) {
  static const char *file = getenv("SOLITAIRE_TRACE");
  if (!file || !*file) return;
  FILE *f = fopen(file, "a");
  if (!f) return;
  fprintf(f, "%lu %s\n", (unsigned long)SDL_GetTicks(), what);
  fclose(f);
}

// ---------------------------------------------------------------- settings
bool Settings::load(const std::string &file) {
  FILE *f = fopen(file.c_str(), "r");
  if (!f) return false;
  char line[512];
  while (fgets(line, sizeof line, f)) {
    std::string s(line);
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
    size_t eq = s.find('=');
    if (eq == std::string::npos || s[0] == '#' || s[0] == ';') continue;
    values_[s.substr(0, eq)] = s.substr(eq + 1);
  }
  fclose(f);
  return true;
}

bool Settings::save(const std::string &file) const {
  FILE *f = fopen(file.c_str(), "w");
  if (!f) return false;
  for (auto &kv : values_) fprintf(f, "%s=%s\n", kv.first.c_str(), kv.second.c_str());
  fclose(f);
  return true;
}

std::string Settings::get(const std::string &key, const std::string &def) const {
  auto it = values_.find(key);
  return it == values_.end() ? def : it->second;
}

int Settings::getInt(const std::string &key, int def) const {
  auto it = values_.find(key);
  return it == values_.end() || it->second.empty() ? def : atoi(it->second.c_str());
}

// ---------------------------------------------------------------- setup
CardApp::CardApp(const char *title, const char *shortName) : title_(title), short_(shortName) {}
CardApp::~CardApp() {}

static bool fileExists(const std::string &p) {
  struct stat st;
  return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

static std::string upperCase(std::string s) {
  for (char &c : s)
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
  return s;
}

static std::string withSlash(std::string d) {
  if (!d.empty() && d.back() != '/' && d.back() != '\\') d += '/';
  return d;
}

void CardApp::findPaths(const char *argv0) {
  const char *base = SDL_GetBasePath();
  if (base && *base) exeDir_ = withSlash(base);
  else if (argv0) {
    std::string a(argv0);
    size_t s = a.find_last_of("/\\");
    exeDir_ = s == std::string::npos ? "./" : a.substr(0, s + 1);
  } else {
    exeDir_ = "./";
  }
#ifdef __DJGPP__
  configDir_ = exeDir_;   // next to the EXE, as DOS programs do
#else
  char *pref = SDL_GetPrefPath("solitaire-sdl", short_.c_str());
  configDir_ = pref ? withSlash(pref) : exeDir_;
  SDL_free(pref);
#endif
}

std::vector<std::string> CardApp::searchDirs() const {
  std::vector<std::string> d = {exeDir_, "./", exeDir_ + "cards/", exeDir_ + "sound/",
                                exeDir_ + "../cards/", exeDir_ + "../sound/",
                                exeDir_ + "../../cards/", exeDir_ + "../../sound/",
                                "cards/", "sound/", "../cards/", "../sound/"};
  return d;
}

std::string CardApp::findFile(const std::vector<std::string> &names) const {
  for (const std::string &dir : searchDirs())
    for (const std::string &n : names) {
      if (fileExists(dir + n)) return dir + n;
      if (fileExists(dir + upperCase(n))) return dir + upperCase(n);
    }
  return "";
}

void CardApp::loadSettings() {
#ifdef __DJGPP__
  settings_.load(configDir_ + upperCase(short_) + ".INI");
#else
  settings_.load(configDir_ + short_ + ".ini");
#endif
}

void CardApp::saveSettings() {
  settings_.set("deck", drawnCards_ ? std::string("drawn") : art_.deckPath());
  settings_.set("back", art_.customBack());
  settings_.setInt("sound", sound::enabled() ? 1 : 0);
  settings_.set("video", video::modeId());
  settings_.setInt("win", winSetting_);
  saveOptions(settings_);
#ifdef __DJGPP__
  settings_.save(configDir_ + upperCase(short_) + ".INI");
#else
  settings_.save(configDir_ + short_ + ".ini");
#endif
}

int CardApp::run(int argc, char **argv) {
  findPaths(argc > 0 ? argv[0] : nullptr);
  loadSettings();
  uint32_t seed = 0;
  bool haveSeed = false;
  for (int i = 1; i < argc; ++i) {
    if (argv[i][0] >= '0' && argv[i][0] <= '9') { seed = (uint32_t)strtoul(argv[i], nullptr, 10); haveSeed = true; }
    else if (!strcmp(argv[i], "-nosound") || !strcmp(argv[i], "/nosound")) settings_.setInt("sound", -1);
  }

  trace("SDL_Init");
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
    printf("SDL_Init: %s\n", SDL_GetError());
    return 1;
  }
  if (!video::open(title_.c_str(), settings_.get("video"))) {
    printf("Video: %s\n", SDL_GetError());
    SDL_Quit();
    return 1;
  }
  SDL_SetWindowTitle(video::window(), title_.c_str());

  trace("cards");
  // card pictures
  std::string deck = settings_.get("deck");
  drawnCards_ = deck == "drawn";
  if (drawnCards_) {
    art_.loadDeck("");
  } else {
    if (deck.empty() || !fileExists(deck)) deck = findFile({"cards.zip"});
    if (!art_.loadDeck(deck)) printf("No card pictures (cards.zip); drawing the cards\n");
  }
  std::string back = settings_.get("back");
  if (!back.empty()) art_.setCustomBack(back);

  trace("sound");
  // sound
  if (settings_.getInt("sound", 1) >= 0) {
    std::string zip = findFile({"sound.zip"});
    std::string dir;
    if (zip.empty()) {
      std::string f = findFile({"flip.wav"});
      if (!f.empty()) dir = f.substr(0, f.find_last_of("/\\"));
    }
    if (!sound::init(zip, dir)) printf("No sound\n");
  }
  sound::setEnabled(settings_.getInt("sound", 1) > 0);

  trace("layout");
  winSetting_ = settings_.getInt("win", 0);
  loadOptions(settings_);
  buildMenus();
  video::sizeChanged();
  relayout();
  srand((unsigned)time(nullptr) ^ SDL_GetTicks());
  if (haveSeed) newGame(seed);
  else newRandomGame();

  trace("main loop");
  loadScript();
  while (running_) {
    SDL_Event e;
    bool busy = animating() || winning_ || autoFinish_ || dragging_ || scriptPos_ < script_.size();
    runScript();
    if (busy) {
      while (SDL_PollEvent(&e)) handleEvent(e);
    } else if (SDL_WaitEventTimeout(&e, 100)) {
      handleEvent(e);
      while (SDL_PollEvent(&e)) handleEvent(e);
    }
    if (video::sizeChanged()) relayout();
    frame();
    if (busy) SDL_Delay(10);
  }
  saveSettings();
  sound::shutdown();
  video::close();
  SDL_Quit();
  return 0;
}

int CardApp::tableTop() const { return ui::MenuBar::height(); }
int CardApp::tableBottom() const { return fb_.h - (gfx::lineHeight(gfx::fontUI()) + 6); }

void CardApp::setCardWidth(int w) {
  if (w < 24) w = 24;
  cw_ = w;
  ch_ = (int)(w * CARD_ASPECT + 0.5f);
}

void CardApp::relayout() {
  int w = video::width(), h = video::height();
  if (w <= 0 || h <= 0) return;
  fb_.resize(w, h);
  under_.clear();
  layout(w, tableTop(), tableBottom());
  for (auto &d : dialogs_) d->layout(w, h);
  ensureCards();
  dirty_ = true;
}

void CardApp::ensureCards() {
  if (art_.built(cw_, ch_)) return;
#ifdef __DJGPP__
  std::string cache = configDir_ + upperCase(short_) + ".CAC";
#else
  std::string cache = configDir_ + short_ + ".cache";
#endif
  art_.build(cw_, ch_, cache, [this](int done, int total) { loadingScreen(done, total); });
  dirty_ = true;
}

void CardApp::loadingScreen(int done, int total) {
  if (!art_.hasImages()) return;
  static uint32_t last = 0;
  uint32_t now = SDL_GetTicks();
  if (done != 0 && done != total && now - last < 60) return;
  last = now;
  gfx::fillGradient(fb_, Rect(0, 0, fb_.w, fb_.h), TABLE_TOP, TABLE_BOTTOM);
  const FontData &f = gfx::fontBig();
  std::string t = "Preparing the cards...";
  gfx::text(fb_, f, (fb_.w - gfx::textWidth(f, t)) / 2, fb_.h / 2 - 50, t, rgb(255, 255, 255));
  Rect bar(fb_.w / 2 - 150, fb_.h / 2, 300, 16);
  gfx::frame(fb_, bar, rgb(230, 230, 230), 1);
  gfx::fill(fb_, Rect(bar.x + 2, bar.y + 2, (bar.w - 4) * done / std::max(1, total), bar.h - 4), rgb(240, 220, 90));
  video::present(fb_, {Rect(0, 0, fb_.w, fb_.h)});
  SDL_PumpEvents();
}

// ---------------------------------------------------------------- menus
void CardApp::buildMenus() {
  using ui::Menu;
  using ui::MenuItem;
  menu_.menus.clear();
  auto item = [](const std::string &l, const std::string &sc, std::function<void()> a) {
    MenuItem m;
    m.label = l;
    m.shortcut = sc;
    m.action = std::move(a);
    return m;
  };

  Menu game;
  game.title = "Game";
  game.items.push_back(item("New Game", "F2", [this] { newRandomGame(); }));
  game.items.push_back(item("Restart Game", "Ctrl+R", [this] { restartGame(); }));
  game.items.push_back(item("Game Number...", "Ctrl+G", [this] { askGameNumber(); }));
  game.items.push_back(MenuItem::sep());
  MenuItem u = item("Undo", "Ctrl+Z", [this] { doUndo(); });
  u.enabled = [this] { return !undo_.empty(); };
  game.items.push_back(u);
  game.items.push_back(item("Auto Finish", "F", [this] { autoFinish(); }));
  size_t before = game.items.size();
  buildGameMenu(game);
  if (game.items.size() != before) game.items.insert(game.items.begin() + before, MenuItem::sep());
  game.items.push_back(MenuItem::sep());
  game.items.push_back(item("Quit", "Ctrl+Q", [this] { running_ = false; }));
  menu_.menus.push_back(game);

  Menu opts;
  opts.title = "Options";
  MenuItem snd = item("Sound", "Ctrl+S", [this] { sound::setEnabled(!sound::enabled()); saveSettings(); });
  snd.checked = [] { return sound::available() && sound::enabled(); };
  snd.enabled = [] { return sound::available(); };
  opts.items.push_back(snd);
  opts.items.push_back(MenuItem::sep());
  opts.items.push_back(item("Card Deck...", "", [this] { chooseDeck(); }));
  MenuItem drawn = item("Drawn Cards", "", [this] { setDrawnCards(art_.hasImages()); });
  drawn.checked = [this] { return !art_.hasImages(); };
  opts.items.push_back(drawn);
  opts.items.push_back(item("Card Back...", "", [this] { chooseBack(); }));
  opts.items.push_back(item("Display Mode...", "", [this] { chooseMode(); }));
  if (video::canFullscreen()) opts.items.push_back(item("Full Screen", "F11", [] { video::toggleFullscreen(); }));
  opts.items.push_back(MenuItem::sep());
  const char *wins[3] = {"Win: Either, at Random", "Win: Bouncing Cards", "Win: Exploding Cards"};
  for (int i = 0; i < 3; ++i) {
    MenuItem w = item(wins[i], "", [this, i] { winSetting_ = i; saveSettings(); });
    w.radio = true;
    w.checked = [this, i] { return winSetting_ == i; };
    opts.items.push_back(w);
  }
  before = opts.items.size();
  buildOptionsMenu(opts);
  if (opts.items.size() != before) opts.items.insert(opts.items.begin() + before, MenuItem::sep());
  menu_.menus.push_back(opts);

  Menu help;
  help.title = "Help";
  help.items.push_back(item("How to Play", "F1", [this] { showHelp(); }));
  help.items.push_back(item("Keyboard", "", [this] { showKeys(); }));
  help.items.push_back(item("About", "", [this] { showAbout(); }));
  menu_.menus.push_back(help);
}

void CardApp::message(const std::string &title, const std::string &text) {
  showDialog(new ui::MessageDialog(title, text));
}

void CardApp::showDialog(ui::Dialog *d) {
  menu_.close();
  if (dragging_) finishDrag(false);
  d->layout(fb_.w, fb_.h);
  dialogs_.emplace_back(d);
  dirty_ = true;
}

void CardApp::showHelp() {
  showDialog(new ui::MessageDialog("How to Play - " + title_, howToPlay(), {"OK"}, nullptr, 520));
}

void CardApp::showKeys() {
  std::string k =
      "Mouse: drag cards to move them. Right-click: auto finish (FreeCell: the card to a "
      "foundation or a free cell).\n\n"
      "Arrow keys: move the cursor. Enter: pick up the cards at the cursor, then Enter again on "
      "where they go. Esc: put them back.\n"
      "Space: the stock.   F: auto finish.\n"
      "F2 or Ctrl+N: new game.   Ctrl+R: restart.   Ctrl+G: game number.\n"
      "Ctrl+Z or Backspace: undo.   Ctrl+S: sound on/off.\n"
      "F10 or Alt: the menus.   F1: how to play.   Ctrl+Q: quit.";
  std::string g = keysHelp();
  if (!g.empty()) k += "\n\n" + g;
  showDialog(new ui::MessageDialog("Keyboard", k, {"OK"}, nullptr, 520));
}

void CardApp::showAbout() {
  std::string text = title_ +
                     "\n\nPart of jasonbrianhall/solitaire. This is the SDL3 version, which also runs on "
                     "MS-DOS and FreeDOS (and vmdos), as well as Linux and Windows.\n\n"
                     "Cards: ";
  text += art_.hasImages() ? art_.deckPath() : std::string("drawn by the program (no cards.zip found)");
  text += "\nSound: ";
  text += sound::available() ? "on the default audio device" : "none";
  text += "\nScreen: " + video::modeId();
  showDialog(new ui::MessageDialog("About", text, {"OK"}, nullptr, 440));
}

std::vector<std::string> CardApp::findFiles(const std::string &ext) const {
  std::vector<std::string> out;
  std::vector<std::string> dirs = {exeDir_, "./", exeDir_ + "cards/", exeDir_ + "../cards/", "cards/"};
  for (const std::string &d : dirs) {
    DIR *dir = opendir(d.c_str());
    if (!dir) continue;
    while (struct dirent *e = readdir(dir)) {
      std::string n = e->d_name;
      if (n.size() < ext.size() || lowerCase(n.substr(n.size() - ext.size())) != ext) continue;
      std::string p = d + n;
      bool dup = false;
      for (const std::string &o : out)
        if (lowerCase(o.substr(o.find_last_of("/\\") + 1)) == lowerCase(n)) dup = true;
      if (!dup && fileExists(p)) out.push_back(p);
    }
    closedir(dir);
  }
  return out;
}

static std::string baseName(const std::string &p) {
  size_t s = p.find_last_of("/\\");
  return s == std::string::npos ? p : p.substr(s + 1);
}

// Use the cards drawn by the program, or go back to the card pictures
void CardApp::setDrawnCards(bool on) {
  std::string back = art_.customBack();
  if (on) {
    art_.loadDeck("");
  } else {
    std::string deck = art_.deckPath();
    if (deck.empty() || !fileExists(deck)) deck = findFile({"cards.zip"});
    if (!art_.loadDeck(deck)) {
      message("Card Deck", "There are no card pictures to use: cards.zip wasn't found, so the cards stay drawn.");
      art_.loadDeck("");
      on = true;
    }
  }
  drawnCards_ = on;
  art_.setCustomBack(back);
  ensureCards();
  saveSettings();
  dirty_ = true;
}

void CardApp::chooseDeck() {
  std::vector<std::string> decks;
  for (const std::string &z : findFiles(".zip")) {
    ZipFile zip;
    if (!zip.open(z)) continue;
    std::vector<uint8_t> tmp;
    bool isDeck = false;
    for (const std::string &n : zip.names())
      if (n == "ace_of_spades.png") isDeck = true;
    if (isDeck) decks.push_back(z);
  }
  std::vector<std::string> names = {"Drawn cards (no pictures)"};
  int cur = 0;
  for (size_t i = 0; i < decks.size(); ++i) {
    names.push_back(baseName(decks[i]));
    if (lowerCase(baseName(decks[i])) == lowerCase(baseName(art_.deckPath())) && art_.hasImages()) cur = (int)i + 1;
  }
  showDialog(new ui::ListDialog("Card Deck", names, cur, [this, decks](int i) {
    std::string back = art_.customBack();
    drawnCards_ = i == 0;
    if (i == 0) art_.loadDeck("");
    else if (!art_.loadDeck(decks[i - 1])) {
      message("Card Deck", "Couldn't read the card pictures in " + decks[i - 1] +
                               ".\n\nA deck is a ZIP of PNGs named like ace_of_spades.png, 10_of_hearts.png, "
                               "king_of_clubs.png and back.png.");
      art_.loadDeck("");
    }
    art_.setCustomBack(back);
    ensureCards();
    saveSettings();
    dirty_ = true;
  }));
}

void CardApp::chooseBack() {
  std::vector<std::string> backs;
  for (const std::string &p : findFiles(".png")) {
    FILE *f = fopen(p.c_str(), "rb");
    if (!f) continue;
    unsigned char head[64 * 1024];
    size_t n = fread(head, 1, sizeof head, f);
    fclose(f);
    int w, h, comp;
    // card-shaped pictures only (not the program icons)
    if (stbi_info_from_memory(head, (int)n, &w, &h, &comp) && h > w * 6 / 5) backs.push_back(p);
  }
  std::vector<std::string> names = {"The deck's own back"};
  int cur = 0;
  for (size_t i = 0; i < backs.size(); ++i) {
    names.push_back(baseName(backs[i]));
    if (backs[i] == art_.customBack()) cur = (int)i + 1;
  }
  showDialog(new ui::ListDialog("Card Back", names, cur, [this, backs](int i) {
    if (i == 0 || !art_.setCustomBack(backs[i - 1])) art_.setCustomBack("");
    ensureCards();
    saveSettings();
    dirty_ = true;
  }));
}

void CardApp::chooseMode() {
  std::vector<video::Mode> ms = video::modes();
  if (ms.empty()) {
    message("Display Mode", "No other display modes.");
    return;
  }
  std::vector<std::string> names;
  for (auto &m : ms) names.push_back(m.name);
  showDialog(new ui::ListDialog("Display Mode", names, video::currentMode(), [this](int i) {
    if (!video::setMode(i)) message("Display Mode", std::string("That mode didn't work: ") + SDL_GetError());
    video::sizeChanged();
    relayout();
    saveSettings();
  }));
}

void CardApp::askGameNumber() {
  showDialog(new ui::NumberDialog("Game Number", "Play game number (0 - 4294967295):",
                                  std::to_string(seed_), [this](const std::string &v) {
                                    if (!v.empty()) newGame((uint32_t)strtoul(v.c_str(), nullptr, 10));
                                  }));
}

// ---------------------------------------------------------------- games
void CardApp::newGame(uint32_t seed) {
  if (winning_) { winning_ = false; winDone_ = false; bouncers_.clear(); sparks_.clear(); }
  flies_.clear();
  autoFinish_ = false;
  if (dragging_) { dragging_ = false; }
  pressPile_ = -1;
  selPile_ = -1;
  undo_.clear();
  seed_ = seed;
  firstSeed_ = seed;
  moves_ = 0;
  clockRunning_ = false;
  elapsed_ = 0;
  for (Pile &p : piles_) p.clear();
  dealNext_ = 0;
  relayout();
  deal();
  play(SND_DEAL);
  if (kbActive_) kbFixIndex();
  dirty_ = true;
}

void CardApp::newRandomGame() {
  uint32_t s = ((uint32_t)rand() << 16 ^ (uint32_t)rand() ^ SDL_GetTicks()) % 1000000;
  newGame(s);
}

void CardApp::restartGame() { newGame(seed_); }

void CardApp::confirmNewGame(const std::function<void()> &change) {
  if (moves_ == 0 || winning_) {
    change();
    newGame(seed_);
    return;
  }
  showDialog(new ui::MessageDialog("New Game", "This starts a new game. Go ahead?", {"Yes", "No"},
                                   [this, change](int b) {
                                     if (b == 0) { change(); newRandomGame(); }
                                   }));
}

CardApp::Snapshot CardApp::snapshot() {
  Snapshot s;
  s.piles = piles_;
  saveExtra(s.extra);
  s.moves = moves_;
  return s;
}

void CardApp::pushUndo() {
  undo_.push_back(snapshot());
  if (undo_.size() > 400) undo_.erase(undo_.begin());
}

void CardApp::dropUndo() {
  if (!undo_.empty()) undo_.pop_back();
}

void CardApp::doUndo() {
  if (winning_) return;
  if (animating() || autoFinish_) cancelAnimations();
  if (undo_.empty()) return;
  Snapshot &s = undo_.back();
  piles_ = s.piles;
  loadExtra(s.extra);
  moves_ = s.moves;
  undo_.pop_back();
  selPile_ = -1;
  if (kbActive_) kbFixIndex();
  play(SND_FLIP);
  dirty_ = true;
}

// ---------------------------------------------------------------- geometry
void CardApp::fanSteps(int p, int &down, int &up) const {
  const Pile &pile = piles_[p];
  const PileGeo &g = geo_[p];
  down = std::max(3, ch_ * 12 / 100);
  up = std::max(6, ch_ * 23 / 100);
  int nd = 0, nu = 0;
  for (size_t i = 0; i + 1 < pile.size(); ++i) (pile[i].up ? nu : nd)++;
  int bottom = g.maxBottom > 0 ? g.maxBottom : tableBottom() - 4;
  int avail = bottom - g.y - ch_;
  if (nd * down + nu * up <= avail || avail <= 0) return;
  down = std::max(2, std::min(down, ch_ * 6 / 100));
  if (nu > 0) up = std::max(5, (avail - nd * down) / nu);
  if (nd * down + nu * up > avail && nd > 0) down = std::max(2, (avail - nu * up) / nd);
}

static int rightGap(const PileGeo &g, int cw) { return g.gap > 0 ? g.gap : cw * 22 / 100; }

int CardApp::drawFrom(int p) const {
  const Pile &pile = piles_[p];
  const PileGeo &g = geo_[p];
  int n = (int)pile.size();
  if (dragging_ && pressPile_ == p) n = pressIndex_;
  switch (g.fan) {
    case FAN_NONE: return std::max(0, n - 1);
    case FAN_RIGHT: return g.showLast > 0 ? std::max(0, (int)pile.size() - g.showLast) : 0;
    default: return 0;
  }
}

Rect CardApp::cardRect(int p, int i) const { return cardRectN(p, i, (int)piles_[p].size()); }

// n: the pile's size to lay out for (bigger while cards are flying to it)
Rect CardApp::cardRectN(int p, int i, int n) const {
  const PileGeo &g = geo_[p];
  const Pile &pile = piles_[p];
  int x = g.x, y = g.y;
  switch (g.fan) {
    case FAN_NONE: break;
    case FAN_DOWN: {
      int down, up;
      fanSteps(p, down, up);
      for (int k = 0; k < i && k < (int)pile.size(); ++k) y += pile[k].up ? up : down;
      if (i > (int)pile.size()) y += (i - (int)pile.size()) * up;
    } break;
    case FAN_RIGHT: {
      int first = g.showLast > 0 ? std::max(0, n - g.showLast) : 0;
      x += std::max(0, i - first) * rightGap(g, cw_);
    } break;
    case FAN_DEALS:
      x += (i / std::max(1, g.dealGroup)) * rightGap(g, cw_);
      break;
  }
  return Rect(x, y, cw_, ch_);
}

Rect CardApp::pileRect(int p) const {
  Rect r(geo_[p].x, geo_[p].y, cw_, ch_);
  if (!piles_[p].empty()) r = r.unite(cardRect(p, (int)piles_[p].size() - 1));
  return r;
}

// ---------------------------------------------------------------- drawing
void CardApp::drawCard(Surface &s, const PCard &pc, int x, int y) {
  gfx::blit(s, pc.up ? art_.face(pc.c) : art_.back(), x, y);
}

void CardApp::drawSlot(Surface &s, Rect r, const std::string &label) {
  gfx::fillRound(s, r, art_.radius(), rgba(0, 0, 0, 40));
  gfx::frameRound(s, r, art_.radius(), rgba(255, 255, 255, 90), 2);
  if (!label.empty()) {
    const FontData &f = gfx::fontBig();
    gfx::textCentered(s, f, r, label, rgba(255, 255, 255, 110));
  }
}

void CardApp::renderTable() {
  Surface &s = fb_;
  s.resetClip();
  int top = tableTop(), bottom = tableBottom();
  gfx::fillGradient(s, Rect(0, top, s.w, bottom - top), TABLE_TOP, TABLE_BOTTOM);
  for (size_t p = 0; p < piles_.size() && p < geo_.size(); ++p) {
    const PileGeo &g = geo_[p];
    if (!g.visible) continue;
    if (g.slot) drawSlot(s, Rect(g.x, g.y, cw_, ch_), g.label);
    const Pile &pile = piles_[p];
    int end = (int)pile.size();
    if (dragging_ && pressPile_ == (int)p) end = pressIndex_;
    int from = drawFrom((int)p);
    for (int i = from; i < end; ++i) {
      if (g.fan == FAN_DEALS && i % std::max(1, g.dealGroup) != 0) continue;
      Rect r = cardRect((int)p, i);
      drawCard(s, pile[i], r.x, r.y);
    }
  }
  drawExtra(s);

  // keyboard: the picked-up cards and the cursor
  if (selPile_ >= 0 && selPile_ < (int)piles_.size()) {
    const Pile &pile = piles_[selPile_];
    for (int i = std::max(selIndex_, 0); i < (int)pile.size(); ++i) {
      Rect r = cardRect(selPile_, i);
      gfx::fillRound(s, r, art_.radius(), rgba(60, 120, 255, 70));
    }
  }
  if (kbActive_ && kbPile_ >= 0 && kbPile_ < (int)piles_.size()) {
    Rect r = kbIndex_ >= 0 && kbIndex_ < (int)piles_[kbPile_].size()
                 ? cardRect(kbPile_, kbIndex_)
                 : Rect(geo_[kbPile_].x, geo_[kbPile_].y, cw_, ch_);
    Rect o(r.x - 3, r.y - 3, r.w + 6, r.h + 6);
    gfx::frameRound(s, o, art_.radius() + 3, rgb(255, 220, 40), 3);
  }

  if (winning_) {
    const FontData &f = gfx::fontBig();
    std::string t = "You won!";
    int w = gfx::textWidth(f, t);
    if (exploding_) {   // the cards fly over the table, which stays: say how to stop
      const FontData &fb = gfx::fontBold();
      std::string t2 = "Click or press a key to stop the celebration and start a new game";
      int w2 = gfx::textWidth(fb, t2);
      Rect b2((s.w - w2) / 2 - 12, bottom - fb.height - 30, w2 + 24, fb.height + 14);
      gfx::fillRound(s, b2, 6, rgba(0, 0, 0, 160));
      gfx::text(s, fb, b2.x + 12, b2.y + 7, t2, rgb(255, 255, 255));
    }
    Rect b((s.w - w) / 2 - 20, top + (bottom - top) / 2 - 30, w + 40, f.height + 20);
    gfx::fillRound(s, b, 8, rgba(0, 0, 0, 140));
    gfx::text(s, f, b.x + 20, b.y + 10, t, rgb(255, 230, 80));
  }

  drawStatus(s);
  menu_.draw(s, s.w, title_);
  if (!dialogs_.empty()) {
    gfx::fillBlend(s, Rect(0, 0, s.w, s.h), rgba(0, 0, 0, 70));
    for (auto &d : dialogs_) d->draw(s);
  }
  damage_.push_back(Rect(0, 0, s.w, s.h));
}

void CardApp::drawStatus(Surface &s) {
  int y = tableBottom();
  Rect r(0, y, s.w, s.h - y);
  gfx::fill(s, r, rgb(16, 52, 28));
  gfx::fill(s, Rect(0, y, s.w, 1), rgb(40, 90, 55));
  const FontData &f = gfx::fontUI();
  uint32_t secs = (clockRunning_ ? SDL_GetTicks() - startTicks_ : 0) / 1000;
  elapsed_ = secs;
  char buf[128];
  snprintf(buf, sizeof buf, "Game %lu     Moves: %d     Time: %lu:%02lu", (unsigned long)seed_, moves_,
           (unsigned long)(secs / 60), (unsigned long)(secs % 60));
  gfx::text(s, f, 8, y + 4, buf, rgb(220, 235, 220));
  std::string m = modeName();
  if (!m.empty()) gfx::text(s, f, s.w - 8 - gfx::textWidth(f, m), y + 4, m, rgb(220, 235, 220));
  damage_.push_back(r);
}

// Sprites (cards in the air, dragged cards, the mouse pointer) are drawn
// over the table each frame; what was under them is kept to put back.
void CardApp::restoreUnder() {
  for (auto it = under_.rbegin(); it != under_.rend(); ++it) {
    Rect r = it->r;
    for (int y = 0; y < r.h; ++y) memcpy(fb_.row(r.y + y) + r.x, &it->px[(size_t)y * r.w], r.w * 4);
    damage_.push_back(r);
  }
  under_.clear();
}

void CardApp::saveUnderAndDraw(Rect r, const std::function<void()> &draw) {
  r = r.intersect(Rect(0, 0, fb_.w, fb_.h));
  if (r.empty()) return;
  Under u;
  u.r = r;
  u.px.resize((size_t)r.w * r.h);
  for (int y = 0; y < r.h; ++y) memcpy(&u.px[(size_t)y * r.w], fb_.row(r.y + y) + r.x, r.w * 4);
  under_.push_back(std::move(u));
  draw();
  damage_.push_back(r);
}

static float ease(float t) { return 1 - (1 - t) * (1 - t); }

void CardApp::drawSprites() {
  uint32_t now = SDL_GetTicks();
  // dialogs and menus cover the table: no sprites under them but the pointer
  bool covered = !dialogs_.empty() || menu_.isOpen();
  if (!covered && winning_ && exploding_) {
    Rect area(0, tableTop(), fb_.w, tableBottom() - tableTop());
    for (const Spark &sp : sparks_) {
      const Surface &pic = art_.face(sp.c);
      float cx = sp.x + sp.src.w * 0.5f, cy = sp.y + sp.src.h * 0.5f;
      float e = (sp.src.w + sp.src.h) * 0.75f + 2;
      Rect box = Rect((int)(cx - e), (int)(cy - e), (int)(2 * e), (int)(2 * e)).intersect(area);
      saveUnderAndDraw(box, [&] {
        fb_.clip = box;
        gfx::blitRotated(fb_, pic, sp.src, cx, cy, sp.rot);
        fb_.resetClip();
      });
    }
  }
  if (!covered) {
    for (const Fly &f : flies_) {
      if (!f.aimed || now < f.start) continue;
      float t = std::min(1.0f, (now - f.start) / (float)std::max<uint32_t>(1, f.dur));
      t = ease(t);
      int x = (int)(f.x0 + (f.x1 - f.x0) * t), y = (int)(f.y0 + (f.y1 - f.y0) * t);
      saveUnderAndDraw(Rect(x, y, cw_, ch_), [&] { drawCard(fb_, f.pc, x, y); });
    }
    if (dragging_ && pressPile_ >= 0) {
      const Pile &pile = piles_[pressPile_];
      int down = 0, up = 0;
      if (geo_[pressPile_].fan == FAN_DOWN) fanSteps(pressPile_, down, up);
      int x = mouseX_ - grabDX_, y = mouseY_ - grabDY_;
      int n = (int)pile.size() - pressIndex_;
      Rect r(x, y, cw_, ch_ + std::max(0, n - 1) * up);
      saveUnderAndDraw(r, [&] {
        for (int k = 0; k < n; ++k) drawCard(fb_, pile[pressIndex_ + k], x, y + k * up);
      });
    }
  }
  if (video::drawsOwnCursor() && mouseShown_) {
    saveUnderAndDraw(Rect(mouseX_, mouseY_, 12, 19), [&] { drawCursor(mouseX_, mouseY_); });
  }
}

void CardApp::drawCursor(int x, int y) {
  static const char *const arrow[] = {
      "X           ", "XX          ", "X.X         ", "X..X        ", "X...X       ",
      "X....X      ", "X.....X     ", "X......X    ", "X.......X   ", "X........X  ",
      "X.........X ", "X......XXXXX", "X...X..X    ", "X..XX..X    ", "X.X  X..X   ",
      "XX   X..X   ", "X     X..X  ", "      X..X  ", "       XX   "};
  for (int r = 0; r < 19; ++r)
    for (int c = 0; c < 12; ++c) {
      char ch = arrow[r][c];
      int px = x + c, py = y + r;
      if (ch == ' ' || px < 0 || py < 0 || px >= fb_.w || py >= fb_.h) continue;
      fb_.row(py)[px] = ch == 'X' ? rgb(0, 0, 0) : rgb(255, 255, 255);
    }
}

void CardApp::frame() {
  uint32_t now = SDL_GetTicks();
  restoreUnder();
  if (winning_) updateWin(now);
  updateFlies(now);
  if (!winning_ && autoFinish_ && flies_.empty() && dialogs_.empty()) {
    if (autoStep()) {
      autoMoved_ = true;
      countMove();
    } else {
      autoFinish_ = false;
      if (!autoMoved_) dropUndo();
      afterMove();
      checkWin();
    }
  }
  if (dirty_ && !(winning_ && winDrawnBanner_)) {
    renderTable();
    dirty_ = false;
    if (winning_) winDrawnBanner_ = true;
  } else if (!winning_ && clockRunning_ && (SDL_GetTicks() - startTicks_) / 1000 != elapsed_) {
    drawStatus(fb_);
  }
  drawSprites();
  // fewer, bigger copies when there are many little ones
  if (damage_.size() > 12) {
    Rect u;
    for (const Rect &r : damage_) u = u.unite(r);
    damage_.assign(1, u);
  }
  video::present(fb_, damage_);
  damage_.clear();
}

// ---------------------------------------------------------------- animation
void CardApp::flyCard(const PCard &pc, int x, int y, int to, int delay, int duration, SoundId snd) {
  Fly f;
  f.pc = pc;
  f.x0 = (float)x;
  f.y0 = (float)y;
  f.to = to;
  f.start = SDL_GetTicks() + (uint32_t)std::max(0, delay);
  f.dur = (uint32_t)std::max(1, duration);
  f.snd = snd;
  flies_.push_back(f);
}

void CardApp::moveAnimated(int from, int index, int to, int delay, SoundId snd) {
  Pile &src = piles_[from];
  if (index < 0 || index >= (int)src.size()) return;
  std::vector<Rect> starts;
  for (int i = index; i < (int)src.size(); ++i) starts.push_back(cardRect(from, i));
  std::vector<PCard> cards(src.begin() + index, src.end());
  src.erase(src.begin() + index, src.end());
  Rect target = cardRect(to, (int)piles_[to].size());
  float dx = (float)(target.x - starts[0].x), dy = (float)(target.y - starts[0].y);
  float dist = std::sqrt(dx * dx + dy * dy);
  int dur = (int)std::min(320.0f, 120 + dist * 0.25f);
  for (size_t k = 0; k < cards.size(); ++k)
    flyCard(cards[k], starts[k].x, starts[k].y, to, delay, dur, k + 1 == cards.size() ? snd : SND_COUNT);
  dirty_ = true;
}

void CardApp::dealCard(const PCard &pc, int to, int x, int y) {
  flyCard(pc, x, y, to, (int)dealNext_, 200, SND_COUNT);
  dealNext_ += piles_.size() > 20 ? 14 : 24;
}

void CardApp::updateFlies(uint32_t now) {
  if (flies_.empty()) return;
  // aim the ones that are leaving: at the end of their pile, after the
  // cards already on their way there
  for (size_t i = 0; i < flies_.size(); ++i) {
    Fly &f = flies_[i];
    if (f.aimed || now < f.start) continue;
    int ahead = 0, all = 0;
    for (size_t k = 0; k < flies_.size(); ++k)
      if (flies_[k].to == f.to) {
        ++all;
        if (k < i) ++ahead;
      }
    int size = (int)piles_[f.to].size();
    Rect r = cardRectN(f.to, size + ahead, size + all);
    f.x1 = (float)r.x;
    f.y1 = (float)r.y;
    f.aimed = true;
  }
  bool landed = false;
  for (size_t i = 0; i < flies_.size();) {
    Fly &f = flies_[i];
    bool earlierSame = false;
    for (size_t k = 0; k < i; ++k)
      if (flies_[k].to == f.to) earlierSame = true;
    if (f.aimed && !earlierSame && now >= f.start + f.dur) {
      piles_[f.to].push_back(f.pc);
      if (f.snd != SND_COUNT) play(f.snd);
      flies_.erase(flies_.begin() + i);
      landed = true;
      continue;
    }
    ++i;
  }
  if (landed) {
    dirty_ = true;
    if (flies_.empty()) {
      afterMove();
      if (!autoFinish_) checkWin();
    }
  }
}

void CardApp::cancelAnimations() {
  for (int guard = 0; guard < 2000; ++guard) {
    for (Fly &f : flies_) piles_[f.to].push_back(f.pc);
    bool had = !flies_.empty();
    flies_.clear();
    if (had) afterMove();
    if (!autoFinish_) break;
    if (autoStep()) {
      autoMoved_ = true;
      countMove();
    } else {
      autoFinish_ = false;
      if (!autoMoved_) dropUndo();
      afterMove();
    }
  }
  dirty_ = true;
  checkWin();
}

void CardApp::autoFinish() {
  if (winning_ || autoFinish_) return;
  if (animating()) cancelAnimations();
  pushUndo();
  autoFinish_ = true;
  autoMoved_ = false;
}

void CardApp::checkWin() {
  if (!winning_ && flies_.empty() && won()) startWin();
}

void CardApp::winCards(std::vector<WinCard> &out) {
  for (size_t p = 0; p < piles_.size(); ++p)
    for (int i = (int)piles_[p].size() - 1; i >= 0; --i) {
      Rect r = cardRect((int)p, i);
      out.push_back({piles_[p][i].c, r.x, r.y});
    }
}

void CardApp::startWin() {
  winning_ = true;
  winDone_ = false;
  winDrawnBanner_ = false;
  clockRunning_ = false;
  winQueue_.clear();
  winCards(winQueue_);
  winNext_ = 0;
  bouncers_.clear();
  sparks_.clear();
  exploding_ = winSetting_ == 2 || (winSetting_ == 0 && (rand() & 1));
  launchTimer_ = 0;
  winTick_ = SDL_GetTicks();
  menu_.close();
  play(SND_WIN);
  dirty_ = true;
}

void CardApp::stopWin() {
  winning_ = false;
  bouncers_.clear();
  sparks_.clear();
  newRandomGame();
}

void CardApp::updateWin(uint32_t now) {
  if (!winDrawnBanner_) return;   // the table with the banner goes first
  if (exploding_) { updateExplode(now); return; }
  int steps = 0;
  int floor = tableBottom();
  float scale = fb_.h / 600.0f;
  while (now - winTick_ >= 16 && steps < 4) {
    winTick_ += 16;
    ++steps;
    // a new card every 10 steps, up to 4 in the air
    static int counter = 0;
    if (++counter >= 10 && winNext_ < winQueue_.size() && bouncers_.size() < 4) {
      counter = 0;
      const WinCard &w = winQueue_[winNext_++];
      Bouncer b;
      b.c = w.c;
      b.x = (float)w.x;
      b.y = (float)w.y;
      float speed = (2.0f + (rand() % 400) / 100.0f) * scale;
      b.vx = (rand() & 1) ? speed : -speed;
      if (w.x < fb_.w / 4) b.vx = speed;
      if (w.x > fb_.w * 3 / 4) b.vx = -speed;
      b.vy = -((rand() % 600) / 100.0f) * scale;
      bouncers_.push_back(b);
    }
    for (size_t i = 0; i < bouncers_.size();) {
      Bouncer &b = bouncers_[i];
      b.vy += 0.45f * scale;
      b.x += b.vx;
      b.y += b.vy;
      if (b.y + ch_ > floor) {
        b.y = (float)(floor - ch_);
        b.vy = -b.vy * 0.75f;
        if (b.vy > -2 * scale) b.vy = -2 * scale * 2;   // keep it hopping off the screen
      }
      if (b.x + cw_ < 0 || b.x > fb_.w) {
        bouncers_.erase(bouncers_.begin() + i);
        continue;
      }
      // a trail: drawn straight onto the screen, never cleared
      int x = (int)b.x, y = (int)b.y;
      fb_.clip = Rect(0, tableTop(), fb_.w, floor - tableTop());
      drawCard(fb_, PCard(b.c, true), x, y);
      fb_.resetClip();
      damage_.push_back(Rect(x, y, cw_, ch_).intersect(Rect(0, tableTop(), fb_.w, floor - tableTop())));
      ++i;
    }
  }
  if (now - winTick_ > 200) winTick_ = now;   // fell behind (slow machine): don't catch up
  if (!winDone_ && winNext_ >= winQueue_.size() && bouncers_.empty()) {
    winDone_ = true;
    const FontData &f = gfx::fontBold();
    std::string t = "Click or press a key for a new game";
    int w = gfx::textWidth(f, t);
    Rect b((fb_.w - w) / 2 - 12, floor - f.height - 30, w + 24, f.height + 14);
    gfx::fillRound(fb_, b, 6, rgba(0, 0, 0, 160));
    gfx::text(fb_, f, b.x + 12, b.y + 7, t, rgb(255, 255, 255));
    damage_.push_back(b);
  }
}

// The GTK version's celebration: cards shoot out of the foundations
// spinning, and most burst into pieces in the middle of the screen. It goes
// on (starting over with the same cards) until a click or a key.
void CardApp::launchSpark() {
  if (winQueue_.empty()) return;
  if (winNext_ >= winQueue_.size()) {
    if (!sparks_.empty()) return;   // let the last ones go, then again
    winNext_ = 0;
  }
  const WinCard &w = winQueue_[winNext_++];
  float k = fb_.h / 768.0f;
  float speed = (15 + rand() % 5) * k;
  if (rand() & 1) speed = -speed;
  const float kPi = 3.14159265f;
  int pick = rand() % 100;
  float angle;
  if (pick < 5) angle = kPi / 2 + (rand() % 200 - 100) / 1000.0f * kPi / 8;   // straight
  else if (pick < 15) angle = (rand() & 1) ? kPi * 0.6f + (rand() % 500) / 1000.0f * kPi / 6
                                           : kPi * 0.4f - (rand() % 500) / 1000.0f * kPi / 6;   // high arc
  else if (pick < 55) angle = kPi * 3 / 4 + (rand() % 1000) / 1000.0f * kPi / 4;   // left
  else angle = kPi / 4 + (rand() % 1000) / 1000.0f * kPi / 4;                     // right
  Spark sp;
  sp.c = w.c;
  sp.src = Rect(0, 0, cw_, ch_);
  sp.whole = true;
  sp.x = (float)w.x;
  sp.y = (float)w.y;
  sp.vx = std::cos(angle) * speed;
  sp.vy = std::sin(angle) * speed;
  sp.rot = 0;
  sp.vrot = (rand() % 20 - 10) / 10.0f;
  sparks_.push_back(sp);
}

void CardApp::explode(const Spark &card) {
  play(SND_FIREWORK);
  float k = fb_.h / 768.0f;
  const int grid = 4;
  int fw = cw_ / grid, fh = ch_ / grid;
  float ccx = card.x + cw_ * 0.5f, ccy = card.y + ch_ * 0.5f;
  for (int row = 0; row < grid; ++row)
    for (int col = 0; col < grid; ++col) {
      Spark f;
      f.c = card.c;
      f.whole = false;
      f.src = Rect(col * fw, row * fh, fw, fh);
      f.x = card.x + col * fw;
      f.y = card.y + row * fh;
      // away from the middle of the card, and upwards
      float dx = f.x + fw * 0.5f - ccx, dy = f.y + fh * 0.5f - ccy;
      float m = std::sqrt(dx * dx + dy * dy);
      if (m > 0.001f) { dx /= m; dy /= m; }
      float speed = (12.0f + rand() % 8) * k;
      f.vx = dx * speed + (rand() % 10 - 5) * k;
      f.vy = dy * speed - (15.0f + rand() % 10) * k;
      f.rot = card.rot;
      f.vrot = (rand() % 60 - 30) / 5.0f;
      sparks_.push_back(f);
    }
}

void CardApp::updateExplode(uint32_t now) {
  float k = fb_.h / 768.0f;
  int top = tableTop(), floor = tableBottom();
  int steps = 0;
  while (now - winTick_ >= 16 && steps < 4) {
    winTick_ += 16;
    ++steps;
    // a card every 100 ms; sometimes four at once
    launchTimer_ += 16;
    if (launchTimer_ >= 100) {
      launchTimer_ = 0;
      int n = rand() % 100 < 10 ? 4 : 1;
      for (int i = 0; i < n; ++i) launchSpark();
    }
    float lo = top + (floor - top) * 0.3f, hi = top + (floor - top) * 0.7f;
    std::vector<Spark> born;
    for (size_t i = 0; i < sparks_.size();) {
      Spark &sp = sparks_[i];
      sp.x += sp.vx;
      sp.y += sp.vy;
      sp.vy += 0.8f * k;
      sp.rot += sp.vrot * (sp.whole ? 0.1f : 0.05f);
      if (sp.whole && sp.y > lo && sp.y < hi && rand() % 100 < 5) {
        Spark card = sp;
        sparks_.erase(sparks_.begin() + i);
        explode(card);
        continue;
      }
      // now and then a piece low on the screen bounces back up
      if (!sp.whole && sp.vy > 0 && sp.y > (top + floor) * 0.5f && sp.y < floor - sp.src.h &&
          rand() % 1000 < 5) {
        sp.vy = -sp.vy * 0.8f;
        sp.vx += (rand() % 11 - 5) * k;
        sp.vrot *= 1.5f;
      }
      if (sp.x < -2 * cw_ || sp.x > fb_.w + cw_ || sp.y > floor + ch_) {
        sparks_.erase(sparks_.begin() + i);
        continue;
      }
      ++i;
    }
    // too many pieces at once would crawl on an old machine
    if (sparks_.size() > 400) sparks_.erase(sparks_.begin(), sparks_.begin() + (sparks_.size() - 400));
  }
  if (now - winTick_ > 200) winTick_ = now;
}

// ---------------------------------------------------------------- input
void CardApp::handleEvent(const SDL_Event &e) {
  switch (e.type) {
    case SDL_EVENT_QUIT:
      running_ = false;
      break;
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_EXPOSED:
      dirty_ = true;
      break;
    case SDL_EVENT_MOUSE_MOTION:
      mouseMotion((int)e.motion.x, (int)e.motion.y);
      break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
      mouseDown((int)e.button.x, (int)e.button.y, e.button.button, e.button.clicks);
      break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
      mouseUp((int)e.button.x, (int)e.button.y, e.button.button);
      break;
    case SDL_EVENT_MOUSE_WHEEL:
      if (!dialogs_.empty() && dialogs_.back()->wheel(e.wheel.y > 0 ? 1 : -1)) dirty_ = true;
      break;
    case SDL_EVENT_KEY_DOWN:
      keyDown(e.key.key, e.key.mod);
      break;
    case SDL_EVENT_KEY_UP:
      // a lone Alt opens the menu bar, as in DOS and Windows programs
      if ((e.key.key == SDLK_LALT || e.key.key == SDLK_RALT) && dialogs_.empty() && !winning_) {
        if (menu_.isOpen()) menu_.close();
        else menu_.openMenu(-1);
        dirty_ = true;
      }
      break;
    default:
      break;
  }
}

bool CardApp::hitTest(int x, int y, int &pile, int &index) {
  for (int p = (int)piles_.size() - 1; p >= 0; --p) {
    const PileGeo &g = geo_[p];
    if (!g.visible) continue;
    const Pile &pl = piles_[p];
    for (int i = (int)pl.size() - 1; i >= drawFrom(p); --i) {
      if (g.fan == FAN_DEALS) {
        if (pileRect(p).contains(x, y)) { pile = p; index = (int)pl.size() - 1; return true; }
        break;
      }
      if (cardRect(p, i).contains(x, y) && hitTestable(p, i)) {
        pile = p;
        index = i;
        return true;
      }
    }
    if (pl.empty() && Rect(g.x, g.y, cw_, ch_).contains(x, y)) {
      pile = p;
      index = -1;
      return true;
    }
  }
  return false;
}

int CardApp::dropTargetFor(int from, int index) {
  (void)index;
  Rect drag(mouseX_ - grabDX_, mouseY_ - grabDY_, cw_, ch_);
  int best = -1, bestArea = 0;
  for (int p = 0; p < (int)piles_.size(); ++p) {
    if (p == from || !geo_[p].visible || !geo_[p].dropTarget) continue;
    if (piles_[p].empty() ? !geo_[p].slot : !hitTestable(p, (int)piles_[p].size() - 1)) continue;
    Rect t = piles_[p].empty() ? Rect(geo_[p].x, geo_[p].y, cw_, ch_) : cardRect(p, (int)piles_[p].size() - 1);
    if (geo_[p].fan == FAN_DOWN) t = t.unite(pileRect(p));
    int a = drag.intersect(t).area();
    if (t.contains(mouseX_, mouseY_)) a += cw_ * ch_;   // where the pointer is wins
    if (a > bestArea) { bestArea = a; best = p; }
  }
  return best;
}

void CardApp::mouseDown(int x, int y, int button, int clicks) {
  mouseX_ = x;
  mouseY_ = y;
  if (kbActive_ || selPile_ >= 0) {
    kbActive_ = false;
    selPile_ = -1;
    dirty_ = true;
  }
  if (!dialogs_.empty()) {
    ui::Dialog *d = dialogs_.back().get();
    if (d->rect.contains(x, y)) d->mouseDown(x, y);
    if (d->done) dialogs_.erase(std::find_if(dialogs_.begin(), dialogs_.end(),
                                             [d](const std::unique_ptr<ui::Dialog> &p) { return p.get() == d; }));
    dirty_ = true;
    return;
  }
  if (winning_) {
    stopWin();
    return;
  }
  if (menu_.isOpen() || y < tableTop()) {
    if (menu_.mouseDown(x, y)) dirty_ = true;
    return;
  }
  if (animating() || autoFinish_) {
    cancelAnimations();
    return;
  }
  int p, i;
  if (!hitTest(x, y, p, i)) return;
  if (button == SDL_BUTTON_RIGHT) {
    pushUndo();
    if (rightClick(p, i)) {
      countMove();
      afterMove();
      checkWin();
      dirty_ = true;
    } else {
      dropUndo();
    }
    return;
  }
  if (button != SDL_BUTTON_LEFT) return;
  if (clicks >= 2) {
    pushUndo();
    if (doubleClick(p, i)) {
      countMove();
      afterMove();
      checkWin();
      dirty_ = true;
      return;
    }
    dropUndo();   // not a double-click move: an ordinary click (the stock, quickly)
  }
  pressPile_ = p;
  pressIndex_ = i;
  pressX_ = x;
  pressY_ = y;
  if (i >= 0) {
    Rect r = cardRect(p, i);
    grabDX_ = x - r.x;
    grabDY_ = y - r.y;
  }
}

void CardApp::mouseMotion(int x, int y) {
  mouseX_ = x;
  mouseY_ = y;
  mouseShown_ = true;
  lastMouseMove_ = SDL_GetTicks();
  if (!dialogs_.empty()) {
    if (dialogs_.back()->mouseMove(x, y)) dirty_ = true;
    return;
  }
  if (menu_.mouseMove(x, y)) dirty_ = true;
  if (pressPile_ >= 0 && !dragging_ && pressIndex_ >= 0) {
    if (std::abs(x - pressX_) + std::abs(y - pressY_) > 4 && canDrag(pressPile_, pressIndex_)) {
      dragging_ = true;
      play(SND_FLIP);
      dirty_ = true;   // the dragged cards leave the table
    }
  }
}

void CardApp::finishDrag(bool accept) {
  int from = pressPile_, index = pressIndex_;
  dragging_ = false;
  pressPile_ = -1;
  dirty_ = true;
  if (from < 0 || index < 0 || index >= (int)piles_[from].size()) return;
  int to = accept ? dropTargetFor(from, index) : -1;
  if (to >= 0) {
    pushUndo();
    if (drop(from, index, to)) {
      countMove();
      play(SND_PLACE);
      afterMove();
      checkWin();
      return;
    }
    dropUndo();
  }
  // back where they came from
  Pile &src = piles_[from];
  int down = 0, up = 0;
  if (geo_[from].fan == FAN_DOWN) fanSteps(from, down, up);
  std::vector<PCard> cards(src.begin() + index, src.end());
  src.erase(src.begin() + index, src.end());
  for (size_t k = 0; k < cards.size(); ++k)
    flyCard(cards[k], mouseX_ - grabDX_, mouseY_ - grabDY_ + (int)k * up, from, 0, 160);
}

void CardApp::mouseUp(int x, int y, int button) {
  mouseX_ = x;
  mouseY_ = y;
  if (!dialogs_.empty()) {
    dialogs_.back()->mouseUp(x, y);
    dirty_ = true;
    return;
  }
  if (menu_.isOpen()) {
    if (menu_.mouseUp(x, y)) dirty_ = true;
    return;
  }
  if (button != SDL_BUTTON_LEFT) return;
  if (dragging_) {
    finishDrag(true);
    return;
  }
  if (pressPile_ >= 0) {
    int p = pressPile_, i = pressIndex_;
    pressPile_ = -1;
    pushUndo();
    if (click(p, i)) {
      countMove();
      afterMove();
      checkWin();
      dirty_ = true;
    } else {
      dropUndo();
    }
  }
}

std::vector<int> CardApp::keyboardPiles() {
  std::vector<int> v;
  for (int p = 0; p < (int)piles_.size(); ++p)
    if (geo_[p].visible) v.push_back(p);
  // reading order: rows top to bottom, then left to right
  std::stable_sort(v.begin(), v.end(), [this](int a, int b) {
    if (std::abs(geo_[a].y - geo_[b].y) > ch_ / 3) return geo_[a].y < geo_[b].y;
    return geo_[a].x < geo_[b].x;
  });
  return v;
}

void CardApp::kbFixIndex() {
  if (kbPile_ < 0 || kbPile_ >= (int)piles_.size()) {
    std::vector<int> v = keyboardPiles();
    kbPile_ = v.empty() ? -1 : v[0];
  }
  if (kbPile_ < 0) return;
  int n = (int)piles_[kbPile_].size();
  if (kbIndex_ >= n || kbIndex_ < 0) kbIndex_ = n - 1;
  if (n > 0 && kbIndex_ < 0) kbIndex_ = 0;
}

void CardApp::kbStart() {
  if (kbActive_) return;
  kbActive_ = true;
  mouseShown_ = false;
  std::vector<int> v = keyboardPiles();
  if (kbPile_ < 0 && !v.empty()) kbPile_ = v[0];
  kbIndex_ = kbPile_ >= 0 ? (int)piles_[kbPile_].size() - 1 : -1;
  kbFixIndex();
}

void CardApp::kbMoveH(int dir) {
  if (keyboardMove(dir, 0)) { kbFixIndex(); return; }
  std::vector<int> v = keyboardPiles();
  if (v.empty()) return;
  int cur = (int)(std::find(v.begin(), v.end(), kbPile_) - v.begin());
  // stay in the same row: the next pile sideways at about the same height
  int best = -1, bestD = 1 << 30;
  for (int p : v) {
    if (p == kbPile_) continue;
    int dy = std::abs(geo_[p].y - geo_[kbPile_].y);
    if (dy > ch_ / 3) continue;
    int dx = (geo_[p].x - geo_[kbPile_].x) * dir;
    if (dx <= 0) continue;
    if (dx < bestD) { bestD = dx; best = p; }
  }
  if (best < 0) {   // wrap around to the next row
    int n = (int)v.size();
    best = v[((cur < n ? cur : 0) + dir + n) % n];
  }
  kbPile_ = best;
  kbIndex_ = (int)piles_[kbPile_].size() - 1;
  kbFixIndex();
}

void CardApp::kbMoveV(int dir) {
  if (keyboardMove(0, dir)) { kbFixIndex(); return; }
  const Pile &pile = piles_[kbPile_];
  if (geo_[kbPile_].fan == FAN_DOWN && !pile.empty()) {
    if (dir < 0 && kbIndex_ > 0 && pile[kbIndex_ - 1].up && canDrag(kbPile_, kbIndex_ - 1)) {
      --kbIndex_;
      return;
    }
    if (dir > 0 && kbIndex_ < (int)pile.size() - 1) {
      ++kbIndex_;
      return;
    }
  }
  // the nearest pile above or below
  int best = -1, bestD = 1 << 30;
  for (int p : keyboardPiles()) {
    int dy = (geo_[p].y - geo_[kbPile_].y) * dir;
    if (dy <= ch_ / 3) continue;
    int d = std::abs(geo_[p].x - geo_[kbPile_].x) * 3 + dy;
    if (d < bestD) { bestD = d; best = p; }
  }
  if (best >= 0) {
    kbPile_ = best;
    kbIndex_ = (int)piles_[kbPile_].size() - 1;
    kbFixIndex();
  }
}

void CardApp::kbEnter() {
  if (kbPile_ < 0) return;
  if (selPile_ < 0) {
    pushUndo();
    if (click(kbPile_, kbIndex_)) {
      countMove();
      afterMove();
      checkWin();
      kbFixIndex();
      return;
    }
    dropUndo();
    if (kbIndex_ >= 0 && canDrag(kbPile_, kbIndex_)) {
      selPile_ = kbPile_;
      selIndex_ = kbIndex_;
      play(SND_FLIP);
    }
    return;
  }
  if (selPile_ == kbPile_) {
    selPile_ = -1;
    return;
  }
  pushUndo();
  if (selIndex_ < (int)piles_[selPile_].size() && drop(selPile_, selIndex_, kbPile_)) {
    selPile_ = -1;
    countMove();
    play(SND_PLACE);
    afterMove();
    checkWin();
    kbIndex_ = (int)piles_[kbPile_].size() - 1;
    kbFixIndex();
  } else {
    dropUndo();
  }
}

void CardApp::keyDown(SDL_Keycode key, SDL_Keymod mod) {
  bool ctrl = (mod & SDL_KMOD_CTRL) != 0;
  if (!dialogs_.empty()) {
    ui::Dialog *d = dialogs_.back().get();
    d->key(key, mod);
    if (d->done) dialogs_.erase(std::find_if(dialogs_.begin(), dialogs_.end(),
                                             [d](const std::unique_ptr<ui::Dialog> &p) { return p.get() == d; }));
    dirty_ = true;
    return;
  }
  if (winning_) {
    if (key != SDLK_LALT && key != SDLK_RALT && key != SDLK_LCTRL && key != SDLK_RCTRL &&
        key != SDLK_LSHIFT && key != SDLK_RSHIFT)
      stopWin();
    return;
  }
  if (menu_.isOpen()) {
    menu_.key(key, mod);
    dirty_ = true;
    return;
  }
  if (key == SDLK_LALT || key == SDLK_RALT) return;   // on release
  if (dragging_) {
    if (key == SDLK_ESCAPE) finishDrag(false);
    return;
  }
  if (animating() || autoFinish_) cancelAnimations();

  if (ctrl) {
    switch (key) {
      case SDLK_N: newRandomGame(); return;
      case SDLK_R: restartGame(); return;
      case SDLK_G: askGameNumber(); return;
      case SDLK_Z: doUndo(); return;
      case SDLK_Q: running_ = false; return;
      case SDLK_S: sound::setEnabled(!sound::enabled()); saveSettings(); dirty_ = true; return;
      default: break;
    }
  }
  if (gameKey(key, mod)) { dirty_ = true; return; }
  switch (key) {
    case SDLK_F1: showHelp(); return;
    case SDLK_F2: newRandomGame(); return;
    case SDLK_F10: menu_.openMenu(-1); dirty_ = true; return;
    case SDLK_F11: video::toggleFullscreen(); return;
    case SDLK_BACKSPACE: doUndo(); return;
    case SDLK_F: autoFinish(); return;
    case SDLK_ESCAPE:
      if (selPile_ >= 0) { selPile_ = -1; dirty_ = true; }
      else { menu_.openMenu(-1); dirty_ = true; }
      return;
    case SDLK_SPACE: {
      pushUndo();
      if (stockAction()) { countMove(); afterMove(); checkWin(); kbFixIndex(); dirty_ = true; }
      else dropUndo();
      return;
    }
    case SDLK_X:
      if (mod & SDL_KMOD_ALT) running_ = false;
      return;
    default: break;
  }
  bool nav = key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_UP || key == SDLK_DOWN ||
             key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_TAB;
  if (!nav) return;
  bool fresh = !kbActive_;
  kbStart();
  dirty_ = true;
  if (fresh && key != SDLK_RETURN && key != SDLK_KP_ENTER) return;   // first press shows the cursor
  switch (key) {
    case SDLK_LEFT: kbMoveH(-1); break;
    case SDLK_RIGHT: kbMoveH(1); break;
    case SDLK_TAB: kbMoveH((mod & SDL_KMOD_SHIFT) ? -1 : 1); break;
    case SDLK_UP: kbMoveV(-1); break;
    case SDLK_DOWN: kbMoveV(1); break;
    default: kbEnter(); break;
  }
}

// ---------------------------------------------------------------- test scripts
// SOLITAIRE_SCRIPT=file runs commands, one a line, as if typed and clicked:
//   wait MS | move X Y | click X Y [right] | dclick X Y | drag X1 Y1 X2 Y2
//   key NAME [ctrl|shift|alt] | seed N | finish | shot FILE.BMP | dump FILE | quit
//   pclick / prclick PILE INDEX | pdrag PILE INDEX TOPILE | set PILE CARDS.. | testwin
// For testing the game on systems without a person at the keyboard (DOSBox
// runs, CI); nothing happens without the variable.
void CardApp::loadScript() {
  const char *f = getenv("SOLITAIRE_SCRIPT");
  if (!f || !*f) return;
  FILE *in = fopen(f, "r");
  if (!in) return;
  char line[256];
  while (fgets(line, sizeof line, in)) {
    std::string l(line);
    while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
    if (!l.empty() && l[0] != '#') script_.push_back(l);
  }
  fclose(in);
}

void CardApp::screenshot(const std::string &file) {
  SDL_Surface *s = SDL_CreateSurfaceFrom(fb_.w, fb_.h, SDL_PIXELFORMAT_XRGB8888, fb_.px.data(), fb_.w * 4);
  if (!s) return;
  SDL_SaveBMP(s, file.c_str());
  SDL_DestroySurface(s);
}

void CardApp::dumpState(const std::string &file) {
  FILE *f = fopen(file.c_str(), "w");
  if (!f) return;
  static const char *R = "?A23456789TJQK", *S = "CDHS";
  fprintf(f, "seed %lu moves %d won %d winning %d\n", (unsigned long)seed_, moves_, won() ? 1 : 0, winning_ ? 1 : 0);
  for (size_t p = 0; p < piles_.size(); ++p) {
    fprintf(f, "%u:", (unsigned)p);
    for (const PCard &c : piles_[p]) fprintf(f, " %c%c%s", R[c.c.rank], S[c.c.suit], c.up ? "" : "*");
    fprintf(f, "\n");
  }
  fclose(f);
}

void CardApp::runScript() {
  uint32_t now = SDL_GetTicks();
  while (scriptPos_ < script_.size() && now >= scriptWait_) {
    // let cards land and the screen catch up before the next command
    if (animating() || autoFinish_) return;
    char cmd[32] = {0}, arg[200] = {0};
    int a = 0, b = 0, c = 0, d = 0;
    const std::string &l = script_[scriptPos_++];
    trace(l.c_str());
    sscanf(l.c_str(), "%31s", cmd);
    std::string rest = l.size() > strlen(cmd) ? l.substr(strlen(cmd) + 1) : "";
    std::string sc(cmd);
    if (sc == "wait") { scriptWait_ = now + (uint32_t)atoi(rest.c_str()); return; }
    if (sc == "move") { sscanf(rest.c_str(), "%d %d", &a, &b); mouseMotion(a, b); }
    else if (sc == "click" || sc == "dclick") {
      sscanf(rest.c_str(), "%d %d %199s", &a, &b, arg);
      int btn = !strcmp(arg, "right") ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
      mouseMotion(a, b);
      mouseDown(a, b, btn, 1);
      mouseUp(a, b, btn);
      if (sc == "dclick") { mouseDown(a, b, btn, 2); mouseUp(a, b, btn); }
    } else if (sc == "drag") {
      sscanf(rest.c_str(), "%d %d %d %d", &a, &b, &c, &d);
      mouseMotion(a, b);
      mouseDown(a, b, SDL_BUTTON_LEFT, 1);
      for (int k = 1; k <= 8; ++k) mouseMotion(a + (c - a) * k / 8, b + (d - b) * k / 8);
      frame();
      mouseUp(c, d, SDL_BUTTON_LEFT);
    } else if (sc == "key") {
      char name[64] = {0}, m[32] = {0};
      sscanf(rest.c_str(), "%63s %31s", name, m);
      SDL_Keymod mod = SDL_KMOD_NONE;
      if (!strcmp(m, "ctrl")) mod = SDL_KMOD_LCTRL;
      if (!strcmp(m, "shift")) mod = SDL_KMOD_LSHIFT;
      if (!strcmp(m, "alt")) mod = SDL_KMOD_LALT;
      SDL_Keycode k = SDL_GetKeyFromName(name);
      if (k != SDLK_UNKNOWN) keyDown(k, mod);
    } else if (sc == "seed") { newGame((uint32_t)strtoul(rest.c_str(), nullptr, 10)); }
    else if (sc == "finish") { cancelAnimations(); }
    else if (sc == "set") {   // set PILE KS QS* ...  (* face down): a test position
      int pile = atoi(rest.c_str());
      if (pile >= 0 && pile < (int)piles_.size()) {
        Pile np;
        size_t sp = rest.find(' ');
        while (sp != std::string::npos && sp + 2 < rest.size() + 1) {
          std::string t = rest.substr(sp + 1, rest.find(' ', sp + 1) - sp - 1);
          sp = rest.find(' ', sp + 1);
          if (t.size() < 2) continue;
          const char *R = "A23456789TJQK", *S = "CDHS";
          const char *r = strchr(R, t[0]), *su = strchr(S, t[1]);
          if (r && su) np.push_back(PCard(Card((int)(su - S), (int)(r - R) + 1), t.size() < 3 || t[2] != '*'));
        }
        piles_[pile] = np;
        dirty_ = true;
      }
    }
    else if (sc == "testwin") {   // testwin [1 bouncing | 2 exploding]
      int keep = winSetting_;
      if (!rest.empty()) winSetting_ = atoi(rest.c_str());
      startWin();
      winSetting_ = keep;
    }
    else if (sc == "pclick" || sc == "prclick" || sc == "pdrag") {   // pclick / prclick (right) PILE INDEX, pdrag PILE INDEX TOPILE
      sscanf(rest.c_str(), "%d %d %d", &a, &b, &c);
      if (a >= 0 && a < (int)piles_.size() && (sc != "pdrag" || (c >= 0 && c < (int)piles_.size()))) {
        Rect r = b >= 0 && b < (int)piles_[a].size() ? cardRect(a, b) : Rect(geo_[a].x, geo_[a].y, cw_, ch_);
        int x = r.x + r.w / 2, y = r.y + 8;
        if (sc != "pdrag") {
          int btn = sc == "prclick" ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
          mouseMotion(x, y);
          mouseDown(x, y, btn, 1);
          mouseUp(x, y, btn);
        } else {
          Rect t = piles_[c].empty() ? Rect(geo_[c].x, geo_[c].y, cw_, ch_) : cardRect(c, (int)piles_[c].size() - 1);
          int tx = t.x + t.w / 2, ty = t.y + 8 + (y - r.y);
          mouseMotion(x, y);
          mouseDown(x, y, SDL_BUTTON_LEFT, 1);
          for (int k = 1; k <= 8; ++k) mouseMotion(x + (tx - x) * k / 8, y + (ty - y) * k / 8);
          mouseUp(tx, ty, SDL_BUTTON_LEFT);
        }
      }
    }
    else if (sc == "shot") { frame(); screenshot(rest); }
    else if (sc == "dump") { dumpState(rest); }
    else if (sc == "quit") { running_ = false; return; }
    frame();
  }
}
