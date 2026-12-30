#pragma once

#include <string>

namespace VP_VIEW {

// "And if I go and prepare a place for you, I will come again, and receive you unto
// myself; that where I am, there ye may be also." John 14:3

// Where a graph is, as its tab and its panel's button name it: the folder of what it
// shows, absolute: a folder shown in place of a view, or the folder of the node whose
// inside shows (RV08), or of the view shown; empty for none. And that node, by its name,
// as two nodes may share a folder, and the start view's its view's; empty at a view's top
// and in a folder. And which graph, by its node, as a view seats several: a terminal it
// reaches runs the lines its presses and menus hand on, but keeps a folder of its own,
// which cd typed there moves. And the terminal linked with it, by its node, as its linked
// param names one there is (shared/Links.h), whose prompt is this folder in place of its
// own, so both are at one place; empty for none.
struct Place {
  std::string folder;
  std::string node;
  std::string graph;
  std::string linked;
};

} // namespace VP_VIEW
