// The menus part's operator. Opening a menu, the words its columns find and the
// line a press hands on; how menu.ini reads is in Lines.h beside it.
#include "Lines.h"

#include "contracts/Item.h"
#include "contracts/Palette.h"
#include "contracts/Place.h"
#include "contracts/Rect.h"
#include "contracts/Terminals.h"
#include "contracts/Typed.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Connections.h"
#include "shared/Fields.h"
#include "shared/Links.h"
#include "shared/Paths.h"
#include "shared/Presented.h"
#include "shared/Words.h"

#include <algorithm>
#include <array>
#include <cstddef>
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

// "I am the living bread which came down from heaven: if any man eat of this bread, he
// shall live for ever: and the bread that I will give is my flesh, which I will give for
// the life of the world." John 6:51

// How a path from the prompt's folder starts when it names a file there or the folder.
constexpr std::string_view here = "./";
// The port the terminals come to, by which a begun line's terminal is found.
constexpr std::string_view terminals_port = "terminals";
// The most words such a column lists; for more, it shows the placeholder, whose press
// lists them in the terminal, as Tab does, which scrolls as a menu does not.
constexpr std::size_t listed_most = 16;
// What complete takes for a word not begun yet, and type for an empty one, which keeps
// the blank a line begun ends with.
constexpr std::string_view no_word = "\"\"";
// The ports port's kind for a value a param sets, which no line connects.
constexpr std::string_view value_kind = "value";
constexpr std::string_view image_kind = "image";
constexpr std::string_view buffer_kind = "buffer";
constexpr std::string_view object_kind = "object";

// An image of its own, as view show takes: a draw into the window has none, so its port
// names no format.
bool own_image(const VP::NodePort &port) {
  return port.kind == image_kind && port.writes && !port.holds.empty();
}

// What a press or a line opens: the section of the kind of thing pressed, and those whose
// lines follow it, muted, as a background's lines for the whole project; where its first
// column shows, or the area's top left as the frame lays it out; and what it opens for, a
// name each, which {} names in its lines.
struct Opening {
  std::vector<std::string> sections;
  std::optional<glm::ivec2> corner;
  std::vector<std::string> subjects;
};

// A word a column shows: a word of the lines, or one of the few a placeholder stands for,
// as a recipe's name, one with words after it, as a node's loose port; and whether a line
// joining several pressed gives it, which comes before those run once for each; and what
// shows for it where that is more than the word, as a file with the lines it changed by.
struct Entry {
  std::string word;
  bool value = false;
  bool opens = false;
  bool joins = false;
  std::string label = {};
};

// A line a press hands on, as a person types it: whole; or only begun, for the person to
// finish in the terminal, which its type's begin or list takes.
struct Handing {
  std::string line;
  std::string_view begun;
};

// A line joining two loose ports alike, as a column shows it: for one node its port and
// the other end, else the connection's name alone, and the line that makes it, its
// writer first.
struct Link {
  std::string first;
  std::string second;
  std::string line;
};

// What a column's words are found from, for the view lines go to, as the frame or the
// line sent reads it.
struct Look {
  const VP::View *view = nullptr;
  std::span<const VP::NodePort> ports;
  VP::FilePort &files;
};

// The menus menu.ini gives, by the kind of thing a right press is on. Each line is a
// command as the terminal takes it (V06), shown a word a column, so a menu teaches the
// line it sends. A press on the word that ends a line hands it to the terminal's type,
// which runs it as if typed, so the terminal shows it and its answer; with no terminal
// it runs as typed at the graph's folder, the log showing its answer. A part that knows
// what was pressed opens a menu with menu <kind> [<section>...] for <name>..., as the
// graph and a tab do. menu.ini says at its top what its lines may hold; a mistake in it
// stops the node, naming the line (A02), but one saved into it later is an error in the
// log, and the menus stay as they were. Whether a command takes a line is asked as it is
// pressed, as the panels whose commands its lines name may come after it, or go: later
// than A02 asks, since at load it would refuse good lines; the command sweep checks the
// lines the repository keeps.
class Menus final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _menu = node.command(
        "menu [<value>...]",
        "opens the lines menu.ini gives a kind of thing, a word a column, and those of "
        "the sections after it, muted; with for and names, {} names each; point and a "
        "section's words open the words after them, and press hands the line they end to "
        "the terminal, run, or begun up to the word it wants; press, a section, a line's "
        "words, for and names runs that line for each, with no menu showing, as a key "
        "does; with none, shuts the menus");
    _name = node.name();
    _view = node.view_name();
    _line = node.param<std::string>("line", "");
    _shows = node.param<std::string>("shows", "");
    // The app's file of menu lines, from the folder of the node's view, as the ide keeps
    // its own (RV07); with none, menu.ini in the node's folder.
    const std::filesystem::path file =
        node.sets("file")
            ? node.view().file.parent_path() / node.param<std::string>("file")
            : std::filesystem::path(menu_file);
    _file_name = file.filename().string();
    _file = node.file(file.string());
    _typed = &node.input<VP_VIEW::Typed>("typed");
    const VP::View &view = node.view();
    _area = connected(view, _name, "area") ? &node.input<VP_VIEW::Rect>("area") : nullptr;
    _columns = {&node.output<VP_VIEW::Items>("first"),
                &node.output<VP_VIEW::Items>("second"),
                &node.output<VP_VIEW::Items>("third")};
    _at = &node.output<VP_VIEW::Rect>("at");
    _place =
        connected(view, _name, "place") ? &node.input<VP_VIEW::Place>("place") : nullptr;
    _terminals = connected(view, _name, terminals_port)
                     ? &node.input<VP_VIEW::Terminals>(terminals_port)
                     : nullptr;
    _written = false;
  }

  void cook(VP::Cook &frame) override {
    read(frame.files());
    if (!_mistake.empty())
      frame.log(
          VP::Level::error,
          std::format("{}; the menus stay as they were", std::exchange(_mistake, {})));
    for (const std::string &answer : std::exchange(_unseen, {}))
      frame.log(VP::Level::info, answer);
    // A line opening it for something came in before this frame's pointer reached this
    // node, as the graph's right press sends it, so it opens where the frame left the
    // pointer.
    if (_next && !_next->subjects.empty())
      for (const VP::Event &event : frame.input().events())
        if (event.kind == VP::Event::Kind::pointer)
          _next->corner = glm::ivec2(event.at);
    const bool opening = _next.has_value();
    // Over another desk than the one it opened on, its rows would act on what they were
    // not opened for, and perform mode leaves it no room: it shuts, the keys being the
    // other desk's by then, or the mode's to give back.
    const bool switched = _shown && frame.commands().current() != _current;
    if (switched)
      _returning.clear();
    const bool left = switched || (_shown && _area && _area->extent.y == 0);
    // Shut since a frame before, it holds no focus: one a refused line left it, as the
    // node it gave the focus back to went while it showed, goes, so no key and no press
    // waits on menus that are shut (the graph's press waits while they hold it).
    if (_shown || opening || _typed->focus != _name)
      _let_go = false;
    else if (!std::exchange(_let_go, true))
      frame.commands().send(frame.view().node(_returning)
                                ? std::format("{}: focus {}", _view, _returning)
                                : std::format("{}: focus", _view));
    if (_next)
      open(frame, *std::exchange(_next, std::nullopt));
    else if (left)
      _shown = _written = _begun = false;
    else if (_shutting)
      shut(frame);
    _shutting = false;
    follow(frame, opening);
    *_at = _shown ? VP_VIEW::Rect{.offset = _corner, .extent = {1, 0}} : VP_VIEW::Rect{};
    if (!_written) {
      const std::string current(frame.commands().current());
      write(frame.commands(),
            Look{frame.view(current), frame.ports(current), frame.files()});
    }
  }

  // As it changed, or for a line before the first frame, as a script's. A mistake in the
  // first reading is thrown; one after it waits for the next cook to say.
  void read(VP::FilePort &files) {
    const std::string_view text = files.text(_file);
    if (_read && text == *_read)
      return;
    try {
      _lines = lines_of(text, _file_name);
      _found.assign(_lines.size(), {});
      _written = false;
    } catch (const std::runtime_error &mistake) {
      if (!_read)
        throw;
      _mistake = mistake.what();
    }
    _read.emplace(text);
  }

  // Shown at the corner given, its first column only, or none.
  void open(VP::Cook &frame, Opening opening) {
    if (!_shown) {
      _returning = _typed->focus;
      _begun = false;
      frame.commands().send(std::format("focus {}", _name));
    }
    _corner = opening.corner.value_or(_shown || !_area ? _corner : _area->offset);
    _shown = true;
    _current = frame.commands().current();
    _sections = std::move(opening.sections);
    _subjects = std::move(opening.subjects);
    _image = false;
    if (_subjects.size() == 1)
      for (const VP::NodePort &port : frame.ports(frame.commands().current()))
        _image =
            _image || (own_image(port) &&
                       _subjects.front() == std::format("{}.{}", port.node, port.name));
    _group.clear();
    _path.clear();
    _written = false;
  }

  // Gives the focus back unless a line was begun, which keeps it on the terminal.
  void shut(VP::Cook &frame) {
    if (!_shown)
      return;
    if (!std::exchange(_begun, false))
      frame.commands().send(std::format("focus {}", _returning));
    _shown = false;
    _written = false;
  }

  // While it shows it holds the pointer, so every press reaches it, and its own hits too:
  // a press shuts it, as its hits send what a word does, which wins; escape shuts it. A
  // press in the frame it opens in shuts nothing, as it is the press another node opened
  // it for, as the graph's right press.
  void follow(VP::Cook &frame, bool opening) {
    if (_shown)
      frame.hold_pointer();
    for (const VP::Event &event : frame.input().events()) {
      if (event.kind == VP::Event::Kind::pointer)
        _pointer = event.at;
      else if (event.kind == VP::Event::Kind::button && event.down && _shown && !opening)
        _shutting = true;
    }
    for (const VP::Event &event : _typed->to(_name))
      _shutting = _shutting || (event.kind == VP::Event::Kind::key && event.down &&
                                event.name == "escape");
  }

  // The kind's lines, then those of the sections after it; with several things pressed,
  // of the kind's only those that join them, and those that name what was pressed and
  // want no word typed, as they run once for each, a value listed chosen once for all.
  // Opened for nothing, a line that addresses what was pressed has nothing to address.
  bool offered(const Line &line, std::string_view group) const {
    if (line.section != group || (line.names_image() && !_image))
      return false;
    if (_subjects.empty())
      return line.first == 0;
    if (group != _sections.front() || _subjects.size() < 2)
      return true;
    return line.joins() || (line.names_subject() && !line.wants() &&
                            (!line.lists() || one_of(completed_kinds, line.kind)));
  }

  // The words a column shows in a group after the words before it: the next words of the
  // lines whose columns start with them, each once, and where such a line's columns end
  // at a placeholder a column lists, what it stands for.
  std::vector<Entry> entries(VP::CommandPort &commands,
                             const Look &look,
                             std::string_view group,
                             std::span<const std::string> before) const {
    std::vector<Entry> found;
    const auto add = [&](Entry entry) {
      if (std::ranges::find(found, entry.word, &Entry::word) == found.end())
        found.push_back(std::move(entry));
    };
    for (std::size_t at = 0; at < _lines.size(); ++at) {
      const Line &line = _lines[at];
      if (!offered(line, group) || (one_of(found_kinds, line.kind) && _found[at].empty()))
        continue;
      const std::span<const std::string> columns = line.columns();
      if (columns.size() > before.size()) {
        if (std::ranges::equal(columns.first(before.size()), before))
          add({.word = columns[before.size()], .joins = line.joins()});
      } else if (line.lists() &&
                 std::ranges::equal(columns, before.first(columns.size()))) {
        for (Entry &entry : values(commands, look, line, before.subspan(columns.size())))
          add(std::move(entry));
      }
    }
    return found;
  }

  // What a line's listed placeholder stands for, past the words chosen after its columns:
  // what the terminal's complete answers, as Tab lists it, or past listed_most of them
  // the placeholder; or what the menus find for what was pressed.
  std::vector<Entry> values(VP::CommandPort &commands,
                            const Look &look,
                            const Line &line,
                            std::span<const std::string> chosen) const {
    std::vector<Entry> entries;
    if (one_of(completed_kinds, line.kind)) {
      if (!chosen.empty())
        return entries;
      std::vector<std::string> words = completed(commands, line);
      // The placeholder's press begins one line in the terminal, so none for a line run
      // once for each of several pressed, whose value is chosen here once for all.
      if (words.size() > listed_most) {
        if (_subjects.size() < 2 || !line.names_subject() || line.joins())
          entries.push_back({.word = line.kind, .value = true});
        return entries;
      }
      for (std::string &word : words)
        entries.push_back(
            {.word = std::move(word), .value = true, .joins = line.joins()});
      return entries;
    }
    if (line.kind == link_kind) {
      const bool two = two_columns(look);
      for (const Link &link : _links)
        if (chosen.empty() || (two && chosen.size() == 1 && link.first == chosen[0]))
          entries.push_back({.word = chosen.empty() ? link.first : link.second,
                             .value = true,
                             .opens = chosen.empty() && two,
                             .joins = true});
      std::ranges::sort(entries, {}, &Entry::word);
      const auto [kept, end] = std::ranges::unique(entries, {}, &Entry::word);
      entries.erase(kept, end);
      return entries;
    }
    if (!chosen.empty())
      return entries;
    if (line.kind == changed_kind)
      return changed();
    for (std::string &word : found(look, line))
      entries.push_back({.word = std::move(word), .value = true, .joins = line.joins()});
    return entries;
  }

  // The files after the first of what the menu opened for, each after the lines added to
  // it and those removed: its whole path the word, and shown as the graph names one, from
  // where vulpen started, behind the counts as they came.
  std::vector<Entry> changed() const {
    std::vector<Entry> files;
    for (const std::string &named : _subjects | std::views::drop(1)) {
      std::size_t at = 0;
      for (int count = 0; count < 2; ++count)
        at = std::min(named.find(' ', named.find_first_not_of(' ', at)), named.size());
      at = std::min(named.find_first_not_of(' ', at), named.size());
      const std::filesystem::path path(named.substr(at));
      files.push_back(
          {.word = VP::quoted(path.string()),
           .value = true,
           .joins = true,
           .label = named.substr(0, at) +
                    path.lexically_proximate(std::filesystem::current_path()).string()});
    }
    return files;
  }

  // What the terminal's complete answers for the word after a line's columns, as Tab
  // lists it, for the view lines go to; none where no terminal completes, as headless.
  static std::vector<std::string> completed(VP::CommandPort &commands, const Line &line) {
    const std::vector<VP::Usage> usages = commands.usages();
    if (!registered("complete", usages))
      return {};
    const std::string_view current = commands.current();
    const std::string answer = commands.send(
        std::format("{}complete {} {}",
                    current.empty() ? std::string() : std::string(current) + ": ",
                    VP::joined(line.columns(), " "),
                    no_word));
    // A row each, as one holding a blank comes in quotes.
    std::vector<std::string> values;
    for (const auto row : std::views::split(answer, '\n'))
      if (const std::string_view word(row.begin(), row.end());
          !word.empty() && !word.starts_with('<'))
        values.emplace_back(word);
    return values;
  }

  // The node a name pressed is: a node's own, as the view names it too while it has no
  // port, as before its first build; or for a port, as node.port, its node.
  static std::string node_of(const Look &look, std::string_view named) {
    const bool node =
        std::ranges::any_of(
            look.ports, [&](const VP::NodePort &port) { return port.node == named; }) ||
        (look.view && look.view->node(named));
    return node ? std::string(named) : std::string(VP::port_node(named));
  }

  // Whether a link shows as a node's port and the other end, a column each: for one node
  // pressed, not a port of it.
  bool two_columns(const Look &look) const {
    return _subjects.size() == 1 && node_of(look, _subjects.front()) == _subjects.front();
  }

  // What the menus find for a placeholder but <link>: the connections joining what was
  // pressed, the values of a node pressed a param may set, what a shader pressed may
  // declare, the files in its folder, or the draw stages they lack, as a lone shader's
  // other half; the files of a view's top, root's folder (RV08), by its path.
  std::vector<std::string> found(const Look &look, const Line &line) const {
    std::vector<std::string> words;
    if (line.kind == joined_kind && look.view) {
      for (const VP::Connection &connection : look.view->connections)
        if (std::ranges::all_of(_subjects, [&](const std::string &named) {
              return joins(connection, named);
            }))
          words.push_back(connection.name);
      return words;
    }
    if (_subjects.size() != 1)
      return words;
    const std::string &named = _subjects.front();
    if (line.kind == key_kind) {
      for (const VP::NodePort &port : look.ports)
        if (port.kind == value_kind && port.node == named)
          words.emplace_back(port.name);
      return words;
    }
    if (line.kind == made_kind) {
      for (const VP::NodePort &port : look.ports)
        if (own_image(port) && (port.node == named || (port.node.starts_with(named) &&
                                                       port.node[named.size()] == '.')))
          words.push_back(std::format("{}.{}", port.node, port.name));
      return words;
    }
    if (line.kind == type_kind || line.kind == field_kind || line.kind == writer_kind)
      return declarable(look, line, named);
    // A path as the graph names one, from where vulpen started, as folder_of reads it.
    const bool path = named == "." || named.find('/') != std::string::npos;
    const std::string folder =
        path ? std::filesystem::absolute(named).lexically_normal().string()
             : absolute_folder(look, node_of(look, named));
    std::vector<std::string> files;
    for (std::string &name :
         folder.empty() ? std::vector<std::string>() : look.files.list(folder))
      if (!name.ends_with('/') && !name.starts_with('.'))
        files.push_back(std::move(name));
    return line.kind == path_kind ? files : lacking(files);
  }

  // What a file pressed, by its path, may declare: a shader a pass block field of, by the
  // types it may hold, or of the images and buffers the view's other nodes write, which a
  // field of its reads; a .cpp a param or an output, by a value, a word or a contract's
  // type, a field of its node's shaders nothing fills yet, or an input of the C++ outputs
  // the view's other nodes write. Each but a type where a node of the view holds it; none
  // for any other file.
  static std::vector<std::string>
  declarable(const Look &look, const Line &line, std::string_view named) {
    if (named.find('/') == std::string_view::npos)
      return {};
    const std::filesystem::path file =
        std::filesystem::absolute(named).lexically_normal();
    std::vector<std::string> types = field_types(look.files, file);
    if (line.kind == type_kind)
      return types;
    if (line.kind == field_kind)
      return look.view ? free_fields(look.files, file, *look.view)
                       : std::vector<std::string>();
    const std::string own = file.parent_path().string();
    const bool cpp = file.extension() == cpp_extension;
    std::vector<std::string> writers;
    if (types.empty() || !look.view ||
        std::ranges::none_of(look.view->nodes, [&](const VP::Node &node) {
          return absolute_folder(look, node.name) == own;
        }))
      return writers;
    for (const VP::NodePort &port : look.ports)
      if (port.writes && absolute_folder(look, port.node) != own &&
          (cpp ? port.kind == object_kind
               : port.kind == image_kind ||
                     (port.kind == buffer_kind && !port.holds.empty())))
        writers.push_back(std::format("{}.{}", port.node, port.name));
    return writers;
  }

  // Whether a connection's ends hold what was pressed: a node's, or a port's, node.port.
  static bool joins(const VP::Connection &connection, std::string_view named) {
    const auto at = [&](const VP::Endpoint &end) {
      return end.node == named || end.text() == named;
    };
    return at(connection.from) || std::ranges::any_of(connection.to, at);
  }

  // The lines a <link> stands for, for what was pressed: one node's loose ports and the
  // ports alike to each, a port's alike, or those joining two or more nodes pressed; each
  // connection named for its writer's port, or while one of the view holds that name, for
  // the writer's node and the port, as a bind's error names it.
  std::vector<Link> links_of(const Look &look) const {
    std::vector<Link> links;
    if (_subjects.empty())
      return links;
    const bool two = two_columns(look);
    const bool port = _subjects.size() == 1 && !two;
    const auto pressed = [&](std::string_view node) {
      return std::ranges::find(_subjects, node) != _subjects.end();
    };
    for (const VP::NodePort &own : look.ports) {
      if (own.joined || own.kind == value_kind)
        continue;
      const std::string name = std::format("{}.{}", own.node, own.name);
      for (const std::string &other : own.alike) {
        const std::string other_node(VP::port_node(other));
        if (port ? name != _subjects.front()
                 : !pressed(own.node) || (!two && !pressed(other_node)))
          continue;
        const std::string &writer = own.writes ? name : other;
        const std::string &reader = own.writes ? other : name;
        const std::string line = joining(look, writer, reader);
        const std::string label = line.substr(
            line.find(' ') + 1, line.find(' ', line.find(' ') + 1) - line.find(' ') - 1);
        if (std::ranges::none_of(links,
                                 [&](const Link &link) { return link.line == line; }))
          links.push_back({.first = two    ? std::string(own.name)
                                    : port ? other
                                           : label,
                           .second = two ? other : std::string(),
                           .line = line});
      }
    }
    return links;
  }

  // As a bind's error names the line joining a writer to its reader.
  static std::string
  joining(const Look &look, std::string_view writer, std::string_view reader) {
    const std::size_t dot = writer.rfind('.');
    const std::size_t before =
        dot == 0 ? std::string_view::npos : writer.rfind('.', dot - 1);
    const std::size_t node = before == std::string_view::npos ? 0 : before + 1;
    std::string name(writer.substr(dot + 1));
    const auto taken = [&](const VP::Connection &connection) {
      return connection.name == name;
    };
    if (look.view && std::ranges::any_of(look.view->connections, taken))
      name = std::format("{}-{}", writer.substr(node, dot - node), name);
    return std::format("connect {} {} {}", name, writer, reader);
  }

  // Only as they change, so a frame allocates nothing for them (CPP10): the first column
  // each section's first words, those of lines joining several pressed first, then a
  // rule, then those run once for each, the muted ones after, and each column after it
  // the words after the path's.
  void write(VP::CommandPort &commands, const Look &look) {
    _written = true;
    for (VP_VIEW::Items *const column : _columns)
      column->clear();
    if (!_shown)
      return;
    _links = links_of(look);
    _found.assign(_lines.size(), {});
    for (std::size_t at = 0; at < _lines.size(); ++at)
      if (one_of(found_kinds, _lines[at].kind) &&
          std::ranges::any_of(_sections, [&](const std::string &group) {
            return offered(_lines[at], group);
          }))
        for (Entry &entry : values(commands, look, _lines[at], {}))
          _found[at].push_back(std::move(entry.word));
    for (const std::string &group : _sections) {
      bool joining = false;
      for (const Entry &entry : entries(commands, look, group, {})) {
        if (joining && !entry.joins && _subjects.size() > 1)
          _columns[0]->push_back({});
        joining = entry.joins && _subjects.size() > 1;
        _columns[0]->push_back(item(group, {}, entry));
      }
    }
    for (std::size_t depth = 1; depth <= _path.size() && depth < column_count; ++depth) {
      const std::span<const std::string> before = std::span(_path).first(depth);
      for (const Entry &entry : entries(commands, look, _group, before))
        _columns[depth]->push_back(item(_group, before, entry));
    }
  }

  // A word's commands name its group and the words up to it, so a press reaches the line
  // it ends whatever the columns show by then.
  VP_VIEW::Item item(std::string_view group,
                     std::span<const std::string> before,
                     const Entry &entry) const {
    std::string words = std::format("{} {}", group, VP::joined(before, " "));
    words.append(before.empty() ? "" : " ").append(entry.word);
    const bool on_path =
        _group == group && before.size() < _path.size() &&
        std::ranges::equal(before, std::span(_path).first(before.size())) &&
        _path[before.size()] == entry.word;
    const bool muted = group != _sections.front();
    return {.label = entry.label.empty() ? entry.word : entry.label,
            .command = std::format("menu {} {}", press_word, words),
            .current = on_path,
            .role = muted ? std::optional(VP_VIEW::role("muted")) : std::nullopt,
            .hover = entry.value && !entry.opens
                         ? std::string()
                         : std::format("menu {} {}", point_word, words)};
  }

  // A line made from menu.ini's: a value chosen in place of the placeholder that lists
  // it, after what comes before it in its word, {} naming what was pressed, a path as the
  // terminal takes it, {/} its folder, {1} and {2} the first and second pressed, {node}
  // a port's node, and {view} the view lines go to. Whole, it is run; else it is begun up
  // to the first word it still wants, as <name>, or {} for nothing pressed, past the part
  // of that word before it, as docs/ before <name>; for the placeholder chosen in place
  // of a list too long, or a value that is a folder, going on into it as Tab does, what
  // may come there listed. A path begun so loses its ./, as the person goes on typing a
  // path the terminal counts from its prompt's folder anyway: new <name>, new
  // face/<name>. As the terminal's type takes it, which a line begun ends with "" for the
  // blank it ends with, as a line's words lose it.
  Handing handed(VP::Call &call,
                 const Line &line,
                 const std::optional<std::string> &value,
                 std::string_view named) const {
    std::vector<std::string> words = line.words;
    if (value)
      words[line.listed] =
          line.prefix + (line.kind == changed_kind
                             ? typed(call, std::filesystem::path(VP::unquoted(*value)))
                             : *value);
    const std::string folder = named.empty() ? std::string() : folder_of(call, named);
    const auto pressed = [&](std::string_view name) {
      return name.find('/') == std::string_view::npos
                 ? std::string(name)
                 : typed(call,
                         std::filesystem::absolute(std::filesystem::path(name))
                             .lexically_normal());
    };
    const std::string one = _subjects.empty() ? std::string() : pressed(_subjects[0]);
    const std::string two = _subjects.size() < 2 ? std::string() : pressed(_subjects[1]);
    const std::string node =
        named.empty() ? std::string() : std::string(VP::port_node(named));
    std::string text;
    for (std::size_t at = 0; at < words.size(); ++at) {
      std::string word = words[at];
      replace(word, subject, pressed(named));
      replace(word, folder_mark, folder);
      replace(word, first_mark, one);
      replace(word, second_mark, two);
      replace(word, node_mark, node);
      replace(word, view_mark, call.commands().current());
      replace(word, image_mark, named);
      if (word.find('<') != std::string::npos && word.starts_with(here))
        word.erase(0, here.size());
      const std::size_t wanted = std::min(word.find('<'), word.find('{'));
      // A path with a blank goes in quotes, as one word; one begun opens them, which the
      // person's own word closes.
      const std::string put = word.substr(0, wanted);
      const bool parted = put.find(' ') != std::string::npos;
      const bool going = wanted != std::string::npos ||
                         (value && at == line.listed && put.ends_with('/'));
      text.append(text.empty() ? "" : " ")
          .append(parted && going ? "\"" + put : VP::quoted(put));
      if (value && at == line.listed && value->ends_with('/'))
        return {.line = text, .begun = "list"};
      if (wanted != std::string::npos)
        return {.line = text +
                        std::string(text.empty() || text.ends_with(' ') ? no_word : ""),
                .begun = value && value->starts_with('<') ? "list" : "begin"};
    }
    return {.line = text};
  }

  static void replace(std::string &word, std::string_view mark, std::string_view with) {
    for (std::size_t at = word.find(mark); !with.empty() && at != std::string::npos;
         at = word.find(mark, at + with.size()))
      word.replace(at, mark.size(), with);
  }

  // Where the terminal's lines count from, as its prompt shows: the folder of the
  // terminal of the graph the lines act on, as prompt_folder reads it, its own or, linked
  // with that graph, the graph's; with no terminal, where the graph
  // is, as a line runs there; where vulpen started for neither.
  std::filesystem::path from(VP::Call &call) const {
    const std::string terminal = here_terminal();
    const VP::View *const own = call.view(_view);
    const std::filesystem::path folder =
        terminal.empty() || !own
            ? std::filesystem::path(_place ? _place->folder : std::string())
            : prompt_folder(_place->linked == terminal
                                ? std::string_view(_place->folder)
                                : held_param(*own, terminal, prompt_param),
                            call.commands().current(),
                            [&](std::string_view name) { return call.view(name); });
    return folder.empty() ? std::filesystem::current_path() : folder;
  }

  // A path as the terminal takes it, from there: ./ before a name there, which open would
  // take for a file the view holds by name, and . for the folder itself.
  std::string typed(VP::Call &call, const std::filesystem::path &path) const {
    const std::filesystem::path shown = path.lexically_proximate(from(call));
    const bool bare = shown != "." && shown != ".." && !shown.has_parent_path();
    return (bare ? "." / shown : shown).generic_string();
  }

  // The folder of a node of the view lines go to, its name's path in the view's folder
  // (RV08), whole; none for a name no node of it has.
  static std::string absolute_folder(const Look &look, std::string_view named) {
    if (!look.view || look.view->file.empty() ||
        std::ranges::none_of(look.view->nodes,
                             [&](const VP::Node &node) { return node.name == named; }))
      return {};
    return std::filesystem::absolute(look.view->file.parent_path() /
                                     VP::folder_in(*look.view, named))
        .lexically_normal()
        .string();
  }

  // The folder of what was pressed, as a line takes it: a path, which holds a /, as the
  // graph names one from where vulpen started, ./ at the top, is a folder's own or names
  // the folder holding it; a name is a node's of the view lines go to, its name's path in
  // the view's folder (RV08), a port's node's, a hosted view's, or a folder there no
  // node names yet. None for none of them.
  std::string folder_of(VP::Call &call, std::string_view named) const {
    if (named.find('/') != std::string_view::npos) {
      const std::filesystem::path path =
          std::filesystem::absolute(std::filesystem::path(named)).lexically_normal();
      const std::filesystem::path bare =
          path.filename().empty() ? path.parent_path() : path;
      return typed(call, listed_folder(call.files(), bare) ? bare : bare.parent_path());
    }
    const VP::View *const view = call.view(call.commands().current());
    const std::filesystem::path own =
        view ? std::filesystem::absolute(view->file.parent_path() /
                                         VP::folder_in(*view, named))
                   .lexically_normal()
             : std::filesystem::path();
    if (view && view->node(named))
      return typed(call, own);
    // A port, as node.port, its node's.
    if (const std::string_view node = VP::port_node(named);
        view && node != named && view->node(node))
      return folder_of(call, node);
    if (const VP::View *const hosted = call.view(named))
      return typed(call, std::filesystem::absolute(hosted->file.parent_path()));
    if (view && listed_folder(call.files(), own))
      return typed(call, own);
    return {};
  }

  // The words pressed end a line, or a value a column lists ends it, as the second of a
  // node's link does; any other press opens the words after them, as the pointer coming
  // onto them does, and keeps the menus shown, though the press reached them as any press
  // does, which shuts them. A word no column listed, which no pointer could press, is
  // refused, naming those listed (A02).
  void press(VP::Call &call, std::string group, std::vector<std::string> words) {
    std::optional<std::string> unlisted; // why a word no column listed is refused
    for (std::size_t at = 0; at < _lines.size(); ++at) {
      const Line &line = _lines[at];
      const std::span<const std::string> columns = line.columns();
      if (!offered(line, group) || columns.size() > words.size() ||
          !std::ranges::equal(columns, std::span(words).first(columns.size())))
        continue;
      const std::size_t past = words.size() - columns.size();
      if (line.kind == link_kind && past > 0)
        if (const auto link = std::ranges::find_if(
                _links,
                [&](const Link &each) {
                  return each.first == words[columns.size()] &&
                         (past == 1 ? each.second.empty() : each.second == words.back());
                });
            link != _links.end())
          return hand_link(call, *link);
      const bool ends = past == 0 && !line.lists();
      const bool valued = line.lists() && line.kind != link_kind && past == 1;
      if (valued && one_of(found_kinds, line.kind) &&
          std::ranges::find(_found[at], words.back()) == _found[at].end()) {
        std::string listed = _found[at].empty() ? std::string("none") : std::string();
        for (const std::string &word : _found[at])
          listed.append(listed.empty() ? "" : ", ").append(word);
        unlisted =
            unlisted.value_or(std::format("{} is no word the menu lists{}{}; it lists {}",
                                          words.back(),
                                          columns.empty() ? "" : " after ",
                                          VP::joined(columns, " "),
                                          listed));
        continue;
      }
      if (ends || valued)
        return hand(call, line, valued ? std::optional(words.back()) : std::nullopt);
    }
    if (unlisted)
      throw std::runtime_error(*unlisted);
    _group = std::move(group);
    _path = std::move(words);
    _shutting = false;
    _written = false;
  }

  void hand_link(VP::Call &call, const Link &link) {
    _shutting = true;
    run(call.commands(), {.line = link.line});
  }

  // Through the terminal's type, which shows a line and its answer as typed; with no
  // terminal, a whole line runs as one typed at the graph's folder in the current view,
  // its answer kept for the next cook to log, as a command cannot (RV10), and a begun one
  // is refused, as only a terminal finishes it.
  void run(VP::CommandPort &commands, const Handing &handing) {
    const bool terminal = registered(type_command, commands.usages());
    if (!handing.begun.empty() && !terminal)
      throw std::runtime_error(
          std::format("{} is begun for a terminal to finish, and none registers {}",
                      handing.line,
                      type_command));
    const std::string sent = typed_line(handing.line, terminal, commands);
    if (!handing.begun.empty()) // for the view current, whose desk a conversation is in
      commands.send(std::format(
          "{}: {} {} {}", commands.current(), type_command, handing.begun, handing.line));
    else if (terminal)
      commands.send(sent);
    else if (std::string answer =
                 commands.send_typed(sent, _place ? _place->folder : std::string());
             !answer.empty())
      _unseen.push_back(std::move(answer));
  }

  // Run once for what was pressed, a line joining several, or once for each, or begun,
  // the terminal's panel shown and the focus given to it, which the menus then keep
  // there.
  void hand(VP::Call &call, const Line &line, const std::optional<std::string> &value) {
    _shutting = true;
    bool begun = false;
    const auto send = [&](std::string_view named) {
      const Handing handing = handed(call, line, value, named);
      run(call.commands(), handing);
      begun = !handing.begun.empty();
    };
    if (_subjects.empty() || !line.names_subject())
      send({});
    else if (line.joins())
      send(_subjects.front());
    else
      for (const std::string &named : _subjects)
        send(named);
    if (!begun)
      return;
    const std::string terminal = here_terminal();
    if (!terminal.empty() || !_shows.empty())
      call.commands().send(
          std::format("{}: panel show {}", _view, terminal.empty() ? _shows : terminal));
    // The focus stays only where they gave it: with no terminal here to give it, as a
    // desk's hidden at its start, it goes back as they shut, not to the shut menus.
    if (!terminal.empty() || !_line.empty()) {
      call.commands().send(std::format("focus {}", terminal.empty() ? _line : terminal));
      _begun = true;
    }
  }

  // The terminal of the graph the lines act on, which runs a line the menus hand it, as
  // a view seats several; empty for none.
  std::string here_terminal() const {
    if (!_terminals || !_place)
      return {};
    const VP_VIEW::Terminal *const found = terminal_paired(*_terminals, _place->graph);
    return found ? found->name() : std::string();
  }

  // What a menu opens for, each as it is named: a path without the quotes a blank in it
  // takes in a line.
  static std::vector<std::string> named_in(std::span<const std::string_view> words) {
    std::vector<std::string> names;
    for (const std::string_view word : words)
      names.emplace_back(VP::unquoted(word));
    return names;
  }

  // A section's line that names what it is for and wants no word more, by its words, run
  // for each name, as a press on it in a menu opened for them runs it.
  void press_for(VP::Call &call,
                 std::span<const std::string_view> words,
                 std::vector<std::string> names) {
    const auto line = std::ranges::find_if(_lines, [&](const Line &each) {
      return !words.empty() && each.section == words.front() &&
             std::ranges::equal(each.columns(), words.subspan(1)) &&
             each.names_subject() && !each.lists() && !each.wants();
    });
    if (line == _lines.end() || names.empty())
      throw std::runtime_error(std::format(
          "menu press takes a section, the words of one of its lines that names what it "
          "is for and wants no word more, for and names, as menu press file remove for "
          "./notes.txt; {} gives {}",
          _file_name,
          sections()));
    _subjects = std::move(names);
    hand(call, *line, std::nullopt);
  }

  // What a line changes shows from the next frame, as the focus does, so a press on a
  // word reaches its hit before the words go. menu press runs a line with no menu
  // showing, as the graph's delete key presses remove, so a key runs what the menu would,
  // shown in the terminal as a press is.
  void command(VP::Call &call) override {
    if (!call.is(_menu))
      return;
    read(call.files());
    const std::span<const std::string_view> words = call.arguments();
    if (words.empty()) {
      _shutting = true;
      return call.reply("shut the menus");
    }
    if (const auto named_for = std::ranges::find(words, for_word);
        words.front() == press_word && named_for != words.end())
      return press_for(
          call, {words.begin() + 1, named_for}, named_in({named_for + 1, words.end()}));
    if (words.front() == point_word || words.front() == press_word) {
      if (words.size() < 3 || !_shown)
        throw std::runtime_error(std::format(
            "menu {} takes a section and its words, while a menu shows", words.front()));
      std::vector<std::string> path(words.begin() + 2, words.end());
      if (words.front() == press_word)
        return press(call, std::string(words[1]), std::move(path));
      _group = words[1];
      _path = std::move(path);
      _written = false;
      return;
    }
    const auto named_for = std::ranges::find(words, for_word);
    std::vector<std::string> sections(words.begin(), named_for);
    for (const std::string &section : sections)
      if (std::ranges::none_of(_lines,
                               [&](const Line &line) { return line.section == section; }))
        throw std::runtime_error(std::format("no section of {} is named {}; it gives {}",
                                             _file_name,
                                             section,
                                             this->sections()));
    std::string opened = "opened the menu of";
    for (const std::string &section : sections)
      opened.append(" ").append(section);
    if (named_for == words.end()) {
      _next.emplace(Opening{.sections = std::move(sections)});
      return call.reply(opened);
    }
    if (sections.empty() || named_for + 1 == words.end())
      throw std::runtime_error("menu takes sections, then for and the names of what it "
                               "opens for, or no for");
    _next.emplace(Opening{.sections = std::move(sections),
                          .corner = glm::ivec2(_pointer),
                          .subjects = named_in({named_for + 1, words.end()})});
    opened.append(" for");
    for (const std::string_view name : _next->subjects)
      opened.append(" ").append(name);
    call.reply(opened);
  }

  std::string sections() const {
    std::string sections;
    for (const Line &line : _lines)
      if (sections.find(std::format("[{}]", line.section)) == std::string::npos)
        sections += std::format("{}[{}]", sections.empty() ? "" : ", ", line.section);
    return sections;
  }

  VP::Command _menu;
  std::string _name;
  std::string _view;  // the view it runs in, where the panel it shows is
  std::string _line;  // the node whose line a begun one is typed into; none for none
  std::string _shows; // the panel holding it, or a node it holds; none for none
  VP::File _file;
  std::string _file_name;           // as a mistake in it names it
  std::optional<std::string> _read; // the file read last
  std::vector<Line> _lines;
  const VP_VIEW::Typed *_typed = nullptr;
  const VP_VIEW::Terminals *_terminals =
      nullptr; // as its host connects them; null where it connects none
  const VP_VIEW::Rect *_area =
      nullptr; // where a line opening it shows it, at its top left; null for none
  std::array<VP_VIEW::Items *, column_count> _columns{};
  VP_VIEW::Rect *_at = nullptr;
  // The graph the lines act on, whose terminal runs them, and where it is, which they
  // count from with no terminal; none for none.
  const VP_VIEW::Place *_place = nullptr;
  bool _shown = false;
  glm::ivec2 _corner{};               // where it was opened
  std::vector<std::string> _sections; // the kind it opened for, then those muted
  std::vector<std::string> _subjects; // the names {} stands for
  bool _image = false; // the one pressed is an image its node writes, which {image} names
  std::vector<Link> _links; // what a <link> stands for, as the columns show it
  // What each line's placeholder the menus find stood for as the columns were written,
  // by the line's place, so a press of a word no column listed is refused (A02), as a
  // pointer could not press it.
  std::vector<std::vector<std::string>> _found;
  std::string _group;             // the section the words chosen are of
  std::vector<std::string> _path; // the words chosen, a column each
  std::optional<Opening> _next;   // what a line opened, for the next frame
  bool _shutting = false;         // a press or escape, which shuts it the next frame
  bool _begun = false;            // a line was begun, which keeps the focus there
  std::string _returning;         // the node in focus as the menus opened
  std::string _current;           // the view lines went to then, whose desk showed
  bool _let_go = false;           // shut, it sent a line letting go of the focus it held
  glm::vec2 _pointer{};           // as the events so far left it
  bool _written = false;          // the columns are as the above say
  std::string _mistake;           // of its file read again, for the next cook
  std::vector<std::string> _unseen; // answers no terminal showed, for the next cook
};

} // namespace

VP_OPERATOR(Menus);
