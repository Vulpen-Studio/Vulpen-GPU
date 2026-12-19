#include "runtime/Operator.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

// "He first findeth his own brother Simon, and saith unto him, We have found the Messias,
// which is, being interpreted, the Christ." John 1:41

// Beside the part's own manifest, as the changes part keeps its diff there (RP02):
// dotted, so the file port's saves there never make the views list their files anew. The
// list stays, so the editor holding it rereads it at the next search. Each search writes
// its own list and mark that it is written, named by when it was asked, so one given up
// past written_within, which still runs, writes into no later one's; the part saves the
// list it waits for as the list, and its two files go as soon as it is seen.
constexpr std::string_view kept = ".vulpen/search";
constexpr std::string_view found_name = "found.txt";
constexpr std::string_view writing_name = "found";
constexpr std::string_view done_name = "written";
// Within a tenth of a second the list shows once git ends; a frame between looks lists
// nothing (CPP10).
constexpr auto look_every = std::chrono::milliseconds(100);
// A list not written this long after is taken as never started, as the script's own
// errors go nowhere a person reads (A02).
constexpr auto written_within = std::chrono::seconds(30);
// Places in the terminal; the editor shows them all, as the script bounds them (A03).
constexpr std::size_t places_listed = 20;

// search: where words stand in the files of the folder the prompt shows, as git grep
// finds them, in the terminal and the editor, so a person finds code without leaving
// vulpen. git runs apart through the process port, as diff's does, so no frame waits on
// it and vulpen gains no port for it (V05), one search at a time, as one list holds what
// it found. Each place is named from where vulpen started, as the terminal counts a path
// pressed. The list is read, never kept in the session log's edits, as it changes
// nothing.
class Search final : public VP::Operator {
  void bind(VP::Bind &node) override {
    const std::filesystem::path folder(node.folder());
    _program = node.param<std::string>("program");
    _script = (folder / node.param<std::string>("script")).lexically_normal().string();
    _kept = (folder / kept).lexically_normal();
    _name = node.name();
    _search = node.command(
        "search <value>...",
        "finds where the words, joined by single blanks, stand in the files of the "
        "repository the prompt's folder is in, whatever their case, as git grep finds "
        "them in what it tracks or would: each place as path:row and its row in the "
        "terminal, which a press jumps to, and the whole list in the editor");
  }

  void command(VP::Call &call) override {
    if (_waiting)
      throw std::runtime_error(
          "a search still runs; the places it finds list here once it ends");
    if (std::error_code none; !std::filesystem::is_regular_file(_script, none))
      throw std::runtime_error(
          std::format("script {} names no file; `: param set {} script <path>` names one",
                      _script,
                      _name));
    // What searches given up left goes first: the folder goes with its last file.
    for (const std::string &name : call.files().list(_kept.string()))
      if (name != found_name && !name.ends_with('/'))
        call.files().remove(path(name));
    if (std::error_code none; !std::filesystem::is_directory(_kept, none))
      call.files().make(_kept.string());
    _asked_at =
        std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    std::vector<std::string> arguments{_script,
                                       path(own(writing_name)),
                                       path(own(done_name)),
                                       std::filesystem::current_path().string(),
                                       call.resolved(".")};
    for (const std::string_view word : call.arguments())
      arguments.emplace_back(word);
    try {
      call.processes().start(_program, arguments);
    } catch (const std::runtime_error &failure) {
      throw std::runtime_error(std::format(
          "{}; `: param set {} program <name>` names another", failure.what(), _name));
    }
    _asked = std::chrono::steady_clock::now();
    _waiting = true;
    call.reply("started git grep; the places it finds list here once it ends");
  }

  void cook(VP::Cook &frame) override {
    const auto now = std::chrono::steady_clock::now();
    if (!_waiting || now - _looked < look_every)
      return;
    _looked = now;
    if (written(frame.files()))
      return show(frame);
    if (now - _asked < written_within)
      return;
    _waiting = false;
    frame.log(
        VP::Level::error,
        std::format("search: {} {} wrote nothing in {} s; run it by hand to see why",
                    _program,
                    _script,
                    written_within.count()));
  }

  // The first row counts what was found, a place a row after it; past the most the
  // terminal lists, the editor shows the whole list.
  void show(VP::Cook &frame) {
    _waiting = false;
    const std::string text = frame.files().read(path(own(writing_name)));
    frame.files().save(path(found_name), text);
    frame.files().remove(path(own(writing_name)));
    frame.files().remove(path(own(done_name)));
    std::size_t rows = 0;
    for (std::size_t at = 0; at < text.size() && rows <= places_listed + 1;) {
      const std::size_t end = std::min(text.find('\n', at), text.size());
      const std::string_view row = std::string_view(text).substr(at, end - at);
      std::cout << (rows++ <= places_listed ? row : "and more, in the editor") << '\n';
      at = end + 1;
    }
    std::cout.flush();
    if (rows > places_listed + 1)
      frame.commands().send(std::format("open {}", VP::quoted(path(found_name))));
  }

  bool written(VP::FilePort &files) const {
    const std::vector<std::string> names = files.list(_kept.string());
    return std::ranges::find(names, own(done_name)) != names.end();
  }

  // A file of the search waited for, by the time it was asked.
  std::string own(std::string_view name) const {
    return std::format("{}.{}", name, _asked_at);
  }

  std::string path(std::string_view name) const {
    return (_kept / name).string();
  }

  std::string _program;
  std::string _script;
  std::filesystem::path _kept;
  std::string _name;
  VP::Command _search;
  bool _waiting = false;
  std::string _asked_at; // the search waited for, as its files name it
  std::chrono::steady_clock::time_point _asked;
  std::chrono::steady_clock::time_point _looked;
};

} // namespace

VP_OPERATOR(Search);
