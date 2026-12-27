#pragma once

#include "Desk.h"
#include "Docks.h"
#include "Edit.h"
#include "Kept.h"
#include "Places.h"
#include "runtime/Operator.h"
#include "runtime/View.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Docking.cpp includes this header, as Desk.h, so what it holds stays in the unnamed
// namespace of the one file that builds the part. The room a line gives a panel and takes
// from the others: a ratio a dock keeps, or what the docking keeps of a maximize, each
// read in the view as the edits before it left it.
namespace {

// "And he removed from thence, and digged another well; and for that they strove not: and
// he called the name of it Rehoboth; and he said, For now the LORD hath made room for us,
// and we shall be fruitful in the land." Genesis 26:22

// The dock seating a panel a move or a split seated, in the room a maximize holds or
// not, a share of that room or of the whole, so that maximize's end moves it or leaves
// it: read once keep_outermost named the docks as they stay, as that may swap the one
// seating the panel with the outermost (F-366).
void hold_seated(Edit &edit, const std::string &panel, bool held) {
  const VP::View &view = edit.view();
  const std::optional<Seating> seating = seating_of(view, panel + std::string(bar_node));
  if (!seating)
    return;
  std::vector<std::string> seated = seated_in(view, edit.desk.docking);
  std::erase(seated, seating->split);
  if (held)
    seated.push_back(seating->split);
  keep(edit, seated_param, docks_named(edit.desk.docking, seated));
}

// After a line gave a maximize's room back, or took it again, by some docks or all,
// each dock seated in the room while it held moves from the place it had to the same
// share of the one it has now: in the room as it is while the maximize holds, else once
// every panel shows; with it the seams, those hidden too, and kept places inside along
// its axis, so a split made there keeps its halves' shares. One inside another that
// moves along that axis moves with it. No other seam moves, as none other is a share of
// the room (F-366). In before, where the line read each seam, a seam moved lay where it
// moves to, so no push takes it for a divider dragged into a panel's room.
void rescale_held(Edit &edit,
                  const std::vector<HeldDock> &docks,
                  bool holds,
                  Spots *before) {
  if (docks.empty())
    return;
  const VP::View &view = edit.view();
  std::vector<std::pair<float, float>> now;
  for (const HeldDock &dock : docks)
    now.push_back(edit.desk.shown_place(view, dock.split, dock.along, holds));
  const auto moves = [&](std::size_t at) {
    return now[at] != docks[at].was && seating_of(view, docks[at].split);
  };
  const auto inside_moving = [&](std::size_t at) {
    for (std::optional<Seating> up = seating_of(view, docks[at].split); up;
         up = seating_of(view, up->split))
      for (std::size_t other = 0; other < docks.size(); ++other)
        if (other != at && docks[other].split == up->split &&
            docks[other].along == docks[at].along && moves(other))
          return true;
    return false;
  };
  std::vector<OldPlace> places = places_in(view, edit.desk.docking);
  std::vector<std::pair<std::string, float>> lines;
  for (std::size_t at = 0; at < docks.size(); ++at) {
    const auto [split, along, was] = docks[at];
    if (!moves(at) || inside_moving(at) || was.second <= was.first)
      continue;
    Rescale rescale{.along = along, .was = was, .now = now[at]};
    rescaled(view, split, rescale);
    if (before)
      for (const auto &[moved, ratio] : rescale.shown)
        if (const auto spot = std::ranges::find(*before, moved, &Spot::split);
            spot != before->end())
          spot->at = ratio;
    std::ranges::move(rescale.shown, std::back_inserter(lines));
    std::ranges::move(rescale.kept, std::back_inserter(lines));
    for (OldPlace &old : places)
      if (std::ranges::find(rescale.panels, old.panel) != rescale.panels.end())
        old.spans[along] = {rescale.moved(old.spans[along].first),
                            rescale.moved(old.spans[along].second)};
  }
  for (const auto &[split, ratio] : lines)
    send(edit, std::format("param set {} ratio {:.3f}", split, ratio));
  keep(edit, places_param, places_named(edit.desk.docking, places));
}

// The panels a line showed or moved, and those it gave room again, which hid before
// it, as hid names them, each show at least a cell of text where the room allows,
// each seam moved no further than that needs, as fit_seams says (F-366): after a show,
// a restore or a move gave a half room again, or a panel beside a target took part of
// its place, seams inside kept their place in the room, past the half's edge maybe.
// In the last room with size this docking seated, so a desk behind another, handed no
// room this frame, fits as it shows again; a docking that never had room, before a
// first frame or a desk added behind another, fits at the first frame it has some, by
// lines answering the last line that asked. A script of panel lines fits by its run's
// room, while log save keeps the lines fit sent, so a replay sets the same ratios
// (V08).
void fit(Edit &edit,
         std::vector<std::string> panels,
         std::span<const std::string> hid,
         Spots before = {}) {
  const VP::View &view = edit.view();
  std::vector<Revealed> revealed;
  for (std::string &panel : revealed_in(view, hid)) {
    panels.push_back(panel);
    revealed.push_back({.panel = std::move(panel), .before = before});
  }
  if (edit.desk.docks_area.extent.x == 0 || edit.desk.docks_area.extent.y == 0) {
    // A line that showed, moved and revealed no panel waits for nothing, so it records
    // nothing: where its seams lay is no later line's before (F-366).
    if (panels.empty())
      return;
    // Each panel given room again gets its place back at once, by the line's own
    // lines, as shares of the room, so a later line reads the seams as typed lines
    // would; the share of the room a seam takes is owed until a room has size, and so
    // is the fit, which reads the seams as they lay before the first line that asked:
    // a panel in the way keeps a cell only once there is a room. At that frame only
    // the panels still seated and shown are fitted, and the fit's lines answer the
    // last line that asked (Call::asked), however many frames and lines came between:
    // its undo step takes them while no step done since changed a view, so an undo of
    // a show takes back its fit; the log keeps them where they run, so a replay sets
    // the same ratios, and none where it kept that line nowhere, as an undo's answer
    // or a replay's (F-366).
    const auto add_once = [](std::vector<std::string> &to,
                             std::span<const std::string> names) {
      for (const std::string &name : names)
        if (std::ranges::find(to, name) == to.end())
          to.push_back(name);
    };
    VP::View pushed = view;
    std::vector<std::pair<std::string, float>> ratios;
    edit.desk.push_places(
        pushed, revealed, shares_room, {0, 0}, ratios, &edit.later.due.owed);
    for (const auto &[split, ratio] : ratios) {
      send(edit, std::format("param set {} ratio {:.3f}", split, ratio));
      add_once(edit.later.due.moved, std::span(&split, 1));
    }
    add_once(edit.later.due.panels, panels);
    for (Spot &spot : before)
      if (!spot_of(edit.later.due.before, spot.split))
        edit.later.due.before.push_back(std::move(spot));
    edit.later.asked = edit.call.asked();
    return;
  }
  for (const auto &[split, ratio] : edit.desk.fitted(view,
                                                     {.panels = std::move(panels),
                                                      .revealed = std::move(revealed),
                                                      .before = std::move(before)}))
    send(edit, std::format("param set {} ratio {:.3f}", split, ratio));
}

// What hides in the half beside a panel a line seated there: the ratio each dock keeps
// and the place each hidden panel had, moved clear of the panel's place, as far as it
// is long where that covers them whole, so a show gives the panel back its size. One
// it covers in part moves as far as it covers, but gives that part while a maximize
// holds, whose end shows them all at once, as if they showed as the line ran (F-366).
void clear_hidden(Edit &edit, const Seating &seated, glm::length_t along) {
  const VP::View &view = edit.view();
  const auto [low, high] = place_now(view, seated.split, along);
  const float edge = seated.ratio;
  const bool first = seated.half == 0;
  const float past = first ? edge - low : edge - high; // the way the panel pushes
  const bool all_at_once = edit.desk.maximize_holds(view);
  // How much of what ends at a point past the panel's place it leaves.
  const auto left = [&](float at) { return first ? at - edge : edge - at; };
  Spots docks;
  std::vector<std::string> panels;
  if (const VP::Connection *const other =
          connection_from(view, seated.split, half_ports[1 - seated.half]))
    for (const VP::Endpoint &to : other->to)
      if (to.port == area_port) {
        spots_in(view, to.node, whole_place, cut_written, docks);
        panels_in(view, to.node, panels);
      }
  std::vector<std::string> lines;
  for (const Spot &dock : docks)
    if (const Cut cut = *cut_written(view, dock.split);
        !dock.cuts && both_show(cut.kept) && left(cut.kept) <= least_left &&
        cut.along == along)
      lines.push_back(std::format("param set {} ratio {:.3f}",
                                  dock.split,
                                  share_in({0.0f, 1.0f}, cut.kept + past)));
  std::vector<OldPlace> places = places_in(view, edit.desk.docking);
  for (OldPlace &old : places) {
    auto &[from, to] = old.spans[along];
    float &near = first ? from : to; // its end at the panel, and the other
    float &far = first ? to : from;
    if (left(near) >= 0.0f || std::ranges::find(panels, old.panel) == panels.end())
      continue;
    const bool whole = left(far) <= least_left;
    const float moves = whole ? past : all_at_once ? 0.0f : edge - near;
    far = std::clamp(far + moves, low, high);
    near = whole ? near + past : edge;
  }
  for (const std::string &line : lines)
    send(edit, line);
  keep(edit, places_param, places_named(edit.desk.docking, places));
}

// After a line seated a panel beside a target, its dock's seam where its place ends,
// the panels under that place alone give it the room, as they give a shown panel its
// own back (push_side): one it covers in part gives that part, one it covers whole, or
// but for least_left, moves past it at its size, to half of the room left there, which
// the next one gives (moved_past), and every other panel keeps its size (F-366). What
// hides beside it gives way too (clear_hidden). The fit then gives each panel it moved
// a cell.
void make_room(Edit &edit, const std::string &panel) {
  const VP::View &view = edit.view();
  const std::string bar = panel + std::string(bar_node);
  const std::optional<Seating> seating = seating_of(view, bar);
  if (!seating || !connected(view, seating->split, whole_port))
    return fit(edit, {panel}, {});
  const std::string &split = seating->split;
  const glm::length_t along = cut_written(view, split)->along;
  // As the desk lay without the panel: the target in all of its dock's place.
  VP::View without = view;
  set_ratio(without, split, seating->half == 0 ? 0.0f : 1.0f);
  Spots before = edit.desk.spots_of(without);
  clear_hidden(edit, *seating, along);
  const std::size_t side = 1 - seating->half; // the panel's end its seam is at
  const bool sized =
      edit.desk.docks_area.extent.x > 0 && edit.desk.docks_area.extent.y > 0;
  VP::View pushed = edit.view();
  std::vector<std::pair<std::string, float>> ratios;
  push_side(pushed,
            bar,
            {along, side},
            seating->ratio,
            before,
            sized ? edit.desk.docks_area : shares_room,
            sized ? edit.desk.font->font.cell : glm::uvec2{0, 0},
            {cut_written, set_ratio},
            ratios,
            sized ? nullptr : &edit.later.due.owed,
            moved_past(edit.view(), bar, {along, side}, seating->ratio, before));
  for (const auto &[moved, ratio] : ratios) {
    send(edit, std::format("param set {} ratio {:.3f}", moved, ratio));
    if (!sized &&
        std::ranges::find(edit.later.due.moved, moved) == edit.later.due.moved.end())
      edit.later.due.moved.push_back(moved);
  }
  fit(edit, {panel}, {}, std::move(before));
}

// A panel given all the room, as a maximize or hiding each other panel gives it, hides
// as the x on its tab asks: the docks above it give the others back the room they had,
// as a second maximize does, and the one seating it hides its half; the docks seated in
// the room a maximize held move as its restore moves them; each panel then keeps a cell
// as a show keeps it.
void give_back_hiding(Edit &edit,
                      std::span<const Seating> way,
                      const std::vector<HeldDock> &docks) {
  const VP::View &view = edit.view();
  const std::vector<std::string> hid =
      hidden_in(view, edit.desk.outermost_of(view).split);
  Spots before = edit.desk.spots_of(view);
  std::vector<std::string> given = maximized_in(view, edit.desk.docking);
  std::ranges::transform(way.subspan(1), std::back_inserter(given), &Seating::split);
  std::erase(given, way.front().split);
  send(edit, edit.desk.hides_line(way.front().split, way.front().half));
  for (const std::string &split : given)
    show_both(edit, split);
  rescale_held(edit, docks, false, &before);
  end_maximize(edit);
  fit(edit, {}, hid, std::move(before));
}

// The share of its room a dock's first half takes as a panel moves beside a target: as
// the line's last word gives the one moved, else as ratio_beside has it.
float ratio_for(const Edit &edit,
                const VP::View &view,
                std::string_view target,
                std::string_view side) {
  if (!edit.share)
    return ratio_beside(view, target, side);
  return side == "left" || side == "top" ? *edit.share : 1.0f - *edit.share;
}

} // namespace
