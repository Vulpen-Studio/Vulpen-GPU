#include "contracts/Item.h"
#include "contracts/Rect.h"
#include "contracts/Typed.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Presented.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// What each file's lines name a desk by, and the view it is for, which the desk's own
// name and its view's take the place of: the view's name, : for the start view, as view
// list names it and a desk's project param takes it.
constexpr std::string_view desk_mark = "{desk}";
constexpr std::string_view view_mark = "{view}";
constexpr std::string_view typed_port = "typed";
constexpr std::string_view tabs_port = "tabs";
// The port handing a desk its room, named for the desk: the area while it shows.
constexpr std::string_view room_suffix = "-room";
// The port a member of a chain takes the members before it by.
constexpr std::string_view before_port = "before";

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

// The connection a node's port writes; none for none.
const VP::Connection *
written(const VP::View &view, std::string_view node, std::string_view port) {
  const auto found =
      std::ranges::find_if(view.connections, [&](const VP::Connection &connection) {
        return connection.from.node == node && connection.from.port == port;
      });
  return found == view.connections.end() ? nullptr : &*found;
}

// The connection reaching a node's port; none for none.
const VP::Connection *
reaching(const VP::View &view, std::string_view node, std::string_view port) {
  const auto found =
      std::ranges::find_if(view.connections, [&](const VP::Connection &connection) {
        return std::ranges::any_of(connection.to, [&](const VP::Endpoint &to) {
          return to.node == node && to.port == port;
        });
      });
  return found == view.connections.end() ? nullptr : &*found;
}

// "And he will shew you a large upper room furnished and prepared: there make ready for
// us." Mark 14:15

// Keeps a desk for each view a person works in, a node inside its own, which the lines of
// its files fill with panels, as a person typing them would: the start view's, named for
// its folder, as cli, from the first frame on; a project's, named for it, from the frame
// it is hosted until it closes; and the GUI's own, once it is current, from then
// on. One shows, as the current view says, and gets its area as its room; the others get
// none, so their panels draw nothing. A desk a replay of the log added already, as a
// restart's, is left as it is: which view it is for, the param its view param names
// says, as its graph's project param, which its lines give {view}.
class Desks final : public VP::Operator {
  // A file of lines: as its param names it, and the file the node reads.
  struct Lines {
    std::string name;
    std::string path;
    VP::File file;
  };

  // A desk: its node's last name; the view it is for, empty for the start view; the
  // folder of that view's manifest, which view rename moves; and the node of it that had
  // the keys last while it showed, empty for none.
  struct Desk {
    std::string name;
    std::string view;
    std::filesystem::path folder;
    std::string focus;
  };

  // A chain the desks' members join: the node of a desk, and the port it hands the chain
  // on by, which the next member's before takes.
  struct Chain {
    std::string member;
    std::string port;
  };

  // A desk's room, as its port is named for the desk.
  struct Room {
    std::string desk;
    VP_VIEW::Rect *rect = nullptr;
  };

  void bind(VP::Bind &node) override {
    _name = node.name();
    _view = node.view_name();
    const std::filesystem::path folder = node.view().file.parent_path();
    const auto files = [&](std::string_view param) {
      std::vector<Lines> read;
      if (node.sets(param))
        for (const std::string &name : split_names(node.param<std::string>(param))) {
          const std::string path = (folder / name).string();
          read.push_back({.name = name, .path = path, .file = node.file(path)});
        }
      return read;
    };
    _files = files("files");
    _start_files = files("start");
    _project_files = files("project");
    _before = node.param<std::string>("before");
    _last = node.sets("last") ? split_names(node.param<std::string>("last"))
                              : std::vector<std::string>();
    _focus = node.sets("focus") ? node.param<std::string>("focus") : std::string();
    const std::string record = node.param<std::string>("view");
    const std::size_t dot = record.find('.');
    if (dot == std::string::npos || dot == 0 || dot + 1 == record.size())
      throw std::runtime_error(std::format(
          "{} view {}: the param naming a desk's view is a node of the desk, then its "
          "key, as graph.graph.project",
          _name,
          record));
    _record_node = record.substr(0, dot);
    _record_key = record.substr(dot + 1);
    _chains.clear();
    if (node.sets("chains"))
      for (const std::string &chain : split_names(node.param<std::string>("chains"))) {
        const std::size_t colon = chain.find(':');
        if (colon == std::string::npos || colon == 0 || colon + 1 == chain.size())
          throw std::runtime_error(std::format(
              "{} chains {}: a chain is a node of a desk and the port it hands the chain "
              "on by, as graph.graph:graphs",
              _name,
              chain));
        _chains.push_back({chain.substr(0, colon), chain.substr(colon + 1)});
      }
    _area = &node.input<VP_VIEW::Rect>("area");
    _tabs = &node.output<VP_VIEW::Items>(tabs_port);
    _tabs_named = false; // its tabs anew, for the buffer it has now
    _typed = nullptr;
    _rooms.clear();
    for (const VP::Connection &connection : node.view().connections) {
      if (std::ranges::any_of(connection.to, [&](const VP::Endpoint &to) {
            return to.node == _name && to.port == typed_port;
          }))
        _typed = &node.input<VP_VIEW::Typed>(typed_port);
      const std::string_view port = connection.from.port;
      if (connection.from.node == _name && port.ends_with(room_suffix))
        _rooms.push_back(
            {.desk = std::string(port.substr(0, port.size() - room_suffix.size())),
             .rect = &node.output<VP_VIEW::Rect>(port)});
    }
  }

  void cook(VP::Cook &frame) override {
    if (!std::exchange(_started, true)) {
      _start = frame.view("")->file.parent_path().filename().string();
      find(frame);
    }
    _current.assign(frame.commands().current());
    come_and_go(frame);
    show(frame);
    for (const Room &room : _rooms)
      *room.rect = room.desk == _shown ? *_area : VP_VIEW::Rect{};
    name_tabs();
  }

  // The desks a replay of the log added, as a restart's, each for the view the param its
  // view param names says, : for the start view.
  void find(VP::Cook &frame) {
    const VP::View &own = *frame.view(_view);
    for (const VP::Node &node : own.nodes) {
      const std::string_view name = node.name;
      if (!VP::within(name, _name) || name.size() == _name.size() ||
          name.substr(_name.size() + 1).find('.') != std::string_view::npos)
        continue;
      const std::string inside = std::format("{}.{}", name, _record_node);
      const auto held = std::ranges::find(own.nodes, inside, &VP::Node::name);
      if (held == own.nodes.end())
        continue;
      const std::string_view view = param_value(*held, _record_key);
      if (view.empty())
        continue;
      const std::string kept = view == start_project ? std::string() : std::string(view);
      _desks.push_back({.name = std::string(name.substr(_name.size() + 1)),
                        .view = kept,
                        .folder = folder_of(frame, kept)});
    }
  }

  // The desks the views want come, and a project's whose project closed goes, its
  // members leaving the chains they joined. Looked at without a copy each frame, as a
  // frame allocates nothing (CPP10); copied only once one comes or goes.
  void come_and_go(VP::Cook &frame) {
    const VP::View &top = *frame.view("");
    const auto view_of = [&](std::string_view name) { return frame.view(name); };
    const auto hosted = [&](std::string_view view) {
      return std::ranges::any_of(projects(top, _view), [&](const VP::Child &child) {
        return child.name == view;
      });
    };
    const bool own = !_current.empty() && holds(view_of, _view, _current);
    const bool changed = !desk_for("") || (own && !desk_for(_view)) ||
                         std::ranges::any_of(projects(top, _view),
                                             [&](const VP::Child &child) {
                                               return !desk_for(child.name);
                                             }) ||
                         std::ranges::any_of(_desks, [&](const Desk &desk) {
                           return project(desk) && !hosted(desk.view);
                         });
    if (!changed)
      return;
    std::vector<std::string> going;
    for (const Desk &desk : _desks)
      if (project(desk) && !hosted(desk.view))
        going.push_back(desk.name);
    std::vector<std::string> coming;
    if (!desk_for(""))
      coming.emplace_back();
    for (const VP::Child &child : projects(top, _view))
      if (!desk_for(child.name))
        coming.push_back(child.name);
    if (own && !desk_for(_view))
      coming.push_back(_view);
    // A project view rename renamed keeps its desk, now for the new name, so the desk's
    // nodes keep what they hold, as its editor its files, changes and all, whose tabs
    // follow the move.
    for (auto desk = going.begin(); desk != going.end();) {
      const auto view = renamed(frame, *desk_named(*desk), coming);
      if (view == coming.end()) {
        ++desk;
        continue;
      }
      carry(frame, *desk_named(*desk), *view);
      coming.erase(view);
      desk = going.erase(desk);
    }
    for (const std::string &desk : going)
      remove(frame, desk);
    for (const std::string &view : coming)
      if (std::ranges::find(_refused, view) == _refused.end() && !add(frame, view))
        _refused.push_back(view);
    _tabs_named = false;
  }

  // Whether a desk is a project's, not the start view's or the GUI's own.
  bool project(const Desk &desk) const {
    return !desk.view.empty() && desk.view != _view;
  }

  const Desk *desk_for(std::string_view view) const {
    const auto found = std::ranges::find(_desks, view, &Desk::view);
    return found == _desks.end() ? nullptr : &*found;
  }

  Desk *desk_named(std::string_view name) {
    const auto found = std::ranges::find(_desks, name, &Desk::name);
    return found == _desks.end() ? nullptr : &*found;
  }

  // The folder of a view's manifest, as a move names it; none for no view.
  static std::filesystem::path folder_of(VP::Cook &frame, std::string_view view) {
    const VP::View *const hosted = frame.view(view);
    return hosted ? hosted->file.parent_path().lexically_normal()
                  : std::filesystem::path();
  }

  // The view coming that a desk's view became: the one hosted from where a line moved
  // the folder of the desk's view, as view rename moves it and hosts it anew under the
  // new name; none for none.
  std::vector<std::string>::iterator
  renamed(VP::Cook &frame, const Desk &desk, std::vector<std::string> &coming) const {
    for (const VP::Moved &moved : frame.files().moved())
      if (!moved.to.empty() && !desk.folder.empty() &&
          std::filesystem::path(moved.from) == desk.folder)
        return std::ranges::find_if(coming, [&](const std::string &view) {
          return !view.empty() && folder_of(frame, view) == moved.to;
        });
    return coming.end();
  }

  // A desk goes on for another view: each param of its nodes that named the view it was
  // for, as its lines gave {view}, names the new one, as the deck's holds does, so its
  // graph, editor, terminal, tree and pane go on as that view's. A param of a node inside
  // a recipe's, as text.project, is set on that node, as param set takes it.
  void carry(VP::Cook &frame, Desk &desk, const std::string &view) {
    const std::string node = std::format("{}.{}", _name, desk.name);
    std::vector<std::string> lines;
    for (const VP::Node &each : frame.view(_view)->nodes)
      if (VP::within(each.name, node))
        for (const VP::Param &param : each.params) {
          if (param.value != desk.view)
            continue;
          const std::size_t dot = param.key.rfind('.');
          lines.push_back(
              dot == std::string::npos
                  ? std::format("param set {} {} {}", each.name, param.key, view)
                  : std::format("param set {}.{} {} {}",
                                each.name,
                                std::string_view(param.key).substr(0, dot),
                                std::string_view(param.key).substr(dot + 1),
                                view));
        }
    for (const std::string &line : lines)
      send(frame, line);
    desk.view = view;
    desk.folder = folder_of(frame, view);
  }

  // A desk named for its view, the start view's for its folder, with a number where one
  // has the name. A file is a list of edits beside its host's manifest: its files param
  // names those every desk's lines come from, its start param those the start view's
  // desk adds after them and its project param those a project's does, each in order; a
  // line marked {desk} names the desk there, and {view} the view it is for, : for the
  // start view, and one starting with # is a note. Each edit answers what it did, so a
  // line answering nothing was refused: the first takes the desk away again, with all it
  // added, naming the file and the line (A02), the refusal's own cause in the log above
  // it, and the view gets none until a run starts anew. Then the desk is listed before
  // the node its before param names, and the nodes its last param names inside it after
  // its panels, so what draws over the panels, as the docking part's frames, stays over
  // them. Returns whether it came whole.
  bool add(VP::Cook &frame, const std::string &view) {
    const std::string desk = free_desk(*frame.view(_view), view.empty() ? _start : view);
    const std::string node = std::format("{}.{}", _name, desk);
    const std::string_view mark = view.empty() ? start_project : std::string_view(view);
    const auto sent = [&](std::string_view line) { return !send(frame, line).empty(); };
    const auto refused = [&](std::string_view why) {
      frame.log(VP::Level::error, std::format("desk {} goes again: {}", desk, why));
      sent(std::format("node remove keep {}", node));
      return false;
    };
    if (!sent(std::format("node add {}", node))) {
      frame.log(VP::Level::error, std::format("{} adds no desk {}", _name, desk));
      return false;
    }
    const std::vector<Lines> *const own = view.empty()    ? &_start_files
                                          : view == _view ? nullptr
                                                          : &_project_files;
    for (const std::vector<Lines> *files : std::array{&std::as_const(_files), own})
      for (const Lines &file : files ? std::span(*files) : std::span<const Lines>()) {
        std::string_view text = frame.files().text(file.file);
        if (text.empty() && !exists(frame.files(), file.path))
          return refused(std::format("{} names no file {}", _name, file.path));
        for (std::size_t number = 1; !text.empty(); ++number) {
          const std::size_t end = std::min(text.find('\n'), text.size());
          std::string_view line = text.substr(0, end);
          text.remove_prefix(std::min(end + 1, text.size()));
          if (line.ends_with('\r')) // as a checkout on Windows may write it
            line.remove_suffix(1);
          if (line.empty() || line.starts_with('#'))
            continue;
          if (!sent(marked(line, desk, mark)))
            return refused(std::format("{}:{} was refused", file.name, number));
        }
      }
    sent(std::format("node move {} {}", node, _before));
    for (const std::string &last : _last)
      sent(std::format("node move {}.{} {}", node, last, _before));
    if (!view.empty())
      join(frame, desk);
    _desks.push_back({.name = desk, .view = view, .folder = folder_of(frame, view)});
    return true;
  }

  // A desk's name: the one wanted, or with the first number free after it, as cli2.
  std::string free_desk(const VP::View &own, const std::string &wanted) const {
    const auto taken = [&](std::string_view desk) {
      return std::ranges::any_of(own.nodes, [&](const VP::Node &node) {
        return node.name.size() == _name.size() + 1 + desk.size() &&
               node.name.ends_with(desk) && VP::within(node.name, _name);
      });
    };
    std::string desk = wanted;
    for (int number = 2; taken(desk); ++number)
      desk = std::format("{}{}", wanted, number);
    return desk;
  }

  // Each member of a desk of a chain its chains param names joins that chain at the
  // front, handing the chain on to the member first so far, so the start view's desk
  // keeps the last of each, which answers the chain's commands (C02).
  void join(VP::Cook &frame, std::string_view desk) {
    for (const Chain &chain : _chains) {
      const VP::View &own = *frame.view(_view);
      const std::string member = std::format("{}.{}.{}", _name, desk, chain.member);
      const std::vector<std::string> members = chain_of(own, chain);
      if (members.empty() || !holds_member(own, member))
        continue;
      const VP::Connection *const out = written(own, member, chain.port);
      send(frame,
           std::format("connect {} {}.{} {}.{}",
                       out ? out->name : std::format("{}.{}", desk, chain.port),
                       member,
                       chain.port,
                       members.front(),
                       before_port));
    }
  }

  // A desk whose project closed goes, with all it holds; each chain closes over its
  // members, the member before them handing the chain on to the one after.
  void remove(VP::Cook &frame, const std::string &desk) {
    const VP::View &own = *frame.view(_view);
    const std::string node = std::format("{}.{}", _name, desk);
    std::vector<std::string> closing;
    for (const Chain &chain : _chains) {
      const std::vector<std::string> members = chain_of(own, chain);
      const std::string *kept = nullptr;
      bool skipped = false;
      for (const std::string &member : members) {
        if (VP::within(member, node)) {
          skipped = true;
          continue;
        }
        if (kept && skipped) {
          const VP::Connection *const out = written(own, *kept, chain.port);
          closing.push_back(
              std::format("connect {} {}.{} {}.{}",
                          out ? out->name : std::format("{}.{}", desk, chain.port),
                          *kept,
                          chain.port,
                          member,
                          before_port));
        }
        kept = &member;
        skipped = false;
      }
    }
    send(frame, std::format("node remove keep {}", node));
    for (const std::string &line : closing)
      send(frame, line);
    std::erase_if(_desks, [&](const Desk &gone) { return gone.name == desk; });
  }

  // The members of a chain, the first first: the start view's desk's, the last, and the
  // ones before it, each the one its before reaches from; none while that desk holds
  // none.
  std::vector<std::string> chain_of(const VP::View &own, const Chain &chain) const {
    std::vector<std::string> members;
    const Desk *const start = desk_for("");
    if (!start)
      return members;
    members.push_back(std::format("{}.{}.{}", _name, start->name, chain.member));
    if (!holds_member(own, members.back()))
      return {};
    while (members.size() <= own.connections.size()) {
      const VP::Connection *const in = reaching(own, members.back(), before_port);
      if (!in || std::ranges::find(members, in->from.node) != members.end())
        break;
      members.push_back(in->from.node);
    }
    std::ranges::reverse(members);
    return members;
  }

  // Whether the view holds a node of a desk, or one whose recipe holds it, as
  // ide.desks.cli.graph does ide.desks.cli.graph.graph.
  bool holds_member(const VP::View &own, std::string_view member) const {
    return std::ranges::any_of(own.nodes, [&](const VP::Node &node) {
      return VP::within(member, node.name) && VP::within(node.name, _name) &&
             node.name.find('.', std::min(_name.size() + 1, node.name.size())) !=
                 std::string::npos;
    });
  }

  // The desk shown: the start view's while that is current, else the one for the project
  // holding the current view, as a project tab, view switch, cd into a project's box and
  // cd .. switch them; else the one shown. As it changes, the keys go with it, unless one
  // of its nodes has them already, as a line gave them; at the first frame, as after a
  // restart, unless a line gave them to any node, as its typed input from the keys part
  // shows: no replay gives them, as a focus line edits nothing the log keeps. The node of
  // it with the keys is kept as it changes.
  void show(VP::Cook &frame) {
    const auto view_of = [&](std::string_view name) { return frame.view(name); };
    const Desk *wanted = _current.empty() ? desk_for("") : nullptr;
    for (const Desk &desk : _desks)
      if (!wanted && !desk.view.empty() && holds(view_of, desk.view, _current))
        wanted = &desk;
    if (!wanted && !desk_named(_shown))
      wanted = desk_for(""); // the one shown went
    const std::string_view focus =
        _typed ? std::string_view(_typed->focus) : std::string_view();
    if (wanted && wanted->name != _shown) {
      const bool first = _shown.empty();
      _shown = wanted->name;
      _tabs_named = false;
      if (first ? focus.empty() : !in_desk(focus, _shown))
        give_keys(frame, *desk_named(_shown));
      return;
    }
    if (Desk *const shown = desk_named(_shown);
        shown && in_desk(focus, _shown) && shown->focus != focus)
      shown->focus = focus;
  }

  // The keys to the node of a desk shown that had them last, while the view holds it,
  // else to the one its focus param names. A focus line answers nothing as it works, as
  // a press into a panel sends one; one refused says so in the log.
  void give_keys(VP::Cook &frame, const Desk &desk) {
    const VP::View &own = *frame.view(_view);
    const std::string to =
        !desk.focus.empty() && holds_member(own, desk.focus) ? desk.focus
        : _focus.empty()                                     ? std::string()
                         : std::format("{}.{}.{}", _name, desk.name, _focus);
    if (!to.empty())
      frame.commands().send(std::format("{}: focus {}", _view, to));
  }

  // Whether a node is inside a desk, by their names.
  bool in_desk(std::string_view node, std::string_view desk) const {
    return VP::within(node, _name) && node.size() > _name.size() &&
           VP::within(node.substr(_name.size() + 1), desk);
  }

  // A tab each project's desk, lit while it shows, whose press switches to its view; the
  // start view's and the GUI's own desk have none, as a line switches to them.
  void name_tabs() {
    if (std::exchange(_tabs_named, true))
      return;
    _tabs->clear();
    for (const Desk &desk : _desks)
      if (project(desk))
        _tabs->push_back({.label = desk.view,
                          .command = std::format("view switch {}", desk.view),
                          .current = desk.name == _shown});
  }

  std::string send(VP::Cook &frame, std::string_view line) const {
    return frame.commands().send(std::format("{}: {}", _view, line));
  }

  // Whether a file is there, as an empty one reads the same as none.
  static bool exists(VP::FilePort &files, const std::string &path) {
    const std::filesystem::path file(path);
    const std::vector<std::string> names = files.list(file.parent_path().string());
    return std::ranges::find(names, file.filename().string()) != names.end();
  }

  std::string _name;
  std::string _view; // the one it runs in, which its lines edit
  std::vector<Lines> _files;
  std::vector<Lines> _start_files;
  std::vector<Lines> _project_files;
  std::string _before;
  std::vector<std::string> _last;
  std::string
      _focus; // the node inside a desk that has the keys as it comes; none for none
  // Where a desk's lines say which view it is for, as its view param names it: a node of
  // the desk, and its param.
  std::string _record_node;
  std::string _record_key;
  std::vector<Chain> _chains;
  const VP_VIEW::Rect *_area = nullptr;
  VP_VIEW::Items *_tabs = nullptr;
  std::vector<Room> _rooms;
  const VP_VIEW::Typed *_typed = nullptr; // the keys part's, if connected: whose keys
  std::vector<Desk> _desks;               // in the order they came
  std::vector<std::string> _refused; // views whose desk a line refused, which get none
  std::string _start;                // the start view's folder, its desk's name
  std::string _shown;                // the desk shown; empty before the first
  std::string _current;              // the current view, as the frame began
  bool _tabs_named = false;
  bool _started = false; // whether its first frame looked for the desks
};

} // namespace

VP_OPERATOR(Desks);
