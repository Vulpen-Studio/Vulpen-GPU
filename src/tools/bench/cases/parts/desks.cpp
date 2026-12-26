#include "desks/Desks.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Contracts.h"
#include "tools/bench/Fakes.h"

#include <format>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

// The library's parts/desks: the lines a desk is kept by, which lay it again. A word lost
// from one there is an edit of the person's lost at the next start.

namespace VP::bench {

void cases(Bench &bench) {
  // A line parted by the kinds of panel its nodes are of, so a kind left out takes its
  // own part alone: a reader of the frame before keeps its word in whichever part it is.
  bench.check("Kept.h/parts_of", [](Rows &rows) {
    const std::vector<::Member> members{{"graph", "ide.desks.@.graph"},
                                        {"output", "ide.desks.@.output"}};
    for (const std::string_view line :
         {"connect @.shown ide.desks.@.graph.out ide.desks.@.output.in ide.panes.in "
          "ide.desks.@.output.again",
          "connect @.loop ide.panes.out before ide.desks.@.graph.last "
          "ide.desks.@.output.in before ide.panes.last",
          "connect before ide.panes.out before ide.panes.before",
          "param set ide.desks.@.graph.graph heat gpu",
          "node remove keep ide.desks.@.output"}) {
      std::string parts;
      for (const ::Part &part : parts_of(line, members))
        parts.append(parts.empty() ? "" : "; ")
            .append(
                std::format("{} {}", escaped(part.line), show(part.needs, rows.names())));
      rows.row(std::format("{} -> {}", escaped(line), parts));
    }
  });

  // What tells one kept desk from another: its nodes and wires, whatever its params hold,
  // as a run that begins sets some; and none of the lines that wait for a panel left out.
  bench.check("Kept.h/shape_of", [](Rows &rows) {
    for (const std::string_view text :
         {"node add @.terminal recipe=terminal param=chats=1\nconnect @.out ide.in\n",
          "node add @.terminal recipe=terminal\nparam set @.terminal chats 1,2\n"
          "connect @.out ide.in\n",
          "node add @.terminal recipe=terminal\nconnect @.out ide.other\n",
          ""})
      rows.row(std::format("{} -> {}", escaped(text), escaped(shape_of(text))));
  });

  // A desk's nodes and what joins them as its kept file holds them, names marked as its
  // files mark them.
  bench.check("Kept.h/kept_text", [](Rows &rows) {
    View own;
    for (const std::string_view name :
         {"ide.desks", "ide.desks.cli", "ide.desks.cli.sim", "ide.desks.cli.trail"})
      own.nodes.emplace_back().name = name;
    own.connections.push_back(
        {.name = "cli.trail",
         .from = {.node = "ide.desks.cli.sim", .port = "points"},
         .to = {{.node = "ide.desks.cli.trail", .port = "now"},
                {.node = "ide.desks.cli.trail", .port = "last", .before = true}}});
    const ::Marks marks{.desks = "ide.desks",
                        .node = "ide.desks.cli",
                        .desk = "cli",
                        .view = ":",
                        .viewed = {}};
    const std::string text = kept_text(own, marks, {}, {}, {});
    for (const auto part : std::views::split(text, '\n'))
      if (const std::string_view line(part.begin(), part.end()); !line.empty() && !line.starts_with('#'))
        rows.row(escaped(line));
  });
}

} // namespace VP::bench
