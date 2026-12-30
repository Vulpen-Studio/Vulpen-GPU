#pragma once

#include "runtime/Operator.h"
#include "runtime/View.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

// Only Heat.h includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: which step of its view's frame
// each node's pass runs in.
namespace {

// "The steps of a good man are ordered by the LORD: and he delighteth in his way."
// Psalm 37:23

// Whether a node's pass draws into its view's window: its own .frag's color, or of a node
// holding a .vert alone, that of the node holding the .frag its varyings go to, which no
// connection takes to an image.
bool into_window(const VP::View &view, std::string_view name) {
  const auto windowed = [&](const VP::Node &node) {
    return VP::holds_stage(node, VP::fragment_stage) &&
           std::ranges::none_of(view.connections, [&](const VP::Connection &connection) {
             return connection.from.node == node.name &&
                    (node.color.empty() || connection.from.port == node.color);
           });
  };
  const VP::Node *const node = view.node(name);
  if (!node || !VP::holds_stage(*node, VP::vertex_stage))
    return false;
  if (VP::holds_stage(*node, VP::fragment_stage))
    return windowed(*node);
  return std::ranges::any_of(view.connections, [&](const VP::Connection &connection) {
    return connection.from.node == name &&
           std::ranges::any_of(connection.to, [&](const VP::Endpoint &to) {
             const VP::Node *const reader = view.node(to.node);
             return reader && !VP::holds_stage(*reader, VP::vertex_stage) &&
                    windowed(*reader);
           });
  });
}

// The step of its view's frame each node's pass runs in, by its cost, counted from 1. A
// barrier parts a step from the next: all of the steps before are done, and what they
// wrote is seen, before a pass of the next begins; and nothing parts the passes of one
// step, which the GPU may run at once (V10). Counted from the barriers of the costs, in
// the order a frame records a view's passes: as the costs come, the draws into its window
// after the rest. A node whose compute runs several times a frame is in the step its
// last run is in, as what it makes is whole there.
class Steps {
public:
  // As a rebuild leaves the view: which nodes draw into its window; and whether that is
  // Vulpen's own, as the start view's, whose draws always wait for the work before them,
  // by a barrier no cost counts.
  void follow(const VP::View &view, std::span<const VP::Cost> costs, bool own_window) {
    _windowed.clear();
    for (const VP::Cost &cost : costs)
      _windowed.push_back(cost.runs && into_window(view, cost.node));
    _own_window = own_window;
    _of.assign(costs.size(), 0);
    _last = 0;
  }

  // This frame's. A view that rests, as nothing shows it, keeps the barriers of the last
  // frame it ran; one that ran none since its nodes changed counts none, and its steps
  // are unknown, but for a view of one pass, which runs in step 1.
  void count(std::span<const VP::Cost> costs) {
    const auto barriers = [](const VP::Cost &cost) { return cost.barriers != 0; };
    if (!_own_window && std::ranges::none_of(costs, barriers) &&
        std::ranges::count_if(costs, &VP::Cost::runs) > 1)
      return;
    _last = 0;
    const auto take = [&](bool window) {
      for (std::size_t at = 0; at < costs.size(); ++at)
        if (costs[at].runs && _windowed[at] == window) {
          _last = _last == 0 ? 1 : _last + costs[at].barriers;
          _of[at] = _last;
        }
    };
    take(false);
    if (_own_window && _last != 0 &&
        std::ranges::find(_windowed, true) != _windowed.end())
      ++_last;
    take(true);
  }

  // A cost's, 0 for one with no pass or not known yet.
  std::uint32_t of(std::size_t cost) const {
    return _of[cost];
  }

  // How many the view's frame takes; 0 for none known.
  std::uint32_t last() const {
    return _last;
  }

private:
  std::vector<bool> _windowed;    // by cost
  std::vector<std::uint32_t> _of; // by cost
  std::uint32_t _last = 0;
  bool _own_window = false;
};

} // namespace
