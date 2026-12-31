#include "runtime/Edits.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <string>
#include <string_view>
#include <vector>

// runtime/Edits.cpp: the primitive edits, the manifest's own words. Each edit runs on a
// copy of a world, as Edits::command runs it on a copy of the view, and its row shows
// what it changed. Its words keep to the count its usage gives, as the command port
// counts them before an edit runs; an empty word stands for one left out.

namespace VP::bench {

namespace domain {
// A node's or a connection's name as a line gives it: the worlds' own, one no world
// holds, and what no name may be.
struct NodeName {};
// A word=value a node takes, or refuses.
struct NodeWord {};
// A port, node.port, or a hosted view's window, view:.
struct Port {};
struct ParamKey {};
struct ParamValue {};
// A node word's key and value, as a manifest line gives them.
struct NodeKey {};
struct NodeValue {};
// A whole connect line's words, name, from and to, as the worlds' connections and ports
// meet them: a connection named again, a reader another takes, a window.
struct ConnectLine {};
// A session: one of the first hour's worlds, by its place, then lines a person types in
// it, which a restart carries as the lines that make the view they leave.
struct Session {};
} // namespace domain

template <> struct Gen<domain::Session> {
  using type = std::vector<std::string>;
  static constexpr std::array<std::string_view, 29> typed{
      "node add x",
      "node add a.x param=k=1",
      "node add ui.extra log=info",
      "node add show",
      "node remove keep a",
      "node remove keep b",
      "node remove keep ui.panel",
      "node move c a",
      "node move b ui",
      "node move x a",
      "node move a.x a",
      "node move ui.panel.text b",
      "node move ui.panel.text ui",
      "node move b ui.panel",
      "node set a param=k=2",
      "node set b param=",
      "node set a log=info",
      "param set a k 3",
      "param set show k 4",
      "param unset a k",
      "connect ab a.out c.in",
      "connect n x.out a.in",
      "connect seen beside: a.in",
      "disconnect ab",
      "disconnect window",
      "view add kid kids/kid/view.vlp",
      "view close game",
      "connect kids kid: show.picture",
      "connect rects ui.panel.rects x.in"};
  static std::vector<type> edges() {
    std::vector<type> sessions;
    for (std::size_t world = 0; world < worlds::first_hour().size(); ++world)
      sessions.push_back({std::to_string(world)});
    return sessions;
  }
  static type random(Random &random) {
    type session{std::to_string(random.below(worlds::first_hour().size()))};
    for (std::size_t count = random.below(9); count > 0; --count)
      session.emplace_back(typed[random.below(typed.size())]);
    return session;
  }
};

template <> struct Gen<domain::ConnectLine> {
  using type = std::vector<std::string>;
  static std::vector<type> edges() {
    return {{"new", "a.out", "b.in"},
            {"ab", "a.out", "b.in"},
            {"ab", "a.out", "c.in"},
            {"ab", "a.out", "a.in"},
            {"bc", "a.out", "c.in"},
            {"ab", "b.out", "c.in"},
            {"rects", "ui.panel.rects", "b.in"},
            {"rects", "ui.panel.rects", "b.rects"},
            {"window", "game:", "show.picture"},
            {"window", "game:", "show.other"},
            {"window", "game:", "zz.in"},
            {"x", "game:", "show.picture"},
            {"y", "beside:", "show.p"},
            {"z", "zz.out", "a.in"}};
  }
  static type random(Random &random) {
    return edges()[random.below(edges().size())];
  }
};

template <> struct Gen<domain::NodeName> {
  using type = std::string;
  static std::vector<std::string> edges() {
    return {"a",     "b",      "c",          "ui",   "ui.panel",  "ui.panel.text",
            "probe", "tool",   "tool.light", "show", "game",      "ab",
            "rects", "window", "zz",         "root", "contracts", "shared",
            "",      "a b",    "a..b",       ".a",   "a.",        "#",
            "1a"};
  }
  static std::string random(Random &random) {
    return edges()[random.below(edges().size())];
  }
};

template <> struct Gen<domain::NodeWord> {
  using type = std::string;
  static std::vector<std::string> edges() {
    return {"param=x=1",
            "",
            "param=x=",
            "param=x",
            "param=",
            "param=a.b=2",
            "param=x=1#c",
            "invocations=4",
            "invocations=0",
            "invocations=-1",
            "invocations=port",
            "invocations=4x",
            "invocations=99999999999",
            "vertex_count=3",
            "vertex_count=0",
            "instance_count=2",
            "instance_count=0",
            "instance_count=-1",
            "instance_count=n",
            "recipe=lamp",
            "recipe=lamp@3f2a",
            "recipe=lamp@",
            "recipe=Lamp@3F",
            "log=info",
            "log=loud",
            "operator=Op",
            "image=atlas=R8_UNORM",
            "image=atlas=",
            "image==R8",
            "file=x",
            "x",
            "=",
            "invocations=",
            "log="};
  }
  static std::string random(Random &random) {
    return edges()[random.below(edges().size())];
  }
};

template <> struct Gen<domain::Port> {
  using type = std::string;
  static std::vector<std::string> edges() {
    return {"a.out",
            "b.in",
            "c.in",
            "game:",
            "show.picture",
            "zz.in",
            "ui.panel.rects",
            "a",
            "a.",
            ".in",
            "",
            "x:y",
            "a.b.c",
            "tool.light.out",
            "b.out",
            "a.in"};
  }
  static std::string random(Random &random) {
    return edges()[random.below(edges().size())];
  }
};

template <> struct Gen<domain::ParamKey> {
  using type = std::string;
  static std::vector<std::string> edges() {
    return {"x", "rows", "", "a.b", "a b", "#", "tint", "light.tint"};
  }
  static std::string random(Random &random) {
    return edges()[random.below(edges().size())];
  }
};

template <> struct Gen<domain::ParamValue> {
  using type = std::string;
  static std::vector<std::string> edges() {
    return {"1", "", "1,2,3", "#", "a\nb", "a b", "x=y"};
  }
  static std::string random(Random &random) {
    return edges()[random.below(edges().size())];
  }
};

template <> struct Gen<domain::NodeKey> {
  using type = std::string;
  static std::vector<std::string> edges() {
    return {"param",
            "image",
            "recipe",
            "operator",
            "invocations",
            "vertex_count",
            "instance_count",
            "log",
            "file",
            "",
            "x",
            "Param"};
  }
  static std::string random(Random &random) {
    return edges()[random.below(edges().size())];
  }
};

template <> struct Gen<domain::NodeValue> {
  using type = std::string;
  static std::vector<std::string> edges() {
    return {"1",
            "",
            "x=1",
            "x",
            "lamp",
            "lamp@3f2a",
            "info",
            "atlas=R8_UNORM",
            "0",
            "port",
            "#x",
            "a\nb",
            "99999999999",
            "4x",
            "=",
            "x="};
  }
  static std::string random(Random &random) {
    return edges()[random.below(edges().size())];
  }
};

namespace {

using Edit = void (*)(View &, Arguments, const Around &);

// The views hosted beside the view, as Edits::command gives an edit.
std::vector<std::string> beside() {
  return {"beside"};
}

std::vector<std::string_view> words_of(std::initializer_list<std::string_view> given,
                                       std::size_t least) {
  std::vector<std::string_view> words;
  for (const std::string_view word : given)
    if (words.size() < least || !word.empty())
      words.push_back(word);
  return words;
}

// The edit on a copy of the view: what it changed.
std::string
edited(Edit edit, const View &view, const std::vector<std::string_view> &words) {
  View copy = view;
  const std::vector<std::string> others = beside();
  edit(copy, words, {.where = "case:1", .beside = others});
  return worlds::changes(view, copy);
}

// Refused, it leaves the view as it was, as Edits' comment says of every edit (A02).
bool whole_or_none(Edit edit,
                   const View &view,
                   const std::vector<std::string_view> &words) {
  View copy = view;
  const std::vector<std::string> others = beside();
  try {
    edit(copy, words, {.where = "case:1", .beside = others});
    return true;
  } catch (const std::runtime_error &) {
    return worlds::whole(copy) == worlds::whole(view);
  }
}

constexpr std::string_view as_it_was = "refused, it leaves the view as it was";

// The lines Edits::lines gives, joined, or none and why.
std::string lines_shown(const View &from, const View &to) {
  const std::vector<std::string> others = beside();
  try {
    return std::format("[{}]", joined(Edits::lines(from, to, others, nullptr), "; "));
  } catch (const std::runtime_error &failure) {
    return std::format("none: {}", failure.what());
  }
}

// A line as the command port runs it: the edit whose usage begins with its first words,
// given the words after them.
void replay(View &view, std::string_view line, const std::vector<std::string> &others) {
  const std::vector<std::string_view> words = words_in(line);
  for (const auto &edit : edits) {
    std::vector<std::string_view> fixed;
    for (const std::string_view word : words_in(edit.usage))
      if (word.starts_with('<') || word.starts_with('['))
        break;
      else
        fixed.push_back(word);
    if (words.size() >= fixed.size() &&
        std::ranges::equal(fixed, std::span(words).first(fixed.size()))) {
      edit.change(view,
                  std::span(words).subspan(fixed.size()),
                  {.where = "case:1", .beside = others});
      return;
    }
  }
  throw std::runtime_error(std::format("no edit runs {}", line));
}

// The view as lines make it: its own name, where each edit came from, and what a folder
// holds, apart.
View bare(View view) {
  view.name.clear();
  for (Node &node : view.nodes) {
    node.where.clear();
    node.files.clear();
  }
  for (Child &child : view.children)
    child.where.clear();
  return view;
}

// Whether each node inside another has it in the view, or is inside a recipe one uses, as
// the command port asks of every line's view.
bool stands(const View &view) {
  return std::ranges::all_of(view.nodes, [&](const Node &node) {
    const std::size_t dot = node.name.rfind('.');
    View copy = view;
    return dot == std::string::npos || has_node(copy, node.name.substr(0, dot));
  });
}

// Whether Edits::lines gives lines from one view to the other that, replayed a line at a
// time as the command port splits them, make it, each leaving a view that stands where
// the two do.
bool make_it(const View &from, const View &to) {
  const std::vector<std::string> others = beside();
  std::vector<std::string> made;
  try {
    made = Edits::lines(from, to, others, nullptr);
  } catch (const std::runtime_error &) {
    return false;
  }
  View replayed = from;
  const bool both = stands(from) && stands(to);
  for (const std::string &line : made) {
    replay(replayed, line, others);
    if (both && !stands(replayed))
      return false;
  }
  return worlds::whole(bare(replayed)) == worlds::whole(bare(to));
}

} // namespace

void cases(Bench &bench) {
  // Each edit, at the words its usage takes: node add <node> [<word=value>], node remove
  // <node>, node move <node> <node>, node set <node> <word=value>, connect <name> <port>
  // <port>, disconnect <name>, param set <node> <key> <value>, param unset <node> <key>,
  // view add <name> <file>, view close <name>.
  const auto one_word = [&](const std::string &id, Edit edit) {
    bench.sweep(
        id,
        [edit](const View &view, std::string_view name) {
          return edited(edit, view, {name});
        },
        domain::Type{},
        domain::NodeName{});
    bench.holds(
        id,
        std::string(as_it_was),
        [edit](const View &view, std::string_view name) {
          return whole_or_none(edit, view, {name});
        },
        domain::Type{},
        domain::NodeName{});
  };
  one_word("Edits.cpp/node_remove", node_remove);
  one_word("Edits.cpp/disconnect", disconnect);
  one_word("Edits.cpp/view_close", view_close);

  const auto with_word = [&](const std::string &id, Edit edit, std::size_t least) {
    bench.sweep(
        id,
        [edit, least](const View &view, std::string_view name, std::string_view word) {
          return edited(edit, view, words_of({name, word}, least));
        },
        domain::Type{},
        domain::NodeName{},
        domain::NodeWord{});
    bench.holds(
        id,
        std::string(as_it_was),
        [edit, least](const View &view, std::string_view name, std::string_view word) {
          return whole_or_none(edit, view, words_of({name, word}, least));
        },
        domain::Type{},
        domain::NodeName{},
        domain::NodeWord{});
  };
  with_word("Edits.cpp/node_add", node_add, 1);
  with_word("Edits.cpp/node_set", node_set, 2);

  bench.sweep(
      "Edits.cpp/node_move",
      [](const View &view, std::string_view name, std::string_view before) {
        return edited(node_move, view, {name, before});
      },
      domain::Type{},
      domain::NodeName{},
      domain::NodeName{});
  bench.holds(
      "Edits.cpp/node_move",
      std::string(as_it_was),
      [](const View &view, std::string_view name, std::string_view before) {
        return whole_or_none(node_move, view, {name, before});
      },
      domain::Type{},
      domain::NodeName{},
      domain::NodeName{});

  bench.sweep(
      "Edits.cpp/connect_ports",
      [](const View &view,
         std::string_view name,
         std::string_view from,
         std::string_view to) { return edited(connect_ports, view, {name, from, to}); },
      domain::Type{},
      domain::NodeName{},
      domain::Port{},
      domain::Port{});
  bench.holds(
      "Edits.cpp/connect_ports",
      std::string(as_it_was),
      [](const View &view, const std::vector<std::string> &line) {
        return whole_or_none(connect_ports, view, {line[0], line[1], line[2]});
      },
      domain::Type{},
      domain::ConnectLine{});

  // A connection named again from its own port takes the readers given beside its own;
  // these lines name the chain's ab, from a.out, with readers it may and may not take.
  bench.check("Edits.cpp/connect_ports again", [](Rows &rows) {
    const View chain = worlds::first_hour()[2];
    const std::vector<std::string> others = beside();
    for (const std::string_view reader : {"b.in", "a.in", "c.in", "game:", "zz.in"}) {
      View copy = chain;
      std::string said;
      try {
        connect_ports(copy,
                      std::vector<std::string_view>{"ab", "a.out", reader},
                      {.where = "case:1", .beside = others});
        said = worlds::changes(chain, copy);
      } catch (const std::runtime_error &refused) {
        said = std::format("throws {}; the view after: {}",
                           escaped(refused.what()),
                           worlds::changes(chain, copy));
      }
      rows.row(std::format("chain, connect ab a.out {} -> {}", reader, said));
    }
  });

  // A draw's vertex_count is taken up to 16777216 an instance and refused past it, by the
  // word and the bound: Vulkan bounds no draw, and a slip of a key asked for billions,
  // one frame of which held every line after it.
  bench.check("Edits.cpp/node_add, a vertex count's bound", [](Rows &rows) {
    const View chain = worlds::first_hour()[2];
    const std::vector<std::string> others = beside();
    for (const std::string_view word :
         {"vertex_count=16777216", "vertex_count=16777217", "vertex_count=3000000000"}) {
      View copy = chain;
      std::string said;
      try {
        node_add(copy,
                 std::vector<std::string_view>{"draws", word},
                 {.where = "case:1", .beside = others});
        said = worlds::changes(chain, copy);
      } catch (const std::runtime_error &refused) {
        said = std::format("throws {}", escaped(refused.what()));
      }
      rows.row(std::format("chain, node add draws {} -> {}", word, said));
    }
  });

  // Readers of the frame before, on the chain a, b, c, and on it with c's out read by a
  // the frame before: one that closes a loop, a plain reader in its place, one that also
  // reads its writer this frame, directly and through b, itself, the word misplaced and
  // given twice, and a plain line closing a loop through one of the frame before.
  bench.check("Edits.cpp/connect_ports, a reader of the frame before", [](Rows &rows) {
    const View chain = worlds::first_hour()[2];
    View looped = chain;
    looped.connections.push_back(worlds::connection("fb", "c.out", {"before a.back"}));
    const std::vector<std::pair<const View *, std::vector<std::string_view>>> lines{
        {&chain, {"fb", "c.out", "before", "a.back"}},
        {&chain, {"fb", "c.out", "a.back"}},
        {&chain, {"fb", "a.more", "before", "b.x"}},
        {&chain, {"fb", "a.more", "before", "c.x"}},
        {&chain, {"fb", "a.more", "before", "a.x"}},
        {&chain, {"fb", "c.out", "before"}},
        {&chain, {"fb", "c.out", "before", "before", "a.back"}},
        {&chain, {"fb", "c.out", "before", "a.back", "before", "a.back"}},
        {&chain, {"fb", "c.out", "a.back", "before", "a.back"}},
        {&looped, {"ca", "c.more", "a.y"}},
        {&looped, {"ca", "c.more", "before", "a.y"}}};
    for (const auto &[view, line] : lines) {
      View copy = *view;
      std::string said;
      try {
        connect_ports(copy, line, {.where = "case:1"});
        said = worlds::changes(*view, copy);
      } catch (const std::runtime_error &refused) {
        said = std::format("throws {}", escaped(refused.what()));
      }
      rows.row(std::format("{}, connect {} -> {}",
                           view == &chain ? "chain" : "chain, a reads c before",
                           joined(line, " "),
                           said));
    }
  });

  bench.sweep(
      "Edits.cpp/param_set",
      [](const View &view,
         std::string_view node,
         std::string_view key,
         std::string_view value) { return edited(param_set, view, {node, key, value}); },
      domain::Type{},
      domain::NodeName{},
      domain::ParamKey{},
      domain::ParamValue{});
  bench.holds(
      "Edits.cpp/param_set",
      std::string(as_it_was),
      [](const View &view,
         std::string_view node,
         std::string_view key,
         std::string_view value) {
        return whole_or_none(param_set, view, {node, key, value});
      },
      domain::Type{},
      domain::NodeName{},
      domain::ParamKey{},
      domain::ParamValue{});

  // A node of the view inside one that uses a recipe, as a desk inside the desks part,
  // keeps the params of what its own recipe holds: the nearest node above a name says
  // whether a recipe holds it.
  bench.check("Edits.cpp/param_set inside a recipe's user", [](Rows &rows) {
    View desks{.name = "desks",
               .nodes = {worlds::node("d"), worlds::node("d.c"), worlds::node("d.c.k")}};
    desks.nodes[0].recipe = "desks";
    desks.nodes[2].recipe = "dock";
    for (const std::string_view node : {"d.c.k.split", "d.c.zz", "d.x"}) {
      View copy = desks;
      std::string said;
      try {
        param_set(copy,
                  std::vector<std::string_view>{node, "ratio", "0.5"},
                  {.where = "case:1"});
        said = worlds::changes(desks, copy);
      } catch (const std::runtime_error &refused) {
        said = std::format("throws {}", escaped(refused.what()));
      }
      rows.row(std::format("param set {} ratio 0.5 -> {}", node, said));
    }
  });

  bench.sweep(
      "Edits.cpp/param_unset",
      [](const View &view, std::string_view node, std::string_view key) {
        return edited(param_unset, view, {node, key});
      },
      domain::Type{},
      domain::NodeName{},
      domain::ParamKey{});
  bench.holds(
      "Edits.cpp/param_unset",
      std::string(as_it_was),
      [](const View &view, std::string_view node, std::string_view key) {
        return whole_or_none(param_unset, view, {node, key});
      },
      domain::Type{},
      domain::NodeName{},
      domain::ParamKey{});

  bench.sweep(
      "Edits.cpp/view_add",
      [](const View &view, std::string_view name) {
        return edited(view_add, view, {name, "/views/other/view.vlp"});
      },
      domain::Type{},
      domain::NodeName{});

  // The words and names every edit checks with.
  bench.sweep("Edits.cpp/whole_number", whole_number, domain::Word{});
  bench.sweep("Edits.cpp/is_recipe", is_recipe, domain::NodeWord{});
  bench.sweep("Edits.cpp/key_and_value", key_and_value, domain::NodeWord{});
  bench.sweep(
      "Edits.cpp/check_value", check_value, domain::ParamKey{}, domain::ParamValue{});
  bench.sweep("Edits.cpp/Edits::endpoint", Edits::endpoint, domain::Port{});
  bench.sweep(
      "Edits.cpp/Edits::word",
      [](std::string_view key, std::string_view value) {
        Node node{.name = "n"};
        Edits::word(node, key, value);
        Names names;
        return show(node, names);
      },
      domain::NodeKey{},
      domain::NodeValue{});
  // The way from one node to another in the order the connections give, step by step.
  bench.sweep(
      "Edits.cpp/way",
      [](const View &view, std::string_view first, std::string_view last) {
        std::vector<std::string> steps;
        for (const Step &step : way(view, first, last))
          steps.push_back(described(step));
        return steps.empty() ? std::string("none") : joined(steps);
      },
      domain::Type{},
      domain::NodeName{},
      domain::NodeName{});

  // A drop's copy names its recipe with an @ and the fingerprint of what it copied, in
  // lowercase hex: each end of both digit ranges, a character just past each, an
  // uppercase digit, and none.
  bench.check("Edits.cpp/is_recipe, a fingerprint's digits", [](Rows &rows) {
    for (const std::string_view text : {"lamp@0",
                                        "lamp@9",
                                        "lamp@a",
                                        "lamp@f",
                                        "lamp@/",
                                        "lamp@:",
                                        "lamp@`",
                                        "lamp@g",
                                        "lamp@A",
                                        "lamp@",
                                        "lamp@0123456789abcdef",
                                        "lamp"})
      rows.row(std::format("{} -> {}", text, is_recipe(text)));
  });
  // Words typed with blanks around an =, refused naming the word meant: a lone = with
  // its value after it, a value glued to the =, a lone = last, after a word=value, and
  // as the first word.
  bench.check("Edits.cpp/check_spaced", [](Rows &rows) {
    const std::vector<std::vector<std::string_view>> lines{{"vertex_count", "=", "6"},
                                                           {"vertex_count", "=6"},
                                                           {"vertex_count", "="},
                                                           {"a=1", "b", "=6"},
                                                           {"a=1", "b", "=", "6"},
                                                           {"a", "b"},
                                                           {"a=1", "=2"},
                                                           {"=", "6"}};
    for (const std::vector<std::string_view> &words : lines) {
      std::string said = "passes";
      try {
        check_spaced(words);
      } catch (...) {
        said = thrown();
      }
      rows.row(std::format("[{}] -> {}", joined(words, " "), said));
    }
  });
  // What a node set line answers: each word it named as the node holds it now, each key
  // once, all of a key given more than once (a node's params), and a key it holds no
  // longer as cleared.
  bench.check("Edits.cpp/named_words", [](Rows &rows) {
    View view;
    const std::vector<std::string> others = beside();
    node_add(view,
             std::vector<std::string_view>{
                 "a", "invocations=8", "param=x=1", "param=y=2", "log=info"},
             {.where = "case:1", .beside = others});
    for (const std::vector<std::string_view> &words :
         std::vector<std::vector<std::string_view>>{{"invocations=4"},
                                                    {"param=x=3"},
                                                    {"log=warn", "log=info"},
                                                    {"vertex_count=3"},
                                                    {"param=z=1", "invocations=1"}})
      rows.row(
          std::format("[{}] -> {}", joined(words, " "), named_words(view, "a", words)));
  });
  // A node remove never takes the last of the nodes reading the terminal, by its view and
  // its node, or a node inside the one removed; while another reads it, any may go.
  bench.check("Edits.cpp/keep_terminal", [](Rows &rows) {
    const std::vector<std::vector<std::string_view>> readers{
        {}, {":term"}, {":ui.term"}, {":term", "tri:shell"}, {"tri:term"}};
    const std::vector<std::pair<std::string_view, std::string_view>> removed{
        {"", "term"}, {"", "ui"}, {"", "other"}, {"tri", "term"}, {"tri", "shell"}};
    const std::vector<std::string> said = rows.quiet([&] {
      std::vector<std::string> lines;
      Log log{Level::error, "bench"};
      SandboxFiles files;
      NoProcesses processes;
      for (const std::vector<std::string_view> &reading : readers) {
        Commands port{log, files, processes};
        for (const std::string_view reader : reading)
          port.reads_terminal(reader.substr(0, reader.find(':')),
                              reader.substr(reader.find(':') + 1));
        for (const auto &[view, node] : removed) {
          std::string answer = "passes";
          try {
            keep_terminal(port, view, node);
          } catch (...) {
            answer = thrown();
          }
          lines.push_back(std::format("readers [{}], {}:{} removed -> {}",
                                      joined(reading, " "),
                                      view,
                                      node,
                                      answer));
        }
      }
      return lines;
    });
    for (const std::string &line : said)
      rows.row(line);
  });
  // Whether a node set gives a node other code, which the last terminal's reader keeps;
  // a set the edit refuses, as of a word the node lacks, says why.
  bench.check("Edits.cpp/other_code", [](Rows &rows) {
    const View view = worlds::first_hour()[4];
    for (const std::vector<std::string_view> &line :
         std::vector<std::vector<std::string_view>>{{"tool", "recipe=torch"},
                                                    {"tool", "recipe=lamp"},
                                                    {"tool", "recipe="},
                                                    {"tool", "param=a=1", "log=info"},
                                                    {"probe", "operator=Probe"},
                                                    {"probe", "vertex_count=3"}}) {
      std::string said;
      try {
        View edited = view;
        node_set(edited, line, {});
        said = std::format("{}", other_code(view, edited, line.front()));
      } catch (...) {
        said = thrown();
      }
      rows.row(std::format("{} -> {}", joined(line, " "), said));
    }
    rows.row(std::format("no node of that name -> {}", other_code(view, view, "zz")));
  });
  // A connect word with no dot names no port: refused, suggesting a port of that node the
  // running view lists, one it writes for the first word, else one it reads, the first
  // the list gives of those, never a value; and a hosted view's window by its name.
  bench.check("Edits.cpp/check_ends", [](Rows &rows) {
    const std::vector<NodePort> ports{
        {.node = "a", .name = "in", .kind = "buffer", .writes = false},
        {.node = "a", .name = "out", .kind = "buffer", .writes = true},
        {.node = "a", .name = "k", .kind = "value", .writes = true},
        {.node = "b", .name = "out", .kind = "image", .writes = true},
        {.node = "b", .name = "in", .kind = "buffer", .writes = false},
        {.node = "c", .name = "k", .kind = "value", .writes = false},
        {.node = "d", .name = "out1", .kind = "buffer", .writes = true},
        {.node = "d", .name = "out2", .kind = "buffer", .writes = true},
        {.node = "d", .name = "in1", .kind = "buffer", .writes = false},
        {.node = "d", .name = "in2", .kind = "buffer", .writes = false}};
    const std::vector<std::string> hosted{"game", "a"};
    for (const std::vector<std::string_view> &line :
         std::vector<std::vector<std::string_view>>{{"n", "a", "b.in"},
                                                    {"n", "b.out", "a"},
                                                    {"n", "b", "a.in"},
                                                    {"n", "a.out", "b"},
                                                    {"n", "c", "a.in"},
                                                    {"n", "d", "a.in"},
                                                    {"n", "a.out", "d"},
                                                    {"n", "game", "a.in"},
                                                    {"n", "game:", "a.in"},
                                                    {"n", "a.out", "b.in", "zz"},
                                                    {"n", "a.out", "b.in"}}) {
      std::string said = "passes";
      try {
        check_ends(line, ports, hosted);
      } catch (...) {
        said = thrown();
      }
      rows.row(std::format("[{}] -> {}", joined(line, " "), said));
    }
  });

  // A connect's first word that names a port of a node holding code, of which the running
  // view lists no port yet, as one dropped a moment ago: a port by its shape. Taken as a
  // connection's name it made that node's reader the writer. Not so a node the view lists
  // ports of, a group with no code, one whose folder holds files that are no code, as the
  // ide's, by whose name a desk names its connections, a node that is not there, or a
  // word with no dot.
  bench.check("Edits.cpp/of_node_not_built", [](Rows &rows) {
    const View view{.name = "p",
                    .nodes = {Node{.name = "built", .files = {"Built.comp"}},
                              Node{.name = "fresh", .files = {"Fresh.cpp"}},
                              Node{.name = "group"},
                              Node{.name = "ide", .files = {"docks.log", "keymap.ini"}},
                              Node{.name = "group.inner", .files = {"Inner.comp"}}}};
    const std::vector<NodePort> ports{
        {.node = "built", .name = "out", .kind = "buffer", .writes = true}};
    for (const std::string_view word : {"fresh.out",
                                        "group.inner.out",
                                        "built.out",
                                        "built.other",
                                        "group.wire",
                                        "ide.whole",
                                        "gone.out",
                                        "fresh",
                                        "name"})
      rows.row(std::format("{} -> {}", word, of_node_not_built(view, ports, word)));
  });

  // The lines a restart carries an app's view by, from its manifest to it as it is: from
  // each world to each, and from a world to what a session's lines make of it, there
  // are lines, and replayed a line at a time as the command port splits them, they make
  // the second (V03, V08).
  bench.sweep("Edits.cpp/Edits::lines", lines_shown, domain::Type{}, domain::Type{});
  bench.holds("Edits.cpp/Edits::lines",
              "some lines, which replayed on the first make the second",
              make_it,
              domain::Type{},
              domain::Type{});
  bench.holds(
      "Edits.cpp/Edits::lines",
      "from a world to what a session's lines make of it, some lines, which make it",
      [](const std::vector<std::string> &session) {
        const std::vector<std::string> others = beside();
        const View from = worlds::first_hour().at(std::stoul(session.front()));
        View to = from;
        for (const std::string &line : std::span(session).subspan(1)) {
          View tried = to;
          try {
            replay(tried, line, others);
            to = std::move(tried);
          } catch (const std::runtime_error &) {
            // Refused, as the command port refuses it: the view stays.
          }
        }
        return make_it(from, to);
      },
      domain::Session{});

  // By hand, as each row names it: the ide's case, its file presenting nothing and the
  // run presenting a view beside it; nodes moved with the nodes inside them; values a
  // line cannot carry as they are, and params a key each or as one node set; views
  // hosted, one from a folder a blank is in (F-401); a connection named as its port,
  // which a restart connects by its name; readers of the frame before; a connection that
  // gained readers, named by those alone, a line each, which over the file as it is
  // since, a reader's node renamed there, costs only the end that stands no more (bug
  // 42); and lines in an order of their own (F-417): a node inside another listed before
  // it, both new, a view named as a node that went, and a recipe exchanged for one with
  // no node its params set, or for the view's own nodes under a connection that stays.
  bench.check("Edits.cpp/Edits::lines by hand", [](Rows &rows) {
    using worlds::connection;
    using worlds::node;
    const View shows{.name = "ide", .nodes = {node("screen"), node("pane")}};
    View presenting = shows;
    presenting.connections = {
        connection("present", "beside:", {"screen.picture", "pane.picture"})};
    const View nested = worlds::first_hour()[3];
    View moved = nested;
    std::rotate(moved.nodes.begin(), moved.nodes.end() - 1, moved.nodes.end());
    View inside{.name = "inside", .nodes = {node("a"), node("a.b"), node("a.c")}};
    View swapped = inside;
    std::swap(swapped.nodes[1], swapped.nodes[2]);
    View blank = shows;
    blank.nodes[0].params = {{"title", "a b"}};
    View named = blank;
    named.nodes[0].params[0].value = "\"a b\"";
    View grown = shows;
    grown.nodes.push_back(node("photo"));
    grown.nodes.back().params = {{"k", "1"}, {"file", "my photo.png"}, {"m", "2"}};
    const View chain = worlds::first_hour()[2];
    View again = chain;
    std::swap(again.connections[0], again.connections[1]);
    again.connections[1].to.push_back({"a", "in"});
    const View four{.name = "four",
                    .nodes = {node("x"), node("y"), node("a"), node("a.b")}};
    const View before{.name = "four",
                      .nodes = {node("a.b"), node("y"), node("a"), node("x")}};
    View more = blank;
    more.nodes[0].params.push_back({"k", "2"});
    View skipped = chain;
    skipped.nodes.erase(skipped.nodes.begin() + 1);
    skipped.connections = {connection("ab", "a.out", {"c.in"})};
    View kid = shows;
    kid.children = {{.name = "kid", .file = "kids/kid/view.vlp"}};
    kid.connections = {connection("seen", "kid:", {"screen.picture"})};
    View far = shows;
    far.children = {{.name = "kid", .file = "my kids, a=b/kid/view.vlp"}};
    View port = shows;
    port.connections = {connection("screen.out", "screen.out", {"pane.in"})};
    View keyed = shows;
    keyed.nodes[0].params = {{"x", "1"}, {"y", "2"}};
    View rekeyed = keyed;
    rekeyed.nodes[0].params[1].value = "3";
    View reordered = keyed;
    std::swap(reordered.nodes[0].params[0], reordered.nodes[0].params[1]);
    const View lamp = worlds::first_hour()[4];
    View lit = lamp;
    lit.nodes[1].params = {{"light.on", "yes"}};
    View looped = chain;
    looped.nodes.push_back(node("d"));
    looped.connections.push_back(
        connection("fb", "c.out", {"before a.back", "d.in", "before a.more"}));
    View typing{.name = "ide", .nodes = {node("keys"), node("menus"), node("term")}};
    typing.connections = {connection("typed", "keys.out", {"menus.in", "term.in"})};
    View one_more = typing;
    one_more.nodes.push_back(node("term2"));
    one_more.connections[0].to.push_back({.node = "term2", .port = "in"});
    View two_more = one_more;
    two_more.connections[0].to.push_back({.node = "menus", .port = "more"});
    View one_for_one = one_more;
    one_for_one.connections[0].to.erase(one_for_one.connections[0].to.begin() + 1);
    View back_more = looped;
    back_more.connections.back().to.push_back(
        {.node = "d", .port = "back", .before = true});
    View early = shows;
    early.nodes.insert(early.nodes.begin(), node("a.b"));
    early.nodes.push_back(node("a"));
    View taken = shows;
    taken.nodes.pop_back();
    taken.children = {{.name = "pane", .file = "pane/view.vlp"}};
    View other = lamp;
    other.nodes[1].recipe = "torch";
    other.nodes[1].params = {{"on", "yes"}};
    View lit_by = lamp;
    lit_by.nodes[1].params.clear();
    lit_by.connections = {connection("glow", "tool.light.out", {"probe.in"})};
    View own = lit_by;
    own.nodes[1].recipe = "lamp@3f";
    own.nodes.push_back(node("tool.light"));
    // The file since: its node menus is named bar.
    View renamed = typing;
    renamed.nodes[1].name = "bar";
    renamed.connections[0].to[0].node = "bar";
    for (const auto &[what, from, to] :
         std::vector<std::tuple<std::string_view, View, View>>{
             {"presenting beside", shows, presenting},
             {"presenting no more", presenting, shows},
             {"b moved before ui", nested, moved},
             {"a.c moved before a.b", inside, swapped},
             {"a value with a blank", shows, blank},
             {"a value with a blank kept, a param more", blank, more},
             {"a value in quotes of its own", shows, named},
             {"a node new, a value with a blank between two", shows, grown},
             {"ab after bc, a reader more", chain, again},
             {"b gone, a reads into c", chain, skipped},
             {"a view hosted, its window taken", shows, kid},
             {"a view hosted from a folder with a blank", shows, far},
             {"a connection named as its port", shows, port},
             {"a.b before its own a, y between", four, before},
             {"y set again, x as it was", keyed, rekeyed},
             {"y before x", keyed, reordered},
             {"light.tint gone and light.on set, in the lamp tool uses", lamp, lit},
             {"readers of the frame before, d plain between", chain, looped},
             {"a reader gained", typing, one_more},
             {"two readers gained", typing, two_more},
             {"a reader gained and one gone", typing, one_for_one},
             {"a reader of the frame before gained", looped, back_more},
             {"a.b before its own a, both new", shows, early},
             {"a view hosted, named as a node that went", shows, taken},
             {"another recipe, light.tint gone", lamp, other},
             {"the lamp's light a node of the view, b still reading it", lit_by, own},
             {"and in the lamp again", own, lit_by}})
      rows.row(std::format("{} -> {}", what, lines_shown(from, to)));
    // The lines from a file to the view that ran from it, replayed over the file as it
    // is since, a refused line passed over alone, as a manifest read again replays them.
    const auto over = [](const View &file, const View &ran, View since) {
      const std::vector<std::string> others = beside();
      std::size_t refused = 0;
      for (const std::string &line : Edits::lines(file, ran, others, nullptr))
        try {
          replay(since, line, others);
        } catch (const std::runtime_error &) {
          ++refused;
        }
      std::string made;
      for (const Connection &connection : since.connections) {
        made.append(made.empty() ? "" : "; ")
            .append(connection.name)
            .append(" ")
            .append(connection.from.text());
        for (const Endpoint &end : connection.to)
          made.append(" ").append(end.reader_text());
      }
      return std::format("[{}], {} refused", made, refused);
    };
    rows.row(std::format("a reader gained, over a file that renamed another reader -> {}",
                         over(typing, one_more, renamed)));
    rows.row(std::format("two readers gained, one at a node the file renamed -> {}",
                         over(typing, two_more, renamed)));
    rows.row(
        std::format("a view hosted from a folder with a blank, its line replayed -> {}",
                    make_it(shows, far) ? "the view" : "another view"));
  });
}

} // namespace VP::bench
