#pragma once

#include <vulkan/vulkan.h>

#include <chrono>
#include <cstddef>
#include <ctime>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace VP {

// "And did all drink the same spiritual drink: for they drank of that spiritual Rock that
// followed them: and that Rock was Christ." 1 Corinthians 10:4

// The only place OS APIs and OS #ifdefs appear, so everything above stays portable.
class Files {
public:
  // Build outputs resolve against it, never against the working directory (RP02).
  static std::filesystem::path executable();
  // What a file holds, read whole; empty when it cannot be read.
  static std::string text(const std::filesystem::path &file);
  // Writes a temp file beside the file, then renames it over the file, so a killed run
  // leaves the old file or the new one, never half of one (RA04). Makes the file's
  // folder first when it has none. The new file keeps the old one's permissions, a link
  // is written through, and a file this process may not write is refused. Throws naming
  // the file and why.
  static void save(const std::filesystem::path &file, std::string_view text);
  // Deletes a file, and its folder once nothing is left in it. Throws naming the file.
  static void remove(const std::filesystem::path &file);
  // Deletes every file a folder holds, at any depth, keeping the folders, as a build
  // writes into the folders it made. Throws naming a file it cannot delete.
  static void clear(const std::filesystem::path &folder);
  // Copies a file, or a folder with all it holds, to a path where nothing is yet: into a
  // temp beside it first, then renamed there, as save does, so a killed run leaves the
  // whole copy or none of it (RA04). Throws naming the path.
  static void copy(const std::filesystem::path &from, const std::filesystem::path &to);
  // Moves a file or a folder to a path where nothing is yet, making the folder it goes
  // into first, as copy does. Throws naming the path.
  static void rename(const std::filesystem::path &from, const std::filesystem::path &to);
  // Makes a folder, and the folders it is in, where nothing is yet. Throws naming it.
  static void make(const std::filesystem::path &folder);
  // Whether a path is a link, its own entry of another kind than what it leads to: a
  // symbolic link, to a file or a folder or to nothing, or a Windows junction. False for
  // a path not there.
  static bool linked(const std::filesystem::path &path);
  // Where a program keeps a person's own files, in the system's folder for them: on
  // Linux $XDG_DATA_HOME, else ~/.local/share; on Windows %APPDATA%; then the program's
  // name. Throws naming what the system lacks (A02).
  static std::filesystem::path user_folder(std::string_view program);
};

// The only place a clock is read (C01). The time is an input no replay holds, so the
// engine takes it here, by name, and what leans on it is found by who calls these; what
// a replay compares counts frames instead.
class Clocks {
public:
  // Goes on as the world does and never back: how long a thing took, and when to wake.
  static std::chrono::steady_clock::time_point steady() {
    return std::chrono::steady_clock::now();
  }
  // The date and the time of day, which a person or the network may set: a stamp a
  // person reads, in a log or a file's name, never a span.
  static std::chrono::system_clock::time_point system() {
    return std::chrono::system_clock::now();
  }
  // The clock a file's time is told by, to tell what was written since.
  static std::filesystem::file_time_type file() {
    return std::filesystem::file_time_type::clock::now();
  }
};

// The wall clock in the machine's time zone, for the people who read the log.
std::tm local_time(std::time_t time);

// What the machine is, as the log names it, so a failure is read by it on another one
// (RC09): the system and its version, the CPU and its threads, and the memory.
std::string describe_machine();
// A gigabyte, as the log counts the machine's memory and its GPU's, and as a person
// reads a size: a thousand million bytes, GB wherever a size is said.
inline constexpr double bytes_per_gb = 1e9;

// A C++ type as code spells it, from the name typeid gives it, so an error can name it.
std::string type_name(const char *name);

// This process's number, as the system names it.
unsigned long process_id();

// Standard output and error from here on carry the bytes the program writes, as a
// reader that splits lines at \n takes them: Windows' C library would put a \r before
// each \n. A stream the process has not opened stays as it is. What a debug build of it
// finds wrong, as an index past a vector's end, goes to standard error too: it would show
// that in a box and wait for a press.
void output_as_written();

// Machine code loaded while running. Only a dev build loads node C++ this way; a
// release build links the same code in.
class Library {
public:
  explicit Library(const std::filesystem::path &file);
  Library(Library &&other) noexcept;
  Library &operator=(Library &&other) noexcept;
  ~Library();

  void *symbol(const char *name) const;
  // Whether the OS still maps the file after every Library of it is gone; a new load of
  // the same path would then return the old code.
  static bool mapped(const std::filesystem::path &file);

private:
  void *_handle = nullptr;
  // Windows locks a loaded DLL, and the build must replace the file, so there the OS
  // maps this copy of it instead; else empty.
  std::filesystem::path _copy;
};

// The shell that runs a command line, as std::system does, but Ctrl+C reaches this
// process too while one runs.
class Shell {
public:
  // Waits for the command; 0 when it succeeded. What it says shows only where it names a
  // file for it, as a build its log: on Windows it has none of this process's streams.
  static int run(const std::string &command);
  // Starts a program the PATH holds, each argument one word whatever it holds, and does
  // not wait for it. Throws naming a program the PATH lacks (A02).
  static void start(const std::string &program, std::span<const std::string> arguments);
  // Runs the program in this process's place, each argument one word whatever it holds,
  // with the standard streams it has: on Linux as this very process, which keeps its
  // terminal; on Windows as a new one, which this one waits for and ends as, and which
  // ends with this one, so whoever started it sees one run. Returns only by throwing,
  // naming why it could not.
  [[noreturn]] static void replace(const std::filesystem::path &program,
                                   std::span<const std::string> arguments);
};

// What a crash leaves (RC09). While one lives, a crash, a signal on Linux or an exception
// nothing caught on Windows, hands last what crashed, where, and its stack's frames, each
// as the file of code it ran in and the offset there; the parts last fills go into the
// file whole, as a save writes (RA04), and the one at said to the standard error. Then
// the crash goes on as it would have, so a sanitizer, a debugger or the system's own
// report still meets it. They are made and go in turn, as scopes nest: the newest holds
// the crash, then the one before it.
class Crash {
public:
  // Runs in the crash, so it may only read what is made already, and neither allocate nor
  // lock; returns how many parts it filled. On Linux on a stack of its own in the thread
  // that made this, so a stack that overflowed there still leaves its file; one of any
  // other thread's leaves none.
  using Last = std::size_t (*)(const void *context,
                               std::string_view what,
                               std::span<std::string_view> parts);
  // Which part says what crashed, after the file as it was before.
  static constexpr std::size_t said = 1;

  Crash(Last last, const void *context, const std::filesystem::path &file);
  ~Crash();
  Crash(const Crash &) = delete;
  Crash &operator=(const Crash &) = delete;

  struct Held; // what the crash reaches, in Platform.cpp
private:
  std::unique_ptr<Held> _held;
};

// A stop asked from outside the run, as Ctrl+C in the terminal that started it, a logout
// or a shutdown asks one, or the end of whatever read its output. While one lives, the
// first of each kind is noted rather than ending the process, so the run can end by
// itself and leave no mark of a crash, and a second Ctrl+C ends it at once, as the system
// would have. A kind the process started out ignoring stays ignored, as a hang-up under
// nohup. One lives at a time.
class Stop {
public:
  Stop();
  ~Stop();
  Stop(const Stop &) = delete;
  Stop &operator=(const Stop &) = delete;

  // What asked first, as SIGINT; empty while nothing has.
  std::string_view asked() const;
  // Once the run ended by itself: ends the process as what asked would have, so the
  // shell that started it knows a stop ended it. Returns while nothing has asked.
  void pass_on() const;

private:
  struct Held;
  std::unique_ptr<Held> _held; // what each kind did before
};

// A file held for one process at a time while this lives, which the next to ask waits
// for: one build at a time on a build tree, as two at once corrupt it. The file is made
// when missing. Throws naming the file.
class FileLock {
public:
  explicit FileLock(const std::filesystem::path &file);
  ~FileLock();
  FileLock(const FileLock &) = delete;
  FileLock &operator=(const FileLock &) = delete;

private:
  struct Held;
  std::unique_ptr<Held> _held; // the open file, whose closing lets go
};

// A file held while this lives, beside every other process holding it too, which the
// system lets go of however the process ends, a kill or the power gone included: so a
// run can tell whether another run still lives, where a process number another process
// may hold since could not. The file and its folder are made when missing, and stay.
// Throws naming the file.
class SharedLock {
public:
  explicit SharedLock(const std::filesystem::path &file);
  ~SharedLock();
  SharedLock(const SharedLock &) = delete;
  SharedLock &operator=(const SharedLock &) = delete;

  // Whether no other process held the file as this one took it.
  bool alone() const;

private:
  struct Held;
  std::unique_ptr<Held> _held; // the open file, whose closing lets go
};

// What a window hands on as it polls: a key by its name, typed text, the pointer in
// pixels from the window's top left, a button by its name, the wheel and focus.
class WindowInput {
public:
  virtual void key(std::string_view name, bool down) = 0;
  virtual void text(std::string_view typed) = 0;
  virtual void pointer(float x, float y) = 0;
  virtual void button(std::string_view name, bool down) = 0;
  virtual void wheel(float x, float y) = 0;
  virtual void focus(bool gained) = 0;
  // A gamepad's stick or trigger moved, as axis_named names them.
  virtual void axis(std::string_view name, float x, float y) = 0;

protected:
  ~WindowInput() = default;
};

// Whether a window names a key so, as the input command takes it too: the character a
// printable key prints in the keyboard's layout without shift, or the name of one that
// prints none, or of a gamepad's button, as gamepad_a.
bool key_named(std::string_view name);
// Whether a window names a gamepad's stick or trigger so: gamepad_left and
// gamepad_right, each an x and a y from -1 to 1, y down, and gamepad_left_trigger and
// gamepad_right_trigger, each an x from 0, let go, to 1.
bool axis_named(std::string_view name);

// The desktop GLFW reaches, which keeps process-wide state: set up once, as the first
// window opens, and let go as the run ends, so a window closed and opened again finds it
// as it left it. A second setup would make a new decorations context on Wayland, whose
// GTK plugin cannot set GTK up twice and says so (gtk_disable_setlocale).
class Desktop {
public:
  // Throws, naming why, when no display can hold a window.
  Desktop();
  ~Desktop();
  Desktop(const Desktop &) = delete;
  Desktop &operator=(const Desktop &) = delete;

  // What the display sent, taken while no window is open, so it never piles up.
  void poll() const;
};

// A window on the system's display, made by the system's own window file: a desktop's
// through GLFW (PlatformDesktop.cpp). Only a view that draws opens one (V07).
class Window {
public:
  // Maximized, size what restoring it gives, on a desktop that outlives it. Throws,
  // naming why, when the desktop holds no window.
  Window(const Desktop &desktop, const std::string &title, VkExtent2D size);
  ~Window();
  Window(const Window &) = delete;
  Window &operator=(const Window &) = delete;

  // Hands on the events since the last call; false when the window was asked to close
  // since then. It stays open, so the caller may refuse.
  bool poll(WindowInput &input) const;
  // Waits until the desktop sends the window something, and hands it on, or most at
  // most. A press of the close button stays for the next poll to answer, and a gamepad's
  // move wakes nothing, as no desktop sends one.
  void wait(WindowInput &input, std::chrono::nanoseconds most) const;
  // In pixels; zero while the window is minimized.
  VkExtent2D size() const;
  // The text the system's clipboard holds, empty when it holds none. Its owner may take
  // a moment to hand it over, which a paste, a person's act, waits for.
  std::string clipboard() const;
  // Throws where the desktop refuses it, as while another program holds the clipboard.
  void copy(const std::string &text) const;
  // The caller owns the surface and destroys it before the instance.
  VkSurfaceKHR surface(VkInstance instance) const;
  void title(const std::string &title) const;
  // Fills the monitor, or goes back where and as large as it was. Throws when the
  // desktop names no monitor.
  void fullscreen(bool fills) const;
  // Hides the pointer and holds it in the window, its moves unbounded, or lets it go.
  void lock_pointer(bool locked) const;

private:
  // What the system's window holds, in the file that makes it, as each system's differs;
  // behind a pointer too as the window's polls are const, and change it.
  struct Held;
  std::unique_ptr<Held> _held;
};

// What sokol_audio said went wrong last, set from the device's thread (Platform.cpp).
struct SpeakersTrouble;

// The system's default sound output, through sokol_audio, which keeps process-wide state,
// so one is open at a time: samples, 32-bit floats interleaved by channel, handed on as
// each frame makes them, which the device plays on its own thread after a buffer of
// buffered frames. A build without a backend's headers plays to no device.
class Speakers {
public:
  // Throws naming why when no device opens, or one opens at another rate.
  Speakers(std::uint32_t rate, std::uint32_t channels, std::uint32_t buffered);
  ~Speakers();
  Speakers(const Speakers &) = delete;
  Speakers &operator=(const Speakers &) = delete;

  // Whether a device hears them: false in a build without a backend.
  static bool heard();
  // How many frames ahead the device plays.
  std::uint32_t buffered() const;
  // As many of the samples as the device has room for; the rest drop, as a device that
  // fell behind skips rather than lags.
  void play(std::span<const float> samples) const;
  // What went wrong since the last call, as sokol_audio said it, from whichever thread;
  // empty when nothing did.
  std::string trouble() const;

private:
  std::unique_ptr<SpeakersTrouble> _trouble;
  std::uint32_t _channels = 0;
};

// The terminal vulpen writes to, when it runs in one.
class Terminal {
public:
  // Whether standard output shows color: a terminal that is not dumb, with no NO_COLOR
  // set (no-color.org).
  static bool colors();
  // What standard input holds now, up to a bound, without waiting for more, so a frame
  // never stalls on it (VK02); nothing once it has ended, and nothing yet while another
  // job holds the terminal it is, so a run in the background is never stopped for it.
  static std::optional<std::string> input();
  // Whether a person types at standard input: a terminal this run holds, not a pipe or a
  // file.
  static bool typed();
  // How many characters a row of standard output holds, as a row past it wraps; a common
  // width where it says none.
  static std::size_t columns();
  // Text that ends where it starts, the cursor at caret, in place of the row the cursor
  // is on, as a line being typed shows.
  static void draw(std::string_view text, std::size_t caret);
  // Back to the start of the row and clears it, so text prints in place of a line being
  // typed, which is drawn again after.
  static constexpr std::string_view clear_row = "\r\033[K";
};

// The terminal a person types at, each key taken as it comes, with no echo and no
// signal from a key, until it goes, which gives the terminal back as it found it; a line
// break still prints as one. Throws naming the call that failed (A02).
class RawTerminal {
public:
  RawTerminal();
  ~RawTerminal();
  RawTerminal(const RawTerminal &) = delete;
  RawTerminal &operator=(const RawTerminal &) = delete;

private:
  struct Saved;
  std::unique_ptr<Saved> _saved; // what it found, to give back
};

} // namespace VP
