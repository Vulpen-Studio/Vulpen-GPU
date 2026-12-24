#pragma once

#include "contracts/Rect.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace VP_VIEW {

// "And hath raised us up together, and made us sit together in heavenly places in Christ
// Jesus:" Ephesians 2:6

// The sides a panel moves to beside another, as panel move's words name them, and into
// it; and the share of the room the one moved takes there: half beside a panel, and
// beside the dock seating them all, so beside every panel at that side, a quarter, as the
// ide's tree panel beside its editor. The docking part moves by them and the node
// following the pointer shows a drop's place by them, alike.
inline constexpr std::array<std::string_view, 4> sides{"left", "right", "top", "bottom"};
inline constexpr std::string_view middle = "middle";
inline constexpr float even = 0.5f;
inline constexpr float edge_share = 0.25f;

// A panel a dock seats, where it shows, and its tab strip, which a drag takes it by, and
// where the view lists its bar, which orders the buttons; what kind it holds, so a drag
// offers a drop into it only to a panel of that kind; its marks, in the cells at the end
// of its strip that its tabs leave free: its close mark, which a press hides it by, and
// before it its plus, which adds a tab of its kind, each with no extent while its strip
// has no room for it, the plus on a panel taking no tab too; and, as the last press on
// its strip found them, what that press gives the keys, the node reading them in what the
// panel shows, none while the panel holds them, and whether a move to its own edge
// splits it.
struct Seated {
  std::string panel;
  Rect area{};
  Rect strip{};
  Rect close{};
  Rect plus{};
  std::size_t listed = 0;
  std::string kind;
  std::string reader;
  bool adds = false;   // whether its plus adds a tab of its kind
  bool bare = false;   // whether its bar leaves it no strip, as the desks' panel's
  bool splits = false; // whether it holds several, or what it holds copies
};

// The seam under the bar a docking part's area is the rest of, as the menubar's, which a
// drag hides the bar by and shows it again: where it is, with no extent for none, how
// long the bar's strip is now and while it shows, in pixels, between which a drag moves
// the seam, and the bar with its size now and while it shows, in rows, as a line sets it.
struct Parting {
  Rect seam{};
  std::int32_t strip = 0;
  std::int32_t shown = 0;
  std::string bar;
  std::uint32_t rows = 0;
  std::uint32_t shown_rows = 0;
};

// A node a line gave the pointer, as panel move grab does: the panel holding it, whether
// that one splits, how many such lines came, so each is taken once, and the cook of the
// docking part it came after, so the node following the pointer takes it between the
// same two frames' input.
struct Grabbed {
  std::string panel;
  std::string node;
  bool splits = false;
  std::uint64_t count = 0;
  std::uint64_t after = 0;
};

// The panels a docking part seats, as it laid them out last, which the node following
// the pointer and the one drawing over them read, and write nothing of (RV11): the area
// its docks share, the cell of the text its strips are rows of, and the dock seating
// them all, which a drop near an edge goes beside; each panel in the order the view
// lists them, and the seams between them; the one holding the node in focus; the seam
// above the area; whether its list shows, when a press only shuts that; the node a line
// gave the pointer; and how often it cooked.
struct Seats {
  Rect area{};
  glm::uvec2 cell{};
  std::string outermost;
  std::vector<Seated> seated;
  std::vector<Rect> seams;
  std::optional<std::size_t> framed;
  Parting parting;
  bool listing = false;
  Grabbed grab;
  std::uint64_t cooks = 0;
};

// What of the seats a press takes: the first of these under it, and which of them, as
// the seats list it.
struct Pressed {
  enum class On { nothing, parting, close, plus, seam, strip };
  On on = On::nothing;
  std::size_t at = 0;
};

// What a press at a place takes: the seam above the area before a panel's close mark,
// that before a plus, a mark before a seam between panels, and a seam before a strip. The
// docking part, which a seam held still moves the panels by, and the node following the
// pointer both ask it, so a press is one thing to both.
inline Pressed pressed(const Seats &seats, glm::vec2 at) {
  using On = Pressed::On;
  if (contains(seats.parting.seam, at))
    return {.on = On::parting};
  for (std::size_t each = 0; each < seats.seated.size(); ++each)
    if (contains(seats.seated[each].close, at))
      return {.on = On::close, .at = each};
  for (std::size_t each = 0; each < seats.seated.size(); ++each)
    if (contains(seats.seated[each].plus, at))
      return {.on = On::plus, .at = each};
  for (std::size_t each = 0; each < seats.seams.size(); ++each)
    if (contains(seats.seams[each], at))
      return {.on = On::seam, .at = each};
  for (std::size_t each = 0; each < seats.seated.size(); ++each)
    if (contains(seats.seated[each].strip, at))
      return {.on = On::strip, .at = each};
  return {};
}

} // namespace VP_VIEW
