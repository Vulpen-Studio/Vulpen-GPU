#include "baseclasses/Engine.h"

#include "baseclasses/Mechanics.h"
#include "baseclasses/Owned.h"
#include "baseclasses/Pipelines.h"
#include "baseclasses/Resources.h"
#include "baseclasses/Shader.h"
#include "baseclasses/Swapchain.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace VP {

namespace {

// "And, Thou, Lord, in the beginning hast laid the foundation of the earth; and the
// heavens are the works of thine hands:" Hebrews 1:10

// A draw's image starts as nothing at all, so what the draw leaves uncovered samples as
// transparent.
constexpr VkClearColorValue transparent{.float32 = {0.0f, 0.0f, 0.0f, 0.0f}};
constexpr double nanoseconds_per_millisecond = 1e6;
// A timestamp's value, then whether it is there, as the query pool hands them back.
constexpr std::size_t per_query = 2;
// The levels of an image whose side is the most a VkExtent2D holds.
constexpr std::size_t most_mip_levels = 32;

void barrier(VkCommandBuffer commands,
             VkPipelineStageFlags source_stage,
             VkAccessFlags source,
             VkPipelineStageFlags target_stage,
             VkAccessFlags target) {
  const VkMemoryBarrier memory{.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
                               .srcAccessMask = source,
                               .dstAccessMask = target};
  vkCmdPipelineBarrier(
      commands, source_stage, target_stage, 0, 1, &memory, 0, nullptr, 0, nullptr);
}

// frame: the frame block the pass reads, whose resolution is what it draws into.
void bind(VkCommandBuffer commands,
          const Pipelines &pipelines,
          const Pass &pass,
          VkDeviceAddress frame) {
  const VkPipelineLayout layout = pipelines.layout();
  const VkDescriptorSet images = pipelines.images();
  vkCmdBindPipeline(commands, pass.bind_point, pass.pipeline);
  vkCmdPushConstants(commands, layout, VK_SHADER_STAGE_ALL, 0, sizeof frame, &frame);
  vkCmdBindDescriptorSets(
      commands, pass.bind_point, layout, images_set, 1, &images, 0, nullptr);
  if (pass.block)
    vkCmdBindDescriptorSets(
        commands, pass.bind_point, layout, pass_set, 1, &pass.block, 0, nullptr);
}

std::uint32_t instances_of(const Pass &pass) {
  return pass.instances ? *pass.instances : pass.instance_count;
}

// Whether a draw has anything to draw this frame: one given no instances binds nothing,
// as what is hidden is given none; an indirect one's count is known only on the GPU.
bool draws(const Pass &pass) {
  return pass.pipeline && (pass.indirect || instances_of(pass) != 0);
}

// An indirect draw's count lands in its command, past the vertex count, from where the
// dispatches left it, before the render pass that reads it starts (copies run outside
// one). shaders: the stages that left the counts.
void count_draws(VkCommandBuffer commands,
                 std::span<const Pass> passes,
                 bool window,
                 VkPipelineStageFlags shaders) {
  const auto counted = [&](const Pass &pass) {
    return pass.indirect && (pass.offscreen == nullptr) == window;
  };
  if (std::ranges::none_of(passes, counted))
    return;
  barrier(commands,
          shaders | VK_PIPELINE_STAGE_TRANSFER_BIT,
          VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT,
          VK_PIPELINE_STAGE_TRANSFER_BIT,
          VK_ACCESS_TRANSFER_READ_BIT);
  for (const Pass &pass : passes)
    if (counted(pass)) {
      const VkBufferCopy region{.dstOffset =
                                    offsetof(VkDrawIndirectCommand, instanceCount),
                                .size = sizeof(std::uint32_t)};
      vkCmdCopyBuffer(commands, pass.count, pass.indirect, 1, &region);
    }
  barrier(commands,
          VK_PIPELINE_STAGE_TRANSFER_BIT,
          VK_ACCESS_TRANSFER_WRITE_BIT,
          VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
          VK_ACCESS_INDIRECT_COMMAND_READ_BIT);
}

void draw(VkCommandBuffer commands, const Pass &pass) {
  if (pass.indirect)
    vkCmdDrawIndirect(commands, pass.indirect, 0, 1, sizeof(VkDrawIndirectCommand));
  else if (instances_of(pass) != 0)
    vkCmdDraw(commands, pass.vertex_count, instances_of(pass), 0, 0);
}

// The viewport and the scissor cover the image a render pass draws into.
void fill(VkCommandBuffer commands, VkExtent2D extent) {
  const VkViewport viewport{.width = static_cast<float>(extent.width),
                            .height = static_cast<float>(extent.height),
                            .maxDepth = far_depth};
  const VkRect2D scissor{.extent = extent};
  vkCmdSetViewport(commands, 0, 1, &viewport);
  vkCmdSetScissor(commands, 0, 1, &scissor);
}

void begin(VkCommandBuffer commands, const Offscreen &offscreen) {
  const std::array clears{VkClearValue{.color = transparent},
                          VkClearValue{.depthStencil = {.depth = far_depth}}};
  const VkRenderPassBeginInfo info{.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
                                   .renderPass = offscreen.render_pass,
                                   .framebuffer = offscreen.framebuffer,
                                   .renderArea = {.extent = offscreen.extent},
                                   .clearValueCount = offscreen.depth ? 2U : 1U,
                                   .pClearValues = clears.data()};
  vkCmdBeginRenderPass(commands, &info, VK_SUBPASS_CONTENTS_INLINE);
  fill(commands, offscreen.extent);
}

// The image's old pixels go, so the copy waits for nothing; uploads are rare, so what
// runs after it waits for it, whatever that is, rather than naming the stages that
// sample. Zeroes go into an image a dispatch stores into, in the general layout it then
// keeps, as a store and a sample both take it.
void upload(VkCommandBuffer commands, const Copy &copy) {
  const VkImageLayout written =
      copy.from ? VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
  VkImageMemoryBarrier layout{
      .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
      .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
      .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
      .newLayout = written,
      .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .image = copy.to,
      .subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                           .levelCount = copy.mip_levels,
                           .layerCount = 1}};
  const auto transition = [&](VkPipelineStageFlags source, VkPipelineStageFlags target) {
    vkCmdPipelineBarrier(commands, source, target, 0, 0, nullptr, 0, nullptr, 1, &layout);
  };
  transition(VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
  std::array<VkBufferImageCopy, most_mip_levels> regions{};
  for (std::uint32_t level = 0; level < copy.mip_levels; ++level) {
    const VkExtent2D extent = mip_level_extent(copy.extent, level);
    regions.at(level) = {.bufferOffset =
                             mip_level_offset(copy.extent, copy.pixel_bytes, level),
                         .imageSubresource = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                                              .mipLevel = level,
                                              .layerCount = 1},
                         .imageExtent = {extent.width, extent.height, 1}};
  }
  if (copy.from)
    vkCmdCopyBufferToImage(
        commands, copy.from, copy.to, written, copy.mip_levels, regions.data());
  else
    vkCmdClearColorImage(
        commands, copy.to, written, &transparent, 1, &layout.subresourceRange);
  layout.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  layout.dstAccessMask =
      VK_ACCESS_SHADER_READ_BIT | (copy.from ? 0 : VK_ACCESS_SHADER_WRITE_BIT);
  layout.oldLayout = written;
  layout.newLayout = copy.from ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : written;
  transition(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
}

} // namespace

// Each part borrows the ones made before it, so they are destroyed in reverse.
struct Engine::Gpu {
  Gpu(const Log &engine_log, const Window *window, std::string_view prefer)
      : log(engine_log), mechanics(engine_log, window, prefer),
        resources(mechanics.instance(),
                  mechanics.physical_device(),
                  mechanics.device(),
                  mechanics.budget()),
        pipelines(mechanics.device(), resources),
        shader_stages(resources.shader_stages()),
        tick(mechanics.timestamp_bits() == 0
                 ? 0.0
                 : mechanics.timestamp_period() / nanoseconds_per_millisecond),
        valid(mechanics.timestamp_bits() >= 64
                  ? ~std::uint64_t{0}
                  : (std::uint64_t{1} << mechanics.timestamp_bits()) - 1) {
    if (window)
      swapchain.emplace(engine_log, mechanics, resources, *window, samples, vsync);
  }
  Gpu(const Gpu &) = delete;
  Gpu &operator=(const Gpu &) = delete;

  void place_frames(std::span<const Pass> passes);
  void record(VkCommandBuffer commands, std::span<const Pass> passes);
  std::uint32_t dispatch_runs(VkCommandBuffer commands, std::span<const Pass> pass);
  void draw(VkCommandBuffer commands, const Target &target, std::span<const Pass> passes);
  void begin_timing(VkCommandBuffer commands, std::size_t passes);
  void stamp(VkCommandBuffer commands, std::size_t pass, bool after);
  void read_times();

  const Log &log;
  Mechanics mechanics;
  Resources resources;
  Pipelines pipelines;
  // The stages that reach buffers and images on this GPU, a geometry and the
  // tessellation stages among them where it has them, so a pass after a dispatch or a
  // draw waits for it whichever it is (V10).
  const VkPipelineStageFlags shader_stages;
  std::optional<Swapchain> swapchain;
  // What the window takes, and a window opened later too.
  VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
  bool vsync = false;
  Hazards hazards;
  // A timestamp a pass and one before the first, read back once the frame's fence
  // passed (VK02); none where the queue keeps no time.
  const double tick;         // milliseconds a timestamp's tick is
  const std::uint64_t valid; // the bits of a timestamp that count
  Owned<VkQueryPool, vkDestroyQueryPool, VkDevice> queries;
  std::uint32_t query_room = 0; // timestamps the pool holds
  std::uint32_t queried = 0;    // passes the last run timed, until they are read
  // Kept between frames, so a frame allocates nothing for them (CPP10).
  std::vector<std::uint32_t> stamped; // the passes that wrote one, as recorded
  std::vector<std::uint64_t> stamps;
  std::vector<float> times;
  std::vector<std::uint32_t> barriers; // placed before each pass of the last run
  // The sizes of the images draws render into, one frame block each past the frame's,
  // and the frame block each pass reads, by its place among the passes.
  std::vector<VkExtent2D> sizes;
  std::vector<std::uint32_t> slots;
};

Engine::Engine(const Log &log, const Window *window, std::string_view prefer)
    : _gpu(std::make_unique<Gpu>(log, window, prefer)) {}

std::string Engine::device() const {
  return _gpu->mechanics.describe();
}

std::string_view Engine::takes(std::string_view prefer) const {
  return _gpu->mechanics.takes(prefer);
}

// Unchecked, as Mechanics' own: a lost device was said by the frame that lost it, and a
// throw out of a destructor would end the process before the log's last lines.
Engine::~Engine() {
  vkDeviceWaitIdle(_gpu->mechanics.device());
}

const Resources &Engine::resources() const {
  return _gpu->resources;
}

const Pipelines &Engine::pipelines() const {
  return _gpu->pipelines;
}

void Engine::open(const Window &window) {
  _gpu->swapchain.emplace(
      _gpu->log, _gpu->mechanics, _gpu->resources, window, _gpu->samples, _gpu->vsync);
}

void Engine::close() {
  _gpu->swapchain.reset();
}

VkRenderPass Engine::render_pass() const {
  return _gpu->swapchain ? _gpu->swapchain->render_pass() : VK_NULL_HANDLE;
}

bool Engine::vsync() const {
  return _gpu->vsync;
}

std::string Engine::vsync(bool on) {
  _gpu->vsync = on;
  if (!_gpu->swapchain)
    return {};
  return _gpu->swapchain->vsync(on) == VK_PRESENT_MODE_MAILBOX_KHR ? "mailbox" : "FIFO";
}

void Engine::samples(VkSampleCountFlagBits samples) {
  if (_gpu->swapchain)
    _gpu->swapchain->samples(samples);
  _gpu->samples = samples;
}

VkSampleCountFlags Engine::sample_counts() const {
  return _gpu->resources.sample_counts();
}

void Engine::wait() {
  _gpu->mechanics.wait();
  _gpu->read_times();
}

std::span<const float> Engine::times() const {
  return _gpu->times;
}

std::span<const std::uint32_t> Engine::barriers() const {
  return _gpu->barriers;
}

void Engine::run(std::span<const VkBuffer> clears,
                 std::span<const Copy> copies,
                 std::span<const Pass> passes,
                 std::uint64_t frame,
                 double time,
                 std::array<float, 2> cursor,
                 VkExtent2D size) {
  Mechanics &mechanics = _gpu->mechanics;
  const VkCommandBuffer commands = mechanics.record();
  _gpu->begin_timing(commands, passes.size());
  for (const VkBuffer buffer : clears)
    vkCmdFillBuffer(commands, buffer, 0, VK_WHOLE_SIZE, 0);
  const bool counts = std::ranges::any_of(passes, &Pass::count);
  // Each count once, and none the clears zeroed whole, as nothing parts one fill of a
  // buffer from the next (RVK00): draws may share a count.
  for (std::size_t at = 0; at < passes.size(); ++at) {
    const VkBuffer count = passes[at].count;
    if (count && std::ranges::find(clears, count) == clears.end() &&
        std::ranges::find(passes.first(at), count, &Pass::count) ==
            passes.first(at).end())
      vkCmdFillBuffer(commands, count, 0, sizeof(std::uint32_t), 0);
  }
  if (!clears.empty() || counts)
    barrier(commands,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_ACCESS_TRANSFER_WRITE_BIT,
            _gpu->shader_stages,
            VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
  for (const Copy &copy : copies)
    upload(commands, copy);
  _gpu->place_frames(passes);
  _gpu->record(commands, passes);
  std::optional<Swapchain> &swapchain = _gpu->swapchain;
  const std::optional<Target> target =
      swapchain ? swapchain->acquire() : std::optional<Target>{};
  if (target)
    _gpu->draw(commands, *target, passes);
  // After acquiring, so a resized window's frame already holds its new size.
  _gpu->pipelines.write_frame(
      frame, time, target ? target->extent : size, cursor, _gpu->sizes);
  // Readbacks: the CPU reads this frame's writes after its fence (VK03).
  barrier(commands,
          VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
          VK_ACCESS_SHADER_WRITE_BIT,
          VK_PIPELINE_STAGE_HOST_BIT,
          VK_ACCESS_HOST_READ_BIT);
  if (!target) {
    mechanics.submit();
    return;
  }
  mechanics.submit(target->acquired, target->rendered);
  swapchain->present(*target);
}

// A draw into an image reads the image's size as its resolution, as one into the window
// reads the window's: a frame block for each size the images have, past the frame's own.
void Engine::Gpu::place_frames(std::span<const Pass> passes) {
  sizes.clear();
  slots.assign(passes.size(), 0);
  for (std::size_t at = 0; at < passes.size(); ++at) {
    const Offscreen *const into = passes[at].offscreen;
    if (!into || into->extent.width == 0)
      continue;
    const auto same = [&](const VkExtent2D &size) {
      return size.width == into->extent.width && size.height == into->extent.height;
    };
    const auto found = std::ranges::find_if(sizes, same);
    const auto slot = static_cast<std::uint32_t>(found - sizes.begin());
    if (found == sizes.end())
      sizes.push_back(into->extent);
    slots[at] = 1 + slot;
  }
  pipelines.frame_slots(1 + static_cast<std::uint32_t>(sizes.size()));
}

// In order, so each pass runs after those that write what it reads. The draws that
// follow one another into the same image record in one render pass, even with no
// instances, so the image is cleared and ready to sample, and a draw with no pipeline
// or nothing to draw only clears it, binding nothing, as one into the window does; draws
// into the window wait for the window's. Draws into an image with no size yet record
// nothing, which takes no time. Only a pass that binds writes its timestamp: one that
// binds nothing costs no wait for it, which on a GPU that runs on the CPU, as
// lavapipe, stops its threads, and probe stats shows it untimed.
void Engine::Gpu::record(VkCommandBuffer commands, std::span<const Pass> passes) {
  hazards.clear();
  barriers.assign(passes.size(), 0);
  for (std::size_t first = 0; first < passes.size();) {
    const Pass &pass = passes[first];
    const bool draw = pass.bind_point == VK_PIPELINE_BIND_POINT_GRAPHICS;
    std::size_t end = first + 1;
    while (draw && end < passes.size() && passes[end].bind_point == pass.bind_point &&
           passes[end].offscreen == pass.offscreen)
      ++end;
    const std::size_t at = first;
    const std::span<const Pass> run = passes.subspan(first, end - first);
    first = end;
    if (draw && !pass.offscreen)
      continue;
    // A dispatch its node's C++ asked no run of records nothing, as a draw given nothing.
    const bool asked = !draw && pass.runs && pass.runs->asked;
    const bool records = draw ? pass.offscreen->framebuffer != VK_NULL_HANDLE
                              : !asked || !pass.runs->groups.empty();
    // A pass's own block counts among what it reads where a dispatch before it wrote a
    // value of it, so the wait is for a uniform's read too.
    if (records && hazards.before(run)) {
      ++barriers[at];
      barrier(commands,
              shader_stages,
              VK_ACCESS_SHADER_WRITE_BIT,
              shader_stages,
              VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT |
                  VK_ACCESS_UNIFORM_READ_BIT);
    }
    if (records && draw) {
      count_draws(commands, run, false, shader_stages);
      begin(commands, *pass.offscreen);
    }
    for (std::size_t each = 0; each < run.size(); ++each) {
      if (records && run[each].pipeline && (!draw || draws(run[each]))) {
        stamp(commands, at + each, false);
        bind(commands, pipelines, run[each], pipelines.frame(slots[at + each]));
        if (asked)
          barriers[at + each] += dispatch_runs(commands, run);
        else if (!draw)
          vkCmdDispatch(commands, run[each].groups, 1, 1);
        else
          VP::draw(commands, run[each]);
        stamp(commands, at + each, true);
      }
    }
    if (records && draw)
      vkCmdEndRenderPass(commands);
  }
}

// A dispatch as often as its node's C++ asked this frame, bound once: each run after the
// first waits where it reads or writes what a run before it wrote, as a pass of its own
// would (V10). Answers how many barriers it placed.
std::uint32_t Engine::Gpu::dispatch_runs(VkCommandBuffer commands,
                                         std::span<const Pass> pass) {
  std::uint32_t placed = 0;
  bool first = true;
  for (const std::uint32_t groups : pass.front().runs->groups) {
    if (!std::exchange(first, false) && hazards.before(pass)) {
      ++placed;
      barrier(commands,
              shader_stages,
              VK_ACCESS_SHADER_WRITE_BIT,
              shader_stages,
              VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
    }
    vkCmdDispatch(commands, groups, 1, 1);
  }
  return placed;
}

// Room for a timestamp a pass and one before the first, made anew when the passes
// outgrow it, which the frame's fence made safe, and reset before the frame writes them.
void Engine::Gpu::begin_timing(VkCommandBuffer commands, std::size_t passes) {
  queried = tick == 0.0 ? 0 : static_cast<std::uint32_t>(passes);
  stamped.clear();
  if (queried == 0)
    return;
  const std::uint32_t needed = queried + 1;
  if (needed > query_room) {
    queries = {};
    const VkQueryPoolCreateInfo info{.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
                                     .queryType = VK_QUERY_TYPE_TIMESTAMP,
                                     .queryCount = needed};
    VkQueryPool made = VK_NULL_HANDLE;
    check(vkCreateQueryPool(mechanics.device(), &info, nullptr, &made),
          "vkCreateQueryPool");
    queries = {mechanics.device(), made};
    query_room = needed;
  }
  vkCmdResetQueryPool(commands, queries, 0, needed);
}

// One once all before the first pass timed is done, then one as each pass is, in the
// order recorded, so a pass took from the one before its own to its own. One at the top
// of the pipe before each is taken as the GPU takes the pass up, which a GPU working
// behind its commands does long before, so each pass's time held those still running
// before it and their sum counted that work again (bug 43); a second at the bottom
// stops a GPU that runs on the CPU once more a pass.
void Engine::Gpu::stamp(VkCommandBuffer commands, std::size_t pass, bool after) {
  if (queried == 0 || (!after && !stamped.empty()))
    return;
  if (after)
    stamped.push_back(static_cast<std::uint32_t>(pass));
  vkCmdWriteTimestamp(commands,
                      VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                      queries,
                      static_cast<std::uint32_t>(stamped.size()));
}

// Once the frame's fence passed, so no read waits (VK02): a pass took the time between
// the timestamp before its own and its own where both are there, the tick's bits that
// count wrapping round.
void Engine::Gpu::read_times() {
  times.assign(queried, std::numeric_limits<float>::quiet_NaN());
  if (std::exchange(queried, 0) == 0 || stamped.empty())
    return;
  const auto written = static_cast<std::uint32_t>(stamped.size() + 1);
  stamps.resize(per_query * written);
  constexpr VkQueryResultFlags flags =
      VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT;
  const VkResult result = vkGetQueryPoolResults(mechanics.device(),
                                                queries,
                                                0,
                                                written,
                                                stamps.size() * sizeof(std::uint64_t),
                                                stamps.data(),
                                                per_query * sizeof(std::uint64_t),
                                                flags);
  if (result != VK_NOT_READY)
    check(result, "vkGetQueryPoolResults");
  for (std::size_t at = 0; at < stamped.size(); ++at) {
    const std::uint64_t *const before = &stamps[per_query * at];
    const std::uint64_t *const after = before + per_query;
    if (before[1] != 0 && after[1] != 0)
      times[stamped[at]] =
          static_cast<float>(static_cast<double>((after[0] - before[0]) & valid) * tick);
  }
}

// Draws read what the clears and dispatches wrote, a value of their own block among it;
// the CPU's uploads are visible to the GPU once the frame is submitted.
void Engine::Gpu::draw(VkCommandBuffer commands,
                       const Target &target,
                       std::span<const Pass> passes) {
  barrier(commands,
          VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
          VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT,
          shader_stages,
          VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_UNIFORM_READ_BIT);
  count_draws(commands, passes, true, shader_stages);
  swapchain->begin(commands, target);
  fill(commands, target.extent);
  // A draw given nothing this frame records nothing, not even its timestamp, while its
  // pipeline and buffers stay, so what is hidden costs no draw and shows again the frame
  // it is given something.
  for (std::size_t at = 0; at < passes.size(); ++at) {
    const Pass &pass = passes[at];
    if (pass.bind_point != VK_PIPELINE_BIND_POINT_GRAPHICS || pass.offscreen)
      continue;
    if (draws(pass)) {
      stamp(commands, at, false);
      bind(commands, pipelines, pass, pipelines.frame());
      VP::draw(commands, pass);
      stamp(commands, at, true);
    }
  }
  vkCmdEndRenderPass(commands);
}

} // namespace VP
