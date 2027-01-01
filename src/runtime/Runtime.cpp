// The top of the tree, which owns every module and runs the loop. It runs past 1200 lines
// (CPP12): the flags a run starts with, the loop with its rebuilds and swaps, and the
// commands that choose a GPU and how windows show all reach the modules only it holds
// (A01).
#include "runtime/Runtime.h"

#include "baseclasses/Engine.h"
#include "baseclasses/Fail.h"
#include "baseclasses/Log.h"
#include "baseclasses/Platform.h"
#include "runtime/Commands.h"
#include "runtime/Edits.h"
#include "runtime/Live.h"
#include "runtime/Manifest.h"
#include "runtime/Modules.h"
#include "runtime/Ports.h"
#include "runtime/Schedule.h"
#include "runtime/Text.h"
#include "runtime/View.h"
#include "runtime/Views.h"

#include <algorithm>
#include <bit>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <format>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace VP {

namespace {

// "And the seventh angel sounded; and there were great voices in heaven, saying, The
// kingdoms of this world are become the kingdoms of our Lord, and of his Christ; and he
// shall reign for ever and ever." Revelation 11:15

constexpr const char *usage =
    "usage: vulpen <view.vlp> [<view.vlp>...] [--frames N] [--first-frame N] [--fps N]\n"
    "              [--size WxH] [--log error|warn|info|debug] [--log-file FILE]\n"
    "              [--source FILE] [--restart FILE]";
constexpr std::uint32_t default_fps = 60;
// The view an exported program is built for, named for it; empty for vulpen.
constexpr std::string_view exported = VP_EXPORTED;
// The run logs an exported program keeps in its player's folder, newest first, as
// run.sh keeps vulpen's, so the folder stays bounded however often it runs (A03).
constexpr std::size_t kept_logs = 20;

// A new run's log in the player's folder, named for when it starts, as run.sh names
// vulpen's, the oldest going past the newest kept_logs, so a player sends the folder
// as it is and it says what went wrong (RC09).
std::filesystem::path next_log(const std::filesystem::path &folder) {
  std::vector<std::filesystem::path> logs;
  std::error_code none;
  for (const std::filesystem::directory_entry &entry :
       std::filesystem::directory_iterator(folder, none))
    if (const std::string name = entry.path().filename().string();
        name.starts_with("run-") && name.ends_with(".log"))
      logs.push_back(entry.path());
  std::ranges::sort(logs);
  for (std::size_t index = 0; index + kept_logs <= logs.size(); ++index)
    Files::remove(logs[index]);
  const auto now = std::chrono::floor<std::chrono::seconds>(Clocks::system());
  return folder / std::format("run-{:%Y%m%dT%H%M%S}Z.log", now);
}

// The frame's share of the second's samples, counted from the frame index, so each
// frame's samples fall where its seconds do and none is lost to rounding (C01).
std::size_t sound_frames(std::uint64_t frame, std::uint64_t fps) {
  constexpr std::uint64_t rate = SoundPort::sample_rate;
  return static_cast<std::size_t>((frame + 1) * rate / fps - frame * rate / fps);
}
constexpr VkExtent2D window_size{.width = 1280, .height = 720};
// Beside vulpen, what quit restart hands the new vulpen to replay.
constexpr const char *restart_file = "restart.log";
// Beside that, each project's save point (Views::save_points).
constexpr const char *restart_saved = "restart.saved";
// In .vulpen/ beside the start view's manifest while a run runs (Running).
constexpr std::string_view running_file = "running.ini";
// The code of a run that never started, as its flags, its view or a node in it is wrong:
// apart from 1, a run that failed as it ran, so a script tells the two apart.
constexpr int never_started = 2;
// How soon and how near a press must follow the one before, of the same button, to count
// one more in a row, as a double click's second does: one place for every part (C02).
constexpr auto press_interval = std::chrono::milliseconds(500);
// How often the run's end looks whether the live build it waits for ended, which takes
// seconds: often enough that the wait adds nothing a person notices.
constexpr auto build_poll = std::chrono::milliseconds(50);
// With no input this long, a window showing the apps' own panels alone, as the ide with
// no project's picture in it, idles: a frame each idle period, so the GPU, the desktop
// and a battery rest, and what comes by itself, as an answer or a build's end, still
// shows as it comes. Longer than any glide the parts make.
constexpr auto idles_after = std::chrono::seconds(10);
constexpr auto idle_period = std::chrono::milliseconds(200);
constexpr float press_reach = 6.0f; // pixels, either way

// Width x height, as 1280x720; a refusal names the whole of it. Neither is 0, which would
// read as no size given and say nothing.
VkExtent2D size_of(std::string_view flag, std::string_view text) {
  const std::size_t by = text.find('x');
  const std::optional<std::uint32_t> width = number_in<std::uint32_t>(text.substr(0, by));
  const std::optional<std::uint32_t> height =
      by == std::string_view::npos ? std::nullopt
                                   : number_in<std::uint32_t>(text.substr(by + 1));
  if (!width || !height || *width == 0 || *height == 0)
    fail("{} {} is no size: a width and a height, each at least 1, as 1280x720\n{}",
         flag,
         text,
         usage);
  return {*width, *height};
}

template <class T> T number(std::string_view flag, std::string_view text) {
  const std::optional<T> value = number_in<T>(text);
  if (!value)
    fail("{} {} is not a whole number\n{}", flag, text, usage);
  return *value;
}

// What a window's title, a desktop's dock and Windows name Vulpen by (run.sh's desktop
// entry, src/runtime/icon/vulpen.rc.in).
constexpr std::string_view product = "Vulpen";

// A window's title names the view lines go to, as the desk shown does, then Vulpen; with
// none current, the start view, or Vulpen alone where that is the library's, as the cli's
// and the ide's are. An exported program is its view's own, so it names that alone.
std::string title(std::string_view current, const View &start) {
  if (!exported.empty())
    return std::string(exported);
  const std::string_view shown =
      !current.empty() || start.name == library_view ? current : start.name;
  return shown.empty() ? std::string(product) : std::format("{} - {}", shown, product);
}

// The window hands its input to the port as the input command does (V07); neither goes
// through the log, as a replay rebuilds the graph, not the input that drove it. While
// window pointer ignore holds, the desktop's pointer goes unheard: a person's mouse
// would land between a script's presses, which the input command's lines alone make then.
class Feed final : public WindowInput {
public:
  explicit Feed(Ports &ports) : _ports(ports) {}

private:
  void key(std::string_view name, bool down) override {
    _ports.add({.kind = Event::Kind::key, .down = down, .name = std::string(name)});
  }
  void text(std::string_view typed) override {
    _ports.add({.kind = Event::Kind::text, .name = std::string(typed)});
  }
  void pointer(float x, float y) override {
    if (_ports.ignores_pointer())
      return;
    _pointer = {x, y};
    _ports.add({.kind = Event::Kind::pointer, .at = _pointer});
  }
  void button(std::string_view name, bool down) override {
    if (_ports.ignores_pointer())
      return;
    _ports.add({.kind = Event::Kind::button,
                .down = down,
                .name = std::string(name),
                .presses = down ? pressed(name) : 0});
  }
  void wheel(float x, float y) override {
    if (_ports.ignores_pointer())
      return;
    _ports.add({.kind = Event::Kind::wheel, .turn = {x, y}});
  }
  void focus(bool gained) override {
    _ports.add({.kind = Event::Kind::focus, .down = gained});
  }
  void axis(std::string_view name, float x, float y) override {
    _ports.add({.kind = Event::Kind::axis, .name = std::string(name), .at = {x, y}});
  }

  // The press's place in its row, which the clock alone tells, so it is counted here, as
  // the window hands it on; the input command is given it.
  std::uint32_t pressed(std::string_view button) {
    const auto now = Clocks::steady();
    const glm::vec2 by = _pointer - _press.where;
    const bool again = button == _press.button && now - _press.at <= press_interval &&
                       std::abs(by.x) <= press_reach && std::abs(by.y) <= press_reach;
    _press = {std::string(button), now, _pointer, again ? _press.presses + 1 : 1};
    return _press.presses;
  }

  // The press before, for the next to count from.
  struct Press {
    std::string button;
    std::chrono::steady_clock::time_point at;
    glm::vec2 where{};
    std::uint32_t presses = 0;
  };

  Ports &_ports;
  glm::vec2 _pointer{};
  Press _press;
};

// The kind of GPU the launches of a view take first, as a person chooses for the
// machine, kept in .vulpen/gpu.ini beside the manifest vulpen starts with and read before
// the engine picks its device. Vulkan cannot move a running device, so gpu toggle records
// the choice for the next launch and says so, rather than seem to switch; on a machine
// with no GPU of the other kind it leaves the choice as it was, and says that.
class Preference final : public CommandHandler {
public:
  Preference(Commands &commands,
             const Log &log,
             const Engine &engine,
             std::filesystem::path file,
             std::string prefer)
      : _log(log), _engine(engine), _file(std::move(file)), _prefer(std::move(prefer)),
        _show(commands.add(
            "gpu", "says which GPU runs, and which kind the next launch takes", *this)),
        _toggle(commands.add("gpu toggle",
                             "makes the next launch prefer the other kind of GPU, "
                             "integrated or discrete, than it would take now, where one "
                             "is; this run stays on its own",
                             *this)) {}

  // The kind a file's prefer line names, empty for none; a kind no GPU is stops the run,
  // naming the file (A02).
  static std::string read(const std::filesystem::path &file) {
    const std::string text = Files::text(file);
    for (const std::string_view line : lines_in(text)) {
      const std::size_t equals = line.find('=');
      if (equals == std::string_view::npos || trim(line.substr(0, equals)) != key)
        continue;
      const std::string_view kind = trim(line.substr(equals + 1));
      if (kind != integrated && kind != discrete)
        fail("{}: {} = {} is no kind of GPU: {} or {}",
             file.string(),
             key,
             kind,
             integrated,
             discrete);
      return std::string(kind);
    }
    return {};
  }

private:
  static constexpr std::string_view key = "prefer";
  static constexpr std::string_view integrated = "integrated";
  static constexpr std::string_view discrete = "discrete";

  // The kind the next launch takes, as the engine would choose it among the GPUs it
  // found, so a choice no GPU here meets says what is taken in its place.
  void command(Call &call) override {
    if (call.is(_toggle))
      toggle();
    const std::string_view next = _engine.takes(_prefer);
    const std::string why =
        _prefer.empty()   ? std::string(", the fastest")
        : _prefer == next ? std::string()
                          : std::format(", as no {} one meets the floor here", _prefer);
    call.reply(std::format(
        "runs on {}; the next launch takes the {} GPU{}", _engine.device(), next, why));
  }

  void toggle() {
    const std::string_view now = _engine.takes(_prefer);
    const std::string_view other = now == discrete ? integrated : discrete;
    if (_engine.takes(other) != other) {
      _log.write(Level::warn,
                 Tag::gpu,
                 std::format("gpu toggle: no {} GPU here meets the Vulkan floor, so the "
                             "next launch takes the {} GPU still",
                             other,
                             now));
      return;
    }
    _prefer = other;
    Files::save(_file,
                std::format("# The kind of GPU vulpen takes first here; gpu toggle "
                            "writes it.\n{} = {}\n",
                            key,
                            _prefer));
    _log.write(Level::warn,
               Tag::gpu,
               std::format("the next launch prefers the {} GPU; this run stays on {}",
                           _prefer,
                           _engine.device()));
  }

  const Log &_log;
  const Engine &_engine;
  const std::filesystem::path _file;
  std::string _prefer; // empty for the fastest
  Command _show;
  Command _toggle;
};

// The mark a run leaves while it runs, in .vulpen/ beside the manifest vulpen starts
// with: its process's number, its log's file where it keeps one, in which a crash
// leaves its report, and the projects it hosts, whose files hold each edit at once,
// whether a view save kept it or not. The run takes it away as it ends by itself: by
// quit, as its frames or its input run out, with a node in error as it starts, and by
// quit restart before the new vulpen runs. Every run of the view also holds the lock
// beside it while it lives, which the system lets go of however the run ends. So a mark
// found while no other run holds the lock says the run before ended some other way: a
// crash, a kill, a lost GPU or the power gone, whichever process holds its number since.
// A run of the same view at once finds the lock held: the newer takes the mark over, and
// the older then leaves it be.
class Running final {
public:
  // log: this run's, empty for none. Throws naming a file it cannot write.
  Running(std::filesystem::path file, const std::filesystem::path &log)
      : _file(std::move(file)), _lock(lock_beside(_file)), _log(log.string()) {
    const std::string before = Files::text(_file);
    _crashed = _lock.alone() && process_in(before);
    if (_crashed) {
      _log_before = std::string(value_in(before, log_key));
      for (const auto name : std::views::split(value_in(before, projects_key), ','))
        if (const std::string_view project =
                trim(std::string_view(name.begin(), name.end()));
            !project.empty())
          _projects_before.emplace_back(project);
    } else if (!_lock.alone()) {
      _beside = process_in(before);
    }
    Files::save(_file, text());
  }

  // Whether the run before ended some other way than by itself.
  bool crashed() const {
    return _crashed;
  }

  // The log of such a run, as its mark named it; empty where it kept none.
  const std::filesystem::path &log_before() const {
    return _log_before;
  }

  // The projects such a run hosted as it ended, as its mark named them.
  const std::vector<std::string> &projects_before() const {
    return _projects_before;
  }

  // The projects this run hosts, named in its mark where they changed since it last
  // named them, while the mark is this run's still. A mark that cannot be written is
  // said, and stays as it was.
  void hosts(std::vector<std::string> projects, const Log &log) {
    if (projects == _projects)
      return;
    _projects = std::move(projects);
    try {
      if (process_in(Files::text(_file)) == process_id())
        Files::save(_file, text());
    } catch (const std::exception &failure) {
      log.write(Level::warn, Tag::run, failure.what());
    }
  }

  // Whether another run of the view lives beside this one, as the lock says, and its
  // process as the mark named it before this run took the mark over; none for a mark
  // that named none.
  bool beside() const {
    return !_lock.alone();
  }
  std::optional<unsigned long> process_beside() const {
    return _beside;
  }

  // The run ends by itself: its mark goes, unless a run of the same view took it over
  // since. A mark that cannot go is said, as the next start would take this run for one
  // that crashed.
  void end(const Log &log) const {
    try {
      if (process_in(Files::text(_file)) == process_id())
        Files::remove(_file);
    } catch (const std::exception &failure) {
      log.write(Level::warn,
                Tag::run,
                std::format("{}: the next start takes this run for one that crashed",
                            failure.what()));
    }
  }

private:
  static constexpr std::string_view head =
      "# The process running this view, which takes this file away as it ends by\n"
      "# itself; a start that finds it while no run holds running.lock knows the run\n"
      "# crashed, reads the crash's report in the log named here, and names the\n"
      "# projects it hosted, whose files are as it left them.\n";
  static constexpr std::string_view key = "process";
  static constexpr std::string_view log_key = "log";
  static constexpr std::string_view projects_key = "projects";
  static constexpr std::string_view lock_file = "running.lock";

  static std::filesystem::path lock_beside(const std::filesystem::path &mark) {
    return std::filesystem::path(mark).replace_filename(lock_file);
  }

  // The number its line names; none for none.
  static std::optional<unsigned long> process_in(std::string_view text) {
    for (const std::string_view line : lines_in(text)) {
      const std::size_t equals = line.find('=');
      if (equals == std::string_view::npos || trim(line.substr(0, equals)) != key)
        continue;
      const std::string_view number = trim(line.substr(equals + 1));
      unsigned long process = 0;
      const auto [end, error] =
          std::from_chars(number.data(), number.data() + number.size(), process);
      if (error == std::errc() && end == number.data() + number.size() && process != 0)
        return process;
    }
    return std::nullopt;
  }

  // What the first line of a key holds, whole after it; empty for none.
  static std::string_view value_in(std::string_view text, std::string_view named) {
    for (const std::string_view line : lines_in(text))
      if (const std::size_t equals = line.find('=');
          equals != std::string_view::npos && trim(line.substr(0, equals)) == named)
        return trim(line.substr(equals + 1));
    return {};
  }

  // The mark as it stands: the process, its log where it keeps one, and the projects
  // it hosts where it hosts any.
  std::string text() const {
    std::string text = std::format("{}{} = {}\n", head, key, process_id());
    if (!_log.empty())
      text += std::format("{} = {}\n", log_key, _log);
    if (!_projects.empty())
      text += std::format("{} = {}\n", projects_key, joined(_projects));
    return text;
  }

  const std::filesystem::path _file;
  const SharedLock _lock; // held from before the mark is read till the run ends
  const std::string _log; // this run's, which its mark names
  std::vector<std::string> _projects; // as the mark names them now
  bool _crashed = false;
  std::filesystem::path _log_before;
  std::vector<std::string> _projects_before;
  std::optional<unsigned long> _beside;
};

// What ended the run before, as the report in its log says it: the log its mark named,
// or this run's own where it goes on in that file, whose runs before the log hands.
// None where the mark named no log, where the log is gone, and where it holds no report,
// as after a kill.
std::optional<CrashBefore> crash_before(const std::filesystem::path &log,
                                        const std::filesystem::path &own,
                                        const Log &now) {
  if (log.empty())
    return std::nullopt;
  std::error_code none;
  std::optional<Log::Crashed> report =
      !own.empty() && std::filesystem::equivalent(log, own, none)
          ? Log::crash_in(now.earlier())
          : Log::crash_in(Files::text(log));
  if (!report)
    return std::nullopt;
  return CrashBefore{.what = std::move(report->what),
                     .node = std::move(report->node),
                     .view = std::move(report->view),
                     .log = log.string()};
}

// How the windows show what is drawn: the samples a pixel of every view's window, the
// window or the image a host shows one in, whether the window waits for the display, and
// whether it fills its monitor, which it does only while it waits: in mailbox mode a
// compositor on another GPU than vulpen's ran out of memory copying the frames and took
// the desktop down (a hybrid laptop, 11-24). Beside the window command's other forms,
// which the input port answers, as these reach the GPU. A new count waits for the next
// frame's prepare, since no frame may record with pipelines made for the render pass it
// replaces.
class Presenting final : public CommandHandler {
public:
  Presenting(Commands &commands, Engine &engine, Ports &ports)
      : _engine(engine), _ports(ports),
        _vsync_on(commands.add("window vsync on",
                               "presents a frame each refresh of the display, in FIFO "
                               "mode",
                               *this)),
        _vsync_off(
            commands.add("window vsync off",
                         "presents as fast as the GPU draws, in mailbox mode where "
                         "the window offers it; not while the window fills its monitor",
                         *this)),
        _fullscreen_on(
            commands.add("window fullscreen on",
                         "makes the window fill its monitor, while vsync is on",
                         *this)),
        _fullscreen_off(commands.add(
            "window fullscreen off", "puts the window back where and as it was", *this)),
        _samples(commands.add("window samples <value>",
                              "draws every window with that many samples a pixel, "
                              "resolved as its draws end, so their edges come out "
                              "smooth: 1, 2, 4 or 8, of those the GPU offers",
                              *this)) {}

  // What the windows take from the next frame.
  VkSampleCountFlagBits samples() const {
    return _wanted;
  }
  // The count kept, when the GPU had no room for the one asked for.
  void keep(VkSampleCountFlagBits samples) {
    _wanted = samples;
  }

private:
  void command(Call &call) override {
    if (call.is(_samples))
      return call.reply(sample(call.arguments().front()));
    if (call.is(_fullscreen_on) || call.is(_fullscreen_off))
      return call.reply(fullscreen(call.is(_fullscreen_on)));
    const bool on = call.is(_vsync_on);
    if (!on && _ports.fills())
      throw std::runtime_error(
          "vsync stays on while the window fills its monitor; window fullscreen off "
          "first");
    const std::string mode = _engine.vsync(on);
    if (mode.empty())
      return call.reply(std::format(
          "set vsync {}; no window is open, so it waits for one", on ? "on" : "off"));
    call.reply(on ? "made the window present a frame each refresh, in FIFO mode"
               : mode == "FIFO" ? "made the window present in FIFO mode still, as it "
                                  "offers no mailbox mode"
                                : "made the window present as fast as the GPU draws, in "
                                  "mailbox mode");
  }

  std::string fullscreen(bool fills) {
    if (fills && !_engine.vsync())
      throw std::runtime_error(
          "the window fills its monitor only while vsync is on, as a compositor on "
          "another GPU may run out of memory copying frames presented faster; window "
          "vsync on first");
    _ports.fullscreen(fills);
    const std::string done =
        fills ? "made the window fill its monitor" : "put the window back as it was";
    return static_cast<const InputPort &>(_ports).windowed()
               ? done
               : done + "; no window is open, so it waits for one";
  }

  std::string sample(std::string_view word) {
    const VkSampleCountFlags counts = _engine.sample_counts();
    const std::optional<std::uint32_t> count = number_in<std::uint32_t>(word);
    if (!count || !std::has_single_bit(*count) || (counts & *count) == 0) {
      std::string offered;
      constexpr auto least = static_cast<std::uint32_t>(VK_SAMPLE_COUNT_1_BIT);
      constexpr auto most = static_cast<std::uint32_t>(VK_SAMPLE_COUNT_64_BIT);
      for (std::uint32_t bit = least; bit <= most; bit <<= 1)
        if ((counts & bit) != 0)
          offered += std::format("{}{}", offered.empty() ? "" : ", ", bit);
      fail("{} is no count of samples this GPU draws a window with: {}", word, offered);
    }
    _wanted = static_cast<VkSampleCountFlagBits>(*count);
    return std::format(
        "set every window to {} sample{} a pixel", *count, *count == 1 ? "" : "s");
  }

  Engine &_engine;
  Ports &_ports; // the window's, whose fullscreen it sets
  VkSampleCountFlagBits _wanted = VK_SAMPLE_COUNT_1_BIT;
  Command _vsync_on;
  Command _vsync_off;
  Command _fullscreen_on;
  Command _fullscreen_off;
  Command _samples;
};

// Owns every module and runs the loop.
class Runtime {
public:
  Runtime(std::span<char *const> arguments, std::string_view build, const Stop &stop);
  ~Runtime();
  Runtime(const Runtime &) = delete;
  Runtime &operator=(const Runtime &) = delete;

  // What runs in this vulpen's place once quit restart built it, and the run ended for
  // it: the new vulpen, as the build wrote it where this one was.
  struct Relaunch {
    std::filesystem::path program;
    std::vector<std::string> arguments;
  };

  int run();
  const std::optional<Relaunch> &relaunch() const;

private:
  struct Options {
    std::filesystem::path manifest;
    // The views it hosts from the start, beside the projects, as the cli hosts the ide.
    std::vector<std::filesystem::path> hosted;
    std::uint64_t frames = 0; // 0 runs until stopped
    // Where the frame count starts, so a test reaches years of frames in a moment (A03).
    std::uint64_t first_frame = 0;
    std::uint32_t fps = 0; // 0 runs unpaced
    // While no window is open: the size of the images draws render into, and of the
    // frame block's resolution, so a run renders headless (V07). Zero renders none.
    VkExtent2D size{};
    Level log = Level::warn;
    // Where the log keeps what it prints too; empty for nowhere.
    std::filesystem::path log_file;
    // A file of commands, one a line, that the port runs before the first frame.
    std::filesystem::path source;
    // As source, the session quit restart carries, whose failure ends no run.
    std::filesystem::path restart;
  };

  static Options parse(std::span<char *const> arguments);
  bool start();
  void host();
  void loop();
  void watch();
  void ended_build();
  void unanswered(std::string_view why);
  void lost(std::string_view why);
  void left();
  std::optional<std::string> set_aside();
  int ended();
  void swap(std::span<const std::string> failed);
  void open_window(const std::string &title);
  void name_window();
  Relaunch restarted(std::uint64_t ran);
  // framed: the frame before cooked, so its previews are taken (Views::pull); a swap
  // prepares too, before the frame after it cooks.
  void prepare(bool framed = false);
  void gather();
  bool ok() const;
  // The run ends failing with code, its last line saying why, and the log keeps what led
  // there (RC09). Returns the code.
  int failed(int code, std::string_view why) const;

  const Options _options;
  const Stop &_stop; // a stop asked from outside, which ends the run at its next frame
  // Its path as it started: a build that replaces the file leaves the running one
  // nameless.
  const std::filesystem::path _executable = Files::executable();
  const Log _log;
  // Node code's std::cout and std::cerr, into the log, from the first bind to the last.
  Printed _printed{_log};
  // The build tree's views, where the schedules look.
  const std::filesystem::path _mirror = _executable.parent_path() / VP_MIRROR_FOLDER;
  // A build the run's end meets goes on to its end, as one cut short leaves the build
  // tree half written, so these two go after the window and the GPU, and the process
  // ends once the build does.
  std::unique_ptr<Live> _live;
  std::unique_ptr<Restart> _restart;
  std::optional<Desktop> _desktop; // from the first window on, outliving each
  std::optional<Window> _window;   // outlives the engine, which draws into it
  bool _windowless = false;        // the window could not open: no frame tries again
  std::string _titled;             // the current view the window's title names
  // How much the session had kept when quit refused the close button's last press.
  std::optional<std::size_t> _close_refused_at;
  std::optional<Engine> _engine;
  Modules _modules; // outlives the schedules, whose operators run its code
  Recipes _recipes; // outlives the views and the file port, which unfold from it
  Ports _ports{_log, _recipes, _mirror};
  Feed _feed{_ports};
  Commands _commands;
  std::optional<CrashBefore> _crash; // what ended the run before, which the wiring names
  std::optional<Wiring> _wiring; // what every schedule borrows, once the engine exists
  std::optional<Views> _views;
  std::optional<Edits> _edits;           // goes before the views it changes
  std::optional<Preference> _preference; // goes before the engine it names
  std::optional<Presenting> _presenting; // and this before the engine it changes
  std::optional<Running> _running;       // this run's mark, while it runs
  std::optional<Relaunch> _relaunch;
  std::filesystem::path _kept; // the start view's folder, whose .vulpen keeps the session
  bool _aside = false;         // set_aside set the unsaved work aside already
  // Why the run ends with 1, said as it ends: work an ending nobody answered set aside,
  // or lost.
  std::vector<std::string> _failing;
  // A quit ended the run while the live build ran, and that build ended well: what waited
  // for it is no failing, as the person went on and the next run runs it. A run that
  // ended its --frames gave them on the old code, which is one.
  bool _built_at_quit = false;
  // Every view's, in the order a frame runs them; the passes are gathered only when a
  // schedule changed, so a frame allocates nothing for them (CPP10).
  std::vector<Pass> _passes;
  bool _pictured = true; // Views::pictured, as gathered
  std::vector<VkBuffer> _clears;
  std::vector<Copy> _copies;
};

} // namespace

Runtime::Runtime(std::span<char *const> arguments,
                 std::string_view build,
                 const Stop &stop)
    : _options(parse(arguments)), _stop(stop),
      _log(_options.log, build, _options.log_file.string()),
      _commands(_log, _ports, _ports) {
  _ports.listen(_commands);
}

// The views' buffers go before the engine, so the last frame must be done with them
// first. A lost device is said again rather than thrown: a throw out of a destructor
// would end the process before the log's last lines.
Runtime::~Runtime() {
  if (_engine)
    try {
      _engine->wait();
    } catch (const std::exception &failure) {
      _log.write(Level::error, Tag::run, failure.what());
    }
}

// A flag given twice is refused, as its first value would be read and dropped (A02); and
// a flag's name is known before its value is taken, so a misspelt one is named as such.
// A flag is no value, so one left without its value is named, not the flag after it as
// a value that does not fit, as the --log-file run.sh ends its line with.
Runtime::Options Runtime::parse(std::span<char *const> arguments) {
  Options options{.fps = default_fps};
  std::vector<std::string_view> given;
  for (std::size_t index = 1; index < arguments.size(); ++index) {
    const std::string_view argument = arguments[index];
    if (!argument.starts_with("--")) {
      if (options.manifest.empty())
        options.manifest = argument;
      else
        options.hosted.emplace_back(argument);
      continue;
    }
    if (std::ranges::find(given, argument) != given.end())
      fail("{} is given twice\n{}", argument, usage);
    given.push_back(argument);
    const auto value = [&] {
      if (index + 1 == arguments.size())
        fail("{} needs a value\n{}", argument, usage);
      if (const std::string_view next = arguments[index + 1]; next.starts_with("--"))
        fail("{} needs a value, and {} is the next flag\n{}", argument, next, usage);
      return std::string_view(arguments[++index]);
    };
    if (argument == "--frames") {
      options.frames = number<std::uint64_t>(argument, value());
    } else if (argument == "--first-frame") {
      options.first_frame = number<std::uint64_t>(argument, value());
    } else if (argument == "--fps") {
      options.fps = number<std::uint32_t>(argument, value());
    } else if (argument == "--size") {
      options.size = size_of(argument, value());
    } else if (argument == "--source") {
      options.source = value();
    } else if (argument == "--restart") {
      options.restart = value();
    } else if (argument == "--log-file") {
      options.log_file = value();
    } else if (argument == "--log") {
      const std::string_view named = value();
      const std::optional<Level> level = level_named(named);
      if (!level)
        fail("--log {} is no level\n{}", named, usage);
      options.log = *level;
    } else {
      fail("unknown argument {}{}\n{}",
           argument,
           argument.find('=') == std::string_view::npos
               ? ""
               : "; a value follows its flag after a blank, as --frames 2",
           usage);
    }
  }
  // Its own view, as its players start it: its folder in views/ beside the program, where
  // the program finds the view's shaders too (RP02); and its log in the player's folder.
  if (options.manifest.empty() && !exported.empty())
    options.manifest =
        Files::executable().parent_path() / VP_MIRROR_FOLDER / exported / "view.vlp";
  if (options.log_file.empty() && !exported.empty())
    options.log_file = next_log(Files::user_folder(exported) / "logs");
  return options;
}

int Runtime::run() {
  if (_options.manifest.empty()) {
    std::puts(usage);
    return 0;
  }
  // A failure that ends the run is a log line like any other error (RC04). One before the
  // frames, as a line of --source refused, ends the run by itself too, so its mark goes;
  // one out of them, as a lost GPU, leaves the mark for the next start, as a crash does.
  // One before the views run, as a view that does not load, ends it with 2, as it never
  // started; a line of --source refused, a script's mistake, and one out of the frames
  // with 1, as every way a run fails.
  bool started = false;
  bool framing = false;
  try {
    if (!start()) {
      if (_running)
        _running->end(_log);
      return failed(never_started, "the run never started, as a node is in error");
    }
    _log.pin();
    host();
    started = true;
    if (!_options.source.empty())
      _commands.source(_options.source);
    // A line that no longer runs, as one an engine change refuses, leaves the views as
    // replayed so far, rather than ending the run the session goes on in.
    if (!_options.restart.empty())
      try {
        // An app's view whose carried line was refused comes back whole, as its file.
        for (const std::string &view : _commands.source(_options.restart, true))
          _views->as_file(view);
        _log.write(Level::info,
                   Tag::run,
                   std::format("restarted: replayed {}", _options.restart.string()));
      } catch (const std::runtime_error &failure) {
        _log.write(Level::error,
                   Tag::run,
                   std::format("restart: {}; the views go on as replayed so far",
                               failure.what()));
      }
    if (!_options.restart.empty())
      try {
        _views->take_save_points(
            Files::text(_options.restart.parent_path() / restart_saved));
      } catch (const std::runtime_error &failure) {
        _log.write(
            Level::error,
            Tag::run,
            std::format("restart: {}; each project's files, as they are now, count "
                        "as its last view save left them",
                        failure.what()));
      }
    framing = true;
    loop();
    // The last frame's passes may still read the buffers a rebuild would destroy.
    _engine->wait();
    prepare();
    // The run ended by itself, as a throw out of here, a lost GPU, does not.
    if (_running)
      _running->end(_log);
  } catch (const std::exception &failure) {
    _log.write(Level::error, Tag::run, failure.what());
    if (_running && !framing)
      _running->end(_log);
    return !started ? failed(never_started, "the run never started, as said above")
           : framing
               ? failed(1, "the run failed as it ran, as said above")
               : failed(1, std::format("{} refused a line", _options.source.string()));
  }
  return ended();
}

// Its lines named from the file's folder, where source resolves them (V08). A stop from
// outside ends the process as its signal would (Stop::pass_on), so the shell sees that
// in place of code.
int Runtime::failed(int code, std::string_view why) const {
  const std::string_view asked = _stop.asked();
  _log.write(Level::error,
             Tag::run,
             asked.empty() ? std::format("the run ends with {}: {}", code, why)
                           : std::format("the run ends as {} asked: {}", asked, why));
  _log.failed(_commands.session_lines(_options.log_file.parent_path()));
  return code;
}

// The run's code by how it ended: 0 as all went well, and 1 for each way it did not,
// which its last line names: work an ending nobody answered set aside or lost, a piped
// line refused, a node in error, or one that ran code older than its files.
int Runtime::ended() {
  std::vector<std::string> why = std::move(_failing);
  if (const std::optional<std::string> &line = _commands.refused_piped())
    why.push_back(std::format("a piped line was refused: {}", *line));
  for (const Schedule *const schedule : _views->schedules())
    std::ranges::move(schedule->failings(_built_at_quit), std::back_inserter(why));
  return why.empty() ? 0 : failed(1, joined(why, "; "));
}

// Each named for its folder, as view load names a project, by a line the log keeps (V08).
// Built before the script runs, as the start view is, so the script may use
// their commands, and the window opens as theirs draw; the views a manifest hosts build
// with the first frame, after the script, as before. Lines go to the last project named,
// and the start says so, as view load has them go to what it loads; an app takes none, as
// the ide beside it, and a restart's log says itself where they went.
void Runtime::host() {
  if (_options.hosted.empty())
    return;
  std::string last;
  for (const std::filesystem::path &file : _options.hosted) {
    const std::string name =
        std::filesystem::absolute(file).parent_path().filename().string();
    _commands.run(std::format("view add {} {}", name, VP::quoted(file.string())));
    if (const View *const view = _commands.view(name); view && !Manifest::app(*view))
      last = name;
  }
  if (!last.empty() && _options.restart.empty())
    std::fputs(_commands.run(std::format("view switch {}", last)).c_str(), stdout);
  prepare();
}

// False when a node is in error.
bool Runtime::start() {
  const std::filesystem::path build = _executable.parent_path();
  View view = Views::read(_log, _options.manifest);
  const std::filesystem::path folder = Manifest::root(view);
  // An exported program writes nothing beside what it ships, which may be read only: its
  // player's files go to the system's folder for them.
  const std::filesystem::path kept =
      exported.empty() ? view.file.parent_path() : Files::user_folder(exported);
  if (!exported.empty())
    _ports.keep_apart(view.file.parent_path(), kept);
  _kept = kept;
  // Only a view that draws into the window opens one; every other view runs headless
  // (V07), its draws into images at --size.
  View flat = Manifest::flatten(view, _recipes);
  Schedule::name_colors(flat, nullptr, _mirror);
  const bool shows = draws_into_window(flat);
  _log.write(Level::info,
             Tag::run,
             std::format("view {} from {}: {}",
                         view.name,
                         view.file.string(),
                         shows ? "a node draws into the window, so it opens one"
                               : "no node draws into the window, so it runs headless"));
  if (shows)
    open_window(title(_commands.current(), view));
  _ports.attach(_window ? &*_window : nullptr);
  // The mark this run leaves while it runs, made before the GPU is, so a run the driver
  // ends leaves it too; a run whose folder takes none runs on, unmarked.
  try {
    std::error_code none;
    _running.emplace(kept / session_folder / running_file,
                     _options.log_file.empty()
                         ? std::filesystem::path()
                         : std::filesystem::absolute(_options.log_file, none));
  } catch (const std::exception &failure) {
    _log.write(Level::warn, Tag::run, failure.what());
  }
  // A hard end puts no project back as quit force does, and the run's save points went
  // with it: so the start after names the projects it hosted, as a warning, whose files
  // hold whatever it changed since each one's last view save.
  const bool crashed = _running && _running->crashed();
  if (crashed)
    _log.write(
        _running->projects_before().empty() ? Level::info : Level::warn,
        Tag::run,
        std::format(
            "the last run of {} did not end by itself (a crash, a kill or a lost GPU): "
            "{}parts may bring back less of what they kept",
            view.file.parent_path().filename().string(),
            _running->projects_before().empty()
                ? std::string()
                : std::format("the files of {} are as it left them, with whatever it "
                              "changed since each one's last view save, which no quit "
                              "force puts back now; ",
                              joined(_running->projects_before(), " and "))));
  // A second run of a view writes the files the first writes, the view's and its
  // projects' as each saves and the session's beside the mark, so it says so, as an
  // error every level shows (A02), and runs on: which of the two ends is the person's
  // to say (A00). The run a quit restart ends is no second one, though it may still
  // live as the new one starts.
  if (_running && _running->beside() && _options.restart.empty())
    _log.write(
        Level::error,
        Tag::run,
        std::format(
            "another vulpen runs {} already{}: both write the same files, a project's as "
            "each saves it and the session's in {}, so one may write over what the other "
            "kept",
            view.file.parent_path().filename().string(),
            _running->process_beside()
                ? std::format(", as process {}", *_running->process_beside())
                : std::string(),
            named_from(kept / session_folder, std::filesystem::current_path())
                .generic_string()));
  // A crash is said where every level shows it, with the log that holds its report: the
  // run it ended printed none of it, and a part may leave a project out for it.
  if (crashed && (_crash = crash_before(_running->log_before(), _options.log_file, _log)))
    _log.write(
        Level::error,
        Tag::run,
        std::format(
            "the last run of {} crashed{}: {}; its report is in {}",
            view.file.parent_path().filename().string(),
            _crash->node.empty() ? std::string()
            : _crash->view.empty()
                ? std::format(" in node {}", _crash->node)
                : std::format(" in node {} of view {}", _crash->node, _crash->view),
            _crash->what,
            named_from(_crash->log, std::filesystem::current_path()).generic_string()));
  // The kind of GPU a person chose for the launches of this view.
  const std::filesystem::path choice = kept / session_folder / "gpu.ini";
  std::string prefer = Preference::read(choice);
  _engine.emplace(_log, _window ? &*_window : nullptr, prefer);
  _preference.emplace(_commands, _log, *_engine, choice, std::move(prefer));
  _presenting.emplace(_commands, *_engine, _ports);
  _restart = std::make_unique<Restart>(_commands, _log, build);
  _wiring.emplace(Wiring{.engine = *_engine,
                         .pipelines = _engine->pipelines(),
                         .resources = _engine->resources(),
                         .render_pass = _engine->render_pass(),
                         .samples = VK_SAMPLE_COUNT_1_BIT,
                         .modules = _modules,
                         .log = _log,
                         .views = _mirror,
                         .commands = _commands,
                         .ports = _ports,
                         .crashed_before = crashed,
                         .crash_before = _crash ? &*_crash : nullptr});
  _views.emplace(*_wiring, std::move(view), _commands, _recipes, &Edits::lines);
  _commands.look_in(*_views);
  _commands.aside_by([this] { return set_aside(); });
  _edits.emplace(_commands, *_views);
  if (!ok())
    return false;
  if constexpr (VP_LIVE) {
    _live = std::make_unique<Live>(_views->roots(), build);
    _log.write(Level::info,
               Tag::mod,
               std::format("live code: a save under {} swaps in", folder.string()));
  }
  gather();
  return true;
}

void Runtime::loop() {
  const auto period =
      _options.fps == 0
          ? std::chrono::nanoseconds::zero()
          : std::chrono::nanoseconds(std::chrono::seconds(1)) / _options.fps;
  // Seconds count frames at the run's rate, so a replay sees the same time (C01); an
  // unpaced run counts them at the default rate.
  const double rate = _options.fps == 0 ? default_fps : _options.fps;
  const auto started = Clocks::steady();
  auto next = started;
  // What the nodes read nothing at as this frame cooks so far, which decides the views
  // that wake as it cooks.
  const Views::Unread reads =
      [this](std::string_view view, std::string_view node, std::string_view port) {
        return _ports.was_unread(view, node, port);
      };
  VkExtent2D resolution{}; // the frame's, which its C++ and its shaders read alike
  std::uint64_t frames = 0;
  auto heard = started;     // when input came last, the start counting as some
  std::uint64_t passed = 0; // the frames' numbers an idling window drew none for
  for (; !_commands.quitting() && (_options.frames == 0 || frames < _options.frames);
       ++frames) {
    // A stop from outside, as Ctrl+C or a shutdown asks one, ends the run as nobody
    // answered it (unanswered); ended by itself, the run leaves no mark of a crash.
    if (const std::string_view asked = _stop.asked(); !asked.empty()) {
      _log.write(
          Level::info,
          Tag::run,
          std::format("stop asked by {}: the run ends as quit force ends it", asked));
      unanswered(std::format("the stop {} asked", asked));
      break;
    }
    // The close button asks as quit does, so a node holding work keeps the run (V06);
    // pressed again once quit refused, with nothing saved, closed or changed since, it
    // ends the run anyway, as nobody answered, so a window never stays open for good. A
    // press after more work asks again: the session's count of what it kept only grows,
    // as undo leaves it, so the work done since shows however long the history is.
    if (_window && !_window->poll(_feed)) {
      const std::size_t kept = _commands.session().size();
      if (_close_refused_at == kept) {
        unanswered("the close button pressed again");
        break;
      }
      _commands.send("quit");
      if (_commands.quitting())
        break;
      _close_refused_at = kept;
    }
    // The end of piped input ends a run no window or --frames holds, as no line is left
    // to come, the lines it brought run; a person at the terminal ends one by quit.
    if (const TerminalPort &terminal = _ports;
        !_window && _options.frames == 0 && terminal.ended() && !terminal.typed()) {
      unanswered("the end of input");
      break;
    }
    if (!_window && _desktop)
      _desktop->poll();
    _engine->wait();
    // While the schedules whose passes the frame before ran still run: a swap or a
    // rebuild below may replace them.
    for (Schedule *const schedule : _views->schedules())
      schedule->time(_engine->times(), _engine->barriers());
    if (_live && !_restart->asked())
      watch();
    // Before this frame cooks, so the new vulpen counts on from it.
    if (_restart->ready(_live.get()))
      try {
        _relaunch = restarted(frames);
        break;
      } catch (const std::exception &failure) {
        _log.write(Level::error,
                   Tag::run,
                   std::format("quit restart: {}; the run goes on", failure.what()));
      }
    if (_ports.relisted())
      _views->relist();
    prepare(true);
    _ports.frame();
    _commands.frame();
    name_window();
    const std::uint64_t frame = _options.first_frame + frames;
    const double seconds = static_cast<double>(frame) / rate;
    _ports.start_sound(sound_frames(frame, static_cast<std::uint64_t>(rate)));
    // Read as the swapchain will be made for it, so C++ lays out what shaders map. A
    // window with no size, as one minimized on Windows, keeps the last it had.
    if (const VkExtent2D size = _window ? _window->size() : _options.size;
        !_window || (size.width != 0 && size.height != 0))
      resolution = size;
    _clears.clear();
    _copies.clear();
    // A view resting that a view cooked before it shows now, as a desk shown this frame
    // does its project, wakes before it cooks, so this frame draws it anew.
    bool woke = false;
    for (Schedule *const schedule : _views->schedules()) {
      woke = _views->wake(*schedule, reads) || woke;
      schedule->cook(frame, seconds, resolution);
      std::ranges::copy(schedule->take_clears(), std::back_inserter(_clears));
      std::ranges::copy(schedule->take_copies(), std::back_inserter(_copies));
    }
    if (woke)
      gather();
    const glm::vec2 cursor = static_cast<const InputPort &>(_ports).pointer();
    _engine->run(
        _clears, _copies, _passes, frame, seconds, {cursor.x, cursor.y}, resolution);
    _ports.play_sound();
    const auto now = Clocks::steady();
    if (_ports.heard() || _commands.typed())
      heard = now;
    next = std::max(next + period, now);
    std::this_thread::sleep_until(next);
    // Whatever the desktop sends ends the wait. The frames' number goes on by those not
    // drawn, so its seconds stay true; a run of --frames, unpaced or with no window
    // never idles, so a replay's frames are as they were (C01, V08).
    if (_window && !_pictured && _options.frames == 0 && period.count() > 0 &&
        period < idle_period && now - heard >= idles_after && _ports.silent()) {
      _window->wait(_feed, idle_period - period);
      const std::int64_t over = (Clocks::steady() - next) / period;
      next += over * period;
      frames += static_cast<std::uint64_t>(over);
      passed += static_cast<std::uint64_t>(over);
    }
  }
  const std::chrono::duration<double> ran = Clocks::steady() - started;
  _log.write(Level::info,
             Tag::run,
             std::format("ran {} frames in {:.2f} s", frames - passed, ran.count()));
  // The run lasts the frames --frames asked, as asked: each project's files stay as the
  // session left them, but what a node held is lost, which the run names.
  if (_options.frames != 0 && frames == _options.frames && !_commands.quitting()) {
    lost("the last of --frames");
    left();
  }
  if (_live && _live->building() && !_window)
    ended_build();
  // A run that ended with its terminal still held is never silent.
  if ((_live && _live->building()) || _restart->building())
    _log.write(Level::warn,
               Tag::mod,
               "a build runs: the window and the GPU go now, and vulpen ends once the "
               "build does");
}

// With no window, the live build the run ended in is waited for here, so a short run, as
// a script's, says why the code it ran was old, as a long one says it live; a window
// goes at once instead, as it would hang. A failure while files moved, as the first
// build of a view run.sh failed on, ran the old code all the same. The modules hear how
// it ended, so the run's last line says of a node that waited whether it failed.
void Runtime::ended_build() {
  _log.write(Level::warn, Tag::mod, "a build runs: vulpen ends once it does");
  while (_live->building())
    std::this_thread::sleep_for(build_poll);
  const Live::Build build = _live->poll();
  _modules.building(false);
  _modules.builds_ended(_live->built(),
                        _live->failed(),
                        build == Live::Build::unsettled,
                        Modules::builds_loadable());
  _built_at_quit = build == Live::Build::succeeded && _commands.quitting();
  if (build == Live::Build::failed || build == Live::Build::unsettled)
    _log.write(Level::error,
               Tag::mod,
               std::format("live: the build of {} failed, so the run ended on its old "
                           "code\n{}",
                           joined(_live->failed()),
                           _live->errors()));
}

// An ending nobody answered, as the end of piped input, a stop from outside or the close
// button pressed again: what no view save kept is set aside first, so the run loses none
// of it, and then put back by quit force, which finds it set aside already, as its last
// view save left each project. It ends with 1, naming where the work went, and so does
// work a node held, which nothing sets aside. Work that cannot be set aside is not put
// back either: its files stay as the session left them. With nothing to put back, the run
// just ends.
void Runtime::unanswered(std::string_view why) {
  lost(why);
  std::optional<std::string> aside;
  try {
    aside = set_aside();
  } catch (const std::exception &failure) {
    _log.write(Level::error, Tag::run, failure.what());
    _failing.push_back(
        std::format("{} could not set aside what no view save kept, so the "
                    "projects' files stay as the session left them",
                    why));
    return;
  }
  if (!aside)
    return;
  _failing.push_back(std::format("{} set aside what no view save kept: {}", why, *aside));
  _commands.send("quit force");
}

// Work a node held as the run ends, which no file keeps, so the run ends with 1 naming
// it.
void Runtime::lost(std::string_view why) {
  for (const std::string_view held : _commands.holding())
    _failing.push_back(std::format("{} lost what a node held, {}", why, held));
}

// A node's folder a script's line made, as a drop's, whose node no manifest names, as a
// script vulpen starts with writes none: it stays, as the run was asked to leave files,
// so the same script's next run would refuse to make it again with no word why (V08).
void Runtime::left() {
  ViewLookup &views = *_views;
  for (const std::string &name : views.names())
    for (const std::string &file : views.unkept(name)) {
      std::string node = file.ends_with('/') ? file.substr(0, file.size() - 1) : "";
      std::ranges::replace(node, '/', '.');
      if (!node.empty() && views.find(name)->node(node))
        _log.write(
            Level::warn,
            Tag::run,
            std::format("{} stays in {}, though no view save kept its node, so the "
                        "next run finds a folder that is no node's: a view save "
                        "before the last frame keeps the node, a quit force takes "
                        "the folder back",
                        file,
                        view_said(name)));
    }
}

// What no view save kept, as it is: the lines that make each project so from its last
// save, which source replays on it (V08), beside a copy of each file that differs, as
// an editor's writes are no lines. What it said where it went; none while every project
// is kept, or the run plays projects alone, as their files stay as they are (RA04).
// Once a run, for whichever asks first: an ending nobody answered, or quit force, which
// that ending sends too.
std::optional<std::string> Runtime::set_aside() {
  ViewLookup &views = *_views;
  if (views.played() || _aside)
    return std::nullopt;
  std::vector<std::pair<const View *, std::vector<std::string>>> unkept;
  for (const std::string &name : views.names())
    if (std::vector<std::string> files = views.unkept(name); !files.empty())
      unkept.emplace_back(views.find(name), std::move(files));
  if (unkept.empty())
    return std::nullopt;
  const auto now = std::chrono::floor<std::chrono::seconds>(Clocks::system());
  // Numbered where a run before ended in the same second, so neither's work is written
  // over, nor its copies refused as there already.
  std::filesystem::path lines;
  for (int run = 1; lines.empty() || std::filesystem::exists(lines); ++run)
    lines = _kept / session_folder /
            std::format("unsaved-{:%Y%m%dT%H%M%S}Z{}.log",
                        now,
                        run == 1 ? std::string() : std::format("-{}", run));
  Files::save(lines, _views->unsaved(lines.parent_path(), true));
  _aside = true;
  const std::filesystem::path copies = std::filesystem::path(lines).replace_extension();
  std::size_t copied = 0;
  for (const auto &[view, files] : unkept)
    for (const std::string &file : files) {
      const std::filesystem::path from = view->file.parent_path() / file;
      std::error_code gone;
      if (file.ends_with('/') || !std::filesystem::is_regular_file(from, gone))
        continue;
      Files::copy(from, copies / view->file.parent_path().filename() / file);
      ++copied;
    }
  return std::format(
      "--source {} replays it on the projects as saved{}",
      lines.string(),
      copied == 0   ? std::string()
      : copied == 1 ? std::format(", and {} holds the file as it was", copies.string())
                    : std::format(", and {} holds the {} files as they were",
                                  copies.string(),
                                  copied));
}

void Runtime::watch() {
  const Live::Build build = _live->poll();
  switch (build) {
    case Live::Build::started:
      _modules.building(true);
      _log.write(
          Level::debug, Tag::mod, "a file changed; building the modules and shaders");
      break;
    case Live::Build::failed:
      _log.write(
          Level::error,
          Tag::mod,
          std::format("live: the build of {} failed, so its running code stays\n{}",
                      joined(_live->failed()),
                      _live->errors()));
      _log.write(Level::debug, Tag::mod, "live: the whole build said\n" + _live->said());
      [[fallthrough]];
    case Live::Build::unsettled:
    case Live::Build::succeeded:
      // A view whose build met files still changing keeps its modules, as a failed one
      // does, till it builds again once they settle; not marked failed, its nodes wait
      // for that build quietly. The other views' modules swap in now, as the build
      // ended, and so their nodes need not wait on a build that may never come, as for
      // a view closed before the files settle.
      _modules.building(false);
      _modules.builds_ended(_live->built(),
                            _live->failed(),
                            build == Live::Build::unsettled,
                            Modules::builds_loadable());
      // Each module would refuse to load, and every node with C++ would drop out; a
      // shader would read a frame block this engine does not write.
      if (_modules.headers_changed()) {
        _log.write(Level::warn,
                   Tag::mod,
                   "live: the engine's headers changed, so the modules and shaders built "
                   "now cannot load into this vulpen, and none swaps in; quit restart "
                   "builds the engine and runs it");
        _views->reload(_modules.waited());
        break;
      }
      swap(_live->failed());
      break;
    case Live::Build::none:
      break;
  }
  // A manifest written alone, by a person or another program, builds nothing, but its
  // view must run as it says (V00), and a save would refuse to write over it.
  if (const std::vector<std::string> views = _live->reread(); !views.empty())
    _views->reload(views);
  if (const std::filesystem::path changed = _live->engine_changed(); !changed.empty())
    _log.write(
        Level::warn,
        Tag::mod,
        std::format("live: {} changed since this vulpen was built, and only a "
                    "restart runs the engine anew: quit restart builds it and runs "
                    "it",
                    changed.string()));
}

// Between frames, with the GPU idle: swaps what the build rewrote and keeps the rest; a
// view that failed to build keeps its modules, as its nodes share contracts (V03), which
// some built and others not would read otherwise.
void Runtime::swap(std::span<const std::string> failed) {
  std::vector<std::string> rewritten = _modules.rewritten();
  std::erase_if(rewritten, [&](const std::string &module) {
    return std::ranges::any_of(failed, [&](const std::string &view) {
      return module.starts_with(view) && module.size() > view.size() &&
             module[view.size()] == '/';
    });
  });
  prepare();
  for (Schedule *const schedule : _views->schedules())
    schedule->drop_operators(rewritten);
  // A module another build rewrote, as run.sh's, leaves its nodes without their C++
  // until its view rebuilds too.
  std::vector<std::string> views = _live->built();
  // And those whose nodes waited for the build to load their modules.
  std::ranges::move(_modules.waited(), std::back_inserter(views));
  for (const std::string &module : rewritten) {
    _modules.unload(module);
    views.push_back(module.substr(0, module.find('/')));
  }
  _views->reload(views);
  // Rebuilt now, not at the next frame, so the line below follows what the swap did and
  // any error it met.
  prepare();
  _log.write(Level::info,
             Tag::mod,
             std::format("built in {:.2f} s and swapped{}{}",
                         _live->took().count(),
                         rewritten.empty() ? "" : "; new modules: ",
                         joined(rewritten)));
}

// The schedules the next frame runs. The window follows the views first (V07): it opens
// before the rebuild that brings the first draw into it, so the draw has a window to
// draw into, and closes once no node of any view draws into it, which the log says at
// the level a run prints by default, as a window gone with the run going on is never
// silent.
void Runtime::prepare(bool framed) {
  if (_views->shows() != _window.has_value() && !_windowless) {
    _log.write(_window ? Level::warn : Level::info,
               Tag::run,
               _window ? "no node draws into the window, so it closes"
                       : "a node draws into the window, so it opens");
    if (_window) {
      _engine->close();
      _ports.attach(nullptr);
      _window.reset();
    } else {
      open_window(title(_commands.current(), _views->view()));
      _ports.attach(_window ? &*_window : nullptr);
    }
    _wiring->render_pass = _engine->render_pass();
  }
  // New samples for the windows make their render passes again, so every view's draws
  // get pipelines that fit them before this frame records any.
  if (const VkSampleCountFlagBits samples = _presenting->samples();
      samples != _wiring->samples) {
    try {
      _engine->samples(samples);
      _wiring->samples = samples;
    } catch (const std::runtime_error &failure) {
      _log.write(Level::error,
                 Tag::gpu,
                 std::format("window samples {}: {}; every window keeps {}",
                             static_cast<std::uint32_t>(samples),
                             failure.what(),
                             static_cast<std::uint32_t>(_wiring->samples)));
      _engine->samples(_wiring->samples);
      _presenting->keep(_wiring->samples);
    }
    _wiring->render_pass = _engine->render_pass();
    _views->refit();
  }
  // Before the ports go on to this frame, which forgets what the frame before read.
  const bool rebuilt = _views->rebuild();
  const bool pulled = _views->pull(
      [&](std::string_view view, std::string_view node, std::string_view port) {
        return _ports.was_unread(view, node, port);
      },
      rebuilt,
      framed);
  if (rebuilt || pulled)
    gather();
}

// A window that cannot open, as with no display, ends no run (V07): the draws into it go
// nowhere, which the log says once, as no later frame tries again. At the start the
// engine is not made yet, and takes the window as it is made.
void Runtime::open_window(const std::string &title) {
  try {
    if (!_desktop)
      _desktop.emplace();
    _window.emplace(*_desktop, title, window_size);
    if (_engine)
      _engine->open(*_window);
  } catch (const std::runtime_error &failure) {
    _window.reset();
    _windowless = true;
    _log.write(Level::error,
               Tag::run,
               std::format("the window cannot open, so the draws into it go nowhere and "
                           "the run goes on: {}",
                           failure.what()));
  }
}

// The window's title follows the view lines go to once it changed, so a frame where it
// stays allocates nothing (CPP10); a title the window command set holds over it.
void Runtime::name_window() {
  const std::string_view current = _commands.current();
  if (!_window || current == _titled)
    return;
  _titled.assign(current);
  _ports.name_window(title(current, _views->view()));
}

void Runtime::gather() {
  _passes.clear();
  _views->gather(_passes);
  _pictured = _views->pictured();
  // In the run's mark, for the start after a hard end: a run that plays projects alone
  // edits none, so it names none.
  if (ViewLookup &views = *_views; _running && !views.played())
    _running->hosts(_views->projects(), _log);
  if (_live)
    _live->watch(_views->roots());
}

// Whether no node of any view is in error.
bool Runtime::ok() const {
  return std::ranges::all_of(_views->schedules(), &Schedule::ok);
}

// The start view alone, as the replay hosts the views the arguments named;
// the replay in place of a script, the projects' save points beside it; the frames on
// from the next; the other options as they were.
Runtime::Relaunch Runtime::restarted(std::uint64_t ran) {
  const std::filesystem::path replay = _executable.parent_path() / restart_file;
  Files::save(replay, _views->unsaved(replay.parent_path()) + _commands.switch_back());
  Files::save(replay.parent_path() / restart_saved, _views->save_points());
  std::vector<std::string> arguments{
      _views->view().file.string(),
      "--restart",
      replay.string(),
      "--first-frame",
      std::to_string(_options.first_frame + ran),
      "--fps",
      std::to_string(_options.fps),
      "--log",
      std::string(level_names[static_cast<std::size_t>(_options.log)])};
  if (_options.frames != 0)
    arguments.insert(arguments.end(),
                     {"--frames", std::to_string(_options.frames - ran)});
  if (_options.size.width != 0)
    arguments.insert(
        arguments.end(),
        {"--size", std::format("{}x{}", _options.size.width, _options.size.height)});
  if (!_options.log_file.empty())
    arguments.insert(arguments.end(), {"--log-file", _options.log_file.string()});
  return {_executable, std::move(arguments)};
}

const std::optional<Runtime::Relaunch> &Runtime::relaunch() const {
  return _relaunch;
}

// The new vulpen runs only once this one is gone, its window, its GPU and its terminal
// given back, as it takes them all anew. A stop asked from outside ends the process once
// the run ended by itself, as the stop would have ended it.
int run(std::span<char *const> arguments, std::string_view build) {
  const Stop stop;
  std::optional<Runtime::Relaunch> relaunch;
  int code = 0;
  {
    Runtime runtime(arguments, build, stop);
    code = runtime.run();
    relaunch = runtime.relaunch();
  }
  stop.pass_on();
  if (relaunch)
    Shell::replace(relaunch->program, relaunch->arguments);
  return code;
}

} // namespace VP
