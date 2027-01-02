// Longer than a file should be (CPP12): the line typed, its completion, its history and
// the rows above it are one part's job, and a part's class stays in one file's unnamed
// namespace, so two copies of the part in one binary never clash.
#include "Canvas.h"
#include "contracts/Font.h"
#include "contracts/Item.h"
#include "contracts/Label.h"
#include "contracts/Palette.h"
#include "contracts/Place.h"
#include "contracts/Rect.h"
#include "contracts/Terminals.h"
#include "contracts/Typed.h"
#include "Field.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Caret.h"
#include "shared/Connections.h"
#include "shared/Fields.h"
#include "shared/Labels.h"
#include "shared/Links.h"
#include "shared/Params.h"
#include "shared/Paths.h"
#include "Rows.h"
#include "Tabs.h"
#include "shared/Presented.h"
#include "shared/Scroll.h"
#include "shared/Strip.h"
#include "shared/Words.h"

#include <glm/common.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "When Jesus therefore had received the vinegar, he said, It is finished: and he bowed
// his head, and gave up the ghost." John 19:30

constexpr std::string_view clear_screen = "\x1b[2J\x1b[H"; // ANSI: erase it, then home
constexpr std::size_t help_depth = 2; // words a group's head holds at most: input key
constexpr std::string_view help_word = "help";
// What help says each command does, as text, as a man page reads, while the commands'
// own words show as lines to type (runs_of), so the column of commands reads at a glance.
constexpr std::uint32_t does_role = VP_VIEW::role("text");
// What complete reads as a word not begun, since a line's words cannot be empty.
constexpr std::string_view no_word = "\"\"";
// After a usage's last placeholder: it takes one argument or more.
constexpr std::string_view one_or_more = "...";
constexpr std::string_view node_end = ": ";       // after the node a log line names
// A problem shows as a compiler shows one: its label, error: or warning:, in place of
// the log's mark, by level, and what a refusal says to do, past its first ; outside a
// line to type, on a row of its own after note:, so the cause reads first.
constexpr std::array<std::string_view, 2> problem_marks{"{!!!} ", "{ ! } "};
constexpr std::array<std::string_view, 2> problem_labels{"error: ", "warning: "};
constexpr std::string_view note_label = "note: ";
constexpr std::string_view advice_mark = "; ";
// How far in from a line typed the rows after it sit, so each line typed starts a block
// the rows it brought hang under.
constexpr std::uint32_t answer_indent = 2;
// A short row a node prints that ends in a colon heads those under it, as claude heads
// them, in a hue of its own.
constexpr std::size_t heading_most = 48;
constexpr std::uint32_t heading_role = VP_VIEW::role("type");
// While a node works on what it prints next, as the agent part while claude thinks, dots
// run where its next row lands: none, then one more each dot_frames up to three, and
// again, counted from the frame it last printed, so rows that come close together show
// none between them. Frames count, as the caret's blink does, so a replay draws them
// alike (C01).
constexpr std::string_view waiting_dots = "...";
// How a node's step starts once its turn ended, as done at, is shared/Printed.h's
// ended_words, so it shows as the turn's state, as the dots did.
constexpr std::uint64_t dot_frames = 18; // 0.3 s each at the run's default 60 a second
// How many frames a tab let go waits for a terminal holding its conversation: a terminal
// a panel's split makes on a project's desk joins the chain a frame after the tab left
// the old one, and a tab none takes in that time goes, as a closed tab does (A03).
constexpr std::size_t parked_frames = 8;
// After a mark of type wait, what its turn wrote so far, after Printed.h's used_mark, as
// #3=2.1k, which shows after the time as 2.1k tokens, so a long turn shows how much it is
// doing, not only how long.
constexpr std::string_view used_unit = "tokens";
constexpr std::size_t waited_most = 64; // bytes of the time and tokens, as 59 min 59 s
// Who a block's rows are, a rail down their left in their color, as the graph's layer
// buttons show theirs: the person's ai questions in the docs' green, a node's rows, as
// claude's, in the blue of the accent, and vulpen's, the lines typed to it with what they
// answered and the log's, in the purple of the code's keywords. The rows lie on the
// ground itself, as a terminal's do, but a problem's, on a wash of its level's color, so
// color marks only who speaks and what went wrong, by Block.
enum class Owner : std::uint8_t { none, person, node, vulpen };
constexpr std::array<Owner, 9> owners{Owner::none,
                                      Owner::none,
                                      Owner::person,
                                      Owner::vulpen,
                                      Owner::node,
                                      Owner::node,
                                      Owner::node,
                                      Owner::vulpen,
                                      Owner::node};
constexpr std::uint32_t person_role = VP_VIEW::role("string");
constexpr std::uint32_t node_role = VP_VIEW::role("accent");    // claude, in blue
constexpr std::uint32_t accent_role = VP_VIEW::role("keyword"); // vulpen, in purple
constexpr std::array<std::uint32_t, 4> owner_roles{
    0, person_role, node_role, accent_role};
// How much of the ground shows through a problem's wash, as clear, and through a rail.
constexpr float wash_clear = 0.985f;
constexpr float rail_clear = 0.5f;
// A rail is a quarter of a cell wide, and never less than two pixels, so it shows.
constexpr std::int32_t rail_share = 4;
constexpr std::int32_t rail_least = 2;
// An answer nested by blanks, as ls's folders in folders, shows a guide of a pixel down
// each level's blanks, under the first letter of the row it is inside, as an editor's
// indent guides, so the tree reads by its levels; two columns a level, as ls nests, and
// at most four, so a deep tree stays quiet.
constexpr std::size_t guide_step = 2;
constexpr std::size_t guides_most = 4;
constexpr float guide_clear = 0.6f;
constexpr std::int32_t edge_cells = 2; // left of the rail, as wide as two blanks
constexpr std::int32_t pad_cells = 1;  // blanks between the rail and the text
// The columns left of the field's text, as wide as the rows' margin and the rail's, where
// the head of the line typed hangs before the >, as ai >.
constexpr auto hang_room = static_cast<std::size_t>(edge_cells + pad_cells);
constexpr std::size_t parting_rows = 1;      // blank rows parting two owners' blocks
constexpr std::string_view tag_start = " #"; // a #tag after a sticky word
// What ends the number of an item of a numbered list typed in a conversation's tab, as
// 1., which a line break after it numbers on.
constexpr std::string_view number_end = ".";
// What gives a hidden panel its room again, where a docking seats it.
constexpr std::string_view panel_show = "panel show";
// What splits a panel beside itself there, and the side a terminal more comes at.
constexpr std::string_view panel_move = "panel move";
constexpr std::string_view new_side = "right";
// What gives a node the keys, where the keys part reads them.
constexpr std::string_view focus_command = "focus";
// After a conversation's tab while rows came to it behind another, as ai #3*, as an
// editor's tab marks a file changed since saved; it goes once the tab shows. And after
// one whose claude asks the person, as type asks names it, while it asks, which lights
// the mark of rows unseen as a turn done does.
constexpr std::string_view unseen_mark = "*";
constexpr std::string_view asks_mark = " (asks)";
// The lines a conversation added and those it removed, in the editor's colors for a
// diff's rows; and what a press on them asks after the conversation's line: the files, as
// ai #3 /diff all.
constexpr std::uint32_t added_role = VP_VIEW::role("string");
constexpr std::uint32_t removed_role = VP_VIEW::role("error");
constexpr std::string_view all_changes = "/diff all";
// While a conversation's claude works behind another tab, the # of its tab turns through
// these, as strokes of the # taken away and put back, each turn_frames, so a row of tabs
// shows which work, and none changes its width; the tab shown has its dots. Not > or @,
// which mean a prompt and a file.
constexpr std::string_view turning_marks = "#=-+";
constexpr std::uint64_t turn_frames = 30; // 0.5 s each at the run's default 60 a second
// Past the most bytes the line a problem's fix label begins takes, its rows are cut.
constexpr std::size_t fix_most = 1000;
// Seconds between two readings of the ids param's files, however often the view binds.
constexpr double ids_every = 2.0;
// What a right press on a tab opens, as menu.ini names its sections: a conversation's
// lines, its #tag pressed, and the section of its kind for the terminal's own, its node
// pressed. Its kind while its kind param names none is its recipe's name.
constexpr std::string_view chat_menu = "chat";
constexpr std::string_view own_kind = "command-line";
// Before a command of what a sticky word talks to, as ai /usage, which goes where it is.
constexpr char command_mark = '/';
// A step's dot: a third of a cell wide, and never less than two pixels, so it shows; the
// bar down from it, beside what the step printed, half as wide, and a pixel at least.
constexpr std::int32_t dot_share = 3;
constexpr std::int32_t dot_least = 2;
constexpr std::int32_t bar_share = 2;
constexpr std::string_view find_prompt =
    "find: "; // the line a search's words are typed on
// The prompt the field shows takes at most a half of its columns.
constexpr std::int32_t prompt_share = 2;
// Under the head's row, the columns the line typed starts in from the left: past the >
// that leads its first row, flush with the folder above it.
constexpr std::size_t head_indent = prompt_end.size();
// The grey of the head row's words, its folder and the status: on the strips' ground the
// muted grey reads too faint, so the files' grey, as the tree shows them.
constexpr std::string_view head_words_role = "file";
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
// on, and the one a graph's place comes to, by the graph's port of that name; and the one
// a graph hands its chain on by, as each has, so a node without it is none.
constexpr std::string_view before_port = "before";
constexpr std::string_view terminals_port = "terminals";
constexpr std::string_view place_port = "place";
constexpr std::string_view graphs_port = "graphs";
// The graph part's command, which typed here moves the terminal alone.
constexpr std::string_view cd_command = "cd";
// What parts a typed path into folders: Windows takes \ beside /.
constexpr std::string_view separators =
    std::filesystem::path::preferred_separator == '/' ? "/" : "/\\";

// In a window: what it keeps, and how it lays out, in pixels.
constexpr std::size_t scrollback_rows = 1000; // the oldest go first (A03)
constexpr std::size_t history_lines = 100;
// The most a line typed holds, which a paste past it is refused at, so the line, its
// undo steps and the history keep to a bound (A03).
constexpr std::size_t line_most = std::size_t{1} << 20;
// The bytes the undo steps and the history keep at most each, their oldest going past.
constexpr std::size_t kept_bytes = std::size_t{16} << 20;
// The newest lines a ghost is looked for among, each asking complete a word at a time,
// so a letter typed asks little however long the history.
constexpr std::size_t ghost_tries = 8;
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
// A row's runs of color, a Label each, and a step's cut mark or a problem's fix label;
// the prompt's and each field row's two, and the words beside them on the field's first
// row: the folder and its cut mark, the dots, the time, and each word of the settings
// and the plan's use.
constexpr std::uint32_t label_room = (runs_most + 1) * rows_most + 17;
// The ground, the head row's ground, the rule above the field, the caret, the three bars'
// thumbs, the place pressed in the rows, the line under the reference pointed at, a row
// shown's band, its inset ground, its selection, its step's dot or item's bullet and the
// rule above a sticky line, its guides, and a field row's selection.
constexpr std::uint32_t rect_room = 10 + (9 + guides_most) * rows_most;
// The field of the line typed grows with the rows it wraps to, up to a third of the
// area's, until a drag of the rule above it leaves it a height of its own, fewer rows
// than the line's too, which a second press on the rule in a row lets go again. The rule
// takes a press from a pixel above it down to the field, and shows lit and thicker while
// held or pointed at.
constexpr std::int32_t grow_share = 3;
constexpr std::int32_t rule_held = 2;
constexpr std::uint32_t character_room = 65536;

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
    std::vector<std::string_view> its = VP::words_in(usage.usage);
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
    std::vector<std::string_view> its = VP::words_in(usage.usage);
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

// Where the word at the end of a line begun starts, its end after a blank. A quote not
// closed yet starts one word whatever blanks follow, as "my f, so a name holding a blank
// completes as any other.
std::size_t begun_at(std::string_view line) {
  const std::vector<std::string_view> words = VP::words_in(line);
  const auto place = [&](std::string_view word) {
    return static_cast<std::size_t>(word.data() - line.data());
  };
  for (const std::string_view word : words)
    if (word.starts_with(VP::word_quote) &&
        (word.size() == 1 || !word.ends_with(VP::word_quote)))
      return place(word);
  return words.empty() || place(words.back()) + words.back().size() < line.size()
             ? line.size()
             : place(words.back());
}

// The folders and files where a path begun points, each as the whole word, from where the
// line asking counts, as its <file> or <project> would resolve: the folder a person
// typed it at. A hidden one shows once the name begun starts with a dot, as in a shell. A
// folder that cannot be listed, as a file followed by /, is refused by the file port,
// naming why.
std::vector<std::string> paths(VP::Call &call, std::string_view begun) {
  const std::string_view folder = begun.substr(0, begun.find_last_of(separators) + 1);
  const bool hidden = begun.substr(folder.size()).starts_with('.');
  std::vector<std::string> paths;
  for (const std::string &name : call.files().list(call.resolved(folder)))
    if (hidden || !name.starts_with('.'))
      paths.push_back(std::string(folder).append(name));
  return paths;
}

// The folders a <folder> begun may become, as cd goes into them: by path, each as paths
// lists it, for a word naming a folder; else by name where the line counts from, as cd
// names the box showing it, with the views hosted there, whose boxes show beside the
// nodes.
std::vector<std::string> folders(VP::Call &call, std::string_view begun) {
  const bool typed = std::filesystem::path(begun).has_parent_path();
  std::vector<std::string> folders;
  for (std::string &path : paths(call, begun))
    if (path.ends_with('/'))
      folders.push_back(typed ? std::move(path) : path.substr(0, path.size() - 1));
  const auto bare = [](std::filesystem::path path) {
    path = path.lexically_normal();
    return path.has_filename() ? path : path.parent_path();
  };
  const VP::View &view = call.view();
  if (!typed && bare(call.resolved({})) == bare(view.file.parent_path()))
    for (const VP::Child &child : view.children)
      folders.push_back(child.name);
  return folders;
}

// The names of the files the view holds, as a word naming no folder names one: its
// nodes', as it runs, each recipe unfolded.
std::vector<std::string> held(VP::Call &call) {
  std::vector<std::string> names;
  for (const VP::Node &node : call.unfolded().nodes)
    names.insert(names.end(), node.files.begin(), node.files.end());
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

// What a <project> may be, as view list projects lists them: with no folder typed each by
// its name, past the folder grouping some; else the paths the word may become and, as ../
// wherever the line counts from, the projects in repositories beside vulpen's own, each
// without a / after it, so the line is whole once it is there. None where no part lists
// them.
std::vector<std::string> projects_for(VP::Call &call, std::string_view begun) {
  constexpr std::string_view beside = "../";
  const bool typed = std::filesystem::path(begun).has_parent_path();
  std::vector<std::string> names =
      typed ? paths(call, begun) : std::vector<std::string>();
  try {
    const std::string listed = call.commands().send("view list projects");
    for (const std::string_view line : lines_of(listed))
      if (!line.empty() && line.starts_with(beside) == typed) {
        std::erase(names, std::format("{}/", line));
        names.emplace_back(typed ? line : line.substr(line.rfind('/') + 1));
      }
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
    const std::filesystem::path file =
        call.resolved(VP::unquoted(typed[typed.size() - 2]));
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
  } else if (kind == "<project>") {
    names = projects_for(call, begun);
  } else if (kind == "<file>" ||
             (kind == "<path>" && std::filesystem::path(begun).has_parent_path())) {
    names = paths(call, begun);
  } else if (kind == "<path>") {
    names = held(call);
  } else {
    names.emplace_back(word);
  }
  return names;
}

// The longest start the words share, ending where a character does: two names that
// first differ inside a character share only the bytes before it (F-271).
std::string_view shared_start(std::span<const std::string_view> words) {
  std::string_view shared = words.front();
  for (const std::string_view word : words.subspan(1)) {
    const auto differs = std::ranges::mismatch(shared, word).in1;
    shared = shared.substr(0, static_cast<std::size_t>(differs - shared.begin()));
  }
  return shared.substr(0, character_start(words.front(), shared.size()));
}

// Where a terminal's text goes in its area, in pixels: the columns of text, where text
// starts, the top of the line typed, the rule above it, the bottom of the scrollback's
// rows, and their room. It has room for the prompt, a column to type in and a row of
// scrollback, or it shows nothing, as without a font.
struct Grid {
  std::int32_t columns = 0;
  std::int32_t left = 0;
  std::int32_t line = 0; // the field's top, its prompt's row
  std::int32_t typed =
      0; // the top of the line typed's rows: the field's, or under its head
  std::int32_t rule = 0;
  std::int32_t bottom = 0;
  std::int32_t above = 0;
  bool room = false;
};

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

// The most settings, and the most parts of the plan's use, the field's first row shows.
constexpr std::size_t head_parts_most = 8;
// Between the parts of the plan's use, as type status sends them.
constexpr std::string_view use_parting = ", ";

// A setting's value short: a model's family alone, as opus for opus-5-5 or
// default=opus-5-5, which tells the models apart at a glance; others whole, as xhigh.
std::string_view short_value(std::string_view value) {
  if (const std::size_t equals = value.find('='); equals != std::string_view::npos)
    value = value.substr(equals + 1);
  const std::string_view family = value.substr(0, value.find('-'));
  return family.empty() ? value : family;
}

// A label of the plan's use short: a word of letters its first, as w for week; one
// holding a number whole, as 5h.
std::string_view short_label(std::string_view label) {
  const bool letters = std::ranges::all_of(label, [](char each) {
    return std::isalpha(static_cast<unsigned char>(each)) != 0;
  });
  return letters ? label.substr(0, 1) : label;
}

// The words of a terminal's field's first row besides what is typed, by how much each is
// needed. In a window, the head row's folder at its left, then dots while a turn works
// and the time beside them; in a conversation's tab, at its right, the conversation's
// settings as the agent part sends them, model opus-5-5 effort high, and the plan's use
// as type status sent it, 5h [===-------] 28%, week [======----] 61%. Each step shows
// what the step before did and one thing more, and the row shows the most steps that
// fit: the folder's own name, cut to fit; the dots; each setting's value short, as opus;
// each part of the plan's use without its bar, its label short, as w 61%; the time; the
// values whole; the whole folder; the bars; and the settings' words and the labels whole.
// So a narrow terminal still says where it is, that a turn works and what answers there.
// Views of the words given, so a frame allocates nothing for it (CPP10).
struct HeadRow {
  struct Pair {
    std::string_view word;  // model
    std::string_view value; // opus-5-5
  };
  struct Use {
    std::string_view label; // week
    std::string_view bar;   // [======----]
    std::string_view rest;  // 61%
  };
  // Which words show at a step.
  struct Shown {
    std::size_t values = 0; // the settings whose values show
    std::size_t uses = 0;   // the parts of the plan's use that show
    bool dots = false;
    bool time = false;
    bool whole_values = false;
    bool whole_folder = false;
    bool bars = false;
    bool words = false;
  };

  std::string_view folder; // the whole folder; none without a head row
  std::size_t fixed = 0;   // without one, the columns the prompt and the line typed take
  bool dots = false;       // whether dots run
  std::size_t lit = 0;     // how many of them show this frame
  std::string_view time;   // beside them
  std::array<Pair, head_parts_most> pairs{};
  std::size_t pair_count = 0;
  std::array<Use, head_parts_most> uses{};
  std::size_t use_count = 0;

  // The settings, as the agent part sends them: a word and its value by turns.
  void take_pairs(std::string_view words) {
    std::string_view word; // waiting for its value
    for (std::size_t at = 0; at < words.size() && pair_count < pairs.size();) {
      const std::size_t end = std::min(words.find(' ', at), words.size());
      if (end > at && word.empty())
        word = words.substr(at, end - at);
      else if (end > at)
        pairs[pair_count++] = {.word = std::exchange(word, {}),
                               .value = words.substr(at, end - at)};
      at = end + 1;
    }
  }

  // The plan's use, as type status sent it: parts parted by a comma, each its label where
  // a word comes after it, a bar in brackets, and the words after them, as 28%.
  void take_uses(std::string_view words) {
    for (std::size_t at = 0; at < words.size() && use_count < uses.size();) {
      const std::size_t end = std::min(words.find(use_parting, at), words.size());
      std::string_view part = words.substr(at, end - at);
      Use &use = uses[use_count++];
      if (const std::size_t space = part.find(' ');
          space != std::string_view::npos && !part.starts_with('[')) {
        use.label = part.substr(0, space);
        part = part.substr(space + 1);
      }
      if (const std::size_t close = part.find(']');
          part.starts_with('[') && close != std::string_view::npos) {
        use.bar = part.substr(0, close + 1);
        part = part.substr(std::min(close + 2, part.size()));
      }
      use.rest = part;
      at = end + use_parting.size();
    }
  }

  // The folder's own name, its last, as ide for src/runtime/recipes/vulpen/ide.
  std::string_view name() const {
    const std::string_view trimmed = folder.size() > 1 && folder.ends_with('/')
                                         ? folder.substr(0, folder.size() - 1)
                                         : folder;
    const std::size_t slash = trimmed.rfind('/');
    return slash == std::string_view::npos || slash + 1 == trimmed.size()
               ? trimmed
               : trimmed.substr(slash + 1);
  }

  // How many steps there are: the folder's, the dots', one a setting and one a part of
  // the plan's use, then the time's, the whole values', the whole folder's, the bars' and
  // the words'.
  std::size_t steps() const {
    return pair_count + use_count + 7;
  }

  Shown shown_at(std::size_t step) const {
    const std::size_t past = step > 0 ? step - 1 : 0; // the steps past the dots
    const std::size_t base = 1 + pair_count + use_count;
    return {.values = std::min(past, pair_count),
            .uses = std::min(past - std::min(past, pair_count), use_count),
            .dots = step >= 1,
            .time = step > base,
            .whole_values = step > base + 1,
            .whole_folder = step > base + 2,
            .bars = step > base + 3,
            .words = step > base + 4};
  }

  // The most steps that fit the columns, the first however few there are.
  Shown fitting(std::size_t columns) const {
    Shown best = shown_at(0);
    for (std::size_t step = 1; step < steps(); ++step) {
      const Shown shown = shown_at(step);
      if (width(shown) > columns)
        break;
      best = shown;
    }
    return best;
  }

  std::size_t width(const Shown &shown) const {
    const std::size_t right =
        walk_right(shown, [](std::string_view, std::size_t, bool) {});
    return left(shown) + (right == 0 ? 0 : column_gap.size()) + right;
  }

  // The columns the left takes: the folder, a blank, the dots, a gap and the time.
  std::size_t left(const Shown &shown) const {
    if (folder.empty())
      return fixed;
    std::size_t columns = shown.whole_folder ? folder.size() : name().size();
    if (dots && shown.dots)
      columns += 1 + waiting_dots.size();
    if (dots && shown.time && !time.empty())
      columns += column_gap.size() + time.size();
    return columns;
  }

  // Hands each word of the right as it shows to put, with its column from the right's
  // start and whether it is a value; the columns the right takes. A word and its value a
  // blank apart, as are a part's words, and each setting and part a gap from the next.
  template <typename Put> std::size_t walk_right(const Shown &shown, Put &&put) const {
    std::size_t column = 0;
    std::size_t gap = 0; // before the next word
    const auto word = [&](std::string_view each, bool value) {
      if (each.empty())
        return;
      column += gap;
      put(each, column, value);
      column += each.size();
      gap = 1;
    };
    const auto next = [&] { gap = column == 0 ? 0 : column_gap.size(); };
    for (const Pair &pair : std::span(pairs).first(shown.values)) {
      next();
      if (shown.words)
        word(pair.word, false);
      word(shown.whole_values ? pair.value : short_value(pair.value), true);
    }
    for (const Use &use : std::span(uses).first(shown.uses)) {
      next();
      word(shown.words ? use.label : short_label(use.label), false);
      if (shown.bars)
        word(use.bar, false);
      word(use.rest, false);
    }
    return column;
  }

  // Lays the words out on the row at line, from left over columns: the folder's on the
  // head row's ground in its grey, the dots in a node's color and the time muted; the
  // right's words grey and the values brighter, so they read first. Without a head row
  // the grey is the muted one and the values the head row's grey.
  void lay_out(Labels &text,
               std::int32_t left,
               std::int32_t line,
               std::size_t columns,
               glm::ivec2 cell) const {
    const Shown shown = fitting(columns);
    const bool headed = !folder.empty();
    const std::uint32_t grey =
        headed ? VP_VIEW::role(head_words_role) : VP_VIEW::role("muted");
    const std::uint32_t bright =
        headed ? VP_VIEW::role("text") : VP_VIEW::role(head_words_role);
    const auto at = [&](std::size_t column) {
      return glm::ivec2(left + static_cast<std::int32_t>(column) * cell.x, line);
    };
    if (headed) {
      std::string_view shown_folder = shown.whole_folder ? folder : name();
      std::size_t column = 0;
      if (shown_folder.size() > columns) {
        const std::size_t mark = columns > step_cut.size() ? step_cut.size() : 0;
        add_words(text, step_cut.substr(0, mark), at(0), cell, grey);
        shown_folder = shown_folder.substr(shown_folder.size() - (columns - mark));
        column = mark;
      }
      add_words(text, shown_folder, at(column), cell, grey);
      column += shown_folder.size() + 1;
      if (dots && shown.dots)
        add_words(text, waiting_dots.substr(0, lit), at(column), cell, node_role);
      if (dots && shown.time)
        add_words(text,
                  time,
                  at(column + waiting_dots.size() + column_gap.size()),
                  cell,
                  VP_VIEW::role("muted"));
    }
    const std::size_t right =
        walk_right(shown, [](std::string_view, std::size_t, bool) {});
    if (right == 0)
      return;
    walk_right(shown, [&](std::string_view word, std::size_t column, bool value) {
      add_words(text, word, at(columns - right + column), cell, value ? bright : grey);
    });
  }
};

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
    const std::string on = node.param<std::string>(on_param);
    check_word(on_param, on, {"terminal", on_window, "find", "chats"});
    _window = on != "terminal";
    _finder = on == "find";
    _chats_alone = on == "chats";
    // The words typed in each tab are kept between runs only with drafts=yes, none unless
    // set, as a line left typed comes back in a desk that comes again, days later too.
    const std::string drafts =
        node.sets("drafts") ? node.param<std::string>("drafts") : "no";
    check_word("drafts", drafts, {"yes", "no"});
    _drafts.in(_window && !_finder && drafts == "yes"
                   ? node.view().file.parent_path() / drafts_folder / node.name()
                   : std::filesystem::path());
    // The words a line may start with that stay typed for the next line, as ai, whose
    // words are to someone: so a conversation goes on without typing its word again.
    _sticky.clear();
    if (node.sets("sticky")) {
      std::string words = node.param<std::string>("sticky");
      std::ranges::replace(words, ',', ' ');
      for (const std::string_view word : VP::words_in(words))
        _sticky.emplace_back(word);
    }
    // The app's words for what the first sticky word talks to, none without them: the
    // word after it that starts a conversation, as ai /new, which words typed in the own
    // tab start one with, unless a tab it started so here holds nothing yet; and the one
    // a problem's row offers at its right while the pointer is over it, as ai fix, whose
    // press begins that line with the problem's rows after it, for the person to send as
    // it is or add to first, so what it talks to is asked only once they send it (A00).
    _starts = node.sets("starts") ? node.param<std::string>("starts") : std::string();
    _fix_word = node.sets("fixes") ? node.param<std::string>("fixes") : std::string();
    // The app's words for a person with nothing open yet, none without them: what to type
    // first, a line of them in its own tab while no project is hosted (greet).
    _greeting =
        node.sets("greeting") ? node.param<std::string>("greeting") : std::string();
    _greets = true;
    // The app's words for a first word no command starts, none without them: where a
    // command of another app of it runs, as the ide's graph does in the ide, which the
    // refusal, listing the commands there are, cannot know (apart).
    _apart = node.sets("apart") ? node.param<std::string>("apart") : std::string();
    // Only while the view they speak of is not hosted, as apart_view names it: with it
    // there its commands are there too, and such a word is a slip of a key.
    _apart_view =
        node.sets("apart_view") ? node.param<std::string>("apart_view") : std::string();
    // A line sent before shows its rest as a ghost only with ghost=yes, none unless set.
    const std::string ghosts =
        node.sets("ghost") ? node.param<std::string>("ghost") : "no";
    check_word("ghost", ghosts, {"yes", "no"});
    _ghosts = ghosts == "yes";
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
    _kind = node.sets(kind_param) ? node.param<std::string>(kind_param)
                                  : std::string(own_kind);
    if (_finder) {
      // A find bar draws its one row itself; a terminal hands what it draws to a screen
      // part (Canvas), so it keeps no GPU buffer.
      _rects = node.upload<VP_VIEW::Rect>("rects", rect_room);
      _labels = node.upload<VP_VIEW::Label>("labels", label_room);
      _characters = node.upload<VP_VIEW::Character>("characters", character_room);
      _host = node.param<std::string>("host");
      _finds = node.sets("finds") ? node.param<std::string>("finds")
                                  : std::string(find_command);
      std::ranges::replace(_finds, ',', ' ');
      _rest = &node.output<VP_VIEW::Rect>("rest");
      return;
    }
    _title = node.param<std::string>("title");
    // The files whose rows define IDs, as **V07**, from the node's folder, which a press
    // on an ID opens at its row; read at the next cook where they are others than before.
    std::vector<std::string> id_files;
    if (node.sets("ids")) {
      std::string files = node.param<std::string>("ids");
      std::ranges::replace(files, ',', ' ');
      for (const std::string_view file : VP::words_in(files))
        id_files.push_back(
            (std::filesystem::path(node.folder()) / file).lexically_normal().string());
    }
    if (id_files != _id_files) {
      _id_files = std::move(id_files);
      _ids_read.reset();
    }
    _ids_due = true;
    // The rows the field keeps, as a drag of the rule above it sets them.
    _set_rows.reset();
    if (node.sets("rows"))
      _set_rows = node.param<std::uint32_t>("rows");
    if (_set_rows == 0u)
      throw std::runtime_error("param rows = 0: the field keeps one row at least");
    _tabs = &node.output<VP_VIEW::Items>("tabs");
    // The conversations it holds a tab of, as 3,5, which its lines name as they change,
    // so a desk's file and a replay bring their tabs back.
    hold(node.sets(chats_param) ? node.param<std::string>(chats_param) : std::string());
    // A desk kept while the own tab could talk in a conversation names that one in own
    // too: asked for and left at that, as a param nothing reads is refused.
    static_cast<void>(node.sets(old_own_param));
    // The graph a connection to its place pairs it with, whose presses and menus run
    // their lines here; where that graph is moves nothing here unless the two are linked,
    // as the terminal keeps its own folder, which cd typed here moves, as a shell's.
    _place = connected(node.view(), _name, place_port)
                 ? &node.input<VP_VIEW::Place>(place_port)
                 : nullptr;
    _graph = graph_of(node);
    _own_folder =
        node.sets(prompt_param) ? node.param<std::string>(prompt_param) : std::string();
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
                         "each shows here, but a conversation's tab's own line, as ai #3 "
                         "a press on it sends, which shows that tab and says nothing in "
                         "it");
    _begin =
        node.command("type begin [<value>...]",
                     "types a line here for a person to finish, running nothing; a "
                     "last word \"\" ends it with a blank, as before a word not "
                     "begun; a line of a conversation, as ai #3, in that "
                     "conversation's tab; alone, shows the terminal's own tab and its "
                     "line as left, unless it holds conversations' tabs alone");
    _list = node.command("type list <value>...",
                         "types a line here as type begin does, and lists the words that "
                         "may come next, as Tab lists them");
    _wait =
        node.command("type wait [<value>...]",
                     "shows dots running behind the head of the line typed, on the row "
                     "above it, while a node works: the node, then each of its "
                     "conversations working, as #3, whose rows "
                     "show under its name and mark, with what its turn wrote so far "
                     "after =, as #3=2.1k, shown beside the time as 2.1k tokens, and "
                     "whose tab turns its # while another shows; alone, takes them "
                     "away");
    _asks =
        node.command("type asks [<value>...]",
                     "marks the tab of each conversation that asks the person, while "
                     "a node waits for their answer: the node, then each conversation "
                     "asking, as #3, whose tab reads (asks); alone, takes the marks "
                     "away");
    _status =
        node.command("type status [<value>...]",
                     "shows the words at the right of each terminal's line in a "
                     "conversation's tab, muted, as much as the line leaves room "
                     "for: parts parted by commas, as 5h [===-------] 28%, each "
                     "first without its bar and its label short; alone, takes them "
                     "away; after a conversation's number, as #3, the words its tab "
                     "shows before them, its settings, a word and its value by "
                     "turns, the values first");
    _end = node.command("type end <value>...",
                        "takes the tab of the conversation the line names, a sticky "
                        "word and its mark, as #3, with its rows and its line, from the "
                        "terminal holding it, as a node sends once the conversation "
                        "went, and as the tab's close does");
    _name_chat =
        node.command("type name <value>...",
                     "names the tab of a conversation, its mark first, as #3 reddit "
                     "post, which its tab then reads, wherever a terminal holds it; a "
                     "press on it still sends its line, as ai #3; the mark alone gives "
                     "the tab that line to read again");
    _changed =
        node.command("type changed <value>...",
                     "shows how many lines a conversation changed since the last commit, "
                     "its mark first, then those added and removed, as #3 120 4, at the "
                     "right of the tabs of a terminal showing it, in green and red; a "
                     "press on them lists the files; 0 0 takes them away");
    _new = node.command("cli new",
                        "adds a terminal, a command line more, at the right of the one "
                        "a line typed goes to, its rows and its line its own, and gives "
                        "it the keys, as that one's panel moved to its own right edge "
                        "does; its tab's x lets it go, and ai /new starts a conversation "
                        "in a tab instead");
    _link = node.command(
        "cli link [<value>...]",
        "links a terminal with a graph of its desk, so both are at one place: cd typed "
        "in any of its tabs moves the graph, and the graph going anywhere moves their "
        "prompt; the terminal's node, then the graph's, else the graph that terminal "
        "runs lines of, and alone, the terminal it is typed in. A graph has one terminal "
        "and a terminal one graph, so a link either had ends; as the button at the right "
        "of the graph's tab sends, which goes round the terminals");
    _unlink = node.command(
        "cli unlink [<value>]",
        "ends the link of the graph named by its node, else of the one the terminal "
        "typed in runs lines of, and the terminal stays in the folder it was in; as a "
        "press on the mark at the right of the linked terminal's tabs sends");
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
    _before = connected(node.view(), _name, before_port)
                  ? &node.input<VP_VIEW::Terminals>(before_port)
                  : nullptr;
    _terminals = &node.output<VP_VIEW::Terminals>(terminals_port);
    *_terminals = _before ? *_before : VP_VIEW::Terminals{};
    _terminals->push_back(this);
    return _head;
  }

  // The node a connection to its place comes from; empty for none.
  std::string graph_of(VP::Bind &node) const {
    const VP::Connection *const place = connection_into(node.view(), _name, place_port);
    return place ? place->from.node : std::string();
  }

  const std::string &name() const override {
    return _name;
  }

  const std::optional<std::string> &project() const override {
    return _project;
  }

  std::string_view kind() const override {
    return _kind;
  }

  const std::string &graph() const override {
    return _graph;
  }

  bool linked() const override {
    return _place && _place->linked == _name;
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
    return named != _terminals->end() ? *named : terminal_paired(*_terminals, focus);
  }

  // The terminal of the desk showing a view, as chain_target picks it: the one in focus,
  // or whose graph is, or the one of those in focus last, else that desk's first; null
  // while that desk left its terminal out.
  template <class Find>
  VP_VIEW::Terminal *terminal_for(const Find &view_of, std::string_view view) const {
    return chain_target(
        *_terminals,
        [&](std::string_view focus) { return focused_by(focus); },
        {_typed->focus, _last},
        view_of,
        view);
  }

  // The terminal the chain's lines go to: the desk shown's, so a line sent as it shows
  // goes where a person looks; the head while that desk left its terminal out, as a line
  // runs all the same.
  template <class Find>
  VP_VIEW::Terminal &target(const Find &view_of, std::string_view current) {
    VP_VIEW::Terminal *const terminal = terminal_for(view_of, current);
    return terminal ? *terminal : *this;
  }

  void cook(VP::Cook &frame) override {
    if (_finder)
      return find_bar(frame);
    if (_window && _head)
      hand_parked();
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

  // The log keeps to the view lines go to and the views it hosts at any depth, so with
  // views running side by side, the terminal vulpen was started from and the rows here
  // show the one worked on, and every view's problems; told only when they change,
  // compared in place, so a frame allocates nothing for them.
  void keep_log(VP::Cook &frame) {
    std::size_t at = 0;
    bool changed = false;
    if (!_view.empty()) {
      keep_name(_view, at, changed);
      keep_hosted(frame, _view, at, changed);
    }
    if (at != _kept.size()) {
      _kept.resize(at);
      changed = true;
    }
    if (changed)
      frame.commands().keep_log_to(_kept);
  }

  // Those a view hosts, then those each of them hosts, each once, as hosted() walks them.
  void
  keep_hosted(VP::Cook &frame, std::string_view host, std::size_t &at, bool &changed) {
    if (const VP::View *const view = frame.view(host))
      for (const VP::Child &child : view->children)
        if (std::find(_kept.begin(),
                      _kept.begin() + static_cast<std::ptrdiff_t>(at),
                      child.name) == _kept.begin() + static_cast<std::ptrdiff_t>(at)) {
          keep_name(child.name, at, changed);
          keep_hosted(frame, child.name, at, changed);
        }
  }

  void keep_name(std::string_view name, std::size_t &at, bool &changed) {
    if (at < _kept.size() && _kept[at] == name) {
      ++at;
      return;
    }
    _kept.resize(at);
    _kept.emplace_back(name);
    ++at;
    changed = true;
  }

  // Lines go to the command port's current view, which view switch moves; found again
  // once it changed, as a line typed may change it, or its own folder did, which a bind
  // reads. What it shows is its desk's: with desks beside each other, one in use says
  // nothing about where another's terminals are, so the prompt and its tab keep to the
  // view its desk is for, as desk_view finds it, as the graph does. The folder is its
  // own, as cd typed here moved it, else that view's, the one vulpen started with too, as
  // prompt_folder finds it: a line typed counts its relative paths from there, as a shell
  // does, and the prompt names it. Linked with its graph it is where that graph is, in
  // every tab, which goes there as a line asks it to, so of two lines typed at once the
  // second counts from where the first went, as it does by its own folder's param, read
  // as the lines so far left it.
  void follow(VP::Cook &frame) {
    const std::string_view now = frame.commands().current();
    const bool pair = linked();
    if (_followed && now == _view && pair == _linked &&
        (!pair || _place->folder == _linked_at))
      return;
    _followed = true;
    _view = now;
    _linked = pair;
    _linked_at = pair ? _place->folder : std::string();
    if (const VP::View *const view = frame.view(_own_view))
      _own_folder = param_held(*view, prompt_param);
    const auto view_of = [&](std::string_view name) { return frame.view(name); };
    _at = std::string(desk_view(view_of, _project, _view, _at));
    const std::filesystem::path folder =
        prompt_folder(_linked ? _linked_at : _own_folder, _at, view_of);
    const std::filesystem::path near =
        folder.lexically_proximate(std::filesystem::current_path());
    _folder = folder.empty() || near == "." ? std::string() : near.generic_string();
    // Found again only for another folder, as finding the repository lists each above it.
    if (std::exchange(_named, folder) != folder || _named_folder.empty())
      _named_folder = named_folder(frame.files());
    name_tab();
  }

  // Where cd, typed by a person as a line of its own or to the view it names, asks to go:
  // empty for one naming no place, and none for any other line, as one a press or a
  // script hands the terminal, which moves the graph.
  std::optional<std::string> cd_typed(std::string_view line) const {
    if (!_window || _finder || _handed)
      return std::nullopt;
    std::vector<std::string_view> words = VP::words_in(line);
    if (!words.empty() && words.front().ends_with(':'))
      words.erase(words.begin());
    if (words.empty() || words.size() > 2 || words.front() != cd_command ||
        !_command_words.contains(cd_command))
      return std::nullopt;
    return words.size() == 1 ? std::string() : std::string(VP::unquoted(words.back()));
  }

  // cd as a shell's, and what it answers: moves the folder of the terminal, its folder
  // param, which its prompt shows and its lines count from, the graph and its panel
  // staying where they are. With nowhere, where it is, from where vulpen started; / lets
  // go of the param, the prompt showing the folder of the view lines go to again; .., a
  // name or a path, from its folder, by either separator the system knows, a folder or
  // refused, naming why. Linked with its graph, the graph goes there instead, by the
  // whole path, so a place is found alike in both; but out of a node by .. itself, as
  // the level above one is no folder's, where its files lie elsewhere, as a recipe's.
  std::string cd(VP::Cook &frame, const std::string &to) {
    if (to.empty())
      return _named.empty() ? std::string("/") : said_path(_named);
    const std::filesystem::path top =
        prompt_folder({}, _at, [&](std::string_view name) { return frame.view(name); });
    const std::filesystem::path path = to == "/" ? top : as_listed(whole_folder() / to);
    if (_linked && !path.empty())
      return frame.commands().send_typed(
          address(std::format("{} {}",
                              cd_command,
                              to == ".." && !_place->node.empty()
                                  ? to
                                  : VP::quoted(path.generic_string()))),
          _folder);
    if (to == "/") {
      if (!_own_folder.empty())
        frame.commands().send_typed(param_line(_name, prompt_param, {}), _folder);
      return top.empty() ? std::string("went to the view's top")
                         : std::format("went to {}, the view's", said_path(top));
    }
    must_be_folder(frame.files(), path);
    frame.commands().send_typed(
        param_line(_name, prompt_param, VP::quoted(path.generic_string())), _folder);
    return std::format("went to {}", said_path(path));
  }

  // The folder as the prompt names it: from the top of the repository it is in, that one's
  // own name first, as Vulpen-GPU/projects/ray-cubes, so it reads as it lies on the disk,
  // wherever vulpen started; outside a repository from where vulpen started alike, or
  // whole where it lies outside that too.
  std::string named_folder(VP::FilePort &files) const {
    const std::filesystem::path whole = whole_folder();
    const std::filesystem::path top =
        repository_top(files).value_or(std::filesystem::current_path());
    const std::optional<std::filesystem::path> inside = VP::below(whole, top);
    if (!inside || !top.has_filename())
      return whole.generic_string();
    return (*inside == "." ? top.filename() : top.filename() / *inside).generic_string();
  }

  // The prompt's folder whole, with no / at its end but a root's.
  std::filesystem::path whole_folder() const {
    const std::filesystem::path whole =
        (std::filesystem::current_path() / _folder).lexically_normal();
    return whole.has_filename() ? whole : whole.parent_path();
  }

  // The CLI: each line typed or piped in runs, and what it answers prints. A piped line
  // refused ends the run with 1. The end of piped input ends a run no window or --frames
  // holds, which the run decides, as it decides each way a run ends.
  void on_terminal(VP::Cook &frame) {
    VP::TerminalPort &terminal = frame.terminal();
    if (terminal.typed())
      return typing(frame, terminal);
    const std::span<const std::string> lines = terminal.lines();
    for (const std::string &line : lines)
      for (const std::string &each : filled(frame, line))
        if (const std::string answer = run(frame, each, true); !answer.empty())
          terminal.print(answer);
    if (!lines.empty() || !_prompted) {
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
      const bool empty = _field.line.empty();
      edit(frame, event);
      ends = ends || (_control && event.down &&
                      (event.name == "c" || (event.name == "d" && empty)));
    }
    if (ends)
      frame.commands().send("quit");
    else if (!keys.empty() || !frame.commands().log().empty() || !_prompted)
      terminal.line(prompt() + _field.line, prompt().size() + _field.caret);
    _prompted = true;
    _terminal = nullptr;
  }

  // The log since the frame before and the keys pressed, then all of it drawn anew. With
  // no room it takes no keys, so a line never runs where nobody sees it typed. A key let
  // go while another part had the focus never came, so out of focus control counts as up.
  void in_window(VP::Cook &frame) {
    fit(0);
    _frame = frame.index();
    if (!_working.empty() && _frame % turn_frames == 0)
      name_tab();
    // The same files are read again after a bind too, as they may hold other rows, but
    // not at every edit of a drag, which binds the view anew each frame.
    if (_ids_due && (!_ids_read || frame.seconds() - *_ids_read >= ids_every))
      read_ids(frame);
    const VP::View *const view = frame.view(_own_view);
    if (view) // as a line of this frame left its params, before it binds again
      hold(*view);
    keep_drafts(frame);
    const auto view_of = [&](std::string_view name) { return frame.view(name); };
    // Once a bind, as a project hosted or closed binds the view anew.
    if (std::exchange(_greets, false) && !_greeting.empty())
      greet(frame);
    // A line typed in a conversation's tab the frame before waits for its answer there,
    // and one typed in another terminal there: one before this in the chain is asked,
    // and one after it, which this is not handed, said so as its line was typed.
    Tab *const answered = _rows.pending.empty() ? nullptr : &_kept_tabs.shown();
    const bool elsewhere =
        _answered_after == _frame ||
        (_terminals &&
         std::ranges::any_of(*_terminals, [&](const VP_VIEW::Terminal *each) {
           return each != this && each->answers(_frame);
         }));
    for (const VP::Logged &line : frame.commands().log()) {
      if (ours(view_of, line))
        route(view, line, answered, elsewhere);
      _refused = _refused ||
                 (_pressed && *_pressed + 1 == _frame && line.level == VP::Level::error);
    }
    if (_pressed && *_pressed != _frame)
      _pressed.reset();
    // The commands change only as lines run, which the log shows, so a quiet frame reads
    // none of them.
    if (!frame.commands().log().empty() || _command_words.empty())
      read_command_words(frame);
    // Once, as its on param still says chats, which the line sent changes (V08).
    if (std::exchange(_unheld, false) && view && param_held(*view, on_param) == "chats")
      own_tab_back(frame);
    unseen_refusal(frame);
    // No refusal left in the log of the frame after them: the lines worked.
    each_tab([&](Tab &) {
      if (_rows.pending_frame != _frame)
        while (!_rows.pending.empty())
          settle(worked_role);
    });
    ask_rows(frame);
    take(frame);
    point(frame);
    if (_rows.selecting)
      drift();
    if (!focused())
      _control = false;
    if (std::exchange(_had_focus, focused()) && !focused())
      left();
    if (grid().room)
      for (const VP::Event &event : _typed->to(_name))
        edit(frame, event);
    lay_out(frame);
  }

  // Whether a log row is this terminal's: a problem is every terminal's (A02), and so is
  // a row about no node or about a node of the start view; a row about a node of another
  // view is the terminals' of the desk for that view, or the start desk's while no desk
  // is, so each desk's terminal shows its own project's rows. The refusal of a line typed
  // at the terminal vulpen was started from shows there and in the start's desk alone, as
  // it reads as the project's own among a project's rows.
  static bool everyones(const VP::Logged &line) {
    return line.level <= VP::Level::warn || line.view.empty();
  }

  template <class Find> bool ours(const Find &view_of, const VP::Logged &line) const {
    if (line.at_terminal)
      return !_project || *_project == start_project;
    if (everyones(line) || !_project || desk_holds(view_of, _project, line.view))
      return true;
    return *_project == start_project &&
           std::ranges::none_of(*_terminals, [&](const VP_VIEW::Terminal *each) {
             return each->project() && *each->project() != start_project &&
                    desk_holds(view_of, each->project(), line.view);
           });
  }

  // A log line to the one tab it belongs in, so no row shows twice: a conversation's row
  // to its tab, where this terminal holds it, else, while no terminal does, to the own
  // tab of the last of the chain, which a conversation begun with no terminal to show
  // it, as on the CLI, comes to, marked while another shows, and brought back while it
  // holds its conversations' tabs alone (RV10); what answers a line typed in a
  // conversation's tab, a refusal too, to that tab, and what a node of the start view
  // prints later, as git's and search's once they end, to the tab the last line was typed
  // in here, as the line's answer promised; any other to the own tab, which so keeps the
  // terminal's own lines, a warning or an error marking it while another tab shows, so no
  // problem hides behind a tab (A02). A terminal holding its conversations' tabs alone
  // shows only their rows, the answers to its lines, and a warning or an error, in the
  // tab in front, as it has no own tab to mark, but the refusal of a line a press
  // brought, which ran in its own tab behind them, in that tab. A row every terminal
  // takes, while another's line waits for its answer, is that one's. A conversation's
  // turn done behind another tab lights that tab's mark, as it waits on the person.
  void
  route(const VP::View *view, const VP::Logged &line, Tab *answered, bool elsewhere) {
    const std::size_t of = chat_of(line);
    Tab *const held = _kept_tabs.of(of);
    if (held)
      held->asked = true;
    if (of > 0 && !held) {
      if (_head && view && !held_anywhere(*view, of))
        unheld_row(line);
      return;
    }
    Tab *const typed =
        !held && !answered && start_printed(line) ? _kept_tabs.of(_typed_chat) : nullptr;
    Tab &tab = held ? *held : answered ? *answered : typed ? *typed : _kept_tabs.own();
    // Of no conversation, nor answering one's line, nor printed for the line typed there.
    const bool plain = !held && !typed && tab.own;
    if ((plain || typed) && elsewhere && everyones(line))
      return;
    if (plain && _chats_alone && line.level > VP::Level::warn)
      return;
    const bool refused = _pressed && *_pressed + 1 == _frame && line.refusal;
    if (plain && _chats_alone && !refused)
      return in_tab(_kept_tabs.shown(), [&] { show_logged(line); });
    in_tab(tab, [&] { show_logged(line); });
    if ((!plain || line.level <= VP::Level::warn) && &tab != &_kept_tabs.shown()) {
      const bool marked = !std::exchange(tab.unseen, true);
      const bool done = held && done_row(line) && !std::exchange(tab.done, true);
      if (marked || done)
        name_tab();
    }
  }

  // Whether a conversation's row says its turn is done, as · done at 19:34:22 says it;
  // stopped at lights nothing, as the person stopped it.
  static bool done_row(const VP::Logged &line) {
    const std::string_view text = line.text;
    const std::size_t named = text.find(node_end);
    if (named == std::string_view::npos)
      return false;
    std::string_view printed = text.substr(named + node_end.size());
    if (const std::size_t mark = mark_of(printed); mark > 0)
      printed.remove_prefix(std::min(mark + 1, printed.size()));
    return std::ranges::any_of(lines_of(printed), [](std::string_view row) {
      row.remove_prefix(std::min(row.find_first_not_of(' '), row.size()));
      return row.starts_with(step_mark) &&
             row.substr(step_mark.size()).starts_with(done_words);
    });
  }

  // A row a node of the start view printed, as git's, search's and diff's: no problem,
  // and no conversation's, which chat_of tells apart.
  static bool start_printed(const VP::Logged &line) {
    return line.level > VP::Level::warn && line.view.empty() &&
           std::string_view(line.text).starts_with(output_mark);
  }

  // A row of a conversation no terminal holds, in the own tab, marked while another tab
  // shows; while it holds its conversations' tabs alone, the own tab comes back after the
  // log, so the row shows somewhere.
  void unheld_row(const VP::Logged &line) {
    Tab &own = _kept_tabs.own();
    in_tab(own, [&] { show_logged(line); });
    if (&own != &_kept_tabs.shown() && !std::exchange(own.unseen, true))
      name_tab();
    _unheld = _unheld || _chats_alone;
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

  // Each of its tabs in turn, the members holding it for the call.
  template <class Do> void each_tab(const Do &does) {
    for (Tab &tab : _kept_tabs)
      in_tab(tab, [&] { does(tab); });
  }

  // A tab's own state in the members for the call, traded in and out again where another
  // shows.
  template <class Do> void in_tab(Tab &tab, const Do &does) {
    if (&tab == &_kept_tabs.shown())
      return does();
    trade(tab);
    does();
    trade(tab);
  }

  // The conversation the tab shown talks in, whose words go to claude; 0 for none.
  std::size_t talks() const {
    return _kept_tabs.shown().chat;
  }

  // The tab shown from now: its state in the members, the one shown before's kept; what
  // the pointer was over goes, as it was over the other tab's rows.
  void show_tab(Tab &tab) {
    if (&tab == &_kept_tabs.shown())
      return;
    trade(_kept_tabs.shown());
    trade(tab);
    _kept_tabs.show(tab);
    _hovered.reset();
    _pressed_on.reset();
    _line_pressed.reset();
    _recalled = _history.size();
    name_tab();
  }

  // The members a tab keeps, as the tab shown's, and the tab's as kept, each taking the
  // other's place.
  void trade(Tab &tab) {
    std::swap(tab.rows, _rows);
    std::swap(tab.field, _field);
  }

  // The tabs its chats param names from now, as the lines so far left it, as Tabs::hold
  // makes them, a conversation's line begun as the conversation's; the own tab shown
  // where the one shown goes, and holding its conversations' tabs alone, the first of
  // them shown. The param is the one record of what a terminal holds, which every part
  // reads, so the tabs follow it and none keeps a copy of its own.
  void hold(std::string_view chats) {
    if (!_kept_tabs.shown().own && !lists(chats, _kept_tabs.shown().chat))
      show_tab(_kept_tabs.own());
    _kept_tabs.hold(chats, [&](std::size_t chat) { return new_tab(chat); });
    if (_chats_alone && _kept_tabs.shown().own && _kept_tabs.size() > 1)
      show_tab(*std::next(_kept_tabs.begin()));
    name_tab();
  }

  // Its tabs as its chats param is now in the view holding it, which a line of this frame
  // may have changed before it binds again.
  void hold(const VP::View &view) {
    if (const std::string_view chats = chats_in(view); !_kept_tabs.holds(chats))
      hold(chats);
  }

  std::string_view chats_in(const VP::View &view) const override {
    return param_held(view, chats_param);
  }

  const std::filesystem::path &drafts() const override {
    return _drafts.folder();
  }

  std::filesystem::path draft(std::size_t chat) const override {
    return _drafts.of(chat);
  }

  // A param of its own as the lines so far left the view, as held_param reads it, its key
  // where the node using the recipe it is in holds it, as command-line.chats, compared a
  // piece at a time, so a frame reads it without allocating (CPP10).
  std::string_view param_held(const VP::View &view, std::string_view key) const {
    const VP::Node *const holding = holding_node(view, _name);
    if (!holding)
      return {};
    const std::string_view inside =
        std::string_view(_name).substr(std::min(holding->name.size() + 1, _name.size()));
    for (const VP::Param &param : holding->params)
      if (const std::string_view at = param.key;
          inside.empty()
              ? at == key
              : at.size() == inside.size() + 1 + key.size() && at.starts_with(inside) &&
                    at[inside.size()] == '.' && at.ends_with(key))
        return param.value;
    return {};
  }

  // The chain's last hands each tab a terminal let go at its last bind to the terminal
  // holding its conversation now, as a tab dragged to a panel of its own leaves one
  // terminal for another, so its rows and its line go with it; one none holds waits for
  // the terminal that will, a few frames at most, then goes, as a tab closed does (A03).
  void hand_parked() {
    for (VP_VIEW::Terminal *const each : *_terminals)
      if (auto *const from = dynamic_cast<CommandLine *>(each); from) {
        std::list<Tab> parked = from->_kept_tabs.let_go();
        for (auto tab = parked.begin(); tab != parked.end();) {
          tab = std::ranges::any_of(*_terminals,
                                    [&](VP_VIEW::Terminal *const other) {
                                      auto *const to = dynamic_cast<CommandLine *>(other);
                                      return to && to->took(*tab);
                                    }) ||
                        ++tab->waited > parked_frames
                    ? parked.erase(tab)
                    : std::next(tab);
        }
        from->_kept_tabs.park(std::move(parked));
      }
  }

  // Whether it holds a parked tab's conversation, whose tab takes the parked one's rows
  // and line, the rows that came to it meanwhile after them. Its line is kept in no file
  // of this terminal yet, so the next keep_drafts writes one.
  bool took(Tab &parked) {
    Tab *const tab = _kept_tabs.of(parked.chat);
    if (!tab)
      return false;
    tab->asked = tab->asked || parked.asked;
    in_tab(*tab, [&] {
      std::swap(_rows, parked.rows);
      std::swap(_field, parked.field);
      _field.drafted.clear();
      for (Shown &row : parked.rows.scrollback)
        keep(std::move(row));
    });
    return true;
  }

  // The folding terminal goes before it could let its tabs go for hand_parked, so they
  // change hands here. Its own tab stays. A fold refused after this gives them back: the
  // params name them there still, so this terminal lets them go again.
  void take_tabs(VP_VIEW::Terminal &folding) override {
    auto *const from = dynamic_cast<CommandLine *>(&folding);
    if (!from || from == this)
      return;
    from->show_tab(from->_kept_tabs.own()); // so each conversation's tab holds its rows
    _kept_tabs.take(from->_kept_tabs);
    name_tab();
  }

  // A conversation's tab, its line begun as the conversation's: its sticky word, the tab
  // naming the conversation.
  Tab new_tab(std::size_t chat) const {
    Tab tab{.chat = chat};
    tab.field.line = untagged(std::format("{} ", chat_line(chat)), chat);
    tab.field.caret = tab.field.line.size();
    return tab;
  }

  // A line as a conversation's tab holds and shows it: the #tag naming that conversation
  // gone, as ai #3 is ai, since the tab names it; enter puts it back (tag_head).
  std::string untagged(std::string line, std::size_t chat) const {
    const std::size_t head = line_head(line);
    const std::size_t tag = line.find(tag_start);
    if (chat == 0 || chat_begun(line) != chat || tag >= head)
      return line;
    return line.erase(tag, head - tag);
  }

  // In a window, how many bytes of a line show as its head, hanging before the > the
  // words typed start past: its sticky word and the blank after it, while it names no
  // conversation, as ai and words, so typing ai and a blank in any tab hangs it before
  // the >, as ai >, the > and the words staying where they are, and a backspace there
  // takes it away again; none else, nor for a word wider than the room left of the >,
  // which stays a word of the line.
  std::size_t hang(std::string_view line) const {
    if (head_row() == 0 || chat_begun(line) > 0)
      return 0;
    const std::size_t head = sticky_head(line);
    return head > 0 && head < hang_room && head < line.size() && line[head] == ' '
               ? head + 1
               : 0;
  }

  // In a window the field's first row shows the folder alone, on the ground of the
  // panels' strips, as it is no row to type in; what is typed starts on the row under it,
  // past the > leading it, flush with the folder, so it has the field's width whatever
  // the folder's length, and stays there as ai comes and goes before the >: 1, that row;
  // 0 in a search, whose words follow its prompt, at a terminal, and where the area has
  // room for one row alone, the line typed.
  std::int32_t head_row() const {
    if (!_window || _finder || _field.finding)
      return 0;
    const auto cell = static_cast<std::int32_t>(_font->font.cell.y);
    if (cell <= 0) // no font yet
      return 1;
    const std::int32_t both =
        _area->offset.y + static_cast<std::int32_t>(_area->extent.y) - margin - 2 * cell;
    return VP_VIEW::row_on_grid(both, _font->font.cell.y, true) - margin >=
                   _area->offset.y
               ? 1
               : 0;
  }

  // The column of the field the line typed starts in: past the > under the head's row,
  // else past the prompt.
  std::size_t typed_column() const {
    return head_row() > 0 ? head_indent : shown_prompt().size();
  }

  // Before the line typed is sent: an untagged head goes to the tab's conversation, as
  // the head stood for ai #3.
  void tag_head() {
    if (const std::size_t head = hang(_field.line); head > 0 && talks() != 0)
      _field.line.insert(head - 1, std::format("{}{}", tag_start, talks()));
  }

  // The caret, and where the selection starts, past the head the field shows beside the
  // prompt, so what is typed lands after it.
  void past_head() {
    const std::size_t head = hang(_field.line);
    _field.caret = std::max(_field.caret, head);
    if (_field.from)
      _field.from = std::max(*_field.from, head);
    if (_field.from == _field.caret)
      _field.from.reset();
  }

  // The line that goes to a conversation, as ai #3, which a press on its tab sends.
  std::string chat_line(std::size_t chat) const override {
    return std::format("{}{}{}", _sticky.empty() ? "" : _sticky.front(), tag_start, chat);
  }

  // The conversation a begun line is of, by a sticky word's #tag, as ai #3; 0 for none.
  std::size_t chat_begun(std::string_view line) const {
    const auto [first, second] = first_two(line);
    if (second.empty() || std::ranges::find(_sticky, first) == _sticky.end() ||
        !second.starts_with(conversation_mark))
      return 0;
    return number_in(second.substr(1));
  }

  // A line's first two words, as words_in finds them while the first is a sticky word
  // and the second a #tag, which hold no quotes; found by scanning, as the layout asks
  // each frame, so it allocates nothing (F-273).
  static std::pair<std::string_view, std::string_view> first_two(std::string_view line) {
    const auto word = [&](std::size_t from) {
      const std::size_t at =
          std::min(line.find_first_not_of(VP::blanks, from), line.size());
      return line.substr(at,
                         std::min(line.find_first_of(VP::blanks, at), line.size()) - at);
    };
    const std::string_view first = word(0);
    if (first.empty())
      return {};
    return {first,
            word(static_cast<std::size_t>(first.data() - line.data()) + first.size())};
  }

  // The conversations a terminal holds a tab of, as its chats param names them in the
  // view, as the lines so far left it.
  static std::vector<std::size_t> held_by(const VP::View &view,
                                          const VP_VIEW::Terminal &terminal) {
    return numbers_in(terminal.chats_in(view));
  }

  // Whether any terminal of the chain holds a tab of a conversation, as its chats param
  // names it in the view.
  bool held_anywhere(const VP::View &view, std::size_t chat) const {
    return std::ranges::any_of(*_terminals, [&](const VP_VIEW::Terminal *each) {
      return lists(each->chats_in(view), chat);
    });
  }

  // The line that names the conversations a terminal holds a tab of in its chats param,
  // or none.
  std::string chats_line(std::string_view terminal,
                         std::span<const std::size_t> chats) const {
    std::string named;
    for (const std::size_t chat : chats)
      named.append(named.empty() ? "" : ",").append(std::to_string(chat));
    return param_line(terminal, chats_param, named);
  }

  // The line that sets a terminal's param to a value, or unsets it for none.
  std::string param_line(std::string_view terminal,
                         std::string_view param,
                         std::string_view value) const {
    return value.empty()
               ? std::format("{}: param unset {} {}", _own_view, terminal, param)
               : std::format("{}: param set {} {} {}", _own_view, terminal, param, value);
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
    _fixes = !_sticky.empty() && !_fix_word.empty() && problem_at(grid) &&
             line_to_type(_sticky.front(), _command_words);
    for (const VP::Event &event : frame.input().events()) {
      const bool inside = VP_VIEW::contains(*_area, _pointer);
      if (event.kind == VP::Event::Kind::pointer) {
        pointed(event.at, grid);
      } else if (event.kind == VP::Event::Kind::wheel && inside && grid.room) {
        wheeled(event.turn, grid);
      } else if (event.kind == VP::Event::Kind::button && event.name == "right" &&
                 event.down && inside && (_rows.anchor != _rows.end || _field.from)) {
        // The menus offer what copies the selection, the focus here first, so copy
        // reaches this terminal once the menu gives the focus back.
        if (!focused())
          frame.commands().send(std::format("focus {}", _name));
        frame.commands().send(std::format("menu selection for {}", _name));
      } else if (event.kind == VP::Event::Kind::key && event.name == "shift") {
        _shift_held = event.down;
      } else if (event.kind == VP::Event::Kind::focus && !event.down) {
        _shift_held = false; // let go while the window had no focus, which no event says
        // The button goes with the focus, let go by nobody: the rule goes back where the
        // press found it, and the path pressed opens not.
        if (std::exchange(_dividing, false))
          _set_rows = _rows_held;
        _pressed_on.reset();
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
    _rows.scroll.drag(_pointer, _rows.scroll.track(rows));
    _field.scroll.drag(_pointer, _field.scroll.track(field_area(grid)));
    if (_dividing)
      divide();
    if (_rows.selecting)
      _rows.end = mark_at(grid);
    if (_line_pressed)
      drag_line();
    _hovered = reference_at(grid);
  }

  // Over the field the wheel scrolls its rows; over the rows, theirs, which wrap, so
  // none scroll across.
  void wheeled(glm::vec2 turn, const Grid &grid) {
    if (_pointer.y >= static_cast<float>(grid.rule))
      return _field.scroll.wheel(turn.y);
    _rows.scroll.wheel(turn.y);
  }

  // A press on a bar only scrolls, and one on the rule above the field holds it, a second
  // in a row letting the height a drag left go; else a press on the field puts the caret,
  // and one on the rows starts a selection there. A
  // press that gives the terminal the focus opens no path under it, as it was meant to
  // focus; the next press there does, and only then is the path underlined.
  void pressed(VP::Cook &frame, std::uint32_t presses, const Grid &grid, bool inside) {
    const VP_VIEW::Rect rows = rows_area(grid);
    if (inside && grid.room &&
        (_rows.scroll.press(_pointer, _rows.scroll.track(rows)) ||
         _field.scroll.press(_pointer, _field.scroll.track(field_area(grid)))))
      return;
    const bool ruled = inside && grid.room && on_rule(grid);
    _dividing = ruled && presses < 2;
    _rows_held = _set_rows;
    _rows_from = field_rows();
    _rule_from = _pointer.y;
    if (ruled && !_dividing && _set_rows)
      frame.commands().send(std::format("{}: param unset {} rows", _own_view, _name));
    if (ruled)
      return;
    if (VP_VIEW::contains(_line_row, _pointer))
      press_line(presses);
    _rows.selecting = inside && grid.room && !_rows.scrollback.empty() &&
                      _pointer.y < static_cast<float>(grid.rule);
    if (inside) {
      const Mark at = _rows.selecting ? mark_at(grid) : _rows.end;
      if (!(_rows.selecting && _shift_held && _rows.marked))
        _rows.anchor = at;
      _rows.end = at;
      _rows.marked = _rows.selecting;
    }
    if (_rows.selecting && presses > 1)
      select_run(grid, presses);
    _pressed_on = _rows.selecting && presses == 1 && !_shift_held && focused()
                      ? reference_at(grid)
                      : std::nullopt;
    if (inside && !focused())
      frame.commands().send(std::format("focus {}", _name));
  }

  // Letting go ends what a press held. The rule let go where the field is as tall as it
  // was pressed changes nothing; anywhere else it sends param set, as the split part's
  // seam does, so the log keeps one line a drag and a replay leaves the field as tall
  // (V08).
  void let_go(VP::Cook &frame) {
    _rows.scroll.release();
    _field.scroll.release();
    _line_pressed.reset();
    _rows.selecting = false;
    if (const auto on = std::exchange(_pressed_on, std::nullopt);
        on && _rows.anchor == _rows.end && reference_at(grid()) == on)
      open_reference(frame, *on);
    if (!std::exchange(_dividing, false))
      return;
    if (_set_rows && field_rows() != _rows_from)
      frame.commands().send(
          std::format("{}: param set {} rows {}", _own_view, _name, *_set_rows));
    else
      _set_rows = _rows_held;
  }

  // Whether the pointer is on the rule above the field: from a pixel above it down to
  // where the field starts.
  bool on_rule(const Grid &grid) const {
    return VP_VIEW::contains(*_area, _pointer) &&
           _pointer.y >= static_cast<float>(grid.rule - 1) &&
           _pointer.y < static_cast<float>(grid.line);
  }

  // The rows the field keeps as the rule is dragged: those it showed as the rule was
  // pressed, and a row more or fewer for each the pointer went up or down since.
  void divide() {
    const auto cell = static_cast<float>(_font->font.cell.y);
    if (cell <= 0.0f)
      return;
    const float rows =
        static_cast<float>(_rows_from) + std::round((_rule_from - _pointer.y) / cell);
    const std::int32_t most = std::max(field_most() - head_row(), 1);
    _set_rows =
        static_cast<std::uint32_t>(std::clamp(rows, 1.0f, static_cast<float>(most)));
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
    _rows.scroll.drift(past);
    _rows.end = mark_at(grid);
  }

  // The second press in a row selects the word pressed, and any more the row; a drag
  // leaves either as it is.
  void select_run(const Grid &grid, std::uint32_t presses) {
    const Mark pressed = mark_at(grid, true);
    const Shown *kept = kept_row(pressed.row);
    if (!kept)
      return;
    const std::string &row = kept->text;
    const auto [from, to] = presses == 2 ? word_at(row, pressed.column)
                                         : std::pair{std::size_t{0}, row.size()};
    _rows.anchor = {pressed.row, from};
    _rows.end = {pressed.row, to};
    _rows.selecting = false;
  }

  // A row by its count from the first ever kept; none where the scrollback dropped it or
  // holds none yet, as at the end mark_at gives over a tab shown this frame before its
  // rows were wrapped, which may be a row a clear dropped (F-305).
  const Shown *kept_row(std::size_t row) const {
    return row >= _rows.dropped && row - _rows.dropped < _rows.scrollback.size()
               ? &_rows.scrollback[row - _rows.dropped]
               : nullptr;
  }

  // The place nearest the pointer in the rows shown: the row it is on, or the nearest,
  // and the boundary between characters closest to it in the piece of it shown there, as
  // a press puts the editor's caret; or with character, the start of the character it is
  // on.
  Mark mark_at(const Grid &grid, bool character = false) const {
    const glm::vec2 cell(_font->font.cell);
    const std::size_t shown = rows_from_first(grid);
    if (shown == 0) // cleared, or given no room, while dragged
      return _rows.end;
    const glm::vec2 from(static_cast<float>(grid.left),
                         static_cast<float>(grid.bottom) -
                             static_cast<float>(shown) * cell.y);
    const glm::vec2 cells = (_pointer - from) / cell;
    const float down = std::isfinite(cells.y) ? std::floor(cells.y) : 0.0f;
    const auto row =
        static_cast<std::size_t>(std::clamp(down, 0.0f, static_cast<float>(shown - 1)));
    const Piece &piece = _rows.pieces[_rows.scroll.first() + row];
    const float across = (character ? std::floor(cells.x) : std::round(cells.x)) -
                         static_cast<float>(piece.indent);
    const std::size_t column =
        piece.bytes.from + static_cast<std::size_t>(std::max(0.0f, across));
    return {piece.row, std::min(column, last_place(piece.bytes))};
  }

  // Of the scrollback, as many of its newest rows as fit above the line, and as Labels
  // the line leaves; none while the area has no room, whose rows are kept unseen.
  std::size_t rows_shown(const Grid &grid) const {
    return grid.room ? std::min(rows_room(grid), _rows.pieces.size()) : 0;
  }

  // How many rows fit above the line, as many as Labels draw at most.
  std::size_t rows_room(const Grid &grid) const {
    const auto rows = grid.above / static_cast<std::int32_t>(_font->font.cell.y);
    return std::min(static_cast<std::size_t>(rows), rows_most);
  }

  // Of those, the ones from the first the scroll shows: the scroll was fit to the rows
  // and the area as they were, and a row past the newest is none to point at or draw.
  std::size_t rows_from_first(const Grid &grid) const {
    const std::size_t first = std::min(_rows.scroll.first(), _rows.pieces.size());
    return std::min(rows_shown(grid), _rows.pieces.size() - first);
  }

  // The selection as text, a break between its rows; what the scrollback dropped since
  // is gone from it.
  std::string selected() const {
    const auto [from, to] = std::minmax(_rows.anchor, _rows.end);
    std::string text;
    for (std::size_t row = std::max(from.row, _rows.dropped);
         row <= to.row && row - _rows.dropped < _rows.scrollback.size();
         ++row) {
      const std::string &line = _rows.scrollback[row - _rows.dropped].text;
      const std::size_t first = row == from.row ? std::min(from.column, line.size()) : 0;
      const std::size_t end =
          row == to.row ? std::min(to.column, line.size()) : line.size();
      if (row > std::max(from.row, _rows.dropped))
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
  // A project's desk's terminal refuses a line naming another project, which runs in
  // that project's desk (another_project); the start view's runs it anywhere. piped: a
  // script's line, whose refusal ends the run with 1.
  std::string run(VP::Cook &frame, std::string_view line, bool piped = false) {
    const auto view_of = [&](std::string_view name) { return frame.view(name); };
    if (const std::string refusal =
            _project && *_project != start_project
                ? another_project(view_of, *_project, line, "this terminal")
                : std::string();
        !refusal.empty()) {
      frame.log(VP::Level::error, refusal);
      settle_sent_none();
      return {};
    }
    follow(frame); // where the line before it left the graph or this terminal
    std::string answer;
    if (const std::optional<std::string> to = cd_typed(line)) {
      try {
        answer = cd(frame, *to);
      } catch (const std::runtime_error &refusal) {
        frame.log(VP::Level::error, refusal.what());
        settle_sent_none();
        return {};
      }
    } else {
      // Asked before the line runs, as it may register commands or end its view; said
      // once a run, as a warning is, so a slip of a key is not answered with it each
      // time.
      const bool apart = !_apart.empty() && !_apart_said &&
                         (_apart_view.empty() || !frame.view(_apart_view)) &&
                         starts_none(frame, line);
      _apart_said = _apart_said || apart;
      answer = piped     ? frame.commands().send_piped(address(line), _folder)
               : _window ? frame.commands().send_typed(address(line), _folder)
                         : frame.commands().send_at_terminal(address(line), _folder);
      if (apart)
        frame.log(VP::Level::warn, _apart);
    }
    _followed = false;
    follow(frame);
    // As the port answers it, a line, with the line break a reply ends with.
    if (_window && answer.starts_with(clear_screen)) {
      clear();
      return {};
    }
    return answer;
  }

  // Whether a line's first word, past a view it addresses, is no command's first word nor
  // a sticky one: what is refused as an unknown command, which the app's words follow
  // (apart). A word=value is refused for what it is, and says so itself.
  bool starts_none(VP::Cook &frame, std::string_view line) const {
    if (line_head(line) > 0)
      return false;
    std::vector<std::string_view> each = VP::words_in(line);
    if (!each.empty() && each.front().ends_with(':'))
      each.erase(each.begin());
    if (each.empty() || each.front().find('=') != std::string_view::npos)
      return false;
    const std::vector<VP::Usage> usages = frame.commands().usages();
    return std::ranges::none_of(usages, [&](const VP::Usage &usage) {
      return VP::words_in(usage.usage).front() == each.front();
    });
  }

  // A line naming no view goes to the one lines go to now; a conversation's, as ai #3 a
  // press on its tab sends or a tab brought back runs, to the view this terminal's desk
  // shows, as neither leaves that desk, whichever shows. But one run here for a desk that
  // left its terminal out is that desk's.
  std::string address(std::string_view line) const {
    if (addressed(line))
      return std::string(line);
    if (_at != _view && !_unseen && line_head(line) > 0)
      return std::format("{}: {}", _at, line);
    return _view.empty() ? std::string(line) : std::format("{}: {}", _view, line);
  }

  // Whether a line names a view other than the one lines go to, whose selection the
  // graph does not show.
  bool elsewhere(std::string_view line) const {
    const std::vector<std::string_view> words = VP::words_in(line);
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
    std::vector<std::string_view> words = VP::words_in(line);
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
    return _field.finding ? std::string(find_prompt)
                          : _named_folder + std::string(prompt_end);
  }

  // The prompt as the field shows it: past the most a share of the columns leaves, only
  // its folder's end, after a cut mark, or its > alone, so a narrow terminal, as a split,
  // keeps room to type in. Kept while its folder, the search and the columns stay, as the
  // layout asks each frame, so it allocates nothing then (F-273).
  std::string_view shown_prompt() const {
    const auto most =
        static_cast<std::size_t>(std::max(grid_columns() / prompt_share, 0));
    if (!_shown_prompt.known || _shown_prompt.most != most ||
        _shown_prompt.finding != _field.finding || _shown_prompt.folder != _named_folder)
      _shown_prompt = {.known = true,
                       .folder = _named_folder,
                       .finding = _field.finding,
                       .most = most,
                       .text = prompt_within(most)};
    return _shown_prompt.text;
  }

  std::string prompt_within(std::size_t most) const {
    const std::string whole = prompt();
    if (_field.finding || whole.size() <= most)
      return whole;
    const std::size_t marks = step_cut.size() + prompt_end.size();
    if (most <= marks)
      return std::string(prompt_end);
    return std::format(
        "{}{}{}",
        step_cut,
        std::string_view(_named_folder).substr(_named_folder.size() - (most - marks)),
        prompt_end);
  }

  // As the area, the font and the prompt are now, the text clear of the scroll bar, and
  // of a strip as wide as a bar at its left, so it sits as far in from either side. A
  // conversation's tab fills from its top, as Claude Code's own terminal does, so what it
  // is for heads it and its turns run down from there, until they fill it and scroll on
  // as the own tab's rows do. Its rows and the line typed sit on the rows' grid, so they
  // line up with a tree's and an editor's beside it.
  Grid grid() const {
    const glm::ivec2 size(_area->extent);
    const glm::ivec2 cell(_font->font.cell);
    Grid grid{.columns = cell.x == 0 ? 0 : (size.x - 2 * side()) / cell.x,
              .left = _area->offset.x + side(),
              .line = VP_VIEW::row_on_grid(_area->offset.y + size.y - margin -
                                               (field_rows() + head_row()) * cell.y,
                                           _font->font.cell.y,
                                           true)};
    grid.typed = grid.line + head_row() * cell.y;
    grid.rule = grid.line - margin;
    grid.bottom = VP_VIEW::row_on_grid(grid.rule - margin, _font->font.cell.y, true);
    grid.above = std::max(grid.bottom - _area->offset.y - margin, 0);
    // The line typed alone is room enough, the rows above it then none, so it still shows
    // what is typed where the text is large or the panel low.
    grid.room = grid.columns > static_cast<std::int32_t>(prompt_end.size()) &&
                grid.rule >= _area->offset.y;
    if (!_kept_tabs.shown().own && grid.room)
      grid.bottom -=
          (grid.above / cell.y - static_cast<std::int32_t>(rows_shown(grid))) * cell.y;
    return grid;
  }

  // Its title, a copy's numbered, and the view a line goes to, as the graph's tab names
  // its project, so a repository's view reads by its name, not its folder's; for the
  // host, which has no name, the folder a cd typed here moved it to, by its last part, so
  // the tab is not cut, as a shell's title names the folder it is in. A copy's number
  // keeps terminals stacked under one strip apart. Then a tab for each conversation it
  // holds. The own tab's close mark sends panel hide, which takes it as any tab: it
  // leaves the strip while conversations' tabs stay beside it, else the terminal goes
  // while another of its desk stays, else its panel hides. A conversation's closes its
  // tab, the conversation kept, but the last of a terminal holding them alone, which
  // closes as the own tab does; it is lit in the orange its line shows in, as ai #3. A
  // right press on either opens its lines. Holding its conversations' tabs alone, it has
  // none of its own, unless it holds none, so no panel shows without a tab, or shows it,
  // as a line handed on there brings it back.
  void name_tab() {
    if (!_window)
      return;
    _tabs->clear();
    if (!_chats_alone || _kept_tabs.size() == 1 || _kept_tabs.shown().own)
      _tabs->push_back(own_item());
    for (const Tab &tab : std::views::drop(_kept_tabs, 1)) {
      std::vector<std::size_t> rest = _kept_tabs.chats();
      std::erase(rest, tab.chat);
      _tabs->push_back({.label = chat_label(tab),
                        .command = chat_line(tab.chat),
                        .current = &tab == &_kept_tabs.shown(),
                        .close = _chats_alone && _kept_tabs.size() == 2
                                     ? std::format("panel hide {}", _name)
                                     : chats_line(_name, rest),
                        .menu = std::format(
                            "menu {} for {}{}", chat_menu, conversation_mark, tab.chat),
                        .role = sticky_role,
                        .lit = calls(tab) ? unseen_mark.size() : 0,
                        .key = std::to_string(tab.chat)});
    }
    name_right();
  }

  // At the strip's right, the lines the conversation shown changed, as type changed told;
  // and last, where the button of its graph's strip is, the mark that the two are linked,
  // and which graph that is, as a desk may show several: a press on it ends the link.
  void name_right() {
    if (const auto found = _chat_changes.find(_kept_tabs.shown().chat);
        found != _chat_changes.end())
      for (const auto &[label, role] :
           {std::pair(std::format("+{}", found->second.first), added_role),
            std::pair(std::format(" -{}", found->second.second), removed_role)})
        _tabs->push_back(
            {.label = label,
             .command = std::format("{} {}", chat_line(found->first), all_changes),
             .role = role,
             .joined = role == removed_role,
             .end = true,
             .lit = label.size()});
    if (_linked) {
      std::string mark = std::format("{} {}", linked_mark, said_node(_graph));
      const std::size_t bytes = mark.size();
      _tabs->push_back({.label = std::move(mark),
                        .command = std::format("{}: cli unlink {}", _own_view, _graph),
                        .role = VP_VIEW::role("accent"),
                        .end = true,
                        .lit = bytes});
    }
  }

  // Whether a conversation's tab calls the person to it, its unseen mark lit: its turn
  // was done behind another tab, or its claude asks there, which waits on the person as
  // a turn done does.
  bool calls(const Tab &tab) const {
    return tab.chat != 0 && (tab.done || (tab.unseen && asks(tab.chat)));
  }

  bool asks(std::size_t chat) const {
    return std::ranges::find(_asking, chat) != _asking.end();
  }

  // The own tab's, as name_tab tells it.
  VP_VIEW::Item own_item() const {
    const std::string_view moved =
        _linked ? std::string_view(_linked_at) : VP::unquoted(_own_folder);
    const std::string where = !_at.empty() || moved.empty()
                                  ? _at
                                  : std::filesystem::path(moved).filename().string();
    const Tab &own = _kept_tabs.own();
    const std::string_view copy = copy_number(_name);
    return {.label = std::format("{}{}{}{}{}{}",
                                 _title,
                                 copy.empty() ? "" : " ",
                                 copy,
                                 where.empty() ? "" : " - ",
                                 where,
                                 own.unseen ? unseen_mark : ""),
            .command = _kept_tabs.size() > 1 ? own_tab_line() : std::string(),
            .current = _kept_tabs.shown().own,
            .close = std::format("panel hide {}", _name),
            .menu = std::format("menu {} for {}", _kind, _name),
            .key = std::string(tab_key(_name))};
  }

  // A conversation's tab's label: its line, as ai #3, or, where type name named it, its
  // number and its name, as #3 reddit post, the number first so a row of tabs lines up
  // by what a line names each by, then what it is about; marked while its claude asks
  // the person, and while rows came to it behind another tab, that mark last, which its
  // turn done lights, and its claude asking. Its # turns while its claude works behind
  // another tab, as the tab shown has its dots, and stands still while it asks, as it
  // then waits on the person.
  std::string chat_label(const Tab &tab) const {
    const auto named = _chat_names.find(tab.chat);
    std::string label =
        named == _chat_names.end()
            ? chat_line(tab.chat)
            : std::format("{}{} {}", conversation_mark, tab.chat, named->second);
    if (const std::size_t mark = label.find(conversation_mark);
        mark != std::string::npos && &tab != &_kept_tabs.shown() && !asks(tab.chat) &&
        std::ranges::find(_working, tab.chat) != _working.end())
      label[mark] = turning_marks[_frame / turn_frames % turning_marks.size()];
    return label.append(asks(tab.chat) ? asks_mark : "")
        .append(tab.unseen ? unseen_mark : "");
  }

  // Control with z takes the line's last edit back, and with shift too makes it again;
  // with no edit of the line left to take back, as after a line was sent, it runs undo,
  // or redo, as typed, which takes back the last line a person ran; a find bar runs none,
  // as it shows no rows for the line and its answer (F-274). Any other event edits
  // the line, and an edit that changed it is kept to take back, the characters typed
  // joining those typed just before them while the caret stayed where those left it and
  // no blank starts a word, so a word goes back at once. A line sent, or a search begun
  // or ended, starts the edits anew.
  void edit(VP::Cook &frame, const VP::Event &event) {
    if (event.kind == VP::Event::Kind::key && event.name == "shift")
      _shift = event.down;
    if (event.kind == VP::Event::Kind::key && event.down && _control &&
        event.name == undo_key) {
      if (!(_shift ? _field.redone : _field.undone).empty()) {
        undo(_shift);
        return past_head();
      }
      if (_finder)
        return;
      const std::string line(_shift ? redo_line : undo_line);
      show_typed(line);
      const std::string answer = run(frame, line);
      if (!answer.empty())
        answered_last();
      show(answer, VP_VIEW::role("text"));
      return;
    }
    Line before{_field.line, _field.caret};
    const std::size_t sent = _sent;
    const bool finding = _field.finding;
    change(frame, event);
    past_head();
    if (_sent != sent || _field.finding != finding) {
      _field.undone.clear();
      _field.redone.clear();
      _field.typing = false;
      return;
    }
    if (_field.line == before.text)
      return;
    const bool typed = event.kind == VP::Event::Kind::text;
    const bool joins = typed && _field.typing && before.caret == _field.typed_to &&
                       !event.name.starts_with(' ');
    _field.typing = typed;
    _field.typed_to = _field.caret;
    if (!joins)
      undoable(std::move(before));
  }

  // The line as it was before an edit, for control with z to bring back.
  void undoable(Line before) {
    _field.undone.push_back(std::move(before));
    std::size_t bytes = 0;
    for (const Line &each : _field.undone)
      bytes += each.text.size();
    while (_field.undone.size() > undo_room ||
           (_field.undone.size() > 1 && bytes > kept_bytes)) {
      bytes -= _field.undone.front().text.size();
      _field.undone.erase(_field.undone.begin());
    }
    _field.redone.clear();
  }

  // The line before its last edit, or with again before the last taken back, its caret
  // where it was then.
  void undo(bool again) {
    std::vector<Line> &from = again ? _field.redone : _field.undone;
    std::vector<Line> &to = again ? _field.undone : _field.redone;
    if (from.empty())
      return;
    to.push_back({std::exchange(_field.line, std::move(from.back().text)), _field.caret});
    _field.caret = from.back().caret;
    from.pop_back();
    _field.typing = false;
    _field.from.reset();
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
    if (_field.from && selection_taken(frame, key))
      return;
    if (_control || !types(key))
      _field.from.reset();
    if (_control && key == "a" && _window) {
      if (!_field.line.empty())
        _field.from = 0;
      _rows.anchor = _rows.end; // a copy takes the line, not the rows above
      _field.caret = _field.line.size();
      return;
    }
    if ((_field.finding || _finder) && finds(frame, key))
      return;
    if (_control && key == "f" && _window) {
      _field.finding = true;
      _field.set_aside = std::exchange(_field.line, _field.words);
      _field.caret = _field.line.size();
      _field.found.reset();
      return;
    }
    if (key == "tab")
      return complete_word(frame);
    if (key == "escape")
      return escaped(frame);
    if (_control && key == "c" && _rows.anchor != _rows.end)
      frame.input().copy(selected());
    else if (_control && key == "v")
      paste(frame, frame.input().clipboard());
    else if (_control && key == "l")
      show(run(frame, "clear"), VP_VIEW::role("text"));
    else if (key == "enter" && _shift && _window && !_finder && !_field.finding)
      break_line();
    else if (key == "enter") {
      tag_head();
      submit(frame);
    } else if (key == "backspace" && _field.caret > 0 &&
               _field.caret == hang(_field.line)) // the head goes whole, as it shows
      drop_head();
    else if (key == "backspace" && _field.caret > 0) {
      const std::size_t from = _control ? word_before(_field.line, _field.caret)
                                        : character_start(_field.line, _field.caret - 1);
      _field.line.erase(from, std::exchange(_field.caret, from) - from);
    } else if (key == "delete" && _field.caret < _field.line.size())
      _field.line.erase(_field.caret,
                        (_control ? word_after(_field.line, _field.caret)
                                  : character_end(_field.line, _field.caret)) -
                            _field.caret);
    else if (const std::string_view rest = ghost(); key == "right" && !rest.empty()) {
      _field.line.append(rest);
      _field.caret = _field.line.size();
    } else if (const std::optional<std::size_t> to = moved(key))
      _field.caret = *to;
    else if ((key == "up" || key == "down") && !step_row(key == "up"))
      recall(key == "up");
  }

  // Escape lets go of one thing a press, the nearest first: the rows' selection, then a
  // sticky word begun, as ai #3, so what is typed after it goes as a line of its own,
  // then in a window the focus, so the next escape reaches what takes the rest.
  void escaped(VP::Cook &frame) {
    if (_rows.anchor != _rows.end)
      _rows.anchor = _rows.end;
    else if (sticky_head(_field.line) > 0)
      drop_head();
    else if (_window)
      frame.commands().send("focus");
  }

  // The focus went to another node: a conversation's line begun in the own tab, as ai #3
  // one another terminal holds, goes while nothing is typed after it, so a line typed
  // once the person comes back runs as typed, not as words to claude (V06). Words typed
  // after it are a question begun, which stays one, as escape alone would make them a
  // command. A conversation's tab keeps its ai, which is what the tab is for.
  void left() {
    if (_chats_alone)
      return;
    in_tab(_kept_tabs.own(), [&] {
      if (chat_begun(_field.line) > 0 &&
          _field.line.find_first_not_of(' ', line_head(_field.line)) ==
              std::string::npos) {
        _field.line.clear();
        _field.caret = 0;
        _field.from.reset();
      }
    });
  }

  // The line's sticky word, its #tag and the blanks after them go, so what is typed after
  // them goes as a line of its own.
  void drop_head() {
    const std::size_t words = std::min(
        _field.line.find_first_not_of(' ', sticky_head(_field.line)), _field.line.size());
    _field.line.erase(0, words);
    _field.caret = _field.caret > words ? _field.caret - words : 0;
  }

  // Where left and right move the caret, a character over or with control a word, and
  // home and end, to the start and the end of the caret's line, or with control the
  // field's; none for any other key.
  std::optional<std::size_t> moved(std::string_view key) const {
    if (key == "left")
      return _field.caret == 0 ? 0
             : _control        ? word_before(_field.line, _field.caret)
                               : character_start(_field.line, _field.caret - 1);
    if (key == "right")
      return _field.caret == _field.line.size() ? _field.caret
             : _control                         ? word_after(_field.line, _field.caret)
                        : character_end(_field.line, _field.caret);
    if (key != "home" && key != "end")
      return std::nullopt;
    if (_control)
      return key == "home" ? 0 : _field.line.size();
    const auto [from, to] = row_around(_field.line, _field.caret);
    return key == "home" ? from : to;
  }

  // A key that moves the caret, with shift held, selects from where the caret was, or
  // where the selection started; whether it took the key.
  bool stretch(std::string_view key) {
    const std::optional<std::size_t> to = moved(key);
    if (!to)
      return false;
    if (!_field.from)
      _field.from = _field.caret;
    _field.caret = *to;
    if (*_field.from == _field.caret)
      _field.from.reset();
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
    // Of a list, so by value: of two, minmax answers references, and the selection's
    // end is reset below while both are still read.
    const auto [from, to] = std::minmax({*_field.from, _field.caret});
    if (_control && (key == "c" || key == "x"))
      frame.input().copy(std::string_view(_field.line).substr(from, to - from));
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
      _field.from.reset();
      return true;
    }
    if (key != "left" && key != "right" && key != "home" && key != "end")
      return false;
    _field.from.reset();
    _field.caret = key == "left"    ? from
                   : key == "right" ? to
                   : key == "home"  ? 0
                                    : _field.line.size();
    return true;
  }

  // The selection goes, for what takes its place.
  void take_selected() {
    if (!_field.from)
      return;
    // Of a list, so by value: of two, minmax answers references, here to what exchange
    // returned, which is gone by the next line.
    const auto [from, to] =
        std::minmax({*std::exchange(_field.from, std::nullopt), _field.caret});
    _field.line.erase(from, to - from);
    _field.caret = from;
  }

  // The keys held while another is pressed, which change none of the line.
  static bool modifier(std::string_view key) {
    return key == "control" || key == "shift" || key == "alt" || key == "super";
  }

  // The printable characters go in at the caret, and those past ASCII, as a path or a
  // question holds them, so the line sends what was typed (F-270): the font draws each
  // byte of one as ?, as it does in the rows, and the edits step over it whole. Control
  // codes go in none.
  // breaks: a paste's, its line breaks kept and a tab as a blank. In one insert, so a
  // paste before text moves it once.
  void type(std::string_view text, bool breaks = false) {
    std::string kept;
    kept.reserve(text.size());
    for (const char typed : text)
      if (breaks && (typed == '\n' || typed == '\t'))
        kept += typed == '\n' ? '\n' : ' ';
      else if ((typed >= VP_VIEW::first_printable && typed <= VP_VIEW::last_printable) ||
               static_cast<unsigned char>(typed) >= past_ascii)
        kept += typed;
    _field.line.insert(_field.caret, kept);
    _field.caret += kept.size();
  }

  // A paste goes in at the caret, its line breaks too, as the field takes several lines,
  // for enter to send, a tab as a blank; at the terminal, as a shell takes a paste, each
  // break sends the line typed so far; a search takes its first line alone, as it sends
  // nothing. One that would make the line longer than it holds is refused (F-275).
  void paste(VP::Cook &frame, std::string_view text) {
    if (_field.line.size() + text.size() > line_most)
      return show(std::format("a paste of {} bytes makes the line longer than the {} it "
                              "holds: paste less, or save it to a file and name the file",
                              text.size(),
                              line_most),
                  refused_role);
    if (_field.finding || _finder)
      return type(text.substr(0, text.find('\n')));
    if (_window)
      return type(text, true);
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
  // rows of the tab it runs in each line it runs, the selection filled in. A line of
  // several lines starting with a sticky word goes whole, its breaks inside its words,
  // which the command port splits only at blanks; any other runs a line at a time, as
  // typed one by one.
  void submit(VP::Cook &frame) {
    ++_sent;
    const std::string line =
        typed_over(frame, asked_whole(std::exchange(_field.line, {})));
    _field.caret = 0;
    // The line a press on the own tab sends only shows that tab, so neither it nor the
    // one shown before moves from where it was scrolled.
    if (line != own_tab_line())
      _rows.scroll.move(static_cast<float>(_rows.pieces.size()));
    if (line.find_first_not_of(" \n") == std::string::npos)
      return show_typed(line.substr(0, line.find('\n')));
    if (line.find('\n') != std::string::npos && sticky_head(line) == 0) {
      // Each from the tab they were typed in, as a line of a conversation shows its tab:
      // the next line goes into that tab's field no more, over a line begun there.
      Tab &typed_in = _kept_tabs.shown();
      for (const std::string_view each : lines_of(line))
        if (each.find_first_not_of(' ') != std::string_view::npos) {
          show_tab(typed_in);
          _field.line = each;
          submit(frame);
        }
      return;
    }
    // Nor does the history keep that line, as switched's, so up brings back what a person
    // ran before the press.
    if (line != own_tab_line() && (_history.empty() || _history.back() != line))
      _history.push_back(line);
    std::size_t bytes = 0;
    for (const std::string &each : _history)
      bytes += each.size();
    while (_history.size() > history_lines ||
           (_history.size() > 1 && bytes > kept_bytes)) {
      bytes -= _history.front().size();
      _history.erase(_history.begin());
    }
    _recalled = _history.size();
    std::string ran;
    for (const std::string &typed : filled(frame, line)) {
      ran = in_its_tab(frame, typed);
      show_typed(ran);
      const std::size_t brought = _brought.size();
      const std::string answer = run(frame, ran);
      if (!answer.empty())
        answered_last();
      show_begun(frame, ran, brought);
      if (_unseen && !answer.empty())
        frame.log(VP::Level::info, answer);
      if (asks_help(ran))
        show_help(answer);
      else
        show(answer, VP_VIEW::role("text"));
    }
    // In the tab it ran in, which keeps a line of its own begun there.
    if (const std::size_t head = sticky_head(ran); head > 0 && _field.line.empty()) {
      _field.line = untagged(ran.substr(0, head) + ' ', talks());
      _field.caret = _field.line.size();
    }
  }

  // A line of a sticky word as it is sent: without the blanks and breaks after its last
  // word, so breaks alone after the head ask nothing, as the head alone does, rather than
  // a turn of claude with no words; and a blank after a head a break follows, as the port
  // parts words at blanks alone, so ai #3 goes to #3 whatever row its words start on.
  std::string asked_whole(std::string line) const {
    if (sticky_head(line) == 0)
      return line;
    line.resize(line.find_last_not_of(" \n") + 1);
    if (const std::size_t head = sticky_head(line);
        head < line.size() && line[head] != ' ')
      line.insert(head, 1, ' ');
    return line;
  }

  // A line whose kept sticky head, as ai #2, a person typed a command of the sticky word
  // over, as ai #1, ai /new or ai alone: the command as typed, since sent behind the head
  // it would be words asked in a new conversation, at a cost. Words to someone that
  // start with the word stay as typed, where the head says.
  std::string typed_over(VP::Cook &frame, std::string line) const {
    const std::size_t head = sticky_head(line);
    const std::size_t from = head == 0 ? head : line.find_first_not_of(' ', head);
    if (head == 0 || from == std::string::npos)
      return line;
    const std::vector<std::string_view> words =
        VP::words_in(std::string_view(line).substr(from));
    if (std::ranges::find(_sticky, words.front()) == _sticky.end() ||
        (words.size() > 1 && !words[1].starts_with(conversation_mark) &&
         asks_words(frame.commands().usages(), words)))
      return line;
    return line.substr(from);
  }

  // The line a line typed runs, in the tab it runs in, shown from now: a line of a
  // conversation this terminal holds a tab of, as ai #3 and words, in that tab, and the
  // line a press on the own tab sends in the own tab; words typed in the own tab after a
  // sticky word, as ai and a question, in the tab of a conversation started for them, as
  // ai /new starts one, the line naming it; any other where it was typed. So the own tab
  // stays the terminal, its name and its rows kept, and each conversation has a tab
  // beside it, whose x takes that conversation's alone.
  std::string in_its_tab(VP::Cook &frame, const std::string &line) {
    if (!_window || _finder)
      return line;
    if (line == own_tab_line()) {
      show_tab(_kept_tabs.own());
      return line;
    }
    const std::vector<std::string_view> words = VP::words_in(line);
    if (words.size() < 2 || std::ranges::find(_sticky, words[0]) == _sticky.end())
      return line;
    if (words[1].starts_with(conversation_mark)) {
      if (Tab *const tab = _kept_tabs.of(number_in(words[1].substr(1))))
        show_at(*tab);
      return line;
    }
    if (!_kept_tabs.shown().own || !asks_words(frame.commands().usages(), words))
      return line;
    const std::size_t chat = started(frame, words[0]);
    if (chat == 0)
      return line;
    if (Tab *const tab = _kept_tabs.of(chat))
      show_at(*tab);
    const std::size_t end =
        static_cast<std::size_t>(words[0].data() - line.data()) + words[0].size();
    return std::format("{}{}{}{}", words[0], tag_start, chat, line.substr(end));
  }

  // The line a press on its own tab sends.
  std::string own_tab_line() const {
    return std::format("{} {}", own_line, _name);
  }

  // A tab shown from now, at its newest rows, so what the line run there answers shows.
  void show_at(Tab &tab) {
    show_tab(tab);
    _rows.scroll.move(static_cast<float>(_rows.pieces.size()));
  }

  // A line break, so the field takes several lines. In a conversation's tab, or after ai
  // in any, after a row that is an item of a list, as 1., a., A. or -, the next row
  // begins the next item, as far in, numbered or lettered on, so a list to claude is
  // typed as one is written.
  void break_line() {
    const bool talking = talks() != 0 || hang(_field.line) > 0;
    const std::string_view line = _field.line;
    const std::size_t caret = _field.caret;
    const std::size_t newline =
        caret == 0 ? std::string_view::npos : line.rfind('\n', caret - 1);
    // A first row starts past the sticky word and its #tag, as ai #3.
    const std::size_t start =
        newline == std::string_view::npos
            ? std::min(line.find_first_not_of(' ', sticky_head(line)), caret)
            : newline + 1;
    const std::size_t text = std::min(line.find_first_not_of(' ', start), caret);
    const auto [mark, next] = item_of(line.substr(text, caret - text));
    // An item with nothing after its mark ends the list, as a .md editor ends one: its
    // mark goes, and no next item begins.
    const std::size_t end = std::min(line.find('\n', caret), line.size());
    if (talking && mark > 0 &&
        line.substr(text + mark, end - text - mark).find_first_not_of(' ') ==
            std::string_view::npos) {
      _field.line.erase(start, end - start);
      _field.caret = start;
      return;
    }
    const std::string broken =
        !talking || next.empty()
            ? std::string(1, '\n')
            : std::format("\n{}{}", std::string(text - start, ' '), next);
    _field.line.insert(caret, broken);
    _field.caret += broken.size();
  }

  // The bytes of the mark a row of a list starts with, as -, 2., b. or B., and what
  // begins the next item, as 3., c. or C.; none for a row that is no item, nor for z.,
  // the last.
  static std::pair<std::size_t, std::string> item_of(std::string_view row) {
    if (row.starts_with(item_mark))
      return {item_mark.size(), std::string(item_mark)};
    const char letter = row.empty() ? '\0' : row.front();
    if (((letter >= 'a' && letter < 'z') || (letter >= 'A' && letter < 'Z')) &&
        row.substr(1).starts_with(number_end) &&
        (row.size() == 1 + number_end.size() || row[1 + number_end.size()] == ' '))
      return {1 + number_end.size(),
              std::format("{}{} ", static_cast<char>(letter + 1), number_end)};
    const std::size_t numbered = std::min(row.find_first_not_of(digits), row.size());
    const std::string_view after = row.substr(numbered); // a number's end, as 1. or 1.5
    if (numbered == 0 || !after.starts_with(number_end) ||
        (after.size() > number_end.size() && after[number_end.size()] != ' '))
      return {};
    return {numbered + number_end.size(),
            std::format("{}{} ", number_in(row.substr(0, numbered)) + 1, number_end)};
  }

  // Whether a line's words after its sticky word are words to someone, as ai and a
  // question, or ai new terminals should open at the right, rather than a command of
  // what the sticky word talks to: one after its mark, as ai /new and ai /usage, a word
  // a usage of its own starts with, or, without its mark, the word of a marked usage
  // alone or the whole of one, as ai new and ai model sonnet, which could ask nothing.
  static bool asks_words(std::span<const VP::Usage> usages,
                         std::span<const std::string_view> words) {
    if (words[1].starts_with(command_mark))
      return false;
    return std::ranges::none_of(usages, [&](const VP::Usage &usage) {
      const std::vector<std::string_view> its = VP::words_in(usage.usage);
      if (its.size() < 2 || its[0] != words[0])
        return false;
      if (its[1] == words[1])
        return true;
      return its[1].starts_with(command_mark) && its[1].substr(1) == words[1] &&
             (words.size() == 2 ||
              std::ranges::equal(std::span(its).subspan(2), words.subspan(2)));
    });
  }

  // A conversation started for words typed in the own tab, as ai /new starts it: its
  // number, from the line begun that brings it here, a tab of it held from now; 0 where
  // none came here.
  std::size_t started(VP::Cook &frame, std::string_view word) {
    if (_starts.empty())
      return 0;
    const std::size_t brought = _brought.size();
    run(frame, std::format("{} {}", word, _starts));
    const std::size_t chat = begun_since(brought);
    if (chat > 0 && !_kept_tabs.of(chat))
      hold_chat(frame, chat);
    return chat;
  }

  // Its chats param names a conversation from now, after those it names, by a line of its
  // own where it named none, and its tabs follow, before it binds again.
  void hold_chat(VP::Cook &frame, std::size_t chat) {
    if (const VP::View *const view = frame.view(_own_view)) {
      std::vector<std::size_t> chats = held_by(*view, *this);
      if (std::ranges::find(chats, chat) == chats.end()) {
        chats.push_back(chat);
        frame.commands().send(chats_line(_name, chats));
      }
    }
    // Read again: a line sent replaced the view.
    if (const VP::View *const view = frame.view(_own_view))
      hold(*view);
  }

  // ai alone, or ai #3 alone, run in the own tab: the tab of the conversation it begins
  // shows from now, so what the line answers shows there, where the next frame would
  // bring that tab forward over it; none where a terminal beside holds it.
  void show_begun(VP::Cook &frame, std::string_view ran, std::size_t brought) {
    const std::vector<std::string_view> words = VP::words_in(ran);
    if (!_window || _finder || !_kept_tabs.shown().own || words.empty() ||
        words.size() > 2 || std::ranges::find(_sticky, words[0]) == _sticky.end() ||
        (words.size() == 2 && !words[1].starts_with(conversation_mark)))
      return;
    const std::size_t chat = begun_since(brought);
    if (chat > 0 && !_kept_tabs.of(chat) && !held_beside(frame, chat))
      hold_chat(frame, chat);
    if (Tab *const tab = _kept_tabs.of(chat))
      show_at(*tab);
  }

  // The conversation the newest line begun here since so many were brought is of; 0 for
  // none.
  std::size_t begun_since(std::size_t brought) const {
    for (std::size_t at = _brought.size(); at-- > brought;)
      if (_brought[at].way != Way::run)
        if (const std::size_t chat = chat_begun(_brought[at].text); chat > 0)
          return chat;
    return 0;
  }

  // How many bytes of a line its sticky word takes, with a #tag a blank after it, as
  // ai #3, the conversation the line goes on in, which the next line starts with again;
  // none for a line starting with no sticky word, or in a search.
  std::size_t sticky_head(std::string_view line) const {
    return _field.finding ? 0 : line_head(line);
  }

  // A line's sticky head, as sticky_head, whatever the field shown holds.
  std::size_t line_head(std::string_view line) const {
    const std::string_view first = first_two(line).first;
    if (_finder || first.empty() || std::ranges::find(_sticky, first) == _sticky.end())
      return 0;
    const std::size_t end =
        static_cast<std::size_t>(first.data() - line.data()) + first.size();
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
    for (Brought &brought : std::exchange(_brought, {}))
      if (brought.way == Way::run)
        run_brought(frame, std::move(brought.text), brought.here);
      else
        begin_brought(frame, std::move(brought.text), brought.way, brought.here);
  }

  // A line begun, in the tab of the conversation it names; else one a press on a row here
  // brought in the tab shown, a conversation's too, as the person looks there; else in
  // the own tab, which, while it holds conversations' tabs alone, comes back beside them,
  // as for a line run; alone, it shows the own tab, but holding conversations' tabs
  // alone, which it shows.
  void begin_brought(VP::Cook &frame, std::string text, Way way, bool here) {
    if (way == Way::begin && text.empty()) {
      if (!_chats_alone)
        show_tab(_kept_tabs.own());
      return;
    }
    const std::size_t chat = chat_begun(text);
    if (chat > 0 && !_kept_tabs.of(chat)) {
      // Another terminal holds it now, as one a tab moved to since the line came here:
      // there alone, so a conversation has one tab.
      if (held_beside(frame, chat))
        return;
      hold_chat(frame, chat);
    }
    if (Tab *const tab = chat > 0 ? _kept_tabs.of(chat)
                         : here   ? &_kept_tabs.shown()
                                  : &_kept_tabs.own())
      show_tab(*tab);
    if (chat == 0 && !here && _chats_alone)
      own_tab_back(frame);
    // A search ends, as escape ends it, its words kept for the next and the line typed
    // back, so the line begun takes the line typed's place, not the words'.
    if (std::exchange(_field.finding, false))
      _field.words = std::exchange(_field.line, std::exchange(_field.set_aside, {}));
    if (begin_line(untagged(std::move(text), chat)) && way == Way::list)
      complete_word(frame);
  }

  // A line run. The line being typed goes back to its tab, as the line run may show
  // another. A terminal no one sees, its panel hidden, which leaves it no room, or of a
  // desk not shown, as the chain's last types a line where the desk shown left its
  // terminal out, logs what it answers, as no row shows it (RV10). A line a press on a
  // row here brought, as a link's, runs in the tab shown, a conversation's too, which
  // answers it, a refusal too, as the person pressed there. Any other line of the
  // terminal's own, as a press on the tree sends, runs in its own tab while a
  // conversation's shows, so what it answers, a refusal too, never lands among the
  // conversation's rows; that tab comes to the front only once the line was refused,
  // holding conversations' tabs alone too, its own tab kept behind them until then, so a
  // press on a button never takes the person from the conversation they look at (RV10).
  // Whose it is, by the line alone: a search open in the tab shown makes it no other's,
  // or a line for another conversation ran in the own tab and the tabs traded rows
  // (F-404).
  void run_brought(VP::Cook &frame, std::string text, bool here) {
    if (switched(frame, text))
      return;
    const bool apart = !here && !_kept_tabs.shown().own && line_head(text) == 0 &&
                       text != own_tab_line();
    Tab &before = _kept_tabs.shown();
    const auto view_of = [&](std::string_view name) { return frame.view(name); };
    const bool shown = desk_holds(view_of, _project, frame.commands().current());
    in_tab(apart ? _kept_tabs.own() : before, [&] {
      const std::string typed = std::exchange(_field.line, std::move(text));
      const std::size_t caret = _field.caret;
      _unseen = _area->extent.x == 0 || _area->extent.y == 0 || !shown;
      _handed = true;
      submit(frame);
      _unseen = _handed = false;
      const auto restore = [&] {
        _field.line = typed;
        _field.caret = caret;
      };
      if (apart) // its state in the members still, the tab shown kept behind
        restore();
      else
        in_tab(before, restore);
    });
    // A refusal of a line from elsewhere brings the own tab forward, where it shows; one
    // pressed here shows in the tab pressed, which stays.
    if (shown && !here)
      _pressed = _frame;
  }

  // The line a press on a conversation's tab held here brings, as ai #3, as a key moving
  // to the next tab brings it too: that tab from now, where it was scrolled to, so what a
  // person was reading there still shows, and the line sent, so its node goes
  // on in the conversation and shows its log again where none of it showed; but neither
  // the line nor what it answers shows among the conversation's rows, nor does the
  // history keep it, as a switch of tabs asks the conversation nothing: what ai alone
  // answers, every way to use it, comes only for a line a person sends. A refusal shows
  // in the own tab, as the log says it there (RV10). Whether the line was one.
  bool switched(VP::Cook &frame, const std::string &text) {
    const std::size_t chat = chat_begun(text);
    Tab *const tab = _window && !_finder && chat > 0 && text == chat_line(chat)
                         ? _kept_tabs.of(chat)
                         : nullptr;
    if (!tab)
      return false;
    show_tab(*tab);
    tab->asked = true;
    run(frame, text);
    const auto view_of = [&](std::string_view name) { return frame.view(name); };
    if (desk_holds(view_of, _project, frame.commands().current()))
      _pressed = _frame;
    return true;
  }

  // A conversation's tab shown that none of its rows came to in this run, as one a run
  // started anew or a desk laid again brings back from the params, runs its line once,
  // as a press on it does, so its node shows its log there again; once its node takes
  // the line, and once a tab, so one emptied by clear stays empty.
  void ask_rows(VP::Cook &frame) {
    Tab &tab = _kept_tabs.shown();
    if (tab.chat == 0 || tab.asked || _sticky.empty() ||
        !_command_words.contains(_sticky.front()))
      return;
    tab.asked = true;
    run(frame, chat_line(tab.chat));
  }

  // Its own tab beside the conversations' it held alone, from now: its on param says
  // window, as the person's would, so a restart and a replay show it too (V08).
  void own_tab_back(VP::Cook &frame) {
    frame.commands().send(param_line(_name, on_param, on_window));
  }

  // A line begun in the line typed's place, the caret at its end; whether it was. A line
  // begun that only says where the next words go, as ai #3 once a job's end asked in
  // #3, leaves words typed there as they are; any other takes their place, and control
  // with z brings them back, so a line begun never loses what a person typed.
  bool begin_line(std::string begun) {
    const bool words = _field.line.find_first_not_of(' ', sticky_head(_field.line)) !=
                       std::string::npos;
    if (words && sticky_head(begun) >= begun.find_last_not_of(' ') + 1)
      return false;
    if (_field.line != begun && _field.line.find_first_not_of(' ') != std::string::npos)
      undoable({_field.line, _field.caret});
    _field.line = std::move(begun);
    _field.caret = _field.line.size();
    _field.from.reset();
    return true;
  }

  // A line a press brought, refused in the log of the frame after it ran: its own tab
  // shows, where the refusal is, and the panel holding it, where it hid, as panel show
  // gives it its room again, so a press that did nothing says why where the person
  // looks, a conversation's tab showing none of it; holding conversations' tabs alone,
  // its own tab comes back beside them.
  void unseen_refusal(VP::Cook &frame) {
    if (!std::exchange(_refused, false))
      return;
    show_at(_kept_tabs.own());
    if (_chats_alone)
      own_tab_back(frame);
    const std::vector<VP::Usage> usages = frame.commands().usages();
    if ((_area->extent.x == 0 || _area->extent.y == 0) &&
        std::ranges::any_of(usages, [](const VP::Usage &usage) {
          return usage.usage.starts_with(panel_show);
        }))
      frame.commands().send(std::format("{}: {} {}", _own_view, panel_show, _name));
  }

  // Whether another terminal holds a conversation's tab.
  bool held_beside(VP::Cook &frame, std::size_t chat) const {
    const VP::View *const view = frame.view(_own_view);
    return view && std::ranges::any_of(*_terminals, [&](const VP_VIEW::Terminal *each) {
             return each != this && lists(each->chats_in(*view), chat);
           });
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
      _field.draft = _field.line;
    _recalled = back ? _recalled - 1 : _recalled + 1;
    _field.line = _recalled < _history.size() ? untagged(_history[_recalled], talks())
                                              : _field.draft;
    _field.caret = _field.line.size();
  }

  // As a shell does: the word at the caret takes what every candidate shares, a word
  // only one candidate fits is finished, as is a word begun that only one word to type
  // fits, a placeholder beside it, as ai's words, notwithstanding, and several are
  // listed. A placeholder, as
  // <name>, shows what may come but is never typed in. A folder is finished with no
  // blank, so Tab again lists what it holds, and so is a node's word up to its =, as
  // log=, so Tab again lists its values. With no word begun where a node or a view
  // hosted may come, the candidates the graph selects are the only ones, so Tab fills in
  // the node a line acts on; a letter typed brings the rest back. A word holding a blank
  // goes in in quotes, which stay open while it goes on.
  void complete_word(VP::Cook &frame) {
    // Each row of a line runs as a line of its own, so the caret's alone says what may
    // come; a sticky word's words go on over its rows, a break parting them as a blank.
    std::string before = _field.line.substr(0, _field.caret);
    if (sticky_head(before) == 0)
      before.erase(0, before.rfind('\n') + 1); // the whole line when there is none
    std::ranges::replace(before, '\n', ' ');
    const std::string ahead = before.substr(0, begun_at(before));
    const std::string_view word = std::string_view(before).substr(ahead.size());
    const bool open = word.starts_with(VP::word_quote) && word != no_word;
    if (complete_chat(frame, ahead, word))
      return;
    std::string_view begun = word; // without its quotes
    if (open)
      begun.remove_prefix(1);
    if (open && begun.ends_with(VP::word_quote))
      begun.remove_suffix(1);
    const std::string answer = frame.commands().send_typed(
        address(std::format("complete {}{}",
                            untagged(ahead),
                            begun.empty() ? std::string(no_word)
                            : open        ? std::format("\"{}\"", begun)
                                          : std::string(begun))),
        _folder);
    std::vector<std::string_view> candidates = lines_of(answer);
    const std::vector<VP::Usage> usages = frame.commands().usages();
    std::vector<std::string_view> given = VP::words_in(ahead);
    if (!given.empty() && given.front().ends_with(':'))
      given.erase(given.begin());
    if (word.empty() && !elsewhere(before) && selectable(usages, given)) {
      const std::vector<std::string> chosen =
          selection(frame, usages, address("selected"));
      const auto unchosen = [&](std::string_view candidate) {
        return std::ranges::find(chosen, VP::unquoted(candidate)) == chosen.end();
      };
      if (!std::ranges::all_of(candidates, unchosen))
        std::erase_if(candidates, unchosen);
    }
    std::vector<std::string_view> typeable; // without their quotes
    for (const std::string_view candidate : candidates)
      if (!placeholder(candidate))
        typeable.push_back(VP::unquoted(candidate));
    const std::string_view shared = typeable.empty() ? begun : shared_start(typeable);
    // A word the candidates do not start with, as "" typed, which complete reads as no
    // word begun: they are listed, and the word stays.
    if (!shared.starts_with(begun))
      return list(candidates, 0);
    // Where the folder they share ends; 0 for none, nor for a / a word starts with, as
    // /model, which is the word's own.
    const std::size_t parted = shared.find_last_of(separators);
    const std::size_t name =
        parted == std::string_view::npos || parted == 0 ? 0 : parted + 1;
    const bool only = typeable.size() == 1 && (candidates.size() == 1 || !begun.empty());
    if (!typeable.empty()) {
      const bool quotes =
          open || shared.find_first_of(VP::blanks) != std::string_view::npos;
      std::string completed = quotes ? std::string(1, VP::word_quote) : std::string();
      completed.append(shared);
      if (only && !shared.ends_with('/') && !shared.ends_with(word_equals))
        completed.append(quotes ? "\" " : " ");
      put_word(word.size(), completed);
    }
    if (!only && !candidates.empty())
      list(candidates, name);
  }

  // The word begun before the caret, of so many bytes, goes for the one completed.
  void put_word(std::size_t begun, std::string_view completed) {
    _field.caret -= begun;
    _field.line.replace(_field.caret, begun, completed);
    _field.caret += completed.size();
  }

  // A conversation's number begun right after a sticky word, as ai #: finished among
  // those the line ai # lists, the ones this desk opens, or with several, that line's
  // rows listed, but only those naming one that fits, so a person picks by what each is
  // about. Whether the word was one.
  bool complete_chat(VP::Cook &frame, const std::string &ahead, std::string_view word) {
    const std::vector<std::string_view> given = VP::words_in(ahead);
    if (given.size() != 1 || !word.starts_with(conversation_mark) ||
        std::ranges::find(_sticky, given[0]) == _sticky.end())
      return false;
    const std::string answer = frame.commands().send_typed(
        address(std::format("{} {}", given[0], conversation_mark)), _folder);
    std::vector<std::string_view> fitting;
    std::vector<std::string> rows;
    for (const std::string_view row : lines_of(answer)) {
      const std::size_t before = fitting.size();
      for (const std::string_view chat : chats_named(row))
        if (chat.starts_with(word))
          fitting.push_back(chat);
      if (fitting.size() > before)
        rows.emplace_back(row);
    }
    if (fitting.empty() && word.size() == 1) // the line says there are none
      list_rows(std::vector<std::string>{answer});
    if (fitting.empty())
      return true;
    put_word(word.size(),
             std::string(shared_start(fitting)).append(fitting.size() == 1 ? " " : ""));
    if (fitting.size() > 1)
      list_rows(rows);
    return true;
  }

  // The conversations a row of that list names, as #3: its first, and those right after
  // it, as the row of the older ones holds many, but none its own words name; the one
  // going on after its mark, as *#3, without it.
  static std::vector<std::string_view> chats_named(std::string_view row) {
    std::vector<std::string_view> chats;
    for (std::string_view word : VP::words_in(row)) {
      word.remove_prefix(std::min(word.find_first_not_of('*'), word.size()));
      if (word.starts_with(conversation_mark) && number_in(word.substr(1)) > 0)
        chats.push_back(word);
      else if (!chats.empty())
        break;
    }
    return chats;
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
      return placeholder(candidate) ? std::string(candidate)
                                    : VP::quoted(VP::unquoted(candidate).substr(folder));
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
    std::vector<std::string> rows;
    for (std::size_t row = 0; row < down; ++row) {
      std::string text;
      for (std::size_t at = row; at < candidates.size(); at += down) {
        const std::string name = shown(candidates[at]);
        text.append(name);
        if (at + down < candidates.size())
          text.append(width - name.size(), ' ');
      }
      rows.push_back(std::move(text));
    }
    list_rows(rows);
  }

  void list_rows(std::span<const std::string> rows) {
    _rows.scroll.move(static_cast<float>(_rows.pieces.size()));
    show_typed(_field.line);
    // The rows answer the line echoed above them, so they take its block, as the list is
    // what that line asked.
    const Block echoed = _rows.block;
    // Nothing a node printed last parts the rows from the line echoed above them.
    _rows.printing = false;
    for (const std::string &row : rows)
      show(row, VP_VIEW::role("text"), false, echoed);
  }

  // Each line of the text a row, in from the lines typed, as what a line answers, a row
  // in columns wrapping under its last, each a problem's where the log reported the text
  // as one. A step answered, as ai's receipt, stands apart from the line it answers by a
  // blank row, as the rows it brings come under it.
  void show(std::string_view text,
            std::uint32_t role,
            bool problem = false,
            Block kind = Block::none) {
    if (_terminal) { // printed in place of the line typed, which is drawn again after
      if (!text.empty())
        _terminal->print(text);
      return;
    }
    end_band();
    for (const std::string_view line : lines_of(text)) {
      Shown row = step_or(line, role);
      row.problem = problem;
      row.block = kind;
      if (row.look == Look::step && !_rows.scrollback.empty() &&
          _rows.scrollback.back().look != Look::step &&
          _rows.scrollback.back().look != Look::result)
        keep({});
      if (row.look == Look::plain)
        row.hang = last_column(line);
      keep(std::move(row));
    }
  }

  // help's answer, typed here or run by a node, as Claude runs it. At a console a person
  // types at, each row wraps to its width, what a command does hanging under its column
  // as in a window, where the console would break it anywhere and start it at the left;
  // piped, as a script reads it, no console edits a line, and each row stays whole.
  void show_help(std::string_view text) {
    if (_terminal) {
      // A column short of the width, so a row as wide never wraps by itself as well.
      const std::size_t columns = std::max<std::size_t>(_terminal->columns(), 2) - 1;
      std::string wrapped;
      for (const std::string_view line : lines_of(text)) {
        Shown row = help_row(line);
        row.indent = 0;
        std::deque<Piece> pieces;
        wrap_row(row, 0, columns, pieces);
        for (const Piece &piece : pieces) {
          std::string_view shown = std::string_view(row.text).substr(
              piece.bytes.from, piece.bytes.to - piece.bytes.from);
          if (piece.bytes.from > 0)
            shown.remove_prefix(std::min(shown.find_first_not_of(' '), shown.size()));
          shown = shown.substr(0, shown.find_last_not_of(' ') + 1); // npos + 1 is 0
          wrapped.append(wrapped.empty() ? "" : "\n")
              .append(piece.indent, ' ')
              .append(shown);
        }
      }
      return show(wrapped, VP_VIEW::role("text"));
    }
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
    const std::vector<std::string_view> words = VP::words_in(line);
    const std::size_t first = !words.empty() && words.front().ends_with(':') ? 1 : 0;
    return words.size() > first && words[first] == help_word;
  }

  // A row as a step when it starts as one past its blanks, muted, its dot's two bytes
  // kept as the * the dot is drawn over; as a row of what a step printed so too, its
  // bar's three bytes kept as the | the bar is drawn over; any other in the role given.
  static Shown step_or(std::string_view text, std::uint32_t role) {
    const std::size_t blanks = std::min(text.find_first_not_of(' '), text.size());
    const std::string_view words = text.substr(blanks);
    if (words.starts_with(result_mark))
      return {.text = std::string(blanks, ' ')
                          .append(result_kept)
                          .append(words.substr(result_mark.size())),
              .role = VP_VIEW::role("muted"),
              .indent = answer_indent,
              .lead = blanks + result_kept.size(),
              .look = Look::result};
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
  // prompt before it, and each further line of it under the first's words, in the first's
  // block, so an ai question reads as one; as the field showed it, a hung head before the
  // >, as ai > words, without the folder, which an ai question does not go to.
  void show_typed(std::string_view line) {
    _typed_chat = talks();
    const std::string start = prompt();
    if (_terminal)
      return _terminal->print(start + std::string(line));
    end_band();
    keep({});
    // As the field showed it, in a conversation's tab its #tag gone.
    const std::string shown = untagged(std::string(line), talks());
    const std::size_t head = sticky_head(shown);
    const std::size_t hung = hang(shown);
    const std::uint32_t role =
        head > 0 ? VP_VIEW::role("text") : VP_VIEW::role("highlight");
    const std::string lead = hung > 0 ? shown.substr(0, hung).append(prompt_end) : start;
    const std::vector<std::string_view> lines =
        lines_of(std::string_view(shown).substr(hung));
    for (std::size_t at = 0; at < std::max<std::size_t>(lines.size(), 1); ++at) {
      const std::string_view each = at < lines.size() ? lines[at] : std::string_view();
      const bool first = at == 0;
      keep({.text = first ? lead + std::string(each) : std::string(each),
            .role = role,
            .indent = first ? 0 : static_cast<std::uint32_t>(lead.size()),
            .lead = first ? lead.size() : 0,
            .head = first ? head : 0,
            .look = Look::typed,
            .hung = first && hung > 0,
            .block = first ? Block::none : _rows.block});
    }
  }

  // A log line as rows: what a node prints apart, the rest as answers in its role. A
  // conversation's mark at the head of what a node prints, as the agent part's #3, reads
  // as part of who speaks, so rows of conversations answering at once show apart, each
  // under its own name.
  void show_logged(const VP::Logged &line) {
    if (line.refusal)
      settle_refused();
    const std::string_view text = line.text;
    const std::size_t named = text.find(node_end);
    const std::size_t node = output_mark.size() + 1;
    if (line.level <= VP::Level::warn || !text.starts_with(output_mark) ||
        named == std::string_view::npos || named <= node) {
      // What a line typed answers, as its Tab list or a refusal, stays in its block; the
      // log's own lines take their block of their own.
      if (_rows.block != Block::asked && _rows.block != Block::typed)
        _rows.block = Block::logged;
      if (line.level <= VP::Level::warn)
        return show_problem(line);
      return show(text, role_of(line));
    }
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

  // A problem's rows: its label leading its first, in its level's color as the ground
  // under them, its words in the text's; its advice under it after note:, in the accent.
  void show_problem(const VP::Logged &line) {
    end_band();
    const auto level = static_cast<std::size_t>(line.level);
    std::string_view text = line.text;
    if (text.starts_with(problem_marks[level]))
      text.remove_prefix(problem_marks[level].size());
    const std::size_t end = std::min(text.find('\n'), text.size());
    const std::size_t advice = advice_at(text.substr(0, end));
    const auto row =
        [&](std::string_view label, std::string_view words, std::uint32_t mark) {
          keep({.text = std::string(label).append(words),
                .role = role_of(line),
                .indent = answer_indent,
                .lead = label.size(),
                .hang = label.size(),
                .mark = mark,
                .problem = true});
        };
    row(problem_labels[level], text.substr(0, advice), role_of(line));
    if (advice < end)
      row(note_label,
          text.substr(advice + advice_mark.size(), end - advice - advice_mark.size()),
          VP_VIEW::role("accent"));
    if (end < text.size())
      for (const std::string_view each : lines_of(text.substr(end + 1))) {
        const std::size_t code = code_at(each);
        if (code == 0) {
          row({}, each, role_of(line));
          continue;
        }
        keep({.text = std::string(each),
              .role = role_of(line),
              .indent = answer_indent,
              .lead = code,
              .hang = code,
              .look = Look::source,
              .mark = quoted_role(each, code, role_of(line)),
              .problem = true});
      }
  }

  // The role of a row of source a build's error quotes: its row's code in the text's,
  // the caret under the column in the problem's own, and a fix-it in the green of a line
  // that worked, as what to put there.
  static std::uint32_t
  quoted_role(std::string_view text, std::size_t code, std::uint32_t problem) {
    if (text.substr(0, code).find_first_of(digits) != std::string_view::npos)
      return VP_VIEW::role("text");
    return text.find_first_not_of(caret_bytes, code) == std::string_view::npos
               ? problem
               : worked_role;
  }

  // Where a problem's advice starts: its first ; outside a line to type; none for none.
  static std::size_t advice_at(std::string_view text) {
    bool quoted = false;
    for (std::size_t at = 0; at < text.size(); ++at) {
      quoted = quoted != (text[at] == quote_mark);
      if (!quoted && text.substr(at).starts_with(advice_mark))
        return at;
    }
    return text.size();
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
    if (text.starts_with(welcome_mark))
      return welcome(text.substr(welcome_mark.size()));
    if (node != _rows.speaker || text.empty())
      _rows.helping = false;
    speak(node);
    if (waits_for(node))
      _rows.waited_since = _frame;
    const std::size_t blanks = std::min(text.find_first_not_of(' '), text.size());
    if (_rows.helping)
      return keep(spoken(help_row(text)));
    if (!text.substr(blanks).starts_with(ran_mark)) {
      Shown row =
          spoken(step_or(text, heading(text) ? heading_role : VP_VIEW::role("text")));
      row.item = row.look == Look::plain && text.substr(blanks).starts_with(item_mark) &&
                 !text.starts_with(removed_mark);
      if (row.look == Look::plain)
        row.hang =
            blanks + (text.substr(blanks).starts_with(item_mark) ? item_mark.size() : 0);
      if (row.look == Look::plain && text.starts_with(added_mark))
        row.role = worked_role;
      if (row.look == Look::plain && text.starts_with(removed_mark))
        row.role = refused_role;
      diff_row(row);
      return keep(std::move(row));
    }
    _rows.helping = asks_help(text.substr(blanks + ran_mark.size()));
    keep({.text = std::string(text),
          .role = VP_VIEW::role("highlight"),
          .indent = answer_indent,
          .lead = blanks + ran_mark.size(),
          .look = Look::ran,
          .spoken = true});
  }

  // What a conversation is for, as its node says it, atop its tab while the tab holds
  // nothing else: muted, under no name and in no block, as no turn said it; none once
  // rows came, as when a line typed in the own tab began the conversation, so it never
  // stands among them, and keep takes it once any row comes.
  void welcome(std::string_view text) {
    if (_rows.scrollback.empty() || welcomed())
      keep({.text = std::string(text),
            .role = VP_VIEW::role("muted"),
            .indent = answer_indent,
            .welcome = true,
            .block = Block::gap});
  }

  // The app's words for what to type first, atop its own tab as a conversation's stand
  // atop its, while no project is hosted and no row came, so the first window says where
  // to begin; gone as a project opens, from a menu too, and once a run, so a tab a person
  // cleared stays empty.
  void greet(VP::Cook &frame) {
    const VP::View *const top = frame.view("");
    const bool open = top && !projects(*top, _own_view).empty();
    in_tab(_kept_tabs.own(), [&] {
      if (open && welcomed())
        clear();
      else if (!open && !_greeted)
        welcome(_greeting);
    });
    _greeted = true;
  }

  // Whether the rows say only what a conversation is for, or what to type first.
  bool welcomed() const {
    return !_rows.scrollback.empty() && _rows.scrollback.front().welcome;
  }

  static Shown spoken(Shown row) {
    row.spoken = true;
    return row;
  }

  // A step says whether its rows are a diff; a row of one put in shows in the green of
  // a line that worked, one taken out in the red of one refused; any other row ends it.
  void diff_row(Shown &row) {
    const std::string_view words = std::string_view(row.text).substr(row.lead);
    if (row.look == Look::step)
      _rows.diffing = std::ranges::any_of(
          diff_steps, [&](std::string_view step) { return words.starts_with(step); });
    else if (row.look != Look::result)
      _rows.diffing = false;
    else if (_rows.diffing && words.starts_with(put_in))
      row.role = worked_role;
    else if (_rows.diffing && words.starts_with(taken_out))
      row.role = refused_role;
  }

  // Whether a row a node printed heads those under it: flush left, short, ending in a
  // colon, and holding no line to type.
  static bool heading(std::string_view text) {
    return !text.empty() && text.front() != ' ' && text.ends_with(':') &&
           text.size() <= heading_most && text.find('`') == std::string_view::npos;
  }

  // A band ends with a blank row of its own once a row of another kind comes, or another
  // node's.
  void end_band() {
    if (std::exchange(_rows.printing, false))
      keep({.spoken = true});
  }

  // Before a node's row: a blank row once another row came between, and the node's name
  // once another node spoke last.
  void speak(std::string_view node) {
    if (!_rows.printing || node != _rows.speaker) {
      end_band();
      keep({});
      keep({.spoken = true});
    }
    if (node != _rows.speaker) {
      _rows.speaker = node;
      keep({.text = _rows.speaker,
            .role = speaker_role,
            .indent = answer_indent,
            .look = Look::speaker,
            .spoken = true});
    }
    _rows.printing = true;
  }

  // Whether the dots wait for what this speaker prints next.
  bool waits_for(std::string_view speaker) const {
    return std::ranges::find(_rows.waited, speaker) != _rows.waited.end();
  }

  // How many of the dots show this frame.
  std::size_t dots_shown() const {
    return (_frame - std::min(_frame, _rows.waited_since)) / dot_frames %
           (waiting_dots.size() + 1);
  }

  // The first line waiting for its answer: its > in the role of how it went, a refusal's
  // red or the green of one that worked, while its row is kept.
  void settle(std::uint32_t role) {
    settle_at(role, false);
  }

  // A refusal in the log: a line logs one, so the refusals of a frame's lines settle
  // those of them no answer came for, in the order they ran, those answered as they
  // were sent having worked (F-300).
  void settle_refused() {
    while (!_rows.pending.empty() && _rows.pending.front().answered)
      settle(worked_role);
    settle(refused_role);
  }

  // The line this frame kept last answered as it was sent, so it worked.
  void answered_last() {
    if (_rows.pending_frame == _frame && !_rows.pending.empty())
      _rows.pending.back().answered = true;
  }

  // The line this frame kept last, refused here before it was sent, so no refusal of its
  // own comes in the log to settle it.
  void settle_sent_none() {
    if (_rows.pending_frame == _frame)
      settle_at(refused_role, true);
  }

  void settle_at(std::uint32_t role, bool last) {
    if (_rows.pending.empty())
      return;
    const std::size_t row = last ? _rows.pending.back().row : _rows.pending.front().row;
    if (last)
      _rows.pending.pop_back();
    else
      _rows.pending.pop_front();
    if (row >= _rows.dropped && row - _rows.dropped < _rows.scrollback.size())
      _rows.scrollback[row - _rows.dropped].mark = role;
  }

  // A row, wrapped to the columns, the oldest dropped past the scrollback's room with
  // their pieces, in the dots' place while they wait, which the frame's end puts back
  // after it. A blank row first or after a blank row is none, but a band's blank row,
  // which pads it, first too, and the blank rows parting two owners' blocks. What a
  // conversation is for goes as any other row comes. A curled quote shows plain.
  void keep(Shown row) {
    row.text = straightened(std::move(row.text));
    if (!row.welcome && welcomed())
      clear();
    if (row.text.empty() && row.block == Block::none &&
        (_rows.scrollback.empty() ? !row.spoken
                                  : _rows.scrollback.back().text.empty() &&
                                        _rows.scrollback.back().spoken == row.spoken))
      return;
    if (row.block == Block::none) {
      row.block = block_of(row);
      if (row.text.empty() && row.block != Block::gap && parted_already(row.block))
        return;
      if (row.block != Block::gap)
        part_and_pad(row.block);
    }
    if (row.block != Block::gap)
      _rows.block = row.block;
    if ((row.look == Look::typed || row.look == Look::ran) && row.lead > 0 &&
        row.text.size() > row.lead) {
      if (_rows.pending_frame != _frame)
        while (!_rows.pending.empty())
          settle(worked_role);
      _rows.pending.push_back({.row = _rows.dropped + _rows.scrollback.size()});
      _rows.pending_frame = _frame;
      _answered_in = _frame + 1;
      if (_terminals)
        for (VP_VIEW::Terminal *const each : *_terminals)
          if (each != this)
            each->answers_after(_answered_in);
    }
    if (_rows.wrapped_to > 0)
      wrap_row(
          row, _rows.dropped + _rows.scrollback.size(), _rows.wrapped_to, _rows.pieces);
    _rows.scrollback.push_back(std::move(row));
    for (; _rows.scrollback.size() > scrollback_rows; ++_rows.dropped)
      _rows.scrollback.pop_front();
    std::size_t dropped = 0;
    for (; !_rows.pieces.empty() && _rows.pieces.front().row < _rows.dropped; ++dropped)
      _rows.pieces.pop_front();
    fit(dropped);
  }

  // Before a row of a kind: a blank row of the technical kinds, the steps a node took and
  // the lines it ran, above and below a run of them, so their dark stands apart from the
  // words around it, a blank row there taking their kind where one stands; and the blank
  // rows parting blocks of two owners, where their borders stand.
  void part_and_pad(Block kind) {
    std::size_t last = _rows.scrollback.size();
    while (last > 0 && _rows.scrollback[last - 1].block == Block::gap)
      --last;
    if (last == 0)
      return;
    const Block before = _rows.scrollback[last - 1].block;
    const bool parts = owners[static_cast<std::size_t>(before)] !=
                       owners[static_cast<std::size_t>(kind)];
    std::size_t gaps = _rows.scrollback.size() - last;
    if (technical(before) && (parts || !technical(kind)) &&
        !_rows.scrollback[last - 1].text.empty()) {
      if (gaps > 0) {
        _rows.scrollback[last].block = before;
        --gaps;
      } else
        keep_blank(before);
    }
    for (; parts && gaps < parting_rows; ++gaps)
      keep_blank(Block::gap);
    if (technical(kind) && (parts || !technical(before))) {
      if (Shown &back = _rows.scrollback.back(); !parts && back.text.empty())
        back.block = kind;
      else
        keep_blank(kind);
    }
  }

  // Whether a blank row of a kind would stand where something parts the rows already: as
  // the first of a block, under its border, under a node's name, or under a turn's state.
  bool parted_already(Block kind) const {
    auto at = _rows.scrollback.rbegin();
    while (at != _rows.scrollback.rend() && at->block == Block::gap)
      ++at;
    return at != _rows.scrollback.rend() &&
           (owners[static_cast<std::size_t>(at->block)] !=
                owners[static_cast<std::size_t>(kind)] ||
            at->look == Look::speaker || at->block == Block::state);
  }

  // Whether a kind stands apart by a blank row above and below: a node's steps and lines
  // it ran, and what claude says.
  static bool technical(Block kind) {
    return kind == Block::worked || kind == Block::ran || kind == Block::said;
  }

  void keep_blank(Block kind) {
    Shown blank;
    blank.block = kind;
    blank.spoken = owners[static_cast<std::size_t>(kind)] == Owner::node;
    keep(std::move(blank));
  }

  // The kind of block a row is in: a line typed, an ai question or not, as typed; of what
  // a node prints, the lines it ran, as help it ran answers, and what they answer, its
  // rows starting with a blank under the line, the steps it took, and its words; a blank
  // row of no role and not printed a gap; any other in the block of the rows before it,
  // as what a line typed answers, or the log's. A blank row a node prints under its steps
  // is of theirs, and the step saying a turn ended is its state.
  Block block_of(const Shown &row) const {
    if (row.spoken && row.look == Look::step &&
        std::ranges::any_of(ended_words, [&](std::string_view words) {
          return std::string_view(row.text).substr(row.lead).starts_with(words);
        }))
      return Block::state;
    if (row.look == Look::typed)
      return row.head > 0 ? Block::asked : Block::typed;
    if (row.spoken) {
      if (row.look == Look::ran || row.look == Look::help ||
          (_rows.block == Block::ran && row.text.starts_with(' ')))
        return Block::ran;
      if (row.text.empty() && technical(_rows.block))
        return _rows.block;
      return row.look == Look::step || row.look == Look::result ? Block::worked
                                                                : Block::said;
    }
    if (row.text.empty() && row.role == 0 && row.look == Look::plain)
      return Block::gap;
    return _rows.block == Block::asked || _rows.block == Block::typed ? _rows.block
                                                                      : Block::logged;
  }

  // The scroll, as the scrollback and the area are now. While the newest rows showed,
  // they still do, as a shell's do while its output comes; else pieces dropped from the
  // front move it by as many, so the rows shown stay, as the row shown first does when
  // the columns changed and every row wraps anew. With no room, as in a panel hidden or
  // on a desk not shown, the rows stay wrapped and scrolled as they last showed, so they
  // show again where the person left them.
  void fit(std::size_t dropped) {
    const bool newest = _rows.scroll.at_end();
    const Grid grid = this->grid();
    if (grid.room)
      _rows.room = rows_room(grid);
    const auto columns =
        grid.room ? static_cast<std::size_t>(grid.columns) : _rows.wrapped_to;
    std::optional<std::size_t> top; // the piece to show first, once wrapped anew
    if (columns != _rows.wrapped_to) {
      const std::size_t first = _rows.scroll.first();
      const std::size_t row =
          first < _rows.pieces.size() ? _rows.pieces[first].row : _rows.dropped;
      rewrap_rows(columns);
      top = piece_of({row, 0});
    }
    const std::size_t shown = std::min(_rows.room, _rows.pieces.size());
    const auto all = static_cast<float>(_rows.pieces.size());
    _rows.scroll.fit(_rows.pieces.size(), shown, _rows.pieces.size() - shown);
    if (newest || !top)
      return _rows.scroll.move(newest ? all : -static_cast<float>(dropped));
    _rows.scroll.move(-all);
    _rows.scroll.move(static_cast<float>(*top));
  }

  // Every row wrapped anew to the columns; none till the area first had room.
  void rewrap_rows(std::size_t columns) {
    _rows.wrapped_to = columns;
    _rows.pieces.clear();
    for (std::size_t index = 0; columns > 0 && index < _rows.scrollback.size(); ++index)
      wrap_row(_rows.scrollback[index], _rows.dropped + index, columns, _rows.pieces);
  }

  // The piece that shows a place: of the place's row, the last that starts at it or
  // before.
  std::size_t piece_of(const Mark &place) const {
    const auto after = std::ranges::upper_bound(
        _rows.pieces, place, std::less{}, [](const Piece &piece) {
          return Mark{piece.row, piece.bytes.from};
        });
    return after == _rows.pieces.begin()
               ? 0
               : static_cast<std::size_t>(after - _rows.pieces.begin()) - 1;
  }

  // The rows above the rule, down whose right edge the scroll bar runs.
  VP_VIEW::Rect rows_area(const Grid &grid) const {
    const auto above =
        static_cast<std::uint32_t>(std::max(0, grid.rule - _area->offset.y));
    return {.offset = _area->offset, .extent = {_area->extent.x, above}};
  }

  // The scrollback fills the area down to the line typed, its newest row last, as a
  // shell's does; a conversation's tab from its top, as grid places it. A row wider than
  // the area wraps, and the line typed scrolls to keep the caret in view.
  void lay_out(VP::Cook &frame) {
    rewrap();
    mark_unknown(frame);
    find_ghost(frame);
    const VP_VIEW::Rect &area = *_area;
    const Grid grid = this->grid();
    const std::int32_t rule = grid.rule;
    _line_row = {};
    if (!grid.room) {
      _canvas.let_go();
      return;
    }
    _line_row = {
        .offset = {area.offset.x, rule},
        .extent = {area.extent.x,
                   static_cast<std::uint32_t>(
                       area.offset.y + static_cast<std::int32_t>(area.extent.y) - rule)}};
    _canvas.fit(rect_room, label_room, cells_of(area));
    const std::span<VP_VIEW::Rect> rects = _canvas.rects();
    rects[0] = {.offset = area.offset,
                .extent = area.extent,
                .role = VP_VIEW::role("background")};
    const bool held = _dividing || on_rule(grid);
    rects[1] = {.offset = {area.offset.x, rule},
                .extent = {area.extent.x,
                           static_cast<std::uint32_t>(held ? rule_held : rule_width)},
                .role = held ? VP_VIEW::role("accent") : VP_VIEW::role("border")};
    std::uint32_t count = 2;
    // The head row on the strips' ground, under the rule.
    if (head_row() > 0) {
      rects[count++] = rects[1];
      rects[1] = {
          .offset = {area.offset.x, rule},
          .extent = {area.extent.x, static_cast<std::uint32_t>(grid.typed - rule)},
          .role = VP_VIEW::role("panel")};
    }
    Labels text{
        _canvas.labels(), _canvas.characters(), static_cast<float>(_font->font.cell.x)};
    // The field first, so the line typed has its Labels whatever the rows take (F-302).
    const std::optional<VP_VIEW::Rect> caret = lay_out_field(text, rects, count, grid);
    lay_out_rows(text, rects, count);
    // The caret shows only in focus, so it marks where typing goes.
    const bool typed = !_typed->to(_name).empty();
    if (caret && focused() && _blink.shows(frame.index(), caret->offset, typed))
      rects[count++] = *caret;
    const VP_VIEW::Rect region = rows_area(grid);
    if (const std::optional<VP_VIEW::Rect> thumb =
            _rows.scroll.thumb(_rows.scroll.track(region)))
      rects[count++] = *thumb;
    _canvas.drew(area, count, text.label_count, text.character_count, character_room);
  }

  // The characters an area holds, a cell each, a row and a column more for a cell cut at
  // its edges.
  std::size_t cells_of(const VP_VIEW::Rect &area) const {
    const glm::uvec2 cell = glm::max(glm::uvec2(_font->font.cell), glm::uvec2(1));
    return static_cast<std::size_t>(area.extent.x / cell.x + 1) *
           static_cast<std::size_t>(area.extent.y / cell.y + 1);
  }

  VP_VIEW::Drawn drawn() const override {
    return _canvas.drawn();
  }

  // The reference the pointer is over in the rows, by its row counted from the first
  // ever kept; none off the rows or their text.
  std::optional<Pointed> reference_at(const Grid &grid) const {
    const VP_VIEW::Rect rows = rows_area(grid);
    if (!grid.room || _rows.scrollback.empty() || !VP_VIEW::contains(rows, _pointer) ||
        _pointer.y >= static_cast<float>(grid.bottom) ||
        _pointer.x < static_cast<float>(grid.left))
      return std::nullopt;
    if (const auto fix = fix_at(grid); fix && VP_VIEW::contains(fix->second, _pointer))
      return Pointed{fix->first, {0, 0, Points::fix}};
    const Mark at = mark_at(grid, true);
    const Shown *kept = kept_row(at.row);
    if (!kept)
      return std::nullopt;
    const Shown &row = *kept;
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

  // The row the pointer is over among the rows shown, by its row counted from the first
  // ever kept, where the log reported it as a problem; none over any other, or over the
  // room above the first row.
  std::optional<std::size_t> problem_at(const Grid &grid) const {
    const std::size_t shown = rows_from_first(grid);
    if (!grid.room || shown == 0 || !VP_VIEW::contains(rows_area(grid), _pointer) ||
        _pointer.y >= static_cast<float>(grid.bottom) ||
        _pointer.y < static_cast<float>(grid.bottom - static_cast<std::int32_t>(shown) *
                                                          _font->font.cell.y))
      return std::nullopt;
    const std::size_t row = mark_at(grid, true).row;
    return _rows.scrollback[row - _rows.dropped].problem ? std::optional(row)
                                                         : std::nullopt;
  }

  // The fix label of the problem's row the pointer is over, as ai fix, at the right of
  // the piece of it the pointer is over, so it shows where the person looks, a row
  // wrapped over more than the area shows too: the row, and where the label shows; none
  // while the first sticky word is no command, or the columns leave no room for it
  // beside the row's words.
  std::optional<std::pair<std::size_t, VP_VIEW::Rect>> fix_at(const Grid &grid) const {
    const std::optional<std::size_t> row = _fixes ? problem_at(grid) : std::nullopt;
    const auto cells =
        static_cast<std::int32_t>(_sticky.empty() ? 0 : _sticky.front().size() + 1) +
        static_cast<std::int32_t>(_fix_word.size());
    if (!row || grid.columns < 2 * cells)
      return std::nullopt;
    const glm::ivec2 cell(_font->font.cell);
    const auto shown = static_cast<std::int32_t>(rows_from_first(grid));
    const std::int32_t top = grid.bottom - shown * cell.y;
    const std::int32_t at =
        std::clamp(static_cast<std::int32_t>(_pointer.y) - top, 0, shown * cell.y - 1) /
        cell.y;
    return std::pair(
        *row,
        VP_VIEW::Rect{
            .offset = {grid.left + (grid.columns - cells) * cell.x, top + at * cell.y},
            .extent = glm::uvec2(static_cast<std::uint32_t>(cells * cell.x),
                                 static_cast<std::uint32_t>(cell.y))});
  }

  // The line a press on a problem's fix label begins: the first sticky word, fix: and
  // the problem's rows, with those around it the log reported as problems, as a build's
  // error and the compiler's rows under it, each trimmed, cut at a blank past the most
  // it takes.
  std::string fix_line(std::size_t row) const {
    std::size_t first = row - _rows.dropped;
    std::size_t last = first;
    while (first > 0 && _rows.scrollback[first - 1].problem)
      --first;
    while (last + 1 < _rows.scrollback.size() && _rows.scrollback[last + 1].problem)
      ++last;
    std::string line = std::format("{} {}:", _sticky.front(), _fix_word);
    for (std::size_t at = first; at <= last && line.size() < fix_most; ++at)
      if (const std::string_view text = VP::trim(_rows.scrollback[at].text);
          !text.empty())
        line.append(" ").append(text);
    if (line.size() > fix_most) {
      line.resize(line.rfind(' ', fix_most - one_or_more.size()));
      line.append(one_or_more);
    }
    return line;
  }

  // A piece's indent guides: one a level of the blanks its row starts with, down the
  // blanks the piece shows there, its row's first piece's or the hang of a piece after
  // it, so a guide never crosses a letter. An answer only: help, a problem and what a
  // node prints start with blanks that hang words or set them apart, not a level.
  static void lay_out_guides(std::span<VP_VIEW::Rect> rects,
                             std::uint32_t &count,
                             const Shown &row,
                             const Piece &piece,
                             glm::ivec2 left,
                             glm::ivec2 cell) {
    if (row.look != Look::plain || row.problem || row.spoken)
      return;
    const std::size_t blanks = row.text.find_first_not_of(' ');
    if (blanks == std::string::npos || blanks < guide_step)
      return;
    const std::size_t open = piece.bytes.from == 0 ? blanks : piece.indent - row.indent;
    for (std::size_t level = 0; level < std::min(blanks / guide_step, guides_most) &&
                                level * guide_step < open && count < rects.size();
         ++level) {
      const auto column = static_cast<std::int32_t>(row.indent + level * guide_step);
      rects[count++] = {.offset = left + glm::ivec2(column * cell.x + cell.x / 2, 0),
                        .extent = {rule_width, static_cast<std::uint32_t>(cell.y)},
                        .role = VP_VIEW::role("muted"),
                        .clear = guide_clear};
    }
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
  // each line shows and is kept as typed (V06), as its color told (Opens): a path at its
  // row by jump, or whole by open; an ID at the row defining it; a line to type begun in
  // the field, up to the word it wants, for the person to finish and send; else one name
  // by jump in the file named nearest it in its block, or words by search in the
  // repository. Paths count from where vulpen started, as answers and Claude name them,
  // and a file not there is looked for as found_path does; each is named from the folder
  // the prompt shows.
  void open_reference(VP::Cook &frame, const Pointed &pointed) {
    const Shown *kept = kept_row(pointed.row);
    if (!kept)
      return;
    if (pointed.reference.kind == Points::fix)
      return bring_line(fix_line(pointed.row), Way::begin);
    const Reference &reference = pointed.reference;
    std::string_view word = std::string_view(kept->text)
                                .substr(reference.from, reference.to - reference.from);
    if (reference.kind == Points::id) {
      if (const auto found = _ids.find(word); found != _ids.end())
        bring_line(place_line(std::format(
                       "{}:{}",
                       VP::named_from(found->second.file, std::filesystem::current_path())
                           .generic_string(),
                       found->second.row)),
                   Way::run);
      return;
    }
    const bool quoted = reference.kind == Points::quoted;
    if (quoted)
      word = word.substr(1, word.size() - 2);
    const Opens does = opens(reference.kind, word, _command_words);
    if (does == Opens::file) {
      if (const std::optional<std::string> found = found_path(frame, word))
        return bring_line(place_line(*found), Way::run);
      // A name, or the end of a path, as a row near it names the file whole.
      if (const std::optional<std::string> whole = named_near(frame, pointed.row, word))
        return bring_line(place_line(*whole), Way::run);
      // One gone, which open says; a quoted name with a dot and no file, as x.size,
      // is found as words.
      if (!quoted || word.find('/') != std::string_view::npos)
        return bring_line(place_line(word), Way::run);
    }
    if (does == Opens::line) {
      const std::size_t wants = std::min(word.find(" <"), word.find(" ["));
      return bring_line(std::string(word.substr(0, wants)) +
                            (wants == std::string_view::npos ? "" : " "),
                        Way::begin);
    }
    const std::optional<std::string> near = word.find(' ') == std::string_view::npos
                                                ? path_near(pointed.row, word)
                                                : std::nullopt;
    if (!near)
      return bring_line(std::format("search {}", searched(word)), Way::run);
    bring_line(place_line(found_path(frame, *near).value_or(*near)), Way::run);
    bring_line(std::format("jump {}", word), Way::run);
  }

  // Words to search for as a line holds them: an ellipsis an answer cut them with left
  // out, as bool on = false; ..., which no file holds.
  static std::string_view searched(std::string_view words) {
    while (words.ends_with('.') || words.ends_with(' '))
      words.remove_suffix(1);
    return words.empty() ? std::string_view("..") : words;
  }

  // Where a path names a file, from where vulpen started: as it is, from there; else from
  // the top of the repository the prompt's folder is in, as git, the checks and Claude
  // name a file; else a manifest of the views the log keeps to whose path ends with it,
  // as a problem names one, life/view.vlp; its :row kept. None where no file is there.
  std::optional<std::string> found_path(VP::Cook &frame, std::string_view path) const {
    const std::size_t colon = path.find(':');
    const std::string_view file = path.substr(0, colon);
    const std::string_view row =
        colon == std::string_view::npos ? "" : path.substr(colon);
    const std::filesystem::path start = std::filesystem::current_path();
    VP::FilePort &files = frame.files();
    // A file, or a folder, which its folder lists ending in /; none past a file, which
    // the port refuses to list.
    const auto there = [&](std::filesystem::path whole) {
      if (!whole.has_filename())
        whole = whole.parent_path();
      try {
        const std::vector<std::string> names = files.list(whole.parent_path().string());
        const std::string name = whole.filename().string();
        return std::ranges::find(names, name) != names.end() ||
               std::ranges::find(names, name + "/") != names.end();
      } catch (const std::exception &) {
        return false;
      }
    };
    const auto named = [&](const std::filesystem::path &whole) {
      return VP::named_from(whole, start).generic_string() + std::string(row);
    };
    if (std::filesystem::path(file).is_absolute())
      return there(file) ? std::optional(std::string(path)) : std::nullopt;
    if (there((start / file).lexically_normal()))
      return std::string(path);
    if (const std::optional<std::filesystem::path> top = repository_top(files))
      if (const std::filesystem::path whole = (*top / file).lexically_normal();
          there(whole))
        return named(whole);
    const std::string tail = "/" + std::string(file);
    for (const std::string &view : _kept)
      if (const VP::View *const each = frame.view(view);
          each && each->file.generic_string().ends_with(tail))
        return named(each->file);
    return std::nullopt;
  }

  // The top of the git repository the prompt's folder is in, as the folder above it
  // holding .git; none outside one. A folder its owner keeps closed to others, as one
  // above a home may be, is passed as one holding none.
  std::optional<std::filesystem::path> repository_top(VP::FilePort &files) const {
    const auto holds_git = [&](const std::filesystem::path &folder) {
      try {
        const std::vector<std::string> names = files.list(folder.string());
        return std::ranges::find(names, ".git/") != names.end() ||
               std::ranges::find(names, ".git") != names.end();
      } catch (const std::runtime_error &) {
        return false;
      }
    };
    std::filesystem::path folder = whole_folder();
    for (; !holds_git(folder); folder = folder.parent_path())
      if (folder == folder.parent_path())
        return std::nullopt;
    return folder;
  }

  // A path's line: jump to the row after its colon, or open the file whole; in quotes
  // where the path holds a blank, so the line reads it as one word.
  std::string place_line(std::string_view path) const {
    return std::format("{} {}",
                       path.find(':') != std::string_view::npos ? "jump" : "open",
                       VP::quoted(from_prompt(path)));
  }

  // A path from where vulpen started, as the folder the prompt shows names it.
  std::string from_prompt(std::string_view path) const {
    return _folder.empty() ? std::string(path)
                           : std::filesystem::path(path)
                                 .lexically_proximate(_folder)
                                 .generic_string();
  }

  // The first word of each command registered now, which a line to type starts with.
  void read_command_words(VP::Cook &frame) {
    _command_words.clear();
    for (const VP::Usage &usage : frame.commands().usages())
      if (const std::vector<std::string_view> words = VP::words_in(usage.usage);
          !words.empty())
        _command_words.emplace(words.front());
  }

  // The path nearest a row in its block, the rows a blank row bounds: on it or after it
  // first, then before it, the name pressed left out wherever a row holds it, as a name
  // is not the file it is in; a step past the first row wraps past the last, which ends
  // it.
  std::optional<std::string> path_near(std::size_t row, std::string_view pressed) const {
    const std::size_t at = row - _rows.dropped;
    for (const bool after : {true, false})
      for (std::size_t index = at;
           index < _rows.scrollback.size() && !_rows.scrollback[index].text.empty();
           index = after ? index + 1 : index - 1) {
        const std::string_view text = _rows.scrollback[index].text;
        References found;
        const std::size_t made = references_of(text, _ids, found);
        for (std::size_t each = 0; each < made; ++each) {
          const bool quoted = found[each].kind == Points::quoted;
          const std::string_view word =
              text.substr(found[each].from + (quoted ? 1 : 0),
                          found[each].to - found[each].from - (quoted ? 2 : 0));
          if (found[each].kind != Points::id && word != pressed &&
              path_like(word, quoted))
            return std::string(word);
        }
      }
    return std::nullopt;
  }

  // The file a name or the end of a path names, as a row of the tab names it whole and
  // found_path finds it there, as `shot2.png` after open /tmp/shots/shot2.png: the row
  // nearest the one pressed first, on it, then a row before it and one after it in turn,
  // as an answer names a file whole once and by its name after; none where no row does.
  std::optional<std::string>
  named_near(VP::Cook &frame, std::size_t row, std::string_view name) const {
    if (name.empty() || std::filesystem::path(name).is_absolute())
      return std::nullopt;
    const std::string tail = std::format("/{}", name);
    const std::size_t count = _rows.scrollback.size();
    const auto in_row = [&](std::size_t index) -> std::optional<std::string> {
      if (index >= count)
        return std::nullopt;
      const std::string_view text = _rows.scrollback[index].text;
      for (std::size_t end = text.find(tail); end != std::string_view::npos;
           end = text.find(tail, end + 1)) {
        // The path ends where the name does, as before a blank, a backtick or a full
        // stop, and begins where its bytes do.
        const std::size_t past = end + tail.size();
        if (past < text.size() && path_byte(text[past]) && text[past] != '.' &&
            text[past] != ':')
          continue;
        std::size_t from = end;
        while (from > 0 && path_byte(text[from - 1]) && text[from - 1] != ':')
          --from;
        if (std::optional<std::string> found =
                found_path(frame, text.substr(from, past - from)))
          return found;
      }
      return std::nullopt;
    };
    const std::size_t at = row - _rows.dropped;
    if (std::optional<std::string> found = in_row(at))
      return found;
    for (std::size_t step = 1; step < count; ++step)
      for (const std::size_t index : {at - step, at + step})
        if (std::optional<std::string> found = in_row(index))
          return found;
    return std::nullopt;
  }

  void bring_line(std::string line, Way way) {
    _brought.push_back({.text = std::move(line), .way = way, .here = true});
  }

  // Each tab's words typed, kept in a file of its own, as Drafts keeps them.
  void keep_drafts(VP::Cook &frame) {
    _drafts.keep(frame, _kept_tabs, _field, [&](std::string_view line) {
      return line_head(line);
    });
  }

  // The IDs the ids files define, each at the row that defines it, as shared/Ids.h reads
  // the principles and requirements, so relations agrees; a file that cannot be read
  // warns, naming why (A02).
  void read_ids(VP::Cook &frame) {
    _ids_due = false;
    _ids_read = frame.seconds();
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
      for (std::size_t row = 0; row < lines.size(); ++row)
        if (const std::string_view id = defined_id(lines[row]); !id.empty())
          _ids.try_emplace(std::string(id), Defined{file, row + 1});
    }
  }

  // The pieces shown, from the scroll's first, the newest at the bottom: each behind what
  // of it is selected, its runs, and a step's dot; each at its indent, so a place in it
  // lies its bytes from the piece's first along. A problem's fix label shows over the
  // end of the piece it is beside, which leaves it room and a blank. A rule of a pixel
  // runs above each line of a sticky word, as an ai question, so turns read apart. The
  // head of the block the top row is in pins over that row, while it is out of sight.
  // What a conversation is for shows while words are typed too, until a row comes.
  void lay_out_rows(Labels &text, std::span<VP_VIEW::Rect> rects, std::uint32_t &count) {
    _runs_laid.row =
        nullptr; // a row's text or mark may have changed since the frame before
    const Grid grid = this->grid();
    const glm::ivec2 cell(_font->font.cell);
    const std::size_t shown = rows_from_first(grid);
    const auto fix = fix_at(grid);
    lay_out_blocks(rects, count, grid, shown);
    const std::optional<std::size_t> pinned =
        shown > 1 ? pinned_piece() : std::optional<std::size_t>();
    for (std::size_t row = pinned ? 1 : 0; row < shown; ++row) {
      const Piece &piece = _rows.pieces[_rows.scroll.first() + row];
      const Shown &kept = _rows.scrollback[piece.row - _rows.dropped];
      const auto from_bottom = static_cast<std::int32_t>(shown - row) * cell.y;
      const glm::ivec2 at{grid.left + static_cast<std::int32_t>(piece.indent) * cell.x,
                          grid.bottom - from_bottom};
      if (const auto selection = select(piece, kept, at, cell))
        rects[count++] = *selection;
      lay_out_guides(rects, count, kept, piece, glm::ivec2(grid.left, at.y), cell);
      const bool beside = fix && fix->second.offset.y == at.y;
      const auto room = (fix ? fix->second.offset.x - at.x : 0) / cell.x - 1;
      lay_out_row(text,
                  kept,
                  piece,
                  at,
                  cell,
                  beside ? static_cast<std::size_t>(std::max(room, 0))
                         : std::string_view::npos);
      if (const auto dot = dot_of(kept, piece, at, cell))
        rects[count++] = *dot;
      if (const auto rule = head_rule(kept, piece, at, cell, grid))
        rects[count++] = *rule;
      // Only while the terminal has the keys, as a press without them takes them and
      // opens nothing: a path underlined then would read as one the press follows.
      if (_hovered && focused() && _hovered->row == piece.row)
        if (const auto under = underline(piece, _hovered->reference, at, cell))
          rects[count++] = *under;
      const std::size_t column = _rows.anchor.column;
      if (_rows.marked && _rows.anchor == _rows.end && _rows.anchor.row == piece.row &&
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
    if (pinned)
      lay_out_pinned(text, rects, count, grid, *pinned, shown);
    if (!fix)
      return;
    const VP_VIEW::Rect &label = fix->second;
    text.add({.offset = label.offset,
              .extent = label.extent,
              .role = VP_VIEW::role("highlight")},
             _sticky.front());
    text.append(" ");
    text.append(_fix_word);
    if (_hovered && focused() && _hovered->reference.kind == Points::fix)
      rects[count++] = {.offset =
                            label.offset +
                            glm::ivec2(0, cell.y - static_cast<std::int32_t>(rule_width)),
                        .extent = {label.extent.x, rule_width},
                        .role = VP_VIEW::role("accent")};
  }

  // The piece heading the block the top row shown is in, the line typed whose answer
  // fills the rows or the node's name over what it printed, while it scrolled out above,
  // so a long answer still says what it answers, as Warp pins a block's command; none
  // while it shows, or where the top row starts a block, past a blank row parting them.
  std::optional<std::size_t> pinned_piece() const {
    const std::size_t first = _rows.scroll.first();
    if (first >= _rows.pieces.size())
      return std::nullopt;
    for (std::size_t row = _rows.pieces[first].row - _rows.dropped + 1; row-- > 0;) {
      const Shown &each = _rows.scrollback[row];
      if (each.block == Block::gap)
        return std::nullopt;
      if ((each.look == Look::typed && each.lead > 0) || each.look == Look::speaker) {
        const std::size_t piece = piece_of({row + _rows.dropped, 0});
        return piece < first ? std::optional(piece) : std::nullopt;
      }
    }
    return std::nullopt;
  }

  // The pinned piece over the top row, on the ground, a rule of a pixel under it, clear
  // of its block's rail.
  void lay_out_pinned(Labels &text,
                      std::span<VP_VIEW::Rect> rects,
                      std::uint32_t &count,
                      const Grid &grid,
                      std::size_t pinned,
                      std::size_t shown) const {
    const glm::ivec2 cell(_font->font.cell);
    const Piece &piece = _rows.pieces[pinned];
    const std::int32_t top = grid.bottom - static_cast<std::int32_t>(shown) * cell.y;
    const std::int32_t left = grid.left - pad_cells * cell.x;
    const auto width =
        static_cast<std::uint32_t>((grid.columns + 2 * pad_cells) * cell.x);
    rects[count++] = {.offset = {left, top},
                      .extent = {width, static_cast<std::uint32_t>(cell.y)},
                      .role = VP_VIEW::role("background")};
    rects[count++] = {
        .offset = {left, top + cell.y - static_cast<std::int32_t>(rule_width)},
        .extent = {width, rule_width},
        .role = VP_VIEW::role("border")};
    lay_out_row(text,
                _rows.scrollback[piece.row - _rows.dropped],
                piece,
                {grid.left + static_cast<std::int32_t>(piece.indent) * cell.x, top},
                cell);
  }

  // Whether dots run behind the folder on the row above the line typed, which holds
  // nothing typed, in the color of a node's rows: while one this tab waits for works.
  bool dots_run() const {
    return head_row() > 0 && !_rows.waited.empty() &&
           _rows.waited_from.size() == _rows.waited.size() &&
           _rows.waited_used.size() == _rows.waited.size();
  }

  // Beside the dots, how long the node has been waited for, as 14 s, 2 min 5 s or 1 h 3
  // min, from its first second, so a long turn shows it still goes on, and what it wrote
  // so far where its node says, as 2.1k tokens: the speaker's, else the first waited
  // for's; none before its first second. The rows keep their room for what it prints.
  // Written into the buffer given, so a frame allocates nothing for it (CPP10).
  std::string_view waited_words(std::array<char, waited_most> &written) const {
    if (!dots_run())
      return {};
    const auto held = std::ranges::find(_rows.waited, _rows.speaker);
    const auto index = static_cast<std::size_t>(
        held == _rows.waited.end() ? 0 : held - _rows.waited.begin());
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(
                             std::chrono::steady_clock::now() - _rows.waited_from[index])
                             .count();
    if (seconds < 1)
      return {};
    auto end = seconds < 60
                   ? std::format_to_n(written.data(), written.size(), "{} s", seconds).out
               : seconds < 3600 ? std::format_to_n(written.data(),
                                                   written.size(),
                                                   "{} min {} s",
                                                   seconds / 60,
                                                   seconds % 60)
                                      .out
                                : std::format_to_n(written.data(),
                                                   written.size(),
                                                   "{} h {} min",
                                                   seconds / 3600,
                                                   seconds / 60 % 60)
                                      .out;
    if (const std::string &used = _rows.waited_used[index]; !used.empty())
      end = std::format_to_n(
                end, written.data() + written.size() - end, ", {} {}", used, used_unit)
                .out;
    return {written.data(), static_cast<std::size_t>(end - written.data())};
  }

  // Each block, the rows between two blank rows parting them, as a line typed and what it
  // answered, with a rail down its left in its owner's color, the person's, a node's or
  // vulpen's, a pad's width from the text, as a quote's bar; inside it, each run of a
  // problem's rows washed in its level's color. Cut where the rows shown cut it.
  void lay_out_blocks(std::span<VP_VIEW::Rect> rects,
                      std::uint32_t &count,
                      const Grid &grid,
                      std::size_t shown) const {
    if (_finder)
      return;
    const glm::ivec2 cell(_font->font.cell);
    const auto kept = [&](std::size_t row) -> const Shown & {
      return _rows
          .scrollback[_rows.pieces[_rows.scroll.first() + row].row - _rows.dropped];
    };
    const auto gap = [&](std::size_t row) { return kept(row).block == Block::gap; };
    const auto owner = [&](std::size_t row) {
      return owners[static_cast<std::size_t>(kept(row).block)];
    };
    const auto y_of = [&](std::size_t row) {
      return grid.bottom - static_cast<std::int32_t>(shown - row) * cell.y;
    };
    const std::int32_t rail = std::max(rail_least, cell.x / rail_share);
    const std::int32_t left = grid.left - pad_cells * cell.x;
    const std::int32_t right = grid.left + (grid.columns + pad_cells) * cell.x;
    const auto bar =
        [&](glm::ivec2 at, glm::ivec2 size, std::uint32_t role, float clear) {
          if (size.x > 0 && size.y > 0)
            rects[count++] = {
                .offset = at, .extent = glm::uvec2(size), .role = role, .clear = clear};
        };
    // What a step printed, as the rows of a command claude ran, on the inset ground from
    // the blank past its bar to the rows' right, a block set in under the step's words,
    // as a block of code, the dot and the bar left on the ground around it.
    for (std::size_t row = 0; row < shown;) {
      std::size_t end = row;
      std::int32_t inner = right;
      while (end < shown && kept(end).look == Look::result) {
        const Piece &piece = _rows.pieces[_rows.scroll.first() + end];
        const std::size_t column = piece.indent + kept(end).lead - result_kept.size() + 1;
        if (piece.bytes.from == 0)
          inner = std::min(inner, grid.left + static_cast<std::int32_t>(column) * cell.x);
        ++end;
      }
      if (end > row)
        bar({inner, y_of(row)},
            {right - inner, y_of(end) - y_of(row)},
            VP_VIEW::role("inset"),
            0.0f);
      row = std::max(end, row + 1);
    }
    for (std::size_t row = 0; row < shown;) {
      if (gap(row)) {
        ++row;
        continue;
      }
      std::size_t end = row + 1;
      while (end < shown && !gap(end) && owner(end) == owner(row))
        ++end;
      for (std::size_t from = row; from < end;) {
        std::size_t to = from + 1;
        while (to < end && kept(to).problem == kept(from).problem &&
               kept(to).role == kept(from).role)
          ++to;
        if (kept(from).problem)
          bar({left, y_of(from)},
              {right - left, y_of(to) - y_of(from)},
              kept(from).role,
              wash_clear);
        from = to;
      }
      bar({left - rail, y_of(row)},
          {rail, y_of(end) - y_of(row)},
          owner_roles[static_cast<std::size_t>(owner(row))],
          rail_clear);
      row = end;
    }
  }

  // A row's runs of color, each as much of it as a piece shows, up to the most cells
  // given it.
  void lay_out_row(Labels &text,
                   const Shown &row,
                   const Piece &piece,
                   glm::ivec2 at,
                   glm::ivec2 cell,
                   std::size_t most = std::string_view::npos) const {
    // A row's pieces are laid out one after the other, so its runs are worked out once
    // for them all, not once a piece (F-303).
    if (_runs_laid.row != &row) {
      _runs_laid.row = &row;
      _runs_laid.made = runs_of(row, _ids, _command_words, _runs_laid.runs);
    }
    const Tints &runs = _runs_laid.runs;
    const std::size_t made = _runs_laid.made;
    const std::size_t first = piece.bytes.from;
    const std::size_t past =
        std::min(shown_end(piece),
                 most == std::string_view::npos ? std::string_view::npos : first + most);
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
    if (piece.cut && past == piece.bytes.to)
      text.add(
          {.offset = at + glm::ivec2(static_cast<std::int32_t>(past - first) * cell.x, 0),
           .extent =
               glm::uvec2(static_cast<std::uint32_t>(step_cut.size()) * cell.x, cell.y),
           .role = VP_VIEW::role("muted")},
          step_cut);
  }

  // A step's dot, a square in the middle of the cell its * keeps, in the accent, or an
  // item's bullet over its -, in the row's role, in the piece showing it; a row of what a
  // step printed, a bar down the middle of the cell its | keeps, as tall as the cell, so
  // the bars of its rows join under the step's dot, in the accent too.
  static std::optional<VP_VIEW::Rect>
  dot_of(const Shown &row, const Piece &piece, glm::ivec2 at, glm::ivec2 cell) {
    if (row.look != Look::step && row.look != Look::result && !row.item)
      return std::nullopt;
    const std::size_t byte = row.item                   ? row.hang - item_mark.size()
                             : row.look == Look::result ? row.lead - result_kept.size()
                                                        : row.lead - step_kept.size();
    if (byte < piece.bytes.from || byte >= piece.bytes.to)
      return std::nullopt;
    const std::int32_t side = std::max(dot_least, cell.x / dot_share);
    if (row.look == Look::result) {
      const std::int32_t width = std::max(1, side / bar_share);
      return VP_VIEW::Rect{
          .offset = at + glm::ivec2(static_cast<std::int32_t>(byte - piece.bytes.from) *
                                            cell.x +
                                        (cell.x - width) / 2,
                                    0),
          .extent = glm::uvec2(static_cast<std::uint32_t>(width),
                               static_cast<std::uint32_t>(cell.y)),
          .role = VP_VIEW::role("accent")};
    }
    return VP_VIEW::Rect{
        .offset =
            at + glm::ivec2(static_cast<std::int32_t>(byte - piece.bytes.from) * cell.x +
                                (cell.x - side) / 2,
                            (cell.y - side) / 2),
        .extent = glm::uvec2(static_cast<std::uint32_t>(side)),
        .role = row.item ? row.role : VP_VIEW::role("accent")};
  }

  // A rule after the head of a group of help, as -- param ---- heads a section, from a
  // blank past its words to the rows' right, through the middle of its row, so the groups
  // read apart.
  static std::optional<VP_VIEW::Rect> head_rule(const Shown &row,
                                                const Piece &piece,
                                                glm::ivec2 at,
                                                glm::ivec2 cell,
                                                const Grid &grid) {
    if (row.look != Look::help || row.text.empty() || row.lead < row.text.size() ||
        piece.bytes.from > 0)
      return std::nullopt;
    const std::int32_t from =
        at.x + static_cast<std::int32_t>(row.text.size() + 1) * cell.x;
    const std::int32_t to = grid.left + grid.columns * cell.x;
    if (from >= to)
      return std::nullopt;
    return VP_VIEW::Rect{.offset = {from, at.y + cell.y / 2},
                         .extent = {static_cast<std::uint32_t>(to - from), rule_width},
                         .role = VP_VIEW::role("muted")};
  }

  // The end of the bytes a piece shows: the blank a wrap ends it with past the area's
  // edge shows nothing, nor behind it a selection.
  std::size_t shown_end(const Piece &piece) const {
    const std::size_t room =
        _rows.wrapped_to > piece.indent ? _rows.wrapped_to - piece.indent : 1;
    return std::min(piece.bytes.to, piece.bytes.from + room);
  }

  // Behind what is selected of a piece shown.
  std::optional<VP_VIEW::Rect>
  select(const Piece &piece, const Shown &shown, glm::ivec2 at, glm::ivec2 cell) const {
    const auto [from, to] = std::minmax(_rows.anchor, _rows.end);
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
        .role = VP_VIEW::role("selection")};
  }

  // Behind what is selected of the line typed, as much of it as shows.
  std::optional<VP_VIEW::Rect>
  line_selected(std::int32_t room, glm::ivec2 cell, std::int32_t line) const {
    if (!_field.from)
      return std::nullopt;
    const auto [from, to] = std::minmax(*_field.from, _field.caret);
    const std::size_t first = std::max(from, _field.first);
    const std::size_t end = std::min(to, _field.first + static_cast<std::size_t>(room));
    if (first >= end)
      return std::nullopt;
    return VP_VIEW::Rect{
        .offset = {_line_left + static_cast<std::int32_t>(first - _field.first) * cell.x,
                   line},
        .extent = glm::uvec2(static_cast<std::uint32_t>(end - first) * cell.x, cell.y),
        .role = VP_VIEW::role("selection")};
  }

  // The boundary between characters of the line typed nearest a place across, as a press
  // puts the editor's caret.
  std::size_t column_at(float x) const {
    if (_font->font.cell.x == 0)
      return _field.caret;
    const float cells = std::round((x - static_cast<float>(_line_left)) /
                                   static_cast<float>(_font->font.cell.x));
    const auto past = static_cast<std::size_t>(std::max(cells, 0.0f));
    return std::min(_field.first + past, _field.line.size());
  }

  // A press on the line typed puts the caret where it was, and a drag from there selects
  // in the line; the second press in a row selects the word pressed, and any more its
  // row, so one row of a line of several is taken alone.
  void press_line(std::uint32_t presses) {
    const std::size_t at = place_at();
    // With shift held, from the caret, or from where the selection started.
    const std::size_t start =
        _shift_held && presses < 2 ? _field.from.value_or(_field.caret) : at;
    _field.from = start == at ? std::nullopt : std::optional(start);
    _field.caret = at;
    _line_pressed = start;
    if (presses < 2)
      return;
    _line_pressed.reset();
    const auto [from, to] =
        presses == 2 ? word_at(_field.line, at) : row_around(_field.line, at);
    if (from != to)
      _field.from = from;
    _field.caret = to;
    past_head();
  }

  void drag_line() {
    _field.caret = place_at();
    _field.from =
        *_line_pressed == _field.caret ? std::nullopt : std::optional(*_line_pressed);
  }

  // Where in the line typed a press puts the caret: in a find bar's row, or the field's.
  std::size_t place_at() const {
    return _finder ? column_at(_pointer.x) : caret_at(_pointer);
  }

  // The line typed as the field wraps it now, past the prompt, or under the head row.
  void rewrap() {
    const std::int32_t columns =
        grid_columns() - static_cast<std::int32_t>(typed_column());
    wrap(_field.line,
         static_cast<std::size_t>(std::max(columns, 1)),
         _field.wrapped,
         hang(_field.line));
  }

  std::int32_t grid_columns() const {
    const glm::ivec2 size(_area->extent);
    const glm::ivec2 cell(_font->font.cell);
    return cell.x == 0 ? 0 : (size.x - 2 * side()) / cell.x;
  }

  // The room left and right of the text: the scroll's strip and a margin, and but in a
  // finder, a block's border and the fill's blanks inside it.
  std::int32_t side() const {
    const auto cell = static_cast<std::int32_t>(_font->font.cell.x);
    return Scroll::width + margin + (_finder ? 0 : (edge_cells + pad_cells) * cell);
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

  // The rows the field shows: as many as the rule was dragged to leave it, the line typed
  // scrolling in them; else as many as the line wraps to, up to a third of the area's.
  std::int32_t field_rows() const {
    const auto cell = static_cast<std::int32_t>(_font->font.cell.y);
    if (cell <= 0)
      return 1;
    const std::int32_t third =
        std::max(static_cast<std::int32_t>(_area->extent.y) / cell / grow_share, 1);
    const auto wrapped = static_cast<std::int32_t>(
        std::min<std::size_t>(_field.wrapped.size(), rows_most));
    return std::clamp(_set_rows ? static_cast<std::int32_t>(
                                      std::min<std::size_t>(*_set_rows, rows_most))
                                : std::min(wrapped, third),
                      1,
                      std::max(field_most() - head_row(), 1));
  }

  // The field's rows, down whose right edge its bar runs.
  VP_VIEW::Rect field_area(const Grid &grid) const {
    return {
        .offset = {_area->offset.x, grid.typed},
        .extent = {_area->extent.x,
                   static_cast<std::uint32_t>(
                       field_rows() * static_cast<std::int32_t>(_font->font.cell.y))}};
  }

  // The field's row the caret is on, and its column there.
  std::pair<std::size_t, std::size_t> caret_place() const {
    for (std::size_t row = 0; row < _field.wrapped.size(); ++row) {
      const Wrapped &each = _field.wrapped[row];
      if (_field.caret >= each.from &&
          (_field.caret < each.to || (_field.caret == each.to && each.ends)))
        return {row, _field.caret - each.from};
    }
    return {0, 0};
  }

  // The place in the line typed nearest a point on the field: on the row the point is
  // on, or the nearest, the boundary between characters closest to it, as a press puts
  // the editor's caret.
  std::size_t caret_at(glm::vec2 at) const {
    const glm::vec2 cell(_font->font.cell);
    if (cell.x <= 0.0f || cell.y <= 0.0f || _field.wrapped.empty())
      return _field.caret;
    const float down = std::floor((at.y - static_cast<float>(grid().typed)) / cell.y);
    const std::size_t row =
        std::min(_field.scroll.first() + static_cast<std::size_t>(std::max(down, 0.0f)),
                 _field.wrapped.size() - 1);
    const float across = std::round((at.x - static_cast<float>(_line_left)) / cell.x);
    const Wrapped &each = _field.wrapped[row];
    // Within the line as it is: a line brought since the field last wrapped, in the frame
    // of a press, is wrapped only at the next lay_out.
    return character_start(
        _field.line,
        std::min({each.from + static_cast<std::size_t>(std::max(across, 0.0f)),
                  last_place(each),
                  _field.line.size()}));
  }

  // Up and down move the caret a row of the field, to the column nearest the one it was
  // at; whether there was a row to go to, as past the first and the last they recall the
  // lines sent. At the terminal and in a search they always recall.
  bool step_row(bool up) {
    if (!_window || _finder || _field.finding)
      return false;
    rewrap();
    const auto [row, column] = caret_place();
    if (up ? row == 0 : row + 1 >= _field.wrapped.size())
      return false;
    const Wrapped &to = _field.wrapped[up ? row - 1 : row + 1];
    _field.caret =
        character_start(_field.line, std::min(to.from + column, last_place(to)));
    return true;
  }

  // The field: the prompt at its top, then the line typed as it wraps, each row under the
  // first's words, or in a window the folder alone on its first row and the rows under
  // it, the first led by the > and the head hanging before it, as ai >, as many as show
  // from the field's first, which follows the caret as it moves, and as a drag of the
  // rule above leaves the field another height; behind them what is
  // selected, and down its right edge a bar while rows do not show. The caret, while its
  // row shows.
  std::optional<VP_VIEW::Rect> lay_out_field(Labels &text,
                                             std::span<VP_VIEW::Rect> rects,
                                             std::uint32_t &count,
                                             const Grid &grid) {
    const glm::ivec2 cell(_font->font.cell);
    const std::string_view start = shown_prompt();
    const std::size_t head = hang(_field.line);
    const bool headed = head_row() > 0;
    _line_left = grid.left + static_cast<std::int32_t>(typed_column()) * cell.x;
    if (!headed)
      lay_out_prompt(text, start, {grid.left, grid.line}, cell);
    const auto shown = static_cast<std::size_t>(field_rows());
    _field.scroll.fit(_field.wrapped.size(),
                      shown,
                      _field.wrapped.size() - std::min(shown, _field.wrapped.size()));
    const auto [row, column] = caret_place();
    const Field::Followed now{_field.caret, _field.line.size(), shown};
    if (std::exchange(_field.followed, now) != now)
      _field.scroll.show(row);
    const std::size_t first = _field.scroll.first();
    if (headed && first == 0) {
      lay_out_prompt(text, prompt_end, {grid.left, grid.typed}, cell);
      add_words(text,
                std::string_view(_field.line).substr(0, head),
                {grid.left - static_cast<std::int32_t>(head) * cell.x, grid.typed},
                cell,
                sticky_role);
    }
    for (std::size_t at = first; at < std::min(_field.wrapped.size(), first + shown);
         ++at) {
      const glm::ivec2 place{_line_left,
                             grid.typed + static_cast<std::int32_t>(at - first) * cell.y};
      lay_out_wrapped(text, _field.wrapped[at], place, cell);
      if (const auto chosen = selected_in(_field.wrapped[at], place, cell))
        rects[count++] = *chosen;
    }
    if (const auto thumb = _field.scroll.thumb(_field.scroll.track(field_area(grid))))
      rects[count++] = *thumb;
    // The ghost after the caret, in the muted grey, as much as the row leaves room for.
    if (const std::string_view rest = ghost();
        !rest.empty() && focused() && row >= first && row < first + shown)
      add_words(
          text,
          rest.substr(
              0,
              static_cast<std::size_t>(std::max(
                  grid.columns - static_cast<std::int32_t>(typed_column() + column), 0))),
          {_line_left + static_cast<std::int32_t>(column) * cell.x,
           grid.typed + static_cast<std::int32_t>(row - first) * cell.y},
          cell,
          VP_VIEW::role("muted"));
    lay_out_head(text, start.size(), grid, cell);
    if (row < first || row >= first + shown)
      return std::nullopt;
    return VP_VIEW::Rect{
        .offset = {_line_left + static_cast<std::int32_t>(column) * cell.x,
                   grid.typed + static_cast<std::int32_t>(row - first) * cell.y},
        .extent = {Caret::width, static_cast<std::uint32_t>(cell.y)},
        .role = VP_VIEW::role("accent")};
  }

  // The words beside what is typed on the field's first row, as HeadRow says: in a window
  // the head row's, which holds nothing typed, its folder and the dots at its left; at
  // its right, or at the right of the first row of the line typed shown where no head row
  // is, past a gap from what is typed, so they never cover it, the settings of the
  // conversation the field talks in, as the agent part sends them, and the plan's use, as
  // type status sent it, only in a conversation's tab, as the plan's use is what ai
  // spends, which a terminal's own tab never does. The prompt's columns, where no head
  // row is.
  void lay_out_head(Labels &text,
                    std::size_t prompt,
                    const Grid &grid,
                    glm::ivec2 cell) const {
    HeadRow head;
    std::array<char, waited_most> written{};
    if (head_row() > 0) {
      head.folder = _named_folder;
      head.dots = dots_run();
      head.lit = dots_shown();
      head.time = waited_words(written);
    } else if (const std::size_t first = _field.scroll.first();
               first < _field.wrapped.size())
      head.fixed = prompt + _field.wrapped[first].to - _field.wrapped[first].from;
    else
      head.fixed = prompt;
    if (const auto chat = _chat_status.find(talks()); chat != _chat_status.end())
      head.take_pairs(chat->second);
    if (talks() > 0)
      head.take_uses(_status_words);
    head.lay_out(text,
                 grid.left,
                 grid.line,
                 static_cast<std::size_t>(std::max(grid.columns, 0)),
                 cell);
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
  // whole as a line to type, as the line shows once sent; a first word no command starts
  // with in the error's red, as fish marks one before it is sent.
  void lay_out_wrapped(Labels &text,
                       const Wrapped &row,
                       glm::ivec2 at,
                       glm::ivec2 cell) const {
    const std::size_t head = sticky_head(_field.line);
    const std::string_view line = _field.line;
    const auto role_at = [&](std::size_t byte) {
      return byte < head                                        ? sticky_role
             : byte >= _unknown.first && byte < _unknown.second ? VP_VIEW::role("error")
             : head > 0                                         ? VP_VIEW::role("text")
                        : VP_VIEW::role("highlight");
    };
    for (std::size_t from = row.from; from < row.to;) {
      std::size_t to = from + 1;
      while (to < row.to && role_at(to) == role_at(from))
        ++to;
      add_words(text,
                line.substr(from, to - from),
                at + glm::ivec2(static_cast<std::int32_t>(from - row.from) * cell.x, 0),
                cell,
                role_at(from));
      from = to;
    }
  }

  // The bytes of the line's first word, past a view it addresses, while no command starts
  // with it; none for a sticky line, whose words go to whom it talks to. Checked once the
  // line changed, so a frame allocates nothing for it (CPP10).
  void mark_unknown(VP::Cook &frame) {
    if (_checked == _field.line)
      return;
    _checked = _field.line;
    _unknown = {};
    if (_finder || _field.finding || sticky_head(_field.line) > 0)
      return;
    std::vector<std::string_view> each = VP::words_in(_field.line);
    if (!each.empty() && each.front().ends_with(':'))
      each.erase(each.begin());
    if (each.empty())
      return;
    const std::vector<VP::Usage> usages = frame.commands().usages();
    if (std::ranges::any_of(usages, [&](const VP::Usage &usage) {
          return VP::words_in(usage.usage).front().starts_with(each.front());
        }))
      return;
    const auto from = static_cast<std::size_t>(each.front().data() - _field.line.data());
    _unknown = {from, from + each.front().size()};
  }

  // The rest of the line find_ghost found for the line typed, while the caret ends it in
  // a window, as fish suggests one; right takes it. None for a line holding nothing, a
  // sticky line, a search or a selection.
  std::string_view ghost() const {
    if (!_window || _finder || _field.finding || _field.from || _field.line.empty() ||
        _field.caret != _field.line.size() || sticky_head(_field.line) > 0 ||
        _ghost_for != _field.line || _ghost.size() <= _field.line.size())
      return {};
    return std::string_view(_ghost).substr(_field.line.size());
  }

  // The newest line sent that starts as the line typed does, of one row, and still fits
  // what is there now, as Tab's words say, so a view close of a view closed since, or a
  // line naming a node gone, is not offered as if it would run. Found once the line
  // changed, as complete answers each word (CPP10).
  void find_ghost(VP::Cook &frame) {
    if (_ghost_for == _field.line)
      return;
    _ghost_for = _field.line;
    _ghost.clear();
    if (!_ghosts || !_window || _field.line.empty() || sticky_head(_field.line) > 0)
      return;
    std::size_t tried = 0;
    for (auto each = _history.rbegin(); each != _history.rend() && tried < ghost_tries;
         ++each)
      if (each->size() > _field.line.size() && each->starts_with(_field.line) &&
          each->find('\n') == std::string::npos) {
        ++tried;
        if (fits_now(frame, *each)) {
          _ghost = *each;
          return;
        }
      }
  }

  // Whether each word of a line past its first is one complete offers at its place, or
  // one at a place complete offers none for, or a placeholder for, as ai's words; a line
  // addressing a view is taken as it is.
  bool fits_now(VP::Cook &frame, std::string_view line) const {
    const std::vector<std::string_view> words = VP::words_in(line);
    if (words.empty() || words.front().ends_with(':'))
      return true;
    for (std::size_t at = 1; at < words.size(); ++at) {
      const std::string_view before =
          line.substr(0, static_cast<std::size_t>(words[at].data() - line.data()));
      const std::string answer = frame.commands().send_typed(
          address(std::format("complete {}{}", untagged(before), words[at])), _folder);
      const std::vector<std::string_view> offered = lines_of(answer);
      const std::string_view typed = VP::unquoted(words[at]);
      if (!offered.empty() && std::ranges::none_of(offered, [&](std::string_view word) {
            word = VP::unquoted(word);
            return placeholder(word) || word == typed ||
                   (word.starts_with(typed) && word.size() == typed.size() + 1 &&
                    (word.back() == '/' || word.back() == word_equals));
          }))
        return false;
    }
    return true;
  }

  // Behind what is selected of a row of the field.
  std::optional<VP_VIEW::Rect>
  selected_in(const Wrapped &row, glm::ivec2 at, glm::ivec2 cell) const {
    if (!_field.from)
      return std::nullopt;
    const auto [from, to] = std::minmax(*_field.from, _field.caret);
    const std::size_t first = std::max(from, row.from);
    const std::size_t end = std::min(to, row.to);
    if (first >= end)
      return std::nullopt;
    return VP_VIEW::Rect{
        .offset =
            at + glm::ivec2(static_cast<std::int32_t>(first - row.from) * cell.x, 0),
        .extent = glm::uvec2(static_cast<std::uint32_t>(end - first) * cell.x, cell.y),
        .role = VP_VIEW::role("selection")};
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
    _field.first = _field.caret < columns ? 0 : _field.caret - columns + 1;
    const std::int32_t typed = left + static_cast<std::int32_t>(start.size()) * cell.x;
    _line_left = typed;
    lay_out_prompt(text, start, {left, line}, cell);
    add_words(text,
              std::string_view(_field.line).substr(_field.first, columns),
              {typed, line},
              cell,
              VP_VIEW::role("text"));
    const auto caret = static_cast<std::int32_t>(_field.caret - _field.first);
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
      if (_field.line.find_first_not_of(' ') == std::string::npos)
        return true;
      if (_finder)
        _answer = frame.commands().send(
            std::format("{}: {} {}", _own_view, _finds, _field.line));
      else
        find_above();
    } else if (key == "escape") {
      if (_finder) {
        _open = false;
        frame.commands().send(std::format("{}: focus {}", _own_view, _host));
      } else {
        _field.finding = false;
        _field.words = std::exchange(_field.line, std::exchange(_field.set_aside, {}));
        _field.caret = _field.line.size();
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
    const std::size_t rows = _rows.scrollback.size();
    if (rows == 0)
      return;
    if (_field.found &&
        _field.found->row < _rows.dropped) // dropped with the oldest rows since
      _field.found.reset();
    const std::size_t start = _field.found ? _field.found->row - _rows.dropped : rows;
    for (std::size_t step = 0; step <= rows; ++step) {
      const std::size_t index = (start + 2 * rows - step - (_field.found ? 0 : 1)) % rows;
      const std::string &text = _rows.scrollback[index].text;
      const bool first = step == 0 && _field.found;
      const std::size_t at =
          first ? (_field.found->column == 0
                       ? std::string::npos
                       : text.rfind(_field.line, _field.found->column - 1))
                : text.rfind(_field.line);
      if (at == std::string::npos ||
          (step == rows && _field.found && at < _field.found->column))
        continue;
      _field.found = Mark{_rows.dropped + index, at};
      _rows.anchor = *_field.found;
      _rows.end = {_field.found->row, at + _field.line.size()};
      reveal(piece_of(*_field.found));
      return;
    }
  }

  // As far as it must, so the piece shows: a row above comes to the top, where its
  // block's head pins over it once that head is out of sight, so then a row further,
  // under the head, where two rows show.
  void reveal(std::size_t piece) {
    _rows.scroll.show(piece);
    if (_rows.scroll.first() == piece && rows_shown(grid()) > 1 && pinned_piece())
      _rows.scroll.move(-1.0f);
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
    if (const auto past = start + static_cast<std::int32_t>(_field.line.size()) + 2;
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
      help(call,
           _apart_view.empty() || !call.view(_apart_view) ? std::string_view(_apart)
                                                          : std::string_view());
    else if (call.is(_complete))
      complete(call);
    else if (call.is(_clear))
      call.reply(clear_screen);
    else if (call.is(_wait)) {
      if (const VP::View *const view = call.view(_own_view))
        for (VP_VIEW::Terminal *const terminal : *_terminals)
          terminal->wait_for(*view, call.arguments());
      call.reply(waits_answer(call.arguments()));
    } else if (call.is(_asks)) {
      for (VP_VIEW::Terminal *const terminal : *_terminals)
        terminal->asks_for(call.arguments());
      call.reply(asks_answer(call.arguments()));
    } else if (call.is(_status)) {
      show_status(call);
    } else if (call.is(_end)) {
      end_chat(call);
    } else if (call.is(_name_chat)) {
      name_chat(call);
    } else if (call.is(_changed)) {
      show_changed(call);
    } else if (call.is(_new)) {
      const auto view_of = [&](std::string_view name) { return call.view(name); };
      add_beside(call, target(view_of, call.commands().current()).name());
    } else if (call.is(_link)) {
      link(call);
    } else if (call.is(_unlink)) {
      unlink(call);
    } else if (call.is(_type) || call.is(_begin) || call.is(_list)) {
      const auto view_of = [&](std::string_view name) { return call.view(name); };
      const std::size_t chat = chat_begun(line_of(call.arguments()));
      VP_VIEW::Terminal *const terminal =
          call.is(_type) || chat == 0 ? &target(view_of, call.commands().current())
                                      : chat_target(call, view_of, chat);
      if (!terminal)
        return call.reply(std::format("no terminal shows #{}, as its desk left its "
                                      "terminal out",
                                      chat));
      terminal->type(call,
                     call.is(_type)    ? Way::run
                     : call.is(_begin) ? Way::begin
                                       : Way::list);
    }
  }

  // Where a begun line of a conversation goes: into the desk of the view the line is for,
  // the one it began in, whichever shows, as its tab never leaves that desk. There to the
  // terminal holding its tab, brought forward where the person looks at that desk and
  // typed in another, so they go on there rather than in a tab that hid; else to the
  // desk's terminal, which holds it from now; null while the desk left that out. A
  // terminal of another desk holding it, as a run before tabs kept to their desks left
  // one, lets it go. Each is named in its chats param by a line of this one, as a command
  // has one owner. Each terminal's params are read in the view as the lines so far left
  // it, so a second line in a frame finds what the first sent, before the terminals bind
  // again.
  template <class Find>
  VP_VIEW::Terminal *
  chat_target(VP::Call &call, const Find &view_of, std::size_t chat) const {
    const std::string desk = view_about(call);
    VP_VIEW::Terminal *const here = terminal_for(view_of, desk);
    const VP::View *const view = call.view(_own_view);
    if (!here || !view)
      return here;
    const auto holding =
        std::ranges::find_if(*_terminals, [&](const VP_VIEW::Terminal *each) {
          return lists(each->chats_in(*view), chat) &&
                 desk_holds(view_of, each->project(), desk);
        });
    VP_VIEW::Terminal *const holder = holding != _terminals->end() ? *holding : here;
    for (VP_VIEW::Terminal *const each : *_terminals) {
      // Read again for each: a line sent replaced the view.
      std::vector<std::size_t> held = held_by(*call.view(_own_view), *each);
      const bool holds = std::ranges::find(held, chat) != held.end();
      if (holds == (each == holder))
        continue;
      if (holds)
        std::erase(held, chat);
      else
        held.push_back(chat);
      call.commands().send(chats_line(each->name(), held));
    }
    if (holder != here &&
        desk_holds(view_of, holder->project(), call.commands().current()))
      bring_forward(call, *holder);
    return holder;
  }

  // The terminal holding the tab of a conversation a line typed in another named, as
  // ai #3: it takes the keys, so the next words go where that tab shows, and the panel
  // holding it shows where it hid, as panel show gives it its room again, one maximized
  // beside it having left it none; the tab stays where it is.
  void bring_forward(VP::Call &call, const VP_VIEW::Terminal &terminal) const {
    const std::vector<VP::Usage> usages = call.commands().usages();
    const auto offers = [&](std::string_view command) {
      return std::ranges::any_of(usages, [&](const VP::Usage &usage) {
        return usage.usage.starts_with(command);
      });
    };
    const VP_VIEW::Rect area = terminal.drawn().area;
    if ((area.extent.x == 0 || area.extent.y == 0) && offers(panel_show))
      call.commands().send(
          std::format("{}: {} {}", _own_view, panel_show, terminal.name()));
    if (offers(focus_command))
      call.commands().send(
          std::format("{}: {} {}", _own_view, focus_command, terminal.name()));
  }

  // cli new: the docking seating a terminal splits its panel beside itself, by the line a
  // drag of it there sends, as a panel's seat has one owner (A01); refused, naming why,
  // where no docking seats one. A panel holds a node its view's manifest lists, which a
  // component's terminal is inside, so that node is named, copied before the line binds
  // the terminals anew.
  void add_beside(VP::Call &call, std::string_view terminal) const {
    const std::vector<VP::Usage> usages = call.commands().usages();
    if (std::ranges::none_of(usages, [](const VP::Usage &usage) {
          return usage.usage.starts_with(panel_move);
        }))
      throw std::runtime_error(std::format(
          "no panel seats {}, so none comes beside it: cli new adds a terminal where a "
          "docking seats them, as in the ide",
          terminal));
    const VP::View *const view = call.view(_own_view);
    std::string held(terminal);
    while (view && held.find('.') != std::string::npos &&
           std::ranges::find(view->nodes, held, &VP::Node::name) == view->nodes.end())
      held.erase(held.rfind('.'));
    call.commands().send(
        std::format("{}: {} {} {} {}", _own_view, panel_move, held, held, new_side));
    call.reply(std::format("added a terminal at the {} of {}", new_side, held));
  }

  // The terminal a line's word names by its node; with no word, the one the line was
  // typed in.
  std::string terminal_named(VP::Call &call, std::string_view word) {
    const auto view_of = [&](std::string_view name) { return call.view(name); };
    if (word.empty())
      return target(view_of, call.commands().current()).name();
    if (std::ranges::none_of(*_terminals, [&](const VP_VIEW::Terminal *each) {
          return each->name() == word;
        }))
      throw std::runtime_error(
          std::format("{} is no terminal: cli link takes one's node", word));
    return std::string(word);
  }

  // cli link: the graph's param names the terminal, whose place comes from that graph,
  // wired anew where another gave it. What either was linked with before lets go, so a
  // terminal named in two graphs' params never is, and each line is one of this one's, so
  // undo takes the link back whole.
  void link(VP::Call &call) {
    const std::span<const std::string_view> words = call.arguments();
    if (words.size() > 2)
      throw std::runtime_error("cli link takes a terminal and a graph, no more");
    const std::string terminal =
        terminal_named(call, words.empty() ? std::string_view() : words.front());
    const auto view = [&]() -> const VP::View & { return *call.view(_own_view); };
    const VP::Connection *const place = connection_into(view(), terminal, place_port);
    const std::string gives = place ? place->from.node : std::string(); // copied too
    const std::string graph = words.size() > 1 ? std::string(words[1]) : gives;
    if (!connection_from(view(), graph, graphs_port))
      throw std::runtime_error(
          graph.empty()
              ? std::format("{} runs the lines of no graph: cli link takes one's "
                            "node after the terminal's",
                            said_node(terminal))
              : std::format("{} is no graph: cli link takes one's node after "
                            "the terminal's",
                            graph));
    const std::string desk(held_param(view(), graph, project_param));
    if (desk != held_param(view(), terminal, project_param))
      throw std::runtime_error(std::format(
          "{} is in another desk than {}, and a link stays in one", graph, terminal));
    std::string let_go;
    for (const std::string &other : graphs_linked(view(), terminal, desk, graph)) {
      call.commands().send(param_line(other, linked_param, {}));
      let_go.append(let_go.empty() ? "; " : ", ").append(said_node(other));
    }
    if (gives != graph)
      wire_place(call, terminal, graph);
    call.commands().send(param_line(graph, linked_param, tab_key(terminal)));
    call.reply(std::format("linked {} and {}{}{}",
                           said_node(terminal),
                           said_node(graph),
                           let_go,
                           let_go.empty() ? "" : " let go"));
  }

  // The graphs of a desk but the one given whose linked params name a terminal.
  static std::vector<std::string> graphs_linked(const VP::View &view,
                                                std::string_view terminal,
                                                std::string_view desk,
                                                std::string_view but) {
    std::vector<std::string> graphs;
    for (const VP::Connection &connection : view.connections)
      if (const std::string &graph = connection.from.node;
          connection.from.port == graphs_port && graph != but &&
          held_param(view, graph, project_param) == desk &&
          held_param(view, graph, linked_param) == tab_key(terminal))
        graphs.push_back(graph);
    return graphs;
  }

  // The terminal's place from another graph than the one that gave it, whose other
  // readers stay.
  void wire_place(VP::Call &call, const std::string &terminal, const std::string &graph) {
    const auto send = [&](const std::string &line) {
      call.commands().send(std::format("{}: {}", _own_view, line));
    };
    if (const VP::Connection *const place =
            connection_into(*call.view(_own_view), terminal, place_port)) {
      const VP::Connection was = *place; // copied: a line replaces the view
      send(std::format("disconnect {}", was.name));
      std::string line =
          std::format("connect {} {}.{}", was.name, was.from.node, was.from.port);
      for (const VP::Endpoint &to : was.to)
        if (to.node != terminal)
          line += std::format(" {}.{}", to.node, to.port);
      if (was.to.size() > 1)
        send(line);
    }
    send(std::format("connect {}.{} {}.{}", graph, place_port, terminal, place_port));
  }

  // cli unlink: the terminal takes the folder it shows as its own, so its prompt stays.
  void unlink(VP::Call &call) {
    const auto view_of = [&](std::string_view name) { return call.view(name); };
    const std::string graph = call.arguments().empty()
                                  ? target(view_of, call.commands().current()).graph()
                                  : std::string(call.arguments().front());
    const std::string linked(held_param(*call.view(_own_view), graph, linked_param));
    if (linked.empty())
      throw std::runtime_error(
          graph.empty() ? std::string("this terminal runs the lines of no graph, so none "
                                      "is linked with it")
                        : std::format("{} is linked with no terminal", graph));
    for (VP_VIEW::Terminal *const each : *_terminals)
      if (auto *const own = dynamic_cast<CommandLine *>(each);
          own && own->_graph == graph && own->linked())
        if (const std::string folder = own->_place->folder;
            !folder.empty() &&
            prompt_folder(own->_own_folder, own->_at, view_of) != folder)
          call.commands().send(param_line(own->_name, prompt_param, VP::quoted(folder)));
    call.commands().send(param_line(graph, linked_param, {}));
    call.reply(std::format("unlinked {} and {}", said_node(linked), said_node(graph)));
  }

  // type name: the name a conversation's tab reads after its number, in every terminal,
  // as any may hold its tab or come to; the mark alone takes it away. A node sends it
  // again as it beats, as a terminal made anew holds none, so one unchanged names no tab
  // anew.
  void name_chat(VP::Call &call) {
    const std::span<const std::string_view> words = call.arguments();
    const std::size_t chat =
        words[0].starts_with(conversation_mark) ? number_in(words[0].substr(1)) : 0;
    if (chat == 0)
      throw std::runtime_error(std::format(
          "{} names no conversation; type name takes one's mark first, as #3", words[0]));
    const std::string name = line_of(words.subspan(1));
    for (VP_VIEW::Terminal *const terminal : *_terminals)
      if (auto *const each = dynamic_cast<CommandLine *>(terminal)) {
        const auto held = each->_chat_names.find(chat);
        if (held == each->_chat_names.end() ? name.empty() : held->second == name)
          continue;
        if (name.empty())
          each->_chat_names.erase(held);
        else
          each->_chat_names[chat] = name;
        each->name_tab();
      }
    call.reply(name.empty() ? std::format("gave the tab of #{} its line to read", chat)
                            : std::format("named the tab of #{} {}", chat, name));
  }

  // type changed: the lines a conversation added and removed so far, for each terminal
  // that may show it.
  void show_changed(VP::Call &call) {
    const std::span<const std::string_view> words = call.arguments();
    const std::size_t chat =
        words[0].starts_with(conversation_mark) ? number_in(words[0].substr(1)) : 0;
    const auto count = [&](std::size_t at) {
      return at < words.size() ? VP::number_in<std::size_t>(words[at]) : std::nullopt;
    };
    const std::optional<std::size_t> added = count(1);
    const std::optional<std::size_t> removed = count(2);
    if (chat == 0 || !added || !removed || words.size() != 3)
      throw std::runtime_error(
          std::format("type changed takes a conversation's mark, the lines it added and "
                      "those it removed, as #3 120 4, not {}",
                      line_of(words)));
    const std::pair now(*added, *removed);
    const bool none = *added + *removed == 0;
    for (VP_VIEW::Terminal *const terminal : *_terminals)
      if (auto *const each = dynamic_cast<CommandLine *>(terminal)) {
        const auto held = each->_chat_changes.find(chat);
        if (held == each->_chat_changes.end() ? none : held->second == now)
          continue;
        if (none)
          each->_chat_changes.erase(held);
        else
          each->_chat_changes[chat] = now;
        each->name_tab();
      }
    call.reply(
        none ? std::format("took the lines #{} changed away", chat)
             : std::format(
                   "showed the lines #{} changed, +{} -{}", chat, *added, *removed));
  }

  // type end: each terminal holding the conversation's tab names the rest in its chats
  // param, as the tab's close sends, so a restart brings none back either.
  void end_chat(VP::Call &call) {
    const std::string line = line_of(call.arguments());
    const std::size_t chat = chat_begun(line);
    if (chat == 0)
      throw std::runtime_error(
          std::format("{} names no conversation; type end takes one's line, as {}",
                      line,
                      chat_line(1)));
    std::string from;
    for (VP_VIEW::Terminal *const each : *_terminals) {
      // Read again for each: a line sent replaced the view.
      const VP::View *const view = call.view(_own_view);
      std::vector<std::size_t> held =
          view ? held_by(*view, *each) : std::vector<std::size_t>();
      if (std::erase(held, chat) == 0)
        continue;
      call.commands().send(chats_line(each->name(), held));
      from.append(from.empty() ? "" : ", ").append(each->name());
    }
    call.reply(from.empty() ? std::format("no terminal holds a tab of #{}", chat)
                            : std::format("took the tab of #{} from {}", chat, from));
  }

  // type status: the words at the right of each terminal's line in a conversation's tab,
  // or, after a conversation's number, the words before them in that conversation's tab.
  void show_status(VP::Call &call) {
    const std::span<const std::string_view> words = call.arguments();
    const std::size_t chat = !words.empty() && words[0].starts_with(conversation_mark)
                                 ? number_in(words[0].substr(1))
                                 : 0;
    const std::string said = line_of(chat != 0 ? words.subspan(1) : words);
    for (VP_VIEW::Terminal *const terminal : *_terminals)
      if (auto *const each = dynamic_cast<CommandLine *>(terminal)) {
        if (chat == 0)
          each->_status_words = said;
        else if (said.empty())
          each->_chat_status.erase(chat);
        else
          each->_chat_status[chat] = said;
      }
    const std::string of = chat != 0 ? std::format(" of #{}", chat) : std::string();
    call.reply(said.empty() ? std::format("took the status{} away", of)
                            : std::format("showed the status{} {}", of, said));
  }

  static std::string line_of(std::span<const std::string_view> words) {
    std::string text;
    for (const std::string_view word : words)
      text.append(text.empty() ? "" : " ").append(word);
    return text;
  }

  std::size_t shown() const override {
    return _kept_tabs.shown().chat;
  }

  bool answers(std::uint64_t frame) const override {
    return _answered_in == frame;
  }

  void answers_after(std::uint64_t frame) override {
    _answered_after = frame;
  }

  std::string new_chat_line() const override {
    return _sticky.empty() || _starts.empty()
               ? std::string()
               : desk_line(
                     _project, _view, std::format("{} {}", _sticky.front(), _starts));
  }

  static std::string waits_answer(std::span<const std::string_view> words) {
    std::string names;
    for (const std::string_view word : words.empty() ? words : words.subspan(1))
      names.append(names.empty() ? "" : ", ")
          .append(std::format("{} {}", words.front(), mark_and_used(word).first));
    if (names.empty() && !words.empty())
      names = words.front();
    return names.empty() ? "no dots wait here"
                         : std::format("dots wait where the next rows of {} land", names);
  }

  // Who the dots wait for, from this frame on, which the next frame shows: the node, or
  // each of its conversations named after it; or alone none, the dots gone at once. Named
  // again, as the agent part names them now and then so a terminal made anew shows them
  // too, its dots run on uncounted. The last of the chain hands it to every terminal.
  // A tab waits for the conversation it talks in alone, as its rows show there alone; the
  // own tab for the node too, and in the last of the chain for each conversation no
  // terminal holds a tab of, whose rows come to it, as its dots bring it back. The tab of
  // each conversation named turns its # while another shows.
  void wait_for(const VP::View &view, std::span<const std::string_view> words) override {
    hold(view);
    if (std::vector<std::size_t> working = chats_marked(words); working != _working) {
      _working = std::move(working);
      name_tab();
    }
    each_tab([&](const Tab &tab) {
      std::vector<std::string> waited;
      std::vector<std::string> used;
      for (const std::string_view word : words.empty() ? words : words.subspan(1))
        if (const auto [mark, wrote] = mark_and_used(word);
            (tab.chat != 0 && mark == std::format("{}{}", conversation_mark, tab.chat)) ||
            (tab.own && _head && unheld(view, mark))) {
          _unheld = _unheld || (tab.own && _chats_alone);
          waited.push_back(std::format("{} {}", words.front(), mark));
          used.emplace_back(wrote);
        }
      if (waited.empty() && !words.empty() && words.size() == 1 && tab.own) {
        waited.emplace_back(words.front());
        used.emplace_back();
      }
      _rows.waited_used = std::move(used);
      if (waited != _rows.waited)
        _rows.waited_since = _frame;
      std::vector<std::chrono::steady_clock::time_point> from;
      for (const std::string &each : waited) {
        const auto held = std::ranges::find(_rows.waited, each);
        from.push_back(held == _rows.waited.end()
                           ? std::chrono::steady_clock::now()
                           : _rows.waited_from[held - _rows.waited.begin()]);
      }
      _rows.waited = std::move(waited);
      _rows.waited_from = std::move(from);
    });
  }

  // A word of type wait, as #3=2.1k: the mark, and what its turn wrote so far, if said.
  static std::pair<std::string_view, std::string_view>
  mark_and_used(std::string_view word) {
    const std::size_t at = std::min(word.find(used_mark), word.size());
    return {word.substr(0, at), word.substr(std::min(at + 1, word.size()))};
  }

  // The conversations the words after a node name, each by its mark, as #3 or #3=2.1k.
  static std::vector<std::size_t> chats_marked(std::span<const std::string_view> words) {
    std::vector<std::size_t> chats;
    for (const std::string_view word : words.empty() ? words : words.subspan(1)) {
      const std::string_view mark = mark_and_used(word).first;
      if (const std::size_t chat =
              mark.starts_with(conversation_mark) ? number_in(mark.substr(1)) : 0;
          chat > 0)
        chats.push_back(chat);
    }
    return chats;
  }

  // Whether no terminal holds a tab of the conversation a mark names, as #3.
  bool unheld(const VP::View &view, std::string_view mark) const {
    const std::size_t chat =
        mark.starts_with(conversation_mark) ? number_in(mark.substr(1)) : 0;
    return chat > 0 && !held_anywhere(view, chat);
  }

  static std::string asks_answer(std::span<const std::string_view> words) {
    std::string marks;
    for (const std::string_view mark : words.empty() ? words : words.subspan(1))
      marks.append(marks.empty() ? "" : ", ").append(mark);
    if (marks.empty())
      return "no tab reads (asks)";
    return std::format(
        "the tabs of {} {} read (asks) while it asks", words.front(), marks);
  }

  // The conversations whose tabs read (asks) from now, each named after the node, as #3;
  // alone, none. The last of the chain hands it to every terminal.
  void asks_for(std::span<const std::string_view> words) override {
    std::vector<std::size_t> asking = chats_marked(words);
    if (asking == _asking)
      return;
    _asking = std::move(asking);
    name_tab();
  }

  // Its rows dropped as the oldest are, so a selection made before selects nothing.
  void clear() {
    _rows.dropped += _rows.scrollback.size();
    _rows.scrollback.clear();
    _rows.marked = false;
    _rows.speaker.clear();
    _rows.printing = false;
    _rows.pieces.clear();
    _rows.anchor = _rows.end;
    fit(0);
  }

  // Every command as a tree of the words they start with: a word that more than one
  // starts with once, their usages under it without it, indented, and so again for a
  // second word, as input key; a command named as its group, as quit beside quit force,
  // is the group's row. In the order of their words, so a group reads in one place, and
  // what each does in one column. Words given keep the commands they start, as help view.
  static void help(VP::Call &call, std::string_view apart) {
    std::vector<VP::Usage> usages = call.commands().usages();
    const std::span<const std::string_view> given = call.arguments();
    std::erase_if(usages, [&](const VP::Usage &usage) {
      const std::vector<std::string_view> its = VP::words_in(usage.usage);
      return its.size() < given.size() ||
             !std::ranges::equal(given, std::span(its).first(given.size()));
    });
    if (usages.empty()) {
      std::string named;
      for (const std::string_view word : given)
        named.append(named.empty() ? "" : " ").append(word);
      throw std::runtime_error(
          std::format("no command starts with {}; help alone lists them all{}{}",
                      named,
                      apart.empty() ? "" : ". ",
                      apart));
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
    for (const std::string_view word : VP::words_in(usage)) {
      if (heads.size() == help_depth || placeholder(word))
        break;
      heads.push_back(usage.substr(0, word.data() + word.size() - usage.data()));
    }
    return heads;
  }

  // The words that may come last, each as a line holds it, so one holding a blank in
  // quotes, whether the word begun is or not.
  static void complete(VP::Call &call) {
    const std::span<const std::string_view> typed = call.arguments();
    const std::string_view begun = VP::unquoted(typed.back());
    std::set<std::string> found; // sorted, and each once
    for (const VP::Usage &usage : call.commands().usages()) {
      std::vector<std::string_view> words = VP::words_in(usage.usage);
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
      call.reply(VP::quoted(word));
  }

  // A line type brought, which the next frame runs or begins, and whether a press on a
  // row of its own brought it, in the tab shown, as a link's: that tab answers it.
  struct Brought {
    std::string text;
    Way way = Way::run;
    bool here = false;
  };

  VP::Command _help;
  VP::Command _complete;
  VP::Command _clear;
  VP::Command _type;
  VP::Command _begin;
  VP::Command _list;
  VP::Command _wait;
  VP::Command _asks;
  VP::Command _status;
  VP::Command _end;
  VP::Command _name_chat;
  VP::Command _changed;
  VP::Command _new;
  VP::Command _link;
  VP::Command _unlink;
  const VP_VIEW::Terminals *_before = nullptr; // a connection's; none for none
  VP_VIEW::Terminals *_terminals = nullptr;    // those, then itself
  bool _head = false;             // it answers the terminal's commands for all of them
  std::string _last;              // the terminal, or its graph, in focus last, by name
  std::string _graph;             // the graph its place pairs it with; empty for none
  std::vector<Brought> _brought;  // since the frame before, in the order they came
  std::string _view;              // the current view, as last found; empty for the host
  std::string _at;                // the view its desk is for, or one inside it, it shows
  std::string _folder;            // its own or that view's, from where vulpen started
  std::filesystem::path _named;   // that folder whole, as _named_folder names it
  std::string _named_folder;      // as the prompt shows it
  std::string _own_folder;        // its folder param, absolute, as cd typed here set it
  const VP_VIEW::Place *_place = nullptr; // that graph's; null for none
  // Whether its graph's place says they are linked, as last followed, and where the graph
  // was then, which its prompt shows.
  bool _linked = false;
  std::string _linked_at;
  bool _followed = false;         // until the first frame finds the current view
  std::vector<std::string> _kept; // the views the log keeps to, as it was told
  bool _prompted = false;
  bool _window = false;
  bool _unseen = false;                  // the line running is one no row shown shows
  bool _handed = false;                  // is one a press or a script handed on
  VP::TerminalPort *_terminal = nullptr; // while a person's keys edit the line there
  // In a window: what it reads and writes, and the line being typed.
  const VP_VIEW::Rect *_area = nullptr;
  const VP_VIEW::Metrics *_font = nullptr;
  const VP_VIEW::Typed *_typed = nullptr;
  std::string _name;                   // as the focus names it
  glm::vec2 _pointer{};                // as the events so far left it
  std::optional<std::string> _project; // the view its desk is for; none for none
  std::string _kind; // of the panel its app shows it in, as its kind param names it
  std::string _title;
  VP_VIEW::Items *_tabs = nullptr; // what a panel shows for it: its own, then its chats'
  // Its tabs, its own first, then a conversation's each, as its chats param lists them:
  // what each keeps while another shows, the one shown's in the members below.
  Tabs _kept_tabs;
  // As a panel a conversation's tab was dragged into, on=chats: its own tab never shows,
  // so a tab is in one place, and the log's rows but its conversations' never come.
  bool _chats_alone = false;
  // The conversation the tab the last line was typed in talks in, whose tab what the
  // start view's nodes print then goes to (route); 0 for the own tab.
  std::size_t _typed_chat = 0;
  // Rows or dots of a conversation no terminal holds came to its own tab, hidden, since
  // the log was read last, which then brings it back.
  bool _unheld = false;
  // The frame whose log answers the line typed here last, which then shows here alone.
  std::uint64_t _answered_in = 0;
  // And the frame a terminal after this one in the chain said its line's answer comes in.
  std::optional<std::uint64_t> _answered_after;
  // The conversations whose claude asks the person, as type asks names them.
  std::vector<std::size_t> _asking;
  std::vector<std::size_t> _working; // whose tabs turn their #, as type wait named them
  VP::Upload<VP_VIEW::Rect> _rects;
  VP::Upload<VP_VIEW::Label> _labels;
  VP::Upload<VP_VIEW::Character> _characters;
  Canvas _canvas; // what it draws in a window, for a screen part to draw
  // The tab shown's rows and field, which a tab behind keeps in _kept_tabs; and the
  // frame now.
  Rows _rows;
  Field _field;
  std::uint64_t _frame = 0;
  // The frame a press brought a line it ran in, while its desk shows, until the frame
  // after it read the log; and whether that log refused it.
  std::optional<std::uint64_t> _pressed;
  bool _refused = false;
  bool _control = false; // held, so c copies the selection and v pastes
  bool _had_focus = false; // the frame before, so it sees the focus leave
  // Shift held, as the window says whatever part has the focus: the wheel scrolls across,
  // and a press stretches a selection.
  bool _shift_held = false;
  // The IDs the ids param's files define, those files, when they were read last, none
  // since they were named, and whether a bind came after; the reference the pointer is
  // over, and the one a press began on.
  Ids _ids;
  CommandWords _command_words; // which a quoted line to type starts with
  std::vector<std::string> _id_files;
  std::optional<double> _ids_read;
  bool _ids_due = false;
  Drafts _drafts;      // its tabs' words typed, a file each
  bool _fixes = false; // the first sticky word is a command, so a problem offers its fix
  std::string _status_words; // at the right of its line, as type status sent it
  std::map<std::size_t, std::string> _chat_status; // before them, a conversation's
  std::map<std::size_t, std::string> _chat_names; // what its tab reads, as type name sent
  // The lines it added and removed so far, as type changed sent; none for one that
  // changed none.
  std::map<std::size_t, std::pair<std::size_t, std::size_t>> _chat_changes;
  std::optional<Pointed> _hovered;
  std::optional<Pointed> _pressed_on;
  // The rows a drag of the rule above the field left it, none while it grows with the
  // line; whether the rule is held; and the rows set, those shown and the pointer's place
  // down when it was pressed.
  std::optional<std::uint32_t> _set_rows;
  bool _dividing = false;
  std::optional<std::uint32_t> _rows_held;
  std::int32_t _rows_from = 1;
  float _rule_from = 0.0f;
  // Where the line typed shows, which a press reaches, and its first character, across;
  // and where a press on it put the caret, which a drag selects from until let go.
  VP_VIEW::Rect _line_row{};
  std::int32_t _line_left = 0;
  std::optional<std::size_t> _line_pressed;
  bool _shift = false; // held, so control with z makes an edit taken back again
  // How many lines were sent, as each starts the edits of the line anew.
  std::size_t _sent = 0;
  Caret _blink; // the caret's mark, as it blinks
  std::vector<std::string> _history;
  // What the layout keeps between its calls in a frame and the next: the prompt shown,
  // and the runs of the row laid out last, so neither is worked out again each time.
  mutable struct {
    bool known = false;
    std::string folder;
    bool finding = false;
    std::size_t most = 0;
    std::string text;
  } _shown_prompt;
  mutable struct {
    const Shown *row = nullptr;
    std::size_t made = 0;
    Tints runs{};
  } _runs_laid;
  std::size_t _recalled = 0; // the line recalled; past the history for a new one
  // The line typed as mark_unknown last checked it, and the bytes of its first word while
  // no command starts with it, empty for none.
  std::string _checked;
  std::pair<std::size_t, std::size_t> _unknown{};
  // The line typed as find_ghost last looked at it, and the line it found, empty for
  // none.
  std::string _ghost_for;
  std::string _ghost;
  bool _ghosts = false;             // the ghost param: yes shows one
  std::vector<std::string> _sticky; // the words that stay typed, from its sticky param
  std::string _starts;              // the word starting a conversation, its starts param
  std::string _fix_word;            // the word a problem offers, its fixes param
  // As a find bar: the node whose control+f opens it, held as its keys say, the view its
  // lines go to, whether it is open, what the last find answered, and the Rect it leaves
  // the host.
  std::string _greeting;  // the app's words for what to type first
  std::string _apart;     // and for a first word no command starts, its apart param
  std::string _apart_view;  // the view those speak of, which hosted keeps them unsaid
  bool _apart_said = false; // they followed such a word this run
  bool _greets = false;   // bound since greet looked whether they show
  bool _greeted = false;  // they had their turn this run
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
