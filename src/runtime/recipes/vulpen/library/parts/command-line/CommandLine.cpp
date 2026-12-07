// Longer than a file should be (CPP12): the line typed, its completion, its history and
// the rows above it are one part's job, and a part's class stays in one file's unnamed
// namespace, so two copies of the part in one binary never clash.
#include "contracts/Font.h"
#include "contracts/Item.h"
#include "contracts/Label.h"
#include "contracts/Palette.h"
#include "contracts/Place.h"
#include "contracts/Rect.h"
#include "contracts/Terminals.h"
#include "contracts/Typed.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Caret.h"
#include "shared/Fields.h"
#include "shared/Labels.h"
#include "shared/Params.h"
#include "shared/Presented.h"
#include "shared/Scroll.h"
#include "shared/Words.h"

#include <glm/common.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

// "When Jesus therefore had received the vinegar, he said, It is finished: and he bowed
// his head, and gave up the ghost." John 19:30

constexpr std::string_view clear_screen = "\x1b[2J\x1b[H"; // ANSI: erase it, then home
// Between the columns the terminal prints: a usage and what it does, or candidates.
constexpr std::string_view column_gap = "  ";
constexpr std::size_t help_depth = 2; // words a group's head holds at most: input key
constexpr std::string_view help_word = "help";
// What help says each command does, in the accent's blue apart from the commands' own
// words, so the column of commands reads at a glance.
constexpr std::uint32_t does_role = VP_VIEW::role("accent");
constexpr std::string_view prompt_end = "> ";
// What complete reads as a word not begun, since a line's words cannot be empty.
constexpr std::string_view no_word = "\"\"";
// After a usage's last placeholder: it takes one argument or more.
constexpr std::string_view one_or_more = "...";
constexpr std::string_view output_mark = "{out}"; // a node's lines, as the log marks them
constexpr std::string_view node_end = ": ";       // after the node a log line names
// How far in from a line typed the rows after it sit, so each line typed starts a block
// the rows it brought hang under.
constexpr std::uint32_t answer_indent = 2;
// What a row a node prints starts with, past its blanks, to show as a line it ran, as a
// line typed shows, or as a step it took, a dot before it, as the agent part prints them
// and answers ai; the dot is two bytes the font has no glyph for, so the row keeps * in
// their place.
constexpr std::string_view ran_mark = "> ";
constexpr std::string_view step_mark = "\xc2\xb7 ";
constexpr std::string_view step_kept = "* ";
// What starts an item of a list a node prints, whose further rows hang under its words;
// and a short row a node prints that ends in a colon heads those under it, as claude
// heads them, in a hue of its own.
constexpr std::string_view item_mark = "- ";
constexpr std::size_t heading_most = 48;
constexpr std::uint32_t heading_role = VP_VIEW::role("type");
// While a node works on what it prints next, as the agent part while claude thinks, dots
// run where its next row lands: none, then one more each dot_frames up to three, and
// again, counted from the frame it last printed, so rows that come close together show
// none between them. Frames count, as the caret's blink does, so a replay draws them
// alike (C01).
constexpr std::string_view waiting_dots = "...";
constexpr std::uint64_t dot_frames = 18; // 0.3 s each at the run's default 60 a second
// A span of a row between two of these shows as a line to type, as answers quote them.
constexpr char quote_mark = '`';
// Beside the blues of lines to type, two of the graph's layer colors: the build's orange
// for who speaks, a sticky word and its #tag, as ai #3, and a node's name over what it
// prints; and the docs' green for the > of a line that worked, as the error's red marks
// one refused.
constexpr std::uint32_t sticky_role = VP_VIEW::role("number");
constexpr std::uint32_t speaker_role = VP_VIEW::role("number");
constexpr std::uint32_t worked_role = VP_VIEW::role("string");
constexpr std::uint32_t refused_role = VP_VIEW::role("error");
// What a node prints, as claude's answers and the lines it ran, shows on a band of its
// own, a faint wash of the accent, a blank row of it above and below, so it stands apart
// from the lines typed and what they answered, and its text reads clear of its edges.
constexpr std::uint32_t spoken_role = VP_VIEW::role("accent");
constexpr float spoken_clear = 0.95f;
constexpr std::string_view tag_start = " #"; // a #tag after a sticky word
// The param naming the conversations a terminal holds a tab of, and the line a press on
// its own tab sends: the keys to the terminal, which shows that tab, its line as left, so
// the tab reads as the line it sends (V06).
constexpr std::string_view chats_param = "chats";
constexpr std::string_view own_line = "panel focus terminal";
// What starts a conversation's mark, as #3, at the head of what a node prints.
constexpr char conversation_mark = '#';
constexpr std::size_t runs_most = 16; // of color in a row; the rest in its last
// A step's dot: a third of a cell wide, and never less than two pixels, so it shows.
constexpr std::int32_t dot_share = 3;
constexpr std::int32_t dot_least = 2;
constexpr std::string_view find_prompt =
    "find: "; // the line a search's words are typed on
// The command a find bar sends its words to, unless its finds param names another.
constexpr std::string_view find_command = "find";
// Between a node's word and its value, as node add and node set take it, and the word
// whose values Tab lists: the log levels (V09).
constexpr char word_equals = '=';
constexpr std::string_view log_word = "log";
constexpr std::string_view param_word = "param"; // whose values Tab lists: the params
// How a line type brings goes in: run as if typed and sent, or begun for the person to
// finish, alone or with what may come next listed, as the terminals' contract names it.
using Way = VP_VIEW::Typing;
// The ports a terminal in a window chains by, the terminals before it and those it hands
// on, and the one a graph's place comes to.
constexpr std::string_view before_port = "before";
constexpr std::string_view terminals_port = "terminals";
constexpr std::string_view place_port = "place";
// What parts a typed path into folders: Windows takes \ beside /.
constexpr std::string_view separators =
    std::filesystem::path::preferred_separator == '/' ? "/" : "/\\";

// In a window: what it keeps, and how it lays out, in pixels.
constexpr std::size_t scrollback_rows = 1000; // the oldest go first (A03)
constexpr std::size_t history_lines = 100;
// The edits of the line typed that control with z takes back, the oldest going past them
// (A03); and that key, which with shift too makes one again.
constexpr std::size_t undo_room = 100;
constexpr std::string_view undo_key = "z";
// What it runs with no edit of the line to take back: the lines a person ran.
constexpr std::string_view undo_line = "undo";
constexpr std::string_view redo_line = "redo";
constexpr std::int32_t margin = 4; // around the text
constexpr std::uint32_t rule_width = 1;
constexpr std::size_t rows_most = 254; // shown at once, more than a tall window holds
// A row's runs of color, a Label each, and the prompt's and each field row's two.
constexpr std::uint32_t label_room = 6 * rows_most + 8;
// The ground, the rule above the field, the caret, the three bars' thumbs, the place
// pressed in the rows, the line under the reference pointed at, a row shown's band, its
// selection and its step's dot, and a field row's selection.
constexpr std::uint32_t rect_room = 9 + 4 * rows_most;
// The field of the line typed grows with the rows it wraps to, up to a third of the
// area's, and keeps at least the rows a drag of the rule above it left, which takes a
// press from a pixel above it down to the field, and shows lit and thicker while held or
// pointed at.
constexpr std::int32_t grow_share = 3;
constexpr std::int32_t rule_held = 2;
constexpr std::uint32_t character_room = 65536;

// A usage's words, split at its blanks as the command port splits a line.
std::vector<std::string_view> words_of(std::string_view text) {
  std::vector<std::string_view> words;
  for (std::size_t at = text.find_first_not_of(' '); at != std::string_view::npos;) {
    const std::size_t end = std::min(text.find(' ', at), text.size());
    words.push_back(text.substr(at, end - at));
    at = text.find_first_not_of(' ', end);
  }
  return words;
}

// A placeholder, or one in brackets, which a line may leave out.
bool placeholder(std::string_view word) {
  return word.starts_with('<') || word.starts_with('[');
}

// A usage's placeholder: what it stands for, without the brackets a line may leave it
// out by, and whether it takes more, standing for every word after it too, so
// [<node>...] is a <node> that repeats.
struct Kind {
  std::string_view name;
  bool more = false;
};

Kind kind_of(std::string_view word) {
  if (word.starts_with('[') && word.ends_with(']'))
    word = word.substr(1, word.size() - 2);
  const bool more = word.ends_with(one_or_more);
  if (more)
    word.remove_suffix(one_or_more.size());
  return {word, more};
}

// Where a line one word short of its usage lacks a node, or a view hosted: that word's
// place among the line's words, the first the usage may not leave out being of that
// kind; none for any other line. The usage is the one whose command words start the
// line, the longest, as the command port picks it.
struct Wanted {
  std::size_t at = 0;
  bool view = false;
};

std::optional<Wanted> wanted(std::span<const VP::Usage> usages,
                             std::span<const std::string_view> words) {
  std::vector<std::string_view> best;
  std::size_t named = 0; // its command words
  for (const VP::Usage &usage : usages) {
    std::vector<std::string_view> its = words_of(usage.usage);
    const auto count =
        static_cast<std::size_t>(std::ranges::find_if(its, placeholder) - its.begin());
    if (count <= named || count > words.size() ||
        !std::ranges::equal(std::span(its).first(count), words.first(count)))
      continue;
    best = std::move(its);
    named = count;
  }
  std::size_t needed = best.size() - named;
  if (needed > 0 && best.back().starts_with('['))
    --needed;
  if (named == 0 || words.size() - named + 1 != needed)
    return std::nullopt;
  for (std::size_t at = named; at < named + needed; ++at)
    if (const std::string_view kind = kind_of(best[at]).name;
        kind == "<node>" || kind == "<view>")
      return Wanted{at, kind == "<view>"};
  return std::nullopt;
}

// Whether the word after these may be a node or a view hosted, in a usage they fit as
// complete fits them: what the graph's selection names, so only there it stands in for
// a word not begun, and view load lists every project whatever box is selected.
bool selectable(std::span<const VP::Usage> usages,
                std::span<const std::string_view> words) {
  return std::ranges::any_of(usages, [&](const VP::Usage &usage) {
    std::vector<std::string_view> its = words_of(usage.usage);
    if (!its.empty() && kind_of(its.back()).more && its.size() <= words.size())
      its.resize(words.size() + 1, its.back());
    if (its.size() <= words.size() ||
        !std::ranges::equal(words,
                            std::span(its).first(words.size()),
                            [](std::string_view given, std::string_view word) {
                              return placeholder(word) || given == word;
                            }))
      return false;
    const std::string_view kind = kind_of(its[words.size()]).name;
    return kind == "<node>" || kind == "<view>";
  });
}

// Each line of a text, without its line breaks, as an answer or the log writes them.
std::vector<std::string_view> lines_of(std::string_view text) {
  std::vector<std::string_view> lines;
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    lines.push_back(text.substr(at, end - at));
    at = end + 1;
  }
  return lines;
}

// The folders and files where a path begun points, each as the whole word, from where the
// line asking counts, as its <file> would resolve: the folder a person typed it at, or
// for a <project>, where vulpen started, as its line resolves one. A name with a blank
// would split into two words, so it is left out, and a hidden one shows once the name
// begun starts with a dot, as in a shell. A folder that cannot be listed, as a file
// followed by /, is refused by the file port, naming why.
std::vector<std::string> paths(VP::Call &call, std::string_view begun, bool from_start) {
  const std::string_view folder = begun.substr(0, begun.find_last_of(separators) + 1);
  const bool hidden = begun.substr(folder.size()).starts_with('.');
  const std::string listed =
      from_start ? (std::filesystem::current_path() / folder).lexically_normal().string()
                 : call.resolved(folder);
  std::vector<std::string> paths;
  for (const std::string &name : call.files().list(listed))
    if ((hidden || !name.starts_with('.')) && name.find(' ') == std::string::npos)
      paths.push_back(std::string(folder).append(name));
  return paths;
}

// The folders a <folder> begun may become, as cd goes into them: by path, each as paths
// lists it, for a word naming a folder; else by name where the line counts from, as cd
// names the box showing it, with the views hosted there, whose boxes show beside the
// nodes. A name with a blank is left out, as a path's is.
std::vector<std::string> folders(VP::Call &call, std::string_view begun) {
  const bool typed = std::filesystem::path(begun).has_parent_path();
  std::vector<std::string> folders;
  for (std::string &path : paths(call, begun, false))
    if (path.ends_with('/'))
      folders.push_back(typed ? std::move(path) : path.substr(0, path.size() - 1));
  const auto bare = [](std::filesystem::path path) {
    path = path.lexically_normal();
    return path.has_filename() ? path : path.parent_path();
  };
  const VP::View &view = call.view();
  if (!typed && bare(call.resolved({})) == bare(view.file.parent_path()))
    for (const VP::Child &child : view.children)
      if (child.name.find(' ') == std::string::npos)
        folders.push_back(child.name);
  return folders;
}

// The names of the files the view holds, as a word naming no folder names one: its
// nodes', as it runs, each recipe unfolded. A name with a blank is left out, as a path's
// is.
std::vector<std::string> held(VP::Call &call) {
  std::vector<std::string> names;
  for (const VP::Node &node : call.unfolded().nodes)
    for (const std::string &file : node.files)
      if (file.find(' ') == std::string::npos)
        names.push_back(file);
  std::ranges::sort(names);
  names.erase(std::ranges::unique(names).begin(), names.end());
  return names;
}

// The ports a <port> may be, as node.port, as the view's nodes bound them: after a port
// a node writes, which the line names before, the loose ports the bind finds alike to
// it, else every port of its kind a node reads; before one, every port a node writes,
// and the windows of the views it hosts, as <view>:, as a connection starts from its
// writer.
std::vector<std::string> ports_for(VP::Call &call,
                                   std::span<const std::string_view> typed) {
  const std::span<const VP::NodePort> ports = call.ports();
  const auto named = [](const VP::NodePort &port) {
    return std::format("{}.{}", port.node, port.name);
  };
  const std::span<const std::string_view> before = typed.first(typed.size() - 1);
  const auto writer = std::ranges::find_if(ports, [&](const VP::NodePort &port) {
    return port.writes && std::ranges::find(before, named(port)) != before.end();
  });
  std::vector<std::string> names;
  if (writer != ports.end() && !writer->alike.empty())
    return writer->alike;
  for (const VP::NodePort &port : ports)
    if (writer == ports.end() ? port.writes : !port.writes && port.kind == writer->kind)
      names.push_back(named(port));
  for (const VP::Child &child : call.view().children)
    if (writer == ports.end())
      names.push_back(child.name + ':');
  return names;
}

// Every view hosted, at any depth, by the name a line addresses it with: those the start
// view hosts, then those each of them hosts, each once.
void hosted(VP::Call &call, std::string_view host, std::vector<std::string> &names) {
  if (const VP::View *const view = call.view(host))
    for (const VP::Child &child : view->children)
      if (std::ranges::find(names, child.name) == names.end()) {
        names.push_back(child.name);
        hosted(call, child.name, names);
      }
}

// The names a listing answers, past the folder it lists each under, as recipe list lists
// the library's recipes by kind and view list projects the projects in a folder grouping
// some: the names recipe drop and view load take. None where no part lists them.
std::vector<std::string> listed_names(VP::Call &call, std::string_view listing) {
  std::vector<std::string> names;
  try {
    const std::string listed = call.commands().send(listing);
    for (const std::string_view line : lines_of(listed))
      if (!line.empty())
        names.emplace_back(line.substr(line.rfind('/') + 1));
  } catch (const std::runtime_error &) {
  }
  return names;
}

// What a <recipe> may be, as recipe list lists them by their paths from the recipes'
// folder, the first folder of each its group: with no word begun the groups, each a
// folder, as custom/, so a menu shows them a word each and Tab goes into one, as into a
// folder; in a group, as vulpen/, its recipes as the group and the name; else the groups
// and the recipes by name, which recipe drop takes alike.
std::vector<std::string> recipes_for(VP::Call &call, std::string_view begun) {
  std::vector<std::string> names;
  const std::size_t slash = begun.find('/');
  const auto add = [&](std::string name) {
    if (std::ranges::find(names, name) == names.end())
      names.push_back(std::move(name));
  };
  std::vector<std::pair<std::string, std::string>> listed; // a group, a name
  try {
    const std::string answer = call.commands().send("recipe list");
    for (const std::string_view line : lines_of(answer))
      if (const std::size_t first = line.find('/'); first != std::string_view::npos)
        listed.emplace_back(line.substr(0, first), line.substr(line.rfind('/') + 1));
  } catch (const std::runtime_error &) {
  }
  for (const auto &[group, name] : listed)
    add(group + '/');
  if (begun.empty())
    return names;
  if (slash != std::string_view::npos)
    names.clear();
  for (const auto &[group, name] : listed) {
    if (name.empty())
      continue;
    if (slash == std::string_view::npos)
      add(name);
    else if (group == begun.substr(0, slash))
      add(std::format("{}/{}", group, name));
  }
  return names;
}

// The words a node takes, each up to its =, so Tab shows what node add and node set give;
// past log=, the levels it takes (V09).
std::vector<std::string> node_words(VP::Call &call,
                                    std::span<const std::string_view> typed,
                                    std::string_view begun) {
  std::vector<std::string> names;
  const std::string log = std::format("{}{}", log_word, word_equals);
  if (begun.starts_with(log)) {
    for (const std::string_view level : VP::level_names)
      names.push_back(log + std::string(level));
    return names;
  }
  // The params of the node a word typed names, as its files declare them and the bind
  // found them, each with its =, as param set's <key> lists them.
  if (const std::string param = std::format("{}{}", param_word, word_equals);
      begun.starts_with(param)) {
    for (const VP::NodePort &port : call.ports())
      if (port.kind == "value" && std::ranges::find(typed, port.node) != typed.end())
        names.push_back(std::format("{}{}{}", param, port.name, word_equals));
    return names;
  }
  for (const std::string_view word : VP::node_words)
    names.push_back(std::format("{}{}", word, word_equals));
  return names;
}

// What a placeholder stands for: the view's nodes, ports or connections, the views
// hosted, the params of the node named just before a key and the values its files
// declare, the types the file named just before a type may declare, and for a .cpp the
// fields of its node's shaders it may fill, named alone, the words a node takes, the
// recipes of the library, the folders cd goes into, the paths a word begun may become,
// or, for a word naming no folder, the projects or the files the view holds. Any other
// answers as itself.
std::vector<std::string> names(std::string_view word,
                               VP::Call &call,
                               std::span<const std::string_view> typed,
                               std::string_view begun) {
  const std::string_view kind = kind_of(word).name;
  std::vector<std::string> names;
  if (kind == "<word=value>") {
    names = node_words(call, typed, begun);
  } else if (kind == "<node>") {
    for (const VP::Node &node : call.view().nodes)
      names.push_back(node.name);
  } else if (kind == "<connection>") {
    for (const VP::Connection &connection : call.view().connections)
      names.push_back(connection.name);
  } else if (kind == "<key>" && typed.size() > 1) {
    const std::vector<VP::Node> &nodes = call.view().nodes;
    const std::string_view named = typed[typed.size() - 2];
    const auto node = std::ranges::find(nodes, named, &VP::Node::name);
    if (node != nodes.end())
      for (const VP::Param &param : node->params)
        names.push_back(param.key);
    // And the values its files declare that no param sets yet, as the bind found them.
    for (const VP::NodePort &port : call.ports())
      if (port.kind == "value" && port.node == named &&
          std::ranges::find(names, port.name) == names.end())
        names.emplace_back(port.name);
  } else if (kind == "<type>" && typed.size() > 1) {
    const std::filesystem::path file = call.resolved(typed[typed.size() - 2]);
    names = field_types(call.files(), file);
    for (std::string &field : free_fields(call.files(), file, call.view()))
      names.push_back(std::move(field));
  } else if (kind == "<view>") {
    hosted(call, {}, names);
  } else if (kind == "<recipe>") {
    names = recipes_for(call, begun);
  } else if (kind == "<folder>") {
    names = folders(call, begun);
  } else if (kind == "<port>") {
    names = ports_for(call, typed);
  } else if (kind == "<file>" || ((kind == "<project>" || kind == "<path>") &&
                                  std::filesystem::path(begun).has_parent_path())) {
    names = paths(call, begun, kind == "<project>");
  } else if (kind == "<project>") {
    names = listed_names(call, "view list projects");
  } else if (kind == "<path>") {
    names = held(call);
  } else {
    names.emplace_back(word);
  }
  return names;
}

// The longest start the words share.
std::string_view shared_start(std::span<const std::string_view> words) {
  std::string_view shared = words.front();
  for (const std::string_view word : words.subspan(1)) {
    const auto differs = std::ranges::mismatch(shared, word).in1;
    shared = shared.substr(0, static_cast<std::size_t>(differs - shared.begin()));
  }
  return shared;
}

// A log line's color: problems in their own, so they stand out as on the console; what
// a node writes as text, as what lines answer; and the engine's own muted, so the lines
// typed, their answers and the nodes' lines stand out from it.
std::uint32_t role_of(const VP::Logged &line) {
  if (line.level == VP::Level::error)
    return VP_VIEW::role("error");
  if (line.level == VP::Level::warn)
    return VP_VIEW::role("warning");
  return line.text.starts_with(output_mark) ? VP_VIEW::role("text")
                                            : VP_VIEW::role("muted");
}

// Where a terminal's text goes in its area, in pixels: the columns of text, where text
// starts, the top of the line typed, the rule above it, the bottom of the scrollback's
// rows, and their room. It has room for the prompt, a column to type in and a row of
// scrollback, or it shows nothing, as without a font.
struct Grid {
  std::int32_t columns = 0;
  std::int32_t left = 0;
  std::int32_t line = 0;
  std::int32_t rule = 0;
  std::int32_t bottom = 0;
  std::int32_t above = 0;
  bool room = false;
};

// What a row of the scrollback is, which its colors follow: a line typed, a node's name
// over what it printed, a line a node ran, a step it took, a row of help, the dots that
// wait for a node's next row, or any other.
enum class Look : std::uint8_t { plain, typed, speaker, ran, step, help, wait };

// A row of the scrollback: its text, the role its words show in, how many columns in from
// the rows' left it starts, and for a line typed, a line ran or a step, where the mark
// before its words ends, or for a row of help where what the command does starts, for an
// answer in columns where its last starts, which the pieces it wraps to hang under, how
// many bytes of its words a sticky word takes, the role of its > once its answer is
// known, the accent's until then, and whether a node printed it, which shows it on a
// band.
struct Shown {
  std::string text;
  std::uint32_t role = 0;
  std::uint32_t indent = 0;
  std::size_t lead = 0;
  std::size_t hang = 0;
  std::size_t head = 0;
  Look look = Look::plain;
  std::uint32_t mark = VP_VIEW::role("accent");
  bool spoken = false;
};

// A run of a row's color: the byte of its text it starts at, and its role; no_role draws
// nothing, as the * a step's dot is drawn over.
struct Tint {
  std::size_t from = 0;
  std::uint32_t role = 0;
};
constexpr std::uint32_t no_role = ~std::uint32_t{0};
using Tints = std::array<Tint, runs_most>;

// What a reference in a row is, which a press on it opens: a path, as src/x.cpp:12, an ID
// the ids param's files define, as V07, or a span between backticks, which a press tells
// apart as it opens it: a line to type, a path or a name.
enum class Points : std::uint8_t { path, id, quoted };

// A reference's bytes in its row, and what it is.
struct Reference {
  std::size_t from = 0;
  std::size_t to = 0;
  Points kind = Points::path;

  bool operator==(const Reference &) const = default;
};
constexpr std::size_t references_most = 16; // in a row; past them, none
using References = std::array<Reference, references_most>;
// Where the ids param's files define each ID: the file, and its row counted from one.
struct Defined {
  std::string file;
  std::size_t row = 0;
};
using Ids = std::map<std::string, Defined, std::less<>>;
// A reference in the scrollback, by its row counted from the first ever kept.
struct Pointed {
  std::size_t row = 0;
  Reference reference;

  bool operator==(const Pointed &) const = default;
};
// An ID's capitals, as V, RV or GLSL, and the two digits after them.
constexpr std::size_t id_letters_most = 4;
constexpr std::size_t id_digits = 2;
constexpr std::string_view capitals = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
constexpr std::string_view digits = "0123456789";
constexpr std::string_view bold = "**"; // around an ID where a file defines it

// What a path, an ID or the row and column after a path are made of.
bool path_byte(char byte) {
  const auto code = static_cast<unsigned char>(byte);
  return std::isalnum(code) != 0 || byte == '_' || byte == '.' || byte == '/' ||
         byte == '-' || byte == '~' || byte == ':';
}

// Whether a word names a file as a path does: a name with an extension after a folder,
// as src/x.cpp, or alone between backticks, then maybe :row and :column. A word with any
// other colon, as an address's https:, is none.
bool path_like(std::string_view word, bool quoted) {
  for (std::size_t colon = word.rfind(':'); colon != std::string_view::npos;
       colon = word.rfind(':')) {
    const std::string_view after = word.substr(colon + 1);
    if (after.empty() || after.find_first_not_of(digits) != std::string_view::npos)
      return false;
    word = word.substr(0, colon);
  }
  const std::size_t slash = word.rfind('/');
  if (slash == std::string_view::npos && !quoted)
    return false;
  const std::string_view name = word.substr(slash + 1); // npos + 1 is 0
  const std::size_t dot = name.rfind('.');
  return dot != std::string_view::npos && dot > 0 && dot + 1 < name.size();
}

// Whether a word is an ID, as V07 or RV10: capitals, then two digits.
bool id_like(std::string_view word) {
  const std::size_t letters = std::min(word.find_first_not_of(capitals), word.size());
  return letters >= 1 && letters <= id_letters_most &&
         word.size() == letters + id_digits &&
         word.substr(letters).find_first_not_of(digits) == std::string_view::npos;
}

// The references a row holds, in order: each span between backticks, whole; past them,
// each word that names a file as a path does, or an ID the ids define, as V07 in (V07).
// A stop or a colon a sentence ends with goes with the sentence.
std::size_t references_of(std::string_view text, const Ids &ids, References &found) {
  std::size_t count = 0;
  for (std::size_t at = 0; at < text.size() && count < found.size();) {
    if (text[at] == quote_mark) {
      const std::size_t close = text.find(quote_mark, at + 1);
      if (close == std::string_view::npos)
        break;
      if (close > at + 1)
        found[count++] = {at, close + 1, Points::quoted};
      at = close + 1;
      continue;
    }
    std::size_t end = at;
    while (end < text.size() && path_byte(text[end]))
      ++end;
    std::string_view word = text.substr(at, end - at);
    while (!word.empty() && (word.back() == '.' || word.back() == ':'))
      word.remove_suffix(1);
    if (path_like(word, false))
      found[count++] = {at, at + word.size(), Points::path};
    else if (id_like(word) && ids.contains(word))
      found[count++] = {at, at + word.size(), Points::id};
    at = std::max(end, at + 1);
  }
  return count;
}

// A row's runs, in order. A line typed shows its folder muted, its > in the accent, then
// its head as a line to type and the rest in its role, and a line a node ran alike from
// its >; a step leaves its * to the dot drawn over it, and a row of help shows its
// command as text; then, in any row but those first two, a span between backticks shows
// as a line to type, its ticks muted, while room is left for the whole span, so its
// color never runs on past it.
std::size_t runs_of(const Shown &row, const Ids &ids, Tints &runs) {
  std::size_t count = 0;
  const auto add = [&](std::size_t from, std::uint32_t role) {
    if (count < runs.size() && from <= row.text.size())
      runs[count++] = {from, role};
  };
  const std::uint32_t muted = VP_VIEW::role("muted");
  const std::uint32_t command = VP_VIEW::role("highlight");
  if (row.look == Look::typed || row.look == Look::ran) {
    if (row.lead >= prompt_end.size()) {
      add(0, muted);
      add(row.lead - prompt_end.size(), row.mark);
    }
    if (row.head > 0)
      add(row.lead, sticky_role);
    add(row.lead + row.head, row.role);
    return count;
  }
  if (row.look == Look::step)
    add(row.lead - step_kept.size(), no_role);
  if (row.look == Look::help)
    add(0, VP_VIEW::role("text"));
  add(row.lead, row.role);
  if (row.look == Look::speaker)
    return count;
  References found;
  const std::size_t made =
      references_of(std::string_view(row.text).substr(row.lead), ids, found);
  for (std::size_t at = 0; at < made && count + 4 <= runs.size(); ++at) {
    const auto [from, to, kind] = found[at];
    const bool quoted = kind == Points::quoted;
    add(row.lead + from, quoted ? muted : command);
    add(row.lead + from + (quoted ? 1 : 0), command);
    add(row.lead + to - (quoted ? 1 : 0), quoted ? muted : row.role);
    add(row.lead + to, row.role);
  }
  return count;
}

// A line typed, as an edit found it: its text and where its caret was.
struct Line {
  std::string text;
  std::size_t caret = 0;
};

// A place in the scrollback: its row, counted from the first row it ever kept, so rows
// dropped from its front leave a mark on its text, and a column of that row.
struct Mark {
  std::size_t row = 0;
  std::size_t column = 0;

  auto operator<=>(const Mark &) const = default;
};

// A row of the field as the line typed wraps in it: the bytes it shows, and whether a
// line break or the line's end follows them, so a caret at their end stays on it, where
// at the end of a row a wrap ends it is on the next.
struct Wrapped {
  std::size_t from = 0;
  std::size_t to = 0;
  bool ends = true;
};

// Where a row of text from a byte on ends that shows no more than its room: after the
// last blank in it or just past it, so a word that fills the row keeps it and the blank
// after it ends the row unseen; cut where no blank is, as in a word longer than a row.
std::size_t wrap_end(std::string_view text, std::size_t from, std::size_t room) {
  const std::size_t blank = text.substr(from, room + 1).find_last_of(' ');
  return blank == std::string_view::npos || blank == 0 ? from + room : from + blank + 1;
}

// The line typed as the field's rows, each of its lines wrapped to so many columns, as a
// field for words wraps them; into rows, whose room is reused (CPP10).
void wrap(std::string_view text, std::size_t columns, std::vector<Wrapped> &rows) {
  rows.clear();
  const std::size_t room = std::max<std::size_t>(columns, 1);
  for (std::size_t at = 0;;) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    std::size_t from = at;
    while (end - from > room) {
      const std::size_t to = wrap_end(text, from, room);
      rows.push_back({from, to, false});
      from = to;
    }
    rows.push_back({from, end, true});
    if (end == text.size())
      return;
    at = end + 1;
  }
}

// The last place of a field's row a caret may stand: its end, or before the blank or
// character a wrap ends it with, which the next row's start stands for.
std::size_t last_place(const Wrapped &row) {
  return row.ends || row.to == row.from ? row.to : row.to - 1;
}

// A row of the scrollback as the area shows it, which wraps it to fit: the row, counted
// from the first ever kept, the bytes of it this piece shows, and how many columns in
// from the rows' left they start.
struct Piece {
  std::size_t row = 0;
  Wrapped bytes;
  std::size_t indent = 0;
};

// The dots' first row, and who spoke last before them and whether it printed the newest
// row, so the dots go whole as another speaker's row comes.
struct Dots {
  std::size_t row = 0;
  std::string speaker;
  bool printing = false;
};

// What a tab of a terminal keeps of its own while another shows: its rows, as kept and as
// they wrap, where they scroll and what is selected, the dots, and the line typed in it,
// with its edits and its search. The tab shown keeps them in the members the code works
// on, so a row for a tab behind is traded in and out again (CommandLine::trade).
struct Tab {
  std::size_t chat = 0; // its conversation's number, as #3; 0 for the terminal's own
  std::deque<Shown> scrollback;
  std::string speaker;
  bool printing = false;
  bool helping = false;
  std::vector<std::string> waited;
  std::uint64_t waited_since = 0;
  Dots dots;
  std::optional<std::size_t> pending;
  std::uint64_t pending_frame = 0;
  std::size_t dropped = 0;
  std::deque<Piece> pieces;
  std::size_t wrapped_to = 0;
  Scroll scroll;
  Mark anchor;
  Mark end;
  bool selecting = false;
  bool marked = false;
  std::string line;
  std::size_t caret = 0;
  std::optional<std::size_t> from;
  std::vector<Wrapped> wrapped{Wrapped{}};
  Scroll field;
  std::pair<std::size_t, std::size_t> caret_shown;
  std::size_t first = 0;
  std::vector<Line> undone;
  std::vector<Line> redone;
  bool typing = false;
  std::size_t typed_to = 0;
  std::string draft;
  bool finding = false;
  std::string set_aside;
  std::string words;
  std::optional<Mark> found;
};

// A row as pieces as wide as the columns, the newest last, its words kept whole. The
// pieces after its first hang under its words, past a line's prompt or a step's dot, or
// under an answer's last column, while that leaves them half the columns, so a wrapped
// line still reads as one, and columns as columns.
void wrap_row(const Shown &row,
              std::size_t kept,
              std::size_t columns,
              std::deque<Piece> &pieces) {
  const std::string_view text = row.text;
  const std::size_t words = row.indent + std::max(row.lead, row.hang);
  const std::size_t hang = words < columns / 2 ? words : row.indent;
  for (std::size_t from = 0, indent = row.indent;; indent = hang) {
    const std::size_t room = columns > indent ? columns - indent : 1;
    if (text.size() - from <= room)
      return pieces.push_back({kept, {from, text.size(), true}, indent});
    const std::size_t to = wrap_end(text, from, room);
    pieces.push_back({kept, {from, to, false}, indent});
    from = to;
  }
}

// Where a row's last column starts, past a gap of blanks after its first words, as an
// answer lines its columns up, the card of ai or ls; none for a row of no columns.
std::size_t last_column(std::string_view line) {
  const std::size_t words = std::min(line.find_first_not_of(' '), line.size());
  const std::string_view kept = line.substr(0, line.find_last_not_of(' ') + 1);
  const std::size_t gap = kept.rfind(column_gap);
  return gap == std::string_view::npos || gap < words
             ? 0
             : std::min(kept.find_first_not_of(' ', gap), kept.size());
}

// A run of words at a place, a cell a character, in a role; none for no words.
void add_words(Labels &text,
               std::string_view words,
               glm::ivec2 at,
               glm::ivec2 cell,
               std::uint32_t role) {
  if (!words.empty())
    text.add({.offset = at,
              .extent = glm::uvec2(static_cast<std::uint32_t>(words.size()) *
                                       static_cast<std::uint32_t>(cell.x),
                                   static_cast<std::uint32_t>(cell.y)),
              .role = role},
             words);
}

// One line of input with history and completion, sent to the command port. The CLI, the
// terminal and the find bar are all this part, so each reaches Vulpen only through the
// command port; its on param says which it is. A line that names no view goes to the
// current view, which view switch moves, so a line needs no name and every log line
// still has one.
//
// Several terminals in a window chain as the editors do: each hands on the terminals a
// connection to its before brings, then itself, and the last of the chain registers the
// terminal's commands, handing each line to the terminal in focus, or the one whose graph
// is in focus, or the one of those in focus last. It alone tells the command port which
// views the log keeps to.
class CommandLine final : public VP::Operator, public VP_VIEW::Terminal {
  void bind(VP::Bind &node) override {
    const std::string on = node.param<std::string>("on");
    check_word("on", on, {"terminal", "window", "find"});
    _window = on != "terminal";
    _finder = on == "find";
    // The words a line may start with that stay typed for the next line, as ai, whose
    // words are to someone: so a conversation goes on without typing its word again.
    _sticky.clear();
    if (node.sets("sticky")) {
      std::string words = node.param<std::string>("sticky");
      std::ranges::replace(words, ',', ' ');
      for (const std::string_view word : words_of(words))
        _sticky.emplace_back(word);
    }
    // Only the one on the terminal registers help, complete and clear, as a command has
    // one owner; a terminal in a window sends them as it sends any line.
    if (!_window) {
      _help = node.command("help [<value>...]",
                           "lists every command, under the words it shares, and what "
                           "each does; given words, as view, the commands they start");
      _complete = node.command(
          "complete <value>...",
          "lists the words that may come next, the last word given being the start of "
          "one, or \"\" for one not begun");
      _clear = node.command("clear", "clears the terminal");
      return;
    }
    _area = &node.input<VP_VIEW::Rect>("area");
    _font = &node.input<VP_VIEW::Metrics>("font");
    _typed = &node.input<VP_VIEW::Typed>("typed");
    _name = node.name();
    _own_view = node.view_name();
    _project = node.sets(project_param)
                   ? std::optional(node.param<std::string>(project_param))
                   : std::nullopt;
    _rects = node.upload<VP_VIEW::Rect>("rects", rect_room);
    _labels = node.upload<VP_VIEW::Label>("labels", label_room);
    _characters = node.upload<VP_VIEW::Character>("characters", character_room);
    if (_finder) {
      _host = node.param<std::string>("host");
      _finds = node.sets("finds") ? node.param<std::string>("finds")
                                  : std::string(find_command);
      std::ranges::replace(_finds, ',', ' ');
      _rest = &node.output<VP_VIEW::Rect>("rest");
      return;
    }
    _title = node.param<std::string>("title");
    // The files whose rows define IDs, as **V07**, from the node's folder, which a press
    // on an ID opens at its row; read at the next cook.
    _id_files.clear();
    if (node.sets("ids")) {
      std::string files = node.param<std::string>("ids");
      std::ranges::replace(files, ',', ' ');
      for (const std::string_view file : words_of(files))
        _id_files.push_back(
            (std::filesystem::path(node.folder()) / file).lexically_normal().string());
    }
    _ids_read = false;
    // The least rows the field keeps, as a drag of the rule above it sets them.
    _rows = node.sets("rows") ? node.param<std::uint32_t>("rows") : 1;
    if (_rows == 0)
      throw std::runtime_error("param rows = 0: the field keeps one row at least");
    _tabs = &node.output<VP_VIEW::Items>("tabs");
    // The conversations it holds a tab of, as 3,5, which it names itself as they change,
    // so a desk's file and a replay bring their tabs back.
    hold_chats(node.sets(chats_param) ? numbers_in(node.param<std::string>(chats_param))
                                      : std::vector<std::size_t>());
    // A graph's place, which the prompt shows, when a connection brings it.
    _place =
        reached(node, place_port) ? &node.input<VP_VIEW::Place>(place_port) : nullptr;
    _graph = graph_of(node);
    _followed = false;
    name_tab();
    if (!chain(node))
      return;
    // type is the one way a key or a menu in the window runs a line a person could type,
    // so each shows here with what it answers, as if typed (V06).
    _type = node.command("type <value>...",
                         "runs a line here as if typed and sent: the rows show it and "
                         "what it answers, the history keeps it, and undo takes it back "
                         "as one step; how a key or a menu in the window runs a line, so "
                         "each shows here");
    _begin =
        node.command("type begin [<value>...]",
                     "types a line here for a person to finish, running nothing; a "
                     "last word \"\" ends it with a blank, as before a word not "
                     "begun; a line of a conversation, as ai #3, in that "
                     "conversation's tab; alone, shows the terminal's own tab and its "
                     "line as left");
    _list = node.command("type list <value>...",
                         "types a line here as type begin does, and lists the words that "
                         "may come next, as Tab lists them");
    _wait =
        node.command("type wait [<value>...]",
                     "shows dots running where a node's next row lands here, while it "
                     "works on it, as the agent part sends while claude thinks: the "
                     "node, then each of its conversations working, as #3, whose rows "
                     "show under its name and mark; alone, takes them away");
  }

  // The terminals before it come through a connection to its before, when one brings
  // them, and it hands them on with itself. Whether it is the last of the chain, whose
  // terminals no terminal node's before takes.
  bool chain(VP::Bind &node) {
    const std::span<const VP::Connection> connections = node.view().connections;
    _head = std::ranges::none_of(connections, [&](const VP::Connection &c) {
      return c.from.node == _name && c.from.port == terminals_port &&
             std::ranges::any_of(
                 c.to, [](const VP::Endpoint &to) { return to.port == before_port; });
    });
    _before = reached(node, before_port) ? &node.input<VP_VIEW::Terminals>(before_port)
                                         : nullptr;
    _terminals = &node.output<VP_VIEW::Terminals>(terminals_port);
    *_terminals = _before ? *_before : VP_VIEW::Terminals{};
    _terminals->push_back(this);
    return _head;
  }

  // The node a connection to its place comes from; empty for none.
  std::string graph_of(VP::Bind &node) const {
    for (const VP::Connection &connection : node.view().connections)
      if (std::ranges::any_of(connection.to, [&](const VP::Endpoint &to) {
            return to.node == _name && to.port == place_port;
          }))
        return connection.from.node;
    return {};
  }

  const std::string &name() const override {
    return _name;
  }

  const std::optional<std::string> &project() const override {
    return _project;
  }

  const std::string &graph() const override {
    return _graph;
  }

  void type(VP::Call &call, VP_VIEW::Typing typing) override {
    bring(call, typing);
  }

  // The terminal the focus names, or the one whose graph it names; none for none.
  VP_VIEW::Terminal *focused_by(std::string_view focus) const {
    if (focus.empty())
      return nullptr;
    const auto named =
        std::ranges::find_if(*_terminals, [&](const VP_VIEW::Terminal *each) {
          return each->name() == focus;
        });
    if (named != _terminals->end())
      return *named;
    const auto paired =
        std::ranges::find_if(*_terminals, [&](const VP_VIEW::Terminal *each) {
          return each->graph() == focus;
        });
    return paired == _terminals->end() ? nullptr : *paired;
  }

  // The terminal the chain's lines go to, of the desk shown, the one for the current
  // view, as a desk's panels never answer for another desk: the one in focus, or whose
  // graph is, or the one of those in focus last; else the desk's first, as a desk shows
  // before any of its terminals had the keys, so a line sent as it shows goes where a
  // person looks.
  template <class Find>
  VP_VIEW::Terminal &target(const Find &view_of, std::string_view current) {
    const auto shown = [&](const VP_VIEW::Terminal &terminal) {
      return desk_holds(view_of, terminal.project(), current);
    };
    for (const std::string &wanted : {_typed->focus, _last})
      if (VP_VIEW::Terminal *const terminal = focused_by(wanted);
          terminal && shown(*terminal))
        return *terminal;
    for (VP_VIEW::Terminal *const terminal : *_terminals)
      if (shown(*terminal))
        return *terminal;
    return *this;
  }

  // Whether a connection reaches a port of its, as one it may go without.
  bool reached(VP::Bind &node, std::string_view port) const {
    return std::ranges::any_of(
        node.view().connections, [&](const VP::Connection &connection) {
          return std::ranges::any_of(connection.to, [&](const VP::Endpoint &to) {
            return to.node == _name && to.port == port;
          });
        });
  }

  void cook(VP::Cook &frame) override {
    if (_finder)
      return find_bar(frame);
    follow(frame);
    if (_window && _head && focused_by(_typed->focus))
      _last = _typed->focus;
    if (!_window || _head)
      keep_log(frame);
    if (_window)
      in_window(frame);
    else
      on_terminal(frame);
  }

  // The log keeps to the view lines go to and the views it hosts, so with views running
  // side by side, the terminal vulpen was started from and the rows here show the one
  // worked on, and every view's problems; told only when they change, so a frame
  // allocates nothing for them.
  void keep_log(VP::Cook &frame) {
    const VP::View *const followed = _view.empty() ? nullptr : frame.view(_view);
    const std::span<const VP::Child> inside =
        followed ? std::span(followed->children) : std::span<const VP::Child>();
    const std::size_t count = _view.empty() ? 0 : 1 + inside.size();
    bool same = _kept.size() == count && (count == 0 || _kept.front() == _view);
    for (std::size_t at = 0; same && at < inside.size(); ++at)
      same = _kept[at + 1] == inside[at].name;
    if (same)
      return;
    _kept.clear();
    if (!_view.empty())
      _kept.push_back(_view);
    for (const VP::Child &child : inside)
      _kept.push_back(child.name);
    frame.commands().keep_log_to(_kept);
  }

  // Lines go to the command port's current view, which view switch moves, so both
  // terminals, the graph and the output panel follow one; found again once it changed,
  // as a line typed may change it. The prompt names its folder from where vulpen
  // started, as a shell names one, or where a graph is, as a connection to its place
  // brings it, the folder shown or a node's whose inside shows; the view vulpen started
  // with has none to show. A line typed counts its relative paths from that folder, as a
  // shell does, and with none from where vulpen started, as it counts a project's always.
  void follow(VP::Cook &frame) {
    const std::string_view now = frame.commands().current();
    const bool moved = _place && _place->folder != _placed;
    if (_followed && now == _view && !moved)
      return;
    _followed = true;
    _view = now;
    if (_place)
      _placed = _place->folder;
    const VP::View *const view = frame.view(_view);
    const std::filesystem::path folder = !_placed.empty() ? std::filesystem::path(_placed)
                                         : _view.empty() || !view
                                             ? std::filesystem::path()
                                             : view->file.parent_path();
    _folder = folder.empty() ? std::string()
                             : folder.lexically_proximate(std::filesystem::current_path())
                                   .generic_string();
    name_tab();
  }

  // The CLI: each line typed or piped in runs, and what it answers prints. The end of the
  // input ends the run while no window is open, so a run a launcher gives no input still
  // shows its window.
  void on_terminal(VP::Cook &frame) {
    VP::TerminalPort &terminal = frame.terminal();
    if (terminal.typed())
      return typing(frame, terminal);
    const std::span<const std::string> lines = terminal.lines();
    for (const std::string &line : lines)
      for (const std::string &each : filled(frame, line))
        if (const std::string answer = run(frame, each); !answer.empty())
          terminal.print(answer);
    // No input is left to answer a refusal, so a project's files go back as its last
    // view save left them, as a script that kept nothing leaves them.
    if (terminal.ended() && !frame.input().windowed()) {
      terminal.prompt(
          "\n"); // ends the prompt's line, as a shell does at the end of input
      frame.commands().send("quit force");
    } else if (!lines.empty() || !_prompted) {
      terminal.prompt(prompt());
      _prompted = true;
    }
  }

  // A person at the terminal: each key edits the line as in a window, and the line is
  // drawn again after the keys, and after the log, which prints in its place. control+c
  // ends the run, as its signal did, and control+d on an empty line, as the end of input
  // does.
  void typing(VP::Cook &frame, VP::TerminalPort &terminal) {
    _terminal = &terminal;
    const std::span<const VP::Event> keys = terminal.keys();
    bool ends = terminal.ended();
    for (const VP::Event &event : keys) {
      const bool empty = _line.empty();
      edit(frame, event);
      ends = ends || (_control && event.down &&
                      (event.name == "c" || (event.name == "d" && empty)));
    }
    if (ends)
      frame.commands().send("quit");
    else if (!keys.empty() || !frame.commands().log().empty() || !_prompted)
      terminal.line(prompt() + _line, prompt().size() + _caret);
    _prompted = true;
    _terminal = nullptr;
  }

  // The log since the frame before and the keys pressed, then all of it drawn anew. With
  // no room it takes no keys, so a line never runs where nobody sees it typed. A key let
  // go while another part had the focus never came, so out of focus control counts as up.
  void in_window(VP::Cook &frame) {
    fit(0);
    _frame = frame.index();
    if (!std::exchange(_ids_read, true))
      read_ids(frame);
    for (const VP::Logged &line : frame.commands().log())
      route(line);
    // No refusal in the log of the frame after it: the line worked.
    each_tab([&](std::size_t) {
      if (_pending && _pending_frame != _frame)
        settle(worked_role);
    });
    take(frame);
    point(frame);
    if (_selecting)
      drift();
    if (!focused())
      _control = false;
    if (grid().room)
      for (const VP::Event &event : _typed->to(_name))
        edit(frame, event);
    each_tab([&](std::size_t) {
      if (!_waited.empty() &&
          (_scrollback.empty() || _scrollback.back().look != Look::wait))
        keep_dots();
    });
    lay_out(frame);
  }

  // A log line to the tabs it belongs in: a conversation's row to its tab and the
  // terminal's own, where this terminal holds its tab, else, while no terminal does, to
  // the own tab of the last of the chain, which a conversation begun with no terminal
  // to show it, as on the CLI, comes to; a warning or an error to the own tab and the
  // tab shown, so no refusal hides behind a tab (A02); any other to the own tab.
  void route(const VP::Logged &line) {
    const std::size_t chat = chat_of(line);
    if (chat > 0 && !tab_of(chat)) {
      if (_head && std::ranges::none_of(*_terminals, [&](const VP_VIEW::Terminal *each) {
            return std::ranges::find(each->chats(), chat) != each->chats().end();
          }))
        in_tab(0, [&] { show_logged(line); });
      return;
    }
    in_tab(0, [&] { show_logged(line); });
    const std::size_t also = chat > 0                        ? chat
                             : line.level <= VP::Level::warn ? _shown_chat
                                                             : 0;
    if (also > 0)
      in_tab(also, [&] { show_logged(line); });
  }

  // The conversation a node's row is of, by the mark at its head, as #3; 0 for none.
  static std::size_t chat_of(const VP::Logged &line) {
    const std::string_view text = line.text;
    const std::size_t named = text.find(node_end);
    if (line.level <= VP::Level::warn || !text.starts_with(output_mark) ||
        named == std::string_view::npos)
      return 0;
    const std::string_view printed = text.substr(named + node_end.size());
    const std::size_t mark = mark_of(printed);
    return mark == 0 ? 0 : number_in(printed.substr(1, mark - 1));
  }

  // Each of its tabs in turn, with its conversation's number, the members holding it for
  // the call.
  template <class Do> void each_tab(const Do &does) {
    for (std::size_t at = 0; at < _kept_tabs.size(); ++at) {
      const std::size_t chat = _kept_tabs[at].chat;
      in_tab(chat, [&] { does(chat); });
    }
  }

  // A tab's own state in the members for the call, traded in and out again where another
  // shows; nothing for a conversation it holds no tab of.
  template <class Do> void in_tab(std::size_t chat, const Do &does) {
    if (chat == _shown_chat)
      return does();
    Tab *const tab = tab_of(chat);
    if (!tab)
      return;
    trade(*tab);
    does();
    trade(*tab);
  }

  Tab *tab_of(std::size_t chat) {
    const auto found = std::ranges::find(_kept_tabs, chat, &Tab::chat);
    return found == _kept_tabs.end() ? nullptr : &*found;
  }

  // The tab shown from now: its state in the members, the one shown before's kept; what
  // the pointer was over goes, as it was over the other tab's rows.
  void show_tab(std::size_t chat) {
    if (chat == _shown_chat || !tab_of(chat))
      return;
    trade(*tab_of(_shown_chat));
    trade(*tab_of(chat));
    _shown_chat = chat;
    _hovered.reset();
    _pressed_on.reset();
    _line_pressed.reset();
    _recalled = _history.size();
    name_tab();
  }

  // The members a tab keeps, as the tab shown's, and the tab's as kept, each taking the
  // other's place.
  void trade(Tab &tab) {
    using std::swap;
    swap(tab.scrollback, _scrollback);
    swap(tab.speaker, _speaker);
    swap(tab.printing, _printing);
    swap(tab.helping, _helping);
    swap(tab.waited, _waited);
    swap(tab.waited_since, _waited_since);
    swap(tab.dots, _dots);
    swap(tab.pending, _pending);
    swap(tab.pending_frame, _pending_frame);
    swap(tab.dropped, _dropped);
    swap(tab.pieces, _pieces);
    swap(tab.wrapped_to, _wrapped_to);
    swap(tab.scroll, _scroll);
    swap(tab.anchor, _anchor);
    swap(tab.end, _end);
    swap(tab.selecting, _selecting);
    swap(tab.marked, _marked);
    swap(tab.line, _line);
    swap(tab.caret, _caret);
    swap(tab.from, _from);
    swap(tab.wrapped, _wrapped);
    swap(tab.field, _field);
    swap(tab.caret_shown, _caret_shown);
    swap(tab.first, _first);
    swap(tab.undone, _undone);
    swap(tab.redone, _redone);
    swap(tab.typing, _typing);
    swap(tab.typed_to, _typed_to);
    swap(tab.draft, _draft);
    swap(tab.finding, _finding);
    swap(tab.set_aside, _set_aside);
    swap(tab.words, _words);
    swap(tab.found, _found);
  }

  // The tabs its chats param names from now: one made for each new to it, its line begun
  // as the conversation's, one gone for each no longer named, the own tab shown where it
  // was the one shown.
  void hold_chats(std::vector<std::size_t> chats) {
    if (std::ranges::find(chats, _shown_chat) == chats.end())
      show_tab(0);
    std::erase_if(_kept_tabs, [&](const Tab &tab) {
      return tab.chat != 0 && std::ranges::find(chats, tab.chat) == chats.end();
    });
    for (const std::size_t chat : chats)
      if (!tab_of(chat))
        _kept_tabs.push_back(new_tab(chat));
    _chats = std::move(chats);
    name_tab();
  }

  // A conversation's tab, its line begun as the conversation's: its sticky word and mark.
  Tab new_tab(std::size_t chat) const {
    Tab tab{.chat = chat, .line = std::format("{} ", chat_line(chat))};
    tab.caret = tab.line.size();
    return tab;
  }

  // The line that goes to a conversation, as ai #3, which a press on its tab sends.
  std::string chat_line(std::size_t chat) const {
    return std::format("{}{}{}", _sticky.empty() ? "" : _sticky.front(), tag_start, chat);
  }

  // The conversation a begun line is of, by a sticky word's #tag, as ai #3; 0 for none.
  std::size_t chat_begun(std::string_view line) const {
    const std::vector<std::string_view> words = words_of(line);
    if (words.size() < 2 || std::ranges::find(_sticky, words[0]) == _sticky.end() ||
        !words[1].starts_with(conversation_mark))
      return 0;
    return number_in(words[1].substr(1));
  }

  static std::size_t number_in(std::string_view digits_of) {
    std::size_t number = 0;
    const auto [past, failed] =
        std::from_chars(digits_of.data(), digits_of.data() + digits_of.size(), number);
    return failed == std::errc() && past == digits_of.data() + digits_of.size() ? number
                                                                                : 0;
  }

  // A chats param's numbers, as 3,5; a word that is no number is passed over.
  static std::vector<std::size_t> numbers_in(std::string_view text) {
    std::vector<std::size_t> numbers;
    for (std::size_t at = 0; at <= text.size();) {
      const std::size_t end = std::min(text.find(',', at), text.size());
      if (const std::size_t number = number_in(text.substr(at, end - at)); number > 0)
        numbers.push_back(number);
      at = end + 1;
    }
    return numbers;
  }

  // The line that names the conversations a terminal holds a tab of in its chats param,
  // or none.
  std::string chats_line(std::string_view terminal,
                         std::span<const std::size_t> chats) const {
    std::string named;
    for (const std::size_t chat : chats)
      named.append(named.empty() ? "" : ",").append(std::to_string(chat));
    return named.empty()
               ? std::format("{}: param unset {} {}", _own_view, terminal, chats_param)
               : std::format(
                     "{}: param set {} {} {}", _own_view, terminal, chats_param, named);
  }

  // A press in its area gives it the focus, so typing goes where the pointer was, and one
  // on the rows above the line starts a selection there, which a drag stretches, or with
  // shift held stretches the one from the place pressed before, however far the rows
  // scrolled since; in the order the events came, so a press is tested where the pointer
  // was then. A press on a scroll bar only scrolls; a right press with text selected
  // opens the menus' selection. The wheel scrolls across as it turns sideways, or with
  // shift held.
  void point(VP::Cook &frame) {
    const Grid grid = this->grid();
    for (const VP::Event &event : frame.input().events()) {
      const bool inside = VP_VIEW::contains(*_area, _pointer);
      if (event.kind == VP::Event::Kind::pointer) {
        pointed(event.at, grid);
      } else if (event.kind == VP::Event::Kind::wheel && inside && grid.room) {
        wheeled(event.turn, grid);
      } else if (event.kind == VP::Event::Kind::button && event.name == "right" &&
                 event.down && inside && (_anchor != _end || _from)) {
        // The menus offer what copies the selection, the focus here first, so copy
        // reaches this terminal once the menu gives the focus back.
        if (!focused())
          frame.commands().send(std::format("focus {}", _name));
        frame.commands().send(std::format("menu selection for {}", _name));
      } else if (event.kind == VP::Event::Kind::key && event.name == "shift") {
        _shift_held = event.down;
      } else if (event.kind == VP::Event::Kind::focus && !event.down) {
        _shift_held = false; // let go while the window had no focus, which no event says
      } else if (event.kind == VP::Event::Kind::button && event.name == "left") {
        if (event.down)
          pressed(frame, event.presses, grid, inside);
        else
          let_go(frame);
      }
    }
  }

  // What the pointer holds follows it: a bar's thumb, the rule above the field, a
  // selection of the rows or of the line typed.
  void pointed(glm::vec2 at, const Grid &grid) {
    _pointer = at;
    const VP_VIEW::Rect rows = rows_area(grid);
    _scroll.drag(_pointer, _scroll.track(rows));
    _field.drag(_pointer, _field.track(field_area(grid)));
    if (_dividing)
      divide();
    if (_selecting)
      _end = mark_at(grid);
    if (_line_pressed)
      drag_line();
    _hovered = reference_at(grid);
  }

  // Over the field the wheel scrolls its rows; over the rows, theirs, which wrap, so
  // none scroll across.
  void wheeled(glm::vec2 turn, const Grid &grid) {
    if (_pointer.y >= static_cast<float>(grid.rule))
      return _field.wheel(turn.y);
    _scroll.wheel(turn.y);
  }

  // A press on a bar only scrolls, and one on the rule above the field holds it; else a
  // press on the field puts the caret, and one on the rows starts a selection there.
  void pressed(VP::Cook &frame, std::uint32_t presses, const Grid &grid, bool inside) {
    const VP_VIEW::Rect rows = rows_area(grid);
    if (inside && grid.room &&
        (_scroll.press(_pointer, _scroll.track(rows)) ||
         _field.press(_pointer, _field.track(field_area(grid)))))
      return;
    _dividing = inside && grid.room && on_rule(grid);
    _rows_held = _rows;
    if (_dividing)
      return;
    if (VP_VIEW::contains(_line_row, _pointer))
      press_line(presses);
    _selecting = inside && grid.room && !_scrollback.empty() &&
                 _pointer.y < static_cast<float>(grid.rule);
    if (inside) {
      const Mark at = _selecting ? mark_at(grid) : _end;
      if (!(_selecting && _shift_held && _marked))
        _anchor = at;
      _end = at;
      _marked = _selecting;
    }
    if (_selecting && presses > 1)
      select_run(grid, presses);
    _pressed_on =
        _selecting && presses == 1 && !_shift_held ? reference_at(grid) : std::nullopt;
    if (inside && !focused())
      frame.commands().send(std::format("focus {}", _name));
  }

  // Letting go ends what a press held. The rule let go where it was not pressed sends
  // param set, as the split part's seam does, so the log keeps one line a drag and a
  // replay leaves the field as tall (V08).
  void let_go(VP::Cook &frame) {
    _scroll.release();
    _field.release();
    _line_pressed.reset();
    _selecting = false;
    if (const auto on = std::exchange(_pressed_on, std::nullopt);
        on && _anchor == _end && reference_at(grid()) == on)
      open_reference(frame, *on);
    if (std::exchange(_dividing, false) && _rows != _rows_held)
      frame.commands().send(
          std::format("{}: param set {} rows {}", _own_view, _name, _rows));
  }

  // Whether the pointer is on the rule above the field: from a pixel above it down to
  // where the field starts.
  bool on_rule(const Grid &grid) const {
    return VP_VIEW::contains(*_area, _pointer) &&
           _pointer.y >= static_cast<float>(grid.rule - 1) &&
           _pointer.y < static_cast<float>(grid.line);
  }

  // The rows the field keeps as the rule is dragged: as many as fit between the pointer
  // and the area's bottom.
  void divide() {
    const auto cell = static_cast<float>(_font->font.cell.y);
    if (cell <= 0.0f)
      return;
    const auto bottom = static_cast<float>(
        _area->offset.y + static_cast<std::int32_t>(_area->extent.y) - 2 * margin);
    const float rows = std::round((bottom - _pointer.y) / cell);
    _rows = static_cast<std::uint32_t>(
        std::clamp(rows, 1.0f, static_cast<float>(field_most())));
  }

  // Each frame a drag selects with the pointer above or below the rows shown, they
  // scroll on, as the editor's do, and the selection with them.
  void drift() {
    const Grid grid = this->grid();
    const std::size_t shown = rows_from_first(grid);
    if (!grid.room || shown == 0)
      return;
    const auto cell = static_cast<float>(_font->font.cell.y);
    const float bottom = static_cast<float>(grid.bottom);
    const float cells = (_pointer.y - bottom) / cell + static_cast<float>(shown);
    const float past =
        std::min(cells, 0.0f) + std::max(cells - static_cast<float>(shown), 0.0f);
    if (past == 0.0f)
      return;
    _scroll.drift(past);
    _end = mark_at(grid);
  }

  // The second press in a row selects the word pressed, and any more the row; a drag
  // leaves either as it is.
  void select_run(const Grid &grid, std::uint32_t presses) {
    const Mark pressed = mark_at(grid, true);
    const std::string &row = _scrollback[pressed.row - _dropped].text;
    const auto [from, to] = presses == 2 ? word_at(row, pressed.column)
                                         : std::pair{std::size_t{0}, row.size()};
    _anchor = {pressed.row, from};
    _end = {pressed.row, to};
    _selecting = false;
  }

  // The place nearest the pointer in the rows shown: the row it is on, or the nearest,
  // and the boundary between characters closest to it in the piece of it shown there, as
  // a press puts the editor's caret; or with character, the start of the character it is
  // on.
  Mark mark_at(const Grid &grid, bool character = false) const {
    const glm::vec2 cell(_font->font.cell);
    const std::size_t shown = rows_from_first(grid);
    if (shown == 0) // cleared, or given no room, while dragged
      return _end;
    const glm::vec2 from(static_cast<float>(grid.left),
                         static_cast<float>(grid.bottom) -
                             static_cast<float>(shown) * cell.y);
    const glm::vec2 cells = (_pointer - from) / cell;
    const float down = std::isfinite(cells.y) ? std::floor(cells.y) : 0.0f;
    const auto row =
        static_cast<std::size_t>(std::clamp(down, 0.0f, static_cast<float>(shown - 1)));
    const Piece &piece = _pieces[_scroll.first() + row];
    const float across = (character ? std::floor(cells.x) : std::round(cells.x)) -
                         static_cast<float>(piece.indent);
    const std::size_t column =
        piece.bytes.from + static_cast<std::size_t>(std::max(0.0f, across));
    return {piece.row, std::min(column, last_place(piece.bytes))};
  }

  // Of the scrollback, as many of its newest rows as fit above the line, and as Labels
  // the line leaves.
  std::size_t rows_shown(const Grid &grid) const {
    const auto rows = grid.above / static_cast<std::int32_t>(_font->font.cell.y);
    return std::min({static_cast<std::size_t>(rows), _pieces.size(), rows_most});
  }

  // Of those, the ones from the first the scroll shows: the scroll was fit to the rows
  // and the area as they were, and a row past the newest is none to point at or draw.
  std::size_t rows_from_first(const Grid &grid) const {
    const std::size_t first = std::min(_scroll.first(), _pieces.size());
    return std::min(rows_shown(grid), _pieces.size() - first);
  }

  // The selection as text, a break between its rows; what the scrollback dropped since
  // is gone from it.
  std::string selected() const {
    const auto [from, to] = std::minmax(_anchor, _end);
    std::string text;
    for (std::size_t row = std::max(from.row, _dropped);
         row <= to.row && row - _dropped < _scrollback.size();
         ++row) {
      const std::string &line = _scrollback[row - _dropped].text;
      const std::size_t first = row == from.row ? std::min(from.column, line.size()) : 0;
      const std::size_t end =
          row == to.row ? std::min(to.column, line.size()) : line.size();
      if (row > std::max(from.row, _dropped))
        text += '\n';
      text.append(line, first, end - std::min(first, end));
    }
    return text;
  }

  bool focused() const {
    return _typed->focus == _name;
  }

  // Sends a line to the view it names, else to the current one, and returns what its
  // command answers; the line may switch the current view, which the next line follows.
  std::string run(VP::Cook &frame, std::string_view line) {
    std::string answer = frame.commands().send_typed(address(line), _folder);
    follow(frame);
    // As the port answers it, a line, with the line break a reply ends with.
    if (_window && answer.starts_with(clear_screen)) {
      clear();
      return {};
    }
    return answer;
  }

  std::string address(std::string_view line) const {
    return _view.empty() || addressed(line) ? std::string(line)
                                            : std::format("{}: {}", _view, line);
  }

  // Whether a line names a view other than the one lines go to, whose selection the
  // graph does not show.
  bool elsewhere(std::string_view line) const {
    const std::vector<std::string_view> words = words_of(line);
    return !words.empty() && words.front().ends_with(':') &&
           words.front().substr(0, words.front().size() - 1) != _view;
  }

  // What the graph has selected in the view lines go to, as selected lists it; none where
  // no part selects.
  static std::vector<std::string> selection(VP::Cook &frame,
                                            std::span<const VP::Usage> usages,
                                            const std::string &asked) {
    if (std::ranges::find(usages, "selected", &VP::Usage::usage) == usages.end())
      return {};
    // Named, as the lines are views of it: a range-for keeps alive only what lines_of
    // returns, not the answer it was given.
    const std::string answer = frame.commands().send(asked);
    std::vector<std::string> names;
    for (const std::string_view name : lines_of(answer))
      names.emplace_back(name);
    return names;
  }

  // The lines a line typed runs: itself, or, one word short of a node its usage wants,
  // or a view hosted, a line for each the graph selects of that kind, its name where the
  // usage wants it, as the graph's delete sends a line each; so the lines shown and kept
  // name what they act on (V08).
  std::vector<std::string> filled(VP::Cook &frame, std::string_view line) const {
    std::vector<std::string_view> words = words_of(line);
    const VP::View *const view = frame.view(_view);
    if (elsewhere(line) || !view)
      return {std::string(line)};
    const std::string named = addressed(line) && !words.empty()
                                  ? std::string(words.front()).append(" ")
                                  : std::string();
    if (!named.empty())
      words.erase(words.begin());
    const std::vector<VP::Usage> usages = frame.commands().usages();
    const std::optional<Wanted> slot = wanted(usages, words);
    if (!slot)
      return {std::string(line)};
    std::vector<std::string> lines;
    for (const std::string &name : selection(frame, usages, address("selected"))) {
      if (slot->view ? std::ranges::find(view->children, name, &VP::Child::name) ==
                           view->children.end()
                     : std::ranges::find(view->nodes, name, &VP::Node::name) ==
                           view->nodes.end())
        continue;
      std::string each = named;
      for (std::size_t at = 0; at <= words.size(); ++at) {
        if (at == slot->at)
          each.append(name).append(" ");
        if (at < words.size())
          each.append(words[at]).append(" ");
      }
      each.pop_back();
      lines.push_back(std::move(each));
    }
    if (lines.empty())
      lines.emplace_back(line);
    return lines;
  }

  std::string prompt() const {
    return _finding ? std::string(find_prompt) : _folder + std::string(prompt_end);
  }

  // As the area, the font and the prompt are now, the text clear of the scroll bar, and
  // of a strip as wide as a bar at its left, so it sits as far in from either side.
  Grid grid() const {
    const glm::ivec2 size(_area->extent);
    const glm::ivec2 cell(_font->font.cell);
    Grid grid{.columns =
                  cell.x == 0 ? 0 : (size.x - 2 * margin - 2 * Scroll::width) / cell.x,
              .left = _area->offset.x + Scroll::width + margin,
              .line = _area->offset.y + size.y - margin - field_rows() * cell.y};
    grid.rule = grid.line - margin;
    grid.bottom = grid.rule - margin;
    grid.above = grid.bottom - _area->offset.y - margin;
    grid.room =
        grid.columns > static_cast<std::int32_t>(_folder.size() + prompt_end.size()) &&
        grid.above >= cell.y;
    return grid;
  }

  // Its title, and the folder of the graph whose place its prompt shows, by its last
  // part, so the tab is not cut, or with none the view a line goes to unless that is the
  // host, as a shell's title names the folder it is in: terminals stacked under one strip
  // read apart, as each types into its graph. Then a tab for each conversation it holds.
  void name_tab() {
    if (!_window)
      return;
    const std::string_view folder = std::string_view(_folder).substr(
        0, _folder.ends_with('/') ? _folder.size() - 1 : _folder.size());
    const std::string_view where =
        _place && !folder.empty() ? folder.substr(folder.rfind('/') + 1) : _view;
    const std::string label =
        where.empty() ? _title : std::format("{} - {}", _title, where);
    _tabs->assign(1,
                  {.label = label,
                   .command = _chats.empty() ? std::string() : std::string(own_line),
                   .current = _shown_chat == 0});
    for (const std::size_t chat : _chats) {
      std::vector<std::size_t> rest = _chats;
      std::erase(rest, chat);
      _tabs->push_back({.label = chat_line(chat),
                        .command = chat_line(chat),
                        .current = _shown_chat == chat,
                        .close = chats_line(_name, rest)});
    }
  }

  // Control with z takes the line's last edit back, and with shift too makes it again;
  // with no edit of the line left to take back, as after a line was sent, it runs undo,
  // or redo, as typed, which takes back the last line a person ran. Any other event edits
  // the line, and an edit that changed it is kept to take back, the characters typed
  // joining those typed just before them while the caret stayed where those left it and
  // no blank starts a word, so a word goes back at once. A line sent, or a search begun
  // or ended, starts the edits anew.
  void edit(VP::Cook &frame, const VP::Event &event) {
    if (event.kind == VP::Event::Kind::key && event.name == "shift")
      _shift = event.down;
    if (event.kind == VP::Event::Kind::key && event.down && _control &&
        event.name == undo_key) {
      if (!(_shift ? _redone : _undone).empty())
        return undo(_shift);
      const std::string line(_shift ? redo_line : undo_line);
      show_typed(line);
      show(run(frame, line), VP_VIEW::role("text"));
      return;
    }
    Line before{_line, _caret};
    const std::size_t sent = _sent;
    const bool finding = _finding;
    change(frame, event);
    if (_sent != sent || _finding != finding) {
      _undone.clear();
      _redone.clear();
      _typing = false;
      return;
    }
    if (_line == before.text)
      return;
    const bool typed = event.kind == VP::Event::Kind::text;
    const bool joins =
        typed && _typing && before.caret == _typed_to && !event.name.starts_with(' ');
    _typing = typed;
    _typed_to = _caret;
    if (joins)
      return;
    _undone.push_back(std::move(before));
    if (_undone.size() > undo_room)
      _undone.erase(_undone.begin());
    _redone.clear();
  }

  // The line before its last edit, or with again before the last taken back, its caret
  // where it was then.
  void undo(bool again) {
    std::vector<Line> &from = again ? _redone : _undone;
    std::vector<Line> &to = again ? _undone : _redone;
    if (from.empty())
      return;
    to.push_back({std::exchange(_line, std::move(from.back().text)), _caret});
    _caret = from.back().caret;
    from.pop_back();
    _typing = false;
    _from.reset();
  }

  // Typed text goes in at the caret, and a key edits the line, sends it, recalls one
  // sent before, completes the word at the caret, or with control copies, pastes or
  // clears, sending clear from here, so what it answers comes back here, or takes the
  // word before the caret with backspace, or after it with delete, and moves the caret
  // as far with left and right, taking nothing; escape lets go of one thing, as escaped
  // says. In a window, a key that moves the caret with shift held selects in the line,
  // as control with a selects all of it and a drag over it does, which what is typed or
  // pasted next replaces, backspace or delete takes, and control with c copies and with
  // x cuts; a key that types leaves it for the text that follows the key, and any other
  // lets go of it.
  void change(VP::Cook &frame, const VP::Event &event) {
    if (event.kind == VP::Event::Kind::text) {
      take_selected();
      type(event.name);
      return;
    }
    if (event.kind == VP::Event::Kind::key && event.name == "control")
      _control = event.down;
    if (event.kind != VP::Event::Kind::key || !event.down || modifier(event.name))
      return;
    const std::string_view key = event.name;
    if (_window && _shift && stretch(key))
      return;
    if (_from && selection_taken(frame, key))
      return;
    if (_control || !types(key))
      _from.reset();
    if (_control && key == "a" && _window) {
      if (!_line.empty())
        _from = 0;
      _anchor = _end; // a copy takes the line, not the rows above
      _caret = _line.size();
      return;
    }
    if ((_finding || _finder) && finds(frame, key))
      return;
    if (_control && key == "f" && _window) {
      _finding = true;
      _set_aside = std::exchange(_line, _words);
      _caret = _line.size();
      _found.reset();
      return;
    }
    if (key == "tab")
      return complete_word(frame);
    if (key == "escape")
      return escaped(frame);
    if (_control && key == "c" && _anchor != _end)
      frame.input().copy(selected());
    else if (_control && key == "v")
      paste(frame, frame.input().clipboard());
    else if (_control && key == "l")
      show(run(frame, "clear"), VP_VIEW::role("text"));
    else if (key == "enter" && _shift && _window && !_finder && !_finding)
      _line.insert(_caret++, 1, '\n'); // a line break, so the field takes several lines
    else if (key == "enter")
      submit(frame);
    else if (key == "backspace" && _caret > 0) {
      const std::size_t from = _control ? word_before(_line, _caret) : _caret - 1;
      _line.erase(from, std::exchange(_caret, from) - from);
    } else if (key == "delete" && _caret < _line.size())
      _line.erase(_caret, _control ? word_after(_line, _caret) - _caret : 1);
    else if (const std::optional<std::size_t> to = moved(key))
      _caret = *to;
    else if ((key == "up" || key == "down") && !step_row(key == "up"))
      recall(key == "up");
  }

  // Escape lets go of one thing a press, the nearest first: the rows' selection, then a
  // sticky word begun, as ai #3, so what is typed after it goes as a line of its own,
  // then in a window the focus, so the next escape reaches what takes the rest.
  void escaped(VP::Cook &frame) {
    if (_anchor != _end) {
      _anchor = _end;
    } else if (const std::size_t head = sticky_head(_line); head > 0) {
      const std::size_t words =
          std::min(_line.find_first_not_of(' ', head), _line.size());
      _line.erase(0, words);
      _caret = _caret > words ? _caret - words : 0;
    } else if (_window) {
      frame.commands().send("focus");
    }
  }

  // Where left and right move the caret, a character over or with control a word, and
  // home and end, to the start and the end of the caret's line, or with control the
  // field's; none for any other key.
  std::optional<std::size_t> moved(std::string_view key) const {
    if (key == "left")
      return _caret == 0 ? 0 : _control ? word_before(_line, _caret) : _caret - 1;
    if (key == "right")
      return _caret == _line.size() ? _caret
             : _control             ? word_after(_line, _caret)
                                    : _caret + 1;
    if (key != "home" && key != "end")
      return std::nullopt;
    if (_control)
      return key == "home" ? 0 : _line.size();
    const std::size_t before =
        _caret == 0 ? std::string::npos : _line.rfind('\n', _caret - 1);
    return key == "home" ? (before == std::string::npos ? 0 : before + 1)
                         : std::min(_line.find('\n', _caret), _line.size());
  }

  // A key that moves the caret, with shift held, selects from where the caret was, or
  // where the selection started; whether it took the key.
  bool stretch(std::string_view key) {
    const std::optional<std::size_t> to = moved(key);
    if (!to)
      return false;
    if (!_from)
      _from = _caret;
    _caret = *to;
    if (*_from == _caret)
      _from.reset();
    return true;
  }

  // The window names a key that types by the character it types, or space, and the text
  // follows it as an event of its own.
  static bool types(std::string_view key) {
    return key.size() == 1 || key == "space";
  }

  // The keys a selection of the line takes: backspace and delete take it, control with c
  // copies it, with x cuts it and with v pastes in its place, escape lets go of it, as
  // the editor's does, and left goes to its start, right to its end, home and end to the
  // line's. Whether it took the key.
  bool selection_taken(VP::Cook &frame, std::string_view key) {
    const auto [from, to] = std::minmax(*_from, _caret);
    if (_control && (key == "c" || key == "x"))
      frame.input().copy(std::string_view(_line).substr(from, to - from));
    const bool cuts = _control && (key == "x" || key == "v");
    if (key == "backspace" || key == "delete" || cuts) {
      take_selected();
      if (key == "v")
        paste(frame, frame.input().clipboard());
      return true;
    }
    if (_control && key == "c")
      return true;
    if (key == "escape") {
      _from.reset();
      return true;
    }
    if (key != "left" && key != "right" && key != "home" && key != "end")
      return false;
    _from.reset();
    _caret = key == "left"    ? from
             : key == "right" ? to
             : key == "home"  ? 0
                              : _line.size();
    return true;
  }

  // The selection goes, for what takes its place.
  void take_selected() {
    if (!_from)
      return;
    const auto [from, to] = std::minmax(*std::exchange(_from, std::nullopt), _caret);
    _line.erase(from, to - from);
    _caret = from;
  }

  // The keys held while another is pressed, which change none of the line.
  static bool modifier(std::string_view key) {
    return key == "control" || key == "shift" || key == "alt" || key == "super";
  }

  // The printable characters go in at the caret; the font draws no other.
  void type(std::string_view text) {
    for (const char typed : text)
      if (typed >= VP_VIEW::first_printable && typed <= VP_VIEW::last_printable)
        _line.insert(_caret++, 1, typed);
  }

  // A paste goes in at the caret, its line breaks too, as the field takes several lines,
  // for enter to send, a tab as a blank; at the terminal, as a shell takes a paste, each
  // break sends the line typed so far; a search takes its first line alone, as it sends
  // nothing.
  void paste(VP::Cook &frame, std::string_view text) {
    if (_finding || _finder)
      return type(text.substr(0, text.find('\n')));
    if (_window) {
      for (const char each : text)
        if (each == '\n' || each == '\t')
          _line.insert(_caret++, 1, each == '\n' ? '\n' : ' ');
        else
          type(std::string_view(&each, 1));
      return;
    }
    for (std::size_t end = text.find('\n'); end != std::string_view::npos;
         end = text.find('\n')) {
      type(text.substr(0, end));
      submit(frame);
      text.remove_prefix(end + 1);
    }
    type(text);
  }

  // A blank line only shows the prompt again, as a shell's does. Either shows the newest
  // rows, so what the line answers shows. The history keeps the line as typed, and the
  // rows each line it runs, the selection filled in. A line of several lines starting
  // with a sticky word goes whole, its breaks inside its words, which the command port
  // splits only at blanks; any other runs a line at a time, as typed one by one.
  void submit(VP::Cook &frame) {
    ++_sent;
    const std::string line = std::exchange(_line, {});
    _caret = 0;
    _scroll.move(static_cast<float>(_pieces.size()));
    if (line.find_first_not_of(" \n") == std::string::npos)
      return show_typed(line.substr(0, line.find('\n')));
    if (line.find('\n') != std::string::npos && sticky_head(line) == 0) {
      for (const std::string_view each : lines_of(line))
        if (each.find_first_not_of(' ') != std::string_view::npos) {
          _line = each;
          submit(frame);
        }
      return;
    }
    if (_history.empty() || _history.back() != line)
      _history.push_back(line);
    if (_history.size() > history_lines)
      _history.erase(_history.begin());
    _recalled = _history.size();
    for (const std::string &each : filled(frame, line)) {
      show_typed(each);
      const std::string answer = run(frame, each);
      const auto answered = [&] {
        if (asks_help(each))
          show_help(answer);
        else
          show(answer, VP_VIEW::role("text"));
      };
      answered();
      if (_shown_chat != 0)
        in_tab(0, [&] {
          show_typed(each);
          answered();
        });
    }
    if (const std::size_t head = sticky_head(line); head > 0) {
      _line = line.substr(0, head) + ' ';
      _caret = _line.size();
    }
  }

  // How many bytes of a line its sticky word takes, with a #tag a blank after it, as
  // ai #3, the conversation the line goes on in, which the next line starts with again;
  // none for a line starting with no sticky word, or in a search.
  std::size_t sticky_head(std::string_view line) const {
    const std::vector<std::string_view> words = words_of(line);
    if (_finding || _finder || words.empty() ||
        std::ranges::find(_sticky, words.front()) == _sticky.end())
      return 0;
    const std::size_t end = static_cast<std::size_t>(words.front().data() - line.data()) +
                            words.front().size();
    if (!line.substr(end).starts_with(tag_start))
      return end;
    return std::min(line.find_first_of(" \n", end + tag_start.size()), line.size());
  }

  // The lines type brought since the frame before, with room or not, as no key is
  // pressed: each run as if typed and sent, so the rows and the history show it as a
  // person's, the line being typed kept as it was; or begun in place of it, the caret at
  // its end, for the person to finish, and for a list, what may come there listed, as Tab
  // lists it. A line one runs may bring more, which wait for the next frame.
  void take(VP::Cook &frame) {
    if (_brought.empty())
      return;
    for (Brought &brought : std::exchange(_brought, {})) {
      if (brought.way == Way::begin && brought.text.empty()) {
        show_tab(0);
        continue;
      }
      if (brought.way != Way::run) {
        const std::size_t chat = chat_begun(brought.text);
        if (chat > 0 && !tab_of(chat)) {
          _kept_tabs.push_back(new_tab(chat));
          _chats.push_back(chat);
        }
        show_tab(chat);
        _line = std::move(brought.text);
        _caret = _line.size();
        _from.reset();
        if (brought.way == Way::list)
          complete_word(frame);
        continue;
      }
      const std::string typed = std::exchange(_line, std::move(brought.text));
      const std::size_t caret = _caret;
      submit(frame);
      _line = typed;
      _caret = caret;
    }
  }

  // A line type brings, its words joined by single blanks, a last "" an empty word, so
  // a line begun before a word not begun ends with its blank.
  void bring(VP::Call &call, Way way) {
    std::string text;
    for (const std::string_view word : call.arguments())
      text.append(text.empty() ? "" : " ").append(word == no_word ? "" : word);
    _brought.push_back({.text = std::move(text), .way = way});
  }

  // Up steps back through the lines sent, down forward, past the newest to the line
  // being typed before, as a sticky word left it.
  void recall(bool back) {
    if (back ? _recalled == 0 : _recalled >= _history.size())
      return;
    if (back && _recalled == _history.size())
      _draft = _line;
    _recalled = back ? _recalled - 1 : _recalled + 1;
    _line = _recalled < _history.size() ? _history[_recalled] : _draft;
    _caret = _line.size();
  }

  // As a shell does: the word at the caret takes what every candidate shares, a word
  // only one candidate fits is finished, as is a word begun that only one word to type
  // fits, a placeholder beside it, as ai's words, notwithstanding, and several are
  // listed. A placeholder, as
  // <name>, shows what may come but is never typed in. A folder is finished with no
  // blank, so Tab again lists what it holds, and so is a node's word up to its =, as
  // log=, so Tab again lists its values. With no word begun where a node or a view
  // hosted may come, the candidates the graph selects are the only ones, so Tab fills in
  // the node a line acts on; a letter typed brings the rest back.
  void complete_word(VP::Cook &frame) {
    const std::string_view before = std::string_view(_line).substr(0, _caret);
    const std::size_t start = before.find_last_of(' ') + 1; // 0 when there is none
    const std::string_view word = before.substr(start);
    const std::string answer =
        frame.commands().send_typed(address(std::format("complete {}{}",
                                                        untagged(before.substr(0, start)),
                                                        word.empty() ? no_word : word)),
                                    _folder);
    std::vector<std::string_view> candidates = lines_of(answer);
    const std::vector<VP::Usage> usages = frame.commands().usages();
    std::vector<std::string_view> given = words_of(before.substr(0, start));
    if (!given.empty() && given.front().ends_with(':'))
      given.erase(given.begin());
    if (word.empty() && !elsewhere(before) && selectable(usages, given)) {
      const std::vector<std::string> chosen =
          selection(frame, usages, address("selected"));
      const auto unchosen = [&](std::string_view candidate) {
        return std::ranges::find(chosen, candidate) == chosen.end();
      };
      if (!std::ranges::all_of(candidates, unchosen))
        std::erase_if(candidates, unchosen);
    }
    std::vector<std::string_view> typeable;
    std::ranges::copy_if(
        candidates, std::back_inserter(typeable), [](std::string_view candidate) {
          return !placeholder(candidate);
        });
    // Read before the line changes, since a word not completed points into it.
    const bool begun = !word.empty();
    const std::string_view shared = typeable.empty() ? word : shared_start(typeable);
    const std::size_t typed = shared.size(); // the word at the caret, as completed
    const std::size_t name = shared.find_last_of(separators) + 1; // 0 for no folder
    const bool goes_on = shared.ends_with('/') || shared.ends_with(word_equals);
    _line.insert(_caret, shared.substr(word.size()));
    _caret += typed - word.size();
    if (typeable.size() == 1 && (candidates.size() == 1 || begun)) {
      if (!goes_on)
        _line.insert(_caret++, 1, ' ');
      return;
    }
    if (!candidates.empty())
      list(candidates, name);
  }

  // The words before the one completed, a sticky word's #tag gone, as ai #3's names the
  // conversation, which no usage holds, so Tab lists what may come after ai.
  std::string untagged(std::string_view words) const {
    const std::size_t head = sticky_head(words);
    const std::size_t tag = words.find(tag_start);
    return head == 0 || tag == std::string_view::npos || tag > head
               ? std::string(words)
               : std::string(words.substr(0, tag)).append(words.substr(head));
  }

  // As a shell lists them, under the line as typed, which shows the newest rows: in
  // columns down, then across, each as wide as the widest and a gap, as many as the rows
  // hold. A path's show from where its folder ends, a placeholder whole.
  void list(std::span<const std::string_view> candidates, std::size_t folder) {
    const auto shown = [&](std::string_view candidate) {
      return placeholder(candidate) ? candidate : candidate.substr(folder);
    };
    std::size_t widest = 0;
    for (const std::string_view candidate : candidates)
      widest = std::max(widest, shown(candidate).size());
    const std::size_t width = widest + column_gap.size();
    const auto room =
        _terminal ? _terminal->columns()
                  : static_cast<std::size_t>(std::max(
                        grid().columns - static_cast<std::int32_t>(answer_indent), 0));
    const std::size_t across =
        std::max<std::size_t>(1, (room + column_gap.size()) / width);
    const std::size_t down = (candidates.size() + across - 1) / across;
    _scroll.move(static_cast<float>(_pieces.size()));
    show_typed(_line);
    for (std::size_t row = 0; row < down; ++row) {
      std::string text;
      for (std::size_t at = row; at < candidates.size(); at += down) {
        const std::string_view name = shown(candidates[at]);
        text.append(name);
        if (at + down < candidates.size())
          text.append(width - name.size(), ' ');
      }
      show(text, VP_VIEW::role("text"));
    }
  }

  // Each line of the text a row, in from the lines typed, as what a line answers, a row
  // in columns wrapping under its last. A step answered, as ai's receipt, stands apart
  // from the line it answers by a blank row, as the rows it brings come under it.
  void show(std::string_view text, std::uint32_t role) {
    if (_terminal) { // printed in place of the line typed, which is drawn again after
      if (!text.empty())
        _terminal->print(text);
      return;
    }
    end_band();
    for (const std::string_view line : lines_of(text)) {
      Shown row = step_or(line, role);
      if (row.look == Look::step && !_scrollback.empty() &&
          _scrollback.back().look != Look::step)
        keep({});
      if (row.look == Look::plain)
        row.hang = last_column(line);
      keep(std::move(row));
    }
  }

  // help's answer, typed here or run by a node, as Claude runs it.
  void show_help(std::string_view text) {
    if (_terminal)
      return show(text, VP_VIEW::role("text"));
    end_band();
    for (const std::string_view line : lines_of(text))
      keep(help_row(line));
  }

  // A row of help: a command and what it does, which help lines up in a column past a
  // gap, that column in its own role, and the rows it wraps to hanging under it, so it
  // reads as a column still; a group's head, with nothing past it, as text.
  static Shown help_row(std::string_view line) {
    const std::size_t words = std::min(line.find_first_not_of(' '), line.size());
    const std::size_t gap = line.find(column_gap, words);
    const std::size_t does =
        gap == std::string_view::npos
            ? line.size()
            : std::min(line.find_first_not_of(' ', gap), line.size());
    return {.text = std::string(line),
            .role = does_role,
            .indent = answer_indent,
            .lead = does,
            .look = Look::help};
  }

  // Whether a line asks help, past a view it addresses.
  static bool asks_help(std::string_view line) {
    const std::vector<std::string_view> words = words_of(line);
    const std::size_t first = !words.empty() && words.front().ends_with(':') ? 1 : 0;
    return words.size() > first && words[first] == help_word;
  }

  // A row as a step when it starts as one past its blanks, muted, its dot's two bytes
  // kept as the * the dot is drawn over; any other in the role given.
  static Shown step_or(std::string_view text, std::uint32_t role) {
    const std::size_t blanks = std::min(text.find_first_not_of(' '), text.size());
    const std::string_view words = text.substr(blanks);
    if (!words.starts_with(step_mark))
      return {.text = std::string(text), .role = role, .indent = answer_indent};
    return {.text = std::string(blanks, ' ')
                        .append(step_kept)
                        .append(words.substr(step_mark.size())),
            .role = VP_VIEW::role("muted"),
            .indent = answer_indent,
            .lead = blanks + step_kept.size(),
            .look = Look::step};
  }

  // A line typed, flush with the rows' left past a blank row, so each starts a block; its
  // prompt before it, and each further line of it under the first's words.
  void show_typed(std::string_view line) {
    const std::string start = prompt();
    if (_terminal)
      return _terminal->print(start + std::string(line));
    end_band();
    keep({});
    const std::size_t head = sticky_head(line);
    const std::uint32_t role =
        head > 0 ? VP_VIEW::role("text") : VP_VIEW::role("highlight");
    const std::vector<std::string_view> lines = lines_of(line);
    for (std::size_t at = 0; at < std::max<std::size_t>(lines.size(), 1); ++at) {
      const std::string_view each = at < lines.size() ? lines[at] : std::string_view();
      keep({.text = at == 0 ? start + std::string(each) : std::string(each),
            .role = role,
            .indent = at == 0 ? 0 : static_cast<std::uint32_t>(start.size()),
            .lead = at == 0 ? start.size() : 0,
            .head = at == 0 ? head : 0,
            .look = Look::typed});
    }
  }

  // A log line as rows: what a node prints apart, the rest as answers in its role. A
  // conversation's mark at the head of what a node prints, as the agent part's #3, reads
  // as part of who speaks, so rows of conversations answering at once show apart, each
  // under its own name.
  void show_logged(const VP::Logged &line) {
    if (line.level == VP::Level::error)
      settle(refused_role);
    const std::string_view text = line.text;
    const std::size_t named = text.find(node_end);
    const std::size_t node = output_mark.size() + 1;
    if (line.level <= VP::Level::warn || !text.starts_with(output_mark) ||
        named == std::string_view::npos || named <= node)
      return show(text, role_of(line));
    std::string_view printed = text.substr(named + node_end.size());
    std::string speaker(text.substr(node, named - node));
    if (const std::size_t mark = mark_of(printed); mark > 0) {
      speaker.append(" ").append(printed.substr(0, mark));
      printed.remove_prefix(std::min(mark + 1, printed.size()));
    }
    if (printed.empty())
      return output(speaker, printed);
    for (const std::string_view each : lines_of(printed))
      output(speaker, each);
  }

  // How many bytes a conversation's mark takes at the head of what a node prints: a #
  // and digits, then a blank or nothing; none for none.
  static std::size_t mark_of(std::string_view printed) {
    if (!printed.starts_with(conversation_mark))
      return 0;
    const std::size_t end =
        std::min(printed.find_first_not_of(digits, 1), printed.size());
    return end > 1 && (end == printed.size() || printed[end] == ' ') ? end : 0;
  }

  // A row a node printed, its mark and name gone: the name shows over what it prints once
  // another spoke last, and a blank row parts what it prints from any other row; a row
  // that starts as a line it ran, or a step it took, shows as one, and the rows a line of
  // help it ran answers, up to a blank row, as help.
  void output(std::string_view node, std::string_view text) {
    if (node != _speaker || text.empty())
      _helping = false;
    speak(node);
    if (waits_for(node))
      _waited_since = _frame;
    const std::size_t blanks = std::min(text.find_first_not_of(' '), text.size());
    if (_helping)
      return keep(spoken(help_row(text)));
    if (!text.substr(blanks).starts_with(ran_mark)) {
      Shown row =
          spoken(step_or(text, heading(text) ? heading_role : VP_VIEW::role("text")));
      if (row.look == Look::plain)
        row.hang =
            blanks + (text.substr(blanks).starts_with(item_mark) ? item_mark.size() : 0);
      return keep(std::move(row));
    }
    _helping = asks_help(text.substr(blanks + ran_mark.size()));
    keep({.text = std::string(text),
          .role = VP_VIEW::role("highlight"),
          .indent = answer_indent,
          .lead = blanks + ran_mark.size(),
          .look = Look::ran,
          .spoken = true});
  }

  static Shown spoken(Shown row) {
    row.spoken = true;
    return row;
  }

  // Whether a row a node printed heads those under it: flush left, short, ending in a
  // colon, and holding no line to type.
  static bool heading(std::string_view text) {
    return !text.empty() && text.front() != ' ' && text.ends_with(':') &&
           text.size() <= heading_most && text.find('`') == std::string_view::npos;
  }

  // A band ends with a blank row of its own once a row of another kind comes, or another
  // node's, the dots going first with what they brought.
  void end_band() {
    drop_dots(true);
    if (std::exchange(_printing, false))
      keep({.spoken = true});
  }

  // Before a node's row: a blank row once another row came between, and the node's name
  // once another node spoke last.
  void speak(std::string_view node) {
    if (!_printing || node != _speaker) {
      end_band();
      keep({});
      keep({.spoken = true});
    }
    if (node != _speaker) {
      _speaker = node;
      keep({.text = _speaker,
            .role = speaker_role,
            .indent = answer_indent,
            .look = Look::speaker,
            .spoken = true});
    }
    _printing = true;
  }

  // Whether the dots wait for what this speaker prints next.
  bool waits_for(std::string_view speaker) const {
    return std::ranges::find(_waited, speaker) != _waited.end();
  }

  // The dots, where the speaker waited for prints its next row, the one that spoke last
  // if it is waited for, else the first: past the blank row and its name that row would
  // bring, so the row takes the dots' place as it comes. What came before them is kept,
  // so they go whole as another speaker's row comes.
  void keep_dots() {
    _dots = {
        .row = _dropped + _scrollback.size(), .speaker = _speaker, .printing = _printing};
    speak(waits_for(_speaker) ? std::string(_speaker) : _waited.front());
    keep({.text = std::string(waiting_dots),
          .role = VP_VIEW::role("muted"),
          .indent = answer_indent,
          .look = Look::wait,
          .spoken = true});
  }

  // The dots give their place to the row that comes, as the newest row, with their
  // pieces; whole, with the blank rows and the name they brought, to a row of another
  // speaker, so no name stays with nothing under it.
  void drop_dots(bool whole) {
    if (_scrollback.empty() || _scrollback.back().look != Look::wait)
      return;
    const std::size_t from =
        whole ? std::max(_dots.row, _dropped) : _dropped + _scrollback.size() - 1;
    while (!_scrollback.empty() && _dropped + _scrollback.size() > from) {
      const std::size_t row = _dropped + _scrollback.size() - 1;
      _scrollback.pop_back();
      while (!_pieces.empty() && _pieces.back().row == row)
        _pieces.pop_back();
    }
    if (whole) {
      _speaker = std::move(_dots.speaker);
      _printing = _dots.printing;
    }
  }

  // How many of the dots show this frame.
  std::size_t dots_shown() const {
    return (_frame - std::min(_frame, _waited_since)) / dot_frames %
           (waiting_dots.size() + 1);
  }

  // The line waiting for its answer: its > in the role of how it went, a refusal's red
  // or the green of one that worked, while its row is kept.
  void settle(std::uint32_t role) {
    if (_pending && *_pending >= _dropped && *_pending - _dropped < _scrollback.size())
      _scrollback[*_pending - _dropped].mark = role;
    _pending.reset();
  }

  // A row, wrapped to the columns, the oldest dropped past the scrollback's room with
  // their pieces, in the dots' place while they wait, which the frame's end puts back
  // after it. A blank row first or after a blank row is none, so blocks part by one, but
  // a band's blank row, which pads it, first too.
  void keep(Shown row) {
    if (row.look != Look::wait)
      drop_dots(false);
    if (row.text.empty() &&
        (_scrollback.empty() ? !row.spoken
                             : _scrollback.back().text.empty() &&
                                   _scrollback.back().spoken == row.spoken))
      return;
    if ((row.look == Look::typed || row.look == Look::ran) && row.lead > 0 &&
        row.text.size() > row.lead) {
      settle(worked_role);
      _pending = _dropped + _scrollback.size();
      _pending_frame = _frame;
    }
    if (_wrapped_to > 0)
      wrap_row(row, _dropped + _scrollback.size(), _wrapped_to, _pieces);
    _scrollback.push_back(std::move(row));
    for (; _scrollback.size() > scrollback_rows; ++_dropped)
      _scrollback.pop_front();
    std::size_t dropped = 0;
    for (; !_pieces.empty() && _pieces.front().row < _dropped; ++dropped)
      _pieces.pop_front();
    fit(dropped);
  }

  // The scroll, as the scrollback and the area are now. While the newest rows showed,
  // they still do, as a shell's do while its output comes; else pieces dropped from the
  // front move it by as many, so the rows shown stay, as the row shown first does when
  // the columns changed and every row wraps anew.
  void fit(std::size_t dropped) {
    const bool newest = _scroll.at_end();
    const Grid grid = this->grid();
    const auto columns = grid.room ? static_cast<std::size_t>(grid.columns) : 0;
    std::optional<std::size_t> top; // the piece to show first, once wrapped anew
    if (columns != _wrapped_to) {
      const std::size_t first = _scroll.first();
      const std::size_t row = first < _pieces.size() ? _pieces[first].row : _dropped;
      rewrap_rows(columns);
      top = piece_of({row, 0});
    }
    const std::size_t shown = grid.room ? rows_shown(grid) : 0;
    const auto all = static_cast<float>(_pieces.size());
    _scroll.fit(_pieces.size(), shown, _pieces.size() - shown);
    if (newest || !top)
      return _scroll.move(newest ? all : -static_cast<float>(dropped));
    _scroll.move(-all);
    _scroll.move(static_cast<float>(*top));
  }

  // Every row wrapped anew to the columns; none with no room, until it has room again.
  void rewrap_rows(std::size_t columns) {
    _wrapped_to = columns;
    _pieces.clear();
    for (std::size_t index = 0; columns > 0 && index < _scrollback.size(); ++index)
      wrap_row(_scrollback[index], _dropped + index, columns, _pieces);
  }

  // The piece that shows a place: of the place's row, the last that starts at it or
  // before.
  std::size_t piece_of(const Mark &place) const {
    const auto after =
        std::ranges::upper_bound(_pieces, place, std::less{}, [](const Piece &piece) {
          return Mark{piece.row, piece.bytes.from};
        });
    return after == _pieces.begin()
               ? 0
               : static_cast<std::size_t>(after - _pieces.begin()) - 1;
  }

  // The rows above the rule, down whose right edge the scroll bar runs.
  VP_VIEW::Rect rows_area(const Grid &grid) const {
    const auto above =
        static_cast<std::uint32_t>(std::max(0, grid.rule - _area->offset.y));
    return {.offset = _area->offset, .extent = {_area->extent.x, above}};
  }

  // The scrollback fills the area down to the line typed, its newest row last, as a
  // shell's does. A row wider than the area wraps, and the line typed scrolls to keep
  // the caret in view.
  void lay_out(VP::Cook &frame) {
    rewrap();
    const VP_VIEW::Rect &area = *_area;
    const Grid grid = this->grid();
    const std::int32_t rule = grid.rule;
    _line_row = {};
    if (!grid.room) {
      frame.write(_rects, 0);
      frame.write(_labels, 0);
      frame.write(_characters, 0);
      return;
    }
    _line_row = {
        .offset = {area.offset.x, rule},
        .extent = {area.extent.x,
                   static_cast<std::uint32_t>(
                       area.offset.y + static_cast<std::int32_t>(area.extent.y) - rule)}};
    const std::span<VP_VIEW::Rect> rects = frame.write(_rects);
    rects[0] = {.offset = area.offset,
                .extent = area.extent,
                .role = VP_VIEW::role("background")};
    const bool held = _dividing || on_rule(grid);
    rects[1] = {.offset = {area.offset.x, rule},
                .extent = {area.extent.x,
                           static_cast<std::uint32_t>(held ? rule_held : rule_width)},
                .role = held ? VP_VIEW::role("accent") : VP_VIEW::role("border")};
    std::uint32_t count = 2;
    Labels text{frame.write(_labels),
                frame.write(_characters),
                static_cast<float>(_font->font.cell.x)};
    lay_out_rows(text, rects, count);
    // The caret shows only in focus, so it marks where typing goes.
    const bool typed = !_typed->to(_name).empty();
    if (const std::optional<VP_VIEW::Rect> caret =
            lay_out_field(text, rects, count, grid);
        caret && focused() && _blink.shows(frame.index(), caret->offset, typed))
      rects[count++] = *caret;
    const VP_VIEW::Rect region = rows_area(grid);
    if (const std::optional<VP_VIEW::Rect> thumb = _scroll.thumb(_scroll.track(region)))
      rects[count++] = *thumb;
    frame.write(_rects, count);
    frame.write(_labels, text.label_count);
    frame.write(_characters, text.character_count);
  }

  // The reference the pointer is over in the rows, by its row counted from the first
  // ever kept; none off the rows or their text.
  std::optional<Pointed> reference_at(const Grid &grid) const {
    const VP_VIEW::Rect rows = rows_area(grid);
    if (!grid.room || _scrollback.empty() || !VP_VIEW::contains(rows, _pointer) ||
        _pointer.y >= static_cast<float>(grid.bottom) ||
        _pointer.x < static_cast<float>(grid.left))
      return std::nullopt;
    const Mark at = mark_at(grid, true);
    const Shown &row = _scrollback[at.row - _dropped];
    if (row.look == Look::typed || row.look == Look::ran || row.look == Look::speaker)
      return std::nullopt;
    References found;
    const std::size_t made =
        references_of(std::string_view(row.text).substr(row.lead), _ids, found);
    for (std::size_t each = 0; each < made; ++each)
      if (row.lead + found[each].from <= at.column &&
          at.column < row.lead + found[each].to)
        return Pointed{
            at.row,
            {row.lead + found[each].from, row.lead + found[each].to, found[each].kind}};
    return std::nullopt;
  }

  // A line under the reference pointed at, as much of it as a piece shows.
  static std::optional<VP_VIEW::Rect> underline(const Piece &piece,
                                                const Reference &reference,
                                                glm::ivec2 at,
                                                glm::ivec2 cell) {
    const std::size_t from = std::max(reference.from, piece.bytes.from);
    const std::size_t to = std::min(reference.to, piece.bytes.to);
    if (from >= to)
      return std::nullopt;
    return VP_VIEW::Rect{
        .offset =
            at + glm::ivec2(static_cast<std::int32_t>(from - piece.bytes.from) * cell.x,
                            cell.y - static_cast<std::int32_t>(rule_width)),
        .extent = glm::uvec2(static_cast<std::uint32_t>(to - from) * cell.x, rule_width),
        .role = VP_VIEW::role("accent")};
  }

  // A press let go where it began, on a reference, opens it through type's way in, so
  // each line shows and is kept as typed (V06): a path at its row by jump, or whole by
  // open; an ID at the row defining it; a line to type begun in the field, up to the word
  // it wants, for the person to finish and send; else a name, by jump, from the path
  // nearest it in its block when one is. Paths count from where vulpen started, as
  // answers and Claude name them, so each is named from the folder the prompt shows.
  void open_reference(VP::Cook &frame, const Pointed &pointed) {
    if (pointed.row < _dropped || pointed.row - _dropped >= _scrollback.size())
      return;
    const Reference &reference = pointed.reference;
    std::string_view word = std::string_view(_scrollback[pointed.row - _dropped].text)
                                .substr(reference.from, reference.to - reference.from);
    if (reference.kind == Points::id) {
      if (const auto found = _ids.find(word); found != _ids.end())
        bring_line(std::format("jump {}:{}",
                               from_prompt(std::filesystem::path(found->second.file)
                                               .lexically_proximate(
                                                   std::filesystem::current_path())
                                               .generic_string()),
                               found->second.row),
                   Way::run);
      return;
    }
    const bool quoted = reference.kind == Points::quoted;
    if (quoted)
      word = word.substr(1, word.size() - 2);
    if (path_like(word, quoted))
      return bring_line(place_line(word), Way::run);
    if (quoted && names_command(frame, word))
      return bring_line(std::string(word.substr(0, word.find(" <"))) +
                            (word.find(" <") == std::string_view::npos ? "" : " "),
                        Way::begin);
    if (const std::optional<std::string> near = path_near(pointed.row))
      bring_line(place_line(*near), Way::run);
    bring_line(std::format("jump {}", word), Way::run);
  }

  // A path's line: jump to the row after its colon, or open the file whole.
  std::string place_line(std::string_view path) const {
    return std::format("{} {}",
                       path.find(':') != std::string_view::npos ? "jump" : "open",
                       from_prompt(path));
  }

  // A path from where vulpen started, as the folder the prompt shows names it.
  std::string from_prompt(std::string_view path) const {
    return _folder.empty() ? std::string(path)
                           : std::filesystem::path(path)
                                 .lexically_proximate(_folder)
                                 .generic_string();
  }

  // Whether quoted words are a line to type: their first word, past a view they
  // address, starts a command.
  static bool names_command(VP::Cook &frame, std::string_view words) {
    std::vector<std::string_view> each = words_of(words);
    if (!each.empty() && each.front().ends_with(':'))
      each.erase(each.begin());
    if (each.empty())
      return false;
    const std::vector<VP::Usage> usages = frame.commands().usages();
    return std::ranges::any_of(usages, [&](const VP::Usage &usage) {
      return words_of(usage.usage).front() == each.front();
    });
  }

  // The path nearest a row in its block, the rows a blank row bounds: on it or after it
  // first, then before it; a step past the first row wraps past the last, which ends it.
  std::optional<std::string> path_near(std::size_t row) const {
    for (const bool after : {true, false})
      for (std::size_t index = row - _dropped;
           index < _scrollback.size() && !_scrollback[index].text.empty();
           index = after ? index + 1 : index - 1) {
        const std::string_view text = _scrollback[index].text;
        References found;
        const std::size_t made = references_of(text, _ids, found);
        for (std::size_t each = 0; each < made; ++each) {
          const bool quoted = found[each].kind == Points::quoted;
          const std::string_view word =
              text.substr(found[each].from + (quoted ? 1 : 0),
                          found[each].to - found[each].from - (quoted ? 2 : 0));
          if (found[each].kind != Points::id && path_like(word, quoted))
            return std::string(word);
        }
      }
    return std::nullopt;
  }

  void bring_line(std::string line, Way way) {
    _brought.push_back({.text = std::move(line), .way = way});
  }

  // The IDs the ids files define, each where a row's first bold words start with it, as
  // the principles and requirements define theirs as **V07**; a file that cannot be
  // read warns, naming why (A02).
  void read_ids(VP::Cook &frame) {
    _ids.clear();
    for (const std::string &file : _id_files) {
      std::string text;
      try {
        text = frame.files().read(file);
      } catch (const std::runtime_error &failure) {
        frame.log(VP::Level::warn, std::format("param ids: {}", failure.what()));
        continue;
      }
      const std::vector<std::string_view> lines = lines_of(text);
      for (std::size_t row = 0; row < lines.size(); ++row) {
        const std::size_t open = lines[row].find(bold);
        if (open == std::string_view::npos)
          continue;
        const std::string_view after = lines[row].substr(open + bold.size());
        const std::string_view id =
            after.substr(0, std::min(after.find_first_of(" *"), after.size()));
        if (id_like(id))
          _ids.try_emplace(std::string(id), Defined{file, row + 1});
      }
    }
  }

  // The pieces shown, from the scroll's first, the newest at the bottom: each behind what
  // of it is selected, its runs, and a step's dot; each at its indent, so a place in it
  // lies its bytes from the piece's first along.
  void lay_out_rows(Labels &text, std::span<VP_VIEW::Rect> rects, std::uint32_t &count) {
    const Grid grid = this->grid();
    const glm::ivec2 cell(_font->font.cell);
    const VP_VIEW::Rect region = rows_area(grid);
    const std::size_t shown = rows_from_first(grid);
    for (std::size_t row = 0; row < shown; ++row) {
      const Piece &piece = _pieces[_scroll.first() + row];
      const Shown &kept = _scrollback[piece.row - _dropped];
      const auto from_bottom = static_cast<std::int32_t>(shown - row) * cell.y;
      const glm::ivec2 at{grid.left + static_cast<std::int32_t>(piece.indent) * cell.x,
                          grid.bottom - from_bottom};
      if (kept.spoken)
        rects[count++] = {.offset = {region.offset.x, at.y},
                          .extent = {region.extent.x, static_cast<std::uint32_t>(cell.y)},
                          .role = spoken_role,
                          .clear = spoken_clear};
      if (const auto selection = select(piece, kept, at, cell))
        rects[count++] = *selection;
      lay_out_row(text, kept, piece, at, cell);
      if (const auto dot = dot_of(kept, piece, at, cell))
        rects[count++] = *dot;
      if (_hovered && _hovered->row == piece.row)
        if (const auto under = underline(piece, _hovered->reference, at, cell))
          rects[count++] = *under;
      const std::size_t column = _anchor.column;
      if (_marked && _anchor == _end && _anchor.row == piece.row &&
          column >= piece.bytes.from &&
          (column < piece.bytes.to || (piece.bytes.ends && column == piece.bytes.to)))
        rects[count++] = {
            .offset =
                at +
                glm::ivec2(static_cast<std::int32_t>(column - piece.bytes.from) * cell.x,
                           0),
            .extent = {Caret::width, static_cast<std::uint32_t>(cell.y)},
            .role = VP_VIEW::role("muted")};
    }
  }

  // A row's runs of color, each as much of it as a piece shows.
  void lay_out_row(Labels &text,
                   const Shown &row,
                   const Piece &piece,
                   glm::ivec2 at,
                   glm::ivec2 cell) const {
    Tints runs;
    const std::size_t made = runs_of(row, _ids, runs);
    const std::size_t first = piece.bytes.from;
    const std::size_t past = row.look == Look::wait
                                 ? std::min(shown_end(piece), first + dots_shown())
                                 : shown_end(piece);
    for (std::size_t at_run = 0; at_run < made; ++at_run) {
      const std::size_t end = at_run + 1 < made ? runs[at_run + 1].from : row.text.size();
      const std::size_t from = std::max(runs[at_run].from, first);
      const std::size_t to = std::min(end, past);
      if (runs[at_run].role == no_role || from >= to)
        continue;
      text.add(
          {.offset = at + glm::ivec2(static_cast<std::int32_t>(from - first) * cell.x, 0),
           .extent = glm::uvec2(static_cast<std::uint32_t>(to - from) * cell.x, cell.y),
           .role = runs[at_run].role},
          std::string_view(row.text).substr(from, to - from));
    }
  }

  // A step's dot, a square in the middle of the cell its * keeps, in the piece showing
  // it.
  static std::optional<VP_VIEW::Rect>
  dot_of(const Shown &row, const Piece &piece, glm::ivec2 at, glm::ivec2 cell) {
    if (row.look != Look::step)
      return std::nullopt;
    const std::size_t byte = row.lead - step_kept.size();
    if (byte < piece.bytes.from || byte >= piece.bytes.to)
      return std::nullopt;
    const std::int32_t side = std::max(dot_least, cell.x / dot_share);
    return VP_VIEW::Rect{
        .offset =
            at + glm::ivec2(static_cast<std::int32_t>(byte - piece.bytes.from) * cell.x +
                                (cell.x - side) / 2,
                            (cell.y - side) / 2),
        .extent = glm::uvec2(static_cast<std::uint32_t>(side)),
        .role = VP_VIEW::role("accent")};
  }

  // The end of the bytes a piece shows: the blank a wrap ends it with past the area's
  // edge shows nothing, nor behind it a selection.
  std::size_t shown_end(const Piece &piece) const {
    const std::size_t room = _wrapped_to > piece.indent ? _wrapped_to - piece.indent : 1;
    return std::min(piece.bytes.to, piece.bytes.from + room);
  }

  // Behind what is selected of a piece shown.
  std::optional<VP_VIEW::Rect>
  select(const Piece &piece, const Shown &shown, glm::ivec2 at, glm::ivec2 cell) const {
    const auto [from, to] = std::minmax(_anchor, _end);
    const std::size_t row = piece.row;
    if (from == to || row < from.row || row > to.row)
      return std::nullopt;
    const std::size_t left = piece.bytes.from;
    const std::size_t first = std::max(row == from.row ? from.column : 0, left);
    const std::size_t end =
        std::min(row == to.row ? to.column : shown.text.size(), shown_end(piece));
    if (first >= end)
      return std::nullopt;
    return VP_VIEW::Rect{
        .offset = at + glm::ivec2(static_cast<std::int32_t>(first - left) * cell.x, 0),
        .extent = glm::uvec2(static_cast<std::uint32_t>(end - first) * cell.x, cell.y),
        .role = VP_VIEW::role("border")};
  }

  // Behind what is selected of the line typed, as much of it as shows.
  std::optional<VP_VIEW::Rect>
  line_selected(std::int32_t room, glm::ivec2 cell, std::int32_t line) const {
    if (!_from)
      return std::nullopt;
    const auto [from, to] = std::minmax(*_from, _caret);
    const std::size_t first = std::max(from, _first);
    const std::size_t end = std::min(to, _first + static_cast<std::size_t>(room));
    if (first >= end)
      return std::nullopt;
    return VP_VIEW::Rect{
        .offset = {_line_left + static_cast<std::int32_t>(first - _first) * cell.x, line},
        .extent = glm::uvec2(static_cast<std::uint32_t>(end - first) * cell.x, cell.y),
        .role = VP_VIEW::role("border")};
  }

  // The boundary between characters of the line typed nearest a place across, as a press
  // puts the editor's caret.
  std::size_t column_at(float x) const {
    if (_font->font.cell.x == 0)
      return _caret;
    const float cells = std::round((x - static_cast<float>(_line_left)) /
                                   static_cast<float>(_font->font.cell.x));
    const auto past = static_cast<std::size_t>(std::max(cells, 0.0f));
    return std::min(_first + past, _line.size());
  }

  // A press on the line typed puts the caret where it was, and a drag from there selects
  // in the line; the second press in a row selects the word pressed, and any more the
  // line.
  void press_line(std::uint32_t presses) {
    const std::size_t at = place_at();
    // With shift held, from the caret, or from where the selection started.
    const std::size_t start = _shift_held && presses < 2 ? _from.value_or(_caret) : at;
    _from = start == at ? std::nullopt : std::optional(start);
    _caret = at;
    _line_pressed = start;
    if (presses < 2)
      return;
    _line_pressed.reset();
    const auto [from, to] =
        presses == 2 ? word_at(_line, at) : std::pair{std::size_t{0}, _line.size()};
    if (from != to)
      _from = from;
    _caret = to;
  }

  void drag_line() {
    _caret = place_at();
    _from = *_line_pressed == _caret ? std::nullopt : std::optional(*_line_pressed);
  }

  // Where in the line typed a press puts the caret: in a find bar's row, or the field's.
  std::size_t place_at() const {
    return _finder ? column_at(_pointer.x) : caret_at(_pointer);
  }

  // The line typed as the field wraps it now, past the prompt.
  void rewrap() {
    const std::int32_t columns =
        grid_columns() - static_cast<std::int32_t>(prompt().size());
    wrap(_line, static_cast<std::size_t>(std::max(columns, 1)), _wrapped);
  }

  std::int32_t grid_columns() const {
    const glm::ivec2 size(_area->extent);
    const glm::ivec2 cell(_font->font.cell);
    return cell.x == 0 ? 0 : (size.x - 2 * margin - 2 * Scroll::width) / cell.x;
  }

  // The most rows the field may take, so the rows above it keep their last.
  std::int32_t field_most() const {
    const auto cell = static_cast<std::int32_t>(_font->font.cell.y);
    const auto height = static_cast<std::int32_t>(_area->extent.y);
    return cell <= 0 ? 1
                     : std::clamp((height - 4 * margin - Scroll::width) / cell - 1,
                                  1,
                                  static_cast<std::int32_t>(rows_most));
  }

  // The rows the field shows: as many as the line typed wraps to, up to a third of the
  // area's, or as many as the rule was dragged to leave it, whichever is more.
  std::int32_t field_rows() const {
    const auto cell = static_cast<std::int32_t>(_font->font.cell.y);
    if (cell <= 0)
      return 1;
    const std::int32_t third =
        std::max(static_cast<std::int32_t>(_area->extent.y) / cell / grow_share, 1);
    const auto wrapped =
        static_cast<std::int32_t>(std::min<std::size_t>(_wrapped.size(), rows_most));
    return std::clamp(
        std::max(static_cast<std::int32_t>(_rows), std::min(wrapped, third)),
        1,
        field_most());
  }

  // The field's rows, down whose right edge its bar runs.
  VP_VIEW::Rect field_area(const Grid &grid) const {
    return {
        .offset = {_area->offset.x, grid.line},
        .extent = {_area->extent.x,
                   static_cast<std::uint32_t>(
                       field_rows() * static_cast<std::int32_t>(_font->font.cell.y))}};
  }

  // The field's row the caret is on, and its column there.
  std::pair<std::size_t, std::size_t> caret_place() const {
    for (std::size_t row = 0; row < _wrapped.size(); ++row) {
      const Wrapped &each = _wrapped[row];
      if (_caret >= each.from && (_caret < each.to || (_caret == each.to && each.ends)))
        return {row, _caret - each.from};
    }
    return {0, 0};
  }

  // The place in the line typed nearest a point on the field: on the row the point is
  // on, or the nearest, the boundary between characters closest to it, as a press puts
  // the editor's caret.
  std::size_t caret_at(glm::vec2 at) const {
    const glm::vec2 cell(_font->font.cell);
    if (cell.x <= 0.0f || cell.y <= 0.0f || _wrapped.empty())
      return _caret;
    const float down = std::floor((at.y - static_cast<float>(grid().line)) / cell.y);
    const std::size_t row =
        std::min(_field.first() + static_cast<std::size_t>(std::max(down, 0.0f)),
                 _wrapped.size() - 1);
    const float across = std::round((at.x - static_cast<float>(_line_left)) / cell.x);
    const Wrapped &each = _wrapped[row];
    return std::min(each.from + static_cast<std::size_t>(std::max(across, 0.0f)),
                    last_place(each));
  }

  // Up and down move the caret a row of the field, to the column nearest the one it was
  // at; whether there was a row to go to, as past the first and the last they recall the
  // lines sent. At the terminal and in a search they always recall.
  bool step_row(bool up) {
    if (!_window || _finder || _finding)
      return false;
    rewrap();
    const auto [row, column] = caret_place();
    if (up ? row == 0 : row + 1 >= _wrapped.size())
      return false;
    const Wrapped &to = _wrapped[up ? row - 1 : row + 1];
    _caret = std::min(to.from + column, last_place(to));
    return true;
  }

  // The field: the prompt at its top, then the line typed as it wraps, each row under the
  // first's words, as many as show from the field's first, which follows the caret as it
  // moves; behind them what is selected, and down its right edge a bar while rows do not
  // show. The caret, while its row shows.
  std::optional<VP_VIEW::Rect> lay_out_field(Labels &text,
                                             std::span<VP_VIEW::Rect> rects,
                                             std::uint32_t &count,
                                             const Grid &grid) {
    const glm::ivec2 cell(_font->font.cell);
    const std::string start = prompt();
    _line_left = grid.left + static_cast<std::int32_t>(start.size()) * cell.x;
    lay_out_prompt(text, start, {grid.left, grid.line}, cell);
    const auto shown = static_cast<std::size_t>(field_rows());
    _field.fit(
        _wrapped.size(), shown, _wrapped.size() - std::min(shown, _wrapped.size()));
    const auto [row, column] = caret_place();
    if (std::exchange(_caret_shown, {_caret, _line.size()}) !=
        std::pair{_caret, _line.size()})
      _field.show(row);
    const std::size_t first = _field.first();
    for (std::size_t at = first; at < std::min(_wrapped.size(), first + shown); ++at) {
      const glm::ivec2 place{_line_left,
                             grid.line + static_cast<std::int32_t>(at - first) * cell.y};
      lay_out_wrapped(text, _wrapped[at], place, cell);
      if (const auto chosen = selected_in(_wrapped[at], place, cell))
        rects[count++] = *chosen;
    }
    if (const auto thumb = _field.thumb(_field.track(field_area(grid))))
      rects[count++] = *thumb;
    if (row < first || row >= first + shown)
      return std::nullopt;
    return VP_VIEW::Rect{
        .offset = {_line_left + static_cast<std::int32_t>(column) * cell.x,
                   grid.line + static_cast<std::int32_t>(row - first) * cell.y},
        .extent = {Caret::width, static_cast<std::uint32_t>(cell.y)},
        .role = VP_VIEW::role("accent")};
  }

  // A prompt's folder muted, and its > in the accent; a search's prompt whole in it.
  static void
  lay_out_prompt(Labels &text, std::string_view start, glm::ivec2 at, glm::ivec2 cell) {
    const std::size_t mark =
        start.ends_with(prompt_end) ? start.size() - prompt_end.size() : 0;
    add_words(text, start.substr(0, mark), at, cell, VP_VIEW::role("muted"));
    add_words(text,
              start.substr(mark),
              at + glm::ivec2(static_cast<std::int32_t>(mark) * cell.x, 0),
              cell,
              VP_VIEW::role("accent"));
  }

  // A row of the field: a sticky word as a line to type and its words as words, or the
  // whole as a line to type, as the line shows once sent.
  void lay_out_wrapped(Labels &text,
                       const Wrapped &row,
                       glm::ivec2 at,
                       glm::ivec2 cell) const {
    const std::size_t head = sticky_head(_line);
    const std::size_t split = std::clamp(head, row.from, row.to);
    const std::string_view line = _line;
    add_words(text, line.substr(row.from, split - row.from), at, cell, sticky_role);
    add_words(text,
              line.substr(split, row.to - split),
              at + glm::ivec2(static_cast<std::int32_t>(split - row.from) * cell.x, 0),
              cell,
              head > 0 ? VP_VIEW::role("text") : VP_VIEW::role("highlight"));
  }

  // Behind what is selected of a row of the field.
  std::optional<VP_VIEW::Rect>
  selected_in(const Wrapped &row, glm::ivec2 at, glm::ivec2 cell) const {
    if (!_from)
      return std::nullopt;
    const auto [from, to] = std::minmax(*_from, _caret);
    const std::size_t first = std::max(from, row.from);
    const std::size_t end = std::min(to, row.to);
    if (first >= end)
      return std::nullopt;
    return VP_VIEW::Rect{
        .offset =
            at + glm::ivec2(static_cast<std::int32_t>(first - row.from) * cell.x, 0),
        .extent = glm::uvec2(static_cast<std::uint32_t>(end - first) * cell.x, cell.y),
        .role = VP_VIEW::role("border")};
  }

  // The prompt and the line typed, scrolled so the caret stays in view; returns the
  // caret.
  VP_VIEW::Rect lay_out_line(Labels &text,
                             std::string_view start,
                             std::int32_t left,
                             std::int32_t room,
                             glm::ivec2 cell,
                             std::int32_t line) {
    const auto columns = static_cast<std::size_t>(room);
    _first = _caret < columns ? 0 : _caret - columns + 1;
    const std::int32_t typed = left + static_cast<std::int32_t>(start.size()) * cell.x;
    _line_left = typed;
    lay_out_prompt(text, start, {left, line}, cell);
    add_words(text,
              std::string_view(_line).substr(_first, columns),
              {typed, line},
              cell,
              VP_VIEW::role("text"));
    const auto caret = static_cast<std::int32_t>(_caret - _first);
    return {.offset = {typed + caret * cell.x, line},
            .extent = {Caret::width, static_cast<std::uint32_t>(cell.y)},
            .role = VP_VIEW::role("accent")};
  }

  // In a window, control+f makes the line a search, the line typed set aside until escape
  // gives it back. The keys a search takes: enter and control+f find its words again, and
  // escape ends it; tab, up and down do nothing, as nothing completes or recalls a
  // search. Whether it took the key; the rest edit the words.
  bool finds(VP::Cook &frame, std::string_view key) {
    if (key == "enter" || (_control && key == "f")) {
      if (_line.find_first_not_of(' ') == std::string::npos)
        return true;
      if (_finder)
        _answer =
            frame.commands().send(std::format("{}: {} {}", _own_view, _finds, _line));
      else
        find_above();
    } else if (key == "escape") {
      if (_finder) {
        _open = false;
        frame.commands().send(std::format("{}: focus {}", _own_view, _host));
      } else {
        _finding = false;
        _words = std::exchange(_line, std::exchange(_set_aside, {}));
        _caret = _line.size();
      }
    } else {
      return key == "tab" || key == "up" || key == "down";
    }
    return true;
  }

  // The words in the rows above, from the match found last up to the oldest row, then on
  // from the newest down to it, as a shell's search goes back in time: the match is
  // selected, and scrolled to.
  void find_above() {
    const std::size_t rows = _scrollback.size();
    if (rows == 0)
      return;
    if (_found && _found->row < _dropped) // dropped with the oldest rows since
      _found.reset();
    const std::size_t start = _found ? _found->row - _dropped : rows;
    for (std::size_t step = 0; step <= rows; ++step) {
      const std::size_t index = (start + 2 * rows - step - (_found ? 0 : 1)) % rows;
      const std::string &text = _scrollback[index].text;
      const bool first = step == 0 && _found;
      const std::size_t at =
          first ? (_found->column == 0 ? std::string::npos
                                       : text.rfind(_line, _found->column - 1))
                : text.rfind(_line);
      if (at == std::string::npos || (step == rows && _found && at < _found->column))
        continue;
      _found = Mark{_dropped + index, at};
      _anchor = *_found;
      _end = {_found->row, at + _line.size()};
      _scroll.show(piece_of(*_found));
      return;
    }
  }

  // As a find bar, on=find, it is a search alone over a host. Control+f in its host opens
  // it, taking the focus, as a press on its row does, which puts the caret there too;
  // open, it takes its own keys, and its row leaves the host the rest of its area. Its
  // words go to the command its finds param names, as the graph's select,find, or else to
  // find, which the editors' owner answers. Escape closes it, the focus back to the host.
  void find_bar(VP::Cook &frame) {
    for (const VP::Event &event : frame.input().events())
      point_bar(frame, event);
    if (_typed->focus != _host)
      _host_control = false;
    for (const VP::Event &event : _typed->to(_host))
      if (event.kind == VP::Event::Kind::key && event.name == "control")
        _host_control = event.down;
      else if (event.kind == VP::Event::Kind::key && event.down && event.name == "f" &&
               _host_control) {
        _open = true;
        _answer.clear();
        frame.commands().send(std::format("{}: focus {}", _own_view, _name));
      }
    if (!focused())
      _control = false;
    if (_open)
      for (const VP::Event &event : _typed->to(_name)) {
        if (event.kind == VP::Event::Kind::text)
          _answer.clear();
        edit(frame, event);
      }
    lay_out_bar(frame);
  }

  // As a press on the terminal's line does, a press on the bar puts the caret, and a drag
  // selects; the focus comes with it, as the host keeps it while the bar is pressed.
  void point_bar(VP::Cook &frame, const VP::Event &event) {
    if (event.kind == VP::Event::Kind::pointer) {
      _pointer = event.at;
      if (_line_pressed)
        drag_line();
    } else if (event.kind == VP::Event::Kind::button && event.name == "left") {
      _line_pressed.reset();
      if (!event.down || !VP_VIEW::contains(_line_row, _pointer))
        return;
      press_line(event.presses);
      if (!focused())
        frame.commands().send(std::format("{}: focus {}", _own_view, _name));
    }
  }

  // Open, a row at the top of its area, ruled off below: the prompt and the words, the
  // caret in focus, and what the last find answered, muted, after them; closed, none.
  void lay_out_bar(VP::Cook &frame) {
    const glm::ivec2 cell(_font->font.cell);
    const std::int32_t height =
        _open && cell.y > 0
            ? std::min(cell.y + 2 * margin, static_cast<std::int32_t>(_area->extent.y))
            : 0;
    *_rest = {.offset = _area->offset + glm::ivec2(0, height),
              .extent =
                  _area->extent - glm::uvec2(0, static_cast<std::uint32_t>(height))};
    const auto start = static_cast<std::int32_t>(find_prompt.size());
    const std::int32_t columns =
        cell.x == 0 ? 0
                    : (static_cast<std::int32_t>(_area->extent.x) - 2 * margin) / cell.x;
    _line_row = {};
    if (height < cell.y + 2 * margin || columns <= start) {
      frame.write(_rects, 0);
      frame.write(_labels, 0);
      frame.write(_characters, 0);
      return;
    }
    _line_row = {.offset = _area->offset,
                 .extent = {_area->extent.x, static_cast<std::uint32_t>(height)}};
    const std::span<VP_VIEW::Rect> rects = frame.write(_rects);
    rects[0] = {.offset = _area->offset,
                .extent = {_area->extent.x, static_cast<std::uint32_t>(height)},
                .role = VP_VIEW::role("panel")};
    rects[1] = {.offset = _area->offset + glm::ivec2(0, height - 1),
                .extent = {_area->extent.x, rule_width},
                .role = VP_VIEW::role("border")};
    std::uint32_t count = 2;
    Labels text{frame.write(_labels),
                frame.write(_characters),
                static_cast<float>(_font->font.cell.x)};
    const glm::ivec2 at = _area->offset + glm::ivec2(margin, margin);
    const VP_VIEW::Rect caret =
        lay_out_line(text, find_prompt, at.x, columns - start, cell, at.y);
    if (const auto chosen = line_selected(columns - start, cell, at.y))
      rects[count++] = *chosen;
    // Two blanks past the words, as much of its first line as the row holds.
    if (const auto past = start + static_cast<std::int32_t>(_line.size()) + 2;
        !_answer.empty() && past < columns)
      text.add(
          {.offset = at + glm::ivec2(past * cell.x, 0),
           .extent =
               glm::uvec2(static_cast<std::uint32_t>((columns - past) * cell.x), cell.y),
           .role = VP_VIEW::role("muted")},
          lines_of(_answer).front().substr(0, static_cast<std::size_t>(columns - past)));
    const bool typed = !_typed->to(_name).empty();
    if (focused() && _blink.shows(frame.index(), caret.offset, typed))
      rects[count++] = caret;
    frame.write(_rects, count);
    frame.write(_labels, text.label_count);
    frame.write(_characters, text.character_count);
  }

  void command(VP::Call &call) override {
    if (call.is(_help))
      help(call);
    else if (call.is(_complete))
      complete(call);
    else if (call.is(_clear))
      call.reply(clear_screen);
    else if (call.is(_wait)) {
      for (VP_VIEW::Terminal *const terminal : *_terminals)
        terminal->wait_for(call.arguments());
      call.reply(waits_answer(call.arguments()));
    } else if (call.is(_type) || call.is(_begin) || call.is(_list)) {
      const auto view_of = [&](std::string_view name) { return call.view(name); };
      VP_VIEW::Terminal &here = target(view_of, call.commands().current());
      VP_VIEW::Terminal &terminal =
          call.is(_type) ? here : chat_target(call, view_of, here);
      terminal.type(call,
                    call.is(_type)    ? Way::run
                    : call.is(_begin) ? Way::begin
                                      : Way::list);
    }
  }

  // Where a begun line of a conversation goes: to the terminal holding its tab in the
  // desk shown, else to the terminal of the desk shown, which takes the tab from any
  // other holding it, as a conversation goes where a person goes on in it; each named in
  // its chats param by a line of this one, as a command has one owner.
  template <class Find>
  VP_VIEW::Terminal &
  chat_target(VP::Call &call, const Find &view_of, VP_VIEW::Terminal &here) {
    std::string text;
    for (const std::string_view word : call.arguments())
      text.append(text.empty() ? "" : " ").append(word);
    const std::size_t chat = chat_begun(text);
    if (chat == 0)
      return here;
    const std::string_view current = call.commands().current();
    for (VP_VIEW::Terminal *const each : *_terminals)
      if (std::ranges::find(each->chats(), chat) != each->chats().end() &&
          desk_holds(view_of, each->project(), current))
        return *each;
    for (VP_VIEW::Terminal *const each : *_terminals) {
      std::vector<std::size_t> held(each->chats().begin(), each->chats().end());
      const bool holds = std::ranges::find(held, chat) != held.end();
      if (each == &here && !holds)
        held.push_back(chat);
      else if (each != &here && holds)
        std::erase(held, chat);
      else
        continue;
      call.commands().send(chats_line(each->name(), held));
    }
    return here;
  }

  std::span<const std::size_t> chats() const override {
    return _chats;
  }

  static std::string waits_answer(std::span<const std::string_view> words) {
    std::string names;
    for (const std::string_view mark : words.empty() ? words : words.subspan(1))
      names.append(names.empty() ? "" : ", ")
          .append(std::format("{} {}", words.front(), mark));
    if (names.empty() && !words.empty())
      names = words.front();
    return names.empty() ? "no dots wait here"
                         : std::format("dots wait where the next rows of {} land", names);
  }

  // Who the dots wait for, from this frame on, which the next frame shows: the node, or
  // each of its conversations named after it; or alone none, the dots gone at once. Named
  // again, as the agent part names them now and then so a terminal made anew shows them
  // too, its dots run on uncounted. The last of the chain hands it to every terminal.
  // A conversation's tab waits for its own conversation alone, the own tab for all.
  void wait_for(std::span<const std::string_view> words) override {
    each_tab([&](std::size_t chat) {
      std::vector<std::string> waited;
      for (const std::string_view mark : words.empty() ? words : words.subspan(1))
        if (chat == 0 || mark == std::format("{}{}", conversation_mark, chat))
          waited.push_back(std::format("{} {}", words.front(), mark));
      if (waited.empty() && !words.empty() && words.size() == 1 && chat == 0)
        waited.emplace_back(words.front());
      if (waited != _waited)
        _waited_since = _frame;
      _waited = std::move(waited);
      if (_waited.empty())
        drop_dots(true);
    });
  }

  // Its rows dropped as the oldest are, so a selection made before selects nothing.
  void clear() {
    _dropped += _scrollback.size();
    _scrollback.clear();
    _marked = false;
    _speaker.clear();
    _printing = false;
    _pieces.clear();
    _anchor = _end;
    fit(0);
  }

  // Every command as a tree of the words they start with: a word that more than one
  // starts with once, their usages under it without it, indented, and so again for a
  // second word, as input key; a command named as its group, as quit beside quit force,
  // is the group's row. In the order of their words, so a group reads in one place, and
  // what each does in one column. Words given keep the commands they start, as help view.
  static void help(VP::Call &call) {
    std::vector<VP::Usage> usages = call.commands().usages();
    const std::span<const std::string_view> given = call.arguments();
    std::erase_if(usages, [&](const VP::Usage &usage) {
      const std::vector<std::string_view> its = words_of(usage.usage);
      return its.size() < given.size() ||
             !std::ranges::equal(given, std::span(its).first(given.size()));
    });
    if (usages.empty()) {
      std::string named;
      for (const std::string_view word : given)
        named.append(named.empty() ? "" : " ").append(word);
      throw std::runtime_error(
          std::format("no command starts with {}; help alone lists them all", named));
    }
    std::ranges::sort(usages, {}, &VP::Usage::usage);
    std::map<std::string_view, std::size_t> begun; // usages a head starts, by its words
    for (const VP::Usage &usage : usages)
      for (const std::string_view head : heads_of(usage.usage))
        ++begun[head];
    std::vector<std::pair<std::string, std::string_view>> rows; // indented, and help
    std::set<std::string_view> opened;
    for (const VP::Usage &usage : usages) {
      std::size_t depth = 0;
      std::size_t from = 0; // where its words past the heads it is under start
      bool own = false;     // the usage is its group's row
      for (const std::string_view head : heads_of(usage.usage)) {
        if (begun[head] < 2)
          break;
        if (opened.insert(head).second) {
          own = head.size() == usage.usage.size();
          rows.emplace_back(std::string(2 * depth, ' ').append(head.substr(from)),
                            own ? usage.help : "");
        }
        from = head.size() + 1; // past the blank after it
        ++depth;
      }
      if (!own)
        rows.emplace_back(
            std::string(2 * depth, ' ')
                .append(usage.usage.substr(std::min(from, usage.usage.size()))),
            usage.help);
    }
    std::size_t width = 0;
    for (const auto &[words, help] : rows)
      if (!help.empty())
        width = std::max(width, words.size());
    // A blank row before each command of its own, not before the commands under a group's
    // head, so each command reads as a block.
    for (bool first = true; const auto &[words, help] : rows) {
      if (!std::exchange(first, false) && !words.starts_with(' '))
        call.reply("");
      call.reply(help.empty() ? words
                              : std::string(words)
                                    .append(width - words.size(), ' ')
                                    .append(column_gap)
                                    .append(sentence(help)));
    }
  }

  // What a command does, as help shows it: a sentence, a capital first and a stop last.
  static std::string sentence(std::string_view help) {
    std::string said(help);
    said.front() =
        static_cast<char>(std::toupper(static_cast<unsigned char>(said.front())));
    if (!said.ends_with('.') && !said.ends_with('?') && !said.ends_with('!'))
      said.push_back('.');
    return said;
  }

  // The words a usage starts with that may head a group: its first and its first two,
  // unless one is a placeholder.
  static std::vector<std::string_view> heads_of(std::string_view usage) {
    std::vector<std::string_view> heads;
    for (const std::string_view word : words_of(usage)) {
      if (heads.size() == help_depth || placeholder(word))
        break;
      heads.push_back(usage.substr(0, word.data() + word.size() - usage.data()));
    }
    return heads;
  }

  static void complete(VP::Call &call) {
    const std::span<const std::string_view> typed = call.arguments();
    const std::string_view begun = typed.back() == no_word ? "" : typed.back();
    std::set<std::string> found; // sorted, and each once
    for (const VP::Usage &usage : call.commands().usages()) {
      std::vector<std::string_view> words = words_of(usage.usage);
      if (kind_of(words.back()).more && words.size() < typed.size())
        words.resize(typed.size(), words.back());
      if (words.size() < typed.size())
        continue;
      const bool fits =
          std::ranges::equal(typed.first(typed.size() - 1),
                             std::span(words).first(typed.size() - 1),
                             [](std::string_view given, std::string_view word) {
                               return placeholder(word) || given == word;
                             });
      const std::string_view next = words[typed.size() - 1];
      if (!fits)
        continue;
      for (const std::string &word : placeholder(next) ? names(next, call, typed, begun)
                                                       : std::vector{std::string(next)})
        if (word.starts_with(begun) || placeholder(word))
          found.insert(word);
    }
    for (const std::string &word : found)
      call.reply(word);
  }

  // A line type brought, which the next frame runs or begins.
  struct Brought {
    std::string text;
    Way way = Way::run;
  };

  VP::Command _help;
  VP::Command _complete;
  VP::Command _clear;
  VP::Command _type;
  VP::Command _begin;
  VP::Command _list;
  VP::Command _wait;
  const VP_VIEW::Terminals *_before = nullptr; // a connection's; none for none
  VP_VIEW::Terminals *_terminals = nullptr;    // those, then itself
  bool _head = false;            // it answers the terminal's commands for all of them
  std::string _last;             // the terminal, or its graph, in focus last, by name
  std::string _graph;            // the node its place comes from; empty for none
  std::vector<Brought> _brought; // since the frame before, in the order they came
  std::string _view;             // the current view, as last found; empty for the host
  std::string _folder; // that view's, or the graph's place, as the prompt shows it
  const VP_VIEW::Place *_place = nullptr; // a connection's; none for none
  std::string _placed;                    // its folder, as the prompt last showed it
  bool _followed = false;                 // until the first frame finds the current view
  std::vector<std::string> _kept;         // the views the log keeps to, as it was told
  bool _prompted = false;
  bool _window = false;
  VP::TerminalPort *_terminal = nullptr; // while a person's keys edit the line there
  // In a window: what it reads and writes, and the line being typed.
  const VP_VIEW::Rect *_area = nullptr;
  const VP_VIEW::Metrics *_font = nullptr;
  const VP_VIEW::Typed *_typed = nullptr;
  std::string _name;                   // as the focus names it
  glm::vec2 _pointer{};                // as the events so far left it
  std::optional<std::string> _project; // the view its desk is for; none for none
  std::string _title;
  VP_VIEW::Items *_tabs = nullptr; // what a panel shows for it: its own, then its chats'
  // Its tabs, its own first, then a conversation's each, as its chats param lists them:
  // what each keeps while another shows, the one shown's in the members below; the
  // conversation shown, 0 for its own; and the conversations it holds a tab of.
  std::vector<Tab> _kept_tabs{Tab{}};
  std::size_t _shown_chat = 0;
  std::vector<std::size_t> _chats;
  VP::Upload<VP_VIEW::Rect> _rects;
  VP::Upload<VP_VIEW::Label> _labels;
  VP::Upload<VP_VIEW::Character> _characters;
  std::deque<Shown> _scrollback;
  // The node that printed last, whose name shows over its rows, and whether the newest
  // row is one it printed.
  std::string _speaker;
  bool _printing = false;
  bool _helping = false; // the newest rows it printed answer a line of help it ran
  // Who the dots wait for, a node or a node's conversation, none for none, and the frame
  // one last printed, or the wait began, from which they count; and the row the dots
  // brought first, with who spoke last before them and whether it printed the newest row.
  std::vector<std::string> _waited;
  std::uint64_t _waited_since = 0;
  Dots _dots;
  // The line typed or run last whose answer is not known yet, by its row counted from
  // the first ever kept, and the frame it came in, as a refusal comes in the log the
  // frame after; and the frame now.
  std::optional<std::size_t> _pending;
  std::uint64_t _pending_frame = 0;
  std::uint64_t _frame = 0;
  std::size_t _dropped = 0; // rows the scrollback dropped from its front, or clear took
  // Its rows as the area shows them, wrapped to the columns they were wrapped to last.
  std::deque<Piece> _pieces;
  std::size_t _wrapped_to = 0;
  Scroll _scroll;          // the pieces shown
  Mark _anchor;            // where a drag over the scrollback started
  Mark _end;               // where it is now; the anchor itself for no selection
  bool _selecting = false; // from a press on the scrollback until it is let go
  bool _control = false;   // held, so c copies the selection and v pastes
  // Shift held, as the window says whatever part has the focus: the wheel scrolls across,
  // and a press stretches a selection.
  bool _shift_held = false;
  bool _marked = false; // a press left a place in the rows, shown as a caret
  // The IDs the ids param's files define, those files, and whether they were read since
  // named; the reference the pointer is over, and the one a press began on.
  Ids _ids;
  std::vector<std::string> _id_files;
  bool _ids_read = true;
  std::optional<Pointed> _hovered;
  std::optional<Pointed> _pressed_on;
  std::string _line;
  std::size_t _caret = 0;
  // Where the selection of the line starts, the caret at its other end; none for none.
  std::optional<std::size_t> _from;
  // The field: the line typed as it wraps there, the rows it shows, the caret and size of
  // the line when it last followed the caret, the least rows a drag of the rule above it
  // left it, and whether the rule is held, and its rows when pressed.
  std::vector<Wrapped> _wrapped{Wrapped{}};
  Scroll _field;
  std::pair<std::size_t, std::size_t> _caret_shown;
  std::uint32_t _rows = 1;
  bool _dividing = false;
  std::uint32_t _rows_held = 1;
  // Where the line typed shows, which a press reaches, and its first character, across;
  // and where a press on it put the caret, which a drag selects from until let go.
  VP_VIEW::Rect _line_row{};
  std::int32_t _line_left = 0;
  std::optional<std::size_t> _line_pressed;
  bool _shift = false; // held, so control with z makes an edit taken back again
  // The line before each edit, and before each taken back, the newest last; whether the
  // last edit typed, and where it left the caret, so the next typed there joins it; and
  // how many lines were sent, as each starts the edits anew.
  std::vector<Line> _undone;
  std::vector<Line> _redone;
  bool _typing = false;
  std::size_t _typed_to = 0;
  std::size_t _sent = 0;
  Caret _blink;           // the caret's mark, as it blinks
  std::size_t _first = 0; // the first character of the line shown
  std::vector<std::string> _history;
  std::size_t _recalled = 0;        // the line recalled; past the history for a new one
  std::string _draft;               // the line being typed when up first recalled one
  std::vector<std::string> _sticky; // the words that stay typed, from its sticky param
  // A search: whether the line is one, the line typed it set aside, the words searched
  // for last, and where they were found last, which the next find goes on from.
  bool _finding = false;
  std::string _set_aside;
  std::string _words;
  std::optional<Mark> _found;
  // As a find bar: the node whose control+f opens it, held as its keys say, the view its
  // lines go to, whether it is open, what the last find answered, and the Rect it leaves
  // the host.
  bool _finder = false;
  std::string _host;
  std::string _finds; // the command its words go to, its words joined by blanks
  bool _host_control = false;
  std::string _own_view;
  bool _open = false;
  std::string _answer;
  VP_VIEW::Rect *_rest = nullptr;
};

} // namespace

VP_OPERATOR(CommandLine);
