#pragma once

#include "runtime/Operator.h"
#include "runtime/View.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <limits>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// Only Agent.cpp includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: where a run's mailbox is, what
// each side hands the other there, and how a mailbox is named, beats and goes.
namespace {

// "And the LORD answered me, and said, Write the vision, and make it plain upon tables,
// that he may run that readeth it." Habakkuk 2:2

// Each run keeps its mailbox in a folder of its own, in .vulpen/ beside the part's own
// manifest, as parts keep theirs beside a manifest (RP02): the person's own tree, which
// no other user writes into, as anyone may into the system's temp folder, and where their
// Claude Code, working in it, finds it.
constexpr std::string_view mailboxes = ".vulpen/agent";
constexpr std::size_t name_digits = 16;
constexpr std::string_view hex_digits = "0123456789abcdef";
// In a mailbox: what the agent hands vulpen, what vulpen hands the agent, and where this
// run started and that it still runs. Dotted, so the file port's saves and removes there
// never make the views list their files anew.
constexpr std::string_view to_vulpen = ".vulpen";
constexpr std::string_view to_agent = ".agent";
constexpr std::string_view about = ".about";
// What the person typed while claude answered a turn, a file a message, numbered so they
// sort as typed, as wide as any count, which the bridge hands Claude Code as typed until
// the answer ends.
constexpr std::string_view typed_kind = ".typed";
// What tells a turn's bridge to end Claude's run, as ai /stop does.
constexpr std::string_view stop_kind = ".stop";
// What a run left with turns in flight, a key and its value a row, for the run that takes
// the mailbox over; and what asks a turn's bridge there whether it still works for it.
constexpr std::string_view turns_file = ".turns";
constexpr std::string_view again_kind = ".again";
constexpr std::size_t typed_digits = std::numeric_limits<std::size_t>::digits10 + 1;
// A run that starts clears the mailboxes whose beat stopped ten minutes ago, as every run
// that ended leaves one, so they stay as few as the runs of those minutes (A03).
constexpr auto silent_most = std::chrono::minutes(10);

// A mailbox's name: random, as nothing a replay compares holds it (C01).
std::string random_name() {
  std::random_device device;
  std::uniform_int_distribution<std::size_t> digit(0, hex_digits.size() - 1);
  std::string name;
  for (std::size_t at = 0; at < name_digits; ++at)
    name.push_back(hex_digits[digit(device)]);
  return name;
}

// The seconds an .about names after the key, as its beat or since, or another number a
// line gives; 0 for none, as a mailbox half made has.
std::int64_t seconds_of(std::string_view text, std::string_view key) {
  std::int64_t seconds = 0;
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    const std::string_view line = text.substr(at, end - at);
    if (line.starts_with(key))
      std::from_chars(line.data() + key.size(), line.data() + line.size(), seconds);
    at = end + 1;
  }
  return seconds;
}

std::int64_t beat_of(std::string_view text) {
  return seconds_of(text, "beat ");
}

// The rest of the first row that starts with the key, as the view an .about says its run
// started with, or how a job's end says it ended; none for none.
std::string_view row_of(std::string_view text, std::string_view key) {
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    if (const std::string_view line = text.substr(at, end - at); line.starts_with(key))
      return line.substr(key.size());
    at = end + 1;
  }
  return {};
}

// Through the port, which takes a folder along once its last file goes.
void remove_all(VP::FilePort &files, const std::filesystem::path &folder) {
  for (const std::string &name : files.list(folder.string()))
    if (name.ends_with('/'))
      remove_all(files, folder / std::string_view(name).substr(0, name.size() - 1));
    else
      files.remove((folder / name).string());
}

std::string stop_name(std::string_view turn) {
  return std::format("{}{}", turn, stop_kind);
}

std::string again_name(std::string_view turn) {
  return std::format("{}{}", turn, again_kind);
}

std::string typed_name(std::string_view turn, std::size_t count) {
  return std::format("{}.{:0{}}{}", turn, count, typed_digits, typed_kind);
}

// The words typed while the turn ran that the bridge took none of yet, oldest first.
std::vector<std::filesystem::path> typed_files(VP::FilePort &files,
                                               const std::filesystem::path &mailbox,
                                               std::string_view turn) {
  std::vector<std::filesystem::path> typed;
  for (const std::string &name : files.list((mailbox / to_agent).string()))
    if (name.starts_with(std::format("{}.", turn)) && name.ends_with(typed_kind))
      typed.push_back(mailbox / to_agent / name);
  return typed;
}

// Where vulpen started, which the plugin's server matches with its own folder to find
// this run; since when, as the newest run wins; now, in seconds since the epoch; the
// process that runs it, 0 where none is known; the manifest of the view it started
// with, by which the next run of that view knows a run that ended hard; and, as the run
// leaves turns in flight, that it left now, so their bridges wait for the next while
// that process lives, as it does through quit restart.
void beat(VP::FilePort &files,
          const std::filesystem::path &mailbox,
          std::int64_t since,
          std::int64_t now,
          std::int64_t process,
          std::string_view started,
          bool leaves = false) {
  files.save((mailbox / about).string(),
             std::format("folder {}\nsince {}\nbeat {}\nprocess {}\nview {}\n{}",
                         std::filesystem::current_path().string(),
                         since,
                         now,
                         process,
                         started,
                         leaves ? std::format("left {}\n", now) : std::string()));
}

// The mailboxes beside this run's whose beat stopped; the files beside them, as the
// conversations held, are none.
void clear_silent(VP::FilePort &files,
                  const std::filesystem::path &mailbox,
                  std::int64_t now) {
  const std::filesystem::path all = mailbox.parent_path();
  const std::int64_t oldest =
      now - std::chrono::duration_cast<std::chrono::seconds>(silent_most).count();
  for (const std::string &name : files.list(all.string())) {
    const std::filesystem::path folder =
        all / std::string_view(name).substr(0, name.size() - 1);
    if (!name.ends_with('/') || folder == mailbox)
      continue;
    std::int64_t beaten = 0;
    try {
      beaten = beat_of(files.read((folder / about).string()));
    } catch (const std::runtime_error &) {
      continue; // no .about yet: a run still making its mailbox
    }
    if (beaten < oldest)
      remove_all(files, folder);
  }
}

// What a file holds; none where it is not, as a mailbox gone with its run.
std::string read_or_none(VP::FilePort &files, const std::filesystem::path &file) {
  try {
    return files.read(file.string());
  } catch (const std::runtime_error &) {
    return {};
  }
}

// The process that runs vulpen, as the engine notes it beside the start view's manifest
// while it runs; 0 where it notes none, as in a bench.
std::int64_t process_of(VP::FilePort &files, const VP::View *start) {
  if (!start)
    return 0;
  const std::filesystem::path mark =
      std::filesystem::absolute(start->file).parent_path() / VP::session_folder /
      "running.ini";
  return seconds_of(read_or_none(files, mark), "process = ");
}

// The conversations beside the mailboxes are one run's at a time, as two runs writing
// them would give one number to two and overwrite each other's logs (A01): the first
// run's, named in a file beside them, until it ends, as it lets them go then, or its
// beat stops. A beat counts as stopped once it has not moved for as long as a bridge
// waits on one, by this run's own steady clock, as the bridge counts it, so a machine
// waking from sleep takes them from no run that still beats. A run that ended hard, by
// a crash or a kill, let nothing go, and its last beat is as fresh as a living run's for
// that long; but the next run of the view it started with runs that view alone, as the
// engine's mark says, so one that started with it before is gone, and waits for no beat.
constexpr std::string_view holder_file = "holder";
constexpr auto beat_alive = std::chrono::seconds(30);

// The view this run started with and when, where the run of it before ended hard and no
// other runs it now; no view where it ended by itself.
struct LoneRun {
  std::string_view started;
  std::int64_t since = 0;
};

class Holder {
public:
  // When the run started that holds the conversations, where another run does; none
  // where this run holds them, as it takes them where no run beating does, or from one
  // that started with this run's view before it and is gone. Now is the wall clock's, as
  // a beat is, in seconds since the epoch.
  std::optional<std::int64_t> other(VP::FilePort &files,
                                    const std::filesystem::path &mailbox,
                                    std::int64_t now,
                                    const LoneRun &alone = {}) {
    const std::filesystem::path all = mailbox.parent_path();
    const std::string mine = mailbox.filename().string();
    const std::string holder = read_or_none(files, all / holder_file);
    if (!holder.empty() && holder != mine) {
      const std::string about_it = read_or_none(files, all / holder / about);
      const bool gone = !alone.started.empty() &&
                        row_of(about_it, "view ") == alone.started &&
                        seconds_of(about_it, "since ") < alone.since;
      const std::int64_t beaten = beat_of(about_it);
      const auto steady = std::chrono::steady_clock::now();
      if (const bool first = holder != _watched; first || beaten != _beaten) {
        // A beat seen first lives where the wall clock says it came lately.
        const bool lately =
            !first || now - beaten < std::chrono::seconds(beat_alive).count();
        _watched = holder;
        _beaten = beaten;
        _moved = lately ? steady : steady - beat_alive;
      }
      if (!about_it.empty() && !gone && steady - _moved < beat_alive)
        return seconds_of(about_it, "since ");
    }
    if (holder != mine)
      files.save((all / holder_file).string(), mine);
    return std::nullopt;
  }

  // The mailbox a run left with turns in flight, which the next takes over in place of
  // one of its own, so what claude hands on or waits for keeps its path: where it is,
  // when it was left, and the turns, which go as they are taken, so of two runs starting
  // at once one has them. None where the last run left no turn, or still beats.
  struct Left {
    std::filesystem::path mailbox;
    std::int64_t at = 0;
    std::string turns;
  };

  static std::optional<Left> take_left(VP::FilePort &files,
                                       const std::filesystem::path &all) {
    const std::string holder = read_or_none(files, all / holder_file);
    if (holder.empty())
      return std::nullopt;
    Left left{.mailbox = all / holder};
    left.at = seconds_of(read_or_none(files, left.mailbox / about), "left ");
    if (left.at == 0)
      return std::nullopt;
    left.turns = read_or_none(files, left.mailbox / turns_file);
    try {
      files.remove((left.mailbox / turns_file).string());
    } catch (const std::runtime_error &) {
      return std::nullopt; // another run took them
    }
    return left;
  }

  // As the run ends with no turn in flight, the conversations go to the next run at once.
  static void let_go(VP::FilePort &files, const std::filesystem::path &mailbox) {
    const std::filesystem::path file = mailbox.parent_path() / holder_file;
    if (read_or_none(files, file) == mailbox.filename().string())
      files.remove(file.string());
  }

private:
  std::string _watched; // the mailbox of the run that holds them, as last read
  std::int64_t _beaten = 0;
  std::chrono::steady_clock::time_point _moved; // when its beat last moved
};

} // namespace
