#pragma once

#include "contracts/Item.h"
#include "contracts/Palette.h"
#include "runtime/Operator.h"
#include "shared/Costs.h"
#include "shared/Paths.h"
#include "Boxes.h"
#include "Steps.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Graph.cpp includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: what the heat param names, what
// each box costs and why a node in it is left out, or what a table's rows of its files
// sum to, the fill that gives it, the border its state gives it, the tip that tells
// both, and the buttons that turn the heat on and off.
namespace {

// "For our God is a consuming fire." Hebrews 12:29

// What the boxes show the cost of, as the heat param names it: the GPU's or the CPU's,
// against the costliest box beside it, or against a budget in milliseconds; or which step
// of the frame they run in, from the first to the last; or a column of the table the
// table param names, a number a file, as its lines or those no test runs, against the
// most of the boxes or a budget alike.
struct Heat {
  enum class On : std::uint8_t { none, gpu, cpu, steps, table };
  On on = On::none;
  float budget = 0.0f; // none: the costliest box beside it

  bool operator==(const Heat &) const = default;
};
// By Heat::On past none, as the param and the buttons name them.
constexpr auto heat_names = std::to_array<std::string_view>({"gpu", "cpu", "steps"});
// The theme's ramp, from what costs least to what costs most.
constexpr std::array ramp{VP_VIEW::role("cold"),
                          VP_VIEW::role("cool"),
                          VP_VIEW::role("mild"),
                          VP_VIEW::role("warm"),
                          VP_VIEW::role("hot")};

// gpu, cpu or steps, or with a table any other word, a column of it; each but steps alone
// or with a budget after a colon, as gpu:2.5; anything else is a mistake, named (A02).
Heat heat_of(std::string_view text, bool tabled) {
  const std::size_t colon = text.find(':');
  const std::string_view word = text.substr(0, colon);
  Heat heat;
  for (std::size_t on = 0; on < heat_names.size(); ++on)
    if (word == heat_names[on])
      heat.on = static_cast<Heat::On>(on + 1);
  if (heat.on == Heat::On::none && tabled && !word.empty())
    heat.on = Heat::On::table;
  bool fits = heat.on != Heat::On::none;
  if (colon != std::string_view::npos) {
    heat.budget = VP::number_in<float>(text.substr(colon + 1)).value_or(0.0f);
    fits = fits && heat.budget > 0.0f && heat.on != Heat::On::steps;
  }
  if (!fits)
    throw std::runtime_error(
        std::format("param heat = {}: the heat is gpu or cpu, against the costliest box "
                    "beside each, or either with a budget in milliseconds after a colon, "
                    "as gpu:2.5; or steps, which step of the frame each runs in; with a "
                    "table param, a column of the table too, by its name or its number",
                    text));
  return heat;
}

// A box weighs what the nodes it holds cost: of a view's box every node of the view and
// of the views it hosts, and of a folder's every node whose files it holds. Nothing times
// a file on its own, so a file's box costs nothing: the heat ends at a node, as the costs
// are measured. A table's numbers are of files, so there a file's box weighs its own
// rows, a node's those of the files it lists, and a folder's those of every file in it.

// Of the steps the first's is 0, so the ramp runs from the first to the last.
float shown(const Weight &weight, Heat heat) {
  return heat.on == Heat::On::gpu     ? weight.gpu
         : heat.on == Heat::On::cpu   ? weight.cpu
         : heat.on != Heat::On::steps ? weight.listed
                                      : static_cast<float>(std::max(weight.step, 1u) - 1);
}

// The steps a box's passes run in, as its name's band shows them: one alone, or of a box
// holding several, the first and the last.
std::string steps_text(const Weight &weight) {
  return weight.step == weight.last_step
             ? std::format("{}", weight.step)
             : std::format("{}-{}", weight.step, weight.last_step);
}

// A row's cell, tabs between them, the path's 0; empty past the last.
std::string_view cell_in(std::string_view row, std::size_t at) {
  for (; at > 0 && !row.empty(); --at) {
    const std::size_t tab = row.find('\t');
    row = tab == std::string_view::npos ? std::string_view() : row.substr(tab + 1);
  }
  return VP::trim(row.substr(0, row.find('\t')));
}

// What the boxes show the cost of, as the heat param names it; what each costs this
// frame, and the most of the boxes, which the ramp's hot end stands for; and where each
// node of the views vulpen runs counts, found again only as the boxes, the view shown or
// a view's costs change, so a frame allocates nothing for it. A box costs what it holds:
// a node's box its node and those inside it, a view's every node of it and of the views
// it hosts, a folder's every node of every view whose files it holds. So the boxes
// filled lead, a level at a time, from the repository's top down to the node that costs.
// A table's column fills them alike: the table is read again only as it or the boxes
// change, and it leads down to the file a number is of.
class Heating {
public:
  // As the params say: heat; table, a file of rows, a path and its numbers with tabs
  // between, rows from a # left out, by its path from the top of the repository shown,
  // a folder's or the one the view shown is in, so one path holds at every level, and
  // outside a repository from the view's folder; and table_root, the folder under that
  // top its rows' paths count from, as a tool that names its files from src writes them.
  void bind(VP::Bind &node) {
    const std::string before = std::exchange(
        table, std::string(VP::unquoted(node.param<std::string>("table", ""))));
    root = VP::unquoted(node.param<std::string>("table_root", ""));
    const std::string named = node.sets("heat") ? node.param<std::string>("heat") : "";
    heat = node.sets("heat") ? heat_of(named, !table.empty()) : Heat{};
    column = heat.on == Heat::On::table ? named.substr(0, named.find(':')) : "";
    // A column by its number is known before the table is read, so its button, written
    // as the node binds, sends the next at once; the count of them stays as last read
    // while the table is the same.
    cell = VP::number_in<std::size_t>(column).value_or(0);
    if (table != before)
      cells = 0;
    title.clear();
    _said.clear();
    _stale = true;
  }

  // The boxes changed, or the view they show.
  void stale() {
    _stale = true;
  }

  // What each box holds costs, and why a node it holds is left out, shown or not, as a
  // box's border shows that. The names of a folder's boxes are their paths from the
  // folder holding top, the repository's; with no folder, the boxes are a view's.
  void weigh(VP::Cook &frame,
             const Boxes &boxes,
             std::string_view view,
             std::string_view folder,
             std::string_view top) {
    weights.assign(boxes.boxes.size(), {});
    most = 0.0f;
    if (heat.on == Heat::On::table)
      list(frame, boxes, view, top);
    walk(frame);
    const auto same = [](const Walked &walked, std::span<const VP::Cost> from) {
      return walked.costs.data() == from.data() && walked.costs.size() == from.size();
    };
    if (_stale || !std::ranges::equal(_walked, _from, same)) {
      _counted.clear();
      _from.clear();
      for (const Walked &walked : _walked)
        _from.push_back(walked.costs);
      if (top.empty())
        count_view(boxes, view);
      else
        count_folders(frame, boxes, top);
      follow_steps(frame, top.empty() ? view_walked(view) : view_over(frame, folder));
      _stale = false;
    }
    count_steps();
    for (const Counted &counted : _counted) {
      Weight &weight = weights[counted.box];
      add(weight, _walked[counted.view].costs[counted.cost]);
      const std::uint32_t step = counted.view == _stepped ? steps.of(counted.cost) : 0;
      if (step == 0)
        continue;
      weight.step = weight.step == 0 ? step : std::min(weight.step, step);
      weight.last_step = std::max(weight.last_step, step);
    }
    for (const Weight &weight : weights)
      most = std::max(most, shown(weight, heat));
  }

  // What the table holds of the files a box shows: how many of them it has a row of,
  // each column's sum and how many rows hold a number there, and of the first few files
  // each one's name and cells, so a tip tells which file a number is of.
  struct Listed {
    struct Column {
      float sum = 0.0f;
      std::uint32_t rows = 0;
    };
    std::uint32_t files = 0;
    bool asked = false;          // a box of the level, which the table was read for
    std::vector<Column> columns; // the first after the path first
    std::vector<std::pair<std::string, std::vector<std::optional<float>>>> split;
  };
  // The files a tip tells each on its own at most; a box of more tells their sums.
  static constexpr std::size_t split_room = 4;

  // What the table holds of a box's files; none while the heat is no column of it, or
  // it has no row of them.
  const Listed *listed(std::size_t box) const {
    return heat.on == Heat::On::table && box < _listed.size() && _listed[box].files != 0
               ? &_listed[box]
               : nullptr;
  }

  // Whether a box's tip tells of the table: while the heat is a column of it, read, and
  // the box is one of the level's, as a box left unfilled says it has no row of it.
  bool asks(std::size_t box) const {
    return heat.on == Heat::On::table && box < _listed.size() && _listed[box].asked;
  }

  Heat heat;
  std::string column; // of the table, by its name or its number, while the heat is one
  std::string title;  // as its button calls it: its name in the table, else its number
  std::vector<std::string> titles; // every column's, the first after the path first
  std::size_t cell = 0;   // the column shown, the first after the path 1; 0 for none
  std::size_t cells = 0;  // how many the table holds, as last read
  // How often it was read, or the steps counted anew, so what shows either follows.
  std::uint32_t read = 0;
  std::string table;  // as its param names it; empty for none
  std::string root;   // as table_root names it
  std::vector<Weight> weights; // by box
  float most = 0.0f;
  // Of the view shown, or of the one running whose folder holds the folder shown, whose
  // boxes tell theirs.
  Steps steps;

  // What the steps' button lit says after its name, so a press shows something at every
  // level: how many steps there are, or why no box has one.
  std::string counted() const {
    return _counting.known == Known::steps
               ? std::format(": {}", _counting.last)
               : std::string(unknown[static_cast<std::size_t>(_counting.known)]);
  }

private:
  // Whether the steps are known, and why not: the level is a folder in no view that runs;
  // its view has no pass; or none of its passes waits for another, or it rests, as no
  // panel shows it, and so counted none.
  enum class Known : std::uint8_t { unread, outside, no_passes, no_barriers, steps };
  static constexpr auto unknown = std::to_array<std::string_view>(
      {"", ": no running view", ": no passes", ": no barriers"});
  struct Counting {
    Known known = Known::unread;
    std::uint32_t last = 0;

    bool operator==(const Counting &) const = default;
  };
  // A view vulpen runs, by the name lines address it with, empty for the one it started
  // with; the view hosting it, among those walked; and what each of its nodes costs.
  struct Walked {
    std::string_view name;
    std::size_t host = no_box;
    std::span<const VP::Cost> costs;
  };
  // A cost, by its view among those walked and its place among the view's costs, and the
  // box it counts in.
  struct Counted {
    std::size_t view = 0;
    std::size_t cost = 0;
    std::size_t box = 0;
  };

  // Each box's rows of the table, counted again only as the boxes or the table's file
  // change. A table that cannot be read, or holds no such column, is said once in the
  // log (A02), and the boxes show none.
  void
  list(VP::Cook &frame, const Boxes &boxes, std::string_view view, std::string_view top) {
    try {
      if (_stale) {
        _listed.assign(boxes.boxes.size(), {});
        _file.reset();
        const VP::View *const shown = frame.view(view);
        const std::filesystem::path folder =
            shown ? shown->file.parent_path() : std::filesystem::path();
        _under = !top.empty() ? std::filesystem::path(top)
                              : repository_top(frame.files(), folder).value_or(folder);
        const std::filesystem::path whole = (_under / table).lexically_normal();
        const std::vector<std::string> beside =
            names_in(frame.files(), whole.parent_path().string());
        if (std::ranges::find(beside, whole.filename().string()) == beside.end())
          throw std::runtime_error(
              std::format("table {}: no file {}; its path counts from the top of the "
                          "repository shown, and outside one from the view's folder",
                          table,
                          whole.generic_string()));
        _file = frame.file(whole.generic_string());
      }
      if (_file && (_stale || frame.files().version(*_file) != _read)) {
        _read = frame.files().version(*_file);
        count(frame.files().text(*_file), boxes, top);
        _said.clear();
      }
    } catch (const std::runtime_error &failure) {
      _listed.assign(_listed.size(), {}); // unread: no box's tip tells of it
      if (_said != failure.what())
        frame.log(VP::Level::error, _said = failure.what());
    }
    for (std::size_t box = 0; box < _listed.size() && box < weights.size(); ++box)
      if (cell != 0 && cell <= _listed[box].columns.size()) {
        weights[box].listed = _listed[box].columns[cell - 1].sum;
        weights[box].rows = _listed[box].columns[cell - 1].rows;
      }
  }

  // A row counts in the box of its file, a box's own or one a row of it opens, and in
  // the box of each folder holding it. The column is the heat's: by its number, the
  // first after the path 1, or by its name. The names are the first row's, where its
  // cells are no numbers, else those of the last row from a # before it that holds
  // tabs, as a tool heads its table; a cell that is no number counts as none.
  void count(std::string_view text, const Boxes &boxes, std::string_view top) {
    _listed.assign(boxes.boxes.size(), {});
    const auto whole = [](const std::filesystem::path &path) {
      return path.lexically_normal().generic_string();
    };
    std::vector<std::pair<std::string, std::size_t>> files;
    std::vector<std::pair<std::string, std::size_t>> folders;
    for (std::size_t box = 0; box < boxes.boxes.size(); ++box) {
      const Box &shown = boxes.boxes[box];
      if (!shown.role)
        continue; // what lies outside
      _listed[box].asked = true;
      if (!top.empty() && shown.opens.empty()) {
        folders.emplace_back(whole(folder_path(top, shown.name)), box);
        continue;
      }
      if (!shown.opens.empty())
        files.emplace_back(whole(shown.opens), box);
      for (const BoxRow &row : rows_in(boxes, box))
        if (!row.opens.empty() && row.opens != shown.opens)
          files.emplace_back(whole(row.opens), box);
    }
    ++read;
    cell = VP::number_in<std::size_t>(column).value_or(0);
    std::string_view names;
    std::vector<std::optional<float>> values;
    bool any = false;
    for (const std::string_view row : VP::rows_in(text)) {
      if (row.starts_with('#') && !any && row.find('\t') != std::string_view::npos)
        names = row.substr(1);
      if (row.empty() || row.starts_with('#'))
        continue;
      if (!std::exchange(any, true)) {
        cells = static_cast<std::size_t>(std::ranges::count(row, '\t'));
        if (cells != 0 && !VP::number_in<float>(cell_in(row, 1)))
          names = row;
        for (std::size_t at = 1; cell == 0 && at <= cells; ++at)
          if (cell_in(names, at) == column)
            cell = at;
        titles.clear();
        for (std::size_t at = 1; at <= cells; ++at)
          titles.push_back(cell_in(names, at).empty() ? std::format("column {}", at)
                                                      : std::string(cell_in(names, at)));
        title = cell != 0 && cell <= cells ? titles[cell - 1] : column;
      }
      if (cell == 0)
        throw std::runtime_error(
            std::format("table {}: it names no column {}; a column is named in its "
                        "first row, or by its number, the first after the path 1",
                        table,
                        column));
      values.clear();
      for (std::size_t at = 1; at <= cells; ++at)
        values.push_back(VP::number_in<float>(cell_in(row, at)));
      if (std::ranges::none_of(values, &std::optional<float>::has_value))
        continue; // as a row of names
      const std::string at = whole(_under / root / cell_in(row, 0));
      const auto add = [&](std::size_t box) {
        Listed &listed = _listed[box];
        listed.columns.resize(cells);
        for (std::size_t of = 0; of < cells; ++of)
          if (values[of]) {
            listed.columns[of].sum += *values[of];
            ++listed.columns[of].rows;
          }
        if (listed.files++ < split_room)
          listed.split.emplace_back(at.substr(at.rfind('/') + 1), values);
      };
      for (const auto &[file, box] : files)
        if (file == at)
          add(box);
      for (const auto &[folder, box] : folders)
        if (holds(folder, at, '/'))
          add(box);
    }
    if (!any)
      throw std::runtime_error(std::format(
          "table {}: no row in it; a row is a path and its numbers, tabs between",
          table));
  }

  // The start view first, every other after the view hosting it.
  void walk(VP::Cook &frame) {
    _walked.clear();
    _walked.push_back({});
    for (std::size_t at = 0; at < _walked.size(); ++at) {
      _walked[at].costs = frame.costs(_walked[at].name);
      if (const VP::View *const hosting = frame.view(_walked[at].name))
        for (const VP::Child &child : hosting->children)
          _walked.push_back({.name = child.name, .host = at});
    }
  }

  // Where the view shown is among those walked; no_box for none.
  std::size_t view_walked(std::string_view view) const {
    const auto found = std::ranges::find(_walked, view, &Walked::name);
    return found == _walked.end() ? no_box
                                  : static_cast<std::size_t>(found - _walked.begin());
  }

  // Where the view running whose folder holds this one is, the innermost of several, as a
  // project's in its own folder and in those of its nodes; no_box for none.
  std::size_t view_over(VP::Cook &frame, std::string_view folder) const {
    const std::string shown = std::filesystem::path(folder).generic_string();
    std::size_t over = no_box;
    std::size_t longest = 0;
    for (std::size_t walked = 0; walked < _walked.size(); ++walked)
      if (const VP::View *const view = frame.view(_walked[walked].name)) {
        const std::string its =
            view->file.parent_path().lexically_normal().generic_string();
        if (its.size() > longest && holds(its, shown, '/')) {
          longest = its.size();
          over = walked;
        }
      }
    return over;
  }

  // The steps follow the view shown, and start anew only as its passes may have changed,
  // so the graph going into a node keeps them while the view rests.
  void follow_steps(VP::Cook &frame, std::size_t walked) {
    const VP::View *const flat =
        walked == no_box ? nullptr : frame.unfolded(_walked[walked].name);
    const std::span<const VP::Cost> costs =
        flat ? _walked[walked].costs : std::span<const VP::Cost>();
    _stepped = flat ? walked : no_box;
    if (costs.data() == _stepped_from.data() && costs.size() == _stepped_from.size())
      return;
    _stepped_from = costs;
    if (flat)
      steps.follow(*flat, costs, _walked[walked].name.empty());
  }

  // This frame's steps; the button that says them is written again only as they change.
  void count_steps() {
    Counting now{.known = Known::outside};
    if (_stepped != no_box) {
      const std::span<const VP::Cost> costs = _walked[_stepped].costs;
      steps.count(costs);
      now.last = steps.last();
      now.known = now.last != 0                                 ? Known::steps
                  : std::ranges::any_of(costs, &VP::Cost::runs) ? Known::no_barriers
                                                                : Known::no_passes;
    }
    if (now != _counting && heat.on == Heat::On::steps)
      ++read;
    _counting = now;
  }

  // Of the view shown, a cost counts in the box of its node, or of the node holding it;
  // of a view it hosts, or one hosted by way of those, in that view's box, so a view's
  // box holds all it runs.
  void count_view(const Boxes &boxes, std::string_view view) {
    for (std::size_t walked = 0; walked < _walked.size(); ++walked) {
      const std::span<const VP::Cost> costs = _walked[walked].costs;
      std::size_t hosted = walked;
      while (_walked[hosted].host != no_box && _walked[_walked[hosted].host].name != view)
        hosted = _walked[hosted].host;
      const std::size_t hosted_box =
          _walked[hosted].host == no_box ? no_box : view_box(boxes, _walked[hosted].name);
      for (std::size_t cost = 0; cost < costs.size(); ++cost)
        for (std::size_t box = 0; box < boxes.boxes.size(); ++box) {
          const Box &holder = boxes.boxes[box];
          const bool holding = _walked[walked].name == view
                                   ? !holder.view && holds(holder.name, costs[cost].node)
                                   : box == hosted_box;
          if (holding)
            _counted.push_back({.view = walked, .cost = cost, .box = box});
        }
    }
  }

  // Of a folder's boxes, every view's costs, so a folder holds what all the code in it
  // costs: a node's counts in the box of the folder holding its folder.
  void count_folders(VP::Cook &frame, const Boxes &boxes, std::string_view top) {
    std::vector<std::string> folders; // by box; none for a file's, or what lies outside
    for (const Box &box : boxes.boxes)
      folders.push_back(box.role && box.opens.empty()
                            ? folder_path(top, box.name).generic_string()
                            : std::string());
    for (std::size_t walked = 0; walked < _walked.size(); ++walked) {
      const std::span<const VP::Cost> costs = _walked[walked].costs;
      const VP::View *const flat = frame.unfolded(_walked[walked].name);
      for (std::size_t cost = 0; flat && cost < costs.size(); ++cost) {
        const VP::Node *const node = flat->node(costs[cost].node);
        if (!node)
          continue;
        const std::string code = node->folder.lexically_normal().generic_string();
        for (std::size_t box = 0; box < boxes.boxes.size(); ++box)
          if (!folders[box].empty() && holds(folders[box], code, '/'))
            _counted.push_back({.view = walked, .cost = cost, .box = box});
      }
    }
  }

  std::vector<Walked> _walked;                  // this frame's
  std::vector<std::span<const VP::Cost>> _from; // the costs counted were found in
  std::vector<Counted> _counted;
  std::size_t _stepped = no_box; // the view whose steps count, among those walked
  std::span<const VP::Cost> _stepped_from; // the costs its steps follow
  Counting _counting;                      // as the last frame left it
  std::vector<Listed> _listed;        // by box, of the table's rows
  std::optional<VP::File> _file;      // the table's, once its path is known
  std::optional<std::uint64_t> _read; // its version counted
  std::filesystem::path _under;       // where its path and its rows' count from
  std::string _said;                  // the failure last logged, so it is said once
  bool _stale = true;
};

// What fills a box shown with its cost: the two roles of the ramp its share of the most
// falls between, and how far toward the second; the border's grey for a pass the GPU has
// not timed, which must not look cheap; the panel's, as with no heat, for a box with no
// cost of the kind shown, as a file the table has no row of.
struct Fill {
  std::uint32_t role = VP_VIEW::role("panel");
  std::uint32_t blend_role = 0;
  float blend = 0.0f;
};

Fill fill_of(const Weight &weight, Heat heat, float most) {
  const bool gpu = heat.on == Heat::On::gpu;
  const bool weighs = gpu                          ? weight.runs
                      : heat.on == Heat::On::cpu   ? weight.cooks
                      : heat.on == Heat::On::steps ? weight.step != 0
                                                   : weight.rows != 0;
  if (heat.on == Heat::On::none || !weighs)
    return {};
  if (gpu && weight.untimed && weight.gpu == 0.0f)
    return {.role = VP_VIEW::role("border")};
  const float scale = heat.budget > 0.0f ? heat.budget : most;
  const float share =
      scale > 0.0f ? std::clamp(shown(weight, heat) / scale, 0.0f, 1.0f) : 0.0f;
  const float along = share * static_cast<float>(ramp.size() - 1);
  const std::size_t step = std::min(static_cast<std::size_t>(along), ramp.size() - 2);
  return {.role = ramp[step],
          .blend_role = ramp[step + 1],
          .blend = along - static_cast<float>(step)};
}

// The border of a box holding a node left out, in the error role, or the warning role
// while it only waits for the live build, which builds it in a moment, or warns; none
// for a box whose nodes run as meant, so its own role shows.
std::optional<std::uint32_t> state_role(const Weight &weight) {
  if (weight.problem.empty())
    return {};
  return weight.waits || weight.warns ? VP_VIEW::role("warning") : VP_VIEW::role("error");
}

// Whether a box's tip has anything to tell of it: a node it holds runs or is left out,
// or the table holds a row of it.
bool told(const Weight &weight) {
  return weight.cooks || weight.runs || !weight.problem.empty() || weight.rows != 0 ||
         weight.left_out;
}

// Text cut at its blanks into rows of the tip, none past width columns, so it shows whole
// where the tip would cut one row; a word wider than that a row of its own.
void tell_wrapped(VP_VIEW::Items &tip,
                  std::string_view text,
                  std::size_t width,
                  std::optional<std::uint32_t> role) {
  std::string row;
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = std::min(text.find(' ', at), text.size());
    const std::string_view word = text.substr(at, end - at);
    if (!row.empty() && row.size() + 1 + word.size() > width)
      tip.push_back({.label = std::exchange(row, {}), .role = role});
    row.append(row.empty() ? "" : " ").append(word);
    at = end + 1;
  }
  if (!row.empty())
    tip.push_back({.label = std::move(row), .role = role});
}

// A box's state and cost, as its tip tells it: its name; why a node it holds is left out,
// building while it only waits for the live build, else failed, as its bind's first error
// names it, or its first warning; in rows of at most width columns; then its
// milliseconds a frame on the CPU
// and on the GPU, smoothed and as the last frame took them. Nothing for a box that tells
// nothing.
void tell_cost(VP_VIEW::Items &tip,
               std::string_view title,
               const Weight &weight,
               std::size_t width) {
  tip.clear();
  if (!told(weight))
    return;
  tip.push_back({.label = std::string(title)});
  if (!weight.problem.empty())
    tell_wrapped(tip,
                 std::format("{}: {}",
                             weight.waits   ? "building"
                             : weight.warns ? "warning"
                                            : "failed",
                             weight.problem),
                 width,
                 state_role(weight));
  if (weight.cooks)
    tip.push_back({.label = std::format("cpu {:.3f} ms a frame, {:.3f} the last frame",
                                        weight.cpu,
                                        weight.cpu_last)});
  if (weight.runs && weight.untimed && weight.gpu == 0.0f)
    tip.push_back({.label = "gpu: its passes are not timed"});
  else if (weight.runs)
    tip.push_back({.label = std::format("gpu {:.3f} ms a frame, {:.3f} the last frame",
                                        weight.gpu,
                                        weight.gpu_last)});
  if (weight.left_out && !weight.cooks && !weight.runs)
    tell_wrapped(
        tip, "does not run: what view show shows needs it not", width, std::nullopt);
}

// Under a box's costs, which step of the frame its passes run in, of how many, a row
// each: what the barrier before it makes sure of, that the steps before are done, their
// order, and what they wrote is seen, their coherency; what a draw into an image since
// makes sure of, that its image is; how many barriers it takes where its own runs wait
// for one another too; and the boxes beside it in the same step, which the GPU may run at
// the same time, as nothing parts them.
void tell_steps(VP_VIEW::Items &tip,
                const Heating &heating,
                const Boxes &boxes,
                std::size_t box,
                std::size_t width) {
  const Weight &weight = heating.weights[box];
  if (weight.step == 0)
    return;
  const auto tell = [&](std::string_view row) {
    tell_wrapped(tip, row, width, std::nullopt);
  };
  const bool several = weight.step != weight.last_step;
  tell(std::format(
      "step{} {} of {}", several ? "s" : "", steps_text(weight), heating.steps.last()));
  const std::uint32_t whole = heating.steps.whole(weight.step);
  if (whole == 1)
    tell("after a barrier: step 1 is done, its writes seen");
  else if (whole > 1)
    tell(std::format("after a barrier: steps 1-{} are done, their writes seen", whole));
  for (std::uint32_t drawn = whole + 1; drawn < weight.step; ++drawn)
    tell(std::format("after the draw of step {}: its image is done, its pixels seen",
                     drawn));
  if (!several && weight.barriers > 1)
    tell(std::format("{} barriers, those between its own runs too", weight.barriers));
  std::string beside;
  for (std::size_t other = 0; other < heating.weights.size(); ++other) {
    const Weight &by = heating.weights[other];
    if (other != box && by.step != 0 && by.step <= weight.last_step &&
        weight.step <= by.last_step)
      beside.append(beside.empty() ? "" : ", ").append(boxes.boxes[other].title);
  }
  if (!beside.empty())
    tell(std::format("may run at the same time: {}", beside));
}

// Under a box's name, what the table holds of the files it shows, so a tip says what
// the fill is of: the table's name and, of more than one, how many files; then a row a
// column, by its name, its sum and, of a few files, each file's own in brackets, the
// column the boxes show in the text's color and the others muted. A box the table
// holds no row of says so, as that is why it shows no fill.
void tell_table(VP_VIEW::Items &tip,
                const Heating &heating,
                std::size_t box,
                std::string_view title,
                std::size_t width) {
  if (!heating.asks(box))
    return;
  if (tip.empty())
    tip.push_back({.label = std::string(title)});
  const std::optional<std::uint32_t> muted = VP_VIEW::role("muted");
  const std::string name = std::filesystem::path(heating.table).stem().generic_string();
  const Heating::Listed *const listed = heating.listed(box);
  if (!listed)
    return tip.push_back({.label = std::format("{}: no row of it", name), .role = muted});
  tip.push_back({.label = listed->files == 1
                              ? name
                              : std::format("{} of {} files", name, listed->files),
                 .role = muted});
  for (std::size_t column = 0; column < listed->columns.size(); ++column) {
    if (listed->columns[column].rows == 0)
      continue;
    std::string row =
        std::format("{}: {}", heating.titles[column], listed->columns[column].sum);
    std::string each;
    if (listed->files > 1 && listed->files <= listed->split.size())
      for (const auto &[file, cells] : listed->split)
        if (cells[column])
          each += std::format("{}{} {}", each.empty() ? "" : ", ", file, *cells[column]);
    if (!each.empty())
      row += std::format(" ({})", each);
    tell_wrapped(tip, row, width, column + 1 == heating.cell ? std::nullopt : muted);
  }
}

// After a divider, a button a kind of cost and one for the steps, together a switch, as
// edit and run, lit while the boxes show it, whose press shows it, or while it shows,
// none, as the param a save keeps and a replay restores (V08); that of the steps lit says
// how many there are, or why no box has one; and with a table one more
// of the switch, by the table's name, whose press shows its first column, then by the
// column's name too the next, and after the last none, so it tells what the boxes show
// and stays to show it.
void heat_buttons(VP_VIEW::Items &items,
                  const Heating &heating,
                  std::string_view view,
                  std::string_view node) {
  const Heat heat = heating.heat;
  items.push_back({});
  for (std::size_t on = 0; on < heat_names.size(); ++on) {
    const bool lit = heat.on == static_cast<Heat::On>(on + 1);
    items.push_back(
        {.label = lit && heat.on == Heat::On::steps
                      ? std::format("{}{}", heat_names[on], heating.counted())
                      : std::string(heat_names[on]),
         .command =
             lit ? std::format("{}: param unset {} heat", view, node)
                 : std::format("{}: param set {} heat {}", view, node, heat_names[on]),
         .current = lit,
         .toggles = true});
  }
  if (heating.table.empty())
    return;
  const bool lit = heat.on == Heat::On::table;
  const std::string name = std::filesystem::path(heating.table).stem().generic_string();
  items.push_back(
      {.label = !lit
                    ? name
                    : std::format("{}: {}",
                                  name,
                                  heating.title.empty() ? heating.column : heating.title),
       .command =
           lit && heating.cell >= heating.cells
               ? std::format("{}: param unset {} heat", view, node)
               : std::format(
                     "{}: param set {} heat {}", view, node, lit ? heating.cell + 1 : 1),
       .current = lit,
       .toggles = true});
}

} // namespace
