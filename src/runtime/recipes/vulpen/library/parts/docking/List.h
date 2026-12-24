#pragma once

#include "contracts/Item.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

// Only Docking.cpp includes this header, so what it holds stays in the unnamed namespace
// of the one file that builds the part, as the class does.
namespace {

// "And to the angel of the church in Philadelphia write; These things saith he that is
// holy, he that is true, he that hath the key of David, he that openeth, and no man
// shutteth; and shutteth, and no man openeth;" Revelation 3:7

constexpr std::size_t list_cells = 4; // the list's width past its longest label, in cells
// After a press shut a list, its button's line came this many cooks later at most.
constexpr std::uint64_t shut_cooks = 4;

// The list panel list opened, the buttons of a kind's panels dropping under the
// menubar's button for them: what it shows, where it opened, the pointer along the
// menubar's bottom, and whether a press came since. It reads no view and sends no line,
// so its rule is asked by itself: it shuts the frame after a press, and as the pointer
// goes off it; and the list a press shut stays shut for the line that press's own button
// sends a cook or two later, so a second press on the button shuts what the first opened.
class List {
public:
  // The items it shows, the last docking's output, which the list's nodes draw.
  void bind(VP_VIEW::Items &items) {
    _items = &items;
  }

  bool shows() const {
    return !_items->empty();
  }

  // A press while it shows, which only shuts it, the next frame.
  void pressed() {
    _pressed = true;
  }

  // Shows a kind's panels where its button is, and says so; false, and nothing shown,
  // where the press that sent the line shut this kind's list at most shut_cooks before.
  bool
  open(std::string_view kind, VP_VIEW::Items panels, glm::ivec2 at, std::uint64_t cook) {
    if (kind == _shut_kind && cook <= _shut_at + shut_cooks) {
      _shut_kind.clear();
      return false;
    }
    _kind = kind;
    *_items = std::move(panels);
    _at = at;
    _pressed = false;
    return true;
  }

  // The list shuts the frame after a press, which ran the line of one of it if on it, and
  // as the pointer goes off it below the menubar, or along the menubar further from where
  // it opened than the list is wide, either side, as the list drops from its button's
  // left, which may lie left of the pointer by as much as the button is wide: as wide as
  // its longest label and a few cells, as tall as its rows and one.
  void follow(glm::uvec2 cell, glm::vec2 pointer, std::uint64_t cook) {
    if (_items->empty())
      return;
    std::size_t longest = 0;
    for (const VP_VIEW::Item &item : *_items)
      longest = std::max(longest, item.label.size());
    const glm::vec2 from(_at);
    const glm::vec2 room =
        glm::vec2(cell) * glm::vec2(longest + list_cells, _items->size() + 1);
    const bool along = pointer.x >= from.x - room.x && pointer.x <= from.x + room.x;
    const bool pressed = std::exchange(_pressed, false);
    if (pressed || !along || (pointer.y >= from.y && pointer.y > from.y + room.y)) {
      _shut_kind = pressed ? _kind : std::string();
      _shut_at = cook;
      _items->clear();
      _at = {};
    }
  }

private:
  VP_VIEW::Items *_items = nullptr;
  glm::ivec2 _at{};
  std::string _kind; // the kind it lists
  // The kind whose list a press shut, and the cook it did, which its button's line, from
  // the same press, comes soon after.
  std::string _shut_kind;
  std::uint64_t _shut_at = 0;
  bool _pressed = false;
};

} // namespace
