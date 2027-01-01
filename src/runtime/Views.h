#pragma once

#include "runtime/Commands.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace VP {

class Log;
class Schedule;
class Undo;
struct Child;
struct Offscreen;
struct Pass;
struct Recipes;
struct Wiring;

// "Believest thou not that I am in the Father, and the Father in me? the words that I
// speak unto you I speak not of myself: but the Father that dwelleth in me, he doeth the
// works." John 14:10

// Every view this process runs: the one it started with and the views it hosts (V03),
// each with its schedule. A view's manifest names the views it hosts, so hosting follows
// its edits and its manifest; a command reaches a hosted view by its name.
class Views final : public ViewLookup, public CommandHandler {
public:
  // The lines that make one view into another, Edits::lines.
  using Lines = std::vector<std::string> (*)(const View &from,
                                             const View &to,
                                             std::span<const std::string>,
                                             ViewLookup *views);
  // Builds the schedule of the start view, hosts the views it names, and
  // registers view save, view list and image clear. recipes: what each view's recipes
  // unfold from, borrowed (A01). lines: by which an app's view goes as it is, as a
  // restart carries it or its manifest is read again, which Runtime hands on, as the
  // views follow the edits and include none of them.
  Views(
      const Wiring &wiring, View view, Commands &commands, Recipes &recipes, Lines lines);
  ~Views();
  Views(const Views &) = delete;
  Views &operator=(const Views &) = delete;

  // A manifest as a view runs it: each node with the files its folder holds now. What
  // changed since the manifest listed them, and each folder no node names, go to the log.
  static View read(const Log &log, const std::filesystem::path &file);
  // The start view, as the changes so far left it.
  const View &view() const;
  // Whether a node of any view draws into the window, as the changes so far left them,
  // so the next frame needs one. A view whose window a view hosting it, or one beside
  // it, takes draws into an image instead, and so do the views it hosts that draw into
  // its window; one whose host draws into the same place itself draws nowhere, and so
  // does each view the start view hosts but the one the window shows.
  bool shows() const;
  // Before a frame: rebuilds the schedule of each view that changed since the last, or
  // whose draws into its window go elsewhere now, and drops those of the views no longer
  // hosted. True when any schedule changed.
  bool rebuild();
  // Every view's schedule is made again at the next rebuild, as when the render passes
  // its draws record in were made again.
  void refit();
  // The schedules a frame cooks: the host's first, then the hosted views' in the order
  // they were hosted.
  std::span<Schedule *const> schedules() const;
  // Every view's passes, as a frame runs them: a view's work before that of the view
  // that takes its window, its host or one beside it, or samples an image of it (a
  // preview), which may sample it; each image a
  // window renders into right after the work of the views that draw into it, all its
  // draws in one render pass; and the draws into the window last, the host's first, so a
  // hosted view draws over a host that draws nothing there itself.
  void gather(std::vector<Pass> &passes) const;
  // Whether a node of a view said it read nothing at an input as the frame before
  // cooked (Cook::unread), or as this one cooks so far, by the view's name, the node's
  // and the port's.
  using Unread = std::function<bool(
      std::string_view view, std::string_view node, std::string_view port)>;
  // Before a frame, after rebuild: which views rest, none of their nodes cooking,
  // dispatching or drawing, their windows keeping what they drew last. A view rests while
  // a view beside it presents views, as the ide presents the projects, and no connection
  // taking its window was read the frame before, as a project no deck shows, or one
  // whose every picture had no room, in a hidden panel; or while the view hosting it
  // rests; but not while a key or a button it read pressed is held, whose end it reads
  // too. One with no such view beside it, as a project the cli alone hosts, never rests
  // (V07). A view that shows an image in its window's place (view show) runs only what
  // that image needs, and the views taking its window sample it there; rebuilt: the
  // schedules are new, so each takes that again. A view previewed by another, as a
  // graph's box asks for its image or a node of it drawn alone (Cook::preview), runs too.
  // framed: a frame cooked since the pull before, whose asks this one takes; a swap pulls
  // more than once before the frame that follows cooks. True when what runs changed, so
  // the passes are gathered again.
  bool pull(const Unread &unread, bool rebuilt, bool framed);
  // Whether what runs shows a picture of a person's: a view that does not rest and is
  // none of vulpen's own apps, as a project, or a recipe run as a view, is. With none,
  // the apps' panels are all a frame draws.
  bool pictured() const;
  // As a frame cooks, before next cooks: its view, resting while its host runs, wakes
  // once a view that cooked before it this frame read its window, as the ide does a
  // project's in the frame that shows its desk, so that frame draws it anew rather than
  // showing what it drew last; unread gives this frame's reads. A view read only by
  // views cooking after it wakes at the next pull. True when it woke, so the passes are
  // gathered again before they run.
  bool wake(const Schedule &next, const Unread &unread);
  // The folders the live scan watches, each view's, by the name the build tree mirrors
  // the view by, which names its target.
  std::vector<std::pair<std::string, std::filesystem::path>> roots() const;
  // What the views' manifests do not hold yet: each hosted view's edits since it was
  // hosted or saved, in the order they ran, a line each, a file named from the folder,
  // as the log names it; but each app's view as the lines from its manifest to it make
  // it, or none, which then comes back as its manifest holds it, as the log says.
  // Replayed on the same manifests, they rebuild the views as they are (V08), as a
  // restart does, and then the image each view shows in its window's place. since_saved:
  // each project as the lines from its manifest as last hosted or saved instead, which
  // replay on its files put back, as an ending nobody answered sets them aside.
  std::string unsaved(const std::filesystem::path &folder, bool since_saved = false);
  // Each project's save point, as far as its files moved from it, so the views a restart
  // replays keep theirs: what no view save kept before it is not kept after it either.
  std::string save_points();
  // Throws, having moved none, for a text save_points did not write whole; one of a
  // project no longer hosted, as a line of the replay was refused, goes.
  void take_save_points(std::string_view text);
  // The projects hosted beside the start view, each by the name a line addresses it
  // with: the views whose files a view save keeps, which the run's mark names.
  std::vector<std::string> projects();
  // A restart's, once a line of an app's view was refused: the view as its manifest
  // holds it, whole rather than replayed in part, as the log says; any other view keeps
  // the lines that ran before it, as its edits ran.
  void as_file(std::string_view name);
  // After a live build: the next frame's schedules of the views of those names, as the
  // build tree mirrors them, take what it rebuilt, and each node the files its folder
  // holds; the others stay as they run, as a rebuild of the ide costs a frame. A manifest
  // is read again only when it changed since it was read, and what the view gained since
  // goes over it, so it stays: a project's edits since its file last held it, replayed,
  // and an app's as the lines from the view its file held to it as it runs; a running
  // graph stays when its manifest does not load.
  void reload(std::span<const std::string> views);
  // After a line made, removed or moved files: each node lists the files its folder holds
  // now, and a view whose lists changed rebuilds at the next frame, so what the graph,
  // Tab and ls name is there, in a release build too, which has no live build to reload.
  void relist();

private:
  struct Hosted;

  const View *find(std::string_view name) override;
  const View *unfolded(std::string_view name) override;
  std::uint64_t image_asks(std::string_view name) override;
  std::span<const Cost> costs(std::string_view name) override;
  std::span<const NodePort> ports(std::string_view name) override;
  std::optional<std::uint32_t>
  preview(std::string_view from, std::string_view name, std::string_view image) override;
  Alone preview_alone(std::string_view from,
                      std::string_view by,
                      std::string_view name,
                      std::string_view node,
                      glm::uvec2 size,
                      std::string_view lender) override;
  // Whether a node of the view from sampled an image of the view named the frame before,
  // so the view named comes first in the passes and does not rest.
  bool previewed(std::string_view from, std::string_view name) const;
  bool previewed(std::string_view name) const;
  void asking(std::string_view from, std::string_view name);
  // Whether the view then needs the view first before it, as gather orders them: then
  // hosts it, takes its window or previews it, the frame before or this one so far, or
  // needs a view that does, in turn. So a view may not preview one that needs it, as the
  // one asked of could not come first, and a pass would wait on itself (V10).
  bool needs(const Hosted &then, const Hosted &first);
  // Said once as it begins: an ask refused the frame before too was said then.
  void refusing(std::string_view from, std::string_view name);
  std::string check(std::string_view name, const View &view) override;
  void write(std::string_view name) override;
  bool unread(std::string_view name) override;
  std::vector<std::string> names() override;
  std::vector<std::string> unkept(std::string_view name) override;
  void put_back(std::string_view name) override;
  void replace(std::string_view name, View view) override;
  void unfolds(const View &view) override;
  std::optional<std::string> host_of(std::string_view name) override;
  std::vector<std::string> beside(std::string_view name) override;
  void begin_step(std::string_view line, std::string_view view) override;
  std::string end_step(std::optional<Groups> groups) override;
  void drop_step() override;
  void join_step(std::size_t group) override;
  FilePort &files() override;
  std::size_t done(std::string_view view) const override;
  bool played() override;
  void command(Call &call) override;
  Hosted *hosted(std::string_view name) const;
  // An app's view: hosted, but no project, so no save of its own marks where its file
  // holds it.
  static bool app(const Hosted &hosted);
  std::optional<std::vector<std::string>> as_it_is(const Hosted &hosted,
                                                   bool since_saved);
  // A change of a project's save point that undo takes back with the line running.
  void moves_with_step(const std::string &name,
                       std::function<void(Hosted &, bool)> change);
  // Whether by's connections take the view's window: the view hosting it does, or one
  // beside it, hosted by the same view. Each that does draws it into an image of its own.
  bool takes(const Hosted &by, const Hosted &hosted) const;
  // The first view that takes the view's window, its host before one beside it; null for
  // none, where its draws go into its host's window, or nowhere.
  const Hosted *taker(const Hosted &hosted) const;
  // Whether the view takes the window of a view beside it, as a GUI presents a project.
  bool presents(const Hosted &hosted) const;
  bool rests(const Hosted &hosted, const Unread &unread) const;
  bool show(Hosted &hosted, bool rebuilt);
  void show_image(Call &call);
  // Whether the view draws into its window, or a view it hosts does there.
  bool draws(const Hosted &hosted) const;
  // Of the views the start view hosts, the one the window shows while that
  // view draws nothing there itself, so the window has one owner (A01): one that
  // presents a view beside it, or has presented one, until it closes; else the current
  // view, or the view holding it, while it draws; else the first hosted that draws. A
  // view in its first frame is one of them only while no other draws, so a window none
  // drew in opens at once, and a view beside it may present it before it ever shows.
  // Null for none.
  const Hosted *owner() const;
  // The view whose window its draws into its window render into: its own, while a view
  // takes it with a connection; none, while the view hosting it draws into the same
  // place itself, which then is that view's alone (A01), or while the window shows
  // another of the views the start view hosts; else the host's. Null for
  // the window.
  std::optional<const Hosted *> target(const Hosted &hosted, const Hosted *owner) const;
  // Why a view target sends nowhere does, for the log.
  std::string_view nowhere(const Hosted &hosted) const;
  // After the views whose windows it may sample: those it hosts, and those beside it
  // whose windows it takes.
  void gather(const Hosted &hosted,
              std::vector<Pass> &passes,
              std::vector<const Hosted *> &gathered) const;
  // The draws of each view whose draws into its window go where into's go, null for the
  // window, in the order hosted, recording into the image given, or the window for none.
  void
  draw_into(const Hosted *into, const Offscreen *image, std::vector<Pass> &passes) const;
  void host(const Child &child, const std::string &parent);
  void follow(const std::string &host, const View &view);
  // Each view hosted, a host before the views it hosts, those as its manifest names them.
  std::vector<const Hosted *> by_host() const;
  void unhost(Hosted &hosted);
  void save(Hosted &hosted);
  void write(Hosted &hosted);
  void reload(Hosted &hosted);
  void reread(Hosted &hosted);
  void read_again(Hosted &hosted, std::string_view unsaved, bool keeps);

  const Wiring &_wiring;
  Commands &_port; // which says the view a command addresses, and the current view
  Recipes &_recipes;
  Lines _lines;
  std::vector<std::unique_ptr<Hosted>> _hosted; // the host first
  std::vector<Schedule *> _schedules;           // by _hosted, once built
  // The views whose images a view's nodes sample (Cook::preview), as pairs of the view
  // sampling and the view sampled: those asked this frame, and those of the frame before,
  // which order the passes and keep views awake.
  using Previews = std::vector<std::pair<std::string, std::string>>;
  Previews _previewing;
  Previews _previewed;
  // The asks refused as the view asked of needs the view asking: this frame's and the
  // frame before's, so each refusal is said once.
  Previews _refusing;
  Previews _refused;
  std::vector<const Hosted *> _walked; // needs' views, its room kept (CPP10)
  const Hosted *_owner = nullptr;      // the window's, as the last rebuild chose it
  bool _refit = false;                 // since refit, till the next rebuild
  std::unique_ptr<Undo> _steps;        // the lines undo takes back, and their file port
  bool _told_start = false; // that a line changed the app it started with, once a run
  // Registered once the views the host names are hosted, so a constructor that throws
  // leaves no command to a handler that is gone.
  Command _save;
  Command _save_force;
  Command _list;
  Command _show;
  Command _clear;
  Command _undo;
  Command _redo;
};

} // namespace VP
