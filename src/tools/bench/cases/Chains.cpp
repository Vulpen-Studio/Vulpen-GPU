#include "shared/Chains.h"

#include "runtime/Edits.h"
#include "runtime/Text.h"
#include "tools/bench/Bench.h"
#include "tools/bench/Worlds.h"

#include <algorithm>
#include <format>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// The library's shared/Chains.h: the chains a desk's parts form, which the desks part
// joins and closes and the docking part splices. The view is an ide's desks as their
// lines leave them: wave's, life's, which split its graph into a copy, and the start
// view's, cli, whose members are the heads; each graph hands its chain on to its
// desk's docking too, and the dockings' chain goes on to the room's. A row that edits
// shows the lines, then the heads of the chain they leave, as the lines run on the view.

namespace VP::bench {

namespace {

using worlds::connection;
using worlds::node;

constexpr std::string_view graphs = "graphs";
constexpr std::string_view dockings = "dockings";

View desks() {
  View made{.name = "ide"};
  for (const char *desk : {"wave", "life", "cli"})
    for (const char *each : {"graph.graph", "docking"})
      made.nodes.push_back(node(std::format("ide.desks.{}.{}", desk, each)));
  made.nodes.push_back(node("ide.desks.life.graph2.graph"));
  made.nodes.push_back(node("ide.room.docking"));
  made.connections = {
      connection("wave.graphs",
                 "ide.desks.wave.graph.graph.graphs",
                 {"ide.desks.wave.docking.graphs", "ide.desks.life.graph2.graph.before"}),
      connection("life.graph2-graphs",
                 "ide.desks.life.graph2.graph.graphs",
                 {"ide.desks.life.graph.graph.before"}),
      connection("life.graphs",
                 "ide.desks.life.graph.graph.graphs",
                 {"ide.desks.life.docking.graphs", "ide.desks.cli.graph.graph.before"}),
      connection("cli.graphs",
                 "ide.desks.cli.graph.graph.graphs",
                 {"ide.desks.cli.docking.graphs"}),
      connection("wave.dockings",
                 "ide.desks.wave.docking.dockings",
                 {"ide.desks.life.docking.before"}),
      connection("life.dockings",
                 "ide.desks.life.docking.dockings",
                 {"ide.desks.cli.docking.before"}),
      connection("desks-dockings",
                 "ide.desks.cli.docking.dockings",
                 {"ide.room.docking.before"})};
  return made;
}

// The view with the connection of the name given replaced by one from the port given to
// those given.
View rewired(View view,
             const std::string &name,
             const std::string &from,
             std::vector<std::string> to) {
  std::erase_if(view.connections,
                [&](const Connection &each) { return each.name == name; });
  view.connections.push_back(connection(name, from, std::move(to)));
  return view;
}

// As desks(), but life's desk laid from its file, its copy inside it, and not yet
// joined, wave's handing on to cli's: life's graph and cli's are both heads.
View unjoined() {
  return rewired(
      rewired(desks(),
              "wave.graphs",
              "ide.desks.wave.graph.graph.graphs",
              {"ide.desks.wave.docking.graphs", "ide.desks.cli.graph.graph.before"}),
      "life.graphs",
      "ide.desks.life.graph.graph.graphs",
      {"ide.desks.life.docking.graphs"});
}

// As desks(), but life's graph hands the chain back to wave's, so walks loop.
View looped() {
  return rewired(desks(),
                 "life.graphs",
                 "ide.desks.life.graph.graph.graphs",
                 {"ide.desks.wave.graph.graph.before"});
}

// A line run on the view, as the edits run it: a connection named again from the port
// it is from takes the readers given beside its own; a node removed takes each end
// inside it, and each connection it writes or leaves reading none. Refused, the row
// says why.
void run(View &view, const std::string &line) {
  const std::vector<std::string_view> words = VP::words_in(line);
  if (words.size() == 4 && words[0] == "node" && words[1] == "remove") {
    const auto inside = [&](const Endpoint &end) { return within(end.node, words[3]); };
    for (Connection &each : view.connections)
      std::erase_if(each.to, inside);
    std::erase_if(view.connections, [&](const Connection &each) {
      return inside(each.from) || each.to.empty();
    });
    std::erase_if(view.nodes,
                  [&](const Node &each) { return within(each.name, words[3]); });
  } else if (words.size() == 2 && words[0] == "disconnect") {
    if (std::erase_if(view.connections,
                      [&](const Connection &each) { return each.name == words[1]; }) == 0)
      throw std::runtime_error(std::format("no connection is named {}", words[1]));
  } else {
    Connection made{.name = std::string(words.at(1)),
                    .from = Edits::endpoint(words.at(2))};
    const auto had = std::ranges::find(view.connections, made.name, &Connection::name);
    if (had != view.connections.end() && had->from.text() == made.from.text()) {
      made.to = had->to;
      view.connections.erase(had);
    }
    for (const std::string_view to : std::span(words).subspan(3))
      made.to.push_back(Edits::endpoint(to));
    Edits::connect(view, std::move(made));
  }
}

// The lines, then the heads of the chain of the port given they leave, from the members
// named, as the lines run on the view; or the first line refused and why.
std::string ran(View view,
                const std::vector<std::string> &lines,
                std::string_view port,
                const std::vector<std::string> &members,
                Names &names) {
  for (const std::string &line : lines)
    try {
      run(view, line);
    } catch (const std::exception &failure) {
      return std::format("{} -> {} refused: {}",
                         show(lines, names),
                         escaped(line),
                         escaped(failure.what()));
    }
  std::vector<std::string> staying;
  for (const std::string &member : members)
    if (std::ranges::any_of(view.nodes,
                            [&](const Node &each) { return each.name == member; }))
      staying.push_back(member);
  return std::format("{} -> heads {}",
                     show(lines, names),
                     show(chain_heads(view, staying, port), names));
}

// Every docking of the desks, and the room's.
std::vector<std::string> every_docking() {
  return {"ide.desks.wave.docking",
          "ide.desks.life.docking",
          "ide.desks.cli.docking",
          "ide.room.docking"};
}

// Every graph of the desks.
std::vector<std::string> every_graph() {
  return {"ide.desks.wave.graph.graph",
          "ide.desks.life.graph2.graph",
          "ide.desks.life.graph.graph",
          "ide.desks.cli.graph.graph"};
}

} // namespace

void cases(Bench &bench) {
  bench.check("Chains.h/chain_next", [](Rows &rows) {
    for (const auto &[member, port] :
         std::vector<std::pair<std::string, std::string_view>>{
             {"ide.desks.wave.graph.graph", graphs},
             {"ide.desks.life.graph.graph", graphs},
             {"ide.desks.cli.graph.graph", graphs},
             {"ide.desks.cli.docking", dockings},
             {"ide.room.docking", dockings},
             {"ide.desks.wave.graph.graph", dockings},
             {"nowhere", graphs}})
      rows.row(std::format("{} by {} -> {}",
                           escaped(member),
                           port,
                           escaped(chain_next(desks(), member, port))));
  });

  bench.check("Chains.h/chain_previous", [](Rows &rows) {
    for (const std::string_view member : {"ide.desks.wave.graph.graph",
                                          "ide.desks.life.graph2.graph",
                                          "ide.desks.cli.graph.graph",
                                          "ide.room.docking",
                                          "nowhere"})
      rows.row(std::format(
          "{} -> {}", escaped(member), escaped(chain_previous(desks(), member))));
  });

  bench.check("Chains.h/chain_head", [](Rows &rows) {
    for (const auto &[what, view, member, port] :
         std::vector<std::tuple<std::string, View, std::string, std::string_view>>{
             {"desks", desks(), "ide.desks.wave.graph.graph", graphs},
             {"desks", desks(), "ide.desks.cli.graph.graph", graphs},
             {"desks", desks(), "ide.desks.wave.docking", dockings},
             {"desks", desks(), "nowhere", graphs},
             {"unjoined", unjoined(), "ide.desks.life.graph2.graph", graphs},
             {"looped", looped(), "ide.desks.wave.graph.graph", graphs}})
      rows.row(std::format("{}, {} -> {}",
                           what,
                           escaped(member),
                           escaped(chain_head(view, member, port))));
  });

  bench.check("Chains.h/chain_heads", [](Rows &rows) {
    for (const auto &[what, view] : std::vector<std::pair<std::string, View>>{
             {"desks", desks()}, {"unjoined", unjoined()}, {"looped", looped()}})
      rows.row(std::format("{} -> {}",
                           what,
                           show(chain_heads(view, every_graph(), graphs), rows.names())));
    rows.row(
        std::format("none -> {}", show(chain_heads(desks(), {}, graphs), rows.names())));
  });

  bench.check("Chains.h/chain_to", [](Rows &rows) {
    for (const auto &[what, view, last] :
         std::vector<std::tuple<std::string, View, std::string>>{
             {"desks", desks(), "ide.desks.cli.graph.graph"},
             {"desks", desks(), "ide.desks.life.graph.graph"},
             {"desks", desks(), "ide.room.docking"},
             {"desks", desks(), "nowhere"},
             {"unjoined", unjoined(), "ide.desks.life.graph.graph"},
             {"looped", looped(), "ide.desks.life.graph.graph"}})
      rows.row(std::format(
          "{}, {} -> {}", what, escaped(last), show(chain_to(view, last), rows.names())));
  });

  bench.check("Chains.h/chain_first_within", [](Rows &rows) {
    for (const auto &[what, view, member, node] :
         std::vector<std::tuple<std::string, View, std::string, std::string>>{
             {"desks", desks(), "ide.desks.life.graph.graph", "ide.desks.life"},
             {"desks", desks(), "ide.desks.cli.graph.graph", "ide.desks.cli"},
             {"desks", desks(), "ide.desks.cli.graph.graph", "ide.desks"},
             {"desks", desks(), "nowhere", "ide.desks"},
             {"looped", looped(), "ide.desks.life.graph.graph", "ide.desks"}})
      rows.row(std::format("{}, {} within {} -> {}",
                           what,
                           escaped(member),
                           escaped(node),
                           escaped(chain_first_within(view, member, node))));
  });

  // From the member a desk's lines name, the desk's last: life's copy leads on to its
  // graph, which hands on past the desk; a copy that took the bare name, spliced before
  // the last, leads on to that.
  bench.check("Chains.h/chain_last_within", [](Rows &rows) {
    View renamed =
        rewired(rewired(desks(),
                        "life.graph2-graphs",
                        "ide.desks.life.graph2.graph.graphs",
                        {"ide.desks.life.graph3.graph.before"}),
                "wave.graphs",
                "ide.desks.wave.graph.graph.graphs",
                {"ide.desks.wave.docking.graphs", "ide.desks.life.graph2.graph.before"});
    renamed.nodes.push_back(node("ide.desks.life.graph3.graph"));
    renamed.connections.push_back(connection("life.graph3-graphs",
                                             "ide.desks.life.graph3.graph.graphs",
                                             {"ide.desks.life.graph.graph.before"}));
    for (const auto &[what, view, member, port, node] : std::vector<
             std::tuple<std::string, View, std::string, std::string_view, std::string>>{
             {"desks", desks(), "ide.desks.life.graph2.graph", graphs, "ide.desks.life"},
             {"desks", desks(), "ide.desks.life.graph.graph", graphs, "ide.desks.life"},
             {"desks", desks(), "ide.desks.wave.graph.graph", graphs, "ide.desks"},
             {"desks", desks(), "ide.desks.cli.docking", dockings, "ide.desks"},
             {"desks", desks(), "nowhere", graphs, "ide.desks"},
             {"renamed",
              renamed,
              "ide.desks.life.graph2.graph",
              graphs,
              "ide.desks.life"},
             {"looped", looped(), "ide.desks.wave.graph.graph", graphs, "ide.desks"}})
      rows.row(std::format("{}, {} within {} -> {}",
                           what,
                           escaped(member),
                           escaped(node),
                           escaped(chain_last_within(view, member, port, node))));
  });

  // Life's desk joins at the front, from its last to the chain's first, as the desks
  // part joins a project's; a port no connection leaves yet takes a connection of the
  // name given; a join that would loop is refused.
  bench.check("Chains.h/chain_joining", [](Rows &rows) {
    View alone = unjoined();
    std::erase_if(alone.connections,
                  [](const Connection &each) { return each.name == "life.graphs"; });
    for (const auto &[what, view, from, to] :
         std::vector<std::tuple<std::string, View, std::string, std::string>>{
             {"unjoined",
              unjoined(),
              "ide.desks.life.graph.graph",
              "ide.desks.wave.graph.graph"},
             {"life's graph alone",
              alone,
              "ide.desks.life.graph.graph",
              "ide.desks.wave.graph.graph"},
             {"desks",
              desks(),
              "ide.desks.cli.graph.graph",
              "ide.desks.wave.graph.graph"}})
      rows.row(std::format("{}: {}",
                           what,
                           ran(view,
                               {chain_joining(view, from, graphs, to, "joined")},
                               graphs,
                               every_graph(),
                               rows.names())));
  });

  // A copy goes in before a desk's last, which keeps the chain's commands where it was
  // the head; what reached the last's before reaches the copy's, the desk before still
  // reading its own.
  bench.check("Chains.h/chain_splicing", [](Rows &rows) {
    for (const auto &[desk, before] : std::vector<std::pair<std::string, std::string>>{
             {"life", "ide.desks.life.graph.graph"},
             {"cli", "ide.desks.cli.graph.graph"},
             {"wave", "ide.desks.wave.graph.graph"}}) {
      View view = desks();
      const std::string copy = std::format("ide.desks.{}.graph3.graph", desk);
      view.nodes.push_back(node(copy));
      std::vector<std::string> members = every_graph();
      members.push_back(copy);
      const std::vector<std::string> lines = chain_splicing(
          view, copy, graphs, before, std::format("{}.graph3-graphs", desk));
      rows.row(
          std::format("{}: {}", desk, ran(view, lines, graphs, members, rows.names())));
    }
  });

  // A desk goes, a kind of one goes, a copy goes, and a desk's last goes while its copy
  // stays, which takes on the desk's own readers; at the chain's end, nothing hands on.
  // A member is beside the run while it is within the desk the row names.
  bench.check("Chains.h/chain_closing", [](Rows &rows) {
    for (const auto &[what, going, desk] :
         std::vector<std::tuple<std::string, std::vector<std::string>, std::string>>{
             {"life's desk", {"ide.desks.life"}, "ide.desks.life"},
             {"life's graphs",
              {"ide.desks.life.graph", "ide.desks.life.graph2"},
              "ide.desks.life"},
             {"life's copy", {"ide.desks.life.graph2", ""}, "ide.desks.life"},
             {"life's last", {"ide.desks.life.graph"}, "ide.desks.life"},
             {"wave's desk", {"ide.desks.wave"}, "ide.desks.wave"},
             {"cli's graph", {"ide.desks.cli.graph"}, "ide.desks.cli"},
             {"nothing", {}, "ide.desks.cli"}}) {
      View view = desks();
      const std::vector<std::string> members =
          chain_to(view, chain_head(view, "ide.desks.wave.graph.graph", graphs));
      std::vector<std::string> lines =
          chain_closing(view, members, graphs, going, [&](std::string_view member) {
            return within(member, desk);
          });
      for (const std::string &node : going)
        if (!node.empty())
          lines.insert(lines.begin(), std::format("node remove keep {}", node));
      rows.row(std::format(
          "{}: {}", what, ran(view, lines, graphs, every_graph(), rows.names())));
    }
    // The dockings' chain as the desks part walks it, up to the desks' last, cli's, which
    // hands on to the room's: a desk going hands its before to the one before it, and the
    // start desk going, as it is laid anew, hands the room's before to no other desk, as
    // its files connect that again.
    for (const auto &[what, going, desk] :
         std::vector<std::tuple<std::string, std::vector<std::string>, std::string>>{
             {"life's desk by the dockings", {"ide.desks.life"}, "ide.desks.life"},
             {"cli's desk by the dockings", {"ide.desks.cli"}, "ide.desks.cli"}}) {
      View view = desks();
      const std::vector<std::string> members = chain_to(view, "ide.desks.cli.docking");
      std::vector<std::string> lines =
          chain_closing(view, members, dockings, going, [&](std::string_view member) {
            return within(member, desk);
          });
      for (const std::string &node : going)
        lines.insert(lines.begin(), std::format("node remove keep {}", node));
      rows.row(std::format(
          "{}: {}", what, ran(view, lines, dockings, every_docking(), rows.names())));
    }
  });

  // A reader of the frame before beside the chain's own keeps its word in the lines that
  // name the connection again, without which its loop would be refused (F-389).
  bench.check("Chains.h/a reader of the frame before", [](Rows &rows) {
    View view = desks();
    for (Connection &each : view.connections)
      if (std::ranges::any_of(each.to, [](const Endpoint &to) {
            return to.port == before_port && within(to.node, "ide.desks.life");
          }))
        each.to.push_back({.node = "ide.trail", .port = "last", .before = true});
    rows.row(std::format("spliced: {}",
                         show(chain_splicing(view,
                                             "ide.desks.life.graph3.graph",
                                             graphs,
                                             "ide.desks.life.graph.graph",
                                             "life.graph3-graphs"),
                              rows.names())));
    const std::vector<std::string> members =
        chain_to(view, chain_head(view, "ide.desks.wave.graph.graph", graphs));
    const std::vector<std::string> going{"ide.desks.life.graph2"};
    rows.row(std::format(
        "closed: {}",
        show(chain_closing(
                 view, members, graphs, going, [](std::string_view) { return true; }),
             rows.names())));
  });
}

} // namespace VP::bench
