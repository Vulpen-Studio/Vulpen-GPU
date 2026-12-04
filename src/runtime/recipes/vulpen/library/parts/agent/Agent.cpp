#include "Conversations.h"
#include "Forms.h"
#include "Mailbox.h"
#include "Said.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Words.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

// Within a tenth of a second the agent's lines answer, as soon as a person would see
// them; a frame between looks lists nothing (CPP10).
constexpr auto look_every = std::chrono::milliseconds(100);
// The agent ends an answer nobody reads once the beat stops.
constexpr auto beat_every = std::chrono::seconds(2);
constexpr std::size_t log_room = 300; // log lines kept for the agent's log tool (A03)
constexpr std::size_t log_given = 40; // the newest of them, handed over with each ask
// A bridge that said nothing this long after ai is taken as never started, as its own
// errors go nowhere a person reads (A02).
constexpr auto heard_within = std::chrono::seconds(60);
constexpr std::string_view left_to_claude = "default";
// The command the part owns, before the number of the conversation the next line goes
// on in, as ai #3, which a terminal in a window shows begun.
constexpr std::string_view ai_word = "ai";
constexpr std::string_view begin_usage = "type begin";
constexpr std::string_view type_usage = "type <value>...";
// What a terminal in a window takes to show dots where claude's next lines land while it
// works, and alone to take them away.
constexpr std::string_view wait_usage = "type wait";
constexpr std::string_view help_word = "help";
constexpr std::string_view help_usage = "help [<value>...]";
// What names a run of Claude Code beside the answer, as ai usage starts, by its number.
constexpr std::string_view aside_name = "aside-";
// What the bridge writes after a line the person allowed, as a quit asks them first.
constexpr std::string_view allowed_mark = "allowed";

std::string joined(std::span<const std::string_view> words) {
  std::string text;
  for (const std::string_view word : words)
    text.append(text.empty() ? "" : " ").append(word);
  return text;
}

std::string first_line(std::string_view text) {
  return std::string(text.substr(0, text.find('\n')));
}

// "Ask, and it shall be given you; seek, and ye shall find; knock, and it shall be opened
// unto you:" Matthew 7:7

// The agent: ai hands a person's words to Claude Code, on the person's own login, through
// the bridge its bridge param names. Claude answers here and may run lines here as typed.
// The two talk through files in a mailbox, as view export hears back from its build, so
// vulpen gains no port for it (V05) and no frame waits on an answer. Each line the agent
// runs is a step undo takes back, and the session log keeps its edits but never ai, so a
// replay rebuilds what it did without asking again (V08). A swap of this part's module
// cuts the answer that runs, as its mailbox goes with the old members, and goes on in
// its conversation, as quit restart does.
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
    _held = Conversations(std::filesystem::path(_home) / mailboxes);
    _name = node.name();
    _own = std::format("{{out}} {}: ", _name);
    _ai = node.command(
        "ai [<value>...]",
        "asks Claude Code the words, on the person's own login: it answers here and may "
        "run lines here as typed, each a step undo takes back; ai alone says what it "
        "does, every way to use it, its settings and the conversations held here, each "
        "by its number, 30 days after it was last asked in; ai #<n> with words asks in "
        "conversation n, and alone goes back to it and shows its log, or starts it where "
        "none is held; ai /<command> runs any of Claude Code's own commands");
    for (std::size_t at = 0; at < options.size(); ++at)
      _options[at] = node.command(options[at].usage, options[at].does);
    for (std::size_t at = 0; at < choices.size(); ++at)
      _choices[at] = node.command(choices[at].usage, choices[at].does);
  }

  // An option's word first, as a line after ai holds it, then the words after it; for a
  // value Tab offered, its setting's word and the value, both in its usage.
  void command(VP::Call &call) override {
    if (open(call.files()))
      waits(call.commands(), false);
    std::vector<std::string_view> words;
    for (std::size_t at = 0; at < options.size(); ++at)
      if (call.is(_options[at]))
        words.push_back(option_word(at));
    for (std::size_t at = 0; at < choices.size(); ++at)
      if (call.is(_choices[at]))
        std::ranges::copy(chosen(choices[at].usage), std::back_inserter(words));
    std::ranges::copy(call.arguments(), std::back_inserter(words));
    act(call, words);
  }

  // What the words after ai ask: none the card; an option, alike after a / as Claude
  // Code spells its own, remove only before numbers, so ai remove and words asks claude;
  // a conversation by its number, and what the words after it ask there; any other of
  // Claude Code's commands after a /; else claude, the words.
  void act(VP::Call &call, std::span<const std::string_view> words) {
    if (words.empty())
      return card(call);
    const std::string_view head = words.front();
    const std::string_view word = head.substr(head.starts_with(own_mark) ? 1 : 0);
    const std::span<const std::string_view> rest = words.subspan(1);
    if (!_question.empty() && (word == "yes" || word == "no"))
      return answer(call, words);
    if (rest.empty() && word == "stop")
      return stop(call);
    if (rest.empty() && (word == "new" || head == "/clear"))
      return forget(call);
    if (word == "remove" && !rest.empty() &&
        std::ranges::all_of(
            rest, [](std::string_view each) { return number_named(each).has_value(); }))
      return remove(call, rest);
    if (const auto number = head.starts_with(number_mark)
                                ? number_of<std::size_t>(head.substr(1))
                                : std::nullopt)
      return go_to(call, *number, rest);
    if (rest.size() == 1 && std::ranges::find(kept_settings, word) != kept_settings.end())
      return keep_setting(call, word, rest.front());
    if (rest.empty() && std::ranges::find(beside, word) != beside.end())
      return aside(call, std::format("{}{}", own_mark, word));
    if (std::ranges::find(passed, word) != passed.end())
      return ask(
          call,
          std::format("{}{}{}{}", own_mark, word, rest.empty() ? "" : " ", joined(rest)));
    ask(call, joined(words));
  }

  // ai alone: what claude does now, each way to use it, each setting with the line that
  // changes it, and the conversations held here, the one going on marked.
  void card(VP::Call &call) const {
    begin(call.commands());
    call.reply(state());
    for (const std::string &detail : _details)
      call.reply(detail);
    call.reply("");
    for (const std::string &row : form_rows())
      call.reply(row);
    call.reply("");
    call.reply(std::format("mode    {:<9}`param set {} mode manual` asks before each "
                           "edit and line.",
                           _mode,
                           _name));
    call.reply(std::format(
        "effort  {:<9}`ai effort low` answers sooner, high thinks longer.", _effort));
    call.reply(std::format("model   {:<9}`ai model sonnet` picks the model.", _model));
    const std::vector<std::string> rows = rows_of(_held.held(call.files()), _number);
    if (!rows.empty())
      call.reply("");
    for (const std::string &row : rows)
      call.reply(row);
  }

  // Where a terminal in a window takes type begin, the next line begun there as ai and
  // the conversation's number, so the person sees where their next words go.
  void begin(VP::CommandPort &commands) const {
    const std::vector<VP::Usage> usages = commands.usages();
    if (_number > 0 && std::ranges::any_of(usages, [](const VP::Usage &usage) {
          return usage.usage.starts_with(begin_usage);
        }))
      commands.send(
          std::format("{} {} {}{} \"\"", begin_usage, ai_word, number_mark, _number));
  }

  // The conversation going on as it is asked in or answered, a turn more once an answer
  // ended.
  void remember(VP::FilePort &files, bool turned) const {
    _held.remember(
        files, {.number = _number, .session = _session, .words = _asked}, turned);
  }

  // ai #<n>: the conversation numbered so, one the card lists or, where none is held, a
  // new one, which the words after the number are asked in, and without them the next ai
  // goes on in, its log shown again under the answer, as the next look prints it.
  void
  go_to(VP::Call &call, std::size_t number, std::span<const std::string_view> words) {
    if (number == 0)
      throw std::runtime_error("conversations count from #1; `ai` lists them");
    if (number != _number && _answering)
      throw std::runtime_error(
          std::format("claude still answers \"{}\"; `ai stop` ends it first", _asked));
    const std::optional<Conversation> found = _held.find(call.files(), number);
    if (number != _number)
      go_on(call.files(), number, found ? found->session : std::string());
    if (!words.empty())
      return act(call, words);
    begin(call.commands());
    _replay = _said.rows().size();
    call.reply(!found ? std::format("started #{}; `ai <words>` asks in it", number)
                      : std::format("went to #{}{}, and `ai <words>` goes on in it",
                                    number,
                                    _said.rows().empty() ? ", which kept no log"
                                                         : "; its log follows"));
  }

  // The conversation the next ai asks in, its log read, and named for a run that counts
  // its frames on from this one; the log of the one before saved first.
  void go_on(VP::FilePort &files, std::size_t number, std::string session) {
    keep_said(files);
    _number = number;
    _session = std::move(session);
    _said.hold(number > 0, _held.log(files, number));
    _held.keep_current(files, number);
  }

  // The first look of a run that counts its frames on from another, as quit restart's, a
  // view loaded again or a swap of this part's module, goes on in the conversation the
  // other went on in and shows its log, as a terminal made anew holds none of it; a run
  // started anew starts with none, as it opens none of the files the last one had open.
  void resume(VP::Cook &frame) {
    if (std::exchange(_resumed, true) || frame.index() == 0 || _number > 0)
      return;
    const std::size_t number = _held.current(frame.files());
    const std::optional<Conversation> found = _held.find(frame.files(), number);
    if (!found)
      return;
    go_on(frame.files(), number, found->session);
    for (const std::string &line : _said.rows())
      _said.show(line);
    _said.show({});
    _said.show(
        std::format("{}back in #{}; `ai <words>` goes on in it", step_mark, number));
    begin(frame.commands());
  }

  // ai remove: each conversation numbered, but the one claude answers in, with its log;
  // where the one going on goes, the next ai starts a new one.
  void remove(VP::Call &call, std::span<const std::string_view> words) {
    const std::vector<std::size_t> numbers = _held.numbers(call.files(), words);
    const bool going_on = std::ranges::find(numbers, _number) != numbers.end();
    if (going_on && _answering)
      throw std::runtime_error(
          std::format("claude still answers \"{}\" in #{}; `ai stop` ends it first",
                      _asked,
                      _number));
    if (going_on)
      go_on(call.files(), 0, {});
    _held.drop(call.files(), numbers);
    call.reply(std::format("removed {} with {}",
                           named(numbers),
                           numbers.size() == 1 ? "its log" : "their logs"));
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

  // The dots are named again each beat while claude works, as a terminal made anew, by a
  // view loaded again or a swap of its module, shows none until told. The log ai #<n>
  // went back to prints here, as what a command prints is no node's, under its answer.
  void look(VP::Cook &frame, std::chrono::steady_clock::time_point now) {
    if (open(frame.files()))
      waits(frame.commands(), false);
    resume(frame);
    const std::size_t replay = std::min(std::exchange(_replay, 0), _said.rows().size());
    for (std::size_t at = 0; at < replay; ++at)
      _said.show(_said.rows()[at]);
    if (now - _beaten >= beat_every) {
      _beaten = now;
      beat(frame.files(), _mailbox, _since, seconds_now());
      if (_answering && _question.empty())
        waits(frame.commands(), true);
    }
    finish(frame.files());
    for (const std::string &name : frame.files().list(_inbox))
      take(frame, name);
    if (_answering && !_heard && now - _began > heard_within) {
      _said.print(
          std::format("claude's bridge said nothing in a minute, so ai takes the next "
                      "words; {} {} ask {} {} shows why",
                      _program,
                      _bridge,
                      _mailbox.string(),
                      turn_name()));
      ended(frame, turn_name());
    }
    keep_said(frame.files());
  }

  // The log of the conversation going on, saved as it grows, a look at a time.
  void keep_said(VP::FilePort &files) {
    if (_said.unsaved())
      _held.keep_log(files, _number, _said.rows());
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

  // One turn at a time, as two would write to one conversation: words asked while claude
  // answers go to it as typed, but while it asks the person, and Claude Code's own
  // commands, which wait. The bridge runs apart, as a turn takes minutes.
  void ask(VP::Call &call, const std::string &words) {
    const bool retyped = std::exchange(_retyped, false);
    if (_answering && _question.empty() && !words.starts_with(own_mark))
      return pass_on(call, words);
    if (_answering)
      throw std::runtime_error(std::format(
          "claude still answers \"{}\"{}; `ai stop` ends it",
          _asked,
          _question.empty() ? "" : std::format(", and asks to {} first", _asking)));
    refuse_missing_bridge();
    _folder = std::filesystem::path(call.resolved(".")).lexically_normal().string();
    _view = call.commands().current();
    if (_number == 0)
      go_on(call.files(), _held.next(call.files()), {});
    ++_turns;
    start(call, turn_name(), words);
    _answering = true;
    _heard = false;
    _began = std::chrono::steady_clock::now();
    _asked = first_line(words) + (words.find('\n') == std::string::npos ? "" : " ...");
    remember(call.files(), false);
    begin(call.commands());
    waits(call.commands(), true);
    if (!retyped)
      record_asked(words);
    receipt(call,
            std::format("{}asked claude in #{} at {}{}",
                        step_mark,
                        _number,
                        clock_now(),
                        _session.empty() ? ", a new conversation" : ""));
  }

  // Words typed while claude answers, a file each, which the bridge hands Claude Code as
  // typed, for it to take in at its next step; the end asks what it took none of.
  void pass_on(VP::Call &call, const std::string &words) {
    call.files().save((_mailbox / to_agent / typed_name(turn_name(), ++_typed)).string(),
                      words);
    record_asked(words);
    receipt(call, std::format("{}claude takes it in at its next step", step_mark));
  }

  // The words asked, in the log, as a line claude runs shows.
  void record_asked(const std::string &words) {
    _said.record({});
    for (std::string &row :
         rows_of_text(std::format("{}{} {}", ran_mark, ai_word, words)))
      _said.record(std::move(row));
  }

  // ai usage and ai context, while claude answers or not: a Claude Code of their own runs
  // beside the answer, on a copy of the conversation it keeps nowhere, so neither waits
  // on the answer nor writes into its conversation, and its end ends no turn.
  void aside(VP::Call &call, const std::string &words) {
    refuse_missing_bridge();
    start(call, std::format("{}{}", aside_name, ++_asides), words);
    receipt(
        call,
        std::format("{}asked claude code for {} at {}", step_mark, words, clock_now()));
  }

  // The bridge's own errors go nowhere a person reads, so a path to nothing is refused
  // here, naming it, rather than leaving the answer waiting (A02). Not at load, so a copy
  // of the cli without the plugin still runs.
  void refuse_missing_bridge() const {
    if (std::error_code none; !std::filesystem::is_regular_file(_bridge, none))
      throw std::runtime_error(
          std::format("bridge {} names no file; `: param set {} bridge <path>` names one",
                      _bridge,
                      _name));
  }

  // The bridge, on a turn written into the mailbox for it.
  void start(VP::Call &call, const std::string &turn, const std::string &words) {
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
    for (const std::filesystem::path &file :
         typed_files(call.files(), _mailbox, turn_name()))
      call.files().remove(file.string()); // what was typed meanwhile stops with it
    _answering = false;
    _question.clear();
    waits(call.commands(), false);
    receipt(call, std::format("{}stopped claude's answer to \"{}\"", step_mark, _asked));
  }

  // ai model and ai effort, alike after a /: a turn of Claude Code forgets either as it
  // ends, so this node's param keeps it for every turn after, set by the line a person
  // would type, which a terminal in a window runs as typed, so it shows and undo takes
  // it back; with none, the refusal names it.
  void keep_setting(VP::Call &call, std::string_view key, std::string_view value) const {
    const std::string line = std::format("param set {} {} {}", _name, key, value);
    const std::vector<VP::Usage> usages = call.commands().usages();
    if (std::ranges::find(usages, type_usage, &VP::Usage::usage) == usages.end())
      throw std::runtime_error(std::format(
          "a turn of claude code forgets its {} as it ends; `{}` keeps it for every turn",
          key,
          line));
    call.commands().send(std::format("type {}", line));
    begin(call.commands());
    call.reply(std::format("{}runs `{}`, which every turn after takes", step_mark, line));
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
    go_on(call.files(), _held.next(call.files()), {});
    begin(call.commands());
    call.reply(std::format("started #{}; `ai <words>` asks in it", _number));
  }

  // The words after no go to Claude, as what to do instead; Claude Code's yes takes none.
  void answer(VP::Call &call, std::span<const std::string_view> words) {
    call.files().save((_mailbox / to_agent / (_question + ".answer")).string(),
                      joined(words));
    receipt(call,
            std::format("{}{} claude to {}",
                        step_mark,
                        words.front() == "yes" ? "allowed" : "did not allow",
                        _asking));
    _question.clear();
    _details.clear();
    waits(call.commands(), true);
  }

  // The mailbox comes at the first cook or command, as a script's lines may run before
  // the first frame; whether it came now, as a swap of this part's module starts anew,
  // its dots in a terminal waiting on an answer the old one held.
  bool open(VP::FilePort &files) {
    if (!_mailbox.empty())
      return false;
    _mailbox = std::filesystem::path(_home) / mailboxes / random_name();
    _inbox = (_mailbox / to_vulpen).string();
    _since = seconds_now();
    beat(files, _mailbox, _since, _since);
    clear_silent(files, _mailbox, _since);
    _held.expire(files);
    return true;
  }

  // Where a terminal in a window takes type wait, dots run there where claude's next
  // lines land while it works, and go once it asks the person or ends.
  void waits(VP::CommandPort &commands, bool works) const {
    const std::vector<VP::Usage> usages = commands.usages();
    if (std::ranges::any_of(usages, [](const VP::Usage &usage) {
          return usage.usage.starts_with(wait_usage);
        }))
      commands.send(works ? std::format("{} {}", wait_usage, _name)
                          : std::string(wait_usage));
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
      _said.say(text);
    else if (kind == ".run")
      run(frame, stem, text);
    else if (kind == ".log")
      frame.files().save(reply(stem, ".logged"), log_text());
    else if (kind == ".ask")
      asked(frame, stem, text);
    else if (kind == ".session") {
      _session = first_line(text);
      remember(frame.files(), false);
    } else if (kind == ".end")
      ended(frame, first_line(text));
    else
      frame.log(VP::Level::warn,
                std::format("{} is in the mailbox, which no agent sends", name));
  }

  std::string reply(const std::string &stem, std::string_view kind) const {
    return (_mailbox / to_agent / (stem + std::string(kind))).string();
  }

  // What answers ai's line, which the log keeps too, so the steps show again in order.
  void receipt(VP::Call &call, const std::string &text) {
    _said.record(text);
    call.reply(text);
  }

  // As if typed where the person typed ai, shown apart by a blank line on either side,
  // what it answered under it. A line refused answers nothing and says why in the log,
  // which a later frame reads. The first line names the turn that sent it, none from a
  // person's own Claude Code.
  void run(VP::Cook &frame, const std::string &stem, std::string_view text) {
    const std::size_t named = std::min(text.find('\n'), text.size());
    const std::string_view after = text.substr(std::min(named + 1, text.size()));
    const std::string line = first_line(after);
    const bool allowed =
        first_line(after.substr(std::min(line.size() + 1, after.size()))) == allowed_mark;
    _said.print({});
    _said.print(std::string(ran_mark).append(line));
    if (const std::string refusal = refused(text.substr(0, named), line, allowed);
        !refusal.empty()) {
      _said.say(refusal, answer_indent);
      _said.print({});
      frame.files().save(reply(stem, ".ran"), "refused: " + refusal);
      return;
    }
    // As a terminal sends it: to the view lines go to now, which a line before may have
    // moved, as view load does, its paths from that view's folder once they moved.
    const std::string now(frame.commands().current());
    const VP::View *const view = now == _view || now.empty() ? nullptr : frame.view(now);
    const std::string from =
        view ? view->file.parent_path().string() : (now == _view ? _folder : "");
    const std::string answered = frame.commands().send_typed(
        now.empty() || addressed(line) ? line : std::format("{}: {}", now, line), from);
    _said.say(answered, answer_indent);
    _said.print({});
    if (answered.empty())
      _waiting.push_back({stem, _logged});
    else
      frame.files().save(reply(stem, ".ran"), answered);
  }

  // A stopped turn's lines never act. Claude changes no param of this node, as a mode
  // that skips the person's questions, asks no ai of itself, and never ends the person's
  // run unless they allowed it, as the bridge asks them before a quit (A00).
  std::string refused(std::string_view turn, std::string_view line, bool allowed) const {
    if (!turn.empty() && (!_answering || turn != turn_name()))
      return "that turn was stopped";
    bool first = true;
    for (std::size_t at = 0; at < line.size();) {
      const std::size_t end = std::min(line.find(' ', at), line.size());
      const std::string_view word = line.substr(at, end - at);
      at = end + 1;
      if (word.empty() || (first && word.ends_with(':')))
        continue;
      if (word == _name || (first && (word == "ai" || (word == "quit" && !allowed))))
        return std::format(
            "claude runs no line on {}, no ai, and no quit the person did not allow",
            _name);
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
  void asked(VP::Cook &frame, const std::string &stem, std::string_view text) {
    const std::size_t named = std::min(text.find('\n'), text.size());
    if (!_answering || text.substr(0, named) != turn_name() || !_question.empty()) {
      frame.files().save(reply(stem, ".answer"),
                         _question.empty()
                             ? "no that turn was stopped"
                             : "no one question at a time: ask it again after");
      return;
    }
    waits(frame.commands(), false);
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
    _said.print({});
    _said.print(state());
    for (const std::string &detail : _details)
      _said.print(detail);
  }

  void ended(VP::Cook &frame, const std::string &turn) {
    if (turn != turn_name())
      return;
    _answering = false;
    _question.clear();
    _details.clear();
    remember(frame.files(), true);
    waits(frame.commands(), false);
    _said.print({}); // the band's last row, as its first is
    ask_typed(frame);
  }

  // What was typed while claude answered that the bridge handed on too late, as the
  // answer had ended: asked as the next turn, from the folder ai was typed in.
  void ask_typed(VP::Cook &frame) {
    std::string words;
    for (const std::filesystem::path &file :
         typed_files(frame.files(), _mailbox, turn_name())) {
      words.append(words.empty() ? "" : "\n").append(frame.files().read(file.string()));
      frame.files().remove(file.string());
    }
    if (words.empty())
      return;
    _retyped = true;
    _said.echo(
        frame.commands().send_typed(std::format("{} {}", ai_word, words), _folder));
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
  std::array<VP::Command, options.size()> _options;
  std::array<VP::Command, choices.size()> _choices;
  std::string _home;              // the node's folder, beside whose manifest it lives
  std::filesystem::path _mailbox; // none until the first cook or command
  std::string _inbox;             // its folder of what the agent hands vulpen
  std::int64_t _since = 0;
  Conversations _held;     // the conversations held, beside the mailboxes
  std::string _session;    // the conversation's id, once the bridge names it
  std::size_t _number = 0; // and its number, from its first ai, ai new or ai #<n>
  Said _said;              // what ai printed, and the log of the conversation going on
  std::size_t _replay = 0; // its rows the next look shows again, as ai #<n> asked
  bool _resumed = false;   // whether the first look went on in a conversation
  std::uint64_t _turns = 0;
  std::uint64_t _asides = 0; // runs beside the answer, as ai usage starts
  bool _answering = false;
  std::string _asked;    // the words of the answer that runs
  std::string _question; // the stem of what Claude asks, while it waits for ai yes or no
  std::string _asking;   // and what it asks to do
  std::vector<std::string> _details; // and all it would do, as the question showed it
  bool _heard = false;               // whether the turn's bridge said anything yet
  std::size_t _typed = 0; // messages typed while claude answered, as they are numbered
  bool _retyped = false;  // whether ai asks what was typed meanwhile, which the log holds
  std::chrono::steady_clock::time_point _began;
  std::string _folder;          // where the person typed ai, from which its lines count
  std::string _view;            // where lines went then; empty for the start view
  std::vector<VP::Logged> _log; // a ring of log_room once full
  std::size_t _logged = 0;      // log lines kept since the run began
  std::vector<Waiting> _waiting;
  std::chrono::steady_clock::time_point _looked;
  std::chrono::steady_clock::time_point _beaten;
};

} // namespace

VP_OPERATOR(Agent);
