#include "contracts/Rect.h"
#include "contracts/Typed.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Params.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "No man taketh it from me, but I lay it down of myself. I have power to lay it down,
// and I have power to take it again. This commandment have I received of my Father."
// John 10:18

constexpr std::array<std::string_view, 2> halves{"first", "second"};
constexpr std::string_view area_port = "area";
constexpr std::string_view typed_port = "typed"; // the keys part's, for the focus

// Whether the Rect a node's port hands on reaches the node named: along each connection
// into a node's area, as a dock hands its halves on and a panel's bar its rest.
bool reaches(const VP::View &view,
             std::string_view node,
             std::string_view port,
             std::string_view wanted) {
  std::vector<std::string_view> reached;
  const auto take = [&](const VP::Connection &connection) {
    for (const VP::Endpoint &to : connection.to)
      if (to.port == area_port && std::ranges::find(reached, to.node) == reached.end())
        reached.push_back(to.node);
  };
  for (const VP::Connection &connection : view.connections)
    if (connection.from.node == node && connection.from.port == port)
      take(connection);
  for (std::size_t at = 0; at < reached.size(); ++at) {
    if (reached[at] == wanted)
      return true;
    for (const VP::Connection &connection : view.connections)
      if (connection.from.node == reached[at])
        take(connection);
  }
  return false;
}

// Hands the Rect its area gives to one of two halves, the one its shown param names, and
// none to the other, which does no work, as a panel shows one of the contents it holds;
// the param is set by a line, so a save keeps it and a replay repeats it (V08). While its
// host connects the keys part's typed, the half holding the node with the keys shows, in
// the frame the keys go there, as a desk shows once its project gets them. The keys then
// say which half shows, so a replay of the focus lines repeats it, and nothing is set
// (C02); with the keys in neither half, the half shown last stays, a rebuild too: the
// param's half shows as a line sets it anew.
class Switch final : public VP::Operator {
  void bind(VP::Bind &node) override {
    const std::string shown = node.param<std::string>("shown");
    check_word("shown", shown, {halves[0], halves[1]});
    if (std::exchange(_named, shown) != shown) // none named, the first, as at the start
      _shown = shown == halves[1] ? 1 : 0;
    // The view a desk holding it is for, which the modes part reads from the view, as a
    // desk's lines give it, to show the first half of the one of a project's desk.
    node.sets("project");
    _name = node.name();
    const bool typed = std::ranges::any_of(
        node.view().connections, [&](const VP::Connection &connection) {
          return std::ranges::any_of(connection.to, [&](const VP::Endpoint &to) {
            return to.node == _name && to.port == typed_port;
          });
        });
    _typed = typed ? &node.input<VP_VIEW::Typed>(typed_port) : nullptr;
    _followed.reset(); // a rebuild may have moved the node with the keys
    _area = &node.input<VP_VIEW::Rect>("area");
    _halves = {&node.output<VP_VIEW::Rect>(halves[0]),
               &node.output<VP_VIEW::Rect>(halves[1])};
  }

  // The half with the keys is found again only as they move or the view is rebuilt, so a
  // frame allocates nothing for it (CPP10).
  void cook(VP::Cook &frame) override {
    if (_typed && _followed != _typed->focus) {
      _followed = _typed->focus;
      for (std::size_t half = 0; half < halves.size(); ++half)
        if (!_typed->focus.empty() &&
            reaches(frame.view(), _name, halves[half], _typed->focus))
          _shown = half;
    }
    *_halves[_shown] = *_area;
    *_halves[1 - _shown] = {};
  }

  std::size_t _shown = 0;
  std::string _named; // its shown param, as it bound last
  std::string _name;
  const VP_VIEW::Typed *_typed = nullptr; // while its host connects it
  std::optional<std::string> _followed;   // the focus it showed the half of
  const VP_VIEW::Rect *_area = nullptr;
  std::array<VP_VIEW::Rect *, 2> _halves{};
};

} // namespace

VP_OPERATOR(Switch);
