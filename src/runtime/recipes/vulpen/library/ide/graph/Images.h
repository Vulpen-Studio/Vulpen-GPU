#pragma once

#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Connections.h"
#include "shared/Paths.h"
#include "Boxes.h"
#include "Code.h"
#include "Level.h"
#include "Panes.h"
#include "Stateless.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// Only Graph.h includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: graph pin and graph preview, each
// a command that reads what the graph shows and sends lines, so a save and the desk's
// file keep what they did.
namespace {

// "And God said, Let us make man in our image, after our likeness: and let them have
// dominion over the fish of the sea, and over the fowl of the air, and over the cattle,
// and over all the earth, and over every creeping thing that creepeth upon the earth."
// Genesis 1:26

// How far into a file a zero byte tells it is no text, as git looks.
constexpr std::size_t sniffed_bytes = 8000;

// The graph a line acts on, borrowed: where it runs, what its params name and what it
// shows.
struct Own {
  const std::string &view; // the one it runs in, where its params are set
  const std::string &name;
  const std::optional<std::string> &project; // the view its desk is for
  const std::string &pins;                   // the node keeping its desk's pins
  const std::string &interact;               // the node whose image takes the pointer
  const Level &level;
  Panes &panes;
};

// The view the graph shows as a line runs, as its cook finds it, so a line before its
// first cook, as a script's before any frame, acts on the view its desk is for.
std::string_view showing(VP::Call &call, const Own &graph) {
  return desk_view([&](std::string_view name) { return call.view(name); },
                   graph.project,
                   call.commands().current(),
                   graph.level.shown());
}

// The name a view's previews entries go by: none for the view the graph's desk is for, so
// a name it is given later changes none, and in a graph of no desk, which shows whichever
// view is current.
std::string_view entries_view(const std::optional<std::string> &project,
                              std::string_view shown) {
  return !project || shown == *project ? std::string_view() : shown;
}

// Whether a node of the view shown makes an image, by node.port: from that view's ports
// as the line runs, while the line addresses it, as the terminal of the graph's desk
// does, so a script's line before any frame and one beside a hidden graph find what a
// node makes now; else as the graph's last cook read them.
bool makes(VP::Call &call,
           const Panes &panes,
           std::string_view shown,
           std::string_view image) {
  if (call.view(shown) != &call.view())
    return panes.makes(image);
  const std::string_view node = VP::port_node(image);
  return node.size() < image.size() &&
         std::ranges::any_of(call.ports(), [&](const VP::NodePort &port) {
           return pictured(port) && port.node == node &&
                  port.name == image.substr(node.size() + 1);
         });
}

// The previews param as the line finds it, as the lines before it left it, those of its
// own frame too, as the param reaches the graph only at the next frame's bind (C02).
Previews previews_now(VP::Call &call, const Own &graph) {
  const VP::View *const own = call.view(graph.view);
  return parted(
      own ? split_names(VP::unquoted(held_param(*own, graph.name, previews_param)))
          : whole(graph.panes.previews()),
      entries_view(graph.project, showing(call, graph)));
}

// A file a line names, whole, and as its path from the view's folder, as entry_path names
// it: given from the folder the line was typed at, as a menu names it from where the
// prompt is and open reads it, from the view's folder, or from where vulpen started; one
// outside that folder only while the level shows its box, as a folder's does. Throws
// where there is no such file.
std::pair<std::filesystem::path, std::string>
file_shown(VP::Call &call,
           const Level &level,
           const std::filesystem::path &folder,
           std::string_view word) {
  const std::filesystem::path base = std::filesystem::absolute(folder).lexically_normal();
  const std::filesystem::path given(word);
  for (const std::filesystem::path &whole :
       {std::filesystem::path(call.resolved(word)).lexically_normal(),
        (base / given).lexically_normal(),
        std::filesystem::absolute(given).lexically_normal()}) {
    std::optional<std::filesystem::path> from = VP::below(whole, base);
    if (!from && level.file_box(whole) != no_box)
      from = whole.lexically_relative(base); // none between two drives
    if (from && !from->empty() && listed_file(call.files(), whole))
      return {whole, entry_path(*from)};
  }
  throw std::runtime_error(
      std::format("{} is no file in the folder of {}, nor one whose box the graph shows",
                  word,
                  base.generic_string()));
}

// The pins of the desk keeping the image, else the first holding none, as an output
// panel split beside itself or its plus leaves them for a pin, else the desk's own.
std::string
pins_for(const VP::View &own, const std::string &pins, std::string_view image) {
  const std::string desk = pins.substr(0, pins.rfind('.') + 1);
  std::string empty;
  for (const VP::Node &node : own.nodes) {
    if (node.recipe != pins_recipe || !node.name.starts_with(desk))
      continue;
    const std::vector<std::string> kept = split_names(param_value(node, holds_param));
    if (std::ranges::find(kept, image) != kept.end())
      return node.name;
    if (kept.empty() && empty.empty() && node.name != pins)
      empty = node.name;
  }
  return empty.empty() ? pins : empty;
}

// The param set line of the graph's previews, or its unset for none, so a save and the
// desk's file keep them (V06, V08), in quotes where a path holds a blank, so param set
// reads them as one word, as bind and previews_now read them back without them (F-237).
// The box interact names takes the pointer only over
// its image: left showing none, interact is unset too, so an image shown there later
// does not take the pointer at once.
void send_previews(VP::CommandPort &commands,
                   const Own &graph,
                   const Previews &previews) {
  const std::vector<std::string> previewed = whole(previews);
  commands.send(
      previewed.empty()
          ? std::format("{}: param unset {} {}", graph.view, graph.name, previews_param)
          : std::format("{}: param set {} {} {}",
                        graph.view,
                        graph.name,
                        previews_param,
                        VP::quoted(joined_names(previewed))));
  if (graph.interact.empty())
    return;
  const auto shown = std::ranges::find_if(previews.here, [&](const std::string &entry) {
    return VP::within(entry_node(entry), graph.interact);
  });
  if (shown == previews.here.end() ||
      (shown->find('/') != std::string::npos && !graph.panes.drawn_alone(*shown)))
    commands.send(
        std::format("{}: param unset {} {}", graph.view, graph.name, interact_param));
}

// The image goes into the pins pins_for names, or, kept there already, shows again, each
// by the param set line of the pins part, so a save and the desk's file keep them (V06,
// V08), and the output panel holding them shows, as open shows a picture it opens.
// Refused for one no node of the view shown makes, naming the line that lists them.
void pin_image(VP::Call &call, const Own &graph) {
  const std::string image(call.arguments().front());
  if (graph.pins.empty())
    throw std::runtime_error("this graph keeps no pins: it is in no desk's panel");
  const std::string_view shown = showing(call, graph);
  if (!makes(call, graph.panes, shown, image))
    throw std::runtime_error(
        std::format("{} is no image a node of {} makes; info <node> lists a node's ports",
                    image,
                    VP::view_said(shown)));
  const VP::View *const own = call.view(graph.view);
  const std::string pins = own ? pins_for(*own, graph.pins, image) : graph.pins;
  const VP::Node *const node = own ? own->node(pins) : nullptr;
  std::vector<std::string> held =
      node ? split_names(param_value(*node, holds_param)) : std::vector<std::string>();
  if (std::ranges::find(held, image) == held.end()) {
    held.push_back(image);
    call.commands().send(std::format(
        "{}: param set {} {} {}", graph.view, pins, holds_param, joined_names(held)));
  }
  call.commands().send(
      std::format("{}: param set {} {} {}", graph.view, pins, shown_param, image));
  call.commands().send(std::format("{}: panel show {}", graph.view, pins));
  call.reply(std::format("pinned {} in the output panel", image));
}

// A file, by its path as file_shown reads it, as a menu names it from where the prompt
// is: its rows in the box the level shows it in, its own, as in a folder or a node's
// inside, else behind the rows of the box of its node; those a range names or from its
// first, in place of what the box showed, an image or code, one a box. Shown already and
// given no range, it hides them again; given one, it shows those rows, and a range past
// the file's last row is refused, as a file that is no text is (A02). A file of a node
// with neither box here shows once the graph shows one. A file beside the manifest is
// the top node's, root's.
void preview_code(VP::Call &call, const Own &graph) {
  const std::span<const std::string_view> words = call.arguments();
  const VP::View *const view = call.view(showing(call, graph));
  if (!view || view->file.empty())
    throw std::runtime_error(std::format(
        "{} is no file of a node: the graph shows no view with a folder", words.front()));
  const std::filesystem::path folder = view->file.parent_path();
  const auto [whole, file] = file_shown(call, graph.level, folder, words.front());
  const std::size_t own = graph.level.file_box(whole);
  const std::string node = node_of_file(file);
  if (own == no_box && ((node == VP::top_node && !VP::is_top(*view, node)) ||
                        std::ranges::none_of(view->nodes, [&](const VP::Node &each) {
                          return each.name == node;
                        })))
    throw std::runtime_error(std::format(
        "{} is no file of a node: a node's files are in its folder, as tone/Tone.comp",
        words.front()));
  if (call.files().first_bytes(whole.string(), sniffed_bytes).find('\0') !=
      std::string::npos)
    throw std::runtime_error(std::format(
        "{} is not text: it holds a zero byte; open shows a picture", words.front()));
  std::string entry = file;
  if (words.size() > 1) {
    const RowRange range = range_of(words[1]);
    if (const std::size_t rows = row_count(call.files().read(whole.string()));
        range.first > rows)
      throw std::runtime_error(std::format(
          "{} has {} rows, so {} shows none of them", words.front(), rows, words[1]));
    std::format_to(
        std::back_inserter(entry), "{}{}-{}", range_mark, range.first, range.last);
  }
  const std::size_t at = graph.level.holding(node);
  const std::string_view box =
      at == no_box ? std::string_view(node) : std::string_view(graph.level.box(at).name);
  Previews previewed = previews_now(call, graph);
  const bool hides = words.size() == 1 &&
                     std::ranges::any_of(previewed.here, [&](const std::string &each) {
                       return file_entry(each).first == file;
                     });
  std::erase_if(previewed.here, [&](const std::string &each) {
    return own == no_box
               ? VP::within(entry_node(each), box)
               : each.find('/') != std::string::npos &&
                     graph.level.file_box(folder / file_entry(each).first) == own;
  });
  if (!hides)
    previewed.here.push_back(entry);
  send_previews(call.commands(), graph, previewed);
  if (own != no_box)
    call.reply(std::format(
        "{} {} in its box", hides ? "hid" : "showed", hides ? file + "'s rows" : entry));
  else
    call.reply(hides ? std::format("hid {}'s rows behind {}'s", file, box)
                     : std::format("showed {} behind {}'s rows", entry, box));
}

// The box shows the image in place of another it shows, its node's or a node's inside
// it, or, shown already, none,
// by the param set line of the graph's previews, so a save and the desk's file keep it
// (V06, V08): a box shows none until asked, as an image costs a pass a frame. Refused
// for an image of the view the graph runs in, whose own connections take its images, so
// the engine hands it none.
void preview_image(VP::Call &call, const Own &graph) {
  if (call.arguments().front().find('/') != std::string_view::npos)
    return preview_code(call, graph);
  const std::string image(call.arguments().front());
  if (call.arguments().size() > 1)
    throw std::runtime_error(std::format("{} is an image; rows go with a file of a node, "
                                         "as graph preview tone/Tone.comp 3-8",
                                         image));
  const std::string_view shown = showing(call, graph);
  const std::string_view named = VP::view_said(shown);
  if (shown == graph.view)
    throw std::runtime_error(std::format(
        "the graph runs in {}, whose images only its own connections take; a box shows "
        "another view's, as the output panel does",
        named));
  if (!makes(call, graph.panes, shown, image))
    throw std::runtime_error(
        std::format("{} is no picture a node of {} makes, as a depth is none; info "
                    "<node> lists a node's ports",
                    image,
                    named));
  // One a box at a time: the box of the level shown holding the node, or the node's own,
  // as at another level.
  const std::size_t at = graph.level.holding(VP::port_node(image));
  const std::string_view box =
      at == no_box ? VP::port_node(image) : std::string_view(graph.level.box(at).name);
  Previews previewed = previews_now(call, graph);
  const bool hides = std::ranges::find(previewed.here, image) != previewed.here.end();
  std::erase_if(previewed.here, [&](const std::string &each) {
    return VP::within(entry_node(each), box);
  });
  if (!hides)
    previewed.here.push_back(image);
  else
    graph.panes.fill(image); // shown again, it fills its box whole
  send_previews(call.commands(), graph, previewed);
  call.reply(hides ? std::format("hid {} behind {}'s rows", image, box)
                   : std::format("showed {} behind {}'s rows", image, box));
}

} // namespace
