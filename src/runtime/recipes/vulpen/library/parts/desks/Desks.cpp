#include "contracts/Typed.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Presented.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// What each file's lines name a desk by, which the desk's own name takes the place of.
constexpr std::string_view desk_mark = "{desk}";
constexpr std::string_view typed_port = "typed";

// A line of a file with the desk's name for each mark in it.
std::string marked(std::string_view line, std::string_view desk) {
  std::string text;
  for (std::size_t at = line.find(desk_mark); at != std::string_view::npos;
       at = line.find(desk_mark)) {
    text.append(line.substr(0, at)).append(desk);
    line.remove_prefix(at + desk_mark.size());
  }
  return text.append(line);
}

// "And he will shew you a large upper room furnished and prepared: there make ready for
// us." Mark 14:15

// Adds a desk at its first frame: a node inside its own, named for the folder of the view
// vulpen started with, as cli, which the lines of its files fill with panels, as a person
// typing them would. A file is a list of edits beside its host's manifest, in the order
// its files param names them; a line marked {desk} names the desk there, and one starting
// with # is a note. Then the desk is listed before the node its before param names, and
// the nodes its last param names inside the desk after its panels, so what draws over the
// panels, as the docking part's frames, stays over them. Each edit answers what it did,
// so a line answering nothing was refused: the first takes the desk away again, with all
// it added, naming the file and the line (A02), the refusal's own cause in the log above
// it. A desk a replay of the log added already, as a restart's, is left as it is. Either
// way, the node its focus param names inside the desk then has the keys, unless a line
// gave them to a node first, as a script may, which its typed input shows; no replay
// gives them, as a focus line edits nothing the log keeps.
class Desks final : public VP::Operator {
  // A file of lines: as its param names it, and the file the node reads.
  struct Lines {
    std::string name;
    std::string path;
    VP::File file;
  };

  void bind(VP::Bind &node) override {
    _name = node.name();
    _view = node.view_name();
    const std::filesystem::path folder = node.view().file.parent_path();
    _files.clear();
    for (const std::string &name : split_names(node.param<std::string>("files"))) {
      const std::string path = (folder / name).string();
      _files.push_back({.name = name, .path = path, .file = node.file(path)});
    }
    _before = node.param<std::string>("before");
    _last = node.sets("last") ? split_names(node.param<std::string>("last"))
                              : std::vector<std::string>();
    _focus = node.sets("focus") ? node.param<std::string>("focus") : std::string();
    const bool typed = std::ranges::any_of(
        node.view().connections, [&](const VP::Connection &connection) {
          return std::ranges::any_of(connection.to, [&](const VP::Endpoint &to) {
            return to.node == _name && to.port == typed_port;
          });
        });
    _typed = typed ? &node.input<VP_VIEW::Typed>(typed_port) : nullptr;
  }

  void cook(VP::Cook &frame) override {
    if (std::exchange(_started, true))
      return;
    const std::string desk = frame.view("")->file.parent_path().filename().string();
    const std::string node = std::format("{}.{}", _name, desk);
    const VP::View &own = *frame.view(_view);
    if (std::ranges::find(own.nodes, node, &VP::Node::name) == own.nodes.end() &&
        !add(frame, desk, node))
      return;
    // A focus line answers nothing as it works, as a press into a panel sends one; one
    // refused says so in the log.
    if (!_focus.empty() && (!_typed || _typed->focus.empty()))
      frame.commands().send(std::format("{}: focus {}.{}", _view, node, _focus));
  }

  // Whether the desk came whole: false once a line was refused, which took it away again.
  bool add(VP::Cook &frame, std::string_view desk, const std::string &node) {
    VP::CommandPort &commands = frame.commands();
    const auto sent = [&](std::string_view line) {
      return !commands.send(std::format("{}: {}", _view, line)).empty();
    };
    const auto refused = [&](std::string_view why) {
      frame.log(VP::Level::error, std::format("desk {} goes again: {}", desk, why));
      sent(std::format("node remove keep {}", node));
      return false;
    };
    if (!sent(std::format("node add {}", node))) {
      frame.log(VP::Level::error, std::format("{} adds no desk {}", _name, desk));
      return false;
    }
    for (const Lines &file : _files) {
      std::string_view text = frame.files().text(file.file);
      if (text.empty() && !exists(frame.files(), file.path))
        return refused(std::format("{} names no file {}", _name, file.path));
      for (std::size_t number = 1; !text.empty(); ++number) {
        const std::size_t end = std::min(text.find('\n'), text.size());
        std::string_view line = text.substr(0, end);
        text.remove_prefix(std::min(end + 1, text.size()));
        if (line.ends_with('\r')) // as a checkout on Windows may write it
          line.remove_suffix(1);
        if (line.empty() || line.starts_with('#'))
          continue;
        if (!sent(marked(line, desk)))
          return refused(std::format("{}:{} was refused", file.name, number));
      }
    }
    sent(std::format("node move {} {}", node, _before));
    for (const std::string &last : _last)
      sent(std::format("node move {}.{} {}", node, last, _before));
    return true;
  }

  // Whether a file is there, as an empty one reads the same as none.
  static bool exists(VP::FilePort &files, const std::string &path) {
    const std::filesystem::path file(path);
    const std::vector<std::string> names = files.list(file.parent_path().string());
    return std::ranges::find(names, file.filename().string()) != names.end();
  }

  std::string _name;
  std::string _view; // the one it runs in, which its lines edit
  std::vector<Lines> _files;
  std::string _before;
  std::vector<std::string> _last;
  std::string
      _focus; // the node inside a desk that has the keys as it comes; none for none
  const VP_VIEW::Typed *_typed = nullptr; // the keys part's, if connected: whose keys
  bool _started = false;                  // whether its first frame looked for the desk
};

} // namespace

VP_OPERATOR(Desks);
