#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace VP_VIEW {

// "And whatsoever ye shall ask in my name, that will I do, that the Father may be
// glorified in the Son." John 14:13

// An entry a list shows, by its label, and the command a press on it sends, as a line
// typed at the command port. Completions, menus and tab strips are lists of Items, so
// none of them places its rows or finds the one pressed itself; the help a tooltip
// shows joins it once a part reads it. In a strip, an Item with no label is a divider,
// a line between the Items beside it, which no press reaches.
struct Item {
  std::string label;
  std::string command;  // empty for none
  bool current = false; // the one chosen, as the tab whose content shows
  // In a column, held by the current one, as a tree's rows under the folder selected:
  // its row lit fainter than the current one's.
  bool within = false;
  // What a press on its close mark sends, as a tab's content closes what the tab shows;
  // empty for no mark.
  std::string close;
  // What a drag of it onto another Item of its list sends, that Item's move's last word
  // after it, as a tab moves to another's place among those of its content: a line whose
  // last word names it, as tab move <file>; empty for none, which no drag moves.
  std::string move;
  // What a drag of it out of its list sends, as a project tab gives its desk to the
  // pointer, which a docking moves where the drag lets go; empty for none.
  std::string grab;
  // What a right press on it sends, as a tab opens a menu of what to do with it; empty
  // for none.
  std::string menu;
  // One of the Items beside it of which one is on, as edit and run: a strip joins them,
  // the one on filled in the accent's color.
  bool toggles = false;
  // The role of the theme it is lit in: one that toggles is filled in it while on, as the
  // gpu button in the build curves' orange; any other shows its label in it while current
  // and muted while not, on the fill any button has, as a layer's button in its curves'
  // color; in a column, its label shows in it, as a menu's lines for anywhere are muted.
  // None for the accent's of one that toggles, the content's of a tab, or a column's
  // text.
  std::optional<std::uint32_t> role;
  // One with nothing to switch to, as gpu on a machine with one kind of GPU, or run with
  // nothing presented: a press still sends its command, which says why it does nothing,
  // and a strip flashes it in the error's color, so it reads as pressed in vain.
  bool stuck = false;
  // What the pointer coming onto it sends while it is not current, as a menu's word opens
  // the words that may follow it beside it, or lit too where its press sends the same,
  // as a menubar button listing several panels of a kind; empty for none.
  std::string hover;
  // In a strip, drawn on from the Item before it as one tab, with no gap or blank
  // between, as the words of where a graph is, each pressed going to its own place.
  bool joined = false;
  // In a strip, laid with the Items after it at the strip's end, its right, outside what
  // scrolls, so they stay in view however many come before, as the project tabs at the
  // menubar's right.
  bool end = false;
  // In a strip, how many bytes at its label's end show in its role while it is not
  // current, the rest muted, as a conversation's * once its turn is done behind another
  // tab, so a tab waiting on the person reads apart; 0 for none.
  std::size_t lit = 0;
  // In a strip, what names it among its tabs whatever its label reads, as a terminal's
  // node or a conversation's number, so the strip keeps the order a person drags its tabs
  // into, and tells one that came from those there; empty for one its content orders.
  std::string key;

  bool operator==(const Item &) const = default;
};

// What a part hands a list, in the order the list shows them.
using Items = std::vector<Item>;

// The Items a list shows at most, the rest cut, so a part that scrolls its rows hands
// the list those in view, as many as fit and no more than this.
inline constexpr std::uint32_t list_rows = 64;

} // namespace VP_VIEW
