#pragma once

#include "runtime/Operator.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace VP_VIEW {

struct Place;

// "Nathanael saith unto him, Whence knowest thou me? Jesus answered and said unto him,
// Before that Philip called thee, when thou wast under the fig tree, I saw thee."
// John 1:48

// A graph a graph part is, as the graph node that answers the graph's commands reaches
// it: a command has one owner, so one node registers them and hands each line to the
// graph in focus, or whose terminal is, or the one of those in focus last, of the desk
// shown, however many graphs a view seats. Each answers as if it had registered the
// command itself.
class Graph {
public:
  // The graph node, as the focus names it.
  virtual const std::string &name() const = 0;
  // Whether the focus is on it, or on a terminal its place reaches, as a line typed
  // there acts on the graph the prompt shows.
  virtual bool focused(std::string_view focus) const = 0;
  // Where it is, as its terminal's prompt shows it.
  virtual const Place &place() const = 0;
  // The file where the boxes it shows are kept, whether it saved it since asked last,
  // which asking clears, and what another graph saved of it, which it takes as its own:
  // the last of the chain asks each graph every frame and hands a save on, so no save
  // writes over a box another graph showing the file moved (A01).
  virtual const std::string &ini() const = 0;
  virtual bool saved() = 0;
  virtual void take(std::string_view text) = 0;
  // select, selected, select find, cd, graph show and arrange, on this graph.
  virtual void select(VP::Call &call) = 0;
  virtual void selected(VP::Call &call) = 0;
  virtual void find(VP::Call &call) = 0;
  virtual void cd(VP::Call &call) = 0;
  virtual void show_path(VP::Call &call) = 0;
  virtual void arrange(VP::Call &call) = 0;
  // The view its desk is for, : the start view, as its project param names it; none for
  // a graph following every view current. Its desk shows while that view is current.
  virtual const std::optional<std::string> &project() const = 0;
  // graph pin, on this graph: an image a node of the view it shows makes, kept in view in
  // the output panel of its desk.
  virtual void pin(VP::Call &call) = 0;
  // graph preview, on this graph: the image a node makes, or a file's rows, shown behind
  // its box's rows, or hidden again.
  virtual void preview(VP::Call &call) = 0;
  // The kind of panel its app shows it in, as its kind param names it, else graph: the
  // docking part's rules for graphs hold for the panels of that kind (RV07).
  virtual std::string_view kind() const = 0;

protected:
  ~Graph() = default;
};

// The graphs of a view, as a chain of graph nodes hands them on, each adding itself to
// those it was handed.
using Graphs = std::vector<Graph *>;

} // namespace VP_VIEW
