#include "runtime/Operator.h"
#include "shared/Picture.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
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
    throw std::runtime_error(
        std::format("mip_levels = {} is no count of levels, nor {}", text, all_levels));
  return count;
}

// The picture file its file param names, decoded into its picture, sRGB as a file holds
// its colors: read again once it changes on disk, so art saved elsewhere shows at once.
// A file it cannot read or decode is named in the log, and the picture keeps what it
// held; one named in another's place shows none until it decodes, as with none named, so
// no other file's picture shows under its name.
class Picture final : public VP::Operator {
  void bind(VP::Bind &node) override {
    // Named whole in the log, from the node's folder where the param's path is
    // relative (RP02), so a file not found says where it was looked for.
    const std::string named = node.param<std::string>("file", "");
    const std::string file =
        named.empty()
            ? named
            : (std::filesystem::path(node.folder()) / named).lexically_normal().string();
    const std::uint32_t levels = mip_levels(node.param<std::string>("mip_levels"));
    // Each file counts its own versions, so the last decoded says nothing of another's.
    const bool renamed = std::exchange(_file, file) != file;
    if (std::exchange(_mip_levels, levels) != levels || renamed)
      _decoded.reset();
    _name = node.name();
    _asked = _asked && !renamed;
    _picture = node.texture<glm::u8vec4>("picture");
    _watched = _file.empty() ? VP::File{} : node.file(named);
  }

  void cook(VP::Cook &frame) override {
    // No file named: its picture is clear, which a reader shows as black, so it says so
    // once, with the line that names one (A02).
    if (_file.empty()) {
      if (!std::exchange(_asked, true))
        frame.log(VP::Level::warn,
                  std::format("names no file, so its picture is clear: param set {} file "
                              "<path> names one, from its folder",
                              _name));
      return clear(frame);
    }
    const std::uint64_t read = frame.files().version(_watched);
    // Emptied, as by image clear or a change of its format, it is filled again.
    const bool emptied = !_held.empty() && frame.empty(_picture);
    if (_decoded == read && !emptied)
      return;
    if (emptied)
      _held.clear();
    _decoded = read; // decoded once, whether it decodes or not, until it changes
    try {
      const Pixels pixels = decoded(frame.files().text(_watched), _file);
      frame.upload(_picture, pixels.rgba, pixels.size, _mip_levels);
      _held = _file;
    } catch (const std::runtime_error &failure) {
      frame.log(VP::Level::error, failure.what());
      clear(frame);
    }
  }

  // The picture of a file no longer named goes, for one clear pixel, which samples as a
  // Texture nothing fills does.
  void clear(VP::Cook &frame) {
    if (_held.empty() || _held == _file)
      return;
    _held.clear();
    frame.upload(_picture, std::array{glm::u8vec4(0)}, {1, 1});
  }

  std::string _file; // the param's, as an absolute path; empty for none
  std::string _name; // its node's, for the line that names a file
  bool _asked = false; // it said that no file is named, until one is
  std::string _held; // the file whose picture it holds; empty for none
  std::uint32_t _mip_levels = 1;
  VP::Texture<glm::u8vec4> _picture;
  VP::File _watched;
  // The file's version the picture holds; none until one decoded.
  std::optional<std::uint64_t> _decoded;
};

} // namespace

VP_OPERATOR(Picture);
