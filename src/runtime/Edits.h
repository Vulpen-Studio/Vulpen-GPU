#pragma once

#include "runtime/Operator.h"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace VP {

class Commands;
class ViewLookup;
struct Child;
struct Connection;
struct Endpoint;
struct Node;

// "Blotting out the handwriting of ordinances that was against us, which was contrary to
// us, and took it out of the way, nailing it to his cross;" Colossians 2:14

// The primitive edits, which are the manifest's own words: node add, remove and set,
// connect and disconnect, param set and unset, view add and view close. Loading a view
// runs its lines through them, so a typed edit and a loaded one change a view alike.
//
// Each edit throws naming the mistake and leaves the view as it was (A02), so a view
// only ever holds whole nodes, and connections between them that form no cycle.
class Edits final : public CommandHandler {
public:
  // Registers the edits; each changes the view the lookup finds.
  Edits(Commands &commands, ViewLookup &views);

  // One node word, as a manifest line or a word=value argument gives it.
  static void word(Node &node, std::string_view key, std::string_view value);
  // node.port, where the node's name may hold the names of the nodes it is inside, or
  // view: for the window of a view this one hosts, or of one beside it.
  static Endpoint endpoint(std::string_view text);
  static void add(View &view, Node node);
  static void child(View &view, Child child);
  // beside: the views hosted beside an app's view, whose windows a connection may take
  // while both are hosted, as a GUI presents a project; a manifest names none of them
  // (V03), so a project has none (ViewLookup::beside).
  static void
  connect(View &view, Connection connection, std::span<const std::string> beside = {});
  // The edits, a line each, that make the view from into to, as a restart carries an
  // app's view: as it is, not as the edits that made it ran, which may name a view a
  // save since rewrote its host without (V08). Each line is checked by running it on a
  // copy of from, and by views, when given, as the command port's replace checks a line.
  // Throws naming what keeps lines from making it exactly: a value no line carries,
  // which only a manifest gives, or an order the moves do not reach, as some where a
  // node goes before one it is inside with others between, naming the first way they
  // leave it unlike to. beside: as connect takes it.
  static std::vector<std::string> lines(const View &from,
                                        const View &to,
                                        std::span<const std::string> beside,
                                        ViewLookup *views);

private:
  void command(Call &call) override;
  void let_go(std::string_view view, bool force);
  void warn(std::string_view view);

  Commands &_port; // which says where each edit comes from, and its view
  ViewLookup &_views;
  std::vector<Command> _commands; // one per edit, in the order they register
  // The view the last view close warned of, and what the session had kept then.
  std::string _warned;
  std::size_t _warned_at = 0;
};

} // namespace VP
