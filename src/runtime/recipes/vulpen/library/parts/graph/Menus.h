#pragma once

#include "contracts/Relation.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "Boxes.h"
#include "Hover.h"
#include "Layers.h"
#include "Level.h"
#include "Sight.h"
#include "Stateless.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Graph.h includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: what the graph asks of the menus,
// as a right press opens one and delete presses a word in it.
namespace {

// "If ye shall ask any thing in my name, I will do it." John 14:14

// A thing as a menu is asked for it: its kind, as menu.ini names it, and its name as a
// line takes it; neither for none.
struct Asked {
  std::string kind;
  std::string name;
};

// The level shown: a folder's, by its path, a node's inside, by the node's name, or a
// view's top, by its folder; none for a view with no folder.
Asked ground_asked(VP::Cook &frame, const Level &level) {
  if (level.of_folder())
    return {"level", typed_path(level.source().folder)};
  if (const std::string &inside = level.source().inside; !inside.empty())
    return {"inside", inside};
  const VP::View *const view = frame.view(level.shown());
  if (!view || view->file.empty())
    return {};
  return {"ground", typed_path(view->file.parent_path())};
}

// A file, the manifest of the view shown, a folder, or a folder holding a project, which
// view load hosts.
Asked path_asked(VP::Cook &frame, const Level &level, const std::filesystem::path &path) {
  const VP::View *const view = level.of_folder() ? nullptr : frame.view(level.shown());
  if (view && path.lexically_normal() == view->file.lexically_normal())
    return {"manifest", typed_path(path)};
  if (!folder_named(frame.files(), path))
    return {"file", typed_path(path)};
  const std::vector<std::string> names = frame.files().list(path.string());
  const bool project =
      std::ranges::find(names, std::string(manifest_name)) != names.end();
  return {project ? "project-folder" : "folder", typed_path(path)};
}

// A node, one a person made or one a drop copied, which a sync brings up to its recipe.
Asked node_asked(VP::Cook &frame, const Level &level, std::string_view name) {
  const VP::View *const view = frame.view(level.shown());
  const auto node = view ? std::ranges::find(view->nodes, name, &VP::Node::name)
                         : std::vector<VP::Node>::const_iterator();
  const bool dropped =
      view && node != view->nodes.end() && node->recipe.find('@') != std::string::npos;
  return {dropped ? "dropped" : "node", std::string(name)};
}

// What kind of thing a box is, as menu.ini names it, and its name as a line takes it;
// of the row under a point, given one: one naming a file or a folder, a port of a
// node, by the side the point is on, loose or joined, as node.port, or a node inside,
// by its name. A view's manifest at its top is one, as is a folder that holds a project.
Asked box_asked(VP::Cook &frame,
                const Level &level,
                const Sight &sight,
                std::size_t at,
                std::optional<glm::vec2> point) {
  const Box &box = level.box(at);
  const std::size_t row = point ? sight.row_under(at, *point) : title_row;
  if (row != title_row && row < box.rows) {
    const BoxRow &under = level.rows(at)[row];
    if (!under.opens.empty())
      return path_asked(frame, level, under.opens);
    if (!under.node.empty())
      return node_asked(frame, level, under.node);
    if (row < box.ports && box.role == VP_VIEW::role("node")) {
      const float middle = sight.middle(at);
      const bool right =
          under.text.empty() || (!under.written.empty() && point->x >= middle);
      const bool joined = (right ? under.written_layers : under.read_layers) != 0;
      return {joined ? "joined" : "port",
              std::format("{}.{}", box.name, right ? under.written : under.text)};
    }
  }
  if (box.view)
    return {"view", box.name};
  if (box.stray)
    return {"stray", box.name};
  if (box.role == VP_VIEW::role("node"))
    return node_asked(frame, level, box.name);
  if (!box.opens.empty())
    return path_asked(frame, level, box.opens);
  if (box.folder)
    return path_asked(frame, level, level.folder(at));
  return ground_asked(frame, level);
}

// The line opening the menu of what a point is on: a box, or a row of it naming a file or
// a folder; a curve, a connection's or a relation's, which names the files at its ends;
// or the ground. A box selected among others names every box selected of its kind, whose
// lines run once for each. A name holding a blank goes in quotes (F-374). None for a view
// with no folder.
std::optional<std::string> menu_line(VP::Cook &frame,
                                     const Level &level,
                                     const Sight &sight,
                                     std::span<const Near> near,
                                     glm::vec2 point) {
  std::string kind;
  std::vector<std::string> names;
  if (const std::size_t at = sight.under(point).box; at != no_box) {
    Asked asked = box_asked(frame, level, sight, at, point);
    kind = std::move(asked.kind);
    names.push_back(std::move(asked.name));
    const std::span<const std::string> selection = level.selection();
    if (selection.size() > 1 && level.selected(level.box(at).name))
      for (const std::string &chosen : selection)
        if (const std::size_t box = level.find(chosen); box != no_box)
          if (auto [other, named] = box_asked(frame, level, sight, box, std::nullopt);
              (other == kind || (node_kind(other) && node_kind(kind))) &&
              std::ranges::find(names, named) == names.end())
            names.push_back(std::move(named));
    // In the order they were selected, so a pair's first is the one selected first.
    std::ranges::stable_sort(names, {}, [&](const std::string &each) {
      return std::ranges::find(selection, each) - selection.begin();
    });
    kind = kind_of_several(kind, names.size());
  } else if (!near.empty()) {
    const End &end = level.boxes().ends[near.front().second];
    if (end.layer == VP_VIEW::Layer::flow &&
        end.wire < level.boxes().connections.size()) {
      kind = "connection";
      names.push_back(level.boxes().connections[end.wire].name);
    } else if (end.layer != VP_VIEW::Layer::flow) {
      kind = "relation";
      for (const auto &[box, row] :
           {std::pair(end.from, end.from_row), std::pair(end.to, end.to_row)})
        if (const std::filesystem::path &opens = row < level.box(box).rows
                                                     ? level.rows(box)[row].opens
                                                     : level.box(box).opens;
            !opens.empty())
          names.push_back(typed_path(opens));
    }
  }
  if (names.empty()) {
    Asked asked = ground_asked(frame, level);
    if (asked.name.empty())
      return std::nullopt;
    kind = std::move(asked.kind);
    names.push_back(std::move(asked.name));
  }
  // A background's menu ends with what the terminal does for the whole project, muted.
  std::string line =
      std::format("menu {}{} for", kind, background(kind) ? " project" : "");
  for (const std::string &name : names)
    line.append(" ").append(VP::quoted(name));
  return line;
}

// The views the last delete asked to close, as named then, and what undo held then.
struct Closing {
  std::vector<std::string> names;
  std::size_t done = 0;
};

// Each box selected goes as a right press on it offers: remove, or for a view it hosts
// view close, pressed in the menus for every box of a kind at once, which hand each line
// to the terminal's type, so it shows the line and its answer and undo takes it back, as
// the menu's own press (V06); a node with files in its folder is refused, naming remove
// force. Views the delete before asked to close and that are still there, as view close
// refused them over what no view save kept, go as view close force, so a second press
// closes them anyway, while nothing was saved or changed since, which undo counts; else
// it asks again. A node inside another selected goes with that one, and what no
// menu removes, as what lies outside and the view's own manifest, stays.
void remove_selected(VP::Cook &frame,
                     const Level &level,
                     const Sight &sight,
                     bool force,
                     Closing &closing) {
  std::vector<std::pair<std::string, std::vector<std::string>>> kinds; // names, by kind
  const std::span<const std::string> selection = level.selection();
  for (const std::string &name : selection) {
    const std::size_t box = level.find(name);
    if (box == no_box || std::ranges::any_of(selection, [&](const std::string &other) {
          return name != other && VP::within(name, other);
        }))
      continue;
    const auto [kind, named] = box_asked(frame, level, sight, box, std::nullopt);
    if (kind.empty() || background(kind) || kind == "manifest")
      continue;
    auto found = std::ranges::find(
        kinds, kind, &std::pair<std::string, std::vector<std::string>>::first);
    if (found == kinds.end())
      found = kinds.insert(kinds.end(), {kind, {}});
    found->second.push_back(named);
  }
  std::vector<std::string> asked;
  for (const auto &[kind, names] : kinds) {
    if (kind == "view")
      asked = names;
    const bool again = kind == "view" && names == closing.names &&
                       frame.commands().done() == closing.done;
    std::string line =
        std::format("menu press {} {} for",
                    kind,
                    kind == "view"            ? again ? "view close force" : "view close"
                    : force && kind != "file" ? "remove force"
                                              : "remove");
    for (const std::string &name : names)
      line.append(" ").append(VP::quoted(name));
    frame.commands().send(line);
  }
  closing = {std::move(asked), frame.commands().done()};
}

} // namespace
