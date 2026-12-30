#include "relations/Relations.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Contracts.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <vector>

// The library's ide/relations: the files and folders of the folder its param names, as
// the graph shows them, and what links them, read again as they change on disk: a small
// folder whole every two seconds, a large one once a name its boxes show came or went.

namespace VP::bench {

namespace {

// The node reading a folder, and a view with nothing in it for the graph's own.
struct Framed {
  Running<Relations> node;
  FakeInput input;
  FakeCommands commands;

  explicit Framed(const std::filesystem::path &folder)
      : node({{"folder", folder.string()}, {"docs", "docs"}}) {
    commands.now = "";
    node.bind.node_name = "graph.relations";
    node.bind.folder_path = folder.string();
    node.bound();
    node.cook.file_port = &node.files;
    node.cook.input_port = &input;
    node.cook.command_port = &commands;
  }
  // So many seconds, a half at a time, the clock standing while a reading may take its
  // frames, as how many it takes depends on the machine: how often the relations were
  // read, and then the folder's own files, and its relations.
  std::string seconds(std::size_t count) {
    constexpr std::size_t enough = 300;
    std::size_t read = 0;
    for (std::size_t frame = 0; frame < count * 2 * enough; ++frame) {
      if (frame % enough == 0)
        node.cook.clock += 0.5;
      node.cook.said.clear();
      node.cooked();
      read += static_cast<std::size_t>(
          std::ranges::count_if(node.cook.said, [](const std::string &line) {
            return line.find("read ") != line.npos;
          }));
    }
    const auto &now = node.port<VP_VIEW::Relations>("relations");
    std::string files;
    if (!now.tree.nodes.empty())
      for (const std::string &file : now.tree.nodes.front().files)
        files.append(files.empty() ? "" : ", ").append(file);
    std::string links;
    for (const VP_VIEW::Relation &link : now.relations)
      links.append(links.empty() ? "" : ", ")
          .append(std::format("{} > {}",
                              std::filesystem::path(link.from).filename().string(),
                              std::filesystem::path(link.to).filename().string()));
    return std::format("read {} times; files [{}]; links [{}]", read, files, links);
  }
};

} // namespace

void cases(Bench &bench) {
  // A small folder is read again every two seconds; one of more than a megabyte, whose
  // reading takes frames, only once a file its boxes show came or went, and then its
  // links are read anew too (F-433).
  bench.check("Relations.cpp/a folder changed on disk", [](Rows &rows) {
    for (const bool large : {false, true}) {
      std::vector<std::string> tree{
          ".git/HEAD=", "a.h=", "b.cpp=#include \"a.h\"\n", "in/c.h="};
      if (large)
        for (const char *const name : {"in/d.h", "in/e.h", "in/f.h"})
          tree.push_back(std::format("{}={}", name, std::string(500000, '\n')));
      const std::filesystem::path folder = planted(rows, tree);
      Framed frame(folder);
      const std::string kind = large ? "large" : "small";
      std::size_t step = large ? 4 : 0;
      const auto row = [&](std::string_view did) {
        rows.row(std::format(
            "{} {}, {}, seven seconds -> {}", ++step, kind, did, frame.seconds(7)));
      };
      row("shown");
      Files::save(folder / "n.cpp", "#include \"a.h\"\n");
      row("a file made");
      Files::save(folder / "b.cpp", "\n");
      row("a file's include gone");
      Files::remove(folder / "n.cpp");
      row("the file removed");
    }
  });

  // What a manifest is made of, and what it gives its nodes: each node whose folder is
  // there, a view hosted where its file is left out and where it is given, a param's
  // file, each param and image's format to the files taking it by its name, and its
  // invocations to the .comp they run.
  bench.check("Relations.cpp/what a manifest names", [](Rows &rows) {
    const std::filesystem::path folder = planted(
        rows,
        {"view.vlp=[manifest]\nversion = 1\n[node \"sim\"] # its own\ninvocations = 64\n"
         "param = speed=0.5\nparam = unused=1\nimage = canvas=R16_SFLOAT\n"
         "[node \"draw.shade\"]\n[node \"gone\"]\nparam = speed=1\n"
         "[node \"root\"]\nparam = file=notes.txt\n"
         "[view \"inner\"]\n[view \"other\"]\nfile = elsewhere/view.vlp\n[node \"\n",
         "notes.txt=\n",
         "sim/Sim.cpp=_speed = node.param<float>(\"speed\");\n",
         "sim/Sim.comp=layout(set = 1, binding = 0) uniform Pass {\n  float speed;\n"
         "  Image canvas;\n} pass;\nlayout(local_size_x = 64) in; // a workgroup\n",
         "draw/shade/Shade.comp=\n",
         "inner/view.vlp=\n",
         "elsewhere/view.vlp=\n"});
    Framed frame(folder);
    frame.seconds(1);
    for (const VP_VIEW::Relation &link :
         frame.node.port<VP_VIEW::Relations>("relations").relations)
      rows.row(std::format(
          "{}:{} {} -> {}, {}, drawn from the {}{}",
          std::filesystem::path(link.from).lexically_relative(folder).generic_string(),
          link.line,
          link.said,
          std::filesystem::path(link.to).lexically_relative(folder).generic_string(),
          VP_VIEW::layer_names[static_cast<std::size_t>(link.layer)],
          link.onward || link.layer == VP_VIEW::Layer::engine ? "manifest" : "file",
          link.taken.empty()
              ? std::string()
              : std::format(", which declares {} at {}", link.taken, link.taken_line)));
  });
}

} // namespace VP::bench
