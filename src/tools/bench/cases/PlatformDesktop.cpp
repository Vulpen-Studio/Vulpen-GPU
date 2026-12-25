#include "baseclasses/PlatformDesktop.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Gpu.h"
#include "tools/bench/Worlds.h"

#include <chrono>
#include <format>
#include <string>
#include <string_view>
#include <vector>

// baseclasses/PlatformDesktop.cpp, the desktop's window through GLFW: a gamepad at rest,
// and a window on Xvfb's display, which no person sees, each call read back from GLFW.

namespace VP::bench {

// The window's own GLFW handle, so a row reads back what a call set on it: its title,
// its monitor, its cursor's mode.
struct WindowHeld {
  template <class F> friend void reach(WindowHeld, F &&);
};
template struct Reached<WindowHeld, &Window::_held>;

GLFWwindow *handle_of(const Window &window) {
  GLFWwindow *handle = nullptr;
  reach(WindowHeld{}, [&](auto held) { handle = (window.*held)->window; });
  return handle;
}

// "done", or what the call threw.
template <class F> std::string said(F &&call) {
  try {
    call();
    return "done";
  } catch (...) {
    return thrown();
  }
}

void cases(Bench &bench) {
  // A gamepad at rest, as none present reads too: no button down, its sticks centered
  // and its triggers let go, which GLFW reads as -1.
  bench.check("PlatformDesktop.cpp/resting", [](Rows &rows) {
    const GLFWgamepadstate state = resting();
    std::string pressed;
    for (const unsigned char button : state.buttons)
      pressed += std::to_string(button);
    std::string axes;
    for (const float axis : state.axes)
      axes += std::format(" {}", axis);
    rows.row(std::format("buttons {}; axes{}", pressed, axes));
  });
  // A window's title, filling the monitor and back, the pointer held and let go, and a
  // poll with no gamepad present, each read back from GLFW's own handle.
  bench.check("PlatformDesktop.cpp/Window, its desktop calls", [](Rows &rows) {
    on_window(rows, [&](Gpu &, const Window &window) {
      GLFWwindow *const handle = handle_of(window);
      window.title("a title, é");
      rows.row("title -> " + escaped(glfwGetWindowTitle(handle)));
      const auto placed = [&] {
        return std::format("on a monitor {}, size {}x{}",
                           glfwGetWindowMonitor(handle) != nullptr,
                           window.size().width,
                           window.size().height);
      };
      // Each call made before what it changed is read back, as a format's arguments are
      // evaluated in no set order.
      for (const bool fills : {true, true, false, false}) {
        const std::string done = said([&] { window.fullscreen(fills); });
        rows.row(std::format("fullscreen {} -> {}; {}", fills, done, placed()));
      }
      for (const bool locked : {true, false}) {
        window.lock_pointer(locked);
        const int mode = glfwGetInputMode(handle, GLFW_CURSOR);
        rows.row(std::format("lock_pointer {} -> cursor {}, raw motion {} (offered {})",
                             locked,
                             mode == GLFW_CURSOR_DISABLED ? std::string("disabled")
                             : mode == GLFW_CURSOR_NORMAL ? std::string("normal")
                                                          : std::to_string(mode),
                             glfwGetInputMode(handle, GLFW_RAW_MOUSE_MOTION),
                             glfwRawMouseMotionSupported()));
      }
      struct Counted final : WindowInput {
        std::vector<std::string> said;
        void key(std::string_view name, bool down) override {
          said.push_back(std::format("key {} {}", name, down));
        }
        void text(std::string_view) override {}
        void pointer(float, float) override {}
        void button(std::string_view, bool) override {}
        void wheel(float, float) override {}
        void focus(bool) override {}
        void axis(std::string_view name, float x, float y) override {
          said.push_back(std::format("axis {} {} {}", name, x, y));
        }
      } input;
      // poll hands on the gamepad's changes after the window's events (poll_gamepad).
      window.poll(input);
      window.poll(input);
      rows.row(std::format("two polls, no gamepad present -> {} keys or axes handed on",
                           input.said.size()));
    });
  });
  takes_the_main_thread(bench, "PlatformDesktop.cpp/Window, its desktop calls");

  // A window on Xvfb's display, which no person sees: its size as made, the clipboard
  // through it, and a poll with nothing sent.
  bench.check("PlatformDesktop.cpp/Window", [](Rows &rows) {
    on_window(rows, [&](Gpu &, const Window &window) {
      rows.row(std::format(
          "made 640x480 -> size {}x{}", window.size().width, window.size().height));
      window.copy("copied é");
      rows.row("copy, then clipboard -> " + escaped(window.clipboard()));
      struct Quiet final : WindowInput {
        std::size_t events = 0;
        void key(std::string_view, bool) override {
          ++events;
        }
        void text(std::string_view) override {
          ++events;
        }
        void pointer(float, float) override {
          ++events;
        }
        void button(std::string_view, bool) override {
          ++events;
        }
        void wheel(float, float) override {
          ++events;
        }
        void focus(bool) override {
          ++events;
        }
        void axis(std::string_view, float, float) override {
          ++events;
        }
      } input;
      const bool open = window.poll(input);
      rows.row(std::format("poll with nothing sent -> open {}", open));
      // Until the desktop sends something, or the time it was given.
      const auto waited = [&](std::chrono::milliseconds most) {
        const auto from = std::chrono::steady_clock::now();
        window.wait(input, most);
        return std::chrono::steady_clock::now() - from;
      };
      // The runs of the other contexts share the display, and each window they open or
      // close sends this one something, so the wait is asked again until they are done.
      constexpr std::chrono::milliseconds most(100);
      const auto quiet_by = std::chrono::steady_clock::now() + std::chrono::seconds(10);
      bool whole = false;
      while (!whole && std::chrono::steady_clock::now() < quiet_by)
        whole = waited(most) >= most;
      rows.row(std::format("wait with nothing sent -> as long as given {}", whole));
      glfwPostEmptyEvent();
      rows.row(std::format("wait with an event sent -> at once {}",
                           waited(std::chrono::seconds(20)) < std::chrono::seconds(10)));
      glfwSetWindowShouldClose(handle_of(window), GLFW_TRUE);
      waited(std::chrono::milliseconds(1));
      const bool kept = !window.poll(input);
      const bool after = !window.poll(input);
      rows.row(std::format("closed as it waits -> the next poll says so {}, the one "
                           "after {}",
                           kept,
                           after));
    });
  });
  takes_the_main_thread(bench, "PlatformDesktop.cpp/Window");
}

} // namespace VP::bench
