#include "baseclasses/Log.cpp"

#include "runtime/Text.h"
#include "tools/bench/Bench.h"

#include <array>
#include <cctype>
#include <format>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// baseclasses/Log.h and Log.cpp: the log every module writes to (C09, V09). A row's log
// keeps its file in the row's sandbox, and the rows show what it printed as that file
// holds it, plain, from past its header, without the clock's column; what went to
// standard output besides is dropped, unless a row is about it.

namespace VP::bench {

struct LogKept {
  using type = bool (Log::*)(Level, std::string_view) const;
  friend constexpr type reach(LogKept);
};
template struct Reach<LogKept, &Log::kept>;
struct LogAddToFile {
  using type = void (Log::*)() const;
  friend constexpr type reach(LogAddToFile);
};
template struct Reach<LogAddToFile, &Log::add_to_file>;
struct LogText {
  using type = std::string Log::*;
  friend constexpr type reach(LogText);
};
template struct Reach<LogText, &Log::_text>;
struct LogOut {
  using type = std::string Log::*;
  friend constexpr type reach(LogOut);
};
template struct Reach<LogOut, &Log::_out>;
struct LogStart {
  using type = std::size_t Log::*;
  friend constexpr type reach(LogStart);
};
template struct Reach<LogStart, &Log::_start>;
struct LogUnsaved {
  using type = bool Log::*;
  friend constexpr type reach(LogUnsaved);
};
template struct Reach<LogUnsaved, &Log::_unsaved>;
struct LogPrinted {
  using type = void (Log::*)(std::string_view, bool) const;
  friend constexpr type reach(LogPrinted);
};
template struct Reach<LogPrinted, &Log::printed>;
struct LogCrashed {
  using type = std::size_t (*)(const void *,
                               std::string_view,
                               std::span<std::string_view>);
  friend constexpr type reach(LogCrashed);
};
template struct Reach<LogCrashed, &Log::crashed>;
struct LogLast {
  using type = std::vector<char> Log::*;
  friend constexpr type reach(LogLast);
};
template struct Reach<LogLast, &Log::_last>;
struct LogLastEnd {
  using type = std::size_t Log::*;
  friend constexpr type reach(LogLastEnd);
};
template struct Reach<LogLastEnd, &Log::_last_end>;

namespace domain {
// What a line of the log says: one line or several, ends of lines, bytes a terminal
// obeys.
struct LogText {};
// A view a line is about, by the name a line addresses it with.
struct ViewName {};
// The views keep_to keeps to.
struct ViewNames {};
// add_to_file's sizes, about the file's room: a header's bytes, rows of lines, and how
// long the line added is.
struct HeaderBytes {};
struct LineRows {};
struct Added {};
} // namespace domain

template <> struct Gen<domain::LogText> {
  using type = std::string;
  static std::vector<std::string> edges() {
    return {"a",
            "",
            "a\nb",
            "a\n",
            "a\n\n",
            "\n",
            "\x1b[2J",
            "a\tb",
            "\x7f",
            "a\r",
            "a\r\nb",
            "{!!!} a",
            "\xc3\xa9",
            "%s %n",
            std::string(300, 'a')};
  }
  static std::string random(Random &random) {
    return words::drawn(random, "ab \n\t\r\x1b", 10);
  }
};

template <> struct Gen<domain::ViewName> {
  using type = std::string;
  static std::vector<std::string> edges() {
    return {"", "a", "b", "ide"};
  }
  static std::string random(Random &random) {
    return edges()[random.below(edges().size())];
  }
};

template <> struct Gen<domain::ViewNames> {
  using type = std::vector<std::string>;
  static std::vector<type> edges() {
    return {{"a"}, {}, {"a", "b"}, {"ide"}, {""}};
  }
  static type random(Random &random) {
    return edges()[random.below(edges().size())];
  }
};

// Sizes from the edges' alone: the file's room is 1 MiB, which 210 rows of 50 lines of
// 100 bytes pass.
template <class Domain, std::size_t... Values> struct Sizes {
  using type = std::size_t;
  static std::vector<std::size_t> edges() {
    return {Values...};
  }
  static std::size_t random(Random &random) {
    return edges()[random.below(sizeof...(Values))];
  }
};
template <> struct Gen<domain::HeaderBytes> : Sizes<domain::HeaderBytes, 10, 0, 63> {};
template <>
struct Gen<domain::LineRows> : Sizes<domain::LineRows, 1, 0, 209, 210, 211, 299> {};
template <> struct Gen<domain::Added> : Sizes<domain::Added, 1, 0, 2> {};

template <> struct Gen<Level> {
  using type = Level;
  static std::vector<Level> edges() {
    return {Level::warn, Level::error, Level::info, Level::debug};
  }
  static Level random(Random &random) {
    return static_cast<Level>(random.below(level_names.size()));
  }
};

template <> struct Gen<Tag> {
  using type = Tag;
  static std::vector<Tag> edges() {
    return {Tag::run, Tag::gpu, Tag::swp, Tag::nod, Tag::mem, Tag::mod, Tag::out};
  }
  static Tag random(Random &random) {
    return static_cast<Tag>(random.below(marks.size()));
  }
};

template <> struct Shown<Level> {
  static std::string text(Level level, Names &) {
    return std::string(level_names.at(static_cast<std::size_t>(level)));
  }
};

template <> struct Shown<Tag> {
  static std::string text(Tag tag, Names &) {
    return std::string(marks.at(static_cast<std::size_t>(tag)).text);
  }
};

// With the view it is about, when not the start view, as a desk's terminal sorts it by,
// whether it answers a line refused, and one typed at the terminal vulpen started from.
template <> struct Shown<Logged> {
  static std::string text(const Logged &line, Names &names) {
    return show(line.level, names) + " " + escaped(line.text) +
           (line.view.empty() ? "" : " about view " + escaped(line.view)) +
           (line.refusal ? " a refusal" : "") +
           (line.at_terminal ? " at the terminal" : "");
  }
};

namespace {

constexpr std::string_view title = "bench";
constexpr std::string_view file_name = "run.log";
constexpr std::size_t big_line = 100;
// The add_to_file rows: rows of this many lines of big_line bytes.
constexpr std::size_t rows_of_lines = 50;

// A log's lines without the clock's column, the header's and footer's by a word each.
std::vector<std::string> unclocked(std::string_view text) {
  std::vector<std::string> lines;
  for (const std::string_view line : lines_in(text)) {
    const std::string_view shown =
        line.substr(std::min(line.size(), std::size_t{time_width}));
    lines.emplace_back(shown == rule         ? "<rule>"
                       : shown == banner     ? "<banner>"
                       : shown == credit     ? "<credit>"
                       : shown == dedication ? "<dedication>"
                                             : std::string(shown));
  }
  return lines;
}

// A failure's last lines carry their own clock, HH:MM:SS: <time> for it.
std::string untimed(std::string line) {
  for (std::size_t at = 0; at + 8 <= line.size(); ++at)
    if (line[at + 2] == ':' && line[at + 5] == ':' &&
        std::isdigit(static_cast<unsigned char>(line[at])) != 0)
      line.replace(at, 8, "<time>");
  return line;
}

// What the log printed past its header, as its file holds it, each line without the
// clock's column.
std::vector<std::string> written(const Log &log) {
  return unclocked(
      std::string_view(log.*reach(LogText{})).substr(log.*reach(LogStart{})));
}

std::vector<Logged> taken(const Log &log) {
  std::vector<Logged> lines;
  lines.resize(log.take(lines));
  return lines;
}

std::filesystem::path fresh(const Rows &rows) {
  const std::filesystem::path file = rows.root() / file_name;
  if (std::filesystem::exists(file))
    Files::remove(file);
  return file;
}

// What runs before left in a file of this many bytes: numbered lines of big_line bytes,
// the first one longer, so the whole comes out even.
std::string runs_before(std::size_t size) {
  const std::size_t after_first = size / big_line - 1;
  std::string text;
  for (std::size_t number = 0; number <= after_first; ++number) {
    std::string line = std::format("before {:05}", number);
    line.resize((number == 0 ? size - after_first * big_line : big_line) - 1, '.');
    text.append(line).append("\n");
  }
  return text;
}

// Whether a file's first line starts under the date and time, not the blank column.
bool timed(std::string_view text) {
  return text.size() >= time_width &&
         text.substr(0, time_width) != std::string(time_width, ' ');
}

// A log, written to, as a row records it: what it printed and what take hands on.
struct Said {
  std::vector<std::string> printed;
  std::vector<Logged> kept;
};

} // namespace

template <> struct Shown<Said> {
  static std::string text(const Said &said, Names &names) {
    return "printed " + show(said.printed, names) + " kept " + show(said.kept, names);
  }
};

void cases(Bench &bench) {
  bench.sweep("Log.h/level_named", level_named, domain::Word{});
  bench.holds("Log.h/level_named", "each level's name reads back as it", [](Level level) {
    return level_named(level_names.at(static_cast<std::size_t>(level))) == level;
  });

  // Made with a file that holds a run before, or none, and gone again: whether the file
  // still starts with the run before, and its lines after it.
  bench.sweep(
      "Log.cpp/Log::Log",
      [](const Rows &rows, Level level, std::string_view before) {
        const std::filesystem::path file = fresh(rows);
        if (!before.empty())
          Files::save(file, before);
        rows.quiet([&] { return Log(level, title, file.string()).level(); });
        const std::string text = Files::text(file);
        return std::pair{text.starts_with(before),
                         unclocked(std::string_view(text).substr(before.size()))};
      },
      domain::Type{},
      domain::LogText{});
  bench.sweep("Log.cpp/Log::Log a folder for a file", [](const Rows &rows, Level level) {
    const std::filesystem::path folder = rows.root() / "folder.log";
    if (!std::filesystem::exists(folder / "inside"))
      Files::save(folder / "inside", "");
    return rows.quiet([&] { return written(Log(level, title, folder.string())); });
  });
  bench.leaves_out("Log.cpp/Log::Log a folder for a file",
                   "locale",
                   "the message is the C library's, in the process's language");

  // The runs before keep at most half the file's room, 524,288 bytes: their newest lines,
  // each whole, and all of them at exactly half. A row shows the lines kept, by number.
  bench.check("Log.cpp/Log::Log runs before, past half the room", [](Rows &rows) {
    for (const std::size_t past : {0, 1, 1000}) {
      const std::filesystem::path file = fresh(rows);
      const std::size_t size = file_capacity / 2 + past;
      Files::save(file, runs_before(size));
      rows.quiet([&] { return Log(Level::warn, title, file.string()).level(); });
      const std::string text = Files::text(file);
      std::size_t kept = 0;
      std::string_view first;
      std::string_view last;
      for (const std::string_view line : lines_in(text)) {
        if (line.starts_with(' ')) // this run's lines start in the clock's column
          continue;
        last = line.substr(0, line.find('.'));
        if (kept++ == 0)
          first = last;
      }
      rows.row(std::format(
          "{} bytes before -> {} lines kept, \"{}\" to \"{}\"", size, kept, first, last));
    }
  });

  bench.sweep(
      "Log.cpp/Log::write",
      [](const Rows &rows, Level process, Level level, Tag tag, std::string_view text) {
        return rows.quiet([&] {
          const Log log(process, title, fresh(rows).string());
          taken(log);
          log.write(level, tag, text);
          return Said{written(log), taken(log)};
        });
      },
      domain::Type{},
      domain::Type{},
      domain::Type{},
      domain::LogText{});

  bench.sweep(
      "Log.cpp/Log::write about a node",
      [](const Rows &rows,
         Level level,
         Level shown,
         std::string_view view,
         std::string_view node,
         std::string_view text) {
        return rows.quiet([&] {
          const Log log(Level::warn, title, fresh(rows).string());
          const std::vector<std::string> kept{"a"};
          log.keep_to(kept);
          taken(log);
          log.write(level, shown, Tag::nod, view, node, text);
          return Said{written(log), taken(log)};
        });
      },
      domain::Type{},
      domain::Type{},
      domain::ViewName{},
      domain::Name{},
      domain::LogText{});

  bench.sweep(
      "Log.cpp/Log::kept",
      [](const Rows &rows,
         const std::vector<std::string> &views,
         Level level,
         std::string_view view) {
        return rows.quiet([&] {
          const Log log(Level::warn, title);
          log.keep_to(views);
          return (log.*reach(LogKept{}))(level, view);
        });
      },
      domain::ViewNames{},
      domain::Type{},
      domain::ViewName{});

  // The same line again only counts, until another line or apart.
  bench.sweep(
      "Log.cpp/Log::print repeats",
      [](const Rows &rows, std::uint8_t times, bool apart, std::string_view view) {
        return rows.quiet([&] {
          const Log log(Level::debug, title, fresh(rows).string());
          for (std::uint8_t time = 0; time < times % 5; ++time) {
            log.write(Level::info, Level::info, Tag::nod, view, "a", "same");
            if (apart)
              log.apart();
          }
          log.write(Level::info, Tag::run, "other");
          return Said{written(log), taken(log)};
        });
      },
      domain::Type{},
      domain::Type{},
      domain::ViewName{});

  // A line refused, as often as times, then one typed at the terminal vulpen was started
  // from, then an error with the same words that is no refusal: what take hands on marks
  // the refusals, the terminal's, their count, and the error apart, though the file
  // reads the same.
  bench.sweep(
      "Log.cpp/Log::refused",
      [](const Rows &rows, std::uint8_t times) {
        return rows.quiet([&] {
          const Log log(Level::debug, title, fresh(rows).string());
          for (std::uint8_t time = 0; time < times % 4; ++time)
            log.refused("no such move");
          log.refused("no such move", true);
          log.write(Level::error, Tag::run, "no such move");
          log.write(Level::info, Tag::run, "other");
          return Said{written(log), taken(log)};
        });
      },
      domain::Type{});

  // A line about a node of view b, the same three times, at each level: its count keeps
  // the line's level and view, so a terminal shows the count where it shows the line.
  bench.sweep(
      "Log.cpp/Log::print repeats at a level",
      [](const Rows &rows, Level level) {
        return rows.quiet([&] {
          const Log log(Level::debug, title, fresh(rows).string());
          for (int time = 0; time < 3; ++time)
            log.write(level, Level::debug, Tag::nod, "b", "a", "same");
          log.write(Level::info, Tag::run, "other");
          return Said{written(log), taken(log)};
        });
      },
      domain::Type{});

  // What a node printed: to std::cout at the warn level unless the node's level is
  // error, to std::cerr as an error, a line at a time; a line not ended prints as the
  // Printed goes, after the speaker went, as the log's owner holds it for the run.
  bench.sweep(
      "Log.cpp/Printed",
      [](const Rows &rows, std::string_view out, std::string_view error, Level shown) {
        return rows.quiet([&] {
          const Log log(Level::warn, title, fresh(rows).string());
          {
            const Printed printed(log);
            const Log::Speaking speaking(log, {.view = "", .node = "n", .shown = shown});
            std::cout << out;
            std::cerr << error;
          }
          return Said{written(log), taken(log)};
        });
      },
      domain::LogText{},
      domain::LogText{});
  bench.leaves_out("Log.cpp/Printed",
                   "threads",
                   "std::cout and std::cerr are the process's, which one Printed holds");

  // A string reaches the stream a run at a time; put and std::endl hand it a character
  // at a time, which reaches the log alike.
  bench.check("Log.cpp/Printed, a character at a time", [](Rows &rows) {
    const Said said = rows.quiet([&] {
      const Log log(Level::warn, title, fresh(rows).string());
      taken(log);
      {
        const Printed printed(log);
        const Log::Speaking speaking(log, {.node = "n", .shown = Level::warn});
        std::cout << "ab" << std::endl;
        std::cout.put('c').put('\n');
        std::cerr.put('e') << std::endl;
      }
      return Said{written(log), taken(log)};
    });
    Names names;
    rows.row("\"ab\" and std::endl, put 'c' and '\\n', to errors put 'e' and std::endl "
             "-> " +
             show(said, names));
  });
  bench.leaves_out("Log.cpp/Printed, a character at a time",
                   "threads",
                   "std::cout and std::cerr are the process's, which one Printed holds");

  // A Windows line break's \r is part of the break wherever it stands, the text's first
  // character too, and a \r alone shows as its code.
  bench.check("Log.cpp/compose, a Windows line break", [](Rows &rows) {
    std::string line;
    for (const std::string_view text : {"\r\na", "a\r\nb", "\ra"}) {
      compose(line, Level::info, Tag::run, {}, text);
      rows.row(std::format("{} -> {}", escaped(text), escaped(line)));
    }
  });

  // A run that fails leaves in its file its last lines at every level, each once, a
  // repeat counted, then the session's lines; a line each row, numbered, as the record
  // sorts its rows, their clock as <time>.
  bench.check("Log.cpp/Log::failed", [](Rows &rows) {
    const std::filesystem::path file = fresh(rows);
    rows.quiet([&] {
      const Log log(Level::warn, title, file.string());
      {
        const Printed printed(log);
        const Log::Speaking speaking(log, {.node = "n", .shown = Level::warn});
        std::cout << "said" << std::endl;
        std::cerr << "broke" << std::endl;
      }
      log.write(Level::info, Tag::run, "after");
      log.write(Level::info, Tag::run, "after");
      log.write(Level::debug, Tag::run, "last");
      log.failed("node add n\n");
      return 0;
    });
    const std::string text = Files::text(file);
    const std::size_t found = text.find(failed_line);
    const std::size_t from =
        found == std::string::npos ? 0 : text.rfind('\n', found) + 1; // its line's start
    std::size_t number = 0;
    for (const std::string &line : unclocked(std::string_view(text).substr(from)))
      rows.row(std::format("{:02} {}", ++number, untimed(line)));
  });
  bench.leaves_out("Log.cpp/Log::failed",
                   "threads",
                   "std::cout and std::cerr are the process's, which one Printed holds");

  // Past the ring's room the oldest of the last lines go, the first kept whole, the
  // newest last: how many a failure leaves, and the first and the last of them, as the
  // file has them. Filled exactly to its end, the ring keeps all but its oldest line,
  // which last takes for one written over. A line longer than the ring goes whole, as its
  // start is gone, and the line after it stays.
  bench.check("Log.cpp/Log::last", [](Rows &rows) {
    const auto failed_with = [&](std::string_view what, const auto &logging) {
      const std::filesystem::path file = fresh(rows);
      rows.quiet([&] {
        const Log log(Level::warn, title, file.string());
        logging(log);
        log.failed("");
        return 0;
      });
      const std::string text = Files::text(file);
      const std::size_t found = text.find(failed_line);
      std::vector<std::string> kept;
      bool past = false;
      for (const std::string &line : unclocked(
               std::string_view(text).substr(found == std::string::npos ? 0 : found))) {
        if (past && line != "<rule>" && line != "<credit>" && line != "<dedication>")
          kept.push_back(untimed(line).substr(0, 40));
        past = true;
      }
      rows.row(std::format("{} -> {} kept, first {}, last {}",
                           what,
                           kept.size(),
                           escaped(kept.empty() ? std::string() : kept.front()),
                           escaped(kept.empty() ? std::string() : kept.back())));
    };
    failed_with("3000 debug lines", [](const Log &log) {
      for (int number = 0; number < 3000; ++number)
        log.write(Level::debug,
                  Tag::run,
                  std::format("line {:04} {}", number, std::string(big_line, '.')));
    });
    failed_with("a ring filled exactly to its end", [](const Log &log) {
      const std::size_t room = (log.*reach(LogLast{})).size();
      const auto end = [&] { return log.*reach(LogLastEnd{}); };
      const std::size_t before = end();
      log.write(Level::debug, Tag::run, "x");
      const std::size_t columns = end() - before - 1; // a line's bytes but its text's
      for (int number = 0; room - end() > 2 * (columns + big_line); ++number)
        log.write(Level::debug,
                  Tag::run,
                  std::format("fill {:04} {}", number, std::string(big_line - 10, '.')));
      log.write(Level::debug, Tag::run, std::string(room - end() - columns, '='));
    });
    failed_with("a line longer than the ring, then after", [](const Log &log) {
      log.write(Level::debug,
                Tag::run,
                std::string((log.*reach(LogLast{})).size() + 1000, '-'));
      log.write(Level::debug, Tag::run, "after");
    });
  });

  // In a crash: what crashed, each further line of it under the first, the node and the
  // view speaking, the line naming the failure, then the last lines and the footer, the
  // parts a crash writes whole after the file so far; a line each row, numbered.
  bench.check("Log.cpp/Log::crashed", [](Rows &rows) {
    const auto crashing = [&](std::string_view what,
                              const Log::Speaker &speaker,
                              std::string_view crashed =
                                  "SIGSEGV, a read\n#0 a(+0x1)\n#1 b(+0x2)") {
      std::string written;
      rows.quiet([&] {
        const Log log(Level::warn, title, fresh(rows).string());
        log.write(Level::info, Tag::run, "before");
        const Log::Speaking speaking(log, speaker);
        std::array<std::string_view, 8> parts{};
        const std::size_t filled = reach(LogCrashed{})(&log, crashed, parts);
        for (std::size_t at = 1; at < filled; ++at)
          written += parts[at];
        return 0;
      });
      std::size_t number = 0;
      for (const std::string &line : unclocked(written))
        rows.row(std::format("{} {:02} {}", what, ++number, untimed(line)));
    };
    crashing("in node n of view v", {.view = "v", .node = "n", .shown = Level::warn});
    crashing("in node n of the start view", {.node = "n", .shown = Level::warn});
    crashing("in no node", {.shown = Level::warn});
    crashing("its text ending in a line break",
             {.shown = Level::warn},
             "SIGABRT, an abort, as std::terminate makes\n#0 a(+0x1)\n");
  });

  // What the next start reads of a crash: the file as a crash leaves it, the parts it
  // writes one after another, gives back what crashed, by its first line, with its node
  // and view; a run that ended by itself gives none, nor does a line of a node that
  // quotes a report, nor a run after the crashed one in the same file, whose own lines
  // are the last; that run's log hands the runs before it, which hold the report.
  bench.check("Log.cpp/Log::crash_in", [](Rows &rows) {
    const auto left = [&](const Log::Speaker &speaker, std::string_view crashed) {
      std::string written;
      rows.quiet([&] {
        const Log log(Level::warn, title, fresh(rows).string());
        log.write(Level::info, Tag::run, "before");
        const Log::Speaking speaking(log, speaker);
        std::array<std::string_view, 8> parts{};
        const std::size_t filled = reach(LogCrashed{})(&log, crashed, parts);
        for (std::size_t at = 0; at < filled; ++at)
          written += parts[at];
        return 0;
      });
      return written;
    };
    const auto read = [&](std::string_view what, std::string_view text) {
      const std::optional<Log::Crashed> crashed = Log::crash_in(text);
      rows.row(std::format("{}: {}",
                           what,
                           crashed ? std::format("what {} node {} view {}",
                                                 escaped(crashed->what),
                                                 escaped(crashed->node),
                                                 escaped(crashed->view))
                                   : std::string("none")));
    };
    constexpr std::string_view fault = "SIGSEGV, a read\n#0 a(+0x1)\n#1 b(+0x2)";
    const std::string in_view =
        left({.view = "v", .node = "n", .shown = Level::warn}, fault);
    read("in node n of view v", in_view);
    read("in node n of the start view", left({.node = "n", .shown = Level::warn}, fault));
    read("in no node", left({.shown = Level::warn}, fault));
    read("its text ending in a line break",
         left({.view = "v", .node = "n", .shown = Level::warn},
              "SIGABRT, an abort, as std::terminate makes\n#0 a(+0x1)\n"));
    read("an empty text", "");
    const std::string ended = rows.quiet([&] {
      const std::filesystem::path file = fresh(rows);
      {
        const Log log(Level::warn, title, file.string());
        log.write(Level::error, Tag::run, "a problem, and the run ends by itself");
      }
      return Files::text(file);
    });
    read("a run that ended by itself", ended);
    read("a node's line quoting a report",
         ended + "                     {out} n: \n"
                 "                     {out} n:                      {!!!} crashed: "
                 "SIGSEGV\n");
    read("a run that ended by itself after one that crashed", in_view + ended);
    read("a run that crashed after one that ended by itself", ended + in_view);
    const std::filesystem::path going = fresh(rows);
    Files::save(going, in_view);
    const std::string before = rows.quiet(
        [&] { return std::string(Log(Level::warn, title, going.string()).earlier()); });
    read("the log going on in the crashed run's file, as the file is",
         Files::text(going));
    read("the log going on in the crashed run's file, the runs before", before);
  });

  bench.holds("Log.cpp/Log::Speaking",
              "the speaker before comes back, however deep",
              [](const Rows &rows, std::uint8_t depth) {
                return rows.quiet([&] {
                  const Log log(Level::warn, title);
                  const auto speaker = [&] {
                    std::vector<Logged> lines;
                    log.apart();
                    (log.*reach(LogPrinted{}))("x", false);
                    lines.resize(log.take(lines));
                    return lines.empty() ? std::string("none") : lines.back().text;
                  };
                  const std::string before = speaker();
                  const std::function<void(int)> nest = [&](int left) {
                    if (left <= 0)
                      return;
                    const Log::Speaking speaking(log,
                                                 {.node = "n", .shown = Level::debug});
                    nest(left - 1);
                  };
                  nest(depth % 8);
                  return speaker() == before;
                });
              });

  // While a line is typed, each line the log prints first clears the row it takes: the
  // row shows what the call printed to standard output, the clear's bytes included.
  bench.check("Log.cpp/Log::clears_row", [](Rows &rows) {
    for (const bool clears : {false, true}) {
      const Log log(Level::warn, title);
      rows.skip();
      log.clears_row(clears);
      log.write(Level::warn, Tag::run, "a");
      rows.row(std::format("({}) then a warning", clears));
    }
    rows.skip();
  });

  // A file the log can no longer save is said once, and the run goes on.
  bench.check("Log.cpp/Log::save", [](Rows &rows) {
    const Said said = rows.quiet([&] {
      const std::filesystem::path file = fresh(rows);
      const Log log(Level::warn, title, file.string());
      Files::remove(file);
      Files::save(file / "inside", ""); // a folder where the file was
      taken(log);
      log.write(Level::error, Tag::run, "first");
      log.write(Level::error, Tag::run, "second");
      return Said{written(log), taken(log)};
    });
    Names names;
    rows.row("a folder where its file was, then two errors -> " + show(said, names));
    Files::remove(rows.root() / file_name / "inside");
  });
  bench.leaves_out("Log.cpp/Log::save",
                   "locale",
                   "the message is the C library's, in the process's language");

  // Saved when made, at each problem and at the end: an info line waits on disk for the
  // next save, and a warning takes it along. The first line the log prints is under the
  // date and time, as no second came before it.
  bench.check("Log.cpp/Log::save as the run goes", [](Rows &rows) {
    const std::filesystem::path file = fresh(rows);
    const auto on_disk = [&] {
      Names names;
      return show(unclocked(Files::text(file)), names);
    };
    {
      const Log log(Level::info, title, file.string());
      rows.skip();
      rows.row(std::format("1. made -> under the time {}, the file holds {}",
                           timed(Files::text(file)),
                           on_disk()));
      log.write(Level::info, Tag::run, "a");
      rows.skip();
      rows.row("2. an info line -> the file holds " + on_disk());
      log.write(Level::warn, Tag::run, "w");
      rows.skip();
      rows.row("3. a warning -> the file holds " + on_disk());
    }
    rows.skip();
  });

  // Past the file's room, the oldest half of the run's lines go, the header stays. The
  // log's own text is set by hand, and its save at the end held back.
  bench.sweep(
      "Log.cpp/Log::add_to_file",
      [](const Rows &rows, std::size_t header, std::size_t lines, std::size_t added) {
        return rows.quiet([&] {
          Log log(Level::warn, title, fresh(rows).string());
          std::string &text = log.*reach(LogText{});
          text.assign(header, 'h');
          for (std::size_t line = 0; line < lines * rows_of_lines; ++line)
            text.append(big_line - 1, 'a').append("\n");
          log.*reach(LogStart{}) = header;
          const std::string last = std::string(added * big_line, 'n') + "\n";
          log.*reach(LogOut{}) = last;
          log.*reach(LogUnsaved{}) = true;
          (log.*reach(LogAddToFile{}))();
          return std::format("{} bytes, header kept {}, last line kept {}",
                             text.size(),
                             text.substr(0, header) == std::string(header, 'h'),
                             text.ends_with(last));
        });
      },
      domain::HeaderBytes{},
      domain::LineRows{},
      domain::Added{});

  // At its room exactly the file keeps every line; a byte past it, the older half of the
  // run's lines go, as in the rows above.
  bench.check("Log.cpp/Log::add_to_file at its room", [](Rows &rows) {
    for (const std::size_t past : {0, 1}) {
      const std::string said = rows.quiet([&] {
        constexpr std::size_t header = 10;
        constexpr std::size_t lines = (file_capacity - header) / big_line;
        Log log(Level::warn, title, fresh(rows).string());
        std::string &text = log.*reach(LogText{});
        text.assign(header, 'h');
        for (std::size_t line = 0; line < lines; ++line)
          text.append(big_line - 1, 'a').append("\n");
        log.*reach(LogStart{}) = header;
        const std::string last =
            std::string(file_capacity - text.size() - 1 + past, 'n') + "\n";
        log.*reach(LogOut{}) = last;
        log.*reach(LogUnsaved{}) = true;
        (log.*reach(LogAddToFile{}))();
        return std::format("{} bytes, header kept {}, last line kept {}",
                           text.size(),
                           text.substr(0, header) == std::string(header, 'h'),
                           text.ends_with(last));
      });
      rows.row(std::format(
          "{} -> {}", past == 0 ? "the room exactly" : "a byte past it", said));
    }
  });
}

} // namespace VP::bench
