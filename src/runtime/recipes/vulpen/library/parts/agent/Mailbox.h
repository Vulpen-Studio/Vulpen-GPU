#pragma once

#include "runtime/Operator.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// Only Agent.cpp includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: where a run's mailbox is, what
// each side hands the other there, and how a mailbox is named, beats and goes.
namespace {

// "And the LORD answered me, and said, Write the vision, and make it plain upon tables,
// that he may run that readeth it." Habakkuk 2:2

// Each run keeps its mailbox in a folder of its own, in .vulpen/ beside the part's own
// manifest, as parts keep theirs beside a manifest (RP02): the person's own tree, which
// no other user writes into, as anyone may into the system's temp folder, and where their
// Claude Code, working in it, finds it.
constexpr std::string_view mailboxes = ".vulpen/agent";
constexpr std::size_t name_digits = 16;
constexpr std::string_view hex_digits = "0123456789abcdef";
// In a mailbox: what the agent hands vulpen, what vulpen hands the agent, and where this
// run started and that it still runs. Dotted, so the file port's saves and removes there
// never make the views list their files anew.
constexpr std::string_view to_vulpen = ".vulpen";
constexpr std::string_view to_agent = ".agent";
constexpr std::string_view about = ".about";
// What the person typed while claude answered a turn, a file a message, numbered so they
// sort as typed, as wide as any count, which the bridge hands Claude Code as typed until
// the answer ends.
constexpr std::string_view typed_kind = ".typed";
// What tells a turn's bridge to end Claude's run, as ai stop does.
constexpr std::string_view stop_kind = ".stop";
constexpr std::size_t typed_digits = std::numeric_limits<std::size_t>::digits10 + 1;
// A run that starts clears the mailboxes whose beat stopped ten minutes ago, as every run
// that ended leaves one, so they stay as few as the runs of those minutes (A03).
constexpr auto silent_most = std::chrono::minutes(10);

// A mailbox's name: random, as nothing a replay compares holds it (C01).
std::string random_name() {
  std::random_device device;
  std::uniform_int_distribution<std::size_t> digit(0, hex_digits.size() - 1);
  std::string name;
  for (std::size_t at = 0; at < name_digits; ++at)
    name.push_back(hex_digits[digit(device)]);
  return name;
}

// The beat an .about names; 0 for none, as a mailbox half made has.
std::int64_t beat_of(std::string_view text) {
  constexpr std::string_view beat = "beat ";
  std::int64_t seconds = 0;
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    const std::string_view line = text.substr(at, end - at);
    if (line.starts_with(beat))
      std::from_chars(line.data() + beat.size(), line.data() + line.size(), seconds);
    at = end + 1;
  }
  return seconds;
}

// Through the port, which takes a folder along once its last file goes.
void remove_all(VP::FilePort &files, const std::filesystem::path &folder) {
  for (const std::string &name : files.list(folder.string()))
    if (name.ends_with('/'))
      remove_all(files, folder / std::string_view(name).substr(0, name.size() - 1));
    else
      files.remove((folder / name).string());
}

std::string stop_name(std::string_view turn) {
  return std::format("{}{}", turn, stop_kind);
}

std::string typed_name(std::string_view turn, std::size_t count) {
  return std::format("{}.{:0{}}{}", turn, count, typed_digits, typed_kind);
}

// The words typed while the turn ran that the bridge took none of yet, oldest first.
std::vector<std::filesystem::path> typed_files(VP::FilePort &files,
                                               const std::filesystem::path &mailbox,
                                               std::string_view turn) {
  std::vector<std::filesystem::path> typed;
  for (const std::string &name : files.list((mailbox / to_agent).string()))
    if (name.starts_with(std::format("{}.", turn)) && name.ends_with(typed_kind))
      typed.push_back(mailbox / to_agent / name);
  return typed;
}

// Where vulpen started, which the plugin's server matches with its own folder to find
// this run; since when, as the newest run wins; and now, in seconds since the epoch.
void beat(VP::FilePort &files,
          const std::filesystem::path &mailbox,
          std::int64_t since,
          std::int64_t now) {
  files.save((mailbox / about).string(),
             std::format("folder {}\nsince {}\nbeat {}\n",
                         std::filesystem::current_path().string(),
                         since,
                         now));
}

// The mailboxes beside this run's whose beat stopped; the files beside them, as the
// conversations held, are none.
void clear_silent(VP::FilePort &files,
                  const std::filesystem::path &mailbox,
                  std::int64_t now) {
  const std::filesystem::path all = mailbox.parent_path();
  const std::int64_t oldest =
      now - std::chrono::duration_cast<std::chrono::seconds>(silent_most).count();
  for (const std::string &name : files.list(all.string())) {
    const std::filesystem::path folder =
        all / std::string_view(name).substr(0, name.size() - 1);
    if (!name.ends_with('/') || folder == mailbox)
      continue;
    std::int64_t beaten = 0;
    try {
      beaten = beat_of(files.read((folder / about).string()));
    } catch (const std::runtime_error &) {
      continue; // no .about yet: a run still making its mailbox
    }
    if (beaten < oldest)
      remove_all(files, folder);
  }
}

} // namespace
