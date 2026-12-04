#pragma once

#include "runtime/Operator.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <random>
#include <string>
#include <string_view>

// Only Agent.cpp includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: where a run's mailbox is, what
// each side hands the other there, and how a mailbox is named, beats and goes.
namespace {

// "Write the vision, and make it plain upon tables, that he may run that readeth it."
// Habakkuk 2:2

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

} // namespace
