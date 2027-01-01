// The library part's operator. It runs past 1200 lines (CPP12), as a class in the unnamed
// namespace, so that two copies of the part never clash, keeps its methods to one file:
// list, drop, sync and make, and the drops each view names as it loads; what a drop
// copies is in Copies.h beside it.
#include "Copies.h"

#include "runtime/Operator.h"
#include "runtime/View.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "And there are also many other things which Jesus did, the which, if they should be
// written every one, I suppose that even the world itself could not contain the books
// that should be written. Amen." John 21:25

// A header's rows as the compilers read them: no comment, no blank at a row's end and no
// empty row, so two copies that differ in what people read alone are one contract.
std::string code_in(std::string_view text) {
  std::string code;
  std::string row;
  const auto end_row = [&] {
    row.erase(row.find_last_not_of(" \t\r") + 1);
    if (!row.empty())
      code.append(row).append("\n");
    row.clear();
  };
  bool quoted = false;
  for (std::size_t at = 0; at < text.size(); ++at) {
    if (!quoted && text.substr(at).starts_with("//"))
      at = std::min(text.find('\n', at), text.size()) - 1;
    else if (!quoted && text.substr(at).starts_with("/*")) {
      at = std::min(text.find("*/", at + 2), text.size() - 2) + 1;
      row.push_back(' ');
    } else if (text[at] == '\n') {
      quoted = false;
      end_row();
    } else {
      if (text[at] == '"' && (at == 0 || text[at - 1] != '\\'))
        quoted = !quoted;
      row.push_back(text[at]);
    }
  }
  end_row();
  return code;
}

// Works on recipe and view folders through the file port: lists recipes, and drops and
// syncs them. A drop copies files, and then adds nodes, so the view owns its copy from
// the first edit on (V03).
class Library final : public VP::Operator {
  void bind(VP::Bind &node) override {
    // This part's folder is <recipes>/vulpen/library/ide/<name>.
    _library = std::filesystem::path(node.folder()).parent_path().parent_path();
    _recipes = _library.parent_path().parent_path();
    _list = node.command("recipe list",
                         "lists the recipes, each by its path from the recipes' folder: "
                         "vulpen's library's by kind, then each other group's, as "
                         "custom's");
    _drop = node.command("recipe drop <recipe> [<name>]",
                         "copies a recipe, by its name, or its group, a slash and its "
                         "name, as custom/<name>, into the view as a node of that name, "
                         "with none the recipe's, numbered on while the view has it, "
                         "with the nodes inside it and the contracts and shared code "
                         "they include, or by a path a node's folder from any view, with "
                         "its words, as copy brings one");
    _sync = node.command("recipe sync <node>",
                         "brings a dropped recipe up to its recipe as it is now, while "
                         "what it copied is unchanged; its params and connections stay");
    _make = node.command("recipe make <node> [<name>]",
                         "makes the node a recipe by that name, with none the node's, "
                         "numbered on while another recipe has it, in custom/, or by a "
                         "group, a slash and the name, in that group, vulpen's "
                         "library's by its kind, the node becoming a drop of it: a part "
                         "of its files and words, with the contracts and shared code "
                         "they include, for a node with none inside it; else a "
                         "component of the recipes the nodes inside it were dropped "
                         "from, unchanged since, their params and connections as the "
                         "view gives them; the comment over the node in the view's "
                         "manifest goes to the top of a new one's; made again by its "
                         "name from a drop of it, it is saved where it is, over "
                         "vulpen's library only when named vulpen/<name>");
  }

  void command(VP::Call &call) override {
    if (call.is(_list))
      list(call);
    else if (call.is(_drop))
      drop(call);
    else if (call.is(_sync))
      sync(call);
    else if (call.is(_make))
      make(call);
  }

  // Each view's drops, once as the view loads: a copy whose files no longer match the
  // fingerprint its node records is named, as a change made in it is the view's own and
  // recipe make makes it so, never a library copy that differs unseen (V03); a copy as
  // it was, of a recipe the library changed since, is said, as recipe sync brings it up.
  // It only reads, so a load writes nothing (RA04). The views are walked each frame, but
  // a drop's files are read once for each view file it is in.
  void cook(VP::Cook &frame) override {
    std::erase_if(_checked, [&](const Checked &checked) {
      const VP::View *const view = frame.view(checked.view);
      return !view || view->file != checked.file;
    });
    const VP::View *const top = frame.view("");
    if (!top)
      return;
    check_drops(frame, "", *top);
    for (const VP::Child &child : top->children)
      if (const VP::View *const view = frame.view(child.name))
        check_drops(frame, child.name, *view);
  }

  // A view the recipes hold uses recipes as they are (V11), so it has no drops to check.
  void check_drops(VP::Cook &frame, std::string_view name, const VP::View &view) {
    if (view.file.empty() || VP::inside(view.file.parent_path(), _recipes))
      return;
    for (const VP::Node &node : view.nodes) {
      if (node.recipe.find(fingerprint_mark) == std::string::npos)
        continue;
      // Compared in place, so a frame that finds every drop checked allocates nothing.
      if (std::ranges::any_of(_checked, [&](const Checked &checked) {
            return checked.view == name && checked.file == view.file &&
                   checked.node == node.name && checked.recipe == node.recipe;
          }))
        continue;
      _checked.push_back({std::string(name), view.file, node.name, node.recipe});
      try {
        check_drop(frame, name, view, node.name);
      } catch (const std::runtime_error &failure) {
        frame.log(VP::Level::info,
                  std::format("node {}{} could not be compared with its recipe: {}",
                              node.name,
                              of_view(name),
                              failure.what()));
      }
    }
  }

  void check_drop(VP::Cook &frame,
                  std::string_view name,
                  const VP::View &view,
                  const std::string &root) const {
    VP::FilePort &files = frame.files();
    const auto [from, print] = origin(view, root);
    const std::string address = name.empty() ? "" : std::format("{}: ", name);
    if (!as_dropped(files, copy_in(files, view, view.file.parent_path(), root), print)) {
      frame.log(VP::Level::warn,
                std::format("node {}{} changed since it was dropped from {}{}{}: "
                            "{}recipe make {} makes it the view's own recipe",
                            root,
                            of_view(name),
                            from,
                            fingerprint_mark,
                            print,
                            address,
                            root));
      return;
    }
    const Found found = find(files, from);
    if (fingerprint(files, recipe(files, found)) != print)
      frame.log(VP::Level::info,
                std::format("node {}{} is behind recipe {}/{}, changed since the drop: "
                            "{}recipe sync {} brings it up",
                            root,
                            of_view(name),
                            found.group,
                            found.name,
                            address,
                            root));
    if (const std::string apart =
            kept_apart(files,
                       copy_in(files, view, view.file.parent_path(), root),
                       view.file.parent_path(),
                       top_of(found.group));
        !apart.empty())
      frame.log(VP::Level::info,
                std::format("node {}{} includes {}, which the view keeps otherwise than "
                            "recipe {}/{}",
                            root,
                            of_view(name),
                            apart,
                            found.group,
                            found.name));
  }

  static std::string of_view(std::string_view name) {
    return name.empty() ? std::string() : std::format(" of view {}", name);
  }

  // A group with none yet by its folder, as custom/ before a recipe is made, so the
  // terminal still offers it.
  void list(VP::Call &call) const {
    for (const std::string &group : groups(call.files())) {
      const std::vector<Found> recipes = recipes_in(call.files(), group);
      if (recipes.empty())
        call.reply(group + '/');
      for (const Found &recipe : recipes)
        call.reply(from_recipes(recipe.folder));
    }
  }

  // A path from the recipes' folder, as list names a recipe and make takes one.
  std::string from_recipes(const std::filesystem::path &path) const {
    return path.lexically_normal()
        .lexically_relative(_recipes.lexically_normal())
        .generic_string();
  }

  // Vulpen's first, then each other folder of the recipes' by name.
  std::vector<std::string> groups(VP::FilePort &files) const {
    std::vector<std::string> found{std::string(vulpen_group)};
    for (std::string group : folders(files, _recipes)) {
      group.pop_back();
      if (group != vulpen_group && !group.starts_with('.'))
        found.push_back(std::move(group));
    }
    return found;
  }

  // Vulpen's, a folder in a kind's folder of its library, but the shared code's, as the
  // contracts' folder holds only files; another group's, each of its folders that holds a
  // manifest, but its contracts' and its shared code's. A recipe of vulpen's that moved
  // leaves its old folder, with no manifest, where a run's state is in it: that one is
  // passed for the one of its name that holds a manifest, as the engine passes it.
  std::vector<Found> recipes_in(VP::FilePort &files, std::string_view group) const {
    std::vector<Found> found;
    const auto add = [&](const std::filesystem::path &in, std::string recipe) {
      recipe.pop_back();
      found.push_back({in / recipe, std::string(group), recipe});
    };
    if (group == vulpen_group) {
      for (const std::string &kind : folders(files, _library))
        for (std::string recipe : folders(files, _library / kind))
          if (!shared_code(kind, recipe.substr(0, recipe.size() - 1)))
            add(_library / kind.substr(0, kind.size() - 1), std::move(recipe));
      const auto whole = [&](const Found &recipe) {
        return listed_file(files, recipe.folder / VP::manifest_file);
      };
      const std::vector<Found> all = found;
      std::erase_if(found, [&](const Found &recipe) {
        return std::ranges::any_of(all, [&](const Found &other) {
          return other.name == recipe.name && other.folder != recipe.folder &&
                 whole(other) && !whole(recipe);
        });
      });
      return found;
    }
    const std::filesystem::path top = _recipes / group;
    for (std::string recipe : folders(files, top))
      if (recipe != std::format("{}/", VP::contracts_folder) &&
          recipe != std::format("{}/", VP::shared_folder) &&
          listed_file(files, top / recipe / VP::manifest_file))
        add(top, std::move(recipe));
    return found;
  }

  // Where a recipe is, by its name, or its group, a slash and its name, as list names
  // none twice but a person may copy one by hand into two groups, which then needs its
  // group named.
  Found find(VP::FilePort &files, std::string_view word) const {
    const std::size_t slash = word.find('/');
    const std::string_view name =
        slash == std::string_view::npos ? word : word.substr(slash + 1);
    std::vector<Found> found;
    for (const std::string &group : groups(files))
      if (slash == std::string_view::npos || group == word.substr(0, slash))
        for (Found &recipe : recipes_in(files, group))
          if (recipe.name == name)
            found.push_back(std::move(recipe));
    if (found.empty())
      throw std::runtime_error(std::format("no recipe {}; recipe list lists them", word));
    if (found.size() > 1)
      throw std::runtime_error(std::format("{} is a recipe of {} and of {}: {}/{} or "
                                           "{}/{} names one",
                                           name,
                                           found[0].group,
                                           found[1].group,
                                           found[0].group,
                                           name,
                                           found[1].group,
                                           name));
    return std::move(found.front());
  }

  // Whether a word names a recipe by its group, a slash and its name, rather than a
  // path, as a group is a folder of the recipes'.
  bool grouped(VP::FilePort &files, std::string_view word) const {
    const std::size_t slash = word.find('/');
    if (slash == std::string_view::npos || slash != word.rfind('/') ||
        !VP::is_name(word.substr(slash + 1)))
      return false;
    const std::vector<std::string> named = groups(files);
    return std::ranges::find(named, word.substr(0, slash)) != named.end();
  }

  // Where the contracts and the shared code a group's recipes include are: vulpen's
  // library, or the group's own top, as a view's.
  std::filesystem::path top_of(std::string_view group) const {
    return group == vulpen_group ? _library : _recipes / group;
  }

  // The folder of the view a command addresses, where its nodes' folders are (RV08). The
  // recipes and vulpen's apps use recipes as they are (V11), so a view of theirs is never
  // one.
  std::filesystem::path view_folder(VP::Call &call) const {
    const std::filesystem::path folder = call.view().file.parent_path();
    if (VP::inside(folder, _recipes))
      throw std::runtime_error(std::format(
          "{} is {}, which holds no nodes of yours; view new <name> starts a project to "
          "make them in",
          from_recipes(folder),
          VP::inside(folder, _library) || !VP::inside(folder, _library.parent_path())
              ? "a recipe"
              : "an app, vulpen's own"));
    return folder;
  }

  // A drop's name when the line gives none: the recipe's, as its word or its path ends,
  // numbered on while the view has a node or a folder of it, as camera2.
  static std::string
  free_node(VP::Call &call, const std::filesystem::path &view, std::string_view recipe) {
    const std::filesystem::path word(recipe);
    const std::string base =
        (word.filename().empty() ? word.parent_path() : word).filename().string();
    const VP::View &graph = call.view();
    for (std::size_t number = 1;; ++number) {
      std::string name = number == 1 ? base : std::format("{}{}", base, number);
      if (!graph.node(name) && !listed_as(call.files().list(view.string()), name))
        return name;
    }
  }

  // A recipe's name when the line gives none: the node's, its last name, numbered on
  // while a recipe other than the one it was dropped from has it, as that one it is saved
  // again. Vulpen's library is none of the person's, so a drop of it numbers on too.
  std::string free_recipe(VP::FilePort &files, const VP::Node &node) const {
    const std::string own = node.recipe.substr(0, node.recipe.find(fingerprint_mark));
    std::vector<std::string> taken;
    bool library = false;
    for (const std::string &group : groups(files))
      for (const Found &found : recipes_in(files, group)) {
        taken.push_back(found.name);
        library = library || (group == vulpen_group && found.name == own);
      }
    // What custom/ holds that is no recipe is a person's own, and contracts/ and shared/
    // hold what recipes share, so the name numbers past them too, names compared but for
    // case, as target_of compares them (F-198).
    for (std::string entry : files.list((_recipes / custom_group).string())) {
      if (entry.ends_with('/'))
        entry.pop_back();
      taken.push_back(std::move(entry));
    }
    for (const std::string_view kept : {VP::contracts_folder, VP::shared_folder})
      taken.emplace_back(kept);
    const std::string base(VP::short_name(node.name));
    for (std::size_t number = 1;; ++number) {
      std::string name = number == 1 ? base : std::format("{}{}", base, number);
      if ((name == own && !library) ||
          std::ranges::none_of(
              taken, [&](const std::string &held) { return same_name(held, name); }))
        return name;
    }
  }

  // A new node's name: free in the view, inside a node the view has when it holds a dot,
  // and naming a folder that is not there yet, since the node's folder is its own.
  static void
  check_new(VP::Call &call, const std::filesystem::path &view, std::string_view name) {
    if (!VP::is_path(name))
      throw std::runtime_error(std::format("{} is no node's name: names of letters, "
                                           "digits, _ and -, joined by dots",
                                           name));
    const VP::View &graph = call.view();
    if (VP::is_top(graph, name))
      throw std::runtime_error(std::format(
          "node {} is the project's top folder, which holds no recipe: name the drop "
          "otherwise",
          name));
    // In any case, as Windows and macOS read a folder Shared/ as shared/ (F-194).
    for (const std::string_view kept : {VP::contracts_folder, VP::shared_folder})
      if (same_name(name, kept))
        throw std::runtime_error(
            std::format("{}/ holds what the view's nodes share (RV05, RV09), so no node "
                        "is named {}",
                        kept,
                        name));
    if (graph.node(name))
      throw std::runtime_error(std::format("the view has a node {} already", name));
    if (std::ranges::find(graph.children, name, &VP::Child::name) != graph.children.end())
      throw std::runtime_error(std::format("the view hosts a view {} already", name));
    const std::size_t dot = name.rfind('.');
    if (dot != std::string_view::npos && !graph.node(name.substr(0, dot)))
      throw std::runtime_error(
          std::format("{} is inside {}, which is no node", name, name.substr(0, dot)));
    const std::filesystem::path folder = view / VP::path_of(name);
    // A folder or a file of the name but for case is one on Windows and macOS (F-194).
    if (const std::optional<std::string> as = listed_as(
            call.files().list(folder.parent_path().string()), folder.filename().string()))
      throw std::runtime_error(
          *as == folder.filename().string() + '/'
              ? std::format("{} is a folder already, and a new node's folder is its own",
                            folder.string())
              : std::format("{} would be one with {} on Windows and macOS, which read "
                            "names but for case, and a new node's folder is its own",
                            folder.string(),
                            (folder.parent_path() / *as).string()));
  }

  // A recipe as a drop copies it: its own node, named like its folder, and the nodes
  // inside it, with each recipe they use unfolded, as a view would run it (V11).
  Copy recipe(VP::FilePort &files, const Found &found) const {
    const std::string &recipe = found.name;
    const VP::View graph = files.manifest((found.folder / VP::manifest_file).string());
    if (!graph.node(recipe))
      throw std::runtime_error(
          std::format("recipe {} has no node {}: a recipe is one node "
                      "named like its folder, and the nodes inside it",
                      recipe,
                      recipe));
    for (const VP::Node &node : graph.nodes)
      if (!inner_name(recipe, node.name))
        throw std::runtime_error(std::format(
            "recipe {} holds node {}, which is not inside its node {}: a recipe is one "
            "node, and the nodes inside it",
            recipe,
            node.name,
            recipe));
    return copy_of(graph, recipe);
  }

  // A view's copy of a drop, each node with its folder in the view and the files that
  // folder holds now, as the manifest read anew lists them: a file line changes a folder
  // between the edits that list it again, so the view's own list may be behind.
  static Copy copy_in(VP::FilePort &files,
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

  // A file to save and its text.
  using Saves = std::vector<std::pair<std::filesystem::path, std::string>>;

  // Each node's files into the folder its name names in the view, saved whole (RA04),
  // and each contract and shared file they include that the view lacks, from the top
  // they came from, vulpen's library, a group's or a view's, with what those include in
  // turn (RV05, RV09), and a contract's twin in the other language where the top holds
  // one, so the shaders of a node whose C++ reads Camera.h find Camera.glsl too. One the
  // view has stays as it is. All of it is read before any is saved, so a file that
  // cannot be read leaves the view as it was (F-187).
  Saves planned(VP::FilePort &files,
                const Copy &copy,
                const std::filesystem::path &view,
                std::string_view root,
                const std::filesystem::path &top) const {
    Saves saves;
    std::vector<std::filesystem::path> included;
    for (const Inner &inner : copy.nodes)
      for (const std::string &file : inner.node.files) {
        std::string text = files.read((inner.node.folder / file).string());
        includes_of(text, {}, included);
        saves.emplace_back(view / VP::path_of(outer_name(root, inner.name)) / file,
                           std::move(text));
      }
    for (std::size_t next = 0; next < included.size(); ++next) {
      const std::filesystem::path file = included[next];
      take_twin(files, top, file, included);
      if (const std::optional<std::string> as =
              listed_as(files.list((view / file.parent_path()).string()),
                        file.filename().string())) {
        // The view's own but for case, which Windows and macOS would save over (F-194).
        if (*as != file.filename().string())
          throw std::runtime_error(std::format(
              "the recipe includes {}, which would be one with the view's {} on Windows "
              "and macOS, which read names but for case: name one of them apart",
              file.generic_string(),
              (file.parent_path() / *as).generic_string()));
        continue;
      }
      std::string text = files.read(included_from(files, top, file).string());
      includes_of(text, file.parent_path(), included);
      saves.emplace_back(view / file, std::move(text));
    }
    return saves;
  }

  static void write(VP::FilePort &files, const Saves &saves) {
    for (const auto &[file, text] : saves)
      files.save(file.string(), text);
  }

  // The contracts and shared code a copy includes that the view holds otherwise than the
  // top they come from, named for an answer: a drop and a sync keep the view's (V03), so
  // a recipe's change of them comes only by hand, and is said (F-189).
  std::string kept_apart(VP::FilePort &files,
                         const Copy &copy,
                         const std::filesystem::path &view,
                         const std::filesystem::path &top) const {
    std::vector<std::filesystem::path> included;
    for (const Inner &inner : copy.nodes)
      for (const std::string &file : inner.node.files)
        includes_of(files.read((inner.node.folder / file).string()), {}, included);
    std::string named;
    for (std::size_t next = 0; next < included.size(); ++next) {
      const std::filesystem::path file = included[next];
      take_twin(files, top, file, included);
      const std::filesystem::path from = included_from(files, top, file);
      if (!listed_file(files, from) || !listed_file(files, view / file))
        continue;
      const std::string theirs = files.read(from.string());
      includes_of(theirs, file.parent_path(), included);
      if (as_kept(files.read((view / file).string())) != as_kept(theirs))
        named.append(named.empty() ? "" : ", ").append(file.generic_string());
    }
    return named;
  }

  // An answer's word for what kept_apart names.
  static std::string apart_said(std::string_view named) {
    return named.empty()
               ? std::string()
               : std::format("; the view keeps its own {}, which differ from the "
                             "recipe's",
                             named);
  }

  // A contract's twin, the same contract in the other language, C++'s header for a GLSL
  // struct or the other way round (RV05); none for any other file.
  static std::filesystem::path twin_of(const std::filesystem::path &file) {
    if (*file.begin() != VP::contracts_folder)
      return {};
    const std::filesystem::path extension = file.extension();
    if (extension == cpp_contract)
      return std::filesystem::path(file).replace_extension(glsl_contract);
    if (extension == glsl_contract)
      return std::filesystem::path(file).replace_extension(cpp_contract);
    return {};
  }

  // A contract's twin among the files a copy includes, once, where the top or vulpen's
  // library holds it.
  void take_twin(VP::FilePort &files,
                 const std::filesystem::path &top,
                 const std::filesystem::path &file,
                 std::vector<std::filesystem::path> &included) const {
    const std::filesystem::path twin = twin_of(file);
    if (!twin.empty() && std::ranges::find(included, twin) == included.end() &&
        listed_file(files, included_from(files, top, twin)))
      included.push_back(twin);
  }

  // Where a contract or shared code a copy includes is read from: the top it came from,
  // or vulpen's library, whose contracts a group's recipe or a view may include too.
  std::filesystem::path included_from(VP::FilePort &files,
                                      const std::filesystem::path &top,
                                      const std::filesystem::path &file) const {
    const std::filesystem::path own = top / file;
    if (top != _library && listed_file(files, own))
      return own;
    return in_library(file);
  }

  // The recipe word a node of a copy is added or set with: the own node's, the recipe the
  // copy came from; a use's inside it, the recipe it uses by its fingerprint as copied,
  // so a drop of a component can be made a recipe again, and its uses checked and
  // synced, from the view alone (F-186); none for another. A use that records its print
  // already, as a view's node copied by its folder holds, keeps it, as the own node keeps
  // its recipe's: a print of its files as they are now would hide a change made inside
  // it since its drop, which a sync would then overwrite (F-365).
  static std::string recipe_word(VP::FilePort &files,
                                 const Copy &copy,
                                 const Inner &inner,
                                 std::string_view recipe) {
    if (inner.name.empty())
      return recipe.empty() ? std::string() : std::format(" recipe={}", recipe);
    const std::string_view used =
        std::string_view(inner.node.recipe)
            .substr(0, inner.node.recipe.find(fingerprint_mark));
    if (used.empty())
      return {};
    if (used.size() < inner.node.recipe.size())
      return std::format(" recipe={}", inner.node.recipe);
    return std::format(" recipe={}{}{}",
                       used,
                       fingerprint_mark,
                       fingerprint(files, copy_inside(copy, inner.name)));
  }

  // The edits that add a copy's nodes under root, each with its recipe word, and join the
  // connections between them.
  static std::vector<std::string> adds(VP::FilePort &files,
                                       const Copy &copy,
                                       std::string_view root,
                                       std::string_view recipe) {
    std::vector<std::string> lines;
    for (const Inner &inner : copy.nodes) {
      const std::string node = outer_name(root, inner.name);
      lines.push_back(std::format("node add {}{}{}",
                                  node,
                                  recipe_word(files, copy, inner, recipe),
                                  words_of(inner.node, inner.node.params, false)));
      std::ranges::move(set_lines(node, inner.node.params), std::back_inserter(lines));
    }
    for (const VP::Connection &connection : copy.connections)
      lines.push_back(connect_line(root, connection));
    return lines;
  }

  // What a drop copies, the recipe its own node names, the top its contracts and shared
  // code come from, and the words the answer names it by: a recipe by its name, its group
  // and its name, or its own folder, its node keeping the recipe and the fingerprint of
  // what it copied, so a sync can tell a copy left as it was from one someone made their
  // own; or a node of a view by its folder, as the nearest manifest at or above it names
  // it, with its words as the view gives them while vulpen hosts it, else as the manifest
  // does, and the recipe it names itself, if any.
  struct Source {
    Copy copy;
    std::string recipe;
    std::filesystem::path top;
    std::string named;
  };

  Source source_of(VP::Call &call, std::string_view word) const {
    VP::FilePort &files = call.files();
    if (word.find('/') == std::string_view::npos || grouped(files, word)) {
      const Found found = find(files, word);
      Copy copy = recipe(files, found);
      std::string print = fingerprint(files, copy);
      return {std::move(copy),
              std::format("{}{}{}", found.name, fingerprint_mark, print),
              top_of(found.group),
              std::format("{}/{}", found.group, found.name)};
    }
    std::filesystem::path folder =
        std::filesystem::path(call.resolved(word)).lexically_normal();
    if (folder.filename().empty())
      folder = folder.parent_path();
    std::filesystem::path at = folder;
    for (; !listed_file(files, at / VP::manifest_file); at = at.parent_path())
      if (at == at.parent_path())
        throw std::runtime_error(std::format(
            "{} is in no view: a drop copies a node's folder, or a recipe's", word));
    if (at == folder) {
      if (!VP::inside(folder, _recipes))
        throw std::runtime_error(std::format(
            "{} is a view's own folder: a drop copies a node's, or a recipe's", word));
      return source_of(call, folder.filename().string());
    }
    std::string node;
    for (const std::filesystem::path &part : folder.lexically_relative(at))
      node += (node.empty() ? "" : ".") + part.string();
    const std::filesystem::path manifest = at / VP::manifest_file;
    const VP::View read = files.manifest(manifest.string());
    const VP::View *const hosted = call.view(at.filename().string());
    const bool runs =
        hosted && hosted->file.lexically_normal() == manifest.lexically_normal();
    const VP::View &view = runs ? *hosted : read;
    const VP::Node *const own = view.node(node);
    // A folder not there is named whole, so a path counted from another folder than the
    // person meant shows where it led.
    if (!own)
      throw std::runtime_error(
          listed_folder(files, folder)
              ? std::format("{} is no node's folder: {} names no node {}",
                            word,
                            manifest.string(),
                            node)
              : std::format(
                    "{} is no node's folder: {} is not there", word, folder.string()));
    Source source{.copy = copy_of(view, node),
                  .recipe = own->recipe,
                  .top = at,
                  .named = shown(folder)};
    for (Inner &inner : source.copy.nodes) {
      inner.node.folder = at / VP::path_of(outer_name(node, inner.name));
      if (const VP::Node *const listed = read.node(inner.node.name))
        inner.node.files = listed->files;
    }
    return source;
  }

  // A copy of a recipe of the library, or of a view's node, as the node named and the
  // nodes inside it (V03). Its edits are known before a file is written, so one that
  // cannot be sent leaves the view as it was.
  void drop(VP::Call &call) const {
    VP::FilePort &files = call.files();
    const std::filesystem::path view = view_folder(call);
    const std::string name = call.arguments().size() > 1
                                 ? std::string(call.arguments()[1])
                                 : free_node(call, view, call.arguments()[0]);
    check_new(call, view, name);
    const Source source = source_of(call, call.arguments()[0]);
    const std::vector<std::string> lines = adds(files, source.copy, name, source.recipe);
    const std::string apart = kept_apart(files, source.copy, view, source.top);
    write(files, planned(files, source.copy, view, name, source.top));
    for (const std::string &line : lines)
      call.commands().send(line);
    call.reply(std::format(
        "copied {} into {}, as node {}{}{}",
        source.named,
        shown(view / VP::path_of(name)),
        name,
        source.recipe.empty() ? "" : std::format(" of recipe {}", source.recipe),
        apart_said(apart)));
  }

  // The files the copy holds that the recipe's version does not, gone, and the recipe's
  // written over the copy's, from the top its group keeps its contracts in, all read
  // before a file goes. Deepest first, so a folder left empty goes too.
  void rewrite(VP::FilePort &files,
               const Copy &mine,
               const Copy &fresh,
               const std::filesystem::path &view,
               std::string_view root,
               const std::filesystem::path &top) const {
    const Saves saves = planned(files, fresh, view, root, top);
    std::vector<const Inner *> old;
    for (const Inner &inner : mine.nodes)
      old.push_back(&inner);
    std::ranges::sort(old, std::greater{}, &Inner::name);
    for (const Inner *const inner : old) {
      const Inner *const now = fresh.find(inner->name);
      for (const std::string &file : inner->node.files)
        if (!now || std::ranges::find(now->node.files, file) == now->node.files.end())
          files.remove((inner->node.folder / file).string());
    }
    write(files, saves);
  }

  // The recipe a dropped node came from, and the fingerprint of what it copied.
  static std::pair<std::string, std::string> origin(const VP::View &view,
                                                    std::string_view root) {
    const VP::Node *const node = view.node(root);
    if (!node)
      throw std::runtime_error(std::format("no node is named {}", root));
    const std::size_t mark = node->recipe.find(fingerprint_mark);
    if (mark == std::string::npos)
      throw std::runtime_error(std::format(
          "node {} was not dropped: it names no recipe and fingerprint to sync with",
          root));
    return {node->recipe.substr(0, mark), node->recipe.substr(mark + 1)};
  }

  // A drop brought up to its recipe as it is now, while what it copied is as it was. Its
  // params keep the values the view set, and its connections to the rest of the view
  // stay; a param the recipe's code no longer reads goes, and the answer names it. A
  // change made inside the copy is the view's own, which a sync would lose, so it
  // refuses; a file a param of it names is its user's, and stays.
  void sync(VP::Call &call) const {
    const std::string root(call.arguments().front());
    const VP::View view = call.view();
    const auto [from, print] = origin(view, root);
    VP::FilePort &files = call.files();
    const std::filesystem::path folder = view_folder(call);
    const std::optional<Copy> kept =
        as_dropped(files, copy_in(files, view, folder, root), print);
    if (!kept)
      throw std::runtime_error(
          std::format("node {} changed since it was dropped from {}, and a sync would "
                      "lose that; drop {} beside it to take the recipe's, and make the "
                      "change there again",
                      root,
                      from,
                      from));
    const Copy &mine = *kept;
    const Found found = find(files, from);
    const Copy fresh = recipe(files, found);
    const std::string now = fingerprint(files, fresh);
    const std::filesystem::path top = top_of(found.group);
    const std::string apart = kept_apart(files, fresh, folder, top);
    if (now == print)
      return call.reply(std::format("node {} is as recipe {}/{} is{}",
                                    root,
                                    found.group,
                                    found.name,
                                    apart_said(apart)));
    check_outside(view, root, fresh, from);
    const std::vector<VP::Connection> joined = joined_outside(view, root);
    for (const VP::Connection &connection : joined)
      if (std::ranges::none_of(fresh.connections, [&](const VP::Connection &own) {
            return outer_name(root, own.name) == connection.name;
          }))
        throw std::runtime_error(std::format(
            "{} reads connection {}, which recipe {} no longer holds; drop it beside {} "
            "to take the new one",
            connection.to.front().text(),
            connection.name,
            from,
            root));
    const std::vector<std::string> lines =
        edits(files, root, mine, fresh, from + fingerprint_mark + now, joined);
    const std::string gone = let_go(files, root, mine, fresh);
    rewrite(files, mine, fresh, folder, root, top);
    for (const std::string &line : lines)
      call.commands().send(line);
    call.reply(std::format("synced node {} with recipe {}/{}: {} is now {}{}{}{}",
                           root,
                           found.group,
                           found.name,
                           print,
                           now,
                           gone.empty() ? "" : "; the recipe let go of ",
                           gone,
                           apart_said(apart)));
  }

  // The graph's side of a sync, as the edits a person would type: the copy's own
  // connections out, the nodes the library lost out, deepest first, the rest given the
  // library's words, the new ones in, and the library's connections back, each with the
  // readers outside the copy that were joined to it.
  static std::vector<std::string> edits(VP::FilePort &files,
                                        std::string_view root,
                                        const Copy &mine,
                                        const Copy &fresh,
                                        std::string_view recipe,
                                        const std::vector<VP::Connection> &joined) {
    std::vector<std::string> lines;
    for (const VP::Connection &connection : mine.connections)
      lines.push_back(std::format("disconnect {}", outer_name(root, connection.name)));
    std::vector<const Inner *> gone;
    for (const Inner &inner : mine.nodes)
      if (!fresh.find(inner.name))
        gone.push_back(&inner);
    std::ranges::sort(gone, std::greater{}, &Inner::name);
    for (const Inner *const inner : gone)
      lines.push_back(std::format("node remove keep {}", outer_name(root, inner->name)));
    for (const Inner &inner : fresh.nodes) {
      const Inner *const before = mine.find(inner.name);
      const std::string node = outer_name(root, inner.name);
      const std::vector<VP::Param> params =
          before ? kept_params(files, inner.node, before->node) : inner.node.params;
      std::string used = recipe_word(files, fresh, inner, recipe);
      if (used.empty() && before && !before->node.recipe.empty())
        used = " recipe="; // it holds its own code now, so the word it had goes
      lines.push_back(std::format("node {} {}{}{}",
                                  before ? "set" : "add",
                                  node,
                                  used,
                                  words_of(inner.node, params, before != nullptr)));
      std::ranges::move(set_lines(node, params), std::back_inserter(lines));
    }
    for (const VP::Connection &connection : fresh.connections) {
      std::string line = connect_line(root, connection);
      for (const VP::Connection &outside : joined)
        if (outside.name == outer_name(root, connection.name))
          for (const VP::Endpoint &to : outside.to)
            line += ' ' + to.reader_text();
      lines.push_back(std::move(line));
    }
    return lines;
  }

  // A drop turned around, so a node a person made by hand is dropped elsewhere as a
  // recipe (V02): a part holds one job's files and a component only uses recipes
  // (RV06), so a node with nodes inside it is made of the recipes they were dropped
  // from, and one inside it with code of its own is refused, naming the line that makes
  // it a recipe first. Everything is checked before a file is written, and the node
  // then names the recipe and the fingerprint of what it holds, as a drop of it would,
  // so recipe sync brings its later changes to the other drops of it. A name another
  // recipe has is refused, unless the node is a drop of that one: it is saved again
  // where it is, as a person makes a recipe they dropped their own. Vulpen's library is
  // never the person's own, so only a line naming its group saves over it.
  void make(VP::Call &call) const {
    const std::string root(call.arguments()[0]);
    VP::FilePort &files = call.files();
    const std::filesystem::path view = view_folder(call);
    const VP::View &graph = call.view();
    const VP::Node *const node = graph.node(root);
    if (!node)
      throw std::runtime_error(std::format("no node is named {}", root));
    if (VP::is_top(graph, root))
      throw std::runtime_error(std::format(
          "node {} is the view's top folder, which holds the view's own files: new n/ "
          "and rename its files into n/ make a node recipe make takes",
          root));
    const Copy copy = copy_in(files, graph, view, root);
    const bool part = copy.nodes.size() == 1;
    const std::string named = call.arguments().size() > 1
                                  ? std::string(call.arguments()[1])
                                  : free_recipe(files, *node);
    const Found target = target_of(files, named, part, *node);
    const bool again = listed_file(files, target.folder / VP::manifest_file);
    check_kind(files, target, part, root);
    const std::string above = again ? std::string() : comment_over(files, graph, root);
    // Read before the node set below, which replaces the view.
    std::string made = std::format("{} recipe {} of node {}{}, which is a drop of it now",
                                   again ? "saved" : "made",
                                   from_recipes(target.folder),
                                   root,
                                   part ? "" : ", using " + uses_named(graph, root));
    if (!again && above.empty())
      made += std::format("; a comment at the top of its {} says what it does, and it "
                          "has none yet",
                          VP::manifest_file);
    // A re-make takes the params as they stand, as it takes the code, which the change of
    // a defect alone may not have meant (V03).
    if (again && !node->params.empty())
      made += "; its params are the node's as they stand";
    made += left_beside(files, *node, target);
    if (part)
      make_part(files, copy, target, view);
    else
      make_component(files, graph, copy, target.folder, root, target.name);
    if (!above.empty()) {
      const std::string manifest = (target.folder / VP::manifest_file).string();
      files.save(manifest, above + files.read(manifest));
    }
    const std::string print = fingerprint(files, recipe(files, target));
    call.commands().send(std::format(
        "node set {} recipe={}{}{}", root, target.name, fingerprint_mark, print));
    call.reply(made);
  }

  // The comment a person wrote over a node in its view's manifest, whole lines, which
  // says what the recipe made of it does, as each of the library's says at its top; none
  // for a node no save wrote yet.
  static std::string
  comment_over(VP::FilePort &files, const VP::View &graph, std::string_view root) {
    if (!listed_file(files, graph.file))
      return {};
    const std::string text = files.read(graph.file.string());
    const std::string section = std::format("[node \"{}\"]", root);
    std::string above;
    for (std::size_t at = 0; at < text.size();) {
      const std::size_t end = std::min(text.find('\n', at), text.size());
      const std::string_view line = std::string_view(text).substr(at, end - at);
      if (line.starts_with(section))
        return above;
      if (line.starts_with('#'))
        above.append(line).append("\n");
      else
        above.clear();
      at = end + 1;
    }
    return {};
  }

  // What the answer adds where a drop of one of a person's recipes became another recipe:
  // the first stays as it was, and the line that saves the node over it.
  std::string
  left_beside(VP::FilePort &files, const VP::Node &node, const Found &target) const {
    const std::string own = node.recipe.substr(0, node.recipe.find(fingerprint_mark));
    if (own.empty() || own == target.name)
      return {};
    for (const std::string &group : groups(files))
      for (const Found &found : recipes_in(files, group))
        if (group != vulpen_group && found.name == own)
          return std::format("; {}, which it was dropped from, stays as it was: recipe "
                             "make {} {} saves a drop of it over it",
                             from_recipes(found.folder),
                             node.name,
                             own);
    return {};
  }

  // Where a recipe made goes: a name, in custom/; a group, a slash and a name, in that
  // group, vulpen's in its library's kind for what it is (RV06), as a path to that kind
  // from the recipes' folder does too, or to a folder of the library's for one job, as
  // postfx/, which holds both kinds. A name a recipe has already, wherever it is, only
  // for a drop of that recipe, which is saved again where it is.
  Found target_of(VP::FilePort &files,
                  std::string_view word,
                  bool part,
                  const VP::Node &node) const {
    std::string kind(part ? parts : components);
    const std::string library = std::format("{}/{}/", vulpen_group, library_folder);
    const bool in_kind = word.starts_with(library);
    for (const std::string &folder : folders(files, _library))
      if (const std::string job = folder.substr(0, folder.size() - 1);
          in_kind && !is_kind(job) && job != VP::contracts_folder &&
          word.substr(library.size()).starts_with(folder))
        kind = job;
    if (in_kind && !word.substr(library.size()).starts_with(kind + '/'))
      throw std::runtime_error(std::format("{} goes in {}{}/, as a {} (RV06)",
                                           word,
                                           library,
                                           kind,
                                           kind.substr(0, kind.size() - 1)));
    const std::string_view rest =
        in_kind ? word.substr(library.size() + kind.size() + 1) : word;
    const std::size_t slash = rest.find('/');
    const std::string group(in_kind              ? vulpen_group
                            : slash == rest.npos ? custom_group
                                                 : rest.substr(0, slash));
    const std::string name(in_kind || slash == rest.npos ? rest : rest.substr(slash + 1));
    if (!VP::is_name(group) || !VP::is_name(name))
      throw std::runtime_error(std::format(
          "{} is no recipe's name: letters, digits, _ and -, named for its job (RV07), "
          "which goes in custom/, or a group, a slash and such a name, as vulpen/<name> "
          "for vulpen's library",
          word));
    // Names compared but for case, as Windows and macOS read them, so a recipe made on
    // Linux is one a checkout there holds (F-194).
    for (const std::string_view kept : {VP::contracts_folder, VP::shared_folder})
      if (same_name(name, kept))
        throw std::runtime_error(std::format(
            "{}/ is where {} keeps what its recipes share (RV05, RV09)", kept, group));
    const std::vector<std::string> held_groups = groups(files);
    if (const std::optional<std::string> as = listed_as(held_groups, group);
        as && *as != group)
      throw std::runtime_error(std::format(
          "group {} would be one with group {} on Windows and macOS, which read names "
          "but for case: name it as {}, or otherwise",
          group,
          *as,
          *as));
    std::vector<Found> same;
    for (const std::string &other : held_groups)
      for (Found &found : recipes_in(files, other))
        if (found.name == name)
          same.push_back(std::move(found));
        else if (same_name(found.name, name))
          throw std::runtime_error(std::format(
              "recipe {} would be one with recipe {}/{} on Windows and macOS, which read "
              "names but for case: name it otherwise",
              name,
              found.group,
              found.name));
    // A name a recipe has is the one in the group a line names, never the first group's
    // found, as when vulpen's library gains a part named like a person's own recipe; a
    // line naming none takes the one group holding it, and of two neither (A02), and
    // never vulpen's library, which only a line naming it saves over (V03).
    if (!same.empty()) {
      const bool named_group = in_kind || slash != rest.npos;
      // Vulpen's library by the kind first, as a copy by hand may hold a name in both
      // (F-201); one of the other kind, which check_kind refuses, else.
      auto named = std::ranges::find_if(same, [&](const Found &found) {
        return found.group == group &&
               (group != vulpen_group || found.folder.parent_path().filename() == kind);
      });
      if (named == same.end())
        named = std::ranges::find(same, group, &Found::group);
      Found &held = named == same.end() ? same.front() : *named;
      const std::string holders = same.size() > 1
                                      ? std::format("{} and {}",
                                                    from_recipes(same[0].folder),
                                                    from_recipes(same[1].folder))
                                      : from_recipes(held.folder);
      if (node.recipe.substr(0, node.recipe.find(fingerprint_mark)) != name)
        throw std::runtime_error(std::format(
            "recipe {} is there already: recipe drop {}/{} <name> uses it, and "
            "a drop of it is made a recipe again where it is",
            from_recipes(held.folder),
            held.group,
            name));
      // Both holders named where two hold it, as the node may be a drop of either
      // (F-203), each by its folder, as two kinds of vulpen's library may (F-201).
      if (named_group && named == same.end())
        throw std::runtime_error(std::format(
            "{} is {}, not {}'s, and a recipe's name is one: recipe make {} {} saves it "
            "there again, and recipe make {} <name> makes a recipe of its own",
            name,
            holders,
            group,
            node.name,
            same.size() > 1 ? std::format("{} or {}",
                                          from_recipes(same[0].folder),
                                          from_recipes(same[1].folder))
                            : std::format("{}/{}", held.group, name),
            node.name));
      if (!named_group && same.size() > 1)
        throw std::runtime_error(std::format("{} is a recipe of {}: recipe make {} {} or "
                                             "{} names one",
                                             name,
                                             holders,
                                             node.name,
                                             from_recipes(same[0].folder),
                                             from_recipes(same[1].folder)));
      if (!named_group && held.group == vulpen_group)
        throw std::runtime_error(std::format(
            "recipe {} is vulpen's library's: recipe make {} {}/{} saves the node "
            "over it, and another name makes it a recipe of its own",
            name,
            node.name,
            vulpen_group,
            name));
      return std::move(held);
    }
    // A new recipe's folder is its own: one there already, holding no recipe, as a
    // person's notes in custom/docs/, keeps its files (A02).
    std::filesystem::path folder =
        group == vulpen_group ? _library / kind / name : _recipes / group / name;
    // Read from the folder above, as a file of the name lists nothing (F-199); an empty
    // folder of the name, as one a person made for it, is taken.
    std::vector<std::string> beside;
    bool empty_folder = false;
    for (std::string entry : files.list(folder.parent_path().string())) {
      if (entry == name + '/')
        empty_folder = files.list(folder.string()).empty();
      if (entry.ends_with('/'))
        entry.pop_back();
      beside.push_back(std::move(entry));
    }
    if (const std::optional<std::string> held = listed_as(beside, name);
        held && !empty_folder)
      throw std::runtime_error(
          std::format("{} is there already, holding no recipe, and a new recipe's "
                      "folder is its own: recipe make {} <name> names another",
                      from_recipes(folder.parent_path() / *held),
                      node.name));
    return {std::move(folder), group, name};
  }

  // What a recipe made again was made as, a part or not (RV06), and the count of the
  // nodes its manifest holds. Vulpen's library keeps each kind in a folder of its own
  // (F-196), which says it there, its manifest read or not; but one of the library's that
  // does not read is refused, as make could not count the nodes a part's save would cut
  // down (A02). Elsewhere, as in the library's postfx/, the manifest says it: a part is
  // its own node alone or holds a node naming no recipe, as files and stand-ins do, which
  // a count takes for a component (F-364), and a component's every inner node is a use.
  // Its own node is the one named as the recipe, wherever the manifest lists it, as the
  // engine finds it. Outside the library, one that no longer reads is mended as whatever
  // it is now.
  std::pair<bool, std::size_t> made_as(VP::FilePort &files,
                                       const Found &target,
                                       bool part,
                                       std::string_view root) const {
    const std::filesystem::path kind = target.folder.parent_path();
    const bool library = kind.parent_path() == _library;
    std::vector<VP::Node> nodes;
    try {
      nodes = files.as_written((target.folder / VP::manifest_file).string()).nodes;
    } catch (const std::exception &) {
      if (library && listed_file(files, target.folder / VP::manifest_file))
        throw std::runtime_error(std::format(
            "the manifest of recipe {} does not read, so recipe make cannot count the "
            "nodes a save would cut down: mend it where it is, or recipe make {} <name> "
            "makes a recipe of its own",
            from_recipes(target.folder),
            root));
    }
    bool was_part = part;
    if (library && is_kind(kind.filename().string()))
      was_part = kind.filename() == parts;
    else if (!nodes.empty())
      was_part =
          nodes.size() == 1 || std::ranges::any_of(nodes, [&](const VP::Node &node) {
            return node.name != target.name && node.recipe.empty();
          });
    return {was_part, nodes.size()};
  }

  // A recipe made again stays the kind it was made (RV06), as a part's folder holds files
  // a component would keep as its own; and make, saving a part's own node alone, refuses
  // a part holding nodes, which that would cut down.
  void check_kind(VP::FilePort &files,
                  const Found &target,
                  bool part,
                  std::string_view root) const {
    const auto [was_part, nodes] = made_as(files, target, part, root);
    if (was_part && nodes > 1)
      throw std::runtime_error(std::format(
          "recipe {} is a part holding nodes, which recipe make saves only as a part of "
          "one node: edit its files where they are, and recipe make {} <name> makes a "
          "recipe of its own",
          from_recipes(target.folder),
          root));
    if (was_part == part)
      return;
    throw std::runtime_error(std::format(
        "recipe {} is a {} and node {} a {} now, and a recipe stays the kind it was made "
        "(RV06): recipe make {} <name> makes a recipe of its own",
        from_recipes(target.folder),
        was_part ? "part" : "component",
        root,
        part ? "part" : "component",
        root));
  }

  // Where a contract or shared code goes in vulpen's library, as a drop finds it (RV05,
  // RV09); a group's go at its top, as a view's.
  std::filesystem::path in_library(const std::filesystem::path &file) const {
    return *file.begin() == VP::shared_folder ? _library / parts / file : _library / file;
  }

  // The node's files, and the contracts and shared code they include that neither the
  // recipe's group nor vulpen's library holds, which go to the group's; one either holds
  // otherwise is refused, as their other recipes read it (V11). A recipe made again
  // loses the files its node listed that the node no longer holds; what else its folder
  // holds, as a hidden file or an editor's backup, which no node lists, stays.
  void make_part(VP::FilePort &files,
                 const Copy &copy,
                 const Found &target,
                 const std::filesystem::path &view) const {
    const VP::Node &node = copy.nodes.front().node;
    std::vector<std::filesystem::path> included;
    for (const std::string &file : node.files)
      includes_of(files.read((node.folder / file).string()), {}, included);
    for (std::size_t next = 0; next < included.size(); ++next)
      includes_of(files.read((view / included[next]).string()),
                  included[next].parent_path(),
                  included);
    const std::filesystem::path top = top_of(target.group);
    std::vector<std::filesystem::path> brought;
    for (const std::filesystem::path &file : included) {
      bool held = false;
      for (const std::filesystem::path &there :
           {top == _library ? in_library(file) : top / file, in_library(file)})
        if (const std::optional<std::string> as = listed_as(
                files.list(there.parent_path().string()), there.filename().string())) {
          // One with a file the library holds but for case, which Windows and macOS
          // would save over (F-194).
          if (*as != there.filename().string())
            throw std::runtime_error(std::format(
                "{} would be one with {} on Windows and macOS, which read names but for "
                "case: include it as {}, or name it apart",
                shown(view / file),
                shown(there.parent_path() / *as),
                *as));
          if (code_in(files.read(there.string())) !=
              code_in(files.read((view / file).string())))
            throw std::runtime_error(
                std::format("{} differs from {}, which recipes include: name it apart",
                            shown(view / file),
                            shown(there)));
          held = true;
        }
      if (!held)
        brought.push_back(file);
    }
    // Saved before the files the node no longer holds go, so a save that fails leaves the
    // old recipe's files there (F-200). Those read from the folder rather than the old
    // recipe, which a re-make mends where it no longer reads.
    const bool again = listed_file(files, target.folder / VP::manifest_file);
    for (const std::string &file : node.files)
      files.save((target.folder / file).string(),
                 files.read((node.folder / file).string()));
    for (const std::filesystem::path &file : brought)
      files.save((top == _library ? in_library(file) : top / file).string(),
                 files.read((view / file).string()));
    if (again)
      for (const std::string &file : files.list(target.folder.string()))
        if (VP::is_node_file(file) &&
            std::ranges::find(node.files, file) == node.files.end())
          files.remove((target.folder / file).string());
    VP::Node own = node;
    own.name = target.name;
    own.recipe.clear();
    own.files.clear();
    own.where.clear();
    files.save(VP::View{.name = target.name, .nodes = {std::move(own)}},
               (target.folder / VP::manifest_file).string());
  }

  // The nodes a drop brought inside the node, each the one a drop named, and so in a
  // component a use of its recipe; a node inside one of them came with it.
  static std::vector<const VP::Node *> uses_of(const VP::View &graph,
                                               std::string_view root) {
    std::vector<const VP::Node *> uses;
    for (const VP::Node &node : graph.nodes)
      if (node.name != root && VP::within(node.name, root) &&
          node.recipe.find(fingerprint_mark) != std::string::npos &&
          std::ranges::none_of(uses, [&](const VP::Node *use) {
            return VP::within(node.name, use->name);
          }))
        uses.push_back(&node);
    return uses;
  }

  static std::string uses_named(const VP::View &graph, std::string_view root) {
    std::string named;
    for (const VP::Node *const use : uses_of(graph, root))
      named.append(named.empty() ? "" : ", ")
          .append(use->recipe.substr(0, use->recipe.find(fingerprint_mark)));
    return named;
  }

  // A use of each recipe a node inside was dropped from, with the params the view gives
  // it and the nodes inside it that differ from the recipe's, by their paths in it, and
  // the connections between them but those inside one use, which its recipe brings,
  // named bare where a reading takes them so, as the library's are and a use names them
  // (F-363).
  void make_component(VP::FilePort &files,
                      const VP::View &graph,
                      const Copy &copy,
                      const std::filesystem::path &folder,
                      std::string_view root,
                      std::string_view name) const {
    if (!copy.nodes.front().node.files.empty())
      throw std::runtime_error(std::format(
          "{} holds files of its own, and a component holds only the recipes it uses "
          "(RV06): move them into a node inside it",
          root));
    const std::vector<const VP::Node *> uses = uses_of(graph, root);
    for (const Inner &inner : copy.nodes) {
      const std::string full = outer_name(root, inner.name);
      if (!inner.name.empty() && std::ranges::none_of(uses, [&](const VP::Node *use) {
            return VP::within(full, use->name);
          }))
        throw std::runtime_error(std::format(
            "{} holds code of its own, and a component holds only the recipes it uses "
            "(RV06): recipe make {} <name> makes it one first",
            full,
            full));
    }
    VP::View made{.name = std::string(name),
                  .nodes = {VP::Node{.name = std::string(name),
                                     .log = copy.nodes.front().node.log}}};
    for (const VP::Node *const use : uses) {
      const std::string from = use->recipe.substr(0, use->recipe.find(fingerprint_mark));
      if (const std::optional<std::string> through = reaching(files, from, name))
        throw std::runtime_error(std::format(
            "{} is a drop of {}{}, and a recipe that uses itself never loads (RV06): "
            "recipe make {} <name> makes a recipe of its own",
            use->name,
            from,
            through->empty() ? "" : std::format(", which uses {}", *through),
            root));
      if (fingerprint(files,
                      copy_in(files, graph, graph.file.parent_path(), use->name)) !=
          use->recipe.substr(use->recipe.find(fingerprint_mark) + 1))
        throw std::runtime_error(std::format(
            "{} changed since it was dropped from {}, and a component uses {} as the "
            "library has it: recipe make {} <name> makes the change a recipe of its own",
            use->name,
            from,
            from,
            use->name));
      const std::string log = recipe(files, find(files, from)).nodes.front().node.log;
      made.nodes.push_back({.name = outer_name(name, *inner_name(root, use->name)),
                            .recipe = from,
                            .params = changed_params(files, graph, *use, from),
                            .log = use->log == log ? std::string() : use->log});
    }
    // A connection named inside a use came with the use's recipe. One named as the use
    // itself came with it only where its ends all lie in that use: connect names a wire
    // after its writer's port, which may be a use's name too, and one between two uses
    // is the component's own, to keep.
    const auto brought = [&](const VP::Connection &connection, const VP::Node *use) {
      const std::string full = outer_name(root, connection.name);
      if (full != use->name)
        return VP::within(full, use->name);
      const auto inside = [&](const VP::Endpoint &end) {
        return VP::within(outer_name(root, end.node), use->name);
      };
      return inside(connection.from) && std::ranges::all_of(connection.to, inside);
    };
    for (VP::Connection connection : copy.connections) {
      if (std::ranges::any_of(
              uses, [&](const VP::Node *use) { return brought(connection, use); }))
        continue;
      // A name the recipe's reading would take for its own, empty as the node's or
      // with the recipe's name in front, keeps that name in front, which a reading
      // strips again; any other is written bare.
      if (connection.name.empty() || VP::within(connection.name, name))
        connection.name = outer_name(name, connection.name);
      connection.from.node = outer_name(name, connection.from.node);
      for (VP::Endpoint &to : connection.to)
        to.node = outer_name(name, to.node);
      made.connections.push_back(std::move(connection));
    }
    files.save(made, (folder / VP::manifest_file).string());
  }

  // Whether the recipe a use names is the one made, as empty, or uses it at any depth, as
  // the made one's name, read as the engine unfolds each use, naming its recipe on the
  // use's own node: saved so, the recipe made would use itself and never load (F-195).
  std::optional<std::string>
  reaching(VP::FilePort &files, std::string_view from, std::string_view made) const {
    if (from == made)
      return std::string();
    const VP::View graph =
        files.manifest((find(files, from).folder / VP::manifest_file).string());
    if (std::ranges::any_of(graph.nodes, [&](const VP::Node &node) {
          return std::string_view(node.recipe)
                     .substr(0, node.recipe.find(fingerprint_mark)) == made;
        }))
      return std::string(made);
    return std::nullopt;
  }

  // The params a use gives its recipe: each the view sets on the use, or on a node
  // inside it, that the recipe's own node there lacks or sets otherwise, a node inside
  // by its path in the use.
  std::vector<VP::Param> changed_params(VP::FilePort &files,
                                        const VP::View &graph,
                                        const VP::Node &use,
                                        const std::string &from) const {
    const Copy fresh = recipe(files, find(files, from));
    std::vector<VP::Param> params;
    for (const VP::Node &node : graph.nodes) {
      const std::optional<std::string> inner = inner_name(use.name, node.name);
      if (!inner)
        continue;
      const Inner *const theirs = fresh.find(*inner);
      for (const VP::Param &param : node.params)
        if (const VP::Param *const set = theirs ? theirs->node.param(param.key) : nullptr;
            !set || set->value != param.value)
          params.push_back(
              {inner->empty() ? param.key : *inner + '.' + param.key, param.value});
    }
    return params;
  }

  std::filesystem::path _library; // vulpen's
  std::filesystem::path _recipes; // the recipes' folder, which holds each group's
  VP::Command _list;
  VP::Command _drop;
  VP::Command _sync;
  VP::Command _make;
  // A drop compared with its recipe, by the view it is in, that view's file, its node and
  // the recipe and fingerprint it names, so a view loaded again, or a drop synced or
  // made, is compared anew.
  struct Checked {
    std::string view;
    std::filesystem::path file;
    std::string node;
    std::string recipe;
  };
  std::vector<Checked> _checked;
};

} // namespace

VP_OPERATOR(Library);
