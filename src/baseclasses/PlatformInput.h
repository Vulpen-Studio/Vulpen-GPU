#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace VP {

// What the platform files share of a window's input: the names it gives what a person
// presses, the same on every system, so a line typed on one presses the same key where
// it runs on another (V08), and a binding a view names loads on each. A key that prints a
// character goes by that character instead (key_named, Platform.cpp).

// "Therefore the Lord himself shall give you a sign; Behold, a virgin shall conceive, and
// bear a son, and shall call his name Immanuel." Isaiah 7:14

// The keys a layout prints no character for, then F1 to F12.
inline constexpr auto unprinted_keys = std::to_array<std::string_view>({
    "space", "enter", "escape",  "tab",  "backspace", "insert",    "delete",
    "left",  "right", "up",      "down", "page_up",   "page_down", "home",
    "end",   "shift", "control", "alt",  "super",
});
inline constexpr auto function_keys = std::to_array<std::string_view>(
    {"f1", "f2", "f3", "f4", "f5", "f6", "f7", "f8", "f9", "f10", "f11", "f12"});
// The pointer's buttons, and a gamepad's, as keys, each in GLFW's order, so a part binds
// a gamepad's as it binds keys; then its sticks and triggers, as axes.
inline constexpr auto pointer_buttons =
    std::to_array<std::string_view>({"left", "right", "middle"});
inline constexpr auto gamepad_buttons = std::to_array<std::string_view>({
    "gamepad_a",
    "gamepad_b",
    "gamepad_x",
    "gamepad_y",
    "gamepad_left_bumper",
    "gamepad_right_bumper",
    "gamepad_back",
    "gamepad_start",
    "gamepad_guide",
    "gamepad_left_thumb",
    "gamepad_right_thumb",
    "gamepad_dpad_up",
    "gamepad_dpad_right",
    "gamepad_dpad_down",
    "gamepad_dpad_left",
});
inline constexpr std::string_view left_stick = "gamepad_left";
inline constexpr std::string_view right_stick = "gamepad_right";
inline constexpr std::string_view left_trigger = "gamepad_left_trigger";
inline constexpr std::string_view right_trigger = "gamepad_right_trigger";

// A character as UTF-8, as a window hands typed text on.
std::string utf8(std::uint32_t point);

} // namespace VP
