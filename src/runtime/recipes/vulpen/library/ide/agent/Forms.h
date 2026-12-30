#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Only Agent.cpp includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: each way to use ai and what it
// does, as its usages register them, help lists them and its card shows them.
namespace {

// "And thine ears shall hear a word behind thee, saying, This is the way, walk ye in it,
// when ye turn to the right hand, and when ye turn to the left." Isaiah 30:21

// What ai does, each way to use it a row of its card, as a usage and what it does. Its
// options are usages of their own, so help lists them and Tab completes them, each after
// a /, as Claude Code spells its own, so any words without one are words for claude, as
// ai copy the file: the person's, then Claude Code's own commands, which pass to it as
// its own, but model and effort, which a turn forgets as it ends, so the conversation
// keeps them instead. The words and a conversation's number come within ai
// [<value>...], as does any other of Claude Code's commands, after a /.
struct Form {
  std::string_view usage;
  std::string_view does;
};
constexpr std::array<Form, 3> forms{
    {{"ai <words>", "asks claude, which answers here"},
     {"ai #",
      "lists the conversations of this desk alone; Tab after it does too, and finishes a "
      "number begun"},
     {"ai #<n> [<words>]",
      "asks in conversation n; alone, goes back to it and shows the card, as ai "
      "alone does, its log after it where this view showed none of it; a number none "
      "holds starts one, and one of another desk is refused with the line that goes "
      "there"}}};
constexpr std::array<Form, 23> options{
    {{"ai /new", "starts a new conversation beside this one, in a window in its own tab"},
     {"ai /clear",
      "clears claude's context of the conversation, so its next turns cost less: claude "
      "knows nothing said before, while its tab, rows, own name, model, effort and mode "
      "stay"},
     {"ai /fork",
      "starts a new conversation that holds all this one held till now, with its "
      "model, effort and mode, as a twin for a side job; neither hears of the other "
      "after"},
     {"ai /end",
      "turns the terminal tab talking in the conversation back into the terminal, its "
      "rows kept, or closes a tab ai /new opened; ai #<n> goes back to it"},
     {"ai /here",
      "brings a conversation of another desk into this one with its tab, as ai #3 /here, "
      "where it stays from then; not while claude answers in it"},
     {"ai /name <value>",
      "names the conversation, a word its tab reads after its number, as #3 docking, "
      "and ai's list before its first words; default names it by those words again; "
      "ai #3 goes to it whatever it is named"},
     {"ai /remove <value>...",
      "removes conversations by their numbers, as #3, or each held in a range, as 1-20, "
      "with their logs and their tabs; each goes by itself 30 days after it was last "
      "asked in"},
     {"ai /stop", "ends claude's answer; the conversation keeps what it said"},
     {"ai /diff [<file>]",
      "opens what the conversation's newest turn that changed files changed, as a "
      "diff; with a file the conversation changed, opens that file, and ai /diff all "
      "lists them"},
     {"ai /revert",
      "takes back the changes of the conversation's newest turn not taken back yet, "
      "keeping what changed beside its lines since"},
     {"ai /copy",
      "copies the conversation's newest answer, to paste anywhere: the code it holds "
      "last between fences, else its words whole, without its steps"},
     {"ai /remote",
      "goes on with the conversation in a claude code of its own in the background, "
      "which the claude app and claude.ai reach by remote control while the machine is "
      "on; ai asks in it no more till ai /back"},
     {"ai /back",
      "ends the conversation's remote claude code, says what was asked there, and keeps "
      "what it changed as one turn, for ai /diff and ai /revert"},
     {"ai /jobs [<value>...]",
      "lists the jobs claude started, which run apart from its turns: ai /jobs <n> "
      "opens a job's log, ai /jobs stop <n> stops it"},
     {"ai /yes [<value>...]",
      "lets claude do what it asks to; with nothing asked, says yes and the words to it"},
     {"ai /no [<value>...]", "does not let claude, and tells it what to do instead"},
     {"ai /usage",
      "shows the plan's use: the session's five hours, and the week's, while claude "
      "answers too"},
     {"ai /status",
      "fetches the plan's use for the right of each terminal's line, as ai does as it "
      "starts and every five minutes"},
     {"ai /context",
      "shows how full the conversation's context is, and with what, while claude "
      "answers too"},
     {"ai /compact [<value>...]",
      "compacts the conversation into a summary; words after it say what to keep"},
     {"ai /model <value>",
      "sets the model of the conversation, for every turn after: sonnet, opus, haiku, a "
      "full name, or default, this node's model param, which a new one takes"},
     {"ai /effort <value>",
      "sets how hard claude thinks in the conversation, for every turn after: low, "
      "medium, high, xhigh, max, or default, this node's effort param"},
     {"ai /mode <value>",
      "sets what claude does without asking in the conversation, for every turn after: "
      "plan only plans, manual asks before each edit and command, acceptEdits before "
      "each command, auto lets claude code's auto mode decide, or default, this node's "
      "mode param"}}};
constexpr Form any_own{"ai /<command>", "runs any other of claude code's own commands"};
// Each value Tab offers after ai /model, ai /effort, ai /mode, ai /name and ai /diff, a
// usage of its own, as a variant of a command is (V06), so a person picks from what
// claude code takes; ai /model <value> still takes any model's full name, and ai /name
// <value> any name.
constexpr std::array<Form, 19> choices{
    {{"ai /diff all",
      "lists every file the conversation's turns changed that is not committed yet, with "
      "the lines added and removed, most first; a press on one opens it"},
     {"ai /diff count",
      "counts the lines each conversation changed that are not committed yet, as ai does "
      "by itself once a commit came"},
     {"ai /model default", "takes this node's model param, as a new conversation does"},
     {"ai /model haiku", "picks haiku, the fastest, for questions and small changes"},
     {"ai /model sonnet", "picks sonnet, quick and able, for most work"},
     {"ai /model opus", "picks opus, for large changes and the engine"},
     {"ai /model fable", "picks fable"},
     {"ai /effort default", "takes this node's effort param, as a new conversation does"},
     {"ai /effort low", "thinks least, so answers soonest"},
     {"ai /effort medium", "thinks a little longer"},
     {"ai /effort high", "thinks longer"},
     {"ai /effort xhigh", "thinks longer still"},
     {"ai /effort max", "thinks longest"},
     {"ai /mode default", "takes this node's mode param, as a new conversation does"},
     {"ai /mode plan", "only plans, and hands its plan over as a question"},
     {"ai /mode manual", "asks before each edit and command"},
     {"ai /mode acceptedits", "lets edits through and asks before each command"},
     {"ai /mode auto", "lets claude code's auto mode decide what asks"},
     {"ai /name default", "names it by the words that began it again"}}};
// Claude Code's permission modes but the one that skips every question, as the person
// decides what Claude does (A00).
constexpr std::array<std::string_view, 6> modes{
    "auto", "manual", "default", "acceptEdits", "plan", "dontAsk"};
// How hard Claude thinks, as Claude Code's --effort takes it; default leaves it, as it
// leaves the model, to Claude Code.
constexpr std::array<std::string_view, 6> efforts{
    "default", "low", "medium", "high", "xhigh", "max"};

// Which of Claude Code's own tools a turn has, as the bridge passes them: those that read
// and change files, or Claude Code's own set.
constexpr std::array<std::string_view, 2> tool_sets{"lean", "full"};

// The setting that leaves a conversation's to this node's param, as a new one takes it.
constexpr std::string_view left_default = "default";
// Why an effort is refused, empty for one of the efforts: ai /effort refuses what bind
// would refuse, as the param it sets leaves the node out of the view at the next bind,
// and every answer running with it.
inline std::string effort_refused(std::string_view effort) {
  return std::ranges::find(efforts, effort) != efforts.end()
             ? std::string()
             : std::format(
                   "effort {} is none of default, low, medium, high, xhigh or max",
                   effort);
}
// Why a mode is refused, empty for one of the modes: ai /mode refuses what bind would,
// as an effort is.
inline std::string mode_refused(std::string_view mode) {
  return std::ranges::find(modes, mode) != modes.end()
             ? std::string()
             : std::format("mode {} is none of auto, manual, default, acceptEdits, plan "
                           "or dontAsk",
                           mode);
}
// A mode by its name whatever the case of its letters, as Tab offers acceptedits, a
// usage's word being lowercase: the name as Claude Code spells it; none for no mode.
inline std::string_view mode_named(std::string_view value) {
  const auto found = std::ranges::find_if(modes, [&](std::string_view mode) {
    return std::ranges::equal(mode, value, [](char one, char other) {
      return std::tolower(static_cast<unsigned char>(one)) ==
             std::tolower(static_cast<unsigned char>(other));
    });
  });
  return found == modes.end() ? std::string_view() : *found;
}
// Claude Code's own commands among the options, which pass to it after a /: those that
// only read, which run beside the answer, then the rest; and its settings, which this
// part's params of the same names keep.
constexpr std::array<std::string_view, 2> beside{"usage", "context"};
constexpr std::array<std::string_view, 1> passed{"compact"};
constexpr std::array<std::string_view, 3> kept_settings{"model", "effort", "mode"};
constexpr char own_mark = '/';      // before one of Claude Code's own commands
constexpr std::size_t form_gap = 2; // between the widest usage and what it does

// An option's word, after ai in its usage, with its /.
std::string_view option_word(std::size_t at) {
  const std::string_view usage =
      options[at].usage.substr(options[at].usage.find(' ') + 1);
  return usage.substr(0, usage.find(' '));
}

// The words of a choice's usage after ai: its setting, with its /, then its value.
std::array<std::string_view, 2> chosen(std::string_view usage) {
  const std::string_view words = usage.substr(usage.find(' ') + 1);
  const std::size_t blank = words.find(' ');
  return {words.substr(0, blank), words.substr(blank + 1)};
}

// Whether a value is one Tab offers after a setting's word, as sonnet after model: so
// a line without the /, as ai model sonnet, sets as it did, while ai name the files asks
// claude.
bool offered(std::string_view setting, std::string_view value) {
  if (setting == "mode")
    return !mode_named(value).empty();
  return std::ranges::any_of(choices, [&](const Form &choice) {
    const std::array<std::string_view, 2> its = chosen(choice.usage);
    return its[0].substr(1) == setting && its[1] == value;
  });
}

// What a way to use ai does, as the card shows it, alike help: a sentence, a capital
// first and a stop last.
std::string sentence(std::string_view does) {
  std::string said(does);
  said.front() =
      static_cast<char>(std::toupper(static_cast<unsigned char>(said.front())));
  if (!said.ends_with('.'))
    said.push_back('.');
  return said;
}

// Each way to use ai and what it does, a row each, what it does lined up past the widest.
std::vector<std::string> form_rows() {
  const std::array<std::span<const Form>, 3> all{forms, options, std::span(&any_own, 1)};
  std::size_t widest = 0;
  for (const std::span<const Form> each : all)
    for (const Form &form : each)
      widest = std::max(widest, form.usage.size());
  std::vector<std::string> rows;
  for (const std::span<const Form> each : all)
    for (const Form &form : each)
      rows.push_back(
          std::format("{:<{}}{}", form.usage, widest + form_gap, sentence(form.does)));
  return rows;
}

} // namespace
