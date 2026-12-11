#include "contracts/Item.h"
#include "contracts/Rect.h"
#include "runtime/Operator.h"
#include "shared/Ini.h"
#include "shared/Params.h"
#include "shared/Words.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "And Jesus, immediately knowing in himself that virtue had gone out of him, turned him
// about in the press, and said, Who touched my clothes?" Mark 5:30

constexpr float drag_from = 8.0f; // pixels the pointer goes from a press before it drags

// Finds the Rect under the pointer, and a press there sends the command of the Item
// shown in it: rects[i] is where items[i] shows, as a list hands them on; a press on its
// close mark, where marks[i] is, sends its close command instead. The pointer coming onto
// an Item that is not current sends its hover, as a menu's word opens the words after
// it. An Item dragged onto another, both with a move, sends its move with the other's
// last word after it, as a tab moves among its strip's; one dragged off them all sends
// its grab once, as a project tab gives its desk to a docking to drop; a right press on
// one sends its menu, as a tab's opens what to do with it. Connecting it makes anything
// laid out as Rects pressable, so no drawing part reads the pointer, and what is drawn is
// what is pressed. A press's line runs at the next cook, once the focus the press gave
// has taken effect, as a docking part gives a panel's content the keys at a press on its
// strip and the keys part hands them over at its cook: a tab's line then acts on what
// the tab names. With typed=no a press sends its command at once, as it is, as a menu's
// word does: the menus hand the line it ends to the terminal themselves, and its press
// must reach them in the frame the press shuts them.
class Hit final : public VP::Operator {
  void bind(VP::Bind &node) override {
    const std::string typed = node.param<std::string>("typed");
    check_word("typed", typed, {"yes", "no"});
    _typed = typed != "no";
    _items = &node.input<VP_VIEW::Items>("items");
    _rects = &node.input<VP_VIEW::Rects>("rects");
    _marks = &node.input<VP_VIEW::Rects>("marks");
  }

  // The lines the presses of the frame before held go first. Then the events, in the
  // order they came, so a press is tested where the pointer was then.
  void cook(VP::Cook &frame) override {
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
          press(frame);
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
    _grabbing.clear();
    const std::string moving = std::exchange(_moving, {});
    const std::optional<std::size_t> onto = under();
    if (moving.empty() || !onto || glm::distance(_pointer, _from) <= drag_from)
      return;
    const std::string_view there = (*_items)[*onto].move;
    const std::size_t word = moving.rfind(' ');
    const std::size_t other = there.rfind(' ');
    if (there == moving || word == std::string::npos || other == std::string_view::npos ||
        std::string_view(moving).substr(0, word) != there.substr(0, other))
      return;
    frame.commands().send(std::format("{} {}", moving, there.substr(other + 1)));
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
  void press(VP::Cook &frame) {
    const std::optional<std::size_t> at = under();
    _moving.clear();
    _grabbing.clear();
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
    std::string command = marked ? item.close : item.command;
    if (command.empty())
      return;
    if (_typed)
      _held.push_back(std::move(command));
    else
      send(frame, command);
  }

  // A press runs its line as typed, as a key's chord and a menu's line do, so the
  // terminal shows it and what it answers, and undo takes it back as one step; with no
  // terminal, the log shows its answer (RV10). With typed=no, as it is.
  void send(VP::Cook &frame, const std::string &line) const {
    VP::CommandPort &commands = frame.commands();
    if (!_typed)
      return static_cast<void>(commands.send(line));
    const bool terminal = registered(type_command, commands.usages());
    const std::string sent = typed_line(line, terminal, commands.current());
    if (terminal)
      commands.send(sent);
    else if (const std::string answer = commands.send_typed(sent, {}); !answer.empty())
      frame.log(VP::Level::info, answer);
  }

  // Past a few pixels from the press and off every Item, once: what takes it then, as a
  // docking the desk, follows the pointer from there.
  void drag_out(VP::Cook &frame) {
    if (_grabbing.empty() || glm::distance(_pointer, _from) <= drag_from || under())
      return;
    frame.commands().send(std::exchange(_grabbing, {}));
  }

  // Once as the pointer comes onto an Item, so resting on it sends nothing more.
  void hover(VP::Cook &frame) {
    const std::optional<std::size_t> at = under();
    if (at == _hovered)
      return;
    _hovered = at;
    if (at && !(*_items)[*at].current && !(*_items)[*at].hover.empty())
      frame.commands().send(std::string((*_items)[*at].hover));
  }

  const VP_VIEW::Items *_items = nullptr;
  const VP_VIEW::Rects *_rects = nullptr;
  const VP_VIEW::Rects *_marks = nullptr;
  bool _typed = true;                  // a press goes through the terminal's type
  glm::vec2 _pointer{};                // as the events so far left it
  std::optional<std::size_t> _hovered; // the Item the pointer is on, as last seen
  std::string _moving;                 // the move of the Item pressed, until let go
  std::string _grabbing;               // its grab, until let go or sent
  glm::vec2 _from{};                   // where that press was
  std::vector<std::string> _held;      // the lines this frame's presses run at the next
};

} // namespace

VP_OPERATOR(Hit);
