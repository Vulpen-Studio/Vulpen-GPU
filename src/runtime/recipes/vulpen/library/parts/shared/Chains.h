#pragma once

#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Connections.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "But speaking the truth in love, may grow up into him in all things, which is the head,
// even Christ:" Ephesians 4:15

// The chains a desk's parts form, as its graphs, editors, terminals, tree and docking
// do: each member's port, as graphs, reaches the next member's before, and hands on the
// members before it with itself; the last, the head, whose port reaches no before,
// registers the chain's commands, so a chain with two heads registers them twice. The
// desks part joins a desk to each chain and closes it over a desk or a kind going, and
// the docking part splices a copy in and out, both by these, so they keep one chain
// (A01). Each walk goes no further than the view has connections, as ones that loop
// would go on.

// The port a member takes the members before it by.
constexpr std::string_view before_port = "before";

// The member a member's port hands the chain on to, by its before; empty at the head.
inline std::string
chain_next(const VP::View &view, std::string_view member, std::string_view port) {
  if (const VP::Connection *const out = connection_from(view, member, port))
    for (const VP::Endpoint &to : out->to)
      if (to.port == before_port)
        return to.node;
  return {};
}

// The member whose port reaches a member's before; empty for the first.
inline std::string chain_previous(const VP::View &view, std::string_view member) {
  const VP::Connection *const in = connection_into(view, member, before_port);
  return in ? in->from.node : std::string();
}

// The chain a member hands on by its port as it binds: the members before it, which a
// connection to its before brings, none without one, and itself. The one no next member
// follows, by chain_next, registers the chain's commands for them all.
template <class Members>
Members &
join_chain(VP::Bind &node, std::string_view port, typename Members::value_type member) {
  const Members *const before = connected(node.view(), node.name(), before_port)
                                    ? &node.input<Members>(before_port)
                                    : nullptr;
  Members &members = node.output<Members>(port);
  members = before ? *before : Members{};
  members.push_back(member);
  return members;
}

// The head of the chain a member is in: from it, each next member, as far as one goes.
inline std::string
chain_head(const VP::View &view, std::string member, std::string_view port) {
  for (std::size_t step = 0; step < view.connections.size(); ++step) {
    std::string next = chain_next(view, member, port);
    if (next.empty())
      break;
    member = std::move(next);
  }
  return member;
}

// The heads of the chains the members given are in, each once: one while they form one
// chain.
inline std::vector<std::string> chain_heads(const VP::View &view,
                                            std::span<const std::string> members,
                                            std::string_view port) {
  std::vector<std::string> heads;
  for (const std::string &member : members)
    if (std::string head = chain_head(view, member, port);
        std::ranges::find(heads, head) == heads.end())
      heads.push_back(std::move(head));
  return heads;
}

// The members of a chain up to the one given, the first first: from it, each previous
// member, as far as one goes, each once.
inline std::vector<std::string> chain_to(const VP::View &view, std::string last) {
  std::vector<std::string> members{std::move(last)};
  while (members.size() <= view.connections.size()) {
    std::string previous = chain_previous(view, members.back());
    if (previous.empty() || std::ranges::find(members, previous) != members.end())
      break;
    members.push_back(std::move(previous));
  }
  std::ranges::reverse(members);
  return members;
}

// The last of the members within a node, as a desk, that one of them leads on to: from
// it, each next member, while that is within the node too.
inline std::string chain_last_within(const VP::View &view,
                                     std::string member,
                                     std::string_view port,
                                     std::string_view node) {
  for (std::size_t step = 0; step < view.connections.size(); ++step) {
    std::string next = chain_next(view, member, port);
    if (next.empty() || !VP::within(next, node))
      break;
    member = std::move(next);
  }
  return member;
}

// The first of the members within a node, as a desk, that lead up to one of them: from
// it, each previous member, while that is within the node too.
inline std::string
chain_first_within(const VP::View &view, std::string member, std::string_view node) {
  for (std::size_t step = 0; step < view.connections.size(); ++step) {
    std::string previous = chain_previous(view, member);
    if (previous.empty() || !VP::within(previous, node))
      break;
    member = std::move(previous);
  }
  return member;
}

// The line by which a member hands the chain on to another: its port's connection takes
// the other's before beside its readers, or, where its port reaches none, a connection
// of the name given does.
inline std::string chain_joining(const VP::View &view,
                                 std::string_view from,
                                 std::string_view port,
                                 std::string_view to,
                                 std::string_view name) {
  const VP::Connection *const out = connection_from(view, from, port);
  return std::format("connect {} {}.{} {}.{}",
                     out ? std::string_view(out->name) : name,
                     from,
                     port,
                     to,
                     before_port);
}

// The lines putting a member in a chain just before another: what reached the other's
// before reaches the member's, every other reader of that connection staying, as the
// desk before still reads its own; and the member's port reaches the other's before by
// a connection of the name given.
inline std::vector<std::string> chain_splicing(const VP::View &view,
                                               std::string_view member,
                                               std::string_view port,
                                               std::string_view before,
                                               std::string_view name) {
  std::vector<std::string> lines;
  if (const VP::Connection *const in = connection_into(view, before, before_port)) {
    std::string line = std::format("connect {} {}", in->name, in->from.text());
    for (const VP::Endpoint &to : in->to)
      line += to.node == before && to.port == before_port
                  ? std::format(" {}.{}", member, before_port)
                  : " " + to.reader_text();
    lines = {std::format("disconnect {}", in->name), std::move(line)};
  }
  lines.push_back(
      std::format("connect {} {}.{} {}.{}", name, member, port, before, before_port));
  return lines;
}

// The lines by which a chain, its members given first to last, closes over those within
// the nodes going, sent once they went: the member before each run of them hands on to
// what the run's last handed on to that stays, by its port's connection, named again, as
// the nodes going may have taken it along. One in the run's desk, as beside says of it,
// takes all of that, as a copy staying takes on its desk's own readers from the desk's
// last; another takes only the next member's before, as a desk never hands on to another
// desk's own readers, nor to what reads the chain past its last, as the room's docking
// reads the start desk's, whose files connect that again.
template <class Beside>
std::vector<std::string> chain_closing(const VP::View &view,
                                       std::span<const std::string> members,
                                       std::string_view port,
                                       std::span<const std::string> going,
                                       const Beside &beside) {
  const auto gone = [&](std::string_view node) {
    return std::ranges::any_of(going, [&](const std::string &each) {
      return !each.empty() && VP::within(node, each);
    });
  };
  std::vector<std::string> lines;
  for (std::size_t at = 1; at < members.size(); ++at) {
    if (gone(members[at - 1]) || !gone(members[at]))
      continue;
    std::size_t last = at;
    while (last + 1 < members.size() && gone(members[last + 1]))
      ++last;
    const std::string &kept = members[at - 1];
    const std::string_view next =
        last + 1 < members.size() ? std::string_view(members[last + 1]) : "";
    const VP::Connection *const handing = connection_from(view, kept, port);
    const VP::Connection *const out = connection_from(view, members[last], port);
    std::string readers;
    for (const VP::Endpoint &to :
         out ? std::span(out->to) : std::span<const VP::Endpoint>())
      if (!gone(to.node) && (beside(kept) || (to.port == before_port && to.node == next)))
        readers.append(1, ' ').append(to.reader_text());
    if (handing && !readers.empty())
      lines.push_back(
          std::format("connect {} {}.{}{}", handing->name, kept, port, readers));
  }
  return lines;
}

} // namespace
