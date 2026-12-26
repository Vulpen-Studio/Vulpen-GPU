#pragma once

#include "contracts/Palette.h"
#include "runtime/Operator.h"
#include "shared/Ids.h"
#include "shared/Printed.h"
#include "shared/Scroll.h"
#include "shared/Words.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only CommandLine.cpp includes this header, so what it holds stays in the unnamed
// namespace of the one file that builds the part, as the class does: a terminal's rows,
// how each looks, the references a press opens, and how they wrap.
namespace {

// "Then they that feared the LORD spake often one to another: and the LORD hearkened, and
// heard it, and a book of remembrance was written before him for them that feared the
// LORD, and that thought upon his name." Malachi 3:16

// Between the columns the terminal prints: a usage and what it does, or candidates.
constexpr std::string_view column_gap = "  ";
constexpr std::string_view manifest_equals = "= "; // after a word's key, as info answers
constexpr std::string_view prompt_end = "> ";
constexpr std::string_view output_mark = "{out}"; // a node's lines, as the log marks them
// What a row a node prints starts with, past its blanks, to show as a line it ran, a step
// it took, what the step printed or an item of a list, is shared/Printed.h's. The step's
// dot and the result's bar are bytes the font has no glyph for, so the row keeps these
// in their place, and a dot and a bar down from it are drawn, so a command and what it
// printed read as one; an item's bullet is drawn over its -.
constexpr std::string_view step_kept = "* ";
constexpr std::string_view result_kept = "| ";
// After a step's row cut at the area's edge: a step stays one row, however long the
// command it ran, so the steps read as a list, and a selection still copies it whole; so
// does each row it printed.
constexpr std::string_view step_cut = "...";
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
// A row a node prints as a change's diff, four blanks in as the details of a question
// are: a line put in shows in the green of a line that worked, one taken out in the red
// of one refused, so a person reads an edit before allowing it (A00).
constexpr std::string_view added_mark = "    + ";
constexpr std::string_view removed_mark = "    - ";
// The steps whose rows are the diff of the change they made, as the agent part's bridge
// names an edit and a write, so what a turn changed reads as it lands, its put in and
// taken out lines in those colors too.
constexpr std::array<std::string_view, 2> diff_steps{"edits ", "writes "};
constexpr std::string_view put_in = "+ ";
constexpr std::string_view taken_out = "- ";
constexpr std::size_t runs_most = 16; // of color in a row; the rest in its last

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

// What a row of the scrollback is, which its colors follow: a line typed, a node's name
// over what it printed, a line a node ran, a step it took, a row of what that printed, a
// row of help, a row of source a build's error quotes, or any other.
enum class Look : std::uint8_t { plain, typed, speaker, ran, step, result, help, source };

// Where the code starts in a row of source a compiler quotes under an error, as gcc and
// clang set it, past a gutter of its row's number, none for the caret's, or + for a
// fix-it, and a bar after a blank; 0 for any other row. Live.cpp keeps such rows by the
// same shape.
constexpr std::string_view gutter_bytes = " 0123456789+";
constexpr std::string_view caret_bytes = " ^~";
std::size_t code_at(std::string_view text) {
  const std::size_t bar = text.find_first_not_of(gutter_bytes);
  return bar != std::string_view::npos && bar > 0 && text[bar] == '|' &&
                 text[bar - 1] == ' '
             ? bar + 1
             : 0;
}

// The kind of block a row is in, which its owner's frame and its own faint fill show: the
// person's ai question, and their lines with what those answer; a node's words, the steps
// it took with what they gave, as claude's commands, and the lines it ran with what those
// answered; the log's lines; a blank row parting blocks, which nothing frames; none for
// a row whose kind its keep finds; and a turn's state, the step saying it ended, shown
// in its owner's border.
enum class Block : std::uint8_t {
  none,
  gap,
  asked,
  typed,
  said,
  worked,
  ran,
  logged,
  state
};

// A row of the scrollback: its text, the role its words show in, how many columns in from
// the rows' left it starts, and for a line typed, a line ran or a step, where the mark
// before its words ends, or for a row of help where what the command does starts, for an
// answer in columns where its last starts, which the pieces it wraps to hang under, how
// many bytes of its words a sticky word takes, the role of its > once its answer is
// known, the accent's until then, whether a node printed it, which shows it on a band,
// whether the log reported it as a problem, an error or a warning, whose fix a press
// asks for, whether it starts an item of a list a node printed, for a line typed
// whether its sticky word leads it before the >, as ai > words, and whether it says what
// a conversation is for, atop its empty tab.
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
  bool problem = false;
  bool item = false;
  bool hung = false;
  bool welcome = false;
  Block block = Block::none;
};

// A run of a row's color: the byte of its text it starts at, and its role; no_role draws
// nothing, as the * a step's dot is drawn over, or the ticks around a line to type.
struct Tint {
  std::size_t from = 0;
  std::uint32_t role = 0;
};
constexpr std::uint32_t no_role = ~std::uint32_t{0};
using Tints = std::array<Tint, runs_most>;

// What a reference in a row is, which a press on it opens: a path, as src/x.cpp:12, an ID
// the ids param's files define, as V07, or a span between backticks, which a press tells
// apart as it opens it: a line to type, a path or a name; or the label a problem's row
// shows at its right, as ai fix, which begins a line asking for its fix.
enum class Points : std::uint8_t { path, id, quoted, fix };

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
constexpr std::string_view digits = "0123456789";

// What a path, an ID or the row and column after a path are made of.
bool path_byte(char byte) {
  const auto code = static_cast<unsigned char>(byte);
  return std::isalnum(code) != 0 || byte == '_' || byte == '.' || byte == '/' ||
         byte == '-' || byte == '~' || byte == ':';
}

// The curled quotes a compiler's messages hold, as GCC's under a UTF-8 locale, each as
// the plain one the font has a glyph for. The font bakes printable ASCII alone and draws
// each byte past it as ?, so a curled quote, three bytes, read as ???, in every error of
// a build that broke; a font that bakes them makes this needless.
constexpr std::array<std::pair<std::string_view, char>, 4> curled_quotes{{
    {"\xe2\x80\x98", '\''},
    {"\xe2\x80\x99", '\''},
    {"\xe2\x80\x9c", '"'},
    {"\xe2\x80\x9d", '"'},
}};

// The text with each curled quote plain, as a row shows it.
std::string straightened(std::string text) {
  for (const auto &[curled, plain] : curled_quotes)
    for (std::size_t at = text.find(curled); at != std::string::npos;
         at = text.find(curled, at + 1))
      text.replace(at, curled.size(), 1, plain);
  return text;
}

// Whether a word names a file as a path does: a name with an extension after a folder,
// as src/x.cpp, or alone between backticks, then maybe :row and :column. A word with any
// other colon, as an address's https:, is none, and so are words with a blank between
// backticks, as a line to type naming a file, open src/x.cpp, or code, x = 0.5f.
bool path_like(std::string_view word, bool quoted) {
  if (word.find(' ') != std::string_view::npos)
    return false;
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

// The first words of the commands, as a line to type starts with one.
using CommandWords = std::set<std::string, std::less<>>;

// Whether quoted words are a line to type: their first word, past a view they address,
// starts a command.
bool line_to_type(std::string_view words, const CommandWords &commands) {
  std::vector<std::string_view> each = VP::words_in(words);
  if (!each.empty() && each.front().ends_with(':'))
    each.erase(each.begin());
  return !each.empty() && commands.contains(each.front());
}

// What a press on a reference does, which its color tells before the press: opens a
// file at its row, begins a line to type in the field, opens the row defining an ID, or
// finds the words, in the file named nearest them or else in the repository.
enum class Opens : std::uint8_t { file, line, id, words };
constexpr std::array<std::uint32_t, 4> opens_roles{VP_VIEW::role("type"),
                                                   VP_VIEW::role("highlight"),
                                                   VP_VIEW::role("keyword"),
                                                   VP_VIEW::role("string")};

// A reference's word, a quoted one's without its backticks.
Opens opens(Points kind, std::string_view word, const CommandWords &commands) {
  if (kind == Points::id)
    return Opens::id;
  if (kind == Points::path || path_like(word, true))
    return Opens::file;
  return line_to_type(word, commands) ? Opens::line : Opens::words;
}

// A row of help's usage as runs, up to where what it does starts: its words to type as a
// line to type, its placeholders in the files' grey, as what the person fills in, and
// the brackets and ... a placeholder is left out or repeated by muted, so what to type
// reads first, as a man page sets it; a group's head, with nothing past it, as text.
template <class Add> void usage_runs(const Shown &row, const Add &add) {
  if (row.lead >= row.text.size())
    return add(0, VP_VIEW::role("text"));
  std::uint32_t last = no_role;
  bool inside = false;
  for (std::size_t at = 0; at < row.lead; ++at) {
    const char letter = row.text[at];
    inside = inside || letter == '<';
    const std::uint32_t role = letter == '[' || letter == ']' || letter == '.'
                                   ? VP_VIEW::role("muted")
                               : inside ? VP_VIEW::role("file")
                                        : VP_VIEW::role("highlight");
    inside = inside && letter != '>';
    if (role != last)
      add(at, last = role);
  }
}

// Where the value of a row starts that holds a word as a manifest writes one, a key of
// lowercase letters, then blanks and = and a blank, as info answers; 0 for any other.
std::size_t value_at(std::string_view text, std::size_t from) {
  const std::size_t key = std::min(text.find_first_not_of(' ', from), text.size());
  std::size_t end = key;
  while (end < text.size() &&
         (std::islower(static_cast<unsigned char>(text[end])) != 0 || text[end] == '_'))
    ++end;
  const std::size_t equals = std::min(text.find_first_not_of(' ', end), text.size());
  return end > key && equals > end && text.substr(equals).starts_with(manifest_equals)
             ? equals + manifest_equals.size()
             : 0;
}

// A row's runs, in order. A line typed shows its folder muted, its > in the accent, then
// its head as a line to type and the rest in its role, or its head first where it hangs
// before the >, as ai > words, and a line a node ran alike from its >; a step leaves
// its * to the dot drawn over it, an item its - to the bullet, and a row of help shows
// its usage as usage_runs sets it; then, in any row but those first two, each reference
// in the color of what a press on it does (Opens), a span between backticks with its
// ticks not drawn, as its color marks it, while room is left for the whole span, so its
// color never runs on past it. The ticks stay in the text, so a selection copies them,
// and a press tells the span apart by them.
std::size_t
runs_of(const Shown &row, const Ids &ids, const CommandWords &commands, Tints &runs) {
  std::size_t count = 0;
  const auto add = [&](std::size_t from, std::uint32_t role) {
    if (count < runs.size() && from <= row.text.size())
      runs[count++] = {from, role};
  };
  const std::uint32_t muted = VP_VIEW::role("muted");
  if (row.hung) {
    add(0, sticky_role);
    add(row.lead - prompt_end.size(), row.mark);
    add(row.lead, row.role);
    return count;
  }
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
  // A row of source an error quotes: its gutter muted, as a margin, its code in its mark,
  // as its role is the problem's, which its ground shows.
  if (row.look == Look::source) {
    add(0, muted);
    add(row.lead, row.mark);
    return count;
  }
  if (row.look == Look::step)
    add(row.lead - step_kept.size(), no_role);
  if (row.look == Look::result)
    add(row.lead - result_kept.size(), no_role);
  if (row.look == Look::help)
    usage_runs(row, add);
  // A problem's label in its mark's color, its words in the text's, which its ground
  // already marks as a problem.
  if (row.problem)
    add(0, row.mark);
  const std::uint32_t words = row.problem ? VP_VIEW::role("text") : row.role;
  // An answer's word as a manifest writes it, as info's, its key and = muted, so its
  // value reads.
  if (const std::size_t value = !row.spoken && row.look == Look::plain && !row.problem
                                    ? value_at(row.text, row.lead)
                                    : 0;
      value > 0) {
    add(row.lead, muted);
    add(value, words);
  } else
    add(row.lead, words);
  if (row.item && row.hang >= row.lead + item_mark.size()) {
    add(row.hang - item_mark.size(), no_role);
    add(row.hang - item_mark.size() + 1, words);
  }
  if (row.look == Look::speaker)
    return count;
  References found;
  const std::size_t made =
      references_of(std::string_view(row.text).substr(row.lead), ids, found);
  for (std::size_t at = 0; at < made && count + 4 <= runs.size(); ++at) {
    const auto [from, to, kind] = found[at];
    const bool quoted = kind == Points::quoted;
    const std::string_view word = std::string_view(row.text).substr(
        row.lead + from + (quoted ? 1 : 0), to - from - (quoted ? 2 : 0));
    const std::uint32_t role =
        opens_roles[static_cast<std::size_t>(opens(kind, word, commands))];
    add(row.lead + from, quoted ? no_role : role);
    add(row.lead + from + (quoted ? 1 : 0), role);
    add(row.lead + to - (quoted ? 1 : 0), quoted ? no_role : words);
    add(row.lead + to, words);
  }
  return count;
}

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

// A row of the scrollback as the area shows it, which wraps it to fit: the row, counted
// from the first ever kept, the bytes of it this piece shows, how many columns in from
// the rows' left they start, and whether the row is cut after them, as a step's is.
struct Piece {
  std::size_t row = 0;
  Wrapped bytes;
  std::size_t indent = 0;
  bool cut = false;
};

// A row as pieces as wide as the columns, the newest last, its words kept whole. The
// pieces after its first hang under its words, past a line's prompt or a step's dot, or
// under an answer's last column, while that leaves them half the columns, so a wrapped
// line still reads as one, and columns as columns. A row's own indent holds while it
// leaves half the columns too, as a further line of a line typed under a prompt wider
// than a narrow terminal would leave a column (F-301). A step wider than the columns is
// cut to one piece, its end left to the cut mark, and so is a row of what it printed.
void wrap_row(const Shown &row,
              std::size_t kept,
              std::size_t columns,
              std::deque<Piece> &pieces) {
  const std::string_view text = row.text;
  const std::size_t own = row.indent < columns / 2 ? row.indent : 0;
  if (const std::size_t room = columns > own ? columns - own : 1;
      (row.look == Look::step || row.look == Look::result) && text.size() > room &&
      room > row.lead + step_cut.size())
    return pieces.push_back({kept, {0, room - step_cut.size(), true}, own, true});
  const std::size_t words = own + std::max(row.lead, row.hang);
  const std::size_t hang = words < columns / 2 ? words : own;
  for (std::size_t from = 0, indent = own;; indent = hang) {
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

// What each tab of a terminal keeps of its rows: the rows as kept, who spoke last, what
// the dots wait for, the line whose answer is not known yet, and the rows as they wrap,
// where they scroll and what is selected.
struct Rows {
  std::deque<Shown> scrollback;
  // The node that printed last, whose name shows over its rows, and whether the newest
  // row is one it printed.
  std::string speaker;
  bool printing = false;
  bool helping = false; // the newest rows it printed answer a line of help it ran
  bool diffing = false; // the newest step it took was a change, its rows a diff
  Block block = Block::none; // the kind of the newest row that is no gap
  // Who the dots wait for, a node or a node's conversation, none for none, and when each
  // began to be waited for, from which the time beside the dots counts; the frame one
  // last printed, or the wait began, from which the dots count; and what each wrote so
  // far, as its node counts it, as 2.1k, empty where unknown. They show on the row above
  // the line typed.
  std::vector<std::string> waited;
  std::vector<std::chrono::steady_clock::time_point> waited_from;
  std::vector<std::string> waited_used;
  std::uint64_t waited_since = 0;
  // The lines typed or run whose answers are not known yet, by their rows counted from
  // the first ever kept, in the order they ran, and the frame they came in, as their
  // refusals come in the log the frame after, one each, in that order. answered: one
  // whose command answered as it was sent, which a refused line never does, so it worked.
  struct Pending {
    std::size_t row = 0;
    bool answered = false;
  };
  std::deque<Pending> pending;
  std::uint64_t pending_frame = 0;
  std::size_t dropped = 0; // rows the scrollback dropped from its front, or clear took
  // Its rows as the area shows them, wrapped to the columns they were wrapped to last.
  std::deque<Piece> pieces;
  std::size_t wrapped_to = 0;
  std::size_t room = 0;   // how many the area had room for when it last had any
  Scroll scroll;          // the pieces shown
  Mark anchor;            // where a drag over the scrollback started
  Mark end;               // where it is now; the anchor itself for no selection
  bool selecting = false; // from a press on the scrollback until it is let go
  bool marked = false;    // a press left a place in the rows, shown as a caret
};

} // namespace
