// Undo and redo. It runs past 1200 lines (CPP12): recording a step, the checks that
// refuse what would lose a change, and taking back and making again all read the private
// Step, so each step's record has one owner (A01). Bringing an app's view back in what a
// step changed serves only those, so it stays beside them.
#include "runtime/Undo.h"

#include "baseclasses/Fail.h"
#include "runtime/Commands.h"
#include "runtime/View.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <functional>
#include <iterator>
#include <map>
#include <ranges>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace VP {

// "Why doth this man thus speak blasphemies? who can forgive sins but God only?" Mark 2:7

// The lines undo takes back at most, so memory stays bounded (A03); a step keeps no file
// past kept_most either, and undo refuses its line, naming the file.
constexpr std::size_t undo_room = 100;

namespace {

// What a copy brought: each path with when it was written, none for a folder or a link,
// so undo tells the copy's own files from one saved into it since. A link's time is what
// it leads to's, which another program may write, while undo removes the link alone.
using Brought =
    std::map<std::filesystem::path, std::optional<std::filesystem::file_time_type>>;

// A copy that is a link brought the link alone, as undo removes it (remove_tree): what
// it leads to, and what another program writes there, is none of the copy's (F-361).
Brought brought_by(const std::filesystem::path &copy, bool linked) {
  if (linked)
    return {{copy, std::nullopt}};
  Brought brought;
  std::error_code unread;
  const auto add = [&](const std::filesystem::directory_entry &entry) {
    brought.emplace(entry.path(),
                    entry.is_symlink(unread) || entry.is_directory(unread)
                        ? std::nullopt
                        : std::optional(entry.last_write_time(unread)));
  };
  add(std::filesystem::directory_entry(copy, unread));
  for (auto entry = std::filesystem::recursive_directory_iterator(copy, unread);
       entry != std::filesystem::recursive_directory_iterator();
       entry.increment(unread))
    add(*entry);
  return brought;
}

// Each named view's folder, which a step keeps by the view's name.
using Homes = std::map<std::string, std::filesystem::path>;

void add_homes(Homes &homes, const std::vector<std::string> &names, ViewLookup &views) {
  for (const std::string &name : names)
    if (const View *const found = views.find(name))
      homes.try_emplace(name, found->file.parent_path());
}

// A node, a connection or a view hosted, by its name; null for none.
template <class Item>
const Item *named(const std::vector<Item> &items, std::string_view name) {
  const auto found = std::ranges::find(items, name, &Item::name);
  return found == items.end() ? nullptr : &*found;
}

// The names both lists hold whose order the step changed: those off the longest run that
// both hold in the same order, as node move moves the fewest.
template <class Item>
std::vector<std::string> moved_in(const std::vector<Item> &was,
                                  const std::vector<Item> &is) {
  std::vector<std::string_view> before;
  std::vector<std::string_view> after;
  for (const Item &item : was)
    if (named(is, item.name))
      before.push_back(item.name);
  for (const Item &item : is)
    if (named(was, item.name))
      after.push_back(item.name);
  if (before == after)
    return {};
  // The longest run of before's first i and after's first j, at i * width + j.
  const std::size_t width = after.size() + 1;
  std::vector<std::uint32_t> run((before.size() + 1) * width);
  for (std::size_t i = 1; i <= before.size(); ++i)
    for (std::size_t j = 1; j <= after.size(); ++j)
      run[i * width + j] =
          before[i - 1] == after[j - 1]
              ? run[(i - 1) * width + j - 1] + 1
              : std::max(run[(i - 1) * width + j], run[i * width + j - 1]);
  std::vector<std::string> moved;
  for (std::size_t i = before.size(), j = after.size(); i > 0;)
    if (j > 0 && before[i - 1] == after[j - 1]) {
      --i;
      --j;
    } else if (j > 0 && run[i * width + j - 1] >= run[(i - 1) * width + j]) {
      --j;
    } else {
      moved.emplace_back(before[--i]);
    }
  return moved;
}

// The names of what the step added, removed, moved or changed of the list.
template <class Item>
std::vector<std::string> changed_in(const std::vector<Item> &was,
                                    const std::vector<Item> &is) {
  std::vector<std::string> names = moved_in(was, is);
  for (const Item &item : was)
    if (const Item *const then = named(is, item.name); !then || !(*then == item))
      names.push_back(item.name);
  for (const Item &item : is)
    if (!named(was, item.name))
      names.push_back(item.name);
  return names;
}

// Whether the two views host the same views, by name and file.
bool same_hosts(const View &one, const View &other) {
  return std::ranges::equal(
      one.children, other.children, [](const Child &mine, const Child &theirs) {
        return mine.name == theirs.name && mine.file == theirs.file;
      });
}

std::vector<std::string> changed_items(const View &was, const View &is) {
  std::vector<std::string> items;
  for (const std::string &node : changed_in(was.nodes, is.nodes))
    items.push_back("node " + node);
  for (const std::string &connection : changed_in(was.connections, is.connections))
    items.push_back("connection " + connection);
  if (!same_hosts(was, is))
    items.emplace_back("the views it hosts");
  return items;
}

// A node but for its params, and where it was typed, which a typed line empties.
Node rest_of(Node node) {
  node.params.clear();
  node.where.clear();
  return node;
}

// What a later line changed, as bring_back passes it over (Undo::stamp): `node N`,
// `param N K`, `connection C` or `hosts`.
using Later = std::function<bool(std::string_view item)>;

std::string item_of(const Node &node) {
  return "node " + node.name;
}

std::string item_of(const Connection &connection) {
  return "connection " + connection.name;
}

// The node as now has it, but as was has it where the step changed it: each param it
// set or took, and the rest of it when the step changed that; a param a later line
// changed stays as it left it, as the log keeps that line (V08, F-373).
Node merged(Node now, const Node &was, const Node &is, const Later &later) {
  if (rest_of(was) != rest_of(is)) {
    std::vector<Param> params = std::move(now.params);
    now = was;
    now.params = std::move(params);
  }
  const auto changed_since = [&](std::string_view key) {
    return later(std::format("param {} {}", now.name, key));
  };
  for (const Param &param : is.params)
    if (!was.param(param.key) && !changed_since(param.key))
      std::erase_if(now.params, [&](const Param &its) { return its.key == param.key; });
  for (std::size_t index = 0; index < was.params.size(); ++index) {
    const Param &param = was.params[index];
    if (const Param *const then = is.param(param.key);
        (then && then->value == param.value) || changed_since(param.key))
      continue;
    if (const auto at = std::ranges::find(now.params, param.key, &Param::key);
        at != now.params.end())
      at->value = param.value;
    else
      now.params.insert(now.params.begin() + static_cast<std::ptrdiff_t>(
                                                 std::min(index, now.params.size())),
                        param);
  }
  return now;
}

// A connection comes back whole.
Connection
merged(const Connection &, const Connection &was, const Connection &, const Later &) {
  return was;
}

// Where the item goes back in now: just after the nearest item before it in was that now
// holds, or first.
template <class Item>
auto back_at(std::vector<Item> &now,
             const std::vector<Item> &was,
             std::string_view name) {
  const auto in_was = std::ranges::find(was, name, &Item::name);
  for (auto earlier = std::make_reverse_iterator(in_was); earlier != was.rend();
       ++earlier)
    if (const auto at = std::ranges::find(now, earlier->name, &Item::name);
        at != now.end())
      return std::next(at);
  return now.begin();
}

// What the step changed of the list, from is back to was, made on now: what it added
// goes, what it removed or moved goes back where was has it, and what it changed comes
// back as merged makes it. What a later line took stays gone, and the rest stays as later
// lines left it, as does what a later line no step keeps changed, which the log keeps
// (V08).
template <class Item>
void put_back(std::vector<Item> &now,
              const std::vector<Item> &was,
              const std::vector<Item> &is,
              const Later &later) {
  const std::vector<std::string> moved = moved_in(was, is);
  std::erase_if(now, [&](const Item &item) {
    return named(is, item.name) && !named(was, item.name) && !later(item_of(item));
  });
  for (const Item &item : was) {
    if (later(item_of(item)))
      continue;
    const Item *const then = named(is, item.name);
    auto at = std::ranges::find(now, item.name, &Item::name);
    if (at != now.end() && then && !(*then == item))
      *at = merged(*at, item, *then, later);
    if (then && (at == now.end() || std::ranges::find(moved, item.name) == moved.end()))
      continue;
    Item back = item;
    if (at != now.end()) {
      back = std::move(*at);
      now.erase(at);
    }
    now.insert(back_at(now, was, item.name), std::move(back));
  }
}

// What a step changed of a view, from is back to was, made on the view as later changes
// left it: as the ide holds every desk's layout, a step in one desk takes back nothing of
// another's, nor what lines moved only where a person looks; and as a person or another
// program writes a project's manifest beside vulpen, or a node of it sends lines, a step
// takes back nothing of theirs.
void bring_back(View &now, const View &was, const View &is, const Later &later) {
  put_back(now.nodes, was.nodes, is.nodes, later);
  put_back(now.connections, was.connections, is.connections, later);
  if (!same_hosts(was, is) && !later("hosts"))
    now.children = was.children;
}

// What a change made of a view, as bring_back passes it over: each node it
// added, took, moved or changed more than in its params, each param of a node it changed
// otherwise, each connection, and the views it hosts.
std::vector<std::string> items_changed(const View &was, const View &is) {
  std::vector<std::string> items;
  const std::vector<std::string> moved = moved_in(was.nodes, is.nodes);
  for (const std::string &name : changed_in(was.nodes, is.nodes)) {
    const Node *const then = named(was.nodes, name);
    const Node *const now = named(is.nodes, name);
    if (!then || !now || std::ranges::find(moved, name) != moved.end() ||
        rest_of(*then) != rest_of(*now)) {
      items.push_back("node " + name);
      continue;
    }
    for (const Node *const node : {then, now})
      for (const Param &param : node->params)
        if (const Param *const other = (node == then ? now : then)->param(param.key);
            !other || other->value != param.value)
          items.push_back(std::format("param {} {}", name, param.key));
  }
  for (const std::string &name : changed_in(was.connections, is.connections))
    items.push_back("connection " + name);
  if (!same_hosts(was, is))
    items.emplace_back("hosts");
  return items;
}

} // namespace

// A line a person ran: each view it changed as it was before the line and after, and each
// change it made to files through the port, in order, with what undo and redo need to
// make it either way.
struct Undo::Step {
  struct Viewed {
    std::string name;
    bool project = false;
    bool whole = false; // all of it comes back, else only which views it hosts
    View before;
    std::optional<View> after; // none once the line closed it
    // Of an app's view the line named: each node and connection it changed, and the
    // views it hosts, by which two steps share the view (changed_both).
    std::vector<std::string> changed;
    // Which of the parts' answers to the line changed it, 0 for the line itself, and when
    // that ran, as Undo::stamp counts.
    std::size_t answer = 0;
    std::uint64_t moment = 0;
  };
  // A save, with the text it found, none for no file, and the text it wrote; a remove of
  // a file with its text, or of an empty folder with none; a copy or a rename to another
  // path; a folder made. Paths are absolute.
  struct Change {
    enum class Kind : std::uint8_t { save, remove, copy, rename, make };
    Kind kind = Kind::save;
    std::filesystem::path path;
    std::filesystem::path to;
    std::optional<std::string> before;
    std::string after;
    Brought brought; // a copy's
  };
  // A folder above what it changed, as it was before the line: whether it was there, as
  // the file port takes a folder its last file leaves.
  struct Folder {
    std::filesystem::path path;
    bool there = false;
  };
  std::string line;
  std::string named; // the view the line named, empty for the start view
  // Whose step it is: the view's whose hosting it changed, as view load's and view
  // close's are the host's, or else the view's it named.
  std::string view;
  std::uint64_t order = 0;          // its place among the steps, as first done
  std::optional<Groups> groups;     // of the session log, which its primitives joined
  // The groups of the log the parts' answers to it kept, each its own, where it ran
  // (send_answering), which undo hides with the line's; and how many answers it took.
  std::vector<std::size_t> answered;
  std::size_t answers = 0;
  // The apps' views it changed but did not name, of which it brings back only what they
  // host: the rest its groups kept of them stays in the log (CommandLog::take_back).
  std::vector<std::string> apart;
  std::uint64_t moment = 0;         // when its line began, as Undo::stamp counts
  std::vector<std::string> hosted;  // the views hosted as the line began
  std::vector<std::string> left;    // and as it ended
  // Each of those views' folders, whose files one the line hosted or let go relies on.
  Homes homes;
  std::string went;                 // the view lines went to as the line began
  std::string goes;                 // and as it ended
  std::vector<Viewed> views;
  std::vector<Change> changes;
  std::vector<std::function<void(bool again)>> joined; // the owners' own changes
  std::vector<Folder> folders;                         // each once
  std::filesystem::path too_large; // a file past kept_most, which undo cannot bring back
};

// Through to the file port, keeping each change the line of a step makes, but one the
// port refused, which never happened, and one of a hidden file, as the parts keep in
// .vulpen/.
class Undo::Recorded final : public FilePort {
public:
  Recorded(FilePort &files, Undo &undo) : _files(files), _undo(undo) {}

private:
  std::string_view text(File file) override {
    return _files.text(file);
  }
  void save(File file, std::string_view text) override {
    _files.save(file, text);
  }
  std::string read(std::string_view file) override {
    return _files.read(file);
  }
  void save(std::string_view file, std::string_view text) override {
    Step::Change *const change = noted(Step::Change::Kind::save, file);
    if (change) {
      change->before = held(file);
      change->after = text;
    }
    made(change, [&] { _files.save(file, text); });
  }
  void remove(std::string_view file) override {
    Step::Change *const change = noted(Step::Change::Kind::remove, file);
    if (change)
      change->before = held(file);
    made(change, [&] { _files.remove(file); });
  }
  std::vector<std::string> list(std::string_view folder) override {
    return _files.list(folder);
  }
  void copy(std::string_view from, std::string_view to) override {
    Step::Change *const change = noted(Step::Change::Kind::copy, from, to);
    made(change, [&] { _files.copy(from, to); });
    if (change)
      change->brought = brought_by(to, _files.linked(to));
  }
  void rename(std::string_view from, std::string_view to) override {
    made(noted(Step::Change::Kind::rename, from, to), [&] { _files.rename(from, to); });
  }
  void save(const View &view, std::string_view file) override {
    Step::Change *const change = noted(Step::Change::Kind::save, file);
    if (change)
      change->before = held(file);
    made(change, [&] { _files.save(view, file); });
    if (change)
      change->after = _files.read(file);
  }
  View manifest(std::string_view file) override {
    return _files.manifest(file);
  }
  void make(std::string_view folder) override {
    made(noted(Step::Change::Kind::make, folder), [&] { _files.make(folder); });
  }
  std::span<const Moved> moved() const override {
    return _files.moved();
  }
  std::uint64_t version(File file) override {
    return _files.version(file);
  }
  std::string first_bytes(std::string_view file, std::size_t most) override {
    return _files.first_bytes(file, most);
  }
  bool linked(std::string_view path) override {
    return _files.linked(path);
  }
  View as_written(std::string_view file) override {
    return _files.as_written(file);
  }

  // The change, kept with the folders above its paths as they are now; null while no
  // step records, and for one of hidden files alone, as the parts keep in .vulpen/; a
  // move between a hidden folder and one in sight, as remove's into its trash, is kept.
  // A folder made and a copy's or rename's new path are kept too, as not there before,
  // so a later change of the step inside them never takes them for folders the line
  // found.
  Step::Change *
  noted(Step::Change::Kind kind, std::string_view path, std::string_view to = {}) {
    Step *const step = _undo._step.get();
    if (!step || (hidden(path) && (to.empty() || hidden(to))))
      return nullptr;
    for (const std::string_view at : {path, to})
      for (std::filesystem::path folder = at == to || kind == Step::Change::Kind::make
                                              ? std::filesystem::path(at)
                                              : std::filesystem::path(at).parent_path();
           !at.empty() && !folder.empty();
           folder = folder.parent_path()) {
        if (std::ranges::find(step->folders, folder, &Step::Folder::path) !=
            step->folders.end())
          break;
        std::error_code unread;
        const bool there = std::filesystem::is_directory(folder, unread);
        step->folders.push_back({folder, there});
        if (there || folder == folder.parent_path())
          break;
      }
    return &step->changes.emplace_back(
        Step::Change{.kind = kind, .path = path, .to = to});
  }

  // The port's call for the change noted last: one the port refused never happened, so
  // the step forgets it, and undo has nothing of it to take back.
  template <class Call> void made(const Step::Change *change, const Call &call) {
    try {
      call();
    } catch (...) {
      if (change)
        _undo._step->changes.pop_back();
      throw;
    }
  }

  // A file's text, none for no file or a folder; one past kept_most is noted, so undo
  // refuses the step.
  std::optional<std::string> held(std::string_view file) {
    std::error_code unread;
    if (!std::filesystem::is_regular_file(file, unread))
      return std::nullopt;
    if (std::filesystem::file_size(file, unread) > kept_most || unread) {
      _undo._step->too_large = file;
      return std::nullopt;
    }
    return _files.read(file);
  }

  FilePort &_files;
  Undo &_undo;
};

Undo::Undo(FilePort &files, ViewLookup &views, Commands &port)
    : _views(views), _port(port), _recorded(std::make_unique<Recorded>(files, *this)) {}

Undo::~Undo() = default;

void Undo::begin(std::string_view line, std::string_view view) {
  _step = std::make_unique<Step>(Step{.line = std::string(line),
                                      .named = std::string(view),
                                      .hosted = _views.names(),
                                      .went = std::string(_port.current())});
  _step->moment = ++_moment;
  add_homes(_step->homes, _step->hosted, _views);
}

// What the line changed stays, as the log keeps it, so a step before it passes it over.
void Undo::drop() {
  if (_step && _port.keeping())
    for (const Step::Viewed &viewed : _step->views)
      if (const View *const found = _views.find(viewed.name))
        stamp(viewed.name, viewed.before, *found);
  _step.reset();
}

// Whether the group of the session log is the step's: its line's or an answer's.
bool Undo::owns(const Step &step, std::size_t group) {
  return (step.groups && step.groups->first <= group && group <= step.groups->last) ||
         std::ranges::find(step.answered, group) != step.answered.end();
}

// A record of its own, as the answer may come after lines that kept no step, as a
// switch's, which the log keeps apart, so the step must not take what they changed. A
// step done since that changed a view would be taken back before an answer that ran after
// it, over what the answer left: then no step takes the answer, and the log keeps it
// alone.
void Undo::join(std::size_t group) {
  const auto owner =
      std::ranges::find_if(_done, [&](const Step &step) { return owns(step, group); });
  if (owner == _done.end() ||
      std::any_of(std::next(owner), _done.end(), [](const Step &later) {
        return !later.views.empty();
      }))
    return;
  _joined = owner->order;
  _step = std::make_unique<Step>(Step{.line = owner->line,
                                      .named = owner->named,
                                      .hosted = _views.names(),
                                      .went = std::string(_port.current())});
  _step->moment = ++_moment;
}

void Undo::note(std::string_view name,
                bool project,
                const View &before,
                const View &after) {
  if (!_step) {
    if (!_restoring && _port.keeping())
      stamp(name, before, after);
    return;
  }
  if (std::ranges::none_of(
          _step->views, [&](const Step::Viewed &viewed) { return viewed.name == name; }))
    _step->views.push_back(
        {.name = std::string(name), .project = project, .before = before});
}

// Each item of a view that a line no step keeps changed, or a manifest read again, by
// when: a step that ran before it leaves the item as that left it, at undo and at redo
// alike, as the log keeps that line (V08) and the file that text (RA04).
void Undo::stamp(std::string_view view, const View &was, const View &is) {
  const std::uint64_t now = ++_moment;
  for (const std::string &item : items_changed(was, is))
    _later.insert_or_assign(std::format("{}\n{}", view, item), now);
}

bool Undo::stamped(std::string_view view,
                   std::string_view item,
                   std::uint64_t moment) const {
  const auto found = _later.find(std::format("{}\n{}", view, item));
  return found != _later.end() && found->second > moment;
}

// Each app's view the line changed but did not name, of which the step brings back only
// what it hosts: the rest stays, in the view and in the log, as a later line's would, so
// a step before it passes it over (stamp).
void Undo::keep_apart(Step &step) {
  for (const Step::Viewed &viewed : step.views)
    if (!viewed.whole)
      if (const View *const found = _views.find(viewed.name)) {
        step.apart.push_back(viewed.name);
        View was = viewed.before;
        was.children = found->children;
        stamp(viewed.name, was, *found);
      }
}

// A stamp before every step kept tells none of them anything (A03).
void Undo::forget_stamps() {
  std::uint64_t first = _moment;
  for (const std::vector<Step> *const steps : {&_done, &_undone})
    for (const Step &step : *steps)
      first = std::min(first, step.moment);
  std::erase_if(_later, [&](const auto &each) { return each.second <= first; });
}

// What the line changed, as it left it. A project counts, and so does an app's view the
// line named, as a line to the ide changes the ide; another app's view counts only while
// the line changed which views are hosted, and then only in what it hosts, so a line that
// only moved what a GUI shows, as cd and select do in a project, is no step, nor is one
// that changed nothing.
bool Undo::end(std::optional<Groups> groups) {
  std::unique_ptr<Step> step = std::move(_step);
  const std::optional<std::uint64_t> joined = std::exchange(_joined, std::nullopt);
  if (!step)
    return false;
  const bool hosting = _views.names() != step->hosted;
  for (Step::Viewed &viewed : step->views)
    viewed.whole = viewed.project || viewed.name == step->named;
  keep_apart(*step);
  std::erase_if(step->views,
                [&](const Step::Viewed &viewed) { return !viewed.whole && !hosting; });
  for (Step::Viewed &viewed : step->views)
    if (const View *const found = _views.find(viewed.name)) {
      viewed.moment = step->moment;
      viewed.after = *found;
      if (!viewed.project && viewed.whole)
        viewed.changed = changed_items(viewed.before, *viewed.after);
    }
  step->left = _views.names();
  add_homes(step->homes, step->left, _views);
  if (joined) {
    adopt(std::move(*step), groups, *joined);
    return false;
  }
  step->groups = groups;
  step->goes = std::string(_port.current());
  if (step->views.empty() && step->changes.empty() && step->joined.empty())
    return false;
  const auto host = std::ranges::find_if(step->views, [](const Step::Viewed &viewed) {
    return viewed.after && !same_hosts(viewed.before, *viewed.after);
  });
  // An app's step stays the app's, as a desk's layout line is the ide's and a line to the
  // start view, as `: …`, the start view's, so undo in a project only ever takes back
  // what changed that project.
  step->view = host != step->views.end() ? host->name : step->named;
  step->order = ++_steps;
  // Not its params, as an app's parts keep what a person chose there in them.
  const bool start =
      step->view.empty() &&
      std::ranges::any_of(step->views, [](const Step::Viewed &viewed) {
        return viewed.name.empty() && viewed.after &&
               std::ranges::any_of(items_changed(viewed.before, *viewed.after),
                                   [](std::string_view item) {
                                     return item.starts_with("node ") ||
                                            item.starts_with("connection ");
                                   });
      });
  drop_undone(*step);
  _done.push_back(std::move(*step));
  // Past the room, the step done first goes, as no step waits on that, so memory stays
  // bounded (A03); and only with none but this one done, what redo could run, the latest
  // first, as a line in another view takes no step taken back from this one.
  while (_done.size() + _undone.size() > undo_room)
    if (_done.size() > 1)
      _done.erase(std::ranges::min_element(_done, {}, &Step::order));
    else
      _undone.erase(std::ranges::max_element(_undone, {}, &Step::order));
  forget_stamps();
  return start;
}

// An answer's record joins the step it answers, which keeps its line, its view and its
// place: what the answer changed of each view, as its latest answer, which undo takes
// back before the others and the line's own; its group of the log, which undo hides with
// the line's; and its files and owners' changes after the line's, as they came after
// them.
void Undo::adopt(Step answer, std::optional<Groups> groups, std::uint64_t order) {
  const auto owner = std::ranges::find(_done, order, &Step::order);
  if (owner == _done.end())
    return;
  const std::size_t index = ++owner->answers;
  for (Step::Viewed &viewed : answer.views) {
    viewed.answer = index;
    owner->views.push_back(std::move(viewed));
  }
  if (groups && !owns(*owner, groups->first))
    owner->answered.push_back(groups->first);
  for (std::string &name : answer.apart)
    if (std::ranges::find(owner->apart, name) == owner->apart.end())
      owner->apart.push_back(std::move(name));
  std::ranges::move(answer.changes, std::back_inserter(owner->changes));
  std::ranges::move(answer.joined, std::back_inserter(owner->joined));
  for (Step::Folder &folder : answer.folders)
    if (std::ranges::none_of(owner->folders, [&](const Step::Folder &kept) {
          return kept.path == folder.path;
        }))
      owner->folders.push_back(std::move(folder));
  if (owner->too_large.empty())
    owner->too_large = answer.too_large;
  owner->left = std::move(answer.left);
  for (auto &[name, home] : answer.homes)
    owner->homes.try_emplace(name, std::move(home));
  drop_undone(*owner);
}

// A new step leaves its view nothing to redo, nor another view a step taken back that
// changed what it changed or would rely on what it changed, which could never come back
// over it; and with each step dropped, every one taken back that was done after it, of
// its view, changing what it changed or relying on it, as it ran over that one and would
// bring it back.
void Undo::drop_undone(const Step &step) {
  std::vector<bool> drops(_undone.size());
  for (std::size_t index = 0; index < _undone.size(); ++index)
    drops[index] = _undone[index].view == step.view || shared(_undone[index], step) ||
                   relies(_undone[index], step);
  for (bool more = true; more;) {
    more = false;
    for (std::size_t later = 0; later < _undone.size(); ++later)
      for (std::size_t dropped = 0; dropped < _undone.size() && !drops[later];
           ++dropped) {
        const Step &one = _undone[dropped];
        const Step &after = _undone[later];
        if (drops[dropped] && after.order > one.order &&
            (after.view == one.view || shared(after, one) || relies(after, one)))
          more = drops[later] = true;
      }
  }
  std::vector<Step> kept;
  for (std::size_t index = 0; index < _undone.size(); ++index)
    if (!drops[index])
      kept.push_back(std::move(_undone[index]));
  _undone = std::move(kept);
}

void Undo::joins(std::function<void(bool again)> change) {
  if (_step)
    _step->joined.push_back(std::move(change));
}

FilePort &Undo::files() {
  return *_recorded;
}

std::size_t Undo::done(std::string_view view) const {
  return static_cast<std::size_t>(
      std::ranges::count_if(_done, [&](const Step &step) { return step.view == view; }));
}

namespace {

// Whether a path names something, a link as itself: one naming its file from its own
// folder names nothing from the trash's, where it lies as it was.
bool there(const std::filesystem::path &path) {
  std::error_code unread;
  return std::filesystem::exists(std::filesystem::symlink_status(path, unread));
}

// Whether two names lead to one file by the one entry its folder holds, as Windows and
// macOS read spin.comp and Spin.comp: the other is then no file of its own, which a
// rename by case alone goes back over. A hard link has an entry of each name.
bool one_entry(const std::filesystem::path &file, const std::filesystem::path &other) {
  std::error_code unread;
  if (!std::filesystem::equivalent(file, other, unread))
    return false;
  const std::filesystem::directory_iterator entries(other.parent_path(), unread);
  return std::ranges::none_of(entries, [&](const std::filesystem::directory_entry &each) {
    return each.path().filename() == other.filename();
  });
}

// Whether a copy's source is there as the copy reads it: through the folders the copy
// makes for its new path first too, which may not be there yet.
bool copied_there(const std::filesystem::path &path) {
  return there(path) || there(path.lexically_normal());
}

// How a refusal names the view whose name is empty.
constexpr std::string_view start_view = "the view vulpen started with";

// A view as a refusal names it.
std::string view_named(std::string_view name) {
  return name.empty() ? std::string(start_view) : std::format("the view {}", name);
}

// A node a change of a view added, from was to is, that a later change, from later_was
// to later_is, named in a connection it made or as the node a node it added is inside,
// as `extra.inner` is inside extra: undo of the earlier takes the node away, and the
// view no longer unfolds. None for none.
std::optional<std::string> added_named(const View &was,
                                       const View &is,
                                       const View &later_was,
                                       const View &later_is) {
  std::vector<std::string_view> naming;
  for (const Connection &connection : later_is.connections)
    if (std::ranges::find(later_was.connections, connection) ==
        later_was.connections.end())
      for (const Endpoint &end : connection.to)
        for (const Endpoint *const each : {&connection.from, &end})
          if (!each->view())
            naming.push_back(each->node);
  for (const Node &node : later_is.nodes)
    if (!named(later_was.nodes, node.name))
      naming.push_back(node.name);
  for (const Node &node : is.nodes)
    if (!named(was.nodes, node.name))
      for (const std::string_view name : naming)
        if (within(name, node.name))
          return node.name;
  return std::nullopt;
}

// A line as a refusal names it: one a hosted view was sent, as first: new x, by its words
// and then the view, so its view's name never reads as the time it ran.
std::string line_of(std::string_view line, const std::vector<std::string> &hosted) {
  constexpr std::string_view mark = ": ";
  const std::size_t colon = line.find(mark);
  const std::string_view view = line.substr(0, colon);
  if (colon == std::string_view::npos || std::ranges::find(hosted, view) == hosted.end())
    return std::string(line);
  return std::format(
      "{} (in {})", line.substr(colon + mark.size()), view.empty() ? start_view : view);
}

// What either list holds that the other does not, as a line added or took it.
template <class Item>
std::vector<Item> differ(const std::vector<Item> &one, const std::vector<Item> &other) {
  std::vector<Item> items;
  for (const auto &[from, to] : {std::pair(&one, &other), std::pair(&other, &one)})
    for (const Item &item : *from)
      if (std::ranges::find(*to, item) == to->end())
        items.push_back(item);
  return items;
}

// The path moved along with from to to: the same path under to; none when it is neither
// from nor inside it.
std::optional<std::filesystem::path> moved(const std::filesystem::path &path,
                                           const std::filesystem::path &from,
                                           const std::filesystem::path &to) {
  const std::optional<std::filesystem::path> relative = below(path, from);
  if (!relative)
    return std::nullopt;
  return *relative == "." ? to : to / *relative;
}

// The file, or the first path in the folder, that own refuses; a hidden one is a
// part's, as no step changes the parts' files. A link refuses nothing, as undo removes
// it alone (remove_tree): one put where a copy was is no file of a person's.
template <class Own>
std::optional<std::filesystem::path>
first_not(const std::filesystem::path &root, bool linked, const Own &own) {
  if (linked)
    return std::nullopt;
  std::error_code unread;
  if (const std::filesystem::directory_entry file(root, unread);
      file.is_regular_file(unread) && !own(file))
    return root;
  for (auto entry = std::filesystem::recursive_directory_iterator(root, unread);
       entry != std::filesystem::recursive_directory_iterator();
       entry.increment(unread))
    if (hidden(entry->path()))
      entry.disable_recursion_pending();
    else if (!own(*entry))
      return entry->path();
  return std::nullopt;
}

} // namespace

// Nothing of the view's to take back or run again. The refusal names the last step of
// another view, as view new's is its host's while lines go to the new view.
void Undo::nothing(std::string_view view, bool again, std::string_view file) const {
  const std::vector<Step> &from = again ? _undone : _done;
  const std::string where = std::string(view.empty() ? start_view : view);
  // In a file of lines: those before it there are no steps, as the file vulpen starts
  // with sets a run up, and the one a typed source runs is one step, open till it ends.
  if (!file.empty())
    fail("nothing to {} in {}: {} is a file's line, and the lines of a file are no steps "
         "of their own, so it finds none of those before it there",
         again ? "redo" : "undo",
         where,
         file);
  const std::string other =
      from.empty() ? std::string()
                   : std::format("; `{}: {}` {} {}",
                                 from.back().view,
                                 again ? "redo" : "undo",
                                 again ? "runs again" : "takes back",
                                 line_of(from.back().line, from.back().hosted));
  throw std::runtime_error(
      again ? std::format("nothing to redo in {}: redo runs again what undo took back "
                          "last there, until another line runs there or changes what it "
                          "changed{}",
                          where,
                          other)
            : std::format("nothing to undo in {}: undo takes back the last line typed to "
                          "it, picked from a menu or sent by the graph's keys, that "
                          "changed a project, the app it named, or files{}",
                          where,
                          other));
}

// What taking back a view save leaves: the files as it wrote them, and the save before it
// as the one a run's end goes back to, which no file shows till then (A02).
std::string Undo::unsaved_by(const Step &step) const {
  return step.joined.empty() || step.line.find("view save") == std::string::npos
             ? std::string()
             : std::string(": its files stay as it wrote them, but the save quit force "
                           "puts back is the one before it, till another view save");
}

// The newest step of an app's done after a project's that undo took back, as a panel
// moved since, which the person may have meant: named with the line that takes it back,
// as the two keep apart. The start view's are left out, as a view hosted is no slip.
std::string Undo::later_app(const Step &step) const {
  const auto app = [](const Step &other) {
    const auto own = std::ranges::find(other.views, other.view, &Step::Viewed::name);
    return !other.view.empty() && own != other.views.end() && !own->project;
  };
  if (app(step))
    return {};
  const Step *last = nullptr;
  for (const Step &other : _done)
    if (other.order > step.order && app(other) && (!last || other.order > last->order))
      last = &other;
  return last ? std::format("; the later {} stays, which `{}: undo` takes back",
                            line_of(last->line, last->hosted),
                            last->view)
              : std::string();
}

// Of two steps of different views that changed the same view or file, or of which the
// later relies on what the earlier left, the later goes back first and the earlier comes
// again first, so neither undo nor redo pulls a view or a file from under the other:
// undo waits on a later one still done, and redo on an earlier one taken back. The
// refusal names the step to take back or run again first, and how often undo or redo in
// its view runs to get there, each taking its latest.
void Undo::check_others(const Step &step, bool again) const {
  const std::vector<Step> &steps = again ? _undone : _done;
  const Step *first = nullptr;
  std::string what;
  bool relied = false;
  for (const Step &other : steps) {
    const bool waits = again ? other.order < step.order : other.order > step.order;
    if (other.view == step.view || !waits ||
        (first && (again ? other.order > first->order : other.order < first->order)))
      continue;
    std::optional<std::string> both = shared(step, other);
    const bool relying = !both;
    if (!both)
      both = again ? relies(step, other) : relies(other, step);
    if (both) {
      first = &other;
      what = std::move(*both);
      relied = relying;
    }
  }
  if (!first)
    return;
  const auto runs = 1 + std::ranges::count_if(
                            steps.begin() + (first - steps.data()) + 1,
                            steps.end(),
                            [&](const Step &later) { return later.view == first->view; });
  const Step &later = again ? step : *first;
  const Step &earlier = again ? *first : step;
  fail("{}, which undo {}; `{}: {}`{} {} first; nothing changed",
       relied ? std::format("the line {} relies on {} as the line {} left it",
                            line_of(later.line, later.hosted),
                            what,
                            line_of(earlier.line, earlier.hosted))
              : std::format("{} changed {} the line {}, by the line {}",
                            what,
                            again ? "before" : "since",
                            line_of(step.line, step.hosted),
                            line_of(first->line, first->hosted)),
       again ? "took back since" : "would lose",
       first->view,
       again ? "redo" : "undo",
       runs == 1 ? "" : std::format(", run {} times,", runs),
       again ? "runs it again" : "takes it back");
}

// What both steps changed, as a refusal names it: a view, one a step hosted or let go
// too, as undo of view load closes the view another step changed; or a file, the same or
// a folder holding it. None for nothing.
std::optional<std::string> Undo::shared(const Step &one, const Step &other) {
  const auto views = [](const Step &step) {
    std::vector<std::string> names = differ(step.hosted, step.left);
    for (const Step::Viewed &viewed : step.views)
      names.push_back(viewed.name);
    return names;
  };
  const std::vector<std::string> theirs = views(other);
  for (const std::string &name : views(one))
    if (std::ranges::find(theirs, name) != theirs.end())
      if (std::optional<std::string> both = changed_both(one, other, name))
        return both;
  const auto files = [](const Step &step) {
    std::vector<std::filesystem::path> paths;
    for (const Step::Change &change : step.changes)
      for (const std::filesystem::path *const path : {&change.path, &change.to})
        if (!path->empty())
          paths.push_back(*path);
    return paths;
  };
  const std::vector<std::filesystem::path> their_paths = files(other);
  for (const std::filesystem::path &path : files(one))
    for (const std::filesystem::path &their : their_paths)
      if (inside(path, their) || inside(their, path))
        return (inside(path, their) ? path : their).string();
  return std::nullopt;
}

// What of the view both steps changed, as a refusal names it: the view, but of an app's
// view both named, as the ide, only a node, a connection or the views it hosts that both
// changed, as layout steps in two desks change nodes of their own.
std::optional<std::string>
Undo::changed_both(const Step &one, const Step &other, const std::string &view) {
  const std::string whole = view_named(view);
  // Of the line's own change and its answers' alike.
  const auto in_place = [&](const Step &step) {
    std::optional<std::vector<std::string>> changed;
    for (const Step::Viewed &viewed : step.views) {
      if (viewed.name != view)
        continue;
      if (viewed.project || !viewed.whole || !viewed.after)
        return std::optional<std::vector<std::string>>();
      if (!changed)
        changed.emplace();
      changed->insert(changed->end(), viewed.changed.begin(), viewed.changed.end());
    }
    return changed;
  };
  const std::optional<std::vector<std::string>> mine = in_place(one);
  const std::optional<std::vector<std::string>> theirs = in_place(other);
  if (!mine || !theirs)
    return whole;
  for (const std::string &item : *mine)
    if (std::ranges::find(*theirs, item) != theirs->end())
      return std::format("{} of {}", item, whole);
  return std::nullopt;
}

// What the later step relies on as the earlier one left it, as a refusal names it, so
// undo of the earlier waits on the later and redo of the later on the earlier: a file the
// earlier wrote in the folder of a view the later hosted or let go, or a folder holding
// it, as undo of a copy deletes the files of a view loaded from it; or a view the earlier
// hosted or let go whose window a connection the later made or took reads, as undo of
// view load lets the connection go; or a node the earlier added to a view that a
// connection or a node the later added there names (added_named), as steps of two views
// change an app's view in place. None for nothing.
std::optional<std::string> Undo::relies(const Step &later, const Step &earlier) {
  for (const std::string &name : differ(later.hosted, later.left)) {
    const auto home = later.homes.find(name);
    for (const Step::Change &change : earlier.changes)
      for (const std::filesystem::path *const path :
           {change.kind == Step::Change::Kind::copy ? &change.to : &change.path,
            &change.to})
        if (home != later.homes.end() && !path->empty() &&
            (inside(*path, home->second) || inside(home->second, *path)))
          return path->string();
  }
  const std::vector<std::string> hosting = differ(earlier.hosted, earlier.left);
  const std::vector<Connection> none;
  for (const Step::Viewed &viewed : later.views)
    for (const Connection &connection : differ(
             viewed.before.connections, viewed.after ? viewed.after->connections : none))
      if (connection.from.view() &&
          std::ranges::find(hosting, connection.from.node) != hosting.end())
        return std::format("the view {}", connection.from.node);
  for (const Step::Viewed &viewed : later.views)
    if (const auto then =
            std::ranges::find(earlier.views, viewed.name, &Step::Viewed::name);
        viewed.after && then != earlier.views.end() && then->after)
      if (const std::optional<std::string> node =
              added_named(then->before, *then->after, viewed.before, *viewed.after))
        return std::format("node {} of {}", *node, view_named(viewed.name));
  return std::nullopt;
}

// The view's last step, done for undo or taken back for redo. The files first, so a view
// the line closed comes back with its manifest there, then the views; each project
// written, as a typed line's are. What would lose a change made since is refused before
// anything changes.
void Undo::take_back(Call &call,
                     std::string_view view,
                     bool again,
                     std::string_view file) {
  // Undo and redo are no steps of their own, nor answers to one, as an undo a part sends
  // within the frames its lines join a person's step in, as the graph's key does: what an
  // answer recorded before it is the step's no more.
  _joined.reset();
  _step.reset();
  std::vector<Step> &from = again ? _undone : _done;
  const auto last = std::ranges::find_if(
      from.rbegin(), from.rend(), [&](const Step &step) { return step.view == view; });
  if (last == from.rend())
    nothing(view, again, file);
  const auto at = std::prev(last.base());
  if (!at->too_large.empty())
    fail("{} is past the {} MB a step keeps of a file, so {} cannot bring it back; "
         "nothing changed",
         at->too_large.string(),
         kept_most >> 20,
         again ? "redo" : "undo");
  check_others(*at, again);
  check(*at, again);
  if (!again)
    check_made(*at);
  restore(*at, again);
  Step step = std::move(*at);
  from.erase(at);
  // Once the views are back, as a save point comes back to a project the step closed.
  if (again)
    std::ranges::for_each(step.joined, [](const auto &change) { change(true); });
  else
    std::ranges::for_each(step.joined | std::views::reverse,
                          [](const auto &change) { change(false); });
  // A manifest that cannot be written leaves its view unsaved, as after any line: the
  // step is taken back all the same, in the log too, and the answer names it.
  std::string unsaved;
  for (const Step::Viewed &viewed : step.views)
    if (viewed.project)
      try {
        _views.write(viewed.name);
      } catch (const std::runtime_error &failure) {
        unsaved += std::format("; {}", failure.what());
      }
  // A line that moved where lines go, as view new and view close do, has them put back,
  // not handed to the view beside one undo closes. The parts answer the undo by the view
  // lines go to, and keep none of it, so it must be the one a replay without the line
  // leaves (V08).
  if (const std::string &to = again ? step.goes : step.went;
      step.goes != step.went && (to.empty() || _views.find(to)))
    _port.switch_to(to);
  if (step.groups)
    for (std::size_t group = step.groups->first; group <= step.groups->last; ++group)
      _port.take_back(group, !again, step.apart);
  for (const std::size_t group : step.answered)
    _port.take_back(group, !again, step.apart);
  const std::string said =
      std::format("{} {}{}",
                  again ? "redid" : "undid",
                  step.line,
                  again ? std::string() : unsaved_by(step) + later_app(step));
  (again ? _done : _undone).push_back(std::move(step));
  if (!unsaved.empty())
    fail("{}{}", said, unsaved);
  call.reply(said);
}

// The views are built from the files, so the files go first, and the other way again
// when one cannot be written or a view would not unfold, or not be hosted, as one closed
// whose manifest does not read now: then the step stays, for once it does (A02).
void Undo::restore(Step &step, bool again) {
  std::size_t moved = 0;
  try {
    move_files(step, again, moved);
    _restoring = true; // what undo puts back is no later line's change
    restore_views(step, again, true);
    restore_views(step, again, false);
    _restoring = false;
  } catch (const std::runtime_error &failure) {
    _restoring = false;
    fail("{}{}", failure.what(), put_files_back(step, again, moved));
  }
}

// Each change once, undo from the last, counting those moved, so what fails part way, as
// on a full disk or where another program holds a file, says how many to put back.
void Undo::move_files(Step &step, bool again, std::size_t &moved) {
  try {
    for (const std::size_t count = step.changes.size(); moved < count; ++moved)
      move_file(step, again ? moved : count - 1 - moved, again);
    if (!again)
      take_folders_back(step);
  } catch (const std::runtime_error &failure) {
    fail("{}; nothing changed", failure.what());
  }
}

// The changes undo or redo moved the other way again, the last moved first. What cannot
// be put back either is said, and the rest still is; empty where all of it was.
std::string Undo::put_files_back(Step &step, bool again, std::size_t moved) {
  std::string stuck;
  const auto tried = [&](const auto &put) {
    try {
      put();
    } catch (const std::runtime_error &failure) {
      stuck += std::format(", but what it had moved stays: {}", failure.what());
    }
  };
  while (moved-- != 0)
    tried([&] {
      move_file(step, again ? moved : step.changes.size() - 1 - moved, !again);
    });
  if (again)
    tried([&] { take_folders_back(step); });
  return stuck;
}

// Each path as the step left it, for undo, or found it, for redo, so neither writes over
// a change made since, by a line or another program: a rename, as remove's into the
// trash, goes back only while its new path is there and its old one free again. Each
// change is looked for where the step's own changes between it and now leave it, as
// undo takes them back last first and redo makes them again first first: a file saved
// and then renamed in one line is looked for under its new name.
void Undo::check(const Step &step, bool again) {
  // A hosted project's manifest is its view's (kept_by_view), which lacks what a person
  // wrote there till a live build has it read again.
  for (const Step::Viewed &viewed : step.views)
    if (viewed.project && _views.unread(viewed.name))
      fail("{} changed since vulpen read it, and {} would lose that change; nothing "
           "changed",
           _views.find(viewed.name)->file.string(),
           again ? "redo" : "undo");
  check_paths(step, again);
  for (std::size_t index = 0; index < step.changes.size(); ++index)
    check_kept(step, again ? index : step.changes.size() - 1 - index, again);
}

// A rename goes back only while its new path is there and its old one free again, or the
// same file's, as now_at finds them; and redo makes a copy or a folder again only while
// its path is free and a copy's source is there, so a redo refused leaves nothing made
// (A02).
void Undo::check_paths(const Step &step, bool again) {
  using ChangeKind = Step::Change::Kind;
  for (std::size_t index = 0; index < step.changes.size(); ++index) {
    const Step::Change &change = step.changes[index];
    const bool made = change.kind == ChangeKind::copy || change.kind == ChangeKind::make;
    if (change.kind != ChangeKind::rename && !(again && made))
      continue;
    // What it needs and where it goes: a folder made needs nothing and goes to its path.
    const bool folder = change.kind == ChangeKind::make;
    const std::optional<std::filesystem::path> from =
        folder ? std::nullopt
               : now_at(step, index, again ? change.path : change.to, again);
    const std::optional<std::filesystem::path> to =
        now_at(step, index, folder || !again ? change.path : change.to, again);
    const bool taken =
        to && there(*to) &&
        !(change.kind == ChangeKind::rename && from && one_entry(*from, *to));
    const bool gone =
        from && !(change.kind == ChangeKind::copy ? copied_there(*from) : there(*from));
    if (taken || gone)
      fail("{} {} since the line {}, which {} would {}; nothing changed",
           taken ? to->string() : from->string(),
           taken ? "is there again" : "is gone",
           line_of(step.line, step.hosted),
           again ? "redo" : "undo",
           taken ? "write over" : "need");
  }
}

// A save or a remove goes back, or is made again, only while its file is as the step left
// it, for undo, or found it, for redo, where now_at finds it.
void Undo::check_kept(const Step &step, std::size_t index, bool again) {
  using ChangeKind = Step::Change::Kind;
  const Step::Change &change = step.changes[index];
  if ((change.kind != ChangeKind::save && change.kind != ChangeKind::remove) ||
      kept_by_view(step, change.path, again))
    return;
  const std::optional<std::filesystem::path> at = now_at(step, index, change.path, again);
  if (!at)
    return;
  const bool saved = change.kind == ChangeKind::save;
  const bool as_left = saved ? holds(*at, change.after) : !there(*at);
  const bool as_found = change.before ? holds(*at, *change.before) : there(*at) != saved;
  if (again ? !as_found : !as_left)
    fail("{} changed since the line {}, which {} would "
         "lose; nothing changed",
         at->string(),
         line_of(step.line, step.hosted),
         again ? "redo" : "undo");
}

// Where the path of the change at the index is now, past the step's renames between
// them: the later ones, for undo, or the earlier ones taken back, for redo. None when a
// change between saved, removed, made, copied or moved something there, which undo or
// redo takes back or makes before it reaches this one, so that one's check stands for
// this.
std::optional<std::filesystem::path> Undo::now_at(const Step &step,
                                                  std::size_t index,
                                                  std::filesystem::path path,
                                                  bool again) {
  if (again) {
    for (std::size_t at = index; at-- > 0;)
      if (!past(step, at, path, again))
        return std::nullopt;
  } else {
    for (std::size_t at = index + 1; at < step.changes.size(); ++at)
      if (!past(step, at, path, again))
        return std::nullopt;
  }
  return path;
}

// Whether the path gets past the change at the index, moved along when the change renamed
// it or a folder holding it, either way; false when the change put something there: a
// rename's or a copy's new path, or the path it saved, removed or made.
bool Undo::past(const Step &step,
                std::size_t at,
                std::filesystem::path &path,
                bool again) {
  using ChangeKind = Step::Change::Kind;
  const Step::Change &other = step.changes[at];
  if (other.kind == ChangeKind::rename) {
    const std::filesystem::path &from = again ? other.to : other.path;
    const std::filesystem::path &to = again ? other.path : other.to;
    if (const std::optional<std::filesystem::path> moved_to = moved(path, from, to)) {
      path = *moved_to;
      return true;
    }
    return !moved(path, to, to);
  }
  if (other.kind == ChangeKind::copy)
    return !moved(path, other.to, other.to);
  return other.path.lexically_normal() != path.lexically_normal();
}

// Whether the file is there holding the text, as read through the recorded port.
bool Undo::holds(const std::filesystem::path &file, std::string_view text) const {
  std::error_code unread;
  return std::filesystem::is_regular_file(file, unread) &&
         static_cast<FilePort &>(*_recorded).read(file.string()) == text;
}

// Undo removes a copy or a folder made whole, so what it holds that neither the change
// nor a later one of the step made, as a file saved there since, is refused.
void Undo::check_made(const Step &step) const {
  using ChangeKind = Step::Change::Kind;
  for (std::size_t made = 0; made < step.changes.size(); ++made) {
    const Step::Change &change = step.changes[made];
    if (change.kind != ChangeKind::copy && change.kind != ChangeKind::make)
      continue;
    const std::filesystem::path &root =
        change.kind == ChangeKind::copy ? change.to : change.path;
    if (const std::optional<std::filesystem::path> since =
            first_not(root,
                      static_cast<FilePort &>(*_recorded).linked(root.string()),
                      [&](const std::filesystem::directory_entry &entry) {
                        return made_by(step, made, entry);
                      }))
      fail("{} is new or changed since the line {}, and undo would delete it "
           "with {}; nothing changed",
           since->string(),
           line_of(step.line, step.hosted),
           root.string());
  }
}

// Whether the step's change at made brought the entry as it is, or a later change put
// something where it is.
bool Undo::made_by(const Step &step,
                   std::size_t made,
                   const std::filesystem::directory_entry &entry) {
  using ChangeKind = Step::Change::Kind;
  const Step::Change &change = step.changes[made];
  std::error_code unread;
  // One brought with no time, a folder or a link, is the copy's only while it is one
  // still: a file put in its place, as a save by rename over a link does, is a person's.
  const auto brought = change.brought.find(entry.path());
  if (brought != change.brought.end() &&
      (brought->second ? brought->second == entry.last_write_time(unread)
                       : entry.is_symlink(unread) || entry.is_directory(unread)))
    return true;
  return std::ranges::any_of(step.changes | std::views::drop(made + 1),
                             [&](const Step::Change &later) {
                               const bool moved = later.kind == ChangeKind::copy ||
                                                  later.kind == ChangeKind::rename;
                               return later.kind != ChangeKind::remove &&
                                      inside(entry.path(), moved ? later.to : later.path);
                             });
}

// One change to a file taken back, or made again. A hosted view's manifest is the view's,
// written as it comes back. A copy made again brings files written now, which a later
// undo compares with.
void Undo::move_file(Step &step, std::size_t at, bool again) {
  using ChangeKind = Step::Change::Kind;
  FilePort &files = *_recorded;
  Step::Change &change = step.changes[at];
  const std::string path = change.path.string();
  switch (change.kind) {
    case ChangeKind::save:
      if (kept_by_view(step, change.path, again))
        return;
      if (again)
        files.save(path, change.after);
      else
        change.before ? files.save(path, *change.before) : files.remove(path);
      return;
    case ChangeKind::remove:
      if (!again)
        change.before ? files.save(path, *change.before) : files.make(path);
      else if (there(change.path))
        files.remove(path);
      return;
    case ChangeKind::copy:
      if (!again)
        return remove_tree(change.to);
      files.copy(path, change.to.string());
      change.brought = brought_by(change.to, files.linked(change.to.string()));
      return;
    case ChangeKind::rename:
      again ? files.rename(path, change.to.string())
            : files.rename(change.to.string(), path);
      return;
    case ChangeKind::make:
      again ? files.make(path) : remove_tree(change.path);
      return;
  }
}

// Once the changes are back, each folder the line made goes where it is empty, deepest
// first, and each that was there comes back if a delete took it, as the port takes a
// folder its last file leaves.
void Undo::take_folders_back(const Step &step) {
  FilePort &files = *_recorded;
  std::vector<const Step::Folder *> folders;
  for (const Step::Folder &folder : step.folders)
    folders.push_back(&folder);
  std::ranges::sort(folders, std::greater{}, [](const Step::Folder *folder) {
    return std::ranges::distance(folder->path);
  });
  for (const Step::Folder *const folder : folders) {
    std::error_code unread;
    if (!folder->there && std::filesystem::is_directory(folder->path, unread) &&
        std::filesystem::is_empty(folder->path, unread))
      files.remove(folder->path.string());
  }
  for (const Step::Folder *const folder : folders | std::views::reverse)
    if (folder->there && !there(folder->path))
      files.make(folder->path.string());
}

// What a copy or a made folder left, deepest first, through the port, which takes a
// folder its last file leaves. A link goes as itself, never what it leads to: a copy
// brings a link as the link, and what it leads to, as a folder outside the project, is
// none of the copy's.
void Undo::remove_tree(const std::filesystem::path &path) {
  FilePort &files = *_recorded;
  const bool linked = files.linked(path.string());
  // A copy of one file is a file, which no listing reads.
  std::error_code unread;
  if (!linked && std::filesystem::is_directory(path, unread))
    for (std::string name : files.list(path.string())) {
      if (name.ends_with('/'))
        name.pop_back();
      remove_tree(path / name);
    }
  if (there(path))
    files.remove(path.string());
}

// The parts' answers first, the latest first, then the line's own change, and redo the
// other way, as each was recorded from just before it. Within each, the apps first, as
// they host the projects, so a view the line closed is hosted again before its own state
// comes back. A project comes back whole while nothing but its steps changed it; one
// something else changed since, as a node of it by its lines or a person by hand in its
// manifest, and an app's view the line named, as the ide, which holds every desk's
// layout, only in what the step changed; another app's view only in what it hosts. To
// check, each is built and none taken, so one that would not unfold, as an app's view
// brought back item by item never was, refuses before anything changes (A02): each from
// what the record before it of the same view left, as the views are replaced in turn.
void Undo::restore_views(const Step &step, bool again, bool check) {
  std::map<std::string, View, std::less<>> checked;
  std::vector<std::pair<std::string, View>> replaced; // as they were
  for (std::size_t at = 0; at <= step.answers; ++at)
    for (const bool project : {false, true})
      for (const Step::Viewed &viewed : step.views) {
        const View *const found = _views.find(viewed.name);
        if (viewed.answer != (again ? at : step.answers - at) ||
            viewed.project != project || !found || (again && !viewed.after))
          continue;
        const View &to = again ? *viewed.after : viewed.before;
        const View &from = again || !viewed.after ? viewed.before : *viewed.after;
        const auto left = checked.find(viewed.name);
        View back = left != checked.end() ? left->second : *found;
        if (!viewed.whole)
          back.children = to.children;
        else if (!viewed.after || (viewed.project && back == from))
          back = to;
        else
          bring_back(back, to, from, [&](std::string_view item) {
            return stamped(viewed.name, item, viewed.moment);
          });
        if (!check) {
          View was = *found;
          try {
            _views.replace(viewed.name, std::move(back));
          } catch (const std::exception &failure) {
            for (auto &[name, view] : replaced | std::views::reverse)
              _views.replace(name, std::move(view));
            fail("{}; nothing changed", failure.what());
          }
          replaced.emplace_back(viewed.name, std::move(was));
          continue;
        }
        try {
          _views.unfolds(back);
        } catch (const std::exception &failure) {
          fail("{} would leave {} unable to run: {}; nothing changed",
               again ? "redo" : "undo",
               view_named(viewed.name),
               failure.what());
        }
        checked.insert_or_assign(viewed.name, std::move(back));
      }
}

// A manifest a view hosted now holds, which stays hosted on the side undo or redo goes
// to: the view comes back whole and is written, so its file is left to it; the manifest
// of a view the step hosted or let go is a file as any.
bool Undo::kept_by_view(const Step &step, const std::filesystem::path &file, bool again) {
  const std::vector<std::string> &hosting = again ? step.left : step.hosted;
  return std::ranges::any_of(hosting, [&](const std::string &name) {
    const View *const hosted = _views.find(name);
    return hosted && hosted->file.lexically_normal() == file.lexically_normal();
  });
}

} // namespace VP
