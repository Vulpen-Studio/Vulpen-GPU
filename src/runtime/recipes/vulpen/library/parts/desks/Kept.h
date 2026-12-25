#pragma once

#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Panels.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Desks.cpp includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: how the lines of a desk's files
// mark its names, and which kinds of panel each needs, and what the desks part keeps as a
// person left it, between runs: of a desk, in a file in its view's folder, the lines that
// add it as it is; of the projects, in a file in the start view's, the lines that host
// them again and show the one shown; and how it reads them back.
namespace {

// "But Mary kept all these things, and pondered them in her heart." Luke 2:19

// What each file's lines name a desk by, and the view it is for, which the desk's own
// name and its view's take the place of: the view's name, : for the start view, as view
// list names it and a desk's project param takes it.
constexpr std::string_view desk_mark = "{desk}";
constexpr std::string_view view_mark = "{view}";
// Where a desk keeps itself between runs: a file in its view's folder, in the folder the
// parts keep what a run rewrites as it goes, which no build or scan reads; its head, and
// the line naming the files of lines it was kept against.
constexpr std::string_view kept_folder = ".vulpen";
constexpr std::string_view desk_file = "desk.log";
constexpr std::string_view written_line = "# written ";
constexpr std::string_view desk_head =
    "# The desk as a person left it, which the desks part adds it by at the next\n"
    "# start in place of the lines of its files, while those read as they did when\n"
    "# it was kept: its panels, the files its editors hold and the nodes its graphs\n"
    "# show the inside of.\n"
    "# Deleting this file brings the desk as its files have it.\n";
// The note before the lines of the panels a desk left out, which come back with them.
constexpr std::string_view waiting_head =
    "# The lines of the panels left out, which come back as a param set of panels\n"
    "# names them again.\n";
constexpr std::string_view hosted_file = "hosted.log";
constexpr std::string_view hosted_head =
    "# The projects a person left hosted, the one shown, and the desks beside each\n"
    "# other, which the desks part hosts, shows and lays out again at the next start\n"
    "# that hosts none and brings back no desk, as a replay of the log does. Deleting\n"
    "# this file starts with none.\n";

// Each line of a file's text, but its notes and its empty lines, with its number, handed
// on until one is refused: the number of that one; none for none.
template <class Take> std::size_t refused_at(std::string_view text, const Take &take) {
  for (std::size_t number = 1; !text.empty(); ++number) {
    const std::size_t end = std::min(text.find('\n'), text.size());
    std::string_view line = text.substr(0, end);
    text.remove_prefix(std::min(end + 1, text.size()));
    if (line.ends_with('\r')) // as a checkout on Windows may write it
      line.remove_suffix(1);
    if (!line.empty() && !line.starts_with('#') && !take(line))
      return number;
  }
  return 0;
}

// Whether a file's text holds a line, but its notes and its empty lines.
bool holds_line(std::string_view text) {
  return refused_at(text, [](std::string_view) { return false; }) != 0;
}

// The fingerprint a desk's file names; empty for none.
std::string_view kept_for(std::string_view text) {
  const std::size_t at = text.find(written_line);
  if (at == std::string_view::npos)
    return {};
  const std::string_view rest = text.substr(at + written_line.size());
  return rest.substr(0, rest.find('\n'));
}

// What a desk's file holds of the desk as it stands: all before the lines of the panels
// left out, which another run takes from this file, or from the desk's files of lines
// once those changed, whose order is another.
std::string_view standing(std::string_view text) {
  return text.substr(0, text.find(waiting_head));
}

// A line of a file with the desk's name and its view's for each mark in it.
std::string marked(std::string_view line, std::string_view desk, std::string_view view) {
  std::string text;
  for (;;) {
    const std::size_t at = std::min(line.find(desk_mark), line.find(view_mark));
    if (at == std::string_view::npos)
      return text.append(line);
    const bool names_desk = line.substr(at).starts_with(desk_mark);
    text.append(line.substr(0, at)).append(names_desk ? desk : view);
    line.remove_prefix(at + (names_desk ? desk_mark : view_mark).size());
  }
}

// A node the file of a kind of panel adds, as marked there: ide.desks.{desk}.tree of
// tree.log, the file named for the kind.
struct Member {
  std::string kind;
  std::string node;
};

// The node a node add line adds, as marked there; empty for any other line.
std::string_view added_by(std::string_view line) {
  const std::vector<std::string_view> words = VP::words_in(line);
  return words.size() >= 3 && words[0] == "node" && words[1] == "add"
             ? words[2]
             : std::string_view();
}

// The nodes a file of a kind adds, as its node add lines name them.
void add_members(std::vector<Member> &members,
                 std::string_view kind,
                 std::string_view text) {
  refused_at(text, [&](std::string_view line) {
    if (const std::string_view node = added_by(line); !node.empty())
      members.push_back({.kind = std::string(kind), .node = std::string(node)});
    return true;
  });
}

// The kind whose file adds the node a name is, or is inside, or names a port of; empty
// for none.
std::string_view kind_named(std::span<const Member> members, std::string_view name) {
  for (const Member &member : members)
    if (name.starts_with(member.node) &&
        (name.size() == member.node.size() || name[member.node.size()] == '.'))
      return member.kind;
  return {};
}

// A line of a desk's, or a part of one, and the kinds of panel it needs, each once.
struct Part {
  std::vector<std::string> needs;
  std::string line;
};

// A line as parts needing different kinds of panel: an edit of a node needs the kind
// whose file adds it; a connection, named as each line of a desk's names one, the kind of
// the node it is from, and each reader the kind of its own node too, readers needing the
// same kinds in one part, as connect named again takes them beside the others; any other
// line none.
std::vector<Part> parts_of(std::string_view line, std::span<const Member> members) {
  const std::vector<std::string_view> words = VP::words_in(line);
  const auto need = [&](std::vector<std::string> needs, std::string_view name) {
    const std::string_view kind = kind_named(members, name);
    if (!kind.empty() && std::ranges::find(needs, kind) == needs.end())
      needs.emplace_back(kind);
    return needs;
  };
  if (words.size() >= 4 && words[0] == "connect") {
    const std::vector<std::string> from = need({}, words[2]);
    std::vector<Part> parts;
    bool before = false; // said of the reader after it
    for (const std::string_view reader : std::span(words).subspan(3)) {
      if (!before && reader == VP::before_word) {
        before = true;
        continue;
      }
      std::vector<std::string> needs = need(from, reader);
      auto part = std::ranges::find(parts, needs, &Part::needs);
      if (part == parts.end()) {
        parts.push_back({.needs = std::move(needs),
                         .line = std::format("connect {} {}", words[1], words[2])});
        part = std::prev(parts.end());
      }
      part->line.append(1, ' ')
          .append(std::exchange(before, false) ? std::format("{} ", VP::before_word) : "")
          .append(reader);
    }
    return parts;
  }
  std::vector<std::string> needs;
  if (words.size() >= 3 && (words[0] == "node" || words[0] == "param")) {
    const bool removes = words[1] == "remove"; // node remove keep <node>
    if (!removes)
      needs = need({}, words[2]);
    if ((removes || words[1] == "move") && words.size() >= 4)
      needs = need(std::move(needs), words[3]);
  }
  return {{.needs = std::move(needs), .line = std::string(line)}};
}

// Whether the kinds held hold each one a part needs.
bool holds_all(std::span<const std::string> held, std::span<const std::string> needs) {
  return std::ranges::all_of(needs, [&](const std::string &kind) {
    return std::ranges::find(held, kind) != held.end();
  });
}

// The value the line of a text adding a node, as marked there, gives a param of it; none
// for none.
std::optional<std::string_view>
param_added(std::string_view text, std::string_view node, std::string_view key) {
  std::optional<std::string_view> found;
  refused_at(text, [&](std::string_view line) {
    const std::vector<std::string_view> words = VP::words_in(line);
    if (words.size() < 3 || words[0] != "node" || words[1] != "add" || words[2] != node)
      return true;
    for (std::string_view word : std::span(words).subspan(3))
      if (word.starts_with("param=") && word.substr(6).starts_with(key) &&
          word.substr(6 + key.size()).starts_with('='))
        found = word.substr(7 + key.size());
    return false; // the line found ends the search
  });
  return found;
}

// A param a desk's files of lines give {view}, the view the desk is for: the node, as
// marked there, and its key, as text.project of ide.desks.{desk}.editor.
struct Viewed {
  std::string node;
  std::string key;
};

// Those a file's lines give, as a node add's param=<key>={view} and a param set's
// <node> <key> {view}.
void add_viewed(std::vector<Viewed> &viewed, std::string_view text) {
  const std::string mark = std::format("={}", view_mark);
  refused_at(text, [&](std::string_view line) {
    const std::vector<std::string_view> words = VP::words_in(line);
    if (words.size() >= 3 && words[0] == "node" && words[1] == "add") {
      for (const std::string_view word : std::span(words).subspan(3))
        if (word.starts_with("param=") && word.ends_with(mark))
          viewed.push_back(
              {.node = std::string(words[2]),
               .key = std::string(word.substr(6, word.size() - 6 - mark.size()))});
    } else if (words.size() == 5 && words[0] == "param" && words[1] == "set" &&
               words[4] == view_mark) {
      viewed.push_back({.node = std::string(words[2]), .key = std::string(words[3])});
    }
    return true;
  });
}

// Whether the desk's files give a param of a node {view}, the node as they mark it.
bool is_viewed(std::span<const Viewed> viewed,
               std::string_view node,
               std::string_view key) {
  return std::ranges::any_of(
      viewed, [&](const Viewed &each) { return each.node == node && each.key == key; });
}

// A desk's names marked as its files mark them, which marked reads back for the desk and
// the view of the run that reads them: the desks part's node, the desk's own, its name,
// the view it is for, : for the start view, and the params its files give that view.
struct Marks {
  std::string_view desks;
  std::string_view node;
  std::string_view desk;
  std::string_view view;
  std::span<const Viewed> viewed;

  // A node inside the desk.
  std::string name(std::string_view inside) const {
    return std::format("{}.{}{}", desks, desk_mark, inside.substr(node.size()));
  }
  // An end of a node inside the desk, or of the desks part's port named after the desk,
  // as its room, so a desk kept under one name comes back under another, as a renamed
  // project's does.
  std::string end(const VP::Endpoint &end) const {
    if (!end.view() && end.node == desks && end.port.starts_with(desk) &&
        end.port.substr(desk.size()).starts_with('-'))
      return std::format("{}.{}{}", desks, desk_mark, end.port.substr(desk.size()));
    return !end.view() && VP::within(end.node, node)
               ? std::format("{}.{}", name(end.node), end.port)
               : end.text();
  }
  // A connection named after the desk, as cli.graph-tabs.
  std::string connection(std::string_view named) const {
    return named.starts_with(desk) && named.substr(desk.size()).starts_with('.')
               ? std::format("{}{}", desk_mark, named.substr(desk.size()))
               : std::string(named);
  }
  // A param's value: the view the desk is for, where its files give the param {view},
  // so a value only equal to the view's name, as the sticky word ai of a project named
  // ai, stays as it is; else each name in it of the desk's node or one inside it, as a
  // find bar's host.
  std::string
  value(std::string_view of, std::string_view key, std::string_view value) const {
    if (value == view && is_viewed(viewed, name(of), key))
      return std::string(view_mark);
    std::string text;
    for (std::size_t at; (at = value.find(node)) != std::string_view::npos;) {
      const std::size_t end = at + node.size();
      const bool named = (at == 0 || value[at - 1] == ',') &&
                         (end == value.size() || value[end] == '.' || value[end] == ',');
      text.append(value.substr(0, at))
          .append(named ? std::format("{}.{}", desks, desk_mark) : std::string(node));
      value.remove_prefix(end);
    }
    return text.append(value);
  }
};

// The projects as the lines that host them again, under the file's head, then the line
// that shows the view of the desk shown, none for the start view's.
template <class Projects>
std::string hosted_text(Projects &&projects, std::string_view shown) {
  std::string text(hosted_head);
  for (const VP::Child &child : projects)
    text.append(
        std::format("view add {} {}\n", child.name, VP::quoted(child.file.string())));
  if (!shown.empty())
    text.append(std::format("view switch {}\n", shown));
  return text;
}

// A param of a desk's node as the line that sets it, as a value holding a blank, a path
// in quotes, is one word of a line only by itself (F-375): one of a node inside the
// recipe the node uses is set on that node, as param set takes it.
std::string
set_line(std::string_view node, std::string_view key, std::string_view value) {
  const std::size_t dot = key.rfind('.');
  return dot == std::string_view::npos
             ? std::format("param set {} {} {}\n", node, key, VP::quoted(value))
             : std::format("param set {}.{} {} {}\n",
                           node,
                           key.substr(0, dot),
                           key.substr(dot + 1),
                           VP::quoted(value));
}

// A desk as the lines that add it as it is, under the file's head and the line naming
// the files it was kept against: each node inside it with its words, as node add takes
// them, but the params no node add holds, set after them; then each connection from it,
// with its ends in it or outside the desks, and each from outside the desks, with its
// ends in it, the desk's names marked. A chain the desks part joins, and a node another
// part adds in it, as the panes part a pane, by a recipe leave names, are left to them,
// and so is the connection reaching a port placed names, as "node.port", which takes the
// desk's room from where the desks sit, with every end it has, as a stack of the desks it
// may come from is one a later start has not made: the desk's place is the layout's.
std::string kept_text(const VP::View &own,
                      const Marks &marks,
                      std::span<const std::string> leave,
                      std::span<const std::string> placed,
                      std::string_view written) {
  std::vector<std::string_view> left;
  for (const VP::Node &each : own.nodes)
    if (VP::within(each.name, marks.node) &&
        std::ranges::find(leave, each.recipe) != leave.end())
      left.push_back(each.name);
  const auto kept = [&](std::string_view name) {
    return name != marks.node && VP::within(name, marks.node) &&
           std::ranges::none_of(
               left, [&](std::string_view gone) { return VP::within(name, gone); });
  };
  const auto here = [&](const VP::Endpoint &end) {
    return !end.view() && kept(end.node);
  };
  const auto places = [&](const VP::Connection &connection) {
    return std::ranges::any_of(connection.to, [&](const VP::Endpoint &to) {
      return !to.view() && std::ranges::find(placed, to.text()) != placed.end();
    });
  };
  const auto in_desks = [&](const VP::Endpoint &end) {
    return !end.view() && end.node.size() > marks.desks.size() &&
           VP::within(end.node, marks.desks);
  };
  std::string text(desk_head);
  text.append(written_line).append(written).append(1, '\n');
  std::string sets;
  for (const VP::Node &each : own.nodes) {
    if (!kept(each.name))
      continue;
    text.append("node add ").append(marks.name(each.name));
    for (const VP::Word &word : VP::words_of(each)) {
      const std::size_t equals =
          word.key == "param" ? word.value.find('=') : std::string::npos;
      if (equals != std::string::npos &&
          word.value.find_first_of(VP::blanks) != std::string::npos) {
        sets.append(
            set_line(marks.name(each.name),
                     std::string_view(word.value).substr(0, equals),
                     marks.value(each.name,
                                 std::string_view(word.value).substr(0, equals),
                                 std::string_view(word.value).substr(equals + 1))));
        continue;
      }
      text.append(1, ' ').append(word.key).append(1, '=');
      if (equals == std::string::npos)
        text.append(word.value);
      else
        text.append(word.value, 0, equals + 1)
            .append(marks.value(each.name,
                                std::string_view(word.value).substr(0, equals),
                                std::string_view(word.value).substr(equals + 1)));
    }
    text.append(1, '\n');
  }
  text.append(sets);
  for (const VP::Connection &connection : own.connections) {
    const bool from_here = here(connection.from);
    if ((!from_here && in_desks(connection.from)) || places(connection))
      continue;
    std::string ends;
    for (const VP::Endpoint &to : connection.to)
      if (here(to) || (from_here && !in_desks(to)))
        ends.append(1, ' ')
            .append(to.before ? std::format("{} ", VP::before_word) : "")
            .append(marks.end(to));
    if (!ends.empty())
      text.append("connect ")
          .append(marks.connection(connection.name))
          .append(1, ' ')
          .append(marks.end(connection.from))
          .append(ends)
          .append(1, '\n');
  }
  return text;
}

// Whether a file is there, as an empty one reads the same as none.
bool exists(VP::FilePort &files, const std::string &path) {
  const std::filesystem::path file(path);
  const std::vector<std::string> names = files.list(file.parent_path().string());
  return std::ranges::find(names, file.filename().string()) != names.end();
}

// The folder of a view's manifest, as a move names it; none for no view.
std::filesystem::path folder_of(VP::Cook &frame, std::string_view view) {
  const VP::View *const hosted = frame.view(view);
  return hosted ? hosted->file.parent_path().lexically_normal() : std::filesystem::path();
}

// What a desk's file in a view's folder holds; empty for none, and for one that cannot
// be read, as the log says.
std::string read_kept(VP::Cook &frame, const std::filesystem::path &folder) {
  const std::string path = (folder / kept_folder / desk_file).string();
  if (folder.empty() || !exists(frame.files(), path))
    return {};
  try {
    return frame.files().read(path);
  } catch (const std::runtime_error &failure) {
    frame.log(VP::Level::warn, failure.what());
    return {};
  }
}

// Why a line of hosted.log is not for this run; empty for one that is: a view add of a
// view not hosted yet whose manifest is there, or a view switch to a view hosted.
std::string left_out(VP::Cook &frame, std::string_view line) {
  const std::vector<std::string_view> words = VP::words_in(line);
  if (words.size() == 4 && words[0] == "view" && words[1] == "add")
    return frame.view(words[2]) ? std::format("{} is hosted already", words[2])
           : !exists(frame.files(), std::string(VP::unquoted(words[3])))
               ? std::format("{} is gone", words[3])
               : std::string();
  if (words.size() == 3 && words[0] == "view" && words[1] == "switch")
    return frame.view(words[2]) ? std::string()
                                : std::format("{} is not hosted", words[2]);
  return "it is no view add or view switch";
}

// The view a line of the projects' file hosts, as view add names it; empty for none.
std::string_view hosted_by(std::string_view line) {
  constexpr std::string_view add = "view add ";
  if (!line.starts_with(add))
    return {};
  const std::string_view rest = line.substr(add.size());
  return rest.substr(0, rest.find(' '));
}

} // namespace
