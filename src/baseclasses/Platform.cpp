// The platform: every call to the OS and to GLFW (RA01). It runs past 800 lines (CPP12),
// as the files, the terminal, processes, the window and its input, and how a module
// loads differ by system, and each system's branch reads best beside the other's.
#include "baseclasses/Platform.h"

#include "baseclasses/Fail.h"

#include <GLFW/glfw3.h>
#define SOKOL_AUDIO_IMPL
#include <sokol_audio.h>
#include <time.h>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <cxxabi.h>
#include <dlfcn.h>
#include <execinfo.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <charconv>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <ranges>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace VP {

namespace {

// "Look unto me, and be ye saved, all the ends of the earth: for I am God, and there is
// none else." Isaiah 45:22

constexpr std::size_t input_chunk = 4096;  // bytes of standard input one read takes
constexpr std::size_t common_columns = 80; // as a terminal starts
// At most this much input a frame, so input that never pauses cannot hold a frame.
constexpr std::size_t input_per_call = 16 * input_chunk;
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
constexpr std::array<std::string_view, 12> function_keys{
    "f1", "f2", "f3", "f4", "f5", "f6", "f7", "f8", "f9", "f10", "f11", "f12"};
// GLFW_MOUSE_BUTTON_LEFT, RIGHT and MIDDLE, in that order.
constexpr std::array<std::string_view, 3> buttons{"left", "right", "middle"};
// A gamepad's buttons, as keys, in GLFW's order of GLFW_GAMEPAD_BUTTON_A on, so a part
// binds them as it binds keys; and its sticks and triggers, as axes, by GLFW's names.
constexpr std::array<std::string_view, GLFW_GAMEPAD_BUTTON_LAST + 1> gamepad_buttons{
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
    "gamepad_dpad_left"};
constexpr std::string_view left_stick = "gamepad_left";
constexpr std::string_view right_stick = "gamepad_right";
constexpr std::string_view left_trigger = "gamepad_left_trigger";
constexpr std::string_view right_trigger = "gamepad_right_trigger";

// A gamepad at rest, as none present reads too: no button down, its sticks centered and
// its triggers let go, which GLFW reads as -1, so a pad unplugged lets go of all.
GLFWgamepadstate resting() {
  GLFWgamepadstate state{};
  state.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER] = -1.0f;
  state.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER] = -1.0f;
  return state;
}
// UTF-8 (RFC 3629): a character past ASCII takes a first byte that marks how many bytes
// follow it, each carrying six more bits of the character.
constexpr std::uint32_t ascii_end = 0x80;
constexpr std::uint32_t continuation = 0x80;
constexpr std::uint32_t continuation_bits = 6;
constexpr std::uint32_t continuation_mask = (1u << continuation_bits) - 1;
// By the character's length in bytes: the largest it holds, and its first byte's mark.
constexpr std::array<std::uint32_t, 3> length_ends{0x800, 0x10000, 0x110000};
constexpr std::array<std::uint32_t, 3> first_marks{0xC0, 0xE0, 0xF0};
// U+FFFD stands for a point past Unicode's last, or half of a UTF-16 pair, neither of
// which UTF-8 can write and only a malformed string from an input method hands on.
constexpr std::uint32_t replacement = 0xFFFD;
constexpr std::uint32_t surrogates_begin = 0xD800;
constexpr std::uint32_t surrogates_end = 0xE000;

std::size_t utf8_length(unsigned char first) {
  if (first < ascii_end)
    return 1;
  const auto mark = std::ranges::find_if(first_marks, [&](std::uint32_t marked) {
    return (first & (marked | marked >> 1)) == marked;
  });
  // A byte that only continues a character starts none.
  return mark == first_marks.end()
             ? 0
             : 2 + static_cast<std::size_t>(mark - first_marks.begin());
}

std::string utf8(std::uint32_t point) {
  if (point < ascii_end)
    return std::string(1, static_cast<char>(point));
  if (point >= length_ends.back() ||
      (point >= surrogates_begin && point < surrogates_end))
    point = replacement;
  const auto end = std::ranges::find_if(
      length_ends, [&](std::uint32_t largest) { return point < largest; });
  const auto extra = static_cast<std::size_t>(end - length_ends.begin()) + 1;
  std::string text(extra + 1, '\0');
  for (std::size_t at = extra; at > 0; --at, point >>= continuation_bits)
    text[at] = static_cast<char>(continuation | (point & continuation_mask));
  text[0] = static_cast<char>(first_marks[extra - 1] | point);
  return text;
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
  if (input && button >= 0 && button < static_cast<int>(buttons.size()))
    input->button(buttons[static_cast<std::size_t>(button)], action == GLFW_PRESS);
}

void on_wheel(GLFWwindow *window, double x, double y) {
  if (WindowInput *const input = input_of(window))
    input->wheel(static_cast<float>(x), static_cast<float>(y));
}

void on_focus(GLFWwindow *window, int focused) {
  if (WindowInput *const input = input_of(window))
    input->focus(focused == GLFW_TRUE);
}

// The folder a file goes in, made when missing; one that cannot be made is left for the
// file's own open to name.
void make_folder_of(const std::filesystem::path &file) {
  std::error_code failed;
  if (file.has_parent_path())
    std::filesystem::create_directories(file.parent_path(), failed);
}

} // namespace

// Its message where the build keeps them, else its number, each a value that outlives
// the run; atomic, as the device's thread sets them while the caller's reads.
struct SpeakersTrouble {
  std::atomic<const char *> message{nullptr};
  std::atomic<std::uint32_t> item{0};
  std::atomic<bool> fresh{false};
};

namespace {

constexpr std::uint32_t sokol_information = 3; // sokol_audio's level past the problems
// The frames sokol_audio hands the device at a time. Its buffer holds whole packets, and
// its queue two buffers: the device reads a whole buffer at once, which a queue of one
// would hold only when full, and a run gone ahead of the device drops samples rather
// than lags further. The queue fits sokol_audio's ring, whatever the frame rate.
constexpr std::uint32_t packet_frames = 128;
constexpr std::uint32_t queued_buffers = 2;
constexpr std::uint32_t most_packets = (SAUDIO_RING_MAX_SLOTS - 1) / queued_buffers;

void on_sokol(const char *,
              std::uint32_t level,
              std::uint32_t item,
              const char *message,
              std::uint32_t,
              const char *,
              void *user) {
  if (level >= sokol_information)
    return;
  SpeakersTrouble &trouble = *static_cast<SpeakersTrouble *>(user);
  trouble.message.store(message);
  trouble.item.store(item);
  trouble.fresh.store(true);
}

} // namespace

Speakers::Speakers(std::uint32_t rate, std::uint32_t channels, std::uint32_t buffered)
    : _trouble(std::make_unique<SpeakersTrouble>()), _channels(channels) {
  // sokol_audio opens one channel where none is asked, and play divides by them.
  if (channels == 0)
    fail("a sound output of no channels plays nothing");
  const std::uint32_t packets =
      std::min((buffered + packet_frames - 1) / packet_frames, most_packets);
  const saudio_desc desc{.sample_rate = static_cast<int>(rate),
                         .num_channels = static_cast<int>(channels),
                         .buffer_frames = static_cast<int>(packets * packet_frames),
                         .packet_frames = static_cast<int>(packet_frames),
                         .num_packets = static_cast<int>(packets * queued_buffers),
                         .logger = {.func = on_sokol, .user_data = _trouble.get()}};
  saudio_setup(&desc);
  if (!saudio_isvalid()) {
    const std::string why = trouble();
    saudio_shutdown();
    fail("the system's sound output did not open{}{}", why.empty() ? "" : ": ", why);
  }
  if (const int plays = saudio_sample_rate(); plays != static_cast<int>(rate)) {
    saudio_shutdown();
    fail("the sound output plays {} Hz, not the {} Hz frames make", plays, rate);
  }
}

Speakers::~Speakers() {
  saudio_shutdown();
}

bool Speakers::heard() {
#if defined(SOKOL_DUMMY_BACKEND)
  return false;
#else
  return true;
#endif
}

std::uint32_t Speakers::buffered() const {
  return static_cast<std::uint32_t>(saudio_buffer_frames());
}

// A frame of no samples, as a rate past the sample rate makes some, pushes none, which
// sokol_audio would refuse.
void Speakers::play(std::span<const float> samples) const {
  if (samples.size() < _channels)
    return;
  saudio_push(samples.data(), static_cast<int>(samples.size() / _channels));
}

std::string Speakers::trouble() const {
  if (!_trouble->fresh.exchange(false))
    return {};
  const char *const message = _trouble->message.load();
  return message ? message : std::format("sokol_audio's item {}", _trouble->item.load());
}

// A name of the table, or one printable character, as a layout's key prints it without
// shift, as glfwGetKeyName gives it, so a letter is lower case.
bool key_named(std::string_view name) {
  return std::ranges::find(named_keys, name, &decltype(named_keys)::value_type::second) !=
             named_keys.end() ||
         std::ranges::find(function_keys, name) != function_keys.end() ||
         std::ranges::find(gamepad_buttons, name) != gamepad_buttons.end() ||
         (!name.empty() && static_cast<unsigned char>(name.front()) > ' ' &&
          (name.front() < 'A' || name.front() > 'Z') &&
          name.size() == utf8_length(static_cast<unsigned char>(name.front())));
}

#ifdef _WIN32

namespace {

constexpr DWORD longest_path = 32767; // in UTF-16 units, with long paths enabled

std::system_error last_error(const std::string &what) {
  return {static_cast<int>(GetLastError()), std::system_category(), what};
}

// One per process and module, so two runs of one build never share a copy.
std::filesystem::path loaded_copy(const std::filesystem::path &file) {
  return std::filesystem::temp_directory_path() /
         std::format("vulpen-{}-{:016x}{}",
                     GetCurrentProcessId(),
                     std::filesystem::hash_value(file),
                     file.extension().string());
}

// Beside a copy, the file it was copied from, which a crash's frames name in its place,
// as Linux's name the build's own module.
constexpr std::string_view copied_from_suffix = ".from";
constexpr std::size_t process_digits = 9; // at most, in a copy's name; no id has more

std::filesystem::path copied_from(const std::filesystem::path &copy) {
  return std::filesystem::path(copy).concat(copied_from_suffix);
}

// The process a copy's name, or its .from's, says made it; none for another file.
std::optional<DWORD> made_by(std::wstring_view name) {
  constexpr std::wstring_view prefix = L"vulpen-";
  if (!name.starts_with(prefix))
    return std::nullopt;
  name.remove_prefix(prefix.size());
  const std::size_t digits = name.find_first_not_of(L"0123456789");
  if (digits == 0 || digits > process_digits || digits == std::wstring_view::npos ||
      name[digits] != L'-')
    return std::nullopt;
  std::array<char, process_digits> id{};
  for (std::size_t at = 0; at < digits; ++at)
    id[at] = static_cast<char>(name[at]);
  DWORD process = 0;
  if (std::from_chars(id.data(), id.data() + digits, process).ec != std::errc{})
    return std::nullopt;
  return process;
}

// Whether the process of that id runs; one a person may not open runs too.
bool running(DWORD process) {
  const HANDLE handle = OpenProcess(SYNCHRONIZE, FALSE, process);
  if (handle == nullptr)
    return GetLastError() == ERROR_ACCESS_DENIED;
  const bool runs = WaitForSingleObject(handle, 0) == WAIT_TIMEOUT;
  CloseHandle(handle);
  return runs;
}

// The copies earlier runs left, and their .from: a run removes its own as each Library
// goes, but not one the OS still maps then, as a thread its module started keeps it, nor
// any once the run crashed. A copy's name says which process made it, so one whose
// process ended is no one's. Looked for at each load, as nothing may keep that it was
// done (C13).
void remove_left(const std::filesystem::path &folder) {
  WIN32_FIND_DATAW found{};
  const HANDLE search = FindFirstFileW((folder / L"vulpen-*").c_str(), &found);
  if (search == INVALID_HANDLE_VALUE)
    return;
  do {
    const std::optional<DWORD> process = made_by(found.cFileName);
    if (process && *process != GetCurrentProcessId() && !running(*process)) {
      std::error_code held; // one some process still maps stays, for a later load
      std::filesystem::remove(folder / found.cFileName, held);
    }
  } while (FindNextFileW(search, &found));
  FindClose(search);
}

// A scanner, as Defender, opens a file just written, and a reader may hold the file it
// replaces; either keeps it from being renamed over the other for a moment, so a save
// tries again a while before it fails.
constexpr DWORD rename_retry = 10; // milliseconds between tries
constexpr int rename_tries = 50;   // half a second in all

void rename_over(const std::filesystem::path &from,
                 const std::filesystem::path &to,
                 std::error_code &failed) {
  for (int tried = 1;; ++tried) {
    std::filesystem::rename(from, to, failed);
    const bool held = failed.category() == std::system_category() &&
                      (failed.value() == ERROR_SHARING_VIOLATION ||
                       failed.value() == ERROR_ACCESS_DENIED);
    if (!held || tried == rename_tries)
      return;
    Sleep(rename_retry);
  }
}

bool writable(const std::filesystem::path &file) {
  constexpr int may_write = 2; // _waccess's own number for it, which no header names
  return _waccess(file.c_str(), may_write) == 0;
}

} // namespace

unsigned long process_id() {
  return GetCurrentProcessId();
}

void output_as_written() {
  for (FILE *const stream : std::array{stdout, stderr})
    if (const int file = _fileno(stream); file >= 0) { // -2: a program with no console
      std::fflush(stream);
      _setmode(file, _O_BINARY);
    }
}

std::filesystem::path Files::executable() {
  std::wstring file(longest_path, L'\0');
  const DWORD length = GetModuleFileNameW(nullptr, file.data(), longest_path);
  if (length == 0)
    throw last_error("GetModuleFileNameW");
  file.resize(length);
  return file;
}

std::tm local_time(std::time_t time) {
  std::tm local{};
  localtime_s(&local, &time);
  return local;
}

// Through the system's own call, as getenv is MSVC's deprecated one.
std::filesystem::path Files::user_folder(std::string_view program) {
  std::array<wchar_t, MAX_PATH> data{};
  const DWORD length =
      GetEnvironmentVariableW(L"APPDATA", data.data(), static_cast<DWORD>(data.size()));
  if (length == 0 || length >= data.size())
    throw last_error("APPDATA, the folder for a person's own files");
  return std::filesystem::path(std::wstring(data.data(), length)) / program;
}

namespace {

constexpr std::size_t registry_text_size = 256;
constexpr int first_windows_11_build = 22000;

// A text value the registry holds under the machine's key, without the blanks around it,
// as a CPU pads its name to a fixed length; empty when it holds none.
std::string registry_text(const char *key, const char *value) {
  std::array<char, registry_text_size> text{};
  DWORD size = static_cast<DWORD>(text.size());
  if (RegGetValueA(
          HKEY_LOCAL_MACHINE, key, value, RRF_RT_REG_SZ, nullptr, text.data(), &size) !=
      ERROR_SUCCESS)
    return {};
  const std::string_view held = text.data();
  const std::size_t start = held.find_first_not_of(' ');
  if (start == std::string_view::npos)
    return {};
  return std::string(held.substr(start, held.find_last_not_of(' ') - start + 1));
}

// Windows 11 keeps Windows 10 as its product name; its build, 22000 and on, tells them
// apart.
std::string windows_name(const char *version, std::string_view build) {
  constexpr std::string_view ten = "Windows 10";
  std::string name = registry_text(version, "ProductName");
  int number = 0;
  const bool parsed =
      std::from_chars(build.data(), build.data() + build.size(), number).ec ==
      std::errc{};
  if (parsed && number >= first_windows_11_build && name.starts_with(ten))
    name.replace(0, ten.size(), "Windows 11");
  return name;
}

} // namespace

std::string describe_machine() {
  constexpr const char *version = "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
  constexpr const char *processor = "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0";
  SYSTEM_INFO system{};
  GetNativeSystemInfo(&system);
  MEMORYSTATUSEX memory{.dwLength = sizeof(MEMORYSTATUSEX)};
  GlobalMemoryStatusEx(&memory);
  const std::string_view architecture =
      system.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64   ? "arm64"
      : system.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64 ? "x86_64"
                                                                      : "x86";
  const std::string build = registry_text(version, "CurrentBuildNumber");
  return std::format("{} {} build {} {}; {} with {} threads; {:.1f} GiB of memory",
                     windows_name(version, build),
                     registry_text(version, "DisplayVersion"),
                     build,
                     architecture,
                     registry_text(processor, "ProcessorNameString"),
                     system.dwNumberOfProcessors,
                     static_cast<double>(memory.ullTotalPhys) / bytes_per_gib);
}

// MSVC's typeid names a class with its key, as struct Count, the unnamed namespace as
// `anonymous namespace', and packs a template's arguments; spelt as GCC and Clang spell
// them, a type reads alike on every system, and as code writes it.
std::string type_name(const char *name) {
  std::string text = name;
  for (const std::string_view key : {"struct ", "class ", "union ", "enum "})
    for (std::size_t at = text.find(key); at != std::string::npos;
         at = text.find(key, at))
      if (at > 0 && (std::isalnum(static_cast<unsigned char>(text[at - 1])) != 0 ||
                     text[at - 1] == '_'))
        at += key.size();
      else
        text.erase(at, key.size());
  constexpr std::string_view unnamed = "`anonymous namespace'";
  for (std::size_t at = text.find(unnamed); at != std::string::npos;
       at = text.find(unnamed, at))
    text.replace(at, unnamed.size(), "(anonymous namespace)");
  for (std::size_t at = text.find(','); at != std::string::npos;
       at = text.find(',', at + 1))
    if (text[at + 1] != ' ')
      text.insert(at + 1, " ");
  return text;
}

namespace {

constexpr DWORD console_records = 64; // input events a read takes at most

// The characters typed at a console so far, as UTF-8, without waiting: a key pressed, as
// often as it repeats, among them the escape sequence a key past text sends in VT input
// mode, as a Unix terminal does; nothing for a key let go, the mouse or the window.
std::string console_input(HANDLE in) {
  std::wstring typed;
  std::array<INPUT_RECORD, console_records> records{};
  DWORD waiting = 0;
  while (typed.size() < input_per_call && GetNumberOfConsoleInputEvents(in, &waiting) &&
         waiting > 0) {
    DWORD got = 0;
    if (!ReadConsoleInputW(in, records.data(), std::min(waiting, console_records), &got))
      break;
    for (DWORD at = 0; at < got; ++at) {
      if (records[at].EventType != KEY_EVENT)
        continue;
      const KEY_EVENT_RECORD &key = records[at].Event.KeyEvent;
      if (key.bKeyDown && key.uChar.UnicodeChar != 0)
        typed.append(key.wRepeatCount, key.uChar.UnicodeChar);
    }
  }
  if (typed.empty())
    return {};
  const auto units = static_cast<int>(typed.size());
  const int size =
      WideCharToMultiByte(CP_UTF8, 0, typed.data(), units, nullptr, 0, nullptr, nullptr);
  std::string text(static_cast<std::size_t>(size), '\0');
  WideCharToMultiByte(
      CP_UTF8, 0, typed.data(), units, text.data(), size, nullptr, nullptr);
  return text;
}

} // namespace

// A console's keys as they come, or a pipe or a file, which never makes a read wait.
std::optional<std::string> Terminal::input() {
  const HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
  if (typed())
    return console_input(in);
  DWORD available = static_cast<DWORD>(input_chunk);
  if (GetFileType(in) == FILE_TYPE_PIPE &&
      !PeekNamedPipe(in, nullptr, 0, nullptr, &available, nullptr))
    return std::nullopt; // the writer closed it
  available = std::min(available, static_cast<DWORD>(input_per_call));
  std::string text(available, '\0');
  DWORD got = 0;
  if (available != 0 &&
      (!ReadFile(in, text.data(), available, &got, nullptr) || got == 0))
    return std::nullopt;
  text.resize(got);
  return text;
}

// A console, as no pipe or file has a console mode, nor NUL, which reads as ended.
bool Terminal::typed() {
  DWORD mode = 0;
  return GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &mode) != 0;
}

std::size_t Terminal::columns() {
  CONSOLE_SCREEN_BUFFER_INFO shown{};
  return GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &shown)
             ? static_cast<std::size_t>(shown.srWindow.Right - shown.srWindow.Left + 1)
             : common_columns;
}

struct RawTerminal::Saved {
  DWORD input = 0;
  DWORD output = 0;
  bool shown = false; // standard output is a console, whose mode changed too
};

// Without line input, echo and processed input, which makes control with c a signal; with
// VT input, so a key past text sends the escape sequence a Unix terminal does. A console
// that shows the line typed takes the sequences that draw it, with colors or without.
RawTerminal::RawTerminal() : _saved(std::make_unique<Saved>()) {
  const HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
  const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
  constexpr DWORD cooked = ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT | ENABLE_PROCESSED_INPUT;
  if (!GetConsoleMode(in, &_saved->input))
    throw last_error("GetConsoleMode");
  if (!SetConsoleMode(in, (_saved->input & ~cooked) | ENABLE_VIRTUAL_TERMINAL_INPUT))
    throw last_error("SetConsoleMode");
  _saved->shown =
      GetConsoleMode(out, &_saved->output) &&
      SetConsoleMode(out, _saved->output | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
}

RawTerminal::~RawTerminal() {
  SetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), _saved->input);
  if (_saved->shown)
    SetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), _saved->output);
}

// A console shows ANSI colors once asked to; a pipe or a file has no console mode.
bool Terminal::colors() {
  const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
  DWORD mode = 0;
  return GetEnvironmentVariableW(L"NO_COLOR", nullptr, 0) <= 1 && // unset or empty
         GetConsoleMode(out, &mode) &&
         SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
}

Library::Library(const std::filesystem::path &file) : _copy(loaded_copy(file)) {
  remove_left(_copy.parent_path());
  std::filesystem::copy_file(
      file, _copy, std::filesystem::copy_options::overwrite_existing);
  // In UTF-8, as the log is; one not written leaves a crash naming the copy.
  const std::u8string from = file.u8string();
  std::ofstream(copied_from(_copy), std::ios::binary)
      .write(reinterpret_cast<const char *>(from.data()),
             static_cast<std::streamsize>(from.size()));
  _handle = LoadLibraryW(_copy.c_str());
  if (!_handle) {
    const std::system_error failure = last_error(file.string());
    std::error_code ignored; // the load's error is the one to report
    std::filesystem::remove(_copy, ignored);
    std::filesystem::remove(copied_from(_copy), ignored);
    throw failure;
  }
}

Library::~Library() {
  if (!_handle)
    return;
  FreeLibrary(static_cast<HMODULE>(_handle));
  // Fails while the OS still maps the copy, which the next load of the module reports,
  // and a load in a later run removes; its .from stays beside it until then.
  std::error_code mapped;
  if (std::filesystem::remove(_copy, mapped))
    std::filesystem::remove(copied_from(_copy), mapped);
}

void *Library::symbol(const char *name) const {
  return reinterpret_cast<void *>(GetProcAddress(static_cast<HMODULE>(_handle), name));
}

bool Library::mapped(const std::filesystem::path &file) {
  return GetModuleHandleW(loaded_copy(file).c_str()) != nullptr;
}

namespace {

constexpr DWORD lock_retry = 100; // milliseconds between tries of a lock another holds

// A word as a program's command line reads it back (CommandLineToArgvW): in quotes when
// it holds a blank or a quote, or always, each quote in it escaped, and the backslashes
// before a quote doubled, so a folder ending in one, as C:\repo\, keeps its closing
// quote.
template <class Letter>
std::basic_string<Letter> quoted(const std::basic_string<Letter> &word,
                                 bool always = false) {
  constexpr std::array<Letter, 4> specials{' ', '\t', '"', '\0'};
  if (!always && !word.empty() &&
      word.find_first_of(specials.data()) == std::basic_string<Letter>::npos)
    return word;
  std::basic_string<Letter> text(1, Letter('"'));
  std::size_t backslashes = 0;
  for (const Letter letter : word) {
    if (letter == Letter('\\')) {
      ++backslashes;
      continue;
    }
    text.append(letter == Letter('"') ? 2 * backslashes + 1 : backslashes, Letter('\\'));
    text.push_back(letter);
    backslashes = 0;
  }
  text.append(2 * backslashes, Letter('\\'));
  return text + Letter('"');
}

// A variable of the environment, empty where it is unset.
std::wstring environment(const wchar_t *name) {
  std::wstring value(GetEnvironmentVariableW(name, nullptr, 0), L'\0');
  value.resize(
      GetEnvironmentVariableW(name, value.data(), static_cast<DWORD>(value.size())));
  return value;
}

// The file a program's name stands for, found as cmd finds it: the name itself where it
// holds a folder, else in the working folder, then in each folder of the PATH in order;
// as named where it has an extension, then with each extension PATHEXT names. Empty where
// none holds it. Found here, as where.exe, a process of its own, took a quarter of a
// second of the frame that started a program.
std::filesystem::path on_path(const std::string &program) {
  const std::filesystem::path name(program);
  const std::wstring pathext = environment(L"PATHEXT");
  const std::wstring path = environment(L"PATH");
  std::vector<std::wstring> extensions;
  if (name.has_extension())
    extensions.emplace_back();
  for (const auto extension : std::views::split(pathext, L';'))
    if (!extension.empty())
      extensions.emplace_back(extension.begin(), extension.end());
  std::vector<std::filesystem::path> folders{
      name.has_parent_path() ? std::filesystem::path() : std::filesystem::current_path()};
  if (!name.has_parent_path())
    for (const auto folder : std::views::split(path, L';'))
      if (!folder.empty())
        folders.emplace_back(std::wstring(folder.begin(), folder.end()));
  for (const std::filesystem::path &folder : folders)
    for (const std::wstring &extension : extensions) {
      const std::filesystem::path file = folder / (name.native() + extension);
      // Not std::filesystem's status, which follows a link: an app execution alias, as
      // WindowsApps\python3.exe, is one it cannot follow, and CreateProcessW runs it.
      const DWORD attributes = GetFileAttributesW(file.c_str());
      if (attributes != INVALID_FILE_ATTRIBUTES &&
          !(attributes & FILE_ATTRIBUTE_DIRECTORY))
        return file;
    }
  return {};
}

// Whether a file is a program CreateProcessW runs itself, not a script cmd must run.
bool executable(const std::filesystem::path &file) {
  std::wstring extension = file.extension().native();
  std::ranges::transform(extension, extension.begin(), [](wchar_t letter) {
    return letter >= L'A' && letter <= L'Z' ? static_cast<wchar_t>(letter - L'A' + L'a')
                                            : letter;
  });
  return extension == L".exe" || extension == L".com";
}

// A process started by CreateProcessW with its streams on nul, the one handle it
// inherits, so it holds none of the files this process has open; whether it started,
// with the system's error left where not. std::system and cmd's start hand a process
// every handle that can be inherited, and the C runtime opens each file so: one a thread
// was saving as another started a build stayed open in the build till it ended, and the
// save failed on a file in use.
bool spawned(const std::filesystem::path &file,
             std::wstring line,
             DWORD flags,
             PROCESS_INFORMATION &started) {
  SIZE_T size = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
  std::vector<std::uint64_t> listed((size + sizeof(std::uint64_t) - 1) /
                                    sizeof(std::uint64_t));
  const auto list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(listed.data());
  if (!InitializeProcThreadAttributeList(list, 1, 0, &size))
    return false;
  SECURITY_ATTRIBUTES inherited{.nLength = sizeof(SECURITY_ATTRIBUTES),
                                .bInheritHandle = TRUE};
  HANDLE nul = CreateFileW(L"NUL",
                           GENERIC_READ | GENERIC_WRITE,
                           FILE_SHARE_READ | FILE_SHARE_WRITE,
                           &inherited,
                           OPEN_EXISTING,
                           0,
                           nullptr);
  STARTUPINFOEXW startup{.StartupInfo = {.cb = sizeof(STARTUPINFOEXW),
                                         .dwFlags = STARTF_USESTDHANDLES,
                                         .hStdInput = nul,
                                         .hStdOutput = nul,
                                         .hStdError = nul},
                         .lpAttributeList = list};
  const bool made = nul != INVALID_HANDLE_VALUE &&
                    UpdateProcThreadAttribute(list,
                                              0,
                                              PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                              &nul,
                                              sizeof(nul),
                                              nullptr,
                                              nullptr) &&
                    CreateProcessW(file.c_str(),
                                   line.data(),
                                   nullptr,
                                   nullptr,
                                   TRUE,
                                   EXTENDED_STARTUPINFO_PRESENT | flags,
                                   nullptr,
                                   nullptr,
                                   &startup.StartupInfo,
                                   &started);
  const DWORD error = made ? ERROR_SUCCESS : GetLastError();
  DeleteProcThreadAttributeList(list);
  if (nul != INVALID_HANDLE_VALUE)
    CloseHandle(nul);
  SetLastError(error);
  return made;
}

} // namespace

// cmd /c strips the first and the last quote from a line that starts with one. Through
// spawned(), so the command holds none of this process's files open while it runs, a
// build for minutes; in this process's console where it has one, so Ctrl+C ends the
// command with it, as under std::system. What the command says goes nowhere unless it
// names a file, as a build names its log. -1 where cmd cannot start.
int Shell::run(const std::string &command) {
  std::filesystem::path shell = environment(L"ComSpec");
  if (shell.empty())
    shell = on_path("cmd.exe");
  std::wstring line = quoted(shell.wstring());
  line.append(L" /c \"").append(std::filesystem::path(command).wstring()).append(L"\"");
  PROCESS_INFORMATION started{};
  if (!spawned(shell, std::move(line), 0, started))
    return -1;
  CloseHandle(started.hThread);
  WaitForSingleObject(started.hProcess, INFINITE);
  DWORD code = 0;
  const bool ended = GetExitCodeProcess(started.hProcess, &code);
  CloseHandle(started.hProcess);
  return ended ? static_cast<int>(code) : -1;
}

// The program starts by CreateProcessW and this returns at once: through cmd, where and
// start, each a process of its own, held the frame of each start a third of a second,
// and git marks starts one every two seconds. It opens no window, a console program's
// included, and is deaf to Ctrl+C, as a background job on Linux is; its streams go to
// nul, as there to /dev/null, the one handle it inherits, so it holds none of vulpen's
// open. A script, as code.cmd, runs only through cmd: start runs it so, whose first
// quoted word is a title, so an empty one comes first, and every word is in quotes, as
// cmd reads none of what they hold as its own.
void Shell::start(const std::string &program, std::span<const std::string> arguments) {
  const std::filesystem::path file = on_path(program);
  if (file.empty())
    fail("{} is not on the PATH", program);
  if (!executable(file)) {
    std::string line = quoted(program, true);
    for (const std::string &argument : arguments)
      line.append(" ").append(quoted(argument, true));
    if (run(std::format("start \"\" /b {} <nul >nul 2>&1", line)) != 0)
      fail("{} is not on the PATH", program);
    return;
  }
  std::wstring line = quoted(file.wstring());
  for (const std::string &argument : arguments)
    line.append(L" ").append(quoted(std::filesystem::path(argument).wstring()));
  PROCESS_INFORMATION started{};
  if (!spawned(file,
               std::move(line),
               CREATE_NEW_PROCESS_GROUP | CREATE_NO_WINDOW,
               started))
    throw last_error("CreateProcessW " + file.string());
  CloseHandle(started.hThread);
  CloseHandle(started.hProcess);
}

// The new process takes this one's standard streams, a pipe's too, as handles it
// inherits.
void Shell::replace(const std::filesystem::path &program,
                    std::span<const std::string> arguments) {
  std::wstring line = quoted(program.wstring());
  for (const std::string &argument : arguments)
    line.append(L" ").append(quoted(std::filesystem::path(argument).wstring()));
  const std::array streams{GetStdHandle(STD_INPUT_HANDLE),
                           GetStdHandle(STD_OUTPUT_HANDLE),
                           GetStdHandle(STD_ERROR_HANDLE)};
  for (const HANDLE stream : streams)
    SetHandleInformation(stream, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
  STARTUPINFOW startup{.cb = sizeof(STARTUPINFOW),
                       .dwFlags = STARTF_USESTDHANDLES,
                       .hStdInput = streams[0],
                       .hStdOutput = streams[1],
                       .hStdError = streams[2]};
  PROCESS_INFORMATION started{};
  std::fflush(nullptr);
  if (!CreateProcessW(program.c_str(),
                      line.data(),
                      nullptr,
                      nullptr,
                      TRUE,
                      0,
                      nullptr,
                      nullptr,
                      &startup,
                      &started))
    throw last_error("CreateProcessW " + program.string());
  CloseHandle(started.hThread);
  WaitForSingleObject(started.hProcess, INFINITE);
  DWORD code = 1;
  GetExitCodeProcess(started.hProcess, &code);
  CloseHandle(started.hProcess);
  ExitProcess(code);
}

struct FileLock::Held {
  HANDLE file = INVALID_HANDLE_VALUE;
};

// Opened with no sharing, as run.ps1 opens it, so the next to open it waits until this
// closes it.
FileLock::FileLock(const std::filesystem::path &file) : _held(std::make_unique<Held>()) {
  for (;;) {
    _held->file = CreateFileW(file.c_str(),
                              GENERIC_READ | GENERIC_WRITE,
                              0,
                              nullptr,
                              OPEN_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL,
                              nullptr);
    if (_held->file != INVALID_HANDLE_VALUE)
      return;
    if (GetLastError() != ERROR_SHARING_VIOLATION)
      throw last_error("CreateFileW " + file.string());
    Sleep(lock_retry);
  }
}

FileLock::~FileLock() {
  CloseHandle(_held->file);
}

struct SharedLock::Held {
  HANDLE file = INVALID_HANDLE_VALUE;
  bool alone = false;
};

// Opened first with no sharing, which fails while another process has it open, then
// opened again shared for as long as this lives. Another start's open with no sharing
// in between is waited out, as it closes at once.
SharedLock::SharedLock(const std::filesystem::path &file)
    : _held(std::make_unique<Held>()) {
  make_folder_of(file);
  const auto opened = [&](DWORD share) {
    return CreateFileW(file.c_str(),
                       GENERIC_READ | GENERIC_WRITE,
                       share,
                       nullptr,
                       OPEN_ALWAYS,
                       FILE_ATTRIBUTE_NORMAL,
                       nullptr);
  };
  if (const HANDLE alone = opened(0); alone != INVALID_HANDLE_VALUE) {
    _held->alone = true;
    CloseHandle(alone);
  } else if (GetLastError() != ERROR_SHARING_VIOLATION) {
    throw last_error("CreateFileW " + file.string());
  }
  for (;;) {
    _held->file = opened(FILE_SHARE_READ | FILE_SHARE_WRITE);
    if (_held->file != INVALID_HANDLE_VALUE)
      return;
    if (GetLastError() != ERROR_SHARING_VIOLATION)
      throw last_error("CreateFileW " + file.string());
    Sleep(lock_retry);
  }
}

SharedLock::~SharedLock() {
  CloseHandle(_held->file);
}

#else

std::filesystem::path Files::executable() {
  return std::filesystem::read_symlink("/proc/self/exe");
}

std::tm local_time(std::time_t time) {
  std::tm local{};
  localtime_r(&time, &local);
  return local;
}

// $XDG_DATA_HOME counts only from the root, as its spec says a relative one is ignored.
std::filesystem::path Files::user_folder(std::string_view program) {
  if (const char *data = std::getenv("XDG_DATA_HOME");
      data != nullptr && std::filesystem::path(data).is_absolute())
    return std::filesystem::path(data) / program;
  const char *home = std::getenv("HOME");
  if (home == nullptr || *home == '\0')
    fail("HOME is not set, so {} has no folder for a person's own files", program);
  return std::filesystem::path(home) / ".local" / "share" / program;
}

namespace {

// The value on the first line of text that starts with key, past the separator, its
// quotes taken off: os-release's PRETTY_NAME="…", cpuinfo's model name\t: ….
std::string
value_of(std::string_view text, std::string_view key, std::string_view separator) {
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    const std::string_view line = text.substr(at, end - at);
    if (const std::size_t past = line.find(separator);
        line.starts_with(key) && past != std::string_view::npos) {
      std::string_view value = line.substr(past + separator.size());
      if (value.size() > 1 && value.front() == '"' && value.back() == '"')
        value = value.substr(1, value.size() - 2);
      return std::string(value);
    }
    at = end + 1;
  }
  return {};
}

// What the kernel tells of itself in a file of /proc/sys/kernel, one line.
std::string kernel(std::string_view name) {
  std::string text = Files::text(std::filesystem::path("/proc/sys/kernel") / name);
  text.erase(text.find_last_not_of('\n') + 1);
  return text;
}

} // namespace

// A CPU that names no model, as many Arm boards, is named by its architecture alone.
std::string describe_machine() {
  const std::string cpu = value_of(Files::text("/proc/cpuinfo"), "model name", ": ");
  return std::format("{} {} {} ({}); {} with {} threads; {:.1f} GiB of memory",
                     kernel("ostype"),
                     kernel("osrelease"),
                     kernel("arch"),
                     value_of(Files::text("/etc/os-release"), "PRETTY_NAME", "="),
                     cpu.empty() ? std::string("a CPU") : cpu,
                     std::thread::hardware_concurrency(),
                     static_cast<double>(sysconf(_SC_PHYS_PAGES)) *
                         static_cast<double>(sysconf(_SC_PAGE_SIZE)) / bytes_per_gib);
}

// GCC and Clang name a type as the linker does, which the C++ ABI spells out again.
std::string type_name(const char *name) {
  int status = 0;
  const std::unique_ptr<char, decltype(&std::free)> spelled(
      abi::__cxa_demangle(name, nullptr, nullptr, &status), &std::free);
  return status == 0 ? spelled.get() : name;
}

namespace {

// A lock file's: read and write for its owner, read for everyone else.
constexpr mode_t lock_mode = S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH;

// Whoever holds either file, Linux renames one over the other.
void rename_over(const std::filesystem::path &from,
                 const std::filesystem::path &to,
                 std::error_code &failed) {
  std::filesystem::rename(from, to, failed);
}

// Whether this process may write the file, as its owner, its group and its file system
// decide together.
bool writable(const std::filesystem::path &file) {
  return access(file.c_str(), W_OK) == 0;
}

// Whether standard input is a terminal another job holds, as a run started in the
// background finds it: a read would stop the run (SIGTTIN), and what is typed there is
// that job's.
bool held_elsewhere() {
  return isatty(STDIN_FILENO) == 1 && tcgetpgrp(STDIN_FILENO) != getpgrp();
}

} // namespace

unsigned long process_id() {
  return static_cast<unsigned long>(getpid());
}

// A POSIX stream writes its bytes as given already.
void output_as_written() {}

// A read after poll found input never waits; one that finds the end returns nothing.
std::optional<std::string> Terminal::input() {
  if (held_elsewhere())
    return std::string();
  std::string text;
  std::array<char, input_chunk> chunk{};
  pollfd in{.fd = STDIN_FILENO, .events = POLLIN};
  while (text.size() < input_per_call && poll(&in, 1, 0) > 0) {
    const ssize_t got = read(STDIN_FILENO, chunk.data(), chunk.size());
    if (got == 0 || (got < 0 && errno != EINTR && errno != EAGAIN))
      return text.empty() ? std::nullopt : std::optional(std::move(text));
    if (got > 0)
      text.append(chunk.data(), static_cast<std::size_t>(got));
  }
  return text;
}

bool Terminal::typed() {
  return isatty(STDIN_FILENO) == 1 && !held_elsewhere();
}

std::size_t Terminal::columns() {
  winsize size{};
  return ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col > 0 ? size.ws_col
                                                                         : common_columns;
}

struct RawTerminal::Saved {
  termios mode;
};

// A read takes what came without waiting, as poll asks anyway.
RawTerminal::RawTerminal() {
  termios mode{};
  if (tcgetattr(STDIN_FILENO, &mode) != 0)
    throw std::system_error(errno, std::generic_category(), "tcgetattr");
  _saved = std::make_unique<Saved>(Saved{mode});
  mode.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO | ISIG | IEXTEN);
  mode.c_iflag &= ~static_cast<tcflag_t>(IXON | ICRNL);
  mode.c_cc[VMIN] = 0;
  mode.c_cc[VTIME] = 0;
  if (tcsetattr(STDIN_FILENO, TCSANOW, &mode) != 0)
    throw std::system_error(errno, std::generic_category(), "tcsetattr");
}

RawTerminal::~RawTerminal() {
  tcsetattr(STDIN_FILENO, TCSANOW, &_saved->mode);
}

bool Terminal::colors() {
  const char *const no_color = std::getenv("NO_COLOR");
  const char *const term = std::getenv("TERM");
  return isatty(STDOUT_FILENO) == 1 && !(no_color && *no_color) &&
         !(term && std::string_view(term) == "dumb");
}

Library::Library(const std::filesystem::path &file)
    : _handle(dlopen(file.c_str(), RTLD_NOW | RTLD_LOCAL)) {
  if (!_handle)
    throw std::runtime_error(dlerror());
}

Library::~Library() {
  if (_handle)
    dlclose(_handle);
}

void *Library::symbol(const char *name) const {
  return dlsym(_handle, name);
}

bool Library::mapped(const std::filesystem::path &file) {
  void *const handle = dlopen(file.c_str(), RTLD_NOW | RTLD_NOLOAD);
  if (handle)
    dlclose(handle);
  return handle != nullptr;
}

// Not by std::system, which ignores Ctrl+C in this whole process while its command runs:
// one typed as a build ran ended the build alone. The command reads an ended input, so it
// takes no line typed for vulpen.
int Shell::run(const std::string &command) {
  std::FILE *const shell = popen(command.c_str(), "we");
  return shell ? pclose(shell) : -1;
}

namespace {

// In single quotes, so a blank or a quote in a word stays in it.
std::string single_quoted(std::string_view word) {
  std::string text = "'";
  for (const char letter : word)
    text.append(letter == '\'' ? std::string_view("'\\''")
                               : std::string_view(&letter, 1));
  return text + "'";
}

} // namespace

// command -v finds the program as the shell does, which then starts it in the background
// and ends at once, so the program is no child of vulpen's: nothing waits for it, and
// none is left to wait for.
void Shell::start(const std::string &program, std::span<const std::string> arguments) {
  std::string line = single_quoted(program);
  for (const std::string &argument : arguments)
    line.append(" ").append(single_quoted(argument));
  if (run(std::format("command -v {} >/dev/null || exit 1; {} >/dev/null 2>&1 &",
                      single_quoted(program),
                      line)) != 0)
    fail("{} is not on the PATH", program);
}

// The streams flush first, as nothing else ends this process to flush them.
void Shell::replace(const std::filesystem::path &program,
                    std::span<const std::string> arguments) {
  std::vector<std::string> words{program.string()};
  words.insert(words.end(), arguments.begin(), arguments.end());
  std::vector<char *> argv;
  for (std::string &word : words)
    argv.push_back(word.data());
  argv.push_back(nullptr);
  std::fflush(nullptr);
  execv(words.front().c_str(), argv.data());
  throw std::system_error(errno, std::generic_category(), "execv " + words.front());
}

struct FileLock::Held {
  int file = -1;
};

// flock, as run.sh's flock command takes it, so a second lock waits even in one process:
// it locks an open file, not the process. Closed on exec, so neither a program the shell
// runs nor the vulpen a restart runs holds it.
FileLock::FileLock(const std::filesystem::path &file) : _held(std::make_unique<Held>()) {
  _held->file = open(file.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, lock_mode);
  if (_held->file < 0)
    throw std::system_error(errno, std::generic_category(), "open " + file.string());
  while (flock(_held->file, LOCK_EX) != 0)
    if (errno != EINTR) {
      const std::system_error failure(
          errno, std::generic_category(), "flock " + file.string());
      close(_held->file);
      throw failure;
    }
}

FileLock::~FileLock() {
  close(_held->file);
}

struct SharedLock::Held {
  int file = -1;
  bool alone = false;
};

// flock as FileLock takes it, but tried alone first without waiting, which fails while
// another process holds it, then held shared. flock lets go before it turns the one into
// the other, so a start in between may find itself alone too, before either wrote what
// it found.
SharedLock::SharedLock(const std::filesystem::path &file)
    : _held(std::make_unique<Held>()) {
  make_folder_of(file);
  _held->file = open(file.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, lock_mode);
  if (_held->file < 0)
    throw std::system_error(errno, std::generic_category(), "open " + file.string());
  const auto locked = [&](int how) {
    while (flock(_held->file, how) != 0) {
      if (errno == EWOULDBLOCK && (how & LOCK_NB) != 0)
        return false;
      if (errno != EINTR) {
        const std::system_error failure(
            errno, std::generic_category(), "flock " + file.string());
        close(_held->file);
        throw failure;
      }
    }
    return true;
  };
  _held->alone = locked(LOCK_EX | LOCK_NB);
  locked(LOCK_SH);
}

SharedLock::~SharedLock() {
  close(_held->file);
}

#endif

// The row starts anew, so the cursor goes back to its start and forward to the caret.
void Terminal::draw(std::string_view text, std::size_t caret) {
  std::fwrite(clear_row.data(), 1, clear_row.size(), stdout);
  std::fwrite(text.data(), 1, text.size(), stdout);
  std::fputc('\r', stdout);
  if (caret > 0)
    std::fprintf(stdout, "\033[%zuC", caret);
  std::fflush(stdout);
}

namespace {

// Hidden, and named for the target and the run, so a save or a copy never takes a
// person's file for its temp, nor another run's; one a killed run left blocks nothing.
std::filesystem::path temp_beside(const std::filesystem::path &target) {
  return target.parent_path() /
         std::format(".{}.{}.vulpen-tmp", target.filename().string(), process_id());
}

// The links a save follows before it gives up, as Linux does: a loop of them never ends.
constexpr int most_links = 40;

// The file a save writes: the one named, or the one a link there leads to, however many
// links on, so the link stays a link and what it leads to takes the text, as it does
// from any editor. A link that leads nowhere yet names the file the save makes.
std::filesystem::path written(std::filesystem::path file) {
  std::error_code unread;
  for (int followed = 0; std::filesystem::is_symlink(file, unread); ++followed) {
    if (followed == most_links)
      fail("{}: cannot be written: its links lead on without end", file.string());
    const std::filesystem::path to = std::filesystem::read_symlink(file, unread);
    file = to.is_absolute() ? to : file.parent_path() / to;
  }
  return file;
}

} // namespace

// A folder opens as a file does, and its first read throws.
std::string Files::text(const std::filesystem::path &file) {
  std::ifstream in(file, std::ios::binary);
  try {
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
  } catch (const std::ios_base::failure &) {
    return {};
  }
}

void Files::save(const std::filesystem::path &named, std::string_view text) {
  const std::filesystem::path file = written(named);
  // The file it replaces is a new one under the old name, so what the old one was is
  // carried over by hand: one this process may not write is left as it is, and the new
  // one takes the old one's permissions, as a script's to run.
  std::error_code absent;
  const std::filesystem::file_status old = std::filesystem::status(file, absent);
  const bool replaces = std::filesystem::is_regular_file(old);
  if (replaces && !writable(file))
    fail("{}: cannot be written: it is read-only", file.string());
  std::error_code failed;
  // A new view's folder exists once its first save writes it.
  if (file.has_parent_path())
    std::filesystem::create_directories(file.parent_path(), failed);
  const std::filesystem::path temp = temp_beside(file);
  errno = 0; // a stream tells no cause, but the call under it that failed left one
  std::ofstream out(temp, std::ios::binary);
  out.write(text.data(), static_cast<std::streamsize>(text.size()));
  out.close();
  if (!out && !failed)
    failed = {errno, std::generic_category()};
  if (out && !failed && replaces)
    std::filesystem::permissions(temp, old.permissions(), failed);
  if (out && !failed)
    rename_over(temp, file, failed);
  if (!out || failed) {
    std::error_code gone; // the temp file may never have been made
    std::filesystem::remove(temp, gone);
    fail("{}: cannot be written{}", file.string(), failed ? ": " + failed.message() : "");
  }
}

// A folder another file still holds, or one in use, stays.
void Files::remove(const std::filesystem::path &file) {
  std::error_code failed;
  if (!std::filesystem::remove(file, failed))
    fail("{}: cannot be deleted: {}",
         file.string(),
         failed ? failed.message() : "it is not there");
  if (std::filesystem::is_empty(file.parent_path(), failed) && !failed)
    std::filesystem::remove(file.parent_path(), failed);
}

// Listed first, as a folder walked while its files go may skip some. A listing that
// stops early is said before a file goes, as the rest would stay unseen (A02); a folder
// that is not there holds nothing to clear.
void Files::clear(const std::filesystem::path &folder) {
  std::error_code failed;
  std::vector<std::filesystem::path> files;
  for (auto entry = std::filesystem::recursive_directory_iterator(folder, failed);
       entry != std::filesystem::recursive_directory_iterator();
       entry.increment(failed))
    if (entry->is_regular_file(failed))
      files.push_back(entry->path());
  if (failed && failed != std::errc::no_such_file_or_directory)
    fail("{}: cannot be listed: {}", folder.string(), failed.message());
  for (const std::filesystem::path &file : files)
    if (!std::filesystem::remove(file, failed) && failed)
      fail("{}: cannot be deleted: {}", file.string(), failed.message());
}

// A temp a killed run of the same process id left goes first, so it never blocks the
// next. A copy inside what it copies would copy itself without end. A link inside is
// copied as the link, never what it leads to, which may be a folder of gigabytes or one
// the copy is inside of (F-235).
void Files::copy(const std::filesystem::path &from, const std::filesystem::path &to) {
  std::error_code failed;
  if (std::filesystem::exists(to, failed))
    fail("{} exists already", to.string());
  const std::filesystem::path inside =
      to.lexically_normal().lexically_relative(from.lexically_normal());
  if (!inside.empty() && *inside.begin() != "..")
    fail("{} is inside {}, so it cannot hold a copy of it", to.string(), from.string());
  const std::filesystem::path temp = temp_beside(to);
  std::filesystem::remove_all(temp, failed);
  if (!failed && to.has_parent_path())
    std::filesystem::create_directories(to.parent_path(), failed);
  if (!failed)
    std::filesystem::copy(from,
                          temp,
                          std::filesystem::copy_options::recursive |
                              std::filesystem::copy_options::copy_symlinks,
                          failed);
  if (!failed)
    rename_over(temp, to, failed);
  if (failed) {
    std::error_code gone; // the temp may never have been made
    std::filesystem::remove_all(temp, gone);
#ifdef _WIN32
    // A link copied as the link, which Windows lets a program make only in Developer Mode
    // or as an administrator: the way on, rather than the system's words alone (A02).
    if (failed.value() == ERROR_PRIVILEGE_NOT_HELD)
      fail("{}: cannot be copied to {}: it holds a link, which Windows makes only in "
           "Developer Mode or for an administrator: turn Developer Mode on in Settings, "
           "or "
           "copy what the link leads to apart",
           from.string(),
           to.string());
#endif
    fail("{}: cannot be copied to {}: {}", from.string(), to.string(), failed.message());
  }
}

// Windows and macOS read spin.comp and Spin.comp as one file, so in a rename by case
// alone the name it takes is there already, and is the file's own: those systems rename
// it.
void Files::rename(const std::filesystem::path &from, const std::filesystem::path &to) {
  const auto case_folded = [](std::string name) {
    for (char &letter : name)
      if (letter >= 'A' && letter <= 'Z')
        letter = static_cast<char>(letter - 'A' + 'a');
    return name;
  };
  std::error_code unknown;
  const bool by_case = from != to &&
                       case_folded(from.string()) == case_folded(to.string()) &&
                       std::filesystem::equivalent(from, to, unknown);
  std::error_code failed;
  if (std::filesystem::exists(to, failed) && !by_case)
    fail("{} exists already", to.string());
  if (to.has_parent_path())
    std::filesystem::create_directories(to.parent_path(), failed);
  if (!failed)
    std::filesystem::rename(from, to, failed);
  if (failed)
    fail("{}: cannot be renamed to {}: {}", from.string(), to.string(), failed.message());
}

bool Files::linked(const std::filesystem::path &path) {
  std::error_code none;
  const std::filesystem::file_status own = std::filesystem::symlink_status(path, none);
  return std::filesystem::exists(own) &&
         own.type() != std::filesystem::status(path, none).type();
}

// A folder there already is refused as a file there is, so a folder made is always a new
// one, as a file save makes is a new version.
void Files::make(const std::filesystem::path &folder) {
  std::error_code failed;
  if (std::filesystem::exists(folder, failed))
    fail("{} exists already", folder.string());
  std::filesystem::create_directories(folder, failed);
  if (failed)
    fail("{}: cannot be made: {}", folder.string(), failed.message());
}

Library::Library(Library &&other) noexcept
    : _handle(std::exchange(other._handle, nullptr)), _copy(std::move(other._copy)) {}

Library &Library::operator=(Library &&other) noexcept {
  std::swap(_handle, other._handle);
  std::swap(_copy, other._copy);
  return *this;
}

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
    : _pad(std::make_unique<GLFWgamepadstate>(resting())),
      _placed(std::make_unique<Placed>()) {
  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
  // It fills the screen as it opens, as an editor does; size is what it is restored to.
  glfwWindowHint(GLFW_MAXIMIZED, GLFW_TRUE);
  glfwWindowHintString(GLFW_WAYLAND_APP_ID, app_id);
  glfwWindowHintString(GLFW_X11_CLASS_NAME, app_id);
  glfwWindowHintString(GLFW_X11_INSTANCE_NAME, app_id);
  _window = glfwCreateWindow(static_cast<int>(size.width),
                             static_cast<int>(size.height),
                             title.c_str(),
                             nullptr,
                             nullptr);
  if (!_window)
    glfw_failed("glfwCreateWindow");
  glfwSetKeyCallback(_window, on_key);
  glfwSetCharCallback(_window, on_text);
  glfwSetCursorPosCallback(_window, on_pointer);
  glfwSetMouseButtonCallback(_window, on_button);
  glfwSetScrollCallback(_window, on_wheel);
  glfwSetWindowFocusCallback(_window, on_focus);
}

Window::~Window() {
  glfwDestroyWindow(_window);
}

void Window::title(const std::string &title) const {
  glfwSetWindowTitle(_window, title.c_str());
}

// On the monitor it is on most, the primary as GLFW knows no other way; back where and
// as large as it was.
void Window::fullscreen(bool fills) const {
  const bool fills_now = glfwGetWindowMonitor(_window) != nullptr;
  if (fills == fills_now)
    return;
  if (fills) {
    glfwGetWindowPos(_window, &_placed->x, &_placed->y);
    glfwGetWindowSize(_window, &_placed->width, &_placed->height);
    GLFWmonitor *const monitor = glfwGetPrimaryMonitor();
    const GLFWvidmode *const mode = monitor ? glfwGetVideoMode(monitor) : nullptr;
    if (!mode)
      throw std::runtime_error("the desktop names no monitor to fill");
    glfwSetWindowMonitor(
        _window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
  } else {
    glfwSetWindowMonitor(_window,
                         nullptr,
                         _placed->x,
                         _placed->y,
                         _placed->width,
                         _placed->height,
                         GLFW_DONT_CARE);
  }
}

// Hidden and held in the window, the pointer moves without end, as a camera that turns
// by it wants; raw where the desktop offers it, so no acceleration bends the moves.
void Window::lock_pointer(bool locked) const {
  glfwSetInputMode(
      _window, GLFW_CURSOR, locked ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
  if (glfwRawMouseMotionSupported() == GLFW_TRUE)
    glfwSetInputMode(_window, GLFW_RAW_MOUSE_MOTION, locked ? GLFW_TRUE : GLFW_FALSE);
}

bool axis_named(std::string_view name) {
  return name == left_stick || name == right_stick || name == left_trigger ||
         name == right_trigger;
}

// The first gamepad present, as GLFW maps it, handed on where it changed since the poll
// before: a button as a key, a stick as an axis from -1 to 1 each way, y down, and a
// trigger as one from 0, let go, to 1, as GLFW's -1 to 1 maps to it.
void Window::poll_gamepad(WindowInput &input) const {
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
    if (state.buttons[button] != _pad->buttons[button])
      input.key(gamepad_buttons[button], state.buttons[button] == GLFW_PRESS);
  const auto moved = [&](int x, int y) {
    return state.axes[x] != _pad->axes[x] || state.axes[y] != _pad->axes[y];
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
    if (state.axes[trigger] != _pad->axes[trigger])
      input.axis(name, pulled(trigger), 0.0f);
  *_pad = state;
}

bool Window::poll(WindowInput &input) const {
  glfwSetWindowUserPointer(_window, &input);
  glfwPollEvents();
  glfwSetWindowUserPointer(_window, nullptr);
  poll_gamepad(input);
  const bool asked = glfwWindowShouldClose(_window) == GLFW_TRUE;
  glfwSetWindowShouldClose(_window, GLFW_FALSE);
  return !asked;
}

VkExtent2D Window::size() const {
  int width = 0;
  int height = 0;
  glfwGetFramebufferSize(_window, &width, &height);
  return {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)};
}

std::string Window::clipboard() const {
  const char *const text = glfwGetClipboardString(_window);
  if (!text)
    glfwGetError(nullptr); // an empty clipboard is no failure a later call should report
  return text ? text : "";
}

void Window::copy(const std::string &text) const {
  glfwSetClipboardString(_window, text.c_str());
}

VkSurfaceKHR Window::surface(VkInstance instance) const {
  VkSurfaceKHR surface = VK_NULL_HANDLE;
  if (glfwCreateWindowSurface(instance, _window, nullptr, &surface) != VK_SUCCESS)
    glfw_failed("glfwCreateWindowSurface");
  return surface;
}

bool SharedLock::alone() const {
  return _held->alone;
}

namespace {

// A crash's text: what crashed, then at most so many frames of its stack.
constexpr std::size_t crash_text_size = std::size_t{16} << 10;
constexpr int crash_frames = 62; // under 63, as Windows' oldest stack walk asks
constexpr std::size_t crash_parts = 8;
// The crash held. A crash's handler is handed no context, so only a global reaches it
// (C13): the one tools/mutable-globals.py allows.
std::atomic<const Crash::Held *> crash_held{nullptr};

// Into a crash's text at at, as far as end: it neither allocates nor locks, as a crash
// may do neither.
char *put(char *at, char *end, std::string_view text) {
  return std::copy_n(
      text.data(), std::min(text.size(), static_cast<std::size_t>(end - at)), at);
}

char *put_hex(char *at, char *end, std::uintptr_t value) {
  return std::to_chars(put(at, end, "0x"), end, value, 16).ptr;
}

void hand_on(const Crash::Held &held, std::string_view what);

} // namespace

#ifdef _WIN32

struct Crash::Held {
  Last last = nullptr;
  const void *context = nullptr;
  const Held *outer = nullptr; // the crash held before, which this one hands it on to
  std::filesystem::path file;
  std::filesystem::path temp;
  LPTOP_LEVEL_EXCEPTION_FILTER filter_before = nullptr;
  void (*abort_before)(int) = nullptr;
};

namespace {

// As Files::save writes, through a temp renamed over the file, by system calls alone.
void write_whole(const Crash::Held &held, std::span<const std::string_view> parts) {
  const HANDLE out = CreateFileW(held.temp.c_str(),
                                 GENERIC_WRITE,
                                 0,
                                 nullptr,
                                 CREATE_ALWAYS,
                                 FILE_ATTRIBUTE_NORMAL,
                                 nullptr);
  if (out == INVALID_HANDLE_VALUE)
    return;
  bool whole = true;
  for (std::string_view part : parts)
    while (whole && !part.empty()) {
      DWORD written = 0;
      const auto count = static_cast<DWORD>(std::min<std::size_t>(part.size(), MAXDWORD));
      whole = WriteFile(out, part.data(), count, &written, nullptr) != 0 && written != 0;
      if (whole)
        part.remove_prefix(written);
    }
  CloseHandle(out);
  if (whole)
    MoveFileExW(held.temp.c_str(), held.file.c_str(), MOVEFILE_REPLACE_EXISTING);
}

std::string_view exception_named(DWORD code) {
  switch (code) {
    case EXCEPTION_ACCESS_VIOLATION:
      return "an access violation, a read or write of memory not its own";
    case EXCEPTION_STACK_OVERFLOW:
      return "a stack overflow";
    case EXCEPTION_ILLEGAL_INSTRUCTION:
      return "an instruction this CPU does not have";
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
      return "an integer division by zero";
    default:
      return "an exception nothing caught";
  }
}

// The file a frame's module stands for: for a Library's copy, the file it copied, which
// the .from beside the copy holds, so a node's frame names its build's module; else the
// module's own. By system calls alone, as a crash allows no more.
std::string_view copied_file(const std::array<char, MAX_PATH> &module,
                             std::array<char, MAX_PATH> &read) {
  std::array<char, MAX_PATH + copied_from_suffix.size()> named{};
  char *const end = named.data() + named.size() - 1; // the 0 CreateFileA reads to stays
  put(put(named.data(), end, module.data()), end, copied_from_suffix);
  const HANDLE from = CreateFileA(named.data(),
                                  GENERIC_READ,
                                  FILE_SHARE_READ | FILE_SHARE_DELETE,
                                  nullptr,
                                  OPEN_EXISTING,
                                  FILE_ATTRIBUTE_NORMAL,
                                  nullptr);
  if (from == INVALID_HANDLE_VALUE)
    return module.data();
  DWORD got = 0;
  const bool whole =
      ReadFile(from, read.data(), static_cast<DWORD>(read.size()), &got, nullptr) != 0;
  CloseHandle(from);
  return whole && got != 0 ? std::string_view(read.data(), got)
                           : std::string_view(module.data());
}

// Each frame as the file of code it ran in and the offset there, which the build's
// symbols (its .pdb) turn into a line.
char *put_frames(char *at, char *end) {
  std::array<void *, crash_frames> frames{};
  const WORD count =
      CaptureStackBackTrace(0, static_cast<DWORD>(frames.size()), frames.data(), nullptr);
  for (WORD index = 0; index < count; ++index) {
    const auto address = reinterpret_cast<std::uintptr_t>(frames[index]);
    at = put(std::to_chars(put(at, end, "\n#"), end, index).ptr, end, " ");
    HMODULE module = nullptr;
    std::array<char, MAX_PATH> name{};
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCSTR>(frames[index]),
                           &module) == 0 ||
        GetModuleFileNameA(module, name.data(), static_cast<DWORD>(name.size())) == 0) {
      at = put_hex(at, end, address);
      continue;
    }
    std::array<char, MAX_PATH> copied{};
    at = put(put(at, end, copied_file(name, copied)), end, "(+");
    at = put(
        put_hex(at, end, address - reinterpret_cast<std::uintptr_t>(module)), end, ")");
  }
  return at;
}

LONG WINAPI crashed(EXCEPTION_POINTERS *pointers) {
  const Crash::Held *const held = crash_held.load();
  if (held == nullptr)
    return EXCEPTION_CONTINUE_SEARCH;
  const EXCEPTION_RECORD &record = *pointers->ExceptionRecord;
  std::array<char, crash_text_size> text{};
  char *const end = text.data() + text.size();
  char *at = put(text.data(), end, exception_named(record.ExceptionCode));
  at = put_hex(put(at, end, ", code "), end, record.ExceptionCode);
  at = put_hex(put(at, end, " at "),
               end,
               reinterpret_cast<std::uintptr_t>(record.ExceptionAddress));
  at = put_frames(at, end);
  crash_held.store(held->outer);
  hand_on(*held, {text.data(), static_cast<std::size_t>(at - text.data())});
  return held->filter_before != nullptr ? held->filter_before(pointers)
                                        : EXCEPTION_CONTINUE_SEARCH;
}

// abort, as std::terminate calls, raises SIGABRT, which no exception filter meets.
void aborted(int number) {
  const Crash::Held *const held = crash_held.load();
  if (held == nullptr)
    return;
  std::array<char, crash_text_size> text{};
  char *const end = text.data() + text.size();
  char *const at =
      put_frames(put(text.data(), end, "an abort, as std::terminate makes"), end);
  crash_held.store(held->outer);
  hand_on(*held, {text.data(), static_cast<std::size_t>(at - text.data())});
  if (held->abort_before != SIG_DFL && held->abort_before != SIG_IGN &&
      held->abort_before != nullptr)
    held->abort_before(number);
}

} // namespace

Crash::Crash(Last last, const void *context, const std::filesystem::path &file)
    : _held(std::make_unique<Held>()) {
  _held->last = last;
  _held->context = context;
  _held->outer = crash_held.load();
  _held->file = file;
  _held->temp = temp_beside(file);
  _held->filter_before = SetUnhandledExceptionFilter(crashed);
  _held->abort_before = std::signal(SIGABRT, aborted);
  if (_held->abort_before == SIG_ERR)
    throw std::system_error(errno, std::generic_category(), "signal");
  crash_held.store(_held.get());
}

Crash::~Crash() {
  SetUnhandledExceptionFilter(_held->filter_before);
  std::signal(SIGABRT, _held->abort_before);
  crash_held.store(_held->outer);
}

#else

namespace {

// The signals a crash meets: a read or write of memory not its own, memory the system
// could not give, an arithmetic fault, an unknown instruction, and an abort.
constexpr std::array crash_signals{SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT};
// The stack a crash's handler runs on, as one that overflowed has none left.
constexpr std::size_t crash_stack_size = std::size_t{128} << 10;

} // namespace

struct Crash::Held {
  Last last = nullptr;
  const void *context = nullptr;
  const Held *outer = nullptr; // the crash held before, which this one hands it on to
  std::filesystem::path file;
  std::filesystem::path temp;
  std::vector<char> stack;
  stack_t stack_before{};
  std::array<struct sigaction, crash_signals.size()> before{};
};

namespace {

// As Files::save writes, through a temp renamed over the file, by system calls alone.
void write_whole(const Crash::Held &held, std::span<const std::string_view> parts) {
  const int out = ::open(held.temp.c_str(),
                         O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC,
                         S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH);
  if (out < 0)
    return;
  bool whole = true;
  for (std::string_view part : parts)
    while (whole && !part.empty()) {
      const ssize_t written = ::write(out, part.data(), part.size());
      whole = written > 0;
      if (whole)
        part.remove_prefix(static_cast<std::size_t>(written));
    }
  ::close(out);
  if (whole)
    ::rename(held.temp.c_str(), held.file.c_str());
}

std::string_view signal_named(int number) {
  switch (number) {
    case SIGSEGV:
      return "SIGSEGV, a read or write of memory not its own";
    case SIGBUS:
      return "SIGBUS, memory the system could not give";
    case SIGFPE:
      return "SIGFPE, an arithmetic fault, as a division by zero";
    case SIGILL:
      return "SIGILL, an instruction this CPU does not have";
    default:
      return "SIGABRT, an abort, as std::terminate makes";
  }
}

// Each frame as the file of code it ran in and the offset there, which addr2line turns
// into a line with the build's symbols, and the nearest name the file exports.
char *put_frames(char *at, char *end) {
  std::array<void *, crash_frames> frames{};
  const int count = backtrace(frames.data(), crash_frames);
  for (std::size_t index = 0; index < static_cast<std::size_t>(count); ++index) {
    const auto address = reinterpret_cast<std::uintptr_t>(frames[index]);
    at = put(std::to_chars(put(at, end, "\n#"), end, index).ptr, end, " ");
    Dl_info found{};
    if (dladdr(frames[index], &found) == 0 || found.dli_fname == nullptr) {
      at = put_hex(at, end, address);
      continue;
    }
    at = put(put(at, end, found.dli_fname), end, "(+");
    at = put_hex(at, end, address - reinterpret_cast<std::uintptr_t>(found.dli_fbase));
    at = put(at, end, ")");
    if (found.dli_sname != nullptr)
      at = put(put(at, end, " "), end, found.dli_sname);
  }
  return at;
}

// The handler before gets the signal next: one met, the instruction meets again as the
// handler returns; one sent, as kill sends it, would go on past the return, so it is sent
// again.
void crashed(int number, siginfo_t *info, void *) {
  if (const Crash::Held *const held = crash_held.load(); held != nullptr) {
    std::array<char, crash_text_size> text{};
    char *const end = text.data() + text.size();
    char *at = put(text.data(), end, signal_named(number));
    if (info->si_code <= 0 && info->si_pid != getpid())
      at = std::to_chars(put(at, end, ", sent by process "), end, info->si_pid).ptr;
    else if (number != SIGABRT)
      at = put_hex(
          put(at, end, " at "), end, reinterpret_cast<std::uintptr_t>(info->si_addr));
    at = put_frames(at, end);
    crash_held.store(held->outer);
    hand_on(*held, {text.data(), static_cast<std::size_t>(at - text.data())});
    const auto signal = std::ranges::find(crash_signals, number) - crash_signals.begin();
    sigaction(number, &held->before[static_cast<std::size_t>(signal)], nullptr);
  } else {
    std::signal(number, SIG_DFL);
  }
  if (info->si_code <= 0)
    raise(number);
}

} // namespace

Crash::Crash(Last last, const void *context, const std::filesystem::path &file)
    : _held(std::make_unique<Held>()) {
  _held->last = last;
  _held->context = context;
  _held->outer = crash_held.load();
  _held->file = file;
  _held->temp = temp_beside(file);
  _held->stack.resize(crash_stack_size);
  // Its first call loads the library that unwinds, which a crash may not.
  std::array<void *, 1> loaded{};
  backtrace(loaded.data(), static_cast<int>(loaded.size()));
  stack_t stack{};
  stack.ss_sp = _held->stack.data();
  stack.ss_size = _held->stack.size();
  if (sigaltstack(&stack, &_held->stack_before) != 0)
    throw std::system_error(errno, std::generic_category(), "sigaltstack");
  struct sigaction action {};
  action.sa_sigaction = crashed;
  action.sa_flags = SA_SIGINFO | SA_ONSTACK;
  sigemptyset(&action.sa_mask);
  for (std::size_t index = 0; index < crash_signals.size(); ++index)
    if (sigaction(crash_signals[index], &action, &_held->before[index]) != 0)
      throw std::system_error(errno, std::generic_category(), "sigaction");
  crash_held.store(_held.get());
}

Crash::~Crash() {
  for (std::size_t index = 0; index < crash_signals.size(); ++index)
    sigaction(crash_signals[index], &_held->before[index], nullptr);
  sigaltstack(&_held->stack_before, nullptr);
  crash_held.store(_held->outer);
}

#endif

namespace {

// The stop asked first, as its kind's place in stop_kinds counted from 1; 0 while none
// has. A stop's handler is handed no context, so only a global reaches it (C13): the one
// tools/mutable-globals.py allows. Lock-free, as a signal's handler may not lock.
std::atomic<int> stop_asked{0};
static_assert(std::atomic<int>::is_always_lock_free);

// False when a stop had asked before.
bool note_stop(std::size_t kind) {
  int none = 0;
  return stop_asked.compare_exchange_strong(none, static_cast<int>(kind) + 1);
}

} // namespace

#ifdef _WIN32

namespace {

// What a console hands the processes in it: Ctrl+C and Ctrl+Break typed, its window
// closed, a logoff and a shutdown. The last two reach a process only while it loads no
// window library; one that does meets them through its windows.
constexpr std::array<DWORD, 5> stop_kinds{CTRL_C_EVENT,
                                          CTRL_BREAK_EVENT,
                                          CTRL_CLOSE_EVENT,
                                          CTRL_LOGOFF_EVENT,
                                          CTRL_SHUTDOWN_EVENT};
constexpr std::array<std::string_view, stop_kinds.size()> stop_names{
    "Ctrl+C", "Ctrl+Break", "the console's close", "a logoff", "a shutdown"};

bool typed(DWORD event) {
  return event == CTRL_C_EVENT || event == CTRL_BREAK_EVENT;
}

// Runs on a thread the system makes for it. A typed stop is held here, the first one; a
// second goes on to the system's handler, which ends the process. The rest end the
// process once this returns, so it waits for the run to end first, as long as the
// system lets it.
BOOL WINAPI stopping(DWORD event) {
  const auto kind =
      static_cast<std::size_t>(std::ranges::find(stop_kinds, event) - stop_kinds.begin());
  if (kind == stop_kinds.size())
    return FALSE;
  const bool first = note_stop(kind);
  if (typed(event))
    return first ? TRUE : FALSE;
  Sleep(INFINITE);
  return TRUE;
}

} // namespace

struct Stop::Held {};

// A process with no console meets no stop here, and goes on as before.
Stop::Stop() : _held(std::make_unique<Held>()) {
  stop_asked.store(0);
  SetConsoleCtrlHandler(stopping, TRUE);
}

Stop::~Stop() {
  SetConsoleCtrlHandler(stopping, FALSE);
}

// A typed stop ends the process with the code the system's handler gives it; the others
// end it as the run returns, the system's own way.
void Stop::pass_on() const {
  const int asked = stop_asked.load();
  if (asked == 0 || !typed(stop_kinds[static_cast<std::size_t>(asked - 1)]))
    return;
  std::fflush(nullptr);
  ExitProcess(static_cast<UINT>(STATUS_CONTROL_C_EXIT));
}

#else

namespace {

// What asks a stop: Ctrl+C typed in the terminal, the term a kill and a shutdown send,
// the hang-up a terminal's close and a logout send, the latter right after the term, and
// a line printed once whoever read this process's output is gone, as head after its last.
constexpr std::array stop_kinds{SIGINT, SIGTERM, SIGHUP, SIGPIPE};
constexpr std::array<std::string_view, stop_kinds.size()> stop_names{
    "SIGINT", "SIGTERM", "SIGHUP", "SIGPIPE"};

// Each kind's handler goes as its signal comes (SA_RESETHAND), so a second of the kind
// meets the system's action, which ends the process; but SIGPIPE's stays, as each line
// the run still prints as it ends sends another.
void stopping(int number) {
  note_stop(static_cast<std::size_t>(std::ranges::find(stop_kinds, number) -
                                     stop_kinds.begin()));
}

} // namespace

struct Stop::Held {
  std::array<struct sigaction, stop_kinds.size()> before{};
  std::array<bool, stop_kinds.size()> caught{}; // false for a kind left ignored
};

Stop::Stop() : _held(std::make_unique<Held>()) {
  stop_asked.store(0);
  struct sigaction action {};
  action.sa_handler = stopping;
  sigemptyset(&action.sa_mask);
  for (std::size_t kind = 0; kind < stop_kinds.size(); ++kind) {
    action.sa_flags = SA_RESTART | (stop_kinds[kind] == SIGPIPE ? 0 : SA_RESETHAND);
    _held->caught[kind] =
        sigaction(stop_kinds[kind], nullptr, &_held->before[kind]) == 0 &&
        _held->before[kind].sa_handler != SIG_IGN &&
        sigaction(stop_kinds[kind], &action, nullptr) == 0;
  }
}

Stop::~Stop() {
  for (std::size_t kind = 0; kind < stop_kinds.size(); ++kind)
    if (_held->caught[kind])
      sigaction(stop_kinds[kind], &_held->before[kind], nullptr);
}

// The signal again, its action as before this lived: the system's, which ends the
// process as the signal would have, what the shell reads a stop by.
void Stop::pass_on() const {
  const int asked = stop_asked.load();
  if (asked == 0)
    return;
  const auto kind = static_cast<std::size_t>(asked - 1);
  sigaction(stop_kinds[kind], &_held->before[kind], nullptr);
  std::fflush(nullptr);
  std::raise(stop_kinds[kind]);
}

#endif

std::string_view Stop::asked() const {
  const int asked = stop_asked.load();
  return asked == 0 ? std::string_view()
                    : stop_names[static_cast<std::size_t>(asked - 1)];
}

namespace {

// What crashed, to the crash's owner, whose parts go into its file whole.
void hand_on(const Crash::Held &held, std::string_view what) {
  std::array<std::string_view, crash_parts> parts{};
  const std::size_t filled = held.last(held.context, what, parts);
  write_whole(
      held,
      std::span<const std::string_view>(parts).first(std::min(filled, parts.size())));
}

} // namespace

} // namespace VP
