// The files part's operator. It runs past 1000 lines (CPP12): its class keeps its methods
// to one file, in the unnamed namespace so two copies of the part never clash, with the
// helpers that find where a path lies in a hosted view; the starts' ways and what
// follows a rename are in Ways.h and Follow.h beside it.
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "Follow.h"
#include "Ways.h"
#include "shared/Paths.h"
#include "shared/Words.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "Therefore if any man be in Christ, he is a new creature: old things are passed away;
// behold, all things are become new." 2 Corinthians 5:17

constexpr std::string_view manifest = "view.vlp";
// The folders at a view's top that hold what its nodes share (RV05, RV09), so neither is
// a node's, nor any folder in them.
constexpr std::array<std::string_view, 2> shared_folders{"contracts", "shared"};
// What new starts a file with, by its extension: the start file of that extension in the
// start folder, the least that builds and runs, a draw stage's handing its color on, so
// a draw's starts made one at a time in any order draw together. Each other way data
// goes between the node's files is commented out, its lines numbered alike in every
// start, for the person to uncomment what they use. In it Name becomes the class the
// file's stem names, Name.cpp the node's C++ and <node> the node. Then the word its node
// needs to run it, which the node gets where it has none: the three corners of the
// start's triangle, and one workgroup of its threads. A file of any other extension
// starts empty. New makes only the files a line names.
struct Start {
  std::string_view extension;
  std::string_view word; // as node set takes it; empty for none
};
constexpr std::array<Start, 8> starts{{{".vert", "vertex_count=3"},
                                       {".tesc", ""},
                                       {".tese", ""},
                                       {".geom", ""},
                                       {".frag", ""},
                                       {".comp", "invocations=64"},
                                       {".cpp", ""},
                                       {".h", ""}}};
// The files only a node runs, its shaders and its C++: made at a project's top, they make
// the top folder its node, node root (RV08).
constexpr std::array<std::string_view, 7> run_by_nodes{
    ".vert", ".tesc", ".tese", ".geom", ".frag", ".comp", ".cpp"};
constexpr std::string_view start_name = "Name";
constexpr std::string_view start_cpp = "Name.cpp";
constexpr std::string_view start_node = "<node>";
// Where a remove keeps what it takes, under the .vulpen/ of the view holding it, a folder
// the time it went, so undo brings it back and a person finds it there; git ignores it.
constexpr std::string_view kept_folder = ".vulpen";
constexpr std::string_view trash_folder = "trash";
// What the top folder of a git repository holds, a folder, or a file in a worktree: a
// remove of a path no view holds looks for its trash no further up (F-397).
constexpr std::string_view repository_mark = ".git";
// How long a trash keeps what a remove put there: as a remove fills it more, what went
// earlier goes for good, so a trash holds at most a month of removes however long vulpen
// runs (A03), where undo reaches only the last lines of this run.
constexpr std::chrono::days trash_kept{30};
// A remove's folder in a trash, named by the time it went, digits where the 0s are, and
// -2 on for a second remove that second, so its name sorts as its time does.
constexpr std::string_view stamp_shape = "00000000T000000Z";

std::string stamp(std::chrono::system_clock::time_point time) {
  return std::format("{:%Y%m%dT%H%M%SZ}", std::chrono::floor<std::chrono::seconds>(time));
}

// Whether a folder in a trash is a remove's, by its name; a person's own stays.
bool stamped(std::string_view name) {
  if (name.size() < stamp_shape.size())
    return false;
  for (std::size_t at = 0; at < stamp_shape.size(); ++at)
    if (stamp_shape[at] == '0' ? name[at] < '0' || name[at] > '9'
                               : name[at] != stamp_shape[at])
      return false;
  return true;
}

// A path as the prompt shows a folder, from where vulpen started, so an answer names it
// as the person typed it.
std::string shown(const std::filesystem::path &path) {
  return path.lexically_proximate(std::filesystem::current_path()).generic_string();
}

// What its folder lists of a path: a file's name, a folder's with a / after it.
bool listed(VP::FilePort &files,
            const std::filesystem::path &path,
            std::string_view end) {
  const std::vector<std::string> names = files.list(path.parent_path().string());
  return std::ranges::find(names, path.filename().string() + std::string(end)) !=
         names.end();
}

bool there(VP::FilePort &files, const std::filesystem::path &path) {
  return listed(files, path, "") || listed(files, path, "/");
}

// The name its folder lists that is one with the path's where a system reads names but
// for case, as listed; none where it lists none such. A name a line makes, or moves to,
// is taken so on every system, as a project moves between them (F-234).
std::optional<std::string> taken(VP::FilePort &files, const std::filesystem::path &path) {
  return listed_as(files.list(path.parent_path().string()), path.filename().string());
}

// Refused where a path a line makes or moves to, or a folder on its way that the line
// would make, is taken: by the name itself, or by one Windows and macOS read as one with
// it, but for an entry of the line's own, as a rename's from.
void check_free(VP::FilePort &files,
                const std::filesystem::path &path,
                const std::filesystem::path &own = {}) {
  for (std::filesystem::path at = path; at.has_relative_path(); at = at.parent_path()) {
    if (at != path && there(files, at))
      return;
    const std::optional<std::string> held = taken(files, at);
    if (!held || (!own.empty() && at.parent_path() == own.parent_path() &&
                  bare(*held).string() == own.filename().string()))
      continue;
    if (bare(*held).string() == at.filename().string())
      throw std::runtime_error(std::format("{} is there already", shown(path)));
    throw std::runtime_error(std::format("{} would be one with {} beside it on Windows "
                                         "and macOS, which read names but for "
                                         "case: name it otherwise",
                                         shown(at),
                                         *held));
  }
}

// A manifest's text with each node a recipe's rename renames, `old` or inside it, named
// anew where the text names it, its [node] header and its connections' from and to,
// every other byte as it was: a save of the view would drop the comments over a renamed
// node, as a library component's verse, since a save keeps a comment by the name it sits
// under (F-239).
std::string renamed_nodes(std::string_view text,
                          std::string_view old_name,
                          std::string_view new_name) {
  std::string out;
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    std::string line(text.substr(at, end - at));
    const std::size_t indent = line.find_first_not_of(VP::blanks);
    const std::string_view code = indent == std::string::npos
                                      ? std::string_view()
                                      : std::string_view(line).substr(indent);
    std::size_t name = std::string::npos; // where a node's name starts in the line
    if (code.starts_with("[node \""))
      name = indent + 7;
    else if (code.starts_with("from") || code.starts_with("to")) {
      const std::size_t word = code.starts_with("from") ? 4 : 2;
      const std::size_t equals = code.find_first_not_of(VP::blanks, word);
      if (equals != std::string_view::npos && code[equals] == '=')
        name = line.find_first_not_of(VP::blanks, indent + equals + 1);
    }
    if (name != std::string::npos && name < line.size() &&
        VP::within(
            std::string_view(line).substr(name, line.find_first_of("\".", name) - name),
            old_name))
      line.replace(name, old_name.size(), new_name);
    out.append(line);
    if (end < text.size())
      out.push_back('\n');
    at = end + 1;
  }
  return out;
}

// Each whole word `from` in the text, whether code or a comment's, becomes `to`.
std::string replaced(std::string text, std::string_view from, std::string_view to) {
  for (std::size_t at = text.find(from); at != std::string::npos;
       at = text.find(from, at)) {
    const std::size_t end = at + from.size();
    if ((at != 0 && word_letter(text[at - 1])) ||
        (end != text.size() && word_letter(text[end]))) {
      at = end;
      continue;
    }
    text.replace(at, from.size(), to);
    at += to.size();
  }
  return text;
}

// The class a start names: its file's stem as a C++ class, Clock of Clock.cpp and MyNode
// of my-node.cpp; a stem no class can be named by is refused before a file is written.
std::string class_named(const std::filesystem::path &file) {
  const std::string stem = file.stem().string();
  const char first = stem.empty() ? '\0' : stem.front();
  const bool letter = (first >= 'a' && first <= 'z') || (first >= 'A' && first <= 'Z');
  if (!VP::is_name(stem) || !letter)
    throw std::runtime_error(std::format("{} names no C++ class: its name before the "
                                         "extension is letters, digits, _ and -, a "
                                         "letter first",
                                         shown(file)));
  return class_of(stem);
}

// Each `from` in the text becomes `to`, as a start's placeholders do, which no word
// holds.
std::string filled(std::string text, std::string_view from, std::string_view to) {
  for (std::size_t at = text.find(from); at != std::string::npos;
       at = text.find(from, at + to.size()))
    text.replace(at, from.size(), to);
  return text;
}

// Whether a path new is given names a folder: one ending in / or with no extension, as a
// node's name has none.
bool folder_word(std::string_view word) {
  return std::filesystem::path(word).filename().empty() || !bare(word).has_extension();
}

// Where a path lies in a view vulpen hosts: the name lines address the view with, the
// view as the edits so far left it, and the path from its folder, empty for the folder
// itself.
struct Held {
  std::string name;
  const VP::View *view = nullptr;
  std::filesystem::path inside;
};

// A view vulpen hosts: the name lines address it with, empty for the view vulpen started
// with, the view, and its folder.
struct Hosted {
  std::string name;
  const VP::View *view = nullptr;
  std::filesystem::path folder;
};

// From the start view down the views each hosts.
std::vector<Hosted> hosted_views(VP::Call &call) {
  std::vector<Hosted> views;
  std::vector<std::string> names{std::string()};
  for (std::size_t at = 0; at < names.size(); ++at) {
    const VP::View *const view = call.view(names[at]);
    if (!view)
      continue;
    for (const VP::Child &child : view->children)
      names.push_back(child.name);
    views.push_back(
        {names[at],
         view,
         std::filesystem::absolute(view->file.parent_path()).lexically_normal()});
  }
  return views;
}

// The hosted view whose folder holds the path nearest; none for a path no hosted view's
// folder holds, which is a folder like any other, as a project not loaded is.
std::optional<Held> held_by(VP::Call &call, const std::filesystem::path &path) {
  std::optional<Held> nearest;
  for (const Hosted &hosted : hosted_views(call)) {
    std::filesystem::path inside = path.lexically_relative(hosted.folder);
    if (inside.empty() || *inside.begin() == "..")
      continue;
    if (inside == ".")
      inside.clear();
    if (!nearest || std::distance(inside.begin(), inside.end()) <
                        std::distance(nearest->inside.begin(), nearest->inside.end()))
      nearest = Held{hosted.name, hosted.view, inside};
  }
  return nearest;
}

// The node whose folder a folder of a view is, by its path from the view's folder:
// ui/panel is ui.panel's (RV08); none for the shared folders, the hidden ones, as
// .vulpen, and what they hold, where no node is.
std::optional<std::string> node_of(const std::filesystem::path &inside) {
  std::string name;
  for (const std::filesystem::path &part : inside) {
    const std::string word = part.string();
    if (word.starts_with('.') ||
        (name.empty() && std::ranges::find(shared_folders, word) != shared_folders.end()))
      return std::nullopt;
    name += (name.empty() ? "" : ".") + word;
  }
  return name;
}

bool named(const VP::View &view, std::string_view node) {
  return std::ranges::find(view.nodes, node, &VP::Node::name) != view.nodes.end();
}

// Each folder a folder holds, at any depth, as the path at holds it once brought there,
// parents first; a link to a folder, which a copy brings as the link, is one and holds
// none (F-235).
template <class Add>
void each_below(VP::FilePort &files,
                const std::filesystem::path &from,
                const std::filesystem::path &at,
                const Add &add) {
  for (const std::string &name : files.list(from.string()))
    if (name.ends_with('/')) {
      add(at / bare(name));
      if (!files.linked((from / bare(name)).string()))
        each_below(files, from / bare(name), at / bare(name), add);
    }
}

// The node a folder in a view is, which the nodes a line adds take unless a node or a
// folder before it is that node already. A folder whose name no node's could be, or a
// view the view hosts has, is refused before anything is written (A02, F-236).
void add_folder(std::vector<std::string> &nodes,
                const Held &held,
                const std::filesystem::path &inside) {
  const VP::View &view = *held.view;
  const std::optional<std::string> node = node_of(inside);
  if (node == VP::top_node && VP::is_top(view, *node))
    throw std::runtime_error(std::format(
        "{}/ at the top of view {} would be a node named {}, which is the top "
        "folder's: name the folder otherwise",
        inside.generic_string(),
        view.name,
        *node));
  if (node &&
      std::ranges::find(view.children, *node, &VP::Child::name) != view.children.end())
    throw std::runtime_error(std::format(
        "{}/ in view {} would be a node named {}, a view it hosts: name the folder "
        "otherwise",
        inside.generic_string(),
        view.name,
        *node));
  if (!node || named(view, *node) || std::ranges::find(nodes, *node) != nodes.end())
    return;
  if (!VP::is_name(inside.filename().string()))
    throw std::runtime_error(
        std::format("{}/ in view {} would be node {}'s folder, as every folder in a "
                    "view is a node's "
                    "(RV08), but a node's name holds letters, digits, _ and -",
                    inside.generic_string(),
                    view.name,
                    *node));
  nodes.push_back(*node);
}

// Every folder in a view is a node's (RV08), so the folders a line makes there are nodes
// the line adds: each folder on the way to the path no node names, and, for a folder
// brought there, the path itself and every folder below it, as a copy or a move brings
// them, parents first.
std::vector<std::string> nodes_for(VP::FilePort &files,
                                   const Held &held,
                                   bool folder,
                                   const std::optional<std::filesystem::path> &brought) {
  std::vector<std::string> nodes;
  const VP::View &view = *held.view;
  const auto add = [&](const std::filesystem::path &inside) {
    add_folder(nodes, held, inside);
  };
  std::filesystem::path inside;
  for (const std::filesystem::path &part : held.inside) {
    inside /= part;
    if (inside == held.inside && !folder)
      break;
    add(inside);
  }
  if (folder && brought)
    each_below(files, *brought, held.inside, add);
  const bool runs = std::ranges::find(run_by_nodes, held.inside.extension().string()) !=
                    run_by_nodes.end();
  // An app's top is its own node already, named like its folder.
  if (!folder && runs && !held.inside.has_parent_path() && !named(view, VP::top_node) &&
      VP::is_top(view, VP::top_node))
    nodes.emplace_back(VP::top_node);
  return nodes;
}

// A folder holding a hosted view's folder, as projects/ holds every project's, moves and
// goes only once that view is let go, as the view's own folder does.
void check_holds(VP::Call &call, const std::filesystem::path &path) {
  for (const Hosted &hosted : hosted_views(call)) {
    const std::filesystem::path inside = hosted.folder.lexically_relative(path);
    if (inside.empty() || inside == "." || *inside.begin() == "..")
      continue;
    throw std::runtime_error(
        hosted.name.empty()
            ? std::format("{}/ holds {}/, the folder of the view vulpen started with, "
                          "which stays while vulpen runs",
                          shown(path),
                          shown(hosted.folder))
            : std::format("{}/ holds {}/, view {}'s folder, which stays while the view "
                          "runs: view close {} lets it go",
                          shown(path),
                          shown(hosted.folder),
                          hosted.name,
                          hosted.name));
  }
}

// A view's folder and manifest move and go only with the lines that keep a view and its
// folders together, which the refusal names (A02); a node's folder takes its node along.
void check_kept(VP::Call &call,
                const std::optional<Held> &held,
                const std::filesystem::path &path,
                bool renaming) {
  check_holds(call, path);
  if (!held)
    return;
  if (held->inside.empty() || held->inside == manifest)
    throw std::runtime_error(std::format(
        "{} is view {}'s {}, which {}",
        shown(path),
        held->view->name,
        held->inside.empty() ? "folder" : "manifest",
        renaming
            ? std::format("{}: view rename <name> moves", held->view->name)
            : std::format("goes once view close {} lets the view go", held->view->name)));
}

// The node whose folder a path in a view is; none for any other path.
std::optional<std::string> node_at(const std::optional<Held> &held) {
  if (!held || held->inside.empty())
    return std::nullopt;
  std::optional<std::string> node = node_of(held->inside);
  return node && named(*held->view, *node) ? node : std::nullopt;
}

// A node and the words a line gives it, each after a blank, as node add and node set
// take them.
struct Words {
  std::string node;
  std::string words;
};

// What a line changes in a view's graph, known before anything is written: the nodes it
// adds, and the words it sets on nodes the view has.
struct Graphed {
  std::string view; // the name lines address it with
  std::vector<Words> adds;
  std::vector<Words> sets;
  std::vector<std::string> then; // lines after those, before the save, as a rename's
};

Graphed &graphed(std::vector<Graphed> &graphs, const std::string &view) {
  const auto found = std::ranges::find(graphs, view, &Graphed::view);
  return found != graphs.end() ? *found : graphs.emplace_back(Graphed{.view = view});
}

// The word a start needs, given to a node as the line adds it, or set on the view's node,
// while the node counts nothing yet, by the view's words or the line's: a node counts its
// vertices or its invocations, never both, so a start that asks for the other leaves it,
// for the bind to name (A02).
void give(Graphed &graph,
          const VP::View &view,
          const std::string &node,
          std::string_view word) {
  std::string words; // the node's, as the view and the line give them
  if (const auto had = std::ranges::find(view.nodes, node, &VP::Node::name);
      had != view.nodes.end())
    for (const VP::Word &given : VP::words_of(*had))
      words.append(std::format(" {}={}", given.key, given.value));
  const auto added = std::ranges::find(graph.adds, node, &Words::node);
  if (added != graph.adds.end())
    words.append(added->words);
  for (const Words &set : graph.sets)
    if (set.node == node)
      words.append(set.words);
  const bool counts = std::ranges::any_of(starts, [&](const Start &start) {
    const std::string_view key = start.word.substr(0, start.word.find('='));
    return !key.empty() && words.find(std::format(" {}=", key)) != std::string::npos;
  });
  if (counts)
    return;
  if (added != graph.adds.end())
    added->words.append(" ").append(word);
  else
    graph.sets.push_back({node, std::format(" {}", word)});
}

// Files and folders made, renamed, copied and deleted through the file port (V05), so a
// person does all of it from inside vulpen, by lines a GUI sends too (V06). A path typed
// counts from the folder the prompt shows, as in a shell, and one in a script from beside
// it. In a view vulpen hosts every folder is a node's (RV08): a folder a line makes or
// brings there is a node, which the line adds, so new makes nodes as it makes their
// folders, and a shader or C++ file it makes starts as the least code that builds and
// runs; a line that would move or delete a node's folder or the view's own is
// refused, naming the line that keeps them together (A02), and so is a folder in an app,
// whose nodes use the library's recipes as they are. Nothing is written over: a line
// whose path is taken is refused, and a folder holding files goes only with force, as
// quit force ends a run that would lose work.
class Files final : public VP::Operator {
  void bind(VP::Bind &node) override {
    // A part's folder is <recipes>/vulpen/library/parts/<name>; the apps are beside the
    // library, and the other groups of recipes beside vulpen's.
    _recipes = std::filesystem::path(node.folder())
                   .parent_path()
                   .parent_path()
                   .parent_path()
                   .parent_path();
    for (std::size_t start = 0; start < starts.size(); ++start)
      _starts[start] =
          node.file(std::format("start/{}{}.in", start_name, starts[start].extension));
    _new = node.command("new [<file>...]",
                        "makes files and folders, and the folders they are in: a path "
                        "ending in / or with no extension a folder, else a file, a "
                        "shader's or C++'s with the least code that builds and runs, "
                        "and each way data takes commented out, numbered alike in every "
                        "file; a .cpp and a .comp or .vert made in one line come joined; "
                        "in a view a folder is a node, which it adds, a draw's with its "
                        "vertex_count and a dispatch's with its invocations, and a "
                        "shader or C++ file at a project's top makes the top node root; "
                        "with none, what the folder typed at's menu offers: the draw "
                        "stage its files lack first, as a lone .vert's .frag, else at a "
                        "view's top a node node1/ on, the first free");
    _rename = node.command("rename <file> <file>",
                           "renames a file or a folder, or moves it, into folders made "
                           "for it, in a view nodes; a node's folder renames the node, "
                           "the nodes inside it and the connections naming them, inside "
                           "another node's folder inside that node; a view's folder "
                           "moves with view rename");
    _copy =
        node.command("copy [<file>...]",
                     "copies a file to the second path, or with only the file "
                     "beside it, as Name2.cpp, numbered on while taken, or a folder "
                     "with all it holds, whole or not at all; in a view each folder "
                     "it brings is a node, which it adds, and a node's folder or a "
                     "recipe's comes as recipe drop brings one: with its words, the "
                     "nodes inside it, their connections and the contracts and shared "
                     "code they include; with none, what the part in focus has "
                     "selected, as control with c does");
    _remove =
        node.command("remove <file>",
                     "moves a file or an empty folder into the trash, .vulpen/trash/ "
                     "of the view holding it, where undo brings it back from and "
                     "which keeps it 30 days; a "
                     "node's folder takes the node with it, the nodes inside it and "
                     "their connections; a view's goes once view close let it go; "
                     "in the trash, it deletes");
    _remove_force =
        node.command("remove force <file>",
                     "moves a folder with all it holds into the trash, a node's "
                     "with the node, as remove does the rest");
  }

  void command(VP::Call &call) override {
    const std::span<const std::string_view> words = call.arguments();
    if (call.is(_new) && words.empty())
      make_offered(call);
    else if (call.is(_new))
      make(call);
    else if (call.is(_copy) && words.empty())
      copy_selected(call);
    else if (call.is(_copy) && words.size() == 1)
      move(call, bare(words[0]), beside(call.files(), bare(words[0])), true);
    else if (call.is(_copy) && words.size() != 2)
      throw std::runtime_error(
          std::format("copy takes a file and the path of its copy, or "
                      "nothing for what the part in focus has "
                      "selected, where it got {} word{}",
                      words.size(),
                      words.size() == 1 ? "" : "s"));
    else if (call.is(_rename) || call.is(_copy))
      move(call, bare(words[0]), bare(words[1]), call.is(_copy));
    else if (call.is(_remove) || call.is(_remove_force))
      remove(call, bare(words[0]), call.is(_remove_force), _filled);
  }

  // A trash a remove filled loses what it kept past trash_kept here, after the line, as
  // undo records what a line changes, and would keep a copy of all that goes.
  void cook(VP::Cook &cook) override {
    for (const std::filesystem::path &trash : std::exchange(_filled, {}))
      if (there(cook.files(), trash)) {
        const std::string oldest = stamp(std::chrono::system_clock::now() - trash_kept);
        for (const std::string &name : cook.files().list(trash.string()))
          if (name.ends_with('/') && stamped(name) && name < oldest)
            remove_all(cook.files(), trash / bare(name));
      }
  }

  // What new with no path makes, as the menu of the folder typed at offers it, by the
  // line it sends, so the log keeps the path (V08): the draw stage its files lack first,
  // in a node's folder or at a view's top, root's (RV08); else at the top a node node1/
  // on, the first its graph and folder do not hold.
  static void make_offered(VP::Call &call) {
    const std::filesystem::path folder = bare(call.resolved("."));
    const std::optional<Held> held = held_by(call, folder);
    if (!held)
      throw std::runtime_error(std::format(
          "{} is no view's folder, where new makes nodes; new <path> makes one there",
          shown(folder)));
    const auto node = std::ranges::find_if(held->view->nodes, [&](const VP::Node &each) {
      return VP::path_of(each.name) == held->inside;
    });
    std::vector<std::string> files;
    for (std::string &name : call.files().list(folder.string()))
      if (!name.ends_with('/') && !name.starts_with('.'))
        files.push_back(std::move(name));
    const std::vector<std::string> offered = lacking(files);
    std::string path =
        offered.empty() ? std::string() : (folder / offered.front()).string();
    if (node != held->view->nodes.end()) {
      if (offered.empty())
        throw std::runtime_error(std::format(
            "node {} lacks no draw stage; new <path> makes a file there", node->name));
    } else if (held->inside.empty()) {
      for (std::size_t number = 1; path.empty(); ++number)
        if (const std::string name = std::format("node{}", number);
            !taken(call.files(), folder / name) &&
            std::ranges::find(held->view->nodes, name, &VP::Node::name) ==
                held->view->nodes.end())
          path = (folder / name).string() + '/';
    } else {
      throw std::runtime_error(std::format(
          "{} is no node's folder, nor a view's top; new <path> makes one there",
          shown(folder)));
    }
    call.reply(call.commands().send(std::format("new {}", VP::quoted(path))));
  }

  // A copy's path beside the file or folder, as Name2.cpp or spin2, Name3.cpp beside
  // Name2.cpp, numbered on while taken.
  static std::filesystem::path beside(VP::FilePort &files,
                                      const std::filesystem::path &from) {
    const std::string name = from.stem().string();
    const auto [stem, first] = numbered(name);
    for (std::size_t number = first;; ++number)
      if (std::filesystem::path to =
              from.parent_path() /
              std::format("{}{}{}", stem, number, from.extension().string());
          !taken(files, to))
        return to;
  }

  // The keys that copy, as the window sends them, so the part in focus copies what it has
  // selected as at control with c, the line reaching it as a key does, a frame later
  // (V06); with nothing selected the clipboard stays as it was.
  static void copy_selected(VP::Call &call) {
    for (const std::string_view line : {"input key down control",
                                        "input key down c",
                                        "input key up c",
                                        "input key up control"})
      call.commands().send(line);
    call.reply("copied what the part in focus has selected");
  }

  // A path a line makes, and the start a file is saved with; none for a folder.
  using Made = std::pair<std::filesystem::path, std::optional<std::string>>;

  // Each path, all checked before one is made, so a line refused makes nothing: a folder
  // for one ending in / or with no extension, as a node's name has none, else a file, as
  // its start has it. In a view each folder made is a node the line adds, a node a start
  // needs a word of gets it where it has none, and each view is saved once.
  void make(VP::Call &call) const {
    std::vector<Graphed> graphs;
    std::string names;
    for (const auto &[path, text] : to_make(call, graphs)) {
      if (text)
        call.files().save(path.string(), *text);
      // None was there as the line began, so a folder there now is one a file of the
      // line was saved into (F-238).
      else if (!there(call.files(), path))
        call.files().make(path.string());
      names.append(names.empty() ? "" : ", ").append(shown(path)).append(text ? "" : "/");
    }
    call.reply(std::format("made {}{}", names, edit(call, graphs)));
  }

  // What a line makes, each path with its start, and the nodes it adds to each view's
  // graph; refused for a path there already, or named twice.
  std::vector<Made> to_make(VP::Call &call, std::vector<Graphed> &graphs) const {
    std::vector<std::filesystem::path> line; // the files it makes, which a start joins
    for (const std::string_view word : call.arguments())
      if (!folder_word(word))
        line.push_back(bare(word));
    std::vector<Made> made;
    for (const std::string_view word : call.arguments()) {
      const std::filesystem::path path = bare(word);
      const bool folder = folder_word(word);
      check_free(call.files(), path);
      if (std::ranges::any_of(made, [&](const Made &each) {
            return same_name(each.first.generic_string(), path.generic_string());
          }))
        throw std::runtime_error(std::format("{} is named twice", shown(path)));
      const std::optional<Held> held = held_by(call, path);
      Graphed *const graph = held ? &graphed(graphs, held->name) : nullptr;
      for (std::string &node : adopted(call, held, folder, std::nullopt))
        if (std::ranges::find(graph->adds, node, &Words::node) == graph->adds.end())
          graph->adds.push_back({std::move(node), {}});
      made.emplace_back(
          path,
          folder ? std::nullopt
                 : std::optional(started(call.files(), path, line, held, graph)));
    }
    return made;
  }

  // A file's start, by its extension: a shader's naming its node's C++, C++'s its class
  // by the file's stem where the start names one, and each naming its node in the lines
  // its comments give; joined to the C++ or shader the line makes beside it; and the word
  // it needs given to the node whose folder holds the file.
  std::string started(VP::FilePort &files,
                      const std::filesystem::path &file,
                      std::span<const std::filesystem::path> line,
                      const std::optional<Held> &held,
                      Graphed *graph) const {
    const auto start =
        std::ranges::find(starts, file.extension().string(), &Start::extension);
    if (start == starts.end())
      return {};
    const auto at = static_cast<std::size_t>(start - starts.begin());
    std::string text(files.text(_starts[at]));
    if (std::ranges::find(VP::stages, start->extension) != VP::stages.end())
      text = filled(std::move(text), start_cpp, cpp_beside(files, file, line));
    else if (text.find(start_name) != std::string::npos)
      text = replaced(std::move(text), start_name, class_named(file));
    std::optional<std::string> node =
        held ? node_of(held->inside.parent_path()) : std::nullopt;
    if (node && node->empty() && VP::is_top(*held->view, VP::top_node))
      node = VP::top_node; // the top folder's
    if (node && !node->empty()) {
      text = filled(std::move(text), start_node, *node);
      if (!start->word.empty())
        give(*graph, *held->view, *node, start->word);
    }
    if (const std::string_view ways = joined_ways(file, line); !ways.empty())
      text = joined(text, ways);
    return text;
  }

  // A rename takes what it names along, so a view's own folder stays where its name puts
  // it, and a node's folder takes its node; a copy leaves it, so only where the copy
  // lands counts, a node's folder or a recipe's coming as a drop. Both name the paths as
  // typed, as new and remove do.
  void move(VP::Call &call,
            const std::filesystem::path &from,
            const std::filesystem::path &to,
            bool copy) const {
    if (!there(call.files(), from))
      throw std::runtime_error(std::format("{} is not there", shown(from)));
    check_free(call.files(), to, copy ? std::filesystem::path() : from);
    if (!copy) {
      const std::optional<Held> left = held_by(call, from);
      check_kept(call, left, from, true);
      if (const std::optional<std::string> node = node_at(left))
        return rename_node(call, *left, *node, from, to);
    }
    const std::optional<Held> held = held_by(call, to);
    if (copy && held && listed(call.files(), from, "/") && drops(call.files(), from))
      if (const std::optional<std::string> name = node_of(held->inside);
          name && !name->empty())
        return call.reply(
            call.commands().send(std::format("{}: recipe drop {} {}",
                                             held->name,
                                             VP::quoted(from.string() + '/'),
                                             *name)));
    std::vector<Graphed> graphs;
    for (std::string &node : adopted(call, held, listed(call.files(), from, "/"), from))
      graphed(graphs, held->name).adds.push_back({std::move(node), {}});
    std::string also; // what a rename renamed in the files besides
    if (copy) {
      call.files().copy(from.string(), to.string());
    } else {
      const bool recipe = recipe_folder(call.files(), from);
      if (recipe)
        check_recipe_name(call.files(), from, to);
      std::vector<User> users =
          recipe ? users_of(call.files(), from.filename().string(), from)
                 : std::vector<User>();
      call.files().rename(from.string(), to.string());
      if (follow_class(call.files(), from, to))
        also = std::format(
            ", and its class {} to {}", from.stem().string(), to.stem().string());
      if (const std::optional<Held> left = held_by(call, from))
        if (const std::size_t sources =
                follow_includes(call.files(), left->view->file.parent_path(), from, to))
          also += std::format(
              ", and the includes of {} file{}", sources, sources == 1 ? "" : "s");
      if (recipe)
        also += follow_recipe(call, from, to, users);
    }
    call.reply(std::format("{} {} to {}{}{}",
                           copy ? "copied" : "renamed",
                           shown(from),
                           shown(to),
                           edit(call, graphs),
                           also));
  }

  // A recipe renamed keeps a name its users reach: none a group keeps what its recipes
  // share under, contracts and shared, as recipe make refuses them (RV05, RV09), and none
  // another recipe or a library folder holds, as the engine finds a recipe by its name
  // alone (F-197, F-362); each but for case, as Windows and macOS read names.
  void check_recipe_name(VP::FilePort &files,
                         const std::filesystem::path &from,
                         const std::filesystem::path &to) const {
    const std::string name = to.filename().string();
    for (const std::string_view kept : shared_folders)
      if (same_name(name, kept))
        throw std::runtime_error(std::format(
            "{}/{} is where a group keeps what its recipes share, so no recipe's name "
            "(RV05, RV09): name it otherwise",
            kept,
            kept == name ? "" : std::format(", as Windows and macOS read {},", name)));
    const std::optional<std::filesystem::path> other = recipe_named(files, name, from);
    if (!other)
      return;
    const bool holds = listed(files, *other / VP::manifest_file, "");
    throw std::runtime_error(std::format(
        "{} names {} {} already{}, and a recipe is found by its name alone, so the users "
        "of {} would {}: name it otherwise",
        name,
        holds ? "recipe" : "library folder",
        shown(*other),
        other->filename() == to.filename()
            ? ""
            : ", but for case, as Windows and macOS read names",
        from.filename().string(),
        holds ? "run that one" : "load that folder, which holds no recipe"));
  }

  // Whether a folder is a recipe's, which a rename renames: a group's, or a part's or a
  // component's of vulpen's library, holding its manifest.
  bool recipe_folder(VP::FilePort &files, const std::filesystem::path &folder) const {
    const std::filesystem::path inside = folder.lexically_relative(_recipes);
    const std::vector<std::filesystem::path> parts(inside.begin(), inside.end());
    const bool grouped = parts.size() == 2 && parts[0] != "vulpen";
    const bool library = parts.size() == 4 && parts[0] == "vulpen" &&
                         parts[1] == "library" &&
                         (parts[2] == "parts" || parts[2] == "components");
    return (grouped || library) && listed(files, folder / VP::manifest_file, "");
  }

  // The folder of a recipe named so but the one at own, in vulpen's library's kinds or a
  // group, names compared but for case, as Windows and macOS read them: the engine finds
  // a recipe by its name alone, vulpen's library first (Manifest.cpp recipe_folder), so a
  // second of a name is one its users never reach (F-197); none where none is. The engine
  // takes any folder of the library's kinds, manifest or none, as parts/shared, so such a
  // folder is taken too (F-362); a group's counts only with its manifest, as there.
  std::optional<std::filesystem::path>
  recipe_named(VP::FilePort &files,
               std::string_view name,
               const std::filesystem::path &own) const {
    const std::filesystem::path library = _recipes / "vulpen" / "library";
    std::vector<std::filesystem::path> tops{library / "parts", library / "components"};
    for (const std::string &group : files.list(_recipes.string()))
      if (group.ends_with('/') && group != "vulpen/" && !group.starts_with('.'))
        tops.push_back(_recipes / group.substr(0, group.size() - 1));
    for (const std::filesystem::path &top : tops) {
      std::vector<std::string> folders;
      for (std::string entry : files.list(top.string()))
        if (entry.ends_with('/')) {
          entry.pop_back();
          folders.push_back(std::move(entry));
        }
      if (const std::optional<std::string> held = listed_as(folders, name))
        if (const std::filesystem::path folder = top / *held;
            folder != own && (top.parent_path() == library ||
                              listed(files, folder / VP::manifest_file, "")))
          return folder;
    }
    return std::nullopt;
  }

  // A manifest that uses a recipe, as written, by its file.
  struct User {
    std::filesystem::path file;
    VP::View view;
  };

  // The manifests under the recipes' folder that use the recipe named, the apps', the
  // library's and each group's, but its own, as written: read before its folder moves,
  // so one that does not load refuses the line before anything changes (A02, RA04). A
  // hidden folder and a link are passed, as the walkers pass them (F-235).
  std::vector<User> users_of(VP::FilePort &files,
                             const std::string &name,
                             const std::filesystem::path &own) const {
    std::vector<User> users;
    std::vector<std::filesystem::path> folders{_recipes};
    while (!folders.empty()) {
      const std::filesystem::path folder = std::move(folders.back());
      folders.pop_back();
      for (const std::string &entry : files.list(folder.string())) {
        const std::filesystem::path path = folder / bare(entry);
        if (entry.starts_with('.'))
          continue;
        if (entry.ends_with('/')) {
          if (path != own && !files.linked(path.string()))
            folders.push_back(path);
        } else if (entry == VP::manifest_file &&
                   files.read(path.string()).find(name) != std::string::npos) {
          VP::View view = files.as_written(path.string());
          if (std::ranges::any_of(view.nodes, [&](const VP::Node &node) {
                return node.recipe.substr(0, node.recipe.find('@')) == name;
              }))
            users.push_back({path, std::move(view)});
        }
      }
    }
    std::ranges::sort(users, {}, &User::file);
    return users;
  }

  // A recipe's folder renamed renames the recipe (RV06): its own manifest names its node,
  // and the nodes inside it, anew, as a node's folder is its name (RV08), in its text,
  // so its uses stay uses, unfolded by none, and its comments stay (F-239); each recipe
  // using it names it anew, read and saved as written, and is named in the answer, so
  // the apps and components using it still load (F-240); and the drops of it in the
  // views hosted name it anew, recipe=<name>@<fingerprint>, so recipe sync still finds
  // it; a view not hosted is its own (V03) and names it as it did.
  std::string follow_recipe(VP::Call &call,
                            const std::filesystem::path &from,
                            const std::filesystem::path &to,
                            std::vector<User> &users) const {
    const std::filesystem::path written = to / VP::manifest_file;
    const std::string old_name = from.filename().string();
    const std::string new_name = to.filename().string();
    call.files().save(
        written.string(),
        renamed_nodes(call.files().read(written.string()), old_name, new_name));
    std::string using_it;
    for (User &user : users) {
      for (VP::Node &node : user.view.nodes)
        if (const std::size_t mark = node.recipe.find('@');
            node.recipe.substr(0, mark) == old_name)
          node.recipe =
              new_name + (mark == std::string::npos ? "" : node.recipe.substr(mark));
      call.files().save(user.view, user.file.string());
      using_it.append(using_it.empty() ? "" : ", ")
          .append(user.file.parent_path().filename().string());
    }
    // Each line first: a line sent replaces the view it changes, which the loop reads.
    std::vector<std::string> lines;
    for (const Hosted &hosted : hosted_views(call))
      for (const VP::Node &node : hosted.view->nodes)
        if (const std::size_t mark = node.recipe.find('@');
            mark != std::string::npos && node.recipe.substr(0, mark) == old_name)
          lines.push_back(std::format("{}: node set {} recipe={}{}",
                                      hosted.name,
                                      node.name,
                                      new_name,
                                      node.recipe.substr(mark)));
    for (const std::string &line : lines)
      call.commands().send(line);
    return std::format(", and recipe {} to {}{}{}",
                       old_name,
                       new_name,
                       users.empty() ? ""
                                     : std::format(", in the recipe{} using it, {}",
                                                   users.size() == 1 ? "" : "s",
                                                   using_it),
                       lines.empty() ? ""
                                     : std::format(", the recipe word of {} drop{}",
                                                   lines.size(),
                                                   lines.size() == 1 ? "" : "s"));
  }

  // A node's folder renamed renames the node, the nodes inside it and the connections
  // naming them, its folder going where the new path is, inside another node's folder
  // inside that node, and folders on the way no node names becoming nodes. It stays in
  // its view, whose edits these are; copy brings a node into another. The edits are
  // known, and the new name checked, before the folder moves.
  void rename_node(VP::Call &call,
                   const Held &held,
                   const std::string &node,
                   const std::filesystem::path &from,
                   const std::filesystem::path &to) const {
    const std::optional<Held> into = held_by(call, to);
    if (!into || into->name != held.name)
      throw std::runtime_error(std::format(
          "{}/ is node {}'s folder, which a rename moves within view {}; copy brings it "
          "into another",
          shown(from),
          node,
          held.view->name));
    const std::optional<std::string> name = node_of(into->inside);
    const bool nameable =
        std::ranges::all_of(into->inside, [](const std::filesystem::path &part) {
          return VP::is_name(part.string());
        });
    if (!name || name->empty() || !nameable)
      throw std::runtime_error(std::format(
          "{}/ would be no node's folder, as node {}'s must be: a node's name holds "
          "letters, digits, _ and -, and a shared or hidden folder holds no node",
          shown(to),
          node));
    if (VP::within(*name, node))
      throw std::runtime_error(std::format("{} would be inside {} itself", *name, node));
    // Its folder is not there, or the move would be refused, but the node may be, as
    // one made by a line before its folder; checked before the folder moves (F-241).
    if (named(*held.view, *name) ||
        std::ranges::find(held.view->children, *name, &VP::Child::name) !=
            held.view->children.end())
      throw std::runtime_error(std::format(
          "view {} has a node or view {} already, with no folder of its own: the rename "
          "takes another name",
          held.view->name,
          *name));
    std::vector<Graphed> graphs;
    Graphed &graph = graphed(graphs, held.name);
    for (std::string &way : adopted(call, into, false, std::nullopt))
      graph.adds.push_back({std::move(way), {}});
    graph.then = renames(*held.view, node, *name);
    call.files().rename(from.string(), to.string());
    call.reply(std::format("renamed {}/ to {}/, node {} to {}{}",
                           shown(from),
                           shown(to),
                           node,
                           *name,
                           edit(call, graphs)));
  }

  // Whether a folder is what a drop copies: a node's, as the nearest manifest at or above
  // it names it, or a recipe's own, in any group of them.
  bool drops(VP::FilePort &files, const std::filesystem::path &folder) const {
    std::filesystem::path at = folder;
    for (; !listed(files, at / manifest, ""); at = at.parent_path())
      if (at == at.parent_path())
        return false;
    if (at == folder) {
      const std::filesystem::path inside = folder.lexically_relative(_recipes);
      return !inside.empty() && *inside.begin() != "..";
    }
    const std::optional<std::string> node = node_of(folder.lexically_relative(at));
    return node && named(files.manifest((at / manifest).string()), *node);
  }

  // The nodes the folders a line makes or brings into a view are, known before anything
  // is written; in an app, which has no folders of its own, none may be.
  std::vector<std::string>
  adopted(VP::Call &call,
          const std::optional<Held> &held,
          bool folder,
          const std::optional<std::filesystem::path> &brought) const {
    if (!held)
      return {};
    std::vector<std::string> nodes = nodes_for(call.files(), *held, folder, brought);
    const std::filesystem::path inside =
        std::filesystem::absolute(held->view->file.parent_path())
            .lexically_normal()
            .lexically_relative(_recipes);
    if (!nodes.empty() && !inside.empty() && *inside.begin() != "..")
      throw std::runtime_error(std::format(
          "view {} is an app, whose nodes use the library's recipes as they are, so it "
          "holds no folder of its own, as node {} would; a project holds them",
          held->view->name,
          nodes.front()));
    return nodes;
  }

  // Each view's nodes added with their words, the words set and the lines after them
  // sent, which the engine writes into its manifest once the line typed ran, so it holds
  // every node whose folder is there; what the answer adds, as ", added node cube
  // vertex_count=3".
  static std::string edit(VP::Call &call, std::span<const Graphed> graphs) {
    std::string added;
    std::string given;
    std::size_t count = 0;
    for (const Graphed &graph : graphs) {
      for (const Words &add : graph.adds) {
        call.commands().send(
            std::format("{}: node add {}{}", graph.view, add.node, add.words));
        added.append(added.empty() ? "" : ", ").append(add.node).append(add.words);
        ++count;
      }
      for (const Words &set : graph.sets) {
        call.commands().send(
            std::format("{}: node set {}{}", graph.view, set.node, set.words));
        given.append(given.empty() ? "" : ", ").append(set.node).append(set.words);
      }
      for (const std::string &line : graph.then)
        call.commands().send(std::format("{}: {}", graph.view, line));
    }
    if (std::ranges::all_of(graphs, [](const Graphed &graph) {
          return graph.adds.empty() && graph.sets.empty() && graph.then.empty();
        }))
      return {};
    return std::format(
        "{}{}",
        added.empty() ? ""
                      : std::format(", added node{} {}", count == 1 ? "" : "s", added),
        given.empty() ? "" : std::format(", gave node {}", given));
  }

  // A node's folder takes the node out with it, the nodes inside it and the connections
  // they write and read, as the engine's edit does, before its files go, so no node is
  // left whose folder is gone; the view is saved, so its manifest names none either. What
  // goes moves into the trash in one rename, which undo takes back, its files whole
  // however large; what is in the trash already goes for good, as a person empties it so.
  // filled: where the trash it kept something in goes.
  static void remove(VP::Call &call,
                     const std::filesystem::path &path,
                     bool force,
                     std::vector<std::filesystem::path> &filled) {
    VP::FilePort &files = call.files();
    if (!there(files, path))
      throw std::runtime_error(std::format("{} is not there", shown(path)));
    const std::optional<Held> left = held_by(call, path);
    check_kept(call, left, path, false);
    const std::optional<Kept> kept = trash_for(call, left, path);
    const bool folder = listed(files, path, "/");
    const std::optional<std::string> node = folder ? node_at(left) : std::nullopt;
    // A link holds nothing a remove takes: the link goes, what it leads to stays (F-235).
    const bool link = files.linked(path.string());
    const std::size_t held = folder && !link ? count(files, path) : 0;
    const std::string some = std::format("{} file{}", held, held == 1 ? "" : "s");
    if (held > 0 && !force)
      throw std::runtime_error(
          std::format("{}/ holds {}: remove force {}/ moves them{} into the trash, where "
                      "undo brings them back from",
                      shown(path),
                      some,
                      shown(path),
                      node ? std::format(" and node {}", *node) : ""));
    std::vector<Graphed> graphs;
    if (node)
      graphed(graphs, left->name)
          .then.push_back(std::format("node remove keep {}", *node));
    const std::string saved = edit(call, graphs);
    if (kept) {
      files.rename(path.string(), kept->path.string());
      filled.push_back(kept->trash);
    } else
      remove_all(files, path);
    call.reply(std::format("{} {}{}{}{}{}{}",
                           kept ? "removed" : "deleted",
                           shown(path),
                           folder ? "/" : "",
                           link ? ", a link, what it leads to as it was" : "",
                           held == 0 ? "" : " and " + some,
                           node ? std::format(", node {}", *node) : "",
                           saved) +
               (kept ? std::format(", kept in {}", shown(kept->path)) : std::string()));
  }

  struct Kept {
    std::filesystem::path trash;
    std::filesystem::path path;
  };

  // Where a remove keeps what it takes: in the trash of the view holding it, or of the
  // nearest folder above it with a .vulpen/, no further up than its repository's top,
  // as one above that is another tree's, a home folder's too (F-397); else of the folder
  // holding it. Under the time it went, numbered on when that is taken, and its path
  // from there; none for what is in that trash already.
  static std::optional<Kept> trash_for(VP::Call &call,
                                       const std::optional<Held> &held,
                                       const std::filesystem::path &path) {
    std::filesystem::path root = path.parent_path();
    if (held)
      root = std::filesystem::absolute(held->view->file.parent_path()).lexically_normal();
    else
      for (std::filesystem::path at = path.parent_path(); at != at.parent_path();
           at = at.parent_path())
        if (listed(call.files(), at / kept_folder, "/") ||
            there(call.files(), at / repository_mark)) {
          root = at;
          break;
        }
    const std::filesystem::path trash = root / kept_folder / trash_folder;
    if (const std::filesystem::path inside = path.lexically_relative(trash);
        !inside.empty() && *inside.begin() != "..")
      return std::nullopt;
    const std::string now = stamp(std::chrono::system_clock::now());
    for (std::size_t number = 1;; ++number)
      if (std::filesystem::path kept =
              trash / (number == 1 ? now : std::format("{}-{}", now, number)) /
              path.lexically_relative(root);
          !there(call.files(), kept))
        return Kept{trash, kept};
  }

  // The files a folder holds, and those the folders in it hold; a link, to a file or a
  // folder, is one, as remove takes the link and leaves what it leads to (F-235).
  static std::size_t count(VP::FilePort &files, const std::filesystem::path &folder) {
    std::size_t held = 0;
    for (const std::string &name : files.list(folder.string()))
      held += name.ends_with('/') && !files.linked((folder / bare(name)).string())
                  ? count(files, folder / bare(name))
                  : 1;
    return held;
  }

  // Deepest first, as the port takes a folder its last file leaves empty, then the folder
  // itself, unless that took it already. A link, a folder's too, goes as the link, so
  // nothing it leads to, outside the folder, is ever deleted through it (F-235).
  static void remove_all(VP::FilePort &files, const std::filesystem::path &folder) {
    if (files.linked(folder.string()))
      return files.remove(folder.string());
    for (const std::string &name : files.list(folder.string()))
      if (name.ends_with('/'))
        remove_all(files, folder / bare(name));
      else
        files.remove((folder / name).string());
    if (there(files, folder))
      files.remove(folder.string());
  }

  std::filesystem::path _recipes; // the recipes' folder: vulpen's, its apps, the groups
  // The start files, by starts, which the file port watches, so new writes them as they
  // are now.
  std::array<VP::File, starts.size()> _starts;
  VP::Command _new;
  VP::Command _rename;
  VP::Command _copy;
  VP::Command _remove;
  VP::Command _remove_force;
  // The trashes a remove filled since the last frame, each once or more.
  std::vector<std::filesystem::path> _filled;
};

} // namespace

VP_OPERATOR(Files);
