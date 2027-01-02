#include "image-file/ImageFile.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Contracts.h"
#include "tools/bench/Fakes.h"

#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The library's ide/image-file: the picture file its file param names, shown in a tab
// of its own, whose close mark unsets the param. Opening a file, or none, hands it to
// the picture part its picture param names, or lets go of it there, and switches its
// switch to the preview, or back.

namespace VP::bench {

namespace {

using Params = std::vector<std::pair<std::string, std::string>>;

// A node with the commands the case hands it.
struct Framed {
  Running<ImageFile> node;
  FakeCommands commands;

  explicit Framed(Params params) : node(std::move(params)) {
    node.cook.command_port = &commands;
  }
};

} // namespace

void cases(Bench &bench) {
  // What the node asks for, and its tabs: one for a file, its close mark unsetting the
  // param; none without one.
  bench.check("ImageFile.cpp/ImageFile::bind", [](Rows &rows) {
    for (const Params &params :
         {Params{{"file", "/p/a.png"}, {"switch", "pane"}, {"picture", "decoder"}},
          Params{{"file", "\"/p/a b.png\""}, {"switch", "pane"}, {"picture", "decoder"}},
          Params{{"switch", "pane"}, {"picture", "decoder"}}}) {
      Running<ImageFile> node(params);
      node.bound();
      rows.row(std::format("{} -> {}; tabs {}",
                           show(params, rows.names()),
                           show(node.bind.asked, rows.names()),
                           show(node.port<VP_VIEW::Items>("tabs"), rows.names())));
    }
  });

  // A file opened: the picture part takes it, and the switch shows the preview, once;
  // another in its place likewise, a path holding a blank in quotes; the file unset: the
  // picture part lets go of it, the switch back.
  bench.check("ImageFile.cpp/ImageFile::cook", [](Rows &rows) {
    const auto step = [&](Framed &frame, std::string_view what) {
      frame.commands.sent.clear();
      frame.node.cooked();
      rows.row(
          std::format("{} -> sent {}", what, show(frame.commands.sent, rows.names())));
    };
    Framed frame({{"file", "/p/a.png"}, {"switch", "pane"}, {"picture", "decoder"}});
    frame.node.bound();
    step(frame, "a.png opened");
    step(frame, "and the frame after");
    frame.node.bind.params = {
        {"file", "/p/a b.png"}, {"switch", "pane"}, {"picture", "decoder"}};
    frame.node.bound();
    step(frame, "then a b.png opened in its place");
    frame.node.bound();
    step(frame, "bound again with the same file");
    frame.node.bind.params = {{"switch", "pane"}, {"picture", "decoder"}};
    frame.node.bound();
    step(frame, "bound again with no file");
    step(frame, "and the frame after");
    Framed none({{"switch", "pane"}, {"picture", "decoder"}});
    none.node.bound();
    step(none, "no file from the start");
  });
}

} // namespace VP::bench
