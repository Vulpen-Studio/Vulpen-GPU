#pragma once

#include "Docks.h"
#include "runtime/View.h"
#include "shared/Halves.h"
#include "shared/Presented.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

// Only Docking.cpp includes this header, so what it holds stays in the unnamed namespace
// of the one file that builds the part, as the class does: what a docking's lines leave
// for the lines after them, kept in the docking's own params, which a line sets in the
// step it edits the docks in. So an undo takes it back with them, and a restart, a replay
// and a docking built anew find it (V08), none of it the part's memory (F-398). The size
// a hidden half had needs none, as its dock keeps its ratio (Halves.h).
namespace {

// "Let us hold fast the profession of our faith without wavering; (for he is faithful
// that promised;)" Hebrews 10:23

// The docks a maximize hid a half of, which its end shows again; and those a line seated
// in the room it holds, each a share of that room until it ends.
constexpr std::string_view maximized_param = "maximized";
constexpr std::string_view seated_param = "seated";
// Where each panel hid since lay, the one hid first before the others: its name and four
// ratios of the desk's whole, as tree-panel:0:0.125:0:0.65.
constexpr std::string_view places_param = "places";

// Where a hidden panel lay once every panel showed, along x and y, as ratios of the
// desk's whole, so a show gives it its room back (F-366).
struct OldPlace {
  std::string panel;
  std::array<std::pair<float, float>, 2> spans;
};

// A node as a docking's params name it: one inside the node the docking sits in, as a
// desk, without that node's name, which a desk's file writes no name of.
std::string kept_name(std::string_view docking, std::string_view node) {
  const std::string inside = std::string(parent_of(docking)) + ".";
  return std::string(node.starts_with(inside) ? node.substr(inside.size()) : node);
}

// The node such a name means in a view.
std::string
node_kept(const VP::View &view, std::string_view docking, std::string_view name) {
  std::string inside = std::format("{}.{}", parent_of(docking), name);
  return node_in(view, inside) ? inside : std::string(name);
}

// The splits of the docks a docking's param names, as the lines so far left it.
std::vector<std::string>
docks_kept(const VP::View &view, std::string_view docking, std::string_view param) {
  std::vector<std::string> splits;
  for (const std::string &dock : split_names(held_param(view, docking, param)))
    splits.push_back(node_kept(view, docking, dock) + std::string(split_node));
  return splits;
}

// Those of them a maximize holds still: a dock a show, a drag or a typed line gave both
// halves room, or a move took away, it holds no longer.
std::vector<std::string> maximized_in(const VP::View &view, std::string_view docking) {
  std::vector<std::string> splits = docks_kept(view, docking, maximized_param);
  std::erase_if(splits, [&](const std::string &split) {
    return both_show(cut_written(view, split)->ratio);
  });
  return splits;
}

// The docks seated in the room a maximize holds that the view still seats; none once it
// holds none.
std::vector<std::string> seated_in(const VP::View &view, std::string_view docking) {
  if (maximized_in(view, docking).empty())
    return {};
  std::vector<std::string> splits = docks_kept(view, docking, seated_param);
  std::erase_if(splits,
                [&](const std::string &split) { return !seating_of(view, split); });
  return splits;
}

// The names a param gives those splits' docks, in order.
std::string docks_named(std::string_view docking,
                        const std::vector<std::string> &splits) {
  std::vector<std::string> names;
  for (const std::string &split : splits)
    names.push_back(
        kept_name(docking, split.substr(0, split.size() - split_node.size())));
  return joined_names(names);
}

// The places a docking's param holds, its panels by the names it gives them; refused
// when a word of it is no place, as a person's hand may leave it (A02).
std::vector<OldPlace> places_of(std::string_view text) {
  std::vector<OldPlace> places;
  for (const std::string &each : split_names(text)) {
    std::array<float, 4> ends{};
    std::string_view left = each;
    bool whole = true;
    for (std::size_t at = ends.size(); at-- > 0;) {
      const std::size_t colon = left.rfind(':');
      const std::string_view word =
          colon == left.npos ? std::string_view() : left.substr(colon + 1);
      const auto [end, error] =
          std::from_chars(word.data(), word.data() + word.size(), ends[at]);
      whole = whole && error == std::errc() && end == word.data() + word.size();
      left = left.substr(0, colon == left.npos ? 0 : colon);
    }
    if (!whole || left.empty())
      throw std::runtime_error(
          std::format("param {} = {}: a panel and where it lay, as "
                      "tree-panel:0:0.125:0:0.65, each apart by a comma",
                      places_param,
                      each));
    places.push_back(
        {.panel = std::string(left),
         .spans = {std::pair(ends[0], ends[1]), std::pair(ends[2], ends[3])}});
  }
  return places;
}

// The places it holds as the lines so far left the view, each panel's node.
std::vector<OldPlace> places_in(const VP::View &view, std::string_view docking) {
  std::vector<OldPlace> places = places_of(held_param(view, docking, places_param));
  for (OldPlace &place : places)
    place.panel = node_kept(view, docking, place.panel);
  return places;
}

// The param's words for them, each ratio to the step a ratio keeps.
std::string places_named(std::string_view docking, const std::vector<OldPlace> &places) {
  const auto kept = [](float ratio) {
    return std::round(ratio * ratio_steps) / ratio_steps;
  };
  std::vector<std::string> words;
  for (const OldPlace &place : places)
    words.push_back(std::format("{}:{}:{}:{}:{}",
                                kept_name(docking, place.panel),
                                kept(place.spans[0].first),
                                kept(place.spans[0].second),
                                kept(place.spans[1].first),
                                kept(place.spans[1].second)));
  return joined_names(words);
}

} // namespace
