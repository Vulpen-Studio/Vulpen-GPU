#pragma once

#include <array>
#include <cstdint>
#include <ctime>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace VP {

// "Of the increase of his government and peace there shall be no end, upon the throne of
// David, and upon his kingdom, to order it, and to establish it with judgment and with
// justice from henceforth even for ever. The zeal of the LORD of hosts will perform
// this." Isaiah 9:7

// How much a run says. Each level adds to the one before it, and warn is the default,
// so a run that goes as meant is quiet (C09). A file the log keeps holds info at least,
// so a run on another machine leaves what led to its failure (RC09):
// - error: what failed, naming its cause (A02);
// - warn: what runs, but not as meant;
// - info: each step of the run, once: the view, the GPU, the window, each node's
//   pipeline, operator and buffers, each live swap, and how the run ended;
// - debug: what a bug hunt needs besides: each GPU weighed, each node's pass block, what
//   a swap keeps, each remade swapchain. The engine never logs a frame, so debug stays
//   readable; an operator may, at its node's level (V09).
enum class Level { error, warn, info, debug };

inline constexpr std::array level_names{std::string_view{"error"},
                                        std::string_view{"warn"},
                                        std::string_view{"info"},
                                        std::string_view{"debug"}};

inline std::optional<Level> level_named(std::string_view name) {
  for (std::size_t index = 0; index < level_names.size(); ++index)
    if (level_names[index] == name)
      return static_cast<Level>(index);
  return std::nullopt;
}

// What a line is about, as its {tag} shows; on a terminal each tag has one color, and
// tags about the same thing share it:
// - run: the run itself, from the build it runs to how it ended;
// - gpu, swp, snd: the machine: the GPU, the swapchain of the window, and the speakers;
// - nod, mem: the graph: what the engine makes for a node, and the buffers it writes;
// - mod: the nodes' modules and their live builds;
// - out: what a node's operator writes.
enum class Tag { run, gpu, swp, nod, mem, mod, out, snd };

// A line as the log printed it after its time, mark first, and the level it was written
// at, so a node can show the log as the terminal does.
class Printed;
class Crash;

struct Logged {
  Level level = Level::info;
  std::string text;
  // The view of the node it is about, by the name a line addresses it with: empty for
  // the start view's nodes and for a line about none.
  std::string view;
  // The answer to a line refused, as a game refuses a move: about the line, not a fault
  // of a node or of the run, so a part may show it as play (V05).
  bool refusal = false;
  // Of a line typed or piped at the terminal vulpen was started from, which shows it
  // there, so another project's terminal may leave out what was never asked in it.
  bool at_terminal = false;
};

// The bottom of the tree: every module logs, so this header includes nothing of ours.
// A header and a footer frame the log. Each line between them goes to standard output,
// and to a file when one is named, under the time it was written, which shows only when
// the second changes:
//
//    2026-09-30 10:40:12 {run} vulpen 6214db8
//                        {nod} wave: pipeline from Wave.comp
//                        {!!!} view.vlp node probe: param every = x is not a uint
//
// An error shows {!!!} and a warning { ! } in place of its tag, so a problem stands out
// in a file as well as in color. A line that repeats prints once, then a count.
class Log {
public:
  // title: what this binary is, which ends the header at every level (RC07). file: where
  // the log keeps what it prints too, plain, so a run on another machine leaves behind
  // what went wrong, past the machine it ran on (RC09); empty for none. A file there
  // already goes on, as quit restart's new vulpen goes on in its log. Throws naming a
  // file it cannot save.
  Log(Level level, std::string_view title, std::string_view file = {});
  // Prints the footer.
  ~Log();
  Log(const Log &) = delete;
  Log &operator=(const Log &) = delete;

  // The node whose code runs, so what it prints to std::cout is about it: the view it
  // runs in, its name, and its level (V09). Outside a node's call none speaks, at the
  // process level.
  struct Speaker {
    std::string_view view;
    std::string_view node;
    Level shown = Level::warn;
  };
  // Makes the node the speaker while it lives, and the one before it the speaker again
  // after, as calls nest. A line printed and not ended goes out as the speaker changes,
  // about the one who printed it, never about the next (V09).
  class Speaking {
  public:
    Speaking(const Log &log, const Speaker &speaker);
    ~Speaking();
    Speaking(const Speaking &) = delete;
    Speaking &operator=(const Speaking &) = delete;

  private:
    const Log &_log;
    Speaker _before;
  };

  Level level() const;
  // The file it keeps what it prints in too, as it was named; empty for none.
  const std::string &file() const;
  // The lines so far stay in the file however long the run, as its start names what a
  // failure is read by: the view, the GPU, the window. Const, as keep_to is.
  void pin() const;
  void write(Level level, Tag tag, std::string_view text) const;
  // A line refused, as its answer: an error, which what take hands on marks as a refusal,
  // and as one of the terminal vulpen was started from, where the line was typed there.
  void refused(std::string_view text, bool at_terminal = false) const;
  // A run that ends failing leaves in the file what led there (RC09): its last lines at
  // every level, which the terminal and the file showed only in part, and lines, the
  // session's lines, which source replays once their indent is cut (V08). Const, as
  // keep_to is.
  void failed(std::string_view lines) const;
  // A line about a node: its own level wins over the process level (V09), and its name
  // leads the text. view: the one the node runs in, by the name a line addresses it
  // with, empty for the start view.
  void write(Level level,
             Level shown,
             Tag tag,
             std::string_view view,
             std::string_view node,
             std::string_view text) const;
  // From now on the lines about nodes print only for these views and the start view; a
  // line about no node, and every problem, prints still (A02).
  // None prints every line, as at the start. Like a write, it changes only what the log
  // prints next, so it is const too.
  void keep_to(std::span<const std::string> views) const;
  // While a person types a line at the terminal, each line the log prints takes the
  // line's place, which its owner then draws again; const, as keep_to is.
  void clears_row(bool clears) const;
  // The next line prints whole even when it repeats the one before, so a line a person
  // types gets its own answer, as a refusal the line before got too; a count waiting
  // prints first. Const, as keep_to is.
  void apart() const;
  // Swaps the lines printed since the last take into lines, and returns how many lead
  // it; what lines held is written over next, so a frame's take allocates nothing once
  // the lines have grown (CPP10), and what the log keeps stays bounded (A03).
  std::size_t take(std::vector<Logged> &lines) const;

  // What a crash's report says, as a crash writes it into the run's file: what crashed,
  // by its first line, and the node whose code ran then with its view, as a Speaker
  // names them, each empty for none.
  struct Crashed {
    std::string what;
    std::string node;
    std::string view;
  };
  // The report the last run in a log file's text ended with; none for a run that ended
  // any other way, as by itself or by a kill, which writes none.
  static std::optional<Crashed> crash_in(std::string_view text);
  // The file as it was before this run, which goes on in it: the runs before, as
  // crash_in reads them. It holds until the log's next line.
  std::string_view earlier() const;

private:
  // Whether the line written answers one refused, and one typed at that terminal.
  enum class Refusal { none, sent, at_terminal };

  // A line node code printed, as Printed hands it on, about the speaker: to std::cout
  // shown at the warn level, so it shows unless the node's level is error, and marked as
  // a node's output, not as a warning; to std::cerr as an error.
  void printed(std::string_view text, bool error) const;
  bool kept(Level level, std::string_view view) const;
  // shown: to the terminal and the file; else to the file alone, past what the terminal
  // shows.
  void print(Level level,
             Tag tag,
             std::string_view view,
             std::string_view node,
             std::string_view text,
             bool shown = true) const;
  void print_repeats() const;
  void emit(std::string_view tag, const char *color, std::string_view text) const;
  void to_file(std::string_view tag, std::string_view text) const;
  void stamp(std::string_view tag, std::string_view text, std::time_t &second) const;
  void keep(Level level,
            std::string_view mark,
            std::string_view text,
            std::string_view view,
            Refusal refusal) const;
  void add_to_file() const;
  void save() const;
  void remember(Level level, Tag tag, std::string_view node, std::string_view text) const;
  // In a crash (Crash::Last): the file as the run left it so far, what crashed and in
  // which node, the last lines and the footer, put together in room made with the log,
  // as a crash makes none.
  static std::size_t
  crashed(const void *log, std::string_view what, std::span<std::string_view> parts);
  void to_last(std::string_view text) const;
  std::array<std::string_view, 2> last() const;

  const Level _level;
  const bool _colors;
  const std::string _file;
  // The line emit makes, and the file's text, saved whole at each save (RA04); both keep
  // their capacity, so a line logged each frame allocates nothing once they have grown.
  mutable std::string _out;
  mutable std::string _text;
  mutable std::size_t _start = 0; // where the file lets lines go from, past its start
  std::size_t _earlier = 0;       // where this run's lines start, past the runs before
  mutable bool _unsaved = false; // a save failed, and the log said so once
  // What a write changes is only what the log prints next, so writers hold it const.
  // The two lines keep their capacity, so a line an operator logs each frame allocates
  // nothing (CPP10).
  mutable std::string _line;
  mutable std::string _previous;
  // The level and view of the line before, which its count keeps, so a terminal shows the
  // count where it shows the line, and where the line went, where its count goes.
  mutable Level _previous_level = Level::info;
  mutable std::string _previous_view;
  mutable bool _previous_shown = true;
  mutable Refusal _previous_refusal = Refusal::none;
  mutable Refusal _refusing = Refusal::none; // while refused writes
  mutable std::vector<std::string> _views; // as keep_to named them
  mutable std::uint64_t _repeats = 0;
  // The second the last line printed at, apart for lines only the file keeps, so the
  // terminal shows each new second as if the file kept nothing more.
  mutable std::time_t _second = 0;
  mutable std::time_t _filed_second = 0;
  mutable std::vector<Logged> _kept; // the first _count since the last take
  mutable std::size_t _count = 0;
  mutable bool _clears_row = false;
  mutable Speaker _speaker; // none, at the process level, outside a node's call
  // The one holding std::cout and std::cerr while it lives, which hands the log each line
  // printed, and which the log borrows to end a speaker's lines as the speaker changes.
  friend class Printed;
  mutable const Printed *_printed = nullptr;
  // The last lines at every level, while a file is kept, in a ring that writes over its
  // oldest: made once, so a line allocates nothing (CPP10), and its size bounds them
  // (A03). Each line starts with its time and level, and repeats count as the file's do.
  mutable std::vector<char> _last;
  mutable std::size_t _last_end = 0; // where the next line goes
  mutable bool _last_full = false;   // and whether it wrote over the oldest yet
  mutable std::string _lasting;      // the line going in
  mutable std::string _last_previous;
  mutable std::uint64_t _last_repeats = 0;
  mutable std::time_t _last_second = 0;
  mutable std::array<char, 10> _last_time{};
  mutable std::vector<char> _crashed; // the room crashed puts its text together in
  std::unique_ptr<Crash> _crash;      // while a file is kept
};

// What node code prints to std::cout and std::cerr, a line at a time, as the log's own
// lines about the node speaking (Log::printed), so a print shows where the log does: the
// terminal, a terminal in a window, and the run's file. It holds both streams while it
// lives, made once by the log's owner (A01), and hands them back, a line not ended
// printed first. printf writes past it, to standard output.
class Printed {
public:
  explicit Printed(const Log &log);
  ~Printed();
  Printed(const Printed &) = delete;
  Printed &operator=(const Printed &) = delete;

private:
  // A line not ended, printed as if it were, as the log's speaker changes.
  friend class Log::Speaking;
  void end_lines() const;

  class Lines; // a stream buffer, in Log.cpp
  const Log &_log;
  std::unique_ptr<Lines> _out;
  std::unique_ptr<Lines> _err;
};

} // namespace VP
