#pragma once

#include "runtime/Operator.h"

#include <optional>
#include <string>
#include <vector>

namespace VP_VIEW {

// "In the midst of the street of it, and on either side of the river, was there the tree
// of life, which bare twelve manner of fruits, and yielded her fruit every month: and the
// leaves of the tree were for the healing of the nations." Revelation 22:2

// A tree a folders part is, as the tree node that answers tree show reaches it: a command
// has one owner, so one node registers it and hands each line to the tree in focus, or
// the one in focus last, of the desk shown, however many trees a view seats.
class Tree {
public:
  // The tree node, as the focus names it.
  virtual const std::string &name() const = 0;
  // tree show, on this tree.
  virtual void show_path(VP::Call &call) = 0;
  // The view its desk is for, : the start view, as its project param names it; none for
  // one of no desk. Its desk shows while that view, or one inside it, is current.
  virtual const std::optional<std::string> &project() const = 0;

protected:
  ~Tree() = default;
};

// The trees of a view, as a chain of tree nodes hands them on, each adding itself to
// those it was handed.
using Trees = std::vector<Tree *>;

} // namespace VP_VIEW
