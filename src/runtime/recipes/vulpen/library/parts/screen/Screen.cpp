#include "contracts/Label.h"
#include "contracts/Rect.h"
#include "contracts/Terminals.h"
#include "runtime/Operator.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <utility>

namespace {

// "Neither do men light a candle, and put it under a bushel, but on a candlestick; and it
// giveth light unto all that are in the house." Matthew 5:15

// Room for every terminal its area shows at once. Their text shares the window's cells,
// and a 4K window holds 480 by 120 cells of 8 by 18 pixels, the ide's font at its own
// size, so its characters fit one terminal's room. Their rows add up where they stand
// side by side, so the Rects, under a dozen a row, and the Labels, a run of color each,
// 16 at most, and a mark, get room for two tall windows' rows. A font zoomed out, or a
// larger window, holds more cells than that, and what is past the room is cut (take).
constexpr std::uint32_t rows_most = 2 * 254;
constexpr std::uint32_t rect_room = 16 * rows_most;
constexpr std::uint32_t label_room = 17 * rows_most;
constexpr std::uint32_t character_room = 65536;

// How many of each it took so far in a frame.
struct Taken {
  std::size_t rects = 0;
  std::size_t labels = 0;
  std::size_t characters = 0;
};

// The one set of buffers a desk's terminals draw in, for a rects and a glyphs node to
// draw: each frame it takes what each terminal of the chain drew that is its project's,
// as the terminal's project param names the view its desk is for, and shows, its area
// not empty, so a terminal keeps no GPU buffer and a tab behind another costs none
// (C10). The project, not the place, says whose, as a desk without a terminal panel has
// no room for one. The terminals cook before it, as the chain it reads comes from the
// last of them. What its room cannot take is cut, a terminal's last text first, said
// once (A02).
class Screen final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _project = node.param<std::string>("project");
    _terminals = &node.input<VP_VIEW::Terminals>("terminals");
    _rects = node.upload<VP_VIEW::Rect>("rects", rect_room);
    _labels = node.upload<VP_VIEW::Label>("labels", label_room);
    _characters = node.upload<VP_VIEW::Character>("characters", character_room);
  }

  void cook(VP::Cook &frame) override {
    const std::span<VP_VIEW::Rect> rects = frame.write(_rects);
    const std::span<VP_VIEW::Label> labels = frame.write(_labels);
    const std::span<VP_VIEW::Character> characters = frame.write(_characters);
    Taken taken;
    for (const VP_VIEW::Terminal *const terminal : *_terminals)
      if (const VP_VIEW::Drawn drawn = terminal->drawn();
          shows(drawn.area) && terminal->project() == _project &&
          !take(drawn, rects, labels, characters, taken) && !std::exchange(_warned, true))
        frame.log(VP::Level::warn,
                  std::format("{} draws more than the screen holds, so the last of its "
                              "text is cut",
                              terminal->name()));
    frame.write(_rects, taken.rects);
    frame.write(_labels, taken.labels);
    frame.write(_characters, taken.characters);
  }

  // Whether a terminal shows: a desk not shown gives its terminals no room, and a tab
  // behind another gets none.
  static bool shows(const VP_VIEW::Rect &area) {
    return area.extent.x > 0 && area.extent.y > 0;
  }

  // What a terminal drew, after what it took before, as much of it as the room left
  // holds: its first Rects, its ground the first, and its Labels in turn with their
  // Characters, a Label cut where the room ends, as Labels cuts a part's own text
  // (shared/Labels.h). So a terminal past the room loses its last text, never its ground.
  // Each Label's first and each Character's label counted on from what it took before.
  // Whether all of it fit.
  static bool take(const VP_VIEW::Drawn &drawn,
                   std::span<VP_VIEW::Rect> rects,
                   std::span<VP_VIEW::Label> labels,
                   std::span<VP_VIEW::Character> characters,
                   Taken &taken) {
    const std::size_t rect_count =
        std::min(drawn.rects.size(), rects.size() - taken.rects);
    const std::size_t label_count =
        std::min(drawn.labels.size(), labels.size() - taken.labels);
    // A terminal writes each Label's Characters after the one's before, so the Labels
    // taken own the Characters before the first one left out.
    const std::size_t character_count =
        std::min(label_count < drawn.labels.size() ? drawn.labels[label_count].first
                                                   : drawn.characters.size(),
                 characters.size() - taken.characters);
    std::ranges::copy(drawn.rects.first(rect_count),
                      rects.begin() + static_cast<std::ptrdiff_t>(taken.rects));
    for (std::size_t at = 0; at < label_count; ++at) {
      VP_VIEW::Label label = drawn.labels[at];
      const std::size_t first = std::min<std::size_t>(label.first, character_count);
      label.count = static_cast<std::uint32_t>(
          std::min<std::size_t>(label.count, character_count - first));
      label.first = static_cast<std::uint32_t>(taken.characters + first);
      labels[taken.labels + at] = label;
    }
    for (std::size_t at = 0; at < character_count; ++at) {
      VP_VIEW::Character character = drawn.characters[at];
      character.label += static_cast<std::uint32_t>(taken.labels);
      characters[taken.characters + at] = character;
    }
    taken.rects += rect_count;
    taken.labels += label_count;
    taken.characters += character_count;
    return rect_count == drawn.rects.size() && label_count == drawn.labels.size() &&
           character_count == drawn.characters.size();
  }

  std::string _project; // the view its desk is for, as its terminals' project param
  const VP_VIEW::Terminals *_terminals = nullptr;
  VP::Upload<VP_VIEW::Rect> _rects;
  VP::Upload<VP_VIEW::Label> _labels;
  VP::Upload<VP_VIEW::Character> _characters;
  bool _warned = false; // a terminal past the room, said once
};

} // namespace

VP_OPERATOR(Screen);
