#include "ui.h"

#include <algorithm>

#include "font_data.h"

namespace ui {

const uint32_t BAR = rgb(236, 236, 232);
const uint32_t BAR_TEXT = rgb(25, 25, 25);
const uint32_t HOT = rgb(48, 96, 190);
const uint32_t HOT_TEXT = rgb(255, 255, 255);
const uint32_t PANEL = rgb(248, 248, 245);
const uint32_t PANEL_TEXT = rgb(25, 25, 25);
const uint32_t DIM_TEXT = rgb(150, 150, 150);
const uint32_t TITLE = rgb(36, 70, 140);
const uint32_t EDGE = rgb(120, 120, 120);

static const int PAD = 8;

// ---------------------------------------------------------------- menu bar
int MenuBar::height() { return gfx::lineHeight(gfx::fontUI()) + 8; }

Rect MenuBar::dropRect(int m) const {
  if (m < 0 || m >= (int)menus.size() || m >= (int)titleRects_.size()) return Rect();
  const FontData &f = gfx::fontUI();
  int wl = 0, ws = 0, h = 4;
  for (const MenuItem &it : menus[m].items) {
    if (it.separator) { h += 7; continue; }
    wl = std::max(wl, gfx::textWidth(f, it.label));
    ws = std::max(ws, gfx::textWidth(f, it.shortcut));
    h += gfx::lineHeight(f) + 4;
  }
  int w = 24 + wl + (ws ? 28 + ws : 0) + 16;
  return Rect(titleRects_[m].x, height(), std::max(w, 120), h + 4);
}

void MenuBar::draw(Surface &s, int width, const std::string &rightText) {
  const FontData &f = gfx::fontUI();
  int h = height();
  gfx::fill(s, Rect(0, 0, width, h), BAR);
  gfx::fill(s, Rect(0, h - 1, width, 1), rgb(190, 190, 186));
  titleRects_.clear();
  int x = 4;
  for (size_t i = 0; i < menus.size(); ++i) {
    int w = gfx::textWidth(f, menus[i].title) + 16;
    Rect r(x, 2, w, h - 4);
    titleRects_.push_back(r);
    bool hot = (int)i == open_ || (barFocus_ && open_ < 0 && (int)i == hot_);
    if (hot) gfx::fillRound(s, r, 3, HOT);
    gfx::text(s, f, x + 8, (h - f.height) / 2, menus[i].title, hot ? HOT_TEXT : BAR_TEXT);
    x += w;
  }
  if (!rightText.empty()) {
    int w = gfx::textWidth(f, rightText);
    if (width - w - 10 > x + 10) gfx::text(s, f, width - w - 10, (h - f.height) / 2, rightText, rgb(80, 80, 80));
  }
  if (open_ < 0) return;
  // the drop-down
  Rect d = dropRect(open_);
  gfx::fillBlend(s, Rect(d.x + 3, d.y + 3, d.w, d.h), rgba(0, 0, 0, 60));   // shadow
  gfx::fill(s, d, PANEL);
  gfx::frame(s, d, EDGE, 1);
  int y = d.y + 4;
  int lh = gfx::lineHeight(f) + 4;
  const Menu &m = menus[open_];
  for (size_t i = 0; i < m.items.size(); ++i) {
    const MenuItem &it = m.items[i];
    if (it.separator) {
      gfx::fill(s, Rect(d.x + 6, y + 3, d.w - 12, 1), rgb(200, 200, 200));
      y += 7;
      continue;
    }
    bool enabled = !it.enabled || it.enabled();
    bool hot = (int)i == hot_ && enabled;
    Rect r(d.x + 2, y, d.w - 4, lh);
    if (hot) gfx::fill(s, r, HOT);
    uint32_t c = !enabled ? DIM_TEXT : (hot ? HOT_TEXT : PANEL_TEXT);
    int ty = y + (lh - f.height) / 2;
    if (it.checked && it.checked()) {
      if (it.radio) gfx::fillRound(s, Rect(d.x + 9, y + lh / 2 - 3, 7, 7), 3, c);
      else gfx::text(s, gfx::fontBold(), d.x + 7, ty, "x", c);   // check
    }
    gfx::text(s, f, d.x + 24, ty, it.label, c);
    if (!it.shortcut.empty())
      gfx::text(s, f, d.x + d.w - 12 - gfx::textWidth(f, it.shortcut), ty, it.shortcut,
                hot ? HOT_TEXT : rgb(110, 110, 110));
    y += lh;
  }
}

int MenuBar::itemAt(int x, int y) const {
  if (open_ < 0) return -1;
  Rect d = dropRect(open_);
  if (!d.contains(x, y)) return -1;
  const FontData &f = gfx::fontUI();
  int lh = gfx::lineHeight(f) + 4;
  int cy = d.y + 4;
  const Menu &m = menus[open_];
  for (size_t i = 0; i < m.items.size(); ++i) {
    int h = m.items[i].separator ? 7 : lh;
    if (y >= cy && y < cy + h) return m.items[i].separator ? -1 : (int)i;
    cy += h;
  }
  return -1;
}

void MenuBar::openMenu(int index) {
  if (index < 0) {
    barFocus_ = true;
    open_ = -1;
    hot_ = 0;
    return;
  }
  if (index >= (int)menus.size()) return;
  if (menus[index].refresh) menus[index].refresh(menus[index]);
  open_ = index;
  barFocus_ = true;
  hot_ = -1;
}

void MenuBar::close() {
  open_ = -1;
  hot_ = -1;
  barFocus_ = false;
  pressedOnBar_ = false;
}

void MenuBar::activate(int item) {
  if (open_ < 0 || item < 0 || item >= (int)menus[open_].items.size()) return;
  MenuItem it = menus[open_].items[item];   // copy: the action may change menus
  if (it.separator || (it.enabled && !it.enabled())) return;
  close();
  if (it.action) it.action();
}

bool MenuBar::mouseDown(int x, int y) {
  for (size_t i = 0; i < titleRects_.size(); ++i)
    if (titleRects_[i].contains(x, y) || (y < height() && x >= titleRects_[i].x &&
                                          x < titleRects_[i].x + titleRects_[i].w)) {
      if (open_ == (int)i) close();
      else { openMenu((int)i); pressedOnBar_ = true; }
      return true;
    }
  if (open_ >= 0) {
    if (dropRect(open_).contains(x, y)) return true;   // picked on release
    close();
    return true;   // a click outside only closes the menu
  }
  if (barFocus_) { close(); return true; }
  return y < height();
}

bool MenuBar::mouseUp(int x, int y) {
  if (open_ < 0) return false;
  int it = itemAt(x, y);
  if (it >= 0) { activate(it); return true; }
  pressedOnBar_ = false;
  return true;
}

bool MenuBar::mouseMove(int x, int y) {
  if (open_ < 0) return false;
  // slide across the bar to other menus
  for (size_t i = 0; i < titleRects_.size(); ++i)
    if (titleRects_[i].contains(x, y) && (int)i != open_) { openMenu((int)i); return true; }
  int it = itemAt(x, y);
  if (it != hot_) { hot_ = it; return true; }
  return false;
}

void MenuBar::step(int dir) {
  if (open_ < 0) return;
  const auto &items = menus[open_].items;
  int n = (int)items.size();
  if (!n) return;
  int i = hot_;
  for (int k = 0; k < n; ++k) {
    i = (i + dir + n) % n;
    if (i < 0) i = 0;
    if (!items[i].separator && (!items[i].enabled || items[i].enabled())) { hot_ = i; return; }
  }
}

bool MenuBar::key(SDL_Keycode k, SDL_Keymod) {
  if (!isOpen()) return false;
  int n = (int)menus.size();
  switch (k) {
    case SDLK_ESCAPE:
    case SDLK_F10:
      close();
      return true;
    case SDLK_LEFT:
      if (open_ >= 0) openMenu((open_ + n - 1) % n);
      else hot_ = (hot_ + n - 1) % n;
      return true;
    case SDLK_RIGHT:
      if (open_ >= 0) openMenu((open_ + 1) % n);
      else hot_ = (hot_ + 1) % n;
      return true;
    case SDLK_DOWN:
      if (open_ < 0) { openMenu(hot_ < 0 ? 0 : hot_); step(1); }
      else step(1);
      return true;
    case SDLK_UP:
      if (open_ < 0) { openMenu(hot_ < 0 ? 0 : hot_); step(-1); }
      else step(-1);
      return true;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
    case SDLK_SPACE:
      if (open_ < 0) { openMenu(hot_ < 0 ? 0 : hot_); step(1); }
      else activate(hot_);
      return true;
    default:
      break;
  }
  // first letter of an item (or of a menu title on the bar)
  if (k >= SDLK_A && k <= SDLK_Z) {
    char c = (char)('a' + (k - SDLK_A));
    if (open_ < 0) {
      for (int i = 0; i < n; ++i)
        if (!menus[i].title.empty() && tolower(menus[i].title[0]) == c) {
          openMenu(i);
          step(1);
          return true;
        }
    } else {
      const auto &items = menus[open_].items;
      for (size_t i = 0; i < items.size(); ++i)
        if (!items[i].separator && !items[i].label.empty() && tolower(items[i].label[0]) == c &&
            (!items[i].enabled || items[i].enabled())) {
          activate((int)i);
          return true;
        }
    }
  }
  return true;   // the menu has the keyboard while it is open
}

// ---------------------------------------------------------------- dialogs
Rect Dialog::body() const {
  int th = gfx::lineHeight(gfx::fontBold()) + 8;
  return Rect(rect.x + PAD, rect.y + th + PAD, rect.w - 2 * PAD, rect.h - th - 2 * PAD);
}

void Dialog::draw(Surface &s) {
  gfx::fillBlend(s, Rect(rect.x + 5, rect.y + 5, rect.w, rect.h), rgba(0, 0, 0, 70));
  gfx::fill(s, rect, PANEL);
  int th = gfx::lineHeight(gfx::fontBold()) + 8;
  gfx::fill(s, Rect(rect.x, rect.y, rect.w, th), TITLE);
  gfx::text(s, gfx::fontBold(), rect.x + PAD, rect.y + 4, title, rgb(255, 255, 255));
  gfx::frame(s, rect, rgb(40, 40, 60), 1);
}

void Dialog::button(Surface &s, Rect r, const std::string &label, bool hot) {
  gfx::fillRound(s, r, 4, hot ? HOT : rgb(225, 225, 222));
  gfx::frameRound(s, r, 4, hot ? rgb(30, 60, 140) : EDGE, 1);
  gfx::textCentered(s, gfx::fontUI(), r, label, hot ? HOT_TEXT : PANEL_TEXT);
}

static int buttonWidth(const std::string &l) { return std::max(72, gfx::textWidth(gfx::fontUI(), l) + 24); }
static int buttonHeight() { return gfx::lineHeight(gfx::fontUI()) + 10; }

// ---- message
MessageDialog::MessageDialog(const std::string &t, const std::string &text,
                             std::vector<std::string> buttons, std::function<void(int)> result,
                             int width)
    : text_(text), buttons_(std::move(buttons)), result_(std::move(result)), width_(width) {
  title = t;
}

void MessageDialog::layout(int sw, int sh) {
  int w = std::min(width_, sw - 20);
  int th = gfx::lineHeight(gfx::fontBold()) + 8;
  int textH = gfx::textWrapped(nullptr, gfx::fontUI(), 0, 0, w - 2 * PAD, text_, 0);
  int h = th + PAD + textH + PAD + buttonHeight() + PAD;
  if (h > sh - 10) h = sh - 10;
  rect = Rect((sw - w) / 2, (sh - h) / 2, w, h);
  buttonRects_.clear();
  int total = 0;
  for (auto &b : buttons_) total += buttonWidth(b) + 8;
  int x = rect.x + rect.w - PAD - total + 8;
  for (auto &b : buttons_) {
    int bw = buttonWidth(b);
    buttonRects_.push_back(Rect(x, rect.y + rect.h - PAD - buttonHeight(), bw, buttonHeight()));
    x += bw + 8;
  }
}

void MessageDialog::draw(Surface &s) {
  Dialog::draw(s);
  Rect b = body();
  Rect saved = s.clip;
  s.clip = s.clip.intersect(Rect(b.x, b.y, b.w, b.h - buttonHeight() - PAD));
  gfx::textWrapped(&s, gfx::fontUI(), b.x, b.y, b.w, text_, PANEL_TEXT);
  s.clip = saved;
  for (size_t i = 0; i < buttons_.size(); ++i) button(s, buttonRects_[i], buttons_[i], (int)i == hot_);
}

void MessageDialog::finish(int b) {
  done = true;
  if (result_) result_(b);
}

bool MessageDialog::mouseDown(int x, int y) {
  for (size_t i = 0; i < buttonRects_.size(); ++i)
    if (buttonRects_[i].contains(x, y)) { finish((int)i); return true; }
  return true;
}

bool MessageDialog::mouseMove(int x, int y) {
  for (size_t i = 0; i < buttonRects_.size(); ++i)
    if (buttonRects_[i].contains(x, y) && hot_ != (int)i) { hot_ = (int)i; return true; }
  return false;
}

bool MessageDialog::key(SDL_Keycode k, SDL_Keymod) {
  int n = (int)buttons_.size();
  switch (k) {
    case SDLK_ESCAPE: finish(n == 1 ? 0 : -1); break;
    case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: finish(hot_); break;
    case SDLK_LEFT: case SDLK_UP: hot_ = (hot_ + n - 1) % n; break;
    case SDLK_RIGHT: case SDLK_DOWN: case SDLK_TAB: hot_ = (hot_ + 1) % n; break;
    case SDLK_Y: if (n == 2) finish(0); break;
    case SDLK_N: if (n == 2) finish(1); break;
    default: break;
  }
  return true;
}

// ---- number entry
NumberDialog::NumberDialog(const std::string &t, const std::string &prompt, const std::string &initial,
                           std::function<void(const std::string &)> ok)
    : prompt_(prompt), value_(initial), ok_(std::move(ok)) {
  title = t;
}

void NumberDialog::layout(int sw, int sh) {
  int w = std::min(360, sw - 20);
  int lh = gfx::lineHeight(gfx::fontUI());
  int th = gfx::lineHeight(gfx::fontBold()) + 8;
  int h = th + PAD + lh + 6 + lh + 10 + PAD + buttonHeight() + PAD;
  rect = Rect((sw - w) / 2, (sh - h) / 2, w, h);
  int by = rect.y + rect.h - PAD - buttonHeight();
  cancelRect_ = Rect(rect.x + rect.w - PAD - buttonWidth("Cancel"), by, buttonWidth("Cancel"), buttonHeight());
  okRect_ = Rect(cancelRect_.x - 8 - buttonWidth("OK"), by, buttonWidth("OK"), buttonHeight());
}

void NumberDialog::draw(Surface &s) {
  Dialog::draw(s);
  Rect b = body();
  const FontData &f = gfx::fontUI();
  int lh = gfx::lineHeight(f);
  gfx::text(s, f, b.x, b.y, prompt_, PANEL_TEXT);
  Rect box(b.x, b.y + lh + 6, b.w, lh + 10);
  gfx::fill(s, box, rgb(255, 255, 255));
  gfx::frame(s, box, EDGE, 1);
  if (fresh_ && !value_.empty())
    gfx::fill(s, Rect(box.x + 4, box.y + 4, gfx::textWidth(f, value_) + 2, lh + 2), rgb(190, 210, 245));
  int tw = gfx::text(s, f, box.x + 5, box.y + 5, value_, PANEL_TEXT);
  gfx::fill(s, Rect(box.x + 6 + tw, box.y + 4, 1, lh + 2), PANEL_TEXT);   // caret
  button(s, okRect_, "OK", true);
  button(s, cancelRect_, "Cancel", false);
}

bool NumberDialog::mouseDown(int x, int y) {
  if (okRect_.contains(x, y)) { done = true; if (ok_) ok_(value_); }
  else if (cancelRect_.contains(x, y)) done = true;
  return true;
}

bool NumberDialog::key(SDL_Keycode k, SDL_Keymod) {
  int digit = -1;
  if (k >= SDLK_0 && k <= SDLK_9) digit = (int)(k - SDLK_0);
  else if (k >= SDLK_KP_1 && k <= SDLK_KP_9) digit = (int)(k - SDLK_KP_1) + 1;
  else if (k == SDLK_KP_0) digit = 0;
  if (digit >= 0) {
    if (fresh_) value_.clear();
    fresh_ = false;
    if (value_.size() < 10) value_ += (char)('0' + digit);
    return true;
  }
  switch (k) {
    case SDLK_BACKSPACE:
      if (fresh_) value_.clear();
      else if (!value_.empty()) value_.pop_back();
      fresh_ = false;
      break;
    case SDLK_DELETE: value_.clear(); fresh_ = false; break;
    case SDLK_RETURN: case SDLK_KP_ENTER: done = true; if (ok_) ok_(value_); break;
    case SDLK_ESCAPE: done = true; break;
    default: break;
  }
  return true;
}

// ---- list
ListDialog::ListDialog(const std::string &t, const std::vector<std::string> &items, int current,
                       std::function<void(int)> picked)
    : items_(items), sel_(current < 0 ? 0 : current), picked_(std::move(picked)) {
  title = t;
}

void ListDialog::layout(int sw, int sh) {
  const FontData &f = gfx::fontUI();
  rowH_ = gfx::lineHeight(f) + 4;
  int w = 260;
  for (auto &i : items_) w = std::max(w, gfx::textWidth(f, i) + 50);
  w = std::min(w, sw - 20);
  int th = gfx::lineHeight(gfx::fontBold()) + 8;
  rows_ = std::min<int>(std::max<size_t>(items_.size(), 3), 14);
  int maxRows = (sh - 40 - th - 3 * PAD - buttonHeight()) / rowH_;
  if (rows_ > maxRows) rows_ = std::max(3, maxRows);
  int h = th + PAD + rows_ * rowH_ + 4 + PAD + buttonHeight() + PAD;
  rect = Rect((sw - w) / 2, (sh - h) / 2, w, h);
  Rect b = body();
  listRect_ = Rect(b.x, b.y, b.w, rows_ * rowH_ + 4);
  int by = rect.y + rect.h - PAD - buttonHeight();
  cancelRect_ = Rect(rect.x + rect.w - PAD - buttonWidth("Cancel"), by, buttonWidth("Cancel"), buttonHeight());
  okRect_ = Rect(cancelRect_.x - 8 - buttonWidth("OK"), by, buttonWidth("OK"), buttonHeight());
  ensureVisible();
}

void ListDialog::ensureVisible() {
  if (sel_ < top_) top_ = sel_;
  if (sel_ >= top_ + rows_) top_ = sel_ - rows_ + 1;
  int maxTop = std::max(0, (int)items_.size() - rows_);
  top_ = std::max(0, std::min(top_, maxTop));
}

void ListDialog::draw(Surface &s) {
  Dialog::draw(s);
  const FontData &f = gfx::fontUI();
  gfx::fill(s, listRect_, rgb(255, 255, 255));
  gfx::frame(s, listRect_, EDGE, 1);
  for (int r = 0; r < rows_ && top_ + r < (int)items_.size(); ++r) {
    int i = top_ + r;
    Rect row(listRect_.x + 2, listRect_.y + 2 + r * rowH_, listRect_.w - 4, rowH_);
    if (i == sel_) gfx::fill(s, row, HOT);
    gfx::text(s, f, row.x + 6, row.y + 2, items_[i], i == sel_ ? HOT_TEXT : PANEL_TEXT);
  }
  if ((int)items_.size() > rows_) {   // scroll bar
    int th = listRect_.h - 4;
    int bh = std::max(10, th * rows_ / (int)items_.size());
    int by = listRect_.y + 2 + (th - bh) * top_ / std::max(1, (int)items_.size() - rows_);
    gfx::fill(s, Rect(listRect_.x + listRect_.w - 7, by, 5, bh), rgb(160, 160, 160));
  }
  button(s, okRect_, "OK", true);
  button(s, cancelRect_, "Cancel", false);
}

bool ListDialog::mouseDown(int x, int y) {
  if (listRect_.contains(x, y)) {
    int i = top_ + (y - listRect_.y - 2) / rowH_;
    if (i >= 0 && i < (int)items_.size()) sel_ = i;
  } else if (okRect_.contains(x, y)) {
    done = true;
    if (picked_ && !items_.empty()) picked_(sel_);
  } else if (cancelRect_.contains(x, y)) {
    done = true;
  }
  return true;
}

bool ListDialog::mouseUp(int, int) { return true; }
bool ListDialog::mouseMove(int, int) { return false; }

bool ListDialog::wheel(int dy) {
  top_ -= dy * 2;
  int maxTop = std::max(0, (int)items_.size() - rows_);
  top_ = std::max(0, std::min(top_, maxTop));
  return true;
}

bool ListDialog::key(SDL_Keycode k, SDL_Keymod) {
  int n = (int)items_.size();
  switch (k) {
    case SDLK_UP: if (sel_ > 0) --sel_; break;
    case SDLK_DOWN: if (sel_ < n - 1) ++sel_; break;
    case SDLK_PAGEUP: sel_ = std::max(0, sel_ - rows_); break;
    case SDLK_PAGEDOWN: sel_ = std::min(n - 1, sel_ + rows_); break;
    case SDLK_HOME: sel_ = 0; break;
    case SDLK_END: sel_ = n - 1; break;
    case SDLK_RETURN: case SDLK_KP_ENTER:
      done = true;
      if (picked_ && n) picked_(sel_);
      break;
    case SDLK_ESCAPE: done = true; break;
    default: break;
  }
  if (sel_ < 0) sel_ = 0;
  ensureVisible();
  return true;
}

}  // namespace ui
