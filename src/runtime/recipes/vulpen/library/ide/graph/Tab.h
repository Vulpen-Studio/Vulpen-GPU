#pragma once

#include "contracts/Item.h"
#include "contracts/Place.h"
#include "contracts/Relation.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Connections.h"
#include "shared/Strip.h"
#include "Boxes.h"
#include "Level.h"
#include "Link.h"
#include "Stateless.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Graph.h includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: where the graph is, as its tab
// and its place say it.
namespace {

// "And whither I go ye know, and the way ye know." John 14:4

// What the tab names, borrowed: a graph by its view, its name and its kind, and what it
// shows.
struct Titled {
  const std::string &view; // the graph runs in
  const std::string &name;
  const std::string &kind; // of its panel
  const VP_VIEW::Relations &relations;
  const Level &level;
};

// Where the graph is, said twice: as a folder in its place, which its terminals, the
// panels and the menus read, and as the words of its tab, a line each to go there. The
// words are named again only as what they say changes, so a frame at rest names none.
class Tab {
public:
  void bind(VP::Bind &node) {
    _place = &node.output<VP_VIEW::Place>(place_port);
    _place->graph = node.name();
    _words = &node.output<VP_VIEW::Items>("tabs");
    find_link(node.view(), node.param<std::string>(linked_param, ""));
    find_terminals(node.view());
  }

  const VP_VIEW::Place &place() const {
    return *_place;
  }

  // Whether the focus is on a terminal its place reaches.
  bool reaches(std::string_view focus) const {
    return std::ranges::find(_terminals, focus) != _terminals.end();
  }

  // Whether the focus is on the terminal linked with the graph, whose cd moves the graph
  // while the person looks at that terminal.
  bool linked_in(std::string_view focus) const {
    return !_place->linked.empty() && focus == _place->linked;
  }

  // Where a cd took the graph, as the frame's follow will find it, so a line typed after
  // it in one paste counts from there already; and the node gone into, if one is.
  void went(std::string folder, std::string_view node) {
    _place->node = node;
    if (_place->folder != folder) {
      _place->folder = std::move(folder);
      stale();
    }
  }

  // Before the first frame named it.
  bool unnamed() const {
    return _words->empty();
  }

  void stale() {
    _named = false;
  }

  // Whether another folder is asked than the place last followed.
  bool lags(const VP_VIEW::Relations &relations) const {
    return relations.asked != _followed;
  }

  // The folder of what shows, as it changes: the folder asked, as soon as a line asks it,
  // as ls lists it, not once it is read, which takes seconds for a repository; or the
  // folder of the node whose inside shows, which holds its files and the nodes inside it
  // (RV08), or of the view; none at the top of the start view, which shows no folder, as
  // cd answers / there.
  void follow(const VP_VIEW::Relations &relations,
              const Level &level,
              const VP::View *edited,
              const VP::View *flat) {
    _followed = relations.asked;
    std::filesystem::path folder(relations.asked);
    std::string_view inside;
    if (folder.empty() && edited && flat) {
      const VP::Node *const scope = flat->node(level.boxes().scope);
      const bool top = level.boxes().scope.empty() || !scope;
      folder = !top                    ? scope->folder
               : level.shown().empty() ? std::filesystem::path()
                                       : edited->file.parent_path();
      inside = top ? std::string_view() : level.boxes().scope;
    }
    went(folder.string(), inside); // its words count from the place
  }

  // The tab names where the graph is, a word a level, joined as one tab, a press on a
  // word going there as cd and the inside param go: its own word for the view vulpen
  // started with, a copy's numbered, then the views hosting the view shown, that view and
  // the nodes whose inside shows, or the folders down to the one shown, from the folder
  // holding its repository's top, so the repository's name leads them. Where it is takes
  // no line. A press types the line in this graph's terminal, so its path counts from
  // that terminal's folder, as the prompt's do. The tab's close mark takes the graph away
  // while another of its desk stays, else hides its panel, as a terminal's own tab's
  // does. It names the view the graph runs in, as the panel's close mark does: the
  // docking finds a node inside a recipe, as this one inside its graph-editor, only by a
  // line to its own view, and a press goes to the current one. At the strip's right,
  // where the desk has a terminal, the button that links the graph with it.
  void name(VP::Cook &frame, const Titled &graph) {
    if (std::exchange(_named, true))
      return;
    _words->clear();
    const auto word = [&](std::string label, std::string line) {
      _words->push_back({.label = std::move(label),
                         .command = std::move(line),
                         .current = true,
                         .joined = !_words->empty()});
    };
    const std::filesystem::path typed_at =
        _terminals.empty()
            ? std::filesystem::path(_place->folder)
            : prompt_folder(_place->linked == _terminals.front() ? _place->folder
                                                                 : _typed_from,
                            frame.commands().current(),
                            [&](std::string_view v) { return frame.view(v); });
    const std::filesystem::path prompt =
        typed_at.empty() ? std::filesystem::current_path() : typed_at;
    const auto cd = [&](const std::filesystem::path &folder) {
      return std::format("cd {}", VP::quoted(typed_path(folder, prompt)));
    };
    const VP::View *const top = frame.view("");
    const std::string_view copy = copy_number(graph.name);
    word(std::format("{}{}{}", graph.kind, copy.empty() ? "" : " ", copy),
         top ? cd(top->file.parent_path()) : std::string());
    if (const std::filesystem::path folder(graph.relations.folder); !folder.empty()) {
      std::filesystem::path at = std::filesystem::path(graph.relations.top).parent_path();
      for (const std::filesystem::path &name : folder.lexically_relative(at)) {
        at /= name;
        word(
            std::format("{}{}", _words->size() == 1 ? " - " : "/", name.generic_string()),
            cd(at));
      }
    } else {
      std::vector<std::string> views; // the view shown, after the views hosting it
      for (std::optional<std::string> view = graph.level.shown(); view && !view->empty();
           view = host_of(frame, *view))
        views.insert(views.begin(), *view);
      for (const std::string &view : views)
        if (const VP::View *const hosted = frame.view(view))
          word(std::format(" - {}", view), cd(hosted->file.parent_path()));
      const std::string_view scope = graph.level.boxes().scope;
      for (std::size_t from = 0; from < scope.size();) {
        const std::size_t end = std::min(scope.find('.', from), scope.size());
        word(std::format("{}{}", from == 0 ? " - " : ".", scope.substr(from, end - from)),
             std::format("{}: param set {} inside {}",
                         graph.view,
                         graph.name,
                         scope.substr(0, end)));
        from = end + 1;
      }
    }
    _words->front().key = tab_key(graph.name);
    _words->back().command.clear();
    _words->back().close = std::format("{}: panel hide {}", graph.view, graph.name);
    if (!_linkable.empty())
      _words->push_back(link_button(_linkable, _place->linked, graph.view, graph.name));
  }

private:
  // The terminal linked with the graph, and those it may be linked with, which its button
  // names, as the view is now.
  void find_link(const VP::View &view, std::string_view named) {
    std::vector<std::string> linkable = link_terminals(view, _place->graph);
    std::string linked = linked_terminal(view, _place->graph, named, linkable);
    if (_place->linked == linked && linkable == _linkable)
      return;
    _place->linked = std::move(linked);
    _linkable = std::move(linkable);
    _named = false;
  }

  void find_terminals(const VP::View &view) {
    // Its place reaches the menus too, which a press in any graph opens.
    _terminals.clear();
    for (const VP::Connection &connection : view.connections)
      if (connection.from.node == _place->graph && connection.from.port == place_port)
        for (const VP::Endpoint &to : connection.to)
          if (const VP::Node *const found = view.node(to.node);
              found && found->recipe == terminal_recipe)
            _terminals.push_back(to.node);
    // The one linked with the graph first, as it runs the graph's lines.
    if (const auto linked = std::ranges::find(_terminals, _place->linked);
        linked != _terminals.end())
      std::ranges::rotate(_terminals.begin(), linked, linked + 1);
    // A press on its tab's words runs them in its terminal, which counts their paths from
    // its own folder, so they are named again as cd there moves it.
    if (const std::string_view own =
            _terminals.empty() ? std::string_view()
                               : held_param(view, _terminals.front(), prompt_param);
        own != _typed_from) {
      _typed_from = own;
      _named = false;
    }
  }

  VP_VIEW::Place *_place = nullptr; // the panels and the menus read it too
  VP_VIEW::Items *_words = nullptr;
  std::string _followed; // the folder asked as the place last followed it
  bool _named = false;
  std::vector<std::string> _terminals; // its place reaches, as named
  std::vector<std::string> _linkable;  // the terminals it may be linked with
  // The first's folder param, as its bind read the view: where cd typed there moved it,
  // which the words count from, as that terminal runs them; empty for none.
  std::string _typed_from;
};

} // namespace
