#include "runtime/Operator.h"
#include "shared/Apart.h"

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <iostream>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "He first findeth his own brother Simon, and saith unto him, We have found the Messias,
// which is, being interpreted, the Christ." John 1:41

// What the script found stays in this folder, so the editor holding it rereads it at the
// next search.
constexpr std::string_view kept = ".vulpen/search";
constexpr std::string_view found_name = "found.txt";
// How long a search may take: past the 25 seconds the script stops it at.
constexpr auto written_within = std::chrono::seconds(30);
// Places in the terminal; the editor shows them all, as the script bounds them (A03).
constexpr std::size_t places_listed = 20;

// search: where words stand in the files of the folder the prompt shows, as git grep
// finds them, in the terminal and the editor, so a person finds code without leaving
// vulpen. git runs apart, one search at a time, as one list holds what it found. Each
// place is named from where vulpen started, as the terminal counts a path pressed. The
// list is read, never kept in the session log's edits, as it changes nothing.
class Search final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _run.bind(node, kept, found_name);
    _search = node.command(
        "search <value>...",
        "finds where the words, joined by single blanks, stand in the files of the "
        "repository the prompt's folder is in, whatever their case, as git grep finds "
        "them in what it tracks or would: each place as path:row and its row in the "
        "terminal, which a press jumps to, and the whole list in the editor");
  }

  // The script's words are where it writes, where vulpen started, the prompt's folder and
  // the words searched.
  void command(VP::Call &call) override {
    if (_run.running())
      throw std::runtime_error(
          "a search still runs; the places it finds list here once it ends");
    std::vector<std::string> words{_run.path(found_name),
                                   std::filesystem::current_path().string(),
                                   call.resolved(".")};
    for (const std::string_view word : call.arguments())
      words.emplace_back(word);
    _run.start(call, std::move(words));
    call.reply("started git grep; the places it finds list here once it ends");
  }

  void cook(VP::Cook &frame) override {
    if (const auto text = _run.ended(frame, written_within, "search"))
      show(frame, *text);
  }

  // The first row counts what was found, a place a row after it; past the most the
  // terminal lists, the editor shows the whole list.
  void show(VP::Cook &frame, std::string_view text) const {
    const std::vector<std::string_view> rows = VP::rows_in(text);
    for (const std::string_view row : rows | std::views::take(places_listed + 1))
      std::cout << row << '\n';
    if (rows.size() > places_listed + 1)
      std::cout << "and more, in the editor\n";
    std::cout.flush();
    if (rows.size() > places_listed + 1)
      frame.commands().send(std::format("open {}", VP::quoted(_run.path(found_name))));
  }

  Apart _run;
  VP::Command _search;
};

} // namespace

VP_OPERATOR(Search);
