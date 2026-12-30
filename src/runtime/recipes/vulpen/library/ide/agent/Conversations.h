#pragma once

#include "runtime/Operator.h"
#include "shared/Printed.h"
#include "shared/Words.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

// Only Agent.cpp includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: the conversations held here, a
// line each in a file beside the mailboxes, each by its number, the log of each, and the
// times a row says.
namespace {

// "And they said one to another, Did not our heart burn within us, while he talked with
// us by the way, and while he opened to us the scriptures?" Luke 24:32

// A conversation stays 30 days after it was last asked in, as Claude Code keeps its own
// transcripts by default (A03).
constexpr auto held_for = std::chrono::days(30);
// Beside the mailboxes, which are folders: the conversations held, newest first, the one
// each desk goes on in, and each one's log, as <number>.log; and where the bridge keeps
// a conversation's turns that changed files, as <number>.turns, with the newest one's
// changes, as <number>.diff, and the lines all of them changed that no commit took yet,
// as <number>.changes; git's logs of the commits that would, after the sizes they had as
// the bridge counted those lines, in one file for all; the settings it took of its own,
// as <number>.settings, which go with it; where it was last asked in, as <number>.where;
// and, while it goes on remotely, what brings it back, as <number>.remote, a key and its
// value a line, and what jobs that ended meanwhile were to ask in it, as <number>.asks.
constexpr std::string_view conversations_file = "conversations";
constexpr std::string_view current_file = "current";
constexpr std::string_view commits_file = "commits";
constexpr std::string_view committed_word = "committed";
constexpr std::string_view log_extension = ".log";
constexpr std::string_view diff_extension = ".diff";
constexpr std::string_view settings_extension = ".settings";
constexpr std::string_view where_extension = ".where";
constexpr std::string_view remote_extension = ".remote";
constexpr std::string_view asks_extension = ".asks";
constexpr std::string_view changes_extension = ".changes";
constexpr std::array<std::string_view, 8> held_extensions{log_extension,
                                                          diff_extension,
                                                          changes_extension,
                                                          ".turns",
                                                          settings_extension,
                                                          where_extension,
                                                          remote_extension,
                                                          asks_extension};
// The card lists the newest each a row, and the rest by their numbers; fewer of each
// other desk's, so this desk's stay in sight.
constexpr std::size_t listed_most = 8;
constexpr std::size_t others_most = 3;
constexpr std::size_t words_shown = 60; // bytes of the words that began one, on its row
constexpr char range_mark = '-';        // between the first and last of a range, as 1-20

std::int64_t seconds_now() {
  return std::chrono::duration_cast<std::chrono::seconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

// A conversation held here: its number, which stays its own, Claude Code's id for it,
// when it was last asked in or answered, in seconds since the epoch, its turns, and the
// first line of the words that began it.
struct Conversation {
  std::size_t number = 0;
  std::string session;
  std::int64_t used = 0;
  std::size_t turns = 0;
  std::string words;
};

// Where a conversation is: the view its lines go to, where a person last asked in it,
// empty for the start view, and the folder their paths count from, where ai was typed;
// the view whose desk it began in and stays in till ai /here, empty for the start view's,
// and that view's manifest, which says whether one closed can be loaded again.
struct Where {
  std::string view;
  std::string folder;
  std::string desk;
  std::string manifest;

  bool operator==(const Where &) const = default;
};

// A whole word as a number; none for any other word.
template <class Number> std::optional<Number> number_of(std::string_view word) {
  Number number{};
  const auto [past, failed] =
      std::from_chars(word.data(), word.data() + word.size(), number);
  if (failed != std::errc() || past != word.data() + word.size())
    return std::nullopt;
  return number;
}

// A conversation's number as a word names it, after a # or not.
std::optional<std::size_t> number_named(std::string_view word) {
  return number_of<std::size_t>(word.substr(word.starts_with(conversation_mark) ? 1 : 0));
}

// The first and last number a word names: one, as #3, or a range, as 1-20, #1-20 or
// #1-#20, either end first.
std::optional<std::pair<std::size_t, std::size_t>> range_named(std::string_view word) {
  const std::size_t mark = word.find(range_mark);
  const std::optional<std::size_t> first = number_named(word.substr(0, mark));
  const std::optional<std::size_t> last =
      mark == std::string_view::npos ? first : number_named(word.substr(mark + 1));
  if (!first || !last)
    return std::nullopt;
  return std::pair(std::min(*first, *last), std::max(*first, *last));
}

// The conversations file's lines, newest first, each its number, id, when, turns and
// words; a line that is none of them is passed over, as a hand may have edited the file.
std::vector<Conversation> conversations_in(std::string_view text) {
  std::vector<Conversation> held;
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    const std::string_view line = text.substr(at, end - at);
    at = end + 1;
    std::array<std::string_view, 4> fields;
    std::size_t from = 0;
    for (std::string_view &field : fields) {
      const std::size_t start = std::min(from, line.size());
      field = line.substr(start, std::min(line.find(' ', start), line.size()) - start);
      from = start + field.size() + 1;
    }
    const auto number = number_of<std::size_t>(fields[0]);
    const auto used = number_of<std::int64_t>(fields[2]);
    const auto turns = number_of<std::size_t>(fields[3]);
    if (!number || !used || !turns || from > line.size())
      continue;
    held.push_back({.number = *number,
                    .session = std::string(fields[1]),
                    .used = *used,
                    .turns = *turns,
                    .words = std::string(line.substr(from))});
  }
  return held;
}

// A file a conversation's turns changed, by its whole path, and the lines they added to
// it and removed from it that no commit took yet, as the bridge counts them; or, of
// those a commit took, that it did.
struct Changed {
  std::size_t added = 0;
  std::size_t removed = 0;
  bool committed = false;
  std::string path;
};

// The files of a conversation's changes file, a row each, its counts and its path parted
// by tabs, or the word committed, the last turn a commit took and its path, most lines
// first; a row that is none of them is passed over.
std::vector<Changed> changed_in(std::string_view text) {
  std::vector<Changed> files;
  for (const std::string_view row : VP::rows_in(text)) {
    const std::size_t first = std::min(row.find('\t'), row.size());
    const std::size_t second = std::min(row.find('\t', first + 1), row.size());
    const bool committed = row.substr(0, first) == committed_word;
    const auto added = committed ? std::optional<std::size_t>(0)
                                 : number_of<std::size_t>(row.substr(0, first));
    const auto removed = number_of<std::size_t>(row.substr(
        std::min(first + 1, row.size()), second - std::min(first + 1, second)));
    if (added && removed && second + 1 < row.size())
      files.push_back({.added = *added,
                       .removed = committed ? 0 : *removed,
                       .committed = committed,
                       .path = std::string(row.substr(second + 1))});
  }
  std::ranges::stable_sort(files, std::ranges::greater(), [](const Changed &file) {
    return file.added + file.removed;
  });
  return files;
}

// The lines added to all of them and removed from them, of no path.
Changed whole_of(std::span<const Changed> files) {
  Changed whole;
  for (const Changed &file : files) {
    whole.added += file.added;
    whole.removed += file.removed;
  }
  return whole;
}

std::string text_of(std::span<const Conversation> held) {
  std::string text;
  for (const Conversation &each : held)
    text.append(std::format("{} {} {} {} {}\n",
                            each.number,
                            each.session,
                            each.used,
                            each.turns,
                            each.words));
  return text;
}

// The time of day of a moment, in seconds since the epoch, as the person's own clock
// shows it, so the rows say when each question was asked; in UTC, so named, where no
// time zone database is to be had.
std::string clock_at(std::int64_t moment) {
  const std::chrono::sys_seconds at{std::chrono::seconds(moment)};
  try {
    return std::format("{:%H:%M:%S}",
                       std::chrono::zoned_time(std::chrono::current_zone(), at));
  } catch (const std::runtime_error &) {
    return std::format("{:%H:%M:%S} UTC", at);
  }
}

std::string clock_now() {
  return clock_at(seconds_now());
}

// How long ago a moment was, as a person says it.
std::string ago(std::int64_t moment) {
  using namespace std::chrono;
  const seconds past{seconds_now() - moment};
  if (past < minutes(1))
    return "just now";
  if (past < hours(1))
    return std::format("{} min ago", duration_cast<minutes>(past).count());
  if (past < days(1))
    return std::format("{} h ago", duration_cast<hours>(past).count());
  return std::format("{} days ago", duration_cast<days>(past).count());
}

// The card's rows of the conversations held, the current one marked: the newest a row
// each, their columns as wide whatever they hold and their first words last, after the
// name ai /name gave one, as names holds it for each listed, so as the terminal narrows
// only they wrap, under themselves; the rest by their numbers. The file counts the turns
// that ended, so a turn that answers now counts too, said so, as the card's state rows
// above say claude answers in it.
std::vector<std::string> rows_of(std::span<const Conversation> held,
                                 std::size_t current,
                                 std::span<const std::size_t> answering,
                                 std::span<const std::string> names,
                                 std::size_t most) {
  std::vector<std::string> rows;
  const std::size_t listed = std::min(held.size(), most);
  for (std::size_t at = 0; at < listed; ++at) {
    const Conversation &each = held[at];
    const std::string named = at < names.size() && !names[at].empty()
                                  ? std::format("{}: ", names[at])
                                  : std::string();
    // Cut where a character starts, so none shows half.
    std::size_t shown = std::min(each.words.size(), words_shown);
    while (shown > 0 && shown < each.words.size() && continues(each.words[shown]))
      --shown;
    const bool answers = std::ranges::find(answering, each.number) != answering.end();
    const std::size_t turns = each.turns + (answers ? 1 : 0);
    rows.push_back(std::format(
        "{} #{:<3} {:<12}{:<9}{}{}{}",
        each.number == current ? '*' : ' ',
        each.number,
        ago(each.used),
        std::format(
            "{} turn{}{}", turns, turns == 1 ? "" : "s", answers ? ", answering " : ""),
        named,
        std::string_view(each.words).substr(0, shown),
        shown < each.words.size() ? "..." : ""));
  }
  std::string older;
  for (const Conversation &each : held.subspan(listed))
    older.append(std::format(" {}#{}", each.number == current ? "*" : "", each.number));
  if (!older.empty())
    rows.push_back("  older:" + older);
  return rows;
}

// Numbers as a person lists them: #3, #3 and #5, #3, #5 and #7.
std::string named(std::span<const std::size_t> numbers) {
  std::string text;
  for (std::size_t at = 0; at < numbers.size(); ++at)
    text.append(at == 0                    ? ""
                : at + 1 == numbers.size() ? " and "
                                           : ", ")
        .append(std::format("{}{}", conversation_mark, numbers[at]));
  return text;
}

// The conversations held here, the one going on and each one's log, in the folder of the
// mailboxes, so they outlast a run, through the file port, as the mailboxes are.
class Conversations {
public:
  explicit Conversations(std::filesystem::path folder = {})
      : _folder(std::move(folder)) {}

  // Newest first; none before the first ai.
  std::vector<Conversation> held(VP::FilePort &files) const {
    return there(files, conversations_file)
               ? conversations_in(files.read(path(conversations_file)))
               : std::vector<Conversation>{};
  }

  std::optional<Conversation> find(VP::FilePort &files, std::size_t number) const {
    const std::vector<Conversation> held = this->held(files);
    const auto found = std::ranges::find(held, number, &Conversation::number);
    return found == held.end() ? std::nullopt : std::optional(*found);
  }

  // The numbers the words name, each once: a number, refused as none holds it, and a
  // range, every one held in it, lowest first, refused holding none. A range is read
  // by those held, so a wide one costs no more than a narrow one.
  std::vector<std::size_t> numbers(VP::FilePort &files,
                                   std::span<const std::string_view> words) const {
    std::vector<Conversation> held = this->held(files);
    std::ranges::sort(held, {}, &Conversation::number);
    std::vector<std::size_t> numbers;
    for (const std::string_view word : words) {
      const auto [first, last] =
          range_named(word).value_or(std::pair<std::size_t, std::size_t>());
      std::size_t found = 0;
      for (const Conversation &each : held) {
        if (each.number < first || each.number > last)
          continue;
        ++found;
        if (std::ranges::find(numbers, each.number) == numbers.end())
          numbers.push_back(each.number);
      }
      if (found == 0 && first == last)
        throw std::runtime_error(
            std::format("no conversation #{} is held here; `ai` lists them", first));
      if (found == 0)
        throw std::runtime_error(
            std::format("no conversation from #{} to #{} is held here; `ai` lists them",
                        first,
                        last));
    }
    return numbers;
  }

  // The conversations numbered so go, with their logs.
  void drop(VP::FilePort &files, std::span<const std::size_t> numbers) const {
    std::vector<Conversation> held = this->held(files);
    std::erase_if(held, [numbers](const Conversation &each) {
      return std::ranges::find(numbers, each.number) != numbers.end();
    });
    keep(files, std::move(held));
  }

  // The number a new conversation takes: one past every number held, so none is given
  // twice while its conversation is held.
  std::size_t next(VP::FilePort &files) const {
    std::size_t most = 0;
    for (const Conversation &each : held(files))
      most = std::max(most, each.number);
    return most + 1;
  }

  // A conversation as it is asked in or answered goes first, newest; a turn more once an
  // answer ends; the words that began it stay its first, those first asked in one ai /new
  // started with none.
  void remember(VP::FilePort &files, Conversation now, bool turned) const {
    std::vector<Conversation> held = this->held(files);
    if (const auto found = std::ranges::find(held, now.number, &Conversation::number);
        found != held.end()) {
      now.turns = found->turns;
      if (!found->words.empty())
        now.words = found->words;
      held.erase(found);
    }
    now.used = seconds_now();
    now.turns += turned ? 1 : 0;
    held.insert(held.begin(), std::move(now));
    keep(files, std::move(held));
  }

  // A conversation ai /clear emptied stays held, newest, with no session, no turns and no
  // words, so those asked next are its first, as in one ai /new started.
  void begin_anew(VP::FilePort &files, std::size_t number) const {
    std::vector<Conversation> held = this->held(files);
    std::erase_if(held,
                  [number](const Conversation &each) { return each.number == number; });
    held.insert(held.begin(), {.number = number, .used = seconds_now()});
    keep(files, std::move(held));
  }

  // The rows given, but those last asked in 30 days ago; a log goes with its row, as ai
  // remove takes one away or as it ages, and a log of none, as a hand removed its row;
  // its turns and their changes with it.
  void keep(VP::FilePort &files, std::vector<Conversation> held) const {
    const std::int64_t oldest =
        seconds_now() -
        std::chrono::duration_cast<std::chrono::seconds>(held_for).count();
    std::erase_if(held,
                  [oldest](const Conversation &each) { return each.used < oldest; });
    files.save(path(conversations_file), text_of(held));
    for (const std::string &name : files.list(_folder.string()))
      if (const auto number = held_number(name);
          number && std::ranges::find(held, *number, &Conversation::number) == held.end())
        files.remove(path(name));
  }

  // As a run starts, what aged past its 30 days goes, as a run may end before any ai.
  void expire(VP::FilePort &files) const {
    if (std::vector<Conversation> held = this->held(files); !held.empty())
      keep(files, std::move(held));
  }

  // The rows the terminal showed of a conversation, oldest first.
  std::vector<std::string> log(VP::FilePort &files, std::size_t number) const {
    const std::string name = std::format("{}{}", number, log_extension);
    if (!there(files, name))
      return {};
    std::vector<std::string> rows = rows_of_text(files.read(path(name)));
    if (!rows.empty() && rows.back().empty())
      rows.pop_back(); // after the last row's break
    return rows;
  }

  void keep_log(VP::FilePort &files,
                std::size_t number,
                std::span<const std::string> rows) const {
    std::string text;
    for (const std::string &row : rows)
      text.append(row).append("\n");
    files.save(path(std::format("{}{}", number, log_extension)), text);
  }

  // The conversation each desk goes on in, a line each, its number and then the name of
  // the view the desk is for, none for the start view, which a run that counts its frames
  // on from this one goes on in; a line that is none of them is passed over.
  std::vector<std::pair<std::string, std::size_t>> currents(VP::FilePort &files) const {
    std::vector<std::pair<std::string, std::size_t>> currents;
    if (!there(files, current_file))
      return currents;
    const std::string text = files.read(path(current_file));
    for (std::size_t at = 0; at < text.size();) {
      const std::size_t end = std::min(text.find('\n', at), text.size());
      const std::string_view line = std::string_view(text).substr(at, end - at);
      at = end + 1;
      const std::size_t blank = std::min(line.find(' '), line.size());
      if (const auto number = number_of<std::size_t>(line.substr(0, blank)))
        currents.emplace_back(line.substr(std::min(blank + 1, line.size())), *number);
    }
    return currents;
  }

  // A setting a conversation took of its own, as ai /model set in it, a row of its
  // settings file each, as model opus; empty for one it took none of.
  std::string
  setting(VP::FilePort &files, std::size_t number, std::string_view key) const {
    for (const std::string &row : settings_of(files, number))
      if (is_setting(row, key))
        return row.substr(key.size() + 1);
    return {};
  }

  // A conversation takes a setting of its own, or, given none, takes its own of the key
  // no more.
  void keep_setting(VP::FilePort &files,
                    std::size_t number,
                    std::string_view key,
                    std::string_view value) const {
    std::string text;
    for (const std::string &row : settings_of(files, number))
      if (!row.empty() && !is_setting(row, key))
        text.append(row).append("\n");
    if (!value.empty())
      text.append(std::format("{} {}\n", key, value));
    const std::string name = std::format("{}{}", number, settings_extension);
    if (!text.empty())
      files.save(path(name), text);
    else if (there(files, name))
      files.remove(path(name));
  }

  // The sizes of git's logs of commits as they are now, a row each, where one differs
  // from what it was as the bridge counted the lines, so a commit came since; empty where
  // none does, or none is named yet. A log gone since, as a worktree's, is of size 0.
  std::string commits_since(VP::FilePort &files) const {
    if (!there(files, commits_file))
      return {};
    const std::string text = files.read(path(commits_file));
    std::string now;
    for (const std::string_view row : VP::rows_in(text)) {
      const std::size_t tab = std::min(row.find('\t'), row.size());
      const std::string_view log = row.substr(std::min(tab + 1, row.size()));
      std::error_code none;
      const std::uintmax_t size = std::filesystem::file_size(log, none);
      if (!log.empty())
        now.append(std::format("{}\t{}\n", none ? 0 : size, log));
    }
    return now == text ? std::string() : now;
  }

  // The files its turns changed so far, most lines first, those a commit took last; none
  // for one that changed none or that the bridge has not counted yet.
  std::vector<Changed> changed(VP::FilePort &files, std::size_t number) const {
    const std::string name = std::format("{}{}", number, changes_extension);
    return there(files, name) ? changed_in(files.read(path(name)))
                              : std::vector<Changed>{};
  }

  // A conversation's file of the kind, as 3.diff, where the bridge wrote one; none
  // where it wrote none.
  std::optional<std::string>
  file_of(VP::FilePort &files, std::size_t number, std::string_view kind) const {
    const std::string name = std::format("{}{}", number, kind);
    return there(files, name) ? std::optional(path(name)) : std::nullopt;
  }

  void
  keep_currents(VP::FilePort &files,
                std::span<const std::pair<std::string, std::size_t>> currents) const {
    std::string text;
    for (const auto &[view, number] : currents)
      text.append(std::format("{}{}{}\n", number, view.empty() ? "" : " ", view));
    files.save(path(current_file), text);
  }

  // As a conversation begins, its desk, and as a person asks in it, where they asked, so
  // a turn it takes in another run, as a job's end asks it, goes where they would have it
  // (F-330).
  void keep_where(VP::FilePort &files, std::size_t number, const Where &where) const {
    files.save(
        path(std::format("{}{}", number, where_extension)),
        std::format(
            "{}\n{}\n{}\n{}\n", where.view, where.folder, where.desk, where.manifest));
  }

  // Where a conversation is; none where no run kept it, as one from before this file. One
  // kept before it named the desk is in the desk of the view it was last asked in.
  std::optional<Where> where(VP::FilePort &files, std::size_t number) const {
    const std::string name = std::format("{}{}", number, where_extension);
    if (!there(files, name))
      return std::nullopt;
    std::vector<std::string> rows = rows_of_text(files.read(path(name)));
    const bool desk = rows.size() > 3; // the last row's break ends in an empty one
    rows.resize(std::max<std::size_t>(rows.size(), 4));
    return Where{.view = rows[0],
                 .folder = std::move(rows[1]),
                 .desk = desk ? std::move(rows[2]) : rows[0],
                 .manifest = desk ? std::move(rows[3]) : std::string()};
  }

  // What waits to be asked in a conversation once it takes turns here again, after what
  // waits already; it outlasts the run, as the conversation does.
  void keep_asks(VP::FilePort &files, std::size_t number, std::string_view words) const {
    const std::string name = std::format("{}{}", number, asks_extension);
    const std::string waits =
        there(files, name) ? files.read(path(name)) + "\n" : std::string();
    files.save(path(name), waits + std::string(words));
  }

  // And that, which then waits no more; empty for none.
  std::string take_asks(VP::FilePort &files, std::size_t number) const {
    const std::string name = std::format("{}{}", number, asks_extension);
    if (!there(files, name))
      return {};
    std::string words(files.read(path(name)));
    files.remove(path(name));
    return words;
  }

private:
  // Listed first, as a read of a file that is not there fails.
  bool there(VP::FilePort &files, std::string_view name) const {
    const std::vector<std::string> names = files.list(_folder.string());
    return std::ranges::find(names, name) != names.end();
  }

  std::string path(std::string_view name) const {
    return (_folder / name).string();
  }

  std::vector<std::string> settings_of(VP::FilePort &files, std::size_t number) const {
    const std::string name = std::format("{}{}", number, settings_extension);
    return there(files, name) ? rows_of_text(files.read(path(name)))
                              : std::vector<std::string>{};
  }

  static bool is_setting(std::string_view row, std::string_view key) {
    return row.size() > key.size() && row.starts_with(key) && row[key.size()] == ' ';
  }

  // The number a conversation's file's name holds, a log's or its turns'; none for any
  // other file.
  static std::optional<std::size_t> held_number(std::string_view name) {
    for (const std::string_view extension : held_extensions)
      if (name.ends_with(extension))
        return number_of<std::size_t>(name.substr(0, name.size() - extension.size()));
    return std::nullopt;
  }

  std::filesystem::path _folder;
};

} // namespace
