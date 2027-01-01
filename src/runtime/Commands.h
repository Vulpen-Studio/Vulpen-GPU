#pragma once

#include "runtime/Operator.h"

#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace VP {

// "Teaching them to observe all things whatsoever I have commanded you: and, lo, I am
// with you alway, even unto the end of the world. Amen." Matthew 28:20

// The groups of the session log a line's primitives joined: the one the line opened, and
// each that a line it ran opened after it, as each line of a file source runs opens one.
struct Groups {
  std::size_t first = 0;
  std::size_t last = 0;
};

// Finds the view a command addresses by name (`triangle: node add …`). The views' owner
// implements it, so the port reaches a view without including its owner.
class ViewLookup {
public:
  // An empty name finds the start view, as the changes so far left it;
  // null when no view has the name.
  virtual const View *find(std::string_view name) = 0;
  // The same view as the next frame runs it, each recipe a node uses unfolded.
  virtual const View *unfolded(std::string_view name) = 0;
  // How many lines gave the view an image to show in its window's place.
  virtual std::uint64_t image_asks(std::string_view name) = 0;
  // What each node of the view costs, as its running schedule measured it; none before
  // the view runs.
  virtual std::span<const Cost> costs(std::string_view name) = 0;
  // Each node's ports, as the running schedule bound them; none before the view runs.
  virtual std::span<const NodePort> ports(std::string_view name) = 0;
  // A project's manifest written as the changes so far left it, after a line a person
  // typed changed it, so its file shows each change; an app's and the library's views
  // stay as their files have them.
  virtual void write(std::string_view name) = 0;
  // Whether the view's manifest changed on disk since vulpen read or wrote it, so a write
  // would lose what it holds now: write refuses it, and undo, which writes what it
  // brings back.
  virtual bool unread(std::string_view name) = 0;
  // Every view hosted, by the name a line addresses it with, the host's first.
  virtual std::vector<std::string> names() = 0;
  // A project's files that differ from what it kept as it was hosted or last saved, by
  // their paths from its folder, a folder's ending in /; none for an app's or the
  // library's view, which keeps none.
  virtual std::vector<std::string> unkept(std::string_view name) = 0;
  // A project's files put back as it kept them: each changed since written again, each
  // made since deleted, with the folders made for them.
  virtual void put_back(std::string_view name) = 0;
  // Takes a changed copy of the view. The schedule is rebuilt from it before the next
  // frame, once for every change since the last frame, on the path a live swap takes, so
  // it keeps what the changes left alone and checks only the view they leave. The
  // running schedule points into the old view until then, so a change never edits a view
  // in place.
  virtual void replace(std::string_view name, View view) = 0;
  // Throws naming what keeps the view from running, as replace would refuse it, and
  // takes nothing: undo builds each view it brings back before it changes one.
  virtual void unfolds(const View &view) = 0;
  // The name of the view whose manifest names the hosted view, empty for the start view;
  // none when no view of that name is hosted.
  virtual std::optional<std::string> host_of(std::string_view name) = 0;
  // The views hosted beside an app's view, whose windows its connections may take, as a
  // GUI presents a project; none for a project, whose manifest keeps no such connection
  // (V03), so it takes the window of a view it hosts.
  virtual std::vector<std::string> beside(std::string_view name) = 0;
  // Throws naming what the running schedule's next bind would refuse of the params and
  // connections of a view, as a line names them (Schedule::check); nothing before the
  // view runs. What it gives is the node it could not check, as it stands in error, so
  // its bind did not find all it reads; empty for none.
  virtual std::string check(std::string_view name, const View &view) = 0;
  // Around a line a person runs, which undo takes back as one step: begun before the
  // line runs, with the view it names, empty for none, as the start view's, and ended
  // after it, with the groups of the session log its primitives joined, none for none.
  virtual void begin_step(std::string_view line, std::string_view view) = 0;
  // Returns what the line's answer adds, a line, as the first to change the nodes of an
  // app vulpen started with says so; empty for nothing.
  virtual std::string end_step(std::optional<Groups> groups) = 0;
  // Ends the line's step keeping nothing, as a switch or a focus is no step.
  virtual void drop_step() = 0;
  // Around a part's line answering a person's, which end_step closes with the groups the
  // answer kept of its own, none for none: what it changes, from just before it, becomes
  // part of the step owning the group, as the log hides its group with that step's. None
  // owning the group, or a step done since that changed a view, nothing.
  virtual void join_step(std::size_t group) = 0;
  // The file port the lines reach files through, which keeps each change of a step.
  virtual FilePort &files() = 0;
  // How many steps undo can take back now in a view, by its name.
  virtual std::size_t done(std::string_view view) const = 0;
  // Whether every view hosted is a project, no app as the cli or the ide: a run that
  // plays them, as a project vulpen started with alone, rather than edits them.
  virtual bool played() = 0;
  // An image of a view, by node.port, which a node of the view from asks to sample
  // (Cook::preview).
  virtual std::optional<std::uint32_t>
  preview(std::string_view from, std::string_view name, std::string_view image) = 0;
  // A node of a view drawn alone, which a node of the view from asks to sample
  // (Cook::preview_alone); by: the node asking, so two boxes showing one node each get
  // theirs at their size.
  virtual Alone preview_alone(std::string_view from,
                              std::string_view by,
                              std::string_view name,
                              std::string_view node,
                              glm::uvec2 size,
                              std::string_view lender) = 0;

protected:
  ~ViewLookup() = default;
};

// Whether the log keeps a command's runs. A primitive edits a view or saves it, so
// replaying the primitives rebuilds the graph and the files saved from it (V08). Any
// other command only reads, or runs others, whose primitives the log keeps in its place.
// A save's file holds every edit of its view before it, which a restart replays no more.
enum class Primitive : std::uint8_t { no, edit, save };

// The session as groups: each line from outside the port keeps the primitives it ran,
// so a replay needs none of the commands that sent them (V08) and undo removes one
// group.
class CommandLog {
public:
  // Where a view's own file last held all of it: how many primitives the log kept then,
  // as the view was hosted or saved.
  struct Mark {
    std::string_view view; // by the name a line addresses it with, empty for the first
    std::size_t kept = 0;
  };

  // How many primitives it kept so far, those of groups undo took back too, so a mark
  // stays where it was.
  std::size_t size() const;
  // What the views' files do not hold yet: the edits of each view marked, kept since its
  // mark, in order, as text names them; a view not marked holds none, as one no longer
  // hosted. What a restart replays (V08).
  std::string after(std::span<const Mark> marks,
                    const std::filesystem::path &folder) const;

private:
  // The port that owns it (A01), the only one to write it or read it whole.
  friend class Commands;

  // A line from outside the port, typed or read from a file: the primitives it runs
  // join one group, the one it answers. A group a line left empty is the next one's.
  std::size_t open();
  // A line a part sends in answer to a group's line joins that group in place of one of
  // its own, until the next open, so what hides the line hides its answers too.
  void join(std::size_t group);
  // The group the line running keeps its primitives in, which open hands no later line,
  // though the line keeps none, so a part answering it later finds it (Call::asked).
  std::size_t claim();
  // files: which of the words are files, as absolute paths; view: the name of the view
  // the primitive changed; hosts: whether it hosted a view or let one go.
  void keep(std::vector<std::string> words,
            std::vector<std::size_t> files,
            std::string_view view,
            Primitive primitive,
            bool hosts);
  // Every primitive kept, a line each, in order: what source replays. A file is named
  // from the folder the log is saved in, where source resolves it, so a log moves with
  // the files it names (V08).
  std::string text(const std::filesystem::path &folder) const;
  // The group the primitives of the line that ran last joined, not one it opened and
  // left empty for the next line, as the last line of a file source ran may.
  std::size_t group() const;
  // A group undo took back, or redo brought back: what the log hands on passes over a
  // group taken back, as if its line never ran, but for what it kept of a view apart, one
  // its step leaves as it is, which stays as the view does; what hosted a view there or
  // let one go is taken back, as the step brings back what that view hosts.
  void take_back(std::size_t group, bool taken, std::span<const std::string> apart);
  // The views the primitives kept since the first so many changed, each once.
  std::vector<std::string> views_since(std::size_t from) const;

  struct Kept {
    std::vector<std::string> words;
    std::vector<std::size_t> files;
    std::string view;
    Primitive primitive = Primitive::edit;
    bool hosts = false; // it hosted a view or let one go
    bool taken = false; // undo took it back
  };

  static std::string line(const Kept &kept, const std::filesystem::path &folder);

  std::vector<std::vector<Kept>> _groups;
  std::optional<std::size_t> _joined; // the group a part's answer joins, while it runs
  std::optional<std::size_t> _claimed; // the last group a line claimed, never reused
  std::size_t _size = 0;
};

// Every change to a view is a command through this one port, so the CLI, a GUI, a
// script and an agent act alike, and replaying the log rebuilds the session. A command
// registers with its usage and its help, or not at all (RV04); the usage's placeholders
// give its completion. A usage's last placeholder may end in ..., taking one argument or
// more, and stand in brackets, which a line may leave out: node add <name>
// [<word=value>...]. A <file> argument reaches its command as an absolute path: a
// relative one counts from the folder a person typed it at, from beside the script
// running it, or from where vulpen started. So does a <project> or a <path> that holds a
// /; one without names a project or a file the view holds, and comes as typed.
//
// A line addresses a hosted view by its name, as `<name>: <command>`. The start view is
// the one vulpen started with: `:` alone addresses it, and so does a line naming no view.
// A line a command sends addresses the same view unless it names one, and the log keeps
// each primitive with the name of its view, so every line of it stands alone (V08).
class Commands final : public CommandPort, public CommandHandler {
public:
  // files and processes: what a command reaches files and programs through.
  Commands(const Log &log, FilePort &files, ProcessPort &processes);
  ~Commands();
  Commands(const Commands &) = delete;
  Commands &operator=(const Commands &) = delete;

  // usage: the command's words as a person types them. Throws naming the mistake, so a
  // command without its usage and help never registers (A02). view: the project whose
  // node registers it, by its name, which may hold a command another project holds too,
  // as two projects' nodes of one name; none for the engine's own and an app's node's,
  // which every view shares. by_node: a node's, an app's or a project's, so a project's
  // may hold one an app's node holds, as a game using the library's font part and the
  // ide's font both register zoom in: a line addressing that project reaches its own,
  // and any other line the app's. The engine's, as undo, no node may hold (A02). same:
  // the command it was, removed since, as a node kept as bound still knows it by.
  Command add(std::string_view usage,
              std::string_view help,
              CommandHandler &handler,
              Primitive primitive = Primitive::no,
              std::optional<std::string_view> view = std::nullopt,
              bool by_node = false,
              std::optional<Command> same = std::nullopt);
  // Before the command's handler goes, so no run reaches it after.
  void remove(Command command);
  // A line from outside the port, in a group of its own; returns what its command
  // answers. typed_at: the folder a person typed it at, which its relative paths count
  // from, as send_typed's. Throws naming the mistake: a command nobody
  // registered, or words its usage does not take.
  std::string run(std::string_view line, std::string_view typed_at = {});
  std::string send(std::string_view line) override;
  std::string send_unkept(std::string_view line) override;
  std::string send_typed(std::string_view line, std::string_view folder) override;
  std::vector<Usage> usages() const override;
  std::span<const Logged> log() const override;
  void keep_log_to(std::span<const std::string> views) override;
  std::string_view current() override;
  // The line back to the current view, which a log of the session ends with, as view
  // switch is no edit it keeps, so its replay ends where the session did (V08).
  std::string switch_back();
  // Before a frame cooks: what the log printed since the frame before is what nodes
  // read in this one, and the frame's holds start anew.
  void frame();
  // Whether a line a person or an agent typed ran since; one a node sends is none.
  bool typed() const;
  // A node's Cook::hold: work the end of the run would lose, which quit refuses for while
  // a node held it this frame or the one before, naming the node and what, as view close
  // does for a node of the view it closes.
  void hold(std::string_view node, std::string_view what, std::string_view view = {});
  // Runs a file's lines in turn until one quits, each in a group of its own, so undo
  // after a replay steps back one command at a time, and prints what each answers. A
  // line naming no view goes to the start view until a line of the file moves where
  // lines go, then where typed lines go, as the same lines typed would. Throws naming
  // the file and line of the first that fails, and runs none after it, so a script never
  // goes on from a state it did not expect; past_refusals goes on past a line refused
  // with the lines of other views, and returns the views it passed over.
  std::vector<std::string> source(const std::filesystem::path &file,
                                  bool past_refusals = false);
  // Lines the log kept already, run again, as the edits a manifest read again does not
  // hold are replayed over it: the log keeps none of them twice, so a replay of the log
  // runs each once (V08). A line that fails is passed over; returns each, with why.
  std::vector<std::string> replay(std::string_view lines);
  // Whether a replay runs, so the views host and let go of views once it ran.
  bool replaying() const;
  // Where a command finds the view it addresses, once the views exist.
  void look_in(ViewLookup &views);
  // What sets aside what no view save kept before quit force puts the projects' files
  // back, as the run does for an ending nobody answered: it gives where the work went,
  // in words, or none where it set nothing aside.
  void aside_by(std::function<std::optional<std::string>()> set_aside);
  // The file port its commands reach files through, which the views keep a project's by.
  FilePort &files();
  // A hosted view by its name, as the changes so far left it, which a node reads while it
  // cooks; null when no view has the name, or none exists yet.
  const View *view(std::string_view name);
  // The same view as the next frame runs it, each recipe a node uses unfolded.
  const View *unfolded(std::string_view name);
  // How many lines gave it an image to show, which a node reads while it cooks.
  std::uint64_t image_asks(std::string_view name);
  // What each node of the view costs, which a node reads while it cooks.
  std::span<const Cost> costs(std::string_view name);
  std::span<const NodePort> ports(std::string_view name);
  // An image of a view, by node.port, which a node of the view from samples, as
  // Cook::preview hands it; none without views.
  std::optional<std::uint32_t>
  preview(std::string_view from, std::string_view name, std::string_view image);
  // A node of a view drawn alone, which a node of the view from samples, as
  // Cook::preview_alone hands it; none without views.
  Alone preview_alone(std::string_view from,
                      std::string_view by,
                      std::string_view name,
                      std::string_view node,
                      glm::uvec2 size,
                      std::string_view lender);
  // Whether quit, or quit force, ran, so the run ends before its next frame.
  bool quitting() const;
  // This frame's holds, then those of the frame before, `node: what` a line, each once:
  // the work the end of the run would lose; given a view, its nodes' alone.
  std::vector<std::string_view> holding() const;
  std::vector<std::string_view> holding(std::string_view view) const;
  // A node of a view read the terminal this frame (Cook::terminal), which node remove
  // keeps while no other did: with none, the terminal takes no line again, quit neither.
  void reads_terminal(std::string_view view, std::string_view node);
  // The nodes that read the terminal this frame, then the frame before, `view:node` a
  // line, each once.
  std::vector<std::string_view> terminal_readers() const;
  // The session's log, which says how far a view's file holds it, and what a restart
  // replays.
  const CommandLog &session() const;
  // The session's lines, as log save writes them, named from folder (V08): what a run
  // that fails leaves in its log (RC09).
  std::string session_lines(const std::filesystem::path &folder) const;
  // The view the running primitive changes, when not the one its line addresses, as view
  // close changes the host of the view it closes: the log keeps the primitive under it,
  // so a restart replays it while that view is hosted.
  void changes(std::string_view view);
  // The file and line running, as `script.txt:7`; empty for a line typed or sent.
  std::string where() const;
  // The name of the view the running command addresses; empty for the start view.
  std::string_view addressed() const;
  std::size_t done() const override;
  bool asks_again() const override;
  std::string send_piped(std::string_view line, std::string_view folder) override;
  std::string send_answering(const Asked &asked,
                             std::span<const std::string> lines) override;
  std::string send_at_terminal(std::string_view line, std::string_view folder) override;
  // The line running, as its command asks to be answered later (Call::asked).
  Asked asked();
  // Whether the log keeps what the line running changes: not an undo's answer's, nor a
  // replay's.
  bool keeping() const;
  // The first piped line refused, which ends the run with 1; none while none was.
  const std::optional<std::string> &refused_piped() const;
  // A group undo took back, or redo brought back, but for what it kept of the views
  // apart (CommandLog::take_back).
  void take_back(std::size_t group, bool taken, std::span<const std::string> apart = {});
  // Lines go to the view, as view switch moves them, and undo puts them back.
  void switch_to(std::string_view name);

private:
  struct Spec;
  struct Source {
    std::filesystem::path file;
    std::size_t line = 0;
    bool moved = false; // a line of it moved where lines go, which its next ones follow
  };
  // A frame's holds, `node: what` a line, or readers of the terminal. The first count are
  // the frame's, and the rest are written over next, so a hold each frame allocates
  // nothing once they grew (CPP10).
  struct Holds {
    std::vector<std::string> lines;
    std::vector<std::string> views; // a hold's view, of its node
    std::size_t count = 0;
    // The frame's next line, two words and what is between them, and its view.
    void add(std::string_view first,
             std::string_view between,
             std::string_view second,
             std::string_view view = {});
  };

  void command(Call &call) override;
  static std::vector<std::string_view> each_once(const Holds &now, const Holds &before);
  std::string answer(std::string_view line, std::string_view folder, bool typed);
  void quit(bool force);
  void write_since(std::size_t from);
  void opens_answers(std::optional<std::size_t> group, bool undo);
  const Spec *match(std::span<const std::string_view> words,
                    std::string_view address) const;
  std::string view_named(std::vector<std::string_view> &words) const;
  std::optional<std::size_t> reaches(std::string_view address,
                                     std::string_view project) const;
  std::vector<std::string> resolve(const Spec &spec,
                                   std::vector<std::string_view> &arguments,
                                   const std::filesystem::path &from) const;
  std::filesystem::path paths_from(std::string_view typed_at) const;
  std::filesystem::path logs_from(const Spec &spec,
                                  std::span<const std::string_view> arguments,
                                  const std::filesystem::path &from) const;
  std::filesystem::path resolved(const std::filesystem::path &file) const;

  const Log &_log;
  FilePort &_files;
  ProcessPort &_processes;
  std::vector<Spec> _specs;
  std::uint32_t _added = 0; // so a removed command's id is never handed out again
  ViewLookup *_views = nullptr;
  std::function<std::optional<std::string>()> _set_aside;
  CommandLog _session;
  std::vector<Source> _sourcing; // the files running, innermost last
  std::string _addressed;
  std::string _changed;   // by the primitive running
  std::size_t _depth = 0; // the lines running, each sent by the one before it
  // The group of the last line a person ran that kept edits, and the frame it ran: the
  // parts' lines of that frame and the few after answer it, and join its group. After an
  // undo or a redo, none: its answers are kept nowhere, as the views it put back hold
  // what they do, which the parts work out again from them.
  std::optional<std::size_t> _answered;
  std::uint64_t _answered_frame = 0;
  std::uint64_t _frames = 0;
  bool _typed = false;        // a typed line ran this frame
  bool _piped = false;        // the line running came from a script piped
  bool _at_terminal = false;  // it came from the terminal vulpen was started from
  bool _answers_undo = false; // the frames since are an undo's or a redo's
  bool _joining = false;      // the line about to run joins _answered's group
  bool _discarding = false;   // the line running keeps nothing
  bool _replaying = false;    // what runs, the log kept already
  bool _stepless = false;     // the person's line said it only moved where one looks
  bool _refused = false;      // the last line answer ran was refused
  std::optional<std::string> _refused_piped;
  const Command _quit;
  const Command _quit_force;
  const Command _source;
  const Command _log_save;
  const Command _log_save_force;
  const Command _switch;
  bool _quitting = false;
  std::string _current;              // the view view switch moved to
  std::vector<std::string> _holding; // the views that held it then, its host first
  Holds _holds;                      // this frame's
  Holds _held;                       // the frame before's
  Holds _reading;                    // the terminal's readers, this frame's
  Holds _read;                       // the frame before's
  std::vector<Logged> _logged;       // the first _logged_count are this frame's
  std::size_t _logged_count = 0;
};

} // namespace VP
