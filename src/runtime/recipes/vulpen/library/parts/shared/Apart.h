#pragma once

#include "runtime/Operator.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

// "And he said unto them, Come ye yourselves apart into a desert place, and rest a while:
// for there were many coming and going, and they had no leisure so much as to eat."
// Mark 6:31

// A script a part runs apart, as diff, search and git marks run git: through the process
// port, so no frame waits on it and vulpen gains no port for it (V05). The node's program
// param names what runs it, its script param the script, from the node's folder. What it
// writes stays beside the part's own manifest (RP02), in a dotted folder, so the file
// port's saves there never make the views list their files anew, and git ignores it. The
// script writes each file whole, by a rename over it, and one of them last, which the
// file port watches: a run has ended once that file is new, whatever it holds.
class Apart {
public:
  using Clock = std::chrono::steady_clock;

  // The folder it writes in, from the node's, and the file in it the script writes last.
  void bind(VP::Bind &node, std::string_view kept, std::string_view last) {
    const std::filesystem::path folder(node.folder());
    _program = node.param<std::string>("program");
    _script = (folder / node.param<std::string>("script")).lexically_normal().string();
    _name = node.name();
    _view = node.view_name();
    _kept = (folder / kept).lexically_normal();
    _last = node.file(path(last));
  }

  // A file the script writes, by its name.
  std::string path(std::string_view name) const {
    return (_kept / name).string();
  }

  // Runs the script with these words. One that is no file, or a program that does not
  // start, is refused, naming the param that names another (A02).
  void start(VP::Call &call, std::vector<std::string> words) {
    if (std::error_code none; !std::filesystem::is_regular_file(_script, none))
      throw std::runtime_error(std::format(
          "script {} names no file; `{}: param set {} script <path>` names one",
          _script,
          _view,
          _name));
    if (std::error_code none; !std::filesystem::is_directory(_kept, none))
      call.files().make(_kept.string());
    _taken = call.files().version(_last);
    words.insert(words.begin(), _script);
    try {
      call.processes().start(_program, words);
    } catch (const std::runtime_error &failure) {
      throw std::runtime_error(
          std::format("{}; `{}: param set {} program <name>` names another",
                      failure.what(),
                      _view,
                      _name));
    }
    _asked = Clock::now();
  }

  // Whether a run started goes on, and how long it has; none for none.
  std::optional<Clock::duration> running() const {
    return _asked ? std::optional(Clock::now() - *_asked) : std::nullopt;
  }

  // The run is waited for no longer; whether one went on.
  bool stop_waiting() {
    return std::exchange(_asked, std::nullopt).has_value();
  }

  // What the file written last holds, at the first frame it is new, whether a run goes on
  // or not, as one given up may still write it.
  std::optional<std::string_view> written(VP::Cook &frame) {
    const std::uint64_t version = frame.files().version(_last);
    if (std::exchange(_taken, version) == version)
      return std::nullopt;
    return frame.files().text(_last);
  }

  // The same at the frame a run ends, and nothing while none goes on, which asks the disk
  // nothing. One that wrote nothing within its time is taken as never started, and named
  // by the line it ran for, as the script's own errors go nowhere a person reads (A02).
  std::optional<std::string_view>
  ended(VP::Cook &frame, std::chrono::seconds within, std::string_view line) {
    if (!_asked)
      return std::nullopt;
    const std::optional<std::string_view> text = written(frame);
    if (text)
      stop_waiting();
    else if (running() >= within) {
      stop_waiting();
      frame.log(
          VP::Level::error,
          std::format("{}; run it by hand to see why", wrote_nothing(line, within)));
    }
    return text;
  }

  // That a line's run wrote nothing in its time, and what ran.
  std::string wrote_nothing(std::string_view line, std::chrono::seconds within) const {
    return std::format(
        "{}: {} {} wrote nothing in {} s", line, _program, _script, within.count());
  }

private:
  std::string _program;
  std::string _script;
  std::string _name;
  std::string _view; // the one the node runs in, where its own lines go
  std::filesystem::path _kept;
  VP::File _last;
  std::optional<std::uint64_t> _taken; // the version of that file read last
  std::optional<Clock::time_point> _asked;
};

} // namespace
