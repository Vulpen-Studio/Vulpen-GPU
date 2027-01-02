// The text part's operator. It runs past 1200 lines (CPP12): the caret and the selection,
// scrolling, wrapping and the files an editor holds all change the documents one class
// holds, in one file's unnamed namespace, so two copies of the part never clash. What a
// key or typed text changes of a text, and its undo, is shared/Edit.h's; one model of
// wrapping a line, shared with the terminal's, would shrink it further.
#include "Text.h"

#include "contracts/Palette.h"
#include "runtime/Text.h"
#include "runtime/View.h"
#include "shared/Connections.h"
#include "shared/Ini.h"
#include "shared/Paths.h"
#include "shared/Presented.h"
#include "shared/Tips.h"
#include "shared/Words.h"
#include "Sources.h"

#include <glm/common.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <limits>
#include <map>
#include <ranges>
#include <stdexcept>
#include <system_error>

namespace {

// "These things have I written unto you that believe on the name of the Son of God; that
// ye may know that ye have eternal life, and that ye may believe on the name of the Son
// of God." 1 John 5:13

constexpr std::int32_t margin = 4;    // around the text, as the terminal's
constexpr std::size_t row_room = 256; // rows shown at most; a taller area shows these
// The rows' numbers' least cells, and the cells between them and the text: a blank, one
// for the sign that rows went and one that the row was added, as a changed row has both,
// and a blank.
constexpr std::size_t least_digits = 3;
constexpr std::size_t number_gap = 4;
constexpr std::size_t gone_cell = 1;
constexpr std::size_t added_cell = 2;
// The most bytes of a text whose margin says what changed, as the script git runs in
// hands on no larger one, so a keystroke in a larger waits on no comparing (C03).
constexpr std::size_t compared_most = 1 << 20;
// A run of one role a Label, in rows shown, and a row's number.
constexpr std::uint32_t label_room = 16384;
constexpr std::uint32_t character_room = 131072; // the rows' characters together
// The ground, a Rect a row shown for a row a conversation wrote and one for a selection,
// the caret and the scroll bars' thumbs.
constexpr std::uint32_t rect_room = 2 * row_room + 4;
// A file of prose, whose rows wrap to the columns shown, as Markdown holds a paragraph in
// one row however long; a row of code stays one line, which scrolls across.
constexpr std::string_view prose = ".md";
// The key that takes an edit back with control, with shift too makes it again.
constexpr std::string_view undo_key = "z";
// The files an editor names as saved, each at its newest save, the oldest going past
// them (A03): more than a person saves while a long build runs.
constexpr std::size_t saves_kept = 64;
constexpr std::string_view select_all_key = "a"; // with control, the whole file
constexpr std::string_view comment_key = "/";    // with control, the rows a comment
// Its kind while its kind param names none, its recipe's name. The kind labels its tab
// while it holds no file, so it still shows as open, empty, and a strip that stacks it
// with other contents has a tab to show it again by.
constexpr std::string_view own_kind = "text";
// The ports a chain of editors joins by: the editors before a text node, and those it
// hands on, itself last.
constexpr std::string_view before_port = "before";
constexpr std::string_view editors_port = "editors";
// The port the git-status part hands it what the last commit holds by.
constexpr std::string_view git_port = "git";
// The param naming the file ai's bridge writes, as ai /diff opens a file a conversation
// changed: that file's path, then its rows, each after a + where the conversation wrote
// it or a blank; and how many seconds such a one waits for the file to open, as it opens
// in the frames after the line, sooner than the bridge writes but where a build holds
// them.
constexpr std::string_view standing_param = "standing";
constexpr double standing_within = 2.0;
// The param naming the file to show, as open sets it.
constexpr std::string_view file_param = "file";
// The param naming the files it holds, in their tabs' order, joined by commas, which it
// sets itself as they change; a path holding a # stays out of it, as no
// value holds one.
constexpr std::string_view files_param = "files";
constexpr std::string_view unnamable = "#";
// The name of a file tab new opens with no name yet, numbered from 1, the first no file
// of its folder has and no editor holds; write <file> gives it its name.
constexpr std::string_view unnamed_name = "untitled-";
// A file with no name yet takes one in the terminal: write begun there, where a terminal
// takes type begin, and the keys given to it, where the docking part seats one.
constexpr std::string_view begin_command = "type begin";
constexpr std::string_view panel_focus_command = "panel focus";
// How deep source follows the headers a file includes, how many files it reads at most,
// and how large one, so a key press reads a bounded share of the tree.
constexpr std::size_t include_depth = 3;
constexpr std::size_t source_room = 128;
// Of a selection, the rows caret answers, as ai hands them to claude; past them, a row
// counts the rest.
constexpr std::size_t caret_rows_most = 40;
constexpr std::size_t source_largest = 1 << 19;
// How long a look for the files gone lasts till the next.
constexpr double look_seconds = 0.5;
// How long a file another program writes holds still before its changes come into the
// text, and how long they wait at most.
constexpr double still_seconds = 0.2;
constexpr double latest_seconds = 1.0;
// Where the diffs of the rows changed both here and on disk go, in the part's folder, and
// the rows alike they show around each.
constexpr std::string_view both_folder = ".vulpen/both";
constexpr std::size_t rows_around = 3;
// How far on a save of a file of both kinds of break looks for a row the disk holds, as
// after rows were taken out.
constexpr std::size_t rows_apart = 1024;
// Whether most of a text's lines end in \r\n, as Windows writes them, which a row added
// to a file of both takes (F-370).
bool crlf_in(std::string_view text) {
  std::size_t breaks = 0;
  std::size_t crlf = 0;
  for (std::size_t at = text.find('\n'); at != std::string_view::npos;
       at = text.find('\n', at + 1)) {
    ++breaks;
    crlf += at > 0 && text[at - 1] == '\r' ? 1 : 0;
  }
  return 2 * crlf > breaks;
}

// Each line without its break, \n or Windows' \r\n, so joined with the file's breaks they
// give back the text, a last break included: a file of one kind of break changes only
// where it was edited.
std::vector<std::string> lines_of(std::string_view text) {
  std::vector<std::string> lines;
  for (std::size_t at = 0;;) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    std::string_view line = text.substr(at, end - at);
    if (end < text.size() && line.ends_with('\r'))
      line.remove_suffix(1);
    lines.emplace_back(line);
    if (end == text.size())
      return lines;
    at = end + 1;
  }
}

// The text as a save writes it. In a file of both kinds of break each row the disk holds
// keeps its own, found by going through the two side by side, as does one changed in its
// place, and a row added takes the kind most have, so a save changes only what was
// edited.
std::string text_of(const Document &document) {
  const std::string_view most = document.crlf ? "\r\n" : "\n";
  std::vector<std::string_view> was; // each row the disk holds, a \r before its \n kept
  for (std::size_t at = 0; at < document.disk.size();) {
    const std::size_t end = std::min(document.disk.find('\n', at), document.disk.size());
    was.push_back(std::string_view(document.disk).substr(at, end - at));
    at = end + 1;
  }
  const auto windows = [](std::string_view row) { return row.ends_with('\r'); };
  if (std::ranges::none_of(was, windows) || std::ranges::all_of(was, windows))
    return VP::joined(document.lines, most);
  const auto same = [&](std::size_t at, std::size_t row) {
    return at < was.size() && row < document.lines.size() &&
           was[at].substr(0, was[at].size() - (windows(was[at]) ? 1 : 0)) ==
               document.lines[row];
  };
  std::string text;
  std::size_t at = 0; // of the disk's rows, the one the next row is looked for from
  for (std::size_t row = 0; row < document.lines.size(); ++row) {
    text += document.lines[row];
    if (row + 1 == document.lines.size())
      break;
    std::size_t from = at;
    const std::size_t last = std::min(at + rows_apart, was.size());
    while (from < last && !(same(from, row) && (from == at || same(from + 1, row + 1))))
      ++from;
    const bool added = from == last && same(at, row + 1);
    if (from < last)
      at = from;
    text += added || at >= was.size() ? most : windows(was[at]) ? "\r\n" : "\n";
    at += added ? 0 : 1;
  }
  return text;
}

// A file as it opens, holding what the disk does.
Document document_of(std::string_view path, std::string text, VP::File watched) {
  Document document{.path = std::string(path),
                    .crlf = crlf_in(text),
                    .syntax = syntax_of(path),
                    .wraps = path.ends_with(prose),
                    .disk = std::move(text),
                    .watched = watched};
  document.lines = lines_of(document.disk);
  return document;
}

// The rows typed so far as git counts them: a last row, empty past its last break, is
// none.
std::vector<std::string_view> rows_typed(const Document &document) {
  std::vector<std::string_view> rows(document.lines.begin(), document.lines.end());
  if (rows.back().empty())
    rows.pop_back();
  return rows;
}

// What was typed and not written: from the disk's rows to those typed.
std::vector<Hunk> unsaved_of(const Document &document) {
  return document.changed ? differing(VP::rows_in(document.disk), rows_typed(document))
                          : std::vector<Hunk>();
}

// Whether a file is in its folder, as the file port lists it.
bool there(VP::FilePort &files, const std::filesystem::path &path) {
  const std::vector<std::string> names = files.list(path.parent_path().string());
  return std::ranges::find(names, path.filename().string()) != names.end();
}

// A path from where vulpen started, as the prompt names a folder, so an answer names a
// file as a person types it, and no home folder shows; one in that folder itself as
// ./README.md, so the terminal links it, as it links a path with a folder, and a press
// on it opens it.
std::string from_start(const std::filesystem::path &path) {
  const std::filesystem::path near =
      VP::named_from(path, std::filesystem::current_path());
  return near.has_parent_path() || near.is_absolute() || near.empty()
             ? near.generic_string()
             : "./" + near.generic_string();
}

// Its folder and name, which tell apart the many view.vlp of a project, or for a file
// with no name yet its stand-in alone; whether it was deleted, or rows of it changed both
// here and on disk; and a mark while it has changes.
std::string label_of(const Document &document) {
  const std::filesystem::path path(document.path);
  return std::format("{}{}{}{}",
                     document.unnamed ? std::string()
                                      : path.parent_path().filename().string() + "/",
                     path.filename().string(),
                     document.gone              ? " (deleted)"
                     : document.clashes.empty() ? ""
                                                : " (both)",
                     document.changed ? "*" : "");
}

// Where a row's text starts, past its indent; its end for a blank row.
std::size_t text_start(std::string_view row) {
  return std::min(row.find_first_not_of(' '), row.size());
}

// A spot on a row an edit put text in at a column, or took text out from there, goes with
// the text after it.
void shift(
    Spot &spot, std::size_t row, std::size_t at, std::size_t put, std::size_t taken) {
  if (spot.row == row && spot.column >= at)
    spot.column = spot.column - std::min(spot.column - at, taken) + put;
}

// Control with /: the rows of the selection, or the caret's alone, but a last row the
// selection only reaches the start of, made comments by the mark the file's syntax starts
// one with, at the least indent of those holding text, a blank after it; or, when each of
// those is a comment already, its mark taken out, and a blank after it. A blank row stays
// as it is, and so does a selection's start where a mark goes in, so the selection takes
// it in. False when nothing changes: no row holds text, or the file is of no syntax,
// which has no such mark.
bool commented(Document &document) {
  const std::string_view mark = line_comment(document.syntax);
  const auto [from, to] = selection(document);
  const std::size_t last = to.row > from.row && to.column == 0 ? to.row - 1 : to.row;
  std::size_t least = std::string::npos;
  bool comments = true;
  for (const std::string_view row :
       std::span(document.lines).subspan(from.row, last - from.row + 1))
    if (text_start(row) < row.size()) {
      least = std::min(least, text_start(row));
      comments = comments && row.substr(text_start(row)).starts_with(mark);
    }
  if (mark.empty() || least == std::string::npos)
    return false;
  for (std::size_t row = from.row; row <= last; ++row) {
    std::string &line = document.lines[row];
    if (text_start(line) == line.size())
      continue;
    const std::size_t at = comments ? text_start(line) : least;
    // Only a row that is a comment reaches past the mark: a lone } may not (F-368).
    const bool blank = comments && line.compare(at + mark.size(), 1, " ") == 0;
    const std::size_t taken = comments ? mark.size() + (blank ? 1 : 0) : 0;
    const std::string put = comments ? std::string() : std::string(mark) + ' ';
    line.replace(at, taken, put);
    for (Spot *const spot : {&document.caret, &document.anchor})
      if (from == to || *spot != from || at != from.column)
        shift(*spot, row, at, put.size(), taken);
  }
  document.changed = document.restyle = true;
  return true;
}

// A row as the pieces it shows, as wide as the columns, or with none as one. The pieces
// after its first hang under its indent, while that leaves them half the columns, so an
// item of a list still reads as one.
void wrap_row(std::string_view line,
              std::size_t row,
              std::size_t columns,
              std::vector<Piece> &pieces) {
  const std::size_t hang = text_start(line) < columns / 2 ? text_start(line) : 0;
  for (std::size_t from = 0, inset = 0;; inset = hang) {
    const std::size_t room = columns - inset;
    if (columns == 0 || line.size() - from <= room)
      return pieces.push_back({row, from, line.size(), inset});
    const std::size_t to = wrap_end(line, from, room);
    pieces.push_back({row, from, to, inset, false});
    from = to;
  }
}

// The piece that shows a spot: of its row, the last that starts at it or before, so a
// spot where a wrap ends a piece shows at the next one's start.
std::size_t piece_of(const Document &document, Spot spot) {
  const auto after =
      std::ranges::upper_bound(document.pieces, spot, {}, [](const Piece &piece) {
        return Spot{piece.row, piece.from};
      });
  return static_cast<std::size_t>(after - document.pieces.begin()) - 1;
}

// The last place on a piece the caret may stand: its row's end, or before the blank or
// the character a wrap ends it with, which the next piece's start stands for.
std::size_t last_place(const Document &document, const Piece &piece) {
  return piece.ends ? piece.to : before(document, {piece.row, piece.to}).column;
}

// The spot on a piece shown nearest a cell from its row's left, as a press or up and
// down find it; a cell of the piece's indent is at its start.
Spot spot_on(const Document &document, std::size_t shown, std::size_t cell) {
  const Piece &piece = document.pieces[shown];
  return at(document,
            piece.row,
            std::min(piece.from + cell - std::min(cell, piece.indent),
                     last_place(document, piece)));
}

glm::ivec2 cell_at(const Grid &grid, std::size_t row, std::size_t column) {
  return grid.origin + glm::ivec2(static_cast<std::int32_t>(column) * grid.cell.x,
                                  static_cast<std::int32_t>(row) * grid.cell.y);
}

// So many cells side by side.
glm::uvec2 extent_of(const Grid &grid, std::size_t columns) {
  return glm::uvec2(static_cast<std::uint32_t>(columns), 1) * glm::uvec2(grid.cell);
}

// The cells the rows' numbers take: as many as the last row's, but at least least_digits,
// so the text moves right only once a file grows past a thousand rows.
std::size_t digits_of(std::size_t rows) {
  std::size_t digits = 1;
  for (; rows >= 10; rows /= 10)
    ++digits;
  return std::max(digits, least_digits);
}

// A row's number, by the right edge of the numbers' column, from 1: the caret's in the
// text's role, so the row being edited shows, and the others muted. Written from a buffer
// on the stack, so a frame allocates nothing for it (CPP10).
void write_number(Labels &written,
                  const Grid &grid,
                  std::size_t shown,
                  std::size_t number,
                  bool caret) {
  std::array<char, std::numeric_limits<std::size_t>::digits10 + 1> text{};
  const char *const end =
      std::to_chars(text.data(), text.data() + text.size(), number).ptr;
  const auto length = static_cast<std::size_t>(end - text.data());
  const glm::ivec2 at =
      grid.numbers +
      glm::ivec2(static_cast<std::int32_t>(grid.digits - std::min(grid.digits, length)) *
                     grid.cell.x,
                 static_cast<std::int32_t>(shown) * grid.cell.y);
  const std::uint32_t role = caret ? VP_VIEW::role("text") : VP_VIEW::role("muted");
  if (written.add({.offset = at, .role = role}, std::string_view(text.data(), length))) {
    VP_VIEW::Label &label = written.labels[written.label_count - 1];
    label.extent = extent_of(grid, label.count);
  }
}

// What a row's margin says, between its number and its text: a - in the error's red where
// rows went, and a + where it was added or changed, in the warning's amber while it is
// not on the disk yet, and in the string's green while it is and no commit holds it, as
// the tree marks a file changed and one git holds not.
void write_signs(Labels &written, const Grid &grid, std::size_t shown, Sign sign) {
  const auto write = [&](std::size_t cell, std::string_view text, std::uint32_t role) {
    const glm::ivec2 at =
        grid.numbers +
        glm::ivec2(static_cast<std::int32_t>(grid.digits + cell) * grid.cell.x,
                   static_cast<std::int32_t>(shown) * grid.cell.y);
    if (written.add({.offset = at, .role = role}, text))
      written.labels[written.label_count - 1].extent = extent_of(grid, text.size());
  };
  if (sign.gone)
    write(gone_cell, "-", VP_VIEW::role("error"));
  if (sign.added != Sign::Added::no)
    write(added_cell,
          "+",
          sign.added == Sign::Added::unsaved ? VP_VIEW::role("warning")
                                             : VP_VIEW::role("string"));
}

// A run of one role on a row shown, in the Label before it where that one is the row's,
// from first on, and in the run's role, else in a Label of its own. Whether the room held
// it.
bool write_run(Labels &written,
               const Grid &grid,
               std::uint32_t first,
               VP_VIEW::Label label,
               std::string_view run) {
  if (written.label_count > first &&
      written.labels[written.label_count - 1].role == label.role)
    written.append(run);
  else if (!written.add(label, run))
    return false;
  VP_VIEW::Label &last = written.labels[written.label_count - 1];
  last.extent = extent_of(grid, last.count);
  return true;
}

} // namespace

namespace {

// The file param names the file to show, as open sets it: a change opens it at the next
// cook or command, where the file port is. The same name again, as after a rebuild,
// changes nothing.
void Text::bind(VP::Bind &node) {
  std::string file;
  if (node.sets(file_param))
    file = (std::filesystem::path(node.folder()) /
            VP::unquoted(node.param<std::string>(file_param)))
               .string();
  if (std::exchange(_file, file) != file)
    _opening = !file.empty();
  // Watched anew at every bind, as the watches go with the schedule that took them.
  _watched = file.empty() ? VP::File{} : node.file(file);
  for (Document &document : _documents)
    document.watched = node.file(document.path);
  // The files its files param names, as it set it or a replay brought it back; those it
  // holds not open as the last of its chain cooks.
  _files_named.clear();
  _reopening.clear();
  if (node.sets(files_param))
    for (const std::string &name :
         split_names(VP::unquoted(node.param<std::string>(files_param)))) {
      std::string path = (std::filesystem::path(node.folder()) / name).string();
      if (!holds(path) && std::ranges::find(_dropped, path) == _dropped.end())
        _reopening.push_back({.path = path, .watched = node.file(path)});
      _files_named.push_back(std::move(path));
    }
  _name = node.name();
  _view = node.view_name();
  _project = node.sets(project_param)
                 ? std::optional(node.param<std::string>(project_param))
                 : std::nullopt;
  _kind =
      node.sets(kind_param) ? node.param<std::string>(kind_param) : std::string(own_kind);
  _library = node.folder();
  // The editors before it come through a connection to its before, when one brings them,
  // and it hands them on with itself; the last of the chain, whose editors no text node's
  // before takes, answers the editor's commands for them all.
  const std::span<const VP::Connection> connections = node.view().connections;
  _head = std::ranges::none_of(connections, [&](const VP::Connection &c) {
    return c.from.node == _name && c.from.port == editors_port &&
           std::ranges::any_of(
               c.to, [](const VP::Endpoint &to) { return to.port == before_port; });
  });
  _before = connected(node.view(), _name, before_port)
                ? &node.input<VP_VIEW::Editors>(before_port)
                : nullptr;
  _editors = &node.output<VP_VIEW::Editors>(editors_port);
  *_editors = _before ? *_before : VP_VIEW::Editors{};
  _editors->push_back(this);
  if (_head) {
    _write = node.command("write [<file>]",
                          "saves the file the editor in focus shows, where a line "
                          "moved it, with what changed on disk since it was read, unless "
                          "it went or changed there in the rows typed; with a file, "
                          "there, unless a file is there, its tab showing it from then "
                          "on; one with no name yet begins write in the terminal for its "
                          "name");
    _write_force = node.command("write force [<file>]",
                                "saves the file the editor in focus shows where it is "
                                "named, whatever became of it on disk since; with a "
                                "file, there, over what is there");
    _close = node.command("close [<file>]",
                          "closes a file an editor holds, or with none the one the "
                          "editor in focus shows, unless it has changes");
    _close_force = node.command("close force [<file>]",
                                "closes a file an editor holds, or with none the one the "
                                "editor in focus shows, dropping its changes");
    _close_left = node.command("close left [<file>]",
                               "closes the files left of a file's tab, or of the one the "
                               "editor in focus shows, but those with changes");
    _close_right = node.command("close right [<file>]",
                                "closes the files right of a file's tab, or of the one "
                                "the editor in focus shows, but those with changes");
    _close_all = node.command("close all [<file>]",
                              "closes every file of the editor holding a file, or of the "
                              "editor in focus, but those with changes; with a folder, "
                              "its path ending in /, every file in it, in every editor, "
                              "but those with changes, as view remove does");
    _find =
        node.command("find <value>...",
                     "selects the next place the file the editor in focus shows holds "
                     "the words, joined by single blanks, after the caret, and from "
                     "its start past its end");
    _move = node.command("tab move <file> <file>",
                         "puts the first file's tab where the second's is, in the editor "
                         "holding both, as a drag of one onto the other does");
    _new_tab =
        node.command("tab new [<node>]",
                     "opens a file with no name yet in the editor named, or in the "
                     "one in focus, as its panel's plus does; write <file> saves "
                     "it under a name");
    _show_tab = node.command("tab show <file>",
                             "shows a file an editor holds, as a press on its tab does: "
                             "one with no name yet too, where open finds no file");
    _jump = node.command(
        "jump [<value>]",
        "shows where the name at the caret of the editor in focus comes from, or the "
        "name given: the file a path there names, else the next place the file, those it "
        "includes or those beside it declare or define the name, as F12 does; or a "
        "place given as path:row, the file there, the caret at the row's start");
    _caret = node.command("caret",
                          "answers where the caret of the editor in focus is, as "
                          "path:row and its column, and what a selection there holds, "
                          "its rows whole, as ai hands claude what the person points at");
    _saves = node.command("saves",
                          "answers the files the editors saved, each once, at its newest "
                          "save, in UTC, the newest last, as ai leaves what the person "
                          "saved while claude's line ran out of claude's changes");
    _unwritten = node.command(
        "unsaved [<file>]",
        "answers the rows typed in a file an editor holds and not written yet, or with "
        "none in the one the editor in focus shows, as a diff from the disk's to them, "
        "as "
        "ai keeps claude's edits off them");
  }
  _area = &node.input<VP_VIEW::Rect>("area");
  _font = &node.input<VP_VIEW::Metrics>("font");
  _typed = &node.input<VP_VIEW::Typed>("typed");
  _tabs = &node.output<VP_VIEW::Items>("tabs");
  _git = connected(node.view(), _name, git_port)
             ? &node.input<VP_VIEW::GitStatus>(git_port)
             : nullptr;
  _standing = node.sets(standing_param)
                  ? node.file(node.param<std::string>(standing_param))
                  : VP::File{};
  _tip = &node.output<VP_VIEW::Items>("tip");
  _tip_place = &node.output<VP_VIEW::Rect>("tip-place");
  _rects = node.upload<VP_VIEW::Rect>("rects", rect_room);
  _labels = node.upload<VP_VIEW::Label>("labels", label_room);
  _characters = node.upload<VP_VIEW::Character>("characters", character_room);
  name_tabs();
}

// The keys first: the keys part hands on only those that came before this frame's first
// press, so a press moves the caret after them, as they came. A key let go while another
// part had the focus never came, so out of focus shift and control count as up.
void Text::cook(VP::Cook &frame) {
  if (!frame.files().moved().empty())
    follow(frame.files(), frame.commands());
  if (_head) {
    reopen(frame);
    take_going(*frame.view(_view));
  }
  const auto view_of = [&](std::string_view name) { return frame.view(name); };
  // A file the param names as the node first cooks is what a replay's lines left it at,
  // not one a person asks for now: held in another desk, it stays there without a word,
  // and the log keeps nothing of it, so the replay's is the session's (V08).
  const bool left = !std::exchange(_cooked, true);
  if (std::exchange(_opening, false)) {
    const std::string current(frame.commands().current());
    if (const std::string refused = held_elsewhere(view_of, current, _file);
        !refused.empty() && left) {
      _file.clear();
      frame.commands().send_unkept(
          std::format("{}: param unset {} {}", _view, _name, file_param));
    } else if (!refused.empty()) {
      frame.log(VP::Level::error, refused);
      unname(frame.commands());
    } else {
      try {
        VP_VIEW::Editor *const shown = target(view_of, current);
        route(frame.files(), shown ? shown : this);
      } catch (const std::runtime_error &failure) {
        frame.log(VP::Level::error, failure.what());
      }
    }
  }
  // The param names a file for open to show as a change: once no editor of the desk
  // shown holds it, as its tab closed in another editor, as a remove's, or as another
  // desk shows, it names none, so the same open later shows it, or is refused, naming
  // the desk holding it; unless a line named it since the bind, for the next bind.
  if (_head && !_file.empty()) {
    const VP_VIEW::Editor *const holding = holder(_file);
    if ((!holding ||
         !desk_holds(view_of, holding->project(), frame.commands().current())) &&
        named(*frame.view(_view)) == _file)
      unname(frame.commands());
  }
  mark_gone(frame);
  if (_head && _standing.index != 0)
    take_standing(frame);
  if (!_documents.empty())
    reread(frame, _shown);
  if (_head && holder_named(_typed->focus))
    _last = _typed->focus;
  const Grid typing = this->grid();
  if (!focused())
    _shift = _control = false;
  for (const VP::Event &event : _typed->to(_name))
    if (!escape(frame, event, typing))
      edit(frame.input(), event, typing);
  // Found again, as an edit may have given the rows' numbers another digit.
  const Grid grid = this->grid();
  if (!_documents.empty()) {
    fit(_documents[_shown], grid);
    compare(_documents[_shown]);
  }
  point(frame, grid);
  if (_dragging && !_documents.empty() && grid.rows > 0)
    drift(_documents[_shown], grid);
  lay_out(frame, grid);
  tell_gone(grid);
  name_files(*frame.view(_view), frame.commands());
  if (!_unsaved.empty())
    frame.hold(_unsaved);
}

// The text keeps clear of the scroll bars, and of a strip as wide as a bar at its left,
// so it sits as far in from either side; the rows' numbers go between that strip and the
// text, as wide as the file shown needs them. The first row starts on the rows' grid, so
// they line up with a tree's and a terminal's beside it.
Grid Text::grid() const {
  const glm::ivec2 cell(_font->font.cell);
  const std::size_t digits =
      digits_of(_documents.empty() ? 0 : _documents[_shown].lines.size());
  const std::int32_t gutter = static_cast<std::int32_t>(digits + number_gap) * cell.x;
  const std::int32_t top = _area->offset.y + margin;
  const std::int32_t sunk = VP_VIEW::row_on_grid(top, _font->font.cell.y) - top;
  const glm::ivec2 room = glm::ivec2(_area->extent) - 2 * margin -
                          glm::ivec2(2, 1) * Scroll::width - glm::ivec2(gutter, sunk);
  if (cell.x <= 0 || cell.y <= 0 || room.x < cell.x || room.y < cell.y)
    return {};
  const glm::ivec2 numbers = _area->offset + margin + glm::ivec2(Scroll::width, sunk);
  return {.origin = numbers + glm::ivec2(gutter, 0),
          .cell = cell,
          .rows = std::min(static_cast<std::size_t>(room.y / cell.y), row_room),
          .columns = static_cast<std::size_t>(room.x / cell.x),
          .numbers = numbers,
          .digits = digits};
}

bool Text::focused() const {
  return _typed->focus == _name;
}

// In the order the events came, so a press is tested where the pointer was then. A drag
// moves the caret and leaves the selection's start where it was pressed; a press on a
// scroll bar only scrolls; a right press with text selected opens the menus' selection.
// The wheel scrolls across as it turns sideways, or with shift held, which the window
// says whatever part has the focus.
void Text::point(VP::Cook &frame, const Grid &grid) {
  Document *const document =
      _documents.empty() || grid.rows == 0 ? nullptr : &_documents[_shown];
  // A button let go lets go of every bar, those of a file no longer shown or of a panel
  // hidden since the press too, so none is held still as its file shows again.
  const auto let_go = [&] {
    for (Document &each : _documents) {
      each.scroll.release();
      each.columns.release();
    }
  };
  for (const VP::Event &event : frame.input().events()) {
    const bool inside = VP_VIEW::contains(*_area, _pointer);
    if (event.kind == VP::Event::Kind::pointer) {
      _pointer = event.at;
      if (document) {
        document->scroll.drag(_pointer, document->scroll.track(*_area));
        document->columns.drag(_pointer, document->columns.track(*_area));
      }
      if (_dragging && document) {
        document->caret = spot_at(*document, grid);
        _follow = true;
      }
    } else if (event.kind == VP::Event::Kind::button && event.name == "left") {
      if (!event.down)
        let_go();
      if (event.down && inside && document &&
          (document->scroll.press(_pointer, document->scroll.track(*_area)) ||
           document->columns.press(_pointer, document->columns.track(*_area))))
        continue;
      _dragging = event.down && inside && document != nullptr;
      if (event.down && inside)
        press(frame, grid, event.presses);
    } else if (event.kind == VP::Event::Kind::button && event.name == "right" &&
               event.down && inside && document && document->anchor != document->caret) {
      // The menus offer what copies the selection, the focus here first, so copy reaches
      // this editor once the menu gives the focus back.
      if (!focused())
        frame.commands().send(std::format("focus {}", _name));
      frame.commands().send(std::format("menu selection for {}", _name));
    } else if (event.kind == VP::Event::Kind::wheel && inside && document) {
      const glm::vec2 turn = _sideways ? glm::vec2(event.turn.y, 0.0f) : event.turn;
      document->scroll.wheel(turn.y);
      document->columns.wheel(turn.x);
    } else if (event.kind == VP::Event::Kind::key && event.name == "shift") {
      _sideways = event.down;
    } else if (event.kind == VP::Event::Kind::focus && !event.down) {
      _sideways = false; // let go while the window had no focus, which no event says
    }
  }
}

// A press gives it the focus, and puts the caret where it was. The second in a row
// selects the word pressed, and any more the row with its break, as a cut then takes the
// row whole; a drag leaves either as it is.
void Text::press(VP::Cook &frame, const Grid &grid, std::uint32_t presses) {
  if (!focused())
    frame.commands().send(std::format("focus {}", _name));
  if (!_dragging)
    return;
  Document &document = _documents[_shown];
  document.caret = document.anchor = spot_at(document, grid);
  _follow = true;
  if (presses < 2)
    return;
  _dragging = false;
  const Spot pressed = spot_at(document, grid, true);
  const std::string &line = document.lines[pressed.row];
  if (presses == 2) {
    const auto [from, to] = word_at(line, pressed.column);
    document.anchor = {pressed.row, from};
    document.caret = {pressed.row, to};
  } else {
    document.anchor = {pressed.row, 0};
    document.caret = pressed.row + 1 < document.lines.size()
                         ? Spot{pressed.row + 1, 0}
                         : Spot{pressed.row, line.size()};
  }
}

// The spot nearest the pointer among the rows and columns shown: the row it is on, and
// the boundary between characters closest to it, so a press between two puts the caret
// between them; or with character, the start of the character it is on, as a double
// click's word is found from. A pointer past them is at their edge, where a drag's
// selection waits for them to scroll on.
Spot Text::spot_at(const Document &document, const Grid &grid, bool character) const {
  const glm::vec2 cells = (_pointer - glm::vec2(grid.origin)) / glm::vec2(grid.cell);
  const auto row = static_cast<std::size_t>(
      std::clamp(std::floor(cells.y), 0.0f, static_cast<float>(grid.rows - 1)));
  const auto column = static_cast<std::size_t>(
      std::clamp(character ? std::floor(cells.x) : std::round(cells.x),
                 0.0f,
                 static_cast<float>(grid.columns)));
  return spot_on(document,
                 std::min(document.scroll.first() + row, document.pieces.size() - 1),
                 document.columns.first() + column);
}

// Each frame a drag selects with the pointer past the rows or the columns shown, they
// scroll on, and the caret with them, so a selection reaches what does not show.
void Text::drift(Document &document, const Grid &grid) {
  const glm::vec2 cells = (_pointer - glm::vec2(grid.origin)) / glm::vec2(grid.cell);
  const glm::vec2 shown(static_cast<float>(grid.columns), static_cast<float>(grid.rows));
  const glm::vec2 past = glm::min(cells, 0.0f) + glm::max(cells - shown, 0.0f);
  if (past == glm::vec2(0.0f))
    return;
  document.scroll.drift(past.y);
  document.columns.drift(past.x);
  document.caret = spot_at(document, grid);
  _follow = true;
}

// Escape lets go of the selection, and with none of the focus, so the next escape reaches
// what takes the keys no part in focus takes. With no room it takes none.
bool Text::escape(VP::Cook &frame, const VP::Event &event, const Grid &grid) {
  if (event.kind != VP::Event::Kind::key || !event.down || event.name != "escape" ||
      grid.rows == 0)
    return false;
  if (Document *const document = _documents.empty() ? nullptr : &_documents[_shown];
      document && document->anchor != document->caret)
    document->anchor = document->caret;
  else
    frame.commands().send("focus");
  return true;
}

// Typed text goes in at the caret, and a key moves the caret, selecting while shift is
// held, changes the text, or with control copies, cuts or pastes, selects the whole file,
// makes the rows comments or takes that back, or takes the last edit back, with shift too
// makes it again; any other does nothing here. With no room it takes none.
void Text::edit(VP::InputPort &input, const VP::Event &event, const Grid &grid) {
  if (event.kind == VP::Event::Kind::key && event.name == "shift")
    _shift = event.down;
  if (event.kind == VP::Event::Kind::key && event.name == "control")
    _control = event.down;
  if (grid.rows == 0 || _documents.empty() ||
      (event.kind == VP::Event::Kind::key && !event.down))
    return;
  Document &document = _documents[_shown];
  // Up and down step through the rows shown, which a file opened or an edit just changed.
  fit(document, grid);
  const bool changed = document.changed;
  const std::size_t rows = document.lines.size();
  if (event.kind == VP::Event::Kind::text) {
    Change change = before_edit(document);
    // Letters past ASCII go in too, so a file saves what was typed (F-276), as the
    // terminal keeps them (F-270): the font draws each byte of one as ?, and the caret
    // steps over it whole (before, after). Control codes go in none.
    for (const char typed : event.name)
      if ((typed >= VP_VIEW::first_printable && typed <= VP_VIEW::last_printable) ||
          static_cast<unsigned char>(typed) >= past_ascii)
        insert(document, std::string_view(&typed, 1));
    keep(document, std::move(change), rows, event.name);
  } else if (_control && event.name == undo_key) {
    undo(document, _shift);
  } else if (_control && event.name == select_all_key) {
    document.anchor = {};
    document.caret = {rows - 1, document.lines.back().size()};
    return; // the rows shown stay, as other editors leave them
  } else if (const std::optional<Spot> to = moved(document, event.name, grid)) {
    document.caret = *to;
    if (!_shift)
      document.anchor = *to;
  } else if (Change change = before_edit(document);
             (_control && clip(input, document, event.name)) ||
             (_control && event.name == comment_key && commented(document)) ||
             changed_by(document, event.name, _control)) {
    keep(document, std::move(change), rows, {});
  } else {
    return;
  }
  _follow = true;
  if (document.changed != changed)
    name_tabs();
}

// Control with c copies the selection, with x cuts it and with v pastes in its place;
// false for any other key. With nothing selected, a copy or a cut leaves the clipboard
// as it was, and an empty clipboard pastes nothing.
bool Text::clip(VP::InputPort &input, Document &document, std::string_view key) const {
  const auto [from, to] = selection(document);
  if ((key == "c" || key == "x") && from != to)
    input.copy(selected(document));
  if (key == "x")
    erase(document, from, to);
  else if (const std::string pasted = key == "v" ? input.clipboard() : "";
           !pasted.empty())
    insert(document, pasted);
  return key == "c" || key == "x" || key == "v";
}

// Where a key moves the caret: a character, a row shown or a page over, to the cell
// nearest the one it was at, or to the start or the end of the row shown, and pressed
// there to its file's row's, as an editor's home and end reach a wrapped row's; with
// control, left and right a word over, as far as control with backspace and delete take,
// or at a row's start or end past its break. Without shift, left and right leave a
// selection at its start or its end.
std::optional<Spot>
Text::moved(const Document &document, std::string_view key, const Grid &grid) const {
  const Spot caret = document.caret;
  const auto [from, to] = selection(document);
  const bool selected = from != to && !_shift;
  const std::size_t rows = key.starts_with("page") ? grid.rows : 1;
  const std::string &row = document.lines[caret.row];
  const std::size_t shown = piece_of(document, caret);
  const Piece &piece = document.pieces[shown];
  const std::size_t cell = piece.indent + caret.column - piece.from;
  const std::size_t last = last_place(document, piece);
  if (key == "left" && _control && caret.column > 0)
    return Spot{caret.row, word_before(row, caret.column)};
  if (key == "right" && _control && caret.column < row.size())
    return Spot{caret.row, word_after(row, caret.column)};
  if (key == "left")
    return selected ? from : before(document, caret);
  if (key == "right")
    return selected ? to : after(document, caret);
  if (key == "up" || key == "page_up")
    return spot_on(document, shown - std::min(shown, rows), cell);
  if (key == "down" || key == "page_down")
    return spot_on(document, std::min(shown + rows, document.pieces.size() - 1), cell);
  if (key == "home")
    return Spot{caret.row, caret.column == piece.from ? 0 : piece.from};
  if (key == "end")
    return Spot{caret.row, caret.column == last ? row.size() : last};
  return std::nullopt;
}

// The file shown, a Label a row, over its ground, the selection and, in focus, the caret.
// With no file or no room it writes nothing, so it costs no draw.
void Text::lay_out(VP::Cook &frame, const Grid &grid) {
  if (_documents.empty() || grid.rows == 0) {
    frame.write(_rects, 0);
    frame.write(_labels, 0);
    frame.write(_characters, 0);
    return;
  }
  Document &document = _documents[_shown];
  follow(document);
  const std::size_t top = document.scroll.first();
  const std::size_t left = document.columns.first();
  const std::size_t rows = std::min(grid.rows, document.pieces.size() - top);
  const std::span<VP_VIEW::Rect> rects = frame.write(_rects);
  rects[0] = {.offset = _area->offset,
              .extent = _area->extent,
              .role = VP_VIEW::role("background")};
  std::size_t count = 1;
  count += ground(document, grid, rows, rects.subspan(count));
  count += select(document, grid, rows, rects.subspan(count));
  const std::size_t shown = piece_of(document, document.caret);
  const Piece &piece = document.pieces[shown];
  // At the end of a wrapped row that fills the columns, it stands at their edge.
  const std::size_t cell = piece.indent + document.caret.column - piece.from;
  if (focused() && shown >= top && shown < top + rows && cell >= left &&
      cell <= left + grid.columns) {
    const glm::ivec2 at = cell_at(grid, shown - top, cell - left);
    if (_blink.shows(frame.index(), at, !_typed->to(_name).empty()))
      rects[count++] = {.offset = at,
                        .extent = {Caret::width, static_cast<std::uint32_t>(grid.cell.y)},
                        .role = VP_VIEW::role("accent")};
  }
  for (const Scroll *scroll : {&document.scroll, &document.columns})
    if (const std::optional<VP_VIEW::Rect> thumb = scroll->thumb(scroll->track(*_area)))
      rects[count++] = *thumb;
  frame.write(_rects, count);
  write_lines(frame, document, grid, rows);
}

// The first row and column shown, scrolled so the caret shows once it moved; the wheel
// alone may leave it out of view. Where a jump or a find put it shows with the rows
// around it, not at the edge a key would scroll it to.
void Text::follow(Document &document) {
  const bool landing = std::exchange(_landing, false);
  if (!std::exchange(_follow, false))
    return;
  const std::size_t row = piece_of(document, document.caret);
  if (landing)
    document.scroll.land(row);
  else
    document.scroll.show(row);
  document.columns.show(document.caret.column);
}

// A Rect a row shown that the conversation ai /diff opened the file from wrote, as wide
// as the columns, so a run of them reads as one block.
std::size_t Text::ground(const Document &document,
                         const Grid &grid,
                         std::size_t rows,
                         std::span<VP_VIEW::Rect> rects) const {
  std::size_t count = 0;
  for (std::size_t shown = 0; shown < rows && !document.grounds.empty(); ++shown)
    if (document.grounds[document.pieces[document.scroll.first() + shown].row])
      rects[count++] = {.offset = cell_at(grid, shown, 0),
                        .extent = extent_of(grid, grid.columns),
                        .role = VP_VIEW::role("added")};
  return count;
}

// A Rect a row shown, behind the part of it selected, a row's break as one cell more
// after its last piece.
std::size_t Text::select(const Document &document,
                         const Grid &grid,
                         std::size_t rows,
                         std::span<VP_VIEW::Rect> rects) const {
  const auto [from, to] = selection(document);
  const std::size_t left = document.columns.first();
  std::size_t count = 0;
  for (std::size_t shown = 0; shown < rows && from != to; ++shown) {
    const Piece &piece = document.pieces[document.scroll.first() + shown];
    const std::size_t row = piece.row;
    if (row < from.row || row > to.row)
      continue;
    const std::size_t start = piece.from + left;
    const std::size_t past = piece.to + (piece.ends ? 1 : 0);
    const std::size_t first = std::max(row == from.row ? from.column : 0, start);
    const std::size_t end = std::min(
        {row == to.row ? to.column : past, past, start + grid.columns - piece.indent});
    if (first < end)
      rects[count++] = {.offset = cell_at(grid, shown, piece.indent + first - start),
                        .extent = extent_of(grid, end - first),
                        .role = VP_VIEW::role("selection")};
  }
  return count;
}

// The rows and the columns the bars scroll over, as the file and the area are now: its
// rows found anew once an edit came, or for a file that wraps once the columns changed,
// as a resize or the zoom changes them, the row shown first staying first.
void Text::fit(Document &document, const Grid &grid) {
  const Piece top =
      document.pieces.empty() ? Piece{} : document.pieces[document.scroll.first()];
  const bool edited = std::exchange(document.restyle, false);
  if (edited)
    document.compared = false;
  if (edited || (document.wraps && document.wrapped_to != grid.columns))
    measure(document, grid.columns);
  const std::size_t rows = document.pieces.size();
  document.scroll.fit(rows, grid.rows, rows - 1);
  document.scroll.move(static_cast<float>(piece_of(document, {top.row, top.from})) -
                       static_cast<float>(document.scroll.first()));
  // A column past the widest row, where the caret goes at its end.
  const std::size_t columns = document.widest + 1;
  document.columns.fit(columns, grid.columns, columns - std::min(columns, grid.columns));
}

// What each row starts inside, as a block comment, the widest row and the pieces each
// shows, wrapped to the columns where the file wraps, from the file's top, once an edit
// came or those columns changed, so a frame scans only the rows it shows.
void Text::measure(Document &document, std::size_t columns) {
  document.inside.assign(document.lines.size(), Open::none);
  document.widest = 0;
  document.pieces.clear();
  document.wrapped_to = columns;
  Open open = Open::none;
  for (std::size_t row = 0; row < document.lines.size(); ++row) {
    document.inside[row] = open;
    if (!document.wraps)
      document.widest = std::max(document.widest, document.lines[row].size());
    wrap_row(document.lines[row], row, document.wraps ? columns : 0, document.pieces);
    open = scan(document.lines[row],
                document.syntax,
                open,
                [](std::size_t, std::size_t, std::uint32_t) {});
  }
}

// The file as the last commit holds it, as the git-status part hands it on; null for one
// it told of not, as one git ignores.
const VP_VIEW::Committed *Text::commit_of(const Document &document) const {
  return _git ? _git->commit_of(document.path) : nullptr;
}

// What the margin says of each row, against the disk and the last commit, once an edit
// came, a save made the text the disk's, or a commit holds another: so a frame in which
// nothing changed compares a few bytes. A text's last row, empty past its last break, is
// none of the rows git counts.
void Text::compare(Document &document) {
  const VP_VIEW::Committed *const commit = commit_of(document);
  const std::string_view blob =
      commit ? std::string_view(commit->blob) : std::string_view();
  if (document.compared && document.compared_blob == blob &&
      document.compared_changed == document.changed)
    return;
  document.compared = true;
  document.compared_blob = blob;
  document.compared_changed = document.changed;
  document.signs.clear();
  document.gone_rows.clear();
  document.grounds.clear();
  _told_file.clear();
  if (document.disk.size() > compared_most)
    return;
  const std::vector<std::string_view> rows = rows_typed(document);
  if (!document.standing.empty()) {
    std::vector<std::string_view> was = VP::rows_in(document.standing);
    std::vector<bool> marks;
    for (std::string_view &row : was) {
      marks.push_back(row.starts_with('+'));
      row.remove_prefix(std::min<std::size_t>(row.size(), 1));
    }
    document.grounds = carried(marks, differing(was, rows), document.lines.size());
  }
  const std::vector<Hunk> unsaved = unsaved_of(document);
  // The person may settle a row both changed by typing the disk's.
  if (!document.clashes.empty()) {
    settle(document.clashes, unsaved);
    if (document.clashes.empty())
      name_tabs();
  }
  std::vector<Hunk> uncommitted;
  if (commit)
    uncommitted = differing(VP::rows_in(commit->text), rows);
  if (unsaved.empty() && uncommitted.empty())
    return;
  document.gone_rows = commit ? uncommitted : unsaved;
  document.signs =
      signs_of(document.lines.size(), unsaved, uncommitted, document.gone_rows);
}

// The row whose number or signs the pointer is on, where rows went; none for any other
// place, or while a drag selects.
std::optional<std::size_t> Text::gone_under(const Document &document,
                                            const Grid &grid) const {
  const glm::vec2 inside = _pointer - glm::vec2(grid.numbers);
  const glm::vec2 room(grid.origin.x - grid.numbers.x,
                       static_cast<std::int32_t>(grid.rows) * grid.cell.y);
  if (_dragging || document.signs.empty() || inside.x < 0.0f || inside.y < 0.0f ||
      inside.x >= room.x || inside.y >= room.y)
    return std::nullopt;
  const std::size_t shown =
      document.scroll.first() +
      static_cast<std::size_t>(inside.y / static_cast<float>(grid.cell.y));
  if (shown >= document.pieces.size() || !document.signs[document.pieces[shown].row].gone)
    return std::nullopt;
  return document.pieces[shown].row;
}

// While the pointer is there, the rows that went, under one saying since when, beside it;
// none otherwise. Found once a row, so a tip that stays costs a frame its place alone.
void Text::tell_gone(const Grid &grid) {
  const std::optional<std::size_t> row = _documents.empty() || grid.rows == 0
                                             ? std::nullopt
                                             : gone_under(_documents[_shown], grid);
  if (!row) {
    _tip->clear();
    *_tip_place = {};
    _told_file.clear();
    return;
  }
  const Document &document = _documents[_shown];
  if (_told_file != document.path || _told_row != *row) {
    _told_file = document.path;
    _told_row = *row;
    const VP_VIEW::Committed *const commit = commit_of(document);
    const std::vector<std::string_view> was =
        VP::rows_in(commit ? commit->text : document.disk);
    _tip->assign(1, {.role = VP_VIEW::role("muted")});
    for (const Hunk &hunk : document.gone_rows)
      if (gone_at(hunk, document.signs.size()) == *row)
        for (std::size_t gone = hunk.was; gone < hunk.was_end; ++gone)
          _tip->push_back(
              {.label = std::string(was[gone]), .role = VP_VIEW::role("error")});
    const std::size_t count = _tip->size() - 1;
    _tip->front().label = std::format("{} row{} gone since the last {}",
                                      count,
                                      count == 1 ? "" : "s",
                                      commit ? "commit" : "save");
    cut_tip(*_tip, _area->extent.y / static_cast<std::uint32_t>(grid.cell.y) - 2);
  }
  *_tip_place = tip_place(*_tip, grid.cell, _pointer, *_area);
}

// A Label a run of one role in a row shown, holding the bytes of it that fit from the
// first column shown, after a Label of the row's number and its signs on its first piece,
// as the numbers count the file's rows; what the room lacks is cut.
void Text::write_lines(VP::Cook &frame,
                       const Document &document,
                       const Grid &grid,
                       std::size_t rows) {
  Labels written{frame.write(_labels),
                 frame.write(_characters),
                 static_cast<float>(_font->font.cell.x)};
  const std::size_t left = document.columns.first();
  const std::size_t room = written.characters.size();
  for (std::size_t shown = 0; shown < rows; ++shown) {
    const Piece &piece = document.pieces[document.scroll.first() + shown];
    const std::size_t row = piece.row;
    if (piece.from == 0) {
      write_number(written, grid, shown, row + 1, row == document.caret.row);
      if (!document.signs.empty())
        write_signs(written, grid, shown, document.signs[row]);
    }
    const std::string_view line = document.lines[row];
    const std::size_t start = piece.from + left;
    const std::size_t right = std::min(piece.to, start + grid.columns - piece.indent);
    const std::uint32_t first = written.label_count; // the row's first Label
    bool cut = false; // a run the room lacked, so no later one joins a Label past it
    scan(line,
         document.syntax,
         document.inside[row],
         [&](std::size_t from, std::size_t to, std::uint32_t role) {
           from = std::max(from, start);
           to = std::min({to, right, from + room - written.character_count});
           if (!cut && from < to)
             cut =
                 !write_run(written,
                            grid,
                            first,
                            {.offset = cell_at(grid, shown, piece.indent + from - start),
                             .role = role},
                            line.substr(from, to - from));
         });
  }
  frame.write(_labels, written.label_count);
  frame.write(_characters, written.character_count); // the used length glyphs draws
}

// caret: the file it shows, from where vulpen started, at the caret's row counted from
// one, as path:row, so a press on it in a terminal goes there, and the caret's column;
// with a selection, its first and last place and its rows whole, up to the most. One
// showing no file answers so, as the graph's selected answers nothing is selected.
void Text::tell_caret(VP::Call &call) const {
  if (_documents.empty())
    return call.reply(std::format("{} shows no file", _name));
  const Document &document = _documents[_shown];
  call.reply(std::format("{}:{}, column {}{}{}",
                         from_start(document.path),
                         document.caret.row + 1,
                         document.caret.column + 1,
                         document.unnamed ? ", with no name yet" : "",
                         document.changed ? ", with changes not written" : ""));
  if (document.anchor == document.caret)
    return;
  const Spot first = std::min(document.anchor, document.caret);
  const Spot last = std::max(document.anchor, document.caret);
  call.reply(std::format("selects {}:{} to {}:{}",
                         first.row + 1,
                         first.column + 1,
                         last.row + 1,
                         last.column + 1));
  const std::size_t end =
      std::min({last.row + 1, first.row + caret_rows_most, document.lines.size()});
  for (std::size_t row = first.row; row < end; ++row)
    call.reply(std::format("{:>6}  {}", row + 1, document.lines[row]));
  if (last.row + 1 > end)
    call.reply(std::format("and {} rows more", last.row + 1 - end));
}

// Every editor's saves, as the contract hands them, so an editor another module builds
// answers too, the newest last; a line saying none where none saved yet (RV10).
void Text::tell_saves(VP::Call &call) const {
  std::vector<VP_VIEW::Save> saves;
  for (const VP_VIEW::Editor *const editor : *_editors) {
    const std::span<const VP_VIEW::Save> each = editor->saves();
    saves.insert(saves.end(), each.begin(), each.end());
  }
  if (saves.empty())
    return call.reply("no editor saved a file in this run");
  std::ranges::stable_sort(saves, {}, &VP_VIEW::Save::at);
  for (const VP_VIEW::Save &save : saves)
    call.reply(std::format("{}, saved at {:%FT%TZ}",
                           from_start(save.path),
                           std::chrono::sys_time<std::chrono::milliseconds>(
                               std::chrono::milliseconds(save.at))));
}

// The rows of a file typed and not written, as a diff from the disk's to them, each under
// where it is in both, so an agent about to change that file leaves them be; what changed
// on disk since comes in first, so the rows count from the file as it is.
void Text::tell_unsaved(VP::Call &call, std::string_view path) {
  follow(call.files(), call.commands());
  const auto found = std::ranges::find(_documents, path, &Document::path);
  if (!found->unnamed && !found->gone && found->changed &&
      there(call.files(), found->path)) {
    const std::string disk = call.files().read(found->path);
    const auto at = static_cast<std::size_t>(found - _documents.begin());
    if (!disk.empty() && disk != found->disk && take_disk(*found, disk))
      call.reply(show_both(call.files(), at));
  }
  const Document &document = *std::ranges::find(_documents, path, &Document::path);
  if (!document.changed)
    return call.reply(
        std::format("{} holds nothing typed and not written", from_start(path)));
  call.reply(std::format("{} holds rows typed and not written:", from_start(path)));
  const std::string rows =
      told(VP::rows_in(document.disk), rows_typed(document), unsaved_of(document), 0);
  for (const std::string_view row : VP::rows_in(rows))
    call.reply(std::string(row));
}

// The editor as the text part it is, as every editor of a chain is one, for what the
// editors' contract leaves out.
Text &text_of(VP_VIEW::Editor &editor) {
  return dynamic_cast<Text &>(editor);
}

// Only the last of the chain registers commands, for the editors it was handed and
// itself: write, find, jump and tab new act on the editor in focus, or the one in focus
// last, of the desk shown, and close and tab show on the editor holding the file named,
// or with none on that one. Write with a file saves the file shown there, unless another
// tab holds it. A file the param names opens first, so a script's line after open finds
// it; one another desk holds waits for the cook, which refuses it, as this line is
// another's.
void Text::command(VP::Call &call) {
  const auto view_of = [&](std::string_view name) { return call.view(name); };
  const std::string current(call.commands().current());
  VP_VIEW::Editor *const shown = target(view_of, current);
  const auto acted_on = [&]() -> VP_VIEW::Editor & {
    if (!shown)
      throw std::runtime_error(desk_left_out(_kind, _kind));
    return *shown;
  };
  if (_opening && held_elsewhere(view_of, current, _file).empty()) {
    _opening = false;
    route(call.files(), shown ? shown : this);
  }
  if ((call.is(_write) || call.is(_write_force)) && call.arguments().empty()) {
    acted_on().write(call, call.is(_write_force));
  } else if (call.is(_write) || call.is(_write_force)) {
    const std::string_view path = call.arguments().front();
    const VP_VIEW::Editor *const holding = holder(path);
    VP_VIEW::Editor &writing = acted_on();
    if (holding && (holding != &writing || writing.shown() != path))
      throw std::runtime_error(
          std::format("{} is open in an editor: write saves it as its "
                      "tab shows it, and close closes it",
                      path));
    text_of(writing).write_as(call, path, call.is(_write_force));
  } else if (call.is(_new_tab)) {
    VP_VIEW::Editor *const editor =
        call.arguments().empty() ? &acted_on() : holder_named(call.arguments().front());
    if (!editor)
      throw std::runtime_error(
          std::format("{} is no editor: tab new takes a text node, as the focus names it",
                      call.arguments().front()));
    text_of(*editor).open_unnamed(unnamed_path(call, *editor));
    call.reply(std::format("opened {} in {}, with no name yet: write <file> saves it",
                           std::filesystem::path(editor->shown()).filename().string(),
                           editor->name()));
  } else if (call.is(_show_tab)) {
    const std::string_view path = call.arguments().front();
    VP_VIEW::Editor *const editor = holder(path);
    if (!editor)
      throw std::runtime_error(
          std::format("{} is not open in an editor; open opens a file", path));
    editor->show(call.files(), path, {});
    call.reply(std::format("showed {} in {}",
                           std::filesystem::path(path).filename().string(),
                           editor->name()));
  } else if (call.is(_close) || call.is(_close_force) || call.is(_close_left) ||
             call.is(_close_right) || call.is(_close_all)) {
    const std::string_view named =
        call.arguments().empty() ? std::string_view() : call.arguments().front();
    // A folder, whose closing / comes as \ on Windows.
    if (call.is(_close_all) && !named.empty() &&
        !std::filesystem::path(named).has_filename())
      return close_inside(call, named);
    VP_VIEW::Editor *const editor = named.empty() ? &acted_on() : holder(named);
    if (!editor)
      throw std::runtime_error(std::format("{} is not open in an editor", named));
    if (call.is(_close_left) || call.is(_close_right) || call.is(_close_all))
      editor->close_beside(call,
                           named,
                           call.is(_close_left)    ? VP_VIEW::Beside::left
                           : call.is(_close_right) ? VP_VIEW::Beside::right
                                                   : VP_VIEW::Beside::all);
    else
      editor->close(call, named, call.is(_close_force));
    if (!_file.empty() && !holder(_file))
      unname(call.commands());
  } else if (call.is(_find)) {
    acted_on().find(call);
  } else if (call.is(_jump)) {
    jump(call, acted_on());
  } else if (call.is(_caret)) {
    if (!shown)
      call.reply("no editor of the desk shown shows a file");
    else
      text_of(*shown).tell_caret(call);
  } else if (call.is(_saves)) {
    tell_saves(call);
  } else if (call.is(_unwritten)) {
    const std::string path(call.arguments().empty() ? acted_on().shown()
                                                    : call.arguments().front());
    if (VP_VIEW::Editor *const editor = holder(path))
      text_of(*editor).tell_unsaved(call, path);
    else
      call.reply(path.empty()
                     ? "no file is open"
                     : std::format("{} is not open in an editor", from_start(path)));
  } else if (call.is(_move)) {
    const std::span<const std::string_view> files = call.arguments();
    VP_VIEW::Editor *const editor = holder(files[0]);
    if (!editor || !editor->holds(files[1]))
      throw std::runtime_error(std::format("{} and {} are not open in one editor; a tab "
                                           "moves among its editor's",
                                           files[0],
                                           files[1]));
    editor->move(files[0], files[1]);
    call.reply(std::format("moved the tab of {} to the place of {}", files[0], files[1]));
  }
}

// The file shown stays shown, wherever it goes.
void Text::move(std::string_view path, std::string_view to) {
  const auto at = [&](std::string_view named) {
    return static_cast<std::size_t>(
        std::ranges::find(_documents, named, &Document::path) - _documents.begin());
  };
  const std::size_t from = at(path);
  const std::size_t place = at(to);
  const std::string shown = _documents[_shown].path;
  if (from < place)
    std::rotate(_documents.begin() + static_cast<std::ptrdiff_t>(from),
                _documents.begin() + static_cast<std::ptrdiff_t>(from) + 1,
                _documents.begin() + static_cast<std::ptrdiff_t>(place) + 1);
  else
    std::rotate(_documents.begin() + static_cast<std::ptrdiff_t>(place),
                _documents.begin() + static_cast<std::ptrdiff_t>(from),
                _documents.begin() + static_cast<std::ptrdiff_t>(from) + 1);
  _shown = at(shown);
  name_tabs();
}

const std::string &Text::name() const {
  return _name;
}

const std::optional<std::string> &Text::project() const {
  return _project;
}

std::span<const VP_VIEW::Save> Text::saves() const {
  return _saved;
}

// A save, named once, at its newest, as the person may save a file many times while a
// line of claude's runs.
void Text::keep_save(std::string_view path) {
  std::erase_if(_saved, [&](const VP_VIEW::Save &save) { return save.path == path; });
  if (_saved.size() == saves_kept)
    _saved.erase(_saved.begin());
  _saved.push_back({.path = std::string(path),
                    .at = std::chrono::duration_cast<std::chrono::milliseconds>(
                              std::chrono::system_clock::now().time_since_epoch())
                              .count()});
}

std::string_view Text::kind() const {
  return _kind;
}

bool Text::holds(std::string_view path) const {
  return std::ranges::find(_documents, path, &Document::path) != _documents.end();
}

std::size_t Text::count() const {
  return _documents.size();
}

std::string_view Text::shown() const {
  return _documents.empty() ? std::string_view() : _documents[_shown].path;
}

bool Text::changed() const {
  return !_documents.empty() && _documents[_shown].changed;
}

const VP_VIEW::Items &Text::tabs() const {
  return *_tabs;
}

std::string_view Text::unsaved() const {
  return _unsaved;
}

void Text::show(VP::FilePort &files, std::string_view path, VP::File watched) {
  open(files, path, watched);
}

std::span<const std::string> Text::rows() const {
  return _documents.empty() ? std::span<const std::string>() : _documents[_shown].lines;
}

std::pair<std::size_t, std::size_t> Text::caret() const {
  if (_documents.empty())
    return {};
  return {_documents[_shown].caret.row, _documents[_shown].caret.column};
}

void Text::reveal(VP::FilePort &files,
                  std::string_view path,
                  std::size_t row,
                  std::size_t column,
                  std::size_t length) {
  open(files, path, {});
  Document &document = _documents[_shown];
  document.anchor = at(document, row, column);
  document.caret = at(document, row, column + length);
  _landing = true;
}

// A place given as path:row, or path:row:column, as jump answers one and a build's errors
// name one, the row counted from one, the path from where the line was typed; none for
// a word of any other form. A path naming no file there is refused, naming it, as a
// line typed at a place no file is.
std::optional<Source> place_given(VP::Call &call, std::string_view word) {
  std::array<std::size_t, 2> numbers{};
  std::size_t given = 0;
  for (; given < numbers.size(); ++given) {
    const std::size_t colon = word.rfind(':');
    if (colon == std::string_view::npos)
      break;
    const std::string_view digits = word.substr(colon + 1);
    const auto [past, failed] =
        std::from_chars(digits.data(), digits.data() + digits.size(), numbers[given]);
    if (digits.empty() || failed != std::errc() || past != digits.data() + digits.size())
      break;
    word = word.substr(0, colon);
  }
  if (given == 0 || word.empty() || numbers[given - 1] == 0)
    return std::nullopt;
  const std::filesystem::path path(call.resolved(word));
  const std::vector<std::string> beside = call.files().list(path.parent_path().string());
  if (std::ranges::find(beside, path.filename().string()) == beside.end())
    throw std::runtime_error(std::format("no file {} is there", word));
  return Source{.file = path.string(),
                .row = numbers[given - 1] - 1,
                .column =
                    given == 2 ? numbers[0] - std::min<std::size_t>(numbers[0], 1) : 0};
}

// What a word given, or the caret of the editor given, the one in focus, or in focus
// last, of the desk shown, stands in: a path, as an include's or a link's, the file it
// names, from the file's folder or one holding it, as an include reaches, else from this
// part's folder or one holding it, as the engine's headers are reached from a project, or
// a folder, which the graph shows; a manifest's recipe, its manifest; else the name's
// next source: the places a file declares or defines it, the file shown first, as typed
// so far, then those it includes, theirs in turn, include_depth deep, then those beside
// it, each once. The one after the source the caret stands at shows, round to the first,
// in the editor holding its file, or in that one, which takes the focus; while the caret
// stands at one the jump before found, it goes on among those, so jump again steps
// through the sources found from where it began.
void Text::jump(VP::Call &call, VP_VIEW::Editor &editor) {
  // A place given in quotes, as a path with a blank comes, read without them.
  if (!call.arguments().empty())
    if (const std::optional<Source> place =
            place_given(call, VP::unquoted(call.arguments().front())))
      return show_source(call, editor, *place);
  const std::string file(editor.shown());
  if (file.empty())
    throw std::runtime_error("no file is open");
  const std::span<const std::string> rows = editor.rows();
  const auto [row, column] = editor.caret();
  const std::string_view line = rows[row];
  const std::filesystem::path folder = std::filesystem::path(file).parent_path();
  const Syntax syntax = syntax_of(file);
  std::map<std::string, std::vector<std::string>> names;
  Listed listed(call.files(), names);
  std::string name;
  if (!call.arguments().empty()) {
    name = call.arguments().front();
  } else if (std::string path = named_path(listed, folder, line, column, syntax);
             !path.empty() ||
             !(path = named_path(listed, _library, line, column, syntax)).empty()) {
    const std::filesystem::path named(path);
    const std::vector<std::string> &beside = listed.names(named.parent_path().string());
    if (std::ranges::find(beside, named.filename().string() + '/') != beside.end())
      call.commands().send(std::format("open {}", VP::quoted(path + '/')));
    else
      show_source(call, editor, {.file = std::move(path)});
    return;
  } else if (const auto found = name_at(line, column)) {
    name = syntax == Syntax::keyed && !path_at(line, column).empty()
               ? std::string(path_at(line, column))
               : std::string(line.substr(found->first, found->second - found->first));
  } else {
    throw std::runtime_error("the caret stands in no name and no path");
  }
  const auto at = [&](const Source &source) {
    return source.file == file && source.row == row && source.column <= column &&
           column <= source.column + source.length;
  };
  if (name != _jumped || std::ranges::none_of(_found_last, at)) {
    _found_last = sources(call.files(), listed, file, rows, name);
    _jumped = name;
  }
  const std::vector<Source> &found = _found_last;
  if (found.empty())
    throw std::runtime_error(std::format(
        "no place the file, those it includes or those beside it declare {}", name));
  const auto here = std::ranges::find_if(found, at);
  if (here != found.end() && found.size() == 1)
    throw std::runtime_error(std::format("{} is declared here alone", name));
  const bool round = here == found.end() || here + 1 == found.end();
  show_source(call, editor, round ? found.front() : *(here + 1));
}

// The files jump looks in, each once, with its lines, while there is room.
struct Looked {
  std::vector<std::string> paths;
  std::vector<std::vector<std::string>> lines;

  // One more, unless it is looked in already, a folder, gone or past source_largest.
  void add(VP::FilePort &files, const std::string &path) {
    if (path.empty() || paths.size() >= source_room ||
        std::ranges::find(paths, path) != paths.end())
      return;
    std::string text;
    try {
      text = files.read(path);
    } catch (const std::runtime_error &) {
      return; // a folder, or gone
    }
    if (text.size() > source_largest)
      return;
    paths.push_back(path);
    lines.push_back(lines_of(text));
  }

  // The places they declare or define the name, in the order they were looked in.
  std::vector<Source> declaring(std::string_view name) const {
    std::vector<Source> found;
    for (std::size_t at = 0; at < paths.size(); ++at)
      for (std::size_t line = 0; line < lines[at].size(); ++line)
        if (const auto declared = declares(lines[at][line], name, syntax_of(paths[at])))
          found.push_back({.file = paths[at],
                           .row = line,
                           .column = declared->first,
                           .length = declared->second});
    return found;
  }
};

// The places the files declare or define the name, in the order jump looks in them.
std::vector<Source> Text::sources(VP::FilePort &files,
                                  Listed &listed,
                                  const std::string &file,
                                  std::span<const std::string> rows,
                                  std::string_view name) const {
  Looked looked{.paths = {file},
                .lines = {std::vector<std::string>(rows.begin(), rows.end())}};
  for (std::size_t from = 0, depth = 0; depth < include_depth; ++depth) {
    const std::size_t to = looked.paths.size();
    for (std::size_t at = from; at < to; ++at)
      for (const std::string &line : looked.lines[at])
        if (const std::string_view header = included(line); !header.empty()) {
          const std::string beside =
              resolved(listed,
                       std::filesystem::path(looked.paths[at]).parent_path(),
                       header,
                       true);
          looked.add(files,
                     beside.empty() ? resolved(listed, _library, header, true) : beside);
        }
    from = to;
  }
  const std::filesystem::path folder = std::filesystem::path(file).parent_path();
  for (const std::string &beside : listed.names(folder.string()))
    if (!beside.ends_with('/') && syntax_of(beside) == syntax_of(file))
      looked.add(files, (folder / beside).generic_string());
  return looked.declaring(name);
}

// In the editor holding its file, or in the one jump acted on, which takes the focus;
// refused while an editor of another desk holds it.
void Text::show_source(VP::Call &call, VP_VIEW::Editor &editor, const Source &source) {
  if (const std::string refused =
          held_elsewhere([&](std::string_view name) { return call.view(name); },
                         call.commands().current(),
                         source.file);
      !refused.empty())
    throw std::runtime_error(refused);
  VP_VIEW::Editor *const holding = holder(source.file);
  VP_VIEW::Editor &showing = holding ? *holding : editor;
  showing.reveal(call.files(), source.file, source.row, source.column, source.length);
  // The file param names it, as open does, so the log keeps what shows, and open names
  // the file it named before as a change.
  call.commands().send(
      std::format("{}: param set {} file {}", _view, _name, VP::quoted(source.file)));
  if (showing.name() != _typed->focus)
    call.commands().send(std::format("{}: focus {}", _view, showing.name()));
  call.reply(std::format("{}:{}", from_start(source.file), source.row + 1));
}

// The editor the chain's commands act on, as chain_target picks it: the one in focus, or
// in focus last, of the desk shown, else that desk's first, so a file opened as it shows
// goes where a person looks; none while that desk left its editor out.
template <class Find>
VP_VIEW::Editor *Text::target(const Find &view_of, std::string_view current) {
  return chain_target(
      *_editors,
      [&](std::string_view name) { return holder_named(name); },
      {_typed->focus, _last},
      view_of,
      current);
}

// The editor holding the file; none for none.
VP_VIEW::Editor *Text::holder(std::string_view path) const {
  const auto found = std::ranges::find_if(
      *_editors, [&](const VP_VIEW::Editor *editor) { return editor->holds(path); });
  return found == _editors->end() ? nullptr : *found;
}

// The editor of that name; none for none.
VP_VIEW::Editor *Text::holder_named(std::string_view name) const {
  const auto found = std::ranges::find_if(
      *_editors, [&](const VP_VIEW::Editor *editor) { return editor->name() == name; });
  return found == _editors->end() ? nullptr : *found;
}

// The file its param names: the last of the chain shows it in the editor holding it, or
// else in the one given, the chain's target, as a file is open in one editor at a time,
// one of the desk shown, as held_elsewhere refuses the others first, or itself while that
// desk holds none, as a replay names the file; any other text node in itself.
void Text::route(VP::FilePort &files, VP_VIEW::Editor *into) {
  if (!_head) {
    open(files, _file, _watched);
    return;
  }
  VP_VIEW::Editor *const holding = holder(_file);
  (holding ? holding : into)->show(files, _file, _watched);
}

// Refused while an editor of another desk than the one shown holds the file, as a file
// is open in one editor at a time (A01) and shows only in that one's desk: naming the
// desk and the line that goes there, so the person closes it there first. Empty while no
// editor holds it, or one of the desk shown does, and for any text node but the last of
// the chain, which routes the files open names.
template <class Find>
std::string Text::held_elsewhere(const Find &view_of,
                                 std::string_view current,
                                 std::string_view path) const {
  const VP_VIEW::Editor *const holding = _head ? holder(path) : nullptr;
  if (!holding || desk_holds(view_of, holding->project(), current))
    return {};
  return open_elsewhere(path, *holding->project());
}

// The files of an editor whose node left the view, as the desks part takes away the desk
// of a project that closed, come to the last of the chain, changes and all, so a close
// never loses typed text (A02): the node goes at the next build, after the cook that
// sees it gone, as the desks part cooks before the editors it seats. A node of the view
// that holds the editor but not the last, as its desk, says it stays. The last's own, as
// its desk goes where the start desk left its editor out, come to the nearest before it
// that stays, the last once the chain closes over it; with none, nothing can keep them.
// Each editor of a chain is a text node, as only the text part is one.
void Text::take_going(const VP::View &own) {
  const auto stays = [&](const Text &editor, const Text &beside) {
    return std::ranges::any_of(own.nodes, [&](const VP::Node &node) {
      return VP::within(editor._name, node.name) && !VP::within(beside._name, node.name);
    });
  };
  Text *into = this;
  for (auto before = std::next(_editors->rbegin()); before != _editors->rend(); ++before)
    if (auto *const text = dynamic_cast<Text *>(*before); text && stays(*text, *this)) {
      if (!stays(*this, *text))
        into = text;
      break;
    }
  for (VP_VIEW::Editor *const editor : *_editors) {
    auto *const going = dynamic_cast<Text *>(editor);
    if (!going || going == into || going->_documents.empty() || stays(*going, *into))
      continue;
    for (Document &document : going->_documents)
      if (!into->holds(document.path)) {
        document.restyle = true;
        into->_documents.push_back(std::move(document));
      }
    going->_documents.clear();
    going->_shown = 0;
    going->name_tabs();
    into->name_tabs();
  }
}

// The rows a conversation wrote of a file ai /diff just opened, as its bridge wrote them:
// for the editor of the chain holding the file, once it does. Only one written while this
// runs, as an older one answers a line of a run before.
void Text::take_standing(VP::Cook &frame) {
  const std::uint64_t version = frame.files().version(_standing);
  if (std::exchange(_standing_seen, version).value_or(version) != version)
    _standing_until = frame.seconds() + standing_within;
  if (!_standing_until)
    return;
  const std::string_view text = frame.files().text(_standing);
  const std::string_view path = text.substr(0, text.find('\n'));
  if (VP_VIEW::Editor *const editor = holder(path)) {
    Document &document =
        *std::ranges::find(text_of(*editor)._documents, path, &Document::path);
    document.standing = text.substr(std::min(path.size() + 1, text.size()));
    document.compared = false;
    _standing_until.reset();
  } else if (frame.seconds() >= *_standing_until) {
    _standing_until.reset();
  }
}

// Read when it opens, so the editor holds it as typed; a watch given to a file open
// already, which one opened between binds lacks, watches it from now on.
void Text::open(VP::FilePort &files, std::string_view path, VP::File watched) {
  const auto found = std::ranges::find(_documents, path, &Document::path);
  const auto shown = static_cast<std::size_t>(found - _documents.begin());
  if (found == _documents.end()) {
    _documents.push_back(document_of(path, files.read(path), watched));
  } else if (watched.index != 0) {
    found->watched = watched;
  }
  _shown = shown;
  _dragging = false;
  _follow = true;
  name_tabs();
}

// Whatever took a file, a line or another program, and whether it has changes or none,
// its tab stays and says so, till the file is there again: looked at a few times a
// second, as each look lists the folder of a file gone or empty.
void Text::mark_gone(VP::Cook &frame) {
  if (frame.seconds() < _looks_at)
    return;
  _looks_at = frame.seconds() + look_seconds;
  bool named = true;
  for (Document &document : _documents) {
    const bool was = document.gone;
    if (was)
      document.gone = !there(frame.files(), document.path);
    else if (document.watched.index != 0 && !document.disk.empty())
      try {
        document.gone = frame.files().text(document.watched).empty() &&
                        !there(frame.files(), document.path);
      } catch (const std::runtime_error &) { // one no longer read, which reread names
      }
    named = named && document.gone == was;
  }
  if (!named)
    name_tabs();
}

// A file shown that changed on disk since it was read or written, by a line, as node
// new's save of a manifest, or by another program, as an agent's edit, has those changes
// in its text at once, or with rows typed in it, once the file held still. One gone reads
// as empty, as the file port gives it, and keeps its text, so write force can make it
// again; one that cannot be read is named once and no longer watched, the editor going
// on.
void Text::reread(VP::Cook &frame, std::size_t at) {
  Document &document = _documents[at];
  if (document.watched.index == 0)
    return;
  std::string_view text;
  try {
    text = frame.files().text(document.watched);
  } catch (const std::runtime_error &failure) {
    document.watched = {};
    frame.log(VP::Level::warn,
              std::format("{}; the editor shows it as it was read", failure.what()));
    return;
  }
  const bool same = text.empty() || text == document.disk;
  const double now = frame.seconds();
  if (const std::uint64_t version = frame.files().version(document.watched);
      std::exchange(document.version, version) != version) {
    document.still_at = now + still_seconds;
    document.latest_at = std::min(document.latest_at, now + latest_seconds);
  }
  if (!same && document.changed && now < std::min(document.still_at, document.latest_at))
    return;
  document.latest_at = std::numeric_limits<double>::max();
  if (!same && take_disk(document, text))
    frame.log(VP::Level::warn, show_both(frame.files(), at));
}

// The disk's text comes into the one typed so far by rows (shared/Merge.h), as one edit
// that undo takes out, the rows shown staying where they are. Whether rows changed there
// that were typed in too, which stay as typed.
bool Text::take_disk(Document &document, std::string_view text) {
  const std::size_t before = document.clashes.size();
  const std::vector<Hunk> taken =
      take_in(document, lines_of(document.disk), lines_of(text), document.clashes);
  const bool both = document.clashes.size() > before;
  if (!document.pieces.empty()) {
    Piece &top = document.pieces[document.scroll.first()];
    top.row = row_after(taken, top.row);
  }
  document.crlf = crlf_in(text);
  document.disk = text;
  document.compared = false;
  settle(document.clashes, unsaved_of(document));
  name_tabs();
  return both && !document.clashes.empty();
}

// The rows changed both here and on disk, the disk's after a - and those typed after a +,
// as a diff in the tab beside the file's, which is not shown, as the person may be
// typing; kept in the part's own folder, so it opens again with the files. What the log
// or a refused write says of them.
std::string Text::show_both(VP::FilePort &files, std::size_t at) {
  const Document &document = _documents[at];
  std::vector<Hunk> hunks = unsaved_of(document);
  std::erase_if(hunks, [&](const Hunk &hunk) {
    return std::ranges::none_of(document.clashes,
                                [&](const Hunk &clash) { return meets(clash, hunk); });
  });
  const std::filesystem::path path(document.path);
  const std::string name = from_start(path);
  const std::string diff = (_library / both_folder /
                            std::format("{}-{}.diff",
                                        path.parent_path().filename().string(),
                                        path.filename().string()))
                               .lexically_normal()
                               .string();
  std::string text = std::format(
      "--- on disk: {}\n+++ typed, not written: {}\n{}",
      name,
      name,
      told(VP::rows_in(document.disk), rows_typed(document), hunks, rows_around));
  files.save(diff, text);
  Document both = document_of(diff, std::move(text), {});
  std::string said =
      std::format("{}:{} changed on disk too: the rows typed stay, and the tab {} shows "
                  "both; write force writes the rows typed, and close force drops them",
                  name,
                  hunks.empty() ? 1 : hunks.front().now + 1,
                  label_of(both));
  if (!holder(diff)) {
    _documents.insert(_documents.begin() + static_cast<std::ptrdiff_t>(at) + 1,
                      std::move(both));
    _shown += _shown > at ? 1 : 0;
    name_tabs();
  }
  return said;
}

// A file a line moved is written where it went, as its tab follows it; one deleted, moved
// by another program, or changed on disk where it was typed in is not written over
// unasked: the write would bring a moved node's folder back as a stray, or take back what
// was saved there (A02). What changed there besides comes into the text first, so the
// write keeps it.
void Text::write(VP::Call &call, bool force) {
  follow(call.files(), call.commands());
  if (_documents.empty())
    throw std::runtime_error("no file is open");
  if (_documents[_shown].unnamed)
    return begin_name(call, _documents[_shown]);
  Document &document = _documents[_shown];
  VP::FilePort &files = call.files();
  if (!force) {
    const std::filesystem::path path(document.path);
    const std::vector<std::string> names = files.list(path.parent_path().string());
    if (std::ranges::find(names, path.filename().string()) == names.end())
      throw std::runtime_error(
          std::format("{} is gone since it was read, moved or deleted: write force "
                      "makes it again, and close force drops its changes",
                      label_of(document)));
    const std::string disk = files.read(document.path);
    if (disk.empty() && !document.disk.empty()) // or another program is writing it now
      throw std::runtime_error(
          std::format("{} is empty on disk since it was read: write force writes over "
                      "that, and close force drops what was typed, so open reads it "
                      "anew",
                      label_of(document)));
    if (disk != document.disk)
      take_disk(document, disk);
    else
      settle(document.clashes, unsaved_of(document));
    if (!document.clashes.empty())
      throw std::runtime_error(show_both(files, _shown));
  }
  std::string text = text_of(document);
  files.save(document.path, text);
  keep_save(document.path);
  document.disk = std::move(text);
  document.clashes.clear();
  document.changed = false;
  document.gone = false;
  document.saved = document.undone.size();
  name_tabs();
  call.reply(std::format("wrote {}", from_start(document.path)));
}

// The file shown saved as the file named, which its tab shows from then on, as a file
// with no name yet takes one; the file it was stays as last written, and the param
// naming it names this one. Not over a file there unasked, nor as a folder (A02).
void Text::write_as(VP::Call &call, std::string_view path, bool force) {
  follow(call.files(), call.commands());
  if (_documents.empty())
    throw std::runtime_error("no file is open");
  Document &document = _documents[_shown];
  // A file with no name yet named by its stand-in's path takes it, as any name.
  if (path == document.path && !document.unnamed)
    return write(call, force);
  VP::FilePort &files = call.files();
  const std::filesystem::path named(path);
  const std::vector<std::string> names = files.list(named.parent_path().string());
  if (std::ranges::find(names, named.filename().string() + '/') != names.end())
    throw std::runtime_error(
        std::format("{} is a folder: write takes the path of a file in it", path));
  if (!force && std::ranges::find(names, named.filename().string()) != names.end())
    throw std::runtime_error(
        std::format("a file is at {}: write force {} writes over it", path, path));
  const std::string was = document.unnamed
                              ? std::filesystem::path(document.path).filename().string()
                              : from_start(document.path);
  std::string text = text_of(document);
  files.save(path, text);
  keep_save(path);
  if (document.path == _file) {
    _file = path;
    call.commands().send(
        std::format("{}: param set {} file {}", _view, _name, VP::quoted(path)));
  }
  document.path = std::string(path);
  document.unnamed = false;
  document.syntax = syntax_of(path);
  document.wraps = path.ends_with(prose);
  document.restyle = true;
  document.watched = {}; // of where it was, till the next bind watches it here
  document.disk = std::move(text);
  document.clashes.clear();
  document.changed = false;
  document.gone = false;
  document.saved = document.undone.size();
  name_tabs();
  call.reply(std::format("wrote {} as {}", was, from_start(path)));
}

// A file with no name yet takes one in the terminal, where a terminal takes type begin:
// write begun there, the keys given to it where the docking part seats one, for the
// person to type the name after; else the line refuses, naming the line that saves it.
void Text::begin_name(VP::Call &call, const Document &document) const {
  const std::vector<VP::Usage> usages = call.commands().usages();
  const std::string name = std::filesystem::path(document.path).filename().string();
  if (!registered(begin_command, usages))
    throw std::runtime_error(
        std::format("{} has no name yet: write <file> saves it under one", name));
  call.commands().send(std::format("{}: type begin write \"\"", _view));
  if (registered(panel_focus_command, usages))
    call.commands().send(std::format("{}: panel focus terminal", _view));
  call.reply(std::format("began write in the terminal, for the name of {}", name));
}

// An empty file with no name yet, shown, by its stand-in, as tab new opens it.
void Text::open_unnamed(std::string path) {
  _documents.push_back({.path = std::move(path), .unnamed = true});
  _shown = _documents.size() - 1;
  _dragging = false;
  _follow = true;
  name_tabs();
}

// The stand-in of a file tab new opens in the editor: untitled-1 on, in the folder of the
// view its desk is for, the first that no file there has and no editor holds.
std::string Text::unnamed_path(VP::Call &call, const VP_VIEW::Editor &editor) const {
  const std::optional<std::string> &project = editor.project();
  const VP::View *const view =
      call.view(!project || *project == start_project ? std::string_view()
                                                      : std::string_view(*project));
  return stand_in(call.files(), (view ? view->file : call.view().file).parent_path());
}

// untitled-1 on in a folder: the first that no file there has and no editor holds.
std::string Text::stand_in(VP::FilePort &files,
                           const std::filesystem::path &folder) const {
  const std::vector<std::string> names = files.list(folder.string());
  for (std::size_t number = 1;; ++number) {
    const std::string name = std::format("{}{}", unnamed_name, number);
    const std::string path = (folder / name).string();
    if (std::ranges::find(names, name) == names.end() && !holder(path))
      return path;
  }
}

// The file named, as a tab's close mark names it, or the one shown; one with changes only
// by force, so nothing typed goes unasked. The file shown keeps showing, and when it is
// the one closed, the one after it, or else the one before.
void Text::close(VP::Call &call, std::string_view path, bool force) {
  follow(call.files(), call.commands());
  if (_documents.empty())
    throw std::runtime_error("no file is open");
  std::size_t at = _shown;
  if (!path.empty()) {
    const auto found = std::ranges::find(_documents, path, &Document::path);
    if (found == _documents.end())
      throw std::runtime_error(std::format("{} is not open in the editor", path));
    at = static_cast<std::size_t>(found - _documents.begin());
  }
  if (_documents[at].changed && !force)
    throw std::runtime_error(
        std::format("{} has changes: {}{} saves them, and close force drops them",
                    label_of(_documents[at]),
                    at == _shown ? "" : "a press on its tab, then ",
                    _documents[at].unnamed ? "write <file>" : "write"));
  const std::string closed =
      std::format("closed {}{}",
                  label_of(_documents[at]),
                  _documents[at].changed ? ", its changes dropped" : "");
  drop(call.commands(), at);
  call.reply(closed);
}

// The file at a place among the tabs goes, and the param naming it with it.
void Text::drop(VP::CommandPort &commands, std::size_t at) {
  _dropped.push_back(_documents[at].path);
  if (_documents[at].path == _file)
    unname(commands);
  take_out(at);
}

// The file at a place among the tabs leaves them, as it closes or another editor takes
// it back: the file shown keeps showing, and when it is the one leaving, the one after
// it, or else the one before.
Document Text::take_out(std::size_t at) {
  Document document = std::move(_documents[at]);
  _documents.erase(_documents.begin() + static_cast<std::ptrdiff_t>(at));
  if (at < _shown)
    --_shown;
  else
    _shown = std::min(_shown, _documents.empty() ? 0 : _documents.size() - 1);
  _dragging = false;
  _follow = true;
  name_tabs();
  return document;
}

// The param names the file no longer, so open names it again as a change.
void Text::unname(VP::CommandPort &commands) {
  _file.clear();
  commands.send(std::format("{}: param unset {} file", _view, _name));
}

// The file its param names as the lines so far left the view, from its folder, as its
// bind reads it; empty for none.
std::string Text::named(const VP::View &own) const {
  const std::string_view value = VP::unquoted(held_param(own, _name, file_param));
  return value.empty() ? std::string() : (_library / value).string();
}

// The files each editor of the chain names that it held not as it bound open as the last
// cooks, for them all, as only the last sees every editor, and a file is open in one at a
// time (A01): an editor before it sees only those before it, as a project's desk joins
// the chain at its front.
void Text::reopen(VP::Cook &frame) {
  for (VP_VIEW::Editor *const editor : *_editors)
    if (auto *const text = dynamic_cast<Text *>(editor);
        text && !text->_reopening.empty())
      text->open_named(frame, *this);
}

// The files its files param names that it held not as it bound, as a replay of the log,
// quit restart's, or a desk's file brought the param back, open in that order, the file
// it showed staying shown. One the last of the chain holds comes back from it, changes
// and all, as a project loaded again takes back the files its desk gave the start desk's
// as it closed; one another editor holds stays there; one gone since stays closed, as the
// log says; the param, set again, names neither then.
void Text::open_named(VP::Cook &frame, Text &last) {
  const bool showing = !_documents.empty();
  const std::size_t shown = _shown;
  for (const Reopening &file : std::exchange(_reopening, {})) {
    const VP_VIEW::Editor *const holding = last.holder(file.path);
    if (holding && holding == &last && &last != this) {
      const auto found = std::ranges::find(last._documents, file.path, &Document::path);
      Document document =
          last.take_out(static_cast<std::size_t>(found - last._documents.begin()));
      document.watched = file.watched;
      document.restyle = true;
      _documents.push_back(std::move(document));
      _shown = _documents.size() - 1;
      _dragging = false;
      _follow = true;
      name_tabs();
    } else if (!holding) {
      try {
        open(frame.files(), file.path, file.watched);
      } catch (const std::runtime_error &failure) {
        frame.log(
            VP::Level::warn,
            std::format("{}: {}, so its tab does not come back", _name, failure.what()));
      }
    }
  }
  if (showing)
    _shown = shown;
}

// Its files param names the files it holds, in their tabs' order, set once they change,
// so the log holds every tab, and a replay, as quit restart's, or a desk's file brings
// each back, not only the file open named last (V08); a file with no name yet stays out,
// as no file is there to open. Compared without a copy, as a frame allocates nothing
// (CPP10); never while its node goes, as with its desk, nor while files it names wait for
// the last of the chain to open them.
void Text::name_files(const VP::View &own, VP::CommandPort &commands) {
  const auto nameable = [](const Document &document) {
    return !document.unnamed &&
           document.path.find_first_of(unnamable) == std::string::npos;
  };
  auto paths =
      _documents | std::views::filter(nameable) | std::views::transform(&Document::path);
  if (!_reopening.empty())
    return;
  if (std::ranges::equal(paths, _files_named) || !holding_node(own, _name))
    return _dropped.clear();
  _dropped.clear();
  _files_named.clear();
  for (const std::string &path : paths)
    _files_named.push_back(path);
  commands.send(_files_named.empty()
                    ? std::format("{}: param unset {} {}", _view, _name, files_param)
                    : std::format("{}: param set {} {} {}",
                                  _view,
                                  _name,
                                  files_param,
                                  VP::quoted(joined_names(_files_named))));
}

// A file a line moved, or the folder holding it, as node, file and view rename do, goes
// on showing where it went, so write saves it there, the param naming it there too; one
// deleted stays, its text kept and its tab marked deleted, which write force makes the
// file of again, and close drops, until a file moved to its path takes its name.
void Text::follow(VP::FilePort &files, VP::CommandPort &commands) {
  for (const VP::Moved &moved : files.moved())
    for (std::size_t at = _documents.size(); at-- > 0;) {
      Document &document = _documents[at];
      const std::filesystem::path inside = std::filesystem::path(document.path)
                                               .lexically_normal()
                                               .lexically_relative(moved.from);
      if (inside.empty() || *inside.begin() == "..")
        continue;
      if (moved.to.empty()) {
        document.gone = true;
        name_tabs();
        continue;
      }
      const std::string to =
          inside == "."
              ? moved.to
              : (std::filesystem::path(moved.to) / inside).lexically_normal().string();
      // A path names one tab (A01): a file deleted with changes that stays open at the
      // path this one takes has no name from here on, its text kept for write <file>.
      const auto held = std::ranges::find(_documents, to, &Document::path);
      if (held != _documents.end() && &*held != &document) {
        held->path = stand_in(files, std::filesystem::path(to).parent_path());
        held->unnamed = true;
        held->gone = false;
        held->watched = {};
      }
      if (document.path == _file) {
        _file = to;
        commands.send(
            std::format("{}: param set {} file {}", _view, _name, VP::quoted(to)));
      }
      document.path = to;
      document.syntax = syntax_of(to);
      document.wraps = to.ends_with(prose);
      document.restyle = true;
      document.watched = {}; // of where it was, till the next bind watches it here
      name_tabs();
    }
}

// Of the files beside the one named, or the one shown, those with changes stay, named in
// what it answers, so nothing typed goes unasked; the file shown stays shown, or gives
// way to the one named, or with all of them gone, to the first that stays. A file the
// param names that goes unsets it, as close does.
void Text::close_beside(VP::Call &call, std::string_view path, VP_VIEW::Beside beside) {
  if (_documents.empty())
    throw std::runtime_error("no file is open");
  const auto named = path.empty()
                         ? _documents.begin() + static_cast<std::ptrdiff_t>(_shown)
                         : std::ranges::find(_documents, path, &Document::path);
  if (named == _documents.end())
    throw std::runtime_error(std::format("{} is not open in the editor", path));
  const auto at = static_cast<std::size_t>(named - _documents.begin());
  const std::string named_path = named->path;
  const std::string named_label = label_of(*named);
  const std::string shown = _documents[_shown].path;
  std::vector<Document> staying;
  std::string kept;
  std::size_t closed = 0;
  for (std::size_t index = 0; index < _documents.size(); ++index) {
    Document &document = _documents[index];
    const bool beyond = beside == VP_VIEW::Beside::all ||
                        (beside == VP_VIEW::Beside::left ? index < at : index > at);
    if (!beyond || document.changed) {
      if (beyond)
        kept.append(kept.empty() ? "" : ", ").append(label_of(document));
      staying.push_back(std::move(document));
      continue;
    }
    ++closed;
    _dropped.push_back(document.path);
    if (document.path == _file)
      unname(call.commands());
  }
  _documents = std::move(staying);
  auto still = std::ranges::find(_documents, shown, &Document::path);
  if (still == _documents.end())
    still = std::ranges::find(_documents, named_path, &Document::path);
  _shown = still == _documents.end()
               ? 0
               : static_cast<std::size_t>(still - _documents.begin());
  _dragging = false;
  _follow = true;
  name_tabs();
  const std::string_view where = beside == VP_VIEW::Beside::all    ? ""
                                 : beside == VP_VIEW::Beside::left ? " left of "
                                                                   : " right of ";
  call.reply(std::format(
      "closed {} file{}{}{}{}",
      closed,
      closed == 1 ? "" : "s",
      where,
      where.empty() ? "" : named_label,
      kept.empty() ? "" : std::format("; kept {}, as they have changes", kept)));
}

// The files in a folder, in every editor of the chain, as view remove closes those of the
// project it took away: one with changes stays, marked deleted once its file is, as its
// text is nowhere else (A02). A line moving the files in the same frame is followed
// first, so each is found where it is.
void Text::close_inside(VP::Call &call, std::string_view folder) {
  const std::filesystem::path whole(folder.substr(0, folder.size() - 1));
  std::size_t closed = 0;
  std::size_t kept = 0;
  std::string names;
  for (VP_VIEW::Editor *const editor : *_editors) {
    Text &text = text_of(*editor);
    text.follow(call.files(), call.commands());
    for (std::size_t at = 0; at < text._documents.size();) {
      const Document &document = text._documents[at];
      const bool inside = VP::inside(document.path, whole);
      if (inside && !document.changed) {
        ++closed;
        text.drop(call.commands(), at);
        continue;
      }
      if (inside)
        names.append(kept++ == 0 ? "" : ", ").append(label_of(document));
      ++at;
    }
    // Named at once: the desk of a project that closed is gone by the next cook.
    text.name_files(*call.view(text._view), call.commands());
  }
  if (!_file.empty() && !holder(_file))
    unname(call.commands());
  call.reply(std::format("closed {} file{} in {}{}",
                         closed,
                         closed == 1 ? "" : "s",
                         from_start(whole),
                         kept == 0 ? ""
                                   : std::format("; kept {}, as {} changes",
                                                 names,
                                                 kept == 1 ? "it has" : "they have")));
}

// From the selection's end to the file's end, then from its start, so a find repeated
// steps through every place in turn.
void Text::find(VP::Call &call) {
  if (_documents.empty())
    throw std::runtime_error("no file is open");
  std::string wanted;
  for (const std::string_view word : call.arguments())
    wanted.append(wanted.empty() ? "" : " ").append(word);
  Document &document = _documents[_shown];
  const Spot from = selection(document).second;
  const std::size_t rows = document.lines.size();
  for (std::size_t step = 0; step <= rows; ++step) {
    const std::size_t row = (from.row + step) % rows;
    const std::size_t found =
        document.lines[row].find(wanted, step == 0 ? from.column : 0);
    if (found != std::string::npos && (step < rows || found < from.column)) {
      document.anchor = {row, found};
      document.caret = {row, found + wanted.size()};
      _follow = _landing = true;
      call.reply(
          std::format("found {} in {}, row {}", wanted, label_of(document), row + 1));
      return;
    }
  }
  call.reply(std::format("{} holds no {}", label_of(document), wanted));
}

void Text::name_tabs() {
  _tabs->clear();
  if (_documents.empty())
    _tabs->push_back({.label = _kind, .current = true});
  std::string changed;
  std::size_t count = 0;
  bool nameless = false;
  for (std::size_t at = 0; at < _documents.size(); ++at) {
    // open refuses a path that names nothing, so a file gone is shown as open shows it,
    // and one with no name yet as tab show does.
    // Each line holds the path as one word, whatever blanks it holds (F-376).
    const std::string path = VP::quoted(_documents[at].path);
    const std::string shows =
        _documents[at].unnamed ? std::format("tab show {}", path)
        : _documents[at].gone
            ? std::format("{}: param set {} file {}", _view, _name, path)
            : std::format("open {}", path);
    _tabs->push_back({.label = label_of(_documents[at]),
                      .command = shows,
                      .current = at == _shown,
                      .close = std::format("close {}", path),
                      .move = std::format("tab move {}", path),
                      // Whole: the menus name it as the terminal takes it, from where
                      // its prompt is, in the lines they hand it.
                      .menu = std::format("menu tab for {}", path)});
    if (!_documents[at].changed)
      continue;
    nameless = nameless || _documents[at].unnamed;
    // A path from where vulpen started, as the terminal reads a path it links: a tab's
    // label, its folder's name and its own, names no file from anywhere.
    changed.append(count++ == 0 ? "" : ", ")
        .append(_documents[at].unnamed ? _tabs->back().label
                                       : from_start(_documents[at].path));
  }
  _unsaved = count == 0
                 ? std::string()
                 : std::format("{} {} changes: write saves the file shown, {}and "
                               "close force drops its changes",
                               changed,
                               count == 1 ? "has" : "have",
                               nameless ? "write <file> one with no name yet, " : "");
}

} // namespace

VP_OPERATOR(Text);
