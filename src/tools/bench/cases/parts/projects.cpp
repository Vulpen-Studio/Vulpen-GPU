#include "projects/Projects.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The library's ide/projects: the commands that list, make, host, copy, rename and
// remove projects, views of their own in the projects' folder or in a folder there that
// groups some, by a project's name or a folder's path; an app's name hosts the app
// beside the projects again. Each line it sends goes to the engine's view commands, and
// each view it hosts becomes the current one.

namespace VP::bench {

namespace {

// The commands in the order bind registers them, each its index.
enum Line : std::uint32_t { made, load, save_as, renamed, removed, listed, exported };

// A tree as a checkout holds one: the projects wave, triangles/triangle and
// triangles/triangle-params, a folder holding no view, a repository holding its project
// in a folder, a folder holding two; beside the tree, a repository holding its project in
// a folder, one holding two, one that is a project itself, a hidden one and a folder
// holding none near; the apps ide and cli beside the library; and the part's own folder,
// from which its params count.
std::filesystem::path tree(const Rows &rows) {
  return planted(rows,
                 {"projects/wave/view.vlp=[manifest]\nversion = 1\n",
                  "projects/wave/wave/Wave.comp=",
                  "projects/triangles/triangle/view.vlp=[manifest]\nversion = 1\n",
                  "projects/triangles/triangle-params/view.vlp=[manifest]\nversion = 1\n",
                  "projects/empty",
                  "projects/repo/inner/view.vlp=[manifest]\nversion = 1\n",
                  "projects/two/a/view.vlp=[manifest]\nversion = 1\n",
                  "projects/two/b/view.vlp=[manifest]\nversion = 1\n",
                  "beside/Generations/src/view.vlp=[manifest]\nversion = 1\n",
                  "beside/pair/a/view.vlp=[manifest]\nversion = 1\n",
                  "beside/pair/b/view.vlp=[manifest]\nversion = 1\n",
                  "beside/whole/view.vlp=[manifest]\nversion = 1\n",
                  "beside/.hidden/view.vlp=[manifest]\nversion = 1\n",
                  "beside/notes/deep/er/view.vlp=[manifest]\nversion = 1\n",
                  "recipes/ide/view.vlp=[manifest]\nversion = 1\n",
                  "recipes/cli/view.vlp=[manifest]\nversion = 1\n",
                  "recipes/library/parts/projects/view.vlp=[manifest]\nversion = 1\n"});
}

struct Framed {
  Running<Projects> node{
      {{"folder", "../../../../projects"},
       {"apps", "../../.."},
       {"beside", "../../../../beside"},
       {"exporter", "../../../../vulpen/src/runtime/cmake/export.cmake"}}};
  FakeCommands commands;
  SandboxFiles files;
  FakeProcesses processes;
  std::filesystem::path from; // where a line was typed; none, a path as typed
  std::filesystem::path place;
  // The views a line finds by name: the ide vulpen started with, hosting those named.
  View top;
  std::map<std::string, View, std::less<>> hosted;

  explicit Framed(const Rows &rows) : place(tree(rows)) {
    node.bind.folder_path =
        (place / "recipes" / "library" / "parts" / "projects").string();
    node.bound();
    top.name = "";
    top.file = place / "recipes" / "ide" / "view.vlp";
    top.children.push_back({.name = "ide", .file = top.file});
    commands.answer = "removed";
  }
  // A view hosted beside the ide, from its folder.
  View &host(std::string name, const std::filesystem::path &folder) {
    View view;
    view.name = name;
    view.file = folder / "view.vlp";
    top.children.push_back({.name = name, .file = view.file});
    return hosted[name] = std::move(view);
  }
  // A line of a command at the view addressed: what it sent and answered, or what it
  // refused; the paths in it as <here>, in either form.
  std::string
  ran(Line line, std::vector<std::string> words, const View &addressed, Rows &rows) {
    FakeCall call;
    call.running = {static_cast<std::uint32_t>(line)};
    call.words = std::move(words);
    call.addressed = addressed;
    call.unfolded_view = addressed;
    call.views = hosted;
    call.views[""] = top;
    call.command_port = &commands;
    call.file_port = &files;
    call.process_port = &processes;
    call.from = from;
    commands.sent.clear();
    processes.started.clear();
    std::string said;
    try {
      node.called(call);
      said = "answered " + show(call.replies, rows.names());
    } catch (...) {
      said = thrown();
    }
    said = std::format("sent {}; {}", show(commands.sent, rows.names()), said);
    if (!processes.started.empty())
      said = std::format("started {}; {}", show(processes.started, rows.names()), said);
    // As a person reads a path, from where vulpen started, which the cwd context moves.
    const std::string from_start =
        place.lexically_proximate(std::filesystem::current_path()).generic_string();
    for (std::size_t at = said.find(from_start);
         !from_start.empty() && at != std::string::npos;
         at = said.find(from_start, at))
      said.replace(at, from_start.size(), "<here>");
    return here(said, place);
  }
  std::string ran(Line line, std::vector<std::string> words, Rows &rows) {
    return ran(line, std::move(words), top, rows);
  }
  std::string projects_tree() const {
    return tree_of(place / "projects");
  }
};

// std::cout and std::cerr into strings while it lives, as what a cook prints shows on
// its row, the streams handed back however the cook ends.
struct Caught {
  std::ostringstream out;
  std::ostringstream err;
  std::streambuf *const out_before = std::cout.rdbuf(out.rdbuf());
  std::streambuf *const err_before = std::cerr.rdbuf(err.rdbuf());
  Caught() = default;
  Caught(const Caught &) = delete;
  Caught &operator=(const Caught &) = delete;
  ~Caught() {
    std::cout.rdbuf(out_before);
    std::cerr.rdbuf(err_before);
  }
};

// The file the export started last writes how it ended to, as its command names it.
std::filesystem::path result_of(const FakeProcesses &processes) {
  constexpr std::string_view given = " -DRESULT=";
  const std::string &line = processes.started.back();
  const std::size_t at = line.find(given) + given.size();
  return line.substr(at, line.find(" -P ", at) - at);
}

} // namespace

void cases(Bench &bench) {
  bench.check("Projects.cpp/check_name", [](Rows &rows) {
    for (const std::string_view name : {"wave", "a-b_1", "", "a b", "a.b", "a/b", "é"}) {
      std::string said = "passes";
      try {
        check_name(name);
      } catch (...) {
        said = thrown();
      }
      rows.row(std::format("{} -> {}", escaped(name), said));
    }
  });
  bench.check("Projects.cpp/check_hostable", [](Rows &rows) {
    for (const std::string_view name :
         {"wave", "a.b+c-d_e", "", "a b", "a/b", "é", "a:b"}) {
      std::string said = "passes";
      try {
        check_hostable(name);
      } catch (...) {
        said = thrown();
      }
      rows.row(std::format("{} -> {}", escaped(name), said));
    }
  });

  // Its commands, each with its usage and help (RV04).
  bench.check("Projects.cpp/Projects::bind", [](Rows &rows) {
    Framed frame(rows);
    for (const std::string &asked : frame.node.bind.asked)
      rows.row(asked);
  });

  // The projects by their folders from the projects' folder: a view there, or one in a
  // folder there that groups some; no folder holding none, and the files beside them
  // left out.
  bench.check("Projects.cpp/Projects::projects", [](Rows &rows) {
    Framed frame(rows);
    rows.row("the tree -> " + frame.ran(listed, {}, rows));
    Files::save(frame.place / "projects" / "notes.txt", "");
    Files::make(frame.place / "projects" / "triangles" / "deeper" / "inner");
    Files::save(frame.place / "projects" / "triangles" / "deeper" / "inner" / "view.vlp",
                "");
    rows.row("a file beside them, and a view two folders down -> " +
             frame.ran(listed, {}, rows));
  });

  // A project by its name, a group's too, or a folder by its path, its view.vlp's too;
  // one hosted from that folder already switched to, by whichever name; a repository's
  // one folder holding a view, named for a repository elsewhere where that is a name and
  // for its own folder in the projects' folder; an app by its name, beside the projects;
  // each refused where it names none, two, or a view hosted under that name from
  // elsewhere; and a folder elsewhere named like a project refused, as it would run that
  // project's code.
  bench.check("Projects.cpp/Projects::host", [](Rows &rows) {
    Framed frame(rows);
    const auto load_of = [&](std::string_view what, std::vector<std::string> words) {
      rows.row(std::format("{} -> {}", what, frame.ran(load, std::move(words), rows)));
    };
    load_of("wave", {"wave"});
    load_of("triangle-params, in a group", {"triangle-params"});
    load_of("the path of wave's folder", {(frame.place / "projects" / "wave").string()});
    load_of("the path of wave's view.vlp",
            {(frame.place / "projects" / "wave" / "view.vlp").string()});
    load_of("the path of wave's folder, a / after it",
            {(frame.place / "projects" / "wave" / "").string()});
    load_of("repo, whose one folder holds a view", {"repo"});
    load_of("two, whose two folders hold a view each", {"two"});
    load_of("empty, holding none", {"empty"});
    load_of("gone, no folder", {"gone"});
    load_of("a b, no name", {"a b"});
    load_of("cli, an app", {"cli"});
    load_of("ide, the app vulpen started with", {"ide"});
    load_of("the projects' folder by its path", {(frame.place / "projects").string()});
    Files::save(frame.place / "elsewhere" / "wave" / "view.vlp",
                "[manifest]\nversion = 1\n");
    load_of("a folder elsewhere named like the project wave",
            {(frame.place / "elsewhere" / "wave").string()});
    load_of("the path of repo, in the projects' folder",
            {(frame.place / "projects" / "repo").string()});
    const std::filesystem::path repository = frame.place / "elsewhere" / "Generations";
    Files::save(repository / "src" / "view.vlp", "[manifest]\nversion = 1\n");
    Files::save(frame.place / "elsewhere" / "the.repo" / "src" / "view.vlp",
                "[manifest]\nversion = 1\n");
    load_of("a repository elsewhere", {repository.string()});
    load_of("its folder holding the view", {(repository / "src").string()});
    load_of("a repository whose name is no name",
            {(frame.place / "elsewhere" / "the.repo").string()});
    frame.host("src", repository / "src");
    load_of("the repository, its folder hosted as src already", {repository.string()});
    frame.host("wave", frame.place / "projects" / "wave");
    load_of("wave, hosted from its folder", {"wave"});
    // Found from any folder a line counts from, where no view lies at the path itself:
    // the repository whose name the path ends in, its case ignored where none is that
    // very one; a path a folder deeper finds none.
    frame.from = frame.place / "projects" / "wave";
    const auto beside = [&](const std::string &name) {
      load_of("../" + name + ", typed in wave's folder",
              {(frame.place / "projects" / name).string()});
    };
    for (const char *const name : {"Generations",
                                   "generations",
                                   "whole",
                                   "pair",
                                   "pair/b",
                                   "notes",
                                   "gone",
                                   "repo"})
      beside(name);
    load_of("../../Generations, typed in wave's folder",
            {(frame.place / "Generations").string()});
    frame.from.clear();
    frame.hosted["wave"].file = frame.place / "elsewhere" / "view.vlp";
    load_of("wave, a view of that name hosted from elsewhere", {"wave"});
    frame.host("cli", frame.place / "recipes" / "cli");
    load_of("cli, hosted already", {"cli"});
  });

  // A new view: with no name the first free project1 on; a name or a path a folder takes;
  // refused where a view is there already, the name is a project's in a group, or the
  // folder's name is no name, which no view can take; one made in a project's folder
  // says whose it lies in, and the line that makes one apart.
  bench.check("Projects.cpp/Projects::free_project", [](Rows &rows) {
    Framed frame(rows);
    rows.row("none -> " + frame.ran(made, {}, rows));
    Files::make(frame.place / "projects" / "project1");
    frame.host("project2", frame.place / "elsewhere" / "project2");
    Files::make(frame.place / "projects" / "triangles" / "project3");
    Files::save(frame.place / "projects" / "triangles" / "project3" / "view.vlp", "");
    rows.row("none, project1 a folder, project2 hosted, project3 a group's -> " +
             frame.ran(made, {}, rows));
  });
  bench.check("Projects.cpp/Projects::folder_of", [](Rows &rows) {
    Framed frame(rows);
    const auto made_of = [&](std::string_view what, std::vector<std::string> words) {
      rows.row(std::format("{} -> {}", what, frame.ran(made, std::move(words), rows)));
    };
    made_of("fresh", {"fresh"});
    made_of("wave, a view there", {"wave"});
    made_of("triangle, a group's", {"triangle"});
    made_of("empty, a folder holding none", {"empty"});
    made_of("a path elsewhere", {(frame.place / "elsewhere" / "mine").string()});
    made_of("a path whose folder is my proj", {(frame.place / "my proj").string()});
    made_of("a path whose folder is a.b, no project's name",
            {(frame.place / "a.b").string()});
    made_of("a path whose folder is c++", {(frame.place / "c++").string()});
    made_of("a path to a view.vlp", {(frame.place / "new" / "view.vlp").string()});
    made_of("a path named triangle elsewhere",
            {(frame.place / "elsewhere" / "triangle").string()});
    made_of("a path inside project wave's folder",
            {(frame.place / "projects" / "wave" / "a" / "inside").string()});
    made_of("a path inside a group's folder, which is no project",
            {(frame.place / "projects" / "triangles" / "beside").string()});
    frame.host("fresh", frame.place / "elsewhere" / "fresh");
    made_of("fresh, a view hosted under that name", {"fresh"});
  });

  // A copy of the view addressed, its edits too, into a new project, numbered on with no
  // name, which runs in its place; refused for the start view, a view a project hosts, an
  // app, a name taken, and a view hosting another from its folder.
  bench.check("Projects.cpp/Projects::save_as", [](Rows &rows) {
    const auto copied =
        [&](std::string_view what, std::vector<std::string> words, const auto &setup) {
          Framed frame(rows);
          View &wave = frame.host("wave", frame.place / "projects" / "wave");
          wave.nodes.push_back(worlds::node("edited"));
          View addressed = setup(frame, wave);
          const std::string said = frame.ran(save_as, std::move(words), addressed, rows);
          rows.row(std::format(
              "{} -> {}; then {}", what, said, here(frame.projects_tree(), frame.place)));
        };
    const auto same = [](Framed &, View &wave) { return wave; };
    copied("wave, no name", {}, same);
    copied("wave as copy", {"copy"}, same);
    copied("wave as triangle, a project's name", {"triangle"}, same);
    copied("wave as a b", {"a b"}, same);
    copied("wave2, no name, wave3 taken", {}, [](Framed &frame, View &) {
      Files::copy(frame.place / "projects" / "wave", frame.place / "projects" / "wave2");
      Files::make(frame.place / "projects" / "wave3");
      Files::save(frame.place / "projects" / "wave3" / "view.vlp", "");
      View &wave2 = frame.host("wave2", frame.place / "projects" / "wave2");
      wave2.nodes.push_back(worlds::node("edited"));
      return wave2;
    });
    copied("the start view", {}, [](Framed &frame, View &) { return frame.top; });
    copied("a view wave hosts", {}, [](Framed &frame, View &) {
      View inner;
      inner.name = "inner";
      inner.file = frame.place / "projects" / "wave" / "inner" / "view.vlp";
      return inner;
    });
    copied("the cli, an app", {}, [](Framed &frame, View &) {
      return frame.host("cli", frame.place / "recipes" / "cli");
    });
    copied("wave as empty, a folder holding no view", {"empty"}, same);
    copied(
        "wave hosting a view from outside its folder", {}, [](Framed &frame, View &wave) {
          wave.children.push_back(
              {.name = "beside",
               .file = frame.place / "projects" / "triangles" / "triangle" / "view.vlp"});
          return wave;
        });
    copied("wave hosting a view from its folder", {}, [](Framed &frame, View &wave) {
      wave.children.push_back(
          {.name = "inside",
           .file = frame.place / "projects" / "wave" / "in" / "view.vlp"});
      return wave;
    });
  });

  // The view addressed saved, closed, its folder renamed where it is, and hosted under
  // the new name; refused for the start view, an app and a name taken.
  bench.check("Projects.cpp/Projects::rename", [](Rows &rows) {
    const auto renaming = [&](std::string_view what,
                              std::string name,
                              bool app = false,
                              std::string_view there = "") {
      Framed frame(rows);
      if (!there.empty())
        Files::make(frame.place / "projects" / "triangles" / there);
      const View addressed =
          app ? frame.host("cli", frame.place / "recipes" / "cli")
              : frame.host("triangle",
                           frame.place / "projects" / "triangles" / "triangle");
      const std::string said = frame.ran(renamed, {std::move(name)}, addressed, rows);
      rows.row(std::format(
          "{} -> {}; then {}", what, said, here(frame.projects_tree(), frame.place)));
    };
    renaming("triangle as tri", "tri");
    renaming("triangle as wave, a project's name", "wave");
    renaming("triangle as a/b", "a/b");
    renaming("the cli as mine", "mine", true);
    renaming("triangle as tri, a folder holding no view there", "tri", false, "tri");
    Framed top(rows);
    rows.row("the start view -> " + top.ran(renamed, {"mine"}, rows));
  });

  // By a project's name alone: closed first where it is hosted, then deleted by the files
  // part's line, whose answer it gives, by its name or by the path of its folder or its
  // view.vlp; refused for a name no project has, a path to a folder holding no view or
  // to an app's, and once for one that runs, till the same line comes again with nothing
  // changed since; a script's line, which cannot come again, is not refused. Where
  // editors take the line that closes a folder's files, it comes after, its answer below.
  bench.check("Projects.cpp/Projects::remove", [](Rows &rows) {
    Framed frame(rows);
    frame.commands.steps = 0;
    frame.commands.again = true;
    frame.commands.listed.emplace();
    const auto removing = [&](std::string_view what, std::string name) {
      rows.row(
          std::format("{} -> {}", what, frame.ran(removed, {std::move(name)}, rows)));
    };
    removing("wave, not hosted", "wave");
    removing("triangle, a group's", "triangle");
    removing("a path", (frame.place / "projects" / "wave").string());
    removing("the path of wave's view.vlp",
             (frame.place / "projects" / "wave" / "view.vlp").string());
    removing("a path to a folder holding no view",
             (frame.place / "projects" / "empty").string());
    removing("a path to an app's folder", (frame.place / "recipes" / "cli").string());
    removing("a path to the app vulpen started with",
             (frame.place / "recipes" / "ide").string());
    removing("gone", "gone");
    removing("empty, holding no view", "empty");
    removing("words that name none", "two words");
    frame.host("wave", frame.place / "projects" / "wave");
    frame.host("inner", frame.place / "projects" / "wave" / "inner");
    removing("wave, its folder holding another view that runs", "wave");
    frame.hosted.erase("inner");
    removing("wave, hosted", "wave");
    frame.commands.steps = 1;
    removing("wave, hosted, once a line changed something", "wave");
    removing("wave, hosted, again", "wave");
    frame.commands.again = false;
    removing("wave, hosted, by a script's line", "wave");
    frame.hosted["wave"].file = frame.place / "elsewhere" / "view.vlp";
    removing("wave, a view of that name hosted from elsewhere", "wave");
    removing("the path of wave's folder, a view of that name hosted from elsewhere",
             (frame.place / "projects" / "wave").string());
    const std::filesystem::path apart = frame.place / "elsewhere" / "Generations" / "src";
    Files::save(apart / "view.vlp", "[manifest]\nversion = 1\n");
    frame.host("mine", apart);
    frame.commands.again = true;
    removing("the path of a project elsewhere, hosted as mine", apart.string());
    removing("the path of a project elsewhere, hosted as mine, again", apart.string());
    frame.commands.again = false;
    frame.commands.listed = {"close all [<file>]"};
    removing("triangle, where editors take close all", "triangle");
  });

  // The view saved, then written into a folder of its own and built there by the build's
  // export script, which runs apart, cmake from the PATH; one at a time; refused for a
  // folder inside the view or inside vulpen's own tree, one holding files no export left,
  // another view's export, and the start view. A name alone counts from where the line
  // was typed, as ./name does. A view that draws into no window is exported with a row
  // more, saying its program opens none. <place> in a folder named is the row's; the
  // script's result file, in the system's temporary folder by a hash, shows as <result>.
  bench.check("Projects.cpp/Projects::export_view", [](Rows &rows) {
    const auto exporting = [&](std::string_view what,
                               std::string to,
                               const auto &setup,
                               bool twice = false) {
      Framed frame(rows);
      if (to.starts_with("<place>"))
        to = frame.place.string() + to.substr(std::string_view("<place>").size());
      View addressed = frame.host("wave", frame.place / "projects" / "wave");
      frame.from = frame.place / "projects" / "wave";
      // A draw no connection takes, so the view opens a window, as most that export do.
      Node screen;
      screen.name = "screen";
      screen.files = {"Screen.frag", "Screen.vert"};
      addressed.nodes.push_back(std::move(screen));
      setup(frame, addressed);
      std::string said = frame.ran(exported, {to}, addressed, rows);
      if (twice)
        said += " | again: " + frame.ran(exported, {to}, addressed, rows);
      // Its folder first, in each spelling here() knows, as a row quotes a Windows path.
      constexpr std::string_view results = "<results>";
      said = here(std::move(said),
                  std::filesystem::temp_directory_path() / "vulpen-exports",
                  results);
      for (std::size_t at = said.find(results); at != std::string::npos;
           at = said.find(results, at)) {
        const std::size_t end = said.find(".txt", at);
        said.replace(
            at, end == std::string::npos ? results.size() : end + 4 - at, "<result>");
      }
      rows.row(std::format("{} -> {}", what, said));
    };
    const auto none = [](Framed &, View &) {};
    exporting("a folder of its own", "<place>/exports/wave", none);
    exporting("a folder of its own, twice", "<place>/exports/wave", none, true);
    exporting("a view whose one draw a connection takes, so it draws into no window",
              "<place>/exports/wave",
              [](Framed &, View &view) {
                Connection shown;
                shown.name = "picture";
                shown.from.node = "screen";
                view.connections.push_back(std::move(shown));
              });
    exporting("a view of computes alone",
              "<place>/exports/wave",
              [](Framed &, View &view) { view.nodes.clear(); });
    exporting("a folder inside the view", "<place>/projects/wave/out", none);
    exporting("a folder inside vulpen's own tree", "<place>/vulpen/out", none);
    exporting("a name alone, typed at the view's folder", "out", none);
    exporting("a name alone, typed beside the view",
              "wave-export",
              [](Framed &frame, View &) { frame.from = frame.place / "projects"; });
    exporting("a folder holding files", "<place>/stuff", [](Framed &frame, View &) {
      Files::save(frame.place / "stuff" / "a.txt", "");
    });
    exporting("another view's export", "<place>/exp", [](Framed &frame, View &) {
      Files::save(frame.place / "exp" / "export.txt", "view triangle\n");
    });
    exporting("this view's export", "<place>/exp", [](Framed &frame, View &) {
      Files::save(frame.place / "exp" / "export.txt", "view wave\n");
      Files::save(frame.place / "exp" / "CMakeLists.txt", "");
    });
    exporting("the start view",
              "<place>/exports/top",
              [](Framed &frame, View &addressed) { addressed = frame.top; });
  });

  // An export's result read at every 60th frame, about once a second: a line to the log,
  // through std::cout, or std::cerr where it refused, its trailing line breaks cut; the
  // result removed, which frees the next export; none in half an hour of checks, said as
  // failed. The result is written where the part looks, the system's temporary folder.
  bench.check("Projects.cpp/Projects::cook", [](Rows &rows) {
    const auto cooking = [&](std::string_view what,
                             std::string_view result,
                             std::uint64_t frames) {
      Framed frame(rows);
      frame.node.cook.file_port = &frame.files;
      const View addressed = frame.host("wave", frame.place / "projects" / "wave");
      const std::string to = (frame.place / "exports" / "wave").string();
      frame.ran(exported, {to}, addressed, rows);
      // One an earlier run left for the same folder, never read as this one's.
      const std::filesystem::path results =
          std::filesystem::temp_directory_path() / "vulpen-exports";
      const std::filesystem::path stale =
          results / std::format("{:x}.txt", std::hash<std::string>{}(to));
      Files::save(stale, "built by an earlier run\n");
      const std::filesystem::path file = result_of(frame.processes);
      if (!result.empty())
        Files::save(file, result);
      std::uint64_t printed_at = 0;
      std::string out;
      std::string err;
      {
        const Caught caught;
        for (std::uint64_t at = 1; at <= frames; ++at) {
          frame.node.cooked();
          if (printed_at == 0 &&
              (!caught.out.view().empty() || !caught.err.view().empty()))
            printed_at = at;
        }
        out = caught.out.str();
        err = caught.err.str();
      }
      std::error_code none;
      const bool left = std::filesystem::exists(file, none);
      if (left)
        Files::remove(file);
      Files::remove(stale);
      const std::string next = frame.ran(exported, {to}, addressed, rows);
      rows.row(here(std::format("{}, {} frames -> printed at frame {}: out {}, err {}; "
                                "the result left {}; a next export {}",
                                what,
                                frames,
                                printed_at,
                                escaped(out),
                                escaped(err),
                                left,
                                next.starts_with("started") ? "starts" : "refused"),
                    frame.place));
    };
    cooking("built", "built <here>/exports/wave\n", 60);
    cooking("refused", "refused: a reason\n", 60);
    cooking("built, its line breaks after", "built\n\n\n", 60);
    cooking("built, as CMake ends a line on Windows", "built\r\n", 60);
    cooking("none yet", "", 59);
    cooking("none yet", "", 60);
    cooking("none in half an hour", "", std::uint64_t{30} * 60 * 60);
  });
  bench.leaves_out("Projects.cpp/Projects::cook",
                   "threads",
                   "std::cout and std::cerr are the process's, which a row catches");
}

} // namespace VP::bench
