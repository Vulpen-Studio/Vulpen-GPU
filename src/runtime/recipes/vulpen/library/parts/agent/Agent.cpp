#include "runtime/Operator.h"
#include "runtime/View.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iostream>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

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
// Within a tenth of a second the agent's lines answer, as soon as a person would see
// them; a frame between looks lists nothing (CPP10).
constexpr auto look_every = std::chrono::milliseconds(100);
// The agent ends an answer nobody reads once the beat stops. A run that starts clears the
// mailboxes whose beat stopped ten minutes ago, as every run that ended leaves one, so
// they stay as few as the runs of those minutes (A03).
constexpr auto beat_every = std::chrono::seconds(2);
constexpr auto silent_most = std::chrono::minutes(10);
constexpr std::size_t log_room = 300; // log lines kept for the agent's log tool (A03)
constexpr std::size_t log_given = 40; // the newest of them, handed over with each ask
// What a line the agent runs shows before it, as the terminal shows a line a node ran,
// and before each line it answered, so the answer hangs under the line.
constexpr std::string_view ran_mark = "> ";
constexpr std::string_view answer_indent = "  ";
// A bridge that said nothing this long after ai is taken as never started, as its own
// errors go nowhere a person reads (A02).
constexpr auto heard_within = std::chrono::seconds(60);
// Claude Code's permission modes but the one that skips every question, as the person
// decides what Claude does (A00).
constexpr std::array<std::string_view, 6> modes{
    "auto", "manual", "default", "acceptEdits", "plan", "dontAsk"};
// How hard Claude thinks, as Claude Code's --effort takes it; default leaves it, as it
// leaves the model, to Claude Code.
constexpr std::array<std::string_view, 6> efforts{
    "default", "low", "medium", "high", "xhigh", "max"};
constexpr std::string_view left_to_claude = "default";
// The conversations held here, kept beside the mailboxes so they outlast a run, newest
// first, as many as a card lists (A03).
constexpr std::string_view conversations_file = "conversations";
constexpr std::size_t conversations_most = 8;
constexpr std::size_t words_shown = 60; // of the words that began one, on its row
// The command the part owns, and what marks a conversation's number after it, as ai #3:
// the number the next line goes on in, which a terminal in a window shows begun.
constexpr std::string_view ai_word = "ai";
constexpr char number_mark = '#';
constexpr std::string_view begin_usage = "type begin";
constexpr std::string_view help_word = "help";
constexpr std::string_view help_usage = "help [<value>...]";
// The ways ai is used, as its card lists them.
constexpr std::array<std::pair<std::string_view, std::string_view>, 6> forms{
    {{"ai <words>", "asks claude, which answers here"},
     {"ai #<n> <words>", "asks in conversation n; ai #<n> alone goes back to it"},
     {"ai new", "starts a new conversation"},
     {"ai stop", "ends its answer"},
     {"ai yes", "lets it do what it asks to"},
     {"ai no <words>", "does not, and tells it what to do instead"}}};

// A mailbox's name: random, as nothing a replay compares holds it (C01).
std::string random_name() {
  std::random_device device;
  std::uniform_int_distribution<std::size_t> digit(0, hex_digits.size() - 1);
  std::string name;
  for (std::size_t at = 0; at < name_digits; ++at)
    name.push_back(hex_digits[digit(device)]);
  return name;
}

std::int64_t seconds_now() {
  return std::chrono::duration_cast<std::chrono::seconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

std::string joined(std::span<const std::string_view> words) {
  std::string text;
  for (const std::string_view word : words)
    text.append(text.empty() ? "" : " ").append(word);
  return text;
}

std::string first_line(std::string_view text) {
  return std::string(text.substr(0, text.find('\n')));
}

// The beat an .about names; 0 for none, as a mailbox half made has.
std::int64_t beat_of(std::string_view text) {
  constexpr std::string_view beat = "beat ";
  std::int64_t seconds = 0;
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    const std::string_view line = text.substr(at, end - at);
    if (line.starts_with(beat))
      std::from_chars(line.data() + beat.size(), line.data() + line.size(), seconds);
    at = end + 1;
  }
  return seconds;
}

// A conversation held here: its number, which stays its own, Claude Code's id for it,
// when its last answer ended, in seconds since the epoch, its turns, and the first line
// of the words that began it.
struct Conversation {
  std::size_t number = 0;
  std::string session;
  std::int64_t ended = 0;
  std::size_t turns = 0;
  std::string words;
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
    const auto ended = number_of<std::int64_t>(fields[2]);
    const auto turns = number_of<std::size_t>(fields[3]);
    if (!number || !ended || !turns || from > line.size())
      continue;
    held.push_back({.number = *number,
                    .session = std::string(fields[1]),
                    .ended = *ended,
                    .turns = *turns,
                    .words = std::string(line.substr(from))});
  }
  return held;
}

std::string text_of(std::span<const Conversation> held) {
  std::string text;
  for (const Conversation &each : held)
    text.append(std::format("{} {} {} {} {}\n",
                            each.number,
                            each.session,
                            each.ended,
                            each.turns,
                            each.words));
  return text;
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

// Through the port, which takes a folder along once its last file goes.
void remove_all(VP::FilePort &files, const std::filesystem::path &folder) {
  for (const std::string &name : files.list(folder.string()))
    if (name.ends_with('/'))
      remove_all(files, folder / std::string_view(name).substr(0, name.size() - 1));
    else
      files.remove((folder / name).string());
}

// "Ask, and it shall be given you; seek, and ye shall find; knock, and it shall be opened
// unto you:" Matthew 7:7

// The agent: ai hands a person's words to Claude Code, on the person's own login, through
// the bridge its bridge param names. Claude answers here and may run lines here as typed.
// The two talk through files in a mailbox, as view export hears back from its build, so
// vulpen gains no port for it (V05) and no frame waits on an answer. Each line the agent
// runs is a step undo takes back, and the session log keeps its edits but never ai, so a
// replay rebuilds what it did without asking again (V08). A swap of this part's module
// starts a new mailbox and conversation, as its members go with the old one.
class Agent final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _program = node.param<std::string>("program");
    _bridge = (std::filesystem::path(node.folder()) / node.param<std::string>("bridge"))
                  .lexically_normal()
                  .string();
    _mode = node.param<std::string>("mode");
    if (std::ranges::find(modes, _mode) == modes.end())
      throw std::runtime_error(std::format(
          "mode {} is none of auto, manual, default, acceptEdits, plan or dontAsk",
          _mode));
    _effort = node.param<std::string>("effort");
    if (std::ranges::find(efforts, _effort) == efforts.end())
      throw std::runtime_error(std::format(
          "effort {} is none of default, low, medium, high, xhigh or max", _effort));
    _model = node.param<std::string>("model");
    _home = node.folder();
    _name = node.name();
    _own = std::format("{{out}} {}: ", _name);
    _ai = node.command(
        "ai [<value>...]",
        "asks Claude Code the words, on the person's own login: it answers here and may "
        "run lines here as typed, each a step undo takes back; ai alone says what it "
        "does, every way to use it, its settings and the conversations held here, each "
        "by its number; ai #<n> with words asks in conversation n, and alone goes back "
        "to it; ai new starts a new one, ai stop ends its answer, and ai yes, or ai no "
        "with what to do instead, answers what it asks before it acts");
  }

  void command(VP::Call &call) override {
    open(call.files());
    const std::span<const std::string_view> words = call.arguments();
    const std::string line = joined(words);
    if (words.empty())
      card(call);
    else if (!_question.empty() && (words.front() == "yes" || words.front() == "no"))
      answer(call, words);
    else if (line == "stop")
      stop(call);
    else if (line == "new")
      forget(call);
    else if (const auto number = words.front().starts_with(number_mark)
                                     ? number_of<std::size_t>(words.front().substr(1))
                                     : std::nullopt)
      go_to(call, *number, joined(words.subspan(1)));
    else
      ask(call, line);
  }

  // ai alone: what claude does now, each way to use it, each setting with the line that
  // changes it, and the conversations held here, the one going on marked.
  void card(VP::Call &call) const {
    begin(call);
    call.reply(state());
    for (const std::string &detail : _details)
      call.reply(detail);
    call.reply("");
    for (const auto &[form, does] : forms)
      call.reply(std::format("{:<18}{}", form, does));
    call.reply("");
    call.reply(std::format(
        "mode    {:<9}`param set {} mode manual` asks before each edit and line",
        _mode,
        _name));
    call.reply(std::format(
        "effort  {:<9}`param set {} effort low` answers sooner, high thinks longer",
        _effort,
        _name));
    call.reply(std::format(
        "model   {:<9}`param set {} model sonnet` picks the model", _model, _name));
    const std::vector<Conversation> held = conversations(call.files());
    if (held.empty())
      return;
    call.reply("");
    for (const Conversation &each : held)
      call.reply(std::format("{} #{:<3} {:<12}{:<{}}  {} turn{}",
                             each.number == _number ? '*' : ' ',
                             each.number,
                             ago(each.ended),
                             each.words.substr(0, words_shown),
                             words_shown,
                             each.turns,
                             each.turns == 1 ? "" : "s"));
  }

  // The number a new conversation takes: one past every number held, so none is given
  // twice while its conversation is held.
  std::size_t next_number(VP::FilePort &files) const {
    std::size_t most = 0;
    for (const Conversation &each : conversations(files))
      most = std::max(most, each.number);
    return most + 1;
  }

  // Where a terminal in a window takes type begin, the next line begun there as ai and
  // the conversation's number, so the person sees where their next words go.
  void begin(VP::Call &call) const {
    const std::vector<VP::Usage> usages = call.commands().usages();
    if (_number > 0 && std::ranges::any_of(usages, [](const VP::Usage &usage) {
          return usage.usage.starts_with(begin_usage);
        }))
      call.commands().send(
          std::format("{} {} {}{} \"\"", begin_usage, ai_word, number_mark, _number));
  }

  // The conversations held here, newest first; none before the first answer ends.
  std::vector<Conversation> conversations(VP::FilePort &files) const {
    const std::filesystem::path file = conversations_path();
    const std::vector<std::string> names = files.list(file.parent_path().string());
    if (std::ranges::find(names, conversations_file) == names.end())
      return {};
    return conversations_in(files.read(file.string()));
  }

  std::filesystem::path conversations_path() const {
    return std::filesystem::path(_home) / mailboxes / conversations_file;
  }

  // An answer ended: its conversation goes first among those held, a turn more.
  void remember(VP::FilePort &files) const {
    if (_session.empty())
      return;
    std::vector<Conversation> held = conversations(files);
    const auto found = std::ranges::find(held, _session, &Conversation::session);
    Conversation now =
        found == held.end()
            ? Conversation{.number = _number, .session = _session, .words = _asked}
            : *found;
    if (found != held.end())
      held.erase(found);
    now.ended = seconds_now();
    ++now.turns;
    held.insert(held.begin(), std::move(now));
    held.resize(std::min(held.size(), conversations_most));
    files.save(conversations_path().string(), text_of(held));
  }

  // ai #<n>: the conversation numbered so, the one going on or one the card lists, which
  // the words after the number are asked in, and without them the next ai goes on in.
  void go_to(VP::Call &call, std::size_t number, const std::string &words) {
    if (number != _number) {
      if (_answering)
        throw std::runtime_error(
            std::format("claude still answers \"{}\"; `ai stop` ends it first", _asked));
      const std::vector<Conversation> held = conversations(call.files());
      const auto found = std::ranges::find(held, number, &Conversation::number);
      if (found == held.end())
        throw std::runtime_error(
            std::format("no conversation #{} is held here; `ai` lists them", number));
      _session = found->session;
      _number = number;
    }
    if (!words.empty())
      return ask(call, words);
    begin(call);
    call.reply(std::format("went to #{}; `ai <words>` goes on in it", _number));
  }

  // The log comes every frame, as each frame's lasts one frame; the mailbox only now and
  // then. A mailbox that cannot be written, as in a folder the person cannot write, warns
  // and is tried again, and ai refuses naming it, rather than the node stopping (A02).
  void cook(VP::Cook &frame) override {
    keep(frame.commands().log());
    const auto now = std::chrono::steady_clock::now();
    if (now - _looked < look_every)
      return;
    _looked = now;
    try {
      look(frame, now);
    } catch (const std::runtime_error &failure) {
      frame.log(VP::Level::warn, std::format("ai's mailbox: {}", failure.what()));
    }
  }

  void look(VP::Cook &frame, std::chrono::steady_clock::time_point now) {
    open(frame.files());
    if (now - _beaten >= beat_every) {
      _beaten = now;
      beat(frame.files());
    }
    finish(frame.files());
    for (const std::string &name : frame.files().list(_inbox))
      take(frame, name);
    if (_answering && !_heard && now - _began > heard_within) {
      print(std::format("claude's bridge said nothing in a minute, so ai takes the next "
                        "words; {} {} ask {} {} shows why",
                        _program,
                        _bridge,
                        _mailbox.string(),
                        turn_name()));
      ended(frame.files(), turn_name());
    }
  }

  std::string state() const {
    if (!_question.empty())
      return std::format(
          "claude asks to {}: `ai yes`, or `ai no <words>` with what to do instead",
          _asking);
    if (_answering)
      return std::format("claude answers \"{}\"; `ai stop` ends it", _asked);
    return _session.empty()
               ? "claude holds no conversation here yet; `ai <words>` starts one"
               : std::format("claude waits; `ai <words>` goes on in #{}", _number);
  }

  // One turn at a time, as two would write to one conversation. The bridge runs apart,
  // as a turn takes minutes.
  void ask(VP::Call &call, const std::string &words) {
    if (_answering)
      throw std::runtime_error(std::format(
          "claude still answers \"{}\"{}; `ai stop` ends it",
          _asked,
          _question.empty() ? "" : std::format(", and asks to {} first", _asking)));
    // The bridge's own errors go nowhere a person reads, so a path to nothing is refused
    // here, naming it, rather than leaving the answer waiting (A02). Not at load, so a
    // copy of the cli without the plugin still runs.
    if (std::error_code none; !std::filesystem::is_regular_file(_bridge, none))
      throw std::runtime_error(
          std::format("bridge {} names no file; `: param set {} bridge <path>` names one",
                      _bridge,
                      _name));
    _folder = std::filesystem::path(call.resolved(".")).lexically_normal().string();
    if (_number == 0)
      _number = next_number(call.files());
    ++_turns;
    const std::string turn = turn_name();
    const std::string file = (_mailbox / to_agent / (turn + ".turn")).string();
    call.files().save(file, turn_text(call, words));
    try {
      call.processes().start(
          _program, std::vector<std::string>{_bridge, "ask", _mailbox.string(), turn});
    } catch (const std::runtime_error &failure) {
      call.files().remove(file);
      throw std::runtime_error(std::format(
          "{}; `: param set {} program <name>` names another", failure.what(), _name));
    }
    _answering = true;
    _heard = false;
    _began = std::chrono::steady_clock::now();
    _asked = first_line(words) + (words.find('\n') == std::string::npos ? "" : " ...");
    begin(call);
    call.reply(std::format("asked claude in #{}{}",
                           _number,
                           _session.empty() ? ", a new conversation" : ""));
  }

  // What the bridge reads: a field a line; the log's newest lines, as the terminal showed
  // them, after a line counting them, as a log line may hold breaks; then the words to
  // the end, as a line typed in the field may hold breaks too.
  std::string turn_text(VP::Call &call, const std::string &words) const {
    std::string log;
    for (std::size_t at = _logged - std::min(_log.size(), log_given); at < _logged; ++at)
      log.append(kept(at).text).append("\n");
    // Every command as help lists them, so Claude finds a line without asking for it;
    // none where no part answers help.
    std::string help;
    const std::vector<VP::Usage> usages = call.commands().usages();
    if (std::ranges::find(usages, help_usage, &VP::Usage::usage) != usages.end())
      help = call.commands().send(help_word);
    return std::format("session {}\nmode {}\neffort {}\nmodel {}\nstart {}\nfolder "
                       "{}\nview {}\nlog {}\n{}help {}\n{}words\n{}",
                       _session,
                       _mode,
                       _effort,
                       _model,
                       std::filesystem::current_path().string(),
                       _folder,
                       call.view().file.string(),
                       std::ranges::count(log, '\n'),
                       log,
                       std::ranges::count(help, '\n'),
                       help,
                       words);
  }

  // The bridge ends Claude's run when it reads the stop; what it said by then still
  // prints, and the conversation keeps the answer cut short.
  void stop(VP::Call &call) {
    if (!_answering)
      throw std::runtime_error("claude answers nothing now; ai <words> asks it");
    call.files().save((_mailbox / to_agent / (turn_name() + ".stop")).string(), "");
    _answering = false;
    _question.clear();
    call.reply(std::format("stopped claude's answer to \"{}\"", _asked));
  }

  // A new conversation takes the next number now, so the line begun shows it.
  void forget(VP::Call &call) {
    if (_answering)
      throw std::runtime_error(
          std::format("claude still answers \"{}\"; `ai stop` ends it first", _asked));
    if (_session.empty() && _number > 0)
      throw std::runtime_error(std::format(
          "#{} is new already; `ai <words>` starts it, `ai #<n>` goes back to another",
          _number));
    _session.clear();
    _number = next_number(call.files());
    begin(call);
    call.reply(std::format("started #{}; `ai <words>` asks in it", _number));
  }

  // The words after no go to Claude, as what to do instead; Claude Code's yes takes none.
  void answer(VP::Call &call, std::span<const std::string_view> words) {
    call.files().save((_mailbox / to_agent / (_question + ".answer")).string(),
                      joined(words));
    call.reply(std::format("{} claude to {}",
                           words.front() == "yes" ? "allowed" : "did not allow",
                           _asking));
    _question.clear();
    _details.clear();
  }

  // The mailbox comes at the first cook or command, as a script's lines may run before
  // the first frame.
  void open(VP::FilePort &files) {
    if (!_mailbox.empty())
      return;
    _mailbox = std::filesystem::path(_home) / mailboxes / random_name();
    _inbox = (_mailbox / to_vulpen).string();
    _since = seconds_now();
    beat(files);
    clear_silent(files);
  }

  // Where vulpen started, which the plugin's server matches with its own folder to find
  // this run; since when, as the newest run wins; and now.
  void beat(VP::FilePort &files) const {
    files.save((_mailbox / about).string(),
               std::format("folder {}\nsince {}\nbeat {}\n",
                           std::filesystem::current_path().string(),
                           _since,
                           seconds_now()));
  }

  void clear_silent(VP::FilePort &files) const {
    const std::filesystem::path all = _mailbox.parent_path();
    const std::int64_t oldest =
        seconds_now() -
        std::chrono::duration_cast<std::chrono::seconds>(silent_most).count();
    for (const std::string &name : files.list(all.string())) {
      const std::filesystem::path folder =
          all / std::string_view(name).substr(0, name.size() - 1);
      if (!name.ends_with('/') || folder == _mailbox)
        continue;
      std::int64_t beat = 0;
      try {
        beat = beat_of(files.read((folder / about).string()));
      } catch (const std::runtime_error &) {
        continue; // no .about yet: a run still making its mailbox
      }
      if (beat < oldest)
        remove_all(files, folder);
    }
  }

  // The log as a person saw it, but this node's lines, which are the agent's own: a ring
  // whose strings keep their room, so a line kept allocates nothing once it is full
  // (CPP10).
  void keep(std::span<const VP::Logged> lines) {
    for (const VP::Logged &line : lines) {
      if (line.text.starts_with(_own))
        continue;
      VP::Logged &slot =
          _log.size() < log_room ? _log.emplace_back() : _log[_logged % log_room];
      slot.level = line.level;
      slot.text.assign(line.text);
      ++_logged;
    }
  }

  // The log line kept at-th since the run began, while the ring still holds it.
  const VP::Logged &kept(std::size_t at) const {
    return _log[at % log_room];
  }

  // Each file whole, as the bridge renames it into place once written: a name still
  // ending in .part is being written.
  void take(VP::Cook &frame, const std::string &name) {
    const std::filesystem::path file = _mailbox / to_vulpen / name;
    const std::string kind = file.extension().string();
    if (kind == ".part")
      return;
    const std::string text = frame.files().read(file.string());
    frame.files().remove(file.string());
    const std::string stem = file.stem().string();
    _heard = _heard || kind != ".run";
    if (kind == ".say")
      say(text);
    else if (kind == ".run")
      run(frame, stem, text);
    else if (kind == ".log")
      frame.files().save(reply(stem, ".logged"), log_text());
    else if (kind == ".ask")
      asked(frame.files(), stem, text);
    else if (kind == ".session")
      _session = first_line(text);
    else if (kind == ".end")
      ended(frame.files(), first_line(text));
    else
      frame.log(VP::Level::warn,
                std::format("{} is in the mailbox, which no agent sends", name));
  }

  std::string reply(const std::string &stem, std::string_view kind) const {
    return (_mailbox / to_agent / (stem + std::string(kind))).string();
  }

  // Each line of the text, with indent before each but a blank one; blank lines too,
  // which part Claude's paragraphs.
  void say(std::string_view text, std::string_view indent = {}) {
    for (std::size_t at = 0; at < text.size();) {
      const std::size_t end = std::min(text.find('\n', at), text.size());
      const std::string_view line = text.substr(at, end - at);
      print(line.empty() ? std::string() : std::string(indent).append(line));
      at = end + 1;
    }
  }

  // A line as the node's, to the log; a blank line after a blank line is none, so what
  // it prints parts by one.
  void print(std::string_view line) {
    if (line.empty() && _blank)
      return;
    _blank = line.empty();
    std::cout << line << '\n';
  }

  // As if typed where the person typed ai, so its relative paths count from there; shown
  // apart by a blank line on either side, what it answered under it. A line refused
  // answers nothing and says why in the log, which a later frame reads. The first line
  // names the turn that sent it, none from a person's own Claude Code.
  void run(VP::Cook &frame, const std::string &stem, std::string_view text) {
    const std::size_t named = std::min(text.find('\n'), text.size());
    const std::string line = first_line(text.substr(std::min(named + 1, text.size())));
    print({});
    print(std::string(ran_mark).append(line));
    if (const std::string refusal = refused(text.substr(0, named), line);
        !refusal.empty()) {
      say(refusal, answer_indent);
      print({});
      frame.files().save(reply(stem, ".ran"), "refused: " + refusal);
      return;
    }
    const std::string answered = frame.commands().send_typed(line, _folder);
    say(answered, answer_indent);
    print({});
    if (answered.empty())
      _waiting.push_back({stem, _logged});
    else
      frame.files().save(reply(stem, ".ran"), answered);
  }

  // A stopped turn's lines never act. Claude changes no param of this node, as a mode
  // that skips the person's questions, asks no ai of itself, and never ends the person's
  // run (A00).
  std::string refused(std::string_view turn, std::string_view line) const {
    if (!turn.empty() && (!_answering || turn != turn_name()))
      return "that turn was stopped";
    bool first = true;
    for (std::size_t at = 0; at < line.size();) {
      const std::size_t end = std::min(line.find(' ', at), line.size());
      const std::string_view word = line.substr(at, end - at);
      at = end + 1;
      if (word.empty() || (first && word.ends_with(':')))
        continue;
      if (word == _name || (first && (word == "ai" || word == "quit")))
        return std::format("claude runs no line on {}, no ai and no quit", _name);
      first = false;
    }
    return {};
  }

  // The first error logged since a refused line ran, as its refusal.
  void finish(VP::FilePort &files) {
    for (const Waiting &waiting : _waiting) {
      std::string refusal = "answered nothing";
      for (std::size_t at = std::max(waiting.logged, _logged - _log.size()); at < _logged;
           ++at)
        if (kept(at).level == VP::Level::error) {
          refusal = "refused: " + kept(at).text;
          break;
        }
      files.save(reply(waiting.stem, ".ran"), refusal);
    }
    _waiting.clear();
  }

  std::string log_text() const {
    std::string text;
    for (std::size_t at = _logged - _log.size(); at < _logged; ++at)
      text.append(kept(at).text).append("\n");
    return text;
  }

  std::string turn_name() const {
    return std::format("turn-{}", _turns);
  }

  // A question and an end name their turn. A turn ai stop ended may still send either
  // after the next turn began, and neither is the next one's: such a question is answered
  // no, so the stopped run's tool returns.
  // One at a time: a second, as parallel tools may send, is answered no at once. The
  // details after the question, all it would do, show whole, as the person approves what
  // they read (A00).
  void asked(VP::FilePort &files, const std::string &stem, std::string_view text) {
    const std::size_t named = std::min(text.find('\n'), text.size());
    if (!_answering || text.substr(0, named) != turn_name() || !_question.empty()) {
      files.save(reply(stem, ".answer"),
                 _question.empty() ? "no that turn was stopped"
                                   : "no one question at a time: ask it again after");
      return;
    }
    _question = stem;
    const std::size_t from = std::min(named + 1, text.size());
    const std::size_t asks_end = std::min(text.find('\n', from), text.size());
    _asking = std::string(text.substr(from, asks_end - from));
    _details.clear();
    for (std::size_t at = asks_end + 1; at < text.size();) {
      const std::size_t end = std::min(text.find('\n', at), text.size());
      _details.emplace_back(text.substr(at, end - at));
      at = end + 1;
    }
    print({});
    print(state());
    for (const std::string &detail : _details)
      print(detail);
  }

  void ended(VP::FilePort &files, const std::string &turn) {
    if (turn != turn_name())
      return;
    _answering = false;
    _question.clear();
    _details.clear();
    remember(files);
  }

  // A line the agent ran that answered nothing, and how many log lines were kept then.
  struct Waiting {
    std::string stem;
    std::size_t logged = 0;
  };

  std::string _program;
  std::string _bridge;
  std::string _mode;
  std::string _effort;
  std::string _model;
  std::string _name;
  std::string _own; // how the log marks this node's lines
  VP::Command _ai;
  std::string _home;              // the node's folder, beside whose manifest it lives
  std::filesystem::path _mailbox; // none until the first cook or command
  std::string _inbox;             // its folder of what the agent hands vulpen
  std::int64_t _since = 0;
  std::string _session;    // the conversation's id, once the bridge names it
  std::size_t _number = 0; // and its number, from its first ai or ai new; 0 for none
  std::uint64_t _turns = 0;
  bool _answering = false;
  std::string _asked;    // the words of the answer that runs
  std::string _question; // the stem of what Claude asks, while it waits for ai yes or no
  std::string _asking;   // and what it asks to do
  std::vector<std::string> _details; // and all it would do, as the question showed it
  bool _heard = false;               // whether the turn's bridge said anything yet
  bool _blank = true;                // whether the line printed last was blank, or none
  std::chrono::steady_clock::time_point _began;
  std::string _folder;          // where the person typed ai, from which its lines count
  std::vector<VP::Logged> _log; // a ring of log_room once full
  std::size_t _logged = 0;      // log lines kept since the run began
  std::vector<Waiting> _waiting;
  std::chrono::steady_clock::time_point _looked;
  std::chrono::steady_clock::time_point _beaten;
};

} // namespace

VP_OPERATOR(Agent);
