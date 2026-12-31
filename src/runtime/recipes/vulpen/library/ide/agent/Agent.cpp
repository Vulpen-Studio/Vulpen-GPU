// Longer than a file should be (CPP12): ai's commands and the mailbox its bridge answers
// through are one part's job, each conversation's turn answering beside the others', and
// a part's class stays in one file's unnamed namespace; what holds apart is in the part's
// headers: the conversations going on, the log as seen, the ways to use ai, the mailbox's
// files, the jobs and what was said.
#include "Chats.h"
#include "Conversations.h"
#include "Forms.h"
#include "Jobs.h"
#include "Mailbox.h"
#include "Said.h"
#include "Seen.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Presented.h"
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
constexpr std::size_t log_given = 40; // the log's newest lines, handed over with each ask
// A bridge that said nothing this long after ai is taken as never started, as its own
// errors go nowhere a person reads (A02); one heard before, which beats while it lives,
// as ended without its end.
constexpr auto heard_within = std::chrono::seconds(60);
// A look counts at most this much toward a turn's quiet, so a sleep of the machine or a
// frame that took long, while the bridge's beats wait to be read, ends no turn.
constexpr auto look_counts_most = std::chrono::seconds(1);
// The plan's use is fetched at the first beat after a person first asked claude in the
// run, and again this often, as claude used elsewhere moves it too; each beat hands the
// terminals the last, so one made anew, as by a restart or a desk coming, shows it at
// once. A run nobody typed ai in starts no claude for it, a test's above all.
constexpr auto usage_every = std::chrono::minutes(5);
// The command the part owns, before the number of the conversation the next line goes
// on in, as ai #3, which a terminal in a window shows begun.
constexpr std::string_view ai_word = "ai";
constexpr std::string_view begin_usage = "type begin";
// What a terminal in a window takes to show dots where claude's next lines land while it
// works, the node and each conversation working after it, and alone to take them away;
// and to mark the tab of each conversation whose claude asks the person.
constexpr std::string_view wait_usage = "type wait";
constexpr std::string_view asks_usage = "type asks";
// What a terminal takes to let go of a removed conversation's tab, wherever it shows, as
// the part reaches no terminal and a tab goes only by its terminal's own line (A01).
constexpr std::string_view end_usage = "type end";
// The param a terminal names the conversations it holds a tab of in, by their numbers.
constexpr std::string_view chats_param = "chats";
// What shows the plan's use at the right of a terminal's field, as the bridge reads it
// once a turn ended.
constexpr std::string_view status_usage = "type status";
constexpr std::string_view status_word = "status"; // ai /status, which fetches it
// The effort a conversation's last turn that left it to Claude Code ran at, as the bridge
// read it from Claude Code's own record of the session, kept with the conversation's
// settings, so its tab names it in place of default after a restart too.
constexpr std::string_view ran_effort = "ran-effort";
// The session a forked conversation starts from, as ai /fork kept it with its settings,
// until Claude Code names the fork's own at its first turn; and the settings of the one
// forked it takes with it.
constexpr std::string_view fork_setting = "fork";
// What names a conversation's tab where a terminal in a window holds one, after its
// mark, as #3 reddit post; the name ai /name gave it, kept with its settings; and the
// most bytes a name is, an own one or the first of the words that began it, so a row of
// tabs stays short.
constexpr std::string_view name_usage = "type name";
// What shows the lines a conversation changed that no commit took yet, at the right of
// its terminal's tabs.
constexpr std::string_view changed_usage = "type changed";
// The lines this part alone sends a terminal, which claude may not (F-391).
constexpr std::array tab_usages{begin_usage,
                                wait_usage,
                                asks_usage,
                                end_usage,
                                status_usage,
                                name_usage,
                                changed_usage};
// The word that asks ai /diff for every file, and the one that has them counted anew; the
// menus' command and their section that lists the files in a window, and how many it
// lists, as a menu scrolls none.
constexpr std::string_view all_word = "all";
constexpr std::string_view count_word = "count";
constexpr std::string_view menu_usage = "menu";
constexpr std::string_view changed_section = "changed";
constexpr std::size_t changed_most = 24;
constexpr std::string_view name_setting = "name";
constexpr std::size_t name_most = 20;
constexpr std::string_view name_marks = "-_.+";
constexpr std::array<std::string_view, 3> forked_settings{"model", "effort", "mode"};
// What a conversation with no log yet shows as a terminal in a window first shows it, its
// number after the first row's ai, so an empty tab says what it is for; the log keeps
// none of it, as it is no turn's. Each row after Printed.h's welcome_mark, so the
// terminal keeps it atop the empty tab, never among the conversation's rows.
constexpr std::array<std::string_view, 2> welcome{
    "A conversation with Claude Code, on your own login: type what to ask after ai #{}.",
    "It answers here, and may run lines here; `ai` alone says every way to use it."};
constexpr std::string_view help_word = "help";
constexpr std::string_view help_usage = "help [<value>...]";
// What the person points at, each turn handed it as these lines answer it on the view
// shown, where a part answers them: the graph's selection, and the caret and selection
// of the editor in focus, so claude knows what this means in a question.
constexpr std::array<std::string_view, 2> pointed_at{"selected", "caret"};
// What names the files the person saved in the editors, which the bridge asks for after
// a Bash line of a turn, so it leaves those saved while the line ran out of the turn's
// changes: ai /revert never takes back a person's save.
constexpr std::string_view saves_usage = "saves";
// What names the rows of a file typed in an editor and not written, which the bridge asks
// for before an edit of a turn, so claude works around those the person is typing.
constexpr std::string_view unsaved_usage = "unsaved [<file>]";
// What names a turn, as the bridge names it back with each file of the turn, by its
// number; and a run of Claude Code beside the answer, as ai /usage starts.
constexpr std::string_view turn_name = "turn-";
constexpr std::string_view aside_name = "aside-";
// The asides of ai /remote and ai /back, after aside-, so a turn of the conversation
// waits for either; and the words their bridge's verbs are.
constexpr std::string_view remote_word = "remote";
constexpr std::string_view back_word = "back";
// What brings a conversation of another desk into this one, after its number.
constexpr std::string_view here_word = "here";
// What the bridge writes after a line the person allowed, as a quit asks them first.
constexpr std::string_view allowed_mark = "allowed";
// The lines that take a step back and make it again, which a person's setting is held by.
constexpr std::string_view undo_word = "undo";
constexpr std::string_view redo_word = "redo";
// The folder the projects are in, whose names view load takes.
constexpr std::string_view projects_folder = "projects";
// How a turn ended, as the bridge's end names it before the clock, which the part shows
// in the words a terminal reads a turn's end by (shared/Printed.h).
constexpr std::string_view done_state = "done";
constexpr std::string_view stopped_state = "stopped";

std::string first_line(std::string_view text) {
  return std::string(text.substr(0, text.find('\n')));
}

// What follows a file's first line, which names its turn.
std::string_view after_first(std::string_view text) {
  const std::size_t end = text.find('\n');
  return end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
}

// Whether a character is one a name holds: a letter, a digit or one of name_marks, each
// of which a tab shows as typed and a line hands on whole.
bool names(char each) {
  return std::isalnum(static_cast<unsigned char>(each)) != 0 ||
         name_marks.find(each) != std::string_view::npos;
}

// Whether a word is one ai /name takes: letters, digits and name_marks, name_most at
// most.
bool is_name(std::string_view word) {
  return !word.empty() && word.size() <= name_most && std::ranges::all_of(word, names);
}

// The name a conversation has of the words that began it: their first, each run of any
// other character a blank, cut at a word's end within name_most bytes; none of none.
std::string name_from(std::string_view words) {
  std::string name;
  for (std::size_t at = 0; at < words.size() && name.size() <= name_most; ++at)
    if (names(words[at]))
      name.push_back(words[at]);
    else if (!name.empty() && name.back() != ' ')
      name.push_back(' ');
  if (name.size() > name_most) {
    const std::size_t blank = name.rfind(' ', name_most);
    name.resize(blank == std::string::npos ? name_most : blank);
  }
  while (!name.empty() && name.back() == ' ')
    name.pop_back();
  return name;
}

// What begins and ends code in Claude's words, as Markdown fences it, which ai /copy
// takes without its fences.
constexpr std::string_view fence_mark = "```";

bool fences(std::string_view row) {
  const std::size_t start = row.find_first_not_of(' ');
  return start != std::string_view::npos && row.substr(start).starts_with(fence_mark);
}

// The newest answer a conversation's log holds, as ai /copy takes it: the rows after the
// words asked last and the row saying they were asked, but each step, what it printed,
// each line claude ran and what that answered, so the words are left as claude wrote
// them, parted by one blank row at most. A row between fences stays whatever it starts
// with, as code may start as a step does.
std::vector<std::string_view> answer_rows(std::span<const std::string> rows) {
  const std::string asked = std::format("{}{} ", ran_mark, ai_word);
  std::size_t from = rows.size();
  while (from > 0 && !rows[from - 1].starts_with(asked))
    --from;
  std::span<const std::string> since = rows.subspan(from);
  if (const auto receipt = std::ranges::find_if(
          since, [](const std::string &row) { return row.starts_with(step_mark); });
      receipt != since.end())
    since = since.subspan(static_cast<std::size_t>(receipt - since.begin()) + 1);
  std::vector<std::string_view> kept;
  bool fenced = false;
  bool ran = false; // within a line claude ran and its answer, which a blank row ends
  for (const std::string &row : since) {
    if (!fenced && !fences(row)) {
      ran = !row.empty() && (ran || row.starts_with(ran_mark));
      if (ran || row.starts_with(step_mark) || row.starts_with(result_mark) ||
          (row.empty() && (kept.empty() || kept.back().empty())))
        continue;
    }
    fenced = fences(row) ? !fenced : fenced;
    kept.push_back(row);
  }
  while (!kept.empty() && kept.back().empty())
    kept.pop_back();
  return kept;
}

// How the row ai /clear leaves starts, after its step_mark and before the number.
constexpr std::string_view cleared_words = "cleared ";

// The rows of a conversation's log claude still knows: those after the last clear's, all
// where none cleared it.
std::vector<std::string> rows_known(std::span<const std::string> rows) {
  const std::string cleared =
      std::format("{}{}{}", step_mark, cleared_words, conversation_mark);
  std::size_t from = rows.size();
  while (from > 0 && !rows[from - 1].starts_with(cleared))
    --from;
  return {rows.begin() + static_cast<std::ptrdiff_t>(from), rows.end()};
}

// The rows between the last pair of fences an answer holds; none where it fences none.
std::span<const std::string_view> last_code(std::span<const std::string_view> answer) {
  std::span<const std::string_view> code;
  for (std::size_t at = 0, open = answer.size(); at < answer.size(); ++at)
    if (fences(answer[at])) {
      if (open < answer.size())
        code = answer.subspan(open + 1, at - open - 1);
      open = open < answer.size() ? answer.size() : at;
    }
  return code;
}

// "Ask, and it shall be given you; seek, and ye shall find; knock, and it shall be opened
// unto you:" Matthew 7:7

// The agent: ai hands a person's words to Claude Code, on the person's own login, through
// the bridge its bridge param names. Claude answers here and may run lines here as typed.
// The two talk through files in a mailbox, as view export hears back from its build, so
// vulpen gains no port for it (V05) and no frame waits on an answer. Each conversation
// answers a turn of its own, so two answer at once, and each view goes on in its own, as
// a desk of the ide holds its project's chats. Each line the agent runs is a step undo
// takes back, and the session log keeps its edits but never ai, so a replay rebuilds
// what it did without asking again (V08). The answers that run go on through a swap of
// this part's module and through quit restart, as the next instance takes the mailbox
// over with their turns; where none comes, as after the run's end or the view's close,
// their bridges end them. One run in a folder holds its conversations.
class Agent final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _program = node.param<std::string>("program");
    _bridge = (std::filesystem::path(node.folder()) / node.param<std::string>("bridge"))
                  .lexically_normal()
                  .string();
    _mode = node.param<std::string>("mode");
    if (const std::string refusal = mode_refused(_mode); !refusal.empty())
      throw std::runtime_error(refusal);
    _effort = node.param<std::string>("effort");
    if (const std::string refusal = effort_refused(_effort); !refusal.empty())
      throw std::runtime_error(refusal);
    _model = node.param<std::string>("model");
    _tools = node.param<std::string>("tools");
    if (std::ranges::find(tool_sets, _tools) == tool_sets.end())
      throw std::runtime_error(std::format("tools {} is neither lean nor full", _tools));
    _home = node.folder();
    _held = Conversations(std::filesystem::path(_home) / mailboxes);
    _name = node.name();
    _view = node.view_name();
    _set = std::format("{}: param set {}", _view, _name);
    _own = std::format("{{out}} {}: ", _name);
    _ai = node.command(
        "ai [<value>...]",
        "asks Claude Code the words, on the person's own login: it answers here and may "
        "run lines here as typed, each a step undo takes back; ai alone says what it "
        "does, every way to use it, its settings and the conversations held here, each "
        "by its number, 30 days after it was last asked in, this desk's first and those "
        "of each other desk under what they are about; ai #<n> with words asks in "
        "conversation n, and alone goes back to it, in the desk it began in, and says "
        "what ai alone does, or starts it where none is held; ai # lists this desk's "
        "conversations alone; ai /<command> runs any of Claude Code's own commands");
    for (std::size_t at = 0; at < options.size(); ++at)
      _options[at] = node.command(options[at].usage, options[at].does);
    for (std::size_t at = 0; at < choices.size(); ++at)
      _choices[at] = node.command(choices[at].usage, choices[at].does);
  }

  // An option's word first, as a line after ai holds it, then the words after it; for a
  // value Tab offered, its setting's word and the value, both in its usage.
  void command(VP::Call &call) override {
    if (open(call))
      waits(call.commands());
    if (_other)
      hold(call.files(), seconds_now());
    if (_other)
      throw std::runtime_error(
          std::format("ai's conversations in this folder are another run's, started {}; "
                      "ai works here once that run ends",
                      clock_at(*_other)));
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

  // What the words after ai ask, in the conversation the desk goes on in unless they
  // name one: none the card; an option after its /, as Claude Code spells its own, and
  // without it too where the words could ask claude nothing, as ai stop alone, a setting
  // before a value Tab offers, as ai model sonnet, name before the one word that is the
  // name, as ai name docking, and remove before numbers or ranges of them, as 1-20, so ai
  // copy the file, ai name the files and ai remove and words ask claude; # alone this
  // desk's conversations; a conversation by its number, and what the words after it ask
  // there, a yes, a no or a stop in it alone; jobs alone, before a number or before stop
  // and a number; any other of Claude Code's commands after a /; else claude, the words.
  void
  act(VP::Call &call, std::span<const std::string_view> words, std::size_t only = 0) {
    if (words.empty())
      return card(call);
    const std::string_view head = words.front();
    const bool own = head.starts_with(own_mark);
    const std::string_view word = head.substr(own ? 1 : 0);
    const std::span<const std::string_view> rest = words.subspan(1);
    if (word == "yes" || word == "no")
      if (Chat *const asking = _chats.pick(desk_of(call), asks, word, "ask", only))
        return answer(call, *asking, words);
    if (rest.empty() && word == "stop")
      return stop(call, only);
    if (rest.empty() && word == "end")
      return end(call, only);
    if (word == "diff" && (rest.empty() || own))
      return rest.empty()                                ? show_changes(call, only)
             : rest.size() == 1 && rest[0] == all_word   ? list_changes(call, only)
             : rest.size() == 1 && rest[0] == count_word ? count_anew(call)
                                                         : show_changed(call, rest, only);
    if (rest.empty() && word == "revert")
      return take_back(call, only);
    if (rest.empty() && word == "copy")
      return copy_answer(call, only);
    if (rest.empty() && word == remote_word)
      return go_remote(call, only);
    if (rest.empty() && word == back_word)
      return come_back(call, only);
    if (rest.empty() && word == status_word)
      return fetch_usage(call);
    if (rest.empty() && word == "new")
      return begin_new(call);
    if (rest.empty() && word == "clear")
      return clear(call, only);
    if (rest.empty() && word == "fork")
      return fork(call, only);
    if (rest.empty() && word == here_word) // go_to takes it after a number
      throw std::runtime_error("ai /here takes a conversation of another desk by its "
                               "number, as `ai #3 /here`; `ai` lists them");
    if (word == "remove" && !rest.empty() &&
        std::ranges::all_of(
            rest, [](std::string_view each) { return range_named(each).has_value(); }))
      return remove(call, rest);
    if (word == "jobs" &&
        (rest.empty() || (rest.size() == 1 && number_named(rest[0]).has_value()) ||
         (rest.size() == 2 && rest[0] == "stop" && number_named(rest[1]).has_value())))
      return jobs(call, rest);
    if (rest.empty() && head.starts_with(conversation_mark) && head.size() == 1)
      return list(call);
    if (const auto number = head.starts_with(conversation_mark)
                                ? number_of<std::size_t>(head.substr(1))
                                : std::nullopt)
      return go_to(call, *number, rest);
    const bool setting = word == name_setting ||
                         std::ranges::find(kept_settings, word) != kept_settings.end();
    if (rest.empty() && setting) // alone it could ask claude nothing either
      throw std::runtime_error(std::format(
          "{} needs a value, as `ai /{} default`; Tab after `ai /{} ` lists them",
          word,
          word,
          word));
    const bool sets = rest.size() == 1 && (own || offered(word, rest.front()) ||
                                           (word == name_setting && is_name(rest[0])));
    if (sets && word == name_setting)
      return give_name(call, rest.front(), only);
    if (sets && std::ranges::find(kept_settings, word) != kept_settings.end())
      return keep_setting(call, word, rest.front(), only);
    if (rest.empty() && std::ranges::find(beside, word) != beside.end())
      return aside(call, std::format("{}{}", own_mark, word));
    if ((own || rest.empty()) && std::ranges::find(passed, word) != passed.end())
      return ask(call,
                 std::format("{}{}{}{}",
                             own_mark,
                             word,
                             rest.empty() ? "" : " ",
                             VP::joined(rest, " ")));
    ask(call, VP::joined(words, " "));
  }

  // The desk that shows a view, by the name of the view it is for, empty for the start
  // view's: a call's, the desk the line was typed in; and one kept by a view inside a
  // project, as a run before desks were kept, that project's.
  template <class Host> static std::string desk_of(Host &host, std::string_view view) {
    const auto view_of = [&](std::string_view name) { return host.view(name); };
    const std::string_view desk = desk_reached(view_of, view);
    return std::string(desk.empty() ? view : desk);
  }

  static std::string desk_of(VP::Call &call) {
    return desk_of(call, view_about(call));
  }

  // The number of the conversation the desk goes on in; 0 for none.
  std::size_t current(VP::Call &call) const {
    return _chats.current(desk_of(call));
  }

  // ai alone: what claude does now in each conversation it works in, each way to use it,
  // each setting with the line that changes it, and the conversations held here, this
  // desk's first and the one it goes on in marked.
  void card(VP::Call &call) const {
    const std::size_t number = current(call);
    begin(call, number);
    for (const std::string &row : _chats.states(number))
      call.reply(row);
    if (const Chat *const chat = _chats.find(number))
      for (const std::string &detail : chat->details)
        call.reply(detail);
    call.reply("");
    for (const std::string &row : form_rows())
      call.reply(row);
    call.reply("");
    const auto [model, effort] =
        number != 0 ? settings(call.files(), number) : std::pair(_model, _effort);
    const std::string whose =
        number != 0 ? std::format("#{}'s", number) : std::string("a new conversation's");
    call.reply(std::format("mode    {:<9}`ai /mode plan` sets {}, which then only plans; "
                           "`{} mode manual` a new one's.",
                           mode_of(call.files(), number),
                           whose,
                           _set));
    call.reply(std::format("effort  {:<9}`ai /effort low` sets {}: low answers sooner, "
                           "high thinks longer.",
                           effort,
                           whose));
    call.reply(std::format("model   {:<8} `ai /model sonnet` sets {}; `{} model opus` "
                           "a new one's.",
                           shown_model(model),
                           whose,
                           _set));
    call.reply(std::format(
        "tools   {:<9}`{} tools full` gives claude code's whole set.", _tools, _set));
    if (const std::optional<std::string> record =
            _held.file_of(call.files(), number, remote_extension))
      call.reply(std::format("remote  {}: `ai #{} /back` brings it here.",
                             remote_said(call.files().read(*record)),
                             number));
    else if (const Chat *const chat = _chats.find(number); chat && !chat->session.empty())
      call.reply(std::format("session `claude --resume {}` goes on in #{} in a shell "
                             "outside vulpen.",
                             chat->session,
                             number));
    for (const auto &[heads, held] : by_desk(call)) {
      if (!held.empty())
        call.reply("");
      if (!heads.empty())
        call.reply(heads);
      list_rows(call, held, heads.empty() ? listed_most : others_most);
    }
  }

  // ai #: the conversations this desk opens, listed as ai alone lists them first, and
  // nothing else, which Tab after ai # shows too. Those of another desk are left out, as
  // their lines are refused here.
  void list(VP::Call &call) const {
    const std::vector<Conversation> held = by_desk(call).front().second;
    if (held.empty())
      call.reply("no conversation is held in this desk; `ai <words>` starts one");
    list_rows(call, held, listed_most);
  }

  // The conversations held, by the desk each is in, newest first: this desk's under no
  // heading, though it holds none, then each other's under what they are about and the
  // line that goes there, the desk asked in last first.
  std::vector<std::pair<std::string, std::vector<Conversation>>>
  by_desk(VP::Call &call) const {
    const std::string here = desk_of(call);
    std::vector<std::pair<std::string, std::vector<Conversation>>> desks(1);
    for (Conversation &each : _held.held(call.files())) {
      const std::optional<Away> away = elsewhere(call, each.number, each, here);
      const std::string heads =
          away ? std::format("{}; `{}` goes there:", away->about, away->line)
               : std::string();
      auto desk = std::ranges::find(
          desks, heads, &std::pair<std::string, std::vector<Conversation>>::first);
      if (desk == desks.end())
        desk = desks.insert(desk, {heads, {}});
      desk->second.push_back(std::move(each));
    }
    return desks;
  }

  // Conversations, the newest a row each, at most so many, and the one the desk goes on
  // in marked.
  void
  list_rows(VP::Call &call, std::span<const Conversation> held, std::size_t most) const {
    std::vector<std::size_t> answering;
    for (const Chat *const chat : _chats.all())
      if (chat->answering)
        answering.push_back(chat->number);
    std::vector<std::string> names; // each listed one's own, as ai /name gave it
    for (const Conversation &each : held.first(std::min(held.size(), most)))
      names.push_back(_held.setting(call.files(), each.number, name_setting));
    for (const std::string &row : rows_of(held, current(call), answering, names, most))
      call.reply(row);
  }

  // Where a terminal in a window takes type begin, the next line begun in the
  // conversation's desk as ai and its number, so the person sees where their next words
  // go, and that desk alone shows its tab, whichever shows now, as a turn nobody typed,
  // a job's end, begins one too; none while its desk's project is closed.
  template <class Host> void begin(Host &host, std::size_t number) const {
    const Chat *const chat = _chats.find(number);
    if (!chat || !takes(host.commands(), begin_usage))
      return;
    const std::string &desk = chat->where.desk;
    if (desk.empty() || host.view(desk))
      host.commands().send(std::format(
          "{}: {} {} {}{} \"\"", desk, begin_usage, ai_word, conversation_mark, number));
  }

  // Whether a terminal of a view the start view hosts holds the conversation's tab, as its
  // chats param names it: a tab the person let go stays gone, though the desk's next ai
  // goes on in the conversation.
  template <class Host> static bool in_tab(Host &host, std::size_t number) {
    const std::string held = std::to_string(number);
    const auto names = [&](const VP::Param &param) {
      if (VP::short_name(param.key) != chats_param)
        return false;
      const std::vector<std::string> chats = split_names(param.value);
      return std::ranges::find(chats, held) != chats.end();
    };
    const VP::View *const start = host.view("");
    return start && std::ranges::any_of(start->children, [&](const VP::Child &child) {
             const VP::View *const view = host.view(child.name);
             return view && std::ranges::any_of(view->nodes, [&](const VP::Node &node) {
                      return std::ranges::any_of(node.params, names);
                    });
           });
  }

  // Whether a terminal in a window takes the usage, as type begin.
  static bool takes(VP::CommandPort &commands, std::string_view usage) {
    const std::vector<VP::Usage> usages = commands.usages();
    return std::ranges::any_of(
        usages, [&](const VP::Usage &each) { return each.usage.starts_with(usage); });
  }

  // The conversation as it is asked in or answered, a turn more once an answer ended.
  void remember(VP::FilePort &files, const Chat &chat, bool turned) const {
    _held.remember(files,
                   {.number = chat.number, .session = chat.session, .words = chat.asked},
                   turned);
  }

  // ai #<n>: the conversation numbered so, one the card lists or, where none is held, a
  // new one, held from now as ai /new holds one, which the desk goes on in from now, and
  // the words after the number are asked in; its log shows again under the answer, as
  // the next look prints it, where none of it showed since this run began. One that began
  // in another desk stays there, and the line is refused, naming the one that goes there
  // and the one that brings it here.
  // Alone, it answers as ai alone does, so an empty line in a conversation's tab, which
  // sends it, shows the card, as the same line typed elsewhere does.
  void
  go_to(VP::Call &call, std::size_t number, std::span<const std::string_view> words) {
    if (number == 0)
      throw std::runtime_error("conversations count from #1; `ai` lists them");
    const std::string desk = desk_of(call);
    const std::optional<Conversation> found = _held.find(call.files(), number);
    const std::optional<Away> away =
        _retyped == number ? std::nullopt : elsewhere(call, number, found, desk);
    if (words.size() == 1 &&
        words[0].substr(words[0].starts_with(own_mark) ? 1 : 0) == here_word)
      return bring_here(call, number, found, away);
    if (away)
      throw std::runtime_error(
          std::format("#{} is {}; `{}` goes there, `{} {}{} {}{}` brings it here",
                      number,
                      away->about,
                      away->line,
                      ai_word,
                      conversation_mark,
                      number,
                      own_mark,
                      here_word));
    // A number none holds starts one only alone: with words after it, as #12 fails on
    // main typed in a conversation's tab, it is their first word, which would be asked
    // in a conversation made for it, without what they were about (F-405).
    if (!found && !words.empty())
      throw std::runtime_error(
          std::format("no conversation is #{}: `ai #{}` alone starts it, and words that "
                      "begin with a # take a word before them",
                      number,
                      number));
    Chat &chat = go_on(call,
                       number,
                       found ? found->session : std::string(),
                       _retyped == number ? std::optional<std::string>() : desk);
    if (!found)
      remember(call.files(), chat, false);
    if (!words.empty())
      return act(call, words, number);
    if (found)
      return card(call);
    begin(call, number);
    call.reply(std::format("started #{}; `ai <words>` asks in it", number));
  }

  // The desk a conversation is in, where that is not the one asked from, as a row says
  // what it is about, and the line that goes there: view switch, or view load of a
  // project that closed, which brings its desk and its tab back with it. None for one of
  // this desk; for one no run kept the desk of; and for one whose project is gone,
  // renamed or never kept, as nothing brings that desk back: it goes on in the desk it is
  // opened in, and stays there from then.
  struct Away {
    std::string about; // as about life
    std::string line;
    std::string desk;
    bool open = true; // whether that desk's view is hosted, so its terminals are there
  };

  std::optional<Away> elsewhere(VP::Call &call,
                                std::size_t number,
                                const std::optional<Conversation> &found,
                                std::string_view here) const {
    const Chat *const held = _chats.find(number);
    const std::optional<Where> where = held    ? std::optional(held->where)
                                       : found ? _held.where(call.files(), number)
                                               : std::nullopt;
    if (!where)
      return std::nullopt;
    const std::string desk = desk_of(call, where->desk);
    if (desk == here)
      return std::nullopt;
    if (desk.empty())
      return Away{.about = "the start view's", .line = "view switch"};
    if (call.view(desk))
      return Away{.about = std::format("about {}", desk),
                  .line = std::format("view switch {}", desk),
                  .desk = desk};
    if (!loads(*where))
      return std::nullopt;
    return Away{.about = std::format("about {}, which is closed", desk),
                .line = load_line(*where),
                .desk = desk,
                .open = false};
  }

  // ai #<n> /here: a conversation of another desk belongs to this one from now, as the
  // person says so, and its next turn acts here, in this folder. Its tab comes with its
  // rows, where a terminal of its desk showed them in this run; else its log shows again.
  // Not while claude answers in it, as that turn's lines and rows are its desk's.
  void bring_here(VP::Call &call,
                  std::size_t number,
                  const std::optional<Conversation> &found,
                  const std::optional<Away> &away) {
    if (!found)
      throw std::runtime_error(
          std::format("no conversation #{} is held here; `ai` lists them", number));
    if (!away) {
      begin(call, go_on(call, number, found->session, desk_of(call)).number);
      return call.reply(std::format("#{} is in this desk already", number));
    }
    if (const Chat *const chat = _chats.find(number); chat && chat->answering)
      throw std::runtime_error(std::format(
          "claude answers in #{}, {}; it can come here once that turn is done",
          number,
          away->about));
    refuse_remote(call.files(), number);
    const bool window = takes(call.commands(), begin_usage);
    const bool comes =
        away->open && _chats.showed(window ? away->desk : std::string(), number);
    Chat &chat = go_on(call, number, found->session, desk_of(call));
    chat.replay = comes ? 0 : chat.said.rows().size();
    chat.welcome = window && !comes && chat.said.rows().empty();
    chat.where.folder =
        std::filesystem::path(call.resolved(".")).lexically_normal().string();
    chat.where.view = view_about(call);
    _held.keep_where(call.files(), number, chat.where);
    begin(call, number);
    call.reply(std::format(
        "brought #{} into this desk, where it stays; it was {}", number, away->about));
  }

  // Whether the manifest of a conversation's closed project is still there to load.
  static bool loads(const Where &where) {
    std::error_code none;
    return std::filesystem::is_regular_file(where.manifest, none);
  }

  // The line that brings a closed project back from any prompt: by its name where it is
  // among the projects, else by its folder.
  static std::string load_line(const Where &where) {
    const std::filesystem::path folder =
        std::filesystem::path(where.manifest).parent_path();
    const bool listed = std::ranges::find(folder, projects_folder) != folder.end() &&
                        folder.filename() == where.desk;
    return std::format("view load {}", listed ? where.desk : VP::quoted(folder.string()));
  }

  // The conversation the desk goes on in from now, held in this run with its log read,
  // which shows again where none of its rows showed in this run, as the next look prints
  // it: so a terminal made anew holds what it said. Where no terminal in a window shows a
  // desk, as on the CLI, every desk's rows show in one. A turn it answers still acts
  // where it was asked. With no desk, held where it is, as what was typed meanwhile is
  // asked, or, held anew, as a run before kept it; held anew, its paths count from where
  // they did then. One held first, or coming from a desk that is gone, belongs to this
  // desk from now, which its file keeps.
  template <class Host>
  Chat &go_on(Host &host,
              std::size_t number,
              std::string session,
              const std::optional<std::string> &desk) {
    VP::FilePort &files = host.files();
    Chat *chat = _chats.find(number);
    if (!chat) {
      chat = &_chats.hold(number);
      chat->session = std::move(session);
      chat->said.hold(true, _held.log(files, number));
      if (std::optional<Where> kept = _held.where(files, number))
        chat->where = std::move(*kept);
      else if (desk) // the start view's desk is kept too, which an empty one names
        _held.keep_where(files, number, chat->where);
    }
    if (!desk)
      return *chat;
    Where where = chat->where;
    if (desk_of(host, where.desk) != *desk)
      where.view = *desk;
    where.desk = *desk;
    const VP::View *const view = desk->empty() ? nullptr : host.view(*desk);
    where.manifest =
        view ? std::filesystem::absolute(view->file).string() : std::string();
    if (where != std::exchange(chat->where, where))
      _held.keep_where(files, number, where);
    chat->came = true;
    const bool window = takes(host.commands(), begin_usage);
    if (!_chats.showed(window ? *desk : std::string(), number)) {
      chat->replay = chat->said.rows().size();
      chat->welcome = window && chat->said.rows().empty();
    }
    _chats.go_on(*desk, number);
    _held.keep_currents(files, _chats.currents());
    return *chat;
  }

  // The first look of a run that counts its frames on from another, as quit restart's, a
  // view loaded again or a swap of this part's module, goes on in the conversations each
  // desk went on in and shows their logs, as a terminal made anew holds none of them,
  // then the logs of those a turn taken up answers in; a run started anew starts with
  // none, as it opens none of the files the last one had open. The desk shown begins its
  // next line in its conversation while a tab of it is there, and makes none anew.
  void resume(VP::Cook &frame) {
    if (std::exchange(_resumed, true) || frame.index() == 0 ||
        !_chats.currents().empty() || _other)
      return;
    const std::string shown = desk_of(frame, frame.commands().current());
    for (const auto &[kept, number] : _held.currents(frame.files())) {
      const std::optional<Conversation> found = _held.find(frame.files(), number);
      if (!found)
        continue;
      const std::string desk = desk_of(frame, kept);
      Chat &chat = go_on(frame, number, found->session, desk);
      chat.replay = 0; // shown here, before the row saying where it went on
      for (const std::string &line : chat.said.rows())
        chat.said.show(line);
      chat.said.show({});
      chat.said.show(
          std::format("{}back in #{}; `ai <words>` goes on in it", step_mark, number));
      if (desk == shown && in_tab(frame, number))
        begin(frame, number);
    }
    const bool window = takes(frame.commands(), begin_usage);
    for (Chat *const chat : _chats.all())
      if (!_chats.showed(window ? chat->where.desk : std::string(), chat->number))
        chat->replay = chat->said.rows().size();
  }

  // ai /remove: each conversation numbered or held in a range, as 1-20, but one claude
  // answers in, with its log; a desk that went on in one goes on in none, so its next ai
  // starts a new one. Nor one a job of its still runs for: a job names its conversation
  // by number, which the next new one may take, and its end would ask there what it was
  // to ask then, as if the person typed it (F-406).
  void remove(VP::Call &call, std::span<const std::string_view> words) {
    const std::vector<std::size_t> numbers = _held.numbers(call.files(), words);
    for (const std::size_t number : numbers)
      refuse_remote(call.files(), number);
    for (const std::size_t number : numbers)
      if (const Chat *const chat = _chats.find(number); chat && chat->answering)
        throw std::runtime_error(std::format(
            "claude still answers \"{}\" in #{}; `ai #{} /stop` ends it first",
            chat->asked,
            number,
            number));
    for (const Job &job : jobs_in(call.files(), _mailbox.parent_path() / jobs_folder))
      if (runs(job, seconds_now()) &&
          std::ranges::find(numbers, job.chat) != numbers.end())
        throw std::runtime_error(std::format(
            "job {} of #{} still runs, and asks there once it ends; `ai /jobs "
            "stop {}` stops it first",
            job.number,
            job.chat,
            job.number));
    for (const std::size_t number : numbers)
      _chats.drop(number);
    _held.drop(call.files(), numbers);
    _held.keep_currents(call.files(), _chats.currents());
    if (takes(call.commands(), end_usage))
      for (const std::size_t number : numbers)
        call.commands().send(
            std::format("{} {} {}{}", end_usage, ai_word, conversation_mark, number));
    call.reply(std::format("removed {} with {}",
                           named(numbers),
                           numbers.size() == 1 ? "its log" : "their logs"));
  }

  // The log comes every frame, as each frame's lasts one frame; the mailbox only now and
  // then. A mailbox that cannot be written, as in a folder the person cannot write, warns
  // and is tried again, and ai refuses naming it, rather than the node stopping (A02).
  void cook(VP::Cook &frame) override {
    _seen.keep(frame.commands().log(), _own);
    if (const std::optional<std::string> text = std::exchange(_copy, std::nullopt))
      frame.input().copy(*text);
    const auto now = std::chrono::steady_clock::now();
    if (now - _looked < look_every)
      return;
    const auto counted =
        std::min<std::chrono::steady_clock::duration>(now - _looked, look_counts_most);
    _looked = now;
    try {
      look(frame, now, counted);
    } catch (const std::runtime_error &failure) {
      frame.log(VP::Level::warn, std::format("ai's mailbox: {}", failure.what()));
    }
  }

  // The dots are named again each beat while claude works, as a terminal made anew, by a
  // view loaded again or a swap of its module, shows none until told. The log ai #<n>
  // went back to prints here, as what a command prints is no node's, under its answer.
  void look(VP::Cook &frame,
            std::chrono::steady_clock::time_point now,
            std::chrono::steady_clock::duration counted) {
    _after_crash = frame.crashed_before();
    if (open(frame))
      waits(frame.commands());
    resume(frame);
    for (Chat *const chat : _chats.all()) {
      const std::size_t replay =
          std::min(std::exchange(chat->replay, 0), chat->said.rows().size());
      for (std::size_t at = 0; at < replay; ++at)
        chat->said.show(chat->said.rows()[at]);
      if (std::exchange(chat->welcome, false))
        for (const std::string_view row : welcome)
          chat->said.show(
              std::string(welcome_mark)
                  .append(std::vformat(row, std::make_format_args(chat->number))));
      if (!chat->answering && std::exchange(chat->came, false))
        ask_waiting(frame, *chat);
    }
    if (now - _beaten >= beat_every) {
      _beaten = now;
      beat(frame.files(), _mailbox, _since, seconds_now(), _process, _started);
      if (hold(frame.files(), seconds_now())) {
        frame.log(VP::Level::warn,
                  std::format("ai's conversations went to another run of this folder, "
                              "started {}, as both took them at once; ai here refuses "
                              "until that run ends",
                              clock_at(*_other)));
        waits(frame.commands());
      }
      if (std::ranges::any_of(_chats.all(), &Chat::works))
        waits(frame.commands());
      if (_asked_here && !_other &&
          (!_usage_asked || now - *_usage_asked >= usage_every) &&
          takes(frame.commands(), status_usage) && has_bridge()) {
        _usage_asked = now;
        frame.commands().send(std::format("{} {}{}", ai_word, own_mark, status_word));
      }
      if (!_status.empty() && takes(frame.commands(), status_usage))
        frame.commands().send(std::format("{} {}", status_usage, _status));
      // Once for each commit that came since, so a count that fails is not asked again.
      if (!_other && takes(frame.commands(), changed_usage) && has_bridge())
        if (std::string since = _held.commits_since(frame.files());
            !since.empty() && since != _commits_seen) {
          _commits_seen = std::move(since);
          frame.commands().send(
              std::format("{} {}diff {}", ai_word, own_mark, count_word));
        }
      for (const Chat *const chat : _chats.all()) {
        show_settings(frame.files(), frame.commands(), chat->number);
        show_name(frame.files(), frame.commands(), chat->number);
        show_count(frame.files(), frame.commands(), chat->number);
      }
      // Once a terminal takes names, each conversation held here names its tab, as a
      // run started anew goes on in none, and a desk brings back the tabs of several.
      if (!_named && takes(frame.commands(), name_usage)) {
        _named = true;
        for (const Conversation &each : _held.held(frame.files())) {
          show_name(frame.files(), frame.commands(), each.number);
          show_count(frame.files(), frame.commands(), each.number);
        }
      }
    }
    finish(frame.files());
    for (const std::string &name : frame.files().list(_inbox))
      take(frame, name);
    unheard(frame, counted);
    _chats.let_go([&](Chat &chat) { keep_said(frame.files(), chat); });
    for (Chat *const chat : _chats.all())
      keep_said(frame.files(), *chat);
  }

  // A turn whose bridge said nothing for a minute ends, so the next words are taken: one
  // never heard, as its errors go nowhere a person reads, and one heard, as its bridge
  // beats while it lives, so its quiet is a bridge that ended without its end. Its stop
  // goes to the bridge as ai /stop's does, so one only slow ends too, and no claude acts
  // on unseen beside the next turn's. An aside or a stopped turn goes so too, saying
  // nothing, as no answer waits on it (A03).
  void unheard(VP::Cook &frame, std::chrono::steady_clock::duration counted) {
    for (const auto &[turn, heard] : _chats.quiet(counted, heard_within)) {
      Chat *const chat = _chats.of_turn(turn);
      if (chat && chat->turn == turn && chat->answering)
        chat->said.print(
            heard
                ? std::string("claude's bridge has said nothing for a minute, so ai ends "
                              "the answer and takes the next words")
                : std::format("claude's bridge said nothing in a minute, so ai takes "
                              "the next words; {} {} ask {} {} shows why",
                              _program,
                              _bridge,
                              _mailbox.string(),
                              turn));
      frame.files().save((_mailbox / to_agent / stop_name(turn)).string(), "");
      ended(frame, turn);
    }
  }

  // The log of a conversation, saved as it grows, a look at a time.
  void keep_said(VP::FilePort &files, Chat &chat) {
    if (chat.said.unsaved()) {
      _held.keep_log(files, chat.number, chat.said.rows());
      chat.said.saved();
    }
  }

  // One turn at a time in a conversation, as two would write to one: words asked while it
  // answers go to it as typed, but while it asks the person, and Claude Code's own
  // commands, which wait. Another conversation answers beside it. The bridge runs apart,
  // as a turn takes minutes. Words refused where the desk goes on in none, as with no
  // bridge to start, leave no new conversation behind.
  void ask(VP::Call &call, const std::string &words) {
    _asked_here = true;
    const std::string view = view_about(call);
    const std::size_t going = _retyped > 0 ? _retyped : current(call);
    if (going == 0)
      refuse_missing_bridge(); // before a new conversation is made for the words
    else
      refuse_remote(call.files(), going);
    Chat &chat = go_on(call,
                       going > 0 ? going : _chats.next(_held.next(call.files())),
                       {},
                       _retyped > 0 ? std::optional<std::string>() : desk_of(call));
    const bool retyped = std::exchange(_retyped, 0) > 0;
    if (chat.answering && chat.question.empty() && !words.starts_with(own_mark))
      return pass_on(call, chat, words);
    // While it asks the person, words typed answer nothing, so the refusal names the
    // lines that do (A02).
    if (chat.answering && !chat.question.empty())
      throw std::runtime_error(std::format(
          "claude still answers \"{0}\" in #{1}, and asks to {2} first; `ai #{1} /yes` "
          "lets it, `ai #{1} /no` does not, `ai #{1} /stop` ends it",
          chat.asked,
          chat.number,
          chat.asking));
    if (chat.answering)
      throw std::runtime_error(
          std::format("claude still answers \"{}\" in #{}; `ai #{} /stop` ends it",
                      chat.asked,
                      chat.number,
                      chat.number));
    refuse_missing_bridge();
    if (!retyped) {
      chat.where.folder =
          std::filesystem::path(call.resolved(".")).lexically_normal().string();
      chat.where.view = view;
    }
    chat.turn = std::format("{}{}", turn_name, ++_turns);
    try {
      start(call, chat.turn, chat, words);
    } catch (const std::runtime_error &) {
      if (going == 0) { // the conversation made for the words goes with them
        _chats.drop(chat.number);
        _held.keep_currents(call.files(), _chats.currents());
      }
      throw;
    }
    _chats.started(chat.turn, chat.number);
    chat.answering = true;
    chat.used.clear();
    chat.asked =
        first_line(words) + (words.find('\n') == std::string::npos ? "" : " ...");
    remember(call.files(), chat, false);
    show_name(call.files(), call.commands(), chat.number); // its first words name it
    if (!retyped)
      _held.keep_where(call.files(), chat.number, chat.where);
    begin(call, chat.number);
    waits(call.commands());
    if (!retyped)
      record_asked(chat, words);
    const bool fresh = chat.session.empty() && // a fork holds what its parent held
                       _held.setting(call.files(), chat.number, fork_setting).empty();
    receipt(call,
            chat,
            std::format("{}asked claude in #{} at {}{}",
                        step_mark,
                        chat.number,
                        clock_now(),
                        fresh ? ", a new conversation" : ""));
  }

  // Words typed while claude answers, a file each, which the bridge hands Claude Code as
  // typed, for it to take in at its next step; the end asks what it took none of.
  void pass_on(VP::Call &call, Chat &chat, const std::string &words) {
    call.files().save((_mailbox / to_agent / typed_name(chat.turn, ++_typed)).string(),
                      words);
    record_asked(chat, words);
    receipt(call,
            chat,
            std::format(
                "{}claude takes it in at its next step in #{}", step_mark, chat.number));
  }

  // The words asked, in the log, as a line claude runs shows.
  static void record_asked(Chat &chat, const std::string &words) {
    chat.said.record({});
    for (std::string &row :
         rows_of_text(std::format("{}{} {}", ran_mark, ai_word, words)))
      chat.said.record(std::move(row));
  }

  // ai /usage and ai /context, while claude answers or not: a Claude Code of their own
  // runs beside the answer, on a copy of the conversation the desk goes on in, which it
  // keeps nowhere, so neither waits on the answer nor writes into its conversation, and
  // its end ends no turn; what it says prints in that conversation, or in none.
  void aside(VP::Call &call, const std::string &words) {
    refuse_missing_bridge();
    Chat *const chat = _chats.find(current(call));
    const std::string turn = std::format("{}{}", aside_name, ++_asides);
    start(call, turn, chat ? *chat : Chat(0), words);
    _chats.started(turn, chat ? chat->number : 0);
    const std::string text =
        std::format("{}asked claude code for {} at {}", step_mark, words, clock_now());
    if (chat)
      chat->said.record(text);
    call.reply(text);
  }

  // ai /status: the plan's use, fetched apart as a turn's end fetches it, for the right
  // of each terminal's line, as the part sends it at the first beat and every few minutes
  // after, so the terminals show it before any turn ends; only where a terminal in a
  // window shows it, so a script's or a test's run starts no claude.
  void fetch_usage(VP::Call &call) {
    _usage_asked = std::chrono::steady_clock::now();
    if (!takes(call.commands(), status_usage)) {
      call.reply("no terminal in a window shows the plan's use; `ai /usage` prints it");
      return;
    }
    refuse_missing_bridge();
    try {
      call.processes().start(
          _program, std::vector<std::string>{_bridge, "usage", _mailbox.string()});
    } catch (const std::runtime_error &failure) {
      throw std::runtime_error(
          std::format("{}; `{} program <name>` names another", failure.what(), _set));
    }
    call.reply("asked claude code for the plan's use, which shows at the right of each "
               "terminal's line");
  }

  bool has_bridge() const {
    std::error_code none;
    return std::filesystem::is_regular_file(_bridge, none);
  }

  // The bridge's own errors go nowhere a person reads, so a path to nothing is refused
  // here, naming it, rather than leaving the answer waiting (A02). Not at load, so a copy
  // of the cli without the plugin still runs.
  void refuse_missing_bridge() const {
    if (!has_bridge())
      throw std::runtime_error(std::format(
          "bridge {} names no file; `{} bridge <path>` names one", _bridge, _set));
  }

  // The bridge, on a turn written into the mailbox for it, which its verb reads.
  void start(VP::Call &call,
             const std::string &turn,
             const Chat &chat,
             const std::string &words,
             std::string_view verb = "ask") {
    const std::string file = (_mailbox / to_agent / (turn + ".turn")).string();
    call.files().save(file, turn_text(call, chat, words));
    try {
      call.processes().start(
          _program,
          std::vector<std::string>{_bridge, std::string(verb), _mailbox.string(), turn});
    } catch (const std::runtime_error &failure) {
      call.files().remove(file);
      throw std::runtime_error(
          std::format("{}; `{} program <name>` names another", failure.what(), _set));
    }
  }

  // What the bridge reads: a field a line; the log's newest lines, as the terminal showed
  // them, after a line counting them, as a log line may hold breaks; the commands, and
  // what the person points at, alike; then the words to the end, as a line typed in the
  // field may hold breaks too.
  std::string
  turn_text(VP::Call &call, const Chat &chat, const std::string &words) const {
    const std::string log = _seen.newest(log_given);
    // Every command as help lists them, so Claude finds a line without asking for it;
    // none where no part answers help.
    std::string help;
    const std::vector<VP::Usage> usages = call.commands().usages();
    if (std::ranges::find(usages, help_usage, &VP::Usage::usage) != usages.end())
      help = call.commands().send(help_word);
    // A refusal, as of a view the graph does not show, is handed over in place of the
    // answer, so the question still goes and claude reads why.
    std::string selected;
    for (const std::string_view word : pointed_at)
      if (std::ranges::find(usages, word, &VP::Usage::usage) != usages.end()) {
        try {
          selected.append(
              call.commands().send(std::format("{}: {}", view_about(call), word)));
        } catch (const std::runtime_error &refused) {
          selected.append(std::format("{}: {}", word, refused.what()));
        }
        if (!selected.ends_with('\n'))
          selected.append("\n");
      }
    const auto [model, effort] = settings(call.files(), chat.number);
    // The session a fork starts from, only until it has its own.
    const std::string fork = chat.session.empty() && chat.number != 0
                                 ? _held.setting(call.files(), chat.number, fork_setting)
                                 : std::string();
    return std::format(
        "session {}\nfork {}\nchat {}\nmode {}\neffort {}\nmodel {}\ntools "
        "{}\nstart {}\nfolder {}\nview {}\nlog {}\n{}help {}\n{}selected "
        "{}\n{}words\n{}",
        chat.session,
        fork,
        chat.number,
        mode_of(call.files(), chat.number),
        effort,
        model,
        _tools,
        std::filesystem::current_path().string(),
        chat.where.folder,
        call.view().file.string(),
        std::ranges::count(log, '\n'),
        log,
        std::ranges::count(help, '\n'),
        help,
        std::ranges::count(selected, '\n'),
        selected,
        words);
  }

  // ai /copy: the newest answer of the conversation, the one named or the one the view
  // goes on in, as its log holds it: the code it holds last between fences, as that is
  // what a person pastes, else its words whole. The next frame copies it, as a call
  // reaches no clipboard (V05).
  void copy_answer(VP::Call &call, std::size_t only) {
    const std::size_t number = only > 0 ? only : current(call);
    const Chat *const chat = _chats.find(number);
    if (!chat)
      throw std::runtime_error("no conversation goes on here; `ai <words>` starts one");
    const std::vector<std::string_view> answer = answer_rows(chat->said.rows());
    const std::span<const std::string_view> code = last_code(answer);
    const std::span<const std::string_view> rows = code.empty() ? answer : code;
    if (rows.empty())
      throw std::runtime_error(std::format(
          "claude has answered no words in #{} to copy yet; `ai #{} <words>` asks in it",
          number,
          number));
    _copy = VP::joined(rows, "\n");
    begin(call, number);
    call.reply(std::format("copied {} of #{}'s newest answer, {} row{}",
                           code.empty() ? "the words" : "the code last",
                           number,
                           rows.size(),
                           rows.size() == 1 ? "" : "s"));
  }

  // ai /diff: what the newest turn of the conversation, the one named or the one the view
  // goes on in, changed of the files, as the bridge kept it once that turn ended, opened
  // as a file, as the changes part opens the working tree's diff.
  void show_changes(VP::Call &call, std::size_t only) {
    const std::size_t number = only > 0 ? only : current(call);
    if (number == 0)
      throw std::runtime_error("no conversation goes on here; `ai <words>` starts one");
    const std::optional<std::string> file =
        _held.file_of(call.files(), number, diff_extension);
    if (!file)
      throw std::runtime_error(
          std::format("#{} holds no changes to show: none of its turns changed files "
                      "in a git repository, each was taken back, or git pruned the "
                      "snapshot of the newest left",
                      number));
    call.commands().send(std::format("open {}", VP::quoted(*file)));
    call.reply(
        std::format("opened what #{}'s newest turn that changed files changed", number));
  }

  // The files the conversation named, or gone on in, changed so far, with its number;
  // refused for one that changed none, or whose turns the bridge has not counted yet.
  std::pair<std::size_t, std::vector<Changed>> changed_by(VP::Call &call,
                                                          std::size_t only) const {
    const std::size_t number = only > 0 ? only : current(call);
    if (number == 0)
      throw std::runtime_error("no conversation goes on here; `ai <words>` starts one");
    std::vector<Changed> files = _held.changed(call.files(), number);
    if (files.empty())
      throw std::runtime_error(std::format(
          "#{} holds no changes to list: none of its turns changed files in a git "
          "repository, each was taken back, or they are not counted yet, as the next "
          "answer of any conversation counts them",
          number));
    return {number, std::move(files)};
  }

  // ai /diff count: the bridge counts the lines of every conversation anew, apart, and
  // hands the part word once it did; as the part sends it itself once a commit came.
  void count_anew(VP::Call &call) {
    refuse_missing_bridge();
    try {
      call.processes().start(
          _program, std::vector<std::string>{_bridge, "count", _mailbox.string()});
    } catch (const std::runtime_error &failure) {
      throw std::runtime_error(
          std::format("{}; `{} program <name>` names another", failure.what(), _set));
    }
    call.reply("counting the lines each conversation changed that are not committed yet");
  }

  // ai /diff all: every file the conversation's turns changed that is not committed yet,
  // the lines added to and removed from each before it, most first; as a menu where a
  // window has one, whose press shows the file, those changed least left to the file that
  // lists them all, as a menu scrolls none; else a row each.
  void list_changes(VP::Call &call, std::size_t only) {
    auto [number, files] = changed_by(call, only);
    std::erase_if(files, [](const Changed &file) { return file.committed; });
    if (files.empty()) {
      call.reply(std::format("every line #{} changed is committed", number));
      return;
    }
    const bool menu = takes(call.commands(), menu_usage);
    const std::span<const Changed> listed = std::span(files).first(
        menu ? std::min(files.size(), changed_most) : files.size());
    std::size_t added_wide = 0;
    std::size_t removed_wide = 0;
    for (const Changed &file : listed) {
      added_wide = std::max(added_wide, std::to_string(file.added).size());
      removed_wide = std::max(removed_wide, std::to_string(file.removed).size());
    }
    std::string line = std::format(
        "{} {} for {}{}", menu_usage, changed_section, conversation_mark, number);
    std::string rows;
    for (const Changed &file : listed) {
      const std::string row = std::format("{:>{}} {:>{}} {}",
                                          std::format("+{}", file.added),
                                          added_wide + 1,
                                          std::format("-{}", file.removed),
                                          removed_wide + 1,
                                          file.path);
      line.append(" ").append(VP::quoted(row));
      rows.append(row).append("\n");
    }
    const Changed whole = whole_of(files);
    const std::string said = std::format("#{} changed {} file{}, +{} -{} not committed",
                                         number,
                                         files.size(),
                                         files.size() == 1 ? "" : "s",
                                         whole.added,
                                         whole.removed);
    if (!menu)
      return call.reply(rows + said);
    call.commands().send(line);
    call.reply(listed.size() == files.size()
                   ? said
                   : std::format(
                         "{}; the {} changed most listed, all in `open {}`",
                         said,
                         listed.size(),
                         VP::quoted(_held.file_of(call.files(), number, changes_extension)
                                        .value_or(std::string()))));
  }

  // ai /diff <file>: a file the conversation changed, opened in the editor, the rows it
  // wrote that still stand on a ground of their own once the bridge, apart, found them.
  void show_changed(VP::Call &call,
                    std::span<const std::string_view> words,
                    std::size_t only) {
    const auto [number, files] = changed_by(call, only);
    const std::string path =
        std::filesystem::path(call.resolved(VP::unquoted(VP::joined(words, " "))))
            .lexically_normal()
            .string();
    const auto found = std::ranges::find(files, path, &Changed::path);
    if (found == files.end())
      throw std::runtime_error(
          std::format("#{} changed no file {}; `ai #{} /diff all` lists those it did",
                      number,
                      path,
                      number));
    if (std::error_code none; !std::filesystem::is_regular_file(path, none))
      throw std::runtime_error(
          std::format("{} is gone since #{} changed it", path, number));
    refuse_missing_bridge();
    call.commands().send(std::format("open {}", VP::quoted(path)));
    try {
      call.processes().start(
          _program,
          std::vector<std::string>{
              _bridge, "standing", _mailbox.string(), std::to_string(number), path});
    } catch (const std::runtime_error &failure) {
      throw std::runtime_error(
          std::format("{}; `{} program <name>` names another", failure.what(), _set));
    }
    call.reply(
        found->committed
            ? std::format("opened {}, committed since #{} changed it", path, number)
            : std::format("opened {}, +{} -{} in #{}",
                          path,
                          found->added,
                          found->removed,
                          number));
  }

  // ai /revert: the bridge takes back the changes of the conversation's newest turn not
  // taken back yet, merged out of what changed beside its lines since, and says how it
  // went in the conversation, as an aside does; not while it answers, as that turn may
  // change more.
  void take_back(VP::Call &call, std::size_t only) {
    const std::size_t number = only > 0 ? only : current(call);
    if (number == 0)
      throw std::runtime_error("no conversation goes on here; `ai <words>` starts one");
    if (const Chat *const chat = _chats.find(number); chat && chat->answering)
      throw std::runtime_error(std::format(
          "claude answers in #{}; `ai #{} /stop` ends it first", number, number));
    refuse_remote(call.files(), number);
    refuse_missing_bridge();
    const std::string turn = std::format("{}{}", aside_name, ++_asides);
    try {
      call.processes().start(
          _program,
          std::vector<std::string>{
              _bridge, "revert", _mailbox.string(), turn, std::to_string(number)});
    } catch (const std::runtime_error &failure) {
      throw std::runtime_error(
          std::format("{}; `{} program <name>` names another", failure.what(), _set));
    }
    _chats.started(turn, number);
    call.reply(std::format(
        "{}asked to take back #{}'s newest turn that changed files", step_mark, number));
  }

  // ai /remote: the conversation goes on in a Claude Code of its own in the background,
  // with Remote Control, which the Claude app reaches while this run ends or not; its
  // bridge says here once it is up, with its link, or why not. It works where the prompt
  // is now, as a turn asked now would, so a cd before it moves it. Not while claude
  // answers in it, nor before it holds a session to go on in.
  void go_remote(VP::Call &call, std::size_t only) {
    const std::size_t number = only > 0 ? only : current(call);
    Chat *const chat = _chats.find(number);
    if (!chat || chat->session.empty())
      throw std::runtime_error(
          number == 0 ? std::string("no conversation goes on here; ai /remote takes "
                                    "one claude answered in")
                      : std::format("claude holds nothing of #{} yet; `ai #{} "
                                    "<words>` asks in it first",
                                    number,
                                    number));
    if (chat->answering)
      throw std::runtime_error(std::format(
          "claude answers in #{}; `ai #{} /stop` ends it first", number, number));
    refuse_remote(call.files(), number);
    refuse_missing_bridge();
    const std::string turn = std::format("{}{}-{}", aside_name, remote_word, ++_asides);
    chat->where.folder =
        std::filesystem::path(call.resolved(".")).lexically_normal().string();
    _held.keep_where(call.files(), number, chat->where);
    start(call, turn, *chat, {}, remote_word);
    _chats.started(turn, number);
    receipt(
        call,
        *chat,
        std::format("{}asked claude code to go on with #{} remotely; it says here once "
                    "it is up",
                    step_mark,
                    number));
  }

  // ai /back: the bridge ends the conversation's remote Claude Code and keeps what it did
  // as one turn, saying so in it, then the conversation takes turns here again.
  void come_back(VP::Call &call, std::size_t only) {
    const std::size_t number = only > 0 ? only : current(call);
    if (number == 0)
      throw std::runtime_error(
          "no conversation goes on here; ai /back takes one that goes on remotely");
    if (moves(number))
      throw std::runtime_error(std::format(
          "#{} goes remote or comes back now; it says here once it did", number));
    if (!_held.file_of(call.files(), number, remote_extension))
      throw std::runtime_error(
          std::format("#{} goes on here, not remotely; `ai #{} /remote` takes it there",
                      number,
                      number));
    refuse_missing_bridge();
    const std::string turn = std::format("{}{}-{}", aside_name, back_word, ++_asides);
    try {
      call.processes().start(_program,
                             std::vector<std::string>{_bridge,
                                                      std::string(back_word),
                                                      _mailbox.string(),
                                                      turn,
                                                      std::to_string(number)});
    } catch (const std::runtime_error &failure) {
      throw std::runtime_error(
          std::format("{}; `{} program <name>` names another", failure.what(), _set));
    }
    _chats.started(turn, number);
    call.reply(std::format(
        "{}asked claude code to bring #{} back from remote", step_mark, number));
  }

  // Whether a conversation goes remote or comes back now.
  bool moves(std::size_t number) const {
    return _chats.flies(number, std::format("{}{}", aside_name, remote_word)) ||
           _chats.flies(number, std::format("{}{}", aside_name, back_word));
  }

  // Whether it takes no turn here, as refuse_remote says.
  bool away(VP::FilePort &files, std::size_t number) const {
    return moves(number) || _held.file_of(files, number, remote_extension);
  }

  // A conversation that goes on remotely, or goes there or comes back now, takes no
  // turn here, nor goes, as two Claude Codes writing one conversation lose what each
  // wrote, and a remote one left behind would run on with none to bring it back.
  void refuse_remote(VP::FilePort &files, std::size_t number) const {
    if (moves(number))
      throw std::runtime_error(std::format(
          "#{} goes remote or comes back now; it says here once it did", number));
    if (const std::optional<std::string> record =
            _held.file_of(files, number, remote_extension))
      throw std::runtime_error(
          std::format("#{} {}; `ai #{} /back` brings it here, with what it did there",
                      number,
                      remote_said(files.read(*record)),
                      number));
  }

  // Where a conversation goes on remotely and since when, as its record holds them.
  static std::string remote_said(std::string_view record) {
    const auto value = [record](std::string_view key) {
      for (const std::string &row : rows_of_text(record))
        if (row.starts_with(key) && row.size() > key.size() && row[key.size()] == ' ')
          return row.substr(key.size() + 1);
      return std::string();
    };
    const std::optional<std::int64_t> since = number_of<std::int64_t>(value("since"));
    return std::format("goes on remotely{}, as {} in the claude app, or at {}",
                       since ? std::format(" since {}", clock_at(*since)) : "",
                       value("name"),
                       value("link"));
  }

  // ai /jobs: the jobs claude started, a row each; with a number, the job's log in the
  // editor; after stop, its runner asked to stop it, which says so in its conversation
  // once it did.
  void jobs(VP::Call &call, std::span<const std::string_view> words) {
    const std::filesystem::path folder = _mailbox.parent_path() / jobs_folder;
    const std::vector<Job> all = jobs_in(call.files(), folder);
    if (words.empty()) {
      for (const Job &job : all)
        call.reply(job_row(job, seconds_now()));
      call.reply(all.empty() ? "no jobs: claude starts one for a command longer than a "
                               "turn should wait, as check.py full"
                             : "`ai /jobs <n>` opens a job's log, `ai /jobs stop <n>` "
                               "stops one that runs");
      return;
    }
    const std::size_t number = number_named(words.back()).value_or(0);
    const auto job = std::ranges::find(all, number, &Job::number);
    if (job == all.end())
      throw std::runtime_error(std::format("no job {}; `ai /jobs` lists them", number));
    if (words.size() == 1) {
      call.commands().send(std::format(
          "open {}", VP::quoted((folder / std::format("{}.log", number)).string())));
      call.reply(std::format("opened job {}'s log", number));
      return;
    }
    if (!job->how.empty())
      throw std::runtime_error(std::format("job {} {} already", number, job->how));
    call.files().save((folder / std::format("{}.stop", number)).string(), "");
    call.reply(std::format("{}asked job {} to stop; its conversation says so once it did",
                           step_mark,
                           number));
  }

  // ai /end: the terminals' tab of the conversation, one named, as ai #3 /end does, or
  // the one the desk goes on in, goes, as its close sends. The conversation is kept, as
  // stop keeps it.
  void end(VP::Call &call, std::size_t only) {
    const std::size_t number = only > 0 ? only : current(call);
    if (number == 0)
      throw std::runtime_error("no conversation goes on here; ai /end takes one's tab");
    if (!takes(call.commands(), end_usage))
      throw std::runtime_error(
          "no terminal here holds conversations' tabs; ai /end takes one in a window");
    call.reply(call.commands().send(
        std::format("{} {} {}{}", end_usage, ai_word, conversation_mark, number)));
  }

  // The bridge ends Claude's run when it reads the stop; what it said by then still
  // prints, and the conversation keeps the answer cut short. One named, as ai #3 /stop
  // names it, alone, as its tab's menu sends it.
  void stop(VP::Call &call, std::size_t only) {
    Chat *const chat = _chats.pick(desk_of(call), answers, "stop", "answer", only);
    if (!chat)
      throw std::runtime_error(
          only > 0 ? std::format("claude answers nothing in #{} now", only)
                   : std::string("claude answers nothing now; ai <words> asks it"));
    call.files().save((_mailbox / to_agent / stop_name(chat->turn)).string(), "");
    for (const std::filesystem::path &file :
         typed_files(call.files(), _mailbox, chat->turn))
      remove_untaken(call.files(), file); // what was typed meanwhile stops with it
    chat->answering = false;
    chat->question.clear();
    waits(call.commands());
    receipt(call,
            *chat,
            std::format("{}stopped claude's answer to \"{}\" in #{}",
                        step_mark,
                        chat->asked,
                        chat->number));
  }

  // ai /model, ai /effort and ai /mode: a turn of Claude Code forgets each as it ends, so
  // the conversation the line goes on in keeps it for every turn after, each
  // conversation its own, as each has a tab, which shows them beside the plan's use;
  // default gives it this node's param again, which a new one takes. With none going
  // on, the refusal names the param's line. A mode is the person's to set, as the
  // node's param is: a turn's run tool refuses every ai line, so claude sets none
  // (A00).
  void keep_setting(VP::Call &call,
                    std::string_view key,
                    std::string_view value,
                    std::size_t only) {
    if (key == "mode" && !mode_named(value).empty())
      value = mode_named(value); // as Claude Code spells it, as acceptEdits
    if (const std::string refusal = key == "effort" ? effort_refused(value)
                                    : key == "mode" ? mode_refused(value)
                                                    : std::string();
        !refusal.empty())
      throw std::runtime_error(refusal);
    const std::size_t number = only != 0 ? only : current(call);
    if (number == 0)
      throw std::runtime_error(std::format(
          "no conversation goes on here to keep its {}; `ai #<n> /{} {}` sets one's, and "
          "`{} {} {}` the one a new conversation takes",
          key,
          key,
          value,
          _set,
          key,
          value));
    _held.keep_setting(
        call.files(), number, key, value == left_default ? std::string_view() : value);
    show_settings(call.files(), call.commands(), number);
    begin(call, number);
    call.reply(std::format("#{} takes {} {} from its next turn{}",
                           number,
                           key,
                           value,
                           value == left_default ? ", as this node's param says" : ""));
  }

  // The model and the effort a conversation's turns take: its own, else this node's.
  std::pair<std::string, std::string> settings(VP::FilePort &files,
                                               std::size_t number) const {
    std::string model = _held.setting(files, number, "model");
    std::string effort = _held.setting(files, number, "effort");
    return {model.empty() ? _model : std::move(model),
            effort.empty() ? _effort : std::move(effort)};
  }

  // The permission mode a conversation's turns take: its own, as ai /mode kept it, else
  // this node's, which a new one takes.
  std::string mode_of(VP::FilePort &files, std::size_t number) const {
    std::string own = number != 0 ? _held.setting(files, number, "mode") : std::string();
    return own.empty() ? _mode : own;
  }

  // A conversation's model and effort, and before them its mode where it keeps one of
  // its own, before the plan's use at the right of the line in its tab, wherever a
  // terminal holds one: each as it answers there, default named by what Claude Code
  // takes for it, the model as Claude Code last named it, the effort as the
  // conversation's last turn that left it to Claude Code ran at, as default alone says
  // nothing of either; default only before Claude Code named it.
  void show_settings(VP::FilePort &files,
                     VP::CommandPort &commands,
                     std::size_t number) const {
    if (!takes(commands, status_usage))
      return;
    const auto [model, effort] = settings(files, number);
    const std::string ran =
        effort == left_default ? _held.setting(files, number, ran_effort) : std::string();
    const std::string mode = _held.setting(files, number, "mode");
    commands.send(
        std::format("{} {}{} {}model {} effort {}",
                    status_usage,
                    conversation_mark,
                    number,
                    mode.empty() ? "" : std::format("mode {} ", mode),
                    model == left_default && !_resolved.empty() ? _resolved : model,
                    ran.empty() ? effort : ran));
  }

  // A model as a person reads it: default names the model Claude Code takes for it, as
  // it named it as it last started, so which model answers is never unclear.
  std::string shown_model(std::string_view model) const {
    return model == left_default && !_resolved.empty()
               ? std::format("{}={}", model, _resolved)
               : std::string(model);
  }

  // ai /name: the conversation's own name, a word, which its tab reads after its number
  // and ai's list before its first words, so a row of tabs says what each is about; its
  // number stays what a line names it by. default gives it the first of the words that
  // began it again, which names one till ai /name does.
  void give_name(VP::Call &call, std::string_view value, std::size_t only) {
    const std::size_t number = only != 0 ? only : current(call);
    if (number == 0)
      throw std::runtime_error(
          "no conversation goes on here to name; `ai <words>` starts one");
    if (!is_name(value)) // default is one too
      throw std::runtime_error(std::format(
          "a name is a word of at most {} letters, digits and {}, as reddit-post, not {}",
          name_most,
          name_marks,
          value));
    _held.keep_setting(call.files(),
                       number,
                       name_setting,
                       value == left_default ? std::string_view() : value);
    show_name(call.files(), call.commands(), number);
    begin(call, number);
    const std::string now = name_of(call.files(), number);
    call.reply(
        value != left_default
            ? std::format("named #{} {}; `ai #{}` still goes to it", number, now, number)
        : now.empty() ? std::format("#{} has no name of its own any more", number)
                      : std::format("#{} is named by the words that began it again, {}",
                                    number,
                                    now));
  }

  // A conversation's name: its own, as ai /name kept it, else the first of the words
  // that began it; none before any.
  std::string name_of(VP::FilePort &files, std::size_t number) const {
    if (std::string own = _held.setting(files, number, name_setting); !own.empty())
      return own;
    const std::optional<Conversation> found = _held.find(files, number);
    return found ? name_from(found->words) : std::string();
  }

  // A conversation's name on its tab, wherever a terminal in a window holds one; with
  // none, the tab reads its line, as ai #3. Sent again each beat, as its settings are.
  void
  show_name(VP::FilePort &files, VP::CommandPort &commands, std::size_t number) const {
    if (!takes(commands, name_usage))
      return;
    const std::string name = name_of(files, number);
    commands.send(std::format("{} {}{}{}{}",
                              name_usage,
                              conversation_mark,
                              number,
                              name.empty() ? "" : " ",
                              name));
  }

  // The lines a conversation changed that no commit took yet, beside the tabs of a
  // terminal showing it, as the bridge counted them; sent again each beat, as its name
  // is, so a turn that ended or was taken back shows within one, with no claude there to
  // ask.
  void
  show_count(VP::FilePort &files, VP::CommandPort &commands, std::size_t number) const {
    if (!takes(commands, changed_usage))
      return;
    const Changed whole = whole_of(_held.changed(files, number));
    commands.send(std::format("{} {}{} {} {}",
                              changed_usage,
                              conversation_mark,
                              number,
                              whole.added,
                              whole.removed));
  }

  // A new conversation takes the next number now, so the line begun shows it, in a tab
  // of its own beside the one before, though that has no words yet; one that answers
  // goes on answering beside it. It is held from now, as one asked in is, so ai /remove
  // takes it and its log stays.
  void begin_new(VP::Call &call) {
    const std::size_t number = _chats.next(_held.next(call.files()));
    remember(call.files(), go_on(call, number, {}, desk_of(call)), false);
    show_name(call.files(), call.commands(), number); // none, whatever its number had
    show_count(call.files(), call.commands(), number);
    begin(call, number);
    call.reply(std::format("started #{}; `ai <words>` asks in it", number));
  }

  // ai /clear: claude forgets the conversation, the one named or the one the view goes on
  // in, as Claude Code's own /clear does, and its next turn starts a session anew, so one
  // tab takes one job after another and none pays for the context of those before. Its
  // number, its tab, its own name, its settings and what its turns changed stay, for ai
  // /diff and ai /revert, and its rows, under which one says claude knows them no more
  // and what still goes on with them. The words asked next name it where ai /name did
  // not. Not while claude answers in it or it goes on remotely, as either goes on in the
  // session; what a turn stopped before still sends is no turn's of it any more.
  void clear(VP::Call &call, std::size_t only) {
    const std::size_t number = only > 0 ? only : current(call);
    Chat *const chat = _chats.find(number);
    if (!chat)
      throw std::runtime_error(
          "no conversation goes on here to clear; `ai <words>` starts one");
    if (chat->answering)
      throw std::runtime_error(std::format(
          "claude answers in #{}; `ai #{} /stop` ends it first", number, number));
    refuse_remote(call.files(), number);
    const std::string session = // a fork not asked in yet holds what its parent held
        chat->session.empty() ? _held.setting(call.files(), number, fork_setting)
                              : std::exchange(chat->session, {});
    if (session.empty())
      throw std::runtime_error(std::format(
          "claude holds nothing of #{} yet, so there is nothing to clear; `ai #{} "
          "<words>` asks in it",
          number,
          number));
    chat->turn.clear();
    chat->asked.clear();
    _held.begin_anew(call.files(), number);
    _held.keep_setting(call.files(), number, fork_setting, {});
    show_name(call.files(), call.commands(), number);
    begin(call, number);
    receipt(call,
            *chat,
            std::format("{}{}{}{} at {}: claude forgot all above; `claude --resume {}` "
                        "goes on with it in a shell",
                        step_mark,
                        cleared_words,
                        conversation_mark,
                        number,
                        clock_now(),
                        session));
  }

  // ai /fork: a new conversation, held as ai /new holds one, whose first turn starts from
  // all the one it forks held till now, the one named or the one the desk goes on in,
  // as Claude Code's own fork of a session does, with that one's model, effort and mode.
  // Its log starts as that one's, with a row saying where it parted, so a tab in a window
  // shows what claude knows there; on the CLI those rows show above already. Neither
  // hears of the other after, so a side job fills no context but its own. One claude
  // answered no turn in holds nothing to fork, and one going on remotely is another
  // Claude Code's until ai /back.
  void fork(VP::Call &call, std::size_t only) {
    const std::size_t from = only > 0 ? only : current(call);
    const Chat *const parent = _chats.find(from);
    if (!parent)
      throw std::runtime_error(
          "no conversation goes on here to fork; `ai <words>` starts one");
    refuse_remote(call.files(), from);
    if (parent->session.empty())
      throw std::runtime_error(std::format(
          "claude holds nothing of #{} yet, so a fork of it would start empty; "
          "`ai #{} <words>` asks in it first, and `ai /new` starts an empty one",
          from,
          from));
    const std::string session = parent->session;
    const std::size_t number = _chats.next(_held.next(call.files()));
    std::vector<std::string> rows = rows_known(parent->said.rows());
    if (!rows.empty() && !rows.back().empty())
      rows.emplace_back();
    rows.push_back(std::format("{}forked from #{} at {}: claude holds all above here too",
                               step_mark,
                               from,
                               clock_now()));
    rows.emplace_back();
    _held.keep_log(call.files(), number, rows); // which go_on reads and shows
    Chat &chat = go_on(call, number, {}, desk_of(call));
    if (!takes(call.commands(), begin_usage))
      chat.replay = 0;
    remember(call.files(), chat, false);
    _held.keep_setting(call.files(), number, fork_setting, session);
    for (const std::string_view key : forked_settings)
      if (const std::string own = _held.setting(call.files(), from, key); !own.empty())
        _held.keep_setting(call.files(), number, key, own);
    show_settings(call.files(), call.commands(), number);
    show_name(call.files(), call.commands(), number);
    begin(call, number);
    call.reply(std::format("started #{} from #{}, holding all it held till now; `ai "
                           "<words>` asks in it",
                           number,
                           from));
  }

  // The words after no go to Claude, as what to do instead; Claude Code's yes takes none.
  void answer(VP::Call &call, Chat &chat, std::span<const std::string_view> words) {
    // The option as the bridge reads it, without the / act reads it alike after (F-332).
    const std::string_view head = words.front();
    const std::string_view option = head.substr(head.starts_with(own_mark) ? 1 : 0);
    const std::string rest = VP::joined(words.subspan(1), " ");
    call.files().save((_mailbox / to_agent / (chat.question + ".answer")).string(),
                      std::format("{}{}{}", option, rest.empty() ? "" : " ", rest));
    receipt(call,
            chat,
            std::format("{}{} claude to {} in #{}",
                        step_mark,
                        option == "yes" ? "allowed" : "did not allow",
                        chat.asking,
                        chat.number));
    chat.question.clear();
    chat.details.clear();
    waits(call.commands());
  }

  // The mailbox comes at the first cook or command, as a script's lines may run before
  // the first frame: the one a run before left turns in flight in, else a new one;
  // whether it came now, as a swap of this part's module starts anew, its dots in a
  // terminal waiting on an answer the old one held.
  template <class Host> bool open(Host &host) {
    if (!_mailbox.empty())
      return false;
    VP::FilePort &files = host.files();
    const std::filesystem::path all = std::filesystem::path(_home) / mailboxes;
    const std::optional<Holder::Left> left = Holder::take_left(files, all);
    _mailbox = left ? left->mailbox : all / random_name();
    _inbox = (_mailbox / to_vulpen).string();
    _since = seconds_now();
    _process = process_of(files, host.view(""));
    if (const VP::View *const start = host.view(""))
      _started = std::filesystem::absolute(start->file).lexically_normal().string();
    beat(files, _mailbox, _since, _since, _process, _started);
    clear_silent(files, _mailbox, _since);
    hold(files, _since);
    if (left) {
      _left = left->at;
      take_up(host, left->turns);
    }
    return true;
  }

  // The turns a run before left in flight, each back in its conversation with what that
  // held of it, its question too, and the counts new turns are named by, as the names
  // of those in flight stay theirs. One that answers is apart until its bridge says it
  // still works for it, which each is asked now: till then it shows no dots, and what
  // it asks to run waits, so no line of a claude that is gone runs. One whose
  // conversation is held no more stops.
  template <class Host> void take_up(Host &host, std::string_view turns) {
    VP::FilePort &files = host.files();
    Chat *chat = nullptr; // the one the last turn read answers in
    for (const std::string &row : rows_of_text(turns)) {
      const std::size_t blank = std::min(row.find(' '), row.size());
      const std::string_view key = std::string_view(row).substr(0, blank);
      const std::string value = row.substr(std::min(blank + 1, row.size()));
      if (key == "turns")
        _turns = number_of<std::uint64_t>(value).value_or(0);
      else if (key == "asides")
        _asides = number_of<std::uint64_t>(value).value_or(0);
      else if (key == "typed")
        _typed = number_of<std::size_t>(value).value_or(0);
      else if (key == "flies")
        chat = take_up_turn(host, value);
      else if (chat && key == "asked") {
        chat->asked = value;
        chat->answering = true;
        _chats.taken_up(chat->turn);
        files.save((_mailbox / to_agent / again_name(chat->turn)).string(), "");
        _asked_here = true;
      } else if (chat && key == "used")
        chat->used = value;
      else if (chat && key == "question")
        chat->question = value;
      else if (chat && key == "asking")
        chat->asking = value;
      else if (chat && key == "detail")
        chat->details.push_back(value);
    }
  }

  // A turn in flight, its name and its conversation's number, 0 for none, prints there
  // again; its conversation, where it is the turn asked in it last.
  template <class Host> Chat *take_up_turn(Host &host, std::string_view named) {
    const std::size_t blank = std::min(named.find(' '), named.size());
    const std::string turn(named.substr(0, blank));
    const std::size_t number =
        number_of<std::size_t>(named.substr(std::min(blank + 1, named.size())))
            .value_or(0);
    const std::optional<Conversation> found = _held.find(host.files(), number);
    if (number != 0 && !found) {
      host.files().save((_mailbox / to_agent / stop_name(turn)).string(), "");
      return nullptr;
    }
    _chats.started(turn, number);
    if (number == 0)
      return nullptr;
    Chat &chat = go_on(host, number, found->session, std::nullopt);
    if (!turn.starts_with(turn_name))
      return nullptr;
    chat.turn = turn;
    return &chat;
  }

  // The turns in flight, as take_up reads them: the counts turns are named by; each
  // turn, oldest first; and after one that answers, what its conversation holds of it.
  std::string turns_text() const {
    std::string text =
        std::format("turns {}\nasides {}\ntyped {}\n", _turns, _asides, _typed);
    for (const std::string &turn : _chats.turns()) {
      const Chat *const chat = _chats.of_turn(turn);
      text.append(std::format("flies {} {}\n", turn, chat ? chat->number : 0));
      if (!chat || chat->turn != turn || !chat->answering)
        continue;
      text.append(std::format("asked {}\nused {}\nquestion {}\nasking {}\n",
                              chat->asked,
                              chat->used,
                              chat->question,
                              chat->asking));
      for (const std::string &detail : chat->details)
        text.append(std::format("detail {}\n", detail));
    }
    return text;
  }

  // A turn's bridge says it still works for it, and names the conversation and the
  // session it works in: the turn goes on, and a row says so. One that names another,
  // as of a mailbox a hand changed, is stopped, as its lines would act in this one.
  void in_touch(VP::Cook &frame, std::string_view text) {
    std::vector<std::string> named = rows_of_text(text); // turn, conversation, session
    named.resize(3);
    const std::string &turn = named[0];
    Chat *const chat = _chats.of_turn(turn);
    if (!chat || !_chats.apart(turn))
      return;
    const std::size_t steps = _chats.in_touch(turn);
    if (!chat->answering || chat->turn != turn)
      return; // stopped meanwhile
    if (named[1] != std::to_string(chat->number) ||
        (!chat->session.empty() && named[2] != chat->session)) {
      chat->said.print("claude's bridge works in another conversation than this one, so "
                       "ai ends the answer and takes the next words");
      frame.files().save((_mailbox / to_agent / stop_name(turn)).string(), "");
      return ended(frame, turn);
    }
    chat->said.print(std::format(
        "{}in touch with claude again in #{} after {} s: {}",
        step_mark,
        chat->number,
        std::max<std::int64_t>(seconds_now() - _left, 0),
        steps == 0
            ? std::string("no step came meanwhile")
            : std::format("{} step{} came meanwhile", steps, steps == 1 ? "" : "s")));
    waits(frame.commands());
  }

  // Whether another run holds the conversations, asked as the mailbox opens, as the run
  // beats and as ai is refused; this run takes them where none beating does, and lets
  // the 30 days of each pass as it takes them. After a run that ended hard it takes them
  // at once from one that started with its view before it, as a cook says, so a line
  // before the first cook is still refused where that run beat lately. Whether this run
  // let them go now, as two runs started at once both took them: that run's from now, so
  // this run's turns stop and its conversations go from it, held there.
  bool hold(VP::FilePort &files, std::int64_t now) {
    const bool had = _holds;
    _other = _holder.other(files,
                           _mailbox,
                           now,
                           _after_crash ? LoneRun{.started = _started, .since = _since}
                                        : LoneRun{});
    _holds = !_other;
    if (_holds && !had)
      _held.expire(files);
    if (!had || _holds)
      return false;
    stop_turns(files);
    _chats = Chats();
    return true;
  }

  // As the node goes, at a swap of its module, its view's close or the run's end: what
  // its lines answered is handed over and the logs are kept. With no turn in flight the
  // conversations go to the next run at once; else the mailbox stays as it is, for the
  // next instance to take over with its turns, whose bridges wait for it as long as this
  // process lives, two minutes at most, then end claude, so none acts on where nobody
  // reads it.
  void end(VP::FilePort &files) override {
    if (!_holds)
      return;
    finish(files);
    for (Chat *const chat : _chats.all())
      keep_said(files, *chat);
    if (_chats.turns().empty())
      return Holder::let_go(files, _mailbox);
    files.save((_mailbox / turns_file).string(), turns_text());
    beat(files, _mailbox, _since, seconds_now(), _process, _started, true);
  }

  void stop_turns(VP::FilePort &files) const {
    for (const std::string &turn : _chats.turns())
      files.save((_mailbox / to_agent / stop_name(turn)).string(), "");
  }

  // Where a terminal in a window takes type wait, dots run there where the next lines of
  // each conversation claude works in land, and go once it asks the person or ends; and
  // where it takes type asks, the tab of each conversation whose claude asks the person
  // reads so until it no longer asks: the whole set each time, so a terminal made anew
  // shows them all.
  void waits(VP::CommandPort &commands) const {
    const std::vector<VP::Usage> usages = commands.usages();
    const auto works = [&](const Chat &chat) {
      return chat.works() && !_chats.apart(chat.turn);
    };
    marks(commands, usages, wait_usage, works, true);
    marks(commands, usages, asks_usage, asks);
  }

  // The line of a usage a terminal takes, naming the node and each conversation the test
  // holds for, as #3, with what its turn wrote so far where used and the bridge said, or
  // alone none; nothing where no terminal takes it.
  template <class Test>
  void marks(VP::CommandPort &commands,
             std::span<const VP::Usage> usages,
             std::string_view usage,
             const Test &test,
             bool used = false) const {
    if (std::ranges::none_of(
            usages, [&](const VP::Usage &each) { return each.usage.starts_with(usage); }))
      return;
    std::string line(usage);
    for (const Chat *const chat : _chats.all())
      if (test(*chat))
        line.append(line.size() == usage.size() ? std::format(" {}", _name) : "")
            .append(std::format(" {}{}", conversation_mark, chat->number))
            .append(used && !chat->used.empty()
                        ? std::format("{}{}", used_mark, chat->used)
                        : "");
    commands.send(line);
  }

  // Each file whole, as the bridge renames it into place once written: a name still
  // ending in .part is being written. What a turn hands on names the turn first, so it
  // prints in that turn's conversation; a turn none holds, as one of a conversation
  // removed, prints in none. A line to run and a question of a turn a run before began
  // stay until its bridge is in touch.
  void take(VP::Cook &frame, const std::string &name) {
    const std::filesystem::path file = _mailbox / to_vulpen / name;
    const std::string kind = file.extension().string();
    if (kind == ".part")
      return;
    const std::string text = frame.files().read(file.string());
    if ((kind == ".run" || kind == ".ask") && _chats.apart(first_line(text)))
      return;
    frame.files().remove(file.string());
    if (kind == ".job")
      return job_ended(frame, text);
    const std::string stem = file.stem().string();
    Chat *const chat = _chats.of_turn(first_line(text));
    if (kind != ".run")
      _chats.heard(first_line(text));
    if (kind == ".back")
      return in_touch(frame, text);
    if (kind == ".say") {
      const std::vector<std::string> rows = rows_of_text(text);
      _chats.stepped(
          rows.front(),
          static_cast<std::size_t>(std::ranges::count_if(
              rows, [](const std::string &row) { return row.starts_with(step_mark); })));
      (chat ? chat->said : _plain)
          .say(text.starts_with(turn_name) || text.starts_with(aside_name)
                   ? after_first(text)
                   : std::string_view(text));
    } else if (kind == ".run")
      run(frame, stem, text);
    else if (kind == ".log")
      frame.files().save(reply(stem, ".logged"), _seen.newest(log_room));
    else if (kind == ".saves")
      frame.files().save(reply(stem, ".saved"),
                         answer_of(frame.commands(), saves_usage, saves_usage));
    else if (kind == ".unsaved")
      frame.files().save(
          reply(stem, ".typed"),
          answer_of(
              frame.commands(),
              unsaved_usage,
              std::format("unsaved {}", VP::quoted(first_line(after_first(text))))));
    else if (kind == ".ask")
      asked(frame, stem, text);
    else if (kind == ".session" && chat && chat->turn == first_line(text)) {
      chat->session = first_line(after_first(text)); // its newest turn's, none cleared
      remember(frame.files(), *chat, false);
      if (!_held.setting(frame.files(), chat->number, fork_setting).empty())
        _held.keep_setting(frame.files(), chat->number, fork_setting, {});
    } else if (kind == ".end") {
      drop_stop(frame.files(), first_line(text));
      ended(frame, first_line(text), after_first(text));
    } else if (kind == ".status") {
      _status = after_first(text);
      if (takes(frame.commands(), status_usage))
        frame.commands().send(std::format("{} {}", status_usage, _status));
    } else if (kind == ".counted") {
      // Each held, as a tab a desk brought back shows one nobody asked in since.
      for (const Conversation &each : _held.held(frame.files()))
        show_count(frame.files(), frame.commands(), each.number);
    } else if (kind == ".used" && chat) {
      chat->used = first_line(after_first(text));
      waits(frame.commands());
    } else if (kind == ".effort" && chat) {
      _held.keep_setting(
          frame.files(), chat->number, ran_effort, first_line(after_first(text)));
      show_settings(frame.files(), frame.commands(), chat->number);
    } else if (kind == ".model") {
      if (std::string model = first_line(after_first(text)); model != _resolved) {
        _resolved = std::move(model);
        for (const Chat *const each : _chats.all())
          show_settings(frame.files(), frame.commands(), each->number);
      }
    } else if (kind != ".session" && kind != ".beat" && kind != ".used" &&
               kind != ".effort")
      frame.log(VP::Level::warn,
                std::format("{} is in the mailbox, which no agent sends", name));
  }

  // A stop its bridge never took, as ai /stop sent after the end, goes with the turn
  // (A03); the port refuses to remove a file that is not there.
  void drop_stop(VP::FilePort &files, std::string_view turn) const {
    remove_untaken(files, _mailbox / to_agent / stop_name(turn));
  }

  // A file of the mailbox the bridge may take meanwhile, as it takes what was typed while
  // claude answers every fifth of a second: removed where it is still there, and one
  // gone meanwhile, or never there, let be, so ai /stop answers (F-334).
  static void remove_untaken(VP::FilePort &files, const std::filesystem::path &file) {
    try {
      files.remove(file.string());
    } catch (const std::runtime_error &) {
      const std::vector<std::string> names = files.list(file.parent_path().string());
      if (std::ranges::find(names, file.filename().string()) != names.end())
        throw;
    }
  }

  // What an editor's line answers; none where no part takes its usage, as the cli alone
  // seats no editor.
  static std::string
  answer_of(VP::CommandPort &commands, std::string_view usage, std::string_view line) {
    const std::vector<VP::Usage> usages = commands.usages();
    return std::ranges::find(usages, usage, &VP::Usage::usage) == usages.end()
               ? std::string()
               : commands.send(line);
  }

  std::string reply(const std::string &stem, std::string_view kind) const {
    return (_mailbox / to_agent / (stem + std::string(kind))).string();
  }

  // What answers ai's line, which the conversation's log keeps too, so the steps show
  // again in order.
  static void receipt(VP::Call &call, Chat &chat, const std::string &text) {
    chat.said.record(text);
    call.reply(text);
  }

  // As if typed where the person typed ai, shown apart by a blank line on either side,
  // what it answered under it. A line refused answers nothing and says why in the log,
  // which a later frame reads, as one a project's conversation sends to another project,
  // which runs in that project's desk (another_project). The first line names the turn
  // that sent it, none from a person's own Claude Code.
  void run(VP::Cook &frame, const std::string &stem, std::string_view text) {
    const std::size_t named = std::min(text.find('\n'), text.size());
    const std::string_view after = text.substr(std::min(named + 1, text.size()));
    const std::string line = first_line(after);
    const bool allowed =
        first_line(after.substr(std::min(line.size() + 1, after.size()))) == allowed_mark;
    Chat *const chat = _chats.of_turn(text.substr(0, named));
    Said &said = chat ? chat->said : _plain;
    said.print({});
    said.print(std::string(ran_mark).append(line));
    const std::string project = chat ? chat->where.view : std::string();
    std::string refusal = !project.empty() && !frame.view(project)
                              ? closed(*chat)
                              : refused(text.substr(0, named), line, allowed);
    if (refusal.empty() && !project.empty()) {
      const auto view_of = [&](std::string_view name) { return frame.view(name); };
      refusal = another_project(view_of, project, line, std::format("#{}", chat->number));
    }
    if (!refusal.empty()) {
      said.say(refusal, answer_indent);
      said.print({});
      frame.files().save(reply(stem, ".ran"), "refused: " + refusal);
      return;
    }
    const std::vector<VP::Param> mine = own_params(frame);
    std::string answered = send(frame, chat, line);
    // A step that set this node, as ai /mode, is the person's to take back: one claude's
    // undo took comes back in the same frame, before the node binds again (A00).
    if (const std::string again = back_from(line);
        !again.empty() && own_params(frame) != mine) {
      send(frame, chat, again);
      answered = std::format(
          "refused: {} there changes a setting of {}, which the person alone makes; {}",
          line,
          _name,
          own_params(frame) == mine
              ? "nothing changed"
              : std::format("{} did not put it back, so tell the person", again));
    }
    said.say(answered, answer_indent);
    said.print({});
    if (answered.empty())
      _waiting.push_back({stem, _seen.count()});
    else
      frame.files().save(reply(stem, ".ran"), answered);
  }

  // The params of this node, or of the one using the recipe it is in, as the lines so far
  // left them.
  std::vector<VP::Param> own_params(VP::Cook &frame) const {
    const VP::View *const view = frame.view(_view);
    const VP::Node *const holding = view ? holding_node(*view, _name) : nullptr;
    return holding ? holding->params : std::vector<VP::Param>();
  }

  // The line that makes again what an undo took back, or takes back what a redo made
  // again, in the view that line names; empty for any other line.
  static std::string back_from(std::string_view line) {
    for (const std::string_view word : VP::words_in(line)) {
      if (word.ends_with(':') || VP::unquoted(word).empty())
        continue;
      if (word != undo_word && word != redo_word)
        break;
      return std::string(
                 line.substr(0, static_cast<std::size_t>(word.data() - line.data())))
          .append(word == undo_word ? redo_word : undo_word);
    }
    return {};
  }

  // A conversation's line once its project closed runs nowhere: run in the view lines go
  // to now, it would edit a project nobody asked claude about (A00).
  static std::string closed(const Chat &chat) {
    return std::format(
        "#{}'s project {} closed, so its lines run nowhere; ai #{} stop ends "
        "the answer",
        chat.number,
        chat.where.view,
        chat.number);
  }

  // As a terminal sends it: to the project the conversation began in, which a line
  // moving the view lines go to, as view load does, leaves it in, its paths from the
  // folder ai was typed in, as run refuses a conversation's line once that view closed;
  // one begun in the start view's to the view lines go to now, as that view's terminal
  // sends one, its paths from that view's folder; a person's own Claude Code's to the
  // view lines go to now.
  std::string send(VP::Cook &frame, Chat *chat, const std::string &line) {
    const Where where = chat ? chat->where : Where{};
    const bool own = !where.view.empty() && frame.view(where.view);
    const std::string view = own ? where.view : std::string(frame.commands().current());
    const VP::View *const now = frame.view(view);
    const std::string folder = chat && !own && now && !view.empty()
                                   ? now->file.parent_path().string()
                                   : where.folder;
    return frame.commands().send_typed(
        view.empty() || addressed(line) ? line : std::format("{}: {}", view, line),
        folder);
  }

  // A stopped turn's lines never act. Claude changes no param of this node, as a mode
  // that skips the person's questions, asks no ai of itself, presses no key as input
  // does, which stands in for a window's keys and types into the person's terminal,
  // whose enter runs the line as theirs, past this guard (F-333), and never ends the
  // person's run or sources a file of lines unless they allowed it, as the bridge asks
  // them first (A00). Its words part as the engine parts them, and type, which runs the
  // rest of a line as typed, is looked past, and so is an empty word, which type leaves
  // out, so neither a tab nor type nor "" hides what a line does (F-386). Nor does a
  // menu: menu press hands a menu's line to the terminal, which runs it as the person's
  // own, as an ai line that answers claude's own question, so claude presses none and
  // sends the line itself, which is judged here (F-390). Nor does it send the lines this
  // part keeps a conversation's tab by, as type end, which takes one away (F-391), nor
  // undo through type, which runs it a frame later, past the look at what it changed.
  std::string refused(std::string_view turn, std::string_view line, bool allowed) const {
    if (const Chat *const chat = _chats.of_turn(turn);
        !turn.empty() && (!chat || !chat->answering || chat->turn != turn))
      return "that turn was stopped";
    bool first = true;
    bool menu = false;  // the word before was the command menu
    bool type = false;  // the word before was the command type
    bool typed = false; // and any before it
    for (const std::string_view word : VP::words_in(line)) {
      if (type &&
          std::ranges::find(tab_usages, std::format("type {}", word)) != tab_usages.end())
        return std::format(
            "claude sends no type {}, by which a conversation's tab is kept", word);
      if (first && typed && (word == undo_word || word == redo_word))
        return std::format("claude runs {} itself, not through type", word);
      type = first && word == "type";
      typed = typed || type;
      if (first && (word.ends_with(':') || word == "type" || VP::unquoted(word).empty()))
        continue;
      if (menu && word == "press")
        return "claude presses no line of a menu, which the terminal runs as the "
               "person's own; it runs the line the menu holds instead";
      menu = first && word == "menu";
      if (word == _name ||
          (first && (word == "ai" || word == "input" ||
                     ((word == "quit" || word == "source") && !allowed))))
        return std::format("claude runs no line on {}, no ai, no input, which presses "
                           "the person's keys, and no quit or source the person did not "
                           "allow",
                           _name);
      first = false;
    }
    return {};
  }

  // The first error logged since a refused line ran, as its refusal.
  void finish(VP::FilePort &files) {
    for (const Waiting &waiting : _waiting) {
      const std::string error = _seen.error_since(waiting.logged);
      files.save(reply(waiting.stem, ".ran"),
                 error.empty() ? "answered nothing" : "refused: " + error);
    }
    _waiting.clear();
  }

  // A question and an end name their turn. A turn ai /stop ended may still send either
  // after the next turn began, and neither is the next one's: such a question is answered
  // no, so the stopped run's tool returns.
  // One at a time in a conversation: a second, as parallel tools may send, is answered no
  // at once. The details after the question, all it would do, show whole, as the person
  // approves what they read (A00).
  void asked(VP::Cook &frame, const std::string &stem, std::string_view text) {
    const std::size_t named = std::min(text.find('\n'), text.size());
    const std::string_view turn = text.substr(0, named);
    Chat *const chat = _chats.of_turn(turn);
    if (!chat || !chat->answering || chat->turn != turn || !chat->question.empty()) {
      frame.files().save(reply(stem, ".answer"),
                         !chat || chat->question.empty()
                             ? "no that turn was stopped"
                             : "no one question at a time: ask it again after");
      return;
    }
    chat->question = stem;
    waits(frame.commands());
    const std::size_t from = std::min(named + 1, text.size());
    const std::size_t asks_end = std::min(text.find('\n', from), text.size());
    chat->asking = std::string(text.substr(from, asks_end - from));
    chat->details.clear();
    for (std::size_t at = asks_end + 1; at < text.size();) {
      const std::size_t end = std::min(text.find('\n', at), text.size());
      chat->details.emplace_back(text.substr(at, end - at));
      at = end + 1;
    }
    chat->said.print({});
    chat->said.print(state(*chat));
    for (const std::string &detail : chat->details)
      chat->said.print(detail);
  }

  // A turn's end, and the row showing it where its words went, from the end its bridge
  // posted; one the part ends itself shows none.
  void ended(VP::Cook &frame, const std::string &turn, std::string_view end = {}) {
    Chat *const chat = _chats.of_turn(turn);
    if (const std::string row = closing_row(end); !row.empty()) {
      Said &said = chat ? chat->said : _plain;
      said.print({});
      said.print(row);
    }
    if (_chats.apart(turn)) // what asked its bridge, where it ended before it answered
      remove_untaken(frame.files(), _mailbox / to_agent / again_name(turn));
    _chats.ended(turn);
    if (chat && turn.starts_with(aside_name))
      ask_waiting(frame, *chat);
    if (!chat || chat->turn != turn)
      return;
    chat->answering = false;
    chat->question.clear();
    chat->details.clear();
    remember(frame.files(), *chat, true);
    waits(frame.commands());
    chat->said.print({}); // the band's last row, as its first is
    point_to(frame, *chat);
    ask_typed(frame, *chat);
  }

  // Where terminals in a window show each desk its own rows, and the person is on another
  // desk than the conversation's, as a turn that loads a project takes them there, a row
  // says where the answer is, as go_to's refusal does: a row in no conversation shows in
  // each terminal's own tab, the desk shown's too.
  void point_to(VP::Cook &frame, const Chat &chat) {
    const std::string desk = desk_of(frame, chat.where.desk);
    if (desk == desk_of(frame, frame.commands().current()) ||
        !takes(frame.commands(), begin_usage))
      return;
    const bool closed = !desk.empty() && !frame.view(desk);
    _plain.print(std::format("claude answered in #{}; `{}` goes there",
                             chat.number,
                             closed && loads(chat.where) ? load_line(chat.where)
                             : desk.empty()              ? std::string("view switch")
                                            : std::format("view switch {}", desk)));
  }

  // The row of a turn's end: its state, the clock it ended at and, done, its seconds, as
  // the bridge's end gives them on its first line, then what its second adds, as the
  // model and the context; none for an end that names no state.
  static std::string closing_row(std::string_view end) {
    const std::string line = first_line(end);
    const std::string_view words = line;
    const std::size_t clock_at = std::min(words.find(' '), words.size());
    const std::string_view state = words.substr(0, clock_at);
    const std::string_view rest = words.substr(std::min(clock_at + 1, words.size()));
    const std::size_t seconds_at = std::min(rest.find(' '), rest.size());
    const std::string_view clock = rest.substr(0, seconds_at);
    const std::string_view seconds = rest.substr(std::min(seconds_at + 1, rest.size()));
    const std::string detail = first_line(after_first(end));
    if (state == done_state && !clock.empty())
      return std::format(
          "{}{}{} in {} s{}", step_mark, done_words, clock, seconds, detail);
    if (state == stopped_state && !clock.empty())
      return std::format("{}{}{}{}", step_mark, stopped_words, clock, detail);
    return {};
  }

  // What was typed while claude answered that the bridge handed on too late, as the
  // answer had ended: asked as the conversation's next turn, in its view while hosted and
  // from the folder ai was typed in, so the turn tells claude the project it works in.
  void ask_typed(VP::Cook &frame, Chat &chat) {
    std::string words;
    for (const std::filesystem::path &file :
         typed_files(frame.files(), _mailbox, chat.turn)) {
      words.append(words.empty() ? "" : "\n").append(frame.files().read(file.string()));
      frame.files().remove(file.string());
    }
    if (!words.empty())
      ask_as_typed(frame, chat, words);
  }

  // One whose project closed waits, as its desk is gone and a turn there would work on a
  // project nobody has open: a row says so where the person is, with the lines that ask
  // it, and it is asked once its desk goes on in the conversation again.
  void ask_as_typed(VP::Cook &frame, Chat &chat, const std::string &words) {
    const Where &where = chat.where;
    const bool open = where.desk.empty() || frame.view(where.desk);
    if (!open && loads(where)) {
      _held.keep_asks(frame.files(), chat.number, words);
      return _plain.print(
          std::format("{}#{} is about {}, which is closed, so what was to be asked in it "
                      "waits; `{}` and then `ai #{}` there ask it",
                      step_mark,
                      chat.number,
                      where.desk,
                      load_line(where),
                      chat.number));
    }
    const bool hosted = where.view.empty() || frame.view(where.view);
    const std::string line = std::format("{}: {} {}{} {}",
                                         hosted ? where.view
                                         : open ? where.desk
                                                : std::string(),
                                         ai_word,
                                         conversation_mark,
                                         chat.number,
                                         words);
    _retyped = chat.number;
    chat.said.echo(frame.commands().send_typed(line, where.folder));
    _retyped = 0;
  }

  // A job's end, as its runner tells it: the line in the conversation that started it,
  // and what the job was to ask then, asked there as what was typed meanwhile is: taken
  // in at the next step of a turn that answers, else asked as the conversation's next
  // turn. One the person left, or one of a run before, is held again where it was last
  // asked in, as the job told claude and the person it would be asked (F-330). In one
  // that goes on remotely it waits until ai /back brings that here, as no turn runs here
  // meanwhile. Where no such conversation is held any more, as one removed, the line
  // prints in none.
  void job_ended(VP::Cook &frame, std::string_view text) {
    const std::string_view rest = after_first(text);
    const std::string line(first_line(rest));
    const std::string words(after_first(rest));
    const std::size_t number = number_of<std::size_t>(first_line(text)).value_or(0);
    Chat *chat = _chats.find(number);
    if (const std::optional<Conversation> found =
            chat || number == 0 ? std::nullopt : _held.find(frame.files(), number))
      chat = &go_on(frame, number, found->session, std::nullopt);
    (chat ? chat->said : _plain).say(line);
    if (!chat || words.empty())
      return;
    if (away(frame.files(), number)) {
      _held.keep_asks(frame.files(), number, words);
      return chat->said.say(
          std::format("{}#{} goes on remotely, so what the job was to ask waits; `ai #{} "
                      "/back` brings it here and asks it",
                      step_mark,
                      number,
                      number));
    }
    if (!chat->answering)
      return ask_as_typed(frame, *chat, words);
    frame.files().save((_mailbox / to_agent / typed_name(chat->turn, ++_typed)).string(),
                       words);
    record_asked(*chat, words);
  }

  // What jobs were to ask in a conversation while it went on remotely, or its project was
  // closed, asked in it once it takes turns here again.
  void ask_waiting(VP::Cook &frame, Chat &chat) {
    if (away(frame.files(), chat.number))
      return;
    if (const std::string words = _held.take_asks(frame.files(), chat.number);
        !words.empty())
      ask_as_typed(frame, chat, words);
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
  std::string _resolved; // the model default takes, as Claude Code last named it
  std::string _tools;
  std::string _name;
  std::string _view; // the name of the view it is in
  std::string _set;  // the line setting a param of this node, from any view
  std::string _own;  // how the log marks this node's lines
  VP::Command _ai;
  std::array<VP::Command, options.size()> _options;
  std::array<VP::Command, choices.size()> _choices;
  std::string _home;              // the node's folder, beside whose manifest it lives
  std::filesystem::path _mailbox; // none until the first cook or command
  std::string _inbox;             // its folder of what the agent hands vulpen
  std::int64_t _since = 0;
  std::int64_t _process = 0; // what runs vulpen, which the bridges of turns left watch
  std::string _started;      // the manifest of the view vulpen started with
  bool _after_crash = false; // whether the run of that view before ended hard
  std::int64_t _left = 0;    // when a run before left the turns this one took up
  Conversations _held;       // the conversations held, beside the mailboxes
  Holder _holder;            // which run of the folder holds them
  bool _holds = false;       // this one
  std::optional<std::int64_t> _other; // or another, started then
  Chats _chats;                       // and those this run holds
  Said _plain;                        // what prints in no conversation
  bool _resumed = false; // whether the first look went on in the conversations
  std::uint64_t _turns = 0;
  std::uint64_t _asides = 0; // runs beside the answer, as ai /usage starts
  std::size_t _typed = 0;    // messages typed while claude answered, as they are numbered
  std::size_t _retyped = 0;  // the conversation ai asks what was typed meanwhile in
  Seen _seen;                // the log, as a person saw it
  std::vector<Waiting> _waiting;
  std::chrono::steady_clock::time_point _looked;
  std::chrono::steady_clock::time_point _beaten;
  // Whether a person asked claude in this run, before which no beat asks for the plan's
  // use; when it was last asked for, none before the first beat; and the last the bridge
  // sent, as the terminals show it.
  bool _asked_here = false;
  std::optional<std::chrono::steady_clock::time_point> _usage_asked;
  std::string _status;
  std::string _commits_seen; // git's logs of commits as the lines were last asked for
  std::optional<std::string> _copy; // what ai /copy took, which the next frame copies
  bool _named = false;              // whether each conversation held named its tab once
};

} // namespace

VP_OPERATOR(Agent);
