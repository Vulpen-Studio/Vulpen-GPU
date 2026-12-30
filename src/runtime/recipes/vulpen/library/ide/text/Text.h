#pragma once

#include "contracts/Editors.h"
#include "contracts/Font.h"
#include "contracts/GitStatus.h"
#include "contracts/Item.h"
#include "contracts/Label.h"
#include "contracts/Rect.h"
#include "contracts/Typed.h"
#include "runtime/Operator.h"
#include "shared/Caret.h"
#include "shared/Differs.h"
#include "shared/Edit.h"
#include "shared/Labels.h"
#include "shared/Merge.h"
#include "shared/Paths.h"
#include "shared/Scroll.h"
#include "Sources.h"
#include "shared/Syntax.h"

#include <compare>
#include <filesystem>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Text.cpp includes this header, so the class stays in the unnamed namespace, and
// two copies of the part in one binary never clash.
namespace {

// "Behold, a virgin shall be with child, and shall bring forth a son, and they shall call
// his name Emmanuel, which being interpreted is, God with us." Matthew 1:23

// A row as the editor shows it: of a row of the file, the bytes it shows, how many cells
// in from the text's left they start, and whether they end the row, as its last piece. A
// file that wraps shows a row as one piece or more, as the terminal shows its rows; any
// other shows a row as one.
struct Piece {
  std::size_t row = 0;
  std::size_t from = 0;
  std::size_t to = 0;
  std::size_t indent = 0;
  bool ends = true;
};

// A file open in the editor, as typed so far: its text with the caret, the selection and
// the edits to take back (shared/Edit.h), and the part of it shown while another file
// shows. Its restyle says an edit came since inside, widest and pieces were found.
struct Document : Edited {
  std::string path;  // absolute, as open was given it
  bool crlf = false; // most lines end in \r\n, as Windows writes them, and so a new one
  Syntax syntax = Syntax::plain;
  bool wraps = false;       // its rows wrap to the columns shown, as prose's
  std::vector<Open> inside; // what each row starts in: a block comment, or a string
  std::size_t widest = 0;   // the widest row's bytes; none where they wrap
  // Its rows as they show, from the file's top, and the columns they were wrapped to.
  std::vector<Piece> pieces;
  std::size_t wrapped_to = 0;
  Scroll scroll; // the rows shown
  Scroll columns{Scroll::Axis::across};
  // A line or another program deleted its file, whose text it keeps until written or
  // closed.
  bool gone = false;
  // tab new opened it with no name yet: its path is a stand-in in its project's folder,
  // where no file is, until write <file> names it. So is one deleted with changes whose
  // path a file moved to took, its stand-in in the folder it was in.
  bool unnamed = false;
  // The file as it was read or last written, so write sees a change on disk since, by a
  // line or another program, and the editor shows one it holds no changes of.
  std::string disk;
  // The file port's watch of it, from the bind it was opened in or the one after; none
  // before, or once it moved.
  VP::File watched;
  // The version of it seen last, and when it is taken in: once it held still, as another
  // program may be half through writing it, or at the latest, as one written all the time
  // shows too.
  std::uint64_t version = 0;
  double still_at = 0.0;
  double latest_at = std::numeric_limits<double>::max();
  // The rows of disk that changed there while the person changed them too, as a Hunk's
  // was, until the text holds the disk's there or is written by force.
  std::vector<Hunk> clashes;
  // What the margin says of each row, none while nothing differs from the disk nor from
  // the last commit, and where rows went, for the tip that shows them; found anew once
  // compared is false, or the commit's blob or whether it has changes is another than
  // those they were found with.
  std::vector<Sign> signs;
  std::vector<Hunk> gone_rows;
  bool compared = false;
  std::string compared_blob;
  bool compared_changed = false;
  // Once ai /diff opened it, its rows as they were then, each after a + where the
  // conversation wrote it, else after a blank, until it closes or another conversation's
  // take their place; and of its rows now, those that still stand, on a ground of their
  // own; none for none.
  std::string standing;
  std::vector<bool> grounds;
};

// A file its files param names that it held not as it bound, to open as the last of its
// chain cooks, and the file port's watch of it from that bind.
struct Reopening {
  std::string path;
  VP::File watched;
};

// Where the text goes in the area, in pixels, and how many rows and columns of it fit;
// no rows when it has no room, or no font. Left of it, the rows' numbers: where their
// column starts, and how many cells the widest takes. Each row shows its number, so a
// line that a log or a build error names is found by eye.
struct Grid {
  glm::ivec2 origin{};
  glm::ivec2 cell{};
  std::size_t rows = 0;
  std::size_t columns = 0;
  glm::ivec2 numbers{};
  std::size_t digits = 0;
};

// The text a person reads and edits, loaded and saved through the file port. It writes
// Labels and Rects and draws nothing, so every text area is this part plus the drawing
// parts and a fix to text reaches them all. Find is one of its commands, so a find bar
// is only a front end on it.
//
// Several text nodes are several editors. Each hands on the editors a connection to its
// before brings, then itself. The last of the chain, whose editors reach no other's
// before, answers the commands for them all. The font draws ASCII: a character past it
// shows as a blank cell a byte, but the caret steps over it whole and no edit splits it.
class Text final : public VP::Operator, public VP_VIEW::Editor {
  void bind(VP::Bind &node) override;
  void cook(VP::Cook &frame) override;
  void command(VP::Call &call) override;

  const std::string &name() const override;
  const std::optional<std::string> &project() const override;
  std::string_view kind() const override;
  bool holds(std::string_view path) const override;
  std::size_t count() const override;
  std::string_view shown() const override;
  bool changed() const override;
  const VP_VIEW::Items &tabs() const override;
  std::string_view unsaved() const override;
  void show(VP::FilePort &files, std::string_view path, VP::File watched) override;
  void write(VP::Call &call, bool force) override;
  void write_as(VP::Call &call, std::string_view path, bool force);
  void begin_name(VP::Call &call, const Document &document) const;
  void open_unnamed(std::string path);
  std::string unnamed_path(VP::Call &call, const VP_VIEW::Editor &editor) const;
  std::string stand_in(VP::FilePort &files, const std::filesystem::path &folder) const;
  void close(VP::Call &call, std::string_view path, bool force) override;
  void
  close_beside(VP::Call &call, std::string_view path, VP_VIEW::Beside beside) override;
  void close_inside(VP::Call &call, std::string_view folder);
  void find(VP::Call &call) override;
  void move(std::string_view path, std::string_view to) override;
  std::span<const std::string> rows() const override;
  std::pair<std::size_t, std::size_t> caret() const override;
  void reveal(VP::FilePort &files,
              std::string_view path,
              std::size_t row,
              std::size_t column,
              std::size_t length) override;
  std::span<const VP_VIEW::Save> saves() const override;
  void keep_save(std::string_view path);
  void jump(VP::Call &call, VP_VIEW::Editor &editor);
  void tell_caret(VP::Call &call) const;
  void tell_saves(VP::Call &call) const;
  void tell_unsaved(VP::Call &call, std::string_view path);
  std::vector<Source> sources(VP::FilePort &files,
                              Listed &listed,
                              const std::string &file,
                              std::span<const std::string> rows,
                              std::string_view name) const;
  void show_source(VP::Call &call, VP_VIEW::Editor &editor, const Source &source);

  template <class Find>
  VP_VIEW::Editor *target(const Find &view_of, std::string_view current);
  VP_VIEW::Editor *holder(std::string_view path) const;
  VP_VIEW::Editor *holder_named(std::string_view name) const;
  void route(VP::FilePort &files, VP_VIEW::Editor *into);
  template <class Find>
  std::string held_elsewhere(const Find &view_of,
                             std::string_view current,
                             std::string_view path) const;
  void take_going(const VP::View &own);

  Grid grid() const;
  bool focused() const;
  void point(VP::Cook &frame, const Grid &grid);
  void press(VP::Cook &frame, const Grid &grid, std::uint32_t presses);
  Spot spot_at(const Document &document, const Grid &grid, bool character = false) const;
  void drift(Document &document, const Grid &grid);
  bool escape(VP::Cook &frame, const VP::Event &event, const Grid &grid);
  void edit(VP::InputPort &input, const VP::Event &event, const Grid &grid);
  bool clip(VP::InputPort &input, Document &document, std::string_view key) const;
  std::optional<Spot>
  moved(const Document &document, std::string_view key, const Grid &grid) const;
  void lay_out(VP::Cook &frame, const Grid &grid);
  void follow(Document &document);
  static void fit(Document &document, const Grid &grid);
  static void measure(Document &document, std::size_t columns);
  const VP_VIEW::Committed *commit_of(const Document &document) const;
  void compare(Document &document);
  void take_standing(VP::Cook &frame);
  std::size_t ground(const Document &document,
                     const Grid &grid,
                     std::size_t rows,
                     std::span<VP_VIEW::Rect> rects) const;
  std::optional<std::size_t> gone_under(const Document &document, const Grid &grid) const;
  void tell_gone(const Grid &grid);
  std::size_t select(const Document &document,
                     const Grid &grid,
                     std::size_t rows,
                     std::span<VP_VIEW::Rect> rects) const;
  void write_lines(VP::Cook &frame,
                   const Document &document,
                   const Grid &grid,
                   std::size_t rows);
  void open(VP::FilePort &files, std::string_view path, VP::File watched);
  void mark_gone(VP::Cook &frame);
  void reread(VP::Cook &frame, std::size_t at);
  bool take_disk(Document &document, std::string_view text);
  std::string show_both(VP::FilePort &files, std::size_t at);
  void follow(VP::FilePort &files, VP::CommandPort &commands);
  void drop(VP::CommandPort &commands, std::size_t at);
  Document take_out(std::size_t at);
  void unname(VP::CommandPort &commands);
  std::string named(const VP::View &own) const;
  void reopen(VP::Cook &frame);
  void open_named(VP::Cook &frame, Text &last);
  void name_files(const VP::View &own, VP::CommandPort &commands);
  void name_tabs();

  VP::Command _write;
  VP::Command _write_force;
  VP::Command _close;
  VP::Command _close_force;
  VP::Command _close_left;
  VP::Command _close_right;
  VP::Command _close_all;
  VP::Command _find;
  VP::Command _move;
  VP::Command _new_tab;
  VP::Command _show_tab;
  VP::Command _jump;
  VP::Command _caret;
  VP::Command _saves;
  VP::Command _unwritten;
  std::string _name; // as the focus names it
  std::string _view; // the one it runs in, where its file param is unset
  std::optional<std::string> _project; // the view its desk is for; none for none
  std::string _kind; // of the panel its app shows it in, as its kind param names it
  // Its own folder, in the library: where its file param counts from, and from which
  // jump reaches the engine's headers, as a node's include path does, where a project's
  // file includes one.
  std::filesystem::path _library;
  const VP_VIEW::Editors *_before = nullptr; // a connection's; none for none
  VP_VIEW::Editors *_editors = nullptr;      // those, then itself
  bool _head = false;                        // it answers the commands for all of them
  std::string _last; // the editor in focus last, by name, which the commands act on
  // What the file param names, from the node's folder; empty while it is not set.
  std::string _file;
  VP::File _watched;     // its watch, which the editor showing it takes
  bool _opening = false; // the param named another file, which opens where the port is
  bool _cooked = false;  // once, so the lines a replay began with are behind it
  // What its files param names, as it last set it or bound, and of those the files it
  // held not as it bound, to open as the last of its chain cooks.
  std::vector<std::string> _files_named;
  std::vector<Reopening> _reopening;
  // The files closed since it last named its files, which a bind before then, as unname's
  // brings, leaves closed, though the param still names them.
  std::vector<std::string> _dropped;
  const VP_VIEW::Rect *_area = nullptr;
  const VP_VIEW::Metrics *_font = nullptr;
  const VP_VIEW::Typed *_typed = nullptr;
  VP_VIEW::Items *_tabs = nullptr; // a tab a file open, for a panel
  // What the last commit holds of the files open, by a connection; none for none.
  const VP_VIEW::GitStatus *_git = nullptr;
  // The rows gone where the pointer is in the margin, for a tooltip, and where they show;
  // and the file and the row they are of, so they are found once.
  VP_VIEW::Items *_tip = nullptr;
  VP_VIEW::Rect *_tip_place = nullptr;
  std::string _told_file;
  std::size_t _told_row = 0;
  // The file its standing param names, the version of it seen last, and until when one
  // new waits for the file it names to open; no index for none.
  VP::File _standing;
  std::optional<std::uint64_t> _standing_seen;
  std::optional<double> _standing_until;
  VP::Upload<VP_VIEW::Rect> _rects;
  VP::Upload<VP_VIEW::Label> _labels;
  VP::Upload<VP_VIEW::Character> _characters;
  std::vector<Document> _documents;
  // The files it saved, each at its newest save, the newest last, as saves answers them.
  std::vector<VP_VIEW::Save> _saved;
  // What the editor holds while files have changes, so quit keeps the run; named with the
  // tabs, from the same labels, so a frame allocates nothing for it (CPP10).
  std::string _unsaved;
  std::size_t _shown = 0; // which of them shows
  glm::vec2 _pointer{};   // as the events so far left it
  bool _dragging = false; // a selection, from a press in the area until it is let go
  bool _shift = false;    // held, so a key that moves the caret selects
  bool _sideways = false; // shift held, as the window says, so the wheel scrolls across
  bool _control = false;  // held, so c, x and v copy, cut and paste
  bool _follow = false;   // the caret moved, so the next layout scrolls it into view
  bool _landing = false;  // by a jump or a find, so it shows with the rows around it
  double _looks_at = 0.0; // the second it next looks for files gone
  Caret _blink;           // the caret's mark, as it blinks
  // The name jump looked for last, and where it found it, which a jump from one of those
  // goes on among.
  std::string _jumped;
  std::vector<Source> _found_last;
};

} // namespace
