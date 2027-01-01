#pragma once

#include "baseclasses/Pipelines.h"
#include "baseclasses/Shader.h"
#include "runtime/Operator.h"
#include "runtime/Text.h"
#include "runtime/View.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

// The schedule is three files, which share what this header holds and no other file
// includes: Schedule.cpp builds the view's GPU work, Binder.cpp binds and cooks each
// node's operator, and Checks.cpp holds what the loader refuses (A02).
namespace VP {

// "The grace of the Lord Jesus Christ, and the love of God, and the communion of the Holy
// Ghost, be with you all. Amen." 2 Corinthians 13:14

// The param's text as a T at out, which the field's offset gives, the T's components
// one after another, as std140 lays a vector; false when it does not parse.
template <class T> bool parse(std::string_view text, std::byte *out) {
  T value{};
  if (!parse_param(text, value))
    return false;
  if (out)
    std::memcpy(out, &value, sizeof value);
  return true;
}

// A param's text as the bytes of the field's GLSL type, of the first of Types the field
// is; false when it does not parse, or the field is none of them.
template <class... Types>
bool write_as(std::string_view text, std::string_view type, std::byte *out) {
  bool written = false;
  ((type == glsl_type<Types> && (written = parse<Types>(text, out), true)) || ...);
  return written;
}

// A param's text as the bytes of the field's GLSL type, a number or a vector of them;
// false when it does not parse.
inline bool write_value(std::string_view text, std::string_view type, std::byte *out) {
  return write_as<float,
                  std::int32_t,
                  std::uint32_t,
                  glm::vec2,
                  glm::vec3,
                  glm::vec4,
                  glm::ivec2,
                  glm::ivec3,
                  glm::ivec4,
                  glm::uvec2,
                  glm::uvec3,
                  glm::uvec4>(text, type, out);
}

inline bool reads(Access access) {
  return access != Access::write;
}

inline bool writes(Access access) {
  return access != Access::read;
}

// Where the build puts a shader's SPIR-V: beside it in the node's folder of the build
// tree.
inline std::filesystem::path spirv_of(const std::filesystem::path &folder,
                                      std::string_view shader) {
  return folder / (std::string(shader) + ".spv");
}

// A node runs the operator its operator word names, or with none the one its folder's C++
// registers, which Modules::sole finds.
inline bool runs_operator(const Node &node) {
  return !node.operator_name.empty() ||
         std::ranges::any_of(
             node.files, [](const std::string &file) { return file.ends_with(".cpp"); });
}

// Whether the only draw stage its folder holds is this one.
inline bool holds_alone(const Node &node, std::string_view stage) {
  return std::ranges::all_of(stages, [&](std::string_view each) {
    return each == compute_stage || holds_stage(node, each) == (each == stage);
  });
}

// A node whose folder holds a lone .vert draws as a vertex node, with the fragment node
// its varyings reach, whose folder holds a lone .frag; one holding every stage its draw
// needs draws on its own. Draw stages that lack one draw nothing yet, which is no
// mistake, as the next file made may bring it.
inline bool is_vertex(const Node &node) {
  return holds_alone(node, vertex_stage);
}
inline bool is_fragment(const Node &node) {
  return holds_alone(node, fragment_stage);
}
inline bool is_draw(const Node &node) {
  return is_vertex(node) ||
         (holds_stage(node, vertex_stage) && missing_stages(node.files).empty());
}
inline bool lacks_stages(const Node &node) {
  return !is_draw(node) && !is_fragment(node) && !missing_stages(node.files).empty();
}

// A draw's stages in the order its data goes through them, each with the stage Vulkan
// runs it as and the device feature past the floor it needs, by Vulkan's name (VK04),
// which a GPU may lack (RVK01); none for none.
struct DrawStage {
  std::string_view extension;
  VkShaderStageFlagBits stage = VK_SHADER_STAGE_VERTEX_BIT;
  std::string_view feature;
};
inline constexpr std::array<DrawStage, 5> draw_stages{
    {{vertex_stage, VK_SHADER_STAGE_VERTEX_BIT, {}},
     {tessellation_control_stage,
      VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT,
      "tessellationShader"},
     {tessellation_evaluation_stage,
      VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT,
      "tessellationShader"},
     {geometry_stage, VK_SHADER_STAGE_GEOMETRY_BIT, "geometryShader"},
     {fragment_stage, VK_SHADER_STAGE_FRAGMENT_BIT, {}}}};

// A draw's instances when its node gives them as a number, one when it gives none;
// nothing when the used length of a port's buffer counts them.
inline std::optional<std::uint32_t> instance_number(const Node &node) {
  if (node.instance_count.empty())
    return 1;
  return number_in<std::uint32_t>(node.instance_count);
}

// The formats an image may take (V04), by Vulkan's names (VK04), each with the pixel C++
// fills it with, byte for byte, as pixel_type names it, and the name GLSL gives it, by
// which GpuLayout.glsl declares the array and the store of an image a dispatch stores
// into; none for sRGB, which no GPU stores into. A GPU need not take each: one it cannot
// sample filtered, draw into or store into, as asked, is refused by its name, as a linear
// sampler would read it as each vendor likes (GLSL02).
struct PixelFormat {
  std::string_view name;
  VkFormat format = VK_FORMAT_UNDEFINED;
  std::string_view pixel;
  std::uint32_t bytes = 0;
  std::string_view stored;
};
inline constexpr std::array<PixelFormat, 14> pixel_formats{
    {{"R8_UNORM", VK_FORMAT_R8_UNORM, "uint8", 1, "r8"},
     {"R8G8_UNORM", VK_FORMAT_R8G8_UNORM, "u8vec2", 2, "rg8"},
     {"R8G8B8A8_UNORM", VK_FORMAT_R8G8B8A8_UNORM, "u8vec4", 4, "rgba8"},
     {"R8G8B8A8_SRGB", VK_FORMAT_R8G8B8A8_SRGB, "u8vec4", 4, ""},
     {"A2B10G10R10_UNORM_PACK32",
      VK_FORMAT_A2B10G10R10_UNORM_PACK32,
      "uint32",
      4,
      "rgb10_a2"},
     {"R16_UNORM", VK_FORMAT_R16_UNORM, "uint16", 2, "r16"},
     {"R16G16B16A16_UNORM", VK_FORMAT_R16G16B16A16_UNORM, "u16vec4", 8, "rgba16"},
     {"R16_SFLOAT", VK_FORMAT_R16_SFLOAT, "uint16", 2, "r16f"},
     {"R16G16_SFLOAT", VK_FORMAT_R16G16_SFLOAT, "u16vec2", 4, "rg16f"},
     {"R16G16B16A16_SFLOAT", VK_FORMAT_R16G16B16A16_SFLOAT, "u16vec4", 8, "rgba16f"},
     {"B10G11R11_UFLOAT_PACK32",
      VK_FORMAT_B10G11R11_UFLOAT_PACK32,
      "uint32",
      4,
      "r11f_g11f_b10f"},
     {"R32_SFLOAT", VK_FORMAT_R32_SFLOAT, "float", 4, "r32f"},
     {"R32G32_SFLOAT", VK_FORMAT_R32G32_SFLOAT, "vec2", 8, "rg32f"},
     {"R32G32B32A32_SFLOAT", VK_FORMAT_R32G32B32A32_SFLOAT, "vec4", 16, "rgba32f"}}};
// What an image takes when its node gives it no format.
inline constexpr std::string_view default_format = "R8G8B8A8_UNORM";
// What an image a dispatch stores into takes when its node gives it no format: rgba8.
inline constexpr std::string_view stored_format = "R8G8B8A8_UNORM";
// What a view's window renders into while the view hosting it takes it: sRGB, as the
// window prefers, so the view's draws blend and band as they would in a window of their
// own.
inline constexpr std::string_view window_format = "R8G8B8A8_SRGB";

inline const PixelFormat *pixel_format(std::string_view name) {
  const auto found = std::ranges::find(pixel_formats, name, &PixelFormat::name);
  return found == pixel_formats.end() ? nullptr : &*found;
}

// The format the node's image word gives its port, or fallback where it gives none; null
// for a format there is not, which check_images names.
inline const PixelFormat *
port_format(const Node &node, std::string_view port, std::string_view fallback) {
  const auto word = std::ranges::find(node.images, port, &ImagePort::port);
  return pixel_format(word == node.images.end() ? fallback
                                                : std::string_view(word->format));
}

// The size a param gives an image a dispatch stores into, as its width and height in
// pixels; none for text that names no size.
inline std::optional<VkExtent2D> stored_size(std::string_view text) {
  glm::uvec2 size{};
  if (!parse_param(text, size) || size.x == 0 || size.y == 0)
    return std::nullopt;
  return VkExtent2D{size.x, size.y};
}

// A buffer's element as C++ writes or reads it, described as reflection describes the
// shader's: its size as the stride, its GLSL type, or a struct's members.
inline Field element_field(std::string_view port, const Element &element) {
  Field field{.name = std::string(port),
              .type = std::string(element.type),
              .stride = static_cast<std::uint32_t>(element.size)};
  for (const Member &member : element.members)
    field.members.push_back({.name = std::string(member.name),
                             .type = std::string(member.type),
                             .offset = static_cast<std::uint32_t>(member.offset)});
  return field;
}

// Where C++ and a shader disagree on a buffer's element, each naming both sides; none
// when a struct agrees member for member, by name, type and offset (A02, RA03). A struct
// both read from one header names no member, only itself: its text is the shader's, so
// it agrees when its name and its size do, as the padding a shader lays before a vector
// and after the struct, and C++ does not, makes it another size.
inline std::vector<std::string>
disagreements(const Field &cpp, const Field &glsl, std::string_view verb) {
  const bool members = !cpp.members.empty();
  const bool both = !members && !glsl.members.empty() && cpp.type == glsl.type;
  if (cpp.stride != glsl.stride || (!members && cpp.type != glsl.type) ||
      (members && glsl.members.empty()))
    return {std::format(
        "the operator {} {} as {}-byte {}, but the shader holds {}-byte {}{}",
        verb,
        glsl.name,
        cpp.stride,
        members ? "structs" : cpp.type,
        glsl.stride,
        glsl.type,
        both ? ": a shader lays a vec2 at a multiple of 8 bytes and a vec3 or "
               "vec4 at a multiple of 16, and rounds the struct up so, where "
               "C++ packs them at 4; order and fill the members so that both "
               "agree, as a vec4 in a vec3's place"
             : "")};
  if (!members)
    return {};
  std::vector<std::string> found;
  for (const Field &member : glsl.members) {
    const auto named = std::ranges::find(cpp.members, member.name, &Field::name);
    if (named == cpp.members.end())
      found.push_back(std::format(
          "{}: the shader's {} holds {}, which the C++ struct's members() does not name",
          glsl.name,
          glsl.type,
          member.name));
    else if (named->type != member.type || named->offset != member.offset)
      found.push_back(std::format(
          "{}: member {} is {} at byte {} in C++, but {} at byte {} in the shader",
          glsl.name,
          member.name,
          with_article(named->type),
          named->offset,
          with_article(member.type),
          member.offset));
  }
  for (const Field &member : cpp.members)
    if (std::ranges::find(glsl.members, member.name, &Field::name) == glsl.members.end())
      found.push_back(std::format("{}: the C++ struct names {}, which the shader's {} "
                                  "does not hold",
                                  glsl.name,
                                  member.name,
                                  glsl.type));
  return found;
}

// How far a smoothed time moves toward each frame's, so it follows over about 0.9 s at 60
// frames a second: slow enough to read, quick enough to show a change while one looks.
inline constexpr float smoothing = 1.0f / 54.0f;

// A frame's time, the last, and the smoothed one moved toward it, or set to it, the
// first time one is known.
inline void smooth(float &smoothed, float &last, bool &known, float took) {
  last = took;
  smoothed = known ? smoothed + (took - smoothed) * smoothing : took;
  known = true;
}

// A loose port that holds what another reads or writes, which a line joining the two
// would name. last: one a wire may start at, but not what a person likely means: a buffer
// its node changes in place or reads back for itself, or a draw's depth beside its color.
struct Alike {
  std::string_view node;
  std::string_view port;
  bool last = false;
};

struct Runs; // baseclasses/Passes.h

struct Bound {
  const Node *node = nullptr;
  Level log = Level::warn;
  // The log word that holds for it, the loudest of its own and those of the nodes it is
  // inside, lets no warning through (V09), so its box shows none either; the process
  // level alone hides none there.
  bool quiet = false;
  std::vector<std::string> shaders_named;   // the node's shader files
  std::vector<std::filesystem::path> spirv; // by the node's shaders
  std::vector<std::filesystem::file_time_type> built;
  std::vector<Shader> shaders; // all of the node's, or none when one fails to load
  std::vector<Field> fields;   // the pass block its shaders share
  std::uint32_t block_size = 0;
  std::optional<Pipeline> pipeline;
  VkRenderPass render_pass = VK_NULL_HANDLE; // a draw's, which its pipeline fits
  // The samples a pixel it draws with, as a new count may come in a remade render pass
  // with the old one's handle.
  VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
  // A draw's color, by the name its fragment shader gives it, and while a connection
  // takes it to a Texture, the format of the image it renders into; null for the window.
  // A fragment node holds its draw's, as the port is its own.
  std::string output;
  const PixelFormat *drawn = nullptr;
  // A vertex node's fragment node, with which it makes one draw; null for any other.
  Bound *fragment = nullptr;
  std::optional<PassBlock> block;
  std::unique_ptr<Operator> op;
  // When the build made the module its operator came from, in a live run, which a .cpp
  // of its folder saved since is newer than; none for one linked in.
  std::optional<std::filesystem::file_time_type> module_built;
  std::set<std::string, std::less<>> set_by_operator;
  // By name, the GLSL type its C++ reads the param as; empty for a word, or a param it
  // only asks whether the node sets.
  std::map<std::string, std::string, std::less<>> read_by_operator;
  std::vector<std::string> readbacks;           // ports, by Readback<T>::index
  std::vector<const Buffer *> readback_buffers; // the same, once the buffers exist
  // A buffer its C++ writes, by Upload<T>::index: its port, the elements C++ asked room
  // for, and once the buffers exist, the buffer and its used length.
  struct Written {
    std::string port;
    std::uint32_t count = 0; // 0 for one per invocation
    std::uint32_t stride = 0;
    Field element; // as C++ writes it, which a reader's shader must hold
    const Buffer *buffer = nullptr;
    std::uint32_t *used = nullptr;

    bool operator==(const Written &) const = default;
  };
  std::vector<Written> uploads;
  // An image its C++ fills, by Texture::index: the port, the image's name, as the
  // writer's node.port, made once so asking whether it is empty allocates nothing a frame
  // (CPP10), and the format its node gives it, null when the node names one there is not.
  struct Filled {
    std::string port;
    std::string name;
    const PixelFormat *format = nullptr;

    bool operator==(const Filled &) const = default;
  };
  std::vector<Filled> textures;
  std::vector<Command> commands;    // registered while it bound
  std::vector<File> files;          // opened while it bound
  std::vector<std::string> outputs; // its ports that carry C++ objects to C++ nodes
  std::vector<std::string> inputs;  // and that read them
  // Each one's type, as code spells it, so a loose one finds those alike, and a part
  // reads what a port carries as a person writes it.
  std::vector<std::string> output_types;
  std::vector<std::string> input_types;
  // An object for each input nothing gives it, so its reference holds while it is in
  // error; made by its module, so it goes with it.
  std::vector<Object> stand_ins;
  std::vector<std::string> errors;
  // What it runs with but likely not as meant, as a Texture nothing fills: said only
  // while it has no error, which would say more.
  std::vector<std::string> warnings;
  // A hosted view's node of which a live run's build has yet to make some code, as all of
  // one of a project loaded before it was ever built, or a shader new beside those built:
  // left out as by an error, but only waiting, so it says so quietly, as the build that
  // makes it says why if it cannot (A02).
  bool unbuilt = false;
  // The running build writes a shader of it, or wrote it already, or a build wrote one
  // against other engine headers than this vulpen's: bound before, it runs the shaders
  // it has till the build ends, or a restart, as its operator does, else it waits.
  bool being_written = false;
  // How many of its errors only wait for such a node, as a reader of what it writes: when
  // all of them, it says so quietly too.
  std::size_t waits = 0;
  // The live build builds it again as a file of it is saved; and whether one was since it
  // was built, once an error of its asked (rebuilding).
  bool live = false;
  mutable std::optional<bool> saved;
  // A dispatch's threads, as its word gives them or the buffer at its port counts them.
  std::uint32_t invocations = 0;
  // The runs its C++ asks for each frame, which its dispatch's pass reads; the schedule
  // owns them (A01). Null for a node that runs no dispatch, or no C++.
  Runs *runs = nullptr;
  // Its operator's bind ended in a throw, so what it would have asked for after is
  // unknown.
  bool cut_short = false;
  // A param its operator read was refused, unset or not of the type it asked for, so what
  // its bind threw after may be of the zeros it was handed, which nobody typed.
  bool misread = false;
  // Its operator read the view as it bound, or asked what a connection joins, so it binds
  // again at every edit of the view.
  bool asked_view = false;
  // It read the view itself, so the ports it asked for may follow the connections, as a
  // deck's rooms do, and only its next bind knows them.
  bool ports_follow = false;
  // The inputs it may go without, joined or not.
  std::vector<std::string> optional_inputs;
  // How it came to be bound, against the schedule replaced: anew; anew too, though
  // nothing but the view its bind reads may have changed; or kept as it was bound there,
  // its operator's bind not called (Schedule::binds_alike).
  enum class Way : std::uint8_t { anew, alike, kept };
  Way way = Way::anew;
  // What its bind left that the next schedule needs to keep it: whether it ended with
  // nothing refused, waited for or said that the next bind would not say; its warnings
  // then, before the view's checks added theirs; the commands its operator registered,
  // with their words; and by inputs, the objects it reads.
  struct Settled {
    struct Line {
      Command command;
      std::string usage;
      std::string help;

      bool operator==(const Line &other) const { // each bind registers it anew
        return usage == other.usage && help == other.help;
      }
    };
    bool whole = false;
    std::size_t warnings = 0;
    std::vector<Line> commands;
    std::vector<const void *> objects;
  } settled;

  // All its operator's bind asked for and was given, which a bind of a node kept would
  // ask for and be given again: VP_BINDS_AGAIN holds it to that.
  auto asked() {
    return std::tie(set_by_operator,
                    read_by_operator,
                    readbacks,
                    uploads,
                    textures,
                    outputs,
                    inputs,
                    output_types,
                    input_types,
                    stand_ins,
                    settled.commands,
                    settled.objects);
  }

  bool loaded() const {
    return !shaders.empty();
  }
  // Its shaders named but not read, as when one failed to load, which its error says:
  // what they hold is unknown, so no port is said to be missing from them, as that would
  // ask for a change to code that may be right (A02).
  bool shaders_unread() const {
    return !shaders_named.empty() && !loaded();
  }
  // Whether its errors only wait for a build, its own or a writer's, so it says them
  // quietly, as the build says why if it cannot.
  bool only_waits() const {
    return unbuilt || waits == errors.size() || rebuilding();
  }
  // Whether its shader or C++ was saved since it was built, so the live build builds and
  // binds it again: its errors may be the old code's, as a field or an input a line just
  // declared and connected is in none of it, so it says them quietly. Its files' times
  // are looked up as the first error asks, as most nodes have none, and what they said
  // stays: the next schedule asks how loud this one spoke.
  bool rebuilding() const;
  // Whether its bind found every port and param it has: its operator's bind, if it runs
  // one, and its shaders, if it names any, ran through.
  bool whole() const {
    return !unbuilt && (!runs_operator(*node) || (op && !cut_short)) &&
           (shaders_named.empty() || loaded());
  }
  // Its shader of the stage, as reflection read it, which it must hold.
  const Shader &stage(std::string_view stage) const {
    const auto named = std::ranges::find_if(
        shaders_named, [&](const std::string &file) { return file.ends_with(stage); });
    return shaders.at(static_cast<std::size_t>(named - shaders_named.begin()));
  }
  const Field *field(std::string_view name) const {
    const auto found = std::ranges::find(fields, name, &Field::name);
    return found == fields.end() ? nullptr : &*found;
  }
  const Written *upload(std::string_view port) const {
    const auto found = std::ranges::find(uploads, port, &Written::port);
    return found == uploads.end() ? nullptr : &*found;
  }
  bool uploads_to(std::string_view port) const {
    return upload(port) != nullptr;
  }
  bool fills(std::string_view port) const {
    return std::ranges::find(textures, port, &Filled::port) != textures.end();
  }
  const Param *param(std::string_view key) const {
    return node->param(key);
  }
};

// Whether a file of its own was saved since the build made the code it bound, a shader
// since its SPIR-V, or a .cpp since its module, which only a live run's build makes anew:
// till then its ports and params are the old ones. Not a header alone: one no .cpp
// includes is in no module, so no build would end the wait, and its node would say its
// errors quietly for good.
// The first such file, by its name; null for none.
inline const std::string *saved_after_build(const Bound &bound) {
  if constexpr (!VP_LIVE)
    return nullptr;
  const auto saved_after = [&](const std::string &file,
                               std::filesystem::file_time_type built) {
    std::error_code unread;
    const std::filesystem::file_time_type saved =
        std::filesystem::last_write_time(bound.node->folder / file, unread);
    return !unread && saved > built;
  };
  for (std::size_t at = 0; at < bound.built.size(); ++at)
    if (saved_after(bound.shaders_named[at], bound.built[at]))
      return &bound.shaders_named[at];
  if (!bound.module_built)
    return nullptr;
  const auto cpp = std::ranges::find_if(bound.node->files, [&](const std::string &file) {
    return file.ends_with(".cpp") && saved_after(file, *bound.module_built);
  });
  return cpp == bound.node->files.end() ? nullptr : &*cpp;
}

inline bool saved_since_built(const Bound &bound) {
  return saved_after_build(bound) != nullptr;
}

inline bool Bound::rebuilding() const {
  if (!saved)
    saved = live && saved_since_built(*this);
  return *saved;
}

// The object a connection between C++ nodes carries (native C++). Its writer's module
// makes and destroys it, so it goes when a swap rewrites that module (rule 2).
struct Held {
  std::string name;   // the connection's, or the writer's node.port while unconnected
  std::string module; // the writer's, as "view/folder"
  std::string type;   // as typeid names it
  std::size_t size = 0;
  std::size_t align = 0;
  Object object;

  bool holds(const Kind &kind) const {
    return type == kind.type && size == kind.size && align == kind.align;
  }
};

// An image a node's C++ filled, by the port that fills it, so a connection made or
// removed keeps it, and so does a rebuild while the node keeps its name.
struct Picture {
  std::string name; // the writer's node.port
  Sampled sampled;
};

// The line that joins a writer to readers, its connection named for the writer's port,
// or while a connection of the view holds that name, for its node's and the port's.
inline std::string
joining(const View &view, std::string_view writer, std::span<const std::string> readers) {
  const std::size_t dot = writer.rfind('.');
  const std::size_t before = writer.rfind('.', dot - 1);
  const std::size_t node = before == std::string_view::npos ? 0 : before + 1;
  std::string name(writer.substr(dot + 1));
  if (std::ranges::find(view.connections, name, &Connection::name) !=
      view.connections.end())
    name = std::format("{}-{}", writer.substr(node, dot - node), name);
  std::string line = std::format("connect {} {}", name, writer);
  for (const std::string &reader : readers)
    line.append(" ").append(reader);
  return line;
}

// What a refusal of a param's value adds where a later line of a file moved its node's
// place on, which the refusal starts with: the line that gave the value.
inline std::string set_at(const Node &node, const Param &param) {
  return param.where.empty() || param.where == node.where
             ? std::string()
             : std::format(", as {} set it", param.where);
}

// A param named as a node word, as param set shape vertex_count 6 sets: the line that
// gives the word it likely meant; empty for any other.
inline std::string as_word(std::string_view node, const Param &param) {
  if (std::ranges::find(node_words, param.key) == node_words.end())
    return {};
  return std::format(
      "; {} is a node word: node set {} {}={}", param.key, node, param.key, param.value);
}

// A buffer holds one element per invocation of its writer: a dispatch's threads, or a
// draw's vertices.
inline std::uint32_t invocations_of(const Bound &bound) {
  return is_draw(*bound.node) ? bound.node->vertex_count : bound.invocations;
}

// The field of its pass block a dispatch's shader asks how many invocations its node
// counts by, named as the node's word.
inline constexpr std::string_view count_field = "invocations";

// That field, which the schedule fills, so the threads of a last workgroup part full stop
// at the count. Null where its shader declares none, or where a param or its operator
// sets one of that name, as either could before the schedule did (A08).
inline const Field *told_count(const Bound &bound) {
  const Field *const field = bound.field(count_field);
  return field && field->type == "uint" && holds_stage(*bound.node, compute_stage) &&
                 !bound.param(count_field) && !bound.set_by_operator.contains(count_field)
             ? field
             : nullptr;
}

// The workgroups that hold so many of a dispatch's invocations, the last one part full
// where they are no multiple of its size.
inline std::uint32_t workgroups_of(const Bound &bound, std::uint32_t invocations) {
  const std::uint32_t size = bound.shaders.front().workgroup_size()[0];
  return invocations / size + (invocations % size == 0 ? 0 : 1);
}

// What is wrong with a dispatch whose last workgroup is part full: its shader is not told
// where to stop, so its last threads would reach past the buffers its count sized
// (GLSL02). Empty where it is told, or every workgroup is full.
inline std::string part_full(const Bound &bound) {
  const std::uint32_t size = bound.shaders.front().workgroup_size()[0];
  if (bound.invocations % size == 0 || told_count(bound))
    return {};
  return std::format("invocations = {} is not a multiple of local_size_x = {}: declare "
                     "uint invocations; in its pass block, which then holds the count, and "
                     "return past it",
                     bound.invocations,
                     size);
}

// Whether a field of a pass block is a value: a number or a vector of them, which a
// param sets, the node's C++ each frame, or what a connection ending at it brings.
inline bool holds_value(const Field &field) {
  return !field.buffer() && !field.texture() && !field.image() && !field.depth();
}

// A value's scalar, as GLSL names it, and how many of it the value holds, each of four
// bytes, one after another: float and 3 for a vec3. None for a type no param sets.
struct Scalars {
  std::string_view of;
  std::uint32_t count = 0;
};

inline constexpr std::uint32_t scalar_bytes = 4;

inline Scalars scalars_of(std::string_view type) {
  constexpr std::array<std::array<std::string_view, 2>, 3> vectors{
      {{"vec", "float"}, {"ivec", "int"}, {"uvec", "uint"}}};
  for (const auto &[vector, scalar] : vectors)
    if (type.size() == vector.size() + 1 && type.starts_with(vector) &&
        type.back() >= '2' && type.back() <= '4')
      return {scalar, static_cast<std::uint32_t>(type.back() - '0')};
  for (const auto &[vector, scalar] : vectors)
    if (type == scalar)
      return {scalar, 1};
  return {};
}

// The bytes a value holds, which a connection ending at it fills.
inline std::uint32_t value_bytes(const Field &value) {
  return scalar_bytes * scalars_of(value.type).count;
}

// Why no connection ends at a param of the node, after the end's name, or empty where
// one may: a connection's value lands in the pass block on the GPU, each frame before
// the node's pass, so it reaches a value the node's shaders alone read. One its C++
// reads as it binds would hold the manifest's while the shaders read the connection's,
// and one its C++ sets each frame would be set twice (A02).
inline std::string undriven(const Bound &bound, std::string_view port) {
  const Field *const field = bound.field(port);
  if (bound.read_by_operator.contains(port))
    return std::format(
        "is a param {}'s C++ reads as it binds, which a connection's value "
        "never reaches; a connection ends at a value its shaders alone read",
        bound.node->name);
  if (bound.set_by_operator.contains(port))
    return std::format("is a value {}'s C++ sets each frame, so no connection ends at it",
                       bound.node->name);
  if (field && field == told_count(bound))
    return "holds the count of its invocations, which its node's word sets";
  return {};
}

// What is wrong with a connection from a buffer of written elements to a value, after
// the connection's name, or empty: the value takes the buffer's first element, which is
// of its type, or for a vector as many of its scalar, one after another.
inline std::string unfit(const Field &written, const Field &value, const Endpoint &to) {
  const Scalars scalars = scalars_of(value.type);
  if (scalars.count != 0 && (written.type == value.type || written.type == scalars.of))
    return {};
  return std::format(
      "it holds {}, and {} is {}, which takes {}",
      written.type,
      to.text(),
      with_article(value.type),
      scalars.count < 2
          ? std::format("one {}", value.type)
          : std::format("one {} or {} of {}", value.type, scalars.count, scalars.of));
}

} // namespace VP
