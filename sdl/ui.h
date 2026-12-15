/*
 * Menus and dialogs for the SDL front end, drawn in software (no GTK on
 * DOS). Mouse and keyboard: F10 or Alt opens the menu bar, arrows move,
 * Enter picks, Esc closes.
 */
#pragma once

#include <SDL3/SDL.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "gfx.h"

namespace ui {

// colours
extern const uint32_t BAR, BAR_TEXT, HOT, HOT_TEXT, PANEL, PANEL_TEXT, DIM_TEXT, TITLE, EDGE;

struct MenuItem {
  std::string label;
  std::string shortcut;                  // shown on the right ("Ctrl+N")
  std::function<void()> action;
  std::function<bool()> checked;         // check mark (or radio dot) when true
  std::function<bool()> enabled;         // greyed out when false
  bool radio = false;
  bool separator = false;

  static MenuItem sep() { MenuItem m; m.separator = true; return m; }
};

struct Menu {
  std::string title;
  std::vector<MenuItem> items;
  std::function<void(Menu &)> refresh;   // called before it opens (lists that change)
};

class MenuBar {
public:
  std::vector<Menu> menus;
  static int height();
  void draw(Surface &s, int width, const std::string &rightText);
  bool isOpen() const { return open_ >= 0 || barFocus_; }
  void openMenu(int index);              // -1: just highlight the bar (keyboard)
  void close();
  // Event handlers: true when the menu used the event (redraw then)
  bool mouseDown(int x, int y);
  bool mouseUp(int x, int y);
  bool mouseMove(int x, int y);
  bool key(SDL_Keycode key, SDL_Keymod mod);

private:
  int open_ = -1, hot_ = -1;
  bool barFocus_ = false;
  bool pressedOnBar_ = false;
  std::vector<Rect> titleRects_;
  Rect dropRect(int menu) const;
  int itemAt(int x, int y) const;
  void activate(int item);
  void step(int dir);
};

class Dialog {
public:
  virtual ~Dialog() {}
  std::string title;
  bool done = false;
  Rect rect;                             // set by layout
  virtual void layout(int screenW, int screenH) = 0;
  virtual void draw(Surface &s);         // frame and title; subclasses add their parts
  virtual bool mouseDown(int, int) { return true; }
  virtual bool mouseUp(int, int) { return true; }
  virtual bool mouseMove(int, int) { return false; }
  virtual bool wheel(int) { return false; }
  virtual bool key(SDL_Keycode key, SDL_Keymod mod) = 0;

protected:
  Rect body() const;                     // below the title bar
  static void button(Surface &s, Rect r, const std::string &label, bool hot);
};

// A message with buttons; result(index of the button, -1 for Esc)
class MessageDialog : public Dialog {
public:
  MessageDialog(const std::string &title, const std::string &text,
                std::vector<std::string> buttons = {"OK"},
                std::function<void(int)> result = nullptr, int width = 380);
  void layout(int sw, int sh) override;
  void draw(Surface &s) override;
  bool mouseDown(int x, int y) override;
  bool mouseMove(int x, int y) override;
  bool key(SDL_Keycode key, SDL_Keymod mod) override;

private:
  std::string text_;
  std::vector<std::string> buttons_;
  std::function<void(int)> result_;
  std::vector<Rect> buttonRects_;
  int hot_ = 0, width_;
  void finish(int b);
};

// Type a number
class NumberDialog : public Dialog {
public:
  NumberDialog(const std::string &title, const std::string &prompt, const std::string &initial,
               std::function<void(const std::string &)> ok);
  void layout(int sw, int sh) override;
  void draw(Surface &s) override;
  bool mouseDown(int x, int y) override;
  bool key(SDL_Keycode key, SDL_Keymod mod) override;

private:
  std::string prompt_, value_;
  std::function<void(const std::string &)> ok_;
  Rect okRect_, cancelRect_;
  bool fresh_ = true;   // first key replaces the initial value
};

// Pick one from a list
class ListDialog : public Dialog {
public:
  ListDialog(const std::string &title, const std::vector<std::string> &items, int current,
             std::function<void(int)> picked);
  void layout(int sw, int sh) override;
  void draw(Surface &s) override;
  bool mouseDown(int x, int y) override;
  bool mouseUp(int x, int y) override;
  bool mouseMove(int x, int y) override;
  bool wheel(int dy) override;
  bool key(SDL_Keycode key, SDL_Keymod mod) override;

private:
  std::vector<std::string> items_;
  int sel_, top_ = 0, rows_ = 10;
  std::function<void(int)> picked_;
  Rect listRect_, okRect_, cancelRect_;
  int rowH_ = 18;
  void ensureVisible();
};

}  // namespace ui
