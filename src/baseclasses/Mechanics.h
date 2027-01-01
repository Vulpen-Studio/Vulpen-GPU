#pragma once

#include "baseclasses/Owned.h"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace VP {

class Log;
class Window;

// "And I will kill her children with death; and all the churches shall know that I am he
// which searcheth the reins and hearts: and I will give unto every one of you according
// to your works." Revelation 2:23

// textures[]'s length, and images[]'s, for every view at once (RV02), which a device
// binds at once to meet the floor; slot 0 means unbound.
inline constexpr std::uint32_t image_slots = 1024;

// Throws with the call's name, so a Vulkan error names its cause (A02).
void check(VkResult result, const char *call);
// As check, and a lost device's error carries the device's report of what lost it
// (RC09): for the calls a loss shows at first, a wait, a submit, an acquire, a present.
void check_lost(VkResult result,
                const char *call,
                VkDevice device,
                VkPhysicalDevice physical_device);

// A list Vulkan hands in two calls, how many and then the items, read in one: args are
// the call's own, before the count, and the item's type is that of its last parameter.
// As long as the second call made it, which gives fewer where the list shrank between
// the two, as a GPU unplugged then: no item is one Vulkan never wrote. A call that fails
// throws with its name, so no failure reads as an empty list (RC04).
template <class Result, class... Parameters, class... Args>
auto enumerated(const char *name, Result (*call)(Parameters...), const Args &...args) {
  using Item = std::remove_pointer_t<decltype((Parameters{}, ...))>; // the last one's
  std::uint32_t count = 0;
  const auto ask = [&](Item *items) {
    if constexpr (std::is_void_v<Result>)
      call(args..., &count, items);
    else if (const VkResult result = call(args..., &count, items);
             result != VK_INCOMPLETE) // a list that grew, whose first items it gave
      check(result, name);
  };
  ask(nullptr);
  std::vector<Item> items(count);
  ask(items.data());
  items.resize(count);
  return items;
}

// A render pass of one subpass: a color of the format, and a depth of depth_format, none
// where undefined, which the passes after it sample where kept. With samples past one,
// the pass resolves into a color of one. ends: the layout the drawn image ends in, as the
// passes after it sample it, or presented. sampled_in: the stages those passes' shaders
// run in (Resources::shader_stages), read only where the image ends sampled.
VkRenderPass make_render_pass(VkDevice device,
                              VkFormat format,
                              VkFormat depth_format,
                              bool depth_kept,
                              VkSampleCountFlagBits samples,
                              VkImageLayout ends,
                              VkPipelineStageFlags sampled_in);

// By the instance's own call, as the loader exports none of an extension's.
void destroy_messenger(VkInstance instance,
                       VkDebugUtilsMessengerEXT messenger,
                       const VkAllocationCallbacks *allocator);

// The GPU machine: instance, device and queues. It needs no window to start (V07), yet a
// window can open at any time: the instance takes every surface extension the loader
// offers, and the device its swapchain where it has one. A window at start steers the
// choice to a device that presents to it.
class Mechanics {
public:
  // prefer: the kind of GPU taken first of those that meet the floor, as integrated or
  // discrete; empty takes the fastest kind.
  Mechanics(const Log &log, const Window *window, std::string_view prefer);
  ~Mechanics();
  Mechanics(const Mechanics &) = delete;
  Mechanics &operator=(const Mechanics &) = delete;

  // The device it runs on, as the log names it, and its kind: discrete, integrated,
  // virtual, cpu or other.
  std::string describe() const;
  std::string_view kind() const;
  // The kind a launch that prefers this one takes, of the GPUs that met the floor as
  // this one chose: that kind where one did, else the fastest.
  std::string_view takes(std::string_view prefer) const;
  VkInstance instance() const;
  VkPhysicalDevice physical_device() const;
  // Whether the device tells the memory it has free, VK_EXT_memory_budget; without it the
  // allocator guesses at it from the heaps' sizes.
  bool budget() const;
  VkDevice device() const;
  VkQueue queue() const;
  // Whether the device's one queue can draw frames and show them on the window this
  // surface is of.
  bool presents(VkSurfaceKHR surface) const;
  // How many nanoseconds a tick of a timestamp is, and how many of its bits count, none
  // where the queue keeps no time, which then may write no timestamp.
  float timestamp_period() const;
  std::uint32_t timestamp_bits() const;

  // One frame in flight: the frame loop waits on nothing but this fence (VK02).
  void wait() const;
  VkCommandBuffer record() const;
  // With a window image: waits for it to be acquired before writing it, and signals
  // once it is rendered.
  void submit(VkSemaphore acquired = VK_NULL_HANDLE,
              VkSemaphore rendered = VK_NULL_HANDLE) const;

private:
  // The GPU, the family of the one queue that runs everything, and every GPU that met
  // the floor, which a later launch chooses among.
  struct Choice {
    VkPhysicalDevice device = VK_NULL_HANDLE;
    std::uint32_t family = 0;
    std::vector<VkPhysicalDevice> fit;
  };

  static Choice choose(VkInstance instance,
                       const Window *window,
                       const Log &log,
                       std::string_view prefer);

  // In the order they are made, so they go the other way round: the fence and the
  // command pool before the device, and the device before the instance.
  const Owned<VkInstance, vkDestroyInstance> _instance;
  const Owned<VkDebugUtilsMessengerEXT, destroy_messenger, VkInstance> _messenger;
  const Choice _choice;
  const Owned<VkDevice, vkDestroyDevice> _device;
  VkQueue _queue = VK_NULL_HANDLE;
  Owned<VkCommandPool, vkDestroyCommandPool, VkDevice> _command_pool;
  VkCommandBuffer _commands = VK_NULL_HANDLE;
  Owned<VkFence, vkDestroyFence, VkDevice> _fence;
};

} // namespace VP
