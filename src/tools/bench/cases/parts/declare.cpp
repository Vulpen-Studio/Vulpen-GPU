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
// tide's opens its block's { on the row after its layout; a draw node corner whose .vert
// declares a struct and its buffer type itself, and whose .frag holds a block alike.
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
       "pass.speed;\n}\n",
       "projects/p/corner/corner.vert=#version 450\n\nstruct Corner {\n  vec4 at;\n};\n"
       "VP_READS(Corners, Corner);\n\nlayout(set = 1, binding = 0) uniform Pass {\n  "
       "float speed;\n} pass;\n\nvoid main() {\n}\n",
       "projects/p/corner/corner.frag=#version 450\n\nlayout(set = 1, binding = 0) "
       "uniform Pass {\n  float speed;\n} pass;\n\nvoid main() {\n}\n"});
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
  // A field goes into each shader of its node that declares a block, as they share one,
  // with what declares its type: but a type the shader declares itself, a struct and its
  // buffer, has no row the other can take, so the other got the field and no type, the
  // answer named both, and the build failed (F-233). Refused before a file is written,
  // as a field copied over is.
  bench.check("Declare.cpp/declaring", [](Rows &rows) {
    Framed frame(rows);
    rows.row("1 param declare corner.vert Corners corners, a type the .vert declares "
             "itself -> " +
             frame.ran(param_declared,
                       {frame.at("corner/corner.vert"), "Corners", "corners"},
                       "projects/p/corner",
                       rows));
  });
  // A C++ param goes into the class VP_OPERATOR names, read by its braces: but a brace in
  // a character literal counted, so the class read as closing at the namespace's } and
  // the member went after it, a global (F-232); a brace in a comment over rows, which no
  // row's reading sees, is refused rather than misread.
  bench.check("Class.h/class_in", [](Rows &rows) {
    Framed frame(rows);
    const std::string spin =
        "#include \"runtime/Operator.h\"\n\nnamespace {\n\nclass Spin final : public "
        "VP::Operator {\npublic:\n  void bind(VP::Bind &node) override {\n    _speed = "
        "node.param<float>(\"speed\");\n  }\n  static bool opens(char c) { return c == "
        "'{'; }\n  void cook(VP::Cook &) override {}\n\nprivate:\n  float "
        "_speed{};\n};\n\n} // namespace\n\nVP_OPERATOR(Spin)\n";
    Files::save(frame.project / "spin" / "spin.cpp", spin);
    frame.view.nodes.push_back(Node{.name = "spin"});
    Manifest::refresh(frame.view);
    rows.row("1 param declare spin.cpp float phase, a '{' in the class -> " +
             frame.ran(param_declared,
                       {frame.at("spin/spin.cpp"), "float", "phase"},
                       "projects/p/spin",
                       rows));
    std::string noted = spin;
    noted.replace(noted.find("  static bool"),
                  0,
                  "  /* a note over two rows,\n     its brace { on the second */\n");
    Files::save(frame.project / "spin" / "spin.cpp", noted);
    rows.row("2 param declare spin.cpp float size, a { in a comment over rows -> " +
             frame.ran(param_declared,
                       {frame.at("spin/spin.cpp"), "float", "size"},
                       "projects/p/spin",
                       rows));
  });
  // A name is a field's, so one GLSL keeps passed, as shared did, and the line said it
  // declared the field the build then failed on (F-367); a word a type only starts with
  // passes.
  bench.check("Class.h/check_name", [](Rows &rows) {
    for (const std::string_view name : {"speed",
                                        "shared",
                                        "in",
                                        "float",
                                        "class",
                                        "vec3",
                                        "bvec2",
                                        "vec5",
                                        "vector",
                                        "dmat3x4",
                                        "mat4x5",
                                        "image",
                                        "image2D",
                                        "iimageCube",
                                        "texture",
                                        "utexture2DArray",
                                        "sampler",
                                        "sampler2DMSArray",
                                        "usampler2DShadow",
                                        "samplerCubeArrayShadow",
                                        "sampled",
                                        "subpassInputMS",
                                        "nonuniformEXT",
                                        "sharedX",
                                        "gl_x",
                                        "devicecoherent",
                                        "VULKAN",
                                        "GL_core_profile",
                                        "__LINE__"}) {
      std::string said = "passes";
      try {
        check_name(name);
      } catch (...) {
        said = thrown();
      }
      rows.row(std::format("{} -> {}", name, said));
    }
  });
}

} // namespace VP::bench
