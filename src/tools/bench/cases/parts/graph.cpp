// The engine's Commands first: MSVC takes its friend line for the graph's own Commands.
#include "runtime/Commands.h"

#include "graph/Graph.cpp"

// The part that reads what links the files shown, as the ide runs it beside the graph, so
// a folder shows here with the tree and the relations it shows with there: its entry
// takes a name of its own, as the bench gives one a case.
#undef VP_MODULE_ENTRY
#define VP_MODULE_ENTRY vp_bench_part_relations
#include "relations/Relations.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/GraphDesk.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <span>
#include <string>
#include <string_view>

// The library's ide/graph as a person meets it: a project of six files on disk, its
// wires, a view it hosts and what no node holds yet, in an area of 800 by 600 with cells
// of 8 by 16; and each story the lines, the keys and the pointer a person gives it, one
// after another. A row says what a step answered or was refused for, each line the graph
// sent, what its .ini keeps where that changed, and what the frame after it draws: how
// near, which rects, labels and curves by count, and a number made of them all, so a box
// a pixel off shows here.

namespace VP::bench {

namespace {

struct Story {
  std::string_view name;
  std::string_view steps;
  std::string_view params = {}; // the first graph's, as inside=draw
  bool two = false;             // graphs, the second chained after the first
};

void tell(Rows &rows, std::span<const Story> stories) {
  for (const Story &story : stories) {
    GraphDesk<::Graph, ::Relations> desk(rows, story.two, story.params);
    std::size_t number = 0;
    for (std::size_t from = 0; from < story.steps.size();) {
      const std::size_t end = std::min(story.steps.find("; ", from), story.steps.size());
      const std::string step(story.steps.substr(from, end - from));
      from = end + 2;
      rows.row(
          std::format("{} {}: {} -> {}", story.name, ++number, step, desk.step(step)));
    }
  }
}

} // namespace

void cases(Bench &bench) {
  bench.check("Graph.cpp/select, selected and select find", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"by name",
         "frame; selected; select sim; selected; select draw lone draw; selected; select "
         "inner; selected; select nothere; selected; select draw.shade; selected; "
         "select; "
         "selected; ide: select sim; ide: selected"},
        {"found, round and round",
         "select find comp; select find Lib; select find lib; select find no node yet; "
         "select find NODE; select find node; select find node; select find nothere; "
         "selected"},
        {"a selection as the level changes",
         "select sim draw; cd draw; selected; cd ..; selected; cd ..; selected; cd game; "
         "selected"},
        {"in a folder",
         "cd ../lib; select sim; select repo/lib/Lib.h; selected; select find lib; "
         "selected; cd ..; select repo/game; selected"},
    };
    tell(rows, stories);
  });
  bench.check("Graph.cpp/cd", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"a node's inside and back",
         "cd; cd draw; cd; cd shade; cd draw.shade; cd ..; cd; cd sim; cd lone; cd "
         "nothere; cd draw; cd /; cd /"},
        {"a view hosted, and its hosts",
         "cd inner; cd; cd dot; cd ..; cd ..; cd ..; cd; cd /"},
        {"up from the view to its host, and on",
         "cd ..; cd; cd ide; cd ..; cd game; cd ..; cd ..; cd .."},
        {"by a path",
         "cd ../lib; cd; cd ./draw; cd ../game/draw/shade; cd ./sim; cd ../game; cd "
         "./nothere; cd ./notes.txt; cd ./wip; cd .."},
        {"a node by its folder's path",
         "cd ./draw; cd ./draw/shade; cd /; cd ./draw/shade; cd ../game/; cd ./inner/"},
        {"what a node holds outside it", "cd draw; cd outside; twice draw.tone; release"},
        {"in the view the graph runs in",
         "view switch ide; cd ide; cd graph; cd; cd ..; graph preview ide.graph.x; "
         "view switch game"},
        {"a box by the path it has, though no folder is there",
         "view switch; cd ../start/ide; cd ../start/; cd ../start/game; cd ../start/; cd "
         "../start/nothere; view switch game"},
        {"of a desk that left its graph out", "cd draw; select sim", "project=inner"},
        {"two up at once", "cd ./wip; cd ..; cd ..; cd .."},
        // A line before the folder the one before it asked for is read (F-446).
        {"a frame after a folder was asked",
         "next cd ../lib/ | cd /; view switch game; next cd ../lib/ | cd ..; view switch "
         "game; next cd ../lib/ | cd ../game/draw/; next cd ../lib/ | cd ./nothere/; cd "
         ".."},
        {"with another line in its frame",
         "together cd ../lib/ | cd ..; together cd ../lib/ | cd /; together cd "
         "../game/draw/ | cd shade; together cd / | cd .."},
        {"typed in the terminal linked with it",
         "typed cd draw; cd /; ide: param set ide.graph linked ide.terminal; typed cd; "
         "typed cd draw; typed cd; typed cd ..; typed cd ../lib; typed cd nothere; cd "
         "../game; ide: param unset ide.graph linked"},
        {"linked with its terminal, whatever tabs that holds, and one there is not",
         "ide: param set ide.graph linked ide.terminal; ide: param set ide.terminal "
         "chats 3,5; ide: param set ide.terminal on chats; ide: param set ide.graph "
         "linked nothere; ide: param set ide.graph linked 3"},
        {"with no panel to show", "ide: param set ide.graph kind map; cd draw; cd .."},
    };
    tell(rows, stories);
  });
  bench.check("Graph.cpp/graph show", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"where it shows already",
         "graph show notes.txt; selected; graph show wip; selected; graph show draw; "
         "selected; graph show inner; selected"},
        {"in a node's folder", "graph show draw/Draw.vert; selected; graph show sim"},
        {"then home", "graph show notes.txt; key h; graph show notes.txt; arrange"},
        {"outside the view",
         "graph show ../lib/Lib.h; selected; graph show ../README.md; graph show ../lib"},
        {"shown, and then moved by hand",
         "graph show ../lib/Lib.h; press ground; to by 40,30; release; graph show "
         "../README.md; wheel 1; graph show nothere; graph show ../nothere/a"},
    };
    tell(rows, stories);
  });
  bench.check("Graph.cpp/graph pin and graph preview", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"pins",
         "graph pin sim.canvas; graph pin sim.canvas; graph pin draw.shade.glow; graph "
         "pin sim.speed; graph pin nothere.canvas; graph pin sim"},
        {"an image",
         "graph preview sim.canvas; graph preview draw.shade.glow; cd draw; cd ..; graph "
         "preview sim.canvas; graph preview draw.shade.glow; graph preview sim.nothere; "
         "graph preview sim.canvas 3-8"},
        {"a file's rows",
         "graph preview sim/Sim.comp; graph preview sim/Sim.comp 2-4; graph preview "
         "sim/Sim.comp 40-50; graph preview sim/Sim.comp 4-2; graph preview "
         "sim/Sim.comp; "
         "graph preview ./notes.txt; graph preview draw/nothere.frag; graph preview "
         "lone/Lone.frag"},
        {"one box, an image and then rows",
         "graph preview sim.canvas; graph preview sim/Sim.comp; graph preview "
         "sim.canvas"},
        {"a lone stage drawn alone",
         "graph preview lone/Lone.frag; graph preview lone/Lone.frag 1-1; graph preview "
         "lone/Lone.frag",
         "stand_ins=ide.stand-ins"},
        {"an image looked at closer",
         "graph preview sim.canvas; to canvas 0,60; hold control; wheel 1; wheel 2; "
         "press "
         "by 0,0; to by 10,5; release; wheel -9; free control"},
        {"a lone stage that does not draw",
         "alone no vertex stage takes a varying it names; graph preview lone/Lone.frag; "
         "press lone br; to by 80,0; release; alone; alone it draws nothing; graph "
         "preview lone/Lone.frag",
         "stand_ins=ide.stand-ins"},
        {"a file's own box, in a folder and out of the view's",
         "graph preview ../lib/Lib.h; cd ../lib; graph preview ../lib/Lib.h; graph "
         "preview ../lib/Lib.h 1-1; to Lib.h; moves ../lib/Lib.h ../lib/Kept.h; cd "
         "../game; graph preview ./view.vlp 2-3; graph preview ../lib/Lib.h; cd ../lib; "
         "graph preview ../lib/Lib.h"},
        {"a file's own box, in a node's inside",
         "cd draw; graph preview draw/Draw.vert; graph preview draw/Draw.frag 1-1; cd "
         "..; cd draw; graph preview draw/Draw.vert; graph preview draw/Draw.frag"},
        {"a file gone",
         "graph preview sim/Sim.comp; deletes sim/Sim.comp; view switch inner; view "
         "switch game"},
        {"moved with what they are of",
         "graph preview sim.canvas; graph preview draw/Draw.frag 1-1; select sim; key "
         "right; moves sim water; moves draw/Draw.frag draw/Paint.frag; moves draw; "
         "moves water ../lib/water",
         "interact=sim"},
        {"in a graph that keeps no pins", "graph pin sim.canvas", "pins="},
        {"the toggle that hands an image the pointer",
         "graph preview sim.canvas; to sim; to sim 66,0; press sim 66,0; release; press "
         "sim 66,0; release"},
        {"an image that takes the pointer",
         "graph preview sim.canvas; press canvas 0,60; to by 5,5; release; wheel 1; "
         "right "
         "by 0,0; graph preview sim.canvas",
         "interact=sim"},
    };
    tell(rows, stories);
  });
  bench.check("Graph.cpp/keys", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"arrows, with none selected and one and two",
         "key right; select sim; key right; key right; key down; key left; key up; "
         "select "
         "sim lone; key down; key left"},
        {"taken back and made again",
         "select sim; key right; key down; hold control; key z; key z; key z; hold "
         "shift; "
         "key z; key z; key z; free shift; free control; arrange; hold control; key z"},
        {"taken back beside a line's step",
         "select sim; hold control; key z; key right; ran; key z; hold shift; key z; "
         "free "
         "shift; key right; key z"},
        {"delete and backspace",
         "key delete; select sim; key delete; key backspace; select draw draw.shade; key "
         "delete; select sim lone draw; key delete; select inner; key delete; key "
         "delete; "
         "ran; key delete; select inner sim; key backspace"},
        {"escape", "select sim; key escape; key escape; key escape"},
        {"in and up",
         "key .; select sim; key .; select draw; key .; key .; key ,; key ,; key ,; key "
         ","},
        {"what the pointer is on, with none selected",
         "to draw; key .; key ,; to inner; key .; key ,"},
        {"every box", "key a; hold control; key a; selected; free control; key delete"},
        {"home", "press ground; to by 50,20; release; key h; wheel 2; key h"},
        {"two of one frame", "key , ,; key , ,; key , ,"},
        {"for another node", "focus ide.other; key delete; key h; select sim; key right"},
        // The panel hidden, its boxes others than those last laid out (F-445).
        {"in a hidden panel",
         "select sim; key right; area 0,0; key right; cd ../lib; select repo/lib/Lib.h; "
         "selected; key right; key left; area 800,600; key right"},
    };
    tell(rows, stories);
  });
  bench.check("Graph.cpp/a press and a drag", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"boxes chosen",
         "press sim; release; press draw; release; hold shift; press sim; release; press "
         "draw; release; free shift; press sim; release; press ground; release"},
        {"while another node has the keys",
         "focus ide.other; press sim; release; focus ide.other; press ground; release"},
        {"a box dragged",
         "press sim; to by 1,1; to by 40,30; to by 37,-9; release; press draw; to by "
         "-90,64; release; arrange"},
        {"a wobble is a press", "press sim; to by 2,0; release; selected"},
        {"a box across two columns", "press lone; to by 72,0; release"},
        {"along one way",
         "hold shift; press lone; to by 60,20; to by 0,90; free shift; to by 1,1; "
         "release"},
        {"two at once",
         "select sim lone; press sim; to by 32,48; release; press lone; release; "
         "selected"},
        {"twice",
         "twice sim; release; twice Sim.comp; release; twice outside; release; twice "
         "view.vlp; release; twice notes.txt; release; twice Draw.frag; release; twice "
         "draw; release; key ,; twice inner; release"},
        {"what lies outside",
         "twice ../lib/Lib.h; release; press outside; "
         "release; selected"},
        {"the ground", "press ground; to by 30,40; to by -200,10; release; to by 9,9"},
        {"a select box",
         "hold shift; press ground; to 420,300; to 560,300; release; selected; press "
         "ground; to 400,300; release; selected; press ground; to by 3,3; release"},
        {"a drag as the window loses the focus",
         "hold shift; away; press sim; to by 40,41; release"},
    };
    tell(rows, stories);
  });
  bench.check("Graph.cpp/a corner and a divider", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"each corner",
         "press draw br; to by 40,33; release; press draw tl; to by -30,-20; release; "
         "press draw tr; to by 20,16; release; press draw bl; to by 16,-300; release; "
         "press draw br; to by -300,-300; release; arrange"},
        {"with another selected",
         "select sim draw; press sim br; to by 32,64; release; select lone; press sim "
         "br; "
         "to by 16,0; release"},
        {"to the size its rows need",
         "press sim br; to by 64,64; release; press sim br; to by -61,-66; release"},
        {"of a box with a preview",
         "graph preview sim.canvas; press sim br; to by 32,80; release; press sim tl; to "
         "by -16,-48; release; graph preview sim.canvas; graph preview sim.canvas"},
        {"of a box with no rows, its preview right under its name",
         "cd ../lib; graph preview ../lib/Lib.h; press Lib.h br; to by 48,72; release; "
         "press Lib.h tl; to by -24,-24; release; press Lib.h 30,20; to by 0,30; "
         "release; "
         "graph preview ../lib/Lib.h; graph preview ../lib/Lib.h"},
        {"a corner pressed and let go", "press sim br; release; selected"},
        {"a divider",
         "graph preview sim.canvas; press sim 0,63; to by 0,40; release; press sim 0,62; "
         "to by 0,-90; release"},
    };
    tell(rows, stories);
  });
  bench.check("Graph.cpp/the wheel and a middle press", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"into a node and out",
         "to draw; wheel 3; wheel 3; wheel 9; wheel -3; wheel -30; wheel -3; wheel -30"},
        {"into a view", "to inner; wheel 40; wheel -60; frame"},
        {"about the ground", "to ground; wheel 40; wheel -4; key h"},
        {"a middle drag",
         "middle sim; to by 40,0; to by -300,0; release; to by 9,0; middle ground; to by "
         "200,3; release"},
        {"out of the area", "to 5,5; wheel 3; press 5,5; release; right 5,5"},
    };
    tell(rows, stories);
  });
  bench.check("Graph.cpp/a right press", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"on each kind of thing",
         "right sim; right canvas; right Sim.comp; right draw; right "
         "picture; right inner; right view.vlp; right notes.txt; right wip/; right "
         "outside; right ../lib/Lib.h; right ground"},
        {"on a node inside, and in a node",
         "cd draw; right shade; right tone; right "
         "Draw.vert; right ground"},
        {"in a folder",
         "cd ..; cd ..; frame; cd ../lib; right Lib.h; right ground; cd ..; right game; "
         "right lib; right README.md"},
        {"on a wire and a relation",
         "right curve 0; right curve 1; right curve 2; right curve 3; right curve 4; "
         "right curve 5; right curve 6; right curve 7; right curve 8; right curve 9; "
         "right curve 10; right curve 11; right curve 12; right curve 13; right curve "
         "14"},
        {"on some of those selected",
         "select sim lone; right sim; select sim lone draw; right lone; select sim "
         "inner; "
         "right sim; right draw"},
        {"with its menu shown",
         "right sim; menu-shows; to draw; press draw; release; menu-shuts; press draw; "
         "release"},
    };
    tell(rows, stories);
  });
  bench.check("Graph.cpp/its params", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"heat",
         "ide: param set ide.graph heat gpu; ide: param set ide.graph heat cpu; ide: "
         "param "
         "set ide.graph heat gpu:2; ide: param unset ide.graph heat"},
        {"steps, the window's draw after the node inside it",
         "ide: param set ide.graph heat steps; bar; to sim; to draw; to inner; cd draw; "
         "to shade; to Draw.frag; ide: param unset ide.graph heat; bar"},
        {"steps, in a folder over the view and in the view's own",
         "ide: param set ide.graph heat steps; cd ..; cd ..; frame; bar; cd game; frame; "
         "bar; to sim"},
        {"layers",
         "ide: param set ide.graph relations flow; ide: param set ide.graph relations "
         "code,docs; ide: param set ide.graph relations none; ide: param unset ide.graph "
         "relations"},
        {"runs alone, at the top, in a node and with no layer",
         "ide: param set ide.graph relations runs; to sim; cd draw; to Draw.vert; cd ..; "
         "ide: param set ide.graph relations none; ide: param unset ide.graph relations"},
        {"curves",
         "ide: param set ide.graph manhattan no; ide: param unset ide.graph "
         "manhattan"},
        {"extras, a box moved and not",
         "ide: param set ide.graph extras no; ide: param unset ide.graph extras; select "
         "sim; key right; ide: param set ide.graph extras no; ide: param unset ide.graph "
         "extras"},
        {"isolate",
         "bar; select sim draw; bar; ide: param set ide.graph isolate sim,draw; bar; cd "
         "draw; select draw.shade; ide: param set ide.graph isolate draw.shade; cd ..; "
         "ide: param set ide.graph isolate sim,draw/Draw.frag; cd draw; ide: param set "
         "ide.graph isolate nothere; cd ..; ide: param set ide.graph isolate "
         "inner,notes.txt,wip; ide: param unset ide.graph isolate; bar"},
        {"isolate, in a folder",
         "cd ..; cd ..; frame; select repo/lib repo/game; bar; ide: param set ide.graph "
         "isolate lib/Lib.h,game/sim; cd game; cd ..; cd lib; ide: param unset ide.graph "
         "isolate"},
        {"a table's heat, its path from the repository's top in a view too",
         "ide: param set ide.graph table_root game; ide: param set ide.graph table "
         "../tables/sizes.tsv; bar; ide: param set ide.graph heat 1; bar; to sim; to "
         "draw; to inner; ide: param set ide.graph heat 2; bar; ide: param set "
         "ide.graph heat unrun:4; cd draw; to Draw.frag; ide: param set ide.graph heat "
         "nothere; ide: param set ide.graph table ../tables/nothere.tsv; ide: param "
         "unset ide.graph heat; bar; ide: param unset ide.graph table; bar"},
        {"a table's heat, its columns named in a row from a # and not at all",
         "ide: param set ide.graph table_root game; ide: param set ide.graph table "
         "../tables/headed.tsv; ide: param set ide.graph heat 1; bar; to sim; ide: "
         "param set ide.graph table ../tables/plain.tsv; bar; to sim"},
        {"a table's heat, in a folder",
         "cd ..; cd ..; frame; ide: param set ide.graph table ../tables/sizes.tsv; ide: "
         "param set ide.graph table_root game; ide: param set ide.graph heat lines; to "
         "game; cd game; to sim; cd sim; to Sim.comp"},
        {"another view current while it has its own",
         "view switch inner; view switch; view switch game; view switch ide",
         "project=game"},
        {"another view current", "view switch inner; view switch ide; view switch game"},
        {"an area and a font",
         "area 400,300; area 0,0; press sim; area 1200,700; cell 12,24; press ground; to "
         "by 5,5; release; cell 8,16"},
    };
    tell(rows, stories);
  });
  // Which step each pass of a made-up view runs in, and what the tip over its box says:
  // paint draws into an image, as its color is connected, and look into the window.
  bench.check("Graph.cpp/steps, by barriers and drawn images", [](Rows &rows) {
    struct Case {
      std::string_view name;
      std::string_view nodes; // each a kind, c a dispatch, d a draw, then its name
      std::string_view wires; // each a writer, whose color it takes, then its readers
      std::vector<std::uint32_t> barriers; // by node
      bool own_window = false;
    };
    const Case given[] = {
        {"a drawn image, then what samples it", "d:paint d:look", "paint:look", {0, 0}},
        {"the same in the view vulpen started with",
         "d:paint d:look",
         "paint:look",
         {0, 0},
         true},
        {"a drawn image read by a dispatch, one before it apart",
         "c:apart d:paint c:blur d:look",
         "paint:blur blur:look",
         {0, 0, 0, 1}},
        {"a drawn image that waits, then two that follow",
         "c:sim d:paint c:blur d:over c:last",
         "sim:paint paint:blur,over over:last",
         {0, 1, 0, 1, 0}},
        {"a barrier where an image was drawn too",
         "c:sim d:paint c:both",
         "sim:both paint:both",
         {0, 0, 1}},
        {"a dispatch run three times after a drawn image",
         "d:paint c:runs d:look",
         "paint:runs runs:look",
         {0, 2, 1}},
        {"two draws into the window", "d:left d:look", "", {0, 0}},
        {"at rest, no barrier counted yet", "d:paint c:blur d:look", "paint:blur", {}},
    };
    const auto split = [](std::string_view text, char by) {
      std::vector<std::string> parts;
      for (std::size_t from = 0; from < text.size();) {
        const std::size_t end = std::min(text.find(by, from), text.size());
        parts.emplace_back(text.substr(from, end - from));
        from = end + 1;
      }
      return parts;
    };
    for (const Case &told : given) {
      View view;
      Boxes boxes;
      std::vector<Cost> costs;
      for (const std::string &word : split(told.nodes, ' ')) {
        Node node{.name = word.substr(2)};
        node.files = word[0] == 'c' ? std::vector<std::string>{"A.comp"}
                                    : std::vector<std::string>{"A.frag", "A.vert"};
        node.color = "color";
        view.nodes.push_back(std::move(node));
      }
      for (const std::string &wire : split(told.wires, ' ')) {
        const std::vector<std::string> ends = split(wire, ':');
        Connection connection{.name = wire, .from = {ends[0], "color"}};
        for (const std::string &reader : split(ends[1], ','))
          connection.to.push_back({reader, "picture"});
        view.connections.push_back(std::move(connection));
      }
      for (std::size_t at = 0; at < view.nodes.size(); ++at) {
        costs.push_back({.node = view.nodes[at].name,
                         .runs = true,
                         .barriers = at < told.barriers.size() ? told.barriers[at] : 0});
        boxes.boxes.emplace_back().title = view.nodes[at].name;
      }
      Heating heating;
      heating.steps.follow(view, costs, told.own_window);
      heating.steps.count(costs);
      for (std::size_t at = 0; at < costs.size(); ++at) {
        const std::uint32_t step = heating.steps.of(at);
        heating.weights.push_back(
            {.barriers = costs[at].barriers, .step = step, .last_step = step});
      }
      rows.row(std::format("{}: {} in all", told.name, heating.steps.last()));
      for (std::size_t at = 0; at < costs.size(); ++at) {
        VP_VIEW::Items tip;
        tell_steps(tip, heating, boxes, at, 200);
        std::string said;
        for (const VP_VIEW::Item &row : tip)
          said += (said.empty() ? "" : "; ") + row.label;
        rows.row(std::format("{}, {}: {}", told.name, costs[at].node, said));
      }
    }
  });
  bench.check("Graph.cpp/what it keeps", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"read anew",
         "writes place sim = 0 240; view switch inner; view switch game; select sim; key "
         "right"},
        {"a mistake in it",
         "writes place sim = here; view switch inner; view switch game; select sim; key "
         "right"},
        {"sizes, and of what is no more",
         "writes size draw = 240 48; view switch inner; view switch game; press ground; "
         "to by 1,1; release; arrange"},
    };
    tell(rows, stories);
  });
  bench.check("Graph.cpp/what the pointer is over", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"each thing in turn",
         "to sim; to sim br; to canvas 60,0; to canvas 80,0; to canvas 100,0; to "
         "outside; "
         "to ../lib/Lib.h; to ground"},
        {"beside a box with a problem", "to draw; cd draw; to shade"},
        {"with a preview", "graph preview sim.canvas; to sim; to canvas 0,60"},
        {"rows a box has no room for",
         "press draw br; to by 0,-40; release; to ...*; right by 0,0; twice by 0,0; "
         "release"},
    };
    tell(rows, stories);
  });
  bench.check("Graph.cpp/the manifest's lines", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"scrolled in a box too small for them",
         "press view.vlp br; to by -100,-250; release; to by -20,-40; hold control; "
         "wheel -1; wheel -40; wheel 2; hold shift; wheel -2; wheel -40; wheel 1; free "
         "shift; wheel 40; free control; to ...*; wheel 1"},
        {"scrolled where all of them show",
         "to view.vlp; hold control; wheel -3; hold shift; wheel -3; free shift; free "
         "control"},
        {"scrolled, then its box as large as before, and another level",
         "press view.vlp br; to by 0,-250; release; to by -20,-40; hold control; wheel "
         "-2; free control; arrange; cd draw; cd .."},
        {"a second press on one, and on the name",
         "twice version*; release; twice view.vlp"},
        {"a right press on one", "right version*"},
        {"found by a word", "select find invocations; select find version"},
        {"what they say of a node and a view",
         "to sim; to draw; to lone; to inner; cd draw; to shade; to Draw.vert"},
        {"none in a folder", "cd ../lib; to Lib.h; cd ../game; to view.vlp"},
    };
    tell(rows, stories);
  });
  // What the tip of a curve says of each side: a count's and a param's in one order, the
  // manifest's line, the file's, what each run gets and what a change alters.
  bench.check("Graph.cpp/both sides of a count and a param", [](Rows &rows) {
    struct Told {
      std::string_view name;
      VP_VIEW::Layer layer;
      std::string_view said;
      std::string_view to;
      std::string_view taken;
    };
    constexpr VP_VIEW::Layer runs = VP_VIEW::Layer::runs;
    constexpr VP_VIEW::Layer engine = VP_VIEW::Layer::engine;
    static constexpr Told told[] = {
        {"invocations, a workgroup's multiple",
         runs,
         "invocations 1024",
         "Wave.comp",
         "local_size_x = 64"},
        {"invocations, one workgroup",
         runs,
         "invocations 64",
         "Wave.comp",
         "local_size_x = 64"},
        {"invocations, no multiple",
         runs,
         "invocations 1000",
         "Wave.comp",
         "local_size_x = 64"},
        {"invocations, a port's length",
         runs,
         "invocations hits",
         "Wave.comp",
         "local_size_x = 64"},
        {"invocations, no size declared", runs, "invocations 8", "Wave.comp", ""},
        {"vertex_count", runs, "vertex_count 3", "Draw.vert", ""},
        {"instance_count", runs, "instance_count 100", "Draw.vert", ""},
        {"instance_count, a port's length",
         runs,
         "instance_count glyphs",
         "Draw.vert",
         ""},
        {"a param a shader takes", engine, "amplitude", "Wave.comp", "float amplitude"},
        {"a param C++ takes", engine, "speed", "Wave.cpp", "param<float>(\"speed\")"},
    };
    for (const Told &each : told) {
      const VP_VIEW::Relation relation{.from = "/game/view.vlp",
                                       .to = std::format("/game/wave/{}", each.to),
                                       .layer = each.layer,
                                       .line = 9,
                                       .said = std::string(each.said),
                                       .onward = each.layer == runs,
                                       .taken = std::string(each.taken),
                                       .taken_line = each.taken.empty() ? 0u : 14u};
      VP_VIEW::Items tip;
      tell_sides(tip, relation, "/game");
      tell_outcome(tip, relation);
      for (const VP_VIEW::Item &row : tip)
        rows.row(std::format("{} -> {}", each.name, row.label));
    }
  });
  // Each row by the line it stands for: what shows, and the column each role starts at.
  bench.check("Graph.cpp/the manifest's rows", [](Rows &rows) {
    static constexpr std::string_view manifest =
        "# a comment, and [node \"none\"]\n[manifest]\nversion = 1\n\n"
        "[ node \"sim\" ] # after it\ninvocations = 64\nparam = speed=0.5 # a half\n"
        "param = at = 1,2\nimage = canvas=R8_UNORM\nparam = bare\n\n"
        "[connection \"canvas\"]\nfrom = sim.canvas\nto = draw.inner.picture\n"
        "to = lone.picture\nbefore = sim.last\n\n"
        "[node \"draw\"]\n[node \"draw.inner\"]\nvertex_count = 3\n"
        "[node \"draw.inner.deep\"]\nlog = info\n[node \"draw.next\"]\n"
        "[node \"drawn\"]\nparam = file=a=b.png\n[node \"draw.late\"]\n\n"
        "[odd \"kind\"]\nword = 1\n[view \"inner\"]\r\nfile = inner/view.vlp\r\n";
    for (const std::string_view text :
         {manifest, std::string_view(), std::string_view("[node \"cut")})
      for (const ManifestRow &row : manifest_rows(text).rows) {
        std::string said = std::format("line {} -> \"{}\"", row.line, row.shown.text);
        for (const auto &[column, role] : row.shown.runs)
          said += std::format(", {} from {}", VP_VIEW::role_names[role], column);
        rows.row(said);
      }
  });
  bench.check("Graph.cpp/two graphs of one view", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"each line to the one in focus",
         "select sim; focus ide.graph2; selected; select draw; cd draw; focus ide.graph; "
         "selected; cd; focus ide.terminal; select lone; focus ide.other; selected",
         "",
         true},
        {"a box moved in one shows in the other",
         "select sim; key right; focus ide.graph2; press lone; to by 32,32; release; "
         "hold "
         "control; key z; key z; free control; arrange",
         "",
         true},
    };
    tell(rows, stories);
  });
}

} // namespace VP::bench
