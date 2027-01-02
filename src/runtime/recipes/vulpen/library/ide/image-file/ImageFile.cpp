#include "contracts/Item.h"
#include "runtime/Operator.h"
#include "shared/Strip.h"

#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace {

// "But we all, with open face beholding as in a glass the glory of the Lord, are changed
// into the same image from glory to glory, even as by the Spirit of the Lord."
// 2 Corinthians 3:18

// At the label's end, so a tab cut short, which loses what its label starts with, still
// says it is a preview.
constexpr std::string_view preview_label = "{} (preview)";

// The tab of the image file its file param names, a preview, whose close mark lets go of
// the file, as param unset. The file it hands to the picture part its picture param
// names, by that part's file param, which decodes it and reads it again once it changes
// on disk, and with none named clears its picture, so the pixels go with the file (A03).
// Its switch param names the switch whose second half shows the picture, set to it as a
// file opens and back as it closes, so a preview takes the place of what the first half
// shows while it is open, and the person is shown the file opened.
class ImageFile final : public VP::Operator {
  void bind(VP::Bind &node) override {
    const std::string file =
        std::string(VP::unquoted(node.param<std::string>("file", "")));
    _opened = std::exchange(_file, file) != file;
    _switch = node.param<std::string>("switch");
    _picture = node.param<std::string>("picture");
    // The view a desk holding it is for, which the editor part's open reads from the
    // view, as a desk's lines give it, to hand a picture to the one of the desk shown.
    node.sets("project");
    _view = node.view_name();
    _tabs = &node.output<VP_VIEW::Items>("tabs");
    _tabs->clear();
    if (!_file.empty())
      _tabs->push_back(
          {.label = std::format(preview_label,
                                std::filesystem::path(_file).filename().string()),
           .current = true,
           .close = std::format("{}: param unset {} file", _view, node.name()),
           .key = std::string(tab_key(node.name()))});
  }

  void cook(VP::Cook &frame) override {
    if (!std::exchange(_opened, false))
      return;
    frame.commands().send(
        _file.empty()
            ? std::format("{}: param unset {} file", _view, _picture)
            : std::format(
                  "{}: param set {} file {}", _view, _picture, VP::quoted(_file)));
    frame.commands().send(std::format(
        "{}: param set {} shown {}", _view, _switch, _file.empty() ? "first" : "second"));
  }

  std::string _file;    // the param's, as an absolute path; empty for none
  bool _opened = false; // another file, or none, since the frame before
  std::string _switch;
  std::string _picture; // the picture part that decodes the file
  std::string _view;    // the one it runs in, where its lines go
  VP_VIEW::Items *_tabs = nullptr;
};

} // namespace

VP_OPERATOR(ImageFile);
