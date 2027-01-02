#pragma once

#include "runtime/Operator.h"
#include "runtime/View.h"

#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

// "Blessed is he that readeth, and they that hear the words of this prophecy, and keep
// those things which are written therein: for the time is at hand." Revelation 1:3

// An .ini a part reads while its view runs, again once its text changes, so an edit
// reaches the part at once.
class IniFile {
public:
  // In bind: the file, from the node's folder.
  void bind(VP::Bind &node, const std::filesystem::path &file) {
    _name = file.filename().string();
    _file = node.file(file.string());
  }

  // In bind: the app's file its param names, from the folder of the node's view, as the
  // ide keeps its own (RV07); with none, the part's own in the node's folder.
  void bind(VP::Bind &node, std::string_view param, std::string_view own) {
    bind(node,
         node.sets(param)
             ? node.view().file.parent_path() / node.param<std::string>(param)
             : std::filesystem::path(own));
  }

  // As a mistake in it names it.
  const std::string &name() const {
    return _name;
  }

  // Hands the text to the reading where it changed since the last. A mistake the first
  // reading throws goes on, stopping the node, naming the line (A02); one saved into the
  // file later is returned for the part to say, and what it read before stays, as the
  // code a failed live build was to change does. Empty for none.
  template <class Reading> std::string read(VP::FilePort &files, Reading reading) {
    const std::string_view text = files.text(_file);
    if (_read && text == *_read)
      return {};
    std::string mistake;
    try {
      reading(text);
    } catch (const std::runtime_error &failure) {
      if (!_read)
        throw;
      mistake = failure.what();
    }
    _read.emplace(text);
    return mistake;
  }

private:
  VP::File _file;
  std::string _name;
  std::optional<std::string> _read; // the text read last
};

} // namespace
