#pragma once

#include "Conversations.h"
#include "Mailbox.h"
#include "runtime/Operator.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

// Only Agent.cpp includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: the jobs claude started, which
// run apart from its turns, as the files the bridge's runner keeps of each, in a folder
// beside the mailboxes, say them.
namespace {

// "And let us not be weary in well doing: for in due season we shall reap, if we faint
// not." Galatians 6:9

constexpr std::string_view jobs_folder = "jobs";
// A runner that beat no longer than this ago runs, as the bridge counts three of its
// beats; one quiet longer ended without its end.
constexpr std::int64_t job_left_seconds = 30;
constexpr std::string_view command_mark = "\ncommand\n";

// A job as its files say it: its number, the conversation that started it, since when,
// its command's first line; once it ended, how, when and after how long; its runner's
// last beat.
struct Job {
  std::size_t number = 0;
  std::size_t chat = 0;
  std::int64_t since = 0;
  std::string command;
  std::string how; // none while it runs
  std::int64_t ended = 0;
  std::int64_t ran = 0; // seconds, as its runner counted them
  std::int64_t beat = 0;
};

// What follows the key on the first line it begins; none where no line does.
std::string_view after_key(std::string_view text, std::string_view key) {
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    if (const std::string_view line = text.substr(at, end - at); line.starts_with(key))
      return line.substr(key.size());
    at = end + 1;
  }
  return {};
}

// Each job of the folder, oldest first; none where no job ever ran.
std::vector<Job> jobs_in(VP::FilePort &files, const std::filesystem::path &folder) {
  std::vector<Job> jobs;
  if (std::error_code none; !std::filesystem::is_directory(folder, none))
    return jobs;
  for (const std::string &name : files.list(folder.string())) {
    const std::string_view stem = std::string_view(name).substr(0, name.find('.'));
    const auto number = number_of<std::size_t>(stem);
    if (!number || !name.ends_with(".job"))
      continue;
    const std::string text = read_or_none(files, folder / name);
    const std::string end = read_or_none(files, folder / std::format("{}.end", stem));
    // The command last, as it may hold breaks; its first line shows.
    const std::size_t marked = text.find(command_mark);
    const std::string_view command =
        marked == std::string::npos
            ? std::string_view()
            : std::string_view(text).substr(marked + command_mark.size());
    jobs.push_back({.number = *number,
                    .chat = static_cast<std::size_t>(seconds_of(text, "chat ")),
                    .since = seconds_of(text, "since "),
                    .command = std::string(command.substr(0, command.find('\n'))),
                    .how = std::string(after_key(end, "how ")),
                    .ended = seconds_of(end, "ended "),
                    .ran = seconds_of(end, "ran "),
                    .beat = seconds_of(
                        read_or_none(files, folder / std::format("{}.beat", stem)), "")});
  }
  std::ranges::sort(jobs, {}, &Job::number);
  return jobs;
}

// A span of seconds as the bridge says it: 14 s, 2 min 5 s, 1 h 3 min.
std::string lasted(std::int64_t seconds) {
  if (seconds < 60)
    return std::format("{} s", seconds);
  if (seconds < 60 * 60)
    return std::format("{} min {} s", seconds / 60, seconds % 60);
  return std::format("{} h {} min", seconds / (60 * 60), seconds % (60 * 60) / 60);
}

// Whether a job runs: not ended, and its runner heard of late.
bool runs(const Job &job, std::int64_t now) {
  return job.how.empty() && now - job.beat < job_left_seconds;
}

// A job's row, as ai /jobs lists it: its number, conversation and command, then how it
// stands.
std::string job_row(const Job &job, std::int64_t now) {
  const std::string head =
      job.chat > 0 ? std::format("job {} in #{}, {}", job.number, job.chat, job.command)
                   : std::format("job {}, {}", job.number, job.command);
  if (!job.how.empty())
    return std::format(
        "{}: ran {} and {}, at {}", head, lasted(job.ran), job.how, clock_at(job.ended));
  if (runs(job, now))
    return std::format("{}: runs, for {} now", head, lasted(now - job.since));
  return std::format(
      "{}: its runner ended without its end, last heard at {}", head, clock_at(job.beat));
}

} // namespace
