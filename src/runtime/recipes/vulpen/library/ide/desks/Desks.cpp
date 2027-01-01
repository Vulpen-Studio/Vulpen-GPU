// The desks part's operator. It runs past 1200 lines (CPP12), as a class in the unnamed
// namespace, so that two copies of the part never clash, keeps its methods to one file:
// the desks coming and going, the lines laying them, the panels they leave out and add
// back, and the chains their members join all read the desks it keeps; what needs none
// of its state lives in the header beside it, Kept.h.
#include "contracts/Item.h"
#include "contracts/Palette.h"
#include "contracts/Rect.h"
#include "contracts/Typed.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Chains.h"
#include "shared/Connections.h"
#include "shared/Hash.h"
#include "shared/Panels.h"
#include "shared/Paths.h"
#include "shared/Presented.h"
#include "Kept.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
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
// A desk tab's while another desk shows: a view's blue, as the graph draws a view's box.
// The one shown takes none, so it fills in the accent's color, as edit does while on.
constexpr std::uint32_t hosted_role = VP_VIEW::role("view");
// What a tab of the start view's desk sends, and the GUI's own's with its view after it.
constexpr std::string_view switch_line = "view switch";
// The port handing a desk's tab, named for the desk, which the panel it sits in takes,
// as a panel takes its content's tabs.
constexpr std::string_view tabs_suffix = "-tabs";
// The port of a panel a dock's half hands its Rect, which seats the panel there.
constexpr std::string_view panel_seat = "-panel.bar.area";

// "And he will shew you a large upper room furnished and prepared: there make ready for
// us." Mark 14:15

// Keeps a desk for each view a person works in, a node inside its own, which the lines of
// its files fill with panels, as a person typing them would: the start view's, named for
// its folder, as cli, from the first frame on; a project's, named for it, from the frame
// it is hosted until it closes; and the GUI's own, once it is current, from then on.
// Each sits in the panel its seat param names, in a stack showing the one holding the
// keys, which go to the current view's desk, so the others' panels draw nothing. A desk
// a replay of the log added already, as a restart's, is left as it is: which view it is
// for, the param its view param names says, as its graph's project param, which its
// lines give {view}. A kind of panel its
// panels node no longer names, as panel close leaves it, it leaves out at once and as it
// comes next, with the lines needing it, which wait until a param set names the kind
// again; a hide leaves the kind, so what it holds lives on hidden.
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
  // holds, as read or last written; whether writing it failed, which the log says once;
  // the kinds of panel it holds, as it came or a param set added one back; the parts
  // of its lines waiting for a kind it left out, as marked; whether it came from its
  // file, its nodes not yet seen bound; and how often view show asked for an image.
  struct Desk {
    std::string name;
    std::string view;
    std::filesystem::path folder;
    std::string focus;
    std::string saved;
    // The fingerprint of the files of lines it was laid from, which its kept file names:
    // theirs as they are now would name files changed on disk since, as a pull changes
    // them under a run, whose lines the desk lacks, and the next start would then take
    // the kept desk for one laid from them. Empty for a desk a replay brought back, until
    // its first keep.
    std::string laid;
    bool unkept = false;
    std::vector<std::string> held;
    std::vector<Part> waiting;
    bool checking = false;
    // The lines of view show its view had when last looked at; none before the first
    // look.
    std::optional<std::uint64_t> asks;
  };

  // What a desk is laid by: the nodes the file of each kind of panel adds, the kinds it
  // comes with, and the parts of its lines that wait for one it leaves out.
  struct Laying {
    std::vector<Member> members;
    std::vector<std::string> held;
    std::vector<Part> waiting;
  };

  // A param of a node of a desk that a line gives {view}: the node, then its key.
  struct Record {
    std::string node;
    std::string key;
  };

  // A chain the desks' members join: the node of a desk, and the port it hands the chain
  // on by, which the next member's before takes.
  struct Chain {
    std::string member;
    std::string port;
  };

  // A desk's tab, as its port is named for the desk.
  struct DeskTab {
    std::string desk;
    VP_VIEW::Items *items = nullptr;
  };

  void bind(VP::Bind &node) override {
    _name = node.name();
    _view = node.view_name();
    _view_tab = node.command("view tab <value>",
                             "shows the desk of the menubar's project tab the number "
                             "counts to, from 1 at the left, or with 0 the start view's, "
                             "alone, as a press on the tab does: desks beside it go back "
                             "to their tabs; alt+1 to alt+4 send it for the first four");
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
    _last = split_names(node.param<std::string>("last", ""));
    _focus = node.param<std::string>("focus", "");
    _leave_recipes = split_names(node.param<std::string>("leave", ""));
    _changed = true; // as an edit rebuilt the view, so the desks are kept anew
    _panels = node.param<std::string>("panels", "");
    _picture = node.param<std::string>("picture", "");
    _records.clear();
    for (const std::string &record : split_names(node.param<std::string>("view"))) {
      const std::size_t dot = record.find('.');
      if (dot == std::string::npos || dot == 0 || dot + 1 == record.size())
        throw std::runtime_error(std::format(
            "{} view {}: a param naming a desk's view is a node of the desk, then its "
            "key, as graph.graph.project",
            _name,
            record));
      _records.push_back({.node = record.substr(0, dot), .key = record.substr(dot + 1)});
    }
    _safe = left_off(node, "safe", "after a crash");
    _fresh = left_off(node, "fresh", "as it comes back");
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
    _seat = node.param<std::string>("seat");
    if (!_seat.ends_with(panel_suffix))
      throw std::runtime_error(
          std::format("{} seat {}: the desks sit in a panel, named for its kind, as "
                      "ide.room.desks-panel",
                      _name,
                      _seat));
    _room.clear();
    for (const std::string &room : split_names(node.param<std::string>("room"))) {
      const std::size_t dot = room.rfind('.');
      if (dot == std::string::npos || dot == 0 || dot + 1 == room.size())
        throw std::runtime_error(std::format(
            "{} room {}: a desk's room goes to a port of one of its nodes, as "
            "docking.area",
            _name,
            room));
      _room.push_back({.node = room.substr(0, dot), .key = room.substr(dot + 1)});
    }
    _tabs = &node.output<VP_VIEW::Items>(tabs_port);
    _tabs_named = false; // its tabs anew, for the buffer it has now
    _typed = nullptr;
    _desk_tabs.clear();
    if (connected(node.view(), _name, typed_port))
      _typed = &node.input<VP_VIEW::Typed>(typed_port);
    for (const VP::Connection &connection : node.view().connections) {
      const std::string_view port = connection.from.port;
      if (connection.from.node == _name && port.ends_with(tabs_suffix))
        _desk_tabs.push_back(
            {.desk = std::string(port.substr(0, port.size() - tabs_suffix.size())),
             .items = &node.output<VP_VIEW::Items>(port)});
    }
  }

  void cook(VP::Cook &frame) override {
    if (!std::exchange(_started, true)) {
      _start = frame.view("")->file.parent_path().filename().string();
      _session = frame.input().windowed();
      find(frame);
      // After a run that did not end by itself, the desks this start brings back leave
      // their safe params off: the start view's and those of the projects hosted so far,
      // or from the projects' file, but for a desk a replay brought back already.
      if (frame.crashed_before()) {
        if (!desk_for(""))
          _safe_views.emplace_back();
        for (const VP::Child &child : projects(*frame.view(""), _view))
          if (!desk_for(child.name))
            _safe_views.push_back(child.name);
      }
      host(frame);
    }
    _current.assign(frame.commands().current());
    check_kept(frame);
    come_and_go(frame);
    for (const std::string &line : std::exchange(_placing, {}))
      send(frame, line); // a refusal names itself in the log
    show_asked(frame);
    show(frame);
    run_pictureless(frame);
    if (std::exchange(_changed, false)) {
      gain(frame);
      check_chains(frame);
      keep(frame);
    }
    name_tabs();
  }

  void command(VP::Call &call) override {
    if (call.is(_view_tab))
      show_tab(call, call.arguments().front());
  }

  // The project of the project tab a number counts to, from 1 at the menubar's left, as
  // the tabs list them, or with 0 the start view, switched to as a press on the tab does,
  // which sends this line; refused naming the numbers there are tabs for. Its desk shows
  // alone: those beside it go back among the others first, each as a drag back would put
  // it, which leaves one already among them as it is, so a drag alone lays desks beside
  // each other, and a press into one there keeps them so. The keys go to its desk with
  // the switch, as the keys part hands on those that came after the press only at the
  // next frame, which shows the desk: a focus line from the cook that sees the switch
  // would come a frame after them.
  void show_tab(VP::Call &call, std::string_view word) const {
    const std::optional<std::size_t> named = VP::number_in<std::size_t>(word);
    if (!named)
      throw std::runtime_error(std::format(
          "view tab takes the number of a project tab, counted from 1 at the menubar's "
          "left, or 0 for the start view's: {} is none",
          word));
    const std::size_t number = *named;
    std::vector<const Desk *> tabs;
    for (const Desk &desk : _desks)
      if (project(desk))
        tabs.push_back(&desk);
    if (number != 0 && tabs.empty())
      throw std::runtime_error("the menubar shows no project tab, as no project is "
                               "hosted: view load <project> hosts one");
    if (number > tabs.size())
      throw std::runtime_error(
          tabs.size() == 1
              ? std::format("the menubar shows one project tab: view tab 1 shows it")
              : std::format(
                    "the menubar shows {} project tabs: view tab 1 to view tab {} "
                    "shows one",
                    tabs.size(),
                    tabs.size()));
    // The start view's desk is none before the first frame's cook, which brings it.
    const Desk *const shown = number == 0 ? desk_for("") : tabs[number - 1];
    const std::string seat = seat_of(*call.view(_view));
    for (const Desk &desk : _desks)
      call.commands().send(
          std::format("{}: panel move {}.{} {} middle", _view, _name, desk.name, seat));
    call.commands().send(number == 0 ? std::string(switch_line)
                                     : std::format("{} {}", switch_line, shown->view));
    if (shown)
      give_keys(*call.view(_view), call.commands(), *shown);
    call.reply(
        number == 0
            ? std::string("switched to the start view: lines go to it now")
            : std::format(
                  "switched to {}, the menubar's project tab {}: lines go to it now",
                  shown->view,
                  number));
  }

  // The projects the last run left hosted, from the start view's hosted.log, and the one
  // it showed: at the first frame, while the run hosts none and no desk came back from a
  // replay, as quit restart's, so a run whose lines host projects starts as they say;
  // only in a run with a window open, as a tool's or a script's starts from its lines. A
  // project whose manifest went is left out, as view add would host an empty view there,
  // and one hosted already; a line refused is named, and the rest go on. The lines laying
  // the desks out beside each other wait until the desks sit in their panel, which the
  // same frame's come and go seats.
  void host(VP::Cook &frame) {
    const std::filesystem::path folder = folder_of(frame, "");
    if (!_session || folder.empty() || !_desks.empty() ||
        !std::ranges::empty(projects(*frame.view(""), _view)))
      return;
    const std::string path = (folder / kept_folder / hosted_file).string();
    if (!listed_file(frame.files(), path))
      return;
    std::string text;
    try {
      text = frame.files().read(path);
    } catch (const std::runtime_error &failure) {
      frame.log(VP::Level::warn, failure.what());
      return;
    }
    // A project the last run's crash came from is not hosted, so the crash does not end
    // this run too: the one whose node the report names, or each of them where it names
    // none of a project's, as a crash in the engine or in a node of the start view may
    // come from any. Its line, said with it, hosts it again once its code is mended.
    const VP::CrashBefore *const crash = frame.crash_before();
    refused_at(text, [&](std::string_view line) {
      if (line.starts_with(placing))
        _placing.emplace_back(line);
      else if (const std::string_view from = hosted_by(line);
               crash && !from.empty() && (crash->view.empty() || crash->view == from))
        frame.log(VP::Level::error,
                  crash->view.empty()
                      ? std::format("{} is left out, as the last run crashed and its "
                                    "report names no project: {} brings it back",
                                    from,
                                    line)
                      : std::format("{} is left out, as the last run crashed in its node "
                                    "{}: {} brings it back, once {} is mended",
                                    from,
                                    crash->node,
                                    line,
                                    crash->node));
      else if (const std::string why = left_out(frame, line); !why.empty())
        frame.log(VP::Level::info,
                  std::format("{}: {} is left out: {}", path, line, why));
      else if (frame.commands().send(line).empty())
        frame.log(
            VP::Level::warn,
            std::format("{}: {} was refused, so the run starts without it", path, line));
      else if (const std::string_view added = hosted_by(line);
               !added.empty() && frame.crashed_before())
        _safe_views.emplace_back(added);
      return true;
    });
  }

  // The desks a replay of the log added, as a restart's, each for the view the first
  // param its view param names that the desk holds says, : for the start view; each
  // leaves out the kinds of panel it closed before the run ended.
  void find(VP::Cook &frame) {
    const VP::View &own = *frame.view(_view);
    const std::size_t known = _desks.size();
    for (const VP::Node &node : own.nodes) {
      const std::string_view name = node.name;
      if (!VP::within(name, _name) || name.size() == _name.size() ||
          name.substr(_name.size() + 1).find('.') != std::string_view::npos ||
          desk_named(name.substr(_name.size() + 1)))
        continue;
      std::string_view view;
      for (const Record &record : _records) {
        const VP::Node *const held = own.node(std::format("{}.{}", name, record.node));
        if (held && !(view = param_value(*held, record.key)).empty())
          break;
      }
      if (view.empty())
        continue;
      const std::string kept = view == start_project ? std::string() : std::string(view);
      const std::filesystem::path folder = folder_of(frame, kept);
      _desks.push_back({.name = std::string(name.substr(_name.size() + 1)),
                        .view = kept,
                        .folder = folder,
                        .saved = read_kept(frame, folder)});
    }
    for (Desk &desk : std::span(_desks).subspan(known))
      leave_out(frame, desk);
  }

  // A desk a replay brought back holds the kinds of panel its panels node names, as
  // panel close left it before the run ended, and lets the others go.
  void leave_out(VP::Cook &frame, Desk &desk) {
    desk.held = held_now(*frame.view(_view), desk.name);
    let_go(frame, desk);
  }

  // Each kind of panel the desk does not hold goes: the nodes the kind's file adds, and
  // the parts of lines needing it wait for it, each once, as the desk's file kept them,
  // or as its files have them while those changed since, so the kind comes back as a desk
  // brings one (send_waiting). A close lets go at once, as a replay of it does, so a
  // run, its restart and its replay hold one graph (V08). Each chain closes over what
  // goes, as over a desk that goes, so no member before it becomes a second head.
  void let_go(VP::Cook &frame, Desk &desk) {
    const std::vector<std::string> kinds = kinds_of(frame, desk.view);
    if (kinds.empty() || desk.held.empty() || holds_all(desk.held, kinds))
      return;
    const VP::View &own = *frame.view(_view);
    const std::vector<Member> members = members_of(frame, desk.view, kinds);
    wait(frame, desk, members, [&](const Part &part) {
      return std::ranges::find(desk.waiting, part.line, &Part::line) ==
             desk.waiting.end();
    });
    const std::string_view mark = desk.view.empty() ? start_project : desk.view;
    std::vector<std::string> going;
    for (const Member &member : members)
      if (std::ranges::find(desk.held, member.kind) == desk.held.end())
        if (std::string node = marked(member.node, desk.name, mark); own.node(node))
          going.push_back(std::move(node));
    const std::vector<std::string> closing = closing_chains(own, going, desk.name);
    for (const std::string &node : going)
      send(frame, std::format("node remove keep {}", node));
    for (const std::string &line : closing)
      send(frame, line);
  }

  // The parts of the desk's lines needing a kind it does not hold wait for it, those keep
  // picks, as the desk's file kept them, or as its files have them while those changed
  // since. All that wait stay in the order those lines come in, whichever kind went
  // first, as a desk laid anew runs them: a line joining two kinds, as the tree reading
  // the editors, then goes after the lines adding the nodes of both, where sent in the
  // order the kinds went it named a node not there yet, and was refused.
  template <class Keep>
  void wait(VP::Cook &frame,
            Desk &desk,
            std::span<const Member> members,
            const Keep &keep) const {
    std::vector<std::string> order;
    const auto lines = [&](std::string_view text) {
      refused_at(text, [&](std::string_view line) {
        for (Part &part : parts_of(line, members)) {
          order.push_back(part.line);
          if (!holds_all(desk.held, part.needs) && keep(part))
            desk.waiting.push_back(std::move(part));
        }
        return true;
      });
    };
    if (!desk.saved.empty() && kept_for(desk.saved) == fingerprint_of(frame, desk.view))
      lines(desk.saved);
    else
      each_file(desk.view,
                [&](const Lines &file) { lines(frame.files().text(file.file)); });
    std::ranges::stable_sort(desk.waiting, {}, [&](const Part &part) {
      return std::ranges::find(order, part.line) - order.begin();
    });
  }

  // Whether the nodes the file of a kind adds, as marked for the desk, are all in the
  // view, or, with there false, none of them, as undo takes back the lines a panel came
  // back by and redo brings them back; false for a kind that adds none.
  bool nodes_of(const VP::View &own,
                const Desk &desk,
                std::span<const Member> members,
                std::string_view kind,
                bool there) const {
    const std::string_view mark = desk.view.empty() ? start_project : desk.view;
    bool any = false;
    for (const Member &member : members)
      if (member.kind == kind) {
        any = true;
        if ((own.node(marked(member.node, desk.name, mark)) != nullptr) != there)
          return false;
      }
    return any;
  }

  // The parts of lines waiting for a kind of panel each desk's panels node names again,
  // as a param set added it back, are sent (send_waiting); then its nodes and what draws
  // over them are listed as a desk comes, and each member of a chain coming joins it. A
  // kind let go of goes, as panel close or undo of an add let it go (let_go).
  void gain(VP::Cook &frame) {
    for (std::size_t at = 0; at < _desks.size(); ++at) {
      Desk &desk = _desks[at];
      std::vector<std::string> held = held_now(*frame.view(_view), desk.name);
      const bool gained = !holds_all(desk.held, held);
      const bool lost = !holds_all(held, desk.held);
      if (gained)
        refill(frame, desk, held);
      desk.held = std::move(held);
      if (lost)
        let_go(frame, desk);
      if (!gained || !send_waiting(frame, desk))
        continue;
      // Before the desk after it, so the desks stay listed as they came, which a restart
      // finds them by, and the tabs keep their order.
      const std::string node = std::format("{}.{}", _name, desk.name);
      send(frame,
           std::format("node move {} {}",
                       node,
                       at + 1 < _desks.size()
                           ? std::format("{}.{}", _name, _desks[at + 1].name)
                           : _before));
      for (const std::string &last : _last)
        send(frame, std::format("node move {}.{} {}", node, last, _before));
      join(frame, desk);
    }
  }

  // Each part waiting whose kinds the desk holds now, as marked for it, but for those
  // whose kinds came back with their nodes, as redo brings back what they sent; whether
  // any was sent. A part refused is named in the log. Which go is read off the view
  // before the first is sent, as each line sent replaces it (Cook::view), as let_go does.
  bool send_waiting(VP::Cook &frame, Desk &desk) {
    const std::string_view mark = desk.view.empty() ? start_project : desk.view;
    const std::vector<Member> members =
        members_of(frame, desk.view, kinds_of(frame, desk.view));
    const VP::View &own = *frame.view(_view);
    std::vector<Part> still;
    std::vector<std::string> going;
    for (Part &part : desk.waiting)
      if (!holds_all(desk.held, part.needs))
        still.push_back(std::move(part));
      else if (!std::ranges::all_of(part.needs, [&](const std::string &kind) {
                 return nodes_of(own, desk, members, kind, true);
               }))
        going.push_back(std::move(part.line));
    desk.waiting = std::move(still);
    for (const std::string &line : going)
      if (place_taken(*frame.view(_view), marked(line, desk.name, mark)))
        continue; // the docking part finds the panel another as it shows it
      else if (send(frame, marked(line, desk.name, mark)).empty())
        frame.log(VP::Level::warn,
                  std::format(
                      "desk {}: {} was refused as its panel came back", desk.name, line));
    return !going.empty();
  }

  // A kind named again whose lines waiting lack a node its file adds waits as the desk's
  // files have it, so it comes back whole: its first panel closed while a copy stayed, so
  // the desk's file, kept since, held the copy alone, which its close took. The nodes are
  // added first then, as a line kept and one of the files may join them in any order.
  void refill(VP::Cook &frame, Desk &desk, std::span<const std::string> held) const {
    const std::vector<Member> members =
        members_of(frame, desk.view, kinds_of(frame, desk.view));
    const VP::View &own = *frame.view(_view);
    const std::string_view mark = desk.view.empty() ? start_project : desk.view;
    const auto there = [&](std::string_view node) {
      return own.node(marked(node, desk.name, mark)) != nullptr;
    };
    std::vector<std::string> lacking;
    for (const Member &member : members)
      if (std::ranges::find(held, member.kind) != held.end() &&
          std::ranges::find(desk.held, member.kind) == desk.held.end() &&
          !there(member.node) &&
          std::ranges::none_of(desk.waiting, [&](const Part &part) {
            return added_by(part.line) == member.node;
          }))
        lacking.push_back(member.kind);
    if (lacking.empty())
      return;
    const auto lacks = [&](const Part &part) {
      return std::ranges::any_of(part.needs, [&](const std::string &kind) {
        return std::ranges::find(lacking, kind) != lacking.end();
      });
    };
    std::erase_if(desk.waiting, lacks);
    each_file(desk.view, [&](const Lines &file) {
      refused_at(frame.files().text(file.file), [&](std::string_view line) {
        for (Part &part : parts_of(line, members))
          if (const std::string_view node = added_by(part.line);
              lacks(part) && (node.empty() || !there(node)))
            desk.waiting.push_back(std::move(part));
        return true;
      });
    });
    std::ranges::stable_partition(
        desk.waiting, [](const Part &part) { return !added_by(part.line).empty(); });
  }

  // Whether a line seats a panel in a dock's half that another panel took while its kind
  // was gone, or in a dock that went, which would be refused (F-380).
  static bool place_taken(const VP::View &own, std::string_view line) {
    const std::vector<std::string_view> words = VP::words_in(line);
    if (words.size() != 4 || words[0] != "connect" || !words[3].ends_with(panel_seat))
      return false;
    const std::string_view split = VP::port_node(words[2]);
    const std::string_view dock = split.substr(0, split.rfind('.'));
    return !own.node(dock) ||
           std::ranges::any_of(own.connections, [&](const VP::Connection &each) {
             return each.name != words[1] && each.from.text() == words[2];
           });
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
    // A desk lines built since the first frame, as a log read in parts brings, is taken
    // as it is, not added again (V08).
    find(frame);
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

  // Where a desk joins the others: the panel the seat param names while the view holds
  // it, else the start view's desk, whose panel the docking finds, as a move of that desk
  // into another's panel empties the seat and the docking takes it away.
  std::string seat_of(const VP::View &own) const {
    const Desk *const start = desk_for("");
    if (!start || own.node(_seat))
      return _seat;
    return std::format("{}.{}", _name, start->name);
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
  // graph, editor, terminal, tree and pane go on as that view's; one only equal to the
  // view's name, as the sticky word ai of a project named ai, stays. A param of a node
  // inside a recipe's, as text.project, is set on that node, as param set takes it.
  void carry(VP::Cook &frame, Desk &desk, const std::string &view) {
    const std::string node = std::format("{}.{}", _name, desk.name);
    const std::vector<Viewed> viewed = viewed_of(frame, desk.view);
    std::vector<std::string> lines;
    for (const VP::Node &each : frame.view(_view)->nodes)
      if (VP::within(each.name, node))
        for (const VP::Param &param : each.params) {
          if (param.value != desk.view ||
              !is_viewed(viewed,
                         std::format("{}.{}{}",
                                     _name,
                                     desk_mark,
                                     std::string_view(each.name).substr(node.size())),
                         param.key))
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
  // in a run with a window open, while the files read as they did then; else from the
  // files, the log saying why; either way without the kinds of panel the file left out.
  // Then it joins the chains and takes its seat. Returns whether it came.
  bool add(VP::Cook &frame, const std::string &view) {
    const std::string desk = free_desk(*frame.view(_view), view.empty() ? _start : view);
    std::optional<Desk> laid = lay_desk(frame, view, desk, _session);
    if (!laid)
      return false;
    _desks.push_back(std::move(*laid));
    if (!view.empty())
      join(frame, _desks.back());
    seat(frame, desk);
    hide_pictureless(frame, _desks.back());
    return true;
  }

  // Laid from its files, a desk shows the panel its picture param names hidden while it
  // has no picture, as its x leaves it; from its desk.log, as the person left it.
  void hide_pictureless(VP::Cook &frame, const Desk &desk) {
    if (!desk.checking && !_picture.empty() && pictureless(frame, desk.view))
      send(frame, std::format("panel hide {}.{}.{}", _name, desk.name, _picture));
  }

  // A line of view show asks to see an image where the view's picture shows, so the panel
  // its picture param names comes back where the desk hid it or let it go, as open brings
  // back the panel it goes to. Each such line does, so one typed again after the person
  // hid the panel does too; what a restart or a replay brought back asks for nothing.
  void show_asked(VP::Cook &frame) {
    for (Desk &desk : _desks) {
      const std::uint64_t asks = frame.image_asks(desk.view);
      if (std::exchange(desk.asks, asks).value_or(asks) < asks && !_picture.empty())
        send(frame, std::format("panel show {}.{}.{}", _name, desk.name, _picture));
    }
  }

  // Whether a desk for the view has no picture for the panel its picture param names: it
  // is the GUI's own, which no pane shows inside itself, or its view draws nothing into
  // the window, the start view by its own nodes, as the projects it hosts have desks of
  // their own, and a project by its own or a view it hosts, as the window shows those.
  bool pictureless(VP::Cook &frame, std::string_view view) const {
    if (view == _view)
      return true;
    if (view.empty()) {
      const VP::View *const start = frame.unfolded(view);
      return start && !VP::draws_into_window(*start);
    }
    return !draws(frame, view);
  }

  // A project that draws nothing has no picture for a panel to show, so nothing would
  // keep it from resting, and a first compute of a person's would never run with no word
  // why. The desk shown asks after it each frame, as a graph's box does of an image, so
  // it runs as it does where the cli alone hosts it (RV10); one no desk shows rests.
  void run_pictureless(VP::Cook &frame) {
    const Desk *const shown = desk_named(_shown);
    if (shown && !shown->view.empty() && pictureless(frame, shown->view))
      frame.preview(shown->view, {});
  }

  // Whether the view, or a view it hosts, draws into the window.
  static bool draws(VP::Cook &frame, std::string_view name) {
    const VP::View *const view = frame.unfolded(name);
    return view && (VP::draws_into_window(*view) ||
                    std::ranges::any_of(view->children, [&](const VP::Child &child) {
                      return draws(frame, child.name);
                    }));
  }

  // A desk of the name given for a view, laid and listed as add says, from its kept file
  // only if that is to be read, and else without the kinds of panel the kept text given
  // left out; none if a line of its files was refused.
  std::optional<Desk> lay_desk(VP::Cook &frame,
                               const std::string &view,
                               const std::string &desk,
                               bool read,
                               std::string_view left = {}) {
    const std::string node = std::format("{}.{}", _name, desk);
    const std::string_view mark = view.empty() ? start_project : std::string_view(view);
    const std::filesystem::path folder = folder_of(frame, view);
    std::string kept = read ? read_kept(frame, folder) : std::string();
    std::string laid = fingerprint_of(frame, view);
    const bool current = !kept.empty() && kept_for(kept) == laid;
    // One holding no line of the desk, as a run wrote it while its view held none, would
    // bring back no node to seat.
    const bool fresh = current && holds_line(kept);
    if (!kept.empty() && !current)
      frame.log(VP::Level::info,
                std::format("{} was kept before the files of lines desk {} comes from "
                            "changed, so it comes as they have it, and is kept so",
                            (folder / kept_folder / desk_file).string(),
                            desk));
    else if (current && !fresh)
      frame.log(VP::Level::info,
                std::format("{} holds no line of desk {}, so it comes as its files have "
                            "it, and is kept so",
                            (folder / kept_folder / desk_file).string(),
                            desk));
    const std::vector<std::string> kinds = kinds_of(frame, view);
    Laying laying{.members = members_of(frame, view, kinds),
                  .held = held_of(kinds, read ? std::string_view(kept) : left)};
    const bool safe = std::erase(_safe_views, view) > 0;
    const bool from_kept =
        fresh && lay_kept(frame, node, desk, mark, kept, folder, laying, safe);
    if (!from_kept) {
      laying.waiting.clear();
      if (!lay_files(frame, node, desk, mark, view, laying))
        return std::nullopt;
    } else
      name_copies(frame, node, desk, mark, view);
    if (!kinds.empty() && held_now(*frame.view(_view), desk) != laying.held)
      send(frame,
           std::format("param set {}.{} {} {}",
                       node,
                       _panels,
                       panels_param,
                       joined_names(laying.held)));
    send(frame, std::format("node move {} {}", node, _before));
    for (const std::string &last : _last)
      send(frame, std::format("node move {}.{} {}", node, last, _before));
    return Desk{.name = desk,
                .view = view,
                .folder = folder,
                .saved = std::move(kept),
                .laid = std::move(laid),
                .held = std::move(laying.held),
                .waiting = std::move(laying.waiting),
                .checking = from_kept};
  }

  // A desk takes its place in the panel its seat param names, as a panel of the desks'
  // kind dropped into its middle: in a panel of its own, with no strip, its room going to
  // the ports its room param names and its tab from the port named for it, which panel
  // move merges there. The lines go in one frame, so that panel never binds. Its place is
  // the layout's, not the desk's, so its desk.log keeps none of this.
  void seat(VP::Cook &frame, const std::string &desk) {
    const VP::View &own = *frame.view(_view);
    const std::string seat = seat_of(own);
    const std::string_view kind =
        std::string_view(_seat).substr(0, _seat.size() - panel_suffix.size());
    std::string panel;
    for (int number = 2; panel.empty() || own.node(panel); ++number)
      panel = std::format("{}{}{}", kind, number, panel_suffix);
    std::string room = std::format("connect {}.room {}.bar.rest", desk, panel);
    for (const Record &to : _room)
      room += std::format(" {}.{}.{}.{}", _name, desk, to.node, to.key);
    for (const std::string &line :
         {std::format("node add {} recipe=panel param=bar.size=0", panel),
          room,
          std::format("connect {}.tabs {}.{}{} {}.tabs.items",
                      desk,
                      _name,
                      desk,
                      tabs_suffix,
                      panel)})
      if (send(frame, line).empty())
        frame.log(VP::Level::warn,
                  std::format(
                      "desk {} takes no place in {}: {} was refused", desk, seat, line));
    // It answers nothing as it works, as a drag sends it (RV10).
    send(frame, std::format("panel move {} {} middle", panel, seat));
  }

  // A line of a desk's, as its parts: each needing only kinds of panel the desk comes
  // with is sent, marked for it, and each needing another waits for it; whether each sent
  // answered.
  bool lay(VP::Cook &frame,
           std::string_view line,
           std::string_view desk,
           std::string_view mark,
           Laying &laying) const {
    for (Part &part : parts_of(line, laying.members))
      if (!holds_all(laying.held, part.needs))
        laying.waiting.push_back(std::move(part));
      else if (send(frame, marked(part.line, desk, mark)).empty())
        return false;
    return true;
  }

  // A desk from the lines of its files, in order; the first refused takes it away again,
  // with all it added, naming the file and the line (A02).
  bool lay_files(VP::Cook &frame,
                 const std::string &node,
                 const std::string &desk,
                 std::string_view mark,
                 std::string_view view,
                 Laying &laying) {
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
        if (text.empty() && !listed_file(frame.files(), file.path))
          return refused(std::format("{} names no file {}", _name, file.path));
        if (const std::size_t number = refused_at(text, [&](std::string_view line) {
              return lay(frame, line, desk, mark, laying);
            }))
          return refused(std::format("{}:{} was refused", file.name, number));
      }
    return true;
  }

  // A desk its kept file brought back that left a node of it in error once bound, as a
  // copy whose room the file lost, comes as its files have it instead, as one a line of
  // its file refused does (A02), so a file a fault wrote cannot spoil every start. Each
  // is checked once, a frame after its lines, when their nodes bound; it comes again in
  // its place (relay), and its next keep writes the file anew.
  void check_kept(VP::Cook &frame) {
    const auto laid = std::ranges::find_if(_desks, &Desk::checking);
    if (laid == _desks.end())
      return;
    laid->checking = false;
    const std::string inside = std::format("{}.{}.", _name, laid->name);
    const std::span<const VP::Cost> costs = frame.costs(_view);
    const auto failing = std::ranges::find_if(costs, [&](const VP::Cost &cost) {
      return cost.node.starts_with(inside) && !cost.problem.empty() && !cost.waits &&
             !cost.warns;
    });
    if (failing == costs.end())
      return;
    frame.log(VP::Level::warn,
              std::format("{} left {} in error, so desk {} comes as its files have it",
                          (laid->folder / kept_folder / desk_file).string(),
                          failing->node,
                          laid->name));
    relay(frame, *laid);
  }

  // A desk from the lines its file kept, safe without the params its safe param names;
  // a line refused takes it away again, naming the file and the line, so it comes from
  // its files.
  bool lay_kept(VP::Cook &frame,
                const std::string &node,
                const std::string &desk,
                std::string_view mark,
                std::string_view kept,
                const std::filesystem::path &folder,
                Laying &laying,
                bool safe) {
    const auto sent = [&](std::string_view line) { return !send(frame, line).empty(); };
    if (!sent(std::format("node add {}", node)))
      return false;
    std::vector<const Record *> left;
    const std::size_t number = refused_at(kept, [&](std::string_view line) {
      const std::string stays = without_left(line, safe, left);
      return stays.empty() || lay(frame, stays, desk, mark, laying);
    });
    if (number == 0) {
      if (!left.empty())
        frame.log(VP::Level::info,
                  std::format("desk {} comes back without {}, as the last run did not "
                              "end by itself",
                              desk,
                              names_of(left)));
      return true;
    }
    frame.log(VP::Level::warn,
              std::format("{}:{} was refused, so desk {} comes as its files have it",
                          (folder / kept_folder / desk_file).string(),
                          number,
                          desk));
    sent(std::format("node remove keep {}", node));
    return false;
  }

  // The nodes of a desk its kept file added and none of its files add, as the copies a
  // split added and the docks seating them, named in the copies param of the node its
  // panels param names, the docking part, which takes them as copies again, as it did
  // before the run ended, so their x closes them rather than hiding them.
  void name_copies(VP::Cook &frame,
                   const std::string &node,
                   std::string_view desk,
                   std::string_view mark,
                   std::string_view view) const {
    if (_panels.empty())
      return;
    std::vector<Member> own;
    each_file(view, [&](const Lines &file) {
      add_members(own, file.name, frame.files().text(file.file));
    });
    const std::string inside = node + ".";
    std::string copies;
    for (const VP::Node &each : frame.view(_view)->nodes) {
      const std::string_view name =
          std::string_view(each.name).substr(std::min(inside.size(), each.name.size()));
      if (each.name.starts_with(inside) && name.find('.') == std::string_view::npos &&
          std::ranges::none_of(own, [&](const Member &member) {
            return marked(member.node, desk, mark) == each.name;
          }))
        copies.append(copies.empty() ? "" : ",").append(name);
    }
    if (!copies.empty())
      send(frame,
           std::format("param set {}.{} {} {}", node, _panels, copies_param, copies));
  }

  // A param naming params of a desk's nodes that a desk coming back from its file leaves
  // off, each a node of the desk, then its key, as graph.graph.previews; none unset.
  std::vector<Record>
  left_off(VP::Bind &node, std::string_view param, std::string_view when) const {
    std::vector<Record> records;
    if (node.sets(param))
      for (const std::string &each : split_names(node.param<std::string>(param))) {
        const std::size_t dot = each.find('.');
        if (dot == std::string::npos || dot == 0 || dot + 1 == each.size())
          throw std::runtime_error(std::format(
              "{} {} {}: a param a desk leaves off {} is a node of the desk, then its "
              "key, as graph.graph.previews",
              _name,
              param,
              each,
              when));
        records.push_back({.node = each.substr(0, dot), .key = each.substr(dot + 1)});
      }
    return records;
  }

  // A line of a desk's file without the params the fresh param names, and the safe
  // param's too when safe, each a word of the node add of that node of the desk or of a
  // copy a split numbered, as graph2, as param=graph.previews=tone.picture, and none of a
  // line setting one, as kept_text writes one holding a blank; left gains each safe one
  // that went.
  std::string without_left(std::string_view line,
                           bool safe,
                           std::vector<const Record *> &left) const {
    constexpr std::string_view param = "param=";
    const std::string inside = std::format("{}.{}.", _name, desk_mark);
    const std::vector<std::string_view> words = VP::words_in(line);
    const bool adds = words.size() > 2 && words[0] == "node" && words[1] == "add";
    const bool sets = words.size() == 5 && words[0] == "param" && words[1] == "set";
    if ((!adds && !sets) || !words[2].starts_with(inside))
      return std::string(line);
    // Whether a param of a node of the desk, by its name there, is left off.
    const auto goes = [&](std::string_view node, std::string_view key) {
      const auto named = [&](const Record &each) {
        const std::string_view number =
            node.substr(std::min(each.node.size(), node.size()));
        return node.starts_with(each.node) && key == each.key &&
               number.find_first_not_of("0123456789") == std::string_view::npos;
      };
      if (std::ranges::any_of(_fresh, named))
        return true;
      const auto off = std::ranges::find_if(_safe, named);
      if (!safe || off == _safe.end())
        return false;
      if (std::ranges::find(left, &*off) == left.end())
        left.push_back(&*off);
      return true;
    };
    const std::string_view node = words[2].substr(inside.size());
    if (sets) {
      const std::size_t dot = std::min(node.find('.'), node.size());
      const std::string key =
          std::format("{}.{}", node.substr(std::min(dot + 1, node.size())), words[3]);
      return goes(node.substr(0, dot), dot == node.size() ? words[3] : key)
                 ? std::string()
                 : std::string(line);
    }
    std::string kept;
    for (const std::string_view word : words) {
      const std::size_t equals = word.find('=', param.size());
      if (word.starts_with(param) && equals != std::string_view::npos &&
          goes(node, word.substr(param.size(), equals - param.size())))
        continue;
      kept.append(kept.empty() ? "" : " ").append(word);
    }
    return kept;
  }

  // Params of a desk's nodes as the safe param names them, for the log.
  static std::string names_of(std::span<const Record *const> records) {
    std::string names;
    for (const Record *const record : records)
      names.append(names.empty() ? "" : ", ")
          .append(record->node)
          .append(".")
          .append(record->key);
    return names;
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
    each_file(view, [&](const Lines &file) {
      add(file.name);
      add(frame.files().text(file.file));
    });
    return std::format("{:016x}", hash);
  }

  // Each desk's file, once an edit rebuilt the view, written where the desk changed, so
  // a run started anew brings it back as it was left, the parts of lines waiting for a
  // kind of panel it left out after its own, and the projects' file, where they, the
  // desk shown or the desks beside each other changed, as the docking seating them
  // answers panel lines; a file that cannot be written is named once. A run with no
  // window open keeps none, so a tool's or a script's leaves a person's as they were.
  // While the view holds a desk no more, as a manifest read again leaves it when no
  // lines carry the view as it ran, none is written: from what the view holds then, the
  // files would bring nothing of it back at the next start.
  void keep(VP::Cook &frame) {
    if (!_session)
      return;
    const VP::View &own = *frame.view(_view);
    if (std::ranges::any_of(_desks, [&](const Desk &desk) {
          return !own.node(std::format("{}.{}", _name, desk.name));
        }))
      return;
    if (const std::filesystem::path start = folder_of(frame, ""); !start.empty()) {
      const Desk *const shown = desk_named(_shown);
      std::string text = hosted_text(projects(*frame.view(""), _view),
                                     shown && !shown->view.empty() ? shown->view : "");
      if (!_seat.empty())
        refused_at(send(frame, std::format("panel lines {}", seat_of(own))),
                   [&](std::string_view line) {
                     if (line.starts_with(placing))
                       text.append(line).append(1, '\n');
                     return true;
                   });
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
    std::vector<std::string> stale;
    for (Desk &desk : _desks) {
      if (desk.folder.empty())
        continue;
      const std::string node = std::format("{}.{}", _name, desk.name);
      const std::vector<Viewed> viewed = viewed_of(frame, desk.view);
      const Marks marks{.desks = _name,
                        .node = node,
                        .desk = desk.name,
                        .view = desk.view.empty() ? start_project : desk.view,
                        .viewed = viewed};
      std::vector<std::string> placed;
      for (const Record &room : _room)
        placed.push_back(std::format("{}.{}.{}", node, room.node, room.key));
      const auto under = [&](std::string_view print) {
        std::string text = kept_text(own, marks, _leave_recipes, placed, print);
        if (!desk.waiting.empty())
          text.append(waiting_head);
        for (const Part &part : desk.waiting)
          text.append(part.line).append(1, '\n');
        return text;
      };
      // A desk a replay brought back another run laid: from the files its kept file
      // names where that file holds this very desk, as a restart's does; else, as a
      // log's, from the files as they are.
      if (desk.laid.empty()) {
        const std::string kept(kept_for(desk.saved));
        const std::string now = fingerprint_of(frame, desk.view);
        // A panel left out waits by the files as they are now, so its lines say nothing.
        const bool same = !kept.empty() && shape_of(under(kept)) == shape_of(desk.saved);
        desk.laid = same ? kept : now;
        // The run before laid this very desk from files that changed since, and a
        // restart carried it as it ran: with the old lines' wiring, which the parts as
        // they are now may not fit. It comes as the files have it, as a start lays it.
        if (same && kept != now) {
          stale.push_back(desk.name);
          continue;
        }
      }
      std::string text = under(desk.laid);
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
    for (const std::string &name : stale)
      if (const auto desk = std::ranges::find(_desks, name, &Desk::name);
          desk != _desks.end()) {
        frame.log(VP::Level::info,
                  std::format("desk {} was laid before the files of lines it comes from "
                              "changed, so it comes as they have it, and is kept so",
                              name));
        relay(frame, *desk);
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

  // Each member of a desk of a chain its chains param names joins that chain once, at the
  // front, handing the chain on to the member first so far; the start view's desk's, as
  // a kind of panel it left out comes back, at the end, the member last so far handing
  // it on, so that desk keeps the last of each, which answers the chain's commands (C02).
  // A desk may hold several members of a chain, as a copy its file kept before its last:
  // the desk's first takes the chain, and its last hands it on, so the desk is joined
  // once either reaches another desk, not by a before inside it.
  void join(VP::Cook &frame, const Desk &desk) {
    for (const Chain &chain : _chains) {
      const VP::View &own = *frame.view(_view);
      const std::string member = member_of(own, desk.name, chain);
      const std::string first =
          chain_first_within(own, member, std::format("{}.{}", _name, desk.name));
      if (!holds_member(own, member) || hands_on(own, member, chain.port) ||
          !chain_previous(own, first).empty())
        continue;
      const std::vector<std::string> members = chain_of(own, chain, desk.name);
      if (members.empty())
        continue;
      const std::string &from = desk.view.empty() ? members.back() : member;
      const std::string_view from_desk = std::string_view(from).substr(_name.size() + 1);
      send(frame,
           chain_joining(own,
                         from,
                         chain.port,
                         desk.view.empty() ? first : members.front(),
                         std::format("{}.{}",
                                     from_desk.substr(0, from_desk.find('.')),
                                     chain.port)));
    }
  }

  // Whether a member hands its chain on, its port reaching another desk's member's
  // before; the last handing it on past the desks, as to the docking seating them, is
  // still the last of theirs.
  bool
  hands_on(const VP::View &own, std::string_view member, std::string_view port) const {
    const std::string next = chain_next(own, member, port);
    return !next.empty() && VP::within(next, _name);
  }

  // A desk whose project closed goes, with all it holds. A desk beside goes back among
  // the others first, so the panel and the dock it had there go, as a drag back would
  // take them; one among them stays. Its tab's connection stays: the docking folds the
  // stack it sat in, whose half its room no longer reaches, and the connection goes with
  // the stack, its only reader. Taken first, the stack would bind once reading no tabs.
  void remove(VP::Cook &frame, const std::string &desk) {
    const VP::View &own = *frame.view(_view);
    const std::string node = std::format("{}.{}", _name, desk);
    const std::vector<std::string> closing =
        closing_chains(own, std::span(&node, 1), desk);
    send(frame, std::format("panel move {} {} middle", node, seat_of(own)));
    send(frame, std::format("node remove keep {}", node));
    for (const std::string &line : closing)
      send(frame, line);
    std::erase_if(_desks, [&](const Desk &gone) { return gone.name == desk; });
  }

  // A desk comes again as its files have it, in its place: its nodes go, each chain
  // closing over them, and its files lay it anew under its name, in the same frame, so
  // the panel it sits in, its tab from this node and its place among the desks stay, and
  // no stack it sits in folds. The connection giving it its room, which loses its ends
  // with the nodes, reaches the new ones under its name and from its source, and the
  // desk joins each chain again, the start view's desk's at its end, as join puts it.
  // It comes as a start lays it from its files: without the kinds of panel the person
  // closed, as its kept text has them, and its picture's panel hidden while it has none.
  // Refused a line of its files, it goes, as at its add, and the stack it sat in folds.
  void relay(VP::Cook &frame, Desk &desk) {
    const VP::View &own = *frame.view(_view);
    const std::string node = std::format("{}.{}", _name, desk.name);
    std::string room;
    if (!_room.empty())
      if (const VP::Connection *const in = connection_into(
              own, std::format("{}.{}", node, _room.front().node), _room.front().key)) {
        room = std::format("connect {} {}", in->name, in->from.text());
        for (const Record &to : _room)
          room += std::format(" {}.{}.{}", node, to.node, to.key);
      }
    const std::vector<std::string> closing =
        closing_chains(own, std::span(&node, 1), desk.name);
    send(frame, std::format("node remove keep {}", node));
    for (const std::string &line : closing)
      send(frame, line);
    std::optional<Desk> anew = lay_desk(frame, desk.view, desk.name, false, desk.saved);
    if (!anew) {
      const std::string gone = desk.name;
      _refused.push_back(desk.view);
      std::erase_if(_desks, [&](const Desk &each) { return each.name == gone; });
      return;
    }
    if (!room.empty())
      send(frame, room);
    desk = std::move(*anew);
    join(frame, desk);
    hide_pictureless(frame, desk);
  }

  // The lines by which each chain closes over the members within the nodes going, a
  // desk's or a kind's, the member before them handing the chain on to the one after
  // (Chains.h).
  std::vector<std::string> closing_chains(const VP::View &own,
                                          std::span<const std::string> going,
                                          std::string_view desk) const {
    const std::string node = std::format("{}.{}", _name, desk);
    const auto beside = [&](std::string_view member) { return VP::within(member, node); };
    std::vector<std::string> closing;
    for (const Chain &chain : _chains)
      for (std::string &line :
           chain_closing(own, chain_of(own, chain), chain.port, going, beside))
        closing.push_back(std::move(line));
    return closing;
  }

  // Each chain has one head, the member whose port reaches no before, which registers the
  // chain's commands: with two, both register them, one is refused, and a node stays in
  // error. So once an edit rebuilt the view, every desk's member of each chain and every
  // member inside a desk, as a copy a split added, is walked to its head, and a chain
  // with more than one is named in the log with its heads, once for each set of them: a
  // warning, as an error each frame would take the window out of perform mode (A02).
  void check_chains(VP::Cook &frame) {
    const VP::View &own = *frame.view(_view);
    _heads.resize(_chains.size());
    for (std::size_t at = 0; at < _chains.size(); ++at) {
      const Chain &chain = _chains[at];
      std::vector<std::string> members;
      for (const Desk &desk : _desks)
        if (std::string member = member_of(own, desk.name, chain);
            holds_member(own, member))
          members.push_back(std::move(member));
      for (const VP::Connection &each : own.connections)
        if (each.from.port == chain.port && VP::within(each.from.node, _name))
          members.push_back(each.from.node);
      const std::vector<std::string> heads = chain_heads(own, members, chain.port);
      std::string named = heads.size() > 1 ? VP::joined(heads) : std::string();
      if (named == _heads[at])
        continue;
      _heads[at] = std::move(named);
      if (!_heads[at].empty())
        frame.log(VP::Level::warn,
                  std::format("the desks' chain {}:{} has {} heads, {}, so its commands "
                              "register twice: each member but the last hands it on to "
                              "the next one's before",
                              chain.member,
                              chain.port,
                              heads.size(),
                              _heads[at]));
    }
  }

  // The members of a chain, the first first: the last, the start view's desk's, else, as
  // that desk left its kind of panel out, one handing the chain on to none, and the ones
  // before it, each the one its before reaches from; none while no desk holds one. The
  // members of the desk joining, if given, are none of them.
  std::vector<std::string> chain_of(const VP::View &own,
                                    const Chain &chain,
                                    std::string_view joining = {}) const {
    std::string last;
    for (const Desk &desk : _desks) {
      std::string member = member_of(own, desk.name, chain);
      if (desk.name == joining || !holds_member(own, member) ||
          hands_on(own, member, chain.port))
        continue;
      if (last.empty() || desk.view.empty())
        last = std::move(member);
      if (desk.view.empty())
        break;
    }
    return last.empty() ? std::vector<std::string>() : chain_to(own, std::move(last));
  }

  // A desk's member of a chain, its last: from the one its lines name, the last within
  // the desk it hands the chain on to, as a copy a split added after that one went takes
  // its name and goes in before the desk's last; else, as that one went and others of its
  // kind stay, every tab being like the others, the one handing the chain on past the
  // desk, whatever its name.
  std::string
  member_of(const VP::View &own, std::string_view desk, const Chain &chain) const {
    const std::string named = std::format("{}.{}.{}", _name, desk, chain.member);
    if (holds_member(own, named))
      return chain_last_within(own, named, chain.port, std::format("{}.{}", _name, desk));
    const std::string inside = std::format("{}.{}.", _name, desk);
    for (const VP::Connection &each : own.connections)
      if (each.from.port == chain.port && each.from.node.starts_with(inside) &&
          std::ranges::none_of(each.to, [&](const VP::Endpoint &to) {
            return to.port == before_port && to.node.starts_with(inside);
          }))
        return each.from.node;
    return named;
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
  // it with the keys is kept as it changes. Keys coming into another desk, as a press in
  // a desk beside gives them, switch to its view, as its tab does, once.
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
    const bool came = focus != _keys;
    _keys.assign(focus);
    if (wanted && wanted->name != _shown) {
      const bool first = _shown.empty();
      _shown = wanted->name;
      _tabs_named = false;
      _changed = true; // so the projects' file names the desk shown
      if (first ? focus.empty() : !in_desk(focus, _shown))
        give_keys(*frame.view(_view), frame.commands(), *desk_named(_shown));
      return;
    }
    const auto holding = std::ranges::find_if(
        _desks, [&](const Desk &desk) { return in_desk(focus, desk.name); });
    if (came && holding != _desks.end() && holding->name != _shown) {
      frame.commands().send(holding->view.empty()
                                ? std::string("view switch")
                                : std::format("view switch {}", holding->view));
      return;
    }
    if (Desk *const shown = desk_named(_shown);
        shown && in_desk(focus, _shown) && shown->focus != focus)
      shown->focus = focus;
  }

  // The keys to the node of a desk shown that had them last, while the view holds it,
  // else to the one its focus param names, while the desk holds that, as it may leave its
  // panel out, else to the first of its nodes the keys part reaches, as its docking, so
  // the keys come into the desk and the stack holding the desks shows it. A focus line
  // answers nothing as it works, as a press into a panel sends one; one refused says so
  // in the log.
  void give_keys(const VP::View &own, VP::CommandPort &commands, const Desk &desk) const {
    std::string to = !desk.focus.empty() && holds_member(own, desk.focus) ? desk.focus
                     : _focus.empty()                                     ? std::string()
                                      : std::format("{}.{}.{}", _name, desk.name, _focus);
    if (to.empty() || !holds_member(own, to))
      to = reading_keys(own, desk);
    if (!to.empty())
      commands.send(std::format("{}: focus {}", _view, to));
  }

  // The first node of a desk the keys part's typed reaches, as it reaches this part's;
  // empty for none.
  std::string reading_keys(const VP::View &own, const Desk &desk) const {
    const std::string node = std::format("{}.{}", _name, desk.name);
    if (const VP::Connection *const typed = connection_into(own, _name, typed_port))
      for (const VP::Endpoint &to : typed->to)
        if (to.port == typed_port && to.node != node && VP::within(to.node, node))
          return to.node;
    return {};
  }

  // Each file of lines a desk for the view comes from, in order, handed on.
  template <class Each> void each_file(std::string_view view, const Each &each) const {
    for (const std::vector<Lines> *files : std::array{&_files, own_files(view)})
      for (const Lines &file : files ? std::span(*files) : std::span<const Lines>())
        each(file);
  }

  // The kinds of panel the files of a desk for the view list, as the line adding the node
  // its panels param names gives that node's kinds param; none while it names none.
  std::vector<std::string> kinds_of(VP::Cook &frame, std::string_view view) const {
    std::vector<std::string> kinds;
    const std::string node = std::format("{}.{}.{}", _name, desk_mark, _panels);
    if (!_panels.empty())
      each_file(view, [&](const Lines &file) {
        if (const auto listed =
                param_added(frame.files().text(file.file), node, kinds_param);
            listed && kinds.empty())
          kinds = split_names(*listed);
      });
    return kinds;
  }

  // The params a desk's files give {view}, the view it is for.
  std::vector<Viewed> viewed_of(VP::Cook &frame, std::string_view view) const {
    std::vector<Viewed> viewed;
    each_file(view, [&](const Lines &file) {
      add_viewed(viewed, frame.files().text(file.file));
    });
    return viewed;
  }

  // The nodes the file of each kind adds, as marked there, the file named for its kind,
  // as tree.log for tree.
  std::vector<Member> members_of(VP::Cook &frame,
                                 std::string_view view,
                                 std::span<const std::string> kinds) const {
    std::vector<Member> members;
    each_file(view, [&](const Lines &file) {
      const std::string kind = std::filesystem::path(file.name).stem().string();
      if (std::ranges::find(kinds, kind) != kinds.end())
        add_members(members, kind, frame.files().text(file.file));
    });
    return members;
  }

  // The kinds a desk comes with: those its files list, but each its file kept left out,
  // as the kinds listed there name it and the panels listed there do not, so a kind new
  // to the files comes; all, if that leaves none.
  std::vector<std::string> held_of(std::span<const std::string> kinds,
                                   std::string_view kept) const {
    const std::string node = std::format("{}.{}.{}", _name, desk_mark, _panels);
    const auto listed = param_added(kept, node, kinds_param);
    const auto panels = param_added(kept, node, panels_param);
    const std::vector<std::string> had =
        listed ? split_names(*listed) : std::vector<std::string>();
    const std::vector<std::string> came = panels ? split_names(*panels) : had;
    std::vector<std::string> held;
    for (const std::string &kind : kinds)
      if (std::ranges::find(had, kind) == had.end() ||
          std::ranges::find(came, kind) != came.end())
        held.push_back(kind);
    return held.empty() ? std::vector<std::string>(kinds.begin(), kinds.end()) : held;
  }

  // The kinds a desk's panels node names, by its panels param, else by its kinds param;
  // none while its panels param names no node, or the desk holds none.
  std::vector<std::string> held_now(const VP::View &own, std::string_view desk) const {
    if (_panels.empty())
      return {};
    const VP::Node *const node = own.node(std::format("{}.{}.{}", _name, desk, _panels));
    if (!node)
      return {};
    const VP::Param *const panels = node->param(panels_param);
    return split_names(panels ? std::string_view(panels->value)
                              : param_value(*node, kinds_param));
  }

  // Whether a node is inside a desk, by their names.
  bool in_desk(std::string_view node, std::string_view desk) const {
    return VP::within(node, _name) && node.size() > _name.size() &&
           VP::within(node.substr(_name.size() + 1), desk);
  }

  // A tab each desk, at the end of the strip that shows them, so they stay in view:
  // filled in the accent's color while its desk shows, as edit is while on, its label
  // blue while another does, as one of them is on. First the start view's, named for its
  // folder, as cli, switched to by view tab 0, so the desk a person started in never
  // hides behind the projects; it never closes, as the window is theirs. Then the GUI's
  // own, named for its view, as ide, while it shows: its close mark sends view switch,
  // back to the start view's, which hides the tab and keeps the desk as it was, changes
  // and all, for view switch to its view, as a press into its box in the graph sends, to
  // show again. Then a project's each, whose press switches to its view by view tab,
  // which gives its desk the keys at once; its close mark closes the project, as the desk
  // is the project's. A press on the start view's or a project's shows its desk alone,
  // and a drag of it out of the strip moves the desk, which it grabs.
  void name_tabs() {
    if (std::exchange(_tabs_named, true))
      return;
    // Each desk's own, as the panel it sits in takes it, whose strip shows none.
    for (const DeskTab &tab : _desk_tabs) {
      const Desk *const desk = desk_named(tab.desk);
      tab.items->clear();
      if (desk)
        tab.items->push_back({.label = desk->view.empty() ? _start : desk->view,
                              .current = desk->name == _shown});
    }
    _tabs->clear();
    for (const Desk &desk : _desks)
      if (desk.view.empty())
        _tabs->push_back(
            {.label = _start,
             .command = "view tab 0",
             .current = desk.name == _shown,
             .grab = std::format("panel move grab {}.{}", _name, desk.name),
             .toggles = true,
             .role = desk.name == _shown ? std::nullopt : std::optional(hosted_role),
             .end = true});
      else if (!project(desk) && desk.name == _shown)
        _tabs->push_back({.label = desk.view,
                          .command = std::format("{} {}", switch_line, desk.view),
                          .current = true,
                          .close = std::string(switch_line),
                          .toggles = true,
                          .end = true});
    std::size_t number = 0;
    for (const Desk &desk : _desks)
      if (project(desk))
        _tabs->push_back(
            {.label = desk.view,
             .command = std::format("view tab {}", ++number),
             .current = desk.name == _shown,
             .close = std::format("view close {}", desk.view),
             .grab = std::format("panel move grab {}.{}", _name, desk.name),
             .toggles = true,
             .role = desk.name == _shown ? std::nullopt : std::optional(hosted_role),
             .end = true});
  }

  std::string send(VP::Cook &frame, std::string_view line) const {
    return frame.commands().send(std::format("{}: {}", _view, line));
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
  // Where a desk's lines say which view it is for, as its view param names them, in
  // order: a node of the desk, and its param.
  std::vector<Record> _records;
  // The params of a desk's nodes that a desk this start brings back leaves off after a
  // run that did not end by itself, as its safe param names them; and the views whose
  // desks it brings back so, "" the start view's, each taken out as its desk comes.
  std::vector<Record> _safe;
  std::vector<std::string> _safe_views;
  // Those a desk coming back from its file always leaves off, as its fresh param names
  // them, as a graph's folder, so it shows its view as it comes.
  std::vector<Record> _fresh;
  // The node of a desk listing the kinds of panel its files add and those it comes with,
  // as its panels param names it; none for none.
  std::string _panels;
  // The panel inside a desk showing its view's picture, which a desk laid from its files
  // shows hidden while it has none (pictureless); none for none.
  std::string _picture;
  std::vector<Chain> _chains;
  // The heads of each chain the log named last, joined, a chain each; empty while it has
  // one.
  std::vector<std::string> _heads;
  // The recipes of nodes another part adds in a desk, which a desk's file leaves to it.
  std::vector<std::string> _leave_recipes;
  // The panel the desks sit in, as its seat param names it, and the
  // ports of a desk's nodes its room goes to, as its room param names them.
  std::string _seat;
  std::vector<Record> _room;
  VP_VIEW::Items *_tabs = nullptr;
  VP::Command _view_tab;
  std::vector<DeskTab> _desk_tabs;
  const VP_VIEW::Typed *_typed = nullptr; // the keys part's, if connected: whose keys
  std::vector<Desk> _desks;               // in the order they came
  std::vector<std::string> _refused; // views whose desk a line refused, which get none
  std::string _start;                // the start view's folder, its desk's name
  std::string _shown;                // the desk shown; empty before the first
  std::string _current;              // the current view, as the frame began
  std::string _keys;                 // the node with the keys, as the frame before saw
  bool _tabs_named = false;
  bool _started = false; // whether its first frame looked for the desks
  // A window was open at its first frame: it keeps the desks and the projects, and
  // brings back those the last such run kept.
  bool _session = false;
  // It bound, or the desk shown changed, since it last kept the desks and the projects.
  bool _changed = false;
  std::string _hosted;    // what the projects' file holds, as last written
  std::vector<std::string> _placing; // its lines laying the desks out, till they sit
  bool _unhosted = false; // writing it failed, which the log said once
};

} // namespace

VP_OPERATOR(Desks);
