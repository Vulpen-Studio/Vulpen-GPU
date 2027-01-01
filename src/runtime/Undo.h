#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace VP {

class Call;
class Commands;
class FilePort;
class ViewLookup;
struct Groups;
struct View;

// "But that ye may know that the Son of man hath power on earth to forgive sins, (he
// saith to the sick of the palsy,)" Mark 2:10

// A file larger than this neither a step nor a project keeps, so its data files are never
// held in memory twice; undo refuses a step that changed one, and view close force and
// quit force leave one as it is.
inline constexpr std::uintmax_t kept_most = 16 * 1024 * 1024;

// The lines a person ran, as steps undo takes back and redo runs again: each view a line
// changed as it was before the line and after, and each change it made to files through
// the port the lines reach files through. Each view keeps its own steps, the lines that
// named it, so undo in one takes back none of another's; a line that hosted a view or
// let one go is its host's, and one to an app's view is the app's, as a desk's layout
// line is the ide's, which `ide: undo` takes back. The hosted views are the views', which
// a step reaches through the port's lookup (A01), so a step brings back what it changed
// and nothing else.
class Undo final {
public:
  // files: the command port's own; views: the hosted views, which a step comes back to;
  // port: the session log, whose groups a step's primitives joined.
  Undo(FilePort &files, ViewLookup &views, Commands &port);
  ~Undo();
  Undo(const Undo &) = delete;
  Undo &operator=(const Undo &) = delete;

  // Around a line a person runs, with the view it names, as the port's lookup says
  // (ViewLookup::begin_step).
  void begin(std::string_view line, std::string_view view);
  // Returns whether the line made, took or wired a node of the start view's own, which a
  // person who took it for a project of theirs is told.
  bool end(std::optional<Groups> groups);
  // The line keeps no step, as a switch or a focus.
  void drop();
  // A part's line answering a person's, in the few frames after it or by naming its group
  // of the session log (send_answering), however long after: until end, what it changes
  // is recorded as from just before it, and end gives that to the step owning the group,
  // so it comes and goes with the step, and what ran between with no step stays.
  void join(std::size_t group);
  // A view the line runs changes, as it was before its first change and as the change
  // leaves it, and whether it is a project, as a step keeps an app's view whole only when
  // the line named it, and else only what it hosts, while the line changed what is
  // hosted. Changed by a line no step keeps, or as its manifest is read again, what that
  // changed is stamped (stamp).
  void note(std::string_view name, bool project, const View &before, const View &after);
  // A change of the line running that neither its views nor its files hold, as a
  // project's save point moving, which its owner makes again through the function: false
  // takes it back at undo, true makes it again at redo. None while no line runs.
  void joins(std::function<void(bool again)> change);
  // The file port the lines reach files through, which keeps each change of a step.
  FilePort &files();
  // How many steps of the view, by its name, undo keeps, those a later step of another
  // view holds back for now too.
  std::size_t done(std::string_view view) const;
  // undo, or redo when again, of the view, by its name, answering what it took back or
  // ran again. file: the file and line running, as Commands::where names it, empty for a
  // line typed or sent, which a refusal for want of a step names.
  void
  take_back(Call &call, std::string_view view, bool again, std::string_view file = {});

private:
  // A line a person ran, and the port that keeps its changes to files.
  struct Step;
  class Recorded;

  static bool owns(const Step &step, std::size_t group);
  void keep_apart(Step &step);
  void stamp(std::string_view view, const View &was, const View &is);
  bool stamped(std::string_view view, std::string_view item, std::uint64_t moment) const;
  void forget_stamps();
  void adopt(Step answer, std::optional<Groups> groups, std::uint64_t order);
  void drop_undone(const Step &step);
  [[noreturn]] void
  nothing(std::string_view view, bool again, std::string_view file) const;
  std::string unsaved_by(const Step &step) const;
  std::string later_app(const Step &step) const;
  void check_others(const Step &step, bool again) const;
  static std::optional<std::string> shared(const Step &one, const Step &other);
  static std::optional<std::string>
  changed_both(const Step &one, const Step &other, const std::string &view);
  static std::optional<std::string> relies(const Step &later, const Step &earlier);
  void check(const Step &step, bool again);
  static void check_paths(const Step &step, bool again);
  void check_kept(const Step &step, std::size_t index, bool again);
  static std::optional<std::filesystem::path>
  now_at(const Step &step, std::size_t index, std::filesystem::path path, bool again);
  static bool
  past(const Step &step, std::size_t at, std::filesystem::path &path, bool again);
  bool holds(const std::filesystem::path &file, std::string_view text) const;
  void check_made(const Step &step) const;
  static bool made_by(const Step &step,
                      std::size_t made,
                      const std::filesystem::directory_entry &entry);
  void restore(Step &step, bool again);
  void move_files(Step &step, bool again, std::size_t &moved);
  void move_file(Step &step, std::size_t at, bool again);
  void take_folders_back(const Step &step);
  std::string put_files_back(Step &step, bool again, std::size_t moved);
  void remove_tree(const std::filesystem::path &path);
  void restore_views(const Step &step, bool again, bool check);
  bool kept_by_view(const Step &step, const std::filesystem::path &file, bool again);

  ViewLookup &_views;
  Commands &_port;
  std::unique_ptr<Recorded> _recorded; // over the command port's files
  std::unique_ptr<Step> _step;         // the line a person runs now; null for none
  std::optional<std::uint64_t> _joined; // the order of the step the answer running joins
  std::vector<Step> _done;             // the steps undo takes back, the newest last
  std::vector<Step> _undone;           // those it took back, which redo runs again
  std::uint64_t _steps = 0;            // the steps done so far, which orders them
  // Each line's record and each stamp, counted, and when a line no step keeps, or a
  // manifest read again, last changed each item of a view, by `<view>\n<item>` (stamp).
  std::uint64_t _moment = 0;
  std::map<std::string, std::uint64_t, std::less<>> _later;
  bool _restoring = false; // undo or redo puts views back, which is no later line
};

} // namespace VP
