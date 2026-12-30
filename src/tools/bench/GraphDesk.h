#pragma once

#include "contracts/Curve.h"
#include "contracts/Font.h"
#include "contracts/Graphs.h"
#include "contracts/Item.h"
#include "contracts/Label.h"
#include "contracts/Place.h"
#include "contracts/Preview.h"
#include "contracts/Rect.h"
#include "contracts/Relation.h"
#include "contracts/Typed.h"
#include "runtime/Text.h"
#include "runtime/View.h"
#include "tools/bench/Bench.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// A project's graph as a person meets it, with no GPU and no window: a project on disk,
// the graph part showing it, bound again as each line changes a param and cooked until it
// asks for no more, as the engine does a frame at a time, and the relations part beside
// it, which reads what links the files. The lines the graph sends take hold as the engine
// has them take hold; what other parts do with theirs is not played.

namespace VP::bench {

inline constexpr std::string_view graph_node = "ide.graph";
inline constexpr std::string_view second_node = "ide.graph2";
inline constexpr std::string_view reader_node = "ide.relations";
inline constexpr std::string_view terminal_node = "ide.terminal";
inline constexpr std::string_view pins_node = "ide.output.pins";

// The project's files, each path=text, beside a library it includes from and a view that
// hosts it, in one repository; and outside it a table of numbers a file of the game, as
// a tool writes one, which a graph's heat shows a column of.
inline std::vector<std::string> project_files() {
  return {
      "tables/sizes.tsv=# what each file of the game holds\npath\tlines\tunrun\n"
      "sim/Sim.comp\t6\t2\ndraw/Draw.vert\t1\t0\ndraw/Draw.frag\t1\t1\n"
      "draw/shade/Shade.comp\t2\tnone\nlone/Lone.frag\t1\t0\nnothere/Gone.frag\t9\t9\n",
      "tables/headed.tsv=# names in a row from a #, as a tool heads its table\n"
      "# file\tlines\nsim/Sim.comp\t6\n",
      "tables/plain.tsv=sim/Sim.comp\t6\n",
      "repo/.git/HEAD=ref: refs/heads/dev\n",
      "repo/README.md=[the game](game/view.vlp)\n",
      "repo/lib/Lib.h=#pragma once\n",
      "repo/start/view.vlp=[manifest]\nversion = 1\n",
      "repo/game/view.vlp=[manifest]\nversion = 1\n\n"
      "[node \"sim\"]\ninvocations = 64\n\n"
      "[node \"draw\"]\nvertex_count = 3\n\n"
      "[node \"draw.shade\"]\ninvocations = 64\n\n"
      "[node \"lone\"]\nvertex_count = 3\n\n"
      "[connection \"canvas\"]\nfrom = sim.canvas\nto = draw.picture\n\n"
      "[connection \"tone\"]\nfrom = draw.shade.tone\nto = draw.tone\n\n"
      "[view \"inner\"]\nfile = inner/view.vlp\n",
      "repo/game/sim/Sim.comp=// one\n// two\n#include \"../../lib/Lib.h\"\nvoid main() "
      "{\n"
      "  const float three = 3.0;\n}\n",
      "repo/game/draw/Draw.vert=void main() {}\n",
      "repo/game/draw/Draw.frag=void main() {}\n",
      "repo/game/draw/shade/Shade.comp=#include \"../../../lib/Lib.h\"\nvoid main() {}\n",
      "repo/game/lone/Lone.frag=void main() {}\n",
      "repo/game/notes.txt=a file of no node\n",
      "repo/game/wip/",
      "repo/game/inner/view.vlp=[manifest]\nversion = 1\n\n[node \"dot\"]\ninvocations = "
      "64\n",
      "repo/game/inner/dot/Dot.comp=void main() {}\n",
  };
}

// A step's words, split at the blanks.
inline std::vector<std::string> words_in(std::string_view step) {
  std::vector<std::string> words;
  for (std::size_t from = 0; from < step.size();) {
    const std::size_t end = std::min(step.find(' ', from), step.size());
    if (end > from)
      words.emplace_back(step.substr(from, end - from));
    from = end + 1;
  }
  return words;
}

// Numbers joined by a comma, as 40,-12.
inline std::optional<glm::vec2> pair_of(std::string_view text) {
  glm::vec2 pair{};
  const std::size_t comma = text.find(',');
  if (comma == text.npos)
    return std::nullopt;
  const std::string_view parts[] = {text.substr(0, comma), text.substr(comma + 1)};
  for (const int axis : {0, 1}) {
    const std::string_view part = parts[axis];
    const auto [end, wrong] =
        std::from_chars(part.data(), part.data() + part.size(), pair[axis]);
    if (wrong != std::errc() || end != part.data() + part.size())
      return std::nullopt;
  }
  return pair;
}

// What an upload holds, as its last cook left it.
template <class T, class Part>
std::vector<T> uploaded(const Running<Part> &node, std::string_view port) {
  for (std::size_t index = 0; index < node.bind.rooms.size(); ++index)
    if (node.bind.rooms[index].port == port) {
      std::vector<T> all(node.cook.used[index]);
      if (!all.empty())
        std::memcpy(all.data(), node.cook.written[index].data(), all.size() * sizeof(T));
      return all;
    }
  throw std::logic_error(std::format("the node has no upload {}", port));
}

template <class Graph, class Relations> class GraphDesk {
public:
  // The graph, and with two a second chained after it, which answers for both.
  GraphDesk(const Rows &rows, bool two, std::string_view params)
      : _home(planted(rows, project_files()) / "repo") {
    _ports["game"] = {
        {.node = "sim",
         .name = "canvas",
         .kind = "image",
         .writes = true,
         .joined = true},
        {.node = "sim", .name = "speed", .kind = "buffer", .holds = "float"},
        {.node = "draw", .name = "picture", .kind = "image", .joined = true},
        {.node = "draw",
         .name = "tone",
         .kind = "buffer",
         .holds = "float",
         .joined = true},
        {.node = "draw.shade",
         .name = "tone",
         .kind = "buffer",
         .writes = true,
         .holds = "float",
         .joined = true},
        {.node = "draw.shade", .name = "glow", .kind = "image", .writes = true},
    };
    _costs["game"] = {
        {.node = "sim", .cpu = 0.25f, .gpu = 1.5f, .cooks = true, .runs = true},
        {.node = "draw", .gpu = 0.5f, .runs = true, .timed = true, .barriers = 1},
        {.node = "draw.shade",
         .runs = true,
         .barriers = 1,
         .problem = "Shade.comp:2: a word it does not know"}};
    _names.emplace_back(graph_node);
    if (two)
      _names.emplace_back(second_node);
    for (const std::string &name : _names)
      _params[name] = {{"pins", std::string(pins_node)}};
    _params[std::string(reader_node)] = {{"docs", "docs"}};
    load();
    for (const std::string &name : _names)
      _graphs.emplace_back(std::make_unique<Running<Graph>>())->bind.node_name = name;
    _reader.bind.node_name = reader_node;
    _reader.bind.view_named = "ide";
    _reader.bind.folder_path = _home.string();
    _commands.now = "game";
    _commands.steps = 0;
    _commands.logged.emplace();
    _commands.listed = {"panel show <node>", "type <value>...", "menu [<value>...]"};
    _commands.answers = [this](std::string_view line) { return take(line); };
    _focus = graph_node;
    for (const std::string &word : words_in(params)) {
      const std::size_t equals = word.find('=');
      _params[_names.front()][word.substr(0, equals)] = word.substr(equals + 1);
      if (word.starts_with("project=")) // the part that reads for it follows it
        _params[std::string(reader_node)]["project"] = word.substr(equals + 1);
    }
    _changed = true;
    settle({});
    _sent.clear();
  }

  // A step a person takes, by its first word: a key, a key held or let go, the pointer
  // pressing, going or letting go, the wheel; ran, a line the terminal ran after what the
  // graph did; moves, deletes and writes, what lines and a person did to the project's
  // files, the last to what the graph keeps there; alone, why the lone stage draws
  // nothing; together and next, two lines, parted by a |, in one frame or the second in
  // the frame after, before anything cooks; or a line, to the view shown unless it names
  // one.
  std::string step(const std::string &text) {
    _sent.clear();
    std::string said;
    try {
      said = acted(text);
    } catch (...) {
      said = "refused: " + thrown();
    }
    std::string row = seen(said);
    if (!_sent.empty()) {
      row += row.empty() ? "sent" : "; sent";
      for (std::size_t at = 0; at < _sent.size(); ++at)
        row += (at == 0 ? " [" : "] [") + seen(_sent[at]);
      row += "]";
    }
    for (std::size_t at = 0; at < _graphs.size(); ++at) {
      const std::string called = at == 0 ? "" : " in the second";
      std::string &kept = _kept[at];
      if (std::string now = ini(at); now != kept) {
        kept = std::move(now);
        row += std::format("; keeps{} {}", called, escaped(kept));
      }
      std::string &drawn = _drawn[at];
      if (std::string now = seen(frame_of(*_graphs[at])); now != drawn) {
        drawn = std::move(now);
        row += std::format("; draws{} {}", called, drawn);
      }
      std::string &named = _named[at];
      if (std::string now = seen(place_of(*_graphs[at])); now != named) {
        named = std::move(now);
        row += std::format("; is{} at {}", called, named);
      }
    }
    for (const auto &graph : _graphs)
      for (const std::string &line : std::exchange(graph->cook.said, {}))
        row += "; logged " + seen(line);
    return row;
  }

private:
  using Params = std::map<std::string, std::string, std::less<>>;

  // The views as the files say, and the ide's as its params stand.
  void load() {
    for (const auto &[name, file] : {std::pair("", "start/view.vlp"),
                                     std::pair("game", "game/view.vlp"),
                                     std::pair("inner", "game/inner/view.vlp")}) {
      const std::string path = (_home / file).string();
      _views.insert_or_assign(name, _files.as_written(path));
      _views.at(name).name = name;
      _unfolded.insert_or_assign(name, _files.manifest(path));
      _unfolded.at(name).name = name;
    }
    _views.at("").children = {
        {.name = "ide", .file = _home / "ide/view.vlp", .where = {}},
        {.name = "game", .file = _home / "game/view.vlp", .where = {}}};
    _unfolded.at("").children = _views.at("").children;
    dress();
  }
  // The ide's own view: the graphs, chained, the part that reads for them, a terminal the
  // first is paired with and the output panel's pins.
  void dress() {
    View ide{.name = "ide", .file = _home / "ide/view.vlp"};
    for (const auto &[name, recipe] : {std::pair(graph_node, "graph"),
                                       std::pair(second_node, "graph"),
                                       std::pair(reader_node, "relations"),
                                       std::pair(terminal_node, "command-line"),
                                       std::pair(pins_node, "pins")}) {
      Node node{.name = std::string(name), .recipe = recipe};
      for (const auto &[key, value] : _params[node.name])
        node.params.push_back({.key = key, .value = value});
      ide.nodes.push_back(std::move(node));
    }
    ide.connections.push_back({.name = "place",
                               .from = {std::string(graph_node), "place"},
                               .to = {{std::string(terminal_node), "place"}}});
    if (_names.size() > 1)
      ide.connections.push_back({.name = "graphs",
                                 .from = {std::string(graph_node), "graphs"},
                                 .to = {{std::string(second_node), "before"}}});
    _views.insert_or_assign("ide", ide);
    _unfolded.insert_or_assign("ide", std::move(ide));
  }

  // A line sent, by the graph or a person: it takes hold as the engine takes it, a param
  // or the focus from the next frame, a graph's own line at once.
  std::string take(std::string_view line) {
    _sent.emplace_back(line);
    if (_sent.size() > 200)
      throw std::logic_error("the graph sends lines for ever");
    std::string view(*_commands.now);
    if (const std::size_t colon = line.find(": "); colon != line.npos) {
      view = line.substr(0, colon);
      line.remove_prefix(colon + 2);
    }
    const std::vector<std::string> words = words_in(line);
    if (line.starts_with("param set ")) {
      std::string value;
      for (std::size_t at = 4; at < words.size(); ++at)
        value += (at == 4 ? "" : " ") + words[at];
      _params[words.at(2)][words.at(3)] = value;
      _changed = true;
      dress(); // the view holds it at once, where a node binds a frame after
    } else if (line.starts_with("param unset ")) {
      if (_params[words.at(2)].erase(words.at(3)) == 0)
        throw std::runtime_error(std::format("{} sets no {}", words[2], words[3]));
      _changed = true;
      dress();
    } else if (words.front() == "focus") {
      _asked_focus = words.size() > 1 ? words[1] : std::string();
    } else if (line.starts_with("view switch")) {
      _asked_view = words.size() > 2 ? words[2] : std::string();
    } else if (const std::optional<FakeCall> call = own_call(line, view)) {
      FakeCall running = *call;
      _graphs.back()->called(running);
      std::string answer;
      for (const std::string &reply : running.replies)
        answer += (answer.empty() ? "" : "\n") + reply;
      return answer;
    }
    return {};
  }

  // A line of the graph's own commands, by the longest of their words it starts with, as
  // its last one registered them.
  std::optional<FakeCall> own_call(std::string_view line, const std::string &view) {
    const std::vector<std::string> &usages = _graphs.back()->bind.commands;
    std::optional<FakeCall> best;
    std::size_t longest = 0;
    for (std::size_t at = 0; at < usages.size(); ++at) {
      std::string_view named = usages[at];
      named = named.substr(0, std::min(named.find_first_of("<["), named.size()));
      while (named.ends_with(' '))
        named.remove_suffix(1);
      if (named.size() < longest || !line.starts_with(named) ||
          (line.size() > named.size() && line[named.size()] != ' '))
        continue;
      longest = named.size();
      best.emplace();
      best->running = {static_cast<std::uint32_t>(at)};
      best->words = words_in(line.substr(named.size()));
    }
    if (!best)
      return best;
    // A folder with a / in it counts from where the line was typed, as the engine hands
    // it on; a word alone is a name.
    if (line.starts_with("cd "))
      for (std::string &word : best->words)
        if (word != "/" && word.find('/') != word.npos)
          word = (_home / "game" / word).lexically_normal().string();
    best->views = _views;
    best->addresses = view;
    best->unfolded_view = _unfolded.at(view);
    best->addressed_ports = _ports[view];
    best->command_port = &_commands;
    best->file_port = &_files;
    best->from = _home / "game";
    return best;
  }

  std::string acted(const std::string &text) {
    const std::vector<std::string> words = words_in(text);
    const std::string &word = words.front();
    std::vector<Event> events;
    if (word == "key" || word == "hold" || word == "free") {
      for (const std::string &key : std::span(words).subspan(1)) {
        if (word != "free")
          events.push_back({.kind = Event::Kind::key, .down = true, .name = key});
        if (word != "hold")
          events.push_back({.kind = Event::Kind::key, .down = false, .name = key});
      }
    } else if (word == "press" || word == "twice" || word == "right" ||
               word == "middle") {
      _pointer = point_of(words, 1);
      events.push_back({.kind = Event::Kind::pointer, .at = _pointer});
      _button = word == "press" || word == "twice" ? "left" : word;
      events.push_back({.kind = Event::Kind::button,
                        .down = true,
                        .name = _button,
                        .presses = word == "twice" ? 2u : 1u});
    } else if (word == "to") {
      _pointer = point_of(words, 1);
      events.push_back({.kind = Event::Kind::pointer, .at = _pointer});
    } else if (word == "release") {
      events.push_back({.kind = Event::Kind::button, .down = false, .name = _button});
    } else if (word == "wheel") {
      events.push_back(
          {.kind = Event::Kind::wheel, .turn = {0.0f, std::stof(words.at(1))}});
    } else if (word == "away") {
      events.push_back({.kind = Event::Kind::focus, .down = false});
    } else if (word == "bar") { // the buttons past the layers', and what each sends
      std::string said;
      bool past = false;
      for (const VP_VIEW::Item &item :
           _graphs[_focus == second_node ? 1 : 0]->template port<VP_VIEW::Items>(
               "layers")) {
        if (past && !item.label.empty())
          said += std::format("{}{}{}{} > {}",
                              said.empty() ? "[" : "|",
                              item.label,
                              item.current ? ", lit" : "",
                              item.stuck ? ", stuck" : "",
                              item.command);
        past = past || item.label.empty();
      }
      return said + "]";
    } else if (word == "menu-shows") {
      _asked_focus = "ide.menus";
    } else if (word == "menu-shuts") {
      _asked_focus = graph_node;
    } else if (word == "ran") {
      ++*_commands.steps;
    } else if (word == "area") {
      _area.extent = glm::uvec2(*pair_of(words.at(1)));
    } else if (word == "cell") {
      _font.font.cell = glm::uvec2(*pair_of(words.at(1)));
    } else if (word == "frame") {
      settle({});
    } else if (word == "moves") {
      _files.moves = {{.from = (_home / "game" / words.at(1)).string(),
                       .to = words.size() > 2 ? (_home / "game" / words[2]).string()
                                              : std::string()}};
      cook({});
      _files.moves.clear();
      settle({});
    } else if (word == "deletes") {
      Files::remove((_home / "game" / words.at(1)).string());
    } else if (word == "writes") {
      Files::save((_home / "game" / kept_folder / kept_file).string(),
                  text.substr(word.size() + 1) + "\n");
    } else if (word == "alone") { // why the lone stage draws nothing
      _alone = text.substr(std::min(word.size() + 1, text.size()));
      _changed = true;
      settle({});
    } else if (word == "together" || word == "next") {
      const std::size_t bar = text.find(" | ");
      std::string said = answered(text.substr(word.size() + 1, bar - word.size() - 1));
      // As a frame begins: what the first line changed is bound, and read once it cooks.
      if (word == "next" && std::exchange(_changed, false)) {
        bind();
        _unread = true;
      }
      said += " | " + answered(text.substr(bar + 3));
      settle({});
      return said;
    } else if (word == "typed") { // in the field of its terminal, whose enter sent it
      _focus = terminal_node;
      const std::vector<Event> enter{
          {.kind = Event::Kind::key, .down = true, .name = "enter"}};
      for (const auto &graph : _graphs)
        graph->template port<VP_VIEW::Typed>("typed") = {.focus = _focus,
                                                         .events = enter};
      return ran(text.substr(word.size() + 1));
    } else {
      return ran(text);
    }
    settle(events);
    return {};
  }
  std::string ran(std::string_view line) {
    std::string answer = answered(line);
    settle({});
    return answer;
  }
  // What a person's line answers, itself not among those the graph sent.
  std::string answered(std::string_view line) {
    const auto own = static_cast<std::ptrdiff_t>(_sent.size());
    std::string answer;
    try {
      answer = take(line);
    } catch (...) {
      answer = "refused: " + thrown();
    }
    _sent.erase(_sent.begin() + own);
    return answer;
  }

  // Where a step points: a place in pixels, as 40,50; from where the pointer is, as by
  // 30,0; a curve, as curve 3; the ground, a corner of the area no box is at; or a label,
  // by its text or how it starts, as ...*, with after it which corner of the box it
  // names, as tl or br, or how far from its middle.
  glm::vec2 point_of(const std::vector<std::string> &words, std::size_t at) const {
    const std::string &word = words.at(at);
    if (const std::optional<glm::vec2> pixels = pair_of(word))
      return *pixels;
    if (word == "by")
      return _pointer + pair_of(words.at(at + 1)).value();
    if (word == "ground")
      return glm::vec2(area_of(focused()).offset) + 4.0f;
    if (word == "curve") { // by its place among those drawn, its middle
      const VP_VIEW::Curve curve =
          uploaded<VP_VIEW::Curve>(focused(), "curves").at(std::stoul(words.at(at + 1)));
      return (curve.from + curve.to) / 2.0f;
    }
    const VP_VIEW::Label label = label_of(word);
    const glm::vec2 middle =
        glm::vec2(label.offset) + glm::vec2(12.0f, 8.0f) * label.scale;
    if (words.size() == at + 1)
      return middle;
    if (const std::optional<glm::vec2> by = pair_of(words[at + 1]))
      return middle + *by;
    const VP_VIEW::Rect box = box_at(middle);
    const glm::vec2 low(box.offset);
    const glm::vec2 high = low + glm::vec2(box.extent);
    const std::string &corner = words[at + 1];
    return {corner.ends_with('l') ? low.x + 1.0f : high.x - 1.0f,
            corner.starts_with('t') ? low.y + 1.0f : high.y - 1.0f};
  }
  VP_VIEW::Label label_of(std::string_view text) const {
    for (const auto &[label, said] : labels(focused()))
      if (said == text ||
          (text.ends_with('*') && said.starts_with(text.substr(0, text.size() - 1))))
        return label;
    throw std::logic_error(std::format("no label says {}", text));
  }
  // The largest rect of a box a point is in, within the area.
  VP_VIEW::Rect box_at(glm::vec2 point) const {
    VP_VIEW::Rect found{};
    for (const VP_VIEW::Rect &rect : uploaded<VP_VIEW::Rect>(focused(), "rects"))
      if (VP_VIEW::contains(rect, point) &&
          rect.extent.x * rect.extent.y > found.extent.x * found.extent.y)
        found = rect;
    return found;
  }
  // The area a graph has, the second's at the right of the first's.
  VP_VIEW::Rect area_of(const Running<Graph> &graph) const {
    VP_VIEW::Rect area = _area;
    if (&graph != _graphs.front().get())
      area.offset.x += static_cast<std::int32_t>(area.extent.x);
    return area;
  }
  const Running<Graph> &focused() const {
    return *_graphs[_focus == second_node ? 1 : 0];
  }
  static std::vector<std::pair<VP_VIEW::Label, std::string>>
  labels(const Running<Graph> &graph) {
    const auto characters = uploaded<VP_VIEW::Character>(graph, "characters");
    std::vector<std::pair<VP_VIEW::Label, std::string>> all;
    for (const VP_VIEW::Label &label : uploaded<VP_VIEW::Label>(graph, "labels")) {
      std::string said;
      for (std::size_t at = 0; at < label.count; ++at)
        said += static_cast<char>(characters.at(label.first + at).code);
      all.emplace_back(label, std::move(said));
    }
    return all;
  }

  // Frames, the first with these events, until one asks for no other: a line's param and
  // a focus reach the graph a frame after the line, and a folder the frame after that,
  // once it is read.
  void settle(std::vector<Event> events) {
    constexpr int enough = 12;
    int quiet = 0;
    for (int frame = 0; frame < enough && quiet < 2; ++frame) {
      if (_asked_focus)
        _focus = *std::exchange(_asked_focus, std::nullopt);
      if (_asked_view)
        _commands.now = *std::exchange(_asked_view, std::nullopt);
      const bool changed = std::exchange(_changed, false);
      const bool reads = std::exchange(_unread, changed);
      if (changed)
        bind();
      if (reads || _read_for != *_commands.now)
        read();
      const std::size_t sent = _sent.size();
      cook(events);
      events.clear();
      quiet = changed || reads || _sent.size() != sent ? 0 : quiet + 1;
    }
  }
  void bind() {
    dress();
    std::vector<VP_VIEW::Graph *> before;
    for (const auto &graph : _graphs) {
      FakeBind &bind = graph->bind;
      bind.rooms.clear();
      bind.asked.clear();
      bind.view_named = "ide";
      bind.in_view = _views.at("ide");
      bind.params.assign(_params[bind.node_name].begin(), _params[bind.node_name].end());
      if (!before.empty())
        graph->template port<VP_VIEW::Graphs>("before") = before;
      graph->bound();
      before = graph->template port<VP_VIEW::Graphs>("graphs");
      graph->cook.views = {{"none", View{}}};
      graph->cook.lookup = nullptr;
      graph->cook.command_port = &_commands;
      graph->cook.file_port = &_files;
      graph->cook.opened = &_files.node_files;
      graph->cook.input_port = &_input;
      graph->cook.view_ports = _ports;
      graph->cook.view_costs = _costs;
      graph->cook.previews = {{"game:sim.canvas", 3}, {"game:draw.shade.glow", 4}};
      graph->cook.drawn_alone = {{"game:lone", {.image = 5, .refused = _alone}}};
      graph->cook.views = _views;
      graph->cook.unfolded_views = _unfolded;
      graph->template port<VP_VIEW::Relations>("relations").asked = asked();
    }
    _reader.bind.params.assign(_params[std::string(reader_node)].begin(),
                               _params[std::string(reader_node)].end());
    _reader.bind.in_view = _views.at("ide");
    _reader.bound();
    _reader.cook.command_port = &_commands;
    _reader.cook.file_port = &_files;
    _reader.cook.input_port = &_input;
    _reader.cook.views = _views;
    _reader.cook.unfolded_views = _unfolded;
  }
  std::string asked() const {
    const Params &params = _params.at(std::string(reader_node));
    const auto folder = params.find("folder");
    return folder == params.end()
               ? std::string()
               : std::filesystem::path(VP::unquoted(folder->second)).string();
  }
  // What the relations part reads, whole, the clock standing, as how many frames it takes
  // depends on the machine.
  void read() {
    _read_for = *_commands.now;
    constexpr int enough = 300;
    _reader.cook.said.clear();
    for (int frame = 0; frame < enough; ++frame) {
      _reader.cooked();
      if (std::ranges::any_of(_reader.cook.said, [](const std::string &line) {
            return line.find("read ") != line.npos;
          }))
        break;
    }
    for (const auto &graph : _graphs)
      graph->template port<VP_VIEW::Relations>("relations") =
          _reader.template port<VP_VIEW::Relations>("relations");
  }
  void cook(const std::vector<Event> &events) {
    _input.given = events;
    std::vector<Event> keys;
    for (const Event &event : events)
      if (event.kind == Event::Kind::key)
        keys.push_back(event);
    for (const auto &graph : _graphs) {
      graph->template port<VP_VIEW::Rect>("area") = area_of(*graph);
      graph->template port<VP_VIEW::Metrics>("font") = _font;
      graph->template port<VP_VIEW::Typed>("typed") = {.focus = _focus, .events = keys};
      graph->cook.previewed.clear();
      graph->cook.handed.clear();
      graph->cook.held = 0;
      graph->cook.size = {1000, 700}; // the window
      ++graph->cook.frame;
      graph->cooked();
    }
  }

  // What a graph keeps on disk, without its header, which says what the file is.
  std::string ini(std::size_t at) {
    const std::vector<VP_VIEW::Graph *> &graphs =
        _graphs.back()->template port<VP_VIEW::Graphs>("graphs");
    const std::string &file = graphs.at(at)->ini();
    if (file.empty() || !std::filesystem::exists(file))
      return {};
    std::string kept;
    const std::string text = _files.read(file);
    for (std::size_t from = 0; from < text.size();) {
      const std::size_t end = std::min(text.find('\n', from), text.size());
      const std::string line = text.substr(from, end - from);
      if (!line.empty() && !line.starts_with('#'))
        kept += (kept.empty() ? "" : ", ") + line;
      from = end + 1;
    }
    return kept;
  }

  // What a graph's last frame draws and hands on.
  std::string frame_of(Running<Graph> &graph) const {
    const glm::vec2 pan = graph.template value<glm::vec2>("pan");
    std::string all;
    const auto number = [&](float value) { all += std::format("{:.2f} ", value); };
    const auto rects = uploaded<VP_VIEW::Rect>(graph, "rects");
    for (const VP_VIEW::Rect &rect : rects) {
      all += std::format("r{},{} {}x{} {} {} ",
                         rect.offset.x,
                         rect.offset.y,
                         rect.extent.x,
                         rect.extent.y,
                         rect.role,
                         rect.blend_role);
      number(rect.blend);
      number(rect.clear);
    }
    const auto written = labels(graph);
    for (const auto &[label, said] : written) {
      all += std::format("l{},{} {}x{} {} {},{} {} ",
                         label.offset.x,
                         label.offset.y,
                         label.extent.x,
                         label.extent.y,
                         label.role,
                         label.cut.x,
                         label.cut.y,
                         said);
      number(label.scale);
    }
    for (const VP_VIEW::Character &character :
         uploaded<VP_VIEW::Character>(graph, "characters"))
      number(character.x);
    const auto curves = uploaded<VP_VIEW::Curve>(graph, "curves");
    for (const VP_VIEW::Curve &curve : curves) {
      all += std::format("c{} ", curve.role);
      if (curve.broken != 0) // so a frame of whole curves hashes as it did
        all += std::format("b{} ", curve.broken);
      for (const glm::vec2 end : {curve.from, curve.to, curve.leave, curve.arrive}) {
        number(end.x);
        number(end.y);
      }
    }
    const auto previews = uploaded<VP_VIEW::Preview>(graph, "previews");
    std::string images;
    for (const VP_VIEW::Preview &preview : previews)
      images += std::format("{}{} at {},{} {}x{} from {:.2f},{:.2f} to {:.2f},{:.2f}",
                            images.empty() ? "" : ", ",
                            preview.image,
                            preview.shown.x,
                            preview.shown.y,
                            preview.shown_extent.x,
                            preview.shown_extent.y,
                            preview.from.x,
                            preview.from.y,
                            preview.to.x,
                            preview.to.y);
    std::string text =
        std::format("{} rects, {} labels, {} curves #{:08x}, {} at {},{}",
                    rects.size(),
                    written.size(),
                    curves.size(),
                    hash_of(all) >> 32,
                    std::format("{:.4f}", graph.template value<float>("zoom")),
                    std::format("{:.2f}", pan.x),
                    std::format("{:.2f}", pan.y));
    if (!images.empty())
      text += ", images " + images;
    if (!graph.cook.previewed.empty() && images.empty())
      text += ", asking " + graph.cook.previewed.front();
    if (!graph.cook.handed.empty())
      text += ", handing " + graph.cook.handed.front();
    if (graph.cook.held != 0)
      text += ", holding the pointer";
    if (const auto &tip = graph.template port<VP_VIEW::Items>("tip"); !tip.empty()) {
      const auto &place = graph.template port<VP_VIEW::Rect>("tip-place");
      text += std::format(", tip {}x{} at {},{} {}",
                          place.extent.x,
                          place.extent.y,
                          place.offset.x,
                          place.offset.y,
                          items_of(tip));
    }
    return text;
  }
  // Where a graph is, by the folder it hands on, and its tab's words, each with the line
  // a press on it types.
  static std::string place_of(Running<Graph> &graph) {
    const std::string &folder = graph.template port<VP_VIEW::Place>("place").folder;
    return std::format("{} {}",
                       folder.empty() ? "no folder" : folder,
                       items_of(graph.template port<VP_VIEW::Items>("tabs")));
  }
  static std::string items_of(const VP_VIEW::Items &items) {
    std::string text;
    for (const VP_VIEW::Item &item : items) {
      text += std::format("{}{}", text.empty() ? "[" : "|", item.label);
      if (!item.command.empty())
        text += std::format(" > {}", item.command);
    }
    return text + "]";
  }

  // A path as a person reads it, from where vulpen started, which the cwd context moves,
  // or whole: <here> for the repository either way, and <there> for the folder it is in,
  // whose name counts the folders the process planted before.
  std::string seen(std::string text) const {
    const std::filesystem::path from_start =
        _home.lexically_proximate(std::filesystem::current_path());
    // The longer first, as the shorter may end it.
    if (from_start.begin() != from_start.end() && *from_start.begin() == "..")
      text = VP::bench::here(std::move(text), from_start);
    text = VP::bench::here(VP::bench::here(std::move(text), _home), from_start);
    return slashed(VP::bench::here(std::move(text), _home.parent_path(), "<there>"));
  }

  std::filesystem::path _home;
  SandboxFiles _files;
  FakeCommands _commands;
  FakeInput _input;
  std::map<std::string, View, std::less<>> _views;
  std::map<std::string, View, std::less<>> _unfolded;
  std::map<std::string, std::vector<NodePort>, std::less<>> _ports;
  std::map<std::string, std::vector<Cost>, std::less<>> _costs;
  std::map<std::string, Params, std::less<>> _params;
  std::vector<std::string> _names;
  std::vector<std::unique_ptr<Running<Graph>>> _graphs;
  Running<Relations> _reader;
  VP_VIEW::Rect _area{.offset = {100, 50}, .extent = {800, 600}};
  VP_VIEW::Metrics _font{.font = {.cell = {8, 16}, .base = {8, 16}}};
  std::vector<std::string> _sent;
  std::string _focus;
  std::optional<std::string> _asked_focus;
  std::optional<std::string> _asked_view;
  std::string _read_for = "nothing yet";
  bool _changed = false; // a param, which the next frame binds
  bool _unread = false;  // a folder, which the frame after that has read
  glm::vec2 _pointer{};
  std::string _button = "left";
  std::string _alone;
  std::array<std::string, 2> _kept;
  std::array<std::string, 2> _drawn;
  std::array<std::string, 2> _named;
};

} // namespace VP::bench
