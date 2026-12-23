#pragma once

#include "Field.h"
#include "Rows.h"
#include "runtime/Operator.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iterator>
#include <list>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

// Only CommandLine.cpp includes this header, so what it holds stays in the unnamed
// namespace of the one file that builds the part, as the class does: a terminal's tabs,
// its own and a conversation's each, as its chats and own params name them, and the
// files keeping the words typed in each.
namespace {

// "Let all things be done decently and in order." 1 Corinthians 14:40

// The param naming the conversations a terminal holds a tab of, and the line a press on
// its own tab sends, the terminal named after it: the keys to that terminal, which shows
// that tab, its line as left, so the tab reads as the line it sends (V06).
constexpr std::string_view chats_param = "chats";
// The param naming the one of them its own tab talks in, as ai typed there began it.
constexpr std::string_view own_param = "own";
// The param saying where it shows, and the value showing its own tab beside the
// conversations' it holds, as a line handed on to it brings that tab back.
constexpr std::string_view on_param = "on";
constexpr std::string_view on_window = "window";
constexpr std::string_view own_line = "panel focus";
// Where each tab's words typed are kept, in the view's folder, so a run started anew or
// the part swapped in anew gives them back; and how many frames apart they are written.
constexpr std::string_view drafts_folder = ".vulpen/typed";
constexpr std::string_view own_draft = "own";
constexpr std::uint64_t draft_frames = 30;

std::size_t number_in(std::string_view digits_of) {
  std::size_t number = 0;
  const auto [past, failed] =
      std::from_chars(digits_of.data(), digits_of.data() + digits_of.size(), number);
  return failed == std::errc() && past == digits_of.data() + digits_of.size() ? number
                                                                              : 0;
}

// Each number a chats param names, as 3,5, in order; a word that is no number is passed
// over.
template <class Each> void each_number(std::string_view text, const Each &each) {
  for (std::size_t at = 0; at <= text.size();) {
    const std::size_t end = std::min(text.find(',', at), text.size());
    if (const std::size_t number = number_in(text.substr(at, end - at)); number > 0)
      each(number);
    at = end + 1;
  }
}

std::vector<std::size_t> numbers_in(std::string_view text) {
  std::vector<std::size_t> numbers;
  each_number(text, [&](std::size_t number) { numbers.push_back(number); });
  return numbers;
}

// Whether a chats param names a conversation.
bool lists(std::string_view text, std::size_t chat) {
  bool found = false;
  each_number(text, [&](std::size_t number) { found = found || number == chat; });
  return chat != 0 && found;
}

// The conversation the own tab talks in as the params name it: the own param's, while
// the chats param names that one too and the terminal has an own tab, not holding
// conversations' tabs alone; 0 for none.
std::size_t own_named(std::string_view chats, std::size_t own, bool alone) {
  return alone || !lists(chats, own) ? 0 : own;
}

// Whether a conversation has a tab of its own as the params name them: the chats param
// names it, and the own tab does not talk in it, as own_named gives it.
bool named(std::string_view chats, std::size_t own, std::size_t chat) {
  return chat != own && lists(chats, chat);
}

// What a tab of a terminal keeps of its own while another shows: its rows and its field.
// The tab shown keeps them in the members the code works on, so a tab behind trades them
// in and out again (CommandLine::trade). The terminal's own tab is one of them, its own
// flag set, which may talk in a conversation too, as ai typed there began it.
struct Tab {
  bool own = false;
  std::size_t chat = 0; // the conversation it talks in, as #3; 0 for none
  Rows rows;
  Field field;
  bool unseen = false; // rows came to it while another tab showed
  bool done = false;   // its conversation's turn was done while another tab showed
  bool unread = true;  // its words not yet read back from its file (Drafts::read)
  bool asked = false;  // its conversation's rows came, or its line ran, in this run
  std::size_t waited = 0; // frames let go, as no terminal held its conversation yet
};

// A terminal's tabs: its own first, then a conversation's each, as its chats param lists
// them, in a list so a tab stays where it is as others come and go; the tab shown; those
// let go, until the chain's last hands them on (CommandLine::hand_parked); and the
// conversations whose tab went with its words kept in a file, which goes too
// (Drafts::keep). The tab shown keeps its rows and its line in the terminal's members,
// which trade with a tab's as another shows (CommandLine::show_tab); so a copy would
// point at another's tab, and none is made.
class Tabs {
public:
  Tabs() = default;
  Tabs(const Tabs &) = delete;
  Tabs &operator=(const Tabs &) = delete;

  Tab &own() {
    return _kept.front();
  }

  const Tab &own() const {
    return _kept.front();
  }

  Tab &shown() {
    return *_shown;
  }

  const Tab &shown() const {
    return *_shown;
  }

  // The tab shown from now, marked seen, its done mark too; the terminal trades their
  // members.
  void show(Tab &tab) {
    tab.unseen = false;
    tab.done = false;
    _shown = &tab;
  }

  std::size_t size() const {
    return _kept.size();
  }

  std::list<Tab>::iterator begin() {
    return _kept.begin();
  }

  std::list<Tab>::iterator end() {
    return _kept.end();
  }

  std::list<Tab>::const_iterator begin() const {
    return _kept.begin();
  }

  std::list<Tab>::const_iterator end() const {
    return _kept.end();
  }

  // The tab talking in a conversation, the own tab where it talks in it; none for none.
  Tab *of(std::size_t chat) {
    if (chat == 0)
      return nullptr;
    const auto found = std::ranges::find(_kept, chat, &Tab::chat);
    return found == _kept.end() ? nullptr : &*found;
  }

  // The conversations it holds a tab of, as its chats param named them when its tabs
  // followed it last: the own tab's first, then the others' in their order.
  std::vector<std::size_t> chats() const {
    std::vector<std::size_t> chats;
    for (const Tab &tab : _kept)
      if (tab.chat != 0)
        chats.push_back(tab.chat);
    return chats;
  }

  // Whether its tabs are as the params name them, the own tab's as own_named gives it,
  // as hold leaves them, so a frame finds them unchanged without allocating.
  bool holds(std::string_view chats, std::size_t own) const {
    if (this->own().chat != own)
      return false;
    auto tab = std::next(_kept.begin());
    bool same = true;
    each_number(chats, [&](std::size_t chat) {
      if (chat == own)
        return;
      same = same && tab != _kept.end() && tab->chat == chat;
      if (tab != _kept.end())
        ++tab;
    });
    return same && tab == _kept.end();
  }

  // The tabs the params name from now, the own tab's as own_named gives it: the own tab
  // talking in that one; a tab made for each other conversation the chats param names,
  // in that order; one let go for each no longer named, the tab shown named still, as the
  // terminal shows its own first. Whether the own tab stopped talking in a conversation.
  template <class Make>
  bool hold(std::string_view chats, std::size_t own, const Make &made) {
    for (auto tab = _kept.begin(); tab != _kept.end();)
      if (!tab->own && !named(chats, own, tab->chat)) {
        if (!tab->field.drafted.empty())
          _undrafted.push_back(tab->chat);
        _parked.splice(_parked.end(), _kept, tab++);
      } else
        ++tab;
    const bool stopped = std::exchange(this->own().chat, own) != 0 && own == 0;
    each_number(chats, [&](std::size_t chat) {
      if (Tab *const tab = of(chat); !tab)
        _kept.push_back(made(chat));
      else if (!tab->own) // in the order named
        _kept.splice(_kept.end(), _kept, iterator_of(*tab));
    });
    return stopped;
  }

  // The tabs let go since asked last, for the chain's last to hand on.
  std::list<Tab> let_go() {
    return std::exchange(_parked, {});
  }

  // Tabs let go that no terminal took yet, to hand on again at the next frame.
  void park(std::list<Tab> &&tabs) {
    _parked.splice(_parked.end(), tabs);
  }

  // The conversations' tabs of a terminal folding into this one, whole, but of one held
  // here already.
  void take(Tabs &folding) {
    for (auto tab = folding._kept.begin(); tab != folding._kept.end();)
      if (const auto each = tab++; !each->own && !of(each->chat))
        _kept.splice(_kept.end(), folding._kept, each);
  }

  void add(Tab &&tab) {
    _kept.push_back(std::move(tab));
  }

  // The conversations whose tab went with its words kept in a file since asked last.
  std::vector<std::size_t> undrafted() {
    return std::exchange(_undrafted, {});
  }

private:
  std::list<Tab>::iterator iterator_of(const Tab &tab) {
    return std::ranges::find_if(_kept, [&](const Tab &each) { return &each == &tab; });
  }

  std::list<Tab> _kept{Tab{.own = true}};
  Tab *_shown = &_kept.front();
  std::list<Tab> _parked;
  std::vector<std::size_t> _undrafted;
};

// Each tab's words typed, kept in a file of its own as they change, every so many
// frames, so a run started anew, or the part swapped in anew as a save of its code does,
// gives them back at its first cook; a tab holding only its head, as ai, keeps none, and
// a tab gone keeps none either, so a conversation of its number later begins with none.
// Only in a run with a window open, as a tool's or a script's leaves a person's as they
// were; a file that cannot be written warns once (A02). The terminal gives the field of
// the tab shown, which its members hold, and where a line's head ends, as ai.
class Drafts {
public:
  // The folder they are kept in from now; none where the terminal keeps none.
  void in(std::filesystem::path folder) {
    _folder = std::move(folder);
  }

  const std::filesystem::path &folder() const {
    return _folder;
  }

  // The file a conversation's tab keeps its words in; none where the terminal keeps none.
  std::filesystem::path of(std::size_t chat) const {
    return _folder.empty() ? _folder : _folder / name(chat);
  }

  // The file a tab keeps its words in, the own tab its own whatever it talks in; none
  // where the terminal keeps none.
  std::filesystem::path path_of(const Tab &tab) const {
    return _folder.empty() ? _folder : _folder / name(tab);
  }

  template <class Head, class Begun>
  void
  keep(VP::Cook &frame, Tabs &tabs, Field &shown, const Head &head, const Begun &begun) {
    if (_folder.empty() || !frame.input().windowed()) {
      tabs.undrafted();
      return;
    }
    const bool first = !std::exchange(_read, true);
    if (std::ranges::any_of(tabs, &Tab::unread))
      read(frame, tabs, shown, head, begun);
    if (first)
      return;
    // A field emptied, as a line sent leaves it, is written at once, so a line that
    // closes the terminal's own desk, as view close, leaves no words behind to come back
    // with it.
    const bool emptied = std::ranges::any_of(tabs, [&](Tab &tab) {
      const Field &field = &tab == &tabs.shown() ? shown : tab.field;
      return !field.drafted.empty() &&
             field.line.find_first_not_of(" \n", head(field.line)) == std::string::npos;
    });
    if (frame.index() < _at + draft_frames && !emptied)
      return;
    _at = frame.index();
    drop(frame, tabs, shown);
    for (Tab &tab : tabs) {
      Field &field = &tab == &tabs.shown() ? shown : tab.field;
      const bool words =
          field.line.find_first_not_of(" \n", head(field.line)) != std::string::npos;
      const std::string_view kept = words ? std::string_view(field.line) : "";
      if (kept == field.drafted)
        continue;
      try {
        if (words)
          frame.files().save(of(tab), kept);
        else
          frame.files().remove(of(tab));
      } catch (const std::runtime_error &failure) {
        warn(frame, failure);
      }
      field.drafted.assign(kept);
    }
  }

private:
  // The file of each tab gone, as hold noted it, where it is still there; a tab of that
  // conversation held again writes its own after, its field noting none written.
  void drop(VP::Cook &frame, Tabs &tabs, Field &shown) {
    const std::vector<std::size_t> gone = tabs.undrafted();
    if (gone.empty())
      return;
    std::vector<std::string> kept = frame.files().list(_folder.string());
    for (const std::size_t chat : gone) {
      const auto file = std::ranges::find(kept, std::format("{}.txt", chat));
      if (file == kept.end())
        continue;
      const std::string name = *file;
      kept.erase(file); // noted twice, as a tab gone, back and gone again
      try {
        frame.files().remove((_folder / name).string());
      } catch (const std::runtime_error &failure) {
        warn(frame, failure);
      }
      if (Tab *const tab = tabs.of(chat); tab && !tab->own)
        (tab == &tabs.shown() ? shown : tab->field).drafted.clear();
    }
  }

  // The words each tab held, from its file, in place of a field holding no more than its
  // head, at the first cook and for a tab held anew after it, as one a terminal folding
  // handed on with its file (Terminal::draft); the own tab talking in a conversation
  // begins its head, as ai, where none came, so a line typed after a swap still goes to
  // claude.
  template <class Head, class Begun>
  void
  read(VP::Cook &frame, Tabs &tabs, Field &shown, const Head &head, const Begun &begun) {
    const std::vector<std::string> kept = frame.files().list(_folder.string());
    for (Tab &tab : tabs) {
      if (!std::exchange(tab.unread, false))
        continue;
      Field &field = &tab == &tabs.shown() ? shown : tab.field;
      if (std::ranges::find(kept, name(tab)) != kept.end()) {
        try {
          field.drafted = frame.files().read(of(tab));
        } catch (const std::runtime_error &failure) {
          frame.log(VP::Level::warn, std::format("the words typed: {}", failure.what()));
        }
      }
      const bool words =
          field.line.find_first_not_of(" \n", head(field.line)) != std::string::npos;
      if (!field.drafted.empty() && !words)
        field.line = field.drafted;
      else if (field.line.empty() && tab.own && tab.chat != 0)
        field.line = begun(tab.chat);
      field.caret = field.line.size();
      field.from.reset();
    }
  }

  void warn(VP::Cook &frame, const std::runtime_error &failure) {
    if (!std::exchange(_failed, true))
      frame.log(VP::Level::warn,
                std::format("the words typed are not kept: {}", failure.what()));
  }

  // The own tab's file is the own tab's whatever it talks in, so its words stay its own.
  static std::string name(const Tab &tab) {
    return tab.own ? std::format("{}.txt", own_draft) : name(tab.chat);
  }

  static std::string name(std::size_t chat) {
    return std::format("{}.txt", chat);
  }

  std::string of(const Tab &tab) const {
    return (_folder / name(tab)).string();
  }

  // Where they are kept; whether they were read back, the frame they were last written,
  // and whether a write failed, said once.
  std::filesystem::path _folder;
  bool _read = false;
  std::uint64_t _at = 0;
  bool _failed = false;
};

} // namespace
