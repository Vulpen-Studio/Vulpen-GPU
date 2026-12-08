#include "contracts/Item.h"
#include "contracts/Palette.h"
#include "contracts/Rect.h"
#include "contracts/Typed.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Hash.h"
#include "shared/Presented.h"
#include "Kept.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

constexpr std::string_view typed_port = "typed";
constexpr std::string_view tabs_port = "tabs";
// A project tab's: green while its desk shows, else a view's blue, as the graph draws a
// view's box.
constexpr std::uint32_t shown_role = VP_VIEW::role("string");
constexpr std::uint32_t hosted_role = VP_VIEW::role("view");
// The port handing a desk its room, named for the desk: the area while it shows.
constexpr std::string_view room_suffix = "-room";
// The port a member of a chain takes the members before it by.
constexpr std::string_view before_port = "before";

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
  // folder of that view's manifest, which view rename moves, and where its file is; the
  // node of it that had the keys last while it showed, empty for none; what its file
  // holds, as read or last written; and whether writing it failed, which the log says
  // once.
  struct Desk {
    std::string name;
    std::string view;
    std::filesystem::path folder;
    std::string focus;
    std::string saved;
    bool unkept = false;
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
    _leave = node.sets("leave") ? split_names(node.param<std::string>("leave"))
                                : std::vector<std::string>();
    _changed = true; // as an edit rebuilt the view, so the desks are kept anew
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
      host(frame);
    }
    _current.assign(frame.commands().current());
    come_and_go(frame);
    show(frame);
    if (std::exchange(_changed, false))
      keep(frame);
    for (const Room &room : _rooms)
      *room.rect = room.desk == _shown ? *_area : VP_VIEW::Rect{};
    name_tabs();
  }

  // The projects the last run left hosted, from the start view's hosted.log, and the one
  // it showed: at the first frame, while the run hosts none and no desk came back from a
  // replay, as quit restart's, so a run whose lines host projects starts as they say. A
  // project whose manifest went is left out, as view add would host an empty view there,
  // and one hosted already; a line refused is named, and the rest go on.
  void host(VP::Cook &frame) {
    const std::filesystem::path folder = folder_of(frame, "");
    if (folder.empty() || !_desks.empty() ||
        !std::ranges::empty(projects(*frame.view(""), _view)))
      return;
    const std::string path = (folder / kept_folder / hosted_file).string();
    if (!exists(frame.files(), path))
      return;
    std::string text;
    try {
      text = frame.files().read(path);
    } catch (const std::runtime_error &failure) {
      frame.log(VP::Level::warn, failure.what());
      return;
    }
    refused_at(text, [&](std::string_view line) {
      if (const std::string why = left_out(frame, line); !why.empty())
        frame.log(VP::Level::info,
                  std::format("{}: {} is left out: {}", path, line, why));
      else if (frame.commands().send(line).empty())
        frame.log(
            VP::Level::warn,
            std::format("{}: {} was refused, so the run starts without it", path, line));
      return true;
    });
  }

  // Why a line of hosted.log is not for this run; empty for one that is: a view add of a
  // view not hosted yet whose manifest is there, or a view switch to a view hosted.
  static std::string left_out(VP::Cook &frame, std::string_view line) {
    std::vector<std::string_view> words;
    for (const auto word : std::views::split(line, ' '))
      words.emplace_back(word.begin(), word.end());
    if (words.size() == 4 && words[0] == "view" && words[1] == "add")
      return frame.view(words[2]) ? std::format("{} is hosted already", words[2])
             : !exists(frame.files(), std::string(words[3]))
                 ? std::format("{} is gone", words[3])
                 : std::string();
    if (words.size() == 3 && words[0] == "view" && words[1] == "switch")
      return frame.view(words[2]) ? std::string()
                                  : std::format("{} is not hosted", words[2]);
    return "it is no view add or view switch";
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
      const std::filesystem::path folder = folder_of(frame, kept);
      _desks.push_back({.name = std::string(name.substr(_name.size() + 1)),
                        .view = kept,
                        .folder = folder,
                        .saved = read_kept(frame, folder)});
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

  // The view coming that a desk's view became: the one hosted from where lines moved
  // the folder of the desk's view, as view rename moves it and hosts it anew under the
  // new name, through each move of a frame, as view rename after view rename makes;
  // none for none.
  std::vector<std::string>::iterator
  renamed(VP::Cook &frame, const Desk &desk, std::vector<std::string> &coming) const {
    const std::span<const VP::Moved> moves = frame.files().moved();
    std::filesystem::path folder = desk.folder;
    // Each move at most once, so two that undo each other end.
    for (std::size_t step = 0; step < moves.size() && !folder.empty(); ++step) {
      const auto moved = std::ranges::find_if(moves, [&](const VP::Moved &each) {
        return !each.to.empty() && std::filesystem::path(each.from) == folder;
      });
      if (moved == moves.end())
        break;
      folder = moved->to;
    }
    if (folder == desk.folder)
      return coming.end();
    return std::ranges::find_if(coming, [&](const std::string &view) {
      return !view.empty() && folder_of(frame, view) == folder;
    });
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
  // them. A desk its view's folder kept, in its desk.log, comes from that file instead,
  // as it was left, while the files read as they did when it was kept; else, as a line of
  // it is refused, from the files, the log saying why. Returns whether it came whole.
  bool add(VP::Cook &frame, const std::string &view) {
    const std::string desk = free_desk(*frame.view(_view), view.empty() ? _start : view);
    const std::string node = std::format("{}.{}", _name, desk);
    const std::string_view mark = view.empty() ? start_project : std::string_view(view);
    const std::filesystem::path folder = folder_of(frame, view);
    std::string kept = read_kept(frame, folder);
    const bool fresh = !kept.empty() && kept_for(kept) == fingerprint_of(frame, view);
    if (!kept.empty() && !fresh)
      frame.log(VP::Level::info,
                std::format("{} was kept before the files of lines desk {} comes from "
                            "changed, so it comes as they have it, and is kept so",
                            (folder / kept_folder / desk_file).string(),
                            desk));
    if (!(fresh && lay_kept(frame, node, desk, mark, kept, folder)) &&
        !lay_files(frame, node, desk, mark, view))
      return false;
    send(frame, std::format("node move {} {}", node, _before));
    for (const std::string &last : _last)
      send(frame, std::format("node move {}.{} {}", node, last, _before));
    if (!view.empty())
      join(frame, desk);
    _desks.push_back(
        {.name = desk, .view = view, .folder = folder, .saved = std::move(kept)});
    return true;
  }

  // A desk from the lines of its files, in order; the first refused takes it away again,
  // with all it added, naming the file and the line (A02).
  bool lay_files(VP::Cook &frame,
                 const std::string &node,
                 const std::string &desk,
                 std::string_view mark,
                 std::string_view view) {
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
    for (const std::vector<Lines> *files :
         std::array{&std::as_const(_files), own_files(view)})
      for (const Lines &file : files ? std::span(*files) : std::span<const Lines>()) {
        const std::string_view text = frame.files().text(file.file);
        if (text.empty() && !exists(frame.files(), file.path))
          return refused(std::format("{} names no file {}", _name, file.path));
        if (const std::size_t number = refused_at(text, [&](std::string_view line) {
              return sent(marked(line, desk, mark));
            }))
          return refused(std::format("{}:{} was refused", file.name, number));
      }
    return true;
  }

  // A desk from the lines its file kept; a line refused takes it away again, naming the
  // file and the line, so it comes from its files.
  bool lay_kept(VP::Cook &frame,
                const std::string &node,
                const std::string &desk,
                std::string_view mark,
                std::string_view kept,
                const std::filesystem::path &folder) {
    const auto sent = [&](std::string_view line) { return !send(frame, line).empty(); };
    if (!sent(std::format("node add {}", node)))
      return false;
    const std::size_t number = refused_at(
        kept, [&](std::string_view line) { return sent(marked(line, desk, mark)); });
    if (number == 0)
      return true;
    frame.log(VP::Level::warn,
              std::format("{}:{} was refused, so desk {} comes as its files have it",
                          (folder / kept_folder / desk_file).string(),
                          number,
                          desk));
    sent(std::format("node remove keep {}", node));
    return false;
  }

  // The files of lines a desk for the view comes from after every desk's: the start
  // view's, a project's, or none for the GUI's own.
  const std::vector<Lines> *own_files(std::string_view view) const {
    return view.empty() ? &_start_files : view == _view ? nullptr : &_project_files;
  }

  // The files a desk for the view comes from, their names and what they hold, as one
  // number its file names, so a file kept before they changed is not replayed: its lines
  // would lack what they add now, as a panel, or name what they hold no more.
  std::string fingerprint_of(VP::Cook &frame, std::string_view view) const {
    std::uint64_t hash = fnv_offset;
    // Where one text ends, so two never read as one.
    const auto add = [&](std::string_view text) {
      hash = hashed(hashed(hash, text), "\n");
    };
    for (const std::vector<Lines> *files : std::array{&_files, own_files(view)})
      for (const Lines &file : files ? std::span(*files) : std::span<const Lines>()) {
        add(file.name);
        add(frame.files().text(file.file));
      }
    return std::format("{:016x}", hash);
  }

  // What a desk's file in a view's folder holds; empty for none, and for one that cannot
  // be read, as the log says.
  static std::string read_kept(VP::Cook &frame, const std::filesystem::path &folder) {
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

  // Each desk's file, once an edit rebuilt the view, written where the desk changed, so
  // a run started anew brings it back as it was left, and the projects' file, where they
  // or the desk shown changed; a file that cannot be written is named once.
  void keep(VP::Cook &frame) {
    const VP::View &own = *frame.view(_view);
    if (const std::filesystem::path start = folder_of(frame, ""); !start.empty()) {
      const Desk *const shown = desk_named(_shown);
      std::string text = hosted_text(projects(*frame.view(""), _view),
                                     shown && !shown->view.empty() ? shown->view : "");
      if (text != _hosted)
        try {
          frame.files().save((start / kept_folder / hosted_file).string(), text);
          _hosted = std::move(text);
        } catch (const std::runtime_error &failure) {
          if (!std::exchange(_unhosted, true))
            frame.log(VP::Level::warn,
                      std::format("the projects are not kept: {}", failure.what()));
        }
    }
    for (Desk &desk : _desks) {
      if (desk.folder.empty())
        continue;
      const std::string node = std::format("{}.{}", _name, desk.name);
      const Marks marks{.desks = _name,
                        .node = node,
                        .desk = desk.name,
                        .view = desk.view.empty() ? start_project : desk.view};
      std::string text = kept_text(own, marks, _leave, fingerprint_of(frame, desk.view));
      if (text == desk.saved)
        continue;
      try {
        frame.files().save((desk.folder / kept_folder / desk_file).string(), text);
        desk.saved = std::move(text);
      } catch (const std::runtime_error &failure) {
        if (!std::exchange(desk.unkept, true))
          frame.log(VP::Level::warn,
                    std::format("desk {} is not kept: {}", desk.name, failure.what()));
      }
    }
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
      _changed = true; // so the projects' file names the desk shown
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

  // A tab each project's desk, whose press switches to its view, at the end of the strip
  // that shows them, so they stay in view: filled green while its desk shows, its label
  // blue while another does, as one of them is on. Its close mark closes the project, as
  // the desk is the project's. The start view's and the GUI's own desk have none, as a
  // line switches to them.
  void name_tabs() {
    if (std::exchange(_tabs_named, true))
      return;
    _tabs->clear();
    for (const Desk &desk : _desks)
      if (project(desk))
        _tabs->push_back({.label = desk.view,
                          .command = std::format("view switch {}", desk.view),
                          .current = desk.name == _shown,
                          .close = std::format("view close {}", desk.view),
                          .toggles = true,
                          .role = desk.name == _shown ? shown_role : hosted_role,
                          .end = true});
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
  // The recipes of nodes another part adds in a desk, which a desk's file leaves to it.
  std::vector<std::string> _leave;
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
  // It bound, or the desk shown changed, since it last kept the desks and the projects.
  bool _changed = false;
  std::string _hosted;    // what the projects' file holds, as last written
  bool _unhosted = false; // writing it failed, which the log said once
};

} // namespace

VP_OPERATOR(Desks);
