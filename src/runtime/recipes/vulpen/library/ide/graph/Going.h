#pragma once

#include "contracts/Place.h"
#include "contracts/Relation.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Connections.h"
#include "shared/Paths.h"
#include "shared/Presented.h"
#include "Boxes.h"
#include "Eye.h"
#include "Level.h"
#include "Stateless.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// Only Graph.h includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: how the graph goes from one level
// to another, by a press, a key, the wheel or a line.
namespace {

// "And no man hath ascended up to heaven, but he that came down from heaven, even the Son
// of man which is in heaven." John 3:13

// The ways to go, each by the lines it sends, so a press goes as a line does (V06): what
// they read of the graph, borrowed, and what they change of it, the node whose inside
// shows, which its inside param follows, and what the eye aims at. A port is a frame or a
// command, which both hand views and take lines.
struct Going {
  const std::string &own_view; // the graph runs in, where its params are set
  const std::string &own_name;
  const std::string &kind; // of the panel its app shows it in
  const VP_VIEW::Relations &relations;
  const Level &level;
  std::string &inside;
  Eye &eye;
  std::string asked = relations.asked; // the folder to show; empty for the view
  std::string top = relations.top;     // the folder going up from it stops at

  // The view again, in place of the folder the relations part reads.
  void show_view(VP::CommandPort &commands) const {
    commands.send(
        std::format("{}: param unset {} folder", relations.view, relations.node));
  }

  // A folder's inside, which the relations part reads, in place of what shows.
  void show_folder(VP::CommandPort &commands, const std::filesystem::path &folder) const {
    commands.send(std::format("{}: param set {} folder {}",
                              relations.view,
                              relations.node,
                              VP::quoted(folder.generic_string())));
  }

  // A folder shown, or, for the folder of the view shown, that view, which is there
  // already unless a folder shows in its place, or a node's inside, whose params are
  // unset only while set, as the engine refuses to unset one that is not; the frame and a
  // command both get here, as a press and cd do. Another view's folder shows as a folder.
  template <class Port>
  void into_folder(Port &port, const std::filesystem::path &folder) {
    if (const std::optional<std::string> view = view_in(port, folder);
        !view || *view != level.shown())
      show_folder(port.commands(), folder);
    else if (!asked.empty())
      show_view(port.commands());
    else if (!inside.empty())
      port.commands().send(std::format("{}: param unset {} inside", own_view, own_name));
  }

  // A box's inside, as a second press, . or the wheel goes into it: a node's, empty or
  // not, as the inside param, which a line sets as a press does (V06), and a folder's, as
  // the relations part's folder param. A view's shows as its folder, and so does a folder
  // another view is, switching to no view: a person looks into a project from where they
  // are, and switches to it, or loads it, only by the menu or a line. False for a box
  // with no inside.
  template <class Port> bool enter(Port &port, std::size_t at) {
    const Box &entered = level.box(at);
    eye.forget(); // a level gone into starts at home
    if (entered.view) {
      const VP::View *const view = port.view(entered.name);
      if (!view || view->file.empty())
        return false;
      show_folder(port.commands(), view->file.parent_path());
    } else if (entered.has_inside && !relations.folder.empty())
      into_folder(port, level.folder(at));
    else if (entered.has_inside)
      port.commands().send(
          std::format("{}: param set {} inside {}", own_view, own_name, entered.name));
    return entered.view || entered.has_inside;
  }

  // Out of the node whose inside shows, to the inside of the node holding it, or the top;
  // out of a view's top to the view hosting it, as view switch shows it, and out of the
  // top of the start view to the folder holding its folder, where its folder is a box;
  // out of a folder to the one holding it, up to the top of its repository. The level
  // shown next shows the box left in focus, unless the caller lets go of it. Once a line
  // left a node's inside, the boxes show it still until the next frame builds them, so a
  // wheel turning on leaves it once, as its inside param, which it keeps as the line set
  // it, differs from the inside they show.
  template <class Port> void leave(Port &port) {
    if (!level.source().flat)
      return;
    if (const std::filesystem::path folder(asked); !folder.empty()) {
      const std::optional<std::filesystem::path> below = VP::below(folder, top);
      if (!top.empty() && below && *below != ".") {
        eye.leave(folder.lexically_normal().generic_string());
        show_folder(port.commands(), folder.parent_path());
      }
      return;
    }
    if (level.boxes().scope.empty()) {
      const VP::View *const view = port.view(level.shown());
      if (const std::optional<std::string> host = host_of(port, level.shown())) {
        eye.leave(level.shown());
        port.commands().send(host->empty() ? std::string("view switch")
                                           : std::format("view switch {}", *host));
      } else if (view && !view->file.empty()) {
        eye.leave(view->file.parent_path().lexically_normal().generic_string());
        show_folder(port.commands(), view->file.parent_path().parent_path());
      }
      return;
    }
    if (inside != level.boxes().scope)
      return;
    eye.leave(level.boxes().scope);
    inside = level.boxes().above;
    port.commands().send(
        inside.empty()
            ? std::format("{}: param unset {} inside", own_view, own_name)
            : std::format("{}: param set {} inside {}", own_view, own_name, inside));
  }

  // A level up, shown from home, where the wheel's shows the box left in focus.
  template <class Port> void out(Port &port) {
    leave(port);
    eye.forget();
  }

  // Whether the boxes shown are a folder's level, as into_folder goes to it: the folder's
  // own, once read, or the top of the view whose folder it is.
  bool at_level(VP::Call &call, const std::filesystem::path &folder) const {
    if (const std::optional<std::string> view = view_in(call, folder))
      return *view == level.shown() && asked.empty() && inside.empty();
    return level.of_folder() && level.source().folder == asked &&
           same_place(asked, folder);
  }

  // The folder holding a file or a folder, by its path, as cd goes to a folder, and there
  // the box showing it, selected and in focus once the level is laid out, as a press on a
  // box selects it; and the graph's panel, as a person asking for a box looks at it. The
  // level the graph shows already is homed again, so the box shows there too. A path that
  // names nothing is refused (A02).
  void show_path(VP::Call &call) {
    std::filesystem::path path(call.resolved(call.arguments().front()));
    if (path.filename().empty())
      path = path.parent_path();
    const std::filesystem::path holding = path.parent_path();
    if (!listed_path(call.files(), path))
      throw std::runtime_error(std::format("{} is no file or folder", typed_path(path)));
    show_panel(call.commands(), own_view, own_name);
    const bool there = at_level(call, holding);
    if (!there)
      into_folder(call, holding);
    eye.ask(path.generic_string(), there);
    call.reply(std::format("showed {} in the {}", typed_path(path), kind));
  }

  // Where a line takes the graph. With none, where it is, from where vulpen started, as a
  // prompt shows a folder, or / at the top of the view vulpen started with, which shows
  // no folder, as cd / goes there, so ls tells that top from the folder vulpen started
  // in. Else the graph's panel shows, as for graph show, as open hands a folder here,
  // once the place is known, so a line refused moves nothing: .. up a level, as , goes,
  // from home; / the top of the view shown, or of the repository a folder shown is in; a
  // word, a box of the level shown by its name, or in a folder shown a folder in it; a
  // path, by either separator the system knows, from where it was typed, a folder, or the
  // view whose folder it is, as a second press on its box goes there. Any other place is
  // refused, naming why.
  void cd(VP::Call &call, const VP_VIEW::Place &place) {
    if (call.arguments().empty()) {
      call.reply(place.folder.empty()
                     ? std::string("/")
                     : std::filesystem::path(place.folder)
                           .lexically_proximate(std::filesystem::current_path())
                           .generic_string());
      return;
    }
    // Another level, where the box graph show asked for stays out of focus.
    const auto go = [&] {
      show_panel(call.commands(), own_view, own_name);
      eye.forget();
    };
    const auto goes_in = [](const Box &box) { return box.view || box.has_inside; };
    const std::string_view to = call.arguments().front();
    const std::string &folder = asked;
    // A folder shown at the top goes no further up, so the line says why, and where else.
    if (to == ".." && !folder.empty() && !top.empty() &&
        std::filesystem::path(folder).lexically_relative(top).lexically_normal() == ".") {
      show_panel(call.commands(), own_view, own_name);
      call.reply(std::format("{} is as far up as cd .. goes: its repository's top, or "
                             "outside one the first folder gone into; cd <path> goes "
                             "anywhere",
                             std::filesystem::path(top)
                                 .lexically_proximate(std::filesystem::current_path())
                                 .generic_string()));
    } else if (to == "..") {
      go();
      out(call);
      call.reply("went up a level");
    } else if (to == "/" && !folder.empty()) {
      go();
      into_folder(call, top);
      call.reply(std::format("went to {}, its repository's top",
                             std::filesystem::path(top)
                                 .lexically_proximate(std::filesystem::current_path())
                                 .generic_string()));
    } else if (to == "/") {
      go();
      if (!inside.empty())
        call.commands().send(
            std::format("{}: param unset {} inside", own_view, own_name));
      call.reply("went to the view's top");
    } else if (const bool typed = std::filesystem::path(to).has_parent_path();
               typed || !folder.empty()) {
      std::filesystem::path path =
          (typed ? std::filesystem::path(to) : std::filesystem::path(folder) / to)
              .lexically_normal();
      if (path.filename().empty())
        path = path.parent_path();
      // A node's folder is the node (RV08): into it, its ports and wires shown, as cd
      // <name> goes, while the view shows.
      if (folder.empty() && call.view(level.shown()) == &call.view())
        for (const VP::Node &node : call.unfolded().nodes)
          if (!node.folder.empty() && node.folder.lexically_normal() == path) {
            const std::size_t box = level.find(node.name);
            if (box != no_box && !goes_in(level.box(box)))
              throw std::runtime_error(std::format("{} holds nothing to go into", to));
            go();
            if (box == no_box)
              call.commands().send(std::format(
                  "{}: param set {} inside {}", own_view, own_name, node.name));
            else
              enter(call, box);
            call.reply(std::format("went into {}", node.name));
            return;
          }
      must_be_folder(call.files(), path);
      go();
      into_folder(call, path);
      call.reply(std::format("went to {}", said_path(path)));
    } else {
      const auto named = std::ranges::find_if(level.boxes().boxes, [&](const Box &box) {
        return box.role && (box.name == to || box.title == to);
      });
      if (named == level.boxes().boxes.end())
        throw std::runtime_error(
            std::format("no box the graph shows is named {}; ls lists what is here", to));
      if (!goes_in(*named))
        throw std::runtime_error(std::format("{} holds nothing to go into", to));
      go();
      enter(call, static_cast<std::size_t>(named - level.boxes().boxes.begin()));
      call.reply(std::format("went into {}", to));
    }
  }
};

// The ways for a line, which comes before the frame's cooks: from the folder the lines
// before it left in the param, though the relations part, bound a frame after a line, may
// not have it yet, up to where its reading will find that going up stops (F-446).
Going for_line(Going ways, VP::Call &call) {
  if (const VP::View *const own = call.view(ways.relations.view)) {
    ways.asked =
        as_listed(VP::unquoted(held_param(*own, ways.relations.node, "folder"))).string();
    ways.top = ways.asked.empty()
                   ? std::string()
                   : VP_VIEW::top_from(repository_top(call.files(), ways.asked),
                                       ways.asked,
                                       ways.relations.top);
  }
  return ways;
}

// A terminal's own folder, as a shell's cd moves one: its folder param, which its prompt
// shows and the lines typed in it count from, the graph and its panel staying where they
// are. With none, where it is, from where vulpen started, / at the top of the view vulpen
// started with, as the graph's cd answers, so ls lists it; / lets go of the param, the
// prompt showing the folder of the view lines go to again, as it does from the start;
// .., a name or a path, from its folder, by either separator the system knows, a folder
// or refused, naming why.
void cd_terminal(VP::Call &call, const std::string &view, std::string_view terminal) {
  const VP::View *const own = call.view(view);
  const std::string_view kept = own ? held_param(*own, terminal, prompt_param) : "";
  const std::string_view current = call.commands().current();
  const auto view_of = [&](std::string_view name) { return call.view(name); };
  const std::filesystem::path here = prompt_folder(kept, current, view_of);
  if (call.arguments().empty())
    return call.reply(here.empty() ? std::string("/") : said_path(here));
  const std::string_view to = call.arguments().front();
  if (to == "/") {
    if (!kept.empty())
      call.commands().send(
          std::format("{}: param unset {} {}", view, terminal, prompt_param));
    const std::filesystem::path top = prompt_folder({}, current, view_of);
    return call.reply(top.empty()
                          ? std::string("went to the view's top")
                          : std::format("went to {}, the view's", said_path(top)));
  }
  const std::filesystem::path from =
      here.empty() ? std::filesystem::current_path() : here;
  std::filesystem::path path = (from / to).lexically_normal();
  if (path.filename().empty())
    path = path.parent_path();
  must_be_folder(call.files(), path);
  call.commands().send(std::format("{}: param set {} {} {}",
                                   view,
                                   terminal,
                                   prompt_param,
                                   VP::quoted(path.generic_string())));
  call.reply(std::format("went to {}", said_path(path)));
}

} // namespace
