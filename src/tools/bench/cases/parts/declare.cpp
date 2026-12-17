#include "declare/Declare.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <cstdint>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The library's parts/declare: param declare over a node's shaders in the sandbox, each
// line answered or refused, and what the node's folder holds after it, as declare is the
// line that writes a person's shaders, where a block written as the engine reads it was
// misread and the field written outside it (F-230).

namespace VP::bench {

namespace {

// The commands in the order bind registers them, each its index.
enum Line : std::uint32_t { param_declared, connect_declared };

// The part's own folder; a project whose node glow's compute shader holds its pass block
// on one row, which the engine reads (Fields.h's live_fields), whose node wave's holds a
// field on each brace row of a block over rows, a commented hint between, and whose node
// tide's opens its block's { on the row after its layout.
std::filesystem::path tree(const Rows &rows) {
  return planted(
      rows,
      {"recipes/vulpen/library/parts/declare/view.vlp=[manifest]\nversion = 1\n",
       "projects/p/view.vlp=[manifest]\nversion = 1\n\n[node \"glow\"]\ninvocations = "
       "64\n\n[node \"wave\"]\ninvocations = 64\n\n[node \"tide\"]\ninvocations = 64\n",
       "projects/p/glow/glow.comp=#version 450\n\nlayout(set = 1, binding = 0) uniform "
       "Pass { float speed; } pass;\n\nvoid main() {\n  float s = pass.speed;\n}\n",
       "projects/p/wave/wave.comp=#version 450\n\nlayout(set = 1, binding = 0) uniform "
       "Pass { float speed; // per second\n//   float hint; // [1] from you\n  float "
       "size; } pass;\n\n"
       "void main() {\n  float s = pass.speed;\n}\n",
       "projects/p/tide/tide.comp=#version 450\n\nlayout(set = 1, binding = 0) uniform "
       "Pass\n{\n  float speed;\n} pass;\n\nvoid main() {\n  float s = "
       "pass.speed;\n}\n"});
}

struct Framed {
  Running<Declare> node;
  FakeCommands commands;
  SandboxFiles files;
  std::filesystem::path place;
  std::filesystem::path project;
  View view;

  explicit Framed(const Rows &rows)
      : place(tree(rows)), project(place / "projects" / "p"),
        view(Manifest::load(project / "view.vlp")) {
    node.bind.folder_path =
        (place / "recipes" / "vulpen" / "library" / "parts" / "declare").string();
    node.bound();
    Manifest::refresh(view);
    commands.answer = "set";
  }
  // A line of a command at the project, its paths resolved as the engine gives a
  // command's <file> words: what it sent and answered, or what it refused; then what the
  // folder shown, from the sandbox's top, holds after it.
  std::string
  ran(Line line, std::vector<std::string> words, std::string_view shown, Rows &rows) {
    FakeCall call;
    call.running = {static_cast<std::uint32_t>(line)};
    call.words = std::move(words);
    call.addressed = view;
    call.from = project;
    call.command_port = &commands;
    call.file_port = &files;
    commands.sent.clear();
    std::string said;
    try {
      node.called(call);
      said = "answered " + show(call.replies, rows.names());
    } catch (...) {
      said = thrown();
    }
    said = std::format("sent {}; {}; {} holds {}",
                       show(commands.sent, rows.names()),
                       said,
                       shown,
                       tree_of(place / shown));
    const std::string from_start =
        place.lexically_proximate(std::filesystem::current_path()).generic_string();
    for (std::size_t at = said.find(from_start);
         !from_start.empty() && at != std::string::npos;
         at = said.find(from_start, at))
      said.replace(at, from_start.size(), "<here>");
    return here(said, place);
  }
  std::string at(std::string_view path) const {
    return (project / path).string();
  }
};

} // namespace

void cases(Bench &bench) {
  // A field declared goes into the shader's pass block, as the engine reads the block:
  // but a block on one row, or one whose brace rows hold a field, which the engine and
  // live_fields read since a field may share its row with the braces, was read from its
  // row to main()'s }, so the field went outside it as a global, and the "holds already"
  // check missed a field on a brace row (F-230). The fix moves these rows.
  bench.check("Declare.cpp/find_block", [](Rows &rows) {
    Framed frame(rows);
    rows.row("1 param declare glow.comp float x, its block on one row -> " +
             frame.ran(param_declared,
                       {frame.at("glow/glow.comp"), "float", "x"},
                       "projects/p/glow",
                       rows));
    rows.row("2 param declare wave.comp float size, size on the block's } row -> " +
             frame.ran(param_declared,
                       {frame.at("wave/wave.comp"), "float", "size"},
                       "projects/p/wave",
                       rows));
    rows.row("3 param declare wave.comp float depth, the block unfolded -> " +
             frame.ran(param_declared,
                       {frame.at("wave/wave.comp"), "float", "depth"},
                       "projects/p/wave",
                       rows));
    rows.row("4 param declare tide.comp float x, its { on the row after its layout -> " +
             frame.ran(param_declared,
                       {frame.at("tide/tide.comp"), "float", "x"},
                       "projects/p/tide",
                       rows));
  });
}

} // namespace VP::bench
