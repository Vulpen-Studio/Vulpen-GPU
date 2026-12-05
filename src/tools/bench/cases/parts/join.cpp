#include "join/Join.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Contracts.h"
#include "tools/bench/Fakes.h"

#include <format>
#include <initializer_list>
#include <string>
#include <string_view>

// The library's parts/join: two lists of items as one, a divider between when both hold
// some, as a menu joins its own lines to those of what it was opened on.

namespace VP::bench {

namespace {

// The node n with the lists given connected, as a bar's buttons from two parts.
void wired(Running<Join> &node, std::initializer_list<std::string_view> lists) {
  for (const std::string_view list : lists)
    node.bind.in_view.connections.push_back(
        {.name = std::string(list),
         .from = {.node = std::string(list) + "-part", .port = "buttons"},
         .to = {{.node = node.bind.node_name, .port = std::string(list)}}});
}

// The items the two lists join to, after a frame with the second as it was first; a
// second that changed is joined anew, one that did not keeps the frame's join.
VP_VIEW::Items joined(const VP_VIEW::Items &first,
                      const VP_VIEW::Items &earlier,
                      const VP_VIEW::Items &second) {
  Running<Join> node;
  wired(node, {"first", "second"});
  node.bound();
  node.port<VP_VIEW::Items>("first") = first;
  node.port<VP_VIEW::Items>("second") = earlier;
  node.cooked();
  node.port<VP_VIEW::Items>("second") = second;
  node.cooked();
  return node.port<VP_VIEW::Items>("items");
}

} // namespace

void cases(Bench &bench) {
  // Both lists connected; neither, as a menubar's before a line adds the panels whose
  // buttons it shows, which asks for neither and joins none; the second alone, whose
  // items it hands on with no divider, its first being none.
  bench.check("Join.cpp/Join::bind", [](Rows &rows) {
    for (const auto lists : {std::initializer_list<std::string_view>{"first", "second"},
                             std::initializer_list<std::string_view>{},
                             std::initializer_list<std::string_view>{"second"}}) {
      Running<Join> node;
      wired(node, lists);
      node.bound();
      std::string connected;
      for (const std::string_view list : lists)
        connected.append(connected.empty() ? "" : " and ").append(list);
      node.port<VP_VIEW::Items>("first") = {{.label = "tree", .command = "tree"}};
      node.port<VP_VIEW::Items>("second") = {{.label = "edit", .command = "edit"}};
      node.cooked();
      rows.row(std::format("{} connected: {}; items {}",
                           connected.empty() ? "none" : connected,
                           show(node.bind.asked, rows.names()),
                           show(node.port<VP_VIEW::Items>("items"), rows.names())));
    }
  });
  bench.sweep("Join.cpp/Join::cook", joined);
}

} // namespace VP::bench
