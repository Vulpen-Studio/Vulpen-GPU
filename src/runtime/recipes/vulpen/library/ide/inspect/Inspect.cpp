#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Costs.h"
#include "shared/Drops.h"
#include "shared/Ini.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <format>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "Then saith he to Thomas, Reach hither thy finger, and behold my hands; and reach
// hither thy hand, and thrust it into my side: and be not faithless, but believing."
// John 20:27

constexpr std::string_view note_gap = "  "; // between a folder and what it is
constexpr std::string_view recipe_word = "recipe"; // beside a folder a recipe made
constexpr std::size_t bar_room = 10;        // a bar's #, for the costliest beside it
// Half a microsecond, in milliseconds: a time below it prints as 0.000, so it has no bar.
constexpr float least_shown = 0.0005f;
constexpr std::string_view barriers_heading = "barriers"; // a count stands under it
constexpr std::size_t no_node = static_cast<std::size_t>(-1);

// A row ls answers: a folder or a file, indented under the folder it is in, and what
// the folder is, empty for none.
using Rows = std::vector<std::pair<std::string, std::string>>;

// A file's lines, as docs/statistics counts those of a file with no block comment: one
// holding any code counts as code, one a line comment starts as comment, and one of
// blanks as blank. A block comment's lines count as code here, which the statistics
// count as comment, as Vulpen's own files hold none. A file holding a zero byte is no
// text, and has none.
struct Lines {
  std::size_t code = 0;
  std::size_t comment = 0;
  std::size_t blank = 0;
  bool text = true;

  std::size_t all() const {
    return code + comment + blank;
  }
  void add(const Lines &more) {
    code += more.code;
    comment += more.comment;
    blank += more.blank;
  }
};

// What starts a comment, by a file's ending: // in C++ and GLSL, # in a manifest, CMake,
// Python, shell and a settings file; none in any other, as Markdown.
std::string_view comment_of(const std::filesystem::path &file) {
  static constexpr auto slashed = std::to_array<std::string_view>({".cpp",
                                                                   ".h",
                                                                   ".hpp",
                                                                   ".c",
                                                                   ".cc",
                                                                   ".glsl",
                                                                   ".vert",
                                                                   ".frag",
                                                                   ".comp",
                                                                   ".tesc",
                                                                   ".tese",
                                                                   ".geom",
                                                                   ".in"});
  static constexpr auto hashed =
      std::to_array<std::string_view>({".vlp", ".py", ".cmake", ".sh", ".ps1", ".ini"});
  const std::string ending = file.extension().string();
  if (std::ranges::find(slashed, ending) != slashed.end())
    return "//";
  if (std::ranges::find(hashed, ending) != hashed.end() ||
      file.filename() == "CMakeLists.txt")
    return "#";
  return {};
}

Lines lines_of(std::string_view text, std::string_view comment) {
  Lines lines;
  if (text.find('\0') != std::string_view::npos) {
    lines.text = false;
    return lines;
  }
  for (const std::string_view line : VP::rows_in(text)) {
    const std::size_t first = line.find_first_not_of(VP::blanks);
    if (first == std::string_view::npos)
      ++lines.blank;
    else if (!comment.empty() && line.substr(first).starts_with(comment))
      ++lines.comment;
    else
      ++lines.code;
  }
  return lines;
}

std::string said(const Lines &lines) {
  return std::format("{}: {} code, {} comment, {} blank",
                     lines.all(),
                     lines.code,
                     lines.comment,
                     lines.blank);
}

// A path as every answer names it, from where vulpen started.
std::string shown(const std::filesystem::path &path) {
  return VP::named_from(path, std::filesystem::current_path()).generic_string();
}

// What the nodes of a view cost, as probe stats prints them: each node's parent, the
// nodes inside each, the roots last, and what each costs with the nodes inside it.
struct Tree {
  std::vector<std::size_t> parents;
  std::vector<std::vector<std::size_t>> inside;
  std::vector<Weight> sums;
};

// A node's parent is the node whose name its own starts with, up to a dot, the longest
// such, as a view names the nodes inside a node (RV08).
Tree tree_of(std::span<const VP::Cost> costs) {
  Tree tree{.parents = std::vector<std::size_t>(costs.size(), no_node),
            .inside = std::vector<std::vector<std::size_t>>(costs.size() + 1),
            .sums = std::vector<Weight>(costs.size())};
  for (std::size_t at = 0; at < costs.size(); ++at) {
    const std::string_view name = costs[at].node;
    for (std::size_t dot = name.rfind('.');
         dot != std::string_view::npos && tree.parents[at] == no_node;
         dot = dot == 0 ? std::string_view::npos : name.rfind('.', dot - 1))
      for (std::size_t other = 0; other < costs.size(); ++other)
        if (costs[other].node == name.substr(0, dot))
          tree.parents[at] = other;
    const std::size_t parent = tree.parents[at];
    tree.inside[parent == no_node ? costs.size() : parent].push_back(at);
  }
  // Every parent is found before a cost goes up: the schedule may run a node before the
  // node it is inside, as one with reads of its own waits for their writers.
  for (std::size_t at = 0; at < costs.size(); ++at)
    for (std::size_t up = at; up != no_node; up = tree.parents[up])
      add(tree.sums[up], costs[at]);
  return tree;
}

// A time and a bar of # as long as its share of the most, or blanks for none; ? for a
// pass the GPU did not time.
std::string column(float milliseconds, float most, bool has, bool untimed) {
  if (!has)
    return std::string(8 + bar_room, ' ');
  if (untimed && milliseconds == 0.0f)
    return std::format("{:>7} {:<{}}", "?", "", bar_room);
  const auto bars = milliseconds >= least_shown
                        ? static_cast<std::size_t>(std::lround(
                              static_cast<float>(bar_room) * milliseconds / most))
                        : 0;
  return std::format("{:7.3f} {:<{}}", milliseconds, std::string(bars, '#'), bar_room);
}

// Reads the graph and answers ls and info, so a view can be read without a window and a
// front end needs no mirror of the graph of its own. info with no node asks for the nodes
// selected through selected, the command a part that selects registers, as the graph
// does, so it reads a selection without a connection, which the CLI could not give it.
// ls lists where the graph is, as the terminal there shows it, asking it by cd, which the
// graph a line is typed at answers, however many a view seats, and none of their names
// shows here: the folder it shows, the inside of the node whose folder that is (RV08), or
// at the view's top the view whole; with no graph, or for a line naming another view than
// the one shown, that view whole. So ls follows cd, as a shell's does, as open goes
// through cd too.
class Inspect final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _ls = node.command("ls",
                       "lists the view as folders: each node with its files, and each "
                       "view it hosts; or where the graph in a window is, the folder it "
                       "shows or the inside of the node it shows");
    _info =
        node.command("info [<node>]",
                     "shows a node's words, its folder, what keeps it from running or "
                     "warns of it, and the files it holds with "
                     "their lines, or a hosted view's words, and the connections it "
                     "writes and reads; or by its name a connection's ends, where no "
                     "node has that name; or by its path a file's node and lines, or "
                     "a folder's node and what it holds; with none, each the graph "
                     "has selected under its header");
    _stats = node.command("probe stats [<node>]",
                          "prints what each node costs a frame on the CPU and the GPU, "
                          "in milliseconds smoothed over about a second, as a tree, a "
                          "node holding others counting theirs, each bar to the "
                          "costliest beside it, and the barriers placed before its pass "
                          "and between its runs; with a node, that node's");
  }

  void command(VP::Call &call) override {
    if (call.is(_stats))
      stats(call,
            call.arguments().empty() ? std::string_view() : call.arguments().front());
    else if (call.is(_ls))
      here(call);
    else if (call.is(_info) && !call.arguments().empty())
      info(call, call.view(), VP::unquoted(call.arguments().front()));
    else if (call.is(_info))
      info_selected(call);
  }

  // Each as the manifest's section of it would read, header first: a node's, or a view's
  // the view hosts; and a file or a folder selected, which selected names by its path,
  // under one of its own.
  static void info_selected(VP::Call &call) {
    if (!registered("selected", call.commands().usages()))
      throw std::runtime_error("nothing here selects nodes; info <node> shows one");
    const std::string selected = call.commands().send("selected");
    const VP::View &view = call.view();
    const VP::View &running = call.unfolded();
    bool shown = false;
    for (const std::string_view node : VP::rows_in(selected)) {
      const bool hosted =
          std::ranges::find(view.children, node, &VP::Child::name) != view.children.end();
      // A node inside a recipe a node uses too, as the graph shows such a node's inside,
      // which only the view as it runs holds.
      const bool named = view.node(node) || running.node(node);
      if (hosted || named) {
        call.reply(std::format("[{} \"{}\"]", hosted ? "view" : "node", node));
        info(call, view, node);
        shown = true;
      } else {
        // Named from where vulpen started, as the graph names what it sends; or a folder
        // no node names yet by the node it would be, as the graph names a stray (RV08).
        const std::filesystem::path path =
            node.find('/') != std::string::npos
                ? std::filesystem::absolute(node)
                : view.file.parent_path() / VP::folder_in(view, node);
        shown = info_path(call, view, path, true) || shown;
      }
    }
    if (!shown)
      throw std::runtime_error("nothing is selected; info <node> shows a node, and info "
                               "<path> a file or a folder");
  }

  // Where the graph is, as cd answers it from where vulpen started: the view's own
  // folder, or / at the top of the view vulpen started with, the view whole; a node's
  // folder, its inside, its files and the nodes inside it as ls lists them, each recipe
  // unfolded, as the graph shows it; else a folder, its names one a row, a folder's with
  // a / after it. A desk shown with no graph, whose cd refuses as it left its graph
  // out, lists the view whole, never another desk's place.
  static void here(VP::Call &call) {
    if (!registered("cd", call.commands().usages()))
      return ls(call, call.view());
    if (const VP::View *const shown = call.view(call.commands().current());
        !shown || shown->file != call.view().file)
      return ls(call, call.view());
    std::string answer;
    try {
      answer = call.commands().send("cd");
    } catch (const std::runtime_error &) {
      return ls(call, call.view());
    }
    const std::string where = answer.substr(0, answer.find('\n'));
    const std::filesystem::path folder =
        std::filesystem::absolute(where).lexically_normal();
    if (where == "/" ||
        folder ==
            std::filesystem::absolute(call.view().file.parent_path()).lexically_normal())
      return ls(call, call.view());
    const VP::View &view = call.unfolded();
    const auto node = std::ranges::find_if(view.nodes, [&](const VP::Node &each) {
      return !each.folder.empty() && each.folder.lexically_normal() == folder;
    });
    if (node == view.nodes.end()) {
      const std::vector<std::string> names = call.files().list(folder.string());
      for (const std::string &name : names)
        call.reply(name);
      if (names.empty())
        call.reply("the folder holds nothing");
      return;
    }
    Rows rows;
    for (const std::string &file : node->files)
      rows.emplace_back(file, "");
    const std::string prefix = node->name + '.';
    for (const VP::Node &inner : view.nodes)
      if (inner.name.starts_with(prefix) &&
          inner.name.find('.', prefix.size()) == std::string::npos)
        list(view, inner, 0, rows);
    reply_rows(call, rows);
  }

  // The view as the folders its nodes are (RV08): each node a folder under the node it is
  // inside, its files under it and beside it the recipe it uses or was dropped from, and
  // each view it hosts a folder, beside it the file it is hosted from. Connections are
  // each node's, which info shows. What each folder is reads down one column.
  static void ls(VP::Call &call, const VP::View &view) {
    Rows rows;
    for (const VP::Child &child : view.children)
      rows.emplace_back(child.name + '/',
                        std::format("view, from {}", child.file.string()));
    // The top node's files lie beside the manifest, its folder the view's own.
    for (const VP::Node &node : view.nodes)
      if (VP::is_top(view, node.name))
        for (const std::string &file : node.files)
          rows.emplace_back(file, std::format("node {}", node.name));
    for (const VP::Node &node : view.nodes)
      if (node.name.find('.') == std::string::npos && !VP::is_top(view, node.name))
        list(view, node, 0, rows);
    reply_rows(call, rows);
  }

  // What each folder is reads down one column; none says so, as every line answers.
  static void reply_rows(VP::Call &call, std::span<const Rows::value_type> rows) {
    if (rows.empty())
      return call.reply("nothing is here: no node, file or view hosted");
    std::size_t width = 0;
    for (const auto &[folder, note] : rows)
      if (!note.empty())
        width = std::max(width, folder.size());
    for (const auto &[folder, note] : rows)
      call.reply(note.empty() ? folder
                              : std::string(folder)
                                    .append(width - folder.size(), ' ')
                                    .append(note_gap)
                                    .append(note));
  }

  // Words as a manifest writes them, each = under the one above, as a manifest lines
  // them up, so the values read down one column.
  static void reply_words(VP::Call &call, std::span<const Rows::value_type> words) {
    std::size_t width = 0;
    for (const auto &[key, value] : words)
      width = std::max(width, key.size());
    for (const auto &[key, value] : words)
      call.reply(std::format("{:<{}} = {}", key, width, value));
  }

  // A node's folder, its files, then the folders of the nodes inside it, each in the
  // manifest's order. Beside the folder the recipe it uses, by its name where that is not
  // the folder's own, as a part dropped under its name is, so the column reads as what
  // each folder is, not its name again.
  static void
  list(const VP::View &view, const VP::Node &node, std::size_t depth, Rows &rows) {
    const std::string indent(2 * depth, ' ');
    const std::string_view name = VP::short_name(node.name);
    rows.emplace_back(indent + std::string(name) + '/', recipe_note(node.recipe, name));
    for (const std::string &file : node.files)
      rows.emplace_back(indent + "  " + file, "");
    const std::string inside = node.name + '.';
    for (const VP::Node &inner : view.nodes)
      if (inner.name.starts_with(inside) &&
          inner.name.find('.', inside.size()) == std::string::npos)
        list(view, inner, depth + 1, rows);
  }

  static std::string recipe_note(std::string_view recipe, std::string_view name) {
    if (recipe.empty())
      return {};
    return recipe == name ? std::string(recipe_word)
                          : std::format("{} {}", recipe_word, recipe);
  }

  // In the manifest's words, so what info shows is what a node section would hold, then
  // the files its folder holds, which no word lists (RV08), and its connections; or a
  // view section, its file whole, with the connections that take its window.
  static void info(VP::Call &call, const VP::View &view, std::string_view name) {
    if (const auto child = std::ranges::find(view.children, name, &VP::Child::name);
        child != view.children.end()) {
      call.reply(std::format("file = {}", child->file.string()));
      for (const VP::Connection &connection : view.connections)
        if (connection.from.view() && connection.from.node == name)
          call.reply(std::format("writes its window as {}", connection.name));
      return;
    }
    const VP::Node *const node = view.node(name);
    if (!node) {
      if (const auto joins =
              std::ranges::find(view.connections, name, &VP::Connection::name);
          joins != view.connections.end())
        return info_connection(call, *joins);
      if (!inside(call, view, name) && !info_path(call, view, call.resolved(name), false))
        throw std::runtime_error(
            std::format("no node, view, connection, file or folder is named {}", name));
      return;
    }
    // Its folder as the view runs, which a recipe a node uses unfolds into the library's.
    const std::filesystem::path folder = folder_of(call, name);
    Rows words;
    for (const VP::Word &word : VP::words_of(*node))
      words.emplace_back(word.key, word.value);
    if (!folder.empty())
      words.emplace_back("folder", shown(folder) + "/");
    reply_words(call, words);
    // What keeps it out, or what its box warns of, as the log said it once (A02).
    for (const VP::Cost &cost : call.costs())
      if (cost.node == name && !cost.problem.empty())
        call.reply(std::format("{}: {}",
                               cost.waits   ? "waits"
                               : cost.warns ? "warns"
                                            : "in error",
                               cost.problem));
    info_drop(call, view, *node);
    for (const std::string &file : node->files)
      call.reply(
          std::format("holds {}, {} lines", file, lines_in(call, folder / file).all()));
    for (const VP::Connection &connection : view.connections) {
      if (connection.from.node == name)
        call.reply(std::format("writes {} as {}", connection.from.port, connection.name));
      for (const VP::Endpoint &end : connection.to)
        if (end.node == name)
          call.reply(std::format("reads {} from {}{}",
                                 end.port,
                                 connection.from.text(),
                                 end.before ? ", the frame before" : ""));
    }
    info_loose(call, name);
    std::string inner;
    for (const VP::Node &each : view.nodes)
      if (each.name.starts_with(std::format("{}.", name)))
        inner.append(inner.empty() ? "" : ", ").append(each.name);
    if (!inner.empty())
      call.reply(std::format("holds nodes {}", inner));
  }

  // A drop whose code no longer matches the fingerprint its node records: the change is
  // the view's own, which the load said once in the log and recipe sync refuses for, so
  // the node's own answer says it too, by the code that drops and syncs it. A view of
  // the recipes names no fingerprint, and one whose files do not read says so where they
  // are read for.
  static void info_drop(VP::Call &call, const VP::View &view, const VP::Node &node) {
    const std::size_t mark = node.recipe.find(fingerprint_mark);
    if (mark == std::string::npos || view.file.empty())
      return;
    try {
      if (!as_dropped(call.files(),
                      copy_in(call.files(), view, view.file.parent_path(), node.name),
                      std::string_view(node.recipe).substr(mark + 1)))
        call.reply(std::format("changed since it was dropped from {}: recipe make {} "
                               "makes it the view's own recipe",
                               node.recipe,
                               node.name));
    } catch (const std::runtime_error &) {
      return;
    }
  }

  // The ports of a node no connection joins and the values nothing sets, each with what
  // it holds, which its words do not show: what a connect or a param set names next.
  static void info_loose(VP::Call &call, std::string_view name) {
    for (const VP::NodePort &port : call.ports()) {
      if (port.node != name || port.joined)
        continue;
      const std::string held =
          port.holds.empty() ? std::string() : std::format(" of {}", port.holds);
      if (port.kind == "value")
        call.reply(std::format("takes {}, which nothing sets{}{}",
                               port.name,
                               port.holds.empty() ? "" : ": a ",
                               port.holds));
      else
        call.reply(std::format("{} {}, which no connection {}: {} {}{}",
                               port.writes ? "writes" : "reads",
                               port.name,
                               port.writes ? "reads" : "gives",
                               port.kind == "image" || port.kind == "object" ? "an" : "a",
                               port.kind,
                               held));
    }
  }

  // A connection in the manifest's words, as its section holds them: what it joins, the
  // port it comes from and each it goes to.
  static void info_connection(VP::Call &call, const VP::Connection &connection) {
    Rows words{{"from", connection.from.text()}};
    for (const VP::Endpoint &end : connection.to)
      words.emplace_back(end.before ? VP::before_word : "to", end.text());
    reply_words(call, words);
  }

  // A node's folder as the view the line addresses runs it; none for a node it lacks.
  static std::filesystem::path folder_of(VP::Call &call, std::string_view name) {
    const VP::View &running = call.unfolded();
    const VP::Node *const node = running.node(name);
    return node ? node->folder.lexically_normal() : std::filesystem::path();
  }

  // A file's lines, none for one that cannot be read.
  static Lines lines_in(VP::Call &call, const std::filesystem::path &file) {
    try {
      return lines_of(call.files().read(file.string()), comment_of(file));
    } catch (const std::runtime_error &) {
      return {.text = false};
    }
  }

  // A file or a folder by its path: where it is, the node whose folder it is or is in,
  // and a file's lines and bytes, or what a folder holds, a name a line, and the lines of
  // the files among them, which info shows of each; under a header of its own when
  // selected. Whether there is one.
  static bool info_path(VP::Call &call,
                        const VP::View &view,
                        const std::filesystem::path &absolute,
                        bool header) {
    std::filesystem::path path = absolute.lexically_normal();
    if (path.filename().empty())
      path = path.parent_path();
    const std::vector<std::string> names = call.files().list(path.parent_path().string());
    const std::string name = path.filename().string();
    const bool folder = std::ranges::find(names, name + '/') != names.end();
    if (!folder && std::ranges::find(names, name) == names.end())
      return false;
    const std::string where = shown(path) + (folder ? "/" : "");
    if (header)
      call.reply(std::format("[{} \"{}\"]", folder ? "folder" : "file", where));
    call.reply(std::format("path = {}", where));
    const std::filesystem::path holder = folder ? path : path.parent_path();
    for (const VP::Node &node : view.nodes)
      if (folder_of(call, node.name) == holder)
        call.reply(std::format("node = {}", node.name));
    if (!folder) {
      const std::string text = call.files().read(path.string());
      if (const Lines lines = lines_of(text, comment_of(path)); lines.text)
        call.reply(std::format("lines = {}", said(lines)));
      call.reply(std::format("bytes = {}", text.size()));
      return true;
    }
    Lines lines;
    std::size_t files = 0;
    for (const std::string &held : call.files().list(path.string())) {
      call.reply(std::format("holds {}", held));
      if (held.ends_with('/'))
        continue;
      lines.add(lines_in(call, path / held));
      ++files;
    }
    call.reply(std::format(
        "lines = {} in its {} file{}", said(lines), files, files == 1 ? "" : "s"));
    return true;
  }

  // A node inside a recipe a node uses lives in the recipe's view.vlp; the view holds
  // only the params that node sets on it. Whether the name is one, which only the view as
  // it runs holds, each recipe a node uses unfolded.
  static bool inside(VP::Call &call, const VP::View &view, std::string_view name) {
    const VP::View &running = call.unfolded();
    if (!running.node(name))
      return false;
    for (std::size_t dot = name.find('.'); dot != std::string_view::npos;
         dot = name.find('.', dot + 1)) {
      const VP::Node *const user = view.node(name.substr(0, dot));
      if (!user || !user->uses())
        continue;
      call.reply(std::format(
          "inside recipe {}, which node {} uses as it is", user->recipe, user->name));
      const std::string prefix = std::format("{}.", name.substr(dot + 1));
      for (const VP::Param &param : user->params)
        if (param.key.starts_with(prefix))
          call.reply(
              std::format("param = {}={}", param.key.substr(prefix.size()), param.value));
      return true;
    }
    return false;
  }

  // The view as it runs, each node a row under the node it is inside, as ls lists them:
  // its cost on the CPU and on the GPU, each with its bar, and the barriers Vulpen placed
  // before its pass the last frame (V10), then the frame's. A node in a recipe a node
  // uses is the using node's.
  static void stats(VP::Call &call, std::string_view under) {
    const std::span<const VP::Cost> costs = call.costs();
    if (costs.empty())
      throw std::runtime_error("the view runs no node yet");
    const Tree tree = tree_of(costs);
    std::vector<std::size_t> roots = tree.inside.back();
    if (!under.empty()) {
      const auto found = std::ranges::find(costs, under, &VP::Cost::node);
      if (found == costs.end())
        throw std::runtime_error(std::format(
            "no node named {} runs in the view; probe stats lists them", under));
      roots.assign(1, static_cast<std::size_t>(found - costs.begin()));
    }
    Rows rows;
    for (const std::size_t root : roots)
      cost_rows(costs, tree, root, roots, 0, rows);
    // The names' column as wide as its heading at least, so each time stands under its.
    constexpr std::string_view heading = "ms a frame";
    std::size_t width = heading.size();
    for (const auto &[name, columns] : rows)
      width = std::max(width, name.size());
    call.reply(std::format("{:<{}}  {:<{}} {:<{}} {}",
                           heading,
                           width,
                           "cpu",
                           8 + bar_room,
                           "gpu",
                           8 + bar_room,
                           barriers_heading));
    for (const auto &[name, columns] : rows)
      call.reply(std::format("{:<{}}  {}", name, width, columns));
    Weight frame;
    for (const std::size_t root : roots) {
      frame.cpu += tree.sums[root].cpu;
      frame.gpu += tree.sums[root].gpu;
      frame.runs = frame.runs || tree.sums[root].runs;
      frame.untimed = frame.untimed || tree.sums[root].untimed;
      frame.barriers += tree.sums[root].barriers;
    }
    call.reply(
        std::format("in all: {:.3f} ms on the CPU{}{}",
                    frame.cpu,
                    frame.runs ? std::format(", {:.3f} ms on the GPU, {} {}",
                                             frame.gpu,
                                             frame.barriers,
                                             frame.barriers == 1 ? "barrier" : "barriers")
                               : std::string(),
                    frame.untimed ? ", a ? marking a pass the GPU did not time" : ""));
    // A view nothing shows gives a frame no pass, which a ? on every pass alone did not
    // say: a project whose output panel is shut looked hung.
    if (costs.front().rests)
      call.reply("resting, as nothing shows the view's window: no node cooks or runs "
                 "until a panel or a connection shows it again, and the times are its "
                 "last frame's");
    std::vector<std::string_view> left_out;
    for (const VP::Cost &cost : costs)
      if (cost.left_out && (under.empty() || cost.node == under ||
                            cost.node.starts_with(std::format("{}.", under))))
        left_out.push_back(cost.node);
    if (!left_out.empty())
      call.reply(std::format("not running, as what view show shows needs them not: {}",
                             VP::joined(left_out)));
    // A node its bind left out has no row, as it neither cooks nor runs: named here with
    // why, as a draw that goes nowhere, so a row missed is not looked for (A02).
    for (const VP::Cost &cost : costs)
      if (!cost.problem.empty() && !cost.warns && !cost.cooks && !cost.runs &&
          (under.empty() || cost.node == under ||
           cost.node.starts_with(std::format("{}.", under))))
        call.reply(std::format("not running, as it {}: {}: {}",
                               cost.waits ? "waits for its build" : "is in error",
                               cost.node,
                               cost.problem));
  }

  // A node's row, then the rows of the nodes inside it, each bar to the costliest of
  // those beside it; a node that neither cooks nor runs a pass, nor holds one that does,
  // as one holding only files, costs nothing and has none.
  static void cost_rows(std::span<const VP::Cost> costs,
                        const Tree &tree,
                        std::size_t at,
                        std::span<const std::size_t> beside,
                        std::size_t depth,
                        Rows &rows) {
    if (!tree.sums[at].cooks && !tree.sums[at].runs)
      return;
    float most_cpu = 0.0f;
    float most_gpu = 0.0f;
    for (const std::size_t other : beside) {
      most_cpu = std::max(most_cpu, tree.sums[other].cpu);
      most_gpu = std::max(most_gpu, tree.sums[other].gpu);
    }
    const std::string_view name = costs[at].node;
    const Weight &sum = tree.sums[at];
    rows.emplace_back(
        std::string(2 * depth, ' ').append(depth == 0 ? name : VP::short_name(name)),
        column(sum.cpu, most_cpu, sum.cooks, false) + ' ' +
            column(sum.gpu, most_gpu, sum.runs, sum.untimed) +
            (sum.runs ? std::format(" {:>{}}", sum.barriers, barriers_heading.size())
                      : std::string()));
    for (const std::size_t inner : tree.inside[at])
      cost_rows(costs, tree, inner, tree.inside[at], depth + 1, rows);
  }

  VP::Command _ls;
  VP::Command _info;
  VP::Command _stats;
};

} // namespace

VP_OPERATOR(Inspect);
