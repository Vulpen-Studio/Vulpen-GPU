#pragma once

#include "contracts/Item.h"
#include "contracts/Palette.h"
#include "contracts/Relation.h"
#include "shared/Params.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>

// Only Graph.cpp includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: which layers of curves the graph
// shows, as its relations param names them, how it draws them, as its manhattan param
// says, whether it shows its extras, as its extras param says, and the buttons that turn
// each on and off.
namespace {

// The layers shown, a bit each, by VP_VIEW::Layer.
using Shown = std::uint32_t;

// "Far above all principality, and power, and might, and dominion, and every name that is
// named, not only in this world, but also in that which is to come:" Ephesians 1:21

constexpr Shown every_layer = (Shown{1} << VP_VIEW::layer_names.size()) - 1;
constexpr std::string_view no_layer = "none";

// The role each layer's curves are drawn in, by VP_VIEW::Layer, and its button's label: a
// connection in the accent color, and each kind of relation in a hue the editor shows
// code in, so the theme keeps every color; what the engine carries in the types' teal,
// the shaders'; and how often a shader runs in a yellow of its own.
constexpr std::array<std::uint32_t, VP_VIEW::layer_names.size()> layer_roles{
    VP_VIEW::role("accent"),
    VP_VIEW::role("directive"),
    VP_VIEW::role("keyword"),
    VP_VIEW::role("number"),
    VP_VIEW::role("string"),
    VP_VIEW::role("type"),
    VP_VIEW::role("runs")};

// Whether a layer's curves are drawn broken: those that say how often, as a thing done
// again and again, where every other is whole, as a value or a file that arrives once; so
// a count's line is told from a param's by its form, not by its hue alone.
constexpr bool broken(VP_VIEW::Layer layer) {
  return layer == VP_VIEW::Layer::runs;
}

constexpr Shown bit_of(VP_VIEW::Layer layer) {
  return Shown{1} << static_cast<std::size_t>(layer);
}

// The layers a relations param names, joined by commas, or none at all; a word that is no
// layer is a mistake, named (A02).
Shown layers_of(std::string_view text) {
  if (text == no_layer)
    return 0;
  Shown shown = 0;
  for (std::size_t at = 0; at <= text.size();) {
    const std::size_t end = std::min(text.find(',', at), text.size());
    const std::string_view word = text.substr(at, end - at);
    std::size_t layer = 0;
    while (layer < VP_VIEW::layer_names.size() && VP_VIEW::layer_names[layer] != word)
      ++layer;
    if (layer == VP_VIEW::layer_names.size())
      throw std::runtime_error(
          std::format("param relations = {}: {} is no layer; the layers are flow, "
                      "structure, code, build, docs, engine and runs, joined by commas, "
                      "or none",
                      text,
                      word));
    shown |= Shown{1} << layer;
    at = end + 1;
  }
  return shown;
}

// The layers as the param names them.
std::string text_of(Shown shown) {
  std::string text;
  for (std::size_t layer = 0; layer < VP_VIEW::layer_names.size(); ++layer)
    if (shown & (Shown{1} << layer))
      text.append(text.empty() ? "" : ",").append(VP_VIEW::layer_names[layer]);
  return text.empty() ? std::string(no_layer) : text;
}

// A button a layer, its label in its curves' color while it shows and muted while not,
// whose press sends the line turning it on or off, as the param that a save keeps and a
// replay restores (V08), and with every layer on, unsets it, as it was.
void buttons(VP_VIEW::Items &items,
             Shown shown,
             std::string_view view,
             std::string_view node) {
  items.clear();
  for (std::size_t layer = 0; layer < VP_VIEW::layer_names.size(); ++layer) {
    const Shown turned = shown ^ (Shown{1} << layer);
    items.push_back(
        {.label = std::string(VP_VIEW::layer_names[layer]),
         .command =
             turned == every_layer
                 ? std::format("{}: param unset {} relations", view, node)
                 : std::format(
                       "{}: param set {} relations {}", view, node, text_of(turned)),
         .current = (shown & (Shown{1} << layer)) != 0,
         .role = layer_roles[layer]});
  }
}

// Whether the curves turn in their lanes, as the manhattan param says: yes, as when it is
// unset, or no, each curve straight from end to end (A02).
bool manhattan_of(std::string_view text) {
  check_word("manhattan", text, {"yes", "no"});
  return text == "yes";
}

// Whether the graph shows its extras, as the extras param says: yes, or no, the level's
// own boxes alone (A02).
bool extras_of(std::string_view text) {
  check_word("extras", text, {"yes", "no"});
  return text == "yes";
}

// After a divider, a button lit while its param is yes, whose press sets the other, or
// unsets it where that is what it is unset, as the param a save keeps.
VP_VIEW::Item yes_button(std::string_view param,
                         bool yes,
                         bool unset,
                         std::string_view view,
                         std::string_view node) {
  return {.label = std::string(param),
          .command =
              yes == unset
                  ? std::format(
                        "{}: param set {} {} {}", view, node, param, yes ? "no" : "yes")
                  : std::format("{}: param unset {} {}", view, node, param),
          .current = yes};
}

// isolate's button: lit while the graph shows the boxes its isolate param names alone,
// whose
// press unsets it, so every box shows again; else its press shows the boxes selected
// alone, by the line that names them; with none selected it is stuck, and its press
// asks the view shown what is selected, which says so.
VP_VIEW::Item isolate_button(bool isolated,
                             std::string_view selected,
                             std::string_view shown,
                             std::string_view view,
                             std::string_view node) {
  return {.label = "isolate",
          .command =
              isolated ? std::format("{}: param unset {} isolate", view, node)
              : selected.empty()
                  ? std::format("{}: selected", shown)
                  : std::format("{}: param set {} isolate {}", view, node, selected),
          .current = isolated,
          .stuck = !isolated && selected.empty()};
}

// After a divider, manhattan's button, lit while the curves turn in their lanes, and
// extras', lit while what lies outside the level and the files and folders named from
// a dot show, as unset they do with boxes isolated alone; isolate's; and beside them the
// one whose press lays the boxes shown out anew, as the graph alone would.
void look_buttons(VP_VIEW::Items &items,
                  bool manhattan,
                  bool extras,
                  VP_VIEW::Item isolate,
                  std::string_view view,
                  std::string_view node) {
  items.push_back({});
  items.push_back(yes_button("manhattan", manhattan, true, view, node));
  items.push_back(yes_button("extras", extras, isolate.current, view, node));
  items.push_back(std::move(isolate));
  items.push_back({.label = "arrange", .command = std::format("{}: arrange", view)});
}

} // namespace
