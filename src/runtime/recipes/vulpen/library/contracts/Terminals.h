#pragma once

#include "contracts/Label.h"
#include "contracts/Rect.h"
#include "runtime/Operator.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace VP_VIEW {

// "And when he putteth forth his own sheep, he goeth before them, and the sheep follow
// him: for they know his voice." John 10:4

// How a line comes into a terminal, as type, type begin and type list hand it: run as if
// typed and sent, typed for a person to finish, or typed with the words that may come
// next listed, as Tab lists them.
enum class Typing : std::uint8_t { run, begin, list };

// What a terminal in a window draws in a frame, which a screen part draws for every
// terminal it shows, so a terminal keeps no GPU buffer of its own and a tab behind
// another costs none (C10): the area it lays out in, empty while it shows nowhere, and
// its Rects, its Labels and their Characters, a Label's first and a Character's label
// counted from its own first.
struct Drawn {
  Rect area{};
  std::span<const Rect> rects;
  std::span<const Label> labels;
  std::span<const Character> characters;
};

// A terminal a command-line part in a window is, as the terminal node that answers the
// terminal's commands reaches it: a command has one owner, so one node registers them
// and hands each line to the terminal in focus, or the one whose graph is in focus, or
// the one of those in focus last, of the desk shown, however many terminals a view seats.
class Terminal {
public:
  // The terminal node, as the focus names it.
  virtual const std::string &name() const = 0;
  // The graph whose lines it runs, as a connection to its place pairs them; empty for
  // none.
  virtual const std::string &graph() const = 0;
  // Whether that graph is linked with it, so of the terminals the graph's place reaches
  // this one runs its lines.
  virtual bool linked() const = 0;
  // A line handed to it, as the words of type, type begin or type list.
  virtual void type(VP::Call &call, Typing typing) = 0;
  // Dots running where what type wait names, a node and each of its conversations
  // working, as #3, puts its next rows here, or none for none: the words after type wait,
  // and the view the terminals run in, as the lines so far left it, whose params say
  // which conversations each holds.
  virtual void wait_for(const VP::View &view,
                        std::span<const std::string_view> words) = 0;
  // The view its desk is for, : the start view, as its project param names it; none for
  // one of no desk. Its desk shows while that view, or one inside it, is current.
  virtual const std::optional<std::string> &project() const = 0;
  // Which conversations it holds a tab of, as #3, beside its own tab: its chats param
  // names them by their numbers, as 3,5, and nothing else keeps them. There a
  // conversation's rows show and a line begun in it goes. As the lines so far left the
  // view given, the one it runs in, read without allocating, so a part reads what the
  // lines before it in its frame set, and changes them by a line, as param set chats 3,5;
  // empty for none.
  virtual std::string_view chats_in(const VP::View &view) const = 0;
  // The conversation whose tab it shows, by its number; 0 for its own. And the line a
  // press on a conversation's tab sends, which shows that tab where a terminal holds it,
  // as ai #3: so the docking part moves a tab dragged out, as it moves a file's.
  virtual std::size_t shown() const = 0;
  virtual std::string chat_line(std::size_t chat) const = 0;
  // The conversations whose tabs read (asks), as their claude asks the person, or none
  // for none: the words after type asks, a node and each of its conversations asking,
  // as #3.
  virtual void asks_for(std::span<const std::string_view> words) = 0;
  // The line that starts a conversation here, as ai /new, which a panel's plus sends, so
  // a terminal gains a tab rather than a copy of itself; empty where none starts, as
  // with no sticky word.
  virtual std::string new_chat_line() const = 0;
  // Whether a line typed in it waits for its answer in a frame's log, the frame after the
  // line's: what that log says then shows in it alone, not in another's own tab too.
  virtual bool answers(std::uint64_t frame) const = 0;
  // The folder the words typed in its tabs and not sent are kept in, a file each, and the
  // file a conversation's words are in, as 3.txt; empty where it keeps none. A part
  // removing it removes them too, so none outlive it, as a terminal later given its name
  // would read them back as its own (A03); one folding it into another moves each
  // conversation's to the file of the one taking its tab, which reads it as the tab
  // comes, so the words go where the tab goes.
  virtual const std::filesystem::path &drafts() const = 0;
  virtual std::filesystem::path draft(std::size_t chat) const = 0;
  // Takes the conversations' tabs of a terminal folding into it, their rows and the words
  // typed with them, but of one it holds a tab of already: before the lines that name
  // them here and remove that one, as its rows go with it.
  virtual void take_tabs(Terminal &) {}
  // What it drew this frame, as Drawn holds it; read after it cooked, before it cooks
  // again.
  virtual Drawn drawn() const = 0;
  // The kind of panel its app shows it in, as its kind param names it, else
  // command-line: the docking part's rules for terminals hold for the panels of that
  // kind (RV07).
  virtual std::string_view kind() const = 0;
  // Told by a terminal after this one in the chain as a line is typed there: its answer
  // comes in that frame's log. A terminal is handed those before it alone, so it asks
  // them by answers and hears of the ones after it here.
  virtual void answers_after(std::uint64_t) {}

protected:
  ~Terminal() = default;
};

// The terminals of a view, as a chain of terminal nodes hands them on, each adding
// itself to those it was handed.
using Terminals = std::vector<Terminal *>;

} // namespace VP_VIEW
