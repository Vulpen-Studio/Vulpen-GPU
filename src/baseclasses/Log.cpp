#include "baseclasses/Log.h"

#include "baseclasses/Platform.h"

#include <algorithm>
#include <cstdio>
#include <exception>
#include <format>
#include <iostream>
#include <iterator>
#include <streambuf>
#include <utility>

namespace VP {

namespace {

// "I am Alpha and Omega, the beginning and the ending, saith the Lord, which is, and
// which was, and which is to come, the Almighty." Revelation 1:8

// The time column: the date and time at a line that starts a new second, blank at the
// lines after it, so a burst of lines reads as one block; the date as ISO 8601 writes
// it, year first, which reads the same in every country and sorts as text.
constexpr const char *time_format = " %Y-%m-%d %H:%M:%S ";
constexpr int time_width = 21;

// The header and the footer; with the time column, each line fits 80 columns.
constexpr std::string_view rule =
    "+---------------------------------------------------------+";
constexpr std::string_view banner = "              . - < < { V U L P E N } > > - .";
constexpr std::string_view credit = "               Copyright 2026 Vulpen Studio,";
constexpr std::string_view dedication =
    "          to the glory of Jesus Christ our Lord.";
// What a run that failed or crashed says before its last lines.
constexpr std::string_view failed_line =
    "the run failed; its last lines, at every level, led there:";
// A crash's report, as crashed writes it and crash_in reads it: its first line after the
// error's mark, then where a node's code ran, the node and its view.
constexpr std::string_view crash_lead = " crashed: ";
constexpr std::string_view crash_node = "in node ";
constexpr std::string_view crash_view = " of view ";

// ANSI colors. Red and yellow are kept for problems, so nothing else takes them.
constexpr const char *red = "\033[1;31m";
constexpr const char *yellow = "\033[1;33m";
constexpr const char *green = "\033[32m";
constexpr const char *blue = "\033[94m";
constexpr const char *magenta = "\033[35m";
constexpr const char *cyan = "\033[36m";
constexpr const char *bold = "\033[1m";
constexpr const char *dim = "\033[2m";
constexpr const char *plain = "\033[0m";

// A tag as it prints, and the one color it prints in.
struct Mark {
  std::string_view text;
  const char *color;
};

// By Tag.
constexpr std::array marks{Mark{"{run}", bold},
                           Mark{"{gpu}", green},
                           Mark{"{swp}", green},
                           Mark{"{nod}", blue},
                           Mark{"{mem}", blue},
                           Mark{"{mod}", magenta},
                           Mark{"{out}", cyan},
                           Mark{"{snd}", green}};
// By Level: an error, a warning.
constexpr std::array problems{Mark{"{!!!}", red}, Mark{"{ ! }", yellow}};
constexpr Mark repeat{"{rep}", dim};
constexpr std::size_t count_capacity = 64;
// The characters a terminal obeys rather than shows: those before the space, and delete.
constexpr unsigned char first_shown = 0x20;
constexpr unsigned char delete_code = 0x7f;
// Past this the file lets its oldest lines go, so memory stays bounded however long a run
// logs (A03); the runs before a restart keep half of it.
constexpr std::size_t file_capacity = std::size_t{1} << 20;
// The last lines a failure writes, at every level: about the last 2,000 of them.
constexpr std::size_t last_capacity = std::size_t{256} << 10;
// Where a line's text starts, past the time column and a mark, as each further line of a
// line's text and each of the last lines start; the time column alone is its start.
constexpr std::string_view text_indent = "                           ";
// The room a crash puts its text together in: what crashed, its frames each indented.
constexpr std::size_t crash_room = std::size_t{24} << 10;
constexpr const char *last_time_format = "%H:%M:%S ";
// Each level's name in the last lines, as wide as the widest, so their texts line up.
constexpr std::array<std::string_view, 4> level_columns{
    "error ", "warn  ", "info  ", "debug "};

// The most a file keeps of a speaker shown at a level: info at least (RC09).
Level filed_level(Level shown) {
  return std::max(shown, Level::info);
}

// The line as the log prints it after the time: mark, node, then the text, each control
// character in it shown as its code. Into line, whose room is reused; returns the mark.
Mark compose(std::string &line,
             Level level,
             Tag tag,
             std::string_view node,
             std::string_view text) {
  const Mark mark = level <= Level::warn ? problems[static_cast<std::size_t>(level)]
                                         : marks[static_cast<std::size_t>(tag)];
  line.assign(mark.text).append(" ");
  if (!node.empty())
    line.append(node).append(": ");
  // Text read from a file, such as a build's output, ends in a newline the line adds. A
  // control character in it, as a refusal quoting a file's bytes holds, shows as its
  // code, since the terminal would obey it, as an escape that clears the screen; a line
  // break and a tab stay what they are. A Windows program, as MSBuild, ends each line
  // with \r\n, whose \r is part of the break.
  const std::string_view body = text.substr(0, text.find_last_not_of("\r\n") + 1);
  for (std::size_t at = 0; at < body.size(); ++at) {
    const char letter = body[at];
    const auto code = static_cast<unsigned char>(letter);
    if (letter == '\r' && at + 1 < body.size() && body[at + 1] == '\n')
      continue;
    if ((code < first_shown && letter != '\n' && letter != '\t') || code == delete_code)
      std::format_to(std::back_inserter(line), "\\x{:02x}", code);
    else
      line.push_back(letter);
  }
  return mark;
}

} // namespace

Log::Log(Level level, std::string_view title, std::string_view file)
    : _level(level), _colors(Terminal::colors()), _file(file),
      _text(file.empty() ? std::string() : Files::text(_file)), _speaker{.shown = level},
      _last(file.empty() ? 0 : last_capacity), _crashed(file.empty() ? 0 : crash_room) {
  if (_text.size() > file_capacity / 2)
    _text.erase(0, _text.find('\n', _text.size() - file_capacity / 2) + 1);
  _earlier = _text.size();
  for (const std::string_view line : {rule, banner, rule})
    emit({}, plain, line);
  print(Level::info, Tag::run, {}, {}, title);
  if (!_file.empty())
    write(Level::info, Tag::run, describe_machine());
  _start = _text.size();
  // Saved now, so a run that crashes before its first problem still leaves its build.
  if (!_file.empty()) {
    Files::save(_file, _text);
    _crash = std::make_unique<Crash>(crashed, this, _file);
  }
}

Log::~Log() {
  print_repeats();
  for (const std::string_view line : {rule, credit, dedication})
    emit({}, plain, line);
  save();
}

Level Log::level() const {
  return _level;
}

const std::string &Log::file() const {
  return _file;
}

void Log::pin() const {
  _start = _text.size();
}

void Log::write(Level level, Tag tag, std::string_view text) const {
  remember(level, tag, {}, text);
  if (level <= _level)
    print(level, tag, {}, {}, text);
  else if (level <= filed_level(_level))
    print(level, tag, {}, {}, text, false);
}

void Log::refused(std::string_view text, bool at_terminal) const {
  _refusing = at_terminal ? Refusal::at_terminal : Refusal::sent;
  write(Level::error, Tag::run, text);
  _refusing = Refusal::none;
}

Log::Speaking::Speaking(const Log &log, const Speaker &speaker) : _log(log) {
  if (log._printed)
    log._printed->end_lines();
  _before = std::exchange(log._speaker, speaker);
}

Log::Speaking::~Speaking() {
  if (_log._printed)
    _log._printed->end_lines();
  _log._speaker = _before;
}

// Kept to the views a part showing the log keeps to, as a node's info lines are, since a
// print is no problem. An error's write remembers it, as every write does.
void Log::printed(std::string_view text, bool error) const {
  if (error)
    return write(
        Level::error, _speaker.shown, Tag::out, _speaker.view, _speaker.node, text);
  remember(Level::info, Tag::out, _speaker.node, text);
  print(Level::info,
        Tag::out,
        _speaker.view,
        _speaker.node,
        text,
        Level::warn <= _speaker.shown && kept(Level::info, _speaker.view));
}

// Unbuffered, so a line goes to the log as it ends, and no character waits in the stream
// past the call that printed it.
class Printed::Lines final : public std::streambuf {
public:
  Lines(const Log &log, std::ostream &stream, bool error)
      : _log(log), _stream(stream), _error(error), _before(stream.rdbuf(this)) {}
  ~Lines() override {
    end();
    _stream.rdbuf(_before);
  }
  Lines(const Lines &) = delete;
  Lines &operator=(const Lines &) = delete;

  void end() {
    if (!_line.empty())
      take('\n');
  }

protected:
  int_type overflow(int_type character) override {
    if (!traits_type::eq_int_type(character, traits_type::eof()))
      take(traits_type::to_char_type(character));
    return traits_type::not_eof(character);
  }
  std::streamsize xsputn(const char *text, std::streamsize count) override {
    for (const char letter : std::string_view(text, static_cast<std::size_t>(count)))
      take(letter);
    return count;
  }

private:
  void take(char letter) {
    if (letter != '\n') {
      _line.push_back(letter);
      return;
    }
    _log.printed(_line, _error);
    _line.clear(); // keeping its room, so a line printed each frame allocates nothing
  }

  const Log &_log;
  std::ostream &_stream;
  const bool _error;
  std::streambuf *const _before;
  std::string _line;
};

Printed::Printed(const Log &log)
    : _log(log), _out(std::make_unique<Lines>(log, std::cout, false)),
      _err(std::make_unique<Lines>(log, std::cerr, true)) {
  log._printed = this;
}

Printed::~Printed() {
  _log._printed = nullptr;
}

void Printed::end_lines() const {
  _out->end();
  _err->end();
}

void Log::write(Level level,
                Level shown,
                Tag tag,
                std::string_view view,
                std::string_view node,
                std::string_view text) const {
  remember(level, tag, node, text);
  if (level <= shown && kept(level, view))
    print(level, tag, view, node, text);
  else if (level <= filed_level(shown))
    print(level, tag, view, node, text, false);
}

void Log::keep_to(std::span<const std::string> views) const {
  _views.assign(views.begin(), views.end());
}

bool Log::kept(Level level, std::string_view view) const {
  return level <= Level::warn || view.empty() || _views.empty() ||
         std::ranges::find(_views, view) != _views.end();
}

// A line the same as the one before, about the same view and going where it went, only
// counts, until another line comes.
void Log::print(Level level,
                Tag tag,
                std::string_view view,
                std::string_view node,
                std::string_view text,
                bool shown) const {
  if (!shown && _file.empty())
    return;
  const Mark mark = compose(_line, level, tag, node, text);
  if (_line == _previous && view == _previous_view && shown == _previous_shown &&
      _refusing == _previous_refusal) {
    ++_repeats;
    return;
  }
  print_repeats();
  const std::string_view after_mark =
      std::string_view(_line).substr(mark.text.size() + 1);
  if (shown) {
    emit(mark.text, mark.color, after_mark);
    keep(level, mark.text, after_mark, view, _refusing);
  } else {
    to_file(mark.text, after_mark);
  }
  _line.swap(_previous);
  _previous_level = level;
  _previous_view.assign(view);
  _previous_shown = shown;
  _previous_refusal = _refusing;
  if (level <= Level::warn)
    save();
}

void Log::apart() const {
  print_repeats();
  _previous.clear();
}

void Log::print_repeats() const {
  if (_repeats == 0)
    return;
  std::array<char, count_capacity> text{};
  const char *const end =
      std::format_to_n(text.data(), text.size(), "previous line repeated {}x", _repeats)
          .out;
  _repeats = 0;
  const std::string_view counted{text.data(), end};
  if (!_previous_shown) {
    to_file(repeat.text, counted);
    return;
  }
  emit(repeat.text, repeat.color, counted);
  keep(_previous_level, repeat.text, counted, _previous_view, _previous_refusal);
}

std::size_t Log::take(std::vector<Logged> &lines) const {
  lines.swap(_kept);
  return std::exchange(_count, 0);
}

// Into a line kept before, so its text's room is reused, and its view's.
void Log::keep(Level level,
               std::string_view mark,
               std::string_view text,
               std::string_view view,
               Refusal refusal) const {
  if (_count == _kept.size())
    _kept.emplace_back();
  Logged &line = _kept[_count++];
  line.level = level;
  line.text.assign(mark).append(" ").append(text);
  line.view.assign(view);
  line.refusal = refusal != Refusal::none;
  line.at_terminal = refusal == Refusal::at_terminal;
}

void Log::clears_row(bool clears) const {
  _clears_row = clears;
}

// The line is made once, plain, as the file keeps it; on a terminal its tag, which starts
// where the time column ends, takes its color.
void Log::emit(std::string_view tag, const char *color, std::string_view text) const {
  stamp(tag, text, _second);
  if (_clears_row)
    std::fwrite(Terminal::clear_row.data(), 1, Terminal::clear_row.size(), stdout);
  std::size_t printed = 0;
  if (_colors && !tag.empty()) {
    std::printf("%.*s%s%.*s%s",
                time_width,
                _out.data(),
                color,
                static_cast<int>(tag.size()),
                _out.data() + time_width,
                plain);
    printed = time_width + tag.size();
  }
  std::fwrite(_out.data() + printed, 1, _out.size() - printed, stdout);
  std::fflush(stdout);
  add_to_file();
}

void Log::to_file(std::string_view tag, std::string_view text) const {
  stamp(tag, text, _filed_second);
  add_to_file();
}

// Into _out, after the time column; each further line of the text starts under the first.
void Log::stamp(std::string_view tag, std::string_view text, std::time_t &second) const {
  std::array<char, time_width + 1> time{};
  if (const std::time_t now = std::chrono::system_clock::to_time_t(Clocks::system());
      now != second) {
    second = now;
    const std::tm local = local_time(now);
    std::strftime(time.data(), time.size(), time_format, &local);
  }
  _out.assign(time.data()).resize(time_width, ' ');
  if (!tag.empty())
    _out.append(tag).append(" ");
  const std::size_t indent = _out.size();
  for (std::size_t end = text.find('\n'); end != std::string_view::npos;
       end = text.find('\n')) {
    _out.append(text.substr(0, end)).append("\n").append(indent, ' ');
    text.remove_prefix(end + 1);
  }
  _out.append(text).append("\n");
}

// Past its room, the file lets the oldest half of this run's lines go, so a long run
// keeps its build and its last lines.
void Log::add_to_file() const {
  if (_file.empty())
    return;
  _text.append(_out);
  if (_text.size() > file_capacity) {
    const std::size_t middle = _start + (_text.size() - _start) / 2;
    _text.erase(_start, _text.find('\n', middle) + 1 - _start);
  }
}

// The time, the level and the line, or a count of the line before when it repeats.
void Log::remember(Level level,
                   Tag tag,
                   std::string_view node,
                   std::string_view text) const {
  if (_last.empty())
    return;
  compose(_lasting, level, tag, node, text);
  if (_lasting == _last_previous) {
    ++_last_repeats;
    return;
  }
  if (_last_repeats != 0) {
    // Its columns go in as a line's do, so the room holds the count alone, as the
    // file's.
    std::array<char, count_capacity> counted{};
    const char *const end = std::format_to_n(counted.data(),
                                             counted.size(),
                                             "{} previous line repeated {}x\n",
                                             repeat.text,
                                             std::exchange(_last_repeats, 0))
                                .out;
    to_last(text_indent);
    to_last(_last_time.data());
    to_last(level_columns[static_cast<std::size_t>(Level::info)]);
    to_last({counted.data(), end});
  }
  if (const std::time_t now = std::chrono::system_clock::to_time_t(Clocks::system());
      now != _last_second) {
    _last_second = now;
    const std::tm local = local_time(now);
    std::strftime(_last_time.data(), _last_time.size(), last_time_format, &local);
  }
  to_last(text_indent);
  to_last(_last_time.data());
  to_last(level_columns[static_cast<std::size_t>(level)]);
  to_last(_lasting);
  to_last("\n");
  _lasting.swap(_last_previous);
}

// Past the ring's end, on from its start, over its oldest; a text longer than the ring
// keeps its end.
void Log::to_last(std::string_view text) const {
  if (text.size() > _last.size())
    text.remove_prefix(text.size() - _last.size());
  const std::size_t first = std::min(text.size(), _last.size() - _last_end);
  std::copy_n(text.data(), first, _last.data() + _last_end);
  std::copy_n(text.data() + first, text.size() - first, _last.data());
  if (_last_end + text.size() >= _last.size())
    _last_full = true;
  _last_end = (_last_end + text.size()) % _last.size();
}

// Oldest first. Once the ring wrote over its oldest, the oldest line left was cut at its
// start, so the lines start past it.
std::array<std::string_view, 2> Log::last() const {
  const std::string_view ring(_last.data(), _last.size());
  const std::string_view newer = ring.substr(0, _last_end);
  if (!_last_full)
    return {newer, {}};
  const std::string_view older = ring.substr(_last_end);
  if (const std::size_t cut = older.find('\n'); cut != std::string_view::npos)
    return {older.substr(cut + 1), newer};
  const std::size_t cut = newer.find('\n');
  return {newer.substr(cut == std::string_view::npos ? newer.size() : cut + 1), {}};
}

void Log::failed(std::string_view lines) const {
  if (_file.empty())
    return;
  print_repeats();
  to_file(problems[static_cast<std::size_t>(Level::error)].text, failed_line);
  const auto [older, newer] = last();
  _out.assign(older).append(newer);
  add_to_file();
  if (!lines.empty())
    to_file(marks[static_cast<std::size_t>(Tag::run)].text,
            std::string("the session's lines, which source replays:\n")
                .append(lines.substr(0, lines.find_last_not_of('\n') + 1)));
  save();
}

std::size_t
Log::crashed(const void *log, std::string_view what, std::span<std::string_view> parts) {
  const Log &self = *static_cast<const Log *>(log);
  char *at = self._crashed.data();
  char *const end = at + self._crashed.size();
  const auto put = [&](std::string_view text) {
    at = std::copy_n(
        text.data(), std::min(text.size(), static_cast<std::size_t>(end - at)), at);
  };
  const std::string_view column = text_indent.substr(0, time_width);
  const std::string_view error = problems[static_cast<std::size_t>(Level::error)].text;
  const char *const head = at;
  put(column);
  put(error);
  put(crash_lead);
  for (std::size_t line = 0, next = 0; line < what.size(); line = next + 1) {
    next = std::min(what.find('\n', line), what.size());
    if (line != 0)
      put(text_indent);
    put(what.substr(line, next - line + 1));
  }
  if (const Speaker &speaker = self._speaker; !speaker.node.empty()) {
    put("\n");
    put(text_indent);
    put(crash_node);
    put(speaker.node);
    if (!speaker.view.empty()) {
      put(crash_view);
      put(speaker.view);
    }
  }
  put("\n");
  const std::string_view crash{head, static_cast<std::size_t>(at - head)};
  const char *const lead = at; // to the last lines, which the file alone holds
  put(column);
  put(error);
  put(" ");
  put(failed_line);
  put("\n");
  const std::string_view led{lead, static_cast<std::size_t>(at - lead)};
  const char *const foot = at;
  for (const std::string_view line : {rule, credit, dedication}) {
    put(column);
    put(line);
    put("\n");
  }
  const auto [older, newer] = self.last();
  const std::array<std::string_view, 6> filled{
      self._text, crash, led, older, newer, {foot, static_cast<std::size_t>(at - foot)}};
  const std::size_t count = std::min(filled.size(), parts.size());
  std::copy_n(filled.begin(), count, parts.begin());
  return count;
}

// Of the text's last run, past its header's banner: the last line that starts as crashed
// starts its report, an error under no time whose text leads as a crash's, which a line
// quoting one inside its own text does not; then the lines under it, each at the text's
// indent, of which the node's is one, as far as the line that leads the last lines.
std::optional<Log::Crashed> Log::crash_in(std::string_view text) {
  if (const std::size_t run = text.rfind(banner); run != std::string_view::npos)
    text.remove_prefix(run);
  const std::string head =
      std::format("\n{}{}{}",
                  text_indent.substr(0, time_width),
                  problems[static_cast<std::size_t>(Level::error)].text,
                  crash_lead);
  const std::size_t found = text.rfind(head);
  if (found == std::string_view::npos)
    return std::nullopt;
  text.remove_prefix(found + head.size());
  const auto line = [&] {
    const std::string_view next = text.substr(0, text.find('\n'));
    text.remove_prefix(std::min(next.size() + 1, text.size()));
    return next;
  };
  Crashed crashed{.what = std::string(line()), .node = {}, .view = {}};
  while (text.starts_with(text_indent) || text.starts_with('\n')) {
    std::string_view under = line();
    if (!under.starts_with(text_indent) ||
        !under.substr(text_indent.size()).starts_with(crash_node))
      continue;
    under.remove_prefix(text_indent.size() + crash_node.size());
    const std::size_t view = under.find(crash_view);
    crashed.node = under.substr(0, view);
    crashed.view =
        view == std::string_view::npos ? "" : under.substr(view + crash_view.size());
  }
  return crashed;
}

std::string_view Log::earlier() const {
  return std::string_view(_text).substr(0, _earlier);
}

// Whole, as every save is (RA04), at each problem and at the end, so a run that crashes
// leaves what went wrong before it. A file that cannot be saved any more is said once,
// and the run goes on, as the log is no part of what it runs.
void Log::save() const {
  if (_file.empty() || _unsaved)
    return;
  try {
    Files::save(_file, _text);
  } catch (const std::exception &failure) {
    _unsaved = true;
    print(Level::error, Tag::run, {}, {}, failure.what());
  }
}

} // namespace VP
