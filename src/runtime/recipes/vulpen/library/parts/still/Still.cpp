#include "contracts/Rect.h"
#include "contracts/Still.h"
#include "contracts/Typed.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Connections.h"
#include "shared/Params.h"

#include <cstdint>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

// "And he arose, and rebuked the wind, and said unto the sea, Peace, be still. And the
// wind ceased, and there was a great calm." Mark 4:39

constexpr std::string_view picture = "picture"; // the port its shader copies from
constexpr std::string_view held_port = "held";  // and stores the frame into
constexpr std::string_view hold_key = "space";
constexpr std::string_view hold_param = "hold"; // yes while it holds a frame

// Holds a frame of its picture still, for a person to look at while what draws it goes
// on, for as long as its hold param says yes: it copies the picture into held, and the
// image held reaches shows it in place of the picture. Space, while its host has the
// focus, or a double click in its area, sends the line that sets the param, and either
// again the one that unsets it, so whoever lists the param, as a bar's button, says that
// a frame is held and lets it go (V06). Its host is the node its host param names, or
// else the node its held reaches, as the image showing the frame. The frame is of what
// wrote the picture then, as a project's window, and stays while that writes it: through
// the picture's connection going and coming back, and while its area has no room, as in
// perform mode. Another writer's picture, or a change of the window's size, as held is
// made anew then, empty, is held from its first frame.
class Still final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _name = node.name();
    _view = node.view_name();
    _host = host_of(node);
    const std::string hold = node.param<std::string>(hold_param, "no");
    check_word(hold_param, hold, {"yes", "no"});
    _holds = hold == "yes";
    _area = &node.input<VP_VIEW::Rect>("area");
    _typed = &node.input<VP_VIEW::Typed>("typed");
    _still = &node.output<VP_VIEW::Still>("still");
    _shoot = node.value<std::uint32_t>("shoot");
  }

  // With no writer reaching its picture, as a pane no deck shows, keys and presses ask
  // nothing, so they never let go of a frame held before. What they ask holds from this
  // frame on, the param the line sets saying the same from the next.
  void cook(VP::Cook &frame) override {
    follow(frame.view());
    const bool asked = keys() != presses(frame) && !_from.node.empty();
    if (asked)
      _holds = !_holds;
    if (!_holds || frame.resolution() != _size)
      _held_of.reset();
    _size = frame.resolution();
    // Its shader copies the picture only the frame it shoots, so it reads none else.
    const bool shoots =
        _holds && !_from.node.empty() && !(_held_of && same(*_held_of, _from));
    if (shoots)
      _held_of = _from;
    else
      frame.unread(picture);
    _still->holds = _held_of && same(*_held_of, _from);
    frame.set(_shoot, static_cast<std::uint32_t>(shoots));
    if (asked)
      frame.commands().send(std::format("{}: param {} {} {}{}",
                                        _view,
                                        _holds ? "set" : "unset",
                                        _name,
                                        hold_param,
                                        _holds ? " yes" : ""));
  }

  std::string host_of(VP::Bind &node) const {
    if (node.sets("host"))
      return node.param<std::string>("host");
    if (const VP::Connection *const held = connection_from(node.view(), _name, held_port);
        held && !held->to.empty())
      return held->to.front().node;
    throw std::runtime_error(
        std::format("{} names no host param, nor does its held reach a node", _name));
  }

  static bool same(const VP::Endpoint &one, const VP::Endpoint &other) {
    return one.node == other.node && one.port == other.port;
  }

  // Whether the host's keys ask an odd number of times: space pressed, not repeated.
  bool keys() {
    if (_typed->focus != _host)
      _held = false;
    bool asked = false;
    for (const VP::Event &event : _typed->to(_host))
      if (event.kind == VP::Event::Kind::key && event.name == hold_key) {
        asked = asked != (event.down && !_held);
        _held = event.down;
      }
    return asked;
  }

  // Whether double clicks in its area ask an odd number of times, each tested where the
  // pointer was as it came.
  bool presses(VP::Cook &frame) {
    bool asked = false;
    for (const VP::Event &event : frame.input().events())
      if (event.kind == VP::Event::Kind::pointer)
        _pointer = event.at;
      else if (event.kind == VP::Event::Kind::button && event.name == "left" &&
               event.down && event.presses == 2 && VP_VIEW::contains(*_area, _pointer))
        asked = !asked;
    return asked;
  }

  // The writer of the connection that reaches its picture; copied only as it changes, so
  // a frame allocates nothing for it.
  void follow(const VP::View &view) {
    const VP::Connection *const reaching = connection_into(view, _name, picture);
    const VP::Endpoint *const from = reaching ? &reaching->from : nullptr;
    if (from ? !same(*from, _from) : !_from.node.empty())
      _from = from ? *from : VP::Endpoint{};
  }

  std::string _host; // the node whose keys it reads, as the focus names it
  std::string _name;
  std::string _view; // the one it runs in, which its lines change
  const VP_VIEW::Rect *_area = nullptr;
  const VP_VIEW::Typed *_typed = nullptr;
  VP_VIEW::Still *_still = nullptr;
  VP::Value<std::uint32_t> _shoot;
  VP::Endpoint _from;   // what reaches its picture, as the frame before saw it
  glm::uvec2 _size{};   // the window's, as the frame before had it
  glm::vec2 _pointer{}; // as the events so far left it
  bool _held = false;   // space down, as the host's keys left it
  bool _holds = false;  // as its param says, or the line sent this frame
  // What wrote the frame held; none while none is.
  std::optional<VP::Endpoint> _held_of;
};

} // namespace

VP_OPERATOR(Still);
