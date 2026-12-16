#pragma once

#include <array>
#include <string_view>

// What a part prints that a terminal reads back as more than text: the marks that start
// a row it shows as a step, a result, a line run, an item or what a conversation is for,
// a conversation's mark, the tokens a turn used, and the words a turn's end begins with.
// The part that prints and the part that reads both take them from here, so the two never
// drift apart (C02).
namespace {

// "And I know that his commandment is life everlasting: whatsoever I speak therefore,
// even as the Father said unto me, so I speak." John 12:50

// A step a node took, a dot before it; the dot is two bytes the font has no glyph for, so
// a terminal draws it.
constexpr std::string_view step_mark = "\xc2\xb7 ";
// Each row of what a step printed, under it: a bar the font has no glyph for, which a
// terminal draws down from the step's dot.
constexpr std::string_view result_mark = "\xe2\x94\x82 ";
// A line a node ran, as a line typed shows.
constexpr std::string_view ran_mark = "> ";
// An item of a list, whose further rows hang under its words.
constexpr std::string_view item_mark = "- ";
// Before each row of what a conversation is for, which a terminal shows atop its tab
// while the tab holds nothing else, until a person types there: a private-use character,
// which no row of Claude's starts with.
constexpr std::string_view welcome_mark = "\xee\x80\x80";
// Before a conversation's number, as #3, at the head of what a node prints for it.
constexpr char conversation_mark = '#';
// After a conversation's mark, what its turn wrote so far, as #3=2.1k.
constexpr char used_mark = '=';
// How a turn's last step starts, after its step mark, so a terminal shows it as the
// turn's state, as it showed the dots while the turn ran.
constexpr std::string_view done_words = "done at ";
constexpr std::string_view stopped_words = "stopped at ";
constexpr std::array<std::string_view, 2> ended_words{done_words, stopped_words};

} // namespace
