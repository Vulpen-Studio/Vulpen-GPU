#include "contracts/Item.h"
#include "contracts/Rect.h"
#include "runtime/Operator.h"
#include "shared/HandOn.h"
#include "shared/Params.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "And Jesus, immediately knowing in himself that virtue had gone out of him, turned him
// about in the press, and said, Who touched my clothes?" Mark 5:30

// Pixels the pointer goes from a press before it drags, so a hand that moves as it
// presses still presses the button; a hit and the docking-pointer part count alike, as a
// strip's tab is a button to one and its panel's grip to the other.
constexpr float drag_from = 16.0f;

// Finds the Rect under the pointer, and a press there sends the command of the Item
// shown in it: rects[i] is where items[i] shows, as a list hands them on; a press on its
// close mark, where marks[i] is, sends its close command instead. The pointer coming onto
// an Item that is not current sends its hover, as a menu's word opens the words after
// it. An Item dragged onto another, both with a move, sends its move with the other's
// last word after it, as a tab moves among its strip's; one dragged off them all sends
// its grab once, as a project tab gives its desk to a docking to drop, its line waiting
// for a let-go undragged; a right press on one sends its menu, as a tab's opens what to
// do with it. Connecting it makes anything laid out as Rects pressable, so no drawing
// part reads the pointer, and what is drawn is what is pressed. A press's line runs at
// the next cook, once the focus the press gave has taken effect, as a docking part gives
// a panel's content the keys at a press on its strip and the keys part hands them over
// at its cook: a tab's line then acts on what the tab names. With typed=no a press sends
// its command at once, as a menu's word does: the menus hand the line it ends to the
// terminal themselves, and its press must reach them in the frame the press shuts them.
class Hit final : public VP::Operator {
  void bind(VP::Bind &node) override {
    const std::string typed = node.param<std::string>("typed");
    check_word("typed", typed, {"yes", "no"});
    _typed = typed != "no";
    const std::string hold = node.param<std::string>("hold");
    check_word("hold", hold, {"yes", "no"});
    _hold = hold == "yes";
    const std::string waits = node.param<std::string>("waits");
    check_word("waits", waits, {"yes", "no"});
    _waits = waits == "yes";
    const std::string twice = node.param<std::string>("twice");
    check_word("twice", twice, {"maximize", "none"});
    const std::string name = node.name();
    _twice = twice == "maximize"
                 ? std::format("panel maximize {}", name.substr(0, name.rfind('.')))
                 : std::string();
    _items = &node.input<VP_VIEW::Items>("items");
    _rects = &node.input<VP_VIEW::Rects>("rects");
    _marks = &node.input<VP_VIEW::Rects>("marks");
    _sent_at = &node.output<VP_VIEW::Rect>("sent-at");
  }

  // The lines the presses of the frame before held go first. Then the events, in the
  // order they came, so a press is tested where the pointer was then.
  void cook(VP::Cook &frame) override {
    // With hold=yes, while its Rects show, presses and the wheel reach only the nodes
    // inside the one it is in: a list dropped over panels then presses nothing under it,
    // as a graph's right press opening its menu.
    if (_hold && !_rects->empty())
      frame.hold_pointer();
    if (!_held.empty())
      for (const std::string &line : std::exchange(_held, {}))
        send(frame, line);
    for (const VP::Event &event : frame.input().events()) {
      if (event.kind == VP::Event::Kind::pointer) {
        _pointer = event.at;
        hover(frame);
        drag_out(frame);
      } else if (event.kind == VP::Event::Kind::button && event.name == "left") {
        if (event.down)
          press(frame, event.presses);
        else
          release(frame);
      } else if (event.kind == VP::Event::Kind::button && event.name == "right" &&
                 event.down) {
        context(frame);
      }
    }
  }

  void context(VP::Cook &frame) const {
    const std::optional<std::size_t> at = under();
    if (at && !(*_items)[*at].menu.empty())
      frame.commands().send(std::string((*_items)[*at].menu));
  }

  // Onto another Item that moves as the one pressed does, past a few pixels from the
  // press. The move is the one the press found, as the Items may have changed since, as
  // a press on a close mark closes its tab the frame after.
  void release(VP::Cook &frame) {
    const bool undragged = glm::distance(_pointer, _from) <= drag_from;
    if (std::string pressed = std::exchange(_pressing, {});
        !pressed.empty() && (_waiting ? undragged : !_grabbing.empty()))
      run(frame, std::move(pressed));
    _grabbing.clear();
    const std::string moving = std::exchange(_moving, {});
    const std::optional<std::size_t> onto = under();
    if (moving.empty() || !onto || glm::distance(_pointer, _from) <= drag_from)
      return;
    const std::string_view there = (*_items)[*onto].move;
    const std::string_view word = last_word(moving);
    const std::string_view other = last_word(there);
    if (there == moving || word.size() == moving.size() || other.size() == there.size() ||
        std::string_view(moving).substr(0, moving.size() - word.size()) !=
            there.substr(0, there.size() - other.size()))
      return;
    frame.commands().send(std::format("{} {}", moving, other));
  }

  // The last word of a line, in quotes with its blanks, as the command port parts it;
  // none for a blank line.
  static std::string_view last_word(std::string_view line) {
    const std::vector<std::string_view> words = VP::words_in(line);
    return words.empty() ? std::string_view() : words.back();
  }

  // Of two Rects that hold the point, the later is drawn over the other, so it answers;
  // none for none.
  std::optional<std::size_t> under() const {
    for (std::size_t at = std::min(_items->size(), _rects->size()); at-- > 0;)
      if (VP_VIEW::contains((*_rects)[at], _pointer))
        return at;
    return std::nullopt;
  }

  // The command and the move are copied first, since what it runs may change the Items.
  // A press on a close mark drags nothing.
  void press(VP::Cook &frame, std::uint32_t presses) {
    const std::optional<std::size_t> at = under();
    _moving.clear();
    _grabbing.clear();
    _pressing.clear();
    _waiting = false;
    _from = _pointer;
    if (!at)
      return;
    const VP_VIEW::Item &item = (*_items)[*at];
    const bool marked =
        *at < _marks->size() && VP_VIEW::contains((*_marks)[*at], _pointer);
    if (!marked) {
      _moving = item.move;
      _grabbing = item.grab;
    }
    // With twice=maximize, a double click's second press on an Item maximizes the panel
    // the hit is in, but on its close mark, which sends its close alone, so tab after tab
    // closed at one place maximizes nothing.
    std::string command = marked                            ? item.close
                          : presses == 2 && !_twice.empty() ? _twice
                                                            : item.command;
    if (command.empty())
      return;
    *_sent_at = (*_rects)[*at];
    // One with a grab runs its line once let go undragged: a project tab's would show its
    // desk at the press, and a drag would then drop that desk beside itself. With waits,
    // every one does, so a press that drags, as on a panel's strip, which its docking
    // drags, runs no line: a graph's tab, whose words cd where they name, stays put.
    _waiting = _grabbing.empty() && _waits;
    if (!_grabbing.empty() || _waiting)
      _pressing = std::move(command);
    else
      run(frame, std::move(command));
  }

  void run(VP::Cook &frame, std::string command) {
    if (_typed)
      _held.push_back(std::move(command));
    else
      send(frame, command);
  }

  // A press runs its line as typed, as a key's chord and a menu's line do (hand_on);
  // with typed=no, as it is.
  void send(VP::Cook &frame, const std::string &line) const {
    if (!_typed)
      return static_cast<void>(frame.commands().send(line));
    hand_on(frame, line);
  }

  // Past a few pixels from the press and off every Item, once: what takes it then, as a
  // docking the desk, follows the pointer from there.
  void drag_out(VP::Cook &frame) {
    if (_grabbing.empty() || glm::distance(_pointer, _from) <= drag_from || under())
      return;
    frame.commands().send(std::exchange(_grabbing, {}));
  }

  // Once as the pointer comes onto an Item, so resting on it sends nothing more. Where an
  // Item whose line it sends shows, by a press or its hover, is handed on, so what that
  // opens drops right under it, as a menubar button's list of its kind's panels.
  void hover(VP::Cook &frame) {
    const std::optional<std::size_t> at = under();
    if (at == _hovered)
      return;
    _hovered = at;
    if (!at)
      return;
    const VP_VIEW::Item &item = (*_items)[*at];
    if (item.hover.empty() || (item.current && item.hover != item.command))
      return;
    *_sent_at = (*_rects)[*at];
    frame.commands().send(item.hover);
  }

  const VP_VIEW::Items *_items = nullptr;
  const VP_VIEW::Rects *_rects = nullptr;
  const VP_VIEW::Rects *_marks = nullptr;
  VP_VIEW::Rect *_sent_at = nullptr;   // where the Item whose line it sent last shows
  std::string _twice;                  // a double click's line, the node after it
  bool _typed = true;                  // a press goes through the terminal's type
  bool _hold = false;                  // it holds the pointer while its Rects show
  bool _waits = false;                 // a press's line waits for a let-go undragged
  bool _waiting = false;               // the line pressing waits so, with no grab
  glm::vec2 _pointer{};                // as the events so far left it
  std::optional<std::size_t> _hovered; // the Item the pointer is on, as last seen
  std::string _moving;                 // the move of the Item pressed, until let go
  std::string _grabbing;               // its grab, until let go or sent
  std::string _pressing;               // the line of one with a grab, until let go
  glm::vec2 _from{};                   // where that press was
  std::vector<std::string> _held;      // the lines this frame's presses run at the next
};

} // namespace

VP_OPERATOR(Hit);
