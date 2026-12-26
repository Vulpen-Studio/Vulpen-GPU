#pragma once

#include "Conversations.h"
#include "Said.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <format>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Agent.cpp includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: the conversations this run holds,
// each answering a turn of its own, so two answer at once, and the one each desk goes on
// in, a desk named by the view it is for.
namespace {

// "And he called unto him the twelve, and began to send them forth by two and two; and
// gave them power over unclean spirits;" Mark 6:7

// A conversation this run holds: Claude Code's id for it, where its lines go, the turn it
// asked last and whether that turn still answers, the question the turn asks the person,
// and what it printed, which its log keeps.
struct Chat {
  explicit Chat(std::size_t numbered) : number(numbered), said(numbered) {}

  std::size_t number = 0;
  std::string session; // once the bridge names it
  // The view its lines go to, where the person last asked in it, empty for the start
  // view, whose conversation's lines go to the view lines go to now, and the folder they
  // count their paths from; and the desk it began in, whose terminals show its rows and
  // its tab, which it stays in till ai /here.
  Where where;
  bool came = false; // whether its desk went on in it since the last look
  Said said;
  std::string turn; // the turn asked last, empty before the first
  bool answering = false;
  std::string used;     // what that turn wrote so far, as the bridge counts it, as 2.1k
  std::string asked;    // the first line of the words that turn answers
  std::string question; // the stem of what Claude asks, while it waits for ai /yes or /no
  std::string asking;   // and what it asks to do
  std::vector<std::string> details; // and all it would do, as the question showed it
  std::size_t replay = 0;           // its rows the next look shows again
  bool welcome = false;             // whether the next look shows what it is for

  bool works() const {
    return answering && question.empty();
  }
};

bool asks(const Chat &chat) {
  return !chat.question.empty();
}

bool answers(const Chat &chat) {
  return chat.answering;
}

// What claude does now in a conversation, as the card and a question's first row say it.
std::string state(const Chat &chat) {
  if (!chat.question.empty())
    return std::format(
        "claude asks to {}: `ai #{} /yes`, or `ai #{} /no <words>` with what "
        "to do instead",
        chat.asking,
        chat.number,
        chat.number);
  if (chat.answering)
    return std::format("claude answers \"{}\" in #{}; `ai #{} /stop` ends it",
                       chat.asked,
                       chat.number,
                       chat.number);
  return std::format("claude waits in #{}; `ai <words>` goes on in it", chat.number);
}

// The conversations this run holds: those a desk goes on in, and those a turn answers or
// still prints into, as a stopped turn does until it ends. The rest are only their files,
// so a run holds as many as its desks and its turns, however long it runs (A03).
class Chats {
public:
  // A desk, empty for the start view's, and the number of the conversation it goes on in.
  using Current = std::pair<std::string, std::size_t>;

  Chat *find(std::size_t number) const {
    const auto found =
        std::ranges::find(_chats, number, [](const auto &chat) { return chat->number; });
    return found == _chats.end() ? nullptr : found->get();
  }

  // The conversation a turn prints into, from its start until it ends; none for a turn
  // none started, as a person's own Claude Code runs lines in none.
  Chat *of_turn(std::string_view turn) const {
    const auto found = std::ranges::find(_flying, turn, &Flying::turn);
    return found == _flying.end() ? nullptr : find(found->number);
  }

  // The one the desk goes on in, by its number; 0 for none.
  std::size_t current(std::string_view desk) const {
    const auto found = std::ranges::find(_current, desk, &Current::first);
    return found == _current.end() ? 0 : found->second;
  }

  // Each desk and the number it goes on in, as a run that counts its frames on from this
  // one takes them up again.
  std::span<const Current> currents() const {
    return _current;
  }

  // Held from now, made where it was not held.
  Chat &hold(std::size_t number) {
    if (Chat *const held = find(number))
      return *held;
    return *_chats.emplace_back(std::make_unique<Chat>(number));
  }

  // The desk goes on in it from now, and no other desk does.
  void go_on(std::string_view desk, std::size_t number) {
    std::erase_if(_current, [&](const Current &each) {
      return each.first == desk || each.second == number;
    });
    _current.emplace_back(desk, number);
  }

  // Gone from this run, as a conversation removed: no desk goes on in it, and what a turn
  // of it still sends, as a stopped turn's last lines or an aside's, prints in none, not
  // in a new conversation given its number.
  void drop(std::size_t number) {
    std::erase_if(_current, [&](const Current &each) { return each.second == number; });
    std::erase_if(_shown, [&](const Current &each) { return each.second == number; });
    std::erase_if(_flying, [&](const Flying &each) { return each.number == number; });
    std::erase_if(_chats, [&](const auto &chat) { return chat->number == number; });
  }

  // Whether its rows showed in the desk in this run, as its log printed again there or
  // its turns answered there, so a terminal of the desk holds them; marked so from now.
  bool showed(std::string_view desk, std::size_t number) {
    if (std::ranges::find(_shown, Current(desk, number)) != _shown.end())
      return true;
    _shown.emplace_back(desk, number);
    return false;
  }

  void started(std::string turn, std::size_t number) {
    _flying.push_back({.turn = std::move(turn), .number = number});
  }

  // A turn a run before left answering, apart until its bridge says it still works for
  // it.
  void taken_up(std::string_view turn) {
    for (Flying &each : _flying)
      if (each.turn == turn)
        each.heard = each.apart = true;
  }

  bool apart(std::string_view turn) const {
    const auto found = std::ranges::find(_flying, turn, &Flying::turn);
    return found != _flying.end() && found->apart;
  }

  // Steps its bridge handed on while it was apart, as the row saying it is back counts.
  void stepped(std::string_view turn, std::size_t steps) {
    for (Flying &each : _flying)
      if (each.turn == turn && each.apart)
        each.steps += steps;
  }

  // Its bridge still works for it; the steps that came meanwhile.
  std::size_t in_touch(std::string_view turn) {
    for (Flying &each : _flying)
      if (each.turn == turn) {
        each.apart = false;
        return std::exchange(each.steps, 0);
      }
    return 0;
  }

  // Whether a turn whose name starts so flies for the conversation, as ai /remote's
  // while its bridge starts it.
  bool flies(std::size_t number, std::string_view named) const {
    return std::ranges::any_of(_flying, [&](const Flying &each) {
      return each.number == number && each.turn.starts_with(named);
    });
  }

  // The turns in flight, as a node that goes leaves each to the next.
  std::vector<std::string> turns() const {
    std::vector<std::string> turns;
    for (const Flying &each : _flying)
      turns.push_back(each.turn);
    return turns;
  }

  void ended(std::string_view turn) {
    std::erase_if(_flying, [&](const Flying &each) { return each.turn == turn; });
  }

  // The turn's bridge said something, as its beat says it lives: heard, and quiet anew.
  void heard(std::string_view turn) {
    for (Flying &each : _flying)
      if (each.turn == turn) {
        each.heard = true;
        each.quiet = {};
      }
  }

  // Each turn's quiet grows by the time a look counts; the turns quiet longer than most
  // are named, with whether their bridge was heard before.
  std::vector<std::pair<std::string, bool>>
  quiet(std::chrono::steady_clock::duration counted,
        std::chrono::steady_clock::duration most) {
    std::vector<std::pair<std::string, bool>> found;
    for (Flying &each : _flying)
      if ((each.quiet += counted) > most)
        found.emplace_back(each.turn, each.heard);
    return found;
  }

  // The number a new conversation takes: one past every number the file holds, as given
  // by the file, and every number held here, as one no ai asked in yet is in no file.
  std::size_t next(std::size_t past_file) const {
    std::size_t most = past_file - 1;
    for (const auto &chat : _chats)
      most = std::max(most, chat->number);
    return most + 1;
  }

  // The conversation a bare ai /yes, /no or /stop acts in: the one the desk goes on in,
  // when it does what the word acts on, else the only one of the desk that does; none
  // for none, and refused naming them where several do, so a word never acts in a
  // conversation the person did not mean. One named, as ai #3 /stop names it, alone.
  Chat *pick(std::string_view desk,
             bool (*does)(const Chat &),
             std::string_view word,
             std::string_view verb,
             std::size_t only) const {
    if (only > 0) {
      Chat *const chat = find(only);
      return chat && does(*chat) ? chat : nullptr;
    }
    std::vector<std::size_t> numbers;
    Chat *found = nullptr;
    for (const auto &chat : _chats)
      if (chat->where.desk == desk && does(*chat)) {
        if (chat->number == current(desk))
          return chat.get();
        found = chat.get();
        numbers.push_back(chat->number);
      }
    if (numbers.size() > 1)
      throw std::runtime_error(std::format("{} {}; `ai #{} /{}` acts in #{} alone",
                                           named(numbers),
                                           verb,
                                           numbers.front(),
                                           word,
                                           numbers.front()));
    return found;
  }

  // A row for each conversation that answers or asks, and for the one going on here.
  std::vector<std::string> states(std::size_t number) const {
    std::vector<std::string> rows;
    for (const auto &chat : _chats)
      if (chat->answering || chat->number == number)
        rows.push_back(state(*chat));
    if (rows.empty())
      rows.emplace_back("claude holds no conversation here yet; `ai <words>` starts one");
    return rows;
  }

  // Each conversation held, oldest first.
  std::vector<Chat *> all() const {
    std::vector<Chat *> chats;
    for (const auto &chat : _chats)
      chats.push_back(chat.get());
    return chats;
  }

  // Those no desk goes on in, no turn answers or prints into, and none shows again go,
  // each handed to keep first, as its log is saved: all of them before any goes, so a
  // save that fails leaves every conversation in its place, to go at a later look, where
  // a throw inside erase_if would leave one moved from, empty, for the next look to read.
  template <class Keep> void let_go(Keep keep) {
    const auto going = [&](const auto &chat) {
      return !chat->answering && chat->replay == 0 && !chat->welcome &&
             std::ranges::find(_current, chat->number, &Current::second) ==
                 _current.end() &&
             std::ranges::find(_flying, chat->number, &Flying::number) == _flying.end();
    };
    for (const auto &chat : _chats)
      if (going(chat))
        keep(*chat);
    std::erase_if(_chats, going);
  }

private:
  struct Flying {
    std::string turn;
    std::size_t number =
        0;              // 0 for a turn of none, as one run beside a view going on in none
    bool heard = false; // whether its bridge said anything yet
    std::chrono::steady_clock::duration quiet{}; // since it last did, as the looks count
    bool apart = false; // whether a run before began it, and its bridge is not in touch
    std::size_t steps = 0; // that came while it was apart
  };

  std::vector<std::unique_ptr<Chat>> _chats;
  std::vector<Current> _current;
  std::vector<Current> _shown; // where the rows of each showed, a desk and a number
  std::vector<Flying> _flying;
};

} // namespace
