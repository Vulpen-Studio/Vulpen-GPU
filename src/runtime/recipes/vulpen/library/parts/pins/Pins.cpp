#include "contracts/Item.h"
#include "contracts/Preview.h"
#include "contracts/Rect.h"
#include "runtime/Operator.h"
#include "shared/Presented.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

// "Behold, I have graven thee upon the palms of my hands; thy walls are continually
// before me." Isaiah 49:16

// The images a desk's output panel keeps in view, by node.port, as its holds param lists
// them: each an image a node of the desk's project makes, which a graph's box shows too,
// here at the panel's size, at its own aspect, live as the project runs, so a stage of a
// pipeline stays in sight while the person works elsewhere (plans 5, pins). A tab each,
// named for its node, after the tabs of the picture file open, which come through its
// file-tabs and show while no pin does, by the Rect it hands the image showing the
// file. A pin tab's press shows it, its close mark lets it go. As a pin is shown, the
// switch its switch param names shows this half, as image-file shows it as a file opens;
// as a file opens, that file shows. Pins of a panel of their own, as a pin's tab dragged
// out makes them, name no switch.
class Pins final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _holds = node.sets(holds_param) ? split_names(node.param<std::string>(holds_param))
                                    : std::vector<std::string>();
    const std::string shown =
        node.sets(shown_param) ? node.param<std::string>(shown_param) : std::string();
    _changed = std::exchange(_shown, shown) != shown || _changed;
    _project = node.param<std::string>(project_param);
    _switch = node.sets("switch") ? node.param<std::string>("switch") : std::string();
    _name = node.name();
    _view = node.view_name();
    _area = &node.input<VP_VIEW::Rect>("area");
    _file_tabs = std::ranges::any_of(
                     node.view().connections,
                     [&](const VP::Connection &c) {
                       return std::ranges::any_of(c.to, [&](const VP::Endpoint &to) {
                         return to.node == _name && to.port == "file-tabs";
                       });
                     })
                     ? &node.input<VP_VIEW::Items>("file-tabs")
                     : nullptr;
    _tabs = &node.output<VP_VIEW::Items>("tabs");
    _file_area = &node.output<VP_VIEW::Rect>("file-area");
    _previews = node.upload<VP_VIEW::Preview>("previews", 1);
  }

  void cook(VP::Cook &frame) override {
    const std::string pinned = held(_shown) ? _shown : std::string();
    const std::size_t files = _file_tabs ? _file_tabs->size() : 0;
    if (std::exchange(_files, files) != files && files > 0 && !pinned.empty())
      frame.commands().send(
          std::format("{}: param unset {} {}", _view, _name, shown_param));
    else if (std::exchange(_changed, false) && !pinned.empty() && !_switch.empty())
      frame.commands().send(std::format("{}: param set {} shown second", _view, _switch));
    name_tabs(pinned);
    *_file_area = pinned.empty() ? *_area : VP_VIEW::Rect{};
    const std::span<VP_VIEW::Preview> previews = frame.write(_previews);
    std::uint32_t written = 0;
    if (const std::optional<std::uint32_t> image =
            pinned.empty()
                ? std::nullopt
                : frame.preview(_project == start_project ? "" : _project, pinned);
        image && *image != 0)
      previews[written++] = {
          .offset = _area->offset, .extent = _area->extent, .image = *image};
    frame.write(_previews, written);
  }

  // The file's tabs as they come, then a pin's each, named for its node; the one shown
  // current.
  void name_tabs(const std::string &pinned) {
    _tabs->clear();
    if (_file_tabs)
      for (VP_VIEW::Item tab : *_file_tabs) {
        tab.current = tab.current && pinned.empty();
        _tabs->push_back(std::move(tab));
      }
    for (const std::string &image : _holds) {
      std::vector<std::string> rest = _holds;
      std::erase(rest, image);
      _tabs->push_back(
          {.label = image.substr(0, image.rfind('.')),
           .command =
               std::format("{}: param set {} {} {}", _view, _name, shown_param, image),
           .current = image == pinned,
           .close = rest.empty()
                        ? std::format("{}: param unset {} {}", _view, _name, holds_param)
                        : std::format("{}: param set {} {} {}",
                                      _view,
                                      _name,
                                      holds_param,
                                      joined_names(rest))});
    }
  }

  bool held(const std::string &image) const {
    return !image.empty() && std::ranges::find(_holds, image) != _holds.end();
  }

  std::vector<std::string> _holds; // as its param names them
  std::string _shown;              // the pin shown, as its shown param names it
  bool _changed = false;           // the pin shown changed since the frame before
  std::size_t _files = 0;          // the file tabs as the frame before had them
  std::string _project;            // the view whose nodes' images it holds
  std::string _switch;
  std::string _name;
  std::string _view; // the one it runs in, where its lines go
  const VP_VIEW::Rect *_area = nullptr;
  const VP_VIEW::Items *_file_tabs = nullptr; // a connection's; none for none
  VP_VIEW::Items *_tabs = nullptr;
  VP_VIEW::Rect *_file_area = nullptr;
  VP::Upload<VP_VIEW::Preview> _previews;
};

} // namespace

VP_OPERATOR(Pins);
