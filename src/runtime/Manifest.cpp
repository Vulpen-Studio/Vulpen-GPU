// The .vlp text of a view, both ways. The reader, the
// writer that puts back what a person wrote around each line, and the unfolding of the
// recipes a view uses each follow the same sections and words (V04), so a change to the
// language changes them side by side.
#include "runtime/Manifest.h"

#include "baseclasses/Fail.h"
#include "baseclasses/Platform.h"
#include "runtime/Edits.h"
#include "runtime/Text.h"
#include "runtime/View.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>

namespace VP {

// "(For the life was manifested, and we have seen it, and bear witness, and shew unto you
// that eternal life, which was with the Father, and was manifested unto us;)" 1 John 1:2

// A recipe as unfolded, and each file and folder it was read from, as written then.
struct Recipes::Kept {
  struct Read {
    std::filesystem::path path;
    std::filesystem::file_time_type written;
  };
  std::string name;
  std::filesystem::path root; // its library's
  View recipe;
  std::vector<Read> read;
};

namespace {

constexpr std::uint32_t manifest_version = 1;
// The recipes' folder holds a folder a group of recipes: vulpen/, vulpen's own, whose
// library holds its recipes by kind, and those for one job in a folder of their own,
// ide/ and postfx/ (RV06), and beside it the apps, which use those recipes as they are
// (V11), and custom/, a person's own, as any other group, a folder a recipe. All of it
// builds as one view, which src/runtime/cmake/nodes.cmake names the same.
constexpr std::string_view recipes_folder = "recipes";
// The view an exported program is built for, empty for vulpen.
constexpr std::string_view exported = VP_EXPORTED;
constexpr std::string_view vulpen_group = "vulpen";
constexpr std::string_view library_folder = "library";
constexpr std::array<std::string_view, 4> recipe_kinds{
    "parts", "components", "ide", "postfx"};

// A recipes' folder: one named so, which holds vulpen's library.
bool recipes_at(const std::filesystem::path &folder) {
  return folder.filename() == recipes_folder &&
         std::filesystem::is_directory(folder / vulpen_group / library_folder);
}

// A recipe of vulpen's library run as a view is in
// <recipes>/vulpen/library/<kind>/<name>/view.vlp, an app in <recipes>/vulpen/<name>/,
// beside the library, and a recipe of another group in <recipes>/<group>/<name>/; all
// build from <recipes>.
std::optional<std::filesystem::path> library_of(const std::filesystem::path &file) {
  const std::filesystem::path group = file.parent_path().parent_path();
  if (recipes_at(group.parent_path()) && file.parent_path().filename() != library_folder)
    return group.parent_path();
  const std::filesystem::path library = group.parent_path();
  if (library.filename() != library_folder ||
      library.parent_path().filename() != vulpen_group ||
      !recipes_at(library.parent_path().parent_path()) ||
      std::ranges::find(recipe_kinds, group.filename().string()) == recipe_kinds.end())
    return std::nullopt;
  return library.parent_path().parent_path();
}

// The build tree mirrors a view by this name: its folder's, or the library's.
std::string name_of(const std::filesystem::path &file) {
  return library_of(file) ? std::string(library_view)
                          : file.parent_path().filename().string();
}

// Where a manifest's node names start (RV08): a view's folder, or among the recipes the
// folder of the recipe's kind or the apps' folder, so a recipe's own node is its folder.
std::filesystem::path base_of(const View &view) {
  const std::filesystem::path folder = view.file.parent_path();
  return library_of(view.file) ? folder.parent_path() : folder;
}

// The recipe of that name: in the first kind of vulpen's library that holds its manifest,
// else in the first other group that does, by name; else where vulpen's parts would hold
// it, so its manifest's read names a path. A folder with none is passed: a recipe that
// moved leaves its old one behind where a run's state is in it, which git ignores.
std::filesystem::path recipe_folder(const std::filesystem::path &recipes,
                                    const std::string &recipe) {
  const std::filesystem::path library = recipes / vulpen_group / library_folder;
  std::error_code missing;
  for (const std::string_view kind : recipe_kinds)
    if (std::filesystem::is_regular_file(library / kind / recipe / manifest_file,
                                         missing))
      return library / kind / recipe;
  std::vector<std::filesystem::path> groups;
  for (const std::filesystem::directory_entry &entry :
       std::filesystem::directory_iterator(recipes, missing))
    if (const std::string name = entry.path().filename().string();
        entry.is_directory(missing) && name != vulpen_group && !name.starts_with('.'))
      groups.push_back(entry.path());
  std::ranges::sort(groups);
  for (const std::filesystem::path &group : groups)
    if (std::filesystem::is_regular_file(group / recipe / manifest_file, missing))
      return group / recipe;
  return library / recipe_kinds.front() / recipe;
}

// An exported program's players get none of its view's code: a file built from one stands
// for it, as a shader's SPIR-V or the mark of a C++ file it links in (CMakeLists.txt).
std::string_view source_of(std::string_view name) {
  if (exported.empty())
    return name;
  for (const std::string_view built :
       {std::string_view(".spv"), std::string_view(".linked")})
    if (name.ends_with(built))
      return name.substr(0, name.size() - built.size());
  return name;
}

// A folder that is not there holds no files.
std::vector<std::string> files_in(const std::filesystem::path &folder) {
  std::vector<std::string> files;
  std::error_code missing;
  for (const std::filesystem::directory_entry &entry :
       std::filesystem::directory_iterator(folder, missing)) {
    std::error_code gone; // a file an editor is replacing may vanish mid-listing
    std::string name(source_of(entry.path().filename().string()));
    if (entry.is_regular_file(gone) && is_node_file(name))
      files.push_back(std::move(name));
  }
  std::ranges::sort(files);
  files.erase(std::ranges::unique(files).begin(), files.end());
  return files;
}

// A node's folder: its name's path from where the view's node names start, or that
// folder itself for a project's top node.
std::filesystem::path
folder_of(const View &view, const std::filesystem::path &base, std::string_view node) {
  const std::filesystem::path inside = folder_in(view, node);
  return inside.empty() ? base : base / inside;
}

// Whether a node runs a file of that name: a shader's or its C++.
bool runs(const std::filesystem::path &file) {
  const std::string ending = file.extension().string();
  return ending == ".cpp" || std::ranges::find(stages, ending) != stages.end();
}

// A line's place: a section's header, or one word of it. A word that may repeat is told
// apart by what it names: a param by its key, an image, a to and a before by their port.
std::string
place(std::string_view section, std::string_view key = {}, std::string_view value = {}) {
  if (key == "param" || key == "image")
    value = trim(value.substr(0, value.find('=')));
  else if (key != "to" && key != before_word)
    value = {};
  return std::format("{}\n{}\n{}", section, key, value);
}

// Reads one manifest line by line, and runs what it describes through the edits, so a
// loaded view and a typed one pass the same checks. Every mistake names its line (A02).
// Each section has a closed set of words (V04), so an unknown word is a mistake, never
// ignored.
class Reader {
public:
  // Normal, as every path a view keeps, so two names of one file compare equal.
  explicit Reader(const std::filesystem::path &file)
      : _file(std::filesystem::absolute(file).lexically_normal()) {}
  View read();
  View read(std::istream &in);
  const Notes &notes() const {
    return _notes;
  }

private:
  enum class Section { none, manifest, view, node, connection };

  [[noreturn]] void fail(std::string_view message) const;
  std::string here() const;
  // Runs an edit; its refusal names the given line.
  template <class Edit> void edit(std::size_t line, Edit &&change);
  void header(std::string_view text);
  void word(std::string_view key, std::string_view value);
  void view_word(std::string_view key, std::string_view value);
  void connection_word(std::string_view key, std::string_view value);
  void add_node();
  std::uint32_t number(std::string_view text) const;
  void note(const std::string &line, std::string_view text, std::string at);

  const std::filesystem::path _file;
  View _view;
  Section _section = Section::none;
  std::string _place; // the section's, as place() takes it
  std::size_t _line = 0;
  std::string _above; // comment lines since the last line with words
  Notes _notes;
  // The node a section describes, added once its section ends, from the section's line.
  std::optional<Node> _node;
  std::size_t _node_line = 0;
  // The views it hosts, and whether the last one's section named its file.
  std::vector<std::pair<Child, std::size_t>> _children;
  bool _child_file = false;
  // Joined once every node is in, so a connection may come before the nodes it joins.
  std::vector<std::pair<Connection, std::size_t>> _connections;
  bool _manifest = false;
  std::optional<std::uint32_t> _version;
};

void Reader::fail(std::string_view message) const {
  if (_line == 0)
    VP::fail("{}: {}", _file.string(), message);
  VP::fail("{}:{}: {}", _file.string(), _line, message);
}

// With its folder, so a node's errors say which of the views running holds it.
std::string Reader::here() const {
  return (_file.parent_path().filename() / _file.filename()).generic_string();
}

template <class Edit> void Reader::edit(std::size_t line, Edit &&change) {
  try {
    change();
  } catch (const std::runtime_error &refused) {
    _line = line;
    fail(refused.what());
  }
}

View Reader::read() {
  // A folder opens as a file that holds nothing, which would read as a manifest with no
  // version; it is named as what it is, with the manifest it holds (A02).
  std::error_code none;
  if (std::filesystem::is_directory(_file, none))
    fail(std::filesystem::is_regular_file(_file / "view.vlp", none)
             ? std::format(
                   "is a folder, where a manifest is meant: the one it holds is {}",
                   (_file / "view.vlp").generic_string())
             : "is a folder, where a manifest is meant, and it holds no view.vlp");
  std::ifstream in(_file);
  if (!in)
    fail("cannot be read");
  return read(in);
}

View Reader::read(std::istream &in) {
  _view.file = _file;
  _view.name = name_of(_file);
  for (std::string line; std::getline(in, line);) {
    ++_line;
    const std::string_view text = trim(std::string_view(line).substr(0, line.find('#')));
    if (text.empty()) {
      // A blank line before any comment is layout, which a save sets itself.
      if (!_above.empty() || line.find('#') != std::string::npos)
        _above.append(line).push_back('\n');
      continue;
    }
    if (text.front() == '[') {
      header(text);
      note(line, text, place(_place));
      continue;
    }
    const std::size_t equals = text.find('=');
    if (equals == std::string_view::npos)
      fail("expected `word = value`");
    const std::string_view key = trim(text.substr(0, equals));
    const std::string_view value = trim(text.substr(equals + 1));
    word(key, value);
    note(line, text, place(_place, key, value));
  }
  if (!_above.empty())
    _notes.emplace("", Note{.above = std::move(_above)});
  const bool empty = _line == 0;
  _line = 0;
  // No version is no other version: an empty file, or one cut short, has none to migrate.
  if (!_version)
    fail(std::format("{}: a manifest starts with [manifest] and, under it, version = {} "
                     "(RV03)",
                     empty ? "is empty" : "names no version",
                     manifest_version));
  if (_version != manifest_version)
    fail(
        std::format("version {} is not one this build reads; it reads version {}, and no "
                    "migrate command exists yet (RV03)",
                    *_version,
                    manifest_version));
  add_node();
  for (auto &[child, line] : _children)
    edit(line, [&] { Edits::child(_view, std::move(child)); });
  for (auto &[connection, line] : _connections)
    edit(line, [&] { Edits::connect(_view, std::move(connection)); });
  return std::move(_view);
}

void Reader::header(std::string_view text) {
  if (text.back() != ']')
    fail("a section header ends in ]");
  add_node();
  const std::string_view inside = trim(text.substr(1, text.size() - 2));
  const std::size_t space = inside.find_first_of(blanks);
  const std::string_view kind = inside.substr(0, space);
  std::string_view name =
      space == std::string_view::npos ? "" : trim(inside.substr(space));
  if (name.size() > 1 && name.front() == '"' && name.back() == '"')
    name = name.substr(1, name.size() - 2);
  else if (!name.empty())
    fail("a section's name is quoted: [node \"name\"]");
  _place = name.empty() ? std::string(kind) : std::format("{} {}", kind, name);
  const std::string where = std::format("{}:{}", here(), _line);
  if (kind == "manifest" && name.empty()) {
    if (_manifest)
      fail("[manifest] is given twice");
    _manifest = true;
    _section = Section::manifest;
  } else if (kind == "view" && !name.empty()) {
    _children.emplace_back(Child{.name = std::string(name),
                                 .file = _file.parent_path() / name / manifest_file,
                                 .where = where},
                           _line);
    _child_file = false;
    _section = Section::view;
  } else if (kind == "node" && !name.empty()) {
    _node.emplace(Node{.name = std::string(name), .where = where});
    _node_line = _line;
    _section = Section::node;
  } else if (kind == "connection" && !name.empty()) {
    _connections.emplace_back(Connection{.name = std::string(name)}, _line);
    _section = Section::connection;
  } else {
    fail(
        std::format("unknown section [{}]; the sections are [manifest], [view \"name\"], "
                    "[node \"name\"] and [connection \"name\"]",
                    inside));
  }
}

void Reader::word(std::string_view key, std::string_view value) {
  switch (_section) {
    case Section::manifest:
      if (key != "version")
        fail(std::format("unknown word {} in [manifest]; its one word is version", key));
      if (_version)
        fail("version is set twice");
      _version = number(value);
      return;
    case Section::view:
      return view_word(key, value);
    case Section::node:
      return edit(_line, [&] { Edits::word(*_node, key, value); });
    case Section::connection:
      return connection_word(key, value);
    case Section::none:
      fail("a word before any section; a manifest starts with [manifest]");
  }
}

// A file from the manifest's folder (RP02), which a save writes back the same way.
void Reader::view_word(std::string_view key, std::string_view value) {
  if (key != "file")
    fail(std::format("unknown word {} in a view; its one word is file", key));
  if (_child_file)
    fail("file is set twice");
  if (value.empty())
    fail("file has no value");
  _child_file = true;
  _children.back().first.file =
      (_file.parent_path() / std::filesystem::path(value)).lexically_normal();
}

void Reader::connection_word(std::string_view key, std::string_view value) {
  Connection &connection = _connections.back().first;
  if (key == "from") {
    if (!connection.from.node.empty())
      fail("from is set twice");
    edit(_line, [&] { connection.from = Edits::endpoint(value); });
  } else if (key == "to" || key == before_word) {
    edit(_line, [&] {
      Endpoint reader = Edits::endpoint(value);
      reader.before = key == before_word;
      connection.to.push_back(std::move(reader));
    });
  } else {
    fail(std::format("unknown word {} in a connection; its words are from, to and before",
                     key));
  }
}

void Reader::add_node() {
  if (_node)
    edit(_node_line, [&] { Edits::add(_view, std::move(*_node)); });
  _node.reset();
}

std::uint32_t Reader::number(std::string_view text) const {
  const std::optional<std::uint32_t> value = number_in<std::uint32_t>(text);
  if (!value)
    fail(std::format("{} is not a whole number", text));
  return *value;
}

// The comment lines since the last line with words belong to this line, and so does
// the comment that ends it.
void Reader::note(const std::string &line, std::string_view text, std::string at) {
  const auto end = static_cast<std::size_t>(text.data() + text.size() - line.data());
  _notes[std::move(at)] = {std::exchange(_above, {}),
                           line.find('#') == std::string::npos ? "" : line.substr(end)};
}

// A line's place once the node old is named now: its section's, where that is the node's
// or one's inside it, or a connection's named inside it, and its reader's port. One named
// as the node is keeps its name, as a rename of the node leaves it.
std::string
renamed_place(std::string_view at, std::string_view old, std::string_view now) {
  const std::size_t name = at.find(' ');
  const std::size_t key = at.find('\n');
  if (key == std::string_view::npos)
    return std::string(at);
  const std::size_t value = at.find('\n', key + 1) + 1;
  const auto follow = [&](std::string_view named) {
    return within(named, old) ? std::format("{}{}", now, named.substr(old.size()))
                              : std::string(named);
  };
  std::string section(at.substr(0, key));
  if (name < key)
    if (const std::string_view kind = at.substr(0, name),
        named = at.substr(name + 1, key - name - 1);
        kind == "node" || (kind == "connection" && named != old))
      section = std::format("{} {}", kind, follow(named));
  const std::string_view word = at.substr(key + 1, value - key - 2);
  const bool reads = word == "to" || word == before_word;
  return std::format("{}\n{}\n{}",
                     section,
                     word,
                     reads ? follow(at.substr(value)) : std::string(at.substr(value)));
}

Notes renamed_notes(Notes notes, std::string_view old, std::string_view now) {
  Notes renamed;
  for (auto &[at, note] : notes)
    renamed.insert_or_assign(renamed_place(at, old, now), std::move(note));
  return renamed;
}

// A child's file only when it is not <name>/view.vlp beside the manifest, from the
// manifest's folder.
std::vector<Word> words(const Child &child, const std::filesystem::path &folder) {
  if (child.file.lexically_normal() ==
      (folder / child.name / manifest_file).lexically_normal())
    return {};
  return {{"file", child.file.lexically_proximate(folder).generic_string()}};
}

std::vector<Word> words(const Connection &connection) {
  std::vector<Word> words{{"from", connection.from.text()}};
  for (const Endpoint &to : connection.to)
    words.push_back({to.before ? before_word : "to", to.text()});
  return words;
}

void put(std::string &text, Notes &notes, const std::string &at, std::string_view line) {
  if (const auto found = notes.find(at); found != notes.end()) {
    text.append(found->second.above).append(line).append(found->second.after);
    found->second.written = true;
  } else {
    text.append(line);
  }
  text.push_back('\n');
}

// A blank line before every section but the first, and its keys aligned, as a person
// lays a manifest out.
void section(std::string &text,
             Notes &notes,
             std::string_view kind,
             std::string_view name,
             const std::vector<Word> &words) {
  const std::string at =
      name.empty() ? std::string(kind) : std::format("{} {}", kind, name);
  if (!text.empty())
    text.push_back('\n');
  put(text,
      notes,
      place(at),
      name.empty() ? std::format("[{}]", kind) : std::format("[{} \"{}\"]", kind, name));
  std::size_t width = 0;
  for (const Word &word : words)
    width = std::max(width, word.key.size());
  for (const Word &word : words)
    put(text,
        notes,
        place(at, word.key, word.value),
        std::format("{:<{}} = {}", word.key, width, word.value));
}

// The view in the words load reads, with what a person wrote around each line, which is
// marked written.
std::string text(const View &view, Notes &notes) {
  std::string text;
  section(text, notes, "manifest", {}, {{"version", std::to_string(manifest_version)}});
  for (const Child &child : view.children)
    section(text, notes, "view", child.name, words(child, view.file.parent_path()));
  for (const Node &node : view.nodes)
    section(text, notes, "node", node.name, words_of(node));
  // A manifest names only what is inside its view (V03), so not the window of a view
  // beside it, which a connection takes only while both are hosted.
  for (const Connection &connection : view.connections)
    if (!connection.from.view() ||
        std::ranges::find(view.children, connection.from.node, &Child::name) !=
            view.children.end())
      section(text, notes, "connection", connection.name, words(connection));
  if (const auto end = notes.find(""); end != notes.end()) {
    text.append("\n").append(end->second.above);
    end->second.written = true;
  }
  return text;
}

// Each folder below a folder that no node or hosted view names, named as a node inside
// the parent would be. Inside a node, a folder is a node too.
void unnamed_below(const View &view,
                   const std::filesystem::path &folder,
                   const std::string &parent,
                   std::vector<std::string> &notes) {
  std::error_code missing;
  for (const std::filesystem::directory_entry &entry :
       std::filesystem::directory_iterator(folder, missing)) {
    std::error_code gone;
    const std::string name = entry.path().filename().string();
    const bool top = parent.empty();
    if (!entry.is_directory(gone) || name.starts_with('.') ||
        std::filesystem::exists(entry.path() / manifest_file, gone) ||
        (top &&
         (name == contracts_folder || name == shared_folder ||
          std::ranges::find(view.children, name, &Child::name) != view.children.end())))
      continue;
    const std::string node = top ? name : parent + '.' + name;
    if (top && is_top(view, node))
      notes.push_back(std::format(
          "folder {}/ is no node's, as node {} is the top folder: rename the folder",
          node,
          node));
    else if (!view.node(node))
      notes.push_back(std::format("folder {}/ is no node's, but every folder is a node: "
                                  "give it a section [node \"{}\"], or move it out",
                                  path_of(node).generic_string(),
                                  node));
    else
      unnamed_below(view, entry.path(), node, notes);
  }
}

// Where a node was written, before its error's text; nothing for a line typed.
std::string at(const Node &node) {
  return node.where.empty() ? std::string() : node.where + ": ";
}

// What a flatten carries into each recipe it unfolds.
struct Unfolding {
  std::filesystem::path root; // the library's
  Recipes &recipes;
  std::vector<std::string> using_recipes; // outermost first, so a cycle shows
  // The kept recipes whose files this flatten found unchanged. Each is looked at once,
  // as many nodes use one recipe, and every edit flattens its view (C03).
  std::vector<std::string> unchanged;
};

View flattened(View view, Unfolding &unfolding);

// One that is gone reads as never written, so it is read again once it is back.
std::filesystem::file_time_type written(const std::filesystem::path &path) {
  std::error_code gone;
  return std::filesystem::last_write_time(path, gone);
}

auto kept_of(Unfolding &unfolding, std::string_view name) {
  return std::ranges::find_if(unfolding.recipes.kept, [&](const Recipes::Kept &kept) {
    return kept.name == name && kept.root == unfolding.root;
  });
}

// A param of a node that uses a recipe sets the recipe's own node, or with a dotted key
// a node inside it, by its name inside the recipe: panel.rows=4.
void set_params(View &recipe, const Node &user) {
  for (const Param &param : user.params) {
    const std::size_t dot = param.key.rfind('.');
    const std::string name =
        dot == std::string::npos
            ? user.recipe
            : std::format("{}.{}", user.recipe, param.key.substr(0, dot));
    Node *const node = recipe.node(name);
    if (!node)
      fail(
          "it sets param {}, but recipe {} has no node {}", param.key, user.recipe, name);
    const std::string key = param.key.substr(dot + 1);
    const auto found = std::ranges::find(node->params, key, &Param::key);
    if (found != node->params.end())
      found->value = param.value;
    else
      node->params.push_back({key, param.value});
    node->where = user.where;
  }
}

// A recipe is one node named like its folder and the nodes inside it, hosting no view.
void check_recipe(const View &recipe, const std::string &name) {
  if (!recipe.node(name))
    fail("recipe {} has no node {}: a recipe is one node named like its folder, and the "
         "nodes inside it",
         name,
         name);
  for (const Node &node : recipe.nodes)
    if (!within(node.name, name))
      fail("recipe {} holds node {}, which is not inside its node {}: a recipe is one "
           "node, and the nodes inside it",
           name,
           node.name,
           name);
  for (const Connection &connection : recipe.connections)
    if (connection.from.view())
      fail("recipe {} takes the window of view {}, which a node that uses "
           "the recipe does not host",
           name,
           connection.from.node);
}

// A recipe as a node that uses it unfolds it, before its params and names: its manifest,
// its nodes' files, and the recipes they use, unfolded in turn. What it is read from is
// timed before it is read, so a change meanwhile reads it again at the next flatten.
View read_recipe(const std::string &name,
                 Unfolding &unfolding,
                 std::vector<Recipes::Kept::Read> &reads) {
  if (std::ranges::find(unfolding.using_recipes, name) != unfolding.using_recipes.end())
    fail("the recipes it uses form a cycle through {} (RV06)", name);
  const std::filesystem::path file = recipe_folder(unfolding.root, name) / manifest_file;
  reads.push_back({file, written(file)});
  View recipe = Manifest::load(file);
  const std::filesystem::path base = base_of(recipe);
  std::vector<std::string> uses;
  for (const Node &node : recipe.nodes)
    if (node.uses())
      uses.push_back(node.recipe);
    else
      reads.push_back({base / path_of(node.name), written(base / path_of(node.name))});
  Manifest::refresh(recipe);
  unfolding.using_recipes.push_back(name);
  recipe = flattened(std::move(recipe), unfolding);
  unfolding.using_recipes.pop_back();
  // Each kept now, as it unfolded; one two of them use was read from the same files.
  for (const std::string &used : uses)
    for (const Recipes::Kept::Read &read : kept_of(unfolding, used)->read)
      if (std::ranges::find(reads, read.path, &Recipes::Kept::Read::path) == reads.end())
        reads.push_back(read);
  check_recipe(recipe, name);
  return recipe;
}

// The recipe as read_recipe reads it, from those kept while what it was read from is
// unchanged; one that does not unfold is not kept, so each use names its mistake.
View recipe_of(const std::string &name, Unfolding &unfolding) {
  std::vector<Recipes::Kept> &kept = unfolding.recipes.kept;
  if (const auto found = kept_of(unfolding, name); found != kept.end()) {
    if (std::ranges::find(unfolding.unchanged, name) != unfolding.unchanged.end())
      return found->recipe;
    if (std::ranges::all_of(found->read, [](const Recipes::Kept::Read &read) {
          return written(read.path) == read.written;
        })) {
      unfolding.unchanged.push_back(name);
      return found->recipe;
    }
    kept.erase(found);
  }
  Recipes::Kept fresh{.name = name, .root = unfolding.root};
  fresh.recipe = read_recipe(name, unfolding, fresh.read);
  unfolding.unchanged.push_back(name);
  return kept.emplace_back(std::move(fresh)).recipe;
}

// Into the view, the recipe a node uses, as that node and the nodes inside it (V11).
void unfold(View &view, const Node &user, Unfolding &unfolding) {
  View recipe = recipe_of(user.recipe, unfolding);
  set_params(recipe, user);
  const auto named = [&](std::string &name) {
    name = used_name(user.name, user.recipe, name);
  };
  for (Node &node : recipe.nodes) {
    // The recipe's own node keeps the recipe's name, so the view as it runs still says
    // which recipe a node's code came from (Cook::unfolded).
    if (node.name == user.recipe) {
      node.recipe = user.recipe;
      if (!user.log.empty())
        node.log = user.log;
    }
    named(node.name);
    view.nodes.push_back(std::move(node));
  }
  for (Connection &connection : recipe.connections) {
    named(connection.name);
    named(connection.from.node);
    for (Endpoint &to : connection.to)
      named(to.node);
    view.connections.push_back(std::move(connection));
  }
}

// Each node with its folder, and each node that uses a recipe unfolded in its place.
View flattened(View view, Unfolding &unfolding) {
  const std::filesystem::path base = base_of(view);
  for (Node &node : std::exchange(view.nodes, {})) {
    if (!node.uses()) {
      node.folder = folder_of(view, base, node.name);
      // The top's module is the view's own, which the build names by the view alone.
      node.module = node.folder == unfolding.root
                        ? std::filesystem::path()
                        : node.folder.lexically_relative(unfolding.root);
      view.nodes.push_back(std::move(node));
      continue;
    }
    try {
      unfold(view, node, unfolding);
    } catch (const std::runtime_error &failure) {
      fail("{}node {}: {}", at(node), node.name, failure.what());
    }
  }
  return view;
}

// Only the library's own recipes use others as they are (V11); a view holds its own
// copies (V03).
void check_copies(const View &view) {
  for (const Node &node : view.nodes)
    if (node.uses())
      fail("{}node {} uses recipe {} as it is, as only the library's own "
           "recipes do (V11); a view holds its own copy (V03), which recipe "
           "drop {} {} makes",
           at(node),
           node.name,
           node.recipe,
           node.recipe,
           node.name);
}

// The view's node names, so a flatten's checks find a name without walking every node:
// every edit flattens its view, which may hold hundreds of nodes (C03). A load refuses a
// name given twice in a file, but a node of the view may take the name of one a recipe
// unfolds, and the two would share the connections that name them.
using Names = std::unordered_set<std::string_view>;
Names names_in(const View &flat) {
  Names names(flat.nodes.size());
  for (const Node &node : flat.nodes)
    if (!names.insert(node.name).second)
      fail("{}node {} is named twice in the view as it runs: a recipe a node uses "
           "unfolds a node of that name too",
           at(node),
           node.name);
  return names;
}

// A node inside another is inside a node of the view, whose folder holds its own.
void check_inside(const View &flat, const Names &names) {
  for (const Node &node : flat.nodes) {
    const std::size_t dot = node.name.rfind('.');
    if (dot != std::string::npos &&
        !names.contains(std::string_view(node.name).substr(0, dot)))
      fail("{}node {} is inside {}, which is no node",
           at(node),
           node.name,
           node.name.substr(0, dot));
  }
}

} // namespace

View Manifest::load(const std::filesystem::path &file) {
  return Reader(file).read();
}

View Manifest::load(const std::filesystem::path &file, const std::string &text) {
  std::istringstream in(text);
  return Reader(file).read(in);
}

View Manifest::empty(const std::filesystem::path &file) {
  const std::filesystem::path absolute =
      std::filesystem::absolute(file).lexically_normal();
  return {.name = name_of(absolute), .file = absolute};
}

// A node's first list says nothing new, so only a list that changes is noted.
std::vector<std::string> Manifest::refresh(View &view) {
  std::vector<std::string> notes;
  const std::filesystem::path base = base_of(view);
  for (Node &node : view.nodes) {
    if (node.uses())
      continue;
    const std::filesystem::path folder = folder_in(view, node.name);
    std::vector<std::string> files = files_in(folder_of(view, base, node.name));
    if (node.files.empty()) {
      node.files = std::move(files);
      continue;
    }
    const std::string shown =
        folder.empty() ? std::string("the view's folder") : folder.generic_string() + '/';
    for (const std::string &file : files)
      if (std::ranges::find(node.files, file) == node.files.end())
        notes.push_back(std::format("node {}: {} is in {} now, so it is one of its files",
                                    node.name,
                                    file,
                                    shown));
    for (const std::string &file : node.files)
      if (std::ranges::find(files, file) == files.end())
        notes.push_back(
            std::format("node {}: {} is no longer in {}", node.name, file, shown));
    node.files = std::move(files);
  }
  return notes;
}

// In the library, from each recipe's own folder; in a view, from the view's.
std::vector<std::string> Manifest::unnamed(const View &view) {
  std::vector<std::string> notes;
  if (!library_of(view.file)) {
    unnamed_below(view, base_of(view), {}, notes);
    if (!view.node(top_node))
      for (const std::string &file : files_in(base_of(view)))
        if (runs(file))
          notes.push_back(std::format("{} beside {} runs in no node: the top folder is "
                                      "node {}, which node add {} makes",
                                      file,
                                      manifest_file,
                                      top_node,
                                      top_node));
    return notes;
  }
  for (const Node &node : view.nodes)
    if (node.name.find('.') == std::string::npos && !node.uses())
      unnamed_below(view, base_of(view) / node.name, node.name, notes);
  return notes;
}

// A connection may name a node inside a recipe a node uses, which only the view with
// those recipes unfolded shows.
View Manifest::flatten(const View &view, Recipes &recipes) {
  if (!library_of(view.file))
    check_copies(view);
  Unfolding unfolding{.root = root(view), .recipes = recipes};
  View flat = flattened(view, unfolding);
  const Names names = names_in(flat);
  check_inside(flat, names);
  // A view's window names a view the edits found it hosts.
  for (const Connection &connection : flat.connections) {
    const auto check = [&](const Endpoint &end) {
      if (!end.view() && !names.contains(end.node))
        fail("connection {} joins {}, which is no node", connection.name, end.node);
    };
    check(connection.from);
    std::ranges::for_each(connection.to, check);
  }
  return flat;
}

std::filesystem::path Manifest::root(const View &view) {
  return library_of(view.file).value_or(view.file.parent_path());
}

bool Manifest::app(const View &view) {
  return library_of(view.file) &&
         view.file.parent_path().parent_path().filename() == vulpen_group;
}

Recipes::Recipes() = default;
Recipes::~Recipes() = default;

std::vector<std::string> Manifest::save(const View &view) {
  Comments none;
  return save(view, none);
}

// The comments come from the file being replaced, read as a load reads it, and for a line
// that file lacks from the save that took the line out. One that does not load, as a file
// a person broke in an editor, has none to give, and the view built in the session is no
// less worth keeping. A node the view still has was renamed back, or by its folder alone,
// so its comments stay.
std::vector<std::string> Manifest::save(const View &view, Comments &comments) {
  Reader reader(view.file);
  std::error_code missing;
  std::vector<std::string> said;
  Notes notes;
  try {
    if (std::filesystem::exists(view.file, missing))
      reader.read();
    notes = reader.notes();
  } catch (const std::exception &refused) {
    said.push_back(std::format("the comments of {} are dropped, as it does not load: {}",
                               view.file.string(),
                               refused.what()));
  }
  Notes out = comments.out;
  for (const auto &[old, now] : comments.renamed)
    if (!view.node(old)) {
      notes = renamed_notes(std::move(notes), old, now);
      out = renamed_notes(std::move(out), old, now);
    }
  notes.merge(out); // where the file has the line, what it says there now
  Files::save(view.file, text(view, notes));
  std::erase_if(notes, [](const auto &each) {
    const Note &note = each.second;
    return note.written || (note.above.empty() && note.after.empty());
  });
  comments = {.out = std::move(notes)};
  return said;
}

} // namespace VP
