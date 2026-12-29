// The desktop's window and its input, through GLFW, which no other file calls (RA01):
// Linux's and Windows' alike. A system with no desktop, as a phone, builds its own window
// file in this one's place, from the same Platform.h.
#include "baseclasses/Platform.h"

#include "baseclasses/Fail.h"
#include "baseclasses/PlatformInput.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace VP {

namespace {

// "And they shall see his face; and his name shall be in their foreheads."
// Revelation 22:4

// What the desktop knows the window by, as Wayland's app id and X11's class, so a dock
// finds it again after a click minimized it; without it GLFW sends none on Wayland.
constexpr const char *app_id = "vulpen";

[[noreturn]] void glfw_failed(const char *call) {
  const char *description = nullptr;
  glfwGetError(&description);
  fail("{} failed: {}", call, description ? description : "no reason given");
}

// The keys a layout prints no character for, by GLFW's code; F1 to F12 follow on.
constexpr std::array<std::pair<int, std::string_view>, 24> named_keys{
    {{GLFW_KEY_SPACE, "space"},
     {GLFW_KEY_ENTER, "enter"},
     {GLFW_KEY_KP_ENTER, "enter"},
     {GLFW_KEY_ESCAPE, "escape"},
     {GLFW_KEY_TAB, "tab"},
     {GLFW_KEY_BACKSPACE, "backspace"},
     {GLFW_KEY_INSERT, "insert"},
     {GLFW_KEY_DELETE, "delete"},
     {GLFW_KEY_LEFT, "left"},
     {GLFW_KEY_RIGHT, "right"},
     {GLFW_KEY_UP, "up"},
     {GLFW_KEY_DOWN, "down"},
     {GLFW_KEY_PAGE_UP, "page_up"},
     {GLFW_KEY_PAGE_DOWN, "page_down"},
     {GLFW_KEY_HOME, "home"},
     {GLFW_KEY_END, "end"},
     {GLFW_KEY_LEFT_SHIFT, "shift"},
     {GLFW_KEY_RIGHT_SHIFT, "shift"},
     {GLFW_KEY_LEFT_CONTROL, "control"},
     {GLFW_KEY_RIGHT_CONTROL, "control"},
     {GLFW_KEY_LEFT_ALT, "alt"},
     {GLFW_KEY_RIGHT_ALT, "alt"},
     {GLFW_KEY_LEFT_SUPER, "super"},
     {GLFW_KEY_RIGHT_SUPER, "super"}}};
// Every system's window names its keys from the same list (PlatformInput.h), and GLFW
// numbers the pointer's buttons and a gamepad's as the lists there go.
static_assert(std::ranges::all_of(named_keys, [](const auto &key) {
  return std::ranges::find(unprinted_keys, key.second) != unprinted_keys.end();
}));
static_assert(GLFW_MOUSE_BUTTON_LEFT == 0 && GLFW_MOUSE_BUTTON_RIGHT == 1 &&
              GLFW_MOUSE_BUTTON_MIDDLE == 2);
static_assert(gamepad_buttons.size() == GLFW_GAMEPAD_BUTTON_LAST + 1);

// A gamepad at rest, as none present reads too: no button down, its sticks centered and
// its triggers let go, which GLFW reads as -1, so a pad unplugged lets go of all.
GLFWgamepadstate resting() {
  GLFWgamepadstate state{};
  state.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER] = -1.0f;
  state.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER] = -1.0f;
  return state;
}

// Empty for a key with no name, which the window hands on no event for.
std::string key_name(int key, int scancode) {
  const auto named =
      std::ranges::find(named_keys, key, &decltype(named_keys)::value_type::first);
  if (named != named_keys.end())
    return std::string(named->second);
  if (key >= GLFW_KEY_F1 && key < GLFW_KEY_F1 + static_cast<int>(function_keys.size()))
    return std::string(function_keys[static_cast<std::size_t>(key - GLFW_KEY_F1)]);
  const char *const printed = glfwGetKeyName(key, scancode);
  return printed ? printed : "";
}

// Set only while the window polls, so no callback outlives its input (C13).
WindowInput *input_of(GLFWwindow *window) {
  return static_cast<WindowInput *>(glfwGetWindowUserPointer(window));
}

void on_key(GLFWwindow *window, int key, int scancode, int action, int) {
  const std::string name = key_name(key, scancode);
  if (WindowInput *const input = input_of(window); input && !name.empty())
    input->key(name, action != GLFW_RELEASE);
}

void on_text(GLFWwindow *window, unsigned int point) {
  if (WindowInput *const input = input_of(window))
    input->text(utf8(point));
}

// GLFW places the pointer in screen units, which a scaled display maps to more pixels;
// the frame block's cursor counts pixels.
void on_pointer(GLFWwindow *window, double x, double y) {
  WindowInput *const input = input_of(window);
  if (!input)
    return;
  int width = 0;
  int height = 0;
  int pixels_x = 0;
  int pixels_y = 0;
  glfwGetWindowSize(window, &width, &height);
  glfwGetFramebufferSize(window, &pixels_x, &pixels_y);
  input->pointer(static_cast<float>(width == 0 ? x : x * pixels_x / width),
                 static_cast<float>(height == 0 ? y : y * pixels_y / height));
}

void on_button(GLFWwindow *window, int button, int action, int) {
  WindowInput *const input = input_of(window);
  if (input && button >= 0 && button < static_cast<int>(pointer_buttons.size()))
    input->button(pointer_buttons[static_cast<std::size_t>(button)],
                  action == GLFW_PRESS);
}

void on_wheel(GLFWwindow *window, double x, double y) {
  if (WindowInput *const input = input_of(window))
    input->wheel(static_cast<float>(x), static_cast<float>(y));
}

void on_focus(GLFWwindow *window, int focused) {
  if (WindowInput *const input = input_of(window))
    input->focus(focused == GLFW_TRUE);
}

} // namespace

// GLFW's window, the gamepad as the poll before read it, and where the window was before
// it filled the monitor.
struct Window::Held {
  struct Placed {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
  };
  GLFWwindow *window = nullptr;
  GLFWgamepadstate pad = resting();
  Placed placed;
};

namespace {

// The first gamepad present, as GLFW maps it, handed on where it changed since the poll
// before: a button as a key, a stick as an axis from -1 to 1 each way, y down, and a
// trigger as one from 0, let go, to 1, as GLFW's -1 to 1 maps to it.
void poll_gamepad(GLFWgamepadstate &before, WindowInput &input) {
  // Read into its own state, as GLFW zeroes it before a read that fails, as one of a pad
  // unplugged meanwhile does.
  GLFWgamepadstate state = resting();
  for (int pad = GLFW_JOYSTICK_1; pad <= GLFW_JOYSTICK_LAST; ++pad)
    if (GLFWgamepadstate read{};
        glfwJoystickIsGamepad(pad) == GLFW_TRUE && glfwGetGamepadState(pad, &read)) {
      state = read;
      break;
    }
  for (std::size_t button = 0; button < gamepad_buttons.size(); ++button)
    if (state.buttons[button] != before.buttons[button])
      input.key(gamepad_buttons[button], state.buttons[button] == GLFW_PRESS);
  const auto moved = [&](int x, int y) {
    return state.axes[x] != before.axes[x] || state.axes[y] != before.axes[y];
  };
  if (moved(GLFW_GAMEPAD_AXIS_LEFT_X, GLFW_GAMEPAD_AXIS_LEFT_Y))
    input.axis(left_stick,
               state.axes[GLFW_GAMEPAD_AXIS_LEFT_X],
               state.axes[GLFW_GAMEPAD_AXIS_LEFT_Y]);
  if (moved(GLFW_GAMEPAD_AXIS_RIGHT_X, GLFW_GAMEPAD_AXIS_RIGHT_Y))
    input.axis(right_stick,
               state.axes[GLFW_GAMEPAD_AXIS_RIGHT_X],
               state.axes[GLFW_GAMEPAD_AXIS_RIGHT_Y]);
  const auto pulled = [&](int trigger) { return (state.axes[trigger] + 1.0f) / 2.0f; };
  for (const auto &[trigger, name] :
       {std::pair{GLFW_GAMEPAD_AXIS_LEFT_TRIGGER, left_trigger},
        std::pair{GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER, right_trigger}})
    if (state.axes[trigger] != before.axes[trigger])
      input.axis(name, pulled(trigger), 0.0f);
  before = state;
}

} // namespace

Desktop::Desktop() {
  // GLFW then finds Vulkan through the loader vulpen links, not a second one.
  glfwInitVulkanLoader(vkGetInstanceProcAddr);
  if (!glfwInit())
    glfw_failed("glfwInit");
}

Desktop::~Desktop() {
  glfwTerminate();
}

void Desktop::poll() const {
  glfwPollEvents();
}

Window::Window(const Desktop &, const std::string &title, VkExtent2D size)
    : _held(std::make_unique<Held>()) {
  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
  // It fills the screen as it opens, as an editor does; size is what it is restored to.
  glfwWindowHint(GLFW_MAXIMIZED, GLFW_TRUE);
  glfwWindowHintString(GLFW_WAYLAND_APP_ID, app_id);
  glfwWindowHintString(GLFW_X11_CLASS_NAME, app_id);
  glfwWindowHintString(GLFW_X11_INSTANCE_NAME, app_id);
  _held->window = glfwCreateWindow(static_cast<int>(size.width),
                                   static_cast<int>(size.height),
                                   title.c_str(),
                                   nullptr,
                                   nullptr);
  if (!_held->window)
    glfw_failed("glfwCreateWindow");
  glfwSetKeyCallback(_held->window, on_key);
  glfwSetCharCallback(_held->window, on_text);
  glfwSetCursorPosCallback(_held->window, on_pointer);
  glfwSetMouseButtonCallback(_held->window, on_button);
  glfwSetScrollCallback(_held->window, on_wheel);
  glfwSetWindowFocusCallback(_held->window, on_focus);
}

Window::~Window() {
  glfwDestroyWindow(_held->window);
}

void Window::title(const std::string &title) const {
  glfwSetWindowTitle(_held->window, title.c_str());
}

// On the monitor it is on most, the primary as GLFW knows no other way; back where and
// as large as it was.
void Window::fullscreen(bool fills) const {
  const bool fills_now = glfwGetWindowMonitor(_held->window) != nullptr;
  if (fills == fills_now)
    return;
  if (fills) {
    glfwGetWindowPos(_held->window, &_held->placed.x, &_held->placed.y);
    glfwGetWindowSize(_held->window, &_held->placed.width, &_held->placed.height);
    GLFWmonitor *const monitor = glfwGetPrimaryMonitor();
    const GLFWvidmode *const mode = monitor ? glfwGetVideoMode(monitor) : nullptr;
    if (!mode)
      throw std::runtime_error("the desktop names no monitor to fill");
    glfwSetWindowMonitor(
        _held->window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
  } else {
    glfwSetWindowMonitor(_held->window,
                         nullptr,
                         _held->placed.x,
                         _held->placed.y,
                         _held->placed.width,
                         _held->placed.height,
                         GLFW_DONT_CARE);
  }
}

// Hidden and held in the window, the pointer moves without end, as a camera that turns
// by it wants; raw where the desktop offers it, so no acceleration bends the moves.
void Window::lock_pointer(bool locked) const {
  glfwSetInputMode(
      _held->window, GLFW_CURSOR, locked ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
  if (glfwRawMouseMotionSupported() == GLFW_TRUE)
    glfwSetInputMode(
        _held->window, GLFW_RAW_MOUSE_MOTION, locked ? GLFW_TRUE : GLFW_FALSE);
}

bool Window::poll(WindowInput &input) const {
  glfwSetWindowUserPointer(_held->window, &input);
  glfwPollEvents();
  glfwSetWindowUserPointer(_held->window, nullptr);
  poll_gamepad(_held->pad, input);
  const bool asked = glfwWindowShouldClose(_held->window) == GLFW_TRUE;
  glfwSetWindowShouldClose(_held->window, GLFW_FALSE);
  return !asked;
}

void Window::wait(WindowInput &input, std::chrono::nanoseconds most) const {
  glfwSetWindowUserPointer(_held->window, &input);
  glfwWaitEventsTimeout(std::chrono::duration<double>(most).count());
  glfwSetWindowUserPointer(_held->window, nullptr);
}

VkExtent2D Window::size() const {
  int width = 0;
  int height = 0;
  glfwGetFramebufferSize(_held->window, &width, &height);
  return {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)};
}

std::string Window::clipboard() const {
  const char *const text = glfwGetClipboardString(_held->window);
  if (!text)
    glfwGetError(nullptr); // an empty clipboard is no failure a later call should report
  return text ? text : "";
}

void Window::copy(const std::string &text) const {
  glfwGetError(nullptr); // an earlier call's, which is not this one's to report
  glfwSetClipboardString(_held->window, text.c_str());
  if (const char *refused = nullptr; glfwGetError(&refused) != GLFW_NO_ERROR)
    fail("the desktop did not take the text copied: {}", refused);
}

VkSurfaceKHR Window::surface(VkInstance instance) const {
  VkSurfaceKHR surface = VK_NULL_HANDLE;
  if (glfwCreateWindowSurface(instance, _held->window, nullptr, &surface) != VK_SUCCESS)
    glfw_failed("glfwCreateWindowSurface");
  return surface;
}

} // namespace VP
