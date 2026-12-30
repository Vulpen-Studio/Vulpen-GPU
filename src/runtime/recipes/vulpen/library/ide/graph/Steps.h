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

// The step of its view's frame each node's pass runs in, by its cost, counted from 1. Two
// things part a step from the next. A barrier: all of the steps before are done, and what
// they wrote is seen, before a pass of the next begins. Or the end of a draw into an
// image, whose render pass makes every later shader wait for that image and for nothing
// else, by a dependency of its own, which no cost counts as a barrier. Nothing parts the
// passes of one step, which the GPU may run at once (V10). Counted in the order a frame
// records a view's passes: as the costs come, the draws into its window after the rest. A
// node whose compute runs several times a frame is in the step its last run is in, as
// what it makes is whole there.
class Steps {
public:
  // As a rebuild leaves the view: which nodes draw into its window; and whether that is
  // Vulpen's own, as the start view's, whose draws always wait for the work before them,
  // by a barrier no cost counts.
  void follow(const VP::View &view, std::span<const VP::Cost> costs, bool own_window) {
    _passes.clear();
    for (const VP::Cost &cost : costs) {
      const VP::Node *const node = view.node(cost.node);
      const bool draw = node && VP::holds_stage(*node, VP::vertex_stage);
      _passes.push_back(!cost.runs                     ? Into::none
                        : !draw                        ? Into::buffers
                        : into_window(view, cost.node) ? Into::window
                                                       : Into::image);
    }
    _own_window = own_window;
    _of.assign(costs.size(), 0);
    _whole.clear();
  }

  // This frame's. A view that rests, as nothing shows it, keeps the barriers of the last
  // frame it ran; one that ran none since its nodes changed counts none, and its steps
  // are unknown, but for a view of one pass, which runs in step 1, or of draws alone,
  // which no barrier parts.
  void count(std::span<const VP::Cost> costs) {
    const auto barriers = [](const VP::Cost &cost) { return cost.barriers != 0; };
    if (!_own_window && std::ranges::none_of(costs, barriers) &&
        std::ranges::find(_passes, Into::buffers) != _passes.end() &&
        std::ranges::count_if(costs, &VP::Cost::runs) > 1)
      return;
    _whole.clear();
    bool drawn = false; // an image, since the last step began
    const auto part = [&](std::uint32_t placed) {
      if (_whole.empty())
        _whole.push_back(0);
      else if (placed == 0 && drawn)
        _whole.push_back(_whole.back());
      else
        for (; placed != 0; --placed)
          _whole.push_back(last());
      drawn = false;
    };
    const auto take = [&](std::size_t at) {
      if (costs[at].barriers != 0 || drawn || _whole.empty())
        part(costs[at].barriers);
      _of[at] = last();
      drawn = _passes[at] == Into::image;
    };
    for (std::size_t at = 0; at < costs.size(); ++at)
      if (_passes[at] == Into::buffers || _passes[at] == Into::image)
        take(at);
    if (_own_window && !_whole.empty() &&
        std::ranges::find(_passes, Into::window) != _passes.end())
      part(1);
    for (std::size_t at = 0; at < costs.size(); ++at)
      if (_passes[at] == Into::window)
        take(at);
  }

  // A cost's, 0 for one with no pass or not known yet.
  std::uint32_t of(std::size_t cost) const {
    return _of[cost];
  }

  // How many of the first steps a barrier makes sure are done before this one, 0 for
  // none. Of those from there up to it, only the draws into images are.
  std::uint32_t whole(std::uint32_t step) const {
    return _whole[step - 1];
  }

  // How many the view's frame takes; 0 for none known.
  std::uint32_t last() const {
    return static_cast<std::uint32_t>(_whole.size());
  }

private:
  // What a cost's pass writes: none for a node with no pass; a dispatch's buffers, and
  // the images it stores into; or what a draw renders into.
  enum class Into : std::uint8_t { none, buffers, image, window };

  std::vector<Into> _passes;         // by cost
  std::vector<std::uint32_t> _of;    // by cost
  std::vector<std::uint32_t> _whole; // by step
  bool _own_window = false;
};

} // namespace
