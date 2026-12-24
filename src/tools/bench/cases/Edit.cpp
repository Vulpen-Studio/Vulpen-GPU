#include "shared/Edit.h"

#include "tools/bench/Bench.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

// The library's shared/Edit.h: what typed text, a key and a paste change of a text, and
// how its edits go back and come again, driven as the editor drives it on a file. A row
// is a scenario: the text given, then each step and the text after it, with | at the
// caret and ^ where a selection starts, how many edits it holds to take back and to
// make again, as 2/1, and whether it differs from the text saved.

namespace VP::bench {

namespace {

// A text and what its steps made of it.
class Told {
public:
  explicit Told(std::string_view text) {
    _text.lines = rows_of_text(text);
    _told = shown();
  }

  // Characters typed, as one event brings them to the editor: a byte at a time.
  void type(std::string_view typed) {
    ::Change change = before_edit(_text);
    const std::size_t rows = _text.lines.size();
    for (const char byte : typed)
      insert(_text, std::string_view(&byte, 1));
    keep(_text, std::move(change), rows, typed);
    say(std::format("type {}", escaped(typed)));
  }

  // A key, kept to take back where it is one that edits.
  void key(std::string_view name, bool control) {
    ::Change change = before_edit(_text);
    const std::size_t rows = _text.lines.size();
    const bool edits = changed_by(_text, name, control);
    if (edits)
      keep(_text, std::move(change), rows, {});
    say(std::format("{}{}{}", control ? "control " : "", name, edits ? "" : ", no edit"));
  }

  void paste(std::string_view pasted) {
    ::Change change = before_edit(_text);
    const std::size_t rows = _text.lines.size();
    insert(_text, pasted);
    keep(_text, std::move(change), rows, {});
    say(std::format("paste {}", escaped(pasted)));
  }

  void back(bool again) {
    undo(_text, again);
    say(again ? "again" : "undo");
  }

  // The caret at the spot nearest a row and a byte, the selection from another where
  // from names one, with what a copy takes of it.
  void caret(::Spot to, const ::Spot *from) {
    _text.caret = at(_text, to.row, to.column);
    _text.anchor = from != nullptr ? at(_text, from->row, from->column) : _text.caret;
    say(from != nullptr ? std::format("select {}", escaped(selected(_text)))
                        : std::format("caret to {},{}", to.row, to.column));
  }

  // The caret a character on or back, as the arrows move it.
  void step(bool on) {
    _text.caret = _text.anchor =
        on ? after(_text, _text.caret) : before(_text, _text.caret);
    say(on ? "right" : "left");
  }

  // The text written, as write leaves it.
  void save() {
    _text.changed = false;
    _text.saved = _text.undone.size();
    say("save");
  }

  // Steps that tell nothing, as the many before the one a scenario is about.
  void hush(bool on) {
    _hushed = on;
  }

  const std::string &all() const {
    return _told;
  }

private:
  std::size_t byte_of(::Spot spot) const {
    std::size_t byte = spot.column;
    for (std::size_t row = 0; row < spot.row; ++row)
      byte += _text.lines[row].size() + 1;
    return byte;
  }

  std::string shown() const {
    std::string text;
    for (const std::string &row : _text.lines)
      text.append(&row == _text.lines.data() ? "" : "\n").append(row);
    const std::size_t caret = byte_of(_text.caret);
    const std::size_t anchor = byte_of(_text.anchor);
    text.insert(caret, 1, '|');
    if (anchor != caret)
      text.insert(anchor < caret ? anchor : anchor + 1, 1, '^');
    return std::format("{} {}/{}{}",
                       escaped(text),
                       _text.undone.size(),
                       _text.redone.size(),
                       _text.changed ? " changed" : "");
  }

  void say(const std::string &step) {
    if (!_hushed)
      _told += std::format(" / {} -> {}", step, shown());
  }

  ::Edited _text;
  std::string _told;
  bool _hushed = false;
};

// A spot, as a step's words give it: a row, a blank and a byte, taken off them.
::Spot spot(std::string_view &words) {
  ::Spot spot;
  for (std::size_t *const part : {&spot.row, &spot.column}) {
    for (; !words.empty() && words.front() != ' '; words.remove_prefix(1))
      *part = *part * 10 + static_cast<std::size_t>(words.front() - '0');
    words.remove_prefix(std::min<std::size_t>(words.size(), 1));
  }
  return spot;
}

// A text after each of a scenario's steps, "; " between them: type and paste with the
// text they bring, key and control with a key's name, undo, again, save, left, right,
// caret with a row and a byte, and select with the selection's start and the caret.
std::string scenario(std::string_view text, std::string_view steps) {
  Told told(text);
  while (!steps.empty()) {
    const std::size_t end = std::min(steps.find("; "), steps.size());
    std::string_view step = steps.substr(0, end);
    steps.remove_prefix(std::min(end + 2, steps.size()));
    const std::string_view word = step.substr(0, step.find(' '));
    step.remove_prefix(std::min(word.size() + 1, step.size()));
    if (word == "type")
      told.type(step);
    else if (word == "paste")
      told.paste(step);
    else if (word == "key" || word == "control")
      told.key(step, word == "control");
    else if (word == "undo" || word == "again")
      told.back(word == "again");
    else if (word == "left" || word == "right")
      told.step(word == "right");
    else if (word == "save")
      told.save();
    else if (word == "caret")
      told.caret(spot(step), nullptr);
    else if (word == "select") {
      const ::Spot from = spot(step);
      told.caret(spot(step), &from);
    } else
      throw std::invalid_argument(std::format("no step {}", word));
  }
  return told.all();
}

// As many edits as count, a letter typed and taken out in turn, told from the last on,
// then every edit the room holds taken back, and one more.
std::string filled(std::size_t count) {
  Told told("");
  for (std::size_t edit = 1; edit <= count; ++edit) {
    told.hush(edit < count);
    if (edit % 2 == 1)
      told.type("a");
    else
      told.key("backspace", false);
  }
  told.hush(true);
  for (std::size_t edit = 1; edit < undo_room; ++edit)
    told.back(false);
  told.hush(false);
  told.back(false);
  told.back(false);
  return told.all();
}

} // namespace

void cases(Bench &bench) {
  bench.check("Edit.h/keep", [](Rows &rows) {
    rows.row("letters join to a word, and a blank starts the next: " +
             scenario("",
                      "type o; type n; type e; type  ; type t; type w; type o; type  ; "
                      "type  ; type 3; undo; undo; undo; undo; undo"));
    rows.row("an edit lets go of those taken back: " +
             scenario("",
                      "type a; type  b; type  c; undo; undo; again; type !; again; undo; "
                      "undo"));
    rows.row(
        "the caret moved between two letters parts them: " +
        scenario("ab",
                 "caret 0 2; type c; type d; caret 0 0; type x; type y; undo; undo"));
    rows.row("a save between two letters parts them: " +
             scenario("", "type a; type b; save; type c; type d; undo; undo; again"));
    rows.row(
        "an edit that changes nothing is not kept: " +
        scenario("ab", "key backspace; caret 0 2; key delete; control delete; undo"));
    rows.row(
        std::format("as many edits as the room holds, {}, all go back: ", undo_room) +
        filled(undo_room));
    rows.row("one edit more, and the oldest is gone, and the text as saved: " +
             filled(undo_room + 1));
  });

  bench.check("Edit.h/undo", [](Rows &rows) {
    rows.row("nothing to take back or to make again: " +
             scenario("one\ntwo", "undo; again"));
    rows.row(
        "the text as saved, reached again by undo and by again: " +
        scenario("one\ntwo",
                 "caret 1 3; key enter; type three; save; key backspace; undo; undo; "
                 "again; again"));
    rows.row("the text as saved, gone once an edit follows one taken back past it: " +
             scenario("one", "caret 0 3; type s; save; undo; type r; undo; again"));
    rows.row("the caret and the selection come back with an edit: " +
             scenario("one two", "select 0 0 0 3; type 1; caret 0 5; undo; again"));
  });

  bench.check("Edit.h/erase", [](Rows &rows) {
    rows.row("a break taken out by backspace joins two rows, and undo parts them: " +
             scenario("one\ntwo\nthree", "caret 1 0; key backspace; undo; again"));
    rows.row("a break taken out by delete: " +
             scenario("one\ntwo\nthree", "caret 0 3; key delete; undo"));
    rows.row("a selection over rows goes by either key, the caret at either end: " +
             scenario("one\ntwo\nthree",
                      "select 0 1 2 2; key backspace; undo; select 2 2 0 1; key delete; "
                      "undo; again"));
    rows.row("at the text's start and its end, nothing goes: " +
             scenario("one\ntwo",
                      "key backspace; control backspace; caret 1 3; key delete; control "
                      "delete"));
  });

  bench.check("Edit.h/changed_by", [](Rows &rows) {
    rows.row("enter keeps the row's indent, as far as the caret: " +
             scenario("    if (one) two",
                      "caret 0 12; key enter; caret 0 2; key enter; undo; undo"));
    rows.row("enter in place of a selection: " +
             scenario("  one\n  two", "select 0 4 1 3; key enter; undo"));
    rows.row("tab types to the next stop: " +
             scenario("a", "key tab; key tab; caret 0 3; key tab; undo"));
    rows.row("tab in place of a selection, its spaces counted from the caret: " +
             scenario("   a", "select 0 0 0 3; key tab; undo; select 0 3 0 0; key tab"));
    rows.row("control takes a word, the blanks before it or after: " +
             scenario("one  two.three",
                      "caret 0 8; control backspace; control backspace; control delete; "
                      "control delete; undo; undo"));
    rows.row("control at a row's start or end takes the break: " +
             scenario("one\ntwo",
                      "caret 1 0; control backspace; undo; caret 0 3; control delete"));
    rows.row("a key that edits nothing: " +
             scenario("one", "key left; control z; key escape; key"));
  });

  bench.check("Edit.h/before", [](Rows &rows) {
    rows.row("a letter past ASCII is one character to the arrows: " +
             scenario("a\xC3\xA9z\n\xE2\x82\xAC",
                      "right; right; right; right; right; right; left; left; left; left; "
                      "left; left"));
    rows.row("and to the keys, typed a byte at a time: " +
             scenario("a\xC3\xA9z",
                      "caret 0 3; key backspace; type \xC3\xB6; left; key delete; undo; "
                      "undo; undo"));
    rows.row(
        "the spot nearest a place the text lacks, or inside a letter: " +
        scenario("a\xC3\xA9z\n\xE2\x82\xAC",
                 "caret 0 2; caret 0 9; caret 1 1; caret 1 2; caret 9 0; caret 9 9"));
  });

  bench.check("Edit.h/insert", [](Rows &rows) {
    rows.row("a paste in place of the selection, each break a row, another system's "
             "too: " +
             scenario("one two", "select 0 4 0 7; paste 2\r\n3\n; undo; again"));
    rows.row("a paste is one edit, and what is typed after it another: " +
             scenario("one", "caret 0 3; paste  two\nthree; type !; type ?; undo; undo"));
    rows.row("breaks alone: " + scenario("ab", "caret 0 1; paste \n\n; undo; again"));
    rows.row("a paste of nothing, or of a return alone, puts nothing in, and marks the "
             "text changed: " +
             scenario("ab", "caret 0 1; paste ; paste \r"));
  });
}

} // namespace VP::bench
