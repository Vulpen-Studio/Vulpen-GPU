#include "contracts/Item.h"
#include "contracts/Preview.h"
#include "contracts/Rect.h"
#include "runtime/Operator.h"
#include "shared/Connections.h"
#include "shared/Presented.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

// "Behold, I have graven thee upon the palms of my hands; thy walls are continually
// before me." Isaiah 49:16

// Its kind while its kind param names none, its recipe's name. The kind names the menus'
// section a right press opens in pins showing nothing, as a plus on a panel of its kind
// makes them, where the menus part runs: the lines that fill them, begun in the
// terminal, where Tab completes the rest. And it labels the tab of pins of their own
// holding nothing, so they show as open, empty, and a strip stacking them with other
// contents has a tab to show them again by; its close mark lets them go, as the docking
// part takes the pins it added away.
constexpr std::string_view own_kind = "pins";
constexpr std::string_view menu_usage = "menu [<value>...]";

// The images a desk's output panel keeps in view, by node.port, as its holds param lists
// them: each an image a node of the desk's project makes, which a graph's box shows too,
// here at the panel's size, at its own aspect, live as the project runs, so a stage of a
// pipeline stays in sight while the person works elsewhere (plans 5, pins). A tab each,
// named for its node, after the tabs of the picture file open, which come through its
// file-tabs and show while no pin does, by the Rect it hands the image showing the
// file. A pin tab's press shows it, its close mark lets it go. As a pin is shown, the
// switch its switch param names shows this half, as image-file shows it as a file opens;
// as a file opens, that file shows, and while a pin shows, a press on a file's tab shows
// the file again, as param unset of shown. Pins of a panel of their own, as a pin's tab
// dragged out makes them, name no switch; holding nothing, as a plus makes them, they
// show a tab of their own. Showing neither a pin nor a file, a right press in its area
// opens the lines that fill it.
class Pins final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _holds = node.sets(holds_param) ? split_names(node.param<std::string>(holds_param))
                                    : std::vector<std::string>();
    const std::string shown =
        node.sets(shown_param) ? node.param<std::string>(shown_param) : std::string();
    _changed = std::exchange(_shown, shown) != shown || _changed;
    _project = node.param<std::string>(project_param);
    _switch = node.sets("switch") ? node.param<std::string>("switch") : std::string();
    _kind = node.sets(kind_param) ? node.param<std::string>(kind_param)
                                  : std::string(own_kind);
    _name = node.name();
    _view = node.view_name();
    _area = &node.input<VP_VIEW::Rect>("area");
    _file_tabs = connected(node.view(), _name, "file-tabs")
                     ? &node.input<VP_VIEW::Items>("file-tabs")
                     : nullptr;
    _tabs = &node.output<VP_VIEW::Items>("tabs");
    _file_area = &node.output<VP_VIEW::Rect>("file-area");
    _previews = node.upload<VP_VIEW::Preview>("previews", 1);
  }

  void cook(VP::Cook &frame) override {
    const std::string pinned = held(_shown) ? _shown : std::string();
    const std::size_t files = _file_tabs ? _file_tabs->size() : 0;
    if (opened() && !pinned.empty())
      frame.commands().send(
          std::format("{}: param unset {} {}", _view, _name, shown_param));
    else if (std::exchange(_changed, false) && !pinned.empty() && !_switch.empty())
      frame.commands().send(std::format("{}: param set {} shown second", _view, _switch));
    name_tabs(pinned);
    offer(frame, pinned.empty() && files == 0);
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
  // current. Pins of their own holding nothing show the empty tab.
  void name_tabs(const std::string &pinned) {
    _tabs->clear();
    if (_file_tabs)
      for (VP_VIEW::Item tab : *_file_tabs) {
        tab.current = tab.current && pinned.empty();
        if (!pinned.empty() && tab.command.empty())
          tab.command = std::format("{}: param unset {} {}", _view, _name, shown_param);
        _tabs->push_back(std::move(tab));
      }
    if (_holds.empty() && _tabs->empty() && _switch.empty())
      _tabs->push_back({.label = _kind,
                        .current = true,
                        .close = std::format("{}: panel hide {}", _view, _name)});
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

  // A right press in its area while it shows nothing opens the menus' output section
  // for it, where the menus part runs. The events are read in order, so a press is
  // tested where the pointer was then.
  void offer(VP::Cook &frame, bool empty) {
    for (const VP::Event &event : frame.input().events())
      if (event.kind == VP::Event::Kind::pointer) {
        _pointer = event.at;
      } else if (event.kind == VP::Event::Kind::button && event.down &&
                 event.name == "right" && empty && VP_VIEW::contains(*_area, _pointer)) {
        const std::vector<VP::Usage> usages = frame.commands().usages();
        if (std::ranges::find(usages, menu_usage, &VP::Usage::usage) != usages.end())
          frame.commands().send(std::format("{}: menu {} for {}", _view, _kind, _name));
      }
  }

  // Whether a file opened since the frame before, as a tab whose label that frame had
  // not: a picture opened in another's place takes its tab, so the count of tabs alone
  // would miss it. Not a close of another, nor the files a restart brings back with a pin
  // shown, there at its first frame. The labels are kept anew only as they change, so a
  // frame allocates nothing (CPP10).
  bool opened() {
    const std::span<const VP_VIEW::Item> tabs =
        _file_tabs ? std::span<const VP_VIEW::Item>(*_file_tabs)
                   : std::span<const VP_VIEW::Item>();
    if (_labels && std::ranges::equal(tabs, *_labels, {}, &VP_VIEW::Item::label))
      return false;
    const bool came = _labels && std::ranges::any_of(tabs, [&](const VP_VIEW::Item &tab) {
                        return std::ranges::find(*_labels, tab.label) == _labels->end();
                      });
    _labels.emplace();
    for (const VP_VIEW::Item &tab : tabs)
      _labels->push_back(tab.label);
    return came;
  }

  bool held(const std::string &image) const {
    return !image.empty() && std::ranges::find(_holds, image) != _holds.end();
  }

  std::vector<std::string> _holds; // as its param names them
  std::string _shown;              // the pin shown, as its shown param names it
  bool _changed = false;           // the pin shown changed since the frame before
  // The file tabs' labels as the frame before had them; none before the first frame.
  std::optional<std::vector<std::string>> _labels;
  std::string _project;            // the view whose nodes' images it holds
  std::string _switch;
  std::string _kind; // of the panel its app shows it in, as its kind param names it
  std::string _name;
  std::string _view; // the one it runs in, where its lines go
  glm::vec2 _pointer{}; // as the events so far left it
  const VP_VIEW::Rect *_area = nullptr;
  const VP_VIEW::Items *_file_tabs = nullptr; // a connection's; none for none
  VP_VIEW::Items *_tabs = nullptr;
  VP_VIEW::Rect *_file_area = nullptr;
  VP::Upload<VP_VIEW::Preview> _previews;
};

} // namespace

VP_OPERATOR(Pins);
