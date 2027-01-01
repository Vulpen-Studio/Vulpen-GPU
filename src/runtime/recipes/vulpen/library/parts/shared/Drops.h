#pragma once

// A drop as its view holds it and the fingerprint of what it copied, apart from the
// library part's commands, so a part that only tells of a node, as the one answering
// info, says whether a drop is still as it was dropped by the same code that drops and
// syncs it (RV09).
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Hash.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "The other disciples therefore said unto him, We have seen the Lord. But he said unto
// them, Except I shall see in his hands the print of the nails, and put my finger into
// the print of the nails, and thrust my hand into his side, I will not believe."
// John 20:25

// Between a drop's recipe and the fingerprint of what it copied: probe@3f2a9c1e.
constexpr char fingerprint_mark = '@';
constexpr int half_bits = 32; // a fingerprint shows the hash folded to 32 bits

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

// A view's copy of a drop, each node with its folder in the view and the files that
// folder holds now, as the manifest read anew lists them: a file line changes a folder
// between the edits that list it again, so the view's own list may be behind.
Copy copy_in(VP::FilePort &files,
             const VP::View &view,
             const std::filesystem::path &folder,
             std::string_view root) {
  const VP::View read = files.manifest(view.file.string());
  Copy copy = copy_of(view, root);
  for (Inner &inner : copy.nodes) {
    inner.node.folder = folder / VP::path_of(outer_name(root, inner.name));
    if (const VP::Node *const now = read.node(inner.node.name))
      inner.node.files = now->files;
  }
  return copy;
}

} // namespace
