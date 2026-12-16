/*
 * Undo for the GTK card games (Ctrl+Z, Game > Undo).
 *
 * A game describes its board in a small State struct (the piles, plus
 * anything else a move changes) with operator==. The board is looked at each
 * time a mouse button or key goes down while no animation runs: if it
 * changed since the last look, the board before the change goes on the
 * stack. So moves made over time (cards flying to a foundation, auto-finish,
 * a deal from the stock) are undone too, each burst of them as one step,
 * without every move in the game having to record itself.
 */
#pragma once

#include <cstddef>
#include <vector>

template <typename State> class UndoHistory {
public:
  explicit UndoHistory(size_t limit = 500) : limit_(limit) {}

  // A new board (deal): nothing to undo
  void reset() {
    stack_.clear();
    have_base_ = false;
  }

  // At the start of a mouse press or key press, with no animation running
  void observe(const State &now) {
    if (have_base_ && !(now == base_)) {
      stack_.push_back(base_);
      if (stack_.size() > limit_) stack_.erase(stack_.begin());
    }
    base_ = now;
    have_base_ = true;
  }

  // The board to go back to; false when there is nothing to undo
  bool undo(const State &now, State &out) {
    observe(now);
    if (stack_.empty()) return false;
    out = stack_.back();
    stack_.pop_back();
    base_ = out;
    return true;
  }

private:
  std::vector<State> stack_;
  State base_;
  bool have_base_ = false;
  size_t limit_;
};

namespace undo_cmp {
template <class C> inline bool card(const C &a, const C &b) {
  return a.suit == b.suit && a.rank == b.rank;
}
template <class T, class Eq>
inline bool all(const std::vector<T> &a, const std::vector<T> &b, Eq eq) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (!eq(a[i], b[i])) return false;
  return true;
}
}  // namespace undo_cmp
