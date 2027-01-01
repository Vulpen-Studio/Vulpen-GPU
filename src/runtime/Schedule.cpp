// A view's GPU work, built from its graph. It runs past 1200 lines (CPP12): the order of
// its nodes, the buffers and images their connections carry and the passes and
// barriers between them are worked out together, from one view, by one owner (A01), as
// are the draws of its nodes drawn alone for another view's boxes, which read them.
#include "runtime/Schedule.h"

#include "baseclasses/Fail.h"
#include "baseclasses/Passes.h"
#include "runtime/Bound.h"
#include "runtime/Text.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <format>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace VP {

namespace {

// "Jesus said unto them, Verily, verily, I say unto you, Before Abraham was, I am."
// John 8:58

// Where a pass lands among the frame's passes while no frame gathers it, as the draws of
// a view that draws nowhere.
constexpr std::size_t no_pass = static_cast<std::size_t>(-1);

// The files of the node's folder that are shaders, by their extension.
std::vector<std::string> shaders_of(const Node &node) {
  std::vector<std::string> shaders;
  for (const std::string &file : node.files)
    if (std::ranges::any_of(
            stages, [&](std::string_view stage) { return file.ends_with(stage); }))
      shaders.push_back(file);
  return shaders;
}

// By Access and by Memory, in the words a log line uses.
constexpr std::array access_words{
    std::string_view{"readonly "}, std::string_view{"writeonly "}, std::string_view{}};
constexpr std::array memory_words{std::string_view{"on the GPU"},
                                  std::string_view{"written by the CPU"},
                                  std::string_view{"read back by the CPU"}};

// A pass block as reflection finds it, each field declared as GLSL would.
std::string pass_block(const std::vector<Field> &fields, std::uint32_t size) {
  std::string text = std::format("pass block of {} bytes:", size);
  for (const Field &field : fields)
    text += std::format(
        "{} {}{}{} {} at {}",
        &field == &fields.front() ? "" : ",",
        field.buffer() ? access_words[static_cast<std::size_t>(field.access)] : "",
        field.type,
        field.buffer() ? "[]" : "",
        field.name,
        field.offset);
  return text;
}

// The node whose pass block declares a draw's depth: its own, or its fragment node's,
// which a draw split over two takes its fragment shader from; null for none. The
// declaring field's name is the depth's port.
const Bound *depth_holder(const Bound &bound) {
  const auto declares = [](const Bound &holder) {
    return std::ranges::any_of(holder.fields, &Field::depth);
  };
  return declares(bound)                               ? &bound
         : bound.fragment && declares(*bound.fragment) ? bound.fragment
                                                       : nullptr;
}

bool declares_depth(const Bound &bound) {
  return depth_holder(bound) != nullptr;
}

const Field &depth_field(const Bound &holder) {
  return *std::ranges::find_if(holder.fields, &Field::depth);
}

// The mip levels an upload asked for, all_mip_levels counted out; refused naming why,
// as more than the image holds, or levels of a format the CPU makes none of (A02).
std::uint32_t
levels_of(const Bound::Filled &filled, VkExtent2D extent, std::uint32_t asked) {
  const std::uint32_t most = mip_level_count(extent);
  const std::uint32_t levels = asked == all_mip_levels ? most : asked;
  if (levels == 0 || levels > most)
    fail("the operator asks {} mip levels of {}, which "
         "at {} by {} holds 1 to {}",
         levels,
         filled.port,
         extent.width,
         extent.height,
         most);
  if (levels > 1 && !makes_mip_levels(filled.format->format))
    fail("the operator asks mip levels of {}, which is "
         "{}: only an 8-bit format takes them",
         filled.port,
         filled.format->name);
  return levels;
}

bool same(VkExtent2D one, VkExtent2D other) {
  return one.width == other.width && one.height == other.height;
}

} // namespace

// An image a draw renders into, by its writer's node.port, or the window of a view this
// one hosts, by `<view>:`, as its readers' connection names it. The passes that draw it
// point at offscreen, which keeps its address while the schedule lives, so a new size
// reaches them with no gathering of passes. A rebuild keeps the image, as it keeps the
// one a dispatch stores into, while what its draws render through is the same.
struct Schedule::Rendered {
  std::string name;
  const PixelFormat *format = nullptr;
  VkRenderPass render_pass = VK_NULL_HANDLE; // which its draws' pipelines fit
  VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT; // a view's window's, as wired
  // A view's window's is dropped; a draw's image has one while the draw declares it,
  // kept while a connection takes it to a later pass, by depth_name.
  Depth depth = Depth::none;
  std::string depth_name;
  const Bound *writer = nullptr; // null for a view's window
  // A draw's, as the param named for its color gives it; none for the frame's.
  VkExtent2D size{};
  VkExtent2D refused{};       // the size the GPU gave no image of last
  std::optional<Drawn> drawn; // none while there is no size, or none it gave
  Offscreen offscreen;
};

// An image a dispatch stores into, by its writer's node.port, as its readers' connection
// names it: made at the size a param of its name gives, or else at the frame's, in the
// format its image word gives, zeroed, and made again whenever either changes; none
// while there is no size. A rebuild keeps it, contents included, as it keeps a
// buffer, so what a dispatch stored once, as a frame a still holds, outlives the edit.
struct Schedule::Stored {
  std::string name;
  const Bound *writer = nullptr;
  const PixelFormat *format = nullptr;
  VkExtent2D size{};    // the param's, or none for the frame's
  VkExtent2D refused{}; // the size the GPU gave no image of last
  std::optional<Sampled> image;
};

// A node of the view drawn alone into an image a node of another view samples, as a box
// of a graph shows a lone .vert or .frag (Cook::preview_alone): its stage with the one it
// lacks, lent by a node of the view asking. One for each node asking for it, so two boxes
// showing one node get theirs at their sizes. Asked each frame it shows, made before the
// next frame's passes are gathered (ready_alone), which hand on its draw after the view's
// work, and dropped once a frame asks for it no more. A rebuild keeps it, its image and
// its pipeline while its stages stay the same, so a box shows what it drew till it draws
// again.
// The engine's own shader, runtime/Driven.comp, which copies a value a connection ends
// at into its reader's pass block, with its pipeline and where its block holds what, as
// its SPIR-V says (RA03).
struct Schedule::Carrier {
  explicit Carrier(const Wiring &wiring)
      : shader(wiring.views.parent_path() / "runtime" / "Driven.comp.spv"),
        pipeline(wiring.pipelines, shader), from(offset("from")), to(offset("to")),
        count(offset("count")) {}

  std::uint32_t offset(std::string_view name) const {
    const auto field = std::ranges::find(shader.fields(), name, &Field::name);
    if (field == shader.fields().end())
      throw std::runtime_error(std::format("Driven.comp's pass block holds no {}", name));
    return field->offset;
  }

  Shader shader;
  Pipeline pipeline;
  std::uint32_t from;
  std::uint32_t to;
  std::uint32_t count;
};

struct Schedule::Lone {
  std::string from;   // the view asking, which holds the lender
  std::string by;     // the node asking
  std::string node;   // the node drawn
  std::string lender; // as the node asking names it
  VkExtent2D size{};  // as last asked
  bool asked = true;  // since ready_alone last ran
  // To be made again at the next ready_alone: new, asked at another size or of another
  // lender, or a view rebuilt since. Else what it made stands, and a refusal too, so a
  // box asking every frame costs no work and says nothing twice.
  bool stale = true;
  // Its draw is among the passes gathered since its image was made, so a frame draws the
  // image before anything samples it.
  bool gathered = false;
  std::string refused; // why it draws nothing, as a box shows it; empty while it draws
  // The SPIR-V its pipeline came from, its node's and the lent stage's, and when the
  // build wrote each, so a change of either makes the pipeline again.
  std::vector<std::filesystem::path> spirv;
  std::vector<std::filesystem::file_time_type> built;
  std::optional<Pipeline> pipeline;
  VkRenderPass render_pass = VK_NULL_HANDLE; // which its pipeline and image fit
  std::optional<Drawn> drawn;                // none while it has no size
  Offscreen offscreen;
  Pass pass;
};

// One pass over the connections and one over the view before, as every edit runs it
// (C03).
void Schedule::name_colors(View &flat,
                           const View *before,
                           const std::filesystem::path &views) {
  std::set<std::string_view> left; // the nodes a connection leaves
  for (const Connection &connection : flat.connections)
    left.insert(connection.from.node);
  std::unordered_map<std::string_view, const Node *> named;
  if (before)
    for (const Node &node : before->nodes)
      if (!node.color.empty())
        named.emplace(node.name, &node);
  for (Node &node : flat.nodes) {
    const auto shader = std::ranges::find_if(node.files, [](const std::string &file) {
      return file.ends_with(fragment_stage);
    });
    if (shader == node.files.end() || !left.contains(node.name))
      continue;
    if (const auto was = named.find(node.name);
        was != named.end() && was->second->module == node.module) {
      node.color = was->second->color;
      continue;
    }
    try {
      const Shader fragment(spirv_of(views / flat.name / node.module, *shader));
      if (fragment.outputs().size() == 1)
        node.color = fragment.outputs().front().name;
    } catch (const std::runtime_error &) {
      // The node's own errors say what is wrong with it, or that it is not built.
    }
  }
}

// Of the nodes whose writers are all placed, the first in the manifest goes next, so
// nodes the connections leave unordered, such as two draws, run as the manifest lists
// them. A reader of the frame before goes before its writer instead, so it reads what
// the writer left the frame before. Every rebuild reorders the view, so the connections
// are indexed once, not searched for each node placed.
std::vector<const Node *> Schedule::order(const View &view) {
  std::unordered_map<std::string_view, std::size_t> index; // into view.nodes, by name
  index.reserve(view.nodes.size());
  for (std::size_t at = 0; at < view.nodes.size(); ++at)
    index.emplace(view.nodes[at].name, at);
  std::vector<std::size_t> waits(view.nodes.size()); // nodes before it not placed yet
  std::vector<std::vector<std::size_t>> later(view.nodes.size()); // nodes after it
  // A view's window comes from its own schedule, whose passes run before this one's.
  for (const Connection &connection : view.connections)
    for (const Endpoint &to : connection.to)
      if (!connection.from.view() && to.node != connection.from.node) {
        const std::size_t first = index.at(to.before ? to.node : connection.from.node);
        const std::size_t after = index.at(to.before ? connection.from.node : to.node);
        later[first].push_back(after);
        ++waits[after];
      }
  // The smallest index first: the first in the manifest.
  std::priority_queue<std::size_t, std::vector<std::size_t>, std::greater<>> ready;
  for (std::size_t node = 0; node < waits.size(); ++node)
    if (waits[node] == 0)
      ready.push(node);
  std::vector<const Node *> placed;
  while (!ready.empty()) {
    const std::size_t node = ready.top();
    ready.pop();
    placed.push_back(&view.nodes[node]);
    for (const std::size_t next : later[node])
      if (--waits[next] == 0)
        ready.push(next);
  }
  if (placed.size() < view.nodes.size()) {
    const auto left =
        std::ranges::find_if(waits, [](std::size_t count) { return count != 0; });
    fail("{}: the connections form a cycle through {}",
         view.file.string(),
         view.nodes[left - waits.begin()].name);
  }
  return placed;
}

Schedule::Schedule(const Wiring &wiring,
                   std::string_view name,
                   const View &view,
                   Into into,
                   Schedule *replaced,
                   bool project)
    : _wiring(wiring), _name(name), _view(view), _joined(joined_of(view)),
      _window(into == Into::image
                  ? wiring.pipelines.render_pass(pixel_format(window_format)->format,
                                                 Depth::dropped,
                                                 wiring.samples)
              : into == Into::window ? wiring.render_pass
                                     : VK_NULL_HANDLE),
      _into(into), _project(project) {
  const std::vector<const Node *> nodes = order(view);
  // Every node registers its commands again in its turn, so no command stays behind
  // with a node that went, and none blocks a node that takes its name.
  if (replaced)
    for (Bound &bound : replaced->_bound)
      replaced->drop_commands(bound);
  // Its passes are gathered no more, so what carried its values carries this one's.
  if (replaced)
    _carrier = std::move(replaced->_carrier);
  for (const Node &node : view.nodes)
    if (level_named(node.log))
      _leveled.push_back(&node);
  _bound.reserve(nodes.size());
  for (const Node *const node : nodes) {
    _bound.push_back(bind(*node, wiring.views / view.name / node->module, replaced));
    _places.emplace(node->name, _bound.size() - 1);
  }
  pair_draws(replaced);
  check_connections();
  check_images();
  list_ports();
  check_samples();
  make_buffers(replaced);
  if (replaced)
    keep_images(*replaced);
  make_blocks();
  make_targets();
  if (replaced) {
    keep_stored(*replaced);
    keep_rendered(*replaced);
  }
  make_passes();
  if (replaced)
    take_alone(*replaced);
  cost_from(replaced);
  // A node left out answers no command either.
  for (Bound &bound : _bound)
    if (!bound.errors.empty())
      drop_commands(bound);
  say_messages(replaced);
}

namespace {

// What an error adds where the node ran until its params changed: what each was, as the
// line that set it answered that it did, and the value stays (RV10). A node checks what
// its C++ reads only as it binds, a frame after that line.
std::string was_before(const Node &node, const Node &ran) {
  std::vector<std::string> said;
  for (const Param &param : node.params)
    if (const Param *const had = ran.param(param.key); !had)
      said.push_back(std::format("{} was not set", param.key));
    else if (had->value != param.value)
      said.push_back(std::format("{} was {}", param.key, had->value));
  for (const Param &had : ran.params)
    if (!node.param(had.key))
      said.push_back(std::format("{} was {}", had.key, had.value));
  return said.empty() ? std::string()
                      : std::format("; it ran while {}, and the change stays",
                                    joined(said, " and "));
}

} // namespace

// Each error and warning names the line that last added or changed the node, if a file
// holds it, else the view's file, in its folder as the lines are. A node as the schedule
// it replaces ran it says only what that one did not say as loud, so each is said once
// until its node changes (A02), however much else of the view did: a press in the ide,
// whose every line changes its view, leaves a stand-in's warning said once, a project
// loaded, which the build swaps into right after, says it once, and a mistake said
// quietly while its node waited for that build is said loud then. A warning is not said
// again as its node changes either, or each of a node's many unset fields would warn at
// every param set, over the one line that matters; an error is, as it still holds. The
// log level that holds for a node, the loudest of its own and those of the nodes it is
// inside, holds for these too (V09): a node at log = error says no warning, as a stage
// that draws nothing on purpose.
void Schedule::say_messages(const Schedule *replaced) const {
  const std::string file =
      (_view.file.parent_path().filename() / _view.file.filename()).generic_string();
  // What a node says: its errors, or its warnings when it has none.
  const auto says = [](const Bound &bound) -> const std::vector<std::string> & {
    return bound.errors.empty() ? bound.warnings : bound.errors;
  };
  // How loud: a node only waiting for the build says so quietly, as the build says why
  // if it fails.
  const auto level_of = [](const Bound &bound) {
    return bound.errors.empty() ? Level::warn
           : bound.only_waits() ? Level::info
                                : Level::error;
  };
  // The node of that name in the schedule replaced.
  const auto before = [&](const Bound &bound) -> const Bound * {
    if (!replaced)
      return nullptr;
    const auto found = replaced->_places.find(bound.node->name);
    return found == replaced->_places.end() ? nullptr : &replaced->_bound[found->second];
  };
  for (const Bound &bound : _bound) {
    const Bound *const ran = before(bound);
    // It said what this one says only if it ran the node as it is, or this one only warns.
    const Bound *const was =
        ran && (bound.errors.empty() || *ran->node == *bound.node) ? ran : nullptr;
    const std::string since = ran && ran->errors.empty() && level_of(bound) == Level::error
                                  ? was_before(*bound.node, *ran->node)
                                  : std::string();
    const Level level = level_of(bound);
    // Said already where the level that holds for it is as it was, or let it through: a
    // group's log word, which leaves the nodes it holds as they were, lets out a warning
    // it held back, and says none it let through again.
    const auto said = [&](const std::string &message) {
      return was && level_of(*was) == level &&
             (was->log == bound.log || level <= was->log) &&
             std::ranges::find(says(*was), message) != says(*was).end();
    };
    const std::string named =
        std::format("{} node {}",
                    bound.node->where.empty() ? file : bound.node->where,
                    bound.node->name);
    for (const std::string &message : says(bound))
      if (!said(message))
        _wiring.log.write(
            level,
            bound.log,
            Tag::nod,
            {},
            {},
            std::format("{}: {}{}", named, message, since));
  }
}

// A node's files outlive its code, so they go only with the schedule, once the next one
// opened them again.
Schedule::~Schedule() {
  for (Bound &bound : _bound) {
    end_operator(bound);
    drop_commands(bound);
    close_files(bound);
  }
}

// A node whose SPIR-V the build did not rewrite keeps its reflection, and its pipeline
// while the pipeline still fits what it draws into. One a running build rewrites keeps
// them too till the build ends, as it keeps its operator (Modules::held).
void Schedule::load_shaders(Bound &bound,
                            const std::filesystem::path &folder,
                            Bound *old) {
  const std::vector<std::string> &shaders = bound.shaders_named = shaders_of(*bound.node);
  if (!check_counts(bound))
    return;
  for (const std::string &shader : shaders) {
    std::error_code missing;
    bound.spirv.push_back(spirv_of(folder, shader));
    bound.built.push_back(std::filesystem::last_write_time(bound.spirv.back(), missing));
    if (missing) {
      bound.errors.push_back(std::format("{} is not built: the build compiles it to {}",
                                         shader,
                                         bound.spirv.back().string()));
      return;
    }
  }
  const bool same = old && old->loaded() && old->spirv == bound.spirv;
  if (same && bound.being_written)
    bound.built = old->built;
  const bool unchanged = same && old->built == bound.built;
  try {
    if (unchanged) {
      bound.shaders = std::move(old->shaders);
      bound.fields = std::move(old->fields);
      bound.block_size = old->block_size;
    } else {
      read_shaders(bound);
    }
    check_shaders(bound);
    // A vertex node's pipeline waits for its fragment node, which binds after it, and
    // draw stages that lack one make none.
    if (!is_vertex(*bound.node) && !is_fragment(*bound.node) &&
        !lacks_stages(*bound.node))
      fit_pipeline(bound, old, unchanged);
  } catch (const std::exception &failure) {
    bound.shaders.clear();
    bound.fields.clear();
    bound.errors.emplace_back(failure.what());
    return;
  }
  check_stages(bound);
}

// A node's shaders share its one pass block, so they must agree on where each field is.
void Schedule::read_shaders(Bound &bound) const {
  for (const std::filesystem::path &spirv : bound.spirv)
    bound.shaders.emplace_back(spirv);
  for (const Shader &shader : bound.shaders) {
    if (shader.fields().empty())
      continue;
    if (bound.fields.empty()) {
      bound.fields = shader.fields();
      bound.block_size = shader.block_size();
    } else if (bound.fields != shader.fields()) {
      throw std::runtime_error("its shaders declare different pass blocks; declare it "
                               "once, in a file both include");
    }
  }
}

// unchanged: whether the build left the SPIR-V the old pipeline was made from alone.
void Schedule::fit_pipeline(Bound &bound, Bound *old, bool unchanged) {
  const VkRenderPass render_pass =
      is_draw(*bound.node) ? target_of(bound) : VK_NULL_HANDLE;
  if (unchanged && old->pipeline && old->render_pass == render_pass &&
      old->samples == samples_of(render_pass)) {
    bound.pipeline = std::move(old->pipeline);
    bound.render_pass = render_pass;
    bound.samples = old->samples;
    log(Level::debug, Tag::nod, bound, "keeps its pipeline");
  } else if (render_pass || !is_draw(*bound.node)) {
    make_pipeline(bound, render_pass);
  }
}

// A draw's one color goes into the view's window, unless a connection takes it to a
// Texture: then into an image, in the format the image word gives that port, of the node
// it is a port of, the fragment node of a draw split over two. Null for a format there
// is not, which check_images names, and for a window the view draws nowhere, which makes
// the draw no pipeline and no pass.
VkRenderPass Schedule::target_of(Bound &bound) const {
  Bound &colors = bound.fragment ? *bound.fragment : bound;
  const std::vector<Varying> &written = colors.stage(fragment_stage).outputs();
  if (written.size() != 1)
    fail("its .frag writes {} colors, but a draw writes one", written.size());
  colors.output = written.front().name;
  if (!connection_of(colors.node->name, colors.output)) {
    if (!_window && _into != Into::none)
      fail("it draws {} into the window, but none is "
           "open; a connection to a Texture draws it "
           "into an image",
           colors.output);
    return _window;
  }
  const std::vector<ImagePort> &words = colors.node->images;
  const auto word = std::ranges::find(words, colors.output, &ImagePort::port);
  colors.drawn = pixel_format(word == words.end() ? default_format : word->format);
  if (!colors.drawn)
    return VK_NULL_HANDLE;
  if (!_wiring.resources.samples(colors.drawn->format, Fill::draw))
    fail("{}: this GPU cannot draw into {} images", colors.output, colors.drawn->name);
  return _wiring.pipelines.render_pass(colors.drawn->format, depth_of(bound));
}

// A draw's depth keeps past its render pass only while a connection takes its port to a
// later pass.
Depth Schedule::depth_of(const Bound &bound) const {
  const Bound *const holder = depth_holder(bound);
  if (!holder)
    return Depth::none;
  return connection_of(holder->node->name, depth_field(*holder).name) ? Depth::kept
                                                                      : Depth::dropped;
}

// A draw into the view's window takes the samples every window does; one into an image
// a connection takes, one sample a pixel, as its readers sample it.
VkSampleCountFlagBits Schedule::samples_of(VkRenderPass render_pass) const {
  return render_pass && render_pass == _window ? _wiring.samples : VK_SAMPLE_COUNT_1_BIT;
}

// A draw's pipeline fits the render pass it records in.
void Schedule::make_pipeline(Bound &bound, VkRenderPass render_pass) const {
  std::string from = joined(bound.shaders_named, " and ");
  if (!is_draw(*bound.node)) {
    if (declares_depth(bound))
      throw std::runtime_error(
          "its pass block declares a depth, which only a draw tests: a dispatch "
          "samples a draw's depth through a Texture");
    bound.pipeline.emplace(_wiring.pipelines, bound.shaders.front());
  } else {
    const Bound &colors = bound.fragment ? *bound.fragment : bound;
    std::vector<ShaderStage> shaders;
    for (const DrawStage &stage : draw_stages)
      if (const Bound &holder = stage.extension == fragment_stage ? colors : bound;
          holds_stage(*holder.node, stage.extension))
        shaders.push_back(
            {.stage = stage.stage, .shader = &holder.stage(stage.extension)});
    bound.samples = samples_of(render_pass);
    bound.pipeline.emplace(_wiring.pipelines, shaders, render_pass, bound.samples);
    if (bound.fragment)
      from +=
          std::format(" and {}'s {}", colors.node->name, colors.shaders_named.front());
  }
  bound.render_pass = render_pass;
  log(Level::info, Tag::nod, bound, "pipeline from " + from);
  if (!bound.fields.empty())
    log(Level::debug, Tag::nod, bound, pass_block(bound.fields, bound.block_size));
}

// One buffer per written port, shared through its connection, which its writer makes, in
// the memory and with the room the writer needs, whatever a reader that changes it in
// place declares. A buffer the CPU writes or reads back lives where the CPU can map it.
void Schedule::make_buffers(Schedule *replaced) {
  std::set<std::string, std::less<>> read_back;
  for (const Bound &bound : _bound)
    for (const std::string &port : bound.readbacks)
      read_back.insert(buffer_name(bound.node->name, port));
  for (Bound &bound : _bound)
    for (const Field &field : bound.fields) {
      const Bound::Written *const upload = bound.upload(field.name);
      if (!field.buffer() || (!writes(field.access) && !upload))
        continue;
      if (const Connection *const from = connection_of(bound.node->name, field.name);
          from && (from->from.node != bound.node->name || from->from.port != field.name))
        continue;
      const std::string name = buffer_name(bound.node->name, field.name);
      const Memory memory = upload                     ? Memory::upload
                            : read_back.contains(name) ? Memory::readback
                                                       : Memory::device;
      const std::uint32_t elements =
          std::max(invocations_of(bound), upload ? upload->count : 0);
      make_buffer(bound, field.name, name, elements, field.stride, memory, replaced);
    }
  // C++ fills these for a connection to take to another node's shader, with the room it
  // asked for, as no shader of its node holds them.
  for (Bound &bound : _bound)
    for (const Bound::Written &written : bound.uploads)
      if (!bound.field(written.port) && written.count != 0)
        make_buffer(bound,
                    written.port,
                    buffer_name(bound.node->name, written.port),
                    written.count,
                    written.stride,
                    Memory::upload,
                    replaced);
  const auto buffers_of = [&](const Bound &bound, const std::vector<std::string> &ports) {
    std::vector<const Buffer *> buffers;
    for (const std::string &port : ports) {
      const auto found = _buffers.find(buffer_name(bound.node->name, port));
      buffers.push_back(found == _buffers.end() ? nullptr : &found->second);
    }
    return buffers;
  };
  for (Bound &bound : _bound) {
    bound.readback_buffers = buffers_of(bound, bound.readbacks);
    for (Bound::Written &upload : bound.uploads) {
      const std::string name = buffer_name(bound.node->name, upload.port);
      const auto found = _buffers.find(name);
      upload.buffer = found == _buffers.end() ? nullptr : &found->second;
      upload.used = &_used[name];
    }
  }
}

// The node that writes the buffer speaks for it, at that node's log level (V09). One left
// out leaves its buffer as it was, whatever size a mistake in its words gives, so its
// readers read on and the line that mends it finds what the node had made. One the
// GPU cannot hold, as a count past what it has free makes, is the writer's error, before
// any memory is taken, so the node drops out and the run goes on (A02, A03).
void Schedule::make_buffer(Bound &writer,
                           std::string_view port,
                           const std::string &name,
                           std::uint32_t elements,
                           std::uint32_t stride,
                           Memory memory,
                           Schedule *replaced) {
  if (_buffers.contains(name))
    return;
  const VkDeviceSize size = VkDeviceSize{elements} * stride;
  _used[name] = elements; // until C++ writes fewer
  if (const auto had =
          replaced ? name_before(*replaced, writer.node->name, port) : std::nullopt) {
    auto kept = replaced->_buffers.extract(*had);
    if (kept && kept.mapped().memory() == memory &&
        (kept.mapped().size() == size || !writer.errors.empty())) {
      // Edits rebuild with no frame between, so one no frame has zeroed yet stays fresh.
      if (std::ranges::find(replaced->_fresh, &kept.mapped()) != replaced->_fresh.end())
        _fresh.push_back(&kept.mapped());
      kept.key() = name;
      _buffers.insert(std::move(kept));
      if (const auto used = replaced->_used.find(*had); used != replaced->_used.end())
        _used[name] = used->second;
      log(Level::debug, Tag::mem, writer, "keeps " + name + " and what it holds");
      return;
    }
  }
  // A transfer's source too, as a DrawCount is copied into a draw's indirect command.
  std::optional<Buffer> made;
  try {
    made.emplace(_wiring.resources.buffer(size,
                                          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                              VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
                                              VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                          memory));
  } catch (const std::runtime_error &failure) {
    writer.errors.push_back(
        std::format("{} of {} elements: {}", name, elements, failure.what()));
    _used.erase(name);
    return;
  }
  // The operator writes an upload buffer before the frame whose clears would zero it,
  // so the CPU zeroes it instead (C01).
  if (memory == Memory::upload) {
    std::ranges::fill(made->bytes(), std::byte{});
    made->flush();
  }
  const auto placed = _buffers.emplace(name, std::move(*made)).first;
  if (memory != Memory::upload)
    _fresh.push_back(&placed->second);
  const std::string_view where = memory_words[static_cast<std::size_t>(memory)];
  log(Level::info, Tag::mem, writer, std::format("{} of {} bytes {}", name, size, where));
}

// Params and buffer addresses are written once; the operator writes its values each
// frame. A kept block starts zeroed like a new one, so what a pass reads never depends
// on what its block held before (C01).
void Schedule::make_blocks() {
  for (Bound &bound : _bound) {
    if (!bound.errors.empty() || bound.block_size == 0) {
      bound.block.reset();
      continue;
    }
    if (!bound.block)
      bound.block.emplace(_wiring.pipelines, bound.block_size);
    std::ranges::fill(bound.block->bytes(), std::byte{});
    std::byte *const bytes = bound.block->bytes().data();
    for (const Field &field : bound.fields) {
      if (field.buffer()) {
        // Gone only where the GPU could not hold it, as its writer says.
        const auto made = _buffers.find(buffer_name(bound.node->name, field.name));
        if (made == _buffers.end()) {
          bound.errors.push_back(
              std::format("{} has no buffer, which the GPU could not hold for its writer",
                          field.name));
          break;
        }
        const VkDeviceAddress address = made->second.address();
        std::memcpy(bytes + field.offset, &address, sizeof address);
      } else if (const Param *const param = bound.param(field.name)) {
        write_value(param->value, field.type, bytes + field.offset);
      } else if (&field == told_count(bound)) {
        std::memcpy(
            bytes + field.offset, &bound.invocations, sizeof bound.invocations);
      }
      // A value a connection ends at keeps its param's until a dispatch of the engine's
      // copies it in, before the node's pass, which takes as many bytes of the writer's
      // buffer as the value holds.
      if (const Connection *const driven = driven_by(bound, field)) {
        if (std::string wrong = short_of(*driven, field); !wrong.empty())
          bound.errors.push_back(std::move(wrong));
        if (!bound.errors.empty() || !carries(bound))
          break;
      }
    }
    if (!bound.errors.empty())
      bound.block.reset();
    else
      bound.block->flush();
  }
  for (const Picture &picture : _images)
    point_readers(picture.name, picture.sampled.slot());
}

// A node that uploads once keeps what it filled through a rebuild, as long as it still
// fills it, in the same format.
void Schedule::keep_images(Schedule &replaced) {
  for (const Bound &bound : _bound)
    for (const Bound::Filled &filled : bound.textures) {
      const auto kept = std::ranges::find(replaced._images, filled.name, &Picture::name);
      if (kept == replaced._images.end() || !filled.format ||
          kept->sampled.image().format() != filled.format->format)
        continue;
      _images.push_back(std::move(*kept));
      replaced._images.erase(kept);
    }
}

// The images of the schedule replaced that its dispatches stored into, by name, as the
// dispatches that stay store into them still.
void Schedule::keep_stored(Schedule &replaced) {
  for (Stored &stored : _stored) {
    const auto kept = std::ranges::find(replaced._stored, stored.name, &Stored::name);
    if (kept == replaced._stored.end() || !kept->image)
      continue;
    stored.image = std::move(kept->image);
    kept->image.reset();
    point_readers(stored.name, stored.image->slot());
  }
}

// The images of the schedule replaced that draws render into, by name, while what the
// draws render through stays as it was: a line that changes something else frees and
// takes none, which costs a card some milliseconds for a hosted view's window (C03). One
// of another size goes as the next frame sizes it.
void Schedule::keep_rendered(Schedule &replaced) {
  for (const std::unique_ptr<Rendered> &rendered : _rendered) {
    const auto kept =
        std::ranges::find(replaced._rendered, rendered->name, &Rendered::name);
    if (kept == replaced._rendered.end() || !(*kept)->drawn ||
        !rendered->writer != !(*kept)->writer || rendered->format != (*kept)->format ||
        rendered->render_pass != (*kept)->render_pass ||
        rendered->samples != (*kept)->samples || rendered->depth != (*kept)->depth)
      continue;
    rendered->drawn = std::exchange((*kept)->drawn, std::nullopt);
    rendered->offscreen = std::exchange((*kept)->offscreen, {});
    point_readers(rendered->name, rendered->drawn->sampled().slot());
    if (!rendered->depth_name.empty())
      point_readers(rendered->depth_name, rendered->drawn->depth()->slot());
    if (rendered->writer)
      log(Level::debug, Tag::mem, *rendered->writer, "keeps the image " + rendered->name);
    else
      _wiring.log.write(
          Level::debug, Tag::mem, std::format("keeps {}'s image", rendered->name));
  }
}

// Each block whose Texture samples the image holds its slot, and so does the Image of
// the dispatch storing into it; any other stays 0, unbound, until its image is there.
void Schedule::point_readers(const std::string &name, std::uint32_t slot) {
  for (Bound &bound : _bound)
    for (const Field &field : bound.fields)
      if (bound.block && (field.texture() || field.image()) &&
          image_name(bound.node->name, field.name) == name) {
        std::memcpy(bound.block->bytes().data() + field.offset, &slot, sizeof slot);
        bound.block->flush();
      }
}

// The copy runs before the frame's passes, from a buffer that lasts until the frame
// ends.
// Levels past the first are made in memory the CPU reads fast, not in the staging
// buffer, which the CPU may only write fast.
void Schedule::upload(const Bound &writer,
                      std::uint32_t texture,
                      std::span<const std::byte> pixels,
                      VkExtent2D extent,
                      std::uint32_t mip_levels) {
  const Bound::Filled &filled = writer.textures.at(texture);
  const PixelFormat &format = *filled.format;
  const std::size_t count = pixels.size() / format.bytes;
  if (extent.width == 0 || extent.height == 0 ||
      count != std::size_t{extent.width} * extent.height)
    fail("the operator uploads {} pixels to {}, which is {} by {}",
         count,
         filled.port,
         extent.width,
         extent.height);
  const std::uint32_t levels = levels_of(filled, extent, mip_levels);
  std::vector<std::byte> chain(mip_level_offset(extent, format.bytes, levels));
  // The image's pixels only: bytes past them, short of a whole pixel, would land past
  // the chain of one level.
  std::ranges::copy(pixels.first(count * format.bytes), chain.begin());
  make_mip_levels(chain, extent, format.format, levels);
  Buffer staged = _wiring.resources.buffer(
      chain.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, Memory::upload);
  std::ranges::copy(chain, staged.bytes().begin());
  staged.flush();
  // Once what it copies is there, as a new image with no copy to come holds what the
  // memory did (C01).
  const Image &image = image_for(writer, filled.name, extent, format, levels);
  _copies.push_back({.from = staged.handle(),
                     .to = image.handle(),
                     .extent = extent,
                     .mip_levels = levels,
                     .pixel_bytes = format.bytes});
  _staged.push_back(std::move(staged));
}

// The image of that size and format: a new one when the old has another, whose slot
// its readers take, and no copy into the old one runs.
const Image &Schedule::image_for(const Bound &writer,
                                 const std::string &name,
                                 VkExtent2D extent,
                                 const PixelFormat &format,
                                 std::uint32_t mip_levels) {
  const auto picture = std::ranges::find(_images, name, &Picture::name);
  if (picture != _images.end()) {
    const Image &image = picture->sampled.image();
    if (image.extent().width == extent.width && image.extent().height == extent.height &&
        image.format() == format.format && image.mip_levels() == mip_levels)
      return image;
  }
  // Made before the old one goes, so an image refused leaves the old one and the slot its
  // readers hold as they were, never a slot freed under them.
  Sampled sampled(_wiring.pipelines,
                  _wiring.resources.image(extent, format.format, Fill::copy, mip_levels));
  if (picture != _images.end()) {
    const VkImage old = picture->sampled.image().handle();
    std::erase_if(_copies, [&](const Copy &copy) { return copy.to == old; });
    _images.erase(picture);
  }
  const Picture &made = _images.emplace_back(name, std::move(sampled));
  point_readers(name, made.sampled.slot());
  log(Level::info,
      Tag::mem,
      writer,
      std::format("{}: {} by {} pixels of {}{}",
                  name,
                  extent.width,
                  extent.height,
                  format.name,
                  mip_levels == 1 ? "" : std::format(", {} mip levels", mip_levels)));
  return made.sampled.image();
}

// An image for each draw whose color a connection takes to a Texture, for each Image a
// dispatch stores into, and for each view this one hosts whose window a connection
// takes, made as the first frame gives it a size. A view's window is there while its
// connection is, so the hosted view's draws, whose pipelines fit it, always have it to
// draw into.
void Schedule::make_targets() {
  for (const Bound &bound : _bound) {
    if (!bound.errors.empty() || !bound.pipeline)
      continue;
    const Bound &colors = bound.fragment ? *bound.fragment : bound;
    const Param *const drawn_size = colors.param(colors.output);
    if (colors.drawn)
      _rendered.push_back(std::make_unique<Rendered>(Rendered{
          .name = std::format("{}.{}", colors.node->name, colors.output),
          .format = colors.drawn,
          .render_pass = bound.render_pass,
          .depth = depth_of(bound),
          .depth_name = depth_of(bound) == Depth::kept
                            ? image_name(depth_holder(bound)->node->name,
                                         depth_field(*depth_holder(bound)).name)
                            : "",
          .writer = &bound,
          .size = drawn_size ? stored_size(drawn_size->value).value_or(VkExtent2D{})
                             : VkExtent2D{}}));
    for (const Field &field : bound.fields)
      if (field.image()) {
        const Param *const sized = bound.param(field.name);
        _stored.push_back({.name = std::format("{}.{}", bound.node->name, field.name),
                           .writer = &bound,
                           .format = port_format(*bound.node, field.name, stored_format),
                           .size = sized
                                       ? stored_size(sized->value).value_or(VkExtent2D{})
                                       : VkExtent2D{}});
      }
  }
  const PixelFormat *const window = pixel_format(window_format);
  for (const Connection &connection : _view.connections)
    if (connection.from.view())
      _rendered.push_back(std::make_unique<Rendered>(
          Rendered{.name = connection.from.text(),
                   .format = window,
                   .render_pass = _wiring.pipelines.render_pass(
                       window->format, Depth::dropped, _wiring.samples),
                   .samples = _wiring.samples,
                   .depth = Depth::dropped}));
}

// An image the GPU gives no room for is its writer's error, or the view's it is the
// window of, said once for the size. Its passes go on with none, as while there is no
// size, so the run does too, and another size is tried as it comes (RVK02).
void Schedule::refuse(const Bound *writer,
                      std::string_view image,
                      VkExtent2D size,
                      std::string_view why) const {
  const std::string text =
      std::format("{} of {} by {} pixels: {}", image, size.width, size.height, why);
  if (writer)
    log(Level::error, Tag::mem, *writer, text);
  else
    _wiring.log.write(Level::error, Tag::mem, text);
}

// To the frame's size, or a draw's to the size its param gives it, before any pass runs:
// an image of another size goes, and its readers sample nothing until the new one is
// drawn. With no size there is none, so its draws record nothing: no room, no work.
void Schedule::size_targets(VkExtent2D size) {
  for (const std::unique_ptr<Rendered> &rendered : _rendered) {
    const VkExtent2D wanted = rendered->size.width != 0 ? rendered->size : size;
    const bool some = wanted.width != 0 && wanted.height != 0;
    if (same(rendered->offscreen.extent, wanted) ||
        (some && same(rendered->refused, wanted)))
      continue;
    rendered->offscreen = {};
    rendered->drawn.reset();
    const PixelFormat &format = *rendered->format;
    if (some)
      try {
        const Drawn &drawn = rendered->drawn.emplace(
            _wiring.pipelines,
            _wiring.resources.image(wanted, format.format, Fill::draw),
            rendered->depth,
            rendered->samples);
        rendered->offscreen = {.render_pass = rendered->render_pass,
                               .framebuffer = drawn.framebuffer(),
                               .extent = wanted,
                               .depth = rendered->depth != Depth::none};
        const std::string pixels = std::format(
            "{} by {} pixels of {}", wanted.width, wanted.height, format.name);
        if (rendered->writer)
          log(Level::info,
              Tag::mem,
              *rendered->writer,
              std::format("{}: {}, which it draws", rendered->name, pixels));
        else
          _wiring.log.write(
              Level::info,
              Tag::mem,
              std::format("{} draws its window into {}", rendered->name, pixels));
      } catch (const std::runtime_error &failure) {
        rendered->refused = wanted;
        refuse(rendered->writer, rendered->name, wanted, failure.what());
      }
    const auto instead = _instead.find(rendered->name);
    point_readers(rendered->name,
                  instead != _instead.end() ? instead->second
                  : rendered->drawn         ? rendered->drawn->sampled().slot()
                                            : 0);
    if (!rendered->depth_name.empty())
      point_readers(rendered->depth_name,
                    rendered->drawn ? rendered->drawn->depth()->slot() : 0);
  }
  for (Stored &stored : _stored)
    size_stored(stored, size);
}

// A new image is zeroed before the passes of the frame that first runs it, so what a
// dispatch leaves unstored samples as nothing at all, the same on every run (C01).
void Schedule::size_stored(Stored &stored, VkExtent2D frame) {
  if (!stored.format)
    return;
  const VkExtent2D size = stored.size.width != 0 ? stored.size : frame;
  if (stored.image && stored.image->image().extent().width == size.width &&
      stored.image->image().extent().height == size.height &&
      stored.image->image().format() == stored.format->format)
    return;
  const bool some = size.width != 0 && size.height != 0;
  if (some && same(stored.refused, size))
    return;
  if (stored.image) {
    const VkImage old = stored.image->image().handle();
    std::erase_if(_copies, [&](const Copy &copy) { return copy.to == old; });
    stored.image.reset();
  }
  const PixelFormat &format = *stored.format;
  if (some)
    try {
      const Sampled &made = stored.image.emplace(
          _wiring.pipelines, _wiring.resources.image(size, format.format, Fill::store));
      _copies.push_back({.to = made.image().handle(), .extent = size});
      log(Level::info,
          Tag::mem,
          *stored.writer,
          std::format("{}: {} by {} pixels of {}, which it stores into",
                      stored.name,
                      size.width,
                      size.height,
                      format.name));
    } catch (const std::runtime_error &failure) {
      stored.refused = size;
      refuse(stored.writer, stored.name, size, failure.what());
    }
  point_readers(stored.name, stored.image ? stored.image->slot() : 0);
}

void Schedule::make_passes() {
  for (Bound &bound : _bound) {
    if (!bound.errors.empty() || !bound.pipeline)
      continue;
    const bool draw = is_draw(*bound.node);
    // Only C++ asks for runs, so a dispatch with none keeps its one.
    bound.runs =
        !draw && bound.op ? _runs.emplace_back(std::make_unique<Runs>()).get() : nullptr;
    Pass pass{.bind_point =
                  draw ? VK_PIPELINE_BIND_POINT_GRAPHICS : VK_PIPELINE_BIND_POINT_COMPUTE,
              .pipeline = bound.pipeline->handle(),
              .block = bound.block ? bound.block->set() : VK_NULL_HANDLE,
              .groups =
                  draw ? 0
                       : workgroups_of(bound, bound.invocations),
              .runs = bound.runs,
              .vertex_count = draw ? bound.node->vertex_count : 0,
              .instance_count = instance_number(*bound.node).value_or(0),
              .stores = std::ranges::any_of(bound.fields, &Field::image)};
    if (draw && !instance_number(*bound.node)) {
      const std::string counted =
          buffer_name(bound.node->name, bound.node->instance_count);
      if (bound.field(bound.node->instance_count)->type == draw_count_type) {
        pass.count = _buffers.at(counted).handle();
        pass.indirect = indirect_for(bound).handle();
      } else {
        pass.instances = &_used.at(counted);
      }
    }
    for (const std::unique_ptr<Rendered> &rendered : _rendered)
      if (rendered->writer == &bound)
        pass.offscreen = &rendered->offscreen;
    for (const Field &field : bound.fields) {
      // A dispatch writes the value into this pass's block first, so the pass waits for
      // it as for any buffer it reads (V10).
      if (const Connection *const driven = driven_by(bound, field)) {
        carry(*driven, bound, field);
        if (std::ranges::find(pass.reads, bound.block->buffer()) == pass.reads.end())
          pass.reads.push_back(bound.block->buffer());
      }
      if (!field.buffer())
        continue;
      const VkBuffer buffer =
          _buffers.at(buffer_name(bound.node->name, field.name)).handle();
      if (reads(field.access))
        pass.reads.push_back(buffer);
      if (writes(field.access))
        pass.writes.push_back(buffer);
      // Zeroed before each frame's passes whoever counts by it, or none does: left to
      // the draw that reads it, a count nothing draws by grew frame after frame, and a
      // dispatch that places its elements by it wrote past its buffer (VK03, A02).
      if (writes(field.access) && field.type == draw_count_type)
        _counts.push_back(buffer);
    }
    _passes.push_back(std::move(pass));
    _passed.push_back(static_cast<std::size_t>(&bound - _bound.data()));
  }
}

// A draw's own command for vkCmdDrawIndirect: its vertex count, written once, and the
// instance count each frame copies in from the GPU.
const Buffer &Schedule::indirect_for(const Bound &bound) {
  if (const auto made = _indirect.find(bound.node->name); made != _indirect.end())
    return made->second;
  Buffer command = _wiring.resources.buffer(sizeof(VkDrawIndirectCommand),
                                            VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
                                                VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                            Memory::upload);
  const VkDrawIndirectCommand first{.vertexCount = bound.node->vertex_count};
  std::memcpy(command.bytes().data(), &first, sizeof first);
  command.flush();
  return _indirect.emplace(bound.node->name, std::move(command)).first->second;
}

// A node keeps what it cost through a rebuild, as an edit changes nothing it does, so
// its smoothed times go on from where they were, and its barriers while the same nodes
// run in the same order, so a view at rest tells them; and says why it is left out, as
// its errors are all made by now, and whether it only waits, as the log says them below,
// or with none its first warning. Its own log level holds for its box as for the log
// (V09): a node at log = error shows no warning, as a stage that draws nothing on
// purpose; an error shows at every level.
void Schedule::cost_from(const Schedule *replaced) {
  _costs.reserve(_bound.size());
  for (const Bound &bound : _bound) {
    const bool warns = bound.errors.empty() && !bound.warnings.empty() && !bound.quiet;
    _costs.push_back({.node = bound.node->name,
                      .problem = !bound.errors.empty()
                                     ? std::string_view(bound.errors.front())
                                 : warns ? std::string_view(bound.warnings.front())
                                         : std::string_view(),
                      .waits = !bound.errors.empty() && bound.only_waits(),
                      .warns = warns,
                      .rests = _resting});
  }
  for (const std::size_t at : _passed)
    _costs[at].runs = true;
  if (!replaced)
    return;
  const bool same =
      std::ranges::equal(_costs, replaced->_costs, {}, &Cost::node, &Cost::node);
  for (Cost &cost : _costs) {
    const auto old = std::ranges::find(replaced->_costs, cost.node, &Cost::node);
    if (old == replaced->_costs.end())
      continue;
    cost.cpu = old->cpu;
    cost.cpu_last = old->cpu_last;
    cost.cooks = old->cooks;
    cost.gpu = old->gpu;
    cost.gpu_last = old->gpu_last;
    cost.timed = old->timed && cost.runs;
    cost.barriers = same && cost.runs ? old->barriers : 0;
  }
}

bool Schedule::ok() const {
  return std::ranges::all_of(_bound,
                             [](const Bound &bound) { return bound.errors.empty(); });
}

std::vector<VkBuffer> Schedule::take_clears() {
  // Each once, as a count no frame has zeroed yet is in both: nothing parts one fill of
  // a buffer from the next (RVK00).
  std::vector<VkBuffer> clears(_counts);
  for (const Buffer *const buffer : _fresh)
    if (std::ranges::find(_counts, buffer->handle()) == _counts.end())
      clears.push_back(buffer->handle());
  _fresh.clear();
  return clears;
}

// Between frames or during one, before the passes run, so no pass samples the image.
void Schedule::clear_image(std::string_view node, std::string_view port) {
  const Connection *const connection = connection_of(node, port);
  const Endpoint writer =
      connection ? connection->from : Endpoint{std::string(node), std::string(port)};
  const Bound *const filler = find(writer.node);
  if (!filler || !filler->fills(writer.port))
    fail("{}.{} is no image a node's C++ fills", node, port);
  const std::string name = std::format("{}.{}", writer.node, writer.port);
  const auto picture = std::ranges::find(_images, name, &Picture::name);
  if (picture == _images.end())
    return;
  const VkImage image = picture->sampled.image().handle();
  std::erase_if(_copies, [&](const Copy &copy) { return copy.to == image; });
  _images.erase(picture);
  point_readers(name, 0);
}

// The frame before has ended, so the buffers its copies read go.
std::vector<Copy> Schedule::take_copies() {
  _in_flight = std::exchange(_staged, {});
  return std::exchange(_copies, {});
}

// A view at rest gives a frame no pass, so its costs stay as its last frame left them:
// where its passes stood among a frame's, other views' stand now.
void Schedule::rest(bool rests) {
  _resting = rests;
  for (Cost &cost : _costs)
    cost.rests = rests;
  if (rests)
    _landed.clear();
}

bool Schedule::resting() const {
  return _resting;
}

void Schedule::work(std::vector<Pass> &passes) {
  _landed.assign(_passes.size(), no_pass);
  for (std::size_t at = 0; at < _passes.size() && !_resting; ++at)
    if ((_pulled.empty() || _pulled[_passed[at]]) &&
        (_passes[at].bind_point != VK_PIPELINE_BIND_POINT_GRAPHICS ||
         _passes[at].offscreen)) {
      _landed[at] = passes.size();
      passes.push_back(_passes[at]);
    }
  // Its nodes drawn alone after them, as they read what that work writes.
  for (const std::unique_ptr<Lone> &lone : _lones)
    if (!_resting && lone->pass.pipeline && lone->offscreen.framebuffer) {
      passes.push_back(lone->pass);
      lone->gathered = true;
    }
}

bool Schedule::draws(std::vector<Pass> &passes, const Offscreen *into) {
  if (_landed.size() != _passes.size())
    _landed.assign(_passes.size(), no_pass);
  const std::size_t before = passes.size();
  for (std::size_t at = 0; at < _passes.size() && !_resting; ++at)
    if ((_pulled.empty() || _pulled[_passed[at]]) &&
        _passes[at].bind_point == VK_PIPELINE_BIND_POINT_GRAPHICS &&
        !_passes[at].offscreen) {
      _landed[at] = passes.size();
      passes.push_back(_passes[at]);
      passes.back().offscreen = into;
    }
  return passes.size() != before;
}

void Schedule::clears(std::vector<Pass> &passes, const Offscreen *into) {
  passes.push_back({.bind_point = VK_PIPELINE_BIND_POINT_GRAPHICS,
                    .instance_count = 0,
                    .offscreen = into});
}

std::span<const Cost> Schedule::costs() const {
  return _costs;
}

std::span<const NodePort> Schedule::ports() const {
  return _ports;
}

// A pass that ran with no time, as a draw given nothing records none, is untimed, so it
// does not show the time it took last as its time now.
void Schedule::time(std::span<const float> took,
                    std::span<const std::uint32_t> barriers) {
  // The dispatches that carry a node's values come before its pass, under its place, and
  // what they took and waited for counts with it, as its connections cost it.
  float carried = 0.0f;
  std::uint32_t waited = 0;
  for (std::size_t at = 0; at < _landed.size(); ++at) {
    const std::size_t landed = _landed[at];
    if (at + 1 < _passed.size() && _passed[at + 1] == _passed[at]) {
      waited += landed < barriers.size() ? barriers[landed] : 0;
      carried += landed < took.size() && !std::isnan(took[landed]) ? took[landed] : 0.0f;
      continue;
    }
    Cost &cost = _costs[_passed[at]];
    cost.barriers =
        (landed < barriers.size() ? barriers[landed] : 0) + std::exchange(waited, 0);
    const float before = std::exchange(carried, 0.0f);
    if (landed >= took.size())
      continue;
    if (std::isnan(took[landed]))
      cost.timed = false;
    else
      smooth(cost.gpu, cost.gpu_last, cost.timed, took[landed] + before);
  }
}

const Offscreen *Schedule::window_of(std::string_view view) const {
  const std::string name = Endpoint{std::string(view), {}}.text();
  for (const std::unique_ptr<Rendered> &rendered : _rendered)
    if (!rendered->writer && rendered->name == name)
      return &rendered->offscreen;
  return nullptr;
}

// The nodes the image's writer needs, and the nodes they need, as far back as the
// connections go: a draw split in two counts both its nodes, and a node already counted
// stops the walk, as a feedback loop would go round.
bool Schedule::pull(std::string_view image) {
  if (image == _pulled_for)
    return false;
  _pulled_for.assign(image);
  _pulled.clear();
  for (Cost &cost : _costs)
    cost.left_out = false;
  if (image.empty())
    return true;
  _pulled.assign(_bound.size(), false);
  std::vector<std::string_view> wanted{port_node(image)};
  while (!wanted.empty()) {
    const std::string_view node = wanted.back();
    wanted.pop_back();
    for (std::size_t at = 0; at < _bound.size(); ++at) {
      const Bound &bound = _bound[at];
      const bool colors = bound.fragment && bound.fragment->node->name == node;
      if (_pulled[at] || (bound.node->name != node && !colors))
        continue;
      _pulled[at] = true;
      if (bound.fragment)
        wanted.push_back(bound.fragment->node->name);
      for (const Connection &connection : _view.connections)
        if (!connection.from.view() &&
            std::ranges::any_of(connection.to, [&](const Endpoint &to) {
              return to.node == bound.node->name;
            }))
          wanted.push_back(connection.from.node);
    }
  }
  for (std::size_t at = 0; at < _costs.size(); ++at)
    _costs[at].left_out = !_pulled[at];
  return true;
}

std::size_t Schedule::running() const {
  return _pulled.empty() ? _bound.size()
                         : static_cast<std::size_t>(std::ranges::count(_pulled, true));
}

std::optional<std::uint32_t> Schedule::image_slot(std::string_view image) const {
  for (const std::unique_ptr<Rendered> &rendered : _rendered)
    if (rendered->writer && rendered->name == image)
      return rendered->drawn ? rendered->drawn->sampled().slot() : 0;
  for (const Stored &stored : _stored)
    if (stored.name == image)
      return stored.image ? stored.image->slot() : 0;
  for (const Picture &picture : _images)
    if (picture.name == image)
      return picture.sampled.slot();
  for (const Bound &bound : _bound)
    if (std::ranges::any_of(bound.textures, [&](const Bound::Filled &filled) {
          return filled.name == image;
        }))
      return 0;
  return std::nullopt;
}

std::vector<std::string> Schedule::images() const {
  std::vector<std::string> names;
  for (const std::unique_ptr<Rendered> &rendered : _rendered)
    if (rendered->writer)
      names.push_back(rendered->name);
  for (const Stored &stored : _stored)
    names.push_back(stored.name);
  for (const Bound &bound : _bound)
    for (const Bound::Filled &filled : bound.textures)
      names.push_back(filled.name);
  return names;
}

void Schedule::show_instead(const std::string &window,
                            std::optional<std::uint32_t> slot) {
  if (slot)
    _instead.insert_or_assign(window, *slot);
  else
    _instead.erase(window);
  for (const std::unique_ptr<Rendered> &rendered : _rendered)
    if (!rendered->writer && rendered->name == window)
      point_readers(window,
                    slot              ? *slot
                    : rendered->drawn ? rendered->drawn->sampled().slot()
                                      : 0);
}

Alone Schedule::alone(std::string_view from,
                      std::string_view by,
                      std::string_view node,
                      VkExtent2D size,
                      std::string_view lender) {
  const auto found = std::ranges::find_if(_lones, [&](const std::unique_ptr<Lone> &lone) {
    return lone->from == from && lone->by == by && lone->node == node;
  });
  if (found == _lones.end()) {
    Lone &lone = *_lones.emplace_back(std::make_unique<Lone>());
    lone.from = from;
    lone.by = by;
    lone.node = node;
    lone.lender = lender;
    lone.size = size;
    return {};
  }
  Lone &lone = **found;
  lone.asked = true;
  if (lone.size.width != size.width || lone.size.height != size.height ||
      lone.lender != lender) {
    lone.size = size;
    lone.lender = lender;
    lone.stale = true;
  }
  if (!lone.refused.empty())
    return {.refused = lone.refused};
  if (!lone.gathered || !lone.drawn)
    return {};
  return {.image = lone.drawn->sampled().slot()};
}

bool Schedule::ready_alone(std::span<Schedule *const> schedules) {
  const std::size_t before = _lones.size();
  std::erase_if(_lones, [](const std::unique_ptr<Lone> &lone) { return !lone->asked; });
  bool changed = _lones.size() != before;
  for (const std::unique_ptr<Lone> &lone : _lones) {
    lone->asked = false;
    if (!std::exchange(lone->stale, false))
      continue;
    const auto asker = std::ranges::find_if(schedules, [&](const Schedule *each) {
      return each && each->_name == lone->from;
    });
    changed = make_alone(*lone, asker == schedules.end() ? nullptr : *asker) || changed;
  }
  return changed;
}

void Schedule::stale_alone() {
  for (const std::unique_ptr<Lone> &lone : _lones)
    lone->stale = true;
}

// Its pipeline and image as its stages and size are now, and its draw as its node is
// bound, or why it cannot draw (A02), said once at info, as the box shows it. A refusal
// keeps what was made, which a draw made again fits or remakes. Whether what the passes
// hold of it changed.
bool Schedule::make_alone(Lone &lone, const Schedule *asker) {
  const VkPipeline was = lone.pass.pipeline;
  const VkFramebuffer framed = lone.offscreen.framebuffer;
  const bool refused = !lone.refused.empty();
  try {
    const auto [vertices, colors] = alone_stages(lone, asker);
    fit_alone(lone, *vertices, *colors);
    lone.pass = alone_pass(lone, *vertices);
    lone.refused.clear();
  } catch (const std::exception &failure) {
    if (lone.refused != failure.what()) {
      const std::string text =
          std::format("drawn alone for {}: {}", lone.by, failure.what());
      if (const Bound *const bound = find(lone.node))
        log(Level::info, Tag::nod, *bound, text);
      else
        _wiring.log.write(Level::info, Tag::nod, std::format("{} {}", lone.node, text));
    }
    lone.refused = failure.what();
    lone.pass = {};
    lone.gathered = false;
  }
  return lone.pass.pipeline != was || lone.offscreen.framebuffer != framed ||
         lone.refused.empty() == refused;
}

// The node's lone stage and the one a node of the view asking lends it, the vertex stage
// first; throws naming why the node cannot draw alone (A02).
std::pair<const Bound *, const Bound *> Schedule::alone_stages(const Lone &lone,
                                                               const Schedule *asker) {
  const Bound *const bound = find(lone.node);
  if (!bound)
    fail("{} is no node of the view", lone.node);
  if (!bound->errors.empty())
    fail("it is left out: {}", bound->errors.front());
  const bool vertex = is_vertex(*bound->node);
  if (!vertex && !is_fragment(*bound->node))
    fail("its folder holds no lone .vert or .frag, which a box draws alone");
  const std::string_view lacks = vertex ? fragment_stage : vertex_stage;
  if (lone.lender.empty())
    fail("no node is named to lend it a {}, as the stand-ins part does", lacks);
  if (!asker)
    fail("{}, the view asking, is not built", lone.from);
  const Bound &lent = asker->lender_of(lone.lender, lacks);
  if (!lent.fields.empty())
    fail("{}'s {} declares a pass block, which a lent stage may not",
         lent.node->name,
         lent.shaders_named.front());
  const Bound &vertices = vertex ? *bound : lent;
  const Bound &colors = vertex ? lent : *bound;
  for (const Field &field : vertices.fields)
    if (field.buffer() && writes(field.access))
      fail("its .vert writes {}, which a draw alone would write a second time",
           field.name);
  if (!instance_number(*vertices.node)) {
    const Field *const counted = vertices.field(vertices.node->instance_count);
    if (!counted || counted->type == draw_count_type)
      fail("its instances are counted on the GPU, which a box does not draw alone yet");
  }
  meets(vertices, colors);
  return {&vertices, &colors};
}

// The node named, or the first inside it, whose folder holds the stage alone, bound
// whole; throws naming why none lends it (A02).
const Bound &Schedule::lender_of(std::string_view lender, std::string_view stage) const {
  bool named = false;
  const Bound *waits = nullptr; // the first that holds it, left out or not built
  for (const Bound &each : _bound) {
    if (!within(each.node->name, lender))
      continue;
    named = true;
    if (!holds_alone(*each.node, stage))
      continue;
    if (each.errors.empty() && each.loaded())
      return each;
    waits = waits ? waits : &each;
  }
  if (waits && !waits->errors.empty())
    fail("{}, which lends it a {}, is left out: {}",
         waits->node->name,
         stage,
         waits->errors.front());
  if (waits)
    fail("{}'s {}, which it lends, is not built yet",
         waits->node->name,
         waits->shaders_named.front());
  if (!named)
    fail("{} is no node of the view asking", lender);
  fail("{} holds no lone {} to lend it, as the stand-ins part does", lender, stage);
}

// The .frag reads only what the .vert writes, each at its location as its type, and
// writes one color, as a draw does; throws naming the first that does not (GLSL02).
void Schedule::meets(const Bound &vertices, const Bound &colors) {
  const std::vector<Varying> &written = vertices.stage(vertex_stage).outputs();
  for (const Varying &input : colors.stage(fragment_stage).inputs())
    if (std::ranges::none_of(written, [&](const Varying &output) {
          return output.location == input.location && output.type == input.type;
        })) {
      std::vector<std::string> listed;
      for (const Varying &output : written)
        listed.push_back(
            std::format("{}, a {} at {}", output.name, output.type, output.location));
      fail("{}'s .frag reads {}, a {} at location {}, which {}'s .vert does not write; "
           "it writes {}",
           colors.node->name,
           input.name,
           input.type,
           input.location,
           vertices.node->name,
           listed.empty() ? std::string("none") : joined(listed, " and "));
    }
  const std::size_t colors_written = colors.stage(fragment_stage).outputs().size();
  if (colors_written != 1)
    fail("{}'s .frag writes {} colors, but a draw writes one",
         colors.node->name,
         colors_written);
}

// Its pipeline, in a render pass of the format the .frag's color takes, with a depth
// while the .vert's pass block declares one, and its image at the size asked; each made
// again only as what it fits changes.
void Schedule::fit_alone(Lone &lone, const Bound &vertices, const Bound &colors) {
  const std::vector<ImagePort> &words = colors.node->images;
  const auto word = std::ranges::find(
      words, colors.stage(fragment_stage).outputs().front().name, &ImagePort::port);
  const std::string_view named = word == words.end() ? default_format : word->format;
  const PixelFormat *const format = pixel_format(named);
  if (!format || !_wiring.resources.samples(format->format, Fill::draw))
    fail("this GPU cannot draw into {} images", named);
  const Depth depth =
      std::ranges::any_of(vertices.fields, &Field::depth) ? Depth::dropped : Depth::none;
  const VkRenderPass render_pass = _wiring.pipelines.render_pass(format->format, depth);
  const Bound &own = vertices.node->name == lone.node ? vertices : colors;
  std::vector<std::filesystem::path> spirv = vertices.spirv;
  std::ranges::copy(colors.spirv, std::back_inserter(spirv));
  std::vector<std::filesystem::file_time_type> built = vertices.built;
  std::ranges::copy(colors.built, std::back_inserter(built));
  if (!lone.pipeline || lone.render_pass != render_pass || lone.spirv != spirv ||
      lone.built != built) {
    const std::array shaders{ShaderStage{.stage = VK_SHADER_STAGE_VERTEX_BIT,
                                         .shader = &vertices.stage(vertex_stage)},
                             ShaderStage{.stage = VK_SHADER_STAGE_FRAGMENT_BIT,
                                         .shader = &colors.stage(fragment_stage)}};
    lone.pipeline.reset();
    lone.pipeline.emplace(_wiring.pipelines, shaders, render_pass);
    lone.spirv = std::move(spirv);
    lone.built = std::move(built);
    log(Level::info,
        Tag::nod,
        own,
        std::format("drawn alone for {}: pipeline from {}'s {} and {}'s {}",
                    lone.by,
                    vertices.node->name,
                    vertices.shaders_named.front(),
                    colors.node->name,
                    colors.shaders_named.front()));
  }
  const VkExtent2D now = lone.offscreen.extent;
  if (lone.render_pass == render_pass && lone.drawn && now.width == lone.size.width &&
      now.height == lone.size.height)
    return;
  lone.render_pass = render_pass;
  lone.offscreen = {};
  lone.drawn.reset();
  lone.gathered = false;
  if (lone.size.width == 0 || lone.size.height == 0)
    return;
  const Drawn &drawn =
      lone.drawn.emplace(_wiring.pipelines,
                         _wiring.resources.image(lone.size, format->format, Fill::draw),
                         depth);
  lone.offscreen = {.render_pass = render_pass,
                    .framebuffer = drawn.framebuffer(),
                    .extent = lone.size,
                    .depth = depth != Depth::none};
  log(Level::info,
      Tag::mem,
      own,
      std::format("drawn alone for {}: {} by {} pixels of {}",
                  lone.by,
                  lone.size.width,
                  lone.size.height,
                  format->name));
}

// Its draw: the .vert's pass block and counts, a number of instances or the used length
// of a buffer C++ writes, as alone_stages let through, and what it reads, into its image.
Pass Schedule::alone_pass(Lone &lone, const Bound &vertices) {
  const std::optional<std::uint32_t> instances = instance_number(*vertices.node);
  Pass pass{.bind_point = VK_PIPELINE_BIND_POINT_GRAPHICS,
            .pipeline = lone.pipeline->handle(),
            .block = vertices.block ? vertices.block->set() : VK_NULL_HANDLE,
            .vertex_count = vertices.node->vertex_count,
            .instance_count = instances.value_or(0),
            .offscreen = &lone.offscreen};
  if (!instances)
    pass.instances =
        &_used.at(buffer_name(vertices.node->name, vertices.node->instance_count));
  for (const Field &field : vertices.fields)
    if (field.buffer() && reads(field.access))
      pass.reads.push_back(
          _buffers.at(buffer_name(vertices.node->name, field.name)).handle());
  return pass;
}

// Each node drawn alone that the schedule replaced drew, with its image and pipeline,
// which the next ready_alone fits to the nodes as bound now; till then it draws nothing,
// as its draw read what the old schedule held.
void Schedule::take_alone(Schedule &replaced) {
  _lones = std::exchange(replaced._lones, {});
  for (const std::unique_ptr<Lone> &lone : _lones) {
    lone->pass = {};
    lone->stale = true;
  }
}

// A node's own log level covers every line about it (V09).
void Schedule::log(Level level,
                   Tag tag,
                   const Bound &bound,
                   std::string_view text) const {
  _wiring.log.write(level, bound.log, tag, _name, bound.node->name, text);
}

const Held *Schedule::held(std::string_view name) const {
  const auto found = std::ranges::find(_objects, name, &Held::name);
  return found == _objects.end() ? nullptr : &*found;
}

// In the view's order, as a scan of it finds them.
Schedule::Joined Schedule::joined_of(const View &view) {
  Joined joined;
  for (const Connection &connection : view.connections) {
    joined.try_emplace({connection.from.node, connection.from.port}, &connection);
    for (const Endpoint &to : connection.to)
      joined.try_emplace({to.node, to.port}, &connection);
  }
  return joined;
}

// The connection that ends at a value of the node's pass block, which the frame copies
// in before the node's pass; null for a field none ends at, or no value.
const Connection *Schedule::driven_by(const Bound &bound, const Field &field) const {
  if (!holds_value(field))
    return nullptr;
  const Connection *const connection = connection_of(bound.node->name, field.name);
  return connection && (connection->from.node != bound.node->name ||
                        connection->from.port != field.name)
             ? connection
             : nullptr;
}

// What is wrong with a value a connection ends at whose writer's buffer holds fewer
// bytes than it takes, as one float for a vec3, or is not there, which its writer says;
// empty where the buffer fills it.
std::string Schedule::short_of(const Connection &driven, const Field &value) const {
  const auto made = _buffers.find(driven.name);
  if (made == _buffers.end())
    return std::format("{} has no buffer, which the GPU could not hold for its writer",
                       value.name);
  if (made->second.size() >= value_bytes(value))
    return {};
  const Scalars scalars = scalars_of(value.type);
  const VkDeviceSize held = made->second.size() / scalar_bytes;
  return std::format("connection {}: {} holds {} {}{}, and {} is {}, which takes {}",
                     driven.name,
                     driven.from.text(),
                     held,
                     scalars.of,
                     held == 1 ? "" : "s",
                     value.name,
                     with_article(value.type),
                     scalars.count);
}

// Whether the engine's shader that carries values is there, made with the first value
// that needs it; where its SPIR-V is gone or not the build's, the reader says so and is
// left out (A02).
bool Schedule::carries(Bound &reader) {
  if (_carrier)
    return true;
  try {
    _carrier = std::make_unique<const Carrier>(_wiring);
  } catch (const std::exception &failure) {
    reader.errors.push_back(
        std::format("a connection ends at a value of its pass block, and the engine's "
                    "shader that brings it did not load: {}",
                    failure.what()));
  }
  return _carrier != nullptr;
}

// The dispatch that brings a value a connection ends at, before its reader's pass and
// under its place: one thread copies the value's words from the writer's buffer into the
// reader's pass block, which it names as written, so the barriers fall as between any
// writer and reader.
void Schedule::carry(const Connection &driven, const Bound &reader, const Field &value) {
  const Buffer &from = _buffers.at(driven.name);
  PassBlock &block = *_carried.emplace_back(
      std::make_unique<PassBlock>(_wiring.pipelines, _carrier->shader.block_size()));
  std::ranges::fill(block.bytes(), std::byte{});
  const VkDeviceAddress source = from.address();
  const VkDeviceAddress target = reader.block->address() + value.offset;
  const std::uint32_t words = scalars_of(value.type).count;
  std::byte *const bytes = block.bytes().data();
  std::memcpy(bytes + _carrier->from, &source, sizeof source);
  std::memcpy(bytes + _carrier->to, &target, sizeof target);
  std::memcpy(bytes + _carrier->count, &words, sizeof words);
  block.flush();
  _passes.push_back({.pipeline = _carrier->pipeline.handle(),
                     .block = block.set(),
                     .groups = 1,
                     .reads = {from.handle()},
                     .writes = {reader.block->buffer()}});
  _passed.push_back(static_cast<std::size_t>(&reader - _bound.data()));
}

// A node binding finds those bound before it.
Bound *Schedule::find(std::string_view node) {
  const auto found = _places.find(node);
  return found == _places.end() ? nullptr : &_bound[found->second];
}

const Connection *Schedule::connection_of(std::string_view node,
                                          std::string_view port) const {
  const auto found = _joined.find({node, port});
  return found == _joined.end() ? nullptr : found->second;
}

// An image goes by the port that fills it, so a connection made or removed keeps it, or
// by the view whose window it is.
std::string Schedule::image_name(std::string_view node, std::string_view port) const {
  if (const Connection *const connection = connection_of(node, port))
    return connection->from.text();
  return std::format("{}.{}", node, port);
}

// A connected port's buffer is its connection's; an unconnected one is the node's own.
std::string Schedule::buffer_name(std::string_view node, std::string_view port) const {
  if (const Connection *const connection = connection_of(node, port))
    return connection->name;
  return std::format("{}.{}", node, port);
}

// The name the schedule replaced held what a port writes under, by the port its
// connection is from: so a connection made, renamed or removed keeps what its writer
// holds, and a name another writer takes hands that one nothing of the first's (C01).
// None where that port wrote nothing before, as one that read.
std::optional<std::string> Schedule::name_before(const Schedule &replaced,
                                                 std::string_view node,
                                                 std::string_view port) const {
  if (const Connection *const connection = connection_of(node, port)) {
    node = connection->from.node;
    port = connection->from.port;
  }
  const Connection *const had = replaced.connection_of(node, port);
  if (had && (had->from.node != node || had->from.port != port))
    return std::nullopt;
  return replaced.buffer_name(node, port);
}

} // namespace VP
