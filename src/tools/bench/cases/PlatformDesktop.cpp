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

  // What GLFW calls on a key, typed text, the pointer, a button, the wheel and the
  // focus, called here as GLFW would on the bench's own window, which Xvfb sends no
  // input: a key or a button past its list hands on nothing and reads past no list's
  // end, and with no input set, as between polls, each hands on nothing. Then a
  // gamepad's changes since the poll before, from a pad held to one at rest, as one
  // unplugged reads.
  bench.check("PlatformDesktop.cpp/what GLFW hands on", [](Rows &rows) {
    on_window(rows, [&](Gpu &, const Window &window) {
      GLFWwindow *const handle = handle_of(window);
      struct Said final : WindowInput {
        std::string said;
        void key(std::string_view name, bool down) override {
          said += std::format(" key {} {}", name, down);
        }
        void text(std::string_view typed) override {
          said += " text " + escaped(typed);
        }
        void pointer(float x, float y) override {
          said += std::format(" pointer {} {}", x, y);
        }
        void button(std::string_view name, bool down) override {
          said += std::format(" button {} {}", name, down);
        }
        void wheel(float x, float y) override {
          said += std::format(" wheel {} {}", x, y);
        }
        void focus(bool gained) override {
          said += std::format(" focus {}", gained);
        }
        void axis(std::string_view name, float x, float y) override {
          said += std::format(" axis {} {} {}", name, x, y);
        }
      } input;
      const auto handed = [&](auto &&call) {
        input.said.clear();
        call();
        return input.said.empty() ? std::string(" nothing") : input.said;
      };
      const auto events = [&](std::string_view with) {
        for (const int key : {GLFW_KEY_LEFT_SHIFT,
                              GLFW_KEY_F1,
                              GLFW_KEY_F1 + static_cast<int>(function_keys.size()) - 1,
                              GLFW_KEY_F1 + static_cast<int>(function_keys.size()),
                              GLFW_KEY_LAST})
          for (const int action : {GLFW_PRESS, GLFW_RELEASE})
            rows.row(
                std::format("{}, key {} action {} ->{}", with, key, action, handed([&] {
                              on_key(handle, key, 0, action, 0);
                            })));
        for (const int button : {-1,
                                 GLFW_MOUSE_BUTTON_LEFT,
                                 GLFW_MOUSE_BUTTON_MIDDLE,
                                 static_cast<int>(pointer_buttons.size()),
                                 GLFW_MOUSE_BUTTON_LAST})
          for (const int action : {GLFW_PRESS, GLFW_RELEASE})
            rows.row(std::format(
                "{}, button {} action {} ->{}", with, button, action, handed([&] {
                  on_button(handle, button, action, 0);
                })));
        rows.row(std::format(
            "{}, text e9 ->{}", with, handed([&] { on_text(handle, 0xe9); })));
        rows.row(std::format("{}, pointer 12.5 40 ->{}", with, handed([&] {
                               on_pointer(handle, 12.5, 40);
                             })));
        rows.row(std::format(
            "{}, wheel 0.5 -1 ->{}", with, handed([&] { on_wheel(handle, 0.5, -1); })));
        for (const int focused : {GLFW_TRUE, GLFW_FALSE})
          rows.row(std::format("{}, focus {} ->{}", with, focused, handed([&] {
                                 on_focus(handle, focused);
                               })));
      };
      glfwSetWindowUserPointer(handle, &input);
      events("an input set");
      glfwSetWindowUserPointer(handle, nullptr);
      events("no input set");
      // One stick moved along x alone and the other along y alone, so either move tells.
      GLFWgamepadstate before = resting();
      before.buttons[GLFW_GAMEPAD_BUTTON_A] = GLFW_PRESS;
      before.axes[GLFW_GAMEPAD_AXIS_LEFT_X] = 0.5f;
      before.axes[GLFW_GAMEPAD_AXIS_RIGHT_Y] = -1.0f;
      before.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER] = 1.0f;
      rows.row("a pad held, then none present ->" +
               handed([&] { poll_gamepad(before, input); }));
      rows.row("the poll after ->" + handed([&] { poll_gamepad(before, input); }));
    });
  });
  takes_the_main_thread(bench, "PlatformDesktop.cpp/what GLFW hands on");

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
