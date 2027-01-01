// A schedule's checks of a view as it binds: of each node's stages and fields, of each
// connection and of the ports none joins. They share the search for a port alike, so an
// error names the line that fixes it (A02), and so does the list of ports a part reads; a
// count and a connection share how a wait for the build goes down a chain. So it stays
// one file past CPP12's lines: split, each half would hold the other's search.
#include "runtime/Schedule.h"

#include "baseclasses/Fail.h"
#include "runtime/Bound.h"
#include "runtime/Text.h"

#include <algorithm>
#include <format>
#include <functional>
#include <map>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace VP {

namespace {

// "And Thomas answered and said unto him, My Lord and my God." John 20:28

// The formats an image takes, or those a dispatch stores into.
std::string format_names(bool stored) {
  std::string names;
  for (const PixelFormat &format : pixel_formats)
    if (!stored || !format.stored.empty())
      names += (names.empty() ? "" : ", ") + std::string(format.name);
  return names;
}

// A store of another format than its image's leaves what each vendor likes (GLSL02), so
// each format the shader stores is that of an image its pass block names (A02). One no
// dispatch stores into, or there is not, check_images names.
void check_stores(const Bound &bound) {
  const auto format_of = [&](const Field &field) {
    return port_format(*bound.node, field.name, stored_format);
  };
  for (const std::string_view stored : bound.stage(compute_stage).stores()) {
    if (std::ranges::any_of(bound.fields, [&](const Field &field) {
          const PixelFormat *const format = field.image() ? format_of(field) : nullptr;
          return field.image() &&
                 (!format || format->stored.empty() || format->stored == stored);
        }))
      continue;
    const Field &image = *std::ranges::find_if(bound.fields, &Field::image);
    const auto fits = std::ranges::find(pixel_formats, stored, &PixelFormat::stored);
    fail("{} is {}, but the shader stores {} pixels{}",
         image.name,
         format_of(image)->name,
         stored,
         fits == pixel_formats.end() ? std::string()
                                     : std::format(": node set {} image={}={} fits it",
                                                   bound.node->name,
                                                   image.name,
                                                   fits->name));
  }
}

// Whether a node has shaders, its bind cut short before it named them or not.
bool has_shaders(const Node &node) {
  return std::ranges::any_of(stages,
                             [&](auto stage) { return holds_stage(node, stage); });
}

// One more reason a node waits for the build, rather than an error of its own.
void waits(Bound &bound, std::string why) {
  if (bound.unbuilt)
    return;
  bound.errors.push_back(std::move(why));
  ++bound.waits;
}

// Whether a node is left out only to wait for a build, so what reads it waits as well.
bool waiting(const Bound &bound) {
  return !bound.errors.empty() && bound.only_waits();
}

// The node whose build a writer that waits waits for: its own, or up the chain of nodes
// it reads from that wait, the one the build has yet to make. Asked only while one waits.
const Node &awaited(const Bound &writer,
                    const View &view,
                    std::span<const Bound> bound,
                    const std::map<std::string_view, std::size_t> &places) {
  if (writer.unbuilt || writer.rebuilding())
    return *writer.node;
  for (const Connection &connection : view.connections) {
    const auto from = places.find(connection.from.node);
    if (from != places.end() && connection.from.node != writer.node->name &&
        waiting(bound[from->second]) &&
        std::ranges::find(connection.to, writer.node->name, &Endpoint::node) !=
            connection.to.end())
      return awaited(bound[from->second], view, bound, places);
  }
  return *writer.node;
}

// Why a reader of a writer that waits for a build waits too, naming the node it waits
// for. A writer that waits for none up its chain, the build making it, or for a node the
// chain does not reach, as a vertex node for its fragment node, says its own wait.
std::string waits_for(const Bound &writer, const Node &built) {
  if (&built != writer.node)
    return std::format("waits for {}, which waits for {}", writer.node->name, built.name);
  if (writer.unbuilt || writer.rebuilding())
    return std::format("waits for {}, which the live build builds", built.name);
  return std::format("waits for {}, which {}", built.name, writer.errors.front());
}

std::ptrdiff_t count_stage(const std::vector<std::string> &shaders,
                           std::string_view stage) {
  return std::ranges::count_if(
      shaders, [&](const std::string &shader) { return shader.ends_with(stage); });
}

// A varying as the stage before it and the stage after it match it: one a corner, an
// array's element, where a stage takes a patch's or a primitive's corners, as the
// tessellation and geometry stages' inputs and the tessellation control stage's outputs.
std::string_view per_corner(const Varying &varying, std::string_view stage, bool input) {
  constexpr std::string_view array = "[]";
  const bool arrayed =
      stage == tessellation_control_stage ||
      (input && (stage == tessellation_evaluation_stage || stage == geometry_stage));
  const std::string_view type = varying.type;
  return arrayed && type.ends_with(array) ? type.substr(0, type.size() - array.size())
                                          : type;
}

// A stage of a node's own draw reads only what the stage before it writes, at the same
// location with the same type, as check_varyings asks of a draw over two nodes, so none
// reads what nothing wrote (GLSL02).
void reads(const Shader &writer,
           std::string_view written,
           const Shader &reader,
           std::string_view reading) {
  const std::vector<Varying> &outputs = writer.outputs();
  for (const Varying &input : reader.inputs()) {
    const auto output = std::ranges::find(outputs, input.location, &Varying::location);
    if (output == outputs.end())
      fail("{}: its {} reads {} at location {}, which "
           "its {} writes nothing to",
           input.name,
           reading,
           with_article(input.type),
           input.location,
           written);
    if (per_corner(*output, written, false) != per_corner(input, reading, true))
      fail("{}: its {} reads {} at location {}, but "
           "its {} writes {} there as {}; a varying's "
           "ends share both",
           input.name,
           reading,
           with_article(input.type),
           input.location,
           written,
           output->name,
           with_article(output->type));
  }
}

// Whether a field a shader reads holds what a writer writes, as a connection between them
// is checked: a shader's buffer alike by stride and type, what C++ fills member for
// member.
bool holds_alike(const Field &written, bool by_cpp, const Field &read) {
  return by_cpp ? disagreements(written, read, "writes").empty()
                : written.stride == read.stride && written.type == read.type;
}

// What a field a shader reads holds unlike what a writer writes, as holds_alike weighs
// them, each as a connection's error says it after the connection's name.
std::vector<std::string> unlike(const Field &written,
                                bool by_cpp,
                                const Field &read,
                                const Connection &connection,
                                const Endpoint &to) {
  if (by_cpp)
    return disagreements(written, read, "writes");
  if (holds_alike(written, false, read))
    return {};
  return {std::format("{} writes {}-byte {}, {} reads {}-byte {}",
                      connection.from.node,
                      written.stride,
                      written.type,
                      to.port,
                      read.stride,
                      read.type)};
}

// The buffers no connection joins that other nodes write, holding what a loose field
// reads: a shader's, and one C++ fills at a port no shader of its node holds.
template <class Loose>
std::vector<Alike> writers_alike(std::span<const Bound> bounds,
                                 const Bound &reader,
                                 const Field &in,
                                 const Loose &loose) {
  std::vector<Alike> found;
  for (const Bound &writer : bounds) {
    if (&writer == &reader || writer.unbuilt)
      continue;
    for (const Field &out : writer.fields)
      if (out.buffer() && writes(out.access) && loose(writer, out.name) &&
          holds_alike(out, false, in))
        found.push_back({.node = writer.node->name,
                         .port = out.name,
                         .last = out.access == Access::read_write ||
                                 std::ranges::find(writer.readbacks, out.name) !=
                                     writer.readbacks.end()});
    for (const Bound::Written &filled : writer.uploads)
      if (filled.count != 0 && !writer.field(filled.port) && loose(writer, filled.port) &&
          holds_alike(filled.element, true, in))
        found.push_back({.node = writer.node->name, .port = filled.port});
  }
  return found;
}

// What a reader's hint says of the writers others read already, after those no connection
// joins: a port may have many readers, and the one meant is often read by another, as a
// second effect on one picture, so each is named, a few of many (A02). alone: none is
// loose, so the first gives the line, which joins the connection that is there.
std::string read_already(std::span<const std::string> writers,
                         std::string_view reader,
                         std::string_view reads,
                         bool alone) {
  constexpr std::size_t few = 3;
  if (writers.empty())
    return {};
  const std::span<const std::string> rest = writers.subspan(alone ? 1 : 0);
  std::string names = joined(rest.first(std::min(rest.size(), few)), ", ");
  if (rest.size() > few)
    names += std::format(" and {} more", rest.size() - few);
  if (!alone)
    return std::format(", or from {}, which others {} already", names, reads);
  return std::format("connect {} {}, which others {} already{}",
                     writers.front(),
                     reader,
                     reads,
                     rest.empty() ? std::string() : std::format(", or from {}", names));
}

// The fields no connection joins, nor their own C++ fills, that other nodes' shaders
// read, holding what a writer writes, its shader or by_cpp its C++.
template <class Loose>
std::vector<Alike> readers_alike(std::span<const Bound> bounds,
                                 const Bound &writer,
                                 const Field &written,
                                 bool by_cpp,
                                 const Loose &loose) {
  std::vector<Alike> found;
  for (const Bound &reader : bounds)
    for (const Field &in : reader.fields)
      if (&reader != &writer && in.buffer() && in.access == Access::read &&
          !reader.uploads_to(in.name) && loose(reader, in.name) &&
          holds_alike(written, by_cpp, in))
        found.push_back({.node = reader.node->name, .port = in.name});
  return found;
}

// A varying as its ends must share it, its location and its type, which is what a reader
// alike holds, whatever each end names it.
std::string varying_type(const Varying &varying) {
  return std::format("{} at {}", varying.type, varying.location);
}

// After the ports, of a kind of their own, so a part listing ports leaves them out by it:
// each value a param may set, joined while the node sets it or a connection ends at it,
// as driven says. A node's values follow one another, so a name is looked for among them
// alone, whatever the view's size.
template <class Driven>
void list_values(std::span<const Bound> bounds,
                 std::vector<NodePort> &ports,
                 const Driven &driven) {
  for (const Bound &bound : bounds) {
    const std::size_t first = ports.size();
    const auto add = [&](std::string_view name, std::string_view holds) {
      if (std::ranges::none_of(std::span(ports).subspan(first),
                               [&](const NodePort &port) { return port.name == name; }))
        ports.push_back(NodePort{.node = bound.node->name,
                                 .name = name,
                                 .kind = "value",
                                 .holds = std::string(holds),
                                 .joined = bound.param(name) != nullptr ||
                                           driven(bound.node->name, name)});
    };
    for (const Field &field : bound.fields)
      if (holds_value(field) && !bound.set_by_operator.contains(field.name) &&
          &field != told_count(bound))
        add(field.name, field.type);
    for (const auto &[read, type] : bound.read_by_operator)
      add(read, type);
  }
}

// The path of a file of this stage beside a node's shaders, named as the first of them,
// from the view's folder, as a person's prompt in the project types it.
std::string beside(const Bound &bound, std::string_view stage) {
  return (bound.node->module / std::filesystem::path(bound.shaders_named.front()).stem())
      .generic_string()
      .append(stage);
}

// What draw stages lack to draw, as missing_stages names it, which their node warns of,
// as a save later may bring it: the line that writes it beside them.
std::string lacks(const Bound &bound) {
  const std::vector<std::string_view> missing = missing_stages(bound.node->files);
  std::string named;
  std::string paths;
  for (const std::string_view &stage : missing) {
    named.append(named.empty()               ? ""
                 : &stage == &missing.back() ? " or "
                                             : ", ")
        .append(stage);
    paths.append(" ").append(beside(bound, stage));
  }
  return std::format("draws nothing yet, as its folder holds no {}: new{} writes {}",
                     named,
                     paths,
                     missing.size() == 1 ? "one" : "them");
}

// Whether the node's .frag writes a color of the name, whose image a param of the name
// sizes: check_images checks the size once the draws are paired.
bool colors(const Bound &bound, std::string_view name) {
  if (!holds_stage(*bound.node, fragment_stage) || !bound.loaded())
    return false;
  const std::vector<Varying> &written = bound.stage(fragment_stage).outputs();
  return std::ranges::find(written, name, &Varying::name) != written.end();
}

// What a node counts that the shaders it runs do not, or lacks that they do; empty where
// its counts fit.
std::string_view miscounted(const Node &node, bool dispatch) {
  if (dispatch && (node.vertex_count != 0 || !node.counts_invocations()))
    return "it runs a .comp, so it counts its invocations, and no vertex_count";
  if (is_draw(node) && (node.counts_invocations() || node.vertex_count == 0))
    return "it draws, so it counts its vertex_count, and no invocations";
  if (is_fragment(node) && (node.counts_invocations() || node.vertex_count != 0 ||
                            !node.instance_count.empty()))
    return "a fragment node counts nothing: the vertex node it draws with counts";
  return {};
}

} // namespace

// What the node's shaders make it, and whether it counts what that runs: a dispatch
// its invocations, a draw its vertex_count, as a vertex node does, and a fragment node
// nothing. Draw stages that lack one load, so their ports and params show, and run
// nothing, as their warning says with the line that writes what they lack: a person drops
// a draw's files one at a time. False when a mistake leaves nothing to run.
bool Schedule::check_counts(Bound &bound) const {
  const Node &node = *bound.node;
  const std::vector<std::string> &shaders = bound.shaders_named;
  const auto count = [&](std::string_view stage) { return count_stage(shaders, stage); };
  const bool dispatch = shaders.size() == 1 && count(compute_stage) == 1;
  const std::size_t before = bound.errors.size();
  if (shaders.empty()) {
    if (node.counts_invocations() || node.vertex_count != 0 ||
        !node.instance_count.empty())
      bound.errors.emplace_back("it counts invocations or vertices, but its folder holds "
                                "no shader to run them");
  } else if ((count(compute_stage) != 0 && !dispatch) ||
             std::ranges::any_of(
                 stages, [&](std::string_view stage) { return count(stage) > 1; })) {
    bound.errors.push_back(std::format("its folder holds the shaders {}, but a node runs "
                                       "a lone .comp, or draw stages, one of each at "
                                       "most: .vert, .tesc, .tese, .geom and .frag",
                                       joined(shaders, " and ")));
  } else if (lacks_stages(node)) {
    bound.warnings.push_back(lacks(bound));
  } else if (const std::string_view wrong = miscounted(node, dispatch); !wrong.empty()) {
    bound.errors.emplace_back(wrong);
  } else if (dispatch && bound.invocations == 0) {
    return false; // its port counted none, as counted said, and it makes no buffers
  }
  return !shaders.empty() && bound.errors.size() == before;
}

// A dispatch's threads, as its word gives them, or as the buffer at the port it names
// holds elements: as many as the node writing it gives it, which binds before its
// readers, so a count shared along a chain is written once and no reader counts past the
// buffer's end (GLSL02). A writer left out gives none, so its reader is left out too,
// waiting with it or naming it, as one left out without a word would cook with no pass
// block (RC04).
std::uint32_t Schedule::counted(Bound &bound) const {
  const Node &node = *bound.node;
  if (node.invocations_port.empty())
    return node.invocations;
  for (const Connection &connection : _view.connections)
    if (const auto writer = _places.find(connection.from.node);
        writer != _places.end() && !connection.from.view() &&
        std::ranges::any_of(connection.to, [&](const Endpoint &to) {
          return to.node == node.name && to.port == node.invocations_port;
        })) {
      const Bound &from = _bound[writer->second];
      if (waiting(from))
        waits(bound,
              std::format("invocations = {}: {}",
                          node.invocations_port,
                          waits_for(from, awaited(from, _view, _bound, _places))));
      else if (!from.errors.empty())
        bound.errors.push_back(
            std::format("invocations = {}: {} is left out, so it counts none",
                        node.invocations_port,
                        from.node->name));
      if (!from.errors.empty())
        return 0;
      const Bound::Written *const upload = from.upload(connection.from.port);
      return std::max(invocations_of(from), upload ? upload->count : 0);
    }
  bound.errors.push_back(
      std::format("invocations = {}: no connection brings a buffer there from a node, "
                  "whose length would count them",
                  node.invocations_port));
  return 0;
}

// A draw's shaders only read buffers: storing from them needs features beyond the
// Vulkan floor (RVK01). So do draw stages that lack one, which will draw. A pass block
// past what this GPU's uniform blocks hold would be read as each vendor happens to (C10).
void Schedule::check_stages(Bound &bound) const {
  const Node &node = *bound.node;
  if (is_fragment(node))
    return;
  if (const std::uint32_t most = _wiring.resources.max_uniform_buffer_range();
      bound.block_size > most)
    bound.errors.push_back(std::format("its pass block is {} bytes, past the {} bytes "
                                       "this GPU's uniform blocks hold",
                                       bound.block_size,
                                       most));
  if (!holds_stage(node, compute_stage)) {
    for (const Field &field : bound.fields)
      if (field.buffer() && field.access != Access::read)
        bound.errors.push_back(std::format(
            "{}: a draw's shaders only read buffers; declare it readonly", field.name));
    const Field *const field = bound.field(node.instance_count);
    if (!instance_number(node) && (!field || !field->buffer()))
      bound.errors.push_back(
          std::format("instance_count = {}: its shaders hold no buffer of that name, "
                      "whose used length would count the instances",
                      node.instance_count));
    return;
  }
  if (!node.instance_count.empty())
    bound.errors.emplace_back(
        "instance_count counts a draw's instances; a dispatch has none");
  const std::array<std::uint32_t, 3> &size = bound.shaders.front().workgroup_size();
  if (size[1] != 1 || size[2] != 1)
    bound.errors.push_back("only one-dimensional workgroups run yet: local_size_y and "
                           "local_size_z must be 1");
  else if (std::string wrong = part_full(bound); !wrong.empty())
    bound.errors.push_back(std::move(wrong));
  else if (const std::uint32_t most = _wiring.resources.max_compute_work_group_count();
           workgroups_of(bound, bound.invocations) > most)
    bound.errors.push_back(std::format(
        "invocations = {} makes {} workgroups of local_size_x = {}, more than "
        "this GPU dispatches at once, {}",
        bound.invocations,
        workgroups_of(bound, bound.invocations),
        size[0],
        most));
}

// Before the pipeline is made, which each of these would make wrongly: a fragment node's
// shader reads the pass block of the vertex node it draws with, so it declares none; a
// node's own draw runs a geometry or a tessellation stage only where this GPU has its
// feature (RVK01), and each stage reads only what the stage before it writes (reads); a
// draw stores into no image, as a store from a draw needs features past the Vulkan floor
// (RVK01); and a dispatch stores into one only where this GPU indexes images[].
void Schedule::check_shaders(const Bound &bound) const {
  if (is_fragment(*bound.node) && !bound.fields.empty())
    throw std::runtime_error(
        "a fragment node declares no pass block yet: the vertex node it draws with holds "
        "the draw's, and hands on what the fragment shader needs as varyings");
  if (is_draw(*bound.node) && !is_vertex(*bound.node)) {
    std::string_view writer;
    for (const DrawStage &stage : draw_stages) {
      if (!holds_stage(*bound.node, stage.extension))
        continue;
      if (!_wiring.resources.runs(stage.stage))
        fail("its {} runs only on a GPU with the feature "
             "{}, which this one lacks",
             stage.extension,
             stage.feature);
      if (!writer.empty())
        reads(bound.stage(writer), writer, bound.stage(stage.extension), stage.extension);
      writer = stage.extension;
    }
  }
  const auto image = std::ranges::find_if(bound.fields, &Field::image);
  if (image == bound.fields.end())
    return;
  if (!holds_stage(*bound.node, compute_stage))
    fail("{}: a draw's shaders store into no image, as that needs features "
         "past the Vulkan floor; a dispatch stores into one",
         image->name);
  for (const Field &field : bound.fields)
    if (const PixelFormat *const format =
            field.image() ? port_format(*bound.node, field.name, stored_format) : nullptr;
        format && !format->stored.empty() &&
        !_wiring.resources.samples(format->format, Fill::store))
      fail("{}: this GPU cannot store into, or filter, {} images, or cannot "
           "index images[] (shaderStorageImageArrayDynamicIndexing)",
           field.name,
           format->name);
  check_stores(bound);
}

namespace {

// What a lone .vert or .frag lacks to draw, which a node no connection joins to another
// warns of, as a save later may bring it: the line that writes the other stage beside
// it, from the view's folder, as a person's prompt in the project types it, or what to
// connect.
std::string draws_nothing(const Bound &bound, bool vertex) {
  const std::string other = beside(bound, vertex ? fragment_stage : vertex_stage);
  return std::format("draws nothing yet, as its folder holds no {}: new {} writes one, "
                     "or connect {}",
                     vertex ? fragment_stage : vertex_stage,
                     other,
                     vertex ? "its outputs to the inputs of a node whose folder holds a "
                              "lone .frag"
                            : "the outputs of a node whose folder holds a lone .vert to "
                              "its inputs");
}

// Whether a connection reaches the node.
bool reached(const View &view, std::string_view node) {
  return std::ranges::any_of(view.connections, [&](const Connection &connection) {
    return std::ranges::find(connection.to, node, &Endpoint::node) != connection.to.end();
  });
}

} // namespace

// A vertex node draws with the fragment node its varyings reach, once both are bound, as
// one draw: its own pass, of its pass block and counts, and the fragment node's color. A
// fragment node no vertex node draws with draws nothing: refused where a connection
// reaches it, as the vertex node says why, else warned of, as either alone is. One whose
// vertex node the build has not made yet draws with it once built.
void Schedule::pair_draws(Schedule *replaced) {
  for (Bound &bound : _bound)
    if (is_vertex(*bound.node) && bound.loaded())
      pair_vertex(bound, replaced);
  for (Bound &bound : _bound)
    if (is_fragment(*bound.node) && bound.loaded() && bound.errors.empty() &&
        std::ranges::none_of(
            _bound, [&](const Bound &vertex) { return vertex.fragment == &bound; })) {
      if (const Bound *const vertex = unbuilt_writer(bound))
        waits(bound,
              std::format("waits for the vertex node {}, which the live build builds",
                          vertex->node->name));
      else if (reached(_view, bound.node->name))
        bound.errors.emplace_back("no vertex node draws with it: a fragment node draws "
                                  "with the vertex node whose varyings reach its inputs");
      else
        bound.warnings.push_back(draws_nothing(bound, false));
    }
}

// The vertex node's fragment node and its pipeline, which it keeps while the build left
// both shaders alone and it fits what it draws into.
void Schedule::pair_vertex(Bound &vertex, Schedule *replaced) {
  vertex.fragment = fragment_of(vertex);
  if (!vertex.fragment)
    return;
  Bound *const old = replaced ? replaced->find(vertex.node->name) : nullptr;
  const bool unchanged = old && old->fragment && old->spirv == vertex.spirv &&
                         old->built == vertex.built &&
                         old->fragment->spirv == vertex.fragment->spirv &&
                         old->fragment->built == vertex.fragment->built;
  try {
    fit_pipeline(vertex, old, unchanged);
  } catch (const std::exception &failure) {
    vertex.errors.emplace_back(failure.what());
  }
}

// The vertex node the reader's varyings come from, while the build has not made it yet;
// null for none.
const Bound *Schedule::unbuilt_writer(const Bound &reader) {
  for (const Connection &connection : _view.connections) {
    const Bound *const writer = find(connection.from.node);
    if (writer && writer->unbuilt &&
        std::ranges::find(connection.to, reader.node->name, &Endpoint::node) !=
            connection.to.end())
      return writer;
  }
  return nullptr;
}

// The fragment node a vertex node's varyings reach, which makes one draw with it, or
// null, with why among the errors of either.
Bound *Schedule::fragment_of(Bound &vertex) {
  const std::vector<Varying> &outputs = vertex.stage(vertex_stage).outputs();
  std::vector<const Connection *> varyings;
  Bound *fragment = nullptr;
  for (const Connection &connection : _view.connections) {
    if (connection.from.node != vertex.node->name ||
        std::ranges::find(outputs, connection.from.port, &Varying::name) == outputs.end())
      continue;
    varyings.push_back(&connection);
    for (const Endpoint &to : connection.to) {
      Bound *const reader = find(to.node);
      if (fragment && reader != fragment) {
        vertex.errors.push_back(std::format("its varyings reach {} and {}, but a draw "
                                            "has one fragment node",
                                            fragment->node->name,
                                            to.node));
        return nullptr;
      }
      fragment = reader;
    }
  }
  if (!fragment) {
    vertex.warnings.push_back(draws_nothing(vertex, true));
    return nullptr;
  }
  if (!is_fragment(*fragment->node)) {
    vertex.errors.push_back(std::format("its varyings reach {}, whose folder holds no "
                                        "lone .frag to draw with",
                                        fragment->node->name));
    return nullptr;
  }
  if (std::ranges::any_of(
          _bound, [&](const Bound &other) { return other.fragment == fragment; })) {
    vertex.errors.push_back(std::format("{} draws with another vertex node already; a "
                                        "draw has one",
                                        fragment->node->name));
    return nullptr;
  }
  if (fragment->loaded())
    check_varyings(vertex, *fragment, varyings);
  if (fragment->unbuilt) {
    waits(vertex,
          std::format("waits for its fragment node {}, which the live build builds",
                      fragment->node->name));
    return nullptr;
  }
  if (!fragment->errors.empty()) {
    vertex.errors.push_back(
        std::format("its fragment node {} is left out", fragment->node->name));
    return nullptr;
  }
  return fragment;
}

// The stages match a varying by its location, so both ends sit at the same one with the
// same type, whatever the connection names them; and every input of the fragment shader
// comes through a connection, so none reads what nothing wrote (GLSL02).
void Schedule::check_varyings(const Bound &vertex,
                              Bound &fragment,
                              const std::vector<const Connection *> &varyings) const {
  const std::vector<Varying> &outputs = vertex.stage(vertex_stage).outputs();
  const std::vector<Varying> &inputs = fragment.stage(fragment_stage).inputs();
  for (const Connection *const connection : varyings) {
    const Varying &out =
        *std::ranges::find(outputs, connection->from.port, &Varying::name);
    for (const Endpoint &to : connection->to) {
      const auto in = std::ranges::find(inputs, to.port, &Varying::name);
      if (in == inputs.end())
        fragment.errors.push_back(std::format(
            "connection {}: {} is no input of its .frag", connection->name, to.port));
      else if (in->location != out.location || in->type != out.type)
        fragment.errors.push_back(std::format("connection {}: {} is {} at location {}, "
                                              "but {} is {} at location {}; a "
                                              "varying's ends share both",
                                              connection->name,
                                              connection->from.text(),
                                              with_article(out.type),
                                              out.location,
                                              to.text(),
                                              with_article(in->type),
                                              in->location));
    }
  }
  for (const Varying &input : inputs)
    if (std::ranges::none_of(varyings, [&](const Connection *connection) {
          return std::ranges::any_of(
              connection->to, [&](const Endpoint &to) { return to.port == input.name; });
        }))
      fragment.errors.push_back(std::format(
          "{}: no connection brings it from {}", input.name, vertex.node->name));
}

// Every param is read by someone, and every value in the pass block is set by someone.
// Without its operator or its shaders, or with its operator's bind cut short, a node
// cannot say what they would have read or set; what kept them is its error. A value
// nothing sets reads 0, as the block starts zeroed, so the node runs on and says the
// line that sets it, as a field is declared a save before its param is set (A02).
void Schedule::check_fields(Bound &bound) const {
  // The frame zeroes a DrawCount before its passes, so one C++ wrote would be lost: the
  // draw's own operator's, or its writer's, bound before it as writers go first.
  const Node &node = *bound.node;
  const Field *const counted = bound.field(node.instance_count);
  const Connection *const connection = counted && counted->type == draw_count_type
                                           ? connection_of(node.name, node.instance_count)
                                           : nullptr;
  const auto writer = connection ? _places.find(connection->from.node) : _places.end();
  if (counted && counted->type == draw_count_type && !holds_stage(node, compute_stage) &&
      (connection ? writer != _places.end() &&
                        _bound[writer->second].uploads_to(connection->from.port)
                  : bound.uploads_to(node.instance_count)))
    bound.errors.push_back(std::format(
        "instance_count = {}: a DrawCount counts on the GPU, which a dispatch adds to; "
        "C++ counts a draw by the used length of a buffer it writes",
        node.instance_count));
  if (!bound.whole())
    return;
  // Its stages were checked before its operator bound, which sets the count after all.
  if (holds_stage(node, compute_stage) && bound.set_by_operator.contains(count_field))
    if (std::string wrong = part_full(bound); !wrong.empty())
      bound.errors.push_back(std::move(wrong));
  for (const Param &param : bound.node->params) {
    const Field *const field = bound.field(param.key);
    if (field && field->image()) {
      if (std::string wrong = missized(param, Fill::store); !wrong.empty())
        bound.errors.push_back(std::move(wrong));
    } else if (field && !field->buffer()) {
      if (bound.set_by_operator.contains(param.key))
        bound.errors.push_back(
            std::format("{} is set both by a param and by the operator", param.key));
      else if (!write_value(param.value, field->type, nullptr))
        bound.errors.push_back(std::format("param {} = {} is not {}{}",
                                           param.key,
                                           param.value,
                                           with_article(field->type),
                                           set_at(*bound.node, param)));
    } else if (!bound.read_by_operator.contains(param.key) && !colors(bound, param.key)) {
      bound.errors.push_back(std::format("param {}: nothing reads it{}{}",
                                         param.key,
                                         as_word(bound.node->name, param),
                                         set_at(*bound.node, param)));
    }
  }
  for (const Field &field : bound.fields)
    if (holds_value(field) && !bound.param(field.name) &&
        !bound.set_by_operator.contains(field.name) && &field != told_count(bound) &&
        !connection_of(bound.node->name, field.name))
      bound.warnings.push_back(
          std::format("{} in the pass block: nothing sets it, so it reads 0: param set "
                      "{} {} <{}>{}",
                      field.name,
                      bound.node->name,
                      field.name,
                      field.type,
                      runs_operator(*bound.node) ? ", or set it from the operator" : ""));
}

// Each connection, in the order its writer bound, so a writer that waits does before its
// readers are checked, and they wait with it to the end of a chain; then the ports no
// connection joins: a read buffer, and a buffer C++ fills. A port no connection joins
// names the line that joins it, where another node's port holds the same the other way
// round (A02): what to type, beside what is wrong.
void Schedule::check_connections() {
  std::vector<std::pair<std::size_t, const Connection *>> placed;
  placed.reserve(_view.connections.size());
  for (const Connection &connection : _view.connections) {
    const auto writer = _places.find(connection.from.node);
    placed.emplace_back(writer == _places.end() ? 0 : writer->second, &connection);
  }
  std::ranges::stable_sort(placed, {}, [](const auto &each) { return each.first; });
  for (const auto &[place, connection] : placed)
    check_connection(*connection);
  check_loose_reads();
  check_loose_uploads();
}

// A connection by who writes it: a view, a writer that waits for a build, objects
// between operators, a varying; else by what it writes.
void Schedule::check_connection(const Connection &connection) {
  if (connection.from.view()) {
    check_before(connection, std::format("view {} draws an image", connection.from.node));
    check_sampled(connection, std::format("view {} draws", connection.from.node));
    return;
  }
  Bound &writer = *find(connection.from.node);
  // Its readers wait for a writer the build has not made yet, which the build starts, or
  // for one left out as it waits for such a node, so it writes nothing they could read; a
  // reader that waits already, as for the count it takes from it, says it once.
  if (waiting(writer)) {
    const Node &built = awaited(writer, _view, _bound, _places);
    for (const Endpoint &to : connection.to)
      if (Bound &reader = *find(to.node); !waiting(reader))
        waits(
            reader,
            std::format("connection {}: {}", connection.name, waits_for(writer, built)));
    return;
  }
  if (std::ranges::find(writer.outputs, connection.from.port) != writer.outputs.end()) {
    check_inputs(connection);
    return;
  }
  // A varying, which pair_draws checked, or one of a vertex node that did not load,
  // which says why on its own.
  if (is_vertex(*writer.node) &&
      (!writer.loaded() ||
       std::ranges::find(writer.stage(vertex_stage).outputs(),
                         connection.from.port,
                         &Varying::name) != writer.stage(vertex_stage).outputs().end())) {
    if (writer.loaded())
      check_before(connection, "it is a varying, which a draw passes on as it draws");
    return;
  }
  check_written(connection, writer);
}

// A connection by what its writer writes: a buffer C++ fills, a depth, an image, or a
// buffer of its shader.
void Schedule::check_written(const Connection &connection, Bound &writer) {
  // A buffer C++ fills at a port no shader of its node holds reaches shaders that hold
  // its element as C++ writes it.
  const Bound::Written *const filled = writer.upload(connection.from.port);
  const std::string by_cpp =
      std::format("{}'s C++ fills it, before any pass runs", connection.from.node);
  if (filled && !writer.field(connection.from.port)) {
    check_before(connection, by_cpp);
    check_readers(connection, filled->count == 0 ? nullptr : &filled->element, true);
    return;
  }
  const bool drawn = writer.drawn && connection.from.port == writer.output;
  const Field *const out = writer.field(connection.from.port);
  if (out && out->depth()) {
    check_before(connection, std::format("{} draws a depth", connection.from.node));
    if (!writer.drawn && !(writer.fragment && writer.fragment->drawn))
      writer.errors.push_back(std::format(
          "connection {}: its depth reaches a later pass only from an image it draws "
          "into; a connection from its color to a Texture draws it into one",
          connection.name));
    check_sampled(connection, std::format("{} draws the depth of", connection.from.node));
    return;
  }
  if (writer.fills(connection.from.port) || drawn || (out && out->image())) {
    const std::string what = std::format("{} {}",
                                         connection.from.node,
                                         drawn                 ? "draws"
                                         : out && out->image() ? "stores"
                                                               : "fills");
    check_before(connection, what + " an image");
    check_sampled(connection, what);
    return;
  }
  const bool written = out && out->buffer() &&
                       (writes(out->access) || writer.uploads_to(connection.from.port));
  if (writer.whole() && !written)
    writer.errors.push_back(
        std::format("connection {}: {} is not a buffer its shader or operator writes",
                    connection.name,
                    connection.from.port));
  if (writer.uploads_to(connection.from.port))
    check_before(connection, by_cpp);
  else if (out && out->type == draw_count_type)
    check_before(connection,
                 "it is a DrawCount, which the frame zeroes before its passes");
  else
    for (const Endpoint &to : connection.to)
      if (const Node &reader = *find(to.node)->node;
          to.before && (is_draw(reader) || is_fragment(reader)))
        check_before({connection.name, connection.from, {to}},
                     std::format("{} draws, and a draw into the window runs after every "
                                 "dispatch",
                                 to.node));
  check_readers(connection, written ? out : nullptr, false);
}

// A reader of the frame before reads only a buffer a shader writes, and only as a
// dispatch: what the writer's pass left there, as its own pass runs before it, whose
// pass then waits for the read (V10). The rest are refused, saying why (A02): an image,
// whose barriers keep only its readers after it; a buffer C++ fills, which holds this
// frame's values before any pass runs; a DrawCount, which the frame zeroes first; and a
// draw reading one, as the draws into the window run last.
void Schedule::check_before(const Connection &connection, std::string_view why) {
  for (const Endpoint &to : connection.to)
    if (to.before)
      find(to.node)->errors.push_back(std::format(
          "connection {}: {} reads it the frame before, but {}; only a dispatch "
          "reads the frame before, from a buffer a shader writes",
          connection.name,
          to.node,
          why));
}

// An image reaches only Textures. A reader whose shaders did not load, or are not built
// yet, says why on its own; one with none has no Texture to sample.
void Schedule::check_sampled(const Connection &connection, std::string_view drawn) {
  for (const Endpoint &to : connection.to) {
    Bound &reader = *find(to.node);
    const Field *const in = reader.field(to.port);
    if ((reader.loaded() || !has_shaders(*reader.node)) && (!in || !in->texture()))
      reader.errors.push_back(
          std::format("connection {}: {} an image, which {} is no Texture to sample",
                      connection.name,
                      drawn,
                      to.port));
  }
}

// A buffer reaches only buffers a shader reads, which hold what its writer writes, by
// its C++ or by its shader, as holds_alike weighs them, and values of a pass block that
// its first element fits, which the frame copies in before the reader's pass; none
// written, nothing writes it, as a writer in error does not, which its reader then
// names. A reader whose shaders did not load, or are not built yet, says why on its own,
// and one with none is a reader only of what C++ fills.
void Schedule::check_readers(const Connection &connection,
                             const Field *written,
                             bool by_cpp) {
  for (const Endpoint &to : connection.to) {
    Bound &reader = *find(to.node);
    const Field *const in = reader.field(to.port);
    if (!reader.loaded() && (!by_cpp || has_shaders(*reader.node)))
      continue;
    if (!written)
      reader.errors.push_back(std::format("connection {}: nothing writes it{}",
                                          connection.name,
                                          in_error(*find(connection.from.node))));
    else if (std::string why = undriven(reader, to.port);
             !why.empty() && (!in || holds_value(*in)))
      reader.errors.push_back(
          std::format("connection {}: {} {}", connection.name, to.text(), why));
    else if (in && holds_value(*in)) {
      if (std::string wrong = unfit(*written, *in, to); !wrong.empty())
        reader.errors.push_back(std::format("connection {}: {}", connection.name, wrong));
    } else if (!in || !in->buffer() || !reads(in->access))
      reader.errors.push_back(
          std::format("connection {}: {} is not a buffer its shader reads",
                      connection.name,
                      to.port));
    else if (by_cpp && writes(in->access))
      reader.errors.push_back(
          std::format("connection {}: {}'s C++ fills it, and {}'s shader writes it too: "
                      "declare {} by VP_READS, and copy what the shader changes into a "
                      "buffer of its own",
                      connection.name,
                      connection.from.node,
                      to.node,
                      to.port));
    else
      for (const std::string &difference : unlike(*written, by_cpp, *in, connection, to))
        reader.errors.push_back(
            std::format("connection {}: {}", connection.name, difference));
  }
}

// Why nothing comes from a node in error, as what reads it says after its own words, so
// a fault of one node is not read as one of the wire (A02); empty for a node that runs.
std::string Schedule::in_error(const Bound &writer) const {
  return writer.errors.empty() ? std::string()
                               : std::format(", as {} is in error", writer.node->name);
}

// Each buffer a shader reads is joined by a connection or filled by its C++, and not by
// both, unless the connection is from itself. What the C++ of a node whose bind was cut
// short would have filled is unknown, and its error says what cut it.
void Schedule::check_loose_reads() {
  for (Bound &bound : _bound)
    for (const Field &field : bound.fields) {
      if (!field.buffer() || field.access != Access::read || !bound.whole())
        continue;
      const Connection *const connection = connection_of(bound.node->name, field.name);
      const bool uploaded = bound.uploads_to(field.name);
      const std::vector<std::string> writers =
          connection || uploaded
              ? std::vector<std::string>()
              : offered(
                    bound.node->name,
                    false,
                    writers_alike(
                        _bound, bound, field, std::bind_front(&Schedule::loose, this)));
      const std::string reader = std::format("{}.{}", bound.node->name, field.name);
      // The writers others read already, which no loose one stands for.
      const std::vector<std::string> read =
          connection || uploaded
              ? std::vector<std::string>()
              : offered(bound.node->name,
                        false,
                        writers_alike(_bound,
                                      bound,
                                      field,
                                      [&](const Bound &writer, std::string_view port) {
                                        return !loose(writer, port);
                                      }));
      if (!connection && !uploaded && writers.empty() && read.empty())
        bound.errors.push_back(
            std::format("{} reads nothing: connect it to a buffer another node writes, "
                        "or write it from the operator",
                        field.name));
      else if (!connection && !uploaded && writers.empty())
        bound.errors.push_back(std::format("{} reads nothing: {}",
                                           field.name,
                                           read_already(read, reader, "read", true)));
      else if (!connection && !uploaded)
        bound.errors.push_back(
            std::format("{} reads nothing: {}{}{}",
                        field.name,
                        joining(_view, writers.front(), std::span(&reader, 1)),
                        writers.size() == 1
                            ? std::string()
                            : std::format(", or from {}, which write it alike",
                                          joined(std::span(writers).subspan(1), " and ")),
                        read_already(read, reader, "read", false)));
      else if (connection && uploaded && connection->from.node != bound.node->name)
        bound.errors.push_back(
            std::format("{} is written both by the operator and through connection {}",
                        field.name,
                        connection->name));
    }
}

// Each buffer C++ fills at a port no shader of its node holds is joined by a connection.
// Shaders that did not load hold what nobody knows, so nothing is said of theirs.
void Schedule::check_loose_uploads() {
  for (Bound &bound : _bound)
    for (const Bound::Written &written : bound.uploads) {
      if (bound.field(written.port) || written.count == 0 || bound.shaders_unread() ||
          connection_of(bound.node->name, written.port))
        continue;
      const std::vector<std::string> readers =
          offered(bound.node->name,
                  true,
                  readers_alike(_bound,
                                bound,
                                written.element,
                                true,
                                std::bind_front(&Schedule::loose, this)));
      bound.errors.push_back(
          readers.empty()
              ? std::format("the operator writes {}, which nothing reads: connect it to "
                            "a buffer of another node's shader",
                            written.port)
              : std::format("the operator writes {}, which nothing reads: {}",
                            written.port,
                            joining(_view,
                                    std::format("{}.{}", bound.node->name, written.port),
                                    readers)));
    }
}

// Whether no connection joins a node's port, as writers_alike and readers_alike ask it.
bool Schedule::loose(const Bound &bound, std::string_view port) const {
  return !connection_of(bound.node->name, port);
}

// What is wrong with a param that sizes an image a dispatch stores into or a draw renders
// into: text that names no size, or a side past what the GPU makes, which its first frame
// would meet (A02, RVK02). Empty where it fits.
std::string Schedule::missized(const Param &param, Fill fill) const {
  const std::optional<VkExtent2D> size = stored_size(param.value);
  if (!size)
    return std::format("param {} = {}: {} size is its width and height in pixels, as "
                       "256,256",
                       param.key,
                       param.value,
                       fill == Fill::draw ? "a draw's image's" : "an Image's");
  const VkExtent2D most = _wiring.resources.max_image_extent(fill);
  if (size->width <= most.width && size->height <= most.height)
    return {};
  return std::format("param {} = {}: past the {} by {} pixels this GPU makes an image of",
                     param.key,
                     param.value,
                     most.width,
                     most.height);
}

// Every image a node's C++ fills is sampled, by its own shaders or through a connection;
// else its C++ would fill it for nothing, and the error names the line that joins it to
// a Texture of another node that samples nothing yet, as a loose buffer's does (A02). A
// Texture nothing reaches is no error, as check_samples has it. A node of C++ alone only
// warns, and runs: between its drop and its wire its image waits for a reader, as a
// picture's does, and no shader of its own could have meant the port by another name.
void Schedule::check_images() {
  for (Bound &bound : _bound) {
    if (bound.unbuilt)
      continue;
    // A draw's color takes a size only into an image a connection takes it to.
    if (const Param *const sized =
            bound.output.empty() ? nullptr : bound.param(bound.output);
        sized && !connection_of(bound.node->name, bound.output))
      bound.errors.push_back(std::format("param {}: only an image takes a size, and {} "
                                         "draws into the window; a connection to a "
                                         "Texture draws it into an image",
                                         sized->key,
                                         bound.output));
    else if (std::string wrong = sized ? missized(*sized, Fill::draw) : std::string();
             !wrong.empty())
      bound.errors.push_back(std::move(wrong));
    for (const Field &field : bound.fields) {
      if (!field.texture())
        continue;
      const Connection *const connection = connection_of(bound.node->name, field.name);
      if (connection && bound.fills(field.name) &&
          connection->from.node != bound.node->name)
        bound.errors.push_back(
            std::format("{} is filled both by the operator and through connection {}",
                        field.name,
                        connection->name));
    }
    for (const Bound::Filled &filled : bound.textures) {
      if (bound.field(filled.port) || bound.shaders_unread() ||
          connection_of(bound.node->name, filled.port))
        continue;
      // The Textures of other nodes that sample nothing yet, each as node.port: the
      // first is the line's reader, as a Texture takes one image, and the rest follow.
      std::vector<Alike> sampling;
      for (const Bound &reader : _bound)
        for (const Field &in : reader.fields)
          if (&reader != &bound && in.texture() && !reader.fills(in.name) &&
              loose(reader, in.name))
            sampling.push_back({.node = reader.node->name, .port = in.name});
      const std::vector<std::string> readers =
          offered(bound.node->name, true, std::move(sampling));
      const bool alone = !has_shaders(*bound.node);
      const std::string_view lack = alone ? "waits for a reader" : "nothing samples";
      (alone ? bound.warnings : bound.errors)
          .push_back(
              readers.empty()
                  ? std::format("the operator fills image {}, which {}: connect it to a "
                                "Texture of another node's shader",
                                filled.port,
                                lack)
                  : std::format(
                        "the operator fills image {}, which {}: {}{}",
                        filled.port,
                        lack,
                        joining(_view,
                                std::format("{}.{}", bound.node->name, filled.port),
                                std::span(readers).first(1)),
                        readers.size() == 1
                            ? std::string()
                            : std::format(
                                  ", or to {}, which sample nothing either",
                                  joined(std::span(readers).subspan(1), " and "))));
    }
    for (const ImagePort &image : bound.node->images) {
      const Field *const field = bound.field(image.port);
      const bool stored = field && field->image();
      if (!pixel_format(image.format))
        bound.errors.push_back(
            std::format("image {}={}: no such format; an image takes {}",
                        image.port,
                        image.format,
                        format_names(false)));
      else if (stored && pixel_format(image.format)->stored.empty())
        bound.errors.push_back(
            std::format("image {}={}: no GPU stores into it; a dispatch stores into {}",
                        image.port,
                        image.format,
                        format_names(true)));
      else if (bound.whole() && !bound.fills(image.port) && image.port != bound.output &&
               !stored)
        bound.errors.push_back(std::format("image {}={}: neither its operator fills, "
                                           "its draw renders nor its dispatch stores an "
                                           "image {}",
                                           image.port,
                                           image.format,
                                           image.port));
    }
  }
}

// A connection from a C++ output reaches only nodes whose operator reads it as an input.
// A node whose operator did not load says why on its own.
void Schedule::check_inputs(const Connection &connection) {
  for (const Endpoint &to : connection.to) {
    Bound &reader = *find(to.node);
    const bool unbound = !reader.op && runs_operator(*reader.node);
    if (!unbound && std::ranges::find(reader.inputs, to.port) == reader.inputs.end())
      reader.errors.push_back(
          std::format("connection {}: {} writes a C++ object, which {} does not read as "
                      "an input",
                      connection.name,
                      connection.from.node,
                      to.port));
  }
}

// The nodes that run after this one, or before it, over the connections, itself among
// them: a wire back from one of them would close a cycle, which order refuses.
std::set<std::string_view> Schedule::chained(std::string_view node, bool after) const {
  std::set<std::string_view> found{node};
  for (std::vector<std::string_view> next{node}; !next.empty();) {
    const std::string_view at = next.back();
    next.pop_back();
    for (auto port = _joined.lower_bound({at, {}});
         port != _joined.end() && port->first.first == at;
         ++port) {
      const Connection &wire = *port->second;
      if (wire.from.view())
        continue;
      for (const Endpoint &to : wire.to) {
        // A reader of the frame before runs before its writer.
        const std::string_view first = to.before ? to.node : wire.from.node;
        const std::string_view then = to.before ? wire.from.node : to.node;
        if ((after ? first : then) == at && found.insert(after ? then : first).second)
          next.push_back(after ? then : first);
      }
    }
  }
  return found;
}

// The ports found alike as a line may name them to join a port of the node, which it
// writes or reads, each as node.port: none that would close a cycle, which the line would
// be refused for (A02), and those likely not meant last.
std::vector<std::string>
Schedule::offered(std::string_view node, bool writes, std::vector<Alike> found) const {
  if (found.empty())
    return {};
  const std::set<std::string_view> wrong_way = chained(node, !writes);
  std::erase_if(found, [&](const Alike &each) { return wrong_way.contains(each.node); });
  std::ranges::stable_partition(found, [](const Alike &each) { return !each.last; });
  std::vector<std::string> named;
  for (const Alike &each : found)
    named.push_back(std::format("{}.{}", each.node, each.port));
  return named;
}

// An image written, an object or a varying, loose, and the loose ports of other nodes
// holding it the other way round: an image reaches a Texture, whatever its format, and an
// object one of its type, as a connection checks them. A draw's depth is an image only
// while the draw goes into one, and its color is the one likely meant.
void Schedule::join_alike() {
  const auto depth = [](const NodePort &port) {
    return port.holds == depth_test_type || port.holds == depth_write_type;
  };
  const auto into_image = [&](const NodePort &port) {
    const Bound &draw = *find(port.node);
    return draw.drawn || (draw.fragment && draw.fragment->drawn);
  };
  // A port that may join one alike: a buffer's are found as its fields are weighed, and
  // nothing but an image joins what holds no name.
  const auto joins = [&](const NodePort &port) {
    return !port.joined && port.kind != "buffer" &&
           (port.kind == "image" || !port.holds.empty()) &&
           (!depth(port) || into_image(port));
  };
  // What both ends of a join share: their kind, and what the reader holds.
  using Shared = std::pair<std::string_view, std::string_view>;
  const auto shared = [](const NodePort &port) {
    return Shared(port.kind,
                  port.writes && port.kind == "image" ? texture_type
                                                      : std::string_view(port.holds));
  };
  // The loose ports by what they share, in the ports' order, so each looks among those
  // alike alone, however many ports the view holds.
  std::map<Shared, std::vector<const NodePort *>> written;
  std::map<Shared, std::vector<const NodePort *>> read;
  for (const NodePort &port : _ports)
    if (joins(port))
      (port.writes ? written : read)[shared(port)].push_back(&port);
  for (NodePort &port : _ports) {
    if (!joins(port))
      continue;
    const auto &others = port.writes ? read : written;
    const auto found = others.find(shared(port));
    if (found == others.end())
      continue;
    std::vector<Alike> alike;
    for (const NodePort *const other : found->second)
      if (other->node != port.node)
        alike.push_back(
            {.node = other->node, .port = other->name, .last = depth(*other)});
    port.alike = offered(port.node, port.writes, std::move(alike));
  }
}

// Each node's ports as its bind found them, for parts to read as they read costs (V05):
// its pass block's buffers and images, a buffer or an image its C++ fills at a port no
// shader holds, a draw's color, its C++ objects, and a split draw's varyings; a loose
// one with the loose ports of other nodes that would join it, as a buffer's error names
// them. Then each value a param may set: one of its pass block that its C++ does not set,
// and one its C++ reads, joined while the node sets it.
void Schedule::list_ports() {
  const auto loose = std::bind_front(&Schedule::loose, this);
  for (const Bound &bound : _bound) {
    const auto add = [&](std::string_view name,
                         std::string_view kind,
                         bool written,
                         std::string_view holds) -> NodePort & {
      return _ports.emplace_back(NodePort{.node = bound.node->name,
                                          .name = name,
                                          .kind = kind,
                                          .writes = written,
                                          .holds = std::string(holds),
                                          .joined = !loose(bound, name)});
    };
    for (const Field &field : bound.fields)
      if (field.buffer()) {
        NodePort &port = add(field.name, "buffer", writes(field.access), field.type);
        port.joined = port.joined || (!port.writes && bound.uploads_to(field.name));
        if (!port.joined)
          port.alike =
              offered(bound.node->name,
                      port.writes,
                      port.writes ? readers_alike(_bound, bound, field, false, loose)
                                  : writers_alike(_bound, bound, field, loose));
      } else if (field.texture() || field.image() || field.depth()) {
        // An Image is what the dispatch stores into, as make_targets has it: its field
        // holds the image's handle, which the block only reads. A depth is the draw's.
        add(field.name, "image", !field.texture(), field.type);
      }
    for (const Bound::Written &filled : bound.uploads)
      if (!bound.field(filled.port) && filled.count != 0)
        if (NodePort &port = add(filled.port, "buffer", true, filled.element.type);
            !port.joined)
          port.alike = offered(bound.node->name,
                               true,
                               readers_alike(_bound, bound, filled.element, true, loose));
    for (const Bound::Filled &filled : bound.textures)
      if (!bound.field(filled.port))
        add(filled.port, "image", true, filled.format ? filled.format->name : "");
    if (!bound.output.empty())
      add(bound.output, "image", true, bound.drawn ? bound.drawn->name : "");
    for (std::size_t at = 0; at < bound.outputs.size(); ++at)
      add(bound.outputs[at], "object", true, bound.output_types[at]);
    for (std::size_t at = 0; at < bound.inputs.size(); ++at)
      add(bound.inputs[at], "object", false, bound.input_types[at]);
    if (bound.loaded() && is_vertex(*bound.node))
      for (const Varying &varying : bound.stage(vertex_stage).outputs())
        add(varying.name, "varying", true, varying_type(varying));
    if (bound.loaded() && is_fragment(*bound.node))
      for (const Varying &varying : bound.stage(fragment_stage).inputs())
        add(varying.name, "varying", false, varying_type(varying));
  }
  join_alike();
  list_values(_bound, _ports, [&](std::string_view node, std::string_view value) {
    return connection_of(node, value) != nullptr;
  });
}

// A Texture nothing fills, by a connection or its C++, samples black, as it does before
// its image is filled or drawn. A node whose C++ follows the view may wait for a command
// to connect it, as the ide's images wait for the view they present; any other says so,
// with the line that joins it where another node writes an image, but runs on, so the
// rest of its picture shows between a shader's save and that line (A02).
void Schedule::check_samples() {
  for (Bound &bound : _bound) {
    if (!bound.whole() || bound.asked_view)
      continue;
    for (const Field &field : bound.fields) {
      if (!field.texture() || bound.fills(field.name) ||
          connection_of(bound.node->name, field.name))
        continue;
      const auto port = std::ranges::find_if(_ports, [&](const NodePort &each) {
        return each.node == bound.node->name && each.name == field.name;
      });
      const std::string reader = std::format("{}.{}", bound.node->name, field.name);
      // The images others sample already, a draw's depth apart, as none samples it by
      // mistake.
      std::vector<Alike> sampled;
      for (const NodePort &other : _ports)
        if (other.kind == "image" && other.writes && other.joined &&
            other.node != bound.node->name && other.holds != depth_test_type &&
            other.holds != depth_write_type)
          sampled.push_back({.node = other.node, .port = other.name});
      const std::vector<std::string> read =
          offered(bound.node->name, false, std::move(sampled));
      const bool none = port == _ports.end() || port->alike.empty();
      bound.warnings.push_back(
          none && read.empty()
              ? std::format("{} samples no image, so it reads black: connect it to an "
                            "image another node writes, or fill it from the operator",
                            field.name)
          : none ? std::format("{} samples no image, so it reads black: {}",
                               field.name,
                               read_already(read, reader, "sample", true))
                 : std::format("{} samples no image, so it reads black: {}{}",
                               field.name,
                               joining(_view, port->alike.front(), std::span(&reader, 1)),
                               read_already(read, reader, "sample", false)));
    }
  }
}

} // namespace VP
