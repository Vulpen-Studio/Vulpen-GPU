#pragma once

// What the library part copies, kept apart from the commands that copy it, so neither
// file grows past what one reads whole (CPP12): the folders recipes are in, a recipe or a
// view's node as a drop copies it, what its files include, and its fingerprint.
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Hash.h"
#include "shared/Paths.h"
#include "shared/Words.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "Then answered Jesus and said unto them, Verily, verily, I say unto you, The Son can do
// nothing of himself, but what he seeth the Father do: for what things soever he doeth,
// these also doeth the Son likewise." John 5:19

// What a drop copies besides the nodes' files: the contracts and the shared code they
// include, at the same path from the view's top (RV05, RV09). Vulpen's library keeps its
// shared code in parts/, beside the parts that include it, and lists it as no recipe; a
// group of a person's recipes keeps both at its top, as a view does.
constexpr std::string_view parts = "parts";
constexpr std::string_view components = "components";
// The recipes' folder holds a folder a group of recipes: vulpen's own, in its library by
// kind, or in a folder there for one job, as ide/ (RV06), beside its apps, and a
// person's, as custom/, where a recipe made goes unless a path names another group, a
// folder a recipe.
constexpr std::string_view vulpen_group = "vulpen";
constexpr std::string_view custom_group = "custom";
constexpr std::string_view library_folder = "library";
constexpr std::string_view include_start = "#include \"";
// A contract's two languages, each the other's twin (RV05).
constexpr std::string_view cpp_contract = ".h";
constexpr std::string_view glsl_contract = ".glsl";
// Between a drop's recipe and the fingerprint of what it copied: probe@3f2a9c1e.
constexpr char fingerprint_mark = '@';
constexpr int half_bits = 32; // a fingerprint shows the hash folded to 32 bits

// The folders in a folder, each named with the / that marks it.
std::vector<std::string> folders(VP::FilePort &files, const std::filesystem::path &in) {
  std::vector<std::string> found;
  for (std::string &name : files.list(in.string()))
    if (name.ends_with('/'))
      found.push_back(std::move(name));
  return found;
}

// Whether a folder of vulpen's library holds one kind of recipe; one for a job, as
// ide/, holds both.
bool is_kind(std::string_view folder) {
  return folder == parts || folder == components;
}

// Whether a folder of a kind's, as the file port names them, is the shared code's.
bool shared_code(std::string_view kind, std::string_view folder) {
  return kind.substr(0, kind.size() - 1) == parts && folder == VP::shared_folder;
}

// A recipe: its folder, the group it is in and its name, which is its folder's.
struct Found {
  std::filesystem::path folder;
  std::string group;
  std::string name;
};

// A path as an answer names it, from where vulpen started, as the prompt names a folder.
std::string shown(const std::filesystem::path &path) {
  return VP::named_from(path, std::filesystem::current_path()).generic_string();
}

// What a file includes that a drop copies along, each once, in the order found: a
// contract or shared code by its path from the view's top, and, in a file of those, a
// file beside it by its name, as a shared header includes its .cpp.
void includes_of(std::string_view text,
                 const std::filesystem::path &folder,
                 std::vector<std::filesystem::path> &found) {
  for (std::size_t at = text.find(include_start); at != std::string_view::npos;
       at = text.find(include_start, at + 1)) {
    const std::size_t start = at + include_start.size();
    const std::filesystem::path name(text.substr(start, text.find('"', start) - start));
    if (name.empty())
      continue;
    const std::filesystem::path top = *name.begin();
    std::filesystem::path file;
    if (top == VP::contracts_folder || top == VP::shared_folder)
      file = name;
    else if (!folder.empty() && name == top)
      file = folder / name;
    if (!file.empty() && std::ranges::find(found, file) == found.end())
      found.push_back(std::move(file));
  }
}

// A node of a recipe, or of a view's copy of one, by its name inside it: empty for the
// recipe's own node. Its folder is where its files are.
struct Inner {
  std::string name;
  VP::Node node;
};

// A recipe as a drop copies it, or a view's copy of one: its nodes, each before the
// nodes inside it, and the connections between them, named inside it.
struct Copy {
  std::vector<Inner> nodes;
  std::vector<VP::Connection> connections;

  const Inner *find(std::string_view name) const {
    const auto found = std::ranges::find(nodes, name, &Inner::name);
    return found == nodes.end() ? nullptr : &*found;
  }
};

// A node's name inside the one named root; none for a node outside it.
std::optional<std::string> inner_name(std::string_view root, std::string_view name) {
  if (!VP::within(name, root))
    return std::nullopt;
  return name == root ? std::string() : std::string(name.substr(root.size() + 1));
}

std::string outer_name(std::string_view root, std::string_view inner) {
  return inner.empty() ? std::string(root) : std::format("{}.{}", root, inner);
}

// What a graph holds of the node named root and the nodes inside it, each after the
// node it is inside. A connection inside it keeps a name inside it, as a drop gives it,
// and only its readers inside: one outside joined to it is the view's, as a reader of
// the copy's output is, so the copy reads as it was (F-190).
Copy copy_of(const VP::View &graph, std::string_view root) {
  Copy copy;
  for (const VP::Node &node : graph.nodes)
    if (std::optional<std::string> name = inner_name(root, node.name))
      copy.nodes.push_back({std::move(*name), node});
  std::ranges::stable_sort(copy.nodes, {}, [](const Inner &inner) {
    return inner.name.empty() ? 0 : 1 + std::ranges::count(inner.name, '.');
  });
  const auto within = [&](const VP::Endpoint &end) {
    return inner_name(root, end.node).has_value();
  };
  for (VP::Connection connection : graph.connections) {
    if (!within(connection.from))
      continue;
    std::erase_if(connection.to, [&](const VP::Endpoint &to) { return !within(to); });
    if (connection.to.empty())
      continue;
    if (std::optional<std::string> name = inner_name(root, connection.name))
      connection.name = std::move(*name);
    connection.from.node = *inner_name(root, connection.from.node);
    for (VP::Endpoint &to : connection.to)
      to.node = *inner_name(root, to.node);
    copy.connections.push_back(std::move(connection));
  }
  return copy;
}

// The copy of a node inside a copy, named inside that node, as a drop of the recipe it
// uses copies it: so its fingerprint is that recipe's as the copy holds it.
Copy copy_inside(const Copy &copy, std::string_view name) {
  VP::View graph{.connections = copy.connections};
  for (const Inner &inner : copy.nodes) {
    VP::Node node = inner.node;
    node.name = inner.name;
    graph.nodes.push_back(std::move(node));
  }
  return copy_of(graph, name);
}

// The readers outside the copy joined to a connection of its own, each connection by its
// name in the view with those readers alone, which a sync joins again (F-190).
std::vector<VP::Connection> joined_outside(const VP::View &graph, std::string_view root) {
  std::vector<VP::Connection> joined;
  for (const VP::Connection &connection : graph.connections) {
    if (!inner_name(root, connection.from.node))
      continue;
    VP::Connection outside{.name = connection.name, .from = connection.from};
    bool inside = false;
    for (const VP::Endpoint &to : connection.to)
      if (inner_name(root, to.node))
        inside = true;
      else
        outside.to.push_back(to);
    if (inside && !outside.to.empty())
      joined.push_back(std::move(outside));
  }
  return joined;
}

// Each piece by its length and its bytes, so no two lists of pieces hash alike.
void hash_in(std::uint64_t &hash, std::string_view piece) {
  hash = hashed(hashed(hash, std::format("{}:", piece.size())), piece);
}

// A file as the repository keeps it: a text file's CRLF read as LF, as a Windows checkout
// writes text in CRLF lines, so a copy hashes alike on every system and a drop made on
// one still matches on another. A file with a NUL byte as far as git looks for one, which
// git takes for binary and never converts, as a picture, hashes as it is.
std::string as_kept(std::string content) {
  constexpr std::size_t sniffed = 8000;
  if (std::string_view(content).substr(0, sniffed).find('\0') != std::string_view::npos)
    return content;
  std::size_t kept = 0;
  for (std::size_t at = 0; at < content.size(); ++at)
    if (content[at] != '\r' || at + 1 == content.size() || content[at + 1] != '\n')
      content[kept++] = content[at];
  content.resize(kept);
  return content;
}

// What a copy is made of, but its params and log, which are its user's to set (V02): its
// nodes' names, operators, counts, image formats and files, and the connections between
// them.
std::string fingerprint(VP::FilePort &files, const Copy &copy) {
  std::vector<const Inner *> nodes;
  for (const Inner &inner : copy.nodes)
    nodes.push_back(&inner);
  std::ranges::sort(nodes, {}, &Inner::name);
  std::uint64_t hash = fnv_offset;
  for (const Inner *const inner : nodes) {
    const VP::Node &node = inner->node;
    // No instance_count hashes as 0, as it did while the word took only a number, so a
    // drop made before keeps its fingerprint; a count port, a name, hashes where the
    // count does, which is 0 beside one, so a drop counting by a number keeps its too.
    hash_in(hash,
            std::format("node {} {} {} {} {}",
                        inner->name,
                        node.operator_name,
                        node.invocations_port.empty() ? std::to_string(node.invocations)
                                                      : node.invocations_port,
                        node.vertex_count,
                        node.instance_count.empty() ? "0" : node.instance_count));
    // Hashed only when given, so a drop made before the word keeps its fingerprint.
    for (const VP::ImagePort &image : node.images)
      hash_in(hash, std::format("image {}={}", image.port, image.format));
    for (const std::string &file : node.files) {
      hash_in(hash, file);
      hash_in(hash, as_kept(files.read((node.folder / file).string())));
    }
  }
  std::vector<const VP::Connection *> connections;
  for (const VP::Connection &connection : copy.connections)
    connections.push_back(&connection);
  std::ranges::sort(connections, {}, &VP::Connection::name);
  for (const VP::Connection *const connection : connections) {
    hash_in(hash, connection->name);
    hash_in(hash, connection->from.node + '.' + connection->from.port);
    // With before only where given, so a drop made without it keeps its fingerprint.
    for (const VP::Endpoint &to : connection->to)
      hash_in(hash, to.reader_text());
  }
  return std::format("{:08x}", static_cast<std::uint32_t>(hash ^ (hash >> half_bits)));
}

// A copy without the files a param of their node names, as the picture a person put
// beside picture's code for its file param: they are its user's, as the param is (V02).
Copy without_given(Copy copy) {
  for (Inner &inner : copy.nodes)
    std::erase_if(inner.node.files, [&](const std::string &file) {
      return std::ranges::any_of(inner.node.params, [&](const VP::Param &param) {
        for (const auto piece : std::views::split(VP::unquoted(param.value), ','))
          if (std::filesystem::path(std::string_view(piece.begin(), piece.end()))
                  .lexically_normal() == std::filesystem::path(file))
            return true;
        return false;
      });
    });
  return copy;
}

// A copy without the files that are no code: a model, a picture or notes a person put
// beside the code are theirs before a param names them too.
Copy without_data(Copy copy) {
  constexpr auto code = std::to_array<std::string_view>(
      {".cpp", ".h", ".glsl", ".vert", ".tesc", ".tese", ".geom", ".frag", ".comp"});
  for (Inner &inner : copy.nodes)
    std::erase_if(inner.node.files, [&](const std::string &file) {
      return std::ranges::none_of(
          code, [&](std::string_view ending) { return file.ends_with(ending); });
    });
  return copy;
}

// The copy as the drop left it, by the fingerprint its node records: whole, as one of a
// recipe holding such a file itself, or without what its user gave it, which a sync then
// neither refuses for nor takes away. None once the copy changed otherwise.
std::optional<Copy> as_dropped(VP::FilePort &files, Copy copy, std::string_view print) {
  for (const auto less : {without_given, without_data}) {
    if (fingerprint(files, copy) == print)
      return copy;
    copy = less(std::move(copy));
  }
  return fingerprint(files, copy) == print ? std::optional(std::move(copy))
                                           : std::nullopt;
}

// The lines setting the params no word of node add holds, in quotes, which param set
// takes off (F-387); one of a node inside the recipe the node uses is set on that node.
std::vector<std::string> set_lines(std::string_view node,
                                   std::span<const VP::Param> params) {
  std::vector<std::string> lines;
  for (const VP::Param &param : params)
    if (!one_word(param.value))
      lines.push_back(set_line(node, param.key, param.value));
  return lines;
}

// A node's words as node add or node set takes them, with these params but those
// set_lines sets, and without its recipe, which a drop and a sync name themselves, and
// its log, which is the view's to set (V02). Set gives each word the node lacks empty, so
// it clears it.
std::string words_of(VP::Node node, std::vector<VP::Param> params, bool set) {
  node.params = std::move(params);
  const std::vector<VP::Word> given = VP::words_of(node);
  std::string words;
  for (const std::string_view key : VP::node_words) {
    if (key == "recipe" || key == "log")
      continue;
    bool any = false;
    for (const VP::Word &word : given)
      if (word.key == key && one_word(word.value)) {
        words += std::format(" {}={}", key, word.value);
        any = true;
      }
    if (set && !any)
      words += std::format(" {}=", key);
  }
  return words;
}

std::string connect_line(std::string_view root, const VP::Connection &connection) {
  std::string line = std::format("connect {} {}.{}",
                                 outer_name(root, connection.name),
                                 outer_name(root, connection.from.node),
                                 connection.from.port);
  // A reader of the frame before with its word, without which its loop is refused
  // (F-389).
  for (VP::Endpoint to : connection.to) {
    to.node = outer_name(root, to.node);
    line += ' ' + to.reader_text();
  }
  return line;
}

// Whether a node's code names a param, in quotes in C++ or as a field in a shader, on a
// line that is no comment: so it may read one its manifest leaves to its user.
bool names_param(VP::FilePort &files, const VP::Node &node, std::string_view key) {
  for (const std::string &file : node.files) {
    const std::string extension = std::filesystem::path(file).extension().string();
    const std::string named = extension == ".cpp" || extension == cpp_contract
                                  ? std::format("\"{}\"", key)
                                  : std::format(" {};", key);
    const std::string text = files.read((node.folder / file).string());
    for (std::size_t at = text.find(named); at != std::string::npos;
         at = text.find(named, at + 1)) {
      const std::size_t start = text.rfind('\n', at) + 1;
      if (!text.substr(text.find_first_not_of(VP::blanks, start)).starts_with("//"))
        return true;
    }
  }
  return false;
}

// The params a sync gives a node: the library's, with the values the view set kept, and
// each the view set that the library's code reads and its manifest leaves out (F-431).
std::vector<VP::Param>
kept_params(VP::FilePort &files, const VP::Node &fresh, const VP::Node &mine) {
  std::vector<VP::Param> params = fresh.params;
  for (const VP::Param &set : mine.params)
    if (const auto param = std::ranges::find(params, set.key, &VP::Param::key);
        param != params.end())
      param->value = set.value;
    else if (names_param(files, fresh, set.key))
      params.push_back(set);
  return params;
}

// A connection from the rest of the view is the view's own, which a sync keeps, so
// the recipe's version must still hold each node one reaches.
void check_outside(const VP::View &view,
                   std::string_view root,
                   const Copy &fresh,
                   std::string_view recipe) {
  for (const VP::Connection &connection : view.connections) {
    std::vector<const VP::Endpoint *> ends{&connection.from};
    for (const VP::Endpoint &to : connection.to)
      ends.push_back(&to);
    const bool outside = std::ranges::any_of(
        ends, [&](const VP::Endpoint *end) { return !inner_name(root, end->node); });
    for (const VP::Endpoint *const end : ends)
      if (const std::optional<std::string> name = inner_name(root, end->node);
          outside && name && !fresh.find(*name))
        throw std::runtime_error(
            std::format("connection {} reaches {}, which recipe {} no longer holds; "
                        "drop it beside {} to take the new one",
                        connection.name,
                        end->node,
                        recipe,
                        root));
  }
}

// The params the view gives the copy that the recipe's version no longer has, which a
// sync lets go, for its answer to name. The view's value for each param kept_params
// gives stays.
std::string
let_go(VP::FilePort &files, std::string_view root, const Copy &mine, const Copy &fresh) {
  std::string names;
  for (const Inner &inner : mine.nodes) {
    const Inner *const now = fresh.find(inner.name);
    const std::vector<VP::Param> kept =
        now ? kept_params(files, now->node, inner.node) : std::vector<VP::Param>();
    for (const VP::Param &param : inner.node.params)
      if (std::ranges::find(kept, param.key, &VP::Param::key) == kept.end())
        names += std::format("{}param {}={} of {}",
                             names.empty() ? "" : ", ",
                             param.key,
                             param.value,
                             outer_name(root, inner.name));
  }
  return names;
}

} // namespace
