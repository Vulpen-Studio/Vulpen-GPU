#pragma once

#include "contracts/Label.h"
#include "contracts/Rect.h"
#include "contracts/Terminals.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

// Only CommandLine.cpp includes this header, so what it holds stays in the unnamed
// namespace of the one file that builds the part, as the class does: what a terminal in a
// window draws, kept for a screen part to draw (Terminal::drawn).
namespace {

// "Now go, write it before them in a table, and note it in a book, that it may be for the
// time to come for ever and ever:" Isaiah 30:8

// The Rects, Labels and Characters a terminal in a window draws in a frame, in lists of
// its own, which a screen part copies into the one set of buffers its desk's terminals
// share: so a terminal keeps no GPU buffer, and one that shows nowhere, as a tab behind
// another, holds none (C10). While it shows, the lists only grow, so a frame allocates
// nothing once its area stopped growing (CPP10).
class Canvas {
public:
  // Room from now for so many of each: the terminal's rooms for Rects and Labels, and
  // for Characters what its area's cells hold, as a row's text past the area's edge is
  // cut in the text, or more where a frame before filled them.
  void fit(std::size_t rects, std::size_t labels, std::size_t characters) {
    grow(_rects, rects);
    grow(_labels, labels);
    grow(_characters, std::max(characters, _wanted));
  }

  std::span<VP_VIEW::Rect> rects() {
    return _rects;
  }

  std::span<VP_VIEW::Label> labels() {
    return _labels;
  }

  std::span<VP_VIEW::Character> characters() {
    return _characters;
  }

  // What it drew in the area, so many of each. Characters that filled their room ask for
  // twice the room from the next frame, up to the most given, as a row of this frame may
  // have lost its end.
  void drew(const VP_VIEW::Rect &area,
            std::size_t rects,
            std::size_t labels,
            std::size_t characters,
            std::size_t most) {
    _area = area;
    _rect_count = rects;
    _label_count = labels;
    _character_count = characters;
    if (characters > 0 && characters == _characters.size())
      _wanted = std::min(most, 2 * characters);
  }

  // Nothing drawn from now, and the lists let go, as a terminal that shows nowhere draws
  // nothing.
  void let_go() {
    _area = {};
    _rect_count = _label_count = _character_count = 0;
    _wanted = 0;
    if (_rects.capacity() + _labels.capacity() + _characters.capacity() == 0)
      return;
    std::vector<VP_VIEW::Rect>().swap(_rects);
    std::vector<VP_VIEW::Label>().swap(_labels);
    std::vector<VP_VIEW::Character>().swap(_characters);
  }

  VP_VIEW::Drawn drawn() const {
    return {.area = _area,
            .rects = std::span(_rects).first(_rect_count),
            .labels = std::span(_labels).first(_label_count),
            .characters = std::span(_characters).first(_character_count)};
  }

private:
  template <class T> static void grow(std::vector<T> &list, std::size_t size) {
    if (list.size() < size)
      list.resize(size);
  }

  std::vector<VP_VIEW::Rect> _rects;
  std::vector<VP_VIEW::Label> _labels;
  std::vector<VP_VIEW::Character> _characters;
  VP_VIEW::Rect _area{};
  std::size_t _rect_count = 0;
  std::size_t _label_count = 0;
  std::size_t _character_count = 0;
  std::size_t _wanted = 0; // characters a frame that filled them asked for
};

} // namespace
