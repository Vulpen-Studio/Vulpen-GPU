// The schedule's cases. It runs past 1200 lines (CPP12): each case plants a view, runs it
// and shows it by the same few functions above them, which a split would hand around.
#include "runtime/Schedule.cpp"

#include "baseclasses/Passes.h"
#include "tools/bench/Bench.h"
#include "tools/bench/Gpu.h"
#include "tools/bench/Stage.h"
#include "tools/bench/Worlds.h"

#include <array>
#include <chrono>
#include <filesystem>
#include <format>
#include <limits>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// runtime/Schedule.cpp, with Checks.cpp and Binder.cpp, the three files of one class:
// the schedule of every project of the tree, and of the fail-loud test's view, built as
// a run builds them (Runtime::start), headless on lavapipe (bench/Gpu.h), its nodes'
// code loaded from the debug build's mirror as a dev build loads it. A row per node: its
// problem, as the graph shows it, or what it binds; then its passes; then frames cooked
// and run, and each node's problem after them (A02, V10). The mistakes' rows are the
// refusals Checks words.

namespace VP::bench {

struct ScheduleBound {
  using type = std::vector<Bound> Schedule::*;
  friend constexpr type reach(ScheduleBound);
};
template struct Reach<ScheduleBound, &Schedule::_bound>;

namespace {

std::string shown_cost(const Cost &cost) {
  if (cost.problem.empty())
    return std::format("{}: cooks {}, runs {}", cost.node, cost.cooks, cost.runs);
  return std::format("{}: {} {}",
                     cost.node,
                     cost.waits   ? "waits,"
                     : cost.warns ? "warns,"
                                  : "left out,",
                     escaped(cost.problem));
}

std::string shown_pass(const Pass &pass) {
  if (pass.bind_point == VK_PIPELINE_BIND_POINT_COMPUTE)
    return std::format("dispatch of {} groups, reads {}, writes {}{}",
                       pass.groups,
                       pass.reads.size(),
                       pass.writes.size(),
                       pass.stores ? ", stores" : "");
  // A count the GPU adds up reaches the draw through its indirect command; a count
  // C++ writes, through the buffer's used length.
  const std::string instances =
      pass.indirect    ? std::string("instances counted on the GPU")
      : pass.instances ? std::string("counted instances")
                       : std::format("{} instances", pass.instance_count);
  return std::format("draw of {} vertices, {}{}{}",
                     pass.vertex_count,
                     instances,
                     pass.offscreen ? ", into an image" : ", into the window",
                     pass.pipeline ? "" : ", no pipeline");
}

// A port as the graph and the menus read it (Schedule::ports): its kind, which way, what
// it holds, whether a connection or its C++ joins it, and the loose ports alike.
std::string shown_port(const NodePort &port) {
  return std::format("{}.{}: {} {} {}{}{}",
                     port.node,
                     port.name,
                     port.kind,
                     port.writes ? "written" : "read",
                     port.holds.empty() ? "-" : port.holds,
                     port.joined ? ", joined" : "",
                     port.alike.empty() ? std::string()
                                        : ", alike " + joined(port.alike));
}

// The view's schedules as built, then after three frames cooked and run, a row each, and
// what the log said of a cook, as an operator that stops, which no cost holds; with a
// manifest beside, its view hosted too, as view add hosts a project, whose nodes wait
// for a live build.
std::vector<std::string> scheduled(Stage &stage,
                                   const std::filesystem::path &mirror,
                                   const std::filesystem::path &manifest,
                                   const std::filesystem::path &beside = {},
                                   std::vector<std::size_t> *zeroed = nullptr) {
  std::vector<std::string> said;
  Session session(stage, mirror);
  std::optional<Views> &views = session.views;
  try {
    session.start(stage, manifest);
    if (!beside.empty()) {
      session.commands.send_typed("view add " + beside.string(),
                                  manifest.parent_path().string());
      views->rebuild();
    }
  } catch (const std::exception &) {
    said.push_back("not built: " + thrown());
    return said;
  }
  for (const Schedule *const schedule : views->schedules()) {
    said.push_back(std::format(
        "a schedule, ok {}, {} nodes", schedule->ok(), schedule->costs().size()));
    for (const Cost &cost : schedule->costs())
      said.push_back("node " + shown_cost(cost));
    for (const NodePort &port : schedule->ports())
      said.push_back("port " + shown_port(port));
  }
  std::vector<Pass> passes;
  views->gather(passes);
  for (const Pass &pass : passes)
    said.push_back("pass " + shown_pass(pass));
  std::string ran = "done";
  // A frame holds what the log said since the one before: the first what the bind said,
  // which the costs above show.
  std::vector<std::string> cooked;
  const auto heard = [&] {
    for (const Logged &each : session.commands.log())
      if (each.level <= Level::warn)
        cooked.push_back("a cook said " + each.text);
  };
  try {
    for (std::uint64_t frame = 0; frame < 3; ++frame) {
      stage.engine.wait();
      views->rebuild();
      session.ports.frame();
      session.commands.frame();
      if (frame > 0)
        heard();
      std::vector<VkBuffer> clears;
      std::vector<Copy> copies;
      for (Schedule *const schedule : views->schedules()) {
        schedule->cook(frame, static_cast<double>(frame) / 60, {64, 64});
        for (const VkBuffer buffer : schedule->take_clears())
          clears.push_back(buffer);
        for (const Copy &copy : schedule->take_copies())
          copies.push_back(copy);
      }
      if (zeroed)
        zeroed->push_back(clears.size());
      passes.clear();
      views->gather(passes);
      stage.engine.run(clears,
                       copies,
                       passes,
                       frame,
                       static_cast<double>(frame) / 60,
                       {0, 0},
                       {64, 64});
    }
    stage.engine.wait();
    session.commands.frame();
    heard();
  } catch (...) {
    ran = thrown();
  }
  said.push_back("three frames -> " + ran);
  said.insert(said.end(), cooked.begin(), cooked.end());
  for (const Schedule *const schedule : views->schedules())
    for (const Cost &cost : schedule->costs())
      said.push_back("after them, node " + shown_cost(cost));
  views.reset();
  return said;
}

// On a window of Xvfb's, as a run of a view that draws opens one, so its draws are
// scheduled into it as they are in a run.
void every_view(Rows &rows, const std::vector<std::filesystem::path> &manifests) {
  on_window(rows, [&](Gpu &, const Window &window) {
    const std::filesystem::path mirror = debug_mirror(rows);
    auto stage = rows.quiet([&] { return std::make_unique<Stage>(window); });
    for (const std::filesystem::path &manifest : manifests) {
      const std::vector<std::string> said =
          rows.quiet([&] { return scheduled(*stage, mirror, rows.repo() / manifest); });
      for (const std::string &line : said)
        rows.row(std::format("{}: {}", manifest.generic_string(), line));
    }
    rows.quiet([&] {
      stage.reset();
      return 0;
    });
  });
}

} // namespace

void cases(Bench &bench) {
  // What a node's refusal adds of the params changed since it ran: one changed, one set
  // and one taken away since, and two at once; nothing where none did.
  bench.check("Schedule.cpp/was_before", [](Rows &rows) {
    const auto node = [](std::vector<Param> params) {
      return Node{.name = "box", .params = std::move(params)};
    };
    const Node ran = node({{"size", "1,1,1"}, {"kind", "round"}});
    for (const auto &[what, now] :
         {std::pair("as it was", ran),
          std::pair("size changed", node({{"size", "-1,1,1"}, {"kind", "round"}})),
          std::pair("size and kind", node({{"size", "0,1,1"}, {"kind", "flat"}})),
          std::pair("kind gone", node({{"size", "1,1,1"}})),
          std::pair("seed new",
                    node({{"size", "1,1,1"}, {"kind", "round"}, {"seed", "x"}}))})
      rows.row(std::format("{} -> \"{}\"", what, was_before(now, ran)));
  });
  bench.check("Schedule.cpp/every project", [](Rows &rows) {
    std::vector<std::filesystem::path> projects;
    for (const std::filesystem::path &manifest : worlds::manifests(rows.repo()))
      if (manifest.generic_string().starts_with("projects/"))
        projects.push_back(manifest);
    every_view(rows, projects);
  });
  bench.check("Schedule.cpp/the fail-loud view", [](Rows &rows) {
    every_view(rows, {"src/tools/tests/mistakes/view.vlp"});
  });
  // Copies with a mistake more, each keeping its folder's name, so the debug build's
  // mirror has its code. The fail-loud view with four, each on a node of its own: an
  // image word nothing makes, an image connected into a buffer, a C++ object into an
  // operator that reads none of that name, and a Texture its operator fills connected
  // too. Wave with its connection gone, so a buffer written and one read are loose,
  // alike; triangle-compute's, so its screen samples no image while the raster stores
  // one; and its screen alone, sampling no image and with none alike.
  bench.check("Schedule.cpp/the fail-loud view, more mistakes", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, {});
    const auto copied =
        [&](const std::filesystem::path &from,
            std::string_view name,
            const std::vector<std::pair<std::string_view, std::string_view>> &inserted,
            const std::vector<std::string_view> &cuts,
            std::string_view added) {
          copy_built(rows.repo() / from, folder / name);
          const std::filesystem::path manifest = folder / name / "view.vlp";
          std::string text = Files::text(manifest);
          // Each after the line it follows, as the view has it.
          for (const auto &[after, line] : inserted)
            if (const std::size_t at = text.find(after); at != std::string::npos)
              text.insert(at + after.size(), line);
          for (const std::string_view cut : cuts)
            if (const std::size_t at = text.find(cut); at != std::string::npos)
              text.erase(at, cut.size());
          Files::save(manifest, text + std::string(added));
          return manifest;
        };
    const std::vector<std::pair<std::string, std::filesystem::path>> views{
        {"mistakes+",
         copied(
             "src/tools/tests/mistakes",
             "mistakes",
             {{"[node \"pairs\"]\ninvocations = 64\n", "image       = extra=R8_UNORM\n"},
              {"from = give.count\nto   = take.count\n", "to   = look.count\n"}},
             {},
             "\n[connection \"into-buffer\"]\nfrom = stamp.canvas\nto   = sum.sums\n"
             "\n[connection \"filled-twice\"]\nfrom = scene.color\nto   = "
             "picture.picture\n")},
        {"wave-",
         copied("projects/wave",
                "wave",
                {},
                {"[connection \"values\"]\nfrom = wave.values\nto   = probe.values\n"},
                "")},
        {"triangle-compute-",
         copied(
             "projects/triangles/triangle-compute",
             "triangle-compute",
             {},
             {"[connection \"canvas\"]\nfrom = raster.canvas\nto   = screen.picture\n"},
             "")},
        {"triangle-compute, screen alone-",
         copied("projects/triangles/triangle-compute",
                "alone/triangle-compute",
                {},
                {"[connection \"canvas\"]\nfrom = raster.canvas\nto   = screen.picture\n",
                 "[node \"raster\"]\ninvocations = 65536\nparam       = "
                 "frames_per_turn=600\n"},
                "")}};
    on_window(rows, [&](Gpu &, const Window &window) {
      auto stage = rows.quiet([&] { return std::make_unique<Stage>(window); });
      for (const auto &[name, manifest] : views) {
        const std::vector<std::string> said =
            rows.quiet([&] { return scheduled(*stage, debug_mirror(rows), manifest); });
        for (const std::string &line : said)
          rows.row(here(std::format("{}: {}", name, line), folder));
      }
      rows.quiet([&] {
        stage.reset();
        return 0;
      });
    });
  });
  // Readers of the frame before, in copies keeping their folders' names: wave's probe
  // and fail-loud's sum, each running before the dispatch whose buffer it reads, zeroed
  // in the first frame; and those refused, saying why: fail-loud's C++ object and image,
  // triangle-wire's draw, and ray-cubes' camera, which C++ fills, its rays' rows alone.
  bench.check("Schedule.cpp/readers of the frame before", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, {});
    const auto copied = [&](const std::filesystem::path &from,
                            std::string_view name,
                            const std::vector<std::string_view> &readers) {
      copy_built(rows.repo() / from, folder / name);
      const std::filesystem::path manifest = folder / name / "view.vlp";
      std::string text = Files::text(manifest);
      for (const std::string_view reader : readers)
        if (const std::size_t at = text.find(std::format("to   = {}\n", reader));
            at != std::string::npos)
          text.replace(at, 7, "before = ");
      Files::save(manifest, text);
      return manifest;
    };
    const std::vector<std::tuple<std::string, std::filesystem::path, std::string>> views{
        {"wave", copied("projects/wave", "wave", {"probe.values"}), ""},
        {"mistakes",
         copied("src/tools/tests/mistakes",
                "mistakes",
                {"sum.values", "take.count", "look.painted"}),
         ""},
        {"triangle-wire",
         copied("projects/triangles/triangle-wire", "triangle-wire", {"face.angles"}),
         ""},
        {"ray-cubes",
         copied("projects/ray-cubes", "ray-cubes", {"rays.camera"}),
         "node rays:"}};
    on_window(rows, [&](Gpu &, const Window &window) {
      auto stage = rows.quiet([&] { return std::make_unique<Stage>(window); });
      for (const auto &[name, manifest, only] : views) {
        const std::vector<std::string> said =
            rows.quiet([&] { return scheduled(*stage, debug_mirror(rows), manifest); });
        for (const std::string &line : said)
          if (line.find(only) != std::string::npos)
            rows.row(here(std::format("{}: {}", name, line), folder));
      }
      rows.quiet([&] {
        stage.reset();
        return 0;
      });
    });
  });
  // A draw whose instances a dispatch counts on the GPU, look reading its image and seen
  // its depth: fail-loud's counted view, its four nodes alone copied under the fixture's
  // name, as fail-loud links them, so the debug build's mirror has their code. Its
  // passes say the count reaches the draw by an indirect command, and its frames run it
  // under the bench's validation.
  bench.check("Schedule.cpp/a draw counted on the GPU, its depth kept", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, {});
    const std::filesystem::path view = folder / "mistakes";
    for (const char *const node : {"count", "crowd", "look", "seen"})
      copy_built(rows.repo() / "src/tools/tests/mistakes" / node, view / node);
    const std::filesystem::path manifest = view / "view.vlp";
    Files::save(manifest,
                "[manifest]\nversion = 1\n"
                "[node \"count\"]\ninvocations = 4\n"
                "[node \"crowd\"]\nvertex_count = 3\ninstance_count = drawn\n"
                "[node \"look\"]\noperator = Look\ninvocations = 64\n"
                "[node \"seen\"]\ninvocations = 64\n"
                "[connection \"counts\"]\nfrom = count.drawn\nto = crowd.drawn\n"
                "[connection \"crowded\"]\nfrom = crowd.color\nto = look.painted\n"
                "[connection \"deep\"]\nfrom = crowd.depth\nto = seen.depth\n");
    on_window(rows, [&](Gpu &, const Window &window) {
      auto stage = rows.quiet([&] { return std::make_unique<Stage>(window); });
      const std::vector<std::string> said =
          rows.quiet([&] { return scheduled(*stage, debug_mirror(rows), manifest); });
      for (const std::string &line : said)
        rows.row(here(line, folder));
      rows.quiet([&] {
        stage.reset();
        return 0;
      });
    });
  });
  // A count no draw reads is zeroed before every frame's passes all the same: fail-loud's
  // count alone, its drawn unwired. The first frame zeroes its buffer as one new made and
  // as a count, each frame after as a count. Left to the draw that counts by it, it grew
  // by four a frame, and a dispatch that placed its elements by it wrote past its buffer.
  bench.check("Schedule.cpp/a count no draw reads", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, {});
    const std::filesystem::path view = folder / "mistakes";
    copy_built(rows.repo() / "src/tools/tests/mistakes/count", view / "count");
    const std::filesystem::path manifest = view / "view.vlp";
    Files::save(manifest, "[manifest]\nversion = 1\n[node \"count\"]\ninvocations = 4\n");
    on_window(rows, [&](Gpu &, const Window &window) {
      auto stage = rows.quiet([&] { return std::make_unique<Stage>(window); });
      std::vector<std::size_t> zeroed;
      const std::vector<std::string> said = rows.quiet(
          [&] { return scheduled(*stage, debug_mirror(rows), manifest, {}, &zeroed); });
      for (const std::string &line : said)
        rows.row(here(line, folder));
      for (std::size_t frame = 0; frame < zeroed.size(); ++frame)
        rows.row(std::format("frame {} zeroes {} buffers first", frame, zeroed[frame]));
      rows.quiet([&] {
        stage.reset();
        return 0;
      });
    });
  });
  // A draw whose C++ asks for a run of its node, which runs no compute: fail-loud's
  // dispatch-draw, tally by its operator Runner, counted by count and drawn into the
  // window, so its first cook stops it and says so (A02). A draw node with C++ that was
  // given runs would cook on, unsaid.
  bench.check("Schedule.cpp/a draw whose C++ asks for a run", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, {});
    const std::filesystem::path view = folder / "mistakes";
    for (const char *const node : {"count", "tally"})
      copy_built(rows.repo() / "src/tools/tests/mistakes" / node, view / node);
    const std::filesystem::path manifest = view / "view.vlp";
    Files::save(manifest,
                "[manifest]\nversion = 1\n"
                "[node \"count\"]\ninvocations = 4\n"
                "[node \"tally\"]\noperator = Runner\nvertex_count = 3\n"
                "instance_count = drawn\n"
                "[connection \"counts\"]\nfrom = count.drawn\nto = tally.drawn\n");
    on_window(rows, [&](Gpu &, const Window &window) {
      auto stage = rows.quiet([&] { return std::make_unique<Stage>(window); });
      const std::vector<std::string> said =
          rows.quiet([&] { return scheduled(*stage, debug_mirror(rows), manifest); });
      for (const std::string &line : said)
        rows.row(here(line, folder));
      rows.quiet([&] {
        stage.reset();
        return 0;
      });
    });
  });

  // What C++ fills, wired to a port whose shader changes it in place: the writer makes
  // the buffer, where its C++ reaches it, whatever its reader declares, which is refused.
  // Made for the reader, it lay where no CPU reaches, and the writer's first cook ended
  // the run (bug 150).
  bench.check("Schedule.cpp/a buffer its reader writes too", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, {});
    const std::filesystem::path view = folder / "mistakes";
    for (const char *const node : {"give", "runs"})
      copy_built(rows.repo() / "src/tools/tests/mistakes" / node, view / node);
    const std::filesystem::path manifest = view / "view.vlp";
    Files::save(manifest,
                "[manifest]\nversion = 1\n"
                "[node \"give\"]\noperator = Floats\n"
                "[node \"runs\"]\noperator = Rests\ninvocations = 64\n"
                "[connection \"floats\"]\nfrom = give.floats\nto = runs.counts\n");
    on_window(rows, [&](Gpu &, const Window &window) {
      auto stage = rows.quiet([&] { return std::make_unique<Stage>(window); });
      const std::vector<std::string> said =
          rows.quiet([&] { return scheduled(*stage, debug_mirror(rows), manifest); });
      for (const std::string &line : said)
        rows.row(here(line, folder));
      rows.quiet([&] {
        stage.reset();
        return 0;
      });
    });
  });

  // A node dropped into a project and connected in the same frame, its code not built
  // yet: what reads it waits, as does each node down the chain, quietly and naming the
  // node it waits for, one counting its threads from a node that waits too, rather than
  // cook with no pass block (RC04) or say nothing writes what it reads (A02). Life's
  // nodes, in a mirror of the case's own: land, seed-cells' copy that no build made;
  // engine, counting from it; engine2, engine's copy, built, counting from engine; and
  // cells, drawing engine2's. Then with engine2 counting its own threads, so it waits by
  // the connection from engine alone, and the connections listed from the chain's end:
  // each is checked after its writer all the same, so cells waits with engine2; then with
  // engine2's module gone too, so cells waits for engine2, which the build makes, not for
  // land up the chain.
  bench.check("Schedule.cpp/a chain waiting for a node not built yet", [](Rows &rows) {
    const std::filesystem::path folder =
        planted(rows, {"start/view.vlp=[manifest]\nversion = 1\n"});
    const std::filesystem::path life = folder / "life";
    copy_built(rows.repo() / "projects" / "life", life);
    copy_built(life / "engine", life / "engine2");
    copy_built(life / "seed-cells", life / "land");
    Files::copy(debug_mirror(rows) / "life", folder / "views" / "life");
    Files::copy(folder / "views" / "life" / "engine",
                folder / "views" / "life" / "engine2");
    const auto manifest = [](bool turned) {
      const std::array<std::string_view, 3> connections{
          "[connection \"seeded\"]\nfrom = land.seeded\nto = engine.seeded\n",
          "[connection \"stepped\"]\nfrom = engine.cells\nto = engine2.seeded\n",
          "[connection \"cells\"]\nfrom = engine2.cells\nto = cells.cells\n"};
      std::string text =
          std::format("[manifest]\nversion = 1\n"
                      "[node \"land\"]\ninvocations = 65536\n"
                      "param = alive_percent=30\nparam = seed=1\n"
                      "[node \"engine\"]\ninvocations = seeded\n"
                      "param = grid_xy=256,256\nparam = frames_per_generation=3\n"
                      "[node \"engine2\"]\ninvocations = {}\n"
                      "param = grid_xy=256,256\nparam = frames_per_generation=3\n"
                      "[node \"cells\"]\nvertex_count = 6\ninstance_count = cells\n",
                      turned ? "65536" : "seeded");
      for (std::size_t at = 0; at < connections.size(); ++at)
        text += connections[turned ? connections.size() - 1 - at : at];
      return text;
    };
    Files::save(life / "view.vlp", manifest(false));
    on_window(rows, [&](Gpu &, const Window &window) {
      auto stage = rows.quiet([&] { return std::make_unique<Stage>(window); });
      const std::array<std::string_view, 3> sessions{
          "",
          "engine2 counting its own, connections listed from the end: ",
          "engine2 not built either: "};
      for (std::size_t session = 0; session < sessions.size(); ++session) {
        if (session == 1)
          Files::save(life / "view.vlp", manifest(true));
        if (session == 2)
          Files::remove(folder / "views" / "life" / "engine2" /
                        ("module" VP_MODULE_SUFFIX));
        const std::vector<std::string> said = rows.quiet([&] {
          return scheduled(
              *stage, folder / "views", folder / "start" / "view.vlp", life / "view.vlp");
        });
        for (const std::string &line : said)
          rows.row(std::string(sessions[session]) + here(line, folder));
      }
      rows.quiet([&] {
        stage.reset();
        return 0;
      });
    });
  });
  bench.leaves_out(
      "Schedule.cpp/a chain waiting for a node not built yet",
      "release",
      "a release build links its nodes in, so nothing of it waits for a build");
  takes_the_main_thread(bench, "Schedule.cpp/a chain waiting for a node not built yet");

  // Wave's nodes, their modules in a mirror of the case's own, which a live build writes
  // again: while it runs, each waits for it to end; after it failed on wave, for a build
  // of wave that succeeds; after one did, they load and run (Modules::held). The views
  // that waited by the name the build tree gives them, as the start view's is empty. The
  // view vulpen started with waits for no build, so a module gone from it is an error.
  bench.check("Schedule.cpp/a node whose module a build holds", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, {});
    copy_built(rows.repo() / "projects" / "wave", folder / "wave");
    Files::copy(debug_mirror(rows) / "wave", folder / "views" / "wave");
    on_window(rows, [&](Gpu &, const Window &window) {
      auto stage = rows.quiet([&] { return std::make_unique<Stage>(window); });
      const std::vector<std::string> wave{"wave"};
      const auto step = [&](std::string_view what) {
        const std::vector<std::string> said = rows.quiet([&] {
          return scheduled(*stage, folder / "views", folder / "wave" / "view.vlp");
        });
        for (const std::string &line : said)
          rows.row(std::format("{}: {}", what, here(line, folder)));
        // As the build tree names the view, which the build's end binds again by.
        rows.row(std::format(
            "{}: views that waited [{}]", what, joined(stage->modules.waited())));
      };
      stage->modules.building(true);
      for (const char *const node : {"wave", "probe"})
        std::filesystem::last_write_time(
            folder / "views" / "wave" / node / ("module" VP_MODULE_SUFFIX),
            std::filesystem::file_time_type::clock::now() + std::chrono::seconds(5));
      step("a build runs");
      stage->modules.building(false);
      stage->modules.builds_ended(wave, wave);
      step("it failed on wave");
      stage->modules.building(true);
      stage->modules.building(false);
      stage->modules.builds_ended(wave, {});
      const std::filesystem::path probe =
          folder / "views" / "wave" / "probe" / ("module" VP_MODULE_SUFFIX);
      Files::rename(probe, probe.parent_path() / "aside");
      step("wave built, probe's module gone");
      Files::rename(probe.parent_path() / "aside", probe);
      step("wave built");
      rows.quiet([&] {
        stage.reset();
        return 0;
      });
    });
  });
  // The color of a draw that a connection leaves, by which its view opens a window: from
  // the SPIR-V, then as the view before names it, whatever the build tree holds.
  bench.check("Schedule.cpp/Schedule::name_colors", [](Rows &rows) {
    View view = Manifest::load(rows.repo() / "projects" / "triangles" /
                               "triangle-compute" / "view.vlp");
    Manifest::refresh(view);
    Recipes recipes;
    const View flat = Manifest::flatten(view, recipes);
    const auto row = [&](std::string_view what, const View &named) {
      rows.row(std::format("{}: raster [{}], screen [{}], into the window {}",
                           what,
                           named.node("raster")->color,
                           named.node("screen")->color,
                           draws_into_window(named)));
    };
    View named = flat;
    Schedule::name_colors(named, nullptr, debug_mirror(rows));
    row("nothing leaves screen", named);
    View wired = flat;
    wired.connections.push_back({.name = "more",
                                 .from = {.node = "screen", .port = "points"},
                                 .to = {{.node = "raster", .port = "points"}}});
    named = wired;
    Schedule::name_colors(named, nullptr, rows.root() / "none");
    row("its points taken, not built", named);
    named = wired;
    Schedule::name_colors(named, nullptr, debug_mirror(rows));
    row("its points taken", named);
    View later = wired;
    later.connections.back().from.port = named.node("screen")->color;
    Schedule::name_colors(later, &named, rows.root() / "none");
    row("its color taken, as the view before names it", later);
  });
  // A shader the running build writes, here cut to its first bytes, waits for the build's
  // end: a node not bound yet says so, and one bound runs the shader it has, through a
  // line that changes it too, till the build ended. One a build wrote against other
  // engine headers waits for a restart the same way.
  bench.check("Schedule.cpp/a node whose shader a build writes", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, {});
    copy_built(rows.repo() / "projects" / "wave", folder / "wave");
    Files::copy(debug_mirror(rows) / "wave", folder / "views" / "wave");
    const std::filesystem::path spirv =
        folder / "views" / "wave" / "wave" / "Wave.comp.spv";
    const std::string whole = Files::text(spirv);
    on_window(rows, [&](Gpu &, const Window &window) {
      auto stage = rows.quiet([&] { return std::make_unique<Stage>(window); });
      const std::vector<std::string> said = rows.quiet([&] {
        std::vector<std::string> lines;
        std::optional<Session> session;
        const auto step = [&](std::string_view what) {
          stage->engine.wait();
          if (session)
            session->views->rebuild();
          else
            session.emplace(*stage, folder / "views")
                .start(*stage, folder / "wave" / "view.vlp");
          std::string costs;
          for (const Schedule *const schedule : session->views->schedules())
            for (const Cost &cost : schedule->costs())
              costs.append("; ").append(shown_cost(cost));
          lines.push_back(std::format("{}{}; views that waited [{}]",
                                      what,
                                      costs,
                                      joined(stage->modules.waited())));
        };
        const auto writes = [&](bool runs, std::string_view text) {
          stage->modules.building(runs);
          Files::save(spirv, text);
          std::filesystem::last_write_time(spirv,
                                           std::filesystem::file_time_type::clock::now());
        };
        const std::vector<std::string> wave{"wave"};
        writes(true, whole.substr(0, 8));
        step("not bound yet, as a build writes it");
        writes(false, whole);
        session->views->reload(wave);
        step("the build ended");
        writes(true, whole.substr(0, 8));
        session->commands.send_typed("param set wave speed 2",
                                     (folder / "wave").string());
        step("bound, as a build writes it");
        writes(false, whole);
        session->views->reload(wave);
        step("that build ended");
        // A build that ended with other engine headers than this vulpen's, as a pull
        // brings: the node bound runs the shader it has through a line that binds it
        // anew, one not bound yet names the restart, and a build that finds the headers
        // its own again brings the shader.
        writes(true, whole.substr(0, 8));
        stage->modules.building(false);
        stage->modules.builds_ended(wave, {}, false, false);
        session->commands.send_typed("param set wave speed 3",
                                     (folder / "wave").string());
        step("bound, as a build wrote it against other engine headers");
        session.reset();
        step("not bound yet, as a build wrote it against other engine headers");
        writes(true, whole);
        stage->modules.building(false);
        stage->modules.builds_ended(wave, {});
        session->views->reload(wave);
        step("a build found the headers its own again");
        stage->engine.wait();
        return lines;
      });
      for (const std::string &line : said)
        rows.row(here(line, folder));
      rows.quiet([&] {
        stage.reset();
        return 0;
      });
    });
  });
  bench.leaves_out("Schedule.cpp/a node whose shader a build writes",
                   "release",
                   "a release build links its nodes in, and runs no build");
  bench.leaves_out("Schedule.cpp/a node whose module a build holds",
                   "release",
                   "a release build links its nodes in, so no build holds them");

  // Wave hosted as a project, its shader's SPIR-V older than what it includes, as a pull
  // brings the engine's header while no vulpen hosts wave: it waits for the build that
  // compiles it again, and its reader with it, naming the file, one with a blank in its
  // path too. It runs as it was built where nothing it includes is newer or is there,
  // where a build wrote no list of that, after a build that failed on it, and as the
  // start view. Then ray-cubes' rays, which read what C++ that is built fills, and say
  // only that they wait. The case sets every time asked for, hours from now.
  bench.check(
      "Schedule.cpp/a node whose shader is older than its headers", [](Rows &rows) {
        const std::filesystem::path folder =
            planted(rows,
                    {"start/view.vlp=[manifest]\nversion = 1\n",
                     "engine/Gpu.glsl=// the engine's\n",
                     "a b/Shape.glsl=// a contract\n"});
        for (const std::string_view project : {"wave", "ray-cubes"}) {
          copy_built(rows.repo() / "projects" / project, folder / project);
          Files::copy(debug_mirror(rows) / project, folder / "views" / project);
        }
        const auto now = std::filesystem::file_time_type::clock::now();
        const auto at = [&](const std::filesystem::path &file, int hours) {
          std::filesystem::last_write_time(file, now + std::chrono::hours(hours));
        };
        // The list a compile writes beside the SPIR-V: it, the shader, then what that
        // includes, a blank behind a backslash.
        const auto lists = [&](const std::filesystem::path &built,
                               std::string_view shader,
                               const std::filesystem::path &included) {
          std::string text = std::format("{0}.spv: {0}.glsl ", shader);
          for (const char letter : included.generic_string())
            text.append(letter == ' ' ? "\\ " : std::string(1, letter));
          Files::save(built / std::format("{}.d", shader), text + "\n");
        };
        const std::filesystem::path built = folder / "views" / "wave" / "wave";
        const std::filesystem::path spirv = built / "Wave.comp.spv";
        const std::filesystem::path rays = folder / "views" / "ray-cubes" / "rays";
        const std::filesystem::path header = folder / "engine" / "Gpu.glsl";
        at(folder / "wave" / "wave" / "Wave.comp", -3);
        at(folder / "ray-cubes" / "rays" / "Rays.comp", -3);
        at(rays / "Rays.comp.spv", -2);
        at(header, -1);
        on_window(rows, [&](Gpu &, const Window &window) {
          auto stage = rows.quiet([&] { return std::make_unique<Stage>(window); });
          const std::filesystem::path wave = folder / "wave" / "view.vlp";
          const auto step = [&](std::string_view what,
                                const std::filesystem::path &manifest,
                                const std::filesystem::path &beside,
                                std::string_view node = {}) {
            const std::vector<std::string> said = rows.quiet(
                [&] { return scheduled(*stage, folder / "views", manifest, beside); });
            for (const std::string &line : said)
              if (line.starts_with(std::format("node {}", node)) ||
                  line.starts_with("not built"))
                rows.row(std::format("{}: {}", what, here(line, folder)));
          };
          const std::filesystem::path start = folder / "start" / "view.vlp";
          lists(built, "Wave.comp", header);
          at(spirv, 0);
          step("compiled after its header was saved", start, wave);
          at(spirv, -1);
          step("compiled as it was saved", start, wave);
          at(spirv, -2);
          step("compiled before it", start, wave);
          step("compiled before it, the start view", wave, {});
          lists(built, "Wave.comp", folder / "a b" / "none.glsl");
          step("what it includes gone", start, wave);
          lists(built, "Wave.comp", folder / "a b" / "Shape.glsl");
          step("a contract newer, in a folder with a blank", start, wave);
          Files::remove(built / "Wave.comp.d");
          step("no list of what it includes", start, wave);
          lists(built, "Wave.comp", header);
          const std::vector<std::string> views{"wave"};
          stage->modules.builds_ended(views, views);
          step("compiled before its header, a build failed on it", start, wave);
          lists(rays, "Rays.comp", header);
          step("a reader of what C++ fills",
               start,
               folder / "ray-cubes" / "view.vlp",
               "rays");
          rows.quiet([&] {
            stage.reset();
            return 0;
          });
        });
      });
  bench.leaves_out("Schedule.cpp/a node whose shader is older than its headers",
                   "release",
                   "a release build links its nodes in, and runs no build");

  // What a rebuild keeps of the schedule it replaces, which the log says at debug: a
  // buffer of the same size and memory with what it holds, a stored image of the same
  // size and format, an image the C++ fills, one a draw renders into (F-426), a node's
  // pipeline while its code is the same. Then frames of another height alone, of a size
  // of none, of no height, and at the first size again: an image is made anew for a side
  // that changed, and none is asked of the GPU while a side is 0, which it would refuse
  // (vmaCreateImage, VkResult -3). A row each line about memory or nodes, and each image
  // refused, which the log says as an error.
  bench.check("Schedule.cpp/a rebuild keeps what it can", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, {});
    for (const char *const project : {"projects/wave",
                                      "projects/triangles/triangle-compute",
                                      "src/tools/tests/mistakes"})
      copy_built(rows.repo() / project,
                 folder / std::filesystem::path(project).filename());
    on_window(rows, [&](Gpu &, const Window &window) {
      auto stage =
          rows.quiet([&] { return std::make_unique<Stage>(window, Level::debug); });
      for (const auto &[project, line] : std::vector<std::pair<std::string, std::string>>{
               {"wave", "node set probe log=warn"},
               {"triangle-compute", "node set screen log=warn"},
               {"mistakes", "node set fill log=warn"},
               {"mistakes", "node set paint log=warn"}}) {
        const std::vector<std::string> said = rows.quiet([&] {
          std::vector<std::string> lines;
          Session session(*stage, debug_mirror(rows));
          try {
            session.start(*stage, folder / project / "view.vlp");
          } catch (...) {
            lines.push_back("not built: " + thrown());
            return lines;
          }
          std::uint64_t frame = 0;
          const auto step =
              [&](std::string_view what, std::string_view typed, VkExtent2D size) {
                if (!typed.empty())
                  session.commands.send_typed(typed, (folder / project).string());
                stage->engine.wait();
                session.views->rebuild();
                for (Schedule *const schedule : session.views->schedules()) {
                  schedule->cook(frame, static_cast<double>(frame) / 60, size);
                  schedule->take_clears();
                  schedule->take_copies();
                }
                ++frame;
                session.commands.frame();
                for (const Logged &each : session.commands.log())
                  if ((each.level <= Level::error &&
                       each.text.find(" by ") != std::string::npos &&
                       each.text.find(" pixels: ") != std::string::npos) ||
                      each.text.find("{mem}") != std::string::npos ||
                      each.text.find("{nod}") != std::string::npos)
                    lines.push_back(std::format("{} {}: {}", frame, what, each.text));
              };
          step("started, a frame at 64 by 64", {}, {64, 64});
          step(line, line, {64, 64});
          step("a frame at 64 by 32", {}, {64, 32});
          step("a frame at no size", {}, {0, 0});
          step("a frame at 64 by 0", {}, {64, 0});
          step("a frame at 64 by 64 again", {}, {64, 64});
          stage->engine.wait();
          return lines;
        });
        for (const std::string &each : said)
          rows.row(here(std::format("{} {}", project, each), folder));
      }
      rows.quiet([&] {
        stage.reset();
        return 0;
      });
    });
  });
  // A buffer goes by the port that writes it (F-424): a connection gone, back by another
  // name, and two whose names change places in one frame keep what their writers hold,
  // and no name hands one writer's to another. A writer left out for a mistake leaves its
  // own as it was (F-425), and one of another size makes it anew. A row each buffer kept
  // or made.
  bench.check("Schedule.cpp/a buffer held for its writer", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, {});
    for (const char *const project : {"wave", "ray-cubes"})
      copy_built(rows.repo() / "projects" / project, folder / project);
    on_window(rows, [&](Gpu &, const Window &window) {
      auto stage =
          rows.quiet([&] { return std::make_unique<Stage>(window, Level::debug); });
      for (const auto &[project, steps] :
           std::vector<std::pair<std::string, std::vector<std::vector<std::string>>>>{
               {"wave",
                {{"disconnect values"},
                 {"connect feed wave.values probe.values"},
                 {"disconnect feed", "connect values wave.values probe.values"},
                 {"node set wave invocations=100"},
                 {"node set wave invocations=1024"},
                 {"node set wave invocations=2048"}}},
               {"ray-cubes",
                {{"disconnect hits1",
                  "disconnect lit1",
                  "connect lit1 bounce1.trace.hits bounce1.shadow.hits "
                  "bounce1.shade.hits bounce1.reflect.hits",
                  "connect hits1 bounce1.shadow.lit bounce1.shade.lit"}}}}) {
        const std::vector<std::string> said = rows.quiet([&] {
          std::vector<std::string> lines;
          Session session(*stage, debug_mirror(rows));
          session.start(*stage, folder / project / "view.vlp");
          session.views->rebuild();
          session.commands.frame();
          std::size_t number = 0;
          for (const std::vector<std::string> &step : steps) {
            ++number;
            for (const std::string &line : step)
              session.commands.send_typed(line, (folder / project).string());
            stage->engine.wait();
            session.views->rebuild();
            session.commands.frame();
            lines.push_back(std::format("{} {}", number, joined(step, "; ")));
            for (const Logged &each : session.commands.log())
              if (each.level <= Level::error ||
                  (each.text.find("{mem}") != std::string::npos &&
                   (project == "wave" || each.text.find("1 ") != std::string::npos)))
                lines.push_back(std::format("{}  {}", number, each.text));
          }
          stage->engine.wait();
          return lines;
        });
        for (const std::string &each : said)
          rows.row(here(std::format("{} {}", project, each), folder));
      }
      rows.quiet([&] {
        stage.reset();
        return 0;
      });
    });
  });
  // A line binds again the nodes it touches and those that read their objects, and keeps
  // the others as they were bound, their operator's bind not called (binds_alike): a
  // param, a log word, a connection gone, back and back by another name, a node beside
  // them, and a build's swap of nothing; and a node kept still answers its command. A row
  // a step: the line's answer, how each operator's node came to be bound, and what a
  // frame then left out.
  bench.check("Schedule.cpp/a node kept as it was bound", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, {});
    for (const char *const project :
         {"projects/triangles/triangle-files", "src/tools/tests/mistakes"})
      copy_built(rows.repo() / project,
                 folder / std::filesystem::path(project).filename());
    on_window(rows, [&](Gpu &, const Window &window) {
      auto stage =
          rows.quiet([&] { return std::make_unique<Stage>(window, Level::info); });
      for (const auto &[project, watched, lines] :
           std::vector<std::tuple<std::string,
                                  std::vector<std::string>,
                                  std::vector<std::string>>>{
               {"triangle-files",
                {"clock", "corners"},
                {"",
                 "node set blend log=error",
                 "param set clock frames_per_turn 300",
                 "node set corners log=error",
                 "disconnect spin",
                 "connect spin clock.spin corners.spin",
                 "node add beside",
                 "disconnect spin",
                 "connect turn clock.spin corners.spin",
                 "node remove keep beside",
                 "reload"}},
               {"mistakes",
                {"wrong", "give", "take"},
                {"",
                 "node set wrong operator=Echo",
                 "echo bound",
                 "node set paint log=error",
                 "echo kept",
                 "node set give log=error"}}}) {
        const std::vector<std::string> said = rows.quiet([&] {
          std::vector<std::string> shown;
          Session session(*stage, debug_mirror(rows));
          session.start(*stage, folder / project / "view.vlp");
          for (const std::string &line : lines) {
            std::string answer;
            if (line == "reload")
              session.views->reload(std::vector<std::string>{project});
            else if (!line.empty())
              answer = session.commands.send_typed(line, (folder / project).string());
            stage->engine.wait();
            session.views->rebuild();
            std::string ways;
            for (Schedule *const schedule : session.views->schedules()) {
              schedule->cook(shown.size(), 0, {64, 64});
              schedule->take_clears();
              schedule->take_copies();
              for (const Bound &bound : schedule->*reach(ScheduleBound{}))
                if (std::ranges::find(watched, bound.node->name) != watched.end())
                  ways += std::format(
                      ", {} {}{}",
                      bound.node->name,
                      bound.way == Bound::Way::kept    ? "kept"
                      : bound.way == Bound::Way::alike ? "bound again for the view"
                                                       : "bound",
                      bound.errors.empty() ? ""
                                           : " and left out: " + bound.errors.front());
            }
            session.commands.frame();
            shown.push_back(std::format("{} {} -> {}{}",
                                        project,
                                        line.empty() ? "started" : line,
                                        escaped(answer),
                                        ways));
          }
          stage->engine.wait();
          return shown;
        });
        for (const std::string &each : said)
          rows.row(here(each, folder));
      }
      rows.quiet([&] {
        stage.reset();
        return 0;
      });
    });
  });
  // A param that sizes an image, a dispatch's Image or the one a draw renders into: text
  // that names no size, and a side past what the GPU makes, are refused as the line is
  // typed, and are the node's own mistake where the manifest holds them; a size that fits
  // makes the image anew, one of lavapipe's most on a side too, 16384, which the refusals
  // beside it name (A02, RVK02). A param by the name of a buffer a connection joins sizes
  // nothing. A row a line: its answer, and each error and each image the log then
  // said; for a manifest, its node's row too.
  bench.check("Schedule.cpp/a param that sizes an image", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, {});
    for (const char *const project : {"projects/wave",
                                      "projects/triangles/triangle-compute",
                                      "src/tools/tests/mistakes"})
      copy_built(rows.repo() / project,
                 folder / std::filesystem::path(project).filename());
    on_window(rows, [&](Gpu &, const Window &window) {
      auto stage =
          rows.quiet([&] { return std::make_unique<Stage>(window, Level::info); });
      // A frame at 64 by 64, and what the log said of it that a size makes: an error that
      // names a param, as the fail-loud view's operators say their own each frame, or an
      // image's pixels.
      const auto framed =
          [&](Session &session, std::vector<std::string> &shown, std::string_view of) {
            stage->engine.wait();
            session.views->rebuild();
            for (Schedule *const schedule : session.views->schedules()) {
              schedule->cook(shown.size(), 0, {64, 64});
              schedule->take_clears();
              schedule->take_copies();
            }
            session.commands.frame();
            if (!of.empty())
              for (const Logged &each : session.commands.log())
                if ((each.level <= Level::error &&
                     each.text.find("param ") != std::string::npos) ||
                    each.text.find(" pixels of ") != std::string::npos)
                  shown.push_back(std::format("{}: said {}", of, each.text));
          };
      for (const auto &[project, lines] :
           std::vector<std::pair<std::string, std::vector<std::string>>>{
               {"triangle-compute",
                {"param set raster canvas abc",
                 "param set raster canvas 100000,16",
                 "param set raster canvas 16,100000",
                 "param set raster canvas 16384,16",
                 "param set raster canvas 16,16384",
                 "param set raster canvas 32,16"}},
               {"mistakes",
                {"param set paint color abc",
                 "param set paint color 100000,16",
                 "param set paint color 32,16"}},
               {"wave", {"param set probe values 3"}}}) {
        const std::vector<std::string> said = rows.quiet([&] {
          std::vector<std::string> shown;
          Session session(*stage, debug_mirror(rows));
          session.start(*stage, folder / project / "view.vlp");
          framed(session, shown, {});
          std::size_t number = 0;
          for (const std::string &line : lines) {
            const std::string of = std::format("{} {} {}", project, ++number, line);
            std::string answer;
            try {
              answer = session.commands.send_typed(line, (folder / project).string());
            } catch (...) {
              answer = "thrown: " + thrown();
            }
            shown.push_back(std::format("{} -> {}", of, escaped(answer)));
            framed(session, shown, of);
          }
          stage->engine.wait();
          return shown;
        });
        for (const std::string &each : said)
          rows.row(here(each, folder));
      }
      for (const std::string_view value : {"abc", "100000,16", "32,16"}) {
        const std::vector<std::string> said = rows.quiet([&] {
          std::vector<std::string> shown;
          const std::string of =
              std::format("triangle-compute, canvas={} in its manifest", value);
          const std::filesystem::path manifest = folder / "triangle-compute" / "view.vlp";
          std::string text =
              Files::text(rows.repo() / "projects/triangles/triangle-compute/view.vlp");
          const std::string_view node = "[node \"raster\"]\n";
          if (const std::size_t at = text.find(node); at != std::string::npos)
            text.insert(at + node.size(), std::format("param = canvas={}\n", value));
          Files::save(manifest, text);
          Session session(*stage, debug_mirror(rows));
          try {
            session.start(*stage, manifest);
          } catch (...) {
            shown.push_back(of + " -> not built: " + thrown());
            return shown;
          }
          shown.push_back(of + " -> built");
          framed(session, shown, of);
          for (const Schedule *const schedule : session.views->schedules())
            for (const Cost &cost : schedule->costs())
              if (cost.node == "raster")
                shown.push_back(std::format("{}: node {}", of, shown_cost(cost)));
          stage->engine.wait();
          return shown;
        });
        for (const std::string &each : said)
          rows.row(here(each, folder));
      }
      rows.quiet([&] {
        stage.reset();
        return 0;
      });
    });
  });
  // A mistake is said once until its node changes (A02): the fail-loud view says its own
  // as it starts, nothing more while it is rebuilt as it was, as a build's swap and new
  // window samples rebuild it, nor as a line changes another node, as each press in the
  // ide changes its view, and a node's own again once a line changes that node. A row a
  // step: how many lines it said at warn and error, and the first.
  bench.check("Schedule.cpp/a mistake said once until its node changes", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, {});
    copy_built(rows.repo() / "src/tools/tests/mistakes", folder / "mistakes");
    on_window(rows, [&](Gpu &, const Window &window) {
      auto stage =
          rows.quiet([&] { return std::make_unique<Stage>(window, Level::info); });
      const std::vector<std::string> said = rows.quiet([&] {
        std::vector<std::string> lines;
        Session session(*stage, debug_mirror(rows));
        session.start(*stage, folder / "mistakes" / "view.vlp");
        const auto step = [&](std::string_view what, auto &&change) {
          change();
          stage->engine.wait();
          session.views->rebuild();
          session.commands.frame();
          std::size_t problems = 0;
          std::string first;
          for (const Logged &each : session.commands.log())
            if (each.level <= Level::warn && ++problems == 1)
              first = each.text;
          lines.push_back(std::format("{} {}: says {}{}",
                                      lines.size() + 1,
                                      what,
                                      problems,
                                      first.empty() ? "" : ", first " + first));
        };
        const std::vector<std::string> mistakes{"mistakes"};
        step("started", [] {});
        step("loaded again as it was, as a build swaps in",
             [&] { session.views->reload(mistakes); });
        step("its draws made again, as for new window samples",
             [&] { session.views->refit(); });
        step("node set paint log=warn", [&] {
          session.commands.send_typed("node set paint log=warn",
                                      (folder / "mistakes").string());
        });
        step("node set wrong log=info", [&] {
          session.commands.send_typed("node set wrong log=info",
                                      (folder / "mistakes").string());
        });
        step("loaded again as it was, once more",
             [&] { session.views->reload(mistakes); });
        stage->engine.wait();
        return lines;
      });
      for (const std::string &each : said)
        rows.row(here(each, folder));
      rows.quiet([&] {
        stage.reset();
        return 0;
      });
    });
  });
  // The fail-loud view's twin asks for its own file twice each frame it cooks, which
  // gives one file, held once however many frames ask (Cook::file). Its end throws,
  // which is named, and it goes anyway, its command with it, and the run goes on (A03).
  // A row a step: what twin holds after three frames cooked, then a line's answer and
  // what the log said of twin at warn or worse once the rebuild after it ran.
  bench.check("Schedule.cpp/a cook's file and an end that throws", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, {});
    copy_built(rows.repo() / "src/tools/tests/mistakes", folder / "mistakes");
    on_window(rows, [&](Gpu &, const Window &window) {
      auto stage =
          rows.quiet([&] { return std::make_unique<Stage>(window, Level::info); });
      const std::vector<std::string> said = rows.quiet([&] {
        std::vector<std::string> lines;
        Session session(*stage, debug_mirror(rows));
        session.start(*stage, folder / "mistakes" / "view.vlp");
        for (std::uint64_t frame = 0; frame < 3; ++frame) {
          stage->engine.wait();
          session.views->rebuild();
          for (Schedule *const schedule : session.views->schedules()) {
            schedule->cook(frame, static_cast<double>(frame) / 60, {64, 64});
            schedule->take_clears();
            schedule->take_copies();
          }
          session.commands.frame();
        }
        std::vector<std::string> held;
        for (Schedule *const schedule : session.views->schedules())
          for (const Bound &bound : schedule->*reach(ScheduleBound{}))
            if (bound.node->name == "twin")
              for (const File file : bound.files)
                held.push_back(session.ports.opened_path(file).filename().string());
        lines.push_back(
            std::format("three frames cooked, twin holds [{}]", joined(held)));
        for (const std::string_view line : {"node remove keep twin", "wrong twin"}) {
          const std::string answer =
              session.commands.send_typed(line, (folder / "mistakes").string());
          stage->engine.wait();
          session.views->rebuild();
          session.commands.frame();
          std::string twin;
          for (const Logged &each : session.commands.log())
            if (each.level <= Level::warn && each.text.find("twin") != std::string::npos)
              twin.append(twin.empty() ? "" : "; ").append(each.text);
          lines.push_back(std::format("{} -> {}; said of twin {}",
                                      line,
                                      escaped(answer),
                                      twin.empty() ? "nothing" : twin));
        }
        stage->engine.wait();
        return lines;
      });
      for (const std::string &each : said)
        rows.row(here(each, folder));
      rows.quiet([&] {
        stage.reset();
        return 0;
      });
    });
  });
  // A node of another view drawn alone, as a box of a graph shows a lone .vert or .frag
  // (Cook::preview_alone), a frame at a time as Runtime::loop runs one: rebuild, pull,
  // the passes gathered as either changed, the asks as a node of the start view cooks,
  // and the GPU's run. The start view holds the stand-ins part's two stages where the
  // build's mirror has them, as the library's, under a node at log = error, so they say
  // nothing of drawing nothing (V09), in the log nor on their boxes, a row each after the
  // first frame; it hosts triangle-files as tf, whose face and blend it asks for. A row
  // a frame: what each ask answered, the passes, an image's with its size, and each line
  // the log said of drawing alone, or at warn or worse. The first ask answers none, and
  // the image comes once the passes drew it (V10); a refusal names why
  // (A02), a node of the view asking too, and a lender that holds no stage to lend; an
  // ask that stops is dropped; a rebuild and a new size, its width alone and then its
  // height, keep the box showing an image, at that size, as do the pulls a swap makes
  // before the frame cooks; a box shrunk to no width has none.
  bench.check("Schedule.cpp/a lone stage drawn alone", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, {});
    const std::filesystem::path part = "vulpen/library/ide/stand-ins";
    for (const char *const stage : {"vertex", "fragment"})
      copy_built(rows.repo() / "src/runtime/recipes" / part / stage,
                 folder / "library" / part / stage);
    Files::save(folder / "library" / "view.vlp",
                "[manifest]\nversion = 1\n"
                "[node \"vulpen\"]\nlog = error\n"
                "[node \"vulpen.library\"]\n[node \"vulpen.library.ide\"]\n"
                "[node \"vulpen.library.ide.stand-ins\"]\n"
                "[node \"vulpen.library.ide.stand-ins.vertex\"]\nvertex_count = 3\n"
                "[node \"vulpen.library.ide.stand-ins.fragment\"]\n");
    copy_built(rows.repo() / "projects/triangles/triangle-files",
               folder / "triangle-files");
    on_window(rows, [&](Gpu &, const Window &window) {
      auto stage =
          rows.quiet([&] { return std::make_unique<Stage>(window, Level::info); });
      const std::vector<std::string> said = rows.quiet([&] {
        std::vector<std::string> lines;
        Session session(*stage, debug_mirror(rows));
        try {
          session.start(*stage, folder / "library" / "view.vlp");
          session.commands.send_typed("view add tf ../triangle-files/view.vlp",
                                      (folder / "library").string());
        } catch (...) {
          lines.push_back("not built: " + thrown());
          return lines;
        }
        struct Ask {
          std::string_view node;
          std::string_view lender = "vulpen.library.ide.stand-ins";
          glm::uvec2 size{64, 64};
          std::string_view view = "tf";
        };
        const auto unread = [](std::string_view, std::string_view, std::string_view) {
          return false;
        };
        std::vector<Pass> passes;
        std::uint64_t frame = 0;
        std::size_t swaps = 0; // pulls before the frame's, as Runtime::swap prepares
        const auto step = [&](std::string_view what,
                              std::string_view typed,
                              const std::vector<Ask> &asks) {
          if (!typed.empty())
            session.commands.send_typed(typed, (folder / "library").string());
          stage->engine.wait();
          for (; swaps > 0; --swaps) {
            const bool again = session.views->rebuild();
            if (session.views->pull(unread, again, false) || again) {
              passes.clear();
              session.views->gather(passes);
            }
          }
          const bool rebuilt = session.views->rebuild();
          const bool pulled = session.views->pull(unread, rebuilt, true);
          if (rebuilt || pulled) {
            passes.clear();
            session.views->gather(passes);
          }
          session.ports.frame();
          std::vector<std::string> answers;
          for (const Ask &ask : asks) {
            const Alone alone = session.commands.preview_alone(
                "", "graph", ask.view, ask.node, ask.size, ask.lender);
            answers.push_back(std::format("{} {}",
                                          ask.node,
                                          !alone.refused.empty()
                                              ? std::format("refused: {}", alone.refused)
                                          : alone.image ? std::string("an image")
                                                        : std::string("none yet")));
          }
          std::vector<VkBuffer> clears;
          std::vector<Copy> copies;
          for (Schedule *const schedule : session.views->schedules()) {
            schedule->cook(frame, static_cast<double>(frame) / 60, {64, 64});
            std::ranges::copy(schedule->take_clears(), std::back_inserter(clears));
            std::ranges::copy(schedule->take_copies(), std::back_inserter(copies));
          }
          stage->engine.run(clears,
                            copies,
                            passes,
                            frame,
                            static_cast<double>(frame) / 60,
                            {0, 0},
                            {64, 64});
          ++frame;
          session.commands.frame();
          std::vector<std::string> drawn;
          for (const Pass &pass : passes)
            drawn.push_back(pass.offscreen ? std::format("{} {}x{}",
                                                         shown_pass(pass),
                                                         pass.offscreen->extent.width,
                                                         pass.offscreen->extent.height)
                                           : shown_pass(pass));
          lines.push_back(
              std::format("{:02} {}: {}; passes [{}]",
                          frame,
                          what,
                          answers.empty() ? std::string("no ask") : joined(answers, "; "),
                          joined(drawn, "; ")));
          for (const Logged &each : session.commands.log())
            if (each.level <= Level::warn ||
                each.text.find("drawn alone") != std::string::npos)
              lines.push_back(std::format("{:02} said {}", frame, each.text));
        };
        step("started", {}, {});
        for (const Schedule *const schedule : session.views->schedules())
          for (const Cost &cost : schedule->costs())
            if (cost.node.starts_with("vulpen.library.ide.stand-ins."))
              lines.push_back("01 box " + shown_cost(cost));
        step("face and blend asked", {}, {{"face"}, {"blend"}});
        step("asked again", {}, {{"face"}, {"blend"}});
        step("face at 96 by 64", {}, {{.node = "face", .size = {96, 64}}, {"blend"}});
        step("face at 96 by 48", {}, {{.node = "face", .size = {96, 48}}, {"blend"}});
        step("asked again", {}, {{.node = "face", .size = {96, 48}}, {"blend"}});
        swaps = 2;
        step("two pulls first, as a swap's",
             {},
             {{.node = "face", .size = {96, 48}}, {"blend"}});
        swaps = 2;
        step("tf: param set clock frames_per_turn 300, and two pulls first",
             "tf: param set clock frames_per_turn 300",
             {{.node = "face", .size = {96, 48}}, {"blend"}});
        step("corners, face lent by missing, and one of the view asking",
             {},
             {{"corners"},
              {.node = "face", .lender = "missing", .size = {96, 48}},
              {"blend"},
              {.node = "vulpen.library.ide.stand-ins.vertex", .view = ""}});
        step("asked again",
             {},
             {{"corners"},
              {.node = "face", .lender = "missing", .size = {96, 48}},
              {"blend"}});
        step("face lent by the stand-ins' vertex, which holds no .frag",
             {},
             {{.node = "face",
               .lender = "vulpen.library.ide.stand-ins.vertex",
               .size = {96, 48}}});
        step("face at 0 by 48, a box shrunk to no width",
             {},
             {{.node = "face", .size = {0, 48}}});
        step("asked again", {}, {{.node = "face", .size = {0, 48}}});
        step("none asked", {}, {});
        step("none asked again", {}, {});
        stage->engine.wait();
        return lines;
      });
      for (const std::string &each : said)
        rows.row(here(each, folder));
      rows.quiet([&] {
        stage.reset();
        return 0;
      });
    });
  });
  // What each pass of a frame took on the GPU, by its place among the frame's passes, as
  // the engine reads it once the frame's fence passed: wave's two dispatches timed, then
  // the first with no time, as a draw given nothing records none, then both again, then
  // a frame of a GPU with no timestamps, which leaves them as they were; and a frame it
  // rests in, whose places other views' passes have, which leaves them so too.
  bench.check("Schedule.cpp/Schedule::time", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, {});
    copy_built(rows.repo() / "projects/wave", folder / "wave");
    on_window(rows, [&](Gpu &, const Window &window) {
      auto stage = rows.quiet([&] { return std::make_unique<Stage>(window); });
      const std::string said = rows.quiet([&] {
        Session session(*stage, debug_mirror(rows));
        std::string text;
        try {
          session.start(*stage, folder / "wave" / "view.vlp");
          std::vector<Pass> passes;
          session.views->gather(passes);
          Schedule &schedule = *session.views->schedules().front();
          constexpr float none = std::numeric_limits<float>::quiet_NaN();
          struct Frame {
            std::string_view what;
            std::vector<float> took;
            std::vector<std::uint32_t> barriers;
            bool rests = false;
          };
          const std::vector<Frame> frames{
              {"both timed", {0.5f, 0.25f}, {0, 1}},
              {"the first with no time", {none, 0.5f}, {2, 0}},
              {"both again, the second with no count", {1.0f, 0.5f}, {3}},
              {"no timestamps", {}, {}},
              {"both again", {1.0f, 0.5f}, {1, 1}},
              {"at rest, two of another view", {8.0f, 9.0f}, {5, 6}, true}};
          for (const auto &[what, took, barriers, rests] : frames) {
            schedule.rest(rests);
            schedule.time(took, barriers);
            text += std::string(what) + ":";
            for (const Cost &cost : schedule.costs())
              text += std::format(" {} timed {}, gpu {} last {}, barriers {};",
                                  cost.node,
                                  cost.timed,
                                  cost.gpu,
                                  cost.gpu_last,
                                  cost.barriers);
            text += "\n";
          }
        } catch (...) {
          text = thrown();
        }
        session.views.reset();
        return text;
      });
      for (const auto piece : std::views::split(said, '\n'))
        if (const std::string_view line(piece.begin(), piece.end()); !line.empty())
          rows.row(std::string(line));
      rows.quiet([&] {
        stage.reset();
        return 0;
      });
    });
  });
  // The level each node logs at, from the group down (V09): a group's word holds for all
  // it holds, a node inside only raises it, and a quieter word of its own says it counts
  // for nothing; with no word the process level holds, info here, which hides no warning
  // on a box. Then the quieter word set louder, so it counts, and a group's word cleared,
  // so its nodes' own words hold, as a line rebinds every node of the view.
  bench.check("Schedule.cpp/a log level from the group down", [](Rows &rows) {
    const std::filesystem::path folder =
        planted(rows,
                {"start/view.vlp=[manifest]\nversion = 1\n"
                 "[node \"ui\"]\nlog = info\n[node \"ui.panel\"]\nlog = error\n"
                 "[node \"ui.deep\"]\nlog = debug\n[node \"ui.deep.inner\"]\n"
                 "[node \"quiet\"]\nlog = error\n[node \"quiet.loud\"]\nlog = warn\n"
                 "[node \"quiet.still\"]\n[node \"plain\"]\n"});
    on_window(rows, [&](Gpu &, const Window &window) {
      auto stage =
          rows.quiet([&] { return std::make_unique<Stage>(window, Level::info); });
      const std::vector<std::string> said = rows.quiet([&] {
        std::vector<std::string> lines;
        Session session(*stage, debug_mirror(rows));
        const auto levels = [&](std::string_view after) {
          for (const Schedule *const schedule : session.views->schedules())
            for (const Bound &bound : schedule->*reach(ScheduleBound{}))
              lines.push_back(std::format(
                  "{}: {} at {}{}{}",
                  after,
                  bound.node->name,
                  level_names[static_cast<std::size_t>(bound.log)],
                  bound.quiet ? ", quiet" : "",
                  bound.warnings.empty() ? std::string()
                                         : ", warns " + joined(bound.warnings, "; ")));
        };
        try {
          session.start(*stage, folder / "start" / "view.vlp");
          levels("started");
          for (const std::string_view line :
               {"node set ui.panel log=debug", "node set quiet log="}) {
            const std::string answer =
                session.commands.send_typed(line, (folder / "start").string());
            session.views->rebuild();
            lines.push_back(std::format("{} -> {}", line, answer));
            levels(line);
          }
        } catch (...) {
          lines.push_back("not built: " + thrown());
        }
        return lines;
      });
      for (const std::string &line : said)
        rows.row(line);
      rows.quiet([&] {
        stage.reset();
        return 0;
      });
    });
  });
  // Its view holds no node's module, so the odd build runs it too.
  carries_layer(bench, "Schedule.cpp/a log level from the group down");
  takes_the_main_thread(bench, "Schedule.cpp/a log level from the group down");
  takes_the_main_thread(bench, "Schedule.cpp/readers of the frame before");
  bench.leaves_out(
      "Schedule.cpp/readers of the frame before",
      "release",
      "a release build inlines Buffer::bytes, which the debug build's module "
      "of the fail-loud view's scratch calls");
  for (const char *const id :
       {"Schedule.cpp/every project",
        "Schedule.cpp/Schedule::time",
        "Schedule.cpp/a node whose module a build holds",
        "Schedule.cpp/a node whose shader a build writes",
        "Schedule.cpp/a node whose shader is older than its headers",
        "Schedule.cpp/the fail-loud view",
        "Schedule.cpp/a rebuild keeps what it can",
        "Schedule.cpp/a buffer held for its writer",
        "Schedule.cpp/a node kept as it was bound",
        "Schedule.cpp/a mistake said once until its node changes",
        "Schedule.cpp/a cook's file and an end that throws",
        "Schedule.cpp/the fail-loud view, more mistakes",
        "Schedule.cpp/a draw counted on the GPU, its depth kept",
        "Schedule.cpp/a draw whose C++ asks for a run",
        "Schedule.cpp/a lone stage drawn alone"}) {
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
