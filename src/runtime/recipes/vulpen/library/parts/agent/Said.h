#pragma once

#include <algorithm>
#include <cstddef>
#include <format>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Agent.cpp includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: what ai prints, as a terminal
// shows it, and the log a conversation keeps of it.
namespace {

// "Let your speech be alway with grace, seasoned with salt, that ye may know how ye ought
// to answer every man." Colossians 4:6

// What ai's receipts start with, as the bridge marks Claude's steps, so a terminal shows
// them muted, as steps of the turn, apart from what Claude says; and what starts an item
// of a list Claude writes.
constexpr std::string_view step_mark = "\xc2\xb7 ";
constexpr std::string_view item_mark = "- ";
// What starts each row of what a step printed, as the bridge shows its first under it,
// which a terminal draws as a bar down from the step's dot.
constexpr std::string_view result_mark = "\xe2\x94\x82 ";
// What a line the agent runs shows before it, as the terminal shows a line a node ran,
// and before each line it answered, so the answer hangs under the line.
constexpr std::string_view ran_mark = "> ";
constexpr std::string_view answer_indent = "  ";
// A conversation's log keeps the last of what the terminal showed of it, fewer rows than
// a terminal keeps, so a log shown again leaves rows above it (A03).
constexpr std::size_t said_most = 500;

// The lines ai prints as the node's, each after its conversation's mark, as #3, so the
// rows of conversations answering at once read apart, on the CLI too (V07), and a
// terminal in a window shows each conversation's under its own name; and the log of the
// conversation. Without a conversation, as for the lines a person's own Claude Code
// runs, a line has no mark and no log.
class Said {
public:
  explicit Said(std::size_t number = 0)
      : _mark(number == 0 ? std::string() : std::format("#{}", number)) {}

  // A line to the log and the conversation's log; a blank one first where claude's words
  // turn to its steps, with what they printed, or back, and between the items of a list,
  // so each reads apart.
  void print(std::string_view line) {
    const bool step = line.starts_with(step_mark) || line.starts_with(result_mark);
    const bool item = line.starts_with(item_mark);
    if (!line.empty() && !_blank && (step != _stepped || (item && _itemed)))
      print({});
    if (!line.empty()) {
      _stepped = step;
      _itemed = item;
    }
    show(line);
    record(std::string(line));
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

  // Each line of an answer the conversation's log holds already, as a receipt recorded
  // it: to the log alone, apart from what came before as print parts them.
  void echo(std::string_view text) {
    const bool held = std::exchange(_held, false);
    say(text);
    _held = held;
  }

  // To the log alone, as a log shown again is; a blank line after a blank line is none,
  // so what the node prints parts by one.
  void show(std::string_view line) {
    if (line.empty() && _blank)
      return;
    _blank = line.empty();
    std::cout << _mark << (_mark.empty() || line.empty() ? "" : " ") << line << '\n';
  }

  // To the conversation's log alone, as a line typed and its answer, which the terminal
  // shows itself; its oldest go past said_most, and a blank row first or after a blank
  // row is none.
  void record(std::string line) {
    if (!_held || (line.empty() && (_rows.empty() || _rows.back().empty())))
      return;
    _rows.push_back(std::move(line));
    if (_rows.size() > said_most)
      _rows.erase(_rows.begin());
    _unsaved = true;
  }

  // The log of the conversation that goes on now, as read, or none while none does.
  void hold(bool held, std::vector<std::string> rows) {
    _held = held;
    _rows = std::move(rows);
    _unsaved = false;
  }

  std::span<const std::string> rows() const {
    return _rows;
  }

  // Whether a row came since the log was saved, which saved() says once a save worked,
  // so a save that failed is made again at the next look.
  bool unsaved() const {
    return _unsaved;
  }

  void saved() {
    _unsaved = false;
  }

private:
  std::string _mark;
  std::vector<std::string> _rows;
  bool _held = false;    // whether a conversation goes on, whose log the rows are
  bool _unsaved = false; // whether a row came since its log was saved
  bool _blank = true;    // whether the line printed last was blank, or none
  bool _stepped = false; // whether the last line printed that was not blank was a step
  bool _itemed = false;  // or an item of a list
};

} // namespace
