// The graph's edits. It runs past 1200 lines (CPP12): each edit, the checks of the words
// and names it takes and the answer it gives sit in one table, so every edit reads,
// refuses and answers alike, as one usage and help each (RV04).
#include "runtime/Edits.h"

#include "baseclasses/Fail.h"
#include "runtime/Commands.h"
#include "runtime/Text.h"
#include "runtime/View.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <iterator>
#include <limits>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace VP {

namespace {

using Arguments = std::span<const std::string_view>;

// "And as a vesture shalt thou fold them up, and they shall be changed: but thou art the
// same, and thy years shall not fail." Hebrews 1:12

// What an edit knows besides the view and its words: the file and line it comes from,
// which a node it changes keeps, and the views hosted beside the view, whose windows a
// connection may take as it takes those of the views the view hosts.
struct Around {
  std::string_view where;
  std::span<const std::string> beside;
};

void check_name(std::string_view what, std::string_view name) {
  if (!is_name(name))
    fail("{} {} is not a name: a name holds letters, digits, _ and -", what, name);
}

void check_path(std::string_view what, std::string_view path) {
  if (!is_path(path))
    fail("{} {} is not a name, or names joined by dots: a name holds letters, "
         "digits, _ and -",
         what,
         path);
}

// A manifest reads # as the start of a comment and a line break as the end of a line, so
// a value that holds either would not survive a save. Blanks around a value never reach
// it: they split the words of a command, and a manifest trims them.
void check_value(std::string_view key, std::string_view value) {
  if (value.find_first_of("#\n") != std::string_view::npos)
    fail("{} {}: a value holds no # and no line break, which a manifest reads as a "
         "comment and a new line",
         key,
         value);
}

[[noreturn]] void unknown_word(std::string_view key) {
  std::string words;
  for (const std::string_view word : node_words)
    words.append(words.empty()               ? ""
                 : word == node_words.back() ? " and "
                                             : ", ")
        .append(word);
  fail("unknown word {} in a node; its words are {}", key, words);
}

// A node's files are what its folder holds (RV08), so no command or manifest names one.
[[noreturn]] void no_file(std::string_view node) {
  fail("a node's files are what its folder holds: put a "
       "file in the folder of node {} to add it",
       node);
}

void set_once(std::string &slot, std::string_view key, std::string_view value) {
  if (!slot.empty())
    fail("{} is set twice", key);
  slot = value;
}

std::uint32_t whole_number(std::string_view text) {
  if (const std::optional<std::uint32_t> value = number_in<std::uint32_t>(text))
    return *value;
  // Digits alone, which number_in refuses only past what the type holds.
  if (!text.empty() && text.find_first_not_of("0123456789") == std::string_view::npos)
    fail("{} is more than the largest count, {}",
         text,
         std::numeric_limits<std::uint32_t>::max());
  fail("{} is not a whole number", text);
}

// A count left out is none, so a count given is at least 1.
void set_count(std::uint32_t &slot,
               std::string_view key,
               std::string_view value,
               std::string_view none) {
  if (slot != 0)
    fail("{} is set twice", key);
  if (value.front() < '0' || value.front() > '9')
    fail("{}: {} is not a whole number; of the counts only invocations and "
         "instance_count take a port too",
         key,
         value);
  slot = whole_number(value);
  if (slot == 0)
    fail("{} is at least 1; leave it out {}", key, none);
}

// The most vertices an instance a draw's vertex_count takes. Vulkan bounds no draw, so
// the number is Vulpen's own: far past what a vertex shader places by hand, and far under
// the billions a slip of a key asks for, one frame of which holds every line after it.
constexpr std::uint32_t most_vertices = 1u << 24;

// A count's value that starts as a number with a sign does, which no port's name does: a
// field of a pass block starts with a letter. So -1 is refused as a count at its line,
// where it read as a port's name and erred a frame later for want of a connection.
bool signed_number(std::string_view value) {
  return value.front() == '-' || value.front() == '+';
}

// A dispatch's threads: a number of at least 1, or the port of a buffer its shaders read,
// whose length, as the node writing it gives it, counts them.
void set_invocations(Node &node, std::string_view value) {
  if (!node.invocations_port.empty() || node.invocations != 0)
    throw std::runtime_error("invocations is set twice");
  if (value.front() >= '0' && value.front() <= '9')
    return set_count(node.invocations, "invocations", value, "on a node with no .comp");
  if (!is_name(value) || signed_number(value))
    fail("invocations {}: a number of at least 1, or the port of a buffer whose length "
         "counts them",
         value);
  node.invocations_port = value;
}

// A draw's instances: a number of at least 1, or the port of a buffer its shaders read,
// whose used length counts them each frame.
void set_instances(std::string &slot, std::string_view value) {
  const bool number = value.front() >= '0' && value.front() <= '9';
  if (number && whole_number(value) == 0)
    throw std::runtime_error("instance_count is at least 1; leave it out for one");
  if (!number && (!is_name(value) || signed_number(value)))
    fail("instance_count {}: a number of at least 1, or the port of a buffer that counts "
         "them",
         value);
  set_once(slot, "instance_count", value);
}

// A recipe of the library by its name, and for a drop's copy an @ and the fingerprint
// of what it copied, in hex.
bool is_recipe(std::string_view text) {
  const std::size_t at = text.find('@');
  if (!is_name(text.substr(0, at)))
    return false;
  if (at == std::string_view::npos)
    return true;
  const std::string_view print = text.substr(at + 1);
  return !print.empty() && std::ranges::all_of(print, [](char digit) {
    return (digit >= '0' && digit <= '9') || (digit >= 'a' && digit <= 'f');
  });
}

// A key=value word given once per key, as a node's param and image words are: its key
// as check takes it, a value, and no key given before.
template <class Entry>
void add_once(std::vector<Entry> &entries,
              std::string Entry::*key,
              std::string_view what,
              std::string_view of,
              std::string_view word,
              void (*check)(std::string_view, std::string_view)) {
  const std::size_t equals = word.find('=');
  const std::string_view name = trim(word.substr(0, equals));
  const std::string_view value = trim(word.substr(equals + 1));
  check(what, name);
  if (value.empty())
    fail("{} {} has no {}", what, name, of);
  if (std::ranges::find(entries, name, key) != entries.end())
    fail("{} {} is set twice", what, name);
  entries.push_back({std::string(name), std::string(value)});
}

// `name=value`, whose name is a path when it sets a node inside a recipe the node uses.
void add_param(Node &node, std::string_view value) {
  if (value.find('=') == std::string_view::npos)
    fail("param {} names no param: a param is name=value, so a line gives it as "
         "param=tint=1,1,1, or alone as param set <node> tint 1,1,1, and a manifest as "
         "param = tint=1,1,1",
         value);
  add_once(node.params, &Param::key, "param", "value", value, check_path);
}

// `port=FORMAT`. Which formats there are, the loader knows, as it knows the log levels.
void add_image(Node &node, std::string_view value) {
  if (value.find('=') == std::string_view::npos)
    throw std::runtime_error(
        "an image is written `image = port=FORMAT`, as image = atlas=R8_UNORM");
  add_once(node.images, &ImagePort::port, "image", "format", value, check_name);
}

// What no single word can show.
void check_whole(const Node &node) {
  if (node.uses()) {
    if (!node.operator_name.empty() || node.counts_invocations() ||
        node.vertex_count != 0 || !node.instance_count.empty() || !node.images.empty())
      fail("node {} uses recipe {} as it is, whose node gives it those words: "
           "only param and log go with it",
           node.name,
           node.recipe);
    return;
  }
  for (const Param &param : node.params)
    if (!is_name(param.key))
      fail("param {}: a dotted key sets a node inside a recipe a node uses, and "
           "node {} uses none",
           param.key,
           node.name);
  if (node.counts_invocations() && node.vertex_count != 0)
    fail("node {} counts invocations and vertex_count: a dispatch counts its "
         "invocations, and a draw its vertex_count",
         node.name);
  if (node.counts_invocations() && !node.instance_count.empty())
    throw std::runtime_error(
        "instance_count counts a draw's instances; a dispatch has none");
}

// The node that uses a recipe and so holds the named one, which the view as it runs
// holds once that recipe is unfolded (V11): the nearest node of the view above the name,
// if it uses one. A node of the view may sit inside one that uses a recipe, as a desk's
// panels inside the desks part, and what its own recipe holds is its own.
Node *user_of(View &view, std::string_view name) {
  for (std::size_t dot = name.rfind('.'); dot != std::string_view::npos && dot != 0;
       dot = name.rfind('.', dot - 1))
    if (Node *const node = view.node(name.substr(0, dot)))
      return node->uses() ? node : nullptr;
  return nullptr;
}

Node &existing(View &view, std::string_view name) {
  if (Node *const node = view.node(name))
    return *node;
  if (const Node *const user = user_of(view, name))
    fail("node {} is inside recipe {}, which node {} uses as it is: param set "
         "and unset change its params, and the recipe's own view.vlp the rest",
         name,
         user->recipe,
         user->name);
  if (name == view.name)
    fail("no node is named {}: the view's top folder is node {}, as {} names its view",
         name,
         top_node,
         name);
  fail("no node is named {}", name);
}

// A node of the view, or one inside a recipe a node uses, which the view as it runs
// holds and checks.
bool has_node(View &view, std::string_view name) {
  return view.node(name) != nullptr || user_of(view, name) != nullptr;
}

// A param of a node inside a recipe a node uses: the user, and its params' key for it.
std::pair<Node &, std::string>
user_param(View &view, std::string_view node, std::string_view key) {
  Node *const user = user_of(view, node);
  if (!user)
    fail("no node is named {}", node);
  return {*user, std::format("{}.{}", node.substr(user->name.size() + 1), key)};
}

void set_param(std::vector<Param> &params,
               std::string_view key,
               std::string_view value,
               std::string_view where) {
  const auto found = std::ranges::find(params, key, &Param::key);
  Param &param = found != params.end() ? *found : params.emplace_back();
  param = {std::string(key), std::string(value), std::string(where)};
}

bool same(const Endpoint &one, const Endpoint &other) {
  return one.node == other.node && one.port == other.port;
}

// A port holds one buffer, so it joins one connection, once.
void check_ports(const View &view, const Connection &connection) {
  std::vector<const Endpoint *> checked;
  const auto check = [&](const Endpoint &end) {
    const auto at = [&](const Endpoint &other) { return same(end, other); };
    if (std::ranges::any_of(checked, [&](const Endpoint *other) { return at(*other); }))
      fail("{} joins connection {} twice", end.text(), connection.name);
    const auto held =
        std::ranges::find_if(view.connections, [&](const Connection &other) {
          return at(other.from) || std::ranges::any_of(other.to, at);
        });
    if (held != view.connections.end())
      fail("{} joins two connections, {} and {}, and a port joins one: {}",
           end.text(),
           held->name,
           connection.name,
           at(held->from) ? std::format("connect {} {} <reader> gives it another reader",
                                        held->name,
                                        end.text())
                          : std::format("disconnect {} first", held->name));
    checked.push_back(&end);
  };
  check(connection.from);
  for (const Endpoint &to : connection.to)
    check(to);
}

// A step of the order the connections give: the node that runs first, the one that runs
// after it, and whether the first reads the other the frame before, else the other reads
// the first.
struct Step {
  std::string_view first;
  std::string_view next;
  bool before = false;
};

std::string described(const Step &step) {
  return step.before ? std::format("{} reads {} the frame before", step.first, step.next)
                     : std::format("{} reads {}", step.next, step.first);
}

// The steps from one node to another in the order the connections give, which runs a
// writer before its readers and a reader of the frame before before its writer; none
// where the first does not come before the last. A node may read its own buffer, which
// orders nothing.
std::vector<Step> way(const View &view, std::string_view first, std::string_view last) {
  // A node that comes before none comes before nothing, as each node of a manifest does
  // while it loads, so its connections cost no index.
  if (std::ranges::none_of(view.connections, [&](const Connection &connection) {
        return connection.from.node == first ||
               std::ranges::any_of(connection.to, [&](const Endpoint &to) {
                 return to.before && to.node == first;
               });
      }))
    return {};
  // Hashed: an app's view holds hundreds of connections, which each connect line walks
  // (C03).
  std::unordered_map<std::string_view, std::vector<Step>> after;
  for (const Connection &connection : view.connections)
    for (const Endpoint &to : connection.to)
      if (to.node != connection.from.node) {
        const Step step = to.before ? Step{to.node, connection.from.node, true}
                                    : Step{connection.from.node, to.node, false};
        after[step.first].push_back(step);
      }
  std::unordered_map<std::string_view, Step> reached; // each node by the step to it
  std::vector<std::string_view> left{first};
  reached.emplace(first, Step{});
  for (std::size_t at = 0; at < left.size(); ++at) {
    if (left[at] == last) {
      std::vector<Step> steps;
      for (std::string_view node = last; node != first; node = reached.at(node).first)
        steps.push_back(reached.at(node));
      std::ranges::reverse(steps);
      return steps;
    }
    if (const auto found = after.find(left[at]); found != after.end())
      for (const Step &step : found->second)
        if (reached.emplace(step.next, step).second)
          left.push_back(step.next);
  }
  return {};
}

// A reader closing no cycle in the order: one of the frame before runs before its writer,
// so a writer that already reaches it, as through another connection, is refused,
// naming the way (A02).
void check_order(const View &view, const Connection &connection, const Endpoint &to) {
  if (to.node == connection.from.node && to.before)
    fail(
        "connection {}: {} would read itself the frame before, but before orders two "
        "nodes; a node keeps its own buffer from frame to frame, read and written as one "
        "port",
        connection.name,
        to.node);
  if (to.node == connection.from.node)
    return;
  const Step made = to.before ? Step{to.node, connection.from.node, true}
                              : Step{connection.from.node, to.node, false};
  const std::vector<Step> back = way(view, made.next, made.first);
  if (back.empty())
    return;
  const bool plain = std::ranges::none_of(back, &Step::before);
  if (!made.before && plain)
    fail("connection {} would close a cycle through {}", connection.name, to.node);
  if (made.before && plain) {
    std::vector<std::string_view> through;
    for (const Step &step : back | std::views::take(back.size() - 1))
      through.push_back(step.next);
    fail("connection {}: {} is read the frame before, but {} also reads {} {}; a "
         "reader of the frame before runs before its writer",
         connection.name,
         to.text(),
         to.node,
         connection.from.node,
         through.empty() ? std::string("this frame") : "through " + joined(through));
  }
  std::vector<std::string> ways;
  for (const Step &step : back)
    ways.push_back(described(step));
  fail("connection {} would close a cycle: {}, but {}; a reader of the frame before runs "
       "before its writer",
       connection.name,
       described(made),
       joined(ways));
}

// Words typed with blanks around an =, as vertex_count = 6, are refused naming the word
// they meant.
void check_spaced(Arguments words) {
  for (std::size_t at = 0; at + 1 < words.size(); ++at)
    if (words[at].find('=') == std::string_view::npos && words[at + 1].starts_with('='))
      fail("{} is not word=value: {}={}",
           words[at],
           words[at],
           words[at + 1] == "=" && at + 2 < words.size() ? words[at + 2]
                                                         : words[at + 1].substr(1));
}

// A word=value argument, split at its first =.
std::pair<std::string_view, std::string_view> key_and_value(std::string_view word) {
  const std::size_t equals = word.find('=');
  if (equals == std::string_view::npos)
    fail("{} is not word=value", word);
  return {word.substr(0, equals), word.substr(equals + 1)};
}

// Before node set gives a word again: param and image words replace them all, and a
// word given empty stays clear.
void clear(Node &node, std::string_view key) {
  if (key == "invocations")
    node.invocations_port.clear();
  if (key == "recipe")
    node.recipe.clear();
  else if (key == "operator")
    node.operator_name.clear();
  else if (key == "invocations")
    node.invocations = 0;
  else if (key == "vertex_count")
    node.vertex_count = 0;
  else if (key == "instance_count")
    node.instance_count.clear();
  else if (key == "param")
    node.params.clear();
  else if (key == "image")
    node.images.clear();
  else if (key == "log")
    node.log.clear();
  else if (key == "file")
    no_file(node.name);
  else
    unknown_word(key);
}

void node_add(View &view, Arguments arguments, const Around &around) {
  Node node{.name = std::string(arguments.front()), .where = std::string(around.where)};
  check_spaced(arguments.subspan(1));
  for (const std::string_view word : arguments.subspan(1)) {
    const auto [key, value] = key_and_value(word);
    Edits::word(node, key, value);
  }
  Edits::add(view, std::move(node));
}

// The node goes whole, with the nodes inside it: a connection one of them writes goes,
// and one they read stays with the readers that stay, so one line removes it, which a
// replay expands alike (V08). Their folders stay, as every file does until a person
// deletes it.
void node_remove(View &view, Arguments arguments, const Around &) {
  // A copy of the argument, not the node's own name, which the erase below moves.
  const std::string name(arguments.front());
  existing(view, name);
  const auto ends_here = [&](const Endpoint &end) {
    return !end.view() && within(end.node, name);
  };
  for (Connection &connection : view.connections)
    std::erase_if(connection.to, ends_here);
  std::erase_if(view.connections, [&](const Connection &connection) {
    return ends_here(connection.from) || connection.to.empty();
  });
  std::erase_if(view.nodes, [&](const Node &node) { return within(node.name, name); });
}

// The node goes with the nodes inside it, in their order, just before the other: the
// order a view lists its nodes in is the order it draws them and, where neither reads
// the other, cooks them, which a save keeps (V00).
void node_move(View &view, Arguments arguments, const Around &) {
  const std::string name(arguments[0]);
  const std::string before(arguments[1]);
  existing(view, name);
  existing(view, before);
  if (within(before, name))
    fail("{} is {} or inside it, so it cannot go before it", before, name);
  const auto moving = std::ranges::stable_partition(
      view.nodes, [&](const Node &node) { return !within(node.name, name); });
  std::vector<Node> moved(std::make_move_iterator(moving.begin()),
                          std::make_move_iterator(moving.end()));
  view.nodes.erase(moving.begin(), moving.end());
  view.nodes.insert(std::ranges::find(view.nodes, before, &Node::name),
                    std::make_move_iterator(moved.begin()),
                    std::make_move_iterator(moved.end()));
}

void node_set(View &view, Arguments arguments, const Around &around) {
  Node &node = existing(view, arguments.front());
  Node changed = node;
  changed.where = around.where;
  const Arguments words = arguments.subspan(1);
  check_spaced(words);
  for (const std::string_view word : words)
    clear(changed, key_and_value(word).first);
  for (const std::string_view word : words)
    if (const auto [key, value] = key_and_value(word); !value.empty())
      Edits::word(changed, key, value);
  check_whole(changed);
  node = std::move(changed);
}

// A connection's errors name the connection, so it leaves the nodes' lines alone.
// A connection named again, from the port it is from, takes the readers given beside its
// own, so a reader joins one without the line naming the others; from another port, it
// is refused as two connections of one name. Checked whole, as a new one is: taken out
// for that, and put back where it was when refused, so the view is as it was. The word
// before makes the port after it a reader of the frame before.
void connect_ports(View &view, Arguments arguments, const Around &around) {
  Connection connection{.name = std::string(arguments[0]),
                        .from = Edits::endpoint(arguments[1])};
  const auto had =
      std::ranges::find(view.connections, connection.name, &Connection::name);
  const auto at = had - view.connections.begin();
  std::optional<Connection> taken;
  if (had != view.connections.end() && had->from.text() == connection.from.text()) {
    connection.to = had->to;
    taken = std::move(*had);
    view.connections.erase(had);
  }
  try {
    bool before = false; // as the word before the port read
    for (const std::string_view to : arguments.subspan(2)) {
      if (to == before_word) {
        if (before)
          fail("{} is given twice before a port", before_word);
        before = true;
        continue;
      }
      Endpoint end = Edits::endpoint(to);
      end.before = std::exchange(before, false);
      if (std::ranges::none_of(connection.to, [&](const Endpoint &given) {
            return given.text() == end.text() && given.before == end.before;
          }))
        connection.to.push_back(std::move(end));
    }
    if (before)
      fail("{} names no port after it, as {} {} {} <port>",
           before_word,
           arguments[0],
           arguments[1],
           before_word);
    Edits::connect(view, std::move(connection), around.beside);
  } catch (const std::exception &) {
    if (taken)
      view.connections.insert(view.connections.begin() + at, std::move(*taken));
    throw;
  }
}

// Erases what is named so, refusing in the words given where nothing was.
template <class Entry, class... Words>
void erase_named(std::vector<Entry> &entries,
                 std::string Entry::*name_of,
                 std::string_view name,
                 std::format_string<Words...> none,
                 Words &&...words) {
  if (std::erase_if(entries,
                    [&](const Entry &entry) { return entry.*name_of == name; }) == 0)
    fail(none, std::forward<Words>(words)...);
}

// A connection goes by its own name; a line naming a port of one instead, as a box shows
// it, is told the name.
void disconnect(View &view, Arguments arguments, const Around &) {
  const std::string_view name = arguments.front();
  const auto joins = [&](const Endpoint &end) { return end.text() == name; };
  const auto held =
      std::ranges::find_if(view.connections, [&](const Connection &connection) {
        return joins(connection.from) || std::ranges::any_of(connection.to, joins);
      });
  erase_named(view.connections,
              &Connection::name,
              name,
              "no connection is named {}{}",
              name,
              held == view.connections.end()
                  ? std::string()
                  : std::format("; disconnect {} parts the one it joins", held->name));
}

// A param set line's value: one in quotes, as one holding a blank, is what they hold, as
// a manifest gives it, so whatever reads the param reads it alike from either (F-388).
std::string_view given_value(Arguments arguments) {
  return trim(unquoted(arguments[2]));
}

// A node inside a recipe a node uses keeps its params in that node, as the manifest
// writes them.
void param_set(View &view, Arguments arguments, const Around &around) {
  const std::string_view value = given_value(arguments);
  check_name("param", arguments[1]);
  check_value(arguments[1], value);
  if (value.empty())
    fail("param {} has no value; param unset {} {} takes it away",
         arguments[1],
         arguments[0],
         arguments[1]);
  if (!view.node(arguments[0]) && user_of(view, arguments[0])) {
    auto [user, key] = user_param(view, arguments[0], arguments[1]);
    set_param(user.params, key, value, around.where);
    user.where = around.where;
    return;
  }
  Node &node = existing(view, arguments[0]);
  set_param(node.params, arguments[1], value, around.where);
  node.where = around.where;
}

void param_unset(View &view, Arguments arguments, const Around &around) {
  const auto unset = [&](std::vector<Param> &params,
                         std::string_view key,
                         std::string &by) {
    erase_named(
        params, &Param::key, key, "node {} sets no param {}", arguments[0], arguments[1]);
    by = around.where;
  };
  if (!view.node(arguments[0]) && user_of(view, arguments[0])) {
    auto [user, key] = user_param(view, arguments[0], arguments[1]);
    return unset(user.params, key, user.where);
  }
  Node &node = existing(view, arguments[0]);
  unset(node.params, arguments[1], node.where);
}

// Whether a view hosts a view of that name from that manifest already.
bool hosts_already(const View &view, Arguments arguments) {
  const auto held = std::ranges::find(view.children, arguments[0], &Child::name);
  std::error_code unread;
  return held != view.children.end() &&
         std::filesystem::weakly_canonical(held->file, unread) ==
             std::filesystem::weakly_canonical(
                 std::filesystem::path(unquoted(arguments[1])), unread);
}

// The file arrives absolute, as the command port resolves a <file>, or as a view holds
// it, in quotes where it holds a blank, as Edits::lines carries it (F-401). The view
// hosted already by that name from that manifest changes nothing, so a session's log,
// which begins with the view add of each view the run hosted from its start, as the ide,
// plays again into a run that hosts them from its start too (V08).
void view_add(View &view, Arguments arguments, const Around &around) {
  if (hosts_already(view, arguments))
    return;
  Edits::child(view,
               Child{.name = std::string(arguments[0]),
                     .file = std::filesystem::path(unquoted(arguments[1])),
                     .where = std::string(around.where)});
}

// The connections that take the view's window go first, as they would take it from
// nothing, so a view presented is no longer; nothing takes its place. A view beside it
// that takes it lets go too, as the views follow the host's edit.
void view_close(View &view, Arguments arguments, const Around &) {
  erase_named(view.children,
              &Child::name,
              arguments.front(),
              "this view hosts no view named {}; view list lists them",
              arguments.front());
  std::erase_if(view.connections, [&](const Connection &connection) {
    return connection.from.view() && connection.from.node == arguments.front();
  });
}

// What a line that made an edit answers, so a person sees it took, where the log names
// only what fails (C09): from the view as it was and as it is, in the manifest's words,
// paths from where vulpen started, as every answer names them.

// The words a line named, as the node holds them now, each key once; one it holds no
// longer, cleared.
std::string named_words(const View &view, std::string_view name, Arguments words) {
  const Node &node = *view.node(name);
  std::vector<std::string> said;
  std::set<std::string_view> keys;
  for (const std::string_view word : words) {
    const std::string_view key = key_and_value(word).first;
    if (!keys.insert(key).second)
      continue;
    const std::size_t before = said.size();
    for (const Word &held : words_of(node))
      if (held.key == key)
        said.push_back(std::format("{} = {}", key, held.value));
    if (said.size() == before)
      said.push_back(std::format("{} cleared", key));
  }
  return joined(said);
}

std::string node_added(const View &, const View &after, Arguments arguments) {
  return arguments.size() == 1
             ? std::format("added node {}", arguments.front())
             : std::format("added node {}: {}",
                           arguments.front(),
                           named_words(after, arguments.front(), arguments.subspan(1)));
}

std::string node_removed(const View &, const View &, Arguments arguments) {
  return std::format("removed node {}, keeping its folder", arguments.front());
}

std::string node_moved(const View &, const View &, Arguments arguments) {
  return std::format("moved node {} before {}", arguments[0], arguments[1]);
}

std::string node_was_set(const View &, const View &after, Arguments arguments) {
  return std::format("set node {}: {}",
                     arguments.front(),
                     named_words(after, arguments.front(), arguments.subspan(1)));
}

// A connection named again says all it reads into now, as the line named some.
std::string connected(const View &before, const View &after, Arguments arguments) {
  const auto named = [&](const View &view) {
    return std::ranges::find(view.connections, arguments[0], &Connection::name);
  };
  const auto readers = named(after)->to | std::views::transform(&Endpoint::reader_text);
  if (named(before) == before.connections.end())
    return std::format(
        "connected {} to {} as {}", arguments[1], joined(readers), arguments[0]);
  return std::format("connection {} from {} reads into {} now",
                     arguments[0],
                     arguments[1],
                     joined(readers));
}

std::string disconnected(const View &before, const View &, Arguments arguments) {
  const Connection &gone =
      *std::ranges::find(before.connections, arguments.front(), &Connection::name);
  return std::format("disconnected {}, from {} to {}",
                     gone.name,
                     gone.from.text(),
                     joined(gone.to | std::views::transform(&Endpoint::reader_text)));
}

// A value it holds already changes nothing, so no node acts on it again, as one that
// wrote a file as its name was set does not. One a connection ends at is kept, and the
// answer says what the node reads meanwhile and the line that ends it (A02).
std::string param_was_set(const View &before, const View &after, Arguments arguments) {
  const Node *const node = before.node(arguments[0]);
  const Param *const held = node ? node->param(arguments[1]) : nullptr;
  const std::string_view value = given_value(arguments);
  if (held && held->value == value)
    return std::format("{}'s {} is {} already", arguments[0], arguments[1], arguments[2]);
  const auto ends = [&](const Endpoint &to) {
    return to.node == arguments[0] && to.port == arguments[1];
  };
  const auto driven =
      std::ranges::find_if(after.connections, [&](const Connection &connection) {
        return std::ranges::any_of(connection.to, ends);
      });
  const std::string brought =
      driven == after.connections.end()
          ? std::string()
          : std::format(", which it reads once disconnect {} ends what {} brings it each "
                        "frame",
                        driven->name,
                        driven->from.text());
  // The value kept, where it is not the one the quotes held: a manifest trims a value, so
  // the blanks at its ends went, and the answer would say they stayed (A02).
  if (value != unquoted(arguments[2]))
    return std::format("set {}'s {} to {}, without the blanks at its ends, as a manifest "
                       "keeps none there{}",
                       arguments[0],
                       arguments[1],
                       quoted(value),
                       brought);
  return std::format(
      "set {}'s {} to {}{}", arguments[0], arguments[1], arguments[2], brought);
}

std::string param_was_unset(const View &, const View &, Arguments arguments) {
  return std::format("unset {}'s {}", arguments[0], arguments[1]);
}

// The file by its path from where vulpen runs, or whole from outside it. One that is not
// there yet starts an empty view, which a misspelt path would start too, so it says so.
std::string view_added(const View &before, const View &, Arguments arguments) {
  const std::filesystem::path file(arguments[1]);
  const std::string shown =
      named_from(file, std::filesystem::current_path()).generic_string();
  if (hosts_already(before, arguments))
    return std::format("hosts view {} already, from {}", arguments[0], shown);
  std::error_code unread;
  if (!std::filesystem::exists(file, unread))
    return std::format(
        "hosts view {}, new and empty: nothing is at {} yet, which view save writes",
        arguments[0],
        shown);
  return std::format("hosts view {}, from {}", arguments[0], shown);
}

std::string view_closed(const View &, const View &, Arguments arguments) {
  return std::format("closed view {}, its files kept", arguments.front());
}

std::string view_put_back(const View &, const View &, Arguments arguments) {
  return std::format("closed view {}, its files put back as its last view save left them",
                     arguments.front());
}

using Change = void (*)(View &view, Arguments arguments, const Around &around);

struct Edit {
  std::string_view usage;
  std::string_view help;
  Change change;
  std::string (*said)(const View &before, const View &after, Arguments arguments);
};

// Each edit's usage and help (RV04), and what it changes.
constexpr std::array edits{
    Edit{"node add [<name>] [<word=value>...]",
         "adds a node, given the manifest's node words; its files are what its folder "
         "holds; with no name, node1 on, the first free",
         node_add,
         node_added},
    Edit{"node remove keep <node>",
         "removes a node with the nodes inside it, the connections they write, and them "
         "from the connections they read, keeping its folder; remove <folder>/ takes "
         "that too",
         node_remove,
         node_removed},
    Edit{"node move <node> <node>",
         "lists a node, with the nodes inside it, just before another, so it draws under "
         "that one",
         node_move,
         node_moved},
    Edit{"node set <node> <word=value>...",
         "gives a node the words named, clearing those given empty; param and image "
         "words replace them all",
         node_set,
         node_was_set},
    Edit{"connect [<name>] <port> <port>...",
         "joins the port that writes a buffer to the ports that read it; with no name, "
         "in the connection that port is in already, else one named for it, numbered on "
         "while taken; a connection named again, from the port it is from, takes the "
         "readers given beside its own; before a port, the word before makes it a reader "
         "of the frame before, which runs before the writer, so two nodes may feed each "
         "other",
         connect_ports,
         connected},
    Edit{"disconnect <connection>", "removes a connection", disconnect, disconnected},
    Edit{"param set <node> <key> <value>",
         "sets a param of a node",
         param_set,
         param_was_set},
    Edit{"param unset <node> <key>",
         "removes a param of a node",
         param_unset,
         param_was_unset},
    Edit{"view add [<name>] <file>",
         "hosts the view a view.vlp holds, or an empty one that view save writes; a line "
         "`<name>: <command>` addresses it; with no name, named for its folder, numbered "
         "on while taken",
         view_add,
         view_added},
    Edit{"view close [<view>]",
         "stops hosting a view, with none the one the line addresses, else the current "
         "one, letting go of the connections that take its window; its files stay; "
         "refused while a node of it holds work, "
         "as an editor's changes, as quit is, or a project's files differ from its last "
         "view save; it warns once that the view runs, and the same line again closes it",
         view_close,
         view_closed},
    Edit{"view close force [<view>]",
         "stops hosting a view as view close does, with no warning, even while a node of "
         "it holds work, a project's files put back first as its last view save, or its "
         "load, left them",
         view_close,
         view_put_back},
};

constexpr std::string_view close_force = "view close force [<view>]";

// The view a view close names, or with none the one the line addresses, as `<view>: view
// close`, else the current one, which the log then keeps by name (V08); the start view is
// no view a view hosts.
std::vector<std::string_view>
closing(Call &call, std::string_view addressed, std::string_view current) {
  std::vector<std::string_view> arguments(call.arguments().begin(),
                                          call.arguments().end());
  if (!arguments.empty())
    return arguments;
  if (!addressed.empty())
    current = addressed;
  if (current.empty())
    throw std::runtime_error("lines go to the view vulpen started with, which runs until "
                             "the end; quit ends it, and view close <view> closes a view "
                             "it hosts");
  call.keep_name(0, current);
  return {current};
}

// One manifest is hosted once: two views of it would each save over what the other
// changed, and the second's save was refused as changed on disk. The same name hosting it
// already hosts it still, as view_add says, and a second view of another file by that
// name is refused by name.
void host_once(ViewLookup &views, Arguments arguments) {
  std::error_code unread;
  const std::filesystem::path file =
      std::filesystem::weakly_canonical(std::filesystem::path(arguments[1]), unread);
  for (const std::string &name : views.names()) {
    const View *const view = views.find(name);
    if (!view || name == arguments[0] ||
        std::filesystem::weakly_canonical(view->file, unread) != file)
      continue;
    fail("{} is hosted already, as {}, and two views of one manifest would "
         "save over each other; {} goes to it",
         file.string(),
         view_said(name),
         name.empty() ? "view switch" : "view switch " + name);
  }
}

// No node remove, and no node set of a recipe or an operator, takes away every node that
// reads the terminal: with none, the terminal takes no line again, quit neither, and a
// run with no window ends only by a kill.
void keep_terminal(const Commands &port, std::string_view view, std::string_view node) {
  const std::vector<std::string_view> readers = port.terminal_readers();
  const auto node_of = [](std::string_view reader) {
    return reader.substr(reader.find(':') + 1);
  };
  if (!readers.empty() && std::ranges::all_of(readers, [&](std::string_view reader) {
        return reader.substr(0, reader.find(':')) == view &&
               within(node_of(reader), node);
      }))
    fail("{} reads the terminal, as no other node does, so it stays as it is: without "
         "it the terminal takes no line, quit neither",
         node_of(readers.front()));
}

// Whether a line gives a node other code to run: a node set of its recipe or operator.
bool other_code(const View &view, const View &edited, std::string_view name) {
  const Node *const was = view.node(name);
  const Node *const is = edited.node(name);
  return was && is &&
         (was->recipe != is->recipe || was->operator_name != is->operator_name);
}

// The param a param set line sets, or the connection a connect line makes, alone: what
// the running bind checks as the line runs (ViewLookup::check). Neither line changes
// what a node is, so its ports and params are as that bind found them; anything else
// of the view is its next bind's.
View named_by(bool param, const View &edited, Arguments arguments) {
  View line;
  if (param) {
    Node &node = line.nodes.emplace_back();
    node.name = arguments[0];
    node.params.push_back(
        {std::string(arguments[1]), std::string(given_value(arguments))});
  } else if (const auto made =
                 std::ranges::find(edited.connections, arguments[0], &Connection::name);
             made != edited.connections.end()) {
    line.connections.push_back(*made);
  }
  return line;
}

// The name a line left out, as its edit chooses it, which the log keeps (V08): a node's
// node1 on, the first free; a connection's the one its writer's port is in already, as
// named again, else that port, or the view whose window it takes; a view's its folder;
// each numbered on while taken, as camera2, by a view as by a node, which share names.
std::string
chosen_name(Change change, const View &view, Arguments arguments, ViewLookup &views) {
  const std::vector<std::string> hosted = views.names();
  std::vector<std::string_view> taken;
  std::string base;
  if (change == node_add) {
    base = "node";
    for (const Node &node : view.nodes)
      taken.emplace_back(node.name);
    for (const Child &child : view.children)
      taken.emplace_back(child.name);
  } else if (change == connect_ports) {
    const Endpoint from = Edits::endpoint(arguments[1]);
    base = from.view() ? from.node : from.port;
    for (const Connection &connection : view.connections)
      if (connection.from.text() == from.text())
        return connection.name; // joined, as named again
      else
        taken.emplace_back(connection.name);
  } else {
    base = std::filesystem::path(arguments[1]).parent_path().filename().string();
    taken.assign(hosted.begin(), hosted.end());
    for (const Node &node : view.nodes)
      taken.emplace_back(node.name);
  }
  const auto free = [&](std::string_view name) {
    return std::ranges::find(taken, name) == taken.end();
  };
  if (change != node_add && free(base))
    return base;
  for (std::size_t number = change == node_add ? 1 : 2;; ++number)
    if (std::string name = std::format("{}{}", base, number); free(name))
      return name;
}

// Whether a word names a port of a node that holds code of which the running view lists
// no port yet, as one dropped a moment ago whose build has not ended: its ports are not
// known, so by them the word cannot be told from a connection's name. Code is a shader
// or C++: a node whose folder holds other files alone, as the ide's holds its desks'
// lines, has no port to wait for, and a desk of its name names its connections by it.
bool of_node_not_built(const View &view,
                       std::span<const NodePort> ports,
                       std::string_view word) {
  const std::size_t dot = word.rfind('.');
  if (dot == std::string_view::npos)
    return false;
  const std::string_view node = word.substr(0, dot);
  const auto holder = std::ranges::find(view.nodes, node, &Node::name);
  const auto code = [](const std::string &file) {
    return file.ends_with(".cpp") ||
           std::ranges::any_of(
               stages, [&](std::string_view stage) { return file.ends_with(stage); });
  };
  return holder != view.nodes.end() && std::ranges::any_of(holder->files, code) &&
         std::ranges::none_of(ports,
                              [&](const NodePort &port) { return port.node == node; });
}

// A connect word with no dot, as a node's name alone or an arrow, names no port: refused
// with one of that node's that the running view lists, one it writes for the first word,
// else one it reads, and as a view's window only where a view of that name is hosted.
void check_ends(Arguments arguments,
                std::span<const NodePort> ports,
                const std::vector<std::string> &hosted) {
  for (std::size_t at = 1; at < arguments.size(); ++at) {
    const std::string_view word = arguments[at];
    if (word.find('.') != std::string_view::npos || word.ends_with(':') ||
        (at > 1 && word == before_word))
      continue;
    const NodePort *named = nullptr;
    for (const NodePort &port : ports)
      if (port.node == word && port.kind != "value" &&
          (!named || (port.writes == (at == 1) && named->writes != (at == 1))))
        named = &port;
    std::string refusal = std::format("{} is not node.port", word);
    if (named)
      refusal += std::format(", as {}.{}", named->node, named->name);
    if (std::ranges::find(hosted, word) != hosted.end())
      refusal += std::format(", or {}: for its view's window", word);
    throw std::runtime_error(refusal);
  }
}

// The files a refusal names at most, the rest counted.
constexpr std::size_t named_most = 6;

// Whether a view goes with the one closing: it, or a view it hosts, however deep.
bool goes_with(ViewLookup &views, std::string_view name, std::string_view closing) {
  for (std::optional<std::string> at(name); at; at = views.host_of(*at))
    if (*at == closing)
      return true;
  return false;
}

} // namespace

Edits::Edits(Commands &commands, ViewLookup &views) : _port(commands), _views(views) {
  for (const Edit &edit : edits)
    _commands.push_back(commands.add(edit.usage, edit.help, *this, Primitive::edit));
}

void Edits::word(Node &node, std::string_view key, std::string_view value) {
  if (key == "file")
    no_file(node.name);
  if (value.empty())
    fail("{} has no value", key);
  check_value(key, value);
  if (key == "recipe") {
    if (!is_recipe(value))
      fail("recipe {}: a recipe's name, and on a drop's copy an @ and its "
           "fingerprint, as probe@3f2a9c1e",
           value);
    set_once(node.recipe, key, value);
  } else if (key == "operator") {
    set_once(node.operator_name, key, value);
  } else if (key == "log") {
    if (!level_named(value))
      fail("log = {} is not error, warn, info or debug", value);
    set_once(node.log, key, value);
  } else if (key == "invocations") {
    set_invocations(node, value);
  } else if (key == "vertex_count") {
    set_count(node.vertex_count, key, value, "on a node with no .vert");
    if (node.vertex_count > most_vertices)
      fail("vertex_count = {}: at most {} vertices an instance", value, most_vertices);
  } else if (key == "instance_count") {
    set_instances(node.instance_count, value);
  } else if (key == "param") {
    add_param(node, value);
  } else if (key == "image") {
    add_image(node, value);
  } else {
    unknown_word(key);
  }
}

// The port follows the last dot, so a node inside others keeps its own: ui.panel.rects.
// A view's name and a colon, as a line addresses the view, names its window.
Endpoint Edits::endpoint(std::string_view text) {
  if (text.ends_with(':') && is_name(text.substr(0, text.size() - 1)))
    return {std::string(text.substr(0, text.size() - 1)), {}};
  const std::size_t dot = text.rfind('.');
  const std::string_view node = text.substr(0, dot);
  const std::string_view port =
      dot == std::string_view::npos ? std::string_view{} : text.substr(dot + 1);
  if (!is_path(node) || !is_name(port))
    fail("{} is not node.port, or view: for a hosted view's window", text);
  return {std::string(node), std::string(port)};
}

// A node's folder is its name's path in the view's folder (RV08), beside the folders of
// the views it hosts and of its contracts and shared code, so none of them shares a name.
void Edits::add(View &view, Node node) {
  check_path("node", node.name);
  if (is_top(view, node.name) && !node.recipe.empty())
    fail("node {} is the project's top folder, which holds the files beside "
         "its manifest, so it is no recipe's: a drop takes another name",
         top_node);
  if (node.name == contracts_folder || node.name == shared_folder)
    fail("{}/ holds what the view's nodes share (RV05, "
         "RV09), so no node is named {}",
         node.name,
         node.name);
  if (view.node(node.name) ||
      std::ranges::find(view.children, node.name, &Child::name) != view.children.end())
    fail("two nodes or views are named {}", node.name);
  check_whole(node);
  view.nodes.push_back(std::move(node));
}

void Edits::child(View &view, Child child) {
  check_name("view", child.name);
  // A view's file is its manifest: a path ending in a slash names a folder, which no
  // view save can write and a replay of the line refuses.
  if (!child.file.has_filename()) {
    const std::string folder =
        named_from(child.file, std::filesystem::current_path()).generic_string();
    fail("view {} would be saved to {}, a folder; name its file, as {}view.vlp",
         child.name,
         folder,
         folder);
  }
  if (view.node(child.name) ||
      std::ranges::find(view.children, child.name, &Child::name) != view.children.end())
    fail("two nodes or views are named {}", child.name);
  view.children.push_back(std::move(child));
}

void Edits::connect(View &view,
                    Connection connection,
                    std::span<const std::string> beside) {
  check_path("connection", connection.name);
  if (std::ranges::find(view.connections, connection.name, &Connection::name) !=
      view.connections.end())
    fail("two connections are named {}", connection.name);
  if (connection.from.node.empty() || connection.to.empty())
    fail("connection {} needs a from and at least one to", connection.name);
  const Endpoint &from = connection.from;
  if (from.view() &&
      std::ranges::find(view.children, from.node, &Child::name) == view.children.end() &&
      std::ranges::find(beside, from.node) == beside.end())
    fail("connection {} is from {}, but this view hosts no view {}{}",
         connection.name,
         from.text(),
         from.node,
         beside.empty() ? "; view add hosts one, and a manifest keeps the "
                          "window of no other view"
                        : ", nor is one beside it");
  if (!from.view() && !has_node(view, from.node))
    fail("connection {} is from {}, and {} is no node",
         connection.name,
         from.text(),
         from.node);
  for (const Endpoint &to : connection.to)
    if (to.view())
      fail("connection {} is to {}, but a view's window only leaves it, for "
           "the view that hosts it",
           connection.name,
           to.text());
    else if (!has_node(view, to.node))
      fail("connection {} is to {}, and {} is no node",
           connection.name,
           to.text(),
           to.node);
  check_ports(view, connection);
  for (const Endpoint &to : connection.to)
    check_order(view, connection, to);
  view.connections.push_back(std::move(connection));
}

namespace {

// A word a line carries as it is: the command port splits a line at its blanks but those
// in quotes, and a file of lines at its ends, so a word holding either, or none, would
// arrive otherwise.
bool carried(std::string_view word) {
  const std::vector<std::string_view> words = words_in(word);
  return words.size() == 1 && words.front() == word &&
         word.find('\n') == std::string_view::npos;
}

// A param's value as param set takes it, which takes off the quotes around one: in quotes
// where it holds a blank, or quotes of its own.
std::string value_word(std::string_view value) {
  return value.find_first_of(blanks) == std::string_view::npos && unquoted(value) == value
             ? std::string(value)
             : std::format("\"{}\"", value);
}

// What a node gives one of its words, in its words' order: a param or an image a value
// each.
std::vector<std::string> values_of(const Node &node, std::string_view key) {
  std::vector<std::string> values;
  for (Word &word : words_of(node))
    if (word.key == key)
      values.push_back(std::move(word.value));
  return values;
}

// The first way two views differ as far as lines make a view: the nodes by name and
// words, in order, the connections and the views hosted; none where they do not. Where an
// edit came from, and what a node's folder holds, no line gives.
std::string unlike(const View &one, const View &other) {
  const auto words = [](const Node &node) {
    std::string text;
    for (const Word &word : words_of(node))
      text.append(text.empty() ? "" : " ")
          .append(word.key)
          .append("=")
          .append(word.value);
    return text;
  };
  const auto said = [](const Connection &connection) {
    std::string text = std::format("{} {}", connection.name, connection.from.text());
    for (const Endpoint &end : connection.to)
      text.append(" ").append(end.reader_text());
    return text;
  };
  for (std::size_t at = 0; at < std::max(one.nodes.size(), other.nodes.size()); ++at) {
    const std::string name = at < one.nodes.size() ? one.nodes[at].name : "none";
    const std::string again = at < other.nodes.size() ? other.nodes[at].name : "none";
    if (name != again)
      return std::format("node {} stands where the view has {}", name, again);
    if (words(one.nodes[at]) != words(other.nodes[at]))
      return std::format("node {} has {} where the view has {}",
                         name,
                         words(one.nodes[at]),
                         words(other.nodes[at]));
  }
  for (std::size_t at = 0;
       at < std::max(one.connections.size(), other.connections.size());
       ++at) {
    const std::string made =
        at < one.connections.size() ? said(one.connections[at]) : "none";
    const std::string again =
        at < other.connections.size() ? said(other.connections[at]) : "none";
    if (made != again)
      return std::format("connection {} stands where the view has {}", made, again);
  }
  if (!std::ranges::equal(
          one.children, other.children, [](const Child &child, const Child &again) {
            return child.name == again.name && child.file == again.file;
          }))
    return "the views hosted differ";
  return {};
}

} // namespace

// The views gone first, then the connections that go, so no node set or removed is left
// with one that reads what it no longer has; then the nodes gone, with the nodes inside
// them, and the views new, as one may take the name of a node gone; the words of the
// nodes kept, the nodes new, which node add lists last, and the nodes moved to their
// places. Last the connections of to past those the copy holds alike and in order, in
// to's order, as connect lists one last, each by its name: a restart runs them before
// the view's first frame, when it lists no ports, so the command port reads no name as
// the port it is, as it reads lamp.light in connect lamp.light a.light while it runs.
// A connection that only gained readers past those it had stays, and its lines name the
// readers gained alone, a line each: so over a manifest read again no line names a
// reader the file gave, which the file may have renamed since, and a reader gained that
// stands no more costs its own line and no other end (bug 42).
std::vector<std::string> Edits::lines(const View &from,
                                      const View &to,
                                      std::span<const std::string> beside,
                                      ViewLookup *views) {
  View made = from;
  std::vector<std::string> lines;
  const auto run = [&](Change change,
                       std::string_view usage,
                       const std::vector<std::string> &arguments) {
    std::string line(usage);
    for (const std::string &argument : arguments)
      line.append(" ").append(argument);
    if (!std::ranges::all_of(arguments, carried))
      fail("{}: a word of it no line carries", line);
    const std::vector<std::string_view> words(arguments.begin(), arguments.end());
    try {
      change(made, words, {.where = {}, .beside = beside});
      // As the command port's replace refuses a line that leaves the view unable to
      // unfold, so a replay of these never stops part way.
      if (views)
        views->unfolds(made);
    } catch (const std::runtime_error &failure) {
      fail("{}: {}", line, failure.what());
    }
    lines.push_back(std::move(line));
  };
  const auto named = [](const View &view, std::string_view name) {
    return view.node(name) != nullptr;
  };
  // A param's node and key as param set and unset take them: a dotted key sets a node
  // inside the recipe the node uses, so it is that node's own key, as ide.menubar's
  // tabs.edge is ide.menubar.tabs's edge, since a key alone is a name.
  const auto keyed = [](const Node &node, const std::string &key) {
    const std::size_t dot = key.rfind('.');
    return dot == std::string::npos
               ? std::vector<std::string>{node.name, key}
               : std::vector<std::string>{
                     std::format("{}.{}", node.name, key.substr(0, dot)),
                     key.substr(dot + 1)};
  };
  // A node kept: the words that differ in one node set, but its params a key each, so a
  // param the manifest gave it stays as it is, as one with a value no line carries, and
  // over a manifest read again, one written there by hand beside those the view changed;
  // all of them in one node set where the keys alone leave them in another order.
  const auto set = [&](const Node &node, const Node &had) {
    const std::vector<Param> was = had.params;
    std::vector<std::string> arguments{node.name};
    for (const std::string_view key : node_words)
      if (const std::vector<std::string> is = values_of(node, key);
          key != "param" && is != values_of(had, key)) {
        if (is.empty())
          arguments.push_back(std::format("{}=", key));
        for (const std::string &value : is)
          arguments.push_back(std::format("{}={}", key, value));
      }
    // The params gone first, as another recipe may have no node a dotted one sets.
    for (const Param &param : was)
      if (std::ranges::find(node.params, param.key, &Param::key) == node.params.end())
        run(param_unset, "param unset", keyed(node, param.key));
    if (arguments.size() > 1)
      run(node_set, "node set", arguments);
    for (const Param &param : node.params)
      if (const auto at = std::ranges::find(was, param.key, &Param::key);
          at == was.end() || at->value != param.value) {
        std::vector<std::string> setting = keyed(node, param.key);
        setting.push_back(value_word(param.value));
        run(param_set, "param set", setting);
      }
    const std::vector<std::string> is = values_of(node, "param");
    if (values_of(*made.node(node.name), "param") == is ||
        !std::ranges::all_of(is, carried))
      return;
    std::vector<std::string> all{node.name};
    for (const std::string &value : is)
      all.push_back(std::format("param={}", value));
    run(node_set, "node set", all);
  };
  const auto hosts = [](const View &view, const Child &child) {
    return std::ranges::any_of(view.children, [&](const Child &each) {
      return each.name == child.name && each.file == child.file;
    });
  };
  for (const Child &child : from.children)
    if (!hosts(to, child))
      run(view_close, "view close", {child.name});
  // Whether each node a connection joins is one of the view in both, or in both one
  // inside a recipe: one that changes over goes and comes, and its connections with it.
  const auto alike = [&](const Connection &connection) {
    const auto both = [&](const Endpoint &end) {
      return end.view() || named(from, end.node) == named(to, end.node);
    };
    return both(connection.from) && std::ranges::all_of(connection.to, both);
  };
  std::size_t kept = 0;
  for (auto held = made.connections.begin(); kept < to.connections.size(); ++kept) {
    held = std::ranges::find(held, made.connections.end(), to.connections[kept]);
    if (held == made.connections.end() || !alike(*held))
      break;
    ++held;
  }
  const std::span<const Connection> keeping = std::span(to.connections).first(kept);
  // The readers to gives a connection past those it has, from the same port and in the
  // same order; none where it gained none, or changed in any other way.
  const auto gained = [&](const Connection &has) -> std::span<const Endpoint> {
    const auto grown = std::ranges::find(to.connections, has.name, &Connection::name);
    if (grown == to.connections.end() || grown->from != has.from || !alike(has) ||
        grown->to.size() <= has.to.size() ||
        !std::ranges::equal(has.to, std::span(grown->to).first(has.to.size())))
      return {};
    return std::span(grown->to).subspan(has.to.size());
  };
  std::vector<std::string> going;
  for (const Connection &connection : made.connections)
    if (std::ranges::find(keeping, connection) == keeping.end() &&
        gained(connection).empty())
      going.push_back(connection.name);
  for (const std::string &name : going)
    run(disconnect, "disconnect", {name});
  for (const Node &node : from.nodes)
    if (!named(to, node.name) && named(made, node.name))
      run(node_remove, "node remove keep", {node.name});
  for (const Child &child : to.children)
    if (!hosts(made, child))
      run(view_add, "view add", {child.name, VP::quoted(child.file.generic_string())});
  for (const Node &node : to.nodes)
    if (const Node *const had = made.node(node.name))
      set(node, *had);
  const auto add = [&](const Node &node) {
    // From the first param no word of node add carries, as one with a blank, each by a
    // line of its own, so the params keep their order.
    const auto apart = std::ranges::find_if_not(node.params, [](const Param &param) {
      return carried(std::format("{}={}", param.key, param.value));
    });
    Node first = node;
    first.params.assign(node.params.begin(), apart);
    std::vector<std::string> arguments{node.name};
    for (const Word &word : words_of(first))
      arguments.push_back(std::format("{}={}", word.key, word.value));
    run(node_add, "node add", arguments);
    for (const Param &param : std::ranges::subrange(apart, node.params.end())) {
      std::vector<std::string> setting = keyed(node, param.key);
      setting.push_back(value_word(param.value));
      run(param_set, "param set", setting);
    }
  };
  // One inside another new one goes after it, wherever to lists it, as no view holds a
  // node inside none; the moves then place it.
  for (const Node &node : to.nodes)
    for (std::size_t dot = node.name.find('.');; dot = node.name.find('.', dot + 1)) {
      const std::string_view name = std::string_view(node.name).substr(0, dot);
      if (const Node *const outer = to.node(name); outer && !named(made, name))
        add(*outer);
      if (dot == std::string::npos)
        break;
    }
  if (made.nodes.size() != to.nodes.size())
    fail("the lines make {} nodes where the view has {}",
         made.nodes.size(),
         to.nodes.size());
  // Each node moved before the one in its place, or past the nodes inside it there, or
  // where none is past them, before the one placed last, which then goes back before
  // it; as a node moved takes the nodes inside it along, one of those placed before it
  // already goes back to its place on a pass after.
  for (std::size_t pass = 0, moved = 1; moved > 0 && pass <= to.nodes.size(); ++pass) {
    moved = 0;
    for (std::size_t at = 0; at < to.nodes.size(); ++at) {
      const std::string node = to.nodes[at].name;
      if (made.nodes[at].name == node)
        continue;
      std::size_t anchor = at;
      while (anchor < made.nodes.size() && within(made.nodes[anchor].name, node))
        ++anchor;
      if (anchor < made.nodes.size()) {
        run(node_move, "node move", {node, made.nodes[anchor].name});
      } else if (at > 0) {
        const std::string placed = made.nodes[at - 1].name;
        run(node_move, "node move", {node, placed});
        run(node_move, "node move", {placed, node});
      } else {
        fail("node {} goes before the nodes inside it, which no line moves past it",
             node);
      }
      ++moved;
    }
  }
  for (const Connection &connection : std::span(to.connections).subspan(kept)) {
    const auto has =
        std::ranges::find(made.connections, connection.name, &Connection::name);
    const std::span<const Endpoint> more =
        has == made.connections.end() ? std::span<const Endpoint>() : gained(*has);
    const auto carry = [&](std::span<const Endpoint> ends) {
      std::vector<std::string> arguments{connection.name, connection.from.text()};
      for (const Endpoint &end : ends) {
        if (end.before)
          arguments.emplace_back(before_word);
        arguments.push_back(end.text());
      }
      run(connect_ports, "connect", arguments);
    };
    if (more.empty())
      carry(connection.to);
    for (std::size_t reader = 0; reader < more.size(); ++reader)
      carry(more.subspan(reader, 1));
  }
  if (const std::string differs = unlike(made, to); !differs.empty())
    fail("the lines leave it unlike the view: {}", differs);
  return lines;
}

// The schedule takes the edited view before the next frame, once for all the edits
// since the last, so it sees only where they end: a node removed and added again in
// between keeps its operator and buffers, as it does across a re-read of the manifest.
//
// A hosted view's name is its own, so view close reaches the view that hosts it from
// wherever the line goes, as from inside the view it closes.
void Edits::command(Call &call) {
  std::string address(_port.addressed());
  const std::string current(_port.current());
  std::vector<std::string_view> arguments(call.arguments().begin(),
                                          call.arguments().end());
  for (std::size_t index = 0; index < edits.size(); ++index)
    if (call.is(_commands[index]) && edits[index].change == view_close) {
      arguments = closing(call, _port.addressed(), current);
      if (const std::optional<std::string> host = _views.host_of(arguments.front()))
        address = *host;
    }
  const View *const found = _views.find(address);
  if (!found)
    fail("no view is named {}", address);
  // Ports alone past two, as connect lamp.light a.light b.light, the grammar takes as
  // named for the first, as a drop names its connections with dots: a first word the
  // running view lists as a port its node writes is that port, and the name left out; but
  // the port given twice names a connection as its port. So is a first word of a node
  // whose code is not built yet, whose ports the view cannot list: taken as a name, it
  // made that node's reader the writer, the graph wired backwards behind a line of
  // success (A02).
  for (std::size_t index = 0; index < edits.size(); ++index)
    if (call.is(_commands[index]) && edits[index].change == connect_ports &&
        arguments.size() > 2 && !arguments.front().empty() &&
        arguments.front() != arguments[1] &&
        (std::ranges::any_of(_views.ports(address),
                             [&](const NodePort &port) {
                               return port.writes && port.kind != "value" &&
                                      std::format("{}.{}", port.node, port.name) ==
                                          arguments.front();
                             }) ||
         of_node_not_built(*found, _views.ports(address), arguments.front())))
      arguments.insert(arguments.begin(), std::string_view());
  for (std::size_t index = 0; index < edits.size(); ++index)
    if (call.is(_commands[index]) && edits[index].change == connect_ports)
      check_ends(arguments, _views.ports(address), _views.names());
  std::string chosen; // a name the line left out, an empty word to it
  for (std::size_t index = 0; index < edits.size(); ++index)
    if (call.is(_commands[index]) && !arguments.empty() && arguments.front().empty()) {
      chosen = chosen_name(edits[index].change, *found, arguments, _views);
      arguments.front() = chosen;
      call.keep_name(0, chosen);
    }
  _port.changes(address);
  const std::vector<std::string> beside = _views.beside(address);
  for (std::size_t index = 0; index < edits.size(); ++index)
    if (call.is(_commands[index]) && edits[index].change == view_add)
      host_once(_views, arguments);
  View edited = *found;
  std::string said;
  std::string unchecked;
  for (std::size_t index = 0; index < edits.size(); ++index)
    if (call.is(_commands[index])) {
      if (edits[index].change == node_remove)
        keep_terminal(_port, address, arguments.front());
      edits[index].change(edited, arguments, {_port.where(), beside});
      if (edits[index].change == node_set &&
          other_code(*found, edited, arguments.front()))
        keep_terminal(_port, address, arguments.front());
      const bool param = edits[index].change == param_set;
      if (param || edits[index].change == connect_ports)
        unchecked = _views.check(address, named_by(param, edited, arguments));
      if (edits[index].change == view_close) {
        // Asked before let_go puts files back, as replace, which asks it too, comes
        // after.
        _views.unfolds(edited);
        let_go(arguments.front(), edits[index].usage == close_force);
      }
      said = edits[index].said(*found, edited, arguments);
      if (!unchecked.empty())
        said += std::format(", unchecked, as {} is in error", unchecked);
    }
  _views.replace(address, std::move(edited));
  // Closing the view lines go to moves them on, which the answer names, as view switch
  // does.
  if (const std::string_view now = _port.current(); now != current)
    said += now.empty() ? std::string("; lines go to the view vulpen started with now")
                        : std::format("; lines go to {} now", now);
  call.reply(said);
}

// A view closes only while no node of it, or of a view it hosts, holds work, as an
// editor's changes, as quit refuses (A02), and a project only as its last view save left
// it: view close refuses, naming them, so a close never loses work by a slip, and
// view close force goes on, a project's files put back first. Called once the close is
// known to be one the views take, so a refused one puts nothing back.
void Edits::let_go(std::string_view view, bool force) {
  if (force)
    return _views.put_back(view);
  std::vector<std::string_view> held;
  for (const std::string &name : _views.names())
    if (goes_with(_views, name, view))
      std::ranges::copy(_port.holding(name), std::back_inserter(held));
  if (!held.empty())
    fail("view close {} would lose what its nodes hold, so the view stays; view close "
         "force closes it anyway:\n{}",
         view,
         joined(held, "\n"));
  const std::vector<std::string> changed = _views.unkept(view);
  if (changed.empty())
    return warn(view);
  std::string named;
  for (const std::string &file :
       std::span(changed).first(std::min(changed.size(), named_most)))
    named.append(named.empty() ? "" : ", ").append(file);
  if (changed.size() > named_most)
    named += std::format(" and {} more", changed.size() - named_most);
  fail("view close {} would lose what no view save kept: "
       "{}; view save keeps it, view close force puts "
       "the files back as last saved, which undo takes "
       "back",
       view,
       named);
}

// Any view running, shown or not, warns once before it closes, with the same words
// whichever it is, as a slip on a key or a tab's mark would end it (A02): the same line
// again, with nothing saved, closed or changed since, closes it, as the window's close
// button ends a run. A script or a replay, which cannot ask again, closes it at once.
void Edits::warn(std::string_view view) {
  const std::size_t kept = _port.session().size();
  if (!_port.asks_again() || (_warned == view && _warned_at == kept)) {
    _warned.clear();
    return;
  }
  _warned = view;
  _warned_at = kept;
  fail("{} is running, and view close {} ends it: the same line again closes it, as "
       "view close force {} does at once",
       view,
       view,
       view);
}

} // namespace VP
