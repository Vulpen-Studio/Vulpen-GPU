#include "switch/Switch.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Contracts.h"
#include "tools/bench/Fakes.h"

#include <format>
#include <string>
#include <utility>
#include <vector>

// The library's parts/switch: the area handed whole to the half its shown param names,
// and none to the other, as a dock shows one of two panels in one place; with the keys'
// typed connected, to the half whose room reaches the node with the keys, as a desk
// shows once its project gets them, and with the keys in neither, the half shown last.

namespace VP::bench {

namespace domain {
// The shown param as a manifest gives it.
struct ShownWord {};
} // namespace domain

template <> struct Gen<domain::ShownWord> {
  using type = std::string;
  static std::vector<std::string> edges() {
    return {"first", "second", "", "First", "both"};
  }
  static std::string random(Random &random) {
    const std::vector<std::string> all = edges();
    return all[random.below(all.size())];
  }
};

namespace {

// The first half and the second, after a frame.
std::pair<VP_VIEW::Rect, VP_VIEW::Rect> switched(const std::string &shown,
                                                 const VP_VIEW::Rect &area) {
  Running<Switch> node({{"shown", shown}});
  node.bound();
  node.port<VP_VIEW::Rect>("area") = area;
  node.cooked();
  return {node.port<VP_VIEW::Rect>("first"), node.port<VP_VIEW::Rect>("second")};
}

// A switch s in view v whose first half seats a dock's split, which seats panel p, and
// whose second half seats a nested switch t, which seats c and d; and the keys' typed,
// connected or not.
View nested_view(bool typed) {
  View view;
  view.name = "v";
  const auto connect = [&](Endpoint from, std::vector<Endpoint> to) {
    view.connections.push_back(
        {.name = from.node + "." + from.port, .from = from, .to = std::move(to)});
  };
  connect({.node = "host", .port = "room"}, {{.node = "s", .port = "area"}});
  connect({.node = "s", .port = "first"}, {{.node = "dock.split", .port = "area"}});
  connect({.node = "dock.split", .port = "second"}, {{.node = "p.bar", .port = "area"}});
  connect({.node = "s", .port = "second"}, {{.node = "t", .port = "area"}});
  connect({.node = "t", .port = "first"}, {{.node = "c", .port = "area"}});
  connect({.node = "t", .port = "second"},
          {{.node = "d", .port = "area"}, {.node = "e", .port = "font"}});
  if (typed)
    connect({.node = "keys", .port = "typed"}, {{.node = "s", .port = "typed"}});
  return view;
}

// Which half has the room as the keys go to each node in turn, a frame each.
std::string followed(const std::string &shown, const std::vector<std::string> &foci) {
  Running<Switch> node({{"shown", shown}});
  node.bind.node_name = "s";
  node.bind.in_view = nested_view(true);
  node.bound();
  node.port<VP_VIEW::Rect>("area") = {.offset = {0, 0}, .extent = {10, 10}};
  std::string text;
  for (const std::string &focus : foci) {
    node.port<VP_VIEW::Typed>("typed").focus = focus;
    node.cooked();
    const bool first = node.port<VP_VIEW::Rect>("first").extent.x != 0;
    const bool second = node.port<VP_VIEW::Rect>("second").extent.x != 0;
    text += std::format("{}{}{}",
                        text.empty() ? "" : ", ",
                        focus.empty() ? "none" : focus,
                        first && !second   ? " first"
                        : !first && second ? " second"
                                           : " ?");
  }
  return text;
}

} // namespace

void cases(Bench &bench) {
  bench.check("Switch.cpp/Switch::bind", [](Rows &rows) {
    Running<Switch> node({{"shown", "second"}});
    node.bound();
    rows.row(show(node.bind.asked, rows.names()));
    for (const bool typed : {true, false}) {
      Running<Switch> keyed({{"shown", "first"}});
      keyed.bind.node_name = "s";
      keyed.bind.in_view = nested_view(typed);
      keyed.bound();
      rows.row(std::format("typed {}: {}", typed, show(keyed.bind.asked, rows.names())));
    }
  });
  // The half holding the node with the keys shows, through a dock and a nested switch;
  // a node only a port other than area reaches, as e's font, is no half's; with the keys
  // in neither half, or none, the half shown last stays.
  bench.check("Switch.cpp/Switch::cook, following the keys", [](Rows &rows) {
    for (const std::string shown : {"first", "second"}) {
      rows.row(std::format("{}: {}", shown, followed(shown, {"", "p.bar", "d", "menu"})));
      rows.row(
          std::format("{}: {}", shown, followed(shown, {"c", "e", "dock.split", ""})));
      rows.row(std::format("{}: {}", shown, followed(shown, {"t", "s", "host"})));
    }
  });
  bench.sweep("Switch.cpp/Switch::cook", switched, domain::ShownWord{}, domain::Type{});
}

} // namespace VP::bench
