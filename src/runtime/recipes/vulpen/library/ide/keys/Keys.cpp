#include "contracts/Typed.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Connections.h"
#include "shared/HandOn.h"
#include "shared/Ini.h"
#include "shared/Words.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "I am he that liveth, and was dead; and, behold, I am alive for evermore, Amen; and
// have the keys of hell and of death." Revelation 1:18

constexpr std::string_view keymap_file = "keymap.ini";
constexpr std::string_view typed_port = "typed";
// The keys a chord holds while it presses its last, as the input port names them; a bit
// each, in this order, in what a chord holds.
constexpr std::array<std::string_view, 4> modifiers{"shift", "control", "alt", "super"};

using Held = std::uint32_t;

// A keymap line: the keys held, the key pressed, and the line it sends.
struct Chord {
  Held held = 0;
  std::string key;
  std::string command;
};

// A modifier's bit; none for any other key.
std::optional<Held> modifier(std::string_view key) {
  const auto found = std::ranges::find(modifiers, key);
  if (found == modifiers.end())
    return std::nullopt;
  return Held{1} << (found - modifiers.begin());
}

// The keys held and the key pressed, joined by +, as control+s; from the second
// character, so a chord may press + itself, as control++ does.
Chord chord_of(std::string_view text, const VP::InputPort &input) {
  Chord chord;
  for (std::size_t plus = text.find('+', 1); plus != std::string_view::npos;
       plus = text.find('+', 1)) {
    const std::optional<Held> bit = modifier(text.substr(0, plus));
    if (!bit)
      throw std::runtime_error(
          std::format("{} is no key a chord holds: shift, control, alt or super",
                      text.substr(0, plus)));
    chord.held |= *bit;
    text.remove_prefix(plus + 1);
  }
  if (modifier(text))
    throw std::runtime_error(std::format(
        "{} only holds: a chord ends in the key it presses, as control+s", text));
  if (!input.names_key(text))
    throw std::runtime_error(
        std::format("{} is no key a chord presses: one named by the character it prints "
                    "without shift, as l, or as enter, f1 and the like, as the input "
                    "command names it",
                    text));
  chord.key = text;
  return chord;
}

// The = between a chord and its line: an = at the start or after a + is the key the
// chord presses, as in control+= = zoom in.
std::size_t equals_of(std::string_view text) {
  std::size_t equals = text.find('=');
  while (equals != std::string_view::npos && (equals == 0 || text[equals - 1] == '+'))
    equals = text.find('=', equals + 1);
  return equals;
}

// Each row binds a chord to the line it sends, as control+s = write. Whether a command
// takes the line is asked as the chord is pressed, as the panels whose commands a
// keymap names may come after it, or go; one that none takes is refused then, naming
// its cause. That is later than A02 asks, since at load it would refuse good rows; the
// command sweep checks the rows the repository keeps.
std::vector<Chord> chords_of(std::string_view keymap,
                             const VP::InputPort &input,
                             std::string_view file = keymap_file) {
  std::vector<Chord> chords;
  for (const Row &row : rows_of(keymap)) {
    const std::string_view text = row.text;
    const std::size_t equals = equals_of(text);
    try {
      if (equals == std::string_view::npos)
        throw std::runtime_error("a line is a chord, = and the line it sends");
      Chord chord = chord_of(VP::trim(text.substr(0, equals)), input);
      chord.command = VP::trim(text.substr(equals + 1));
      if (std::ranges::any_of(chords, [&](const Chord &given) {
            return given.held == chord.held && given.key == chord.key;
          }))
        throw std::runtime_error(
            std::format("{} is given twice", VP::trim(text.substr(0, equals))));
      chords.push_back(std::move(chord));
    } catch (const std::runtime_error &mistake) {
      throw std::runtime_error(std::format("{}:{}: {}", file, row.line, mistake.what()));
    }
  }
  return chords;
}

// One owner for where a key goes: a keymap chord runs the line it binds in the terminal,
// through its type, as if typed there, so the terminal shows it and what it answers, or
// as it is with no terminal, the log showing the answer; any other key, and text, goes
// to the node in focus, so a key does nothing a typed command cannot.
// Its focus param, if set, names the node that has the focus at first, and the focus
// command moves it, or with no node leaves no node in focus, when the keys go to a node
// that reads those no node in focus takes. The keymap is read again once it changes; a
// mistake in it stops the node, naming the line (A02), but one saved into it later is an
// error in the log, and the chords stay, as a keyboard gone could not mend it.
class Keys final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _focus = node.command("focus [<node>]",
                          "sends the keys and text no chord takes to a node that reads "
                          "them from the keys part; with none, to no node in focus");
    _name = node.name();
    _view = node.view_name();
    _start = node.param<std::string>("focus", "");
    // The app's keymap, from the folder of the node's view, as the ide keeps its own
    // (RV07); with none, keymap.ini in the node's folder.
    const std::filesystem::path keymap =
        node.sets("keymap")
            ? node.view().file.parent_path() / node.param<std::string>("keymap")
            : std::filesystem::path(keymap_file);
    _keymap_name = keymap.filename().string();
    _keymap = node.file(keymap.string());
    _typed = &node.output<VP_VIEW::Typed>(typed_port);
  }

  // The events go first, so a node stopped by its keymap hands on none again.
  void cook(VP::Cook &frame) override {
    _typed->events.clear();
    const std::string_view keymap = frame.files().text(_keymap);
    if (!_read || keymap != *_read) {
      try {
        _chords = chords_of(keymap, frame.input(), _keymap_name);
      } catch (const std::runtime_error &mistake) {
        if (!_read)
          throw;
        frame.log(VP::Level::error,
                  std::format("{}; the keys stay as they were", mistake.what()));
      }
      _read.emplace(keymap);
    }
    give_focus(frame);
    const std::span<const VP::Event> events = frame.input().events();
    _waiting.insert(_waiting.end(), events.begin(), events.end());
    bool refocus = false;
    std::size_t routed = 0;
    while (routed < _waiting.size() && route(frame, _waiting[routed], refocus))
      ++routed;
    _waiting.erase(_waiting.begin(),
                   _waiting.begin() + static_cast<std::ptrdiff_t>(routed));
  }

  // A focus line takes effect here, before the keys are handed on, so every node that
  // reads them in a frame finds the same node in focus. The param, if set, gives the
  // focus at the start, unless a line gave it first, as a script may; a rebuild leaves
  // it. The
  // modifiers held go down again for the node taking it, as their presses went to the
  // one before, so control held from the control+f that opened a find bar still holds
  // there, as control+v then pastes.
  void give_focus(VP::Cook &frame) {
    if (!_started && !_next && !_start.empty())
      frame.commands().send(std::format("focus {}", _start));
    _started = true;
    if (!_next)
      return;
    _typed->focus = *std::exchange(_next, std::nullopt);
    for (std::size_t bit = 0; bit < modifiers.size(); ++bit)
      if ((_held >> bit & 1u) != 0)
        _typed->events.push_back({.kind = VP::Event::Kind::key,
                                  .down = true,
                                  .name = std::string(modifiers[bit])});
  }

  // False for what waits for the next frame, with all that came after it, so each lands
  // in the order it came: a key after a press, which may give another node the focus, or
  // after a chord, whose line may move it, or escape, with which the node in focus may
  // let it go; and a chord after keys handed on, whose line would run before the node in
  // focus took them. The window losing focus lets every modifier and chord's key go,
  // since their release then reaches no window.
  bool route(VP::Cook &frame, const VP::Event &event, bool &refocus) {
    if (event.kind == VP::Event::Kind::focus && !event.down) {
      _held = 0;
      _chorded.clear();
    }
    refocus = refocus || (event.kind == VP::Event::Kind::button && event.down);
    if (event.kind != VP::Event::Kind::key && event.kind != VP::Event::Kind::text)
      return true;
    if (refocus)
      return false;
    if (event.kind == VP::Event::Kind::key && repeated(event))
      return true;
    const Chord *const chord =
        event.kind == VP::Event::Kind::key ? chord_pressed(event) : nullptr;
    if (chord && !_typed->events.empty())
      return false;
    if (chord) {
      hand_on(frame, chord->command);
      _chorded.push_back(event.name);
    } else
      _typed->events.push_back(event);
    refocus = chord || (event.kind == VP::Event::Kind::key && event.down &&
                        event.name == "escape");
    return true;
  }

  // A chord runs once a press: a key held down, as the system repeats it, sends down
  // again and again, which would run a toggle's line twice, as f1 going to perform mode
  // and back while filling the monitor held the frames. Those repeats go nowhere until
  // the key goes up, which goes on as any other key.
  bool repeated(const VP::Event &key) {
    const auto at = std::ranges::find(_chorded, key.name);
    if (at == _chorded.end())
      return false;
    if (key.down)
      return true;
    _chorded.erase(at);
    return false;
  }

  // The chord the key presses, if any. A modifier only changes what is held, and goes on
  // as any other key.
  const Chord *chord_pressed(const VP::Event &key) {
    if (const std::optional<Held> bit = modifier(key.name)) {
      _held = key.down ? _held | *bit : _held & ~*bit;
      return nullptr;
    }
    const auto chord = std::ranges::find_if(_chords, [&](const Chord &each) {
      return each.held == _held && each.key == key.name;
    });
    return key.down && chord != _chords.end() ? &*chord : nullptr;
  }

  // Only a node that reads what this one hands on takes the focus, so a misspelt name is
  // refused, naming those that do, rather than leaving every key unread.
  // The nodes that read its keys are in its own view, whichever view the line addressed.
  void command(VP::Call &call) override {
    if (!call.is(_focus))
      return;
    call.no_step(); // where a person looks, as a switch
    if (call.arguments().empty()) {
      _next.emplace();
      return;
    }
    const std::string_view node = call.arguments().front();
    std::string readers;
    if (const VP::Connection *const out =
            connection_from(*call.view(_view), _name, typed_port))
      for (const VP::Endpoint &to : out->to) {
        if (to.node == node) {
          _next.emplace(node);
          return;
        }
        readers += std::format("{}{}", readers.empty() ? "" : ", ", to.node);
      }
    throw std::runtime_error(
        std::format("{} reads no keys from {}; {}",
                    node,
                    _name,
                    readers.empty() ? "no node does" : "these do: " + readers));
  }

  VP::Command _focus;
  std::string _name;
  std::string _view;                // the one it runs in
  std::string _start;               // the node its focus param names, if set
  bool _started = false;            // whether the param gave the focus yet
  std::optional<std::string> _next; // the node a focus line gave, for the next frame
  VP::File _keymap;
  std::string _keymap_name;         // as a mistake in it names it
  std::optional<std::string> _read; // the keymap read last
  std::vector<Chord> _chords;
  Held _held = 0;                  // the modifiers down now
  std::vector<std::string> _chorded; // the keys down whose chord ran, till they go up
  std::vector<VP::Event> _waiting; // from the first that waits, for the next frame
  VP_VIEW::Typed *_typed = nullptr;
};

} // namespace

VP_OPERATOR(Keys);
