#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace VP {

// The rules of the graph, written once here, where the engine and every part that reads
// the graph look (C02).

// "And he that seeth me seeth him that sent me." John 12:45

// A view's manifest in its folder, and the folders at its top that hold the contracts and
// the code its nodes share (RV05, RV09), which are no node's.
inline constexpr std::string_view manifest_file = "view.vlp";
inline constexpr std::string_view contracts_folder = "contracts";
inline constexpr std::string_view shared_folder = "shared";

// The folder in a view's, or a node's, where a run keeps what it brings back at the next
// start (RA04).
inline constexpr std::string_view session_folder = ".vulpen";

// A hidden file, or one in a hidden folder, as .vulpen/ in a view's, which parts rewrite
// as they go and no node's files list; the folders above it may be hidden too, as a
// person's checkout can be, and so may its own where that holds a view, as a project's.
// Anything at any depth in a session folder is hidden, as a part may keep folders of its
// own there; a checkout is never inside one.
inline bool hidden(const std::filesystem::path &path) {
  const std::filesystem::path normal = path.lexically_normal();
  const std::filesystem::path folder = normal.parent_path();
  const auto dotted = [](const std::filesystem::path &part) {
    return part.string().starts_with('.');
  };
  std::error_code none;
  return dotted(normal.filename()) ||
         (dotted(folder.filename()) && normal.filename() != manifest_file &&
          !std::filesystem::exists(folder / manifest_file, none)) ||
         std::ranges::find(normal, std::filesystem::path(session_folder)) != normal.end();
}

// The path from a folder, "." for the folder itself; none for a path outside it. By
// their names alone, since neither need exist, so of whole paths: a folder named from ..
// has no name to compare.
inline std::optional<std::filesystem::path> below(const std::filesystem::path &path,
                                                  const std::filesystem::path &folder) {
  std::filesystem::path relative =
      path.lexically_normal().lexically_relative(folder.lexically_normal());
  if (relative.empty() || *relative.begin() == "..")
    return std::nullopt;
  return relative;
}

// A path as an answer names it from a folder: by its way from there, as below gives it,
// or whole where it lies outside, since its way back up, as ../../../tmp/a, is longer
// than the path and names it worse (RV10).
inline std::filesystem::path named_from(const std::filesystem::path &path,
                                        const std::filesystem::path &folder) {
  if (std::optional<std::filesystem::path> near = below(path, folder))
    return std::move(*near);
  return path;
}

// Whether the path is the folder or inside it.
inline bool inside(const std::filesystem::path &path,
                   const std::filesystem::path &folder) {
  return below(path, folder).has_value();
}

// A name joins a manifest's section headers, its endpoints, the command line and a
// folder's name, so it holds only what each of them leaves whole.
inline bool is_name(std::string_view text) {
  return !text.empty() && std::ranges::all_of(text, [](char letter) {
    return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') ||
           (letter >= '0' && letter <= '9') || letter == '_' || letter == '-';
  });
}

// Names joined by dots: the nodes a node is inside, then its own, as its folder is the
// path of their folders (RV08).
inline bool is_path(std::string_view text) {
  for (std::size_t dot = text.find('.'); dot != std::string_view::npos;
       dot = text.find('.')) {
    if (!is_name(text.substr(0, dot)))
      return false;
    text.remove_prefix(dot + 1);
  }
  return is_name(text);
}

// The words of a node section (V04), in the order a save writes them: where a node came
// from and what it runs, then its settings. Its files are what its folder holds (RV08),
// so no word lists them.
inline constexpr std::array<std::string_view, 8> node_words{"recipe",
                                                            "operator",
                                                            "invocations",
                                                            "vertex_count",
                                                            "instance_count",
                                                            "param",
                                                            "image",
                                                            "log"};

// A node's folder in its view: ui.panel is ui/panel (RV08).
inline std::filesystem::path path_of(std::string_view node) {
  std::filesystem::path path;
  for (std::size_t dot = node.find('.'); dot != std::string_view::npos;
       dot = node.find('.')) {
    path /= node.substr(0, dot);
    node.remove_prefix(dot + 1);
  }
  return path / node;
}

// Whether a name in a node's folder is one of its files. A manifest reads # as a comment
// and a line as one value, and trims a value's edges, so a name holding those cannot be
// listed; nor are hidden files, editor backups, the manifest, and folders, which the file
// port names with a / at the end.
inline bool is_node_file(std::string_view name) {
  constexpr std::string_view trimmed = " \t";
  return !name.empty() && name.front() != '.' && !name.ends_with('~') &&
         !name.ends_with('/') && name.find_first_of("#\n\r") == std::string_view::npos &&
         trimmed.find(name.front()) == std::string_view::npos &&
         trimmed.find(name.back()) == std::string_view::npos && name != manifest_file;
}

// The view the recipes build as, the library's, and each app's beside it, whose own node
// is named like its folder already, as nodes.cmake names it.
inline constexpr std::string_view library_view = "library";

// A project's top folder is a node too, named root (RV08): the files beside its manifest
// are its files, and [node "root"] holds its words, so no word is new (V04). The nodes in
// it are named from the top, as ever, so no folder there is named root. The library's
// recipes have none: each is named like its folder already, root as any other name.
inline constexpr std::string_view top_node = "root";

// A node's last name, of the nodes it is inside and its own, or a port's of node.port.
inline std::string_view short_name(std::string_view node) {
  return node.substr(node.rfind('.') + 1);
}

// Whether the node named is the other or inside it, by their names.
inline bool within(std::string_view node, std::string_view other) {
  return node.starts_with(other) &&
         (node.size() == other.size() || node[other.size()] == '.');
}

// The name a recipe's node or connection takes where a node uses the recipe: the use's
// name in place of the recipe's, as its nodes are named, or in front of a name the
// recipe gives bare, as the library's connections are; so a connection named either way
// runs as one, and as a drop names it (F-363).
inline std::string
used_name(std::string_view use, std::string_view recipe, std::string_view name) {
  std::string used(use);
  if (within(name, recipe))
    return used.append(name.substr(recipe.size()));
  return used.append(".").append(name);
}

struct Param {
  std::string key;
  std::string value;
  // The file and line that set it, where a file of lines did, which a refusal of its
  // value names: a later line to its node moves the node's own on. A save leaves it out.
  std::string where = {};

  bool operator==(const Param &other) const {
    return key == other.key && value == other.value;
  }
};

// The format of an image its C++ fills, as Vulkan names it (VK04): an image word.
struct ImagePort {
  std::string port;
  std::string format;

  bool operator==(const ImagePort &) const = default;
};

// One manifest section. A node is the folder its name names (RV08): ui.panel is ui/panel/
// in its view, beside the files of ui itself in ui/.
struct Node {
  std::string name; // the names of the nodes it is inside, then its own, joined by dots
  // In a view, the library recipe a drop copied it from and that copy's fingerprint, as
  // probe@3f2a9c1e. In the library, a recipe it uses as it is (V11), whose node it
  // becomes, and which that node still names once unfolded.
  std::string recipe;
  std::string operator_name;
  // The files in its folder, sorted: the folder decides, so a file put there is one of
  // them. Its .vert and .frag make it a draw, with a .geom and a .tesc and .tese between
  // them if it holds them, and its .comp a dispatch, as glslang reads the extension.
  std::vector<std::string> files;
  std::uint32_t invocations = 0; // a dispatch's threads
  // In place of a number: the port of a buffer it reads, whose length counts them, so a
  // count shared along a chain is written once.
  std::string invocations_port;
  std::uint32_t vertex_count = 0; // a draw's vertices per instance
  // A draw's instances: a number, or the port of the buffer whose used length counts
  // them each frame; empty when not given, which runs one.
  std::string instance_count;
  std::vector<Param> params;
  std::vector<ImagePort> images; // one it does not name takes R8G8B8A8_UNORM
  std::string log;
  // The file and line that last added or changed it, which its errors name; empty after
  // a line typed or sent. A save leaves it out.
  std::string where;
  // Where its files are, which a path its C++ names starts from (RP02), and that folder
  // from its view's root, or the library's, as the build tree mirrors it. Unfolding the
  // view fills both, and a save leaves them out.
  std::filesystem::path folder;
  std::filesystem::path module;
  // The port its .frag writes its color to, as the build's SPIR-V names it, once a
  // connection leaves the node (Schedule::name_colors); a save leaves it out too.
  std::string color;

  bool operator==(const Node &) const = default;
  // Whether it uses a recipe of the library as it is, as only the library's own nodes
  // do, or, unfolded, became one; a drop's copy names its recipe with an @ and its
  // fingerprint.
  bool uses() const {
    return !recipe.empty() && recipe.find('@') == std::string::npos;
  }
  bool counts_invocations() const {
    return invocations != 0 || !invocations_port.empty();
  }
  // The param it sets of that key; null for none.
  const Param *param(std::string_view key) const {
    const auto found = std::ranges::find(params, key, &Param::key);
    return found == params.end() ? nullptr : &*found;
  }
};

// The build compiles each shader as the stage its extension names, as glslang does, so
// the loader reads the stage from the same place.
inline constexpr std::string_view compute_stage = ".comp";
inline constexpr std::string_view vertex_stage = ".vert";
inline constexpr std::string_view tessellation_control_stage = ".tesc";
inline constexpr std::string_view tessellation_evaluation_stage = ".tese";
inline constexpr std::string_view geometry_stage = ".geom";
inline constexpr std::string_view fragment_stage = ".frag";
inline constexpr std::array<std::string_view, 6> stages{compute_stage,
                                                        vertex_stage,
                                                        tessellation_control_stage,
                                                        tessellation_evaluation_stage,
                                                        geometry_stage,
                                                        fragment_stage};

inline bool holds_stage(const Node &node, std::string_view stage) {
  return std::ranges::any_of(
      node.files, [&](const std::string &file) { return file.ends_with(stage); });
}

// The draw stages a folder holding these files lacks to draw, in the order a draw runs
// them: beside any draw stage, a .vert, a tessellation stage's other half, as Vulkan runs
// the two only together, and a .frag. Never a .geom or the tessellation pair, which only
// add to a draw. A lone .vert lacks its .frag and a lone .frag its .vert, which another
// node's folder may hold instead, as a draw split over two.
inline std::vector<std::string_view>
missing_stages(const std::vector<std::string> &files) {
  const auto holds = [&](std::string_view stage) {
    return std::ranges::any_of(
        files, [&](const std::string &file) { return file.ends_with(stage); });
  };
  std::vector<std::string_view> missing;
  if (std::ranges::none_of(stages, [&](std::string_view stage) {
        return stage != compute_stage && holds(stage);
      }))
    return missing;
  if (!holds(vertex_stage))
    missing.push_back(vertex_stage);
  if (holds(tessellation_control_stage) != holds(tessellation_evaluation_stage))
    missing.push_back(holds(tessellation_control_stage) ? tessellation_evaluation_stage
                                                        : tessellation_control_stage);
  if (!holds(fragment_stage))
    missing.push_back(fragment_stage);
  return missing;
}

// The word, in a connection section and on a connect line, naming a reader of the frame
// before.
inline constexpr std::string_view before_word = "before";

// A node's port, or with no port a view this view hosts, as `<view>:`: what the view
// draws into its window, as one image, which only the view that hosts it takes (V03).
struct Endpoint {
  std::string node;
  std::string port;
  // A reader of the frame before, as a manifest's before and a connect line's word before
  // name one: it runs before the writer, whose pass then waits for its read (V10), so it
  // reads what the writer left the frame before, and two nodes may feed each other. Only
  // a dispatch reads so, from a buffer a shader writes; the first frame reads it as it
  // was made, zeroed.
  bool before = false;

  bool operator==(const Endpoint &) const = default;
  bool view() const {
    return port.empty();
  }
  // As a manifest and a command write it.
  std::string text() const {
    return view() ? node + ':' : node + '.' + port;
  }
  // A reader as a connect line names it, with before for one of the frame before.
  std::string reader_text() const {
    return before ? std::string(before_word) + ' ' + text() : text();
  }
};

// One buffer, shared by the node that writes it and the nodes that read it.
struct Connection {
  std::string name;
  Endpoint from;
  std::vector<Endpoint> to;

  bool operator==(const Connection &) const = default;
};

// One word of a section and its value, as a save writes it.
struct Word {
  std::string_view key;
  std::string value;
};

// A node's words in the order of node_words, a param or an image a word each, as a save
// writes them and info shows them.
inline std::vector<Word> words_of(const Node &node) {
  std::vector<Word> words;
  if (!node.recipe.empty())
    words.push_back({"recipe", node.recipe});
  if (!node.operator_name.empty())
    words.push_back({"operator", node.operator_name});
  if (node.invocations != 0)
    words.push_back({"invocations", std::to_string(node.invocations)});
  else if (!node.invocations_port.empty())
    words.push_back({"invocations", node.invocations_port});
  if (node.vertex_count != 0)
    words.push_back({"vertex_count", std::to_string(node.vertex_count)});
  if (!node.instance_count.empty())
    words.push_back({"instance_count", node.instance_count});
  for (const Param &param : node.params)
    words.push_back({"param", param.key + '=' + param.value});
  for (const ImagePort &image : node.images)
    words.push_back({"image", image.port + '=' + image.format});
  if (!node.log.empty())
    words.push_back({"log", node.log});
  return words;
}

// A view this one hosts (V03), which runs with its own schedule and is addressed by its
// name: <name>/view.vlp beside this view's manifest, unless the manifest names a file.
struct Child {
  std::string name;
  std::filesystem::path file; // absolute
  std::string where;          // as a node's

  bool operator==(const Child &) const = default;
};

// A view is a project: the views it hosts, its nodes and their connections. The model
// includes nothing, so it can hold no GPU or OS type.
struct View {
  std::string name; // its folder's name, which the build tree mirrors
  std::filesystem::path file;
  std::vector<Child> children;
  std::vector<Node> nodes;
  std::vector<Connection> connections;

  bool operator==(const View &) const = default;
  // The node of that name; null for none.
  const Node *node(std::string_view named) const {
    const auto found = std::ranges::find(nodes, named, &Node::name);
    return found == nodes.end() ? nullptr : &*found;
  }
  Node *node(std::string_view named) {
    return const_cast<Node *>(std::as_const(*this).node(named));
  }
};

// The node of a port as a line names it, node.port, and the whole for a name with no dot.
inline std::string_view port_node(std::string_view port) {
  return port.substr(0, port.rfind('.'));
}

// Whether a node is a project's top folder's, top_node.
inline bool is_top(const View &view, std::string_view node) {
  return node == top_node && view.name != library_view;
}

// A node's folder from its view's folder: its name as a path, or none for the top.
inline std::filesystem::path folder_in(const View &view, std::string_view node) {
  return is_top(view, node) ? std::filesystem::path() : path_of(node);
}

// Whether a draw of the view renders into its window, so the view needs one, as the
// engine opens a window by it and a GUI tells a project with something to show: a draw
// whose color no connection takes, by the node holding its .frag, a fragment node's for a
// draw split over two. One whose color is connected renders into an image instead. A
// connection from another port of the node, as its depth or a buffer its C++ fills, takes
// no picture; every one counts while no build named the color.
inline bool draws_into_window(const View &view) {
  return std::ranges::any_of(view.nodes, [&](const Node &node) {
    return holds_stage(node, fragment_stage) &&
           std::ranges::none_of(view.connections, [&](const Connection &connection) {
             return connection.from.node == node.name &&
                    (node.color.empty() || connection.from.port == node.color);
           });
  });
}

} // namespace VP
