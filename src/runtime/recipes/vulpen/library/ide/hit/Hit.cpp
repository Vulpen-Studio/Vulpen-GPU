#include "contracts/Item.h"
#include "contracts/Rect.h"
#include "runtime/Operator.h"
#include "shared/Connections.h"
#include "shared/HandOn.h"
#include "shared/Params.h"
#include "shared/Presented.h"
#include "shared/Strip.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "And Jesus, immediately knowing in himself that virtue had gone out of him, turned him
// about in the press, and said, Who touched my clothes?" Mark 5:30

// How many frames after a drag was let go over a strip a tab that comes to it goes where
// it was let go, as the one a panel dropped there brings: no more than the port takes a
// part's line in as the answer of a person's (Commands.cpp), so undo takes back both.
constexpr std::uint64_t coming_frames = 3;

// Finds the Rect under the pointer, and a press there sends the command of the Item
// shown in it: rects[i] is where items[i] shows, as a list hands them on; a press on its
// close mark, where marks[i] is, sends its close command instead. The pointer coming onto
// an Item that is not current sends its hover, as a menu's word opens the words after
// it, and a right press sends its menu. Handed the strip its Items stand in, it sorts
// them as they are dragged along it. One dragged off them all sends its grab once, as a
// project tab gives its desk to a docking to drop, its line waiting for a let-go
// undragged; in a panel's strip one dragged off the strip gives the docking that tab, and
// a drag of the strip beside its tabs the panel. Connecting it makes anything laid out as
// Rects pressable, so no drawing part reads the pointer, and what is drawn is what is
// pressed.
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
    const std::string drags = node.param<std::string>("drags");
    check_word("drags", drags, {"yes", "no"});
    const std::string twice = node.param<std::string>("twice");
    check_word("twice", twice, {"maximize", "none"});
    _name = node.name();
    _view = node.view_name();
    const std::string panel = _name.substr(0, _name.rfind('.'));
    _drags = drags == "yes" && docked(node.view(), panel)
                 ? std::format("{}: panel move grab {}", _view, panel)
                 : std::string();
    _twice =
        twice == "maximize" ? std::format("panel maximize {}", panel) : std::string();
    _items = &node.input<VP_VIEW::Items>("items");
    _rects = &node.input<VP_VIEW::Rects>("rects");
    _marks = &node.input<VP_VIEW::Rects>("marks");
    _strip = connected(node.view(), _name, "strip") ? &node.input<VP_VIEW::Rect>("strip")
                                                    : nullptr;
    _over = connected(node.view(), _name, "over") ? &node.input<VP_VIEW::Rects>("over")
                                                  : nullptr;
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
    take_in(frame);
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
      } else if (event.kind == VP::Event::Kind::focus && !event.down) {
        drop_none();
      }
    }
  }

  void context(VP::Cook &frame) const {
    const std::optional<std::size_t> at = under();
    if (at && !(*_items)[*at].menu.empty())
      frame.commands().send(std::string((*_items)[*at].menu));
  }

  // The window lost the focus, and lets go of the button next, which nobody did: what was
  // dragged stays where it was, as the docking-pointer part has it.
  void drop_none() {
    _moving.clear();
    _grabbing.clear();
    _dragged.clear();
    _pressing.clear();
    _away = false;
  }

  // Past a few pixels from the press, over the strip: the tab pressed goes between the
  // two it is let go between, and one pressed elsewhere waits to come there (take_in).
  // The tab is the one the press found, as the Items may have changed since, as a press
  // on a close mark closes its tab the frame after.
  void release(VP::Cook &frame) {
    const bool undragged = glm::distance(_pointer, _from) <= drag_from;
    if (std::string pressed = std::exchange(_pressing, {});
        !pressed.empty() && (_waiting ? undragged : !_grabbing.empty()))
      run(frame, std::move(pressed));
    _grabbing.clear();
    _dragged.clear();
    const std::string moving = std::exchange(_moving, {});
    const bool away = std::exchange(_away, false);
    if (undragged || !_strip || !VP_VIEW::contains(*_strip, _pointer))
      return;
    if (away)
      return wait_for_tabs(frame);
    const std::span<const VP_VIEW::Item> items = sorted_of(*_items);
    const auto dragged = std::ranges::find_if(items, [&](const VP_VIEW::Item &item) {
      return !moving.empty() && (item.key.empty() ? item.move : item.key) == moving;
    });
    if (dragged == items.end())
      return;
    const auto from = static_cast<std::size_t>(dragged - items.begin());
    std::vector<std::size_t> sequence = shown_order(frame, items);
    const std::optional<Resorted> going =
        going_to(items, *_rects, sequence, from, _strip->offset.x, _pointer.x);
    if (!going)
      return;
    if (going->onto) {
      frame.commands().send(
          std::format("{} {}", moving, last_word(items[*going->onto].move)));
      return;
    }
    // Typed, as a drop of a panel is, so undo takes it back as a step of its own.
    const std::vector<std::string> put{items[from].key};
    if (const std::string line =
            order_line(frame, keys_put(items, sequence, going->gap.before, put));
        !line.empty())
      frame.commands().send_typed(line, {});
  }

  // The Items as the list that shows them orders them, by the param of that node, which
  // hands this one where each shows.
  std::vector<std::size_t> shown_order(VP::Cook &frame,
                                       std::span<const VP_VIEW::Item> items) const {
    std::vector<std::size_t> sequence;
    const VP::View &view = frame.view();
    const VP::Node *const list = view.node(list_of(view));
    const VP::Param *const order = list ? list->param(order_param) : nullptr;
    in_order(
        items, order ? split_names(order->value) : std::vector<std::string>(), sequence);
    return sequence;
  }

  std::string list_of(const VP::View &view) const {
    const VP::Connection *const shown = connection_into(view, _name, "rects");
    return shown ? shown->from.node : std::string();
  }

  // The keys of the strip's tabs as it shows them, those put standing before the tab at a
  // place in its sequence, or last at its end.
  static std::vector<std::string> keys_put(std::span<const VP_VIEW::Item> items,
                                           std::span<const std::size_t> sequence,
                                           std::size_t before,
                                           const std::vector<std::string> &put) {
    std::vector<std::string> keys;
    for (std::size_t at = 0; at <= sequence.size(); ++at) {
      if (at == before)
        keys.insert(keys.end(), put.begin(), put.end());
      if (at == sequence.size())
        break;
      if (const std::string &key = items[sequence[at]].key;
          !key.empty() && std::ranges::find(put, key) == put.end())
        keys.push_back(key);
    }
    return keys;
  }

  // The line that has the list show its tabs in an order; none with no list.
  std::string order_line(VP::Cook &frame, const std::vector<std::string> &keys) const {
    const std::string list = list_of(frame.view());
    return list.empty() ? std::string()
                        : std::format("{}: {}",
                                      _view,
                                      set_line(list, order_param, joined_names(keys)));
  }

  // Something dragged from elsewhere was let go over the strip: the tabs there now, as
  // they show, and between which of them that was, for those it brings; and of those
  // their content orders, their moves and the one after that place.
  void wait_for_tabs(VP::Cook &frame) {
    const std::span<const VP_VIEW::Item> items = sorted_of(*_items);
    const std::vector<std::size_t> sequence = shown_order(frame, items);
    const Gap gap = gap_at(items, *_rects, sequence, _strip->offset.x, _pointer.x);
    _coming = Coming{.until = frame.index() + coming_frames};
    for (std::size_t at = 0; at < sequence.size(); ++at)
      if (const std::string &key = items[sequence[at]].key; !key.empty()) {
        _coming->before += at < gap.before ? 1 : 0;
        _coming->keys.push_back(key);
      }
    for (const VP_VIEW::Item &item : items)
      _coming->moves.push_back(item.move);
    if (gap.before < sequence.size())
      _coming->onto = items[sequence[gap.before]].move;
  }

  // The tabs that came since go where the drag was let go, in the order they came in, the
  // others as they stood, or one its content orders by its move: an answer to the line
  // that brought them, so undo takes back both. Nothing where they came there by
  // themselves, and none once a few frames passed.
  void take_in(VP::Cook &frame) {
    if (!_coming)
      return;
    const std::span<const VP_VIEW::Item> items = sorted_of(*_items);
    if (const auto moved = std::ranges::find_if(
            items,
            [&](const VP_VIEW::Item &item) {
              return item.key.empty() && moves_alike(item.move, _coming->onto) &&
                     std::ranges::find(_coming->moves, item.move) == _coming->moves.end();
            });
        moved != items.end()) {
      const std::string onto = std::move(_coming->onto);
      _coming.reset();
      frame.commands().send(std::format("{} {}", moved->move, last_word(onto)));
      return;
    }
    std::vector<std::string> now;
    std::vector<std::string> came;
    for (const std::size_t at : shown_order(frame, items))
      if (const std::string &key = items[at].key; !key.empty()) {
        now.push_back(key);
        if (std::ranges::find(_coming->keys, key) == _coming->keys.end())
          came.push_back(key);
      }
    if (came.empty()) {
      if (frame.index() >= _coming->until)
        _coming.reset();
      return;
    }
    std::vector<std::string> keys = std::move(_coming->keys);
    keys.insert(keys.begin() + static_cast<std::ptrdiff_t>(_coming->before),
                came.begin(),
                came.end());
    _coming.reset();
    if (const std::string line = order_line(frame, keys); keys != now && !line.empty())
      frame.commands().send(line);
  }

  // Of two Rects that hold the point, the later is drawn over the other, so it answers;
  // none for none, and none where a Rect drawn over them all holds it, which answers
  // there itself: a menu's third column that opened leftwards, over its first.
  std::optional<std::size_t> under() const {
    if (_over && std::ranges::any_of(*_over, [&](const VP_VIEW::Rect &rect) {
          return VP_VIEW::contains(rect, _pointer);
        }))
      return std::nullopt;
    for (std::size_t at = std::min(_items->size(), _rects->size()); at-- > 0;)
      if (VP_VIEW::contains((*_rects)[at], _pointer))
        return at;
    return std::nullopt;
  }

  // What names an Item among those of a strip, however its label changes: its tab's key,
  // else that one's move, else its label, and which of the tab's words it is; a button at
  // the strip's end, its place.
  std::pair<std::string, std::size_t> name_of(std::size_t at) const {
    if ((*_items)[at].end)
      return {std::string(), at};
    const std::size_t first = tab_of(*_items, at);
    const VP_VIEW::Item &tab = (*_items)[first];
    return {!tab.key.empty()    ? tab.key
            : !tab.move.empty() ? tab.move
                                : tab.label,
            at - first};
  }

  // The command and the move are copied first, since what it runs may change the Items.
  // A press on a close mark drags nothing.
  void press(VP::Cook &frame, std::uint32_t presses) {
    const std::optional<std::size_t> at = under();
    _moving.clear();
    _grabbing.clear();
    _dragged.clear();
    _pressing.clear();
    _waiting = false;
    _coming.reset();
    _from = _pointer;
    _away = _strip && !VP_VIEW::contains(*_strip, _pointer);
    if (presses <= 1)
      _first = {};
    if (!at) {
      if (_strip && !_away)
        _dragged = _drags;
      return;
    }
    const VP_VIEW::Item &item = (*_items)[*at];
    const bool marked =
        *at < _marks->size() && VP_VIEW::contains((*_marks)[*at], _pointer);
    if (!marked) {
      const VP_VIEW::Item &tab = (*_items)[tab_of(*_items, *at)];
      _moving = tab.key.empty() ? tab.move : tab.key;
      _grabbing = item.grab;
      if (_strip && !_drags.empty() && !tab.end)
        _dragged = tab_word(tab).empty()
                       ? _drags
                       : std::format("{} {}", _drags, VP::quoted(tab_word(tab)));
    }
    // A line a press sends may move the tabs along under the pointer, so the presses
    // after it in a row are on what they first pressed: a close mark one comes onto so
    // closes nothing, and in a panel's strip another tab or button, or another word of
    // the same tab, as once the one pressed went, does nothing.
    std::pair<std::string, std::size_t> named = name_of(*at);
    if (presses <= 1) {
      _first = std::move(named);
      _first_marked = marked;
    } else if (marked ? !_first_marked
                      : !_twice.empty() && (_first_marked || named != _first)) {
      _moving.clear();
      _grabbing.clear();
      _dragged.clear();
      return;
    }
    // With twice=maximize, a double click's second press on a tab maximizes the panel the
    // hit is in, but on its close mark, which sends its close alone, so tab after tab
    // closed at one place maximizes nothing; a button at the strip's end has its own line
    // each time, as one that goes round what it may be set to.
    std::string command = marked                                         ? item.close
                          : presses == 2 && !_twice.empty() && !item.end ? _twice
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

  // A press's line runs at the next cook, once the focus the press gave has taken effect,
  // as a docking part gives a panel's content the keys at a press on its strip and the
  // keys part hands them over at its cook: a tab's line then acts on what the tab names.
  // With typed=no at once, as a menu's word does: the menus hand the line it ends to the
  // terminal themselves, and its press must reach them in the frame the press shuts them.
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
  // docking the desk, follows the pointer from there. A panel's tab goes once off the
  // strip, where it moves among the others, and the panel, by its strip, at once.
  void drag_out(VP::Cook &frame) {
    if (glm::distance(_pointer, _from) <= drag_from)
      return;
    if (!_grabbing.empty() && !under())
      frame.commands().send(std::exchange(_grabbing, {}));
    if (!_dragged.empty() && (_moving.empty() || !VP_VIEW::contains(*_strip, _pointer)))
      frame.commands().send(std::exchange(_dragged, {}));
  }

  // Whether a dock seats a panel, so a docking part moves it: its bar's room comes from a
  // dock's split.
  static bool docked(const VP::View &view, std::string_view panel) {
    const VP::Connection *const room =
        connection_into(view, std::format("{}.bar", panel), "area");
    return room && room->from.node.ends_with(".split");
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
  const VP_VIEW::Rect *_strip = nullptr; // the strip it sorts its Items in; none for none
  const VP_VIEW::Rects *_over = nullptr; // what is drawn over its Rects; none for none
  VP_VIEW::Rect *_sent_at = nullptr;     // where the Item whose line it sent last shows
  std::string _name;
  std::string _view;                   // the one it runs in, where an order's line goes
  std::string _twice;                  // a double click's line, the node after it
  std::string _drags;                  // the line giving a docking its panel, or none
  bool _typed = true;                  // a press goes through the terminal's type
  bool _hold = false;                  // it holds the pointer while its Rects show
  bool _waits = false;                 // a press's line waits for a let-go undragged
  bool _waiting = false;               // the line pressing waits so, with no grab
  glm::vec2 _pointer{};                // as the events so far left it
  std::optional<std::size_t> _hovered; // the Item the pointer is on, as last seen
  std::string _moving;                 // the key or move of the tab pressed, till let go
  bool _away = false;                  // the press was past its strip, till let go
  // The first of the presses in a row: the tab it was on, which of its words, and whether
  // on its close mark.
  std::pair<std::string, std::size_t> _first;
  bool _first_marked = false;
  std::string _grabbing;          // its grab, until let go or sent
  std::string _dragged;           // the line giving a docking it, or its panel, so too
  std::string _pressing;          // the line of one with a grab, until let go
  glm::vec2 _from{};              // where that press was
  std::vector<std::string> _held; // the lines this frame's presses run at the next
  // The tabs of the strip as something dragged there was let go, as it showed them, by
  // their keys, how many of them stood before that place, and the last frame one that
  // comes goes there; and by their moves, with that of the one after it; none for none.
  struct Coming {
    std::uint64_t until = 0;
    std::size_t before = 0;
    std::vector<std::string> keys;
    std::vector<std::string> moves;
    std::string onto;
  };
  std::optional<Coming> _coming;
};

} // namespace

VP_OPERATOR(Hit);
