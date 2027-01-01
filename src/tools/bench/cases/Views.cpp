#include "runtime/Views.cpp"

#include "baseclasses/Passes.h"
#include "tools/bench/Bench.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Gpu.h"
#include "tools/bench/Stage.h"
#include "tools/bench/Worlds.h"

#include <cstdint>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// runtime/Views.cpp: every view a run hosts, as a person's lines change them. Each row
// runs a session on copies of the wave project in a folder of its own in the sandbox,
// never the tree's, as Runtime::start wires it (bench/Stage.h): lines typed at the
// copy's folder, each answered or refused, then the views as they are, rebuilt as the
// next frame rebuilds them, and the copy's manifest. Graph edits, undo and redo, view
// save, a view hosted beside it and closed again. The frames' rows go on as a run goes
// before each frame: which views rest, how many of their nodes run, and the passes the
// frame gathers, where each view's draws go. It runs past 1200 lines (CPP12), as one
// session's worlds hold every row, and Views.cpp is one unit.

namespace VP::bench {

namespace {

// A row's text with its folder as <here>, as its absolute path and as the answers name
// it, from the working folder.
std::string here_too(std::string text, const std::filesystem::path &folder) {
  const std::string relative =
      folder.lexically_relative(std::filesystem::current_path()).generic_string();
  for (std::size_t at = text.find(relative); !relative.empty() && at != std::string::npos;
       at = text.find(relative, at + 6))
    text.replace(at, relative.size(), "<here>");
  return here(std::move(text), folder);
}

// The lines of a log in one row, whole.
std::string listed(std::string_view lines) {
  std::string text;
  for (const auto line : std::views::split(lines, '\n'))
    if (!line.empty())
      text.append(text.empty() ? "" : " | ").append(line.begin(), line.end());
  return text.empty() ? "nothing" : text;
}

// What a project's walk kept: its files' paths, its folders, and what it left out.
std::string kept_text(const Kept &kept) {
  std::vector<std::string> files;
  for (const auto &[path, text] : kept.files)
    files.push_back(path);
  return std::format("files [{}]; folders [{}]; left [{}]",
                     joined(files, ", "),
                     joined(kept.folders, ", "),
                     joined(kept.left, ", "));
}

// The views and their nodes, the start view's first, each schedule's state.
std::string views_now(Views &views) {
  ViewLookup &lookup = views;
  std::string text;
  for (const std::string &name : lookup.names()) {
    const View *const view = lookup.find(name);
    if (view == nullptr)
      continue;
    std::string nodes;
    for (const Node &node : view->nodes)
      nodes.append(nodes.empty() ? "" : " ").append(node.name);
    text += std::format("{}{} [{}]",
                        text.empty() ? "" : "; ",
                        name.empty() ? std::string("start") : name,
                        nodes);
  }
  std::string ok;
  for (const Schedule *const schedule : views.schedules())
    ok.append(ok.empty() ? "" : ",").append(schedule->ok() ? "ok" : "not ok");
  return text + " (" + ok + ")";
}

// Lines typed one after another at the folder of the first copy, each a row: what it
// answered, what was logged at warn or worse, the views after, and the manifest's text.
void session(Rows &rows, const std::vector<std::string_view> &lines) {
  on_window(rows, [&](Gpu &, const Window &window) {
    const std::filesystem::path folder = planted(rows, {});
    copy_built(rows.repo() / "projects" / "wave", folder / "wave");
    copy_built(rows.repo() / "projects" / "triangles" / "triangle", folder / "triangle");
    auto stage = rows.quiet([&] { return std::make_unique<Stage>(window); });
    auto run =
        rows.quiet([&] { return std::make_unique<Session>(*stage, debug_mirror(rows)); });
    const std::string started = rows.quiet([&] {
      try {
        run->start(*stage, folder / "wave" / "view.vlp");
        return std::string("started");
      } catch (...) {
        return thrown();
      }
    });
    rows.row(here_too(std::format("00 {}: {}",
                                  started,
                                  run->views ? views_now(*run->views) : std::string()),
                      folder));
    if (!run->views)
      return;
    std::size_t step = 0;
    for (const std::string_view line : lines) {
      const std::string said = rows.quiet([&] {
        const std::string answer =
            run->commands.send_typed(line, (folder / "wave").string());
        run->views->rebuild();
        run->commands.frame();
        std::string logged;
        for (const Logged &each : run->commands.log())
          if (each.level <= Level::warn)
            logged.append(logged.empty() ? "" : "; ").append(escaped(each.text));
        return std::format("{:02} {} -> {}{}; views {}; manifest {}",
                           ++step,
                           line,
                           escaped(answer),
                           logged.empty() ? "" : "; logged " + logged,
                           views_now(*run->views),
                           escaped(Files::text(folder / "wave" / "view.vlp")));
      });
      rows.row(here_too(said, folder));
    }
    rows.quiet([&] {
      run.reset();
      stage.reset();
      return 0;
    });
  });
}

// A frame's passes as gather lays them out: a dispatch by its workgroups, a draw by its
// vertices, into the window or an image, each image numbered as the frame first meets
// it; a clear is a draw of nothing. r and w count the buffers each reads and writes, so
// two draws of as many vertices tell apart.
std::string passes_text(const std::vector<Pass> &passes) {
  std::vector<const Offscreen *> images;
  std::vector<std::string> said;
  for (const Pass &pass : passes) {
    const std::string buffers =
        std::format("r{} w{}", pass.reads.size(), pass.writes.size());
    if (pass.bind_point == VK_PIPELINE_BIND_POINT_COMPUTE) {
      said.push_back(std::format(
          "dispatch {} {}{}", pass.groups, buffers, pass.stores ? " stores" : ""));
      continue;
    }
    std::string into = "window";
    if (pass.offscreen) {
      if (std::ranges::find(images, pass.offscreen) == images.end())
        images.push_back(pass.offscreen);
      into = std::format("image {}",
                         std::ranges::find(images, pass.offscreen) - images.begin() + 1);
    }
    said.push_back(
        pass.vertex_count == 0 && pass.instance_count == 0
            ? "clear " + into
            : std::format("draw {} {} into {}", pass.vertex_count, buffers, into));
  }
  return said.empty() ? std::string("none") : joined(said);
}

// Each view as a frame found it: its nodes, its connections, and its schedule: resting,
// or how many of its nodes run of all, and whether it is ok.
std::string framed_views(Views &views) {
  ViewLookup &lookup = views;
  const std::span<Schedule *const> schedules = views.schedules();
  const std::vector<std::string> names = lookup.names();
  if (names.size() != schedules.size())
    return std::format("{} views, {} schedules", names.size(), schedules.size());
  std::string text;
  for (std::size_t at = 0; at < names.size(); ++at) {
    const View &view = *lookup.find(names[at]);
    std::string nodes;
    for (const Node &node : view.nodes)
      nodes.append(nodes.empty() ? "" : " ").append(node.name);
    for (const Connection &connection : view.connections) {
      std::string to;
      for (const Endpoint &end : connection.to)
        to.append(to.empty() ? "" : ",").append(end.text());
      nodes += std::format(" | {} {}>{}", connection.name, connection.from.text(), to);
    }
    const Schedule &schedule = *schedules[at];
    text += std::format(
        "{}{} [{}] {}{}",
        text.empty() ? "" : "; ",
        names[at].empty() ? std::string("start") : names[at],
        nodes,
        schedule.resting()
            ? std::string("rests")
            : std::format("runs {} of {}", schedule.running(), schedule.costs().size()),
        schedule.ok() ? "" : ", not ok");
  }
  return text;
}

// Lines one after another, as session's, on copies of wave, the triangle, its computed
// twin and its points, ray-cubes and the fail-loud view, each followed by what a run
// does before a frame (Runtime::prepare): the rebuild, the pull with what the frame
// before read, and the passes gathered; a row each, with the views and the passes, and
// the lines the log kept at level, from warn up. A line starting with # is the bench's
// own, between two frames: "#unread view/node/port" says that input read nothing the
// frame before (Cook::unread), and "#read" takes that back; "#write file text" writes a
// file of the folder, as an editor does, and "#text file" says what one holds; "#reload
// view" is what a live build reloads, the view the build tree mirrors by that name;
// "#hold view/node what" says a node of that view holds work, as an editor its unsaved
// file (Commands::hold), which the next line sees, as a hold lasts the frame after the
// one it was made in; and "#wake", "#terminal", "#press", "#release", "#image", "#alone",
// "#connections", "#connect", "#restart" and "#aside", as each says where it is read.
void framed(Rows &rows,
            const std::vector<std::string> &tree,
            const std::vector<std::string_view> &lines,
            Level level = Level::error,
            const std::vector<std::string_view> &parts = {},
            std::string_view start = "wave/view.vlp") {
  on_window(rows, [&](Gpu &, const Window &window) {
    const std::filesystem::path folder = planted(rows, tree);
    // The library's parts named, as built, for an app's nodes of those recipes to bind.
    for (const std::string_view part : parts)
      copy_built(rows.repo() / "src/runtime/recipes/vulpen/library/ide" / part,
                 folder / "recipes/vulpen/library/ide" / part);
    for (const char *const project : {"projects/wave",
                                      "projects/triangles/triangle",
                                      "projects/triangles/triangle-compute",
                                      "projects/triangles/triangle-points",
                                      "projects/ray-cubes",
                                      "src/tools/tests/mistakes"})
      copy_built(rows.repo() / project,
                 folder / std::filesystem::path(project).filename());
    auto stage = rows.quiet([&] { return std::make_unique<Stage>(window, level); });
    auto run =
        rows.quiet([&] { return std::make_unique<Session>(*stage, debug_mirror(rows)); });
    const std::string started = rows.quiet([&] {
      try {
        run->start(*stage, folder / start);
        return std::string("started");
      } catch (...) {
        return thrown();
      }
    });
    std::set<std::string, std::less<>> unread;
    const Views::Unread reads =
        [&](std::string_view view, std::string_view node, std::string_view port) {
          return unread.contains(std::format("{}/{}/{}", view, node, port));
        };
    std::vector<Pass> passes;
    const auto frame = [&] {
      Views &views = *run->views;
      const bool rebuilt = views.rebuild();
      const bool pulled = views.pull(reads, rebuilt, true);
      passes.clear();
      views.gather(passes);
      run->commands.frame();
      std::string logged;
      for (const Logged &each : run->commands.log())
        if (each.level <= Level::warn)
          logged.append(logged.empty() ? "" : "; ").append(escaped(each.text));
      return std::format("{}rebuilt {}, pulled {}; views {}; passes {}",
                         logged.empty() ? "" : "logged " + logged + "; ",
                         rebuilt,
                         pulled,
                         framed_views(views),
                         passes_text(passes));
    };
    const auto act = [&](std::string_view line) -> std::string {
      if (line.starts_with("#unread "))
        unread.emplace(line.substr(8));
      else if (line.starts_with("#read "))
        unread.erase(std::string(line.substr(6)));
      else if (line.starts_with("#reload "))
        run->views->reload(std::vector<std::string>{std::string(line.substr(8))});
      else if (line.starts_with("#connect ")) {
        // "#connect view name from to": the window of a view beside it taken as an app's
        // line takes it, which no line of a project may (Edits); its views run alike.
        std::vector<std::string> words;
        for (const auto word : std::views::split(line.substr(9), ' '))
          words.emplace_back(word.begin(), word.end());
        ViewLookup &lookup = *run->views;
        View view = *lookup.find(words[0]);
        Edits::connect(view,
                       {.name = words[1],
                        .from = Edits::endpoint(words[2]),
                        .to = {Edits::endpoint(words[3])}},
                       lookup.names());
        lookup.replace(words[0], std::move(view));
      } else if (line == "#restart") {
        // As a new vulpen goes on (Runtime::restarted): a session anew, which replays the
        // lines answered and then takes the save points.
        const std::string replayed = run->views->unsaved(folder);
        const std::string saved = run->views->save_points();
        Files::save(folder / "restart.log", replayed);
        run.reset();
        run = std::make_unique<Session>(*stage, debug_mirror(rows));
        run->start(*stage, folder / start);
        run->commands.source(folder / "restart.log", true);
        run->views->take_save_points(saved);
        return " -> " + listed(replayed);
      } else if (line == "#aside")
        // The lines an ending nobody answered sets aside (Runtime::set_aside).
        return " -> " + listed(run->views->unsaved(folder, true));
      else if (line == "#pictured")
        return std::format(" -> {}", run->views->pictured());
      else if (line.starts_with("#connections ")) {
        // "#connections view": a hosted view's connections, in its order.
        ViewLookup &lookup = *run->views;
        const View *const view = lookup.find(line.substr(13));
        if (!view)
          return " -> no view";
        std::string said;
        for (const Connection &connection : view->connections) {
          said.append(said.empty() ? " -> " : "; ")
              .append(connection.name)
              .append(" ")
              .append(connection.from.text());
          for (const Endpoint &end : connection.to)
            said.append(" ").append(end.text());
        }
        return said.empty() ? " -> none" : said;
      } else if (line.starts_with("#wake ")) {
        // "#wake view/node/port": that input read as this frame cooks, then the views
        // woken, each as its schedule would cook (Views::wake), naming those that woke.
        unread.erase(std::string(line.substr(6)));
        Views &views = *run->views;
        ViewLookup &lookup = views;
        const std::vector<std::string> names = lookup.names();
        const std::span<Schedule *const> schedules = views.schedules();
        std::string woke;
        for (std::size_t at = 0; at < schedules.size(); ++at)
          if (views.wake(*schedules[at], reads))
            woke.append(woke.empty() ? "" : ", ")
                .append(at < names.size() ? names[at] : std::string("?"));
        return " -> woke " + (woke.empty() ? std::string("none") : woke);
      } else if (line.starts_with("#write ")) {
        const std::string_view rest = line.substr(7);
        const std::size_t space = rest.find(' ');
        Files::save(folder / rest.substr(0, space), rest.substr(space + 1));
      } else if (line.starts_with("#text ")) {
        std::ifstream file(folder / line.substr(6), std::ios::binary);
        return " -> " + escaped(std::string(std::istreambuf_iterator(file), {}));
      } else if (line.starts_with("#terminal ")) {
        // "#terminal view/node": that node reads the terminal, which lasts as a hold.
        const std::size_t slash = line.find('/');
        run->commands.reads_terminal(line.substr(10, slash - 10), line.substr(slash + 1));
      } else if (line.starts_with("#hold ")) {
        const std::string_view rest = line.substr(6);
        const std::size_t slash = rest.find('/');
        const std::size_t space = rest.find(' ', slash);
        run->commands.hold(rest.substr(slash + 1, space - slash - 1),
                           rest.substr(space + 1),
                           rest.substr(0, slash));
      } else if (line.starts_with("#press ")) {
        // "#press view key": the key pressed while a node hands that view the pointer.
        const std::size_t space = line.find(' ', 7);
        run->ports.hand_pointer(line.substr(7, space - 7), "", "a", {});
        run->ports.frame();
        run->ports.add({.kind = Event::Kind::key,
                        .down = true,
                        .name = std::string(line.substr(space + 1))});
        run->ports.hand_pointer(line.substr(7, space - 7), "", "a", {});
        run->ports.frame();
      } else if (line.starts_with("#release ")) {
        // "#release key": let go, nothing handed the pointer now.
        run->ports.add({.kind = Event::Kind::key, .name = std::string(line.substr(9))});
        run->ports.frame();
      } else if (line.starts_with("#image ")) {
        // "#image from view/image, ...": each image of another view asked for the view
        // from, as a node of it does (Cook::preview), answering the slot handed or none.
        std::string said;
        for (const auto piece :
             std::views::split(line.substr(7), std::string_view(", "))) {
          const std::string_view ask(piece.begin(), piece.end());
          const std::size_t space = ask.find(' ');
          const std::size_t slash = ask.find('/', space);
          const std::optional<std::uint32_t> slot =
              run->commands.preview(ask.substr(0, space),
                                    ask.substr(space + 1, slash - space - 1),
                                    ask.substr(slash + 1));
          said.append(said.empty() ? " -> " : ", ")
              .append(slot ? std::format("slot {}", *slot) : "none");
        }
        return said;
      } else if (line.starts_with("#alone ")) {
        // "#alone from view/node, ...": each node of a view drawn alone asked for the
        // view from, 64 pixels square, as a graph's box does (Cook::preview_alone),
        // answering its refusal, an image or none yet.
        std::string said;
        for (const auto piece :
             std::views::split(line.substr(7), std::string_view(", "))) {
          const std::string_view ask(piece.begin(), piece.end());
          const std::size_t space = ask.find(' ');
          const std::size_t slash = ask.find('/', space);
          const Alone alone =
              run->commands.preview_alone(ask.substr(0, space),
                                          "graph",
                                          ask.substr(space + 1, slash - space - 1),
                                          ask.substr(slash + 1),
                                          {64, 64},
                                          "");
          said.append(said.empty() ? " -> " : ", ")
              .append(!alone.refused.empty() ? std::format("refused: {}", alone.refused)
                      : alone.image          ? std::string("an image")
                                             : std::string("none yet"));
        }
        return said;
      } else
        return " -> " +
               escaped(run->commands.send_typed(line, (folder / "wave").string()));
      return {};
    };
    if (!run->views) {
      rows.row(here_too("00 " + started, folder));
    } else {
      rows.row(here_too(std::format("00 {}; {}", started, rows.quiet(frame)), folder));
      std::size_t step = 0;
      for (const std::string_view line : lines) {
        const std::string said = rows.quiet([&] {
          std::string done;
          try {
            done = act(line);
          } catch (...) {
            done = " throws " + thrown();
          }
          std::string after;
          try {
            after = frame();
          } catch (...) {
            after = "the frame throws " + thrown();
          }
          // A file's text shows quoted, as it may span lines.
          const std::size_t space = line.find(' ', 7);
          const std::string shown =
              line.starts_with("#write ") && space != std::string_view::npos
                  ? std::format(
                        "{} {}", line.substr(0, space), escaped(line.substr(space + 1)))
                  : std::string(line);
          return std::format("{:02} {}{}; {}", ++step, shown, done, after);
        });
        rows.row(here_too(said, folder));
      }
    }
    rows.quiet([&] {
      run.reset();
      stage.reset();
      return 0;
    });
  });
}

} // namespace

void cases(Bench &bench) {
  bench.check("Views.cpp/edits, undo and redo", [](Rows &rows) {
    session(rows,
            {"node add a",
             "node add b x=1",
             "undo",
             "undo",
             "redo",
             "redo",
             "redo",
             "node remove keep b",
             "undo",
             "view list"});
  });
  // A line that moved where lines go, as view close of the current view does, and the
  // projects part's view new: undo puts them back to the view they went to before it,
  // redo where the line left them, so a replay without the line goes on in the same
  // view (V08). view list marks where they go; a terminal puts that view before each
  // line typed, which the session's lines are not.
  bench.check("Views.cpp/a line that moved where lines go, undone", [](Rows &rows) {
    session(rows,
            {"view add tri ../triangle/view.vlp",
             "view switch tri",
             "view close",
             "view close",
             "view list",
             "undo",
             "view list",
             "redo",
             "view list",
             "undo",
             "view list"});
  });
  // Undo of a line that moved no lines leaves them where they go now: a line typed in
  // tri, lines switched back to the view vulpen started with, then undo in tri, as the
  // line is tri's, and they stay there.
  bench.check("Views.cpp/undo of a line that moved no lines", [](Rows &rows) {
    session(rows,
            {"view add tri ../triangle/view.vlp",
             "view switch tri",
             "tri: node add b",
             "view switch",
             "tri: undo",
             "view list"});
  });
  bench.check("Views.cpp/view save", [](Rows &rows) {
    session(rows,
            {"node add a",
             "view save",
             "undo",
             "view save force",
             "view save extra",
             "quit"});
  });
  // view list answers each host before the views it hosts, those as its manifest names
  // them, not as lines hosted them, so a restart, which hosts a view's children with it,
  // lists them alike (C01).
  bench.check("Views.cpp/view list by host", [](Rows &rows) {
    session(rows,
            {"view add a ../a/view.vlp",
             "view add b ../b/view.vlp",
             "a: view add c ../c/view.vlp",
             "c: view add d ../d/view.vlp",
             "view list",
             "a: view close c",
             "view list"});
  });
  bench.check("Views.cpp/a view hosted beside", [](Rows &rows) {
    session(rows,
            {"view add tri ../triangle/view.vlp",
             "view list",
             "tri: node add c",
             "view close tri",
             "view close force tri",
             "view list",
             "view close",
             "view add w3 ../none/view.vlp",
             "view add w4 ../wave/view.vlp"});
  });
  // Connect lines whose name is left out: two ports, three ports the first of which the
  // running view lists as written (the grammar's name left out), a name and two ports,
  // and words naming a node with no port, which the refusal suggests one for. A port in
  // a connection of another name already takes the reader into that one, and the port
  // given twice names a connection as its port.
  bench.check("Views.cpp/connect lines, a name left out", [](Rows &rows) {
    session(rows,
            {"connect wave.values probe.values",
             "connect wave.values probe.values probe.values",
             "connect again wave.values probe.values",
             "connect wave probe.values",
             "connect wave.values probe",
             "connect probe.values wave.values wave.values",
             "disconnect values",
             "connect feed wave.values probe.values",
             "node add more",
             "connect wave.values more.values",
             "connect wave.values wave.speed",
             "disconnect feed",
             "connect wave.values wave.values probe.values"});
  });
  // Param set and connect lines the running bind refuses as they run (Schedule::check):
  // a param the node reads none of, one of the wrong type, ends naming no port, and a
  // port its node reads where a connection's writer goes; then lines it takes, a value in
  // quotes as without them.
  bench.check("Views.cpp/param set and connect lines the bind checks", [](Rows &rows) {
    session(rows,
            {"param set wave nothere 1",
             "param set wave amplitude abc",
             "param set probe step 1.5",
             "param set probe step 64",
             "connect x probe.samples wave.nothere",
             "connect y probe.nothere probe.samples",
             "connect z wave.speed probe.samples",
             "param set wave amplitude 2",
             "param set wave amplitude \"3\"",
             "param set wave amplitude \"a b\""});
  });
  bench.check("Views.cpp/view show and image clear", [](Rows &rows) {
    // A line names the view it goes to; a front end names the current one for it.
    session(rows,
            {"view add tri ../triangle/view.vlp",
             "view show",
             "tri: view show",
             "tri: view show triangle.pixel",
             "tri: view show nothing.here",
             "tri: view show",
             "image clear wave.values",
             "image clear probe.nothing"});
  });
  // How many lines asked for an image of a view, which a part reads to bring back the
  // panel it shows in: each that named one does, the same one again too; none back to
  // the window, none refused, and none of a view that is not hosted.
  bench.check("Views.cpp/Views::image_asks", [](Rows &rows) {
    on_window(rows, [&](Gpu &, const Window &window) {
      const std::filesystem::path folder = planted(rows, {});
      for (const std::string_view name : {"triangle", "triangle-compute"})
        copy_built(rows.repo() / "projects" / "triangles" / name, folder / name);
      auto stage = rows.quiet([&] { return std::make_unique<Stage>(window); });
      auto run = rows.quiet(
          [&] { return std::make_unique<Session>(*stage, debug_mirror(rows)); });
      rows.quiet([&] {
        run->start(*stage, folder / "triangle" / "view.vlp");
        return 0;
      });
      for (const std::string_view line : {"view add tri ../triangle-compute/view.vlp",
                                          "tri: view show raster.canvas",
                                          "tri: view show raster.canvas",
                                          "tri: view show nothing.here",
                                          "tri: view show",
                                          "tri: view show raster.canvas"}) {
        rows.quiet([&] {
          run->commands.send_typed(line, (folder / "triangle").string());
          run->views->rebuild();
          return 0;
        });
        rows.row(std::format("{} -> {}", line, run->commands.image_asks("tri")));
      }
      rows.row(std::format("no view -> {}", run->commands.image_asks("nothing")));
      rows.quiet([&] {
        run.reset();
        stage.reset();
        return 0;
      });
    });
  });
  // What a forced close or quit force puts back of a project's files, as kept at its
  // hosting: each file changed, made or deleted since, and a file too large to keep then,
  // past kept_most, which then shrank. No GPU: the functions a session reaches them by.
  bench.check("Views.cpp/put_back, a file too large to keep", [](Rows &rows) {
    SandboxFiles files;
    const std::filesystem::path folder =
        planted(rows, {"view.vlp=version = 1", "a=1", "n/b=2", ".vulpen/c=3", "gone=4"});
    Files::save(folder / "large", std::string(kept_most + 1, 'x'));
    View view;
    view.file = folder / "view.vlp";
    const Kept kept = kept_of(files, view);
    rows.row("kept: " + kept_text(kept));
    Files::save(folder / "a", "changed");
    Files::save(folder / "made", "new");
    Files::save(folder / ".vulpen" / "c", "rewritten");
    Files::remove(folder / "gone");
    Files::save(folder / "large", "small now");
    rows.row(
        std::format("changed a, made made, removed gone, large shrank: differences [{}]",
                    joined(differences(kept, now_of(files, folder, kept)), ", ")));
    put_back(files, folder, kept, now_of(files, folder, kept));
    rows.row("put back: " + here(tree_of(folder), folder));
    // And one that grew past it since, as a clip a node records into the project.
    Files::save(folder / "a", std::string(kept_most + 1, 'x'));
    put_back(files, folder, kept, now_of(files, folder, kept));
    std::error_code gone;
    rows.row(std::format("a grew past it, put back: as it grew {}",
                         std::filesystem::file_size(folder / "a", gone) > kept_most));
  });
  // Which files a save point reads: every one as the project is hosted and at the first
  // view save, then those written since alone. One written twice in an instant, its size
  // and its time the same, is no file that stayed.
  bench.check("Views.cpp/kept_of, only what moved is read", [](Rows &rows) {
    struct Counted final : SandboxFiles {
      std::string read(std::string_view file) override {
        named.push_back(std::filesystem::path(file).filename().string());
        return SandboxFiles::read(file);
      }
      std::string said() {
        std::ranges::sort(named);
        return std::format("read [{}]", joined(std::exchange(named, {}), ", "));
      }
      using SandboxFiles::save;
      void save(std::string_view file, std::string_view text) override {
        wrote.push_back(std::filesystem::path(file).filename().string());
        SandboxFiles::save(file, text);
      }
      std::string written() {
        std::ranges::sort(wrote);
        return std::format("wrote [{}]", joined(std::exchange(wrote, {}), ", "));
      }
      std::vector<std::string> named;
      std::vector<std::string> wrote;
    } files;
    const std::filesystem::path folder =
        planted(rows, {"view.vlp=version = 1", "a=1", "n/b=2"});
    const auto hour =
        std::filesystem::file_time_type::clock::now() - std::chrono::hours(1);
    std::filesystem::last_write_time(folder / "a", hour);
    std::filesystem::last_write_time(folder / "n" / "b", hour);
    View view;
    view.file = folder / "view.vlp";
    Kept kept = kept_of(files, view);
    rows.row("hosted: " + files.said());
    const auto save = [&] {
      Files::save(view.file, "version = 1");
      Kept now = kept_of(files, view, kept, stamp(view.file));
      carry(kept, now);
      kept = std::move(now);
      return files.said();
    };
    rows.row("saved: " + save());
    rows.row("saved again: " + save());
    const auto differ = [&] {
      const std::vector<std::string> now = differences(kept, now_of(files, folder, kept));
      return std::format("{}; differences [{}]", files.said(), joined(now, ", "));
    };
    rows.row("compared: " + differ());
    Files::save(folder / "a", "3");
    rows.row("a written: " + differ());
    rows.row("saved: " + save());
    const auto then = stamp(folder / "a");
    Files::save(folder / "a", "4");
    std::filesystem::last_write_time(folder / "a", then);
    rows.row("a written in the same instant: " + differ());
    put_back(files, folder, kept, now_of(files, folder, kept));
    rows.row(
        std::format("put back: {}; {}", files.written(), here(tree_of(folder), folder)));
    // One made since is known by its name alone. One that stayed through every save is
    // kept by the text its first read took, which each save point hands to the next
    // (carry): written now, it is put back as it was hosted, and it alone is written.
    files.said();
    Files::save(folder / "made", "6");
    rows.row("made made: " + differ());
    Files::save(folder / "n" / "b", "5");
    rows.row("b written, which no save read again: " + differ());
    put_back(files, folder, kept, now_of(files, folder, kept));
    rows.row(
        std::format("put back: {}; {}", files.written(), here(tree_of(folder), folder)));
  });
  // What is no project keeps no save point (A03): an app beside the library, whose folder
  // is there, and a project whose folder is gone.
  bench.check("Views.cpp/kept_of, a view that is no project", [](Rows &rows) {
    SandboxFiles files;
    const auto said = [&](const std::filesystem::path &manifest) {
      View view;
      view.file = manifest;
      const Kept kept = kept_of(files, view);
      return std::format("there {}, past {}; {}", kept.there, kept.past, kept_text(kept));
    };
    rows.row("the cli, an app beside the library: " +
             said(rows.repo() / "src/runtime/recipes/vulpen/cli/view.vlp"));
    const std::filesystem::path folder = planted(rows, {"view.vlp=version = 1", "a=1"});
    rows.row("a project: " + said(folder / "view.vlp"));
    rows.row("a project whose folder is gone: " + said(folder / "gone" / "view.vlp"));
  });
  // How a save point moved between two saves, which the step of the second holds, as
  // Views::save takes it (A03: what moved, never a copy of the project): a file changed
  // by both its texts, one deleted or made by its one, one that stayed not at all, and a
  // folder gone or made. Then the save undone and done again, and what a forced close
  // puts back of it: nothing, where a file that stayed once counted as deleted by the
  // save, went from the save point at the redo, and was deleted as one made since.
  bench.check("Views.cpp/save_point_move, a save undone and done again", [](Rows &rows) {
    SandboxFiles files;
    const std::filesystem::path folder = planted(
        rows, {"view.vlp=version = 1", "a=1", "b=2", "gone=4", "old/c=7", "n/d=8"});
    const auto hour =
        std::filesystem::file_time_type::clock::now() - std::chrono::hours(1);
    for (const char *const file : {"a", "b", "gone", "old/c", "n/d"})
      std::filesystem::last_write_time(folder / file, hour);
    View view;
    view.file = folder / "view.vlp";
    Kept kept = kept_of(files, view);
    const auto save = [&] {
      Files::save(view.file, "version = 1");
      Kept now = kept_of(files, view, kept, stamp(view.file));
      KeptMove by = save_point_move(kept, now);
      carry(kept, now);
      kept = std::move(now);
      return by;
    };
    const auto side = [](const KeptFile &file) {
      return file.text ? *file.text : std::string("none");
    };
    const auto moved = [&](const KeptMove &by) {
      std::vector<std::string> said;
      for (const auto &[path, sides] : by.files)
        said.push_back(std::format("{} {} -> {}", path, side(sides[0]), side(sides[1])));
      for (const auto &[held, there] : by.folders)
        said.push_back(std::format("{} {} -> {}",
                                   held,
                                   there[0] ? "there" : "none",
                                   there[1] ? "there" : "none"));
      return std::format("[{}]", joined(said, ", "));
    };
    const auto holds = [&] {
      std::vector<std::string> said;
      for (const auto &[path, file] : kept.files)
        said.push_back(std::format("{}={}", path, side(file)));
      return std::format(
          "[{}]; folders [{}]", joined(said, ", "), joined(kept.folders, ", "));
    };
    rows.row("the first save moved " + moved(save()));
    Files::save(folder / "b", "3");
    Files::remove(folder / "gone");
    Files::save(folder / "made", "5");
    Files::remove(folder / "old" / "c"); // which takes the folder it emptied
    Files::make(folder / "new");
    const KeptMove by = save();
    rows.row("b changed, gone and old/ deleted, made and new/ made, saved: moved " +
             moved(by));
    rows.row("it keeps " + holds());
    move_save_point(kept, by, false);
    rows.row("undone, it keeps " + holds());
    move_save_point(kept, by, true);
    rows.row("done again, it keeps " + holds());
    rows.row(std::format("differences [{}]",
                         joined(differences(kept, now_of(files, folder, kept)), ", ")));
    put_back(files, folder, kept, now_of(files, folder, kept));
    rows.row("put back: " + here(tree_of(folder), folder));
  });
  // Files nodes wrote since: one a param names beside its node's folder or in it stays and
  // is no work a close loses; one no param names goes, and so does one in the folder of a
  // node made since, and one named outside the project is none of its files. One named
  // that was there is the project's, as the picture a node reads, and is put back.
  bench.check("Views.cpp/put_back, files a param names", [](Rows &rows) {
    SandboxFiles files;
    const std::filesystem::path folder =
        planted(rows, {"view.vlp=version = 1", "save/Save.cpp=1", "photo.png=2"});
    View view;
    view.file = folder / "view.vlp";
    const auto node = [&](const char *name, std::vector<Param> params) {
      view.nodes.push_back({.name = name, .params = std::move(params)});
    };
    node("save",
         {{"file", "../out.csv"}, {"also", "own.csv"}, {"read", "../photo.png"}});
    node("shot", {{"file", "shot.png"}, {"far", "../../far.png"}});
    const Kept kept = kept_of(files, view);
    for (const char *const made :
         {"out.csv", "other.csv", "save/own.csv", "shot/shot.png", "photo.png"})
      Files::save(folder / made, "made");
    const Kept now = unasked_now(files, view, kept);
    rows.row(std::format("differences [{}]", joined(differences(kept, now), ", ")));
    put_back(files, folder, kept, now);
    rows.row("put back: " + here(tree_of(folder), folder));
  });
  // A project past the bytes one keeps: none of it is read, nor is any file deleted as
  // one made since.
  bench.check("Views.cpp/put_back, a project too large to keep", [](Rows &rows) {
    SandboxFiles files;
    const std::filesystem::path folder =
        planted(rows, {"view.vlp=version = 1", "a=1", "n/b=2"});
    View view;
    view.file = folder / "view.vlp";
    const Kept whole = kept_of(files, view, {}, unsure, 13);
    rows.row(std::format("13 bytes, 13 kept: past {}; {}", whole.past, kept_text(whole)));
    const Kept kept = kept_of(files, view, {}, unsure, 12);
    rows.row(std::format("12 kept: past {}; {}", kept.past, kept_text(kept)));
    Files::save(folder / "a", "changed");
    rows.row(std::format("a changed: differences [{}]",
                         joined(differences(kept, now_of(files, folder, kept)), ", ")));
    put_back(files, folder, kept, now_of(files, folder, kept));
    rows.row("put back: " + here(tree_of(folder), folder));
  });
  // A project holding a link out of it, which bench.py plants, as no bench file makes a
  // link (RA04): what is kept of it, and what a forced close leaves of the folder the
  // link leads to, whose files are none of the project's (9i).
  bench.check("Views.cpp/put_back, a link out of the project", [](Rows &rows) {
    const std::filesystem::path linked = rows.root() / "fixtures" / "linked";
    std::error_code missing;
    if (!std::filesystem::is_symlink(linked / "project" / "out", missing)) {
      rows.row("?? needs a link: bench.py plants <root>/fixtures/linked/ where one can "
               "be made");
      return;
    }
    SandboxFiles files;
    const std::filesystem::path project = linked / "project";
    const std::filesystem::path outside = linked / "outside";
    View view;
    view.file = project / "view.vlp";
    try {
      const Kept kept = kept_of(files, view);
      rows.row("kept: " + kept_text(kept));
      Files::save(outside / "x", "changed outside");
      Files::save(outside / "made", "made outside");
      rows.row(
          std::format("outside: x changed, made made: differences [{}]",
                      joined(differences(kept, now_of(files, project, kept)), ", ")));
      put_back(files, project, kept, now_of(files, project, kept));
      rows.row("put back, the folder the link leads to: " +
               here(tree_of(outside), linked));
    } catch (...) {
      rows.row("throws " + here(thrown(), linked));
    }
    // As bench.py planted it, for a second pass in the process.
    if (std::filesystem::exists(outside / "made", missing))
      Files::remove(outside / "made");
    Files::save(outside / "x", "outside");
  });
  bench.leaves_out("Views.cpp/put_back, a link out of the project",
                   "threads",
                   "bench.py plants its one fixture in the root, above the folder "
                   "each of two threads at once gets");
  // A view beside one taking its window, as the ide presents a project. The triangle is
  // hosted as raster, the name of the node of triangle-compute whose canvas its screen
  // shows, so a connection from a node takes no view's window by its name alone. Then
  // the screen shows raster's window instead; raster rests while that goes unread, and
  // so does a view it hosts; and the view that presented it keeps the window once it
  // no longer does, until it closes. A project's own line may not take it (F-416).
  bench.check("Views.cpp/frames, a view beside taking the window", [](Rows &rows) {
    framed(rows,
           {},
           {"view add raster ../triangle/view.vlp",
            "view add tc ../triangle-compute/view.vlp",
            "tc: view show raster.canvas",
            "tc: view show",
            "tc: disconnect canvas",
            "tc: connect refused raster: screen.picture",
            "#connect tc show raster: screen.picture",
            "#unread tc/screen/picture",
            "raster: view add inner ../triangle-points/view.vlp",
            "#read tc/screen/picture",
            "tc: disconnect show",
            "view close force tc"});
  });
  // A view that read a key pressed, handed the pointer, rests only once it is let go,
  // which it reads too; a key pressed in tc, which presents it, keeps it awake no longer
  // (F-436).
  bench.check("Views.cpp/frames, a view at rest once its key is let go", [](Rows &rows) {
    framed(rows,
           {},
           {"view add raster ../triangle/view.vlp",
            "view add tc ../triangle-compute/view.vlp",
            "tc: disconnect canvas",
            "#connect tc show raster: screen.picture",
            "#press raster s",
            "#unread tc/screen/picture",
            "#release s",
            "#press tc s"});
  });
  // What the window shows does not rest (F-412). tc presents raster and holds the window,
  // as the ide does with a project; then rc, beside both, takes raster's window too, as a
  // second app would. No connection takes tc's window, so no read of
  // one could keep it awake: it runs on, and so raster does, which tc reads.
  bench.check("Views.cpp/frames, what the window shows does not rest", [](Rows &rows) {
    framed(rows,
           {},
           {"view add tc ../triangle-compute/view.vlp",
            "view add raster ../triangle/view.vlp",
            "view add rc ../ray-cubes/view.vlp",
            "tc: disconnect canvas",
            "#connect tc show raster: screen.picture",
            "rc: disconnect picture",
            "#connect rc shown raster: screen.picture",
            "#unread rc/screen/picture",
            "#read rc/screen/picture"});
  });
  // Every view that takes a view's window gets its draws (F-413). tc and rc both take
  // raster's, each into an image of its own; rc, which rests beside tc, runs while a view
  // asks for an image of it, and then raster's draw goes into both images, before the
  // work of either.
  bench.check("Views.cpp/frames, two views taking one window", [](Rows &rows) {
    framed(rows,
           {},
           {"view add raster ../triangle/view.vlp",
            "view add tc ../triangle-compute/view.vlp",
            "view add rc ../ray-cubes/view.vlp",
            "tc: disconnect canvas",
            "#connect tc show raster: screen.picture",
            "rc: disconnect picture",
            "#connect rc shown raster: screen.picture",
            "#image tc rc/tone.picture",
            "#image tc rc/tone.picture",
            "tc: disconnect show",
            "#image tc rc/tone.picture"});
  });
  // As a frame cooks, a view resting wakes before it cooks once a view that cooked before
  // it reads its window, as the ide's pane does a project's in the frame that shows its
  // desk, and so does the view it hosts, which rested as it did. tc hosted again comes
  // after raster and cooks after it, so its read wakes raster only at the next pull.
  bench.check("Views.cpp/frames, a view woken as a frame cooks", [](Rows &rows) {
    framed(rows,
           {},
           {"view add tc ../triangle-compute/view.vlp",
            "view add raster ../triangle/view.vlp",
            "raster: view add inner ../triangle-points/view.vlp",
            "tc: disconnect canvas",
            "#connect tc show raster: screen.picture",
            "#unread tc/screen/picture",
            "#wake tc/screen/picture",
            "view close force tc",
            "view add tc ../triangle-compute/view.vlp",
            "tc: disconnect canvas",
            "#connect tc show raster: screen.picture",
            "#unread tc/screen/picture",
            "#wake tc/screen/picture"});
  });
  // Work no view save kept, over a restart and a second one: what each project's files
  // held at its last save stays its save point (F-414), so the lines set aside are the
  // same after as before, view close refuses, and view close force puts the files back;
  // a view saved between keeps what it saved. And the image a view shows in its window's
  // place shows again (F-415), named to a view its schedule is not made of yet.
  bench.check("Views.cpp/frames, unsaved work over a restart", [](Rows &rows) {
    framed(rows,
           {},
           {"view add raster ../triangle/view.vlp",
            "view add tc ../triangle-compute/view.vlp",
            "raster: param set triangle frames_per_turn 300",
            "raster: view add inner ../triangle-points/view.vlp",
            "#write triangle/made/new.txt by hand: 5:",
            "tc: param set raster frames_per_turn 100",
            "tc: view show raster.canvas",
            "#aside",
            "#restart",
            "#aside",
            "view close raster",
            "tc: view save",
            "tc: view show nothing.here",
            "#restart",
            "#aside",
            "view close raster",
            "view close force raster",
            "view close tc",
            "view close tc"},
           Level::warn);
  });
  // Unsaved work whose lines need an order of their own: a node listed before the one it
  // is inside, both new, and a view named as a node that went, beside a value a line
  // carries; and a value no line carries, written by hand, which leaves the manifest.
  bench.check("Views.cpp/frames, unsaved work in an order of its own", [](Rows &rows) {
    framed(rows,
           {},
           {"view add raster ../triangle/view.vlp",
            "raster: param set triangle frames_per_turn 300",
            "raster: node add g",
            "raster: node add g.a",
            "raster: node move g.a triangle",
            "#aside",
            "raster: node add old",
            "raster: view save",
            "raster: node remove keep old",
            "raster: view add old ../triangle-points/view.vlp",
            "#aside",
            "#write triangle/view.vlp [manifest]\nversion = 1\n\n[node \"g\"]\n"
            "param = text=say \"hi\" now\n",
            "#reload triangle",
            "#aside"},
           Level::warn);
  });
  // view close refuses while a node of the view, or of a view it hosts however deep,
  // holds work, naming each hold (Edits::let_go); the hold of a view that does not go
  // with it, beside it or its host, keeps no close back: it warns once that the view
  // runs, as each close does, and the same line again closes it.
  bench.check("Views.cpp/frames, view close while a node holds work", [](Rows &rows) {
    framed(rows,
           {},
           {"view add raster ../triangle/view.vlp",
            "raster: view add inner ../triangle-points/view.vlp",
            "view add tc ../triangle-compute/view.vlp",
            "#hold inner/editor a.txt",
            "view close tc",
            "view close tc",
            "#hold inner/editor a.txt",
            "view close raster",
            "#hold raster/editor b.txt",
            "view close inner",
            "view close inner",
            "#hold raster/editor b.txt",
            "view close raster",
            "view close force raster"});
  });
  // A forced close the views refuse, as a recipe of the host is broken on disk since,
  // puts no file back: once the recipe is whole a plain close still names the file no
  // save kept, and the forced one goes on.
  bench.check("Views.cpp/frames, a forced close refused", [](Rows &rows) {
    const std::string join = "recipes/vulpen/library/ide/join/view.vlp ";
    framed(rows,
           {"recipes/custom/app/view.vlp=[manifest]\nversion = 1\n\n[node \"a\"]\n"
            "recipe = join\n"},
           {"view add raster ../triangle/view.vlp",
            "raster: param set triangle frames_per_turn 300",
            "#write " + join + "[manifest",
            "view close force raster",
            "#aside",
            "#write " + join + "[manifest]\nversion = 1\n\n[node \"join\"]\n",
            "view close raster",
            "view close force raster"},
           Level::error,
           {"join"},
           "recipes/custom/app/view.vlp");
  });
  // No line gives the last node reading the terminal other code to run, nor removes it;
  // its other words are the person's to set, and another reading it too frees them all.
  bench.check("Views.cpp/frames, the last node reading the terminal", [](Rows &rows) {
    framed(rows,
           {},
           {"#terminal /probe",
            "node set probe operator=Wave",
            "#terminal /probe",
            "node remove keep probe",
            "#terminal /probe",
            "node set probe log=error",
            "#terminal /probe",
            "node set wave operator=Wave",
            "#terminal /wave",
            "node set probe operator=Probe"});
  });
  // Views closed, and where the lines that went to one go then. A view beside one that
  // goes keeps its connections from others. An app's view, which a plain view save
  // leaves; two apps of one recipes' folder share the name it builds by. The current view
  // closed, its lines go on to the project hosted before it, past an app. A line that
  // names its view and no other closes that one, wherever lines go.
  bench.check("Views.cpp/frames, views closed and where lines go", [](Rows &rows) {
    framed(rows,
           {"recipes/vulpen/library",
            "recipes/custom/app/view.vlp=[manifest]\nversion = 1\n",
            "recipes/custom/app2/view.vlp=[manifest]\nversion = 1\n"},
           {"view add raster ../triangle/view.vlp",
            "view add app ../recipes/custom/app/view.vlp",
            "view add tc ../triangle-compute/view.vlp",
            "tc: disconnect canvas",
            "#connect tc show raster: screen.picture",
            "view add w3 ../none/view.vlp",
            "view close force w3",
            "app: view save",
            "view add app2 ../recipes/custom/app2/view.vlp",
            "view switch tc",
            "view close force tc",
            "view list",
            "view close nothere",
            "view add tc ../triangle-compute/view.vlp",
            "view switch raster",
            "tc: view close",
            "tc: view close",
            "view close",
            "view close"});
  });
  // A live build's reload: the view the build tree mirrors by the name given, its
  // manifest read again once an editor changed it, with the edits since it last held the
  // view over it; a manifest that does not load leaves the running graph; one as read
  // rebuilds as it is, taking what the build made.
  bench.check("Views.cpp/frames, a reload after a live build", [](Rows &rows) {
    framed(rows,
           {},
           {"view add raster ../triangle/view.vlp",
            "raster: node add a",
            "#write triangle/view.vlp [manifest]\nversion = 1\n\n[node \"triangle\"]\n"
            "vertex_count = 3\nparam = frames_per_turn=600\n\n[node \"extra\"]\n",
            "#reload triangle",
            "#write triangle/view.vlp [node",
            "#reload triangle",
            "#reload wave"});
  });
  // A project's manifest written by hand after a line: undo of the line is refused till
  // it is read again, and then leaves what the hand wrote, a node and a param, as redo
  // does; a param the hand set over the line's stays the hand's (F-428, RA04).
  bench.check("Views.cpp/frames, undo beside a manifest written by hand", [](Rows &rows) {
    const auto written = [](std::string_view params, std::string_view more) {
      return std::format("#write triangle/view.vlp [manifest]\nversion = 1\n\n"
                         "[node \"triangle\"]\nvertex_count = 3\n{}{}",
                         params,
                         more);
    };
    const std::string before = written("param = frames_per_turn=600\n", "");
    const std::string beside =
        written("param = frames_per_turn=300\nparam = hand=1\n", "\n[node \"extra\"]\n");
    const std::string over = written("param = frames_per_turn=900\n", "");
    framed(rows,
           {},
           {before,
            "view add raster ../triangle/view.vlp",
            "raster: param set triangle frames_per_turn 300",
            beside,
            "raster: undo",
            "#text triangle/view.vlp",
            "#reload triangle",
            "raster: undo",
            "#text triangle/view.vlp",
            "raster: redo",
            "#text triangle/view.vlp",
            over,
            "#reload triangle",
            "raster: undo",
            "#text triangle/view.vlp"});
  });
  // A param, a connection and a node taken out of a project's manifest and brought back
  // by undo come with the comments a person wrote there (F-432).
  bench.check("Views.cpp/frames, undo brings back what is written there", [](Rows &rows) {
    framed(rows,
           {},
           {"#write triangle/view.vlp [manifest]\nversion = 1\n\n# what it draws\n"
            "[node \"triangle\"]\nvertex_count = 3\n# a turn\n"
            "param = frames_per_turn=600  # frames\n",
            "view add raster ../triangle/view.vlp",
            "raster: param unset triangle frames_per_turn",
            "#text triangle/view.vlp",
            "raster: undo",
            "#text triangle/view.vlp",
            "raster: node remove keep triangle",
            "#text triangle/view.vlp",
            "raster: undo",
            "#text triangle/view.vlp"});
  });
  // Undo of a close while the view's manifest does not read: refused, the step kept, so
  // undo brings the view back once it reads (F-430); and redo of the line that hosted it.
  bench.check("Views.cpp/frames, undo of a close its file refuses", [](Rows &rows) {
    const std::string reads = "#write triangle/view.vlp [manifest]\nversion = 1\n\n"
                              "[node \"triangle\"]\nvertex_count = 3\n"
                              "param = frames_per_turn=600\n";
    const std::string broken = "#write triangle/view.vlp [node";
    framed(rows,
           {},
           {"view add raster ../triangle/view.vlp",
            "view close raster",
            "view close raster",
            broken,
            "undo",
            reads,
            "undo",
            "undo",
            broken,
            "redo",
            reads,
            "redo",
            "redo"});
  });
  // An app's manifest read again: the view as it ran from the file read before, as
  // lines over the file as it is now, reloaded by the name the apps build by. A node gone
  // took a reader of ab in its place, and the file changed cd beside it, as by hand: cd
  // stays as the file holds it, and ab, as the view changed it, runs after it.
  bench.check("Views.cpp/frames, an app's manifest read again", [](Rows &rows) {
    std::string nodes = "[manifest]\nversion = 1\n";
    for (const char *const node : {"a", "b", "c", "d"})
      nodes += std::format("\n[node \"{}\"]\nrecipe = join\n", node);
    nodes += "\n[connection \"ab\"]\nfrom = a.items\nto   = b.first\nto   = c.first\n\n"
             "[connection \"cd\"]\nfrom = c.items\n";
    framed(rows,
           {"recipes/custom/app/view.vlp=" + nodes + "to   = d.first\n"},
           {"view add app ../recipes/custom/app/view.vlp",
            "app: node remove keep b",
            "#connections app",
            "#write recipes/custom/app/view.vlp " + nodes + "to   = d.second\n",
            "#reload library",
            "#connections app"},
           Level::warn,
           {"join"});
  });
  // An app's manifest changed so that a node takes the name of the view a command hosted
  // in it, as the ide in the cli: refused, both running on, till it reads well again.
  bench.check("Views.cpp/frames, an edit that would close a hosted view", [](Rows &rows) {
    const std::string head =
        "#write recipes/vulpen/app/view.vlp [manifest]\nversion = 1\n"
        "\n[node \"a\"]\nrecipe = join\n\n[node \"";
    framed(rows,
           {"recipes/vulpen/app/view.vlp=[manifest]\nversion = 1\n",
            "recipes/vulpen/panel/view.vlp=[manifest]\nversion = 1\n\n[node \"b\"]\n"
            "recipe = join\n"},
           {"view add app ../recipes/vulpen/app/view.vlp",
            "app: view add panel ../recipes/vulpen/panel/view.vlp",
            head + "panel\"]\nrecipe = join\n",
            "#reload library",
            head + "c\"]\nrecipe = join\n",
            "#reload library"},
           Level::error,
           {"join"});
  });
  // A picture of a person's shows while a view runs that is none of vulpen's own apps:
  // not in the app started alone, nor beside a project resting as the panel that takes
  // its window reads nothing; the project shown again, or a part run as a view, is one.
  bench.check("Views.cpp/frames, apps alone and pictures of a person's", [](Rows &rows) {
    const std::string head = "[manifest]\nversion = 1\n";
    framed(rows,
           {"recipes/vulpen/app/view.vlp=" + head,
            "recipes/vulpen/panel/view.vlp=" + head + "\n[node \"b\"]\nrecipe = join\n"},
           {"#pictured",
            "view add panel ../recipes/vulpen/panel/view.vlp",
            "#pictured",
            "view add raster ../triangle/view.vlp",
            "#connect panel show raster: b.first",
            "#pictured",
            "#unread panel/b/first",
            "#pictured",
            "#read panel/b/first",
            "#pictured",
            "view close raster",
            "view close raster",
            "#pictured",
            "view add part ../recipes/vulpen/library/ide/join/view.vlp",
            "#pictured"},
           Level::error,
           {"join"},
           "recipes/vulpen/app/view.vlp");
  });
  // An image shown in a view's window's place runs only the nodes it needs, back along
  // the connections: ray-cubes' tone, which the rays' dispatches before it feed; the
  // fail-loud view's paint, a draw another node samples; and an image its C++ fills,
  // cleared.
  bench.check("Views.cpp/frames, images shown and cleared", [](Rows &rows) {
    framed(rows,
           {},
           {"view add rc ../ray-cubes/view.vlp",
            "rc: view show tone.picture",
            "rc: view show",
            "view add m ../mistakes/view.vlp",
            "m: view show paint.color",
            "m: image clear picture.picture",
            "m: view show"});
  });
  // Another view's image, as a graph's box asks for it (Cook::preview): none in the
  // frame it is first asked, as the passes gather with the view asked of first from the
  // next, then its slot; each pair once a frame however often it asks, and a second view
  // asking gets its own; a view's own image and a view not hosted answer none. ray-cubes
  // rests beside tc, which presents raster, as nothing shows it, but runs while a view
  // asks for its image, and rests again once none does.
  bench.check("Views.cpp/frames, another view's image asked", [](Rows &rows) {
    framed(rows,
           {},
           {"view add raster ../triangle/view.vlp",
            "view add tc ../triangle-compute/view.vlp",
            "tc: disconnect canvas",
            "#connect tc show raster: screen.picture",
            "view add rc ../ray-cubes/view.vlp",
            "#image tc rc/tone.picture",
            "#image tc rc/tone.picture, raster rc/tone.picture, tc rc/tone.picture",
            "#image tc rc/tone.picture, raster rc/tone.picture",
            "#image rc rc/tone.picture, tc nothere/tone.picture",
            "view close rc",
            "view close rc",
            "#image tc rc/tone.picture"});
  });
  // An image of a view that needs the view asking first, as it hosts it, or asks for the
  // asker's image in turn, is refused, as its passes cannot come first: none, said once
  // as the refusal begins. Of two views asking each other, the one asking already keeps
  // its image; the other's ask goes through once it no longer does. A view asked of runs
  // while its host rests: inner, the fail-loud view hosted by rc, which rests beside tc
  // presenting raster.
  bench.check("Views.cpp/frames, an image asked round a cycle", [](Rows &rows) {
    framed(rows,
           {},
           {"view add raster ../triangle/view.vlp",
            "view add tc ../triangle-compute/view.vlp",
            "tc: disconnect canvas",
            "#connect tc show raster: screen.picture",
            "view add rc ../ray-cubes/view.vlp",
            "rc: view add inner ../mistakes/view.vlp",
            "#image inner rc/tone.picture",
            "#image inner rc/tone.picture",
            "#image tc inner/paint.color",
            "#image tc inner/paint.color",
            "#image tc rc/tone.picture, rc tc/raster.canvas",
            "#image tc rc/tone.picture, rc tc/raster.canvas",
            "#image rc tc/raster.canvas",
            "#image rc tc/raster.canvas",
            "#image rc tc/raster.canvas"},
           Level::warn);
  });
  // The view a view hosts, inner, the fail-loud view hosted by rc, refused rc's tone
  // drawn alone, as rc needs it first, and refused a node of its own view as for any
  // view; rc's tone's image asked by inner twice in one frame, refused, said once, and
  // twice again the frame after, said no more.
  bench.check("Views.cpp/frames, a view refused twice and alone", [](Rows &rows) {
    framed(rows,
           {},
           {"view add rc ../ray-cubes/view.vlp",
            "rc: view add inner ../mistakes/view.vlp",
            "#alone inner rc/tone, inner inner/paint",
            "#image inner rc/tone.picture, inner rc/tone.picture",
            "#image inner rc/tone.picture, inner rc/tone.picture"},
           Level::warn);
  });
  for (const char *const id : {"Views.cpp/edits, undo and redo",
                               "Views.cpp/a line that moved where lines go, undone",
                               "Views.cpp/undo of a line that moved no lines",
                               "Views.cpp/view save",
                               "Views.cpp/view list by host",
                               "Views.cpp/a view hosted beside",
                               "Views.cpp/view show and image clear",
                               "Views.cpp/connect lines, a name left out",
                               "Views.cpp/param set and connect lines the bind checks",
                               "Views.cpp/frames, a view beside taking the window",
                               "Views.cpp/frames, a view woken as a frame cooks",
                               "Views.cpp/frames, views closed and where lines go",
                               "Views.cpp/frames, what the window shows does not rest",
                               "Views.cpp/frames, a view at rest once its key is let go",
                               "Views.cpp/frames, two views taking one window",
                               "Views.cpp/frames, unsaved work over a restart",
                               "Views.cpp/frames, unsaved work in an order of its own",
                               "Views.cpp/frames, view close while a node holds work",
                               "Views.cpp/frames, the last node reading the terminal",
                               "Views.cpp/frames, a forced close refused",
                               "Views.cpp/frames, a reload after a live build",
                               "Views.cpp/frames, undo beside a manifest written by hand",
                               "Views.cpp/frames, undo brings back what is written there",
                               "Views.cpp/frames, undo of a close its file refuses",
                               "Views.cpp/frames, an app's manifest read again",
                               "Views.cpp/frames, an edit that would close a hosted view",
                               "Views.cpp/frames, apps alone and pictures of a person's",
                               "Views.cpp/frames, images shown and cleared",
                               "Views.cpp/frames, another view's image asked",
                               "Views.cpp/frames, an image asked round a cycle",
                               "Views.cpp/frames, a view refused twice and alone"}) {
    carries_layer(bench, id);
    takes_the_main_thread(bench, id);
    bench.leaves_out(id,
                     "odd",
                     "the odd build lays its containers out otherwise "
                     "(_GLIBCXX_DEBUG), so the debug build's node modules do not "
                     "load into it");
  }
}

} // namespace VP::bench
