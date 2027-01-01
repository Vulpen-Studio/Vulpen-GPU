#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Ini.h"
#include "shared/Paths.h"
#include "shared/Words.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "Neither is there salvation in any other: for there is none other name under heaven
// given among men, whereby we must be saved." Acts 4:12

constexpr std::string_view manifest = VP::manifest_file;
// How often an export that runs apart is asked whether it ended: about once a second at
// 60 frames a second, as it takes a minute.
constexpr std::uint64_t export_checks_every = 60;
// How long one is waited for, in those checks: half an hour, past any build of a view, so
// a script that died without a word frees the next export, saying so (A02).
constexpr std::uint64_t export_checks_most = 30 * 60;
// The folder, in the system's temporary one, where each export writes how it ended, a
// file of its own, which a cook lists and reads. The script makes it as it writes there,
// and it stays for the next export.
constexpr std::string_view export_results = "vulpen-exports";
// The editors' line that closes the files of a folder, but those with changes.
constexpr std::string_view close_files = "close all";
// What a project beside this repository is listed and loaded by, before its name.
constexpr std::string_view beside_from = "../";

// A node's name, so a project's name also addresses its view, as `name: ls`, and runs
// it, as ./run.sh --name.
void check_name(std::string_view name) {
  if (!VP::is_name(name))
    throw std::runtime_error(std::format(
        "{} is no project's name, which is letters, digits, _ and -; a path to a folder "
        "holds a /",
        name));
}

// A line addresses a hosted view by its name, so no two share one, and one hosted already
// is named, as its tab names it.
void check_free(VP::Call &call, std::string_view name) {
  if (const VP::View *const hosted = call.view(name))
    throw std::runtime_error(std::format(
        "a view named {} is hosted already, from {}", name, hosted->file.string()));
}

// Two paths whose letters differ in case at most, as a name typed small for a folder
// written large.
bool alike(const std::filesystem::path &one, const std::filesystem::path &other) {
  return std::ranges::equal(one.string(), other.string(), [](char left, char right) {
    return std::tolower(static_cast<unsigned char>(left)) ==
           std::tolower(static_cast<unsigned char>(right));
  });
}

// A view takes its folder's name, as the build names its module, or its repository's,
// and the engine hosts a view by a name only, so a folder named otherwise is refused
// here, not by the lines that would follow an answer that it was hosted (A02).
void check_hostable(std::string_view name) {
  if (!VP::is_name(name))
    throw std::runtime_error(std::format(
        "{} cannot be hosted: a view takes its folder's name, and a name holds letters, "
        "digits, _ and -",
        name));
}

// The name the view a command addresses is hosted by beside this one. The start view
// cannot go, and a view a project hosts goes with that project.
std::string hosted_name(VP::Call &call) {
  const VP::View &view = call.view();
  const VP::View &top = *call.view("");
  if (view.file == top.file)
    throw std::runtime_error(std::format(
        "{} is the view vulpen started with, which runs until the end; this works on a "
        "view it hosts",
        view.file.string()));
  for (const VP::Child &child : top.children)
    if (child.file.lexically_normal() == view.file.lexically_normal())
      return child.name;
  throw std::runtime_error(std::format(
      "{} is hosted by a project, whose folder holds it, so it goes with that project",
      view.file.string()));
}

// The projects: views of their own in one folder (V03), or in a folder there that groups
// some and is no view itself, as triangles/ groups the triangle's variants, which the
// commands here list, make, host, copy and rename, by a project's name or by a folder's
// path; each view they host becomes the current one. view load also takes a project in a
// repository of its own beside this one, as ../Generations, wherever the line counts
// from.
class Projects final : public VP::Operator {
  void bind(VP::Bind &node) override {
    // From the part's own folder (RP02), so a person who works elsewhere changes one
    // param.
    _folder = (std::filesystem::path(node.folder()) / node.param<std::string>("folder"))
                  .lexically_normal();
    _apps = (std::filesystem::path(node.folder()) / node.param<std::string>("apps"))
                .lexically_normal();
    _beside = (std::filesystem::path(node.folder()) / node.param<std::string>("beside"))
                  .lexically_normal();
    _exporter =
        (std::filesystem::path(node.folder()) / node.param<std::string>("exporter"))
            .lexically_normal();
    _new = node.command("view new [<project>]",
                        "hosts a new, empty view, a project's by name or a folder's by "
                        "path from the folder the prompt shows, with none project1 on, "
                        "the first free, and saves its view.vlp");
    _load =
        node.command("view load <project>",
                     "hosts the view of a project by name, or of a folder by path "
                     "from the folder the prompt shows, or of the one folder in it "
                     "holding a view, as a repository's, named for the repository; "
                     "../<name> finds a repository beside vulpen's own from any folder; "
                     "an app's name, as ide, hosts the app beside the projects again");
    _save_as = node.command("view save as [<name>]",
                            "copies the view, its edits too, into a new project, with no "
                            "name the view's numbered on, as wave2, and works on the "
                            "copy; the view's own files stay as last saved");
    _rename = node.command("view rename <name>",
                           "saves the view, renames its folder where it is, and hosts it "
                           "under the new name");
    _remove =
        node.command("view remove <project>",
                     "closes a project, if it is hosted, and deletes its folder "
                     "with all it holds, as node remove does a node's, by its name "
                     "or by its folder's path from the folder the prompt shows; "
                     "one that runs warns once, and the same line again removes it");
    _list = node.command("view list projects",
                         "lists the projects, by their folders from the projects' "
                         "folder, whose names view load takes, then those in "
                         "repositories beside vulpen's own, as ../<name>");
    _export =
        node.command("view export <folder>",
                     "saves the view, writes it into a folder with the slice of "
                     "vulpen that builds it alone, as its own program, and builds it "
                     "there, laying out in run/ what its players get; the folder is "
                     "new, empty or an export of this view");
  }

  // An export runs apart, so a frame never waits a minute for its build; it says how it
  // ended in its result file, which this reads about once a second, and the log shows.
  void cook(VP::Cook &frame) override {
    if (_result.empty() || ++_frames % export_checks_every != 0)
      return;
    const std::filesystem::path folder = _result.parent_path();
    const std::vector<std::string> results = frame.files().list(folder.string());
    if (std::ranges::find(results, _result.filename().string()) == results.end()) {
      if (_frames / export_checks_every >= export_checks_most) {
        std::cerr << std::format(
                         "view export: export.cmake said nothing for half an hour, "
                         "so the export to {} is taken as failed; see its build.log",
                         _exporting)
                  << '\n';
        _result.clear();
      }
      return;
    }
    std::string said = frame.files().read(_result.string());
    said.erase(said.find_last_not_of("\r\n") + 1); // CMake ends it with \r\n on Windows
    (said.starts_with("refused") ? std::cerr : std::cout)
        << "view export: " << said << '\n';
    frame.files().remove(_result.string());
    _result.clear();
  }

  void command(VP::Call &call) override {
    const std::string_view word =
        call.arguments().empty() ? "" : call.arguments().front();
    if (call.is(_load) && VP::is_name(word) && found(call, word).empty() &&
        holds_view(call, _apps / word))
      host_app(call, _apps / word);
    else if (call.is(_new)) {
      const std::filesystem::path folder =
          word.empty() ? _folder / free_project(call, "project", 1)
                       : folder_of(call, word);
      host(call, folder, folder.filename().string(), true);
    } else if (call.is(_load)) {
      const auto [folder, name] = loaded(call, word);
      host(call, folder, name, false);
    } else if (call.is(_save_as))
      save_as(call);
    else if (call.is(_rename))
      rename(call);
    else if (call.is(_remove))
      remove(call);
    else if (call.is(_list))
      list(call);
    else if (call.is(_export))
      export_view(call);
  }

  // Saved first, so the export holds the edits, as view rename saves; then the build's
  // own export script runs apart, with cmake from the PATH, as a person builds the
  // export, and builds it, as a machine that runs vulpen builds. The script alone writes
  // a folder to build elsewhere, as CI does.
  void export_view(VP::Call &call) {
    if (!_result.empty())
      throw std::runtime_error(
          std::format("an export runs already, to {}: one at a time", _exporting));
    const std::string hosted = hosted_name(call);
    check_project(call, hosted);
    const std::filesystem::path folder = call.view().file.parent_path();
    // A name alone counts from where the line was typed, as ./name does, which the line
    // hands on resolved: so the checks below and the script read one folder.
    const std::string to = call.resolved(call.arguments().front());
    check_export_to(call, folder, to);
    const std::filesystem::path results =
        std::filesystem::temp_directory_path() / export_results;
    // Named by when it starts too, so the result an export left unread, as one a restart
    // or an ending left running, is never taken for this one's.
    const std::filesystem::path result =
        results /
        std::format("{:x}-{:x}.txt",
                    std::hash<std::string>{}(to),
                    std::chrono::system_clock::now().time_since_epoch().count());
    call.commands().send(std::format("{}: view save", hosted));
    const std::vector<std::string> arguments{"-DVIEW=" + folder.string(),
                                             "-DTO=" + to,
                                             "-DBUILD=ON",
                                             "-DRESULT=" + result.string(),
                                             "-P",
                                             _exporter.string()};
    call.processes().start("cmake", arguments);
    _result = result;
    _exporting = to;
    _frames = 0;
    call.reply(std::format("saved {} and exporting it to {}, then building it there; a "
                           "line says when it ends",
                           hosted,
                           to));
    // What view show puts in the window's place is the session's, which no view save
    // keeps and no export carries: a view that draws into no window itself builds a
    // program that opens none (V07), which the export alone would not say.
    if (!VP::draws_into_window(call.unfolded()))
      call.reply(std::format(
          "{} draws into no window, so its program opens none and shows nothing: view "
          "show is the session's alone, which an export does not carry; a draw that no "
          "connection takes shows its picture there, as triangle-compute's screen does",
          hosted));
  }

  // What export.cmake refuses, refused here too, so the line's answer names it at once
  // (RV10) rather than a later line of the log; the script keeps its own checks, as a
  // person may run it alone. And a folder in vulpen's own tree, where its build would
  // read an engine copy as files of the tree.
  void check_export_to(VP::Call &call,
                       const std::filesystem::path &view,
                       const std::filesystem::path &to) const {
    const std::filesystem::path tree =
        _exporter.parent_path().parent_path().parent_path().parent_path();
    for (const auto &[inside, what] :
         {std::pair{view, "the view it exports"}, std::pair{tree, "vulpen's own tree"}})
      if (VP::inside(to, inside))
        throw std::runtime_error(std::format(
            "{} is inside {}; an export goes to a folder of its own", to.string(), what));
    const std::vector<std::string> held = call.files().list(to.string());
    if (held.empty())
      return;
    if (std::ranges::find(held, "export.txt") == held.end())
      throw std::runtime_error(std::format(
          "{} holds files and is no export, so view export leaves it", to.string()));
    const std::string marked = call.files().read((to / "export.txt").string());
    if (!marked.starts_with(std::format("view {}\n", view.filename().string())))
      throw std::runtime_error(std::format(
          "{} is an export of another view, so view export leaves it", to.string()));
  }

  // A <project> comes resolved when it is a path, and as typed when it names one, which
  // a new project takes in the projects' folder; a path to a project's view.vlp names its
  // folder, as ./run.sh takes either.
  std::filesystem::path folder_of(VP::Call &call, std::string_view word) const {
    const std::filesystem::path path(word);
    if (path.is_relative()) {
      check_name(word);
      const std::filesystem::path there = found(call, word);
      return there.empty() ? _folder / path : there;
    }
    return path.filename().empty() || path.filename() == manifest ? path.parent_path()
                                                                  : path;
  }

  // The folder load hosts the view of: the one named, or, where it holds no view, the one
  // folder in it that does, as a repository of its own holds its project in a folder
  // named for it, so a path to the repository loads the project too. Two or more such
  // folders name no view alone.
  static std::filesystem::path view_in(VP::Call &call,
                                       const std::filesystem::path &folder) {
    if (holds_view(call, folder))
      return folder;
    std::vector<std::string> inside;
    std::string named;
    for (const std::string &entry : call.files().list(folder.string()))
      if (entry.ends_with('/') && holds_view(call, folder / entry)) {
        inside.push_back(entry.substr(0, entry.size() - 1));
        named.append(named.empty() ? "" : ", ").append(inside.back());
      }
    if (inside.size() > 1)
      throw std::runtime_error(std::format(
          "{} holds no {}, and {} folders in it do: {}; view load takes the path of one",
          folder.string(),
          manifest,
          inside.size(),
          named));
    return inside.empty() ? folder : folder / inside.front();
  }

  // The folder view load hosts and the name it hosts it by. The folder: as view_in finds
  // it, or, where that holds no view, the project named as view list projects lists it,
  // from the projects' folder, as triangles/triangle-shaders, which the line took for a
  // path, as it takes every word holding a /: the listed name the line would have
  // resolved to that path, so a path that only ends in one, as nope/triangle-shaders, is
  // still refused; and one beside this repository so too, as ../Generations. The name: a
  // listed project's folder's, as view list names it, so one name finds it however it was
  // loaded; one found in a repository elsewhere takes the repository's, as the line named
  // it, Generations for Generations/src, unless that is no name. The build still names it
  // by its own folder.
  std::pair<std::filesystem::path, std::string> loaded(VP::Call &call,
                                                       std::string_view word) const {
    std::filesystem::path named = folder_of(call, word);
    if (std::filesystem::path(word).is_absolute() &&
        !holds_view(call, view_in(call, named)))
      named = found_beside(call, named).value_or(named);
    const std::filesystem::path folder = view_in(call, named);
    for (const std::string &project : projects(call)) {
      const std::filesystem::path listed = _folder / project;
      const bool typed =
          !holds_view(call, folder) &&
          std::filesystem::path(call.resolved(project)).lexically_normal() ==
              folder.lexically_normal();
      if (typed || listed.lexically_normal() == folder.lexically_normal())
        return {listed, listed.filename().string()};
    }
    const std::string repository = named.filename().string();
    return {folder,
            folder != named && VP::is_name(repository) ? repository
                                                       : folder.filename().string()};
  }

  // The folder beside this repository a path holding no view was typed for: the one whose
  // listed name the line would have resolved to that path, its case ignored where no name
  // is that very one; none where none is.
  std::optional<std::filesystem::path>
  found_beside(VP::Call &call, const std::filesystem::path &typed) const {
    std::optional<std::filesystem::path> near;
    for (const std::string &name : beside(call)) {
      const std::filesystem::path there =
          std::filesystem::path(call.resolved(name)).lexically_normal();
      const std::filesystem::path folder = _beside / name.substr(beside_from.size());
      if (there == typed.lexically_normal())
        return folder;
      if (!near && alike(there, typed.lexically_normal()))
        near = folder;
    }
    return near;
  }

  // The projects in repositories beside this one, each as view load takes it: ../ and the
  // repository's folder, or, where several folders in it hold a view, each of those. A
  // folder that cannot be read, as a system's own beside a checkout at the top of a disk,
  // holds none.
  std::vector<std::string> beside(VP::Call &call) const {
    std::vector<std::string> listed;
    std::error_code unread;
    const auto holds = [&](const std::filesystem::path &folder) {
      return std::filesystem::exists(folder / manifest, unread);
    };
    for (const std::string &repository : folders_in(call, _beside)) {
      const std::filesystem::path folder = _beside / repository;
      const std::string name = std::string(beside_from).append(repository);
      if (holds(folder)) {
        listed.push_back(name);
        continue;
      }
      std::vector<std::string> inside = folders_in(call, folder);
      std::erase_if(inside,
                    [&](const std::string &each) { return !holds(folder / each); });
      if (inside.size() == 1)
        listed.push_back(name);
      else
        for (const std::string &each : inside)
          listed.push_back(std::format("{}/{}", name, each));
    }
    return listed;
  }

  // The names of a folder's folders, but the hidden ones; none of one that cannot be
  // read.
  static std::vector<std::string> folders_in(VP::Call &call,
                                             const std::filesystem::path &folder) {
    std::vector<std::string> folders;
    try {
      for (const std::string &entry : call.files().list(folder.string()))
        if (entry.ends_with('/') && !entry.starts_with('.'))
          folders.push_back(entry.substr(0, entry.size() - 1));
    } catch (const std::runtime_error &) {
      folders.clear();
    }
    return folders;
  }

  // A row a project, then one each beside this repository; with none, a row saying so, as
  // an answer of no row reads as a refusal (RV10).
  void list(VP::Call &call) const {
    std::vector<std::string> listed = projects(call);
    for (std::string &name : beside(call))
      listed.push_back(std::move(name));
    for (const std::string &project : listed)
      call.reply(project);
    if (listed.empty())
      call.reply(std::format("{} holds no project; view new makes one",
                             _folder.lexically_normal().generic_string()));
  }

  // The projects, each by its folder from the projects' folder: one there holding a view,
  // or one in a folder there that groups some and is no view itself.
  std::vector<std::string> projects(VP::Call &call) const {
    std::vector<std::string> listed;
    for (const std::string &entry : call.files().list(_folder.string()))
      if (entry.ends_with('/') && holds_view(call, _folder / entry))
        listed.push_back(entry.substr(0, entry.size() - 1));
      else if (entry.ends_with('/'))
        for (const std::string &inside : call.files().list((_folder / entry).string()))
          if (inside.ends_with('/') && holds_view(call, _folder / entry / inside))
            listed.push_back(entry + inside.substr(0, inside.size() - 1));
    return listed;
  }

  // The folder of the project of that name; none where no folder of that name holds a
  // view.
  std::filesystem::path found(VP::Call &call, std::string_view name) const {
    for (const std::string &project : projects(call))
      if (std::filesystem::path(project).filename() == name)
        return _folder / project;
    return {};
  }

  // A path as every answer names it, from where vulpen started.
  static std::string shown(const std::filesystem::path &path) {
    return VP::named_from(path, std::filesystem::current_path()).generic_string();
  }

  // The name a view of that file is hosted by: the one the line would give it, or that of
  // any view hosted beside the projects, as a load by a repository's path names a view
  // otherwise than a load by its own folder's; empty where none is. A file is the same as
  // the engine finds it, so a path typed in other case finds it where the system ignores
  // case, as Windows does.
  static std::string
  hosted_as(VP::Call &call, const std::filesystem::path &file, const std::string &name) {
    // A path that cannot be read so stays as written, so two unread never match.
    const auto same = [](const std::filesystem::path &path) {
      std::error_code unread;
      std::filesystem::path read = std::filesystem::weakly_canonical(path, unread);
      return unread || read.empty() ? path.lexically_normal() : read;
    };
    const std::filesystem::path wanted = same(file);
    const auto from_file = [&](const std::string &hosted) {
      const VP::View *const view = call.view(hosted);
      return view && same(view->file) == wanted;
    };
    if (from_file(name))
      return name;
    for (const VP::Child &child : call.view("")->children)
      if (from_file(child.name))
        return child.name;
    return {};
  }

  static bool holds_view(VP::Call &call, const std::filesystem::path &folder) {
    const std::vector<std::string> names = call.files().list(folder.string());
    return std::ranges::find(names, manifest) != names.end();
  }

  // An app, as the ide, hosted beside the projects as vulpen hosts it at the start, after
  // a view close took it. The current view stays: an app's view is a window to work in,
  // not one to work on.
  static void host_app(VP::Call &call, const std::filesystem::path &folder) {
    const std::string name = folder.filename().string();
    if (call.view("")->file.lexically_normal() == (folder / manifest).lexically_normal())
      throw std::runtime_error(
          std::format("{} is the view vulpen started with, which runs already", name));
    check_free(call, name);
    call.commands().send(
        std::format(": view add {} {}", name, VP::quoted((folder / manifest).string())));
    call.reply(std::format("loaded the app {} beside the projects", name));
  }

  // An app's folder is the library's to keep, as the build and ./run.sh name it, and its
  // nodes use recipes as they are, which no project's may; so only a project is renamed
  // or copied into one.
  void check_project(VP::Call &call, std::string_view hosted) const {
    if (VP::inside(call.view().file, _apps))
      throw std::runtime_error(std::format(
          "{} is an app beside the library, not a project, so its folder stays as it is; "
          "recipe drop copies a recipe into a project",
          hosted));
  }

  // The build holds one view of each name, so a new project's name is one no project has,
  // in a group or not.
  // A project's name when the line gives none: the stem numbered on from the first, the
  // first no hosted view, project or folder in the projects' folder has, as project1 or
  // wave2.
  std::string
  free_project(VP::Call &call, std::string_view base, std::size_t first) const {
    const std::vector<std::string> listed = call.files().list(_folder.string());
    for (std::size_t number = first;; ++number) {
      std::string name = std::format("{}{}", base, number);
      if (!call.view(name) && found(call, name).empty() &&
          std::ranges::find(listed, name + '/') == listed.end())
        return name;
    }
  }

  void check_unused(VP::Call &call, std::string_view name) const {
    if (const std::filesystem::path there = found(call, name); !there.empty())
      throw std::runtime_error(std::format("{} holds a project named {} already, and the "
                                           "build holds one view of each name",
                                           there.string(),
                                           name));
  }

  // A folder elsewhere named like a project would run on the code the build made for that
  // project, as the build holds one view of each name.
  void check_named(VP::Call &call, const std::filesystem::path &folder) const {
    if (const std::filesystem::path there = found(call, folder.filename().string());
        !there.empty() && there.lexically_normal() != folder.lexically_normal())
      throw std::runtime_error(
          std::format("{} is named like the project in {}, and the build holds one view "
                      "of each name, "
                      "so it would run that project's code: rename its folder to load it",
                      folder.string(),
                      there.string()));
  }

  void host(VP::Call &call,
            const std::filesystem::path &folder,
            const std::string &name,
            bool fresh) const {
    // As a press on its tab does: the view is the folder's, hosted already, by whichever
    // name it took, so no folder runs as two views.
    if (const std::string hosted = fresh ? "" : hosted_as(call, folder / manifest, name);
        !hosted.empty()) {
      call.commands().send(std::format("view switch {}", hosted));
      return call.reply(std::format("{} is loaded already; lines go to it now", hosted));
    }
    check_hostable(name);
    check_free(call, name);
    const bool exists = holds_view(call, folder);
    if (fresh && exists)
      throw std::runtime_error(
          std::format("{} holds a view already; view load hosts it", folder.string()));
    if (fresh)
      check_unused(call, name);
    if (!fresh && !exists)
      throw std::runtime_error(std::format(
          "{} holds no {}; view new starts a view there", folder.string(), manifest));
    if (!fresh)
      check_named(call, folder);
    call.commands().send(
        std::format(": view add {} {}", name, VP::quoted((folder / manifest).string())));
    if (fresh)
      call.commands().send(std::format("{}: view save", name));
    call.commands().send(std::format("view switch {}", name));
    // A new project in another's folder is that project's files too, which a path from
    // the folder the prompt shows makes unasked: said, with the line that makes one
    // apart.
    const std::filesystem::path above =
        fresh ? project_above(folder) : std::filesystem::path();
    call.reply(std::format(
        "{} {}; lines go to {} now{}",
        fresh ? "made" : "loaded",
        shown(folder / manifest),
        name,
        above.empty()
            ? std::string()
            : std::format("; its folder lies in project {}'s, {}, whose view save, quit "
                          "force and view remove take its files too: a name alone, as "
                          "view new {}, makes a project in {}",
                          above.filename().string(),
                          shown(above),
                          name,
                          shown(_folder))));
  }

  // The folder of the project a folder lies in, the nearest above it holding a view;
  // none for none.
  static std::filesystem::path project_above(const std::filesystem::path &folder) {
    std::error_code none;
    for (std::filesystem::path above = folder.parent_path();
         !above.empty() && above != above.parent_path();
         above = above.parent_path())
      if (std::filesystem::exists(above / manifest, none))
        return above;
    return {};
  }

  // The copy takes the view's folder whole, its look too, then the manifest as the edits
  // left it, so the view's own files stay as last saved. A view its folder holds would be
  // copied under the same name, and the build holds one view of each name.
  void save_as(VP::Call &call) const {
    const std::string hosted = hosted_name(call);
    check_project(call, hosted);
    const auto [stem, first] = numbered(hosted);
    const std::string name = call.arguments().empty()
                                 ? free_project(call, stem, first)
                                 : std::string(call.arguments().front());
    check_name(name);
    check_free(call, name);
    check_unused(call, name);
    const VP::View &view = call.view();
    const std::filesystem::path folder = view.file.parent_path();
    for (const VP::Child &child : view.children)
      if (VP::inside(child.file, folder))
        throw std::runtime_error(std::format(
            "{} hosts {} from its folder, whose copy would be a second view named {}, "
            "and the build holds one view of each name",
            view.name,
            child.name,
            child.name));
    const std::filesystem::path to = _folder / name;
    call.files().copy(folder.string(), to.string());
    call.files().save(view, (to / manifest).string());
    // The copy took what no view save kept, so the view copied goes back to its last.
    call.commands().send(std::format(": view close force {}", hosted));
    call.commands().send(
        std::format(": view add {} {}", name, VP::quoted((to / manifest).string())));
    call.commands().send(std::format("view switch {}", name));
    call.reply(std::format("copied {} to {}, which runs in its place; lines go to {} now",
                           hosted,
                           shown(to),
                           name));
  }

  // The folder moves whole, with the views it hosts. Nothing inside a project names it,
  // as the build names its contracts and modules from the folder, so nothing else
  // changes.
  void rename(VP::Call &call) const {
    const std::string hosted = hosted_name(call);
    check_project(call, hosted);
    const std::string name(call.arguments().front());
    check_name(name);
    check_free(call, name);
    check_unused(call, name);
    // Kept, since the view addressed goes once it is closed. Saved, then closed as its
    // save left it, before its folder moves, so the close finds the files it kept.
    const std::filesystem::path file = call.view().file;
    const std::filesystem::path to = file.parent_path().parent_path() / name;
    // Refused before the view is saved and closed, so it stays hosted: the move refuses a
    // name taken where it is, as a folder that holds no view.
    if (listed_path(call.files(), to))
      throw std::runtime_error(std::format(
          "{} exists already; view rename takes a name free there", to.string()));
    call.commands().send(std::format("{}: view save", hosted));
    call.commands().send(std::format(": view close {}", hosted));
    call.files().rename(file.parent_path().string(), to.string());
    call.commands().send(std::format(
        ": view add {} {}", name, VP::quoted((to / file.filename()).string())));
    call.commands().send(std::format("view switch {}", name));
    call.reply(std::format(
        "saved {} and renamed it {}; lines go to {} now", hosted, shown(to), name));
  }

  // By a project's name, or by its folder's path, as view new and view load take one,
  // so a project made in another's folder goes by the path that made it; a path to an
  // app's folder, or to one holding no view, is refused, so it reaches no other folder.
  // Closed first, as a folder holding a view that runs is never deleted, then deleted by
  // the files part's line, which refuses a folder holding another view that runs, naming
  // it; its path in quotes where it holds a blank, as the lines hosting a view write
  // theirs, or the line would be refused once the view had closed (F-393). One that runs
  // warns first, as view close does: the same line again, with nothing changed since,
  // goes on, and so does a script's or a replay's at once, as it cannot ask again. The
  // tabs of its files go with it, where editors take a line that closes a folder's, but
  // one with changes, which that line keeps and names.
  void remove(VP::Call &call) {
    const std::string_view word = call.arguments().front();
    const bool by_path = std::filesystem::path(word).is_absolute();
    if (!by_path && !VP::is_name(word))
      throw std::runtime_error(std::format(
          "{} is no project's name, which is letters, digits, _ and -, as view list "
          "shows it; a path to its folder holds a /",
          word));
    const std::filesystem::path folder =
        by_path ? folder_of(call, word) : found(call, word);
    if (!by_path && folder.empty())
      throw std::runtime_error(std::format("no project is named {}: {} holds no {}",
                                           word,
                                           (_folder / word).string(),
                                           manifest));
    if (by_path && VP::inside(folder, _apps))
      throw std::runtime_error(std::format(
          "{} is an app's folder beside the library, which stays: view remove removes "
          "a project",
          shown(folder)));
    if (by_path && !holds_view(call, folder))
      throw std::runtime_error(
          std::format("{} holds no {}, so it is no project, and view remove leaves it",
                      shown(folder),
                      manifest));
    // The name its view runs by, which a path does not say: the one hosted from its
    // file, or with none its folder's.
    const std::string runs =
        by_path ? hosted_as(call, folder / manifest, folder.filename().string())
                : std::string();
    const std::string name = !by_path       ? std::string(word)
                             : runs.empty() ? folder.filename().string()
                                            : runs;
    refuse_holding(call, name, folder);
    if (const VP::View *const hosted = call.view(name);
        by_path ? !runs.empty()
                : hosted && hosted->file.lexically_normal() ==
                                (folder / manifest).lexically_normal()) {
      const std::size_t done = call.commands().done();
      if (call.commands().asks_again() && (_warned != name || _warned_at != done)) {
        _warned = name;
        _warned_at = done;
        throw std::runtime_error(std::format(
            "{} is running, and view remove {} ends it and moves its folder into the "
            "trash: the same line again removes it",
            name,
            by_path ? shown(folder) : name));
      }
      _warned.clear();
      call.commands().send(std::format(": view close force {}", name));
    }
    const std::string whole = VP::quoted(folder.string() + '/');
    call.reply(call.commands().send(std::format("remove force {}", whole)));
    if (const std::string closes = std::format("{} {}", close_files, whole);
        registered(closes, call.commands().usages()))
      call.reply(call.commands().send(closes));
  }

  // Refuses a project whose folder holds the folder of another view that runs, as the
  // files part's remove would once the project's own view had closed: then the project
  // was off view list and its folder still there, a line that did half of what it says.
  // A view the project's own hosts closes with it, so it holds nothing up.
  void refuse_holding(VP::Call &call,
                      std::string_view name,
                      const std::filesystem::path &folder) const {
    const std::filesystem::path whole =
        std::filesystem::absolute(folder).lexically_normal();
    std::vector<std::pair<std::string, bool>> names{{std::string(), false}};
    for (std::size_t at = 0; at < names.size(); ++at) {
      const VP::View *const view = call.view(names[at].first);
      if (!view)
        continue;
      const bool closes = names[at].second || names[at].first == name;
      for (const VP::Child &child : view->children)
        names.emplace_back(child.name, closes);
      const std::filesystem::path held =
          std::filesystem::absolute(view->file.parent_path()).lexically_normal();
      if (const std::optional<std::filesystem::path> inside = VP::below(held, whole);
          closes || names[at].first.empty() || !inside || *inside == ".")
        continue;
      throw std::runtime_error(std::format(
          "{}/ holds {}/, view {}'s folder, which stays while the view runs: view close "
          "{} lets it go; {} is left as it was",
          shown(folder),
          shown(held),
          names[at].first,
          names[at].first,
          name));
    }
  }

  // The project the last view remove warned of, and what undo held then.
  std::string _warned;
  std::size_t _warned_at = 0;
  std::filesystem::path _folder;
  std::filesystem::path
      _apps; // the recipes' folder, where each app beside the library is
  std::filesystem::path _beside; // the folder this repository is in
  VP::Command _new;
  VP::Command _load;
  VP::Command _save_as;
  VP::Command _rename;
  VP::Command _remove;
  VP::Command _list;
  VP::Command _export;
  std::filesystem::path
      _exporter;                 // vulpen's export script, src/runtime/cmake/export.cmake
  std::filesystem::path _result; // the result file of the export running, if one runs
  std::string _exporting;        // and where it writes
  std::uint64_t _frames = 0;
};

} // namespace

VP_OPERATOR(Projects);
