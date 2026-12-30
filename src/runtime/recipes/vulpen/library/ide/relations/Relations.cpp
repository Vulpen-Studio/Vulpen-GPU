// The relations part's operator. The readers of each language's lines and of the seams
// between files sit beside the reading that calls them, in one file's unnamed namespace,
// so two copies of the part never clash; those needing none of its state could move to a
// header beside it, as the graph part's do.
#include "Relations.h"

#include "runtime/Text.h"
#include "runtime/View.h"
#include "shared/Ids.h"
#include "shared/Presented.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <chrono>
#include <filesystem>
#include <format>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace {

// "Then said they unto him, Where is thy Father? Jesus answered, Ye neither know me, nor
// my Father: if ye had known me, ye should have known my Father also." John 8:19

constexpr std::size_t largest = 1 << 19; // bytes of a file read for its lines, at most
// What a frame spends on a reading, at most, past its first, so no frame waits on a
// reading whole (VK02), however fast the build reads, and the first, so a small reading's
// curves come with the boxes; between them a file's lines are read so many bytes at a
// time, so a large file spreads over frames too.
constexpr std::chrono::microseconds frame_time{4000};
constexpr std::chrono::microseconds first_time{8000};
constexpr std::size_t slice = 1 << 16;
// What a reading costs, in bytes of files read, a folder listed counting as a page's:
// what one reads to be small, read again as Poll says, and what one reads at all,
// so its memory stays bounded (A03).
constexpr std::size_t listing = 1 << 12;
constexpr std::size_t small = 1 << 20;
constexpr std::size_t reading_room = 1 << 26;
constexpr std::size_t folder_room = 8192; // folders a reading walks, at most
constexpr std::size_t known_room = 8;     // folders whose relations it keeps, at most
// Frames a folder shown anew waits for its relations, at most, so its boxes come with
// their curves, laid out once, as a reading past a small one's first frame takes a few;
// one that takes longer shows the folder then, and its curves as they come.
constexpr std::uint64_t hold = 15;

// What a file's lines say links it to another, as its name or its extension tells.
enum class Language : std::uint8_t {
  none,
  code,
  python,
  cmake,
  markdown,
  shell,
  manifest
};

Language language_of(const std::filesystem::path &file) {
  static constexpr auto code = std::to_array<std::string_view>({".h",
                                                                ".hpp",
                                                                ".c",
                                                                ".cpp",
                                                                ".cc",
                                                                ".inl",
                                                                ".glsl",
                                                                ".vert",
                                                                ".tesc",
                                                                ".tese",
                                                                ".geom",
                                                                ".frag",
                                                                ".comp"});
  const std::string extension = file.extension().string();
  if (file.filename() == "CMakeLists.txt" || extension == ".cmake")
    return Language::cmake;
  if (extension == ".vlp")
    return Language::manifest;
  if (extension == ".py")
    return Language::python;
  if (extension == ".md")
    return Language::markdown;
  if (extension == ".sh")
    return Language::shell;
  return std::ranges::find(code, extension) != code.end() ? Language::code
                                                          : Language::none;
}

// The ids a document defines, each to the document, as shared/Ids.h reads a row that
// defines one, so the terminal agrees.
void define(std::string_view text,
            const std::string &document,
            std::map<std::string, std::string, std::less<>> &ids) {
  for (const std::string_view row : VP::rows_in(text))
    if (const std::string_view id = defined_id(row); !id.empty())
      ids.try_emplace(std::string(id), document);
}

// Where a line's relation goes, by the layer it is drawn in, and what in the line names
// it.
using Add = std::function<void(std::string, VP_VIEW::Layer, std::string_view)>;

// The relations one line of a file says, by the file's language.
void line_relations(Listed &listed,
                    const std::filesystem::path &folder,
                    Language language,
                    std::string_view line,
                    const Add &add);

// The documents defining the ids a line cites, each from a capital that starts a word,
// as only one may start an id.
void cite(std::string_view line,
          const std::map<std::string, std::string, std::less<>> &ids,
          const Add &add) {
  if (ids.empty())
    return;
  for (std::size_t at = line.find_first_of(id_capitals); at != std::string_view::npos;
       at = line.find_first_of(id_capitals, at + 1)) {
    if (at > 0 && std::isalnum(static_cast<unsigned char>(line[at - 1])))
      continue;
    if (const std::size_t length = id_length(line, at); length > 0) {
      if (const auto found = ids.find(line.substr(at, length)); found != ids.end())
        add(found->second, VP_VIEW::Layer::docs, line.substr(at, length));
      at += length - 1;
    }
  }
}

// What a file links to, line by line: the files and folders its lines name, by its
// language, and the documents defining the ids it cites; of a slice of it, its lines
// numbered past the lines before it. Itself it never links to.
void find(Listed &listed,
          const std::filesystem::path &file,
          std::string_view text,
          std::uint32_t before,
          const std::map<std::string, std::string, std::less<>> &ids,
          std::vector<VP_VIEW::Relation> &relations) {
  const std::string from = file.generic_string();
  std::uint32_t line = before;
  const Add add = [&](std::string to, VP_VIEW::Layer layer, std::string_view said) {
    if (!to.empty() && to != from)
      relations.push_back({.from = from,
                           .to = std::move(to),
                           .layer = layer,
                           .line = line,
                           .said = std::string(said)});
  };
  const Language language = language_of(file);
  for (const std::string_view row : VP::rows_in(text)) {
    ++line;
    line_relations(listed, file.parent_path(), language, row, add);
    cite(row, ids, add);
  }
}

// A Python module as a path: a.b as a/b, its leading dots counting folders up from the
// file's, as a relative import does; a module's file, else a package's folder.
std::string
module(Listed &listed, const std::filesystem::path &folder, std::string_view name) {
  std::filesystem::path from = folder;
  const std::size_t dots = std::min(name.find_first_not_of('.'), name.size());
  for (std::size_t up = 1; up < dots; ++up)
    from = from.parent_path();
  std::string path(name.substr(dots));
  std::ranges::replace(path, '.', '/');
  const std::string file = resolved(listed, from, path + ".py", dots == 0);
  return file.empty() ? resolved(listed, from, path, dots == 0) : file;
}

// The words of a CMake file's line that name a file or a folder, past the variables
// before them, as ${tests}/Barriers.cpp names Barriers.cpp beside the file.
void cmake_line(Listed &listed,
                const std::filesystem::path &folder,
                std::string_view line,
                const Add &add) {
  constexpr std::string_view breaks = " \t\r()\"";
  for (std::size_t at = line.find_first_not_of(breaks); at != std::string_view::npos;) {
    const std::size_t end = std::min(line.find_first_of(breaks, at), line.size());
    std::string_view word = line.substr(at, end - at);
    if (const std::size_t variable = word.rfind('}'); variable != std::string_view::npos)
      word.remove_prefix(variable + 1);
    while (word.starts_with('/'))
      word.remove_prefix(1);
    if (!word.starts_with('-') && word.find_first_of("$<>#") == std::string_view::npos &&
        word.find_first_of("./") != std::string_view::npos)
      add(resolved(listed, folder, word, true), VP_VIEW::Layer::build, word);
    at = line.find_first_not_of(breaks, end);
  }
}

// The links of a document's line to files, as [text](path), past the web's and the
// anchors within it.
void markdown_line(Listed &listed,
                   const std::filesystem::path &folder,
                   std::string_view line,
                   const Add &add) {
  for (std::size_t at = line.find("]("); at != std::string_view::npos;
       at = line.find("](", at + 2)) {
    const std::size_t end = line.find(')', at + 2);
    if (end == std::string_view::npos)
      return;
    std::string_view target = line.substr(at + 2, end - at - 2);
    target = target.substr(0, target.find('#'));
    if (!target.starts_with("http") && !target.starts_with("mailto:"))
      add(resolved(listed, folder, target, false), VP_VIEW::Layer::docs, target);
  }
}

// The shaders a line of C++ loads by their SPIR-V's name, as "Triangle.vert.spv", which
// the build compiles from Triangle.vert beside it: C++ hands the engine what draws with
// it, so data leaves the C++ for the shader.
void loaded(Listed &listed,
            const std::filesystem::path &folder,
            std::string_view line,
            const Add &add) {
  constexpr std::string_view spirv = ".spv\"";
  for (std::size_t end = line.find(spirv); end != std::string_view::npos;
       end = line.find(spirv, end + spirv.size())) {
    const std::size_t open = end == 0 ? std::string_view::npos : line.rfind('"', end - 1);
    if (open == std::string_view::npos)
      continue;
    add(resolved(listed, folder, line.substr(open + 1, end - open - 1), false),
        VP_VIEW::Layer::engine,
        line.substr(open + 1, end + spirv.size() - open - 2));
  }
}

void line_relations(Listed &listed,
                    const std::filesystem::path &folder,
                    Language language,
                    std::string_view line,
                    const Add &add) {
  const std::string_view said = VP::trim(line);
  const auto after = [&](std::string_view start) {
    return said.starts_with(start) ? VP::trim(said.substr(start.size()))
                                   : std::string_view();
  };
  if (language == Language::code && said.starts_with("#include")) {
    const std::string_view name = after("#include");
    if (name.starts_with('"')) {
      const std::string_view included = name.substr(1, name.find('"', 1) - 1);
      add(resolved(listed, folder, included, true), VP_VIEW::Layer::code, included);
    }
  } else if (language == Language::code) {
    loaded(listed, folder, said, add);
  } else if (language == Language::python &&
             (said.starts_with("import ") || said.starts_with("from "))) {
    const std::string_view names =
        said.starts_with("from ") ? after("from") : after("import");
    const std::string_view imported = names.substr(0, names.find_first_of(" ,"));
    add(module(listed, folder, imported), VP_VIEW::Layer::code, imported);
  } else if (language == Language::shell &&
             (said.starts_with("source ") || said.starts_with(". "))) {
    std::string_view name = said.starts_with(". ") ? after(".") : after("source");
    name = name.substr(0, name.find_first_of(VP::blanks));
    add(resolved(listed, folder, name, false), VP_VIEW::Layer::code, name);
  } else if (language == Language::manifest && said.starts_with("recipe")) {
    if (const std::size_t equals = said.find('='); equals != std::string_view::npos) {
      const std::string_view used = VP::trim(said.substr(equals + 1));
      add(recipe(listed, folder, used), VP_VIEW::Layer::structure, used);
    }
  } else if (language == Language::cmake) {
    cmake_line(listed, folder, said.substr(0, said.find('#')), add);
  } else if (language == Language::markdown) {
    markdown_line(listed, folder, said, add);
  }
}

// A file's lines, each with its number, counted from 1, or of a slice of it, past the
// lines before it.
template <class Line>
void each_line(std::string_view text, const Line &line, std::uint32_t before = 0) {
  std::uint32_t number = before;
  for (const std::string_view row : VP::rows_in(text))
    line(row, ++number);
}

bool cpp(const std::filesystem::path &file) {
  static constexpr auto endings =
      std::to_array<std::string_view>({".h", ".hpp", ".cpp", ".cc", ".inl"});
  return std::ranges::find(endings, file.extension().string()) != endings.end();
}

bool shader(const std::filesystem::path &file) {
  static constexpr auto endings = std::to_array<std::string_view>(
      {".glsl", ".vert", ".frag", ".comp", ".tesc", ".tese", ".geom"});
  return std::ranges::find(endings, file.extension().string()) != endings.end();
}

// The stages of a draw in the order its data goes through them, as glslang names them by
// ending; none for a shader that is no stage of a draw.
std::optional<std::size_t> draw_stage(const std::filesystem::path &file) {
  static constexpr auto stages =
      std::to_array<std::string_view>({".vert", ".tesc", ".tese", ".geom", ".frag"});
  const auto found = std::ranges::find(stages, file.extension().string());
  return found == stages.end() ? std::nullopt
                               : std::optional(std::size_t(found - stages.begin()));
}

// A declaration's words, up to its ; or an array's size, but those that say how its
// value is interpolated.
std::vector<std::string_view> declared_words(std::string_view line) {
  static constexpr auto qualifiers = std::to_array<std::string_view>(
      {"flat", "smooth", "noperspective", "centroid", "sample", "patch", "invariant"});
  std::vector<std::string_view> words;
  for (std::size_t at = 0; at < line.size();) {
    const std::size_t end = std::min(line.find_first_of(" \t;[", at), line.size());
    if (end > at)
      words.push_back(line.substr(at, end - at));
    at = line.find_first_not_of(" \t", end);
    if (at == std::string_view::npos || line[at] == ';' || line[at] == '[')
      break;
  }
  std::erase_if(words, [](std::string_view word) {
    return std::ranges::find(qualifiers, word) != qualifiers.end();
  });
  return words;
}

// What a line writes out or reads in, if it declares that: past a layout, whose location
// it keeps, in or out, a type and a name; not a block, nor a built-in, nor a compute
// shader's in, which names no value.
std::optional<Varying> varying_in(std::string_view line, std::uint32_t number) {
  constexpr std::string_view location = "location";
  line = VP::trim(line.substr(0, line.find("//")));
  if (!line.ends_with(';'))
    return std::nullopt;
  Varying varying{.line = number};
  if (line.starts_with("layout")) {
    const std::size_t close = line.find(')');
    const std::size_t at = line.find(location);
    if (close == std::string_view::npos)
      return std::nullopt;
    if (at != std::string_view::npos && at < close) {
      std::uint32_t value = 0;
      const std::size_t digits = line.find_first_of("0123456789", at);
      if (digits < close &&
          std::from_chars(line.data() + digits, line.data() + close, value).ec ==
              std::errc{})
        varying.location = value;
    }
    line = VP::trim(line.substr(close + 1));
  }
  const std::vector<std::string_view> words = declared_words(line);
  if (words.size() != 3 || (words[0] != "in" && words[0] != "out") ||
      words[2].starts_with("gl_"))
    return std::nullopt;
  varying.out = words[0] == "out";
  varying.name = std::string(words[2]);
  return varying;
}

// What a stage writes out or reads in, a line each.
std::vector<Varying> varyings_of(std::string_view text) {
  std::vector<Varying> varyings;
  each_line(text, [&](std::string_view line, std::uint32_t number) {
    if (std::optional<Varying> varying = varying_in(line, number))
      varyings.push_back(std::move(*varying));
  });
  return varyings;
}

// Whether what follows a name in a line assigns to it: past an index and a member, as
// gl_out[i].gl_Position and gl_Position.y, an = that is no ==, or one after + - * /.
bool assigns(std::string_view rest) {
  std::size_t at = rest.find_first_not_of(" \t");
  if (at != std::string_view::npos && rest[at] == '[') {
    at = rest.find(']', at);
    at = at == std::string_view::npos ? at : rest.find_first_not_of(" \t", at + 1);
  }
  if (at != std::string_view::npos && rest[at] == '.')
    at = rest.find_first_not_of(
        " \tabcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_", at + 1);
  if (at != std::string_view::npos &&
      std::string_view("+-*/").find(rest[at]) != std::string_view::npos)
    ++at;
  return at < rest.size() && rest[at] == '=' &&
         (at + 1 == rest.size() || rest[at + 1] != '=');
}

// What a stage hands the next with no declaration, each at the first line writing it: the
// built-ins a vertex, tessellation or geometry stage writes out, as gl_Position, which
// the next reads in as gl_in[].gl_Position, or the rasterizer turns into the pixels a
// fragment stage runs for, and the tessellation levels, which cut the patch the next
// stage places.
std::vector<Varying> builtins_of(std::string_view text) {
  static constexpr auto written = std::to_array<std::string_view>({"gl_Position",
                                                                   "gl_PointSize",
                                                                   "gl_ClipDistance",
                                                                   "gl_CullDistance",
                                                                   "gl_TessLevelOuter",
                                                                   "gl_TessLevelInner",
                                                                   "gl_Layer",
                                                                   "gl_ViewportIndex"});
  std::vector<Varying> builtins;
  each_line(text, [&](std::string_view line, std::uint32_t number) {
    line = line.substr(0, line.find("//"));
    for (const std::string_view name : written)
      for (std::size_t at = line.find(name);
           at != std::string_view::npos &&
           std::ranges::find(builtins, name, &Varying::name) == builtins.end();
           at = line.find(name, at + 1))
        if (assigns(line.substr(at + name.size())))
          builtins.push_back({.name = std::string(name), .line = number, .out = true});
  });
  return builtins;
}

// A call of the Bind a C++ file names a port by: whether data leaves the C++ through it,
// and whether it reaches the node's shaders' pass block, or a C++ connection.
struct Binding {
  std::string_view call;
  bool sends = false;
  bool pass = false;
  bool param = false;
};

// The names a C++ file binds: those quoted after the calls of the Bind that reach its
// node's shaders' pass block, value, upload, texture and readback, those of its C++
// connections, output and input, and its params.
void bind_names(std::string_view text,
                const std::filesystem::path &file,
                std::uint32_t before,
                std::vector<Bound> &bound) {
  static constexpr auto calls =
      std::to_array<Binding>({{.call = ".value<", .sends = true, .pass = true},
                              {.call = ".upload<", .sends = true, .pass = true},
                              {.call = ".texture<", .sends = true, .pass = true},
                              {.call = ".readback<", .sends = false, .pass = true},
                              {.call = ".output<", .sends = true, .pass = false},
                              {.call = ".input<", .sends = false, .pass = false},
                              {.call = ".param<", .param = true}});
  each_line(
      text,
      [&](std::string_view line, std::uint32_t number) {
        for (const Binding &binding : calls)
          for (std::size_t at = line.find(binding.call); at != std::string_view::npos;
               at = line.find(binding.call, at + binding.call.size())) {
            const std::size_t open = line.find("(\"", at + binding.call.size());
            const std::size_t close =
                open == std::string_view::npos ? open : line.find('"', open + 2);
            if (close != std::string_view::npos)
              bound.push_back(
                  {.file = file,
                   .name = std::string(line.substr(open + 2, close - open - 2)),
                   .line = number,
                   .sends = binding.sends,
                   .pass = binding.pass,
                   .param = binding.param,
                   .said = std::string(line.substr(at + 1, close - at)).append(")")});
          }
      },
      before);
}

// The names a shader's pass block declares, the last word of each member, past its
// comments, before an array's size, each with its line, counted from the file's first.
std::vector<Declared> declared_names(std::string_view text) {
  std::vector<Declared> names;
  const std::size_t pass = text.find("uniform Pass");
  const std::size_t open = text.find('{', pass);
  const std::size_t close = text.find('}', open);
  if (pass == std::string_view::npos || open == std::string_view::npos ||
      close == std::string_view::npos)
    return names;
  const auto before =
      static_cast<std::uint32_t>(std::ranges::count(text.substr(0, open), '\n'));
  const std::string_view block = text.substr(open + 1, close - open - 1);
  each_line(block, [&](std::string_view line, std::uint32_t number) {
    line = VP::trim(line.substr(0, line.find("//")));
    if (!line.ends_with(';'))
      return;
    line = VP::trim(line.substr(0, std::min(line.find('['), line.size() - 1)));
    const std::size_t word = line.find_last_of(" \t*");
    names.push_back(
        {.name = std::string(line.substr(word == std::string_view::npos ? 0 : word + 1)),
         .line = before + number,
         .said = std::string(line)});
  });
  return names;
}

// The runs a workgroup a .comp declares, as local_size_x = 64, with its line, past its
// comments: what its node's invocations are a multiple of. None for a shader with none.
std::optional<Declared> workgroup_of(std::string_view text) {
  std::optional<Declared> size;
  each_line(text, [&](std::string_view line, std::uint32_t number) {
    line = line.substr(0, line.find("//"));
    const std::size_t at = line.find(workgroup);
    if (size || at == std::string_view::npos)
      return;
    const std::size_t end = std::min(line.find_first_of(",)", at), line.size());
    size = Declared{.name = std::string(workgroup),
                    .line = number,
                    .said = std::string(VP::trim(line.substr(at, end - at)))};
  });
  return size;
}

// A section's head, which adds the connection it opens, named in quotes. Whether it did,
// so the keys after it are that connection's.
bool connection_head(std::string_view line,
                     const std::filesystem::path &manifest,
                     std::vector<Wired> &wired) {
  const std::size_t open = line.find('"');
  const std::size_t close =
      open == std::string_view::npos ? open : line.find('"', open + 1);
  if (!line.starts_with("[connection") || close == std::string_view::npos)
    return false;
  wired.push_back({.manifest = manifest,
                   .name = std::string(line.substr(open + 1, close - open - 1))});
  return true;
}

// A key of a connection's section: its writer, with the line naming it, or a reader, of
// this frame or the frame before.
void connection_key(std::string_view line, std::uint32_t number, Wired &wired) {
  const std::size_t equals = line.find('=');
  if (equals == std::string_view::npos)
    return;
  const std::string_view key = VP::trim(line.substr(0, equals));
  const std::string_view value = VP::trim(line.substr(equals + 1));
  if (key == "from") {
    wired.from = value;
    wired.line = number;
  } else if (key == "to" || key == VP::before_word) {
    wired.to.emplace_back(value);
  }
}

// A manifest's connections, each with the line naming its writer, past its comments.
std::vector<Wired> wired_of(std::string_view text,
                            const std::filesystem::path &manifest) {
  std::vector<Wired> wired;
  bool inside = false; // a connection's section
  each_line(text, [&](std::string_view line, std::uint32_t number) {
    line = VP::trim(line.substr(0, line.find('#')));
    if (line.starts_with('['))
      inside = connection_head(line, manifest, wired);
    else if (inside)
      connection_key(line, number, wired.back());
  });
  return wired;
}

// The folder of a manifest's node, as RV08 places it, by its name; the manifest's own for
// the top node, a project's top.
std::filesystem::path node_folder(const std::filesystem::path &manifest,
                                  std::string_view node) {
  const std::filesystem::path top = manifest.parent_path();
  return node.empty() || node == VP::top_node ? top : top / VP::path_of(node);
}

// The words of a node's section that count how often its shader runs, and the ending of
// the shader each has run: a dispatch's its .comp, once an invocation, and a draw's its
// .vert, once a vertex of each instance. A .frag runs once a pixel covered, which no word
// counts.
struct Counting {
  std::string_view word;
  std::string_view ending;
};
constexpr auto counting = std::to_array<Counting>(
    {{"invocations", ".comp"}, {"vertex_count", ".vert"}, {"instance_count", ".vert"}});

// What a manifest is made of, past the recipes line_relations finds: each node whose
// folder is there, as one using a recipe of the library has none, and each view it hosts,
// from inner/view.vlp where its file is left out, both after the manifest; and before it
// each file a param names from its node's folder. And what it gives its nodes, a param or
// an image's format each, and how often it has each one's shader run.
void sections_of(Listed &listed,
                 std::string_view text,
                 const std::filesystem::path &manifest,
                 std::vector<VP_VIEW::Relation> &found,
                 std::vector<Given> &given) {
  std::filesystem::path folder; // of the node whose section it is; empty in any other
  std::string view;             // the view whose section it is; empty in any other
  const auto add =
      [&](std::string to, std::uint32_t line, std::string said, bool onward) {
        if (!to.empty())
          found.push_back({.from = manifest.generic_string(),
                           .to = std::move(to),
                           .layer = VP_VIEW::Layer::structure,
                           .line = line,
                           .said = std::move(said),
                           .onward = onward});
        return !to.empty();
      };
  const auto there = [&](const std::filesystem::path &path) {
    const std::filesystem::path at = as_listed(path);
    return listed.there(at) ? at.generic_string() : std::string();
  };
  bool hosted = false; // whether the view's file is found where it is when left out
  each_line(text, [&](std::string_view line, std::uint32_t number) {
    line = VP::trim(line.substr(0, line.find('#')));
    if (line.starts_with('[')) {
      const std::size_t open = std::min(line.find('"'), line.size() - 1);
      const std::size_t close = line.find('"', open + 1);
      const std::string name(
          close == line.npos ? "" : line.substr(open + 1, close - open - 1));
      folder.clear();
      view.clear();
      if (name.empty())
        return;
      if (line.starts_with("[node")) {
        folder = node_folder(manifest, name);
        add(there(folder), number, std::format("node {}", name), true);
      } else if (line.starts_with("[view")) {
        view = std::format("view {}", name);
        hosted = add(
            there(manifest.parent_path() / name / VP::manifest_file), number, view, true);
      }
      return;
    }
    const std::size_t equals = std::min(line.find('='), line.size());
    const std::string_view key = VP::trim(line.substr(0, equals));
    const std::string_view value =
        equals < line.size() ? VP::trim(line.substr(equals + 1)) : std::string_view();
    if (!view.empty() && key == "file") {
      if (hosted)
        found.pop_back();
      hosted = add(there(manifest.parent_path() / value), number, view, true);
    } else if (!folder.empty() && (key == "param" || key == "image")) {
      const std::size_t set = std::min(value.find('='), value.size());
      const std::string name(VP::trim(value.substr(0, set)));
      given.push_back({.manifest = manifest,
                       .folder = folder,
                       .name = name,
                       .line = number,
                       .param = key == "param"});
      const std::string_view to =
          set < value.size() ? VP::trim(value.substr(set + 1)) : std::string_view();
      if (key == "param" && to.find_first_of("./") != to.npos)
        add(resolved(listed, folder, to, false), number, std::string(value), false);
    } else if (const auto counts = std::ranges::find(counting, key, &Counting::word);
               !folder.empty() && !value.empty() && counts != counting.end()) {
      given.push_back({.manifest = manifest,
                       .folder = folder,
                       .name = std::format("{} {}", key, value),
                       .line = number,
                       .runs = counts->ending});
    }
  });
}

// The folder shown as a view's nodes, as the graph shows its inside: a node for it and
// one each folder in it, holding their files, and one each folder in those, which their
// boxes list; named by its path from base, joined by /, the folder holding its
// repository's top, so a folder keeps its name whichever level shows it, as the graph
// keeps its place by it. Hidden ones too, as .git, so a repository shows whole.
VP::View tree_of(VP::FilePort &files,
                 const std::filesystem::path &shown,
                 const std::filesystem::path &base) {
  VP::View tree;
  std::vector<std::filesystem::path> level{shown};
  for (const bool listed : {true, true, false}) {
    std::vector<std::filesystem::path> inner;
    for (const std::filesystem::path &folder : level) {
      VP::Node node{.name = folder.lexically_relative(base).generic_string(),
                    .folder = folder};
      for (const std::string &name :
           listed ? names_in(files, folder.string()) : std::vector<std::string>{})
        if (name.ends_with('/'))
          inner.push_back(folder / name.substr(0, name.size() - 1));
        else
          node.files.push_back(name);
      tree.nodes.push_back(std::move(node));
    }
    level = std::move(inner);
  }
  return tree;
}

// A folder a tool keeps its state in, as a build tree, which CMake marks with its cache,
// or a Python environment, which its config marks: as a hidden folder, it holds none of
// the relations of the files a person writes, but many files of its own.
bool tool_state(const std::vector<std::string> &names) {
  static constexpr auto marks =
      std::to_array<std::string_view>({"CMakeCache.txt", "pyvenv.cfg"});
  return std::ranges::any_of(names, [](const std::string &name) {
    return std::ranges::find(marks, name) != marks.end();
  });
}

bool same(const VP::View &a, const VP::View &b) {
  return std::ranges::equal(
      a.nodes, b.nodes, [](const VP::Node &one, const VP::Node &two) {
        return one.name == two.name && one.files == two.files;
      });
}

// A view's nodes by what same() compares, their names and files, so a view read is kept
// without its params and connections.
VP::View names_and_files(const VP::View &view) {
  VP::View kept;
  for (const VP::Node &node : view.nodes)
    kept.nodes.push_back({.name = node.name, .files = node.files});
  return kept;
}

} // namespace

// A rebuild binds the part again, as any edit of its view does, as a file opened in the
// editor sets its param; the reading goes on, and what it read stays, unless the folder
// or the documents to read changed, so a big folder's curves do not go while it is read
// again.
void Relations::bind(VP::Bind &node) {
  _relations = &node.output<VP_VIEW::Relations>("relations");
  _relations->node = node.name();
  _relations->view = node.view_name();
  // As open names it, a / after it or not, in quotes where it holds a blank, as cd gives
  // it (F-374).
  std::string folder =
      as_listed(VP::unquoted(node.param<std::string>("folder", ""))).string();
  std::string docs =
      (std::filesystem::path(node.folder()) / node.param<std::string>("docs"))
          .lexically_normal()
          .string();
  if (folder != _folder || docs != _docs)
    _stale = true;
  _relations->asked = folder;
  _folder = std::move(folder);
  _docs = std::move(docs);
  _project = node.sets(project_param)
                 ? std::optional(node.param<std::string>(project_param))
                 : std::nullopt;
}

// Read as the folder or the view shown changes, as an edit replaces the view: as much as
// first_time reads at once, so a small reading's relations come with the boxes, and the
// rest frame_time a frame; a folder shows with its relations once they are read, for
// hold frames at most, and then alone, as a view's boxes show at once and its curves as
// they come; and again once Poll says, a little a frame, so a file changed on disk
// shows: after a small reading always, after a large one once a name in the folder's
// boxes changed. No frame waits on a large reading whole (VK02). Only how many frames a
// reading takes depends on the time; what it finds does not (C01).
void Relations::cook(VP::Cook &frame) {
  const auto now = std::chrono::steady_clock::now();
  _poll.hear(frame.input(), frame.seconds());
  // As its project param says, so a hidden desk's graph keeps what it read.
  const std::string shown(
      desk_view([&](std::string_view name) { return frame.view(name); },
                _project,
                frame.commands().current(),
                _shown));
  const VP::View *const view = _folder.empty() ? frame.unfolded(shown) : nullptr;
  if (_stale || view != _read_view || (view && !same(*view, _read_nodes)) ||
      shown != _shown) {
    _stale = false;
    _read_view = view;
    _read_nodes = view ? names_and_files(*view) : VP::View();
    _shown = shown;
    start(frame.files(), view);
    // The top, as start finds it at once, so cd / goes there while the folder is read.
    _relations->top = _top;
    _holding = !_folder.empty();
    if (step(frame.files(), now + first_time))
      publish(frame);
    else if (!recall() && !_holding)
      publish_tree();
    return;
  }
  if (!_reading) {
    if (!_poll.due(frame.seconds()))
      return;
    if (_bytes > small && !renamed(frame.files())) {
      _poll.read(frame.seconds());
      return;
    }
    start(frame.files(), view);
  }
  ++_frames;
  if (step(frame.files(), now + frame_time))
    publish(frame);
  else if (_holding && _frames >= hold)
    publish_tree();
}

// Whether a file or folder the folder shown names came or went since it was read, as
// listing it and the folders in it again says, which a large folder is asked in place of
// a reading: its boxes show the names as they are at once, with the curves it had till
// the reading that follows. A tree whose listing alone is no small reading is not asked.
bool Relations::renamed(VP::FilePort &files) {
  if (_folder.empty() || _relations->tree.nodes.size() > small / listing)
    return false;
  VP::View tree = tree_of(files, _folder, std::filesystem::path(_top).parent_path());
  if (same(tree, _relations->tree))
    return false;
  _relations->tree = std::move(tree);
  ++_relations->changes;
  return true;
}

// A reading begun: the folder's tree and the top going up stops at, the folder to walk
// for the files below it, or the files of the view, a recipe's once however many nodes
// use it, and the ids the documents define.
void Relations::start(VP::FilePort &files, const VP::View *view) {
  _reading = true;
  _frames = 0;
  _listed.clear();
  _top = _folder.empty()
             ? std::string()
             : VP_VIEW::top_from(repository_top(files, _folder), _folder, _top);
  _tree = _folder.empty()
              ? VP::View{}
              : tree_of(files, _folder, std::filesystem::path(_top).parent_path());
  _walk.clear();
  _walked = 0;
  _sources.clear();
  if (!_folder.empty())
    _walk.emplace_back(_folder);
  if (_folder.empty() && view && !view->file.empty())
    _sources.push_back(view->file.lexically_normal());
  for (std::size_t node = 0; _folder.empty() && view && node < view->nodes.size(); ++node)
    for (const std::string &file : view->nodes[node].files)
      if (language_of(file) != Language::none)
        _sources.push_back(view->nodes[node].folder / file);
  std::ranges::sort(_sources);
  _sources.erase(std::ranges::unique(_sources).begin(), _sources.end());
  _next = 0;
  _text.clear();
  _sliced = 0;
  _lines = 0;
  _read = 0;
  _found.clear();
  _ids.clear();
  _bound.clear();
  _declared.clear();
  _varyings.clear();
  _wired.clear();
  _given.clear();
  for (const std::string &name : files.list(_docs))
    if (name.ends_with(".md"))
      define(files.read((std::filesystem::path(_docs) / name).string()),
             (std::filesystem::path(_docs) / name).generic_string(),
             _ids);
}

// The reading, from where it got, until the time given: first the folders below the
// folder shown, each listed once, for the files to read, past the hidden ones and those a
// tool keeps its state in, which hold the state of tools, as .git and a build tree, and
// no line read here; then the files, slice lines at a time. Returns whether the reading
// is done, as it is once it read reading_room bytes.
bool Relations::step(VP::FilePort &files, std::chrono::steady_clock::time_point until) {
  Listed listed(files, _listed);
  const auto spent = [&] { return std::chrono::steady_clock::now() >= until; };
  for (; _walked < _walk.size() && !spent(); ++_walked) {
    const std::filesystem::path folder = _walk[_walked];
    _read += listing;
    const std::vector<std::string> &names = listed.names(folder.string());
    if (_walked > 0 && tool_state(names))
      continue;
    for (const std::string &name : names)
      if (name.starts_with('.'))
        continue;
      else if (name.ends_with('/') && _walk.size() < folder_room)
        _walk.push_back(folder / name.substr(0, name.size() - 1));
      else if (!name.ends_with('/') && language_of(name) != Language::none)
        _sources.push_back(folder / name);
  }
  while (_next < _sources.size() && _read < reading_room && !spent())
    if (read_slice(files, listed))
      ++_next;
  return _walked == _walk.size() && (_next == _sources.size() || _read >= reading_room);
}

// The next lines of the file the reading is at, a slice of them ending at a line's end,
// read whole once its first slice comes; whether the file is done, as one gone since it
// was listed is, and one larger than largest, whose lines are not read. Once its last
// slice is read, what only the whole file says: a shader's pass block and what its stage
// passes on, and a manifest's sections and connections.
bool Relations::read_slice(VP::FilePort &files, Listed &listed) {
  const std::filesystem::path &file = _sources[_next];
  if (_sliced == 0) {
    // At most a byte past largest, so a file of gigabytes costs a frame no more than one
    // at the bound does (F-192).
    try {
      _text = files.first_bytes(file.string(), largest + 1);
    } catch (const std::runtime_error &) {
      return true;
    }
    _read += _text.size();
    if (_text.size() > largest)
      return true;
  }
  const std::size_t end =
      std::min(_text.find('\n', std::min(_sliced + slice, _text.size())), _text.size());
  const std::string_view lines = std::string_view(_text).substr(_sliced, end - _sliced);
  find(listed, file, lines, _lines, _ids, _found);
  if (cpp(file))
    bind_names(lines, file, _lines, _bound);
  _lines += static_cast<std::uint32_t>(std::ranges::count(lines, '\n')) + 1;
  _sliced = end + 1;
  if (_sliced < _text.size())
    return false;
  if (shader(file)) {
    std::vector<Declared> names = declared_names(_text);
    if (std::optional<Declared> size = workgroup_of(_text))
      names.push_back(std::move(*size));
    _declared.emplace(file, std::move(names));
    if (draw_stage(file)) {
      std::vector<Varying> passed = varyings_of(_text);
      std::ranges::move(builtins_of(_text), std::back_inserter(passed));
      _varyings.emplace(file, std::move(passed));
    }
  } else if (language_of(file) == Language::manifest) {
    sections_of(listed, _text, file, _found, _given);
    if (!_folder.empty())
      std::ranges::move(wired_of(_text, file), std::back_inserter(_wired));
  }
  _sliced = 0;
  _lines = 0;
  return true;
}

// A folder read lately, shown with what was found then, while it is read again, which
// hands them on again only if they changed; whether it was.
bool Relations::recall() {
  const auto known = std::ranges::find(_known, _folder, &Known::folder);
  if (_folder.empty() || known == _known.end())
    return false;
  _holding = false;
  _relations->folder = _folder;
  _relations->top = _top;
  _relations->tree = _tree;
  _relations->relations = known->relations;
  ++_relations->changes;
  return true;
}

// The folder shown, while its relations are still read past the frames it waits for
// them: no curve, rather than those of what was shown before.
void Relations::publish_tree() {
  _holding = false;
  _relations->folder = _folder;
  _relations->top = _top;
  _relations->tree = _tree;
  _relations->relations.clear();
  ++_relations->changes;
}

// The reading handed to the graph, if it changed anything, a relation once for each name
// that says it, at the first line saying it, so a tip lists each include, id or bound
// name once; what it read, and in how many frames, goes to the log at debug, so a person
// sees what a folder costs (C03, C09).
void Relations::publish(VP::Cook &frame) {
  _reading = false;
  _holding = false;
  // A folder shows its repository, so what lies past its top, as the system's files a
  // build's CMake names, is no relation of it.
  if (!_top.empty())
    std::erase_if(_found, [&](const VP_VIEW::Relation &relation) {
      const std::filesystem::path within =
          std::filesystem::path(relation.to).lexically_relative(_top);
      return within.empty() || *within.begin() == "..";
    });
  index_folders();
  relate_seams();
  relate_stages();
  relate_wires();
  relate_given();
  _in_folder.clear();
  const auto said = [](const VP_VIEW::Relation &relation) {
    return std::tie(relation.from, relation.to, relation.layer, relation.said);
  };
  std::ranges::sort(_found, {}, [](const VP_VIEW::Relation &relation) {
    return std::tie(
        relation.from, relation.to, relation.layer, relation.said, relation.line);
  });
  _found.erase(std::ranges::unique(_found, {}, said).begin(), _found.end());
  frame.log(VP::Level::debug,
            std::format("read {} files and {} folders of {}, {} KB in {} frames, "
                        "finding {} relations",
                        _next,
                        _walked,
                        _folder.empty() ? std::format("view {}", _shown) : _folder,
                        _read >> 10,
                        _frames + 1,
                        _found.size()));
  _poll.read(frame.seconds());
  _bytes = _read;
  if (!_folder.empty()) {
    std::erase_if(_known, [&](const Known &known) { return known.folder == _folder; });
    _known.push_back({.folder = _folder, .relations = _found});
    if (_known.size() > known_room)
      _known.erase(_known.begin());
  }
  if (_found == _relations->relations && _folder == _relations->folder &&
      _top == _relations->top && same(_tree, _relations->tree))
    return;
  _relations->folder = _folder;
  _relations->top = _top;
  _relations->tree = std::move(_tree);
  _relations->relations = std::move(_found);
  ++_relations->changes;
}

// What the files read bind, declare and pass on, by their folders, in the order they
// were read, so each relation below looks in one folder rather than every file read.
void Relations::index_folders() {
  _in_folder.clear();
  for (const Bound &bind : _bound)
    _in_folder[bind.file.parent_path()].bound.push_back(&bind);
  for (const auto &[file, names] : _declared)
    _in_folder[file.parent_path()].declared.emplace_back(&file, &names);
  for (const auto &[file, varyings] : _varyings)
    _in_folder[file.parent_path()].varyings.emplace_back(&file, &varyings);
}

// What C++ binds in its node's shaders' pass block, the engine carries between it and
// the shader of its folder declaring it: from the C++, at its line, to the shader, or for
// a readback from the shader, at the member's line, to the C++.
void Relations::relate_seams() {
  for (const auto &[folder, in] : _in_folder)
    for (const Bound *bind : in.bound)
      for (const auto &[file, names] : in.declared) {
        const auto declared = std::ranges::find(*names, bind->name, &Declared::name);
        if (!bind->pass || declared == names->end())
          continue;
        const std::string cpp = bind->file.generic_string();
        const std::string glsl = file->generic_string();
        _found.push_back({.from = bind->sends ? cpp : glsl,
                          .to = bind->sends ? glsl : cpp,
                          .layer = VP_VIEW::Layer::engine,
                          .line = bind->sends ? bind->line : declared->line,
                          .said = bind->name});
      }
}

// A stage reads in what the nearest stage before it in its folder writes out, as its
// fragment shader reads its vertex shader's color, matched as the stages match them, by
// location, or by name where either gives none, and the built-ins it writes, as
// gl_Position, which the engine hands on whether the reader names them or not, as a
// stage left out stops the draw: the engine carries it from the writer, at the line
// writing it out, to the reader.
void Relations::relate_stages() {
  for (const auto &[reader, ins] : _varyings) {
    const std::size_t stage = *draw_stage(reader);
    const std::filesystem::path *writer = nullptr;
    const std::vector<Varying> *written = nullptr;
    for (const auto &[file, outs] : _in_folder.at(reader.parent_path()).varyings)
      if (*draw_stage(*file) < stage &&
          (!writer || *draw_stage(*file) > *draw_stage(*writer))) {
        writer = file;
        written = outs;
      }
    if (!writer)
      continue;
    for (const Varying &in : ins) {
      if (in.out)
        continue;
      const std::vector<Varying> &outs = *written;
      const auto out = std::ranges::find_if(outs, [&](const Varying &each) {
        return each.out && (in.location && each.location ? *in.location == *each.location
                                                         : in.name == each.name);
      });
      if (out != outs.end())
        _found.push_back({.from = writer->generic_string(),
                          .to = reader.generic_string(),
                          .layer = VP_VIEW::Layer::engine,
                          .line = out->line,
                          .said = in.name});
    }
    for (const Varying &out : *written)
      if (out.out && out.name.starts_with("gl_"))
        _found.push_back({.from = writer->generic_string(),
                          .to = reader.generic_string(),
                          .layer = VP_VIEW::Layer::engine,
                          .line = out.line,
                          .said = out.name});
  }
}

// A connection of a manifest in the folder shown, between two nodes in its folder, as
// RV08 places them: the engine carries it from the file of the writer's node that writes
// the port, at the line doing so, to the file of each reader's node that reads it, so a
// project's C++ and shaders show joined where its manifest joins them.
void Relations::relate_wires() {
  // A port of the top node, as .color, is the manifest's folder's.
  const auto folder_of = [](const Wired &wired, std::string_view end) {
    return node_folder(wired.manifest, VP::port_node(end));
  };
  for (const Wired &wired : _wired) {
    if (wired.from.find('.') == std::string::npos)
      continue; // a view's window, which no file of this folder writes
    const auto writer =
        port_file(folder_of(wired, wired.from), VP::short_name(wired.from), true);
    for (const std::string &to : wired.to) {
      const auto reader =
          to.find('.') == std::string::npos
              ? std::nullopt
              : port_file(folder_of(wired, to), VP::short_name(to), false);
      if (writer && reader && writer->first != reader->first)
        _found.push_back({.from = writer->first.generic_string(),
                          .to = reader->first.generic_string(),
                          .layer = VP_VIEW::Layer::engine,
                          .line = writer->second,
                          .said = wired.name});
    }
  }
}

// What a manifest gives a node, the engine hands to the files of its folder taking it by
// its name: a param to the C++ asking for it and to each shader whose pass block declares
// it, as an image's format too. A count it hands to no name: it has the one shader of
// the folder with the count's ending run so often, in a layer of its own. A param and a
// count go with what the file reached declares of them: the member or the call taking
// the param, and of its invocations the .comp's runs a workgroup.
void Relations::relate_given() {
  for (const Given &given : _given) {
    const auto in = _in_folder.find(given.folder);
    if (in == _in_folder.end())
      continue;
    const bool counts = !given.runs.empty();
    const bool told = counts || given.param;
    const auto hand = [&](const std::filesystem::path &file,
                          std::string_view taken,
                          std::uint32_t at) {
      _found.push_back({.from = given.manifest.generic_string(),
                        .to = file.generic_string(),
                        .layer = counts ? VP_VIEW::Layer::runs : VP_VIEW::Layer::engine,
                        .line = given.line,
                        .said = given.name,
                        .onward = counts,
                        .taken = std::string(told ? taken : std::string_view()),
                        .taken_line = told ? at : 0});
    };
    for (const Bound *bind : in->second.bound)
      if (!counts && bind->param && bind->name == given.name)
        hand(bind->file, bind->said, bind->line);
    for (const auto &[file, names] : in->second.declared) {
      if (counts && file->extension().string() != given.runs)
        continue;
      const auto declared =
          std::ranges::find(*names, counts ? workgroup : given.name, &Declared::name);
      if (declared != names->end())
        hand(*file, declared->said, declared->line);
      else if (counts)
        hand(*file, {}, 0);
    }
  }
}

// The file of a node's folder that writes a port, or reads it, and the line saying so:
// C++ binding it as data leaving it, or reaching it, else a shader whose pass block
// declares it, or whose stage writes it out, or reads it in; none for none.
std::optional<std::pair<std::filesystem::path, std::uint32_t>> Relations::port_file(
    const std::filesystem::path &folder, std::string_view port, bool writes) const {
  const auto in = _in_folder.find(folder);
  if (in == _in_folder.end())
    return std::nullopt;
  for (const Bound *bind : in->second.bound)
    if (!bind->param && bind->name == port && bind->sends == writes)
      return std::pair(bind->file, bind->line);
  for (const auto &[file, names] : in->second.declared)
    if (const auto declared = std::ranges::find(*names, port, &Declared::name);
        declared != names->end())
      return std::pair(*file, declared->line);
  for (const auto &[file, varyings] : in->second.varyings)
    if (const auto varying = std::ranges::find_if(
            *varyings,
            [&](const Varying &each) { return each.name == port && each.out == writes; });
        varying != varyings->end())
      return std::pair(*file, varying->line);
  return std::nullopt;
}

VP_OPERATOR(Relations);
