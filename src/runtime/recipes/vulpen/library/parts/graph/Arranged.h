#pragma once

#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Ini.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Graph.h includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: what the graph keeps in its
// .ini, and how it reads and writes it.
namespace {

// "Mine hand also hath laid the foundation of the earth, and my right hand hath spanned
// the heavens: when I call unto them, they stand up together." Isaiah 48:13

constexpr std::string_view kept_folder = ".vulpen"; // which no build or scan reads
constexpr std::string_view kept_file = "graph.ini";
constexpr std::string_view place_key = "place ";
constexpr std::string_view size_key = "size ";
constexpr std::string_view preview_key = "preview ";
constexpr std::string_view color_key = "color "; // as an older graph kept a kind's color
constexpr std::string_view kept_header =
    "# The graph editor's look at this view, which a restart keeps: each box placed by\n"
    "# hand, from the graph's top left at zoom 1, or from the top left of the boxes\n"
    "# inside the box holding it, and each box made larger by hand, as wide and as tall\n"
    "# in pixels at zoom 1; and while a box shows a preview under its rows, how tall "
    "its\n"
    "# rows and its preview are, where a person made them taller or shorter. The graph\n"
    "# part writes it as boxes move; delete it to lay the boxes out from the graph "
    "again.\n"
    "# What a box is colors it, as theme.ini says.\n";

// What a person arranged, which the graph's .ini keeps through a restart: each box placed
// by hand, by its name, each box made larger by hand, and the heights of the rows and of
// the preview of each box showing one that a drag made taller or shorter.
struct Arranged {
  std::map<std::string, glm::ivec2, std::less<>> places;
  std::map<std::string, glm::ivec2, std::less<>> sizes;
  std::map<std::string, glm::ivec2, std::less<>> previews;
};

// The changes control with z takes back, a drag, a pull or an arrow's step each, as far
// back as undo_room of them, so memory stays bounded (A03).
constexpr std::size_t undo_room = 100;

// What was arranged before a change, or after one taken back, with how many lines undo
// could take back then (CommandPort::done), so control with z takes back whichever of
// the boxes' change and a line came last.
struct Placing {
  Arranged arranged;
  std::size_t lines = 0;
};

// What was arranged before each change, and after each change taken back, which control
// with shift and z does again, the newest last; one an .ini.
struct History {
  std::vector<Placing> undone;
  std::vector<Placing> redone;
};

// A line place <box> = x y, size <box> = width height or preview <box> = rows height,
// its box's name and its numbers; none for a line that is none of them, or a size or
// heights that are not two numbers above zero.
std::optional<std::pair<std::string, glm::ivec2>> numbered(std::string_view key,
                                                           std::string_view value) {
  const std::vector<float> numbers = numbers_of(value);
  const std::string_view sized_key = key.starts_with(size_key)      ? size_key
                                     : key.starts_with(preview_key) ? preview_key
                                                                    : std::string_view();
  const bool sized = !sized_key.empty();
  if ((!sized && !key.starts_with(place_key)) || numbers.size() != 2 ||
      (sized && (numbers[0] <= 0.0f || numbers[1] <= 0.0f)))
    return std::nullopt;
  const std::string_view name = trim(key.substr((sized ? sized_key : place_key).size()));
  if (name.empty())
    return std::nullopt;
  return std::pair{std::string(name),
                   glm::ivec2(std::lround(numbers[0]), std::lround(numbers[1]))};
}

// The places and sizes kept under a name, and under the names of the boxes inside it and
// of its files, as probe.inner, probe/Probe.cpp and probe outside left, under the new
// name; whether any was.
bool renamed(Arranged &arranged, std::string_view from, std::string_view to) {
  bool any = false;
  for (auto *const kept : {&arranged.places, &arranged.sizes, &arranged.previews}) {
    std::vector<std::pair<std::string, glm::ivec2>> moved;
    for (auto at = kept->begin(); at != kept->end();) {
      const std::string_view key = at->first;
      if (!key.starts_with(from) ||
          (key.size() > from.size() &&
           std::string_view("./ ").find(key[from.size()]) == std::string_view::npos)) {
        ++at;
        continue;
      }
      moved.emplace_back(std::format("{}{}", to, key.substr(from.size())), at->second);
      at = kept->erase(at);
    }
    any = any || !moved.empty();
    for (auto &[key, value] : moved)
      kept->insert_or_assign(std::move(key), value);
  }
  return any;
}

// A row's key and its value, either side of the first = that two numbers follow, up to a
// # or the row's end, since a box's name may hold either sign, as a=b.txt; else of its
// first =, or the row whole without one.
std::pair<std::string_view, std::string_view> parted(std::string_view row) {
  for (std::size_t equals = row.find('='); equals != std::string_view::npos;
       equals = row.find('=', equals + 1)) {
    const std::string_view after = row.substr(equals + 1);
    const std::string_view value = trim(after.substr(0, after.find('#')));
    if (numbers_of(value).size() == 2)
      return {trim(row.substr(0, equals)), value};
  }
  return key_value(row).value_or(std::pair{row, std::string_view{}});
}

// Each line as save writes it, place <box> = x y or size <box> = width height; a line
// that starts with # is a comment, and so is what follows a line's numbers after one.
// Throws naming the first line that is none, a pan or a zoom an older graph kept as no
// longer kept, since the graph starts at home, and a color an older graph kept, as the
// theme now colors every box (A02).
Arranged arranged_of(std::string_view text) {
  Arranged arranged;
  for (std::size_t line = 1; !text.empty(); ++line) {
    const std::size_t end = std::min(text.find('\n'), text.size());
    const std::string_view row = trim(text.substr(0, end));
    text.remove_prefix(std::min(end + 1, text.size()));
    if (row.empty() || row.starts_with('#'))
      continue;
    const auto [key, value] = parted(row);
    if (key == "pan" || key == "zoom")
      throw std::runtime_error(
          std::format("{}:{}: {}: the graph keeps no pan or zoom, as it starts at home; "
                      "delete the line",
                      kept_file,
                      line,
                      row));
    if (key.starts_with(color_key))
      throw std::runtime_error(
          std::format("{}:{}: {}: what a box is colors it, as theme.ini names a role "
                      "for each kind of box; delete the line",
                      kept_file,
                      line,
                      row));
    const auto kept = numbered(key, value);
    if (!kept)
      throw std::runtime_error(
          std::format("{}:{}: {} is no place <box> = x y, size <box> = width height nor "
                      "preview <box> = rows height",
                      kept_file,
                      line,
                      row));
    (key.starts_with(size_key)      ? arranged.sizes
     : key.starts_with(preview_key) ? arranged.previews
                                    : arranged.places)
        .insert_or_assign(kept->first, kept->second);
  }
  return arranged;
}

// As arranged_of reads it: the header, then each box placed, each box made larger, and
// the heights of each box's rows and preview.
std::string text_of(const Arranged &arranged) {
  std::string text(kept_header);
  for (const auto &[box, place] : arranged.places)
    text += std::format("{}{} = {} {}\n", place_key, box, place.x, place.y);
  for (const auto &[box, size] : arranged.sizes)
    text += std::format("{}{} = {} {}\n", size_key, box, size.x, size.y);
  for (const auto &[box, heights] : arranged.previews)
    text += std::format("{}{} = {} {}\n", preview_key, box, heights.x, heights.y);
  return text;
}

} // namespace
