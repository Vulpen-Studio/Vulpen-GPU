#include "runtime/Operator.h"
#include "shared/FileParam.h"
#include "shared/Picture.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace {

// "For he whom God hath sent speaketh the words of God: for God giveth not the Spirit by
// measure unto him." John 3:34

constexpr std::string_view all_levels = "all";

// The mip levels a param names: a count, or every one.
std::uint32_t mip_levels(std::string_view text) {
  if (text == all_levels)
    return VP::all_mip_levels;
  const std::uint32_t count = VP::number_in<std::uint32_t>(text).value_or(0);
  if (count == 0)
    VP::fail("mip_levels = {} is no count of levels, nor {}", text, all_levels);
  return count;
}

// The picture file its file param names, decoded into its picture, sRGB as a file holds
// its colors: read again once it changes on disk, so art saved elsewhere shows at once.
// A file it cannot read or decode is named in the log, and the picture keeps what it
// held; one named in another's place shows none until it decodes, as with none named, so
// no other file's picture shows under its name.
class Picture final : public VP::Operator {
  void bind(VP::Bind &node) override {
    const std::uint32_t levels = mip_levels(node.param<std::string>("mip_levels"));
    _name = node.name();
    _picture = node.texture<glm::u8vec4>("picture");
    _asked = !_file.bind(node) && _asked;
    if (std::exchange(_mip_levels, levels) != levels)
      _file.read_again();
  }

  void cook(VP::Cook &frame) override {
    // No file named: its picture is clear, which a reader shows as black, so it says so
    // once, with the line that names one (A02).
    if (_file.path().empty()) {
      if (!std::exchange(_asked, true))
        frame.log(VP::Level::warn,
                  std::format("names no file, so its picture is clear: param set {} file "
                              "<path> names one, from its folder",
                              _name));
      return clear(frame);
    }
    // Emptied, as by image clear or a change of its format, it is filled again.
    const bool emptied = !_held.empty() && frame.empty(_picture);
    if (!_file.changed(frame) && !emptied)
      return;
    if (emptied)
      _held.clear();
    try {
      const Pixels pixels = decoded(_file.text(frame), _file.path());
      frame.upload(_picture, pixels.rgba, pixels.size, _mip_levels);
      _held = _file.path();
    } catch (const std::runtime_error &failure) {
      frame.log(VP::Level::error, failure.what());
      clear(frame);
    }
  }

  // The picture of a file no longer named goes, for one clear pixel, which samples as a
  // Texture nothing fills does.
  void clear(VP::Cook &frame) {
    if (_held.empty() || _held == _file.path())
      return;
    _held.clear();
    frame.upload(_picture, std::array{glm::u8vec4(0)}, {1, 1});
  }

  FileParam _file;
  std::string _name; // its node's, for the line that names a file
  bool _asked = false; // it said that no file is named, until one is
  std::string _held; // the file whose picture it holds; empty for none
  std::uint32_t _mip_levels = 1;
  VP::Texture<glm::u8vec4> _picture;
};

} // namespace

VP_OPERATOR(Picture);
