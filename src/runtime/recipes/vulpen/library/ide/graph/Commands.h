#pragma once

#include "runtime/Operator.h"

// Only Graph.h includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: the graph's commands, as help
// says them.
namespace {

// "For I am a man under authority, having soldiers under me: and I say to this man, Go,
// and he goeth; and to another, Come, and he cometh; and to my servant, Do this, and he
// doeth it." Matthew 8:9

// Registered once for every graph of a chain, by the last of it, which hands each line to
// the graph it acts on.
struct Commands {
  void bind(VP::Bind &node) {
    select = node.command("select [<node>...]",
                          "selects nodes of the view the graph shows, views it hosts, or "
                          "files and folders it shows, in place of those selected; with "
                          "none, none");
    selected = node.command(
        "selected",
        "lists the nodes, views, files and folders the graph has selected, as a line "
        "names each: a node or a view by its name, a file or a folder by its path");
    find = node.command("select find <value>...",
                        "selects the next box the graph shows, after the one selected "
                        "last, whose name or a row holds the words, joined by single "
                        "blanks, whatever their case, as its find bar finds them; the "
                        "graph stays where it is");
    cd = node.command("cd [<folder>]",
                      "goes into a box the graph shows, a node's, a view's or a "
                      "folder's, as a second press on it does, or into a folder by its "
                      "path, showing the graph's panel; .. goes up a level, as , does, "
                      "and / to the top; with none, says where the graph is, / at the "
                      "top of the view vulpen started with; typed in a terminal's field "
                      "and sent, moves that terminal's own folder alone, which its "
                      "prompt shows and its lines count from, / back to the view's, and "
                      "with none says where the terminal is; in one cli link linked "
                      "with the graph, moves the graph, whose place its prompt shows");
    show = node.command("graph show <path>",
                        "goes to the folder holding a file or a folder, by its path, as "
                        "cd goes to a folder, and selects the box showing it there, in "
                        "focus, showing the graph's panel");
    pin =
        node.command("graph pin <port>",
                     "keeps the image a node of the view shown makes, by node.port, in "
                     "view in the output panel of the desk shown, under a tab of its own "
                     "named for the node, live while the person works elsewhere, "
                     "showing the panel; its close mark lets it go");
    preview =
        node.command("graph preview <port> [<value>]",
                     "shows the image a node of the view shown makes, by node.port, "
                     "behind the rows of the box showing the node, its own or the "
                     "box of the node holding it, in place of what that box showed; "
                     "or a file, by its path, as tone/Tone.comp, or ./Glow.frag "
                     "beside the manifest, in its own box, as in a folder, else in "
                     "its node's, its rows a value names, as 3-8, else from its "
                     "first, in the editor's colors; given the one shown and no "
                     "rows, hides it again");
    arrange = node.command("arrange",
                           "lays out the boxes the graph shows as it does alone, letting "
                           "go of where they were put and the sizes they were given "
                           "there; control with z in the graph takes it back");
  }

  VP::Command select;
  VP::Command selected;
  VP::Command arrange;
  VP::Command find;
  VP::Command cd;
  VP::Command show;
  VP::Command pin;
  VP::Command preview;
};

} // namespace
