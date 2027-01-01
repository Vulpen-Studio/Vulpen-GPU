#pragma once

// A fake of each port a part or the engine reaches, side by side, as the cases build
// their worlds from all of them; each fake answers only what a case set, and names what
// it was asked and could not answer.

#include "baseclasses/Platform.h"
#include "runtime/Commands.h"
#include "runtime/Manifest.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "tools/bench/Shown.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The ports as recorders, for a case that runs code against a port as nodes do: each
// call a port takes is kept as text, which the case shows in its row, and each answer
// comes from what the case set. Only what a case calls is answered; the rest throw,
// naming the call, so a case never runs on an answer it did not choose (A02), or answer
// as a run with nothing of theirs would: NoViews hosts no view, and a ReplyCall's line
// has no arguments and addresses no view.

namespace VP::bench {

// A call no case set an answer for, named with the fake it went to (A02).
[[noreturn]] inline void unanswered(std::string_view fake, std::string_view call) {
  throw std::logic_error(std::format("the bench's {} answers no {}", fake, call));
}

// A node's bind: its params by name, as a manifest sets them, and every name and type the
// node asked for.
class FakeBind final : public Bind {
public:
  std::vector<std::pair<std::string, std::string>> params;
  std::vector<std::string> asked;
  // A node's own files, by the index file handed out, which the cook's file port reads.
  std::vector<std::string> files;
  // The node's folder, which a case sets to its sandbox where the node saves into it.
  std::string folder_path = "/node";
  // Each upload the node asked for, by the index upload_index handed out: its port, its
  // element's size and the room it asked, which the cook's upload bytes are sized by.
  struct Room {
    std::string port;
    std::size_t stride = 0;
    std::uint32_t count = 0;
  };
  std::vector<Room> rooms;
  // The node's invocations, as its manifest counts them, the least room an upload gets.
  std::uint32_t invocations = 1;
  // The node's name, its view's, and the view it runs in, which the cook hands too.
  std::string node_name = "n";
  std::string view_named;
  View in_view;
  // The engine, which a case makes on lavapipe for a node that asks it; none made,
  // refused.
  const Engine *engine_made = nullptr;
  // Each command the node registered, its usage, by the index command handed out; and
  // each value of its pass block, by the order the node first named it, a slot of
  // value_slot bytes each, as the cook's pass block holds them.
  std::vector<std::string> commands;
  std::vector<std::string> values;
  // Where a command registers instead, as at the engine's own port, when a case says so.
  std::function<Command(std::string_view usage, std::string_view help)> registers;
  static constexpr std::size_t value_slot = 16; // a vec4's, the most a value takes

  // A C++ connection's object by port, made when the node or the case first names it, and
  // kept across binds, as the engine keeps it: the case sets an input before a cook and
  // reads an output after.
  template <class T> T &object(std::string_view port) {
    return *static_cast<T *>(made(port, kind_of<T>()));
  }

  // Each usage its own index, kept across binds, so a call tells the commands apart.
  Command command(std::string_view usage, std::string_view help) override {
    if (registers)
      return registers(usage, help);
    asked.push_back(std::format("command {}: {}", usage, help));
    auto found = std::ranges::find(commands, usage);
    if (found == commands.end())
      found = commands.insert(commands.end(), std::string(usage));
    return {static_cast<std::uint32_t>(found - commands.begin())};
  }
  File file(std::string_view path) override {
    asked.push_back(std::format("file {}", path));
    files.emplace_back(path);
    return {static_cast<std::uint32_t>(files.size() - 1)};
  }
  std::string folder() const override {
    return folder_path;
  }
  bool sets(std::string_view name) override {
    return std::ranges::any_of(params,
                               [&](const auto &param) { return param.first == name; });
  }
  std::string name() const override {
    return node_name;
  }
  std::string view_name() const override {
    return view_named;
  }
  const Engine &engine() const override {
    if (!engine_made)
      throw std::logic_error("the bench's bind holds no engine");
    return *engine_made;
  }
  const View &view() const override {
    return in_view;
  }
  bool connected(std::string_view port) override {
    return std::ranges::any_of(in_view.connections, [&](const Connection &connection) {
      return std::ranges::any_of(connection.to, [&](const Endpoint &to) {
        return to.node == node_name && to.port == port;
      });
    });
  }

private:
  std::uint32_t value_offset(std::string_view name, std::string_view type) override {
    asked.push_back(std::format("value {} as {}", name, type));
    auto found = std::ranges::find(values, name);
    if (found == values.end())
      found = values.insert(values.end(), std::string(name));
    return static_cast<std::uint32_t>(static_cast<std::size_t>(found - values.begin()) *
                                      value_slot);
  }
  std::uint32_t readback_index(std::string_view name, const Element &element) override {
    asked.push_back(
        std::format("readback {} of {} bytes {}", name, element.size, element.type));
    return 0;
  }
  std::uint32_t upload_index(std::string_view name,
                             const Element &element,
                             std::uint32_t count) override {
    asked.push_back(std::format(
        "upload {} of {} bytes {}, room {}", name, element.size, element.type, count));
    rooms.push_back({std::string(name), element.size, std::max(count, invocations)});
    return static_cast<std::uint32_t>(rooms.size() - 1);
  }
  std::uint32_t texture_index(std::string_view port, std::string_view pixel) override {
    asked.push_back(std::format("texture {} of {}", port, pixel));
    return 0;
  }
  std::string_view param_text(std::string_view name) override {
    for (const auto &[key, text] : params)
      if (key == name)
        return text;
    return {};
  }
  void param_read_as(std::string_view name, std::string_view type, bool valid) override {
    asked.push_back(std::format("param {} read as {}{}",
                                name,
                                type.empty() ? "a word" : type,
                                valid ? "" : ", refused"));
  }
  void *output_object(std::string_view port, const Kind &kind) override {
    asked.push_back(std::format("output {}", port));
    return made(port, kind);
  }
  const void *input_object(std::string_view port, const Kind &kind) override {
    asked.push_back(std::format("input {}", port));
    return made(port, kind);
  }
  // The type is compared by its name, as typeid gives it, which only the message would
  // show, and differs by compiler.
  void *made(std::string_view port, const Kind &kind) {
    auto found = _objects.find(port);
    if (found == _objects.end())
      found =
          _objects.emplace(std::string(port), std::pair{kind.type, kind.make()}).first;
    else if (std::string_view(found->second.first) != kind.type)
      throw std::logic_error(
          std::format("port {} holds an object of another type", port));
    return found->second.second.get();
  }

  std::map<std::string, std::pair<const char *, Object>, std::less<>> _objects;
};

// The speakers, as a case sets them: the sample frames this frame takes, and what the
// frame before played; what a node adds is kept, in order.
class FakeSound final : public SoundPort {
public:
  std::size_t taken = 0;
  std::vector<float> heard;
  std::vector<float> added;

  std::size_t frames() const override {
    return taken;
  }
  void add(std::span<const float> samples) override {
    added.insert(added.end(), samples.begin(), samples.end());
  }
  std::span<const float> played() const override {
    return heard;
  }
};

// The command port, as a case sets it: each line sent is kept and answered as the case
// sets; nothing else is answered.
class FakeCommands final : public CommandPort {
public:
  std::vector<std::string> sent;
  std::string answer;
  // Each line's answer, where a case gives one by the line, as changing the views as the
  // engine does while the line runs; none given, the one answer.
  std::function<std::string(std::string_view)> answers;
  // The usages the port lists, as a case sets them; none set, it answers none.
  std::optional<std::vector<std::string>> listed;
  // The current view and what the log printed since the frame before, as a case sets
  // them; none set, refused.
  std::optional<std::string> now;
  std::optional<std::vector<Logged>> logged;
  // The views the log was told to keep to last, where a case asks; none set, refused.
  std::optional<std::vector<std::string>> kept;
  // The lines undo could take back, as a case sets them; none set, refused.
  std::optional<std::size_t> steps;
  // Whether the line running can be asked for again, as a case sets it; none set,
  // refused.
  std::optional<bool> again;

  std::string send(std::string_view line) override {
    sent.emplace_back(line);
    return answers ? answers(line) : answer;
  }
  std::string send_unkept(std::string_view line) override {
    sent.push_back(std::format("{} (kept nowhere)", line));
    return answers ? answers(line) : answer;
  }
  std::vector<Usage> usages() const override {
    if (!listed)
      unanswered("commands", "usages");
    std::vector<Usage> usages;
    for (const std::string &usage : *listed)
      usages.push_back({.usage = usage, .help = {}});
    return usages;
  }
  std::span<const Logged> log() const override {
    if (!logged)
      unanswered("commands", "log");
    return *logged;
  }
  void keep_log_to(std::span<const std::string> views) override {
    if (!kept)
      unanswered("commands", "keep_log_to");
    kept.emplace(views.begin(), views.end());
  }
  std::string_view current() override {
    if (!now)
      unanswered("commands", "current");
    return *now;
  }
  std::string send_typed(std::string_view line, std::string_view folder) override {
    return send(std::format("{} (typed at {})", line, folder.empty() ? "." : folder));
  }
  std::size_t done() const override {
    if (!steps)
      unanswered("commands", "done");
    return *steps;
  }
  bool asks_again() const override {
    if (!again)
      unanswered("commands", "asks_again");
    return *again;
  }
  std::string send_piped(std::string_view line, std::string_view folder) override {
    return send(std::format("{} (piped at {})", line, folder.empty() ? "." : folder));
  }
  std::string send_answering(const Asked &asked,
                             std::span<const std::string> lines) override {
    std::string answered;
    for (const std::string &line : lines)
      answered += send(std::format(
          "{} (answering {}{})", line, asked.group, asked.kept ? "" : ", kept nowhere"));
    return answered;
  }
  std::string send_at_terminal(std::string_view line, std::string_view folder) override {
    return send(std::format(
        "{} (typed at {}, at the terminal)", line, folder.empty() ? "." : folder));
  }
};

// The input port, as a case sets it: the frame's events; nothing else is answered.
class FakeInput final : public InputPort {
public:
  std::vector<Event> given;
  // The keys it names, as a case sets them: none set, refused; and whether a window is
  // open, likewise.
  std::vector<std::string> keys;
  std::optional<bool> window;

  std::span<const Event> events() const override {
    return given;
  }
  glm::vec2 pointer() const override {
    unanswered("input", "pointer");
  }
  bool names_key(std::string_view key) const override {
    if (keys.empty())
      unanswered("input", "names_key");
    return std::ranges::find(keys, key) != keys.end();
  }
  std::string clipboard() const override {
    unanswered("input", "clipboard");
  }
  void copy(std::string_view) override {
    unanswered("input", "copy");
  }
  bool windowed() const override {
    if (!window)
      unanswered("input", "windowed");
    return *window;
  }
};

// An event as a row shows it: its kind, down or up, its name, and where it points or
// turns.
template <> struct Shown<Event> {
  static std::string text(const Event &event, Names &) {
    constexpr std::array<std::string_view, 7> kind_words{
        "key", "text", "pointer", "button", "wheel", "focus", "axis"};
    std::string text(kind_words[static_cast<std::size_t>(event.kind)]);
    switch (event.kind) {
      case Event::Kind::key:
      case Event::Kind::button:
      case Event::Kind::focus:
        text += event.down ? " down" : " up";
        break;
      default:
        break;
    }
    if (!event.name.empty())
      text += " " + escaped(event.name);
    if (event.kind == Event::Kind::pointer || event.kind == Event::Kind::axis)
      text += std::format(" ({},{})", number_text(event.at.x), number_text(event.at.y));
    if (event.kind == Event::Kind::wheel)
      text +=
          std::format(" ({},{})", number_text(event.turn.x), number_text(event.turn.y));
    if (event.presses != 0)
      text += std::format(" x{}", event.presses);
    return text;
  }
};

// A node's cook: the frame's index, size and clock as the case sets them, every line the
// node logs and image it uploads, the file port, speakers, commands and input the case
// hands it, the bytes of each upload the bind sized, the view its bind runs in and the
// views by name the case sets, as they are and unfolded, the ports it leaves unread, its
// pass block, the bytes its readback holds, and where the pointer went.
class FakeCook final : public Cook {
public:
  std::uint64_t frame = 0;
  glm::uvec2 size{};
  double clock = 0;
  FilePort *file_port = nullptr;
  SoundPort *sound_port = nullptr;
  CommandPort *command_port = nullptr;
  InputPort *input_port = nullptr;
  // Each upload's room, as the bind sized it, zeroed as the engine makes it; and how many
  // elements the node wrote last, its used length.
  std::vector<FakeBind::Room> rooms;
  std::vector<std::vector<std::byte>> written;
  std::vector<std::size_t> used;
  mutable std::vector<std::string> said;
  // An image's index, size and levels, and its bytes' count and hash, an upload each.
  std::vector<std::string> uploads;
  // The view the node runs in, its bind's; each port it said it reads none of this
  // frame; and its pass block's bytes, as large as a case makes them.
  const View *in_view = nullptr;
  std::vector<std::string> unread_ports;
  std::vector<std::byte> pass;
  // The views a name finds, "" the top one, as a case sets them: none set, refused; a
  // name none holds finds none.
  std::map<std::string, View, std::less<>> views;
  // Where it finds the views instead, as lines leave them, when a case says so.
  ViewLookup *lookup = nullptr;
  // What the GPU wrote to the node's readback the frame before, as a case sets it; none
  // set, refused.
  std::optional<std::vector<std::byte>> readback;
  // Each view's costs and ports by its name, as a case sets them: none set, refused; each
  // pointer handed to a view, as a line, and how often the node held it; and the images
  // uploaded, which an empty one is none of.
  std::map<std::string, std::vector<Cost>, std::less<>> view_costs;
  std::map<std::string, std::vector<NodePort>, std::less<>> view_ports;
  // The slot preview hands an image, by view:node.port, and each one asked, in order.
  std::map<std::string, std::uint32_t, std::less<>> previews;
  std::vector<std::string> previewed;
  std::vector<std::string> handed;
  std::size_t held = 0;
  std::set<std::uint32_t> filled;
  // The views a name finds as the next frame runs them, as a case sets them: none set,
  // refused; a name none holds finds none.
  std::map<std::string, View, std::less<>> unfolded_views;
  // Whether the run before ended some other way than by itself, as a case sets it, and
  // the crash its log reports; none for a run that left no report.
  bool crashed = false;
  std::optional<CrashBefore> crash;
  // What preview_alone hands a node drawn alone, by view:node, which preview's list of
  // asks names with its size and lender; none for one a case gives none, as while no
  // frame drew it yet.
  std::map<std::string, Alone, std::less<>> drawn_alone;
  // Where each file the node opens as it cooks goes, by its index, as the case's file
  // port lists a node's files; none set, refused.
  std::vector<std::string> *opened = nullptr;

  std::uint64_t index() const override {
    return frame;
  }
  glm::uvec2 resolution() const override {
    return size;
  }
  void log(Level level, std::string_view text) const override {
    said.push_back(
        std::format("{}: {}", level_names[static_cast<std::size_t>(level)], text));
  }
  double seconds() const override {
    return clock;
  }
  FilePort &files() override {
    if (!file_port)
      throw std::logic_error("the bench's cook hands no file port");
    return *file_port;
  }
  void hold(std::string_view) override {
    unanswered("cook", "hold");
  }
  CommandPort &commands() override {
    if (!command_port)
      unanswered("cook", "commands");
    return *command_port;
  }
  InputPort &input() override {
    if (!input_port)
      unanswered("cook", "input");
    return *input_port;
  }
  TerminalPort &terminal() override {
    unanswered("cook", "terminal");
  }
  SoundPort &sound() override {
    if (!sound_port)
      unanswered("cook", "sound");
    return *sound_port;
  }
  // The slot a case gives an image of another view, by "view:node.port"; none for one it
  // gives none, as for no such image.
  std::optional<std::uint32_t> preview(std::string_view view,
                                       std::string_view image) override {
    previewed.push_back(std::format("{}:{}", view, image));
    const auto found = previews.find(std::format("{}:{}", view, image));
    return found == previews.end() ? std::nullopt : std::optional(found->second);
  }
  const View &view() const override {
    if (!in_view)
      unanswered("cook", "view");
    return *in_view;
  }
  const View *view(std::string_view name) const override {
    if (lookup)
      return lookup->find(name);
    if (views.empty())
      unanswered("cook", "view of a name");
    const auto found = views.find(name);
    return found == views.end() ? nullptr : &found->second;
  }
  const View *unfolded(std::string_view name) const override {
    if (lookup)
      return lookup->unfolded(name);
    if (unfolded_views.empty())
      unanswered("cook", "unfolded");
    const auto found = unfolded_views.find(name);
    return found == unfolded_views.end() ? nullptr : &found->second;
  }
  std::span<const Cost> costs(std::string_view name) const override {
    if (view_costs.empty())
      unanswered("cook", "costs");
    const auto found = view_costs.find(name);
    return found == view_costs.end() ? std::span<const Cost>() : found->second;
  }
  void hold_pointer() override {
    ++held;
  }
  std::span<const NodePort> ports(std::string_view name) const override {
    if (view_ports.empty())
      unanswered("cook", "ports");
    const auto found = view_ports.find(name);
    return found == view_ports.end() ? std::span<const NodePort>() : found->second;
  }
  void hand_pointer(std::string_view view, glm::vec2 at, glm::vec2 extent) override {
    handed.push_back(std::format("{} at ({} {}) size ({} {})",
                                 view,
                                 number_text(at.x),
                                 number_text(at.y),
                                 number_text(extent.x),
                                 number_text(extent.y)));
  }
  void unread(std::string_view port) override {
    unread_ports.emplace_back(port);
  }

private:
  std::span<std::byte> block() override {
    if (pass.empty())
      unanswered("cook", "pass block");
    return pass;
  }
  std::span<const std::byte> readback_bytes(std::uint32_t) const override {
    if (!readback)
      unanswered("cook", "readback");
    return *readback;
  }
  // As the engine: refused past the room, which upload<T>(port, count) sized.
  std::span<std::byte> upload_bytes(std::uint32_t index,
                                    std::optional<std::size_t> count) override {
    if (index >= rooms.size())
      unanswered("cook", "upload of an index never handed out");
    const FakeBind::Room &room = rooms[index];
    if (count > room.count)
      throw std::runtime_error(std::format("the operator writes {} elements of {}, which "
                                           "holds {}; upload<T>(port, count) makes room",
                                           *count,
                                           room.port,
                                           room.count));
    used[index] = count.value_or(room.count);
    return std::span(written[index]).first(used[index] * room.stride);
  }
  void upload_image(std::uint32_t index,
                    std::span<const std::byte> bytes,
                    glm::uvec2 extent) override {
    upload_levels(index, bytes, extent, 1);
  }
  bool image_empty(std::uint32_t index) const override {
    return !filled.contains(index);
  }
  void upload_levels(std::uint32_t index,
                     std::span<const std::byte> bytes,
                     glm::uvec2 extent,
                     std::uint32_t levels) override {
    filled.insert(index);
    const std::string_view text(reinterpret_cast<const char *>(bytes.data()),
                                bytes.size());
    uploads.push_back(std::format("image {} {}x{}, {} levels, {} bytes #{:08x}",
                                  index,
                                  extent.x,
                                  extent.y,
                                  levels,
                                  bytes.size(),
                                  hash_of(text) >> 32));
  }
  bool crashed_before() const override {
    return crashed;
  }
  const CrashBefore *crash_before() const override {
    return crash ? &*crash : nullptr;
  }
  // As many as the views the case looks up say; none without them.
  std::uint64_t image_asks(std::string_view view) const override {
    return lookup ? lookup->image_asks(view) : 0;
  }
  Alone preview_alone(std::string_view view,
                      std::string_view node,
                      glm::uvec2 extent,
                      std::string_view lender) override {
    previewed.push_back(std::format(
        "{}:{} alone at {}x{} by {}", view, node, extent.x, extent.y, lender));
    const auto found = drawn_alone.find(std::format("{}:{}", view, node));
    return found == drawn_alone.end() ? Alone{} : found->second;
  }
  File file(std::string_view path) override {
    if (!opened)
      throw std::logic_error(std::format("the bench's cook opens no file, as {}", path));
    auto found = std::ranges::find(*opened, path);
    if (found == opened->end())
      found = opened->insert(opened->end(), std::string(path));
    return {static_cast<std::uint32_t>(found - opened->begin())};
  }
  // Kept as asked: the engine's own Cooker holds each to its node's count.
  void dispatch(std::uint32_t invocations) override {
    dispatched.push_back(invocations);
  }

public:
  std::vector<std::uint32_t> dispatched; // each run a cook asked for, in order
};

// The file port over the files themselves, by absolute path, as Ports gives a line them:
// each call through the engine's own Files, so what a step changes is on disk. A node's
// own files are those its bind named, by the index it handed out; the version of each is
// the case's, moved on as an edit on disk would.
class SandboxFiles : public FilePort {
public:
  std::vector<std::string> node_files;
  std::vector<std::uint64_t> versions;
  // What a view's save dropped, as Ports logs it.
  std::vector<std::string> dropped;
  // What lines moved the frame before, as a case sets it.
  std::vector<Moved> moves;

  std::string_view text(File file) override {
    _text = Files::text(node_file(file));
    return _text;
  }
  // A node's own file, written whole as Ports saves it: its version moves on.
  void save(File file, std::string_view text) override {
    Files::save(node_file(file), text);
    if (versions.size() <= file.index)
      versions.resize(file.index + 1);
    ++versions[file.index];
  }
  // As Ports reads one: a folder, or a file not there, has no size, and is refused.
  std::string read(std::string_view file) override {
    std::error_code gone;
    if (!std::filesystem::is_regular_file(file, gone))
      throw std::runtime_error(std::format("{}: cannot be read", file));
    return Files::text(file);
  }
  void save(std::string_view file, std::string_view text) override {
    Files::save(file, text);
  }
  void remove(std::string_view file) override {
    Files::remove(file);
  }
  std::vector<std::string> list(std::string_view folder) override {
    std::vector<std::string> names;
    std::error_code gone;
    for (const auto &entry : std::filesystem::directory_iterator(folder, gone))
      names.push_back(entry.path().filename().string() +
                      (entry.is_directory(gone) ? "/" : ""));
    std::ranges::sort(names);
    return names;
  }
  void copy(std::string_view from, std::string_view to) override {
    Files::copy(from, to);
  }
  void rename(std::string_view from, std::string_view to) override {
    Files::rename(from, to);
  }
  // As Ports saves one: the view as its manifest, at the file.
  void save(const View &view, std::string_view file) override {
    View moved = view;
    moved.file = file;
    for (std::string &line : Manifest::save(moved))
      dropped.push_back(std::move(line));
  }
  // As Ports reads one: loaded, each node's files listed from its folder, and unfolded,
  // a recipe's uses from the recipes' folder its path is in (Manifest::root).
  View manifest(std::string_view file) override {
    Recipes recipes;
    return Manifest::flatten(as_written(file), recipes);
  }
  void make(std::string_view folder) override {
    Files::make(folder);
  }
  std::span<const Moved> moved() const override {
    return moves;
  }
  std::uint64_t version(File file) override {
    node_file(file);
    return file.index < versions.size() ? versions[file.index] : 0;
  }
  std::string first_bytes(std::string_view file, std::size_t most) override {
    return read(file).substr(0, most);
  }
  bool linked(std::string_view path) override {
    return Files::linked(path);
  }
  View as_written(std::string_view file) override {
    View view = Manifest::load(std::filesystem::path(file));
    Manifest::refresh(view);
    return view;
  }

private:
  const std::string &node_file(File file) const {
    if (file.index >= node_files.size())
      throw std::logic_error("the bench's files open no node's file of that index");
    return node_files[file.index];
  }

  std::string _text; // what text handed out last, which the view it returned reads
};

// The programs a node starts, a line each, its words after it; the one a case names
// missing refused, as the engine refuses a program the PATH lacks.
class FakeProcesses final : public ProcessPort {
public:
  std::vector<std::string> started;
  std::string missing;

  void start(std::string_view program, std::span<const std::string> arguments) override {
    if (program == missing)
      throw std::runtime_error(std::format("{} is not on the PATH", program));
    std::string line(program);
    for (const std::string &argument : arguments)
      line += " " + argument;
    started.push_back(std::move(line));
  }
};

// A command's call as a case makes it: the command a node registered and its words, the
// view it addresses and its costs, the views by name, the view unfolded, and the ports a
// case hands it; each reply and each name kept. A port a case hands none of refused.
class FakeCall final : public Call {
public:
  Command running{};
  std::vector<std::string> words;
  std::vector<std::string> replies;
  std::vector<std::string> kept;
  View addressed;
  // The name it addresses its view by, among views, which then is that very view, as the
  // engine hands it; none set, the one above.
  std::optional<std::string> addresses;
  std::vector<Cost> addressed_costs;
  std::vector<NodePort> addressed_ports; // none set, a view that binds no port
  View unfolded_view;
  std::map<std::string, View, std::less<>> views;
  CommandPort *command_port = nullptr;
  FilePort *file_port = nullptr;
  ProcessPort *process_port = nullptr;
  std::filesystem::path from; // where the line was typed; none set, a path as typed
  Asked running_for;          // what asked() hands, as the line's group

  bool is(Command command) const override {
    return command.index == running.index;
  }
  std::span<const std::string_view> arguments() const override {
    _arguments.assign(words.begin(), words.end());
    return _arguments;
  }
  void reply(std::string_view text) override {
    replies.emplace_back(text);
  }
  CommandPort &commands() override {
    if (!command_port)
      unanswered("call", "commands");
    return *command_port;
  }
  const View &view() const override {
    return addresses ? views.at(*addresses) : addressed;
  }
  const View *view(std::string_view name) const override {
    const auto found = views.find(name);
    return found == views.end() ? nullptr : &found->second;
  }
  std::span<const Cost> costs() const override {
    return addressed_costs;
  }
  FilePort &files() override {
    if (!file_port)
      unanswered("call", "files");
    return *file_port;
  }
  ProcessPort &processes() override {
    if (!process_port)
      unanswered("call", "processes");
    return *process_port;
  }
  const View &unfolded() const override {
    return unfolded_view;
  }
  std::string resolved(std::string_view path) const override {
    return from.empty() ? std::string(path) : (from / path).lexically_normal().string();
  }
  std::span<const NodePort> ports() const override {
    return addressed_ports;
  }
  void keep_name(std::size_t at, std::string_view name) override {
    kept.push_back(std::format("{} at {}", name, at));
  }
  void no_step() override {
    kept.emplace_back("no step");
  }
  Asked asked() override {
    return running_for;
  }

private:
  mutable std::vector<std::string_view> _arguments; // what arguments handed out last
};

class NoProcesses final : public ProcessPort {
public:
  void start(std::string_view program, std::span<const std::string>) override {
    throw std::logic_error(std::format("the bench starts no program, as {}", program));
  }
};

// Views as none are hosted: a step changes files alone. A fake that hosts some derives
// from it, overriding what its case asks of them.
class NoViews : public ViewLookup {
public:
  explicit NoViews(FilePort &files) : _files(files) {}
  virtual ~NoViews() = default;
  const View *find(std::string_view) override {
    return nullptr;
  }
  const View *unfolded(std::string_view) override {
    return nullptr;
  }
  std::uint64_t image_asks(std::string_view) override {
    return 0;
  }
  std::span<const Cost> costs(std::string_view) override {
    return {};
  }
  std::span<const NodePort> ports(std::string_view) override {
    return {};
  }
  void write(std::string_view) override {}
  bool unread(std::string_view) override {
    return false;
  }
  std::vector<std::string> names() override {
    return {};
  }
  std::vector<std::string> unkept(std::string_view) override {
    return {};
  }
  void put_back(std::string_view) override {}
  void replace(std::string_view, View) override {}
  void unfolds(const View &) override {}
  std::optional<std::string> host_of(std::string_view) override {
    return std::nullopt;
  }
  std::vector<std::string> beside(std::string_view) override {
    return {};
  }
  std::string check(std::string_view, const View &) override {
    return {};
  }
  void begin_step(std::string_view, std::string_view) override {}
  std::string end_step(std::optional<Groups>) override {
    return {};
  }
  void drop_step() override {}
  void join_step(std::size_t) override {}
  FilePort &files() override {
    return _files;
  }
  std::size_t done(std::string_view) const override {
    return 0;
  }
  bool played() override {
    return true; // as Views answers with none hosted: no app among them
  }
  std::optional<std::uint32_t>
  preview(std::string_view, std::string_view, std::string_view) override {
    return std::nullopt; // as Views answers with none hosted
  }
  Alone preview_alone(std::string_view,
                      std::string_view,
                      std::string_view,
                      std::string_view,
                      glm::uvec2,
                      std::string_view) override {
    return {}; // as Views answers with none hosted
  }

private:
  FilePort &_files;
};

// A command's call that keeps what it answers; nothing else is asked of it.
class ReplyCall final : public Call {
public:
  std::vector<std::string> replies;

  bool is(Command) const override {
    return false;
  }
  std::span<const std::string_view> arguments() const override {
    return {};
  }
  void reply(std::string_view text) override {
    replies.emplace_back(text);
  }
  CommandPort &commands() override {
    throw std::logic_error("the bench's call sends no line");
  }
  const View &view() const override {
    throw std::logic_error("the bench's call addresses no view");
  }
  const View *view(std::string_view) const override {
    return nullptr;
  }
  std::span<const Cost> costs() const override {
    return {};
  }
  FilePort &files() override {
    throw std::logic_error("the bench's call reaches no files");
  }
  ProcessPort &processes() override {
    throw std::logic_error("the bench's call starts no program");
  }
  const View &unfolded() const override {
    throw std::logic_error("the bench's call addresses no view");
  }
  std::string resolved(std::string_view path) const override {
    return std::string(path);
  }
  std::span<const NodePort> ports() const override {
    return {};
  }
  void keep_name(std::size_t, std::string_view) override {}
  void no_step() override {}
  Asked asked() override {
    return {};
  }
};

// A part's operator as its node runs it: bound by the fake bind with the params given,
// then cooked by the fake cook; between, a case sets its inputs and frame, and after,
// reads its outputs.
template <class Part> class Running {
public:
  FakeBind bind;
  FakeCook cook;
  // The node's own files, as its bind named them; the case hands the cook them.
  SandboxFiles files;

  explicit Running(std::vector<std::pair<std::string, std::string>> params = {}) {
    bind.params = std::move(params);
  }
  void bound() {
    static_cast<Operator &>(_part).bind(bind);
    files.node_files = bind.files;
    cook.pass.resize(
        std::max(cook.pass.size(), bind.values.size() * FakeBind::value_slot));
    cook.in_view = &bind.in_view;
    cook.rooms = bind.rooms;
    cook.written.resize(bind.rooms.size());
    cook.used.resize(bind.rooms.size());
    for (std::size_t index = 0; index < bind.rooms.size(); ++index)
      cook.written[index].resize(bind.rooms[index].stride * bind.rooms[index].count);
  }
  void cooked() {
    static_cast<Operator &>(_part).cook(cook);
  }
  void called(FakeCall &call) {
    static_cast<Operator &>(_part).command(call);
  }
  // Its operator, as the port hands a command it registered there to it.
  CommandHandler &handler() {
    return _part;
  }
  // A value of its pass block, by name, as its cook set it last.
  template <class T> T value(std::string_view name) const {
    const auto found = std::ranges::find(bind.values, name);
    if (found == bind.values.end())
      throw std::logic_error(std::format("the node named no value {}", name));
    T value{};
    std::memcpy(&value,
                cook.pass.data() + static_cast<std::size_t>(found - bind.values.begin()) *
                                       FakeBind::value_slot,
                sizeof value);
    return value;
  }
  template <class T> T &port(std::string_view name) {
    return bind.object<T>(name);
  }

private:
  Part _part;
};

} // namespace VP::bench
