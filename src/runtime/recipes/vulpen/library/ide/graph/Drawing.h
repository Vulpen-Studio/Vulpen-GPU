#pragma once

#include "contracts/Curve.h"
#include "contracts/Label.h"
#include "contracts/Preview.h"
#include "contracts/Rect.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Labels.h"
#include "shared/Presented.h"
#include "Boxes.h"
#include "Code.h"
#include "Covered.h"
#include "Eye.h"
#include "Heat.h"
#include "Hover.h"
#include "Layers.h"
#include "Layout.h"
#include "Level.h"
#include "Panes.h"
#include "Sight.h"
#include "Stateless.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Graph.h includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: what a frame of the graph draws,
// and the buffers it is drawn from.
namespace {

// "This they said, tempting him, that they might have to accuse him. But Jesus stooped
// down, and with his finger wrote on the ground, as though he heard them not." John 8:6

// All a frame draws, borrowed: what the graph shows and where, and what of it the pointer
// is on or a gesture holds, so the drawing reads no gesture and no key itself.
struct Scene {
  const VP_VIEW::Rect &area;
  const Eye &eye;
  const Level &level;
  Panes &panes;
  const Heating &heating;
  Sight sight;
  float glyph_width = 0.0f;  // of the font's cell, as large as its glyphs are
  std::string_view interact; // the node whose image takes the pointer; empty for none
  Shown layers = every_layer;
  bool manhattan = true; // the curves turn in their lanes
  Under hovered;
  bool corners = false;         // whether those of the box hovered show
  std::size_t divided = no_box; // the box whose divider a drag holds
  VP_VIEW::Rect swept;          // the select box; of no extent for none
  std::span<const Near> near;   // the curves under the pointer, the nearest first
};

// Writes Rects, Labels, Curves and Previews for the parts that draw over the graph, cut
// to its area, and the ground, which its own shaders draw.
class Drawing {
public:
  void bind(VP::Bind &node) {
    _rects = node.upload<VP_VIEW::Rect>("rects", rect_room);
    _labels = node.upload<VP_VIEW::Label>("labels", label_room);
    _characters = node.upload<VP_VIEW::Character>("characters", character_room);
    _curves = node.upload<VP_VIEW::Curve>("curves", curve_room);
    _previews = node.upload<VP_VIEW::Preview>("previews", node_room);
    _ground = node.upload<VP_VIEW::Rect>("ground", ground_room);
  }

  // The ground under the whole area, in the role of its lines, which the graph's shaders
  // draw before the parts that draw the rest; then each box in the order drawn, so the
  // box drawn last shows over the others.
  void draw(VP::Cook &frame, const Scene &scene) {
    const std::span<VP_VIEW::Rect> ground = frame.write(_ground);
    ground.front() = {.offset = scene.area.offset,
                      .extent = scene.area.extent,
                      .role = VP_VIEW::role("border")};
    frame.write(_ground, ground_room);
    const std::span<VP_VIEW::Rect> rects = frame.write(_rects);
    std::uint32_t written = 0;
    for (const std::size_t at : scene.level.order())
      write_box(scene, rects, written, at);
    if (scene.corners)
      write_corners(scene, rects, written);
    write_select_box(scene.swept, rects, written);
    frame.write(_rects, written); // the used length, which rects draws
    _covers.clear();
    for (const std::size_t at : scene.level.order())
      _covers.push_back(cut(scene.sight.box(at), scene.area));
    write_previews(frame, scene);
    write_labels(frame, scene);
    write_curves(frame, scene);
  }

  // No room, no work: nothing written draws nothing.
  void clear(VP::Cook &frame) {
    frame.write(_ground, 0);
    frame.write(_rects, 0);
    frame.write(_labels, 0);
    frame.write(_characters, 0);
    frame.write(_curves, 0);
    frame.write(_previews, 0);
  }

private:
  // A border and a fill, the border in the role of what the box is, wider and in the
  // accent color while it is selected, and over the fill the band of its name, in a tone
  // of that role. Each is cut at the area.
  void write_box(const Scene &scene,
                 std::span<VP_VIEW::Rect> rects,
                 std::uint32_t &written,
                 std::size_t at) const {
    const Box &shown = scene.level.box(at);
    const bool chosen = scene.level.selected(shown.name);
    const float width = static_cast<float>(chosen ? selected_width : border_width);
    const std::vector<Weight> &weights = scene.heating.weights;
    const std::optional<std::uint32_t> state =
        at < weights.size() ? state_role(weights[at]) : std::nullopt;
    const std::uint32_t edge =
        chosen ? VP_VIEW::role("accent")
               : state.value_or(shown.role.value_or(VP_VIEW::role("border")));
    const Placed &placed = scene.level.placed(at);
    const glm::vec2 from = scene.sight.on_screen(glm::vec2(placed.at));
    const glm::vec2 to =
        scene.sight.on_screen(glm::vec2(placed.at + glm::ivec2(placed.extent)));
    const auto add = [&](const VP_VIEW::Rect &rect) {
      if (const VP_VIEW::Rect shows = cut(rect, scene.area);
          shows.extent.x != 0 && written < rects.size())
        rects[written++] = shows;
    };
    add(between(from, to, edge));
    const Fill fill = at < weights.size()
                          ? fill_of(weights[at], scene.heating.heat, scene.heating.most)
                          : Fill{};
    VP_VIEW::Rect inside = between(from + width, to - width, fill.role);
    inside.blend_role = fill.blend_role;
    inside.blend = fill.blend;
    add(inside);
    const float band =
        from.y +
        static_cast<float>(pad + static_cast<std::int32_t>(scene.level.cell().y)) *
            scene.eye.zoom();
    VP_VIEW::Rect banner = between(from + width,
                                   {to.x - width, std::min(band, to.y - width)},
                                   VP_VIEW::role("panel"));
    banner.blend_role = shown.role.value_or(VP_VIEW::role("border"));
    banner.blend = title_tone;
    add(banner);
    if (const std::optional<VP_VIEW::Rect> toggle = scene.sight.toggle(at)) {
      // Framed alike on and off, so it reads as a button either way; while on, a smaller
      // square inside is lit in the accent, as the output panel's lit button.
      const bool on = shown.name == scene.interact;
      const glm::vec2 low(toggle->offset);
      const glm::vec2 high = low + glm::vec2(toggle->extent);
      const auto edge_width = static_cast<float>(border_width);
      add(between(low, high, on ? VP_VIEW::role("accent") : VP_VIEW::role("border")));
      add(between(low + edge_width, high - edge_width, VP_VIEW::role("panel")));
      if (on) {
        const float inset = std::round((high.x - low.x) / 2.0f * toggle_lit_inset);
        add(between(low + inset, high - inset, VP_VIEW::role("accent")));
      }
    }
    if (placed.divided) {
      // The divider over its preview, in the accent while the pointer is on it or drags
      // it.
      const float line = scene.sight.divider(at);
      const bool lit =
          (scene.hovered.box == at && scene.hovered.divider) || scene.divided == at;
      add(between({from.x + width, line},
                  {to.x - width, line + static_cast<float>(border_width)},
                  lit ? VP_VIEW::role("accent") : edge));
    }
    const std::span<const BoxRow> rows = scene.level.rows(at);
    const float half = mark_size * scene.eye.zoom() / 2.0f;
    for (std::size_t row = 0; row < shown.ports; ++row)
      for (const bool right : {false, true})
        if (!(right ? rows[row].written : rows[row].text).empty() &&
            ((right ? rows[row].written_layers : rows[row].read_layers) & scene.layers) !=
                0) {
          const glm::vec2 middle = scene.sight.port(at, row, right);
          if (right) {
            add(between(middle - half, middle + half, VP_VIEW::role("accent")));
            continue;
          }
          const float step = 2.0f * half / static_cast<float>(arrow_steps);
          for (std::uint32_t at_step = 0; at_step < arrow_steps; ++at_step) {
            const float x = middle.x - half + step * static_cast<float>(at_step);
            const float y = half * static_cast<float>(arrow_steps - at_step) /
                            static_cast<float>(arrow_steps);
            add(between(
                {x, middle.y - y}, {x + step, middle.y + y}, VP_VIEW::role("accent")));
          }
        }
  }

  // The corners of the box the pointer is over, which a drag pulls: two short arms along
  // its edges from each, muted, and in the accent color the one under the pointer; on a
  // box selected, whose border is the accent's, in a tint of it, and the one under the
  // pointer in the text's color, so they mark its border rather than break it.
  void write_corners(const Scene &scene,
                     std::span<VP_VIEW::Rect> rects,
                     std::uint32_t &written) const {
    const bool chosen = scene.level.selected(scene.level.box(scene.hovered.box).name);
    const std::uint32_t arms =
        chosen ? VP_VIEW::role("highlight") : VP_VIEW::role("muted");
    const std::uint32_t pulled = chosen ? VP_VIEW::role("text") : VP_VIEW::role("accent");
    const VP_VIEW::Rect shown = scene.sight.box(scene.hovered.box);
    const glm::vec2 low(shown.offset);
    const glm::vec2 high = low + glm::vec2(shown.extent);
    const float arm = corner_in(shown, corner_arm);
    for (const bool left : {true, false})
      for (const bool top : {true, false}) {
        const std::uint32_t role =
            scene.hovered.corner == glm::bvec2(left, top) ? pulled : arms;
        const glm::vec2 at{left ? low.x : high.x, top ? low.y : high.y};
        const glm::vec2 inward{left ? 1.0f : -1.0f, top ? 1.0f : -1.0f};
        for (const glm::vec2 along :
             {glm::vec2(arm, corner_width), glm::vec2(corner_width, arm)})
          if (const VP_VIEW::Rect mark = cut(between(glm::min(at, at + inward * along),
                                                     glm::max(at, at + inward * along),
                                                     role),
                                             scene.area);
              mark.extent.x != 0 && written < rects.size())
            rects[written++] = mark;
      }
  }

  // The select box, if it reaches anywhere: its four edges, as wide as a box's border and
  // in the accent color, over the boxes.
  void write_select_box(const VP_VIEW::Rect &swept,
                        std::span<VP_VIEW::Rect> rects,
                        std::uint32_t &written) const {
    if (swept.extent.x == 0 || swept.extent.y == 0 ||
        written + select_rects > rects.size())
      return;
    const glm::ivec2 from = swept.offset;
    const glm::ivec2 last = from + glm::ivec2(swept.extent) - border_width;
    const auto width = static_cast<std::uint32_t>(border_width);
    const glm::uvec2 across{swept.extent.x, width};
    const glm::uvec2 down{width, swept.extent.y};
    constexpr std::uint32_t accent = VP_VIEW::role("accent");
    rects[written++] = {.offset = from, .extent = across, .role = accent};
    rects[written++] = {.offset = {from.x, last.y}, .extent = across, .role = accent};
    rects[written++] = {.offset = from, .extent = down, .role = accent};
    rects[written++] = {.offset = {last.x, from.y}, .extent = down, .role = accent};
  }

  // Under a node's box's rows, past the divider, the image of the node graph preview
  // asked for, as Cook::preview hands it from the frame after the graph first asks,
  // whole: so a box shows what its node makes. It fills the part under the divider, cut
  // at its edges, as near and moved as control with the wheel and a drag left it. None
  // for a box holding boxes, whose inside shows them, and a node of the view the graph
  // runs in, whose images its own connections sample; none until asked, as each costs a
  // pass a frame. A lone .vert or .frag asked for with no range is drawn alone, at the
  // box's size, and asked for only while its box shows, as each draws an image of its
  // own. The previews part draws every image after every box, so each is cut, as its
  // box's text is, under the boxes drawn after its box, in pieces.
  void write_previews(VP::Cook &frame, const Scene &scene) {
    const std::span<VP_VIEW::Preview> previews = frame.write(_previews);
    std::uint32_t written = 0;
    for (std::size_t drawn = 0; drawn < scene.level.order().size(); ++drawn) {
      const std::size_t at = scene.level.order()[drawn];
      const std::string *const asked = scene.panes.image_in(scene.level.box(at));
      const Placed &placed = scene.level.placed(at);
      if (!asked || written == previews.size())
        continue;
      const VP_VIEW::Rect room = scene.sight.pane(at);
      const VP_VIEW::Rect shows = cut(room, scene.area);
      const bool visible = shows.extent.x != 0 && shows.extent.y != 0;
      std::optional<std::uint32_t> image;
      if (!scene.panes.drawn_alone(*asked))
        image = frame.preview(scene.level.shown(), *asked);
      else if (visible && scene.level.cell().x != 0) {
        const auto cells =
            static_cast<std::int32_t>(placed.extent.x / scene.level.cell().x);
        image = scene.panes.alone(
            frame,
            scene.level.shown(),
            *asked,
            room.extent,
            static_cast<std::size_t>(std::max(cells - 2 * name_margin, 1)));
      }
      const Look seen = scene.panes.seen(*asked);
      if (!image || *image == 0 || !visible)
        continue;
      _over.clear();
      for (const VP_VIEW::Rect &cover : std::span(_covers).subspan(drawn + 1))
        if (touches(cover, shows))
          _over.push_back(cover);
      const Pieces pieces = uncovered(shows, _over);
      for (const VP_VIEW::Rect &piece : std::span(pieces.rects).first(pieces.count))
        if (written < previews.size())
          previews[written++] = {.offset = room.offset,
                                 .extent = room.extent,
                                 .image = *image,
                                 .clear = 0.0f,
                                 .from = seen.from,
                                 .to = seen.from + 1.0f / seen.zoom,
                                 .shown = piece.offset,
                                 .shown_extent = piece.extent,
                                 .fills = 1};
    }
    frame.write(_previews, written);
  }

  // A box's name a cell in from its left, between its pads, in plain text on
  // the bar that tells what the box is, and each row a row below it, in its role: a port
  // read a cell in from the left edge, and one written as far in from the right; then the
  // rows of the files they show. Each box in the order drawn, its rows cut at the boxes
  // drawn after it that it lies under, and where the box ends, a cell in from its right,
  // a character at a time, as a person makes it smaller: its name losing what it starts
  // with, at a / or a -, after
  // ..., so a path keeps its last names, and a row what it ends with, and a port written,
  // right of the port read on its row, moving no further left than the rows start.
  void write_labels(VP::Cook &frame, const Scene &scene) {
    const glm::uvec2 cell = scene.level.cell();
    Labels written{frame.write(_labels), frame.write(_characters), scene.glyph_width};
    const auto margin = static_cast<float>(name_margin * cell.x);
    const auto wide = static_cast<float>(cell.x);
    for (std::size_t drawn = 0; drawn < scene.level.order().size(); ++drawn) {
      const std::size_t at = scene.level.order()[drawn];
      const VP_VIEW::Rect shown = cut(scene.sight.box(at), scene.area);
      _over.clear();
      for (const VP_VIEW::Rect &cover : std::span(_covers).subspan(drawn + 1))
        if (touches(cover, shown))
          _over.push_back(cover);
      const Placed &placed = scene.level.placed(at);
      const glm::vec2 text = glm::vec2(placed.at) + glm::vec2(margin, pad);
      const glm::ivec2 extent(placed.extent);
      const glm::vec2 far = glm::vec2(placed.at + glm::ivec2(extent.x, placed.split));
      const float end = far.x - margin;
      const auto room = [&](float right) {
        return cut(
            between(scene.sight.on_screen({text.x, static_cast<float>(placed.at.y)}),
                    scene.sight.on_screen({right, far.y}),
                    0),
            scene.area);
      };
      // The green arrow at the name of what its preview shows, a row's or its own.
      const std::optional<std::pair<std::size_t, bool>> mark = scene.sight.marked(at);
      const auto arrow = [&](glm::vec2 at_cell, std::string_view shape, float right) {
        write_row(scene,
                  scene.sight.on_screen(at_cell),
                  shape,
                  VP_VIEW::role("string"),
                  room(right),
                  _over,
                  written);
      };
      // At the right end of the band of its name, left of the interact toggle there, a
      // cell apart, and the name ends a cell before them: while the boxes show their
      // steps, its own; and while the runs layer shows, how often its shader runs, in
      // that layer's role, or as plain text over the heat's fill.
      const std::vector<Weight> &weights = scene.heating.weights;
      const bool heated =
          at < weights.size() &&
          fill_of(weights[at], scene.heating.heat, scene.heating.most).role !=
              Fill{}.role;
      float title_end = end;
      const auto beside = [&](std::string_view said, std::uint32_t role) {
        const float toggle = scene.sight.toggle(at)
                                 ? static_cast<float>(pad) + static_cast<float>(cell.y)
                                 : 0.0f;
        const float right = title_end == end ? end - toggle : title_end;
        const glm::vec2 from(right - static_cast<float>(said.size()) * wide, text.y);
        title_end = std::max(text.x, from.x - wide);
        write_row(
            scene, scene.sight.on_screen(from), said, role, room(right), _over, written);
      };
      if (scene.heating.heat.on == Heat::On::steps && at < weights.size() &&
          weights[at].step != 0) {
        _step = steps_text(weights[at]);
        beside(_step, VP_VIEW::role("text"));
      }
      constexpr VP_VIEW::Layer runs = VP_VIEW::Layer::runs;
      // Beside a step, for which a box keeps no room, the count gives way to the name.
      const auto crowds = [&](const std::string &count) {
        const std::size_t both = scene.level.box(at).title.size() + 1 + count.size();
        return title_end != end && static_cast<float>(both) * wide > title_end - text.x;
      };
      if (const std::string &count = scene.level.box(at).count;
          !count.empty() && (scene.layers & bit_of(runs)) != 0 && !crowds(count))
        beside(count,
               heated ? VP_VIEW::role("text")
                      : layer_roles[static_cast<std::size_t>(runs)]);
      fit(_title,
          scene.level.box(at).title,
          static_cast<std::size_t>(
              std::max(title_end - text.x -
                           static_cast<float>(
                               mark && mark->first == title_row ? shown_mark : 0) *
                               wide,
                       0.0f) /
              wide));
      write_row(scene,
                scene.sight.on_screen(text),
                _title,
                VP_VIEW::role("text"),
                room(title_end),
                _over,
                written);
      if (mark && mark->first == title_row)
        arrow(text + glm::vec2(static_cast<float>(_title.size()) * wide, 0.0f),
              " <",
              title_end);
      const std::span<const BoxRow> rows = scene.level.rows(at);
      // Over the heat's fill every row is plain text, as its own color would not read.
      const auto word_role = [&](const BoxRow &row) {
        return heated ? VP_VIEW::role("text") : row.role;
      };
      for (std::size_t slot = 0; slot < shown_rows(placed); ++slot) {
        const std::size_t row = row_at(placed, slot);
        const glm::vec2 left =
            text + glm::vec2(0.0f, static_cast<float>((slot + 1) * cell.y));
        if (row == more_row) {
          _more.clear();
          write_more(scene.level.box(at).lines, placed);
          write_row(scene,
                    scene.sight.on_screen(left),
                    _more,
                    heated ? VP_VIEW::role("text") : VP_VIEW::role("muted"),
                    room(end),
                    _over,
                    written);
          continue;
        }
        if (scene.level.box(at).lines) {
          write_line(scene,
                     rows[row].text,
                     rows[row].runs,
                     left - glm::vec2(static_cast<float>(placed.across) * wide, 0.0f),
                     room(end),
                     heated ? std::optional(VP_VIEW::role("text")) : std::nullopt,
                     written);
          continue;
        }
        const std::string &port = rows[row].written;
        const float right =
            std::max(text.x, end - static_cast<float>(port.size()) * wide);
        const bool pointed = mark && mark->first == row;
        if (!rows[row].text.empty())
          write_row(scene,
                    scene.sight.on_screen(left),
                    rows[row].text,
                    word_role(rows[row]),
                    room(port.empty() ? end : right - wide),
                    _over,
                    written);
        if (pointed && !mark->second)
          arrow(left + glm::vec2(static_cast<float>(rows[row].text.size()) * wide, 0.0f),
                " <",
                end);
        if (!port.empty())
          write_row(scene,
                    scene.sight.on_screen({right, left.y}),
                    port,
                    word_role(rows[row]),
                    room(end),
                    _over,
                    written);
        if (pointed && mark->second)
          arrow({right - static_cast<float>(shown_mark) * wide, left.y}, "> ", end);
      }
    }
    // The rows of the files the boxes show, after every box's own text, so rows past the
    // room cut no box's name.
    for (std::size_t drawn = 0; drawn < scene.level.order().size(); ++drawn) {
      const std::size_t at = scene.level.order()[drawn];
      const std::vector<CodeRow> *const code = scene.panes.code_in(scene.level.box(at));
      if (!code)
        continue;
      const VP_VIEW::Rect room = cut(scene.sight.pane(at), scene.area);
      _over.clear();
      for (const VP_VIEW::Rect &cover : std::span(_covers).subspan(drawn + 1))
        if (touches(cover, room))
          _over.push_back(cover);
      const Placed &placed = scene.level.placed(at);
      write_code(scene,
                 *code,
                 glm::vec2(static_cast<float>(placed.at.x) + margin,
                           static_cast<float>(placed.at.y + placed.split + pad)),
                 room,
                 written);
    }
    frame.write(_labels, written.label_count);
    frame.write(_characters, written.character_count);
  }

  // A file's rows in the preview's place under a box's own: from the top of that
  // part down, each run in the editor's role for it, cut at that part and under the boxes
  // drawn over it; the blanks a run starts with take no Label, as they draw nothing.
  void write_code(const Scene &scene,
                  std::span<const CodeRow> code,
                  glm::vec2 text,
                  const VP_VIEW::Rect &room,
                  Labels &written) const {
    const glm::uvec2 cell = scene.level.cell();
    const auto bottom =
        static_cast<float>(room.offset.y) + static_cast<float>(room.extent.y);
    for (std::size_t row = 0; row < code.size(); ++row) {
      const glm::vec2 left = text + glm::vec2(0.0f, static_cast<float>(row * cell.y));
      if (scene.sight.on_screen(left).y >= bottom)
        break;
      write_line(scene, code[row].text, code[row].runs, left, room, {}, written);
    }
  }

  // A line of a file, each run of it in its own role, or all in the one given.
  void write_line(const Scene &scene,
                  std::string_view line,
                  std::span<const std::pair<std::size_t, std::uint32_t>> runs,
                  glm::vec2 left,
                  const VP_VIEW::Rect &room,
                  std::optional<std::uint32_t> all,
                  Labels &written) const {
    const auto wide = static_cast<float>(scene.level.cell().x);
    for (std::size_t run = 0; run < runs.size(); ++run) {
      const auto [from, role] = runs[run];
      const std::size_t to = run + 1 < runs.size() ? runs[run + 1].first : line.size();
      const std::size_t inked = std::min(line.find_first_not_of(' ', from), to);
      if (inked == to)
        continue;
      write_row(
          scene,
          scene.sight.on_screen(left + glm::vec2(static_cast<float>(inked) * wide, 0.0f)),
          line.substr(inked, to - inked),
          all.value_or(role),
          room,
          _over,
          written);
    }
  }

  // What the row standing for those a box lists and does not show reads: how many come
  // after; of a file's lines, which scroll, how many are above those that show too.
  void write_more(bool lines, const Placed &placed) {
    const auto out = std::back_inserter(_more);
    const std::string_view many = (placed.more != 0 ? placed.more : placed.past) == 1
                                      ? std::string_view()
                                      : std::string_view("s");
    if (!lines)
      std::format_to(out, more_text, placed.more);
    else if (placed.past == 0)
      std::format_to(out, more_lines_text, placed.more, many);
    else if (placed.more == 0)
      std::format_to(out, past_lines_text, placed.past, many);
    else
      std::format_to(out, both_lines_text, placed.past, placed.more, many);
  }

  // What of the row shows, a Label a piece: inside the area, and not under a box over it,
  // which glyphs cuts its characters at, so a row half out of view, or half under a box,
  // shows the rest; each piece holds only the characters it shows. Its cells are the
  // font's at zoom 1 at the graph's zoom, which holds the font's, so the glyphs the font
  // drew at its zoom show at their size from home.
  void write_row(const Scene &scene,
                 glm::vec2 at,
                 std::string_view row,
                 std::uint32_t role,
                 const VP_VIEW::Rect &room,
                 std::span<const VP_VIEW::Rect> over,
                 Labels &written) const {
    const glm::vec2 size = glm::vec2(scene.level.cell()) * scene.eye.zoom();
    const VP_VIEW::Rect whole = cut(
        between(
            at, at + glm::vec2(static_cast<float>(row.size()) * size.x, size.y), role),
        room);
    if (whole.extent.x == 0 || whole.extent.y == 0)
      return;
    const Pieces shown = uncovered(whole, over);
    for (const VP_VIEW::Rect &piece : std::span(shown.rects).first(shown.count)) {
      const glm::vec2 low(piece.offset);
      const glm::vec2 high = low + glm::vec2(piece.extent);
      const auto first =
          static_cast<std::size_t>(std::max(std::floor((low.x - at.x) / size.x), 0.0f));
      const std::size_t last = std::min(
          static_cast<std::size_t>(std::max(std::ceil((high.x - at.x) / size.x), 0.0f)),
          row.size());
      if (first >= last)
        continue;
      const glm::ivec2 offset(
          glm::round(at + glm::vec2(static_cast<float>(first) * size.x, 0.0f)));
      written.add(
          {.offset = offset,
           .extent = glm::uvec2(glm::max(glm::ivec2(high) - offset, glm::ivec2(0))),
           .role = role,
           .scale = scene.eye.text_scale(),
           .cut = glm::uvec2(glm::max(glm::ivec2(low) - offset, glm::ivec2(0)))},
          row.substr(first, last - first));
    }
  }

  // Each curve along its waypoints: straight from one to the next, round each corner on a
  // quarter circle as wide as half a lane, so two lanes side by side turn apart, or less
  // where a line is too short for it; or, as the manhattan param asks, straight from its
  // first waypoint to its last. A curve goes whole, even with an end out of view: the
  // curves part cuts it at the area's edge, which the ground hands it, so a curve to a
  // box dragged out runs to the edge. A layer drawn broken hands each piece of a line
  // the pixels of the line before it, as long as the curves' shader counts a piece, so
  // its dashes go on round a corner.
  void write_curves(VP::Cook &frame, const Scene &scene) {
    const std::span<VP_VIEW::Curve> curves = frame.write(_curves);
    std::uint32_t written = 0;
    std::uint32_t role = 0;
    std::optional<float> before; // of a broken line, its pixels so far; none for a whole
    const auto add =
        [&](glm::vec2 from, glm::vec2 to, glm::vec2 leave, glm::vec2 arrive) {
          if (written < curves.size())
            curves[written++] = {
                .from = from,
                .to = to,
                .leave = leave,
                .arrive = arrive,
                .role = role,
                .broken =
                    before ? static_cast<std::uint32_t>(std::lround(*before)) + 1 : 0};
          if (before)
            *before += (glm::distance(from, to) + glm::length(leave) +
                        glm::distance(from + leave, to - arrive) + glm::length(arrive)) *
                       0.5f;
        };
    const std::span<const glm::vec2> waypoints = scene.level.layout().waypoints();
    const std::span<const Route> routes = scene.level.layout().routes();
    // The whole curves first, then the broken ones, whose dashes so show on a stretch
    // they share with a whole one, as where a count and a param reach one box; and the
    // curves under the pointer last, so they show over the others, in the text's color,
    // the nearest last of all.
    const std::size_t count = 2 * routes.size() + scene.near.size();
    for (std::size_t drawn = 0; drawn < count; ++drawn) {
      const bool over = drawn >= 2 * routes.size();
      const std::size_t end =
          over ? scene.near[count - 1 - drawn].second : drawn % routes.size();
      if (end >= routes.size() || !scene.level.shows(end, scene.layers) ||
          (!over &&
           std::ranges::find(scene.near, end, &Near::second) != scene.near.end()))
        continue;
      const Route &route = routes[end];
      const VP_VIEW::Layer layer = scene.level.boxes().ends[end].layer;
      if (!over && broken(layer) != (drawn >= routes.size()))
        continue;
      role = over ? VP_VIEW::role("text") : layer_roles[static_cast<std::size_t>(layer)];
      before = broken(layer) ? std::optional(0.0f) : std::nullopt;
      const std::span<const glm::vec2> way = waypoints.subspan(route.first, route.count);
      if (!scene.manhattan && way.size() > 1) {
        const glm::vec2 from = scene.sight.on_screen(way.front());
        const glm::vec2 to = scene.sight.on_screen(way.back());
        add(from, to, (to - from) / 3.0f, (to - from) / 3.0f);
        continue;
      }
      for (std::size_t at = 0; at + 1 < way.size(); ++at) {
        const glm::vec2 from = scene.sight.on_screen(way[at]);
        const glm::vec2 to = scene.sight.on_screen(way[at + 1]);
        const glm::vec2 along = glm::normalize(to - from);
        const glm::vec2 start = from + along * corner(scene, way, at);
        const float round = corner(scene, way, at + 1);
        const glm::vec2 stop = to - along * round;
        if (stop != start)
          add(start, stop, (stop - start) / 3.0f, (stop - start) / 3.0f);
        if (round > 0.0f) {
          const glm::vec2 next = glm::normalize(scene.sight.on_screen(way[at + 2]) - to);
          add(stop, to + next * round, along * round * quarter, next * round * quarter);
        }
      }
    }
    frame.write(_curves, written);
  }

  // The radius of the corner a curve turns at a waypoint, on screen: none at its ends,
  // or where it goes on straight.
  float corner(const Scene &scene, std::span<const glm::vec2> way, std::size_t at) const {
    if (at == 0 || at + 1 >= way.size())
      return 0.0f;
    const glm::vec2 in = way[at] - way[at - 1];
    const glm::vec2 out = way[at + 1] - way[at];
    if (in.x * out.y - in.y * out.x == 0.0f)
      return 0.0f;
    const float half_lane = static_cast<float>(scene.level.cell().x) / 2.0f;
    return std::min({half_lane, glm::length(in) / 2.0f, glm::length(out) / 2.0f}) *
           scene.eye.zoom();
  }

  VP::Upload<VP_VIEW::Rect> _ground; // its area, which its own shaders draw lines on
  VP::Upload<VP_VIEW::Rect> _rects;
  VP::Upload<VP_VIEW::Label> _labels;
  VP::Upload<VP_VIEW::Character> _characters;
  VP::Upload<VP_VIEW::Curve> _curves;
  VP::Upload<VP_VIEW::Preview> _previews; // what the boxes show behind their rows
  // By place in the order drawn, where each box shows, and of the one being drawn those
  // over it; a box's title as its width shows it, and its row standing for the rest, as
  // it counts them: kept so a frame allocates nothing for them.
  std::vector<VP_VIEW::Rect> _covers;
  std::vector<VP_VIEW::Rect> _over;
  std::string _title;
  std::string _step; // as its name's band shows it
  std::string _more;
};

} // namespace
