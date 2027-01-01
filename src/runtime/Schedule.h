#pragma once

// A view's schedule: its GPU work, and the operators it binds and cooks. Its code runs
// past 1200 lines over three files (CPP12), each holding one of its jobs whole:
// Schedule.cpp the order of the nodes and the buffers, images, passes and barriers
// between them; Binder.cpp the Bind and the Cook an operator reaches; Checks.cpp the
// checks of a view as it binds, each naming the line that fixes it (A02).

#include "baseclasses/Log.h"
#include "baseclasses/Resources.h"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace VP {

class Commands;
class Engine;
class Modules;
class PassBlock;
class Pipelines;
enum class Depth; // in baseclasses/Pipelines.h
class Ports;
struct Alone; // in runtime/Operator.h
struct Connection;
struct Copy;
struct Cost;
struct CrashBefore; // in runtime/Operator.h
struct Endpoint;
struct Field; // in baseclasses/Shader.h
struct Node;
struct NodePort;
struct Offscreen;
struct Param;
struct Pass;
struct PixelFormat;
struct Runs;
struct View;
// What a schedule holds of each node, of each object a connection between C++ nodes
// carries, and of each image a node's C++ filled, in runtime/Bound.h, which includes none
// of this header, so the schedule's own header and the files holding its parts, which
// include both, form no loop (A06), and this one includes none of what they hold (CPP13).
struct Alike;
struct Bound;
struct Held;
struct Picture;

// "But when the fulness of the time was come, God sent forth his Son, made of a woman,
// made under the law," Galatians 4:4

// What every schedule borrows from the modules that own it (A01). Runtime.cpp fills it
// once, and whoever builds a schedule passes it on, so no builder includes those owners.
struct Wiring {
  const Engine &engine; // which a node may include by hand (native C++)
  const Pipelines &pipelines;
  const Resources &resources;
  // What draws render into; null without a window. Runtime.cpp sets it again whenever
  // the window opens or closes, or the samples change.
  VkRenderPass render_pass;
  // The samples a pixel every view's window takes, the window or an image its host
  // shows; Runtime.cpp sets it, and then has every schedule made again.
  VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
  Modules &modules;
  const Log &log;
  // The build tree's mirror of the views, where modules and SPIR-V land.
  const std::filesystem::path &views;
  Commands &commands;
  Ports &ports;
  // Whether the run before of the view vulpen started with ended some other way than by
  // itself, as its mark says (Cook::crashed_before), and what crashed it where its log
  // holds the report (Cook::crash_before), which Runtime.cpp keeps.
  bool crashed_before = false;
  const CrashBefore *crash_before = nullptr;
};

// Where the graph meets the GPU: runs each node's operator in graph order and turns
// the view into passes that declare what they read and write.
class Schedule {
public:
  // Where the view's draws into its window go: the window, or an image, while the view
  // that hosts it, or one hosting that, takes its window with a connection from
  // `<view>:`; or nowhere, while the view hosting it draws there itself. Its draws'
  // pipelines fit the one or the other, and drawing nowhere they have none.
  enum class Into : std::uint8_t { window, image, none };

  // Writers before their readers. Throws when the connections form a cycle.
  static std::vector<const Node *> order(const View &view);
  // Names the color of each node of an unfolded view that holds a .frag and that a
  // connection leaves (Node::color): as before names it, the view unfolded before this
  // one, so an edit reads no file; else as the SPIR-V under views, the build tree's
  // mirror of them, does. None for one not built, or that writes no one color.
  static void
  name_colors(View &flat, const View *before, const std::filesystem::path &views);

  // Binds every node and checks each name that joins its manifest entry, shader and C++
  // (A02); a node with a mistake is left out, with its errors. From the schedule it
  // replaces, it takes what the build left alone: operators whose module stayed,
  // pipelines of unchanged SPIR-V that still fit what they draw into, and buffers of
  // unchanged shape and the images dispatches store into, contents included. The view
  // must outlive it. name: the view's, as a line addresses it, empty for the start view;
  // each line about one of its nodes keeps it.
  // project: the view is a project, whose nodes' commands are its own, a line from it
  // reaching them first, so two projects' nodes of one name both register theirs; an
  // app's, as the cli's and the ide's, every view shares.
  Schedule(const Wiring &wiring,
           std::string_view name,
           const View &view,
           Into into,
           Schedule *replaced = nullptr,
           bool project = false);
  ~Schedule();
  Schedule(const Schedule &) = delete;
  Schedule &operator=(const Schedule &) = delete;

  bool ok() const;
  // What the run's end says of it, a line each: its nodes in error, and those running
  // code older than their files, as a build that failed leaves them; none for neither.
  // built: the build those wait for ended well as the run did, so the next run runs what
  // it made, and neither waiting nor running older code is a failing.
  std::vector<std::string> failings(bool built) const;
  // Before a module swap: the operators' code is about to go, so they go first, with
  // their commands and the C++ objects their modules made. modules: as "view/folder".
  void drop_operators(const std::vector<std::string> &modules);
  // seconds: the frame's time, as the frame block hands it to shaders. resolution: the
  // window's size, or without one --size's, zero without either; the images draws
  // render into take it too.
  void cook(std::uint64_t frame, double seconds, VkExtent2D resolution);
  // Whether the view rests, as nothing shows it (Views::pull): none of its nodes cooks,
  // and it hands on no work and no draws, so the passes are gathered again as it changes.
  void rest(bool rests);
  bool resting() const;
  // Whether a node of the view read a key or a button pressed, handed the pointer, that
  // is not let go yet (Ports::pressed_in): the view rests only once it read that too.
  bool pressed() const;
  // Its view closed in the middle of a frame, as by a line a node's cook runs: its nodes
  // cook no more and their commands go at once, as each reads its own view, gone now,
  // until the rebuild before the next frame drops the schedule.
  void retire();
  // The buffers made since the last call, which the next frame zeroes first, and every
  // DrawCount a shader writes, which each frame does.
  std::vector<VkBuffer> take_clears();
  // The images C++ filled since the last call, which the next frame copies in before
  // its passes; the buffers they copy from last until the call after.
  std::vector<Copy> take_copies();
  // Drops the pixels of the image a node's C++ fills, named by the port that fills it or
  // by a Texture that samples it, which then samples nothing until the node fills it
  // again. Throws when no node's C++ fills it.
  void clear_image(std::string_view node, std::string_view port);
  // The dispatches and the draws into images of their own, in graph order. Where each
  // lands among the frame's passes is kept, so its time finds its node; a frame gathers a
  // view's work before its draws, so the work starts that anew.
  void work(std::vector<Pass> &passes);
  // The draws into its window, in graph order, each recording into the image given, or
  // into the window when none is; whether it has any.
  bool draws(std::vector<Pass> &passes, const Offscreen *into);
  // A draw of nothing into the image, whose render pass clears it, for a window no
  // view's draw renders into.
  static void clears(std::vector<Pass> &passes, const Offscreen *into);
  // What each node costs, in graph order: its cook, as cook times it, and its pass, as
  // time hands it on.
  std::span<const Cost> costs() const;
  // Each node's ports, in graph order, as it bound them.
  std::span<const NodePort> ports() const;
  // Throws naming what its next bind would refuse of the params and connections of a
  // view, at nodes it bound whole: a param the node reads none of, or not as the value's
  // type, and a connection's end naming no port of the node, or one it only reads, or
  // only writes (A02). Gives the first node it could not check, as it stands in error.
  std::string check(const View &view) const;
  // How long each of the frame's passes took on the GPU, in milliseconds, by its place
  // among them, NaN for one not timed: read once the frame's fence passed, before
  // anything rebuilds, so the passes are the ones this schedule's work and draws gave.
  // And the barriers the engine placed before each, by the same place, none for a pass
  // past their end.
  void time(std::span<const float> took, std::span<const std::uint32_t> barriers);
  // The image the draws into the window of a view this one hosts render into, while a
  // connection takes it; null while none does.
  const Offscreen *window_of(std::string_view view) const;
  // Which of its nodes run: those the image named, node.port, needs, walking back along
  // the connections, as its view shows that image in its window's place (view show);
  // every node for none. Whether that changed, so the passes are gathered again.
  bool pull(std::string_view image);
  // How many of its nodes run, as pull left them.
  std::size_t running() const;
  // The slot of an image of its nodes, by node.port: one a draw renders into, a dispatch
  // stores into or C++ fills; 0 while it has none yet, and none for no such image.
  std::optional<std::uint32_t> image_slot(std::string_view image) const;
  // Its images by node.port, which a refusal names.
  std::vector<std::string> images() const;
  // The readers of the window of a view it takes, by `<view>:`, sample the image at the
  // slot instead, as that view shows an image in its window's place; none, their own.
  void show_instead(const std::string &window, std::optional<std::uint32_t> slot);
  // A node of its view drawn alone, as a node of the view from asks to sample it
  // (Cook::preview_alone): none until the passes gathered its draw, so nothing samples an
  // image no pass drew yet, and why it draws nothing while it cannot. by: the node
  // asking, so two asking for one node each get theirs, at their size.
  Alone alone(std::string_view from,
              std::string_view by,
              std::string_view node,
              VkExtent2D size,
              std::string_view lender);
  // Before a frame's passes are gathered, once a frame, as Views::pull runs while no pass
  // runs: drops each node drawn alone that no node asked for in the frame before, and
  // makes again the pipeline, image and draw of each other whose stages, size or lender
  // may have changed, its lender looked for among the schedules. Whether what the passes
  // hold of them changed.
  bool ready_alone(std::span<Schedule *const> schedules);
  // A view rebuilt may hold another lender, or another node of the name: each node drawn
  // alone is made again at the next ready_alone, as it is when it is new.
  void stale_alone();

private:
  // Binder and Cooker are in runtime/Binder.cpp, so this header includes none of what
  // they hold (CPP13).
  struct Rendered; // in runtime/Schedule.cpp, the one file that reaches its parts
  struct Stored;   // so is this
  struct Lone;     // and this
  struct Carrier;  // and this
  class Binder;
  class Cooker;
  // Each port a connection joins, by its node and port: the first connection naming it.
  using Joined =
      std::map<std::pair<std::string_view, std::string_view>, const Connection *>;

  static Joined joined_of(const View &view);

  Bound bind(const Node &node, const std::filesystem::path &folder, Schedule *replaced);
  bool binds_alike(const Bound &bound, const Bound &old, const Schedule &replaced) const;
  bool keep(Bound &bound, Bound &old, Schedule &replaced);
  void prove_kept(Bound &bound);
  void load_shaders(Bound &bound, const std::filesystem::path &folder, Bound *old);
  bool check_counts(Bound &bound) const;
  std::uint32_t counted(Bound &bound) const;
  void read_shaders(Bound &bound) const;
  void fit_pipeline(Bound &bound, Bound *old, bool unchanged);
  VkRenderPass target_of(Bound &bound) const;
  void make_pipeline(Bound &bound, VkRenderPass render_pass) const;
  VkSampleCountFlagBits samples_of(VkRenderPass render_pass) const;
  Depth depth_of(const Bound &bound) const;
  const Buffer &indirect_for(const Bound &bound);
  const Bound *checkable(std::string_view node) const;
  void check_params(const Node &node, const Bound &bound) const;
  std::string missized(const Param &param, Fill fill) const;
  bool reads_before(const Endpoint &from, const Bound &reader) const;
  void
  check_end(const View &view, const Connection &connection, const Endpoint &end) const;
  void pair_draws(Schedule *replaced);
  void pair_vertex(Bound &vertex, Schedule *replaced);
  const Bound *unbuilt_writer(const Bound &reader);
  Bound *fragment_of(Bound &vertex);
  void check_varyings(const Bound &vertex,
                      Bound &fragment,
                      const std::vector<const Connection *> &varyings) const;
  void check_stages(Bound &bound) const;
  void check_shaders(const Bound &bound) const;
  void check_fields(Bound &bound) const;
  void check_connections();
  void check_connection(const Connection &connection);
  void check_before(const Connection &connection, std::string_view why);
  void check_written(const Connection &connection, Bound &writer);
  void check_sampled(const Connection &connection, std::string_view drawn);
  void check_readers(const Connection &connection, const Field *written, bool by_cpp);
  std::string in_error(const Bound &writer) const;
  void check_loose_reads();
  void check_loose_uploads();
  bool loose(const Bound &bound, std::string_view port) const;
  std::set<std::string_view> chained(std::string_view node, bool after) const;
  std::vector<std::string>
  offered(std::string_view node, bool writes, std::vector<Alike> found) const;
  void join_alike();
  void check_inputs(const Connection &connection);
  void check_images();
  void list_ports();
  void check_samples();
  void keep_images(Schedule &replaced);
  void keep_stored(Schedule &replaced);
  void keep_rendered(Schedule &replaced);
  void make_buffers(Schedule *replaced);
  void make_buffer(Bound &writer,
                   std::string_view port,
                   const std::string &name,
                   std::uint32_t elements,
                   std::uint32_t stride,
                   Memory memory,
                   Schedule *replaced);
  void make_blocks();
  void make_targets();
  void size_targets(VkExtent2D size);
  void size_stored(Stored &stored, VkExtent2D size);
  void refuse(const Bound *writer,
              std::string_view image,
              VkExtent2D size,
              std::string_view why) const;
  void make_passes();
  void cost_from(const Schedule *replaced);
  void say_messages(const Schedule *replaced) const;
  void upload(const Bound &writer,
              std::uint32_t texture,
              std::span<const std::byte> pixels,
              VkExtent2D extent,
              std::uint32_t mip_levels);
  const Image &image_for(const Bound &writer,
                         const std::string &name,
                         VkExtent2D extent,
                         const PixelFormat &format,
                         std::uint32_t mip_levels);
  void point_readers(const std::string &name, std::uint32_t slot);
  void drop_commands(Bound &bound);
  void close_files(Bound &bound);
  void end_operator(Bound &bound);
  void log(Level level, Tag tag, const Bound &bound, std::string_view text) const;
  Bound *find(std::string_view node);
  const Held *held(std::string_view name) const;
  const Connection *connection_of(std::string_view node, std::string_view port) const;
  const Connection *driven_by(const Bound &bound, const Field &field) const;
  std::string short_of(const Connection &driven, const Field &value) const;
  bool carries(Bound &reader);
  void carry(const Connection &driven, const Bound &reader, const Field &value);
  std::string buffer_name(std::string_view node, std::string_view port) const;
  std::optional<std::string> name_before(const Schedule &replaced,
                                         std::string_view node,
                                         std::string_view port) const;
  std::string image_name(std::string_view node, std::string_view port) const;
  bool make_alone(Lone &lone, const Schedule *asker);
  std::pair<const Bound *, const Bound *> alone_stages(const Lone &lone,
                                                       const Schedule *asker);
  const Bound &lender_of(std::string_view lender, std::string_view stage) const;
  static void meets(const Bound &vertices, const Bound &colors);
  void fit_alone(Lone &lone, const Bound &vertices, const Bound &colors);
  Pass alone_pass(Lone &lone, const Bound &vertices);
  void take_alone(Schedule &replaced);

  const Wiring _wiring;
  const std::string _name;
  const View &_view;
  // Found once a rebuild, as the lookups of every node and field search them (C03).
  const Joined _joined;
  std::vector<const Node *> _leveled; // the view's nodes whose log word names a level
  std::map<std::string_view, std::size_t> _places; // in _bound, by each node's name
  // What its draws into its window record in; null while that is a window none opened,
  // or while they draw nowhere.
  const VkRenderPass _window;
  const Into _into;
  const bool _project;
  // What connections between C++ nodes carry, which outlives the operators that hold
  // references to it.
  std::vector<Held> _objects;
  std::vector<Bound> _bound; // in graph order
  std::map<std::string, Buffer, std::less<>> _buffers;
  // Each draw's own VkDrawIndirectCommand whose instances a DrawCount counts, by its
  // node's name.
  std::map<std::string, Buffer, std::less<>> _indirect;
  // Each buffer's used length in elements, which a draw's instance count may follow; a
  // pass holds its address, which stays while the schedule does.
  std::map<std::string, std::uint32_t, std::less<>> _used;
  std::vector<const Buffer *> _fresh;
  std::vector<VkBuffer> _counts; // each DrawCount a pass's shader writes
  std::vector<Picture> _images; // that nodes' C++ filled
  // That draws render into, its own and the windows of views it hosts; each stays where
  // it is, as the passes that draw it point to it.
  std::vector<std::unique_ptr<Rendered>> _rendered;
  std::vector<Stored> _stored; // that dispatches store into
  std::vector<Copy> _copies;
  // What the copies read: this frame's, and those of the frame the GPU may still run.
  std::vector<Buffer> _staged;
  std::vector<Buffer> _in_flight;
  // The engine's shader that copies a value a connection ends at into its reader's pass
  // block, made with the first such value and handed on to the schedule after this one;
  // and each such value's dispatch's own block.
  std::unique_ptr<const Carrier> _carrier;
  std::vector<std::unique_ptr<PassBlock>> _carried;
  std::vector<Pass> _passes;
  // By _passes, its node's place in _bound; the dispatches that carry a node's values
  // come before its pass, under its place.
  std::vector<std::size_t> _passed;
  std::vector<std::size_t> _landed; // by _passes, its place among the frame's
  // What each dispatch's C++ asks it to run in a frame, which its bound and its pass
  // point at; its room is kept between frames, so a frame allocates nothing (CPP10).
  std::vector<std::unique_ptr<Runs>> _runs;
  std::vector<Cost> _costs;         // by _bound
  std::vector<NodePort> _ports;     // by _bound, each node's in turn
  bool _retired = false;
  bool _resting = false;
  std::vector<bool> _pulled; // by _bound, those that run; empty while every node does
  std::string _pulled_for;   // the image they are what is needed of
  // The windows whose readers sample another image, by `<view>:`, and its slot.
  std::map<std::string, std::uint32_t, std::less<>> _instead;
  // Its nodes drawn alone for other views' boxes; each stays where it is, as its pass
  // points to its image.
  std::vector<std::unique_ptr<Lone>> _lones;
};

} // namespace VP
