// How a schedule binds and cooks its nodes' operators. It runs past 1200 lines (CPP12):
// the Bind and the Cook an operator reaches are two classes of the schedule's, each whole
// in one place, beside the binds and the cooks that hand them to a node.
#include "runtime/Schedule.h"

#include "runtime/Bound.h"

#include "baseclasses/Fail.h"
#include "baseclasses/Passes.h"
#include "baseclasses/Platform.h"
#include "runtime/Commands.h"
#include "runtime/Modules.h"
#include "runtime/Ports.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace VP {

namespace {

// "And he is before all things, and by him all things consist." Colossians 1:17

// Views own their copies (V03), so the build names a node's module "view/folder".
std::string module_of(const View &view, const Node &node) {
  return std::format("{}/{}", view.name, node.module.generic_string());
}

// What its C++ asked of its dispatch goes, so it runs once, over its invocations.
void forget_runs(Bound &bound) {
  if (!bound.runs)
    return;
  bound.runs->groups.clear();
  bound.runs->asked = false;
}

// A buffer's element as the node's C++ holds it. A struct both languages read from one
// header goes by its name alone, the last word code spells it by, as its shader names
// it, so another struct of the same size is refused too.
Field written_field(std::string_view port, const Element &element) {
  Field field = element_field(port, element);
  if (element.named) {
    const std::string spelled = type_name(element.named);
    field.type = spelled.substr(spelled.rfind(':') + 1);
  }
  return field;
}

// The node whose log word holds for a node (V09): the loudest of its own and those of the
// nodes it is inside, so a group sets the level of all it holds, and a node inside only
// raises it, as ui at info holds ui.panel at info or louder; none for no word, the
// process level then holding. A word that names no level counts as none here, and its
// own node names it. leveled: the view's nodes whose word names a level, a few, so each
// node looks through those alone.
const Node *loudest_log(std::span<const Node *const> leveled, std::string_view name) {
  const Node *loudest = nullptr;
  const auto rank = [](const Node &node) { // of two as loud, the inner one
    return std::pair(*level_named(node.log), node.name.size());
  };
  for (const Node *const node : leveled) {
    const std::string_view holder = node->name;
    if (name.starts_with(holder) &&
        (name.size() == holder.size() || name[holder.size()] == '.') &&
        (!loudest || rank(*node) > rank(*loudest)))
      loudest = node;
  }
  return loudest;
}

// The level a node logs at, and whether its box shows its warnings, which only a word
// keeps off it: the process level alone hides none there. A quieter word of its own
// would count for nothing unsaid (A02).
void take_log(Bound &bound, std::span<const Node *const> leveled, const Node &node) {
  const Node *const loudest = loudest_log(leveled, node.name);
  if (!loudest)
    return;
  bound.log = *level_named(loudest->log);
  bound.quiet = bound.log < Level::warn;
  if (loudest->name != node.name && level_named(node.log))
    bound.warnings.push_back(std::format("log = {} counts for nothing inside {} at "
                                         "log = {}: a node inside another only raises "
                                         "its level",
                                         node.log,
                                         loudest->name,
                                         loudest->log));
}

// Whether a view's nodes wait for a live build that has not made their code yet: a view
// this one hosts, in a run with one. The start view fails loud as ever. One
// branch each, so a build with no live build has no code it never reaches.
bool waits_for_build([[maybe_unused]] std::string_view view) {
  if constexpr (VP_LIVE) {
    return !view.empty();
  } else {
    return false;
  }
}

// Whether the build has yet to make some of a node's code, its module or a shader's
// SPIR-V: all of it for a node of a project loaded before it was ever built, or a file
// new beside what it built, as a .geom new beside a draw's .vert and .frag.
bool unbuilt(const Node &node,
             const std::string &module,
             const std::filesystem::path &folder,
             const Modules &modules) {
  if (runs_operator(node) && !modules.built(module, folder))
    return true;
  return std::ranges::any_of(node.files, [&](const std::string &file) {
    std::error_code unread;
    return std::ranges::any_of(stages,
                               [&](auto stage) { return file.ends_with(stage); }) &&
           !std::filesystem::exists(spirv_of(folder, file), unread);
  });
}

// Whether a C++ file of the node was saved since the build wrote its module, as a pull
// into a project's repository of its own does while no vulpen runs.
bool older_than_its_code(const Node &node,
                         const std::string &module,
                         const std::filesystem::path &folder,
                         const Modules &modules) {
  const std::optional<std::filesystem::file_time_type> written =
      modules.written(module, folder);
  return written && std::ranges::any_of(node.files, [&](const std::string &file) {
           std::error_code unread;
           const auto saved =
               std::filesystem::last_write_time(node.folder / file, unread);
           return file.ends_with(".cpp") && !unread && saved > *written;
         });
}

// What a shader includes, as the list its compile wrote beside its SPIR-V names it, after
// the SPIR-V and the shader itself, a blank in a name behind a backslash; none where a
// build wrote no list.
std::vector<std::filesystem::path> included_by(const std::filesystem::path &spirv) {
  const std::string text =
      Files::text(std::filesystem::path(spirv).replace_extension(".d"));
  std::vector<std::filesystem::path> files;
  std::string name;
  for (std::size_t at = 0; at <= text.size(); ++at) {
    const char next = at < text.size() ? text[at] : '\n';
    if (next == '\\' && at + 1 < text.size() && text[at + 1] == ' ')
      name += text[++at];
    else if (next != ' ' && next != '\n' && next != '\r')
      name += next;
    else if (!name.empty())
      files.emplace_back(std::exchange(name, {}));
  }
  files.erase(files.begin(),
              files.begin() + std::min<std::ptrdiff_t>(std::ssize(files), 2));
  return files;
}

// The first file a shader of the node includes that changed since the build compiled the
// shader, as a pull brings one while the project is not hosted, the engine's own header
// or a contract: the build compiles it again by the same rule. Empty for none.
std::filesystem::path newer_than_its_shader(const Node &node,
                                            const std::filesystem::path &folder) {
  for (const std::string &file : node.files) {
    if (std::ranges::none_of(stages, [&](auto stage) { return file.ends_with(stage); }))
      continue;
    const std::filesystem::path spirv = spirv_of(folder, file);
    std::error_code unread;
    const auto built = std::filesystem::last_write_time(spirv, unread);
    if (unread)
      continue;
    for (const std::filesystem::path &included : included_by(spirv))
      if (const auto saved = std::filesystem::last_write_time(included, unread);
          !unread && saved > built)
        return included;
  }
  return {};
}

// The node's folder in the folder the build made all of its view from last, as the view's
// mirror names it, where that is another folder than the node's own, as a second checkout
// of one repository is; empty where it is the node's own, or no build said which.
std::filesystem::path built_elsewhere(const Node &node,
                                      const std::filesystem::path &mirror) {
  const std::string text = Files::text(mirror / VP_BUILT_FROM_FILE);
  const std::filesystem::path from(text.substr(0, text.find_first_of("\r\n")));
  std::error_code unread;
  if (from.empty() || !std::filesystem::exists(node.folder, unread) ||
      std::filesystem::equivalent(from / node.module, node.folder, unread))
    return {};
  return from / node.module;
}

// The shader a line declaring a port of a node writes it into, from the view's folder, as
// a person's prompt at the project's top types it: a whole draw's .frag, which samples,
// else its first.
std::string declaring_shader(const View &view, const Bound &node) {
  const auto sampling =
      std::ranges::find_if(node.shaders_named, [](const std::string &file) {
        return file.ends_with(fragment_stage);
      });
  return (folder_in(view, node.node->name) /
          (sampling != node.shaders_named.end() ? *sampling : node.shaders_named.front()))
      .generic_string();
}

// What makes a connection's end a port of its node where the end names none it writes,
// or reads, the line's own mistake: a port its code declares nothing for yet, which the
// line declaring it in the type the other end takes writes, connect declare for a reader
// of an image or a buffer, or in a node's C++ of a C++ object, param declare for an Image
// a dispatch stores into; or a reader named first, as the writer goes first, the line
// that names the two the other way round. Empty where neither is known, as for a draw,
// which writes no Image, or for a node with ports that way already, whose list names the
// one likely meant.
std::string end_fix(std::span<const NodePort> ports,
                    const View &view,
                    const Connection &connection,
                    const Endpoint &end,
                    const Bound &node) {
  const auto port_of = [&](const Endpoint &at) -> const NodePort * {
    const auto found = std::ranges::find_if(ports, [&](const NodePort &port) {
      return port.kind != "value" && port.node == at.node && port.name == at.port;
    });
    return found == ports.end() ? nullptr : &*found;
  };
  const bool writes = &end == &connection.from;
  const Endpoint *const other = !writes                 ? &connection.from
                                : connection.to.empty() ? nullptr
                                                        : &connection.to.front();
  const NodePort *const port = port_of(end);
  const bool none_that_way =
      (writes || node.optional_inputs.empty()) &&
      std::ranges::none_of(ports, [&](const NodePort &each) {
        return each.node == end.node && each.kind != "value" && each.writes == writes;
      });
  const NodePort *const known = other && !other->view() ? port_of(*other) : nullptr;
  const auto cpp = std::ranges::find_if(
      node.node->files, [](const std::string &file) { return file.ends_with(".cpp"); });
  if (!port && none_that_way && !writes && known && known->kind == "object" &&
      known->writes && cpp != node.node->files.end())
    return std::format("{} has no port {} yet: connect declare {} {} {} declares it and "
                       "connects them",
                       end.node,
                       end.port,
                       other->text(),
                       (folder_in(view, node.node->name) / *cpp).generic_string(),
                       end.port);
  if (!port && none_that_way &&
      (writes ? holds_stage(*node.node, compute_stage) : !node.shaders_named.empty())) {
    const bool image = other && (other->view() || (known && known->kind == "image"));
    const bool buffer = known && known->kind == "buffer" && known->writes;
    if (writes && image)
      return std::format("{} has no port {} yet: param declare {} {} {} declares it",
                         end.node,
                         end.port,
                         declaring_shader(view, node),
                         image_type,
                         end.port);
    if (!writes && (image || buffer) && !is_fragment(*node.node))
      return std::format("{} has no port {} yet: connect declare {} {} {} declares it "
                         "and connects them",
                         end.node,
                         end.port,
                         other->text(),
                         declaring_shader(view, node),
                         end.port);
    return image ? std::format("{} has no port {} yet: declare {} {}; in its pass block",
                               end.node,
                               end.port,
                               writes ? image_type : texture_type,
                               end.port)
                 : std::format("{} has no port {} yet: declare it in its pass block",
                               end.node,
                               end.port);
  }
  const std::string reader = end.text();
  if (port && writes && other && connection.to.size() == 1 &&
      std::ranges::find(port->alike, other->text()) != port->alike.end())
    return std::format("connection {}: {} is a port its node reads, not one it writes: "
                       "the writer goes first, {}",
                       connection.name,
                       reader,
                       joining(view, other->text(), std::span(&reader, 1)));
  return {};
}

// A node's ports as its bind listed them: the params it reads, or the rest.
std::vector<const NodePort *>
listed_ports(std::span<const NodePort> ports, std::string_view node, bool values) {
  std::vector<const NodePort *> listed;
  for (const NodePort &port : ports)
    if (port.node == node && (port.kind == "value") == values)
      listed.push_back(&port);
  return listed;
}

// The ports' names, as a refusal lists them; none for none.
std::string port_names(std::span<const NodePort *const> ports) {
  std::string text;
  for (const NodePort *const port : ports)
    text.append(text.empty() ? "" : ", ").append(port->name);
  return text.empty() ? std::string("none") : text;
}

} // namespace

// Resolves an operator's names against its node while it binds. A name that does not
// fit becomes one of the node's errors, and the operator gets a harmless handle.
class Schedule::Binder final : public Bind {
public:
  Binder(Schedule &schedule, Bound &bound, Schedule *replaced)
      : _schedule(schedule), _bound(bound), _replaced(replaced),
        _commands(schedule._wiring.commands), _ports(schedule._wiring.ports) {}

  Command command(std::string_view usage, std::string_view help) override {
    try {
      const Command command = _bound.commands.emplace_back(_commands.add(
          usage,
          help,
          *_bound.op,
          Primitive::no,
          _schedule._project ? std::optional<std::string_view>(_schedule._name)
                             : std::nullopt,
          true));
      _bound.settled.commands.push_back({command, std::string(usage), std::string(help)});
      return command;
    } catch (const std::runtime_error &failure) {
      _bound.errors.emplace_back(failure.what());
      return {};
    }
  }
  File file(std::string_view path) override {
    const std::filesystem::path named(path);
    try {
      return _bound.files.emplace_back(
          _ports.open(named.is_relative() ? _bound.node->folder / named : named));
    } catch (const std::runtime_error &failure) {
      _bound.errors.emplace_back(failure.what());
      return {};
    }
  }
  std::string folder() const override {
    return _bound.node->folder.string();
  }
  std::string name() const override {
    return _bound.node->name;
  }
  std::string view_name() const override {
    return _schedule._name;
  }
  const Engine &engine() const override {
    return _schedule._wiring.engine;
  }
  const View &view() const override {
    _bound.asked_view = true;
    _bound.ports_follow = true;
    return _schedule._view;
  }
  // A part may lean on binding again at each edit, as a switch that then finds the half
  // with the keys anew, so asking after one port binds as reading the view does.
  bool connected(std::string_view port) override {
    _bound.asked_view = true;
    _bound.optional_inputs.emplace_back(port);
    const Connection *const joined = _schedule.connection_of(_bound.node->name, port);
    return joined && std::ranges::any_of(joined->to, [&](const Endpoint &to) {
             return to.node == _bound.node->name && to.port == port;
           });
  }

private:
  std::uint32_t value_offset(std::string_view name, std::string_view type) override {
    const Field *const field = _bound.field(name);
    if (!field && _bound.shaders_unread())
      return 0;
    if (!field || field->buffer()) {
      _bound.errors.push_back(std::format(
          "the operator sets {}, which the shader's pass block does not hold as a value",
          name));
      return 0;
    }
    if (field->type != type) {
      _bound.errors.push_back(
          std::format("the operator sets {} as {}, but the shader declares {}",
                      name,
                      with_article(type),
                      with_article(field->type)));
      return 0;
    }
    _bound.set_by_operator.emplace(name);
    return field->offset;
  }

  std::uint32_t readback_index(std::string_view name, const Element &element) override {
    const Field *const field = _bound.field(name);
    if (field && field->buffer())
      check_element(*field, "reads", element);
    else if (field || !_bound.shaders_unread())
      _bound.errors.push_back(std::format(
          "the operator reads back {}, which is not a buffer of its shader", name));
    _bound.readbacks.emplace_back(name);
    return static_cast<std::uint32_t>(_bound.readbacks.size() - 1);
  }

  // A buffer of its shaders, which they declare readonly, as only the operator writes it;
  // or, given room, a port no shader of the node holds, which a connection takes to
  // another node's shader, whose struct check_connections holds it to.
  std::uint32_t upload_index(std::string_view name,
                             const Element &element,
                             std::uint32_t count) override {
    const Field *const field = _bound.field(name);
    Field written = written_field(name, element);
    if (!field && count == 0 && !_bound.shaders_unread())
      _bound.errors.push_back(
          std::format("the operator writes {}, which no shader of its node holds; give "
                      "it room, node.upload<T>(\"{}\", count), for a connection to take "
                      "to another node's shader",
                      name,
                      name));
    else if (field && !field->buffer())
      _bound.errors.push_back(std::format(
          "the operator writes {}, which is not a buffer of its shader", name));
    else if (field && field->access != Access::read)
      _bound.errors.push_back(std::format(
          "the operator writes {}, which its shader writes too; declare it readonly",
          name));
    else if (field)
      check_element(*field, "writes", element);
    _bound.uploads.push_back({.port = std::string(name),
                              .count = count,
                              .stride = static_cast<std::uint32_t>(element.size),
                              .element = std::move(written)});
    return static_cast<std::uint32_t>(_bound.uploads.size() - 1);
  }

  // The node's own Texture, or a port a connection takes to another node's. A format
  // the loader does not know is the image word's mistake, which check_images names.
  std::uint32_t texture_index(std::string_view port, std::string_view pixel) override {
    if (const Field *const field = _bound.field(port); field && !field->texture())
      _bound.errors.push_back(std::format(
          "the operator fills image {}, which its shader declares as no Texture", port));
    const std::vector<ImagePort> &words = _bound.node->images;
    const auto word = std::ranges::find(words, port, &ImagePort::port);
    const PixelFormat *const format =
        pixel_format(word == words.end() ? default_format : word->format);
    if (format && format->pixel != pixel)
      _bound.errors.push_back(
          std::format("the operator fills {} with {} pixels, but its format {} takes {}",
                      port,
                      pixel,
                      format->name,
                      format->pixel));
    else if (format && !_schedule._wiring.resources.samples(format->format))
      _bound.errors.push_back(
          std::format("{}: this GPU cannot sample {} images", port, format->name));
    _bound.textures.push_back({.port = std::string(port),
                               .name = std::format("{}.{}", _bound.node->name, port),
                               .format = format});
    return static_cast<std::uint32_t>(_bound.textures.size() - 1);
  }

  void check_element(const Field &field, std::string_view verb, const Element &element) {
    for (std::string &disagreement :
         disagreements(written_field(field.name, element), field, verb))
      _bound.errors.push_back(std::move(disagreement));
  }

  bool sets(std::string_view name) override {
    _bound.read_by_operator.try_emplace(std::string(name));
    return _bound.param(name) != nullptr;
  }

  std::string_view param_text(std::string_view name) override {
    _bound.read_by_operator.try_emplace(std::string(name));
    if (const Param *const param = _bound.param(name))
      return param->value;
    _bound.misread = true;
    _bound.errors.push_back(
        std::format("the operator reads param {}, which the node does not set", name));
    return {};
  }

  void param_read_as(std::string_view name, std::string_view type, bool valid) override {
    _bound.read_by_operator.insert_or_assign(std::string(name), std::string(type));
    if (const Param *const param = _bound.param(name); param && !valid) {
      _bound.misread = true;
      _bound.errors.push_back(std::format("param {} = {} is not {}{}",
                                          name,
                                          param->value,
                                          with_article(type),
                                          set_at(*_bound.node, *param)));
    }
  }

  // The writer binds before its readers, so the object exists before any reads it. One
  // from the schedule replaced stays, contents included, while its module does.
  void *output_object(std::string_view port, const Kind &kind) override {
    if (!cpp_port(port, "output"))
      return stand_in(kind);
    if (type_name(kind.type).find("anonymous namespace") != std::string::npos) {
      _bound.errors.push_back(
          std::format("output {} is a {}, in an unnamed namespace, which no other node "
                      "can name; give it a contract (RV05)",
                      port,
                      type_name(kind.type)));
      return stand_in(kind);
    }
    _bound.outputs.emplace_back(port);
    _bound.output_types.push_back(type_name(kind.type));
    const std::string name = _schedule.buffer_name(_bound.node->name, port);
    const std::string module = module_of(_schedule._view, *_bound.node);
    if (const Held *const held = _schedule.held(name)) {
      if (held->holds(kind))
        return held->object.get();
      _bound.errors.push_back(std::format("output {} is asked for as two types", port));
      return stand_in(kind);
    }
    if (const auto had = _replaced
                             ? _schedule.name_before(*_replaced, _bound.node->name, port)
                             : std::nullopt) {
      std::vector<Held> &old = _replaced->_objects;
      const auto kept = std::ranges::find_if(old, [&](const Held &held) {
        return held.name == *had && held.module == module && held.holds(kind);
      });
      if (kept != old.end()) {
        Held &taken = _schedule._objects.emplace_back(std::move(*kept));
        old.erase(kept);
        taken.name = name;
        return taken.object.get();
      }
    }
    return _schedule._objects
        .emplace_back(Held{.name = name,
                           .module = module,
                           .type = kind.type,
                           .size = kind.size,
                           .align = kind.align,
                           .object = kind.make()})
        .object.get();
  }

  const void *input_object(std::string_view port, const Kind &kind) override {
    if (!cpp_port(port, "input"))
      return stand_in(kind);
    _bound.inputs.emplace_back(port);
    _bound.input_types.push_back(type_name(kind.type));
    const Connection *const connection = _schedule.connection_of(_bound.node->name, port);
    const Held *const held = connection ? _schedule.held(connection->name) : nullptr;
    const Bound *const writer =
        connection ? _schedule.find(connection->from.node) : nullptr;
    // Its reader binds before the writer that makes it, as it runs before it.
    const bool before =
        connection && std::ranges::any_of(connection->to, [&](const Endpoint &to) {
          return to.before && to.node == _bound.node->name && to.port == port;
        });
    if (!connection)
      _bound.errors.push_back(
          std::format("the operator reads {}, which no connection reaches: connect "
                      "another node's output to it",
                      port));
    else if (before)
      _bound.errors.push_back(
          std::format("connection {}: {} reads a C++ object the frame before, which its "
                      "writer makes only as it binds, after its readers of the frame "
                      "before; only a dispatch reads the frame before, from a buffer a "
                      "shader writes",
                      connection->name,
                      _bound.node->name));
    else if (!held && writer && writer->unbuilt) // check_connections says it waits
      return stand_in(kind);
    else if (!held)
      _bound.errors.push_back(
          std::format("connection {}: {} gives no C++ output {}{}",
                      connection->name,
                      connection->from.node,
                      connection->from.port,
                      writer ? _schedule.in_error(*writer) : std::string()));
    else if (!held->holds(kind))
      _bound.errors.push_back(
          std::format("input {} is a {} of {} bytes, but {} writes a {} of {} bytes",
                      port,
                      type_name(kind.type),
                      kind.size,
                      connection->from.node,
                      type_name(held->type.c_str()),
                      held->size));
    else
      return _bound.settled.objects.emplace_back(held->object.get());
    return stand_in(kind);
  }

  // A port is a buffer of the node's shaders or a C++ object, never both.
  bool cpp_port(std::string_view port, std::string_view what) {
    if (!_bound.field(port))
      return true;
    _bound.errors.push_back(
        std::format("{} is in its shader's pass block, so it is no C++ {}", port, what));
    return false;
  }

  void *stand_in(const Kind &kind) {
    return _bound.stand_ins.emplace_back(kind.make()).get();
  }

  Schedule &_schedule;
  Bound &_bound;
  Schedule *const _replaced;
  Commands &_commands;
  Ports &_ports;
};

// What an operator reaches during a frame: its node's block and read-backs, nothing else.
class Schedule::Cooker final : public Cook {
public:
  Cooker(Schedule &schedule,
         Bound &bound,
         std::uint64_t frame,
         double seconds,
         glm::uvec2 resolution)
      : _schedule(schedule), _bound(bound), _frame(frame), _seconds(seconds),
        _resolution(resolution) {}

private:
  std::uint64_t index() const override {
    return _frame;
  }
  glm::uvec2 resolution() const override {
    return _resolution;
  }
  void log(Level level, std::string_view text) const override {
    _schedule.log(level, Tag::out, _bound, text);
  }
  void hold(std::string_view what) override {
    _schedule._wiring.commands.hold(_bound.node->name, what, _schedule._name);
  }
  void hold_pointer() override {
    _schedule._wiring.ports.hold_pointer(_schedule._name, _bound.node->name);
  }
  CommandPort &commands() override {
    return _schedule._wiring.commands;
  }
  InputPort &input() override {
    return _schedule._wiring.ports.input(
        _schedule._name, _bound.node->name, _schedule._into == Into::window);
  }
  TerminalPort &terminal() override {
    _schedule._wiring.commands.reads_terminal(_schedule._name, _bound.node->name);
    return _schedule._wiring.ports;
  }
  FilePort &files() override {
    return _schedule._wiring.ports;
  }
  const View &view() const override {
    return _schedule._view;
  }
  const View *view(std::string_view name) const override {
    return _schedule._wiring.commands.view(name);
  }
  const View *unfolded(std::string_view name) const override {
    return _schedule._wiring.commands.unfolded(name);
  }
  std::span<const Cost> costs(std::string_view view) const override {
    return _schedule._wiring.commands.costs(view);
  }
  std::span<const NodePort> ports(std::string_view view) const override {
    return _schedule._wiring.commands.ports(view);
  }
  // Every view's window is as large as the frame, so the one handed's is this one's.
  void hand_pointer(std::string_view view, glm::vec2 at, glm::vec2 size) override {
    _schedule._wiring.ports.hand_pointer(
        view, _schedule._name, _bound.node->name, {at, size, glm::vec2(_resolution)});
  }
  void unread(std::string_view port) override {
    _schedule._wiring.ports.unread(_schedule._name, _bound.node->name, port);
  }
  double seconds() const override {
    return _seconds;
  }
  SoundPort &sound() override {
    return _schedule._wiring.ports;
  }
  std::optional<std::uint32_t> preview(std::string_view view,
                                       std::string_view image) override {
    return _schedule._wiring.commands.preview(_schedule._name, view, image);
  }
  bool crashed_before() const override {
    return _schedule._wiring.crashed_before;
  }
  const CrashBefore *crash_before() const override {
    return _schedule._wiring.crash_before;
  }
  std::uint64_t image_asks(std::string_view view) const override {
    return _schedule._wiring.commands.image_asks(view);
  }
  Alone preview_alone(std::string_view view,
                      std::string_view node,
                      glm::uvec2 size,
                      std::string_view lender) override {
    return _schedule._wiring.commands.preview_alone(
        _schedule._name, _bound.node->name, view, node, size, lender);
  }
  // Among the node's files, as bind's are, so the schedule closes it with them.
  File file(std::string_view path) override {
    const std::filesystem::path named(path);
    const std::filesystem::path whole =
        named.is_relative() ? _bound.node->folder / named : named;
    for (const File each : _bound.files)
      if (_schedule._wiring.ports.opened_path(each) == whole)
        return each;
    return _bound.files.emplace_back(_schedule._wiring.ports.open(whole));
  }
  // In whole workgroups of the invocations its node counts, which sized its buffers, or
  // all it counts, whose last may be part full (part_full); a run of none is asked for
  // and left out.
  void dispatch(std::uint32_t invocations) override {
    if (!_bound.runs)
      fail("the operator dispatches, but its node runs no .comp");
    const std::uint32_t size = _bound.shaders.front().workgroup_size()[0];
    if (invocations > _bound.invocations)
      fail("the operator dispatches {} invocations, more than the {} its node counts, "
           "which sized its buffers",
           invocations,
           _bound.invocations);
    if (invocations % size != 0 && invocations != _bound.invocations)
      fail("the operator dispatches {} invocations, which is not a multiple of "
           "local_size_x = {}",
           invocations,
           size);
    if (_bound.runs->groups.size() == most_dispatches)
      fail("the operator dispatches more than {} times in a frame", most_dispatches);
    _bound.runs->asked = true;
    if (invocations != 0)
      _bound.runs->groups.push_back(workgroups_of(_bound, invocations));
  }
  std::span<std::byte> block() override {
    return _bound.block->bytes();
  }
  std::span<const std::byte> readback_bytes(std::uint32_t index) const override {
    const Buffer *const buffer = _bound.readback_buffers.at(index);
    if (std::ranges::find(_schedule._fresh, buffer) != _schedule._fresh.end())
      return {};
    return buffer->bytes();
  }
  std::span<std::byte> upload_bytes(std::uint32_t index,
                                    std::optional<std::size_t> count) override {
    const Bound::Written &upload = _bound.uploads.at(index);
    const std::span<std::byte> bytes = upload.buffer->bytes();
    const std::size_t holds = bytes.size() / upload.stride;
    // Never an empty span to a cook that asked for room, as it indexes the first (A02).
    if (holds == 0)
      fail("the operator writes {}, whose buffer the CPU cannot reach", upload.port);
    if (count > holds)
      fail("the operator writes {} elements of {}, which "
           "holds {}; upload<T>(port, count) makes room",
           *count,
           upload.port,
           holds);
    *upload.used = static_cast<std::uint32_t>(count.value_or(holds));
    // In 64 bits, as the buffer was sized: a buffer may hold past 4 GB.
    return bytes.first(std::size_t{*upload.used} * upload.stride);
  }
  void upload_image(std::uint32_t index,
                    std::span<const std::byte> pixels,
                    glm::uvec2 size) override {
    upload_levels(index, pixels, size, 1);
  }
  void upload_levels(std::uint32_t index,
                     std::span<const std::byte> pixels,
                     glm::uvec2 size,
                     std::uint32_t mip_levels) override {
    _schedule.upload(_bound, index, pixels, {size.x, size.y}, mip_levels);
  }
  bool image_empty(std::uint32_t index) const override {
    return std::ranges::find(_schedule._images,
                             _bound.textures.at(index).name,
                             &Picture::name) == _schedule._images.end();
  }

  Schedule &_schedule;
  Bound &_bound;
  const std::uint64_t _frame;
  const double _seconds;
  const glm::uvec2 _resolution;
};

Bound Schedule::bind(const Node &node,
                     const std::filesystem::path &folder,
                     Schedule *replaced) {
  Bound bound{.node = &node, .log = _wiring.log.level()};
  if (!node.log.empty() && !level_named(node.log))
    bound.errors.push_back(
        std::format("log = {} is not error, warn, info or debug", node.log));
  take_log(bound, _leveled, node);
  Bound *const old = replaced ? replaced->find(node.name) : nullptr;
  // A node whose file was saved since runs its old code after its view's build failed,
  // and binds again to say so, on its box and in info, where the build's own lines went
  // by once (A02); so it does as vulpen starts on a build that failed.
  const bool failed =
      replaced && waits_for_build(_name) && _wiring.modules.build_failed(_view.name);
  if (old && !(failed && saved_after_build(*old)) &&
      binds_alike(bound, *old, *replaced)) {
    if (!old->asked_view && keep(bound, *old, *replaced))
      return bound;
    bound.way = Bound::Way::alike;
  }
  // Its every error would be what the build has not made yet, and the view vulpen started
  // with fails loud on any, as ever, as does a view whose last build failed. A project's
  // node with no operator to keep, as one of a project just hosted, waits too while its
  // module is older than its C++: the live build builds a project hosted after the start
  // at once, and the old code would read the files that came with the new, naming
  // mistakes that are none. An app's builds with the library, only as a file changes.
  // The live build names a view as the build tree mirrors it, by its folder, which the
  // name lines address it by need not be: the start view's is empty.
  const std::string module = module_of(_view, node);
  const bool waits = waits_for_build(_name) && !_wiring.modules.build_failed(_view.name);
  // A checkout loaded while the tree holds another of its name binds none of the other's
  // code: its nodes wait for a build from their own folder, and after one that failed
  // name both folders (A02, V03).
  const std::filesystem::path elsewhere =
      waits_for_build(_name) ? built_elsewhere(node, _wiring.views / _view.name)
                             : std::filesystem::path();
  if (!elsewhere.empty()) {
    bound.unbuilt = waits;
    bound.errors.push_back(std::format(
        "was built from {}, not {}: {}",
        elsewhere.string(),
        node.folder.string(),
        waits ? "the live build builds it from here, and says why if it cannot"
              : "its live build from here failed, and said why"));
    return bound;
  }
  const bool unmade = waits && unbuilt(node, module, folder, _wiring.modules);
  if (unmade || (waits && _project && !(old && old->op) && runs_operator(node) &&
                 older_than_its_code(node, module, folder, _wiring.modules))) {
    bound.unbuilt = true;
    bound.errors.emplace_back(
        unmade ? "is not built yet: the live build builds it, and says why if it cannot"
               : "has C++ saved since its module was built: the live build builds it "
                 "again, and says why if it cannot");
    return bound;
  }
  // So does one with a shader older than what it includes, whose frame block or structs
  // may be laid out otherwise now, unless the tree's engine headers are no longer this
  // vulpen's, when the older shader is the one that fits it.
  if (const std::filesystem::path changed =
          waits && _project && !(old && old->loaded()) && Modules::builds_loadable()
              ? newer_than_its_shader(node, folder)
              : std::filesystem::path();
      !changed.empty()) {
    bound.unbuilt = true;
    bound.errors.push_back(
        std::format("has a shader built before {} changed: the live build builds it "
                    "again, and says why if it cannot",
                    changed.filename().string()));
    return bound;
  }
  // A module the running build wrote waits for its end; one a build of the view that
  // failed wrote, for a build of the view that succeeds, as no swap took that one.
  if (runs_operator(node) && !(old && old->op) &&
      _wiring.modules.held(module, folder, _view.name)) {
    bound.unbuilt = true;
    bound.errors.emplace_back(
        _wiring.modules.build_failed(_view.name)
            ? "waits for a build of its view that succeeds: the last one failed, so the "
              "module it wrote would run beside its view's older code"
            : "waits for its view's build to end and swap in, so its code runs beside "
              "code from the same build");
    return bound;
  }
  bound.being_written = std::ranges::any_of(node.files, [&](const std::string &file) {
    return std::ranges::any_of(stages,
                               [&](auto stage) { return file.ends_with(stage); }) &&
           _wiring.modules.held(spirv_of(folder, file), _view.name);
  });
  if (bound.being_written && !(old && old->loaded())) {
    // A build's end brings its shaders; only a restart those of other engine headers.
    bound.unbuilt = !_wiring.modules.headers_changed();
    bound.errors.emplace_back(
        bound.unbuilt ? "waits for its view's build to end, which writes its shaders"
                      : "its shaders were built against other engine headers than this "
                        "vulpen's: quit restart builds the engine and runs it");
    return bound;
  }
  bound.invocations = counted(bound);
  load_shaders(bound, folder, old);
  // So an edit makes blocks only for the nodes it changed.
  if (old && old->block && old->block_size == bound.block_size)
    bound.block = std::move(old->block);
  // A folder whose C++ was removed runs none, though its module stays loaded till a swap.
  if (old && old->op && runs_operator(node) && old->node->module == node.module &&
      old->node->operator_name == node.operator_name) {
    bound.op = std::move(old->op);
    log(Level::debug, Tag::nod, bound, "keeps its operator");
  } else if (runs_operator(node)) {
    try {
      const std::string name = node.operator_name.empty()
                                   ? _wiring.modules.sole(module, folder)
                                   : node.operator_name;
      bound.op = _wiring.modules.make(module, folder, name);
      log(Level::info, Tag::nod, bound, "new operator " + name);
    } catch (const Modules::Outdated &outdated) {
      bound.unbuilt = waits_for_build(_name);
      bound.errors.emplace_back(
          bound.unbuilt ? "was built against older engine headers than this "
                          "vulpen's: the live build builds it again, and says "
                          "why if it cannot"
                        : outdated.what());
    } catch (const std::exception &failure) {
      bound.errors.emplace_back(failure.what());
    }
  }
  if (bound.op)
    bound.module_built = _wiring.modules.built_at(module);
  bound.live = waits_for_build(_name);
  // At its first bind, as vulpen starts or hosts its view, a file saved after the build
  // it runs means that build failed or has not run since, which only the build's own
  // lines before the run said: it runs the old code, as a failed live build leaves it,
  // and says so (A02).
  const std::string *const saved =
      replaced && !failed ? nullptr : saved_after_build(bound);
  if (saved)
    bound.warnings.push_back(
        std::format("runs the code built before {} was saved: {}",
                    *saved,
                    failed  ? "the last build of its view failed, as the log says"
                    : waits ? "the live build builds it again, and says why if it cannot"
                            : "its build failed, or has not run since"));
  if (bound.op) {
    Binder binder(*this, bound, replaced);
    try {
      const Log::Speaking speaking(_wiring.log, {_name, bound.node->name, bound.log});
      bound.op->bind(binder);
    } catch (const std::exception &failure) {
      // Of a param refused before it, its error says the cause, and this may be of the
      // zeros handed in its place (A02).
      if (!bound.misread)
        bound.errors.emplace_back(failure.what());
      bound.cut_short = true;
    }
  }
  check_fields(bound);
  // Shaders it names but did not load leave it no pass block to cook with: a check that
  // left them out said why, else it missed it, which is said here (RC04).
  if (bound.errors.empty() && !bound.shaders_named.empty() && !bound.loaded())
    bound.errors.emplace_back("its shaders did not load, and no check said why");
  // The warning of an old build is a first bind's alone.
  bound.settled.whole = bound.errors.empty() && bound.stand_ins.empty() && !saved;
  bound.settled.warnings = bound.warnings.size();
  return bound;
}

// Whether a bind of the node would ask what the replaced schedule's asked, and be told
// the same: its words, the connections at its ports, its code, the level it logs at,
// where it draws, what counts its invocations and the objects it reads are as they were.
// The view its operator read as it bound is for the caller to ask about. A node a person
// wrote may read what an object holds as it binds, so in a project one binds again with
// each writer that did; the library's parts read it as they cook, so in an app a writer
// that bound again for the view alone, as a dock does at every line, leaves its readers
// as they were.
bool Schedule::binds_alike(const Bound &bound,
                           const Bound &old,
                           const Schedule &replaced) const {
  const Node &node = *bound.node;
  if (!old.settled.whole || !bound.errors.empty() || !bound.warnings.empty() ||
      old.log != bound.log || old.quiet != bound.quiet || *old.node != node ||
      (runs_operator(node) && !old.op))
    return false;
  if (_name != replaced._name || _view.name != replaced._view.name ||
      _into != replaced._into || _window != replaced._window ||
      _wiring.samples != replaced._wiring.samples)
    return false;
  // The draw two nodes make together is paired once both bound, and a DrawCount is its
  // writer's to fill or refuse.
  const Field *const counts = old.field(node.instance_count);
  if (is_vertex(node) || is_fragment(node) || (counts && counts->type == draw_count_type))
    return false;
  for (auto now = _joined.lower_bound({node.name, {}}),
            then = replaced._joined.lower_bound({node.name, {}});
       ;
       ++now, ++then) {
    const bool more = now != _joined.end() && now->first.first == node.name;
    if (more != (then != replaced._joined.end() && then->first.first == node.name))
      return false;
    if (!more)
      break;
    if (now->first.second != then->first.second || *now->second != *then->second)
      return false;
  }
  if (!node.invocations_port.empty()) {
    Bound counted_now{.node = &node};
    if (counted(counted_now) != old.invocations || !counted_now.errors.empty())
      return false;
  }
  for (std::size_t at = 0; at < old.inputs.size(); ++at) {
    const Connection *const connection = connection_of(node.name, old.inputs[at]);
    const Held *const read = connection ? held(connection->name) : nullptr;
    if (!read || read->object.get() != old.settled.objects.at(at))
      return false;
    const Bound &writer = _bound[_places.at(connection->from.node)];
    if (writer.way == Bound::Way::anew || (_project && writer.way == Bound::Way::alike))
      return false;
  }
  for (const std::string &port : old.outputs) {
    const std::string name = buffer_name(node.name, port);
    if (held(name) || std::ranges::find(replaced._objects, name, &Held::name) ==
                          replaced._objects.end())
      return false;
  }
  // Last, as only a look at the disk answers it.
  for (std::size_t at = 0; at < old.spirv.size(); ++at) {
    std::error_code gone;
    if (std::filesystem::last_write_time(old.spirv[at], gone) != old.built[at] || gone)
      return false;
  }
  return true;
}

// Makes bound the node as the schedule replaced bound it, with all its bind made: its
// commands registered again in its turn, so names go to the nodes a load would give them,
// and the objects it writes handed on. False, with nothing changed, where another node
// took a command of its name since. What the old one said stays with it, which
// say_messages asks.
bool Schedule::keep(Bound &bound, Bound &old, Schedule &replaced) {
  std::vector<Command> commands;
  try {
    for (const Bound::Settled::Line &line : old.settled.commands)
      commands.push_back(_wiring.commands.add(
          line.usage,
          line.help,
          *old.op,
          Primitive::no,
          _project ? std::optional<std::string_view>(_name) : std::nullopt,
          true,
          line.command));
  } catch (const std::runtime_error &) {
    for (const Command command : commands)
      _wiring.commands.remove(command);
    return false;
  }
  const Node &node = *bound.node;
  bound = std::move(old);
  old.errors = std::exchange(bound.errors, {});
  old.warnings = bound.warnings;
  bound.node = &node;
  bound.way = Bound::Way::kept;
  bound.commands = std::move(commands);
  bound.warnings.resize(bound.settled.warnings);
  bound.waits = 0;
  bound.saved.reset();
  bound.runs = nullptr;
  for (const std::string &port : bound.outputs) {
    const auto object =
        std::ranges::find(replaced._objects, buffer_name(node.name, port), &Held::name);
    _objects.push_back(std::move(*object));
    replaced._objects.erase(object);
  }
  log(Level::debug, Tag::nod, bound, "stays as bound");
  if constexpr (VP_BINDS_AGAIN)
    prove_kept(bound);
  return true;
}

// In a sanitizer's build, all but asan-kept's, a node kept binds once more all the same,
// and what it asks for and is given must be what it had: a bind that depends on more than
// binds_alike asks about is an error of its node there, in every test that build runs.
void Schedule::prove_kept(Bound &bound) {
  if (!bound.op)
    return;
  for (Bound::Written &upload : bound.uploads) { // as a bind leaves them
    upload.buffer = nullptr;
    upload.used = nullptr;
  }
  const std::size_t warnings = bound.warnings.size();
  Bound had;
  had.files = std::exchange(bound.files, {});
  std::apply(
      [&](auto &...now) {
        std::apply([&](auto &...then) { (std::swap(now, then), ...); }, had.asked());
      },
      bound.asked());
  drop_commands(bound);
  Binder binder(*this, bound, nullptr);
  try {
    const Log::Speaking speaking(_wiring.log, {_name, bound.node->name, bound.log});
    bound.op->bind(binder);
  } catch (const std::exception &failure) {
    bound.errors.emplace_back(failure.what());
  }
  close_files(had);
  if (bound.asked_view || bound.warnings.size() != warnings ||
      bound.asked() != had.asked())
    bound.errors.emplace_back("was kept as bound, but its bind asks otherwise now, or is "
                              "told otherwise: Schedule::binds_alike misses why");
}

void Schedule::drop_operators(const std::vector<std::string> &modules) {
  const auto going = [&](const std::string &module) {
    return std::ranges::find(modules, module) != modules.end();
  };
  for (Bound &bound : _bound)
    if (going(module_of(_view, *bound.node))) {
      end_operator(bound);
      drop_commands(bound);
      bound.op.reset();
      bound.stand_ins.clear();
    }
  // An object's destructor is code of the module that made it; the writer makes it
  // again as it binds (the runtime boundary, rule 2).
  std::erase_if(_objects, [&](const Held &held) {
    if (!going(held.module))
      return false;
    _wiring.log.write(
        Level::info,
        Tag::mod,
        std::format("{} swapped; connection {} starts empty", held.module, held.name));
    return true;
  });
}

// The operator lets go of what it holds outside the run before it goes (Operator::end);
// one that fails is named, and goes anyway, as nothing can keep it. The rebuild that
// keeps an operator moves it out of the schedule it replaces, so none ends twice.
void Schedule::end_operator(Bound &bound) {
  if (!bound.op)
    return;
  try {
    const Log::Speaking speaking(_wiring.log, {_name, bound.node->name, bound.log});
    bound.op->end(_wiring.ports);
  } catch (const std::exception &failure) {
    log(Level::error, Tag::nod, bound, std::format("as it ends: {}", failure.what()));
  }
}

// Against the ports and params the bind found, so a line is refused as it runs. A node
// not bound whole, as one just added, one whose operator or shaders did not load, or one
// waiting for its build, as one whose shader was saved since, by a line declaring a port
// and connecting it, has not listed them all, and its next bind checks it instead; a
// param of a node inside it, as `command-line.host`, that node's; and a connection's end
// at a node whose operator read the view as it bound, as it may ask for that port once a
// connection names it, but not one that asked after single ports alone. A buffer its
// shader only reads, its C++ may fill, and so write. What it gives is the first node
// named that it could not check for an error of its own, which the line's answer names,
// as any word goes into such a node (A02, RV10); empty for none.
std::string Schedule::check(const View &view) const {
  std::string unchecked;
  const auto stands = [&](std::string_view node) {
    const auto found = _places.find(node);
    if (unchecked.empty() && found != _places.end() && !checkable(node) &&
        !_bound[found->second].errors.empty() && !_bound[found->second].only_waits())
      unchecked = node;
  };
  for (const Node &node : view.nodes) {
    if (const Bound *const bound = checkable(node.name))
      check_params(node, *bound);
    stands(node.name);
  }
  for (const Connection &connection : view.connections) {
    check_end(view, connection, connection.from);
    stands(connection.from.node);
    for (const Endpoint &end : connection.to) {
      check_end(view, connection, end);
      stands(end.node);
    }
  }
  return unchecked;
}

// The node bound whole and not saved since it was built, so its bind listed every port
// and param; null for any other.
const Bound *Schedule::checkable(std::string_view node) const {
  const auto found = std::ranges::find_if(
      _bound, [&](const Bound &each) { return each.node->name == node; });
  return found != _bound.end() && found->whole() && !saved_since_built(*found) ? &*found
                                                                               : nullptr;
}

// Each param the node sets on itself: one it reads, holding a value of its type, or the
// size of an image it stores into or renders into.
void Schedule::check_params(const Node &node, const Bound &bound) const {
  const std::vector<const NodePort *> values = listed_ports(_ports, node.name, true);
  for (const Param &param : node.params) {
    if (param.key.find('.') != std::string::npos)
      continue;
    const Field *const field = bound.field(param.key);
    const bool stored = field && field->image();
    if (stored || (param.key == bound.output && connection_of(node.name, param.key))) {
      const std::string wrong = missized(param, stored ? Fill::store : Fill::draw);
      if (!wrong.empty())
        fail("node {}: {}", node.name, wrong);
      continue;
    }
    const auto value = std::ranges::find_if(
        values, [&](const NodePort *port) { return port->name == param.key; });
    if (value == values.end())
      fail("param {}: node {} reads no param of that "
           "name; the params it reads are {}{}",
           param.key,
           node.name,
           port_names(values),
           as_word(node.name, param));
    if (!(*value)->holds.empty() && !write_value(param.value, (*value)->holds, nullptr))
      fail("node {}: param {} = {} is not {}",
           node.name,
           param.key,
           param.value,
           with_article((*value)->holds));
  }
}

// Whether the reader may take what a port holds the frame before; so too where the
// writer is not bound whole, as its next bind says.
bool Schedule::reads_before(const Endpoint &from, const Bound &reader) const {
  if (from.view() || !holds_stage(*reader.node, compute_stage))
    return false;
  const Bound *const writer = checkable(from.node);
  if (!writer)
    return true;
  const Field *const field = writer->field(from.port);
  return field && field->buffer() && writes(field->access) &&
         field->type != draw_count_type;
}

// One end of a connection: a port its node writes, or C++ fills, for the writer, and one
// its shader or C++ reads for a reader, which a buffer a shader changes in place is too.
// A reader of the frame before is a dispatch, and what it reads a buffer a shader writes,
// as check_before says why.
void Schedule::check_end(const View &view,
                         const Connection &connection,
                         const Endpoint &end) const {
  const bool writes = &end == &connection.from;
  const Bound *const node = end.view() ? nullptr : checkable(end.node);
  if (!node || node->ports_follow)
    return;
  std::vector<const NodePort *> ports = listed_ports(_ports, end.node, false);
  std::vector<NodePort> unjoined; // the inputs it goes without now
  for (const std::string &name : node->optional_inputs)
    if (std::ranges::none_of(ports,
                             [&](const NodePort *each) { return each->name == name; }))
      unjoined.push_back({.node = end.node, .name = name});
  for (const NodePort &each : unjoined)
    ports.push_back(&each);
  const auto port = std::ranges::find_if(
      ports, [&](const NodePort *each) { return each->name == end.port; });
  const Field *const field = node->field(end.port);
  const bool read =
      port != ports.end() &&
      (!(*port)->writes || (field && field->buffer() && reads(field->access)));
  if (port != ports.end() &&
      (writes ? (*port)->writes || node->uploads_to(end.port) : read)) {
    if (end.before && !reads_before(connection.from, *node))
      fail("connection {}: {} would read the frame before, which only a dispatch does, "
           "from a buffer a shader writes",
           connection.name,
           end.text());
    return;
  }
  const std::vector<const NodePort *> values = listed_ports(_ports, end.node, true);
  const auto param = std::ranges::find(values, end.port, &NodePort::name);
  // A value of its pass block takes what a connection brings, as its shaders alone read
  // it: the frame copies it in before the node's pass.
  const std::string kept =
      param == values.end() ? std::string() : undriven(*node, end.port);
  if (!writes && param != values.end() && kept.empty()) {
    if (end.before && !reads_before(connection.from, *node))
      fail("connection {}: {} would read the frame before, which only a dispatch does, "
           "from a buffer a shader writes",
           connection.name,
           end.text());
    return;
  }
  if (param == values.end())
    if (const std::string fix = end_fix(_ports, view, connection, end, *node);
        !fix.empty())
      throw std::runtime_error(fix);
  const std::string why =
      param != values.end() && !writes ? kept
      : param != values.end()
          ? "is a param, which a connection may end at, and none starts from"
      : port == ports.end() ? "names no port of its node"
      : writes              ? "is a port its node reads, not one it writes"
                            : "is a port its node writes, not one it reads";
  std::erase_if(ports, [&](const NodePort *each) { return each->writes != writes; });
  fail("connection {}: {} {}; the ports {} {} are {}",
       connection.name,
       end.text(),
       why,
       end.node,
       writes ? "writes" : "reads",
       port_names(ports));
}

// What its nodes' code had of a build, as bind found it, which the run's last line says.
std::vector<std::string> Schedule::failings(bool built) const {
  std::vector<std::string> said;
  const std::string view = _name.empty() ? std::string() : std::format("{}: ", _name);
  for (const Bound &bound : _bound)
    if (built && (bound.only_waits() || saved_since_built(bound)))
      continue;
    else if (!bound.errors.empty() && bound.only_waits())
      said.push_back(std::format(
          "{}node {} never ran, as the build it waits for {}",
          view,
          bound.node->name,
          _wiring.modules.build_failed(_view.name) ? "failed" : "had not ended"));
    else if (!bound.errors.empty())
      said.push_back(std::format("{}node {} is in error", view, bound.node->name));
    else if (const std::string *saved = saved_after_build(bound))
      said.push_back(std::format("{}node {} ran the code built before {} was saved",
                                 view,
                                 bound.node->name,
                                 *saved));
  return said;
}

bool Schedule::pressed() const {
  return _wiring.ports.pressed_in(_name);
}

// Each node's cook is timed, a node in error none; while the view rests, no node cooks.
void Schedule::cook(std::uint64_t frame, double seconds, VkExtent2D resolution) {
  if (_resting)
    return;
  size_targets(resolution);
  for (const auto &entry : _buffers)
    if (entry.second.memory() == Memory::readback)
      entry.second.invalidate();
  // A node may close the view in its cook, so each asks again whether it still runs.
  for (std::size_t at = 0; at < _bound.size() && !_retired; ++at) {
    Bound &bound = _bound[at];
    Cost &cost = _costs[at];
    // Each frame anew: a node whose cook asks for no run, or does not cook, runs its one.
    forget_runs(bound);
    if (!bound.errors.empty() || !bound.op) {
      cost.cooks = false;
      continue;
    }
    if (!_pulled.empty() && !_pulled[at])
      continue;
    Cooker cooker(*this, bound, frame, seconds, {resolution.width, resolution.height});
    const auto started = Clocks::steady();
    try {
      const Log::Speaking speaking(_wiring.log, {_name, bound.node->name, bound.log});
      bound.op->cook(cooker);
      smooth(
          cost.cpu,
          cost.cpu_last,
          cost.cooks,
          std::chrono::duration<float, std::milli>(Clocks::steady() - started).count());
    } catch (const std::exception &failure) {
      bound.errors.emplace_back(failure.what());
      bound.settled.whole = false; // so its next bind sets it right
      forget_runs(bound);
      drop_commands(bound);
      _wiring.log.write(Level::error,
                        Tag::nod,
                        std::format("node {}: {}; its operator stops",
                                    bound.node->name,
                                    failure.what()));
    }
    if (bound.block)
      bound.block->flush();
    for (const Bound::Written &upload : bound.uploads)
      upload.buffer->flush();
  }
}

void Schedule::retire() {
  for (Bound &bound : _bound)
    drop_commands(bound);
  _retired = true;
}

void Schedule::drop_commands(Bound &bound) {
  for (const Command command : bound.commands)
    _wiring.commands.remove(command);
  bound.commands.clear();
}

void Schedule::close_files(Bound &bound) {
  for (const File file : bound.files)
    _wiring.ports.close(file);
  bound.files.clear();
}

} // namespace VP
