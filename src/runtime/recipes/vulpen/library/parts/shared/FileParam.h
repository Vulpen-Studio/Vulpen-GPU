#pragma once

#include "runtime/Operator.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace {

// "Watch therefore: for ye know not what hour your Lord doth come." Matthew 24:42

// The file a node's file param names, which a part reads once a version, whether it
// reads well or not, and again once it changes on disk, so what is saved elsewhere shows
// at once.
class FileParam {
public:
  // In bind: the param read and its file watched. Whether it names another file than
  // before, or none: each file counts its own versions, so the last read says nothing of
  // another's, and it is read anew.
  bool bind(VP::Bind &node) {
    const std::string named = node.param<std::string>("file", "");
    std::string path =
        named.empty()
            ? named
            : (std::filesystem::path(node.folder()) / named).lexically_normal().string();
    const bool renamed = std::exchange(_path, std::move(path)) != _path;
    if (renamed)
      _read.reset();
    _file = _path.empty() ? VP::File{} : node.file(named);
    return renamed;
  }

  // Named whole in the log, from the node's folder where the param's path is relative
  // (RP02), so a file not found says where it was looked for; empty for none.
  const std::string &path() const {
    return _path;
  }

  // In cook, of a file named: whether it changed since this was asked last, so its
  // bytes are to be read.
  bool changed(VP::Cook &frame) {
    const std::uint64_t version = frame.files().version(_file);
    return std::exchange(_read, version) != version;
  }

  // Its bytes; none for a file not there.
  std::string_view text(VP::Cook &frame) const {
    return frame.files().text(_file);
  }

  // What was made of it is gone, so it counts as changed once more.
  void read_again() {
    _read.reset();
  }

private:
  std::string _path;
  VP::File _file;
  std::optional<std::uint64_t> _read; // the version read; none until one was
};

} // namespace
