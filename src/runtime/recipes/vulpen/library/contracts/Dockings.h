#pragma once

#include "contracts/Item.h"
#include "runtime/Operator.h"

#include <string>
#include <string_view>
#include <vector>

namespace VP_VIEW {

// "Then are they glad because they be quiet; so he bringeth them unto their desired
// haven." Psalm 107:30

// A docking a docking part is, as the docking node that answers the panel commands
// reaches it: a command has one owner, so one node registers them and hands each line to
// the docking seating the panel the line names, or for a kind or none, to the one holding
// the keys, however many dockings a view holds, as a desk each. Each answers as if it
// had registered the command itself.
class Docking {
public:
  // The docking node.
  virtual const std::string &name() const = 0;
  // Whether a node is one of its own, which it seats or a panel it seats holds: a node
  // inside the node it sits in, for one sitting inside another, as a desk's.
  virtual bool owns(std::string_view node) const = 0;
  // Whether its panels show, as its area has room.
  virtual bool shown() const = 0;
  // A button a panel it seats, lit while it shows, as its own buttons hand them on.
  virtual const Items &buttons() const = 0;
  // The buttons of the panels of a kind it seats several of, which its one button for
  // them lists, as panel list opens them; none for a kind it seats one or none of.
  virtual Items listed(std::string_view kind) const = 0;
  // panel move, move grab, lines, hide, show, maximize and focus, on this docking.
  virtual void move(VP::Call &call) = 0;
  virtual void grab(VP::Call &call, const std::string &node) = 0;
  virtual void lines(VP::Call &call, const std::string &panel) = 0;
  virtual void hide(VP::Call &call, const std::string &panel) = 0;
  virtual void show(VP::Call &call, const std::string &panel) = 0;
  virtual void maximize(VP::Call &call, const std::string &panel) = 0;
  virtual void focus(VP::Call &call, std::string_view word) = 0;
  // panel tab next, or previous, of the panel of it holding the keys.
  virtual void show_beside(VP::Call &call, bool previous) = 0;
  // Whether the node with the keys is one of its own, though the panel holding it hides.
  virtual bool holds_keys() const = 0;
  // panel close, on this docking.
  virtual void close(VP::Call &call, const std::string &panel, bool force) = 0;
  // After a line that may have added or taken nodes: it keeps which of the nodes beside
  // it are copies it added, where a rebuild of its part reads them.
  virtual void name_added(VP::Call &) {}

protected:
  ~Docking() = default;
};

// The dockings of a view, as a chain of docking nodes hands them on, each adding itself
// to those it was handed.
using Dockings = std::vector<Docking *>;

} // namespace VP_VIEW
