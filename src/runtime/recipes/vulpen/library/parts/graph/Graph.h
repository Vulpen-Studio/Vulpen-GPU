#pragma once

#include "contracts/Curve.h"
#include "contracts/Font.h"
#include "contracts/GitStatus.h"
#include "contracts/Graphs.h"
#include "contracts/Item.h"
#include "contracts/Label.h"
#include "contracts/Palette.h"
#include "contracts/Place.h"
#include "contracts/Preview.h"
#include "contracts/Rect.h"
#include "contracts/Relation.h"
#include "contracts/Typed.h"
#include "runtime/Operator.h"
#include "shared/Labels.h"
#include "shared/PanZoom.h"
#include "Arranged.h"
#include "Boxes.h"
#include "Code.h"
#include "Covered.h"
#include "Heat.h"
#include "Hover.h"
#include "Layers.h"
#include "Layout.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Graph.cpp includes this header, so the class stays in the unnamed namespace, and
// two copies of the part in one binary never clash.
namespace {

// "His eyes were as a flame of fire, and on his head were many crowns; and he had a name
// written, that no man knew, but he himself." Revelation 19:12

// A box a drag on a corner pulls, as it was when the corner was pressed: its place, from
// the top left of the boxes inside the box holding it and from the graph's top left, its
// size, the least it may be and the size its rows need; and where its rows end over a
// preview, and how tall they and the preview are as they start, for a box showing one.
struct Pulled {
  std::size_t box = 0;
  glm::ivec2 offset{};
  glm::ivec2 at{};
  glm::ivec2 extent{};
  glm::ivec2 least{};
  glm::ivec2 natural{};
  std::int32_t split = 0;
  std::int32_t split_natural = 0;
  std::int32_t rows_natural = 0;
  std::int32_t preview_natural = 0;
};

// A box pressed: which, where the pointer was then, the boxes a drag moves, each with
// where it was then, and whether it has been dragged, or is a press let go where it was;
// whether shift was held then, and whether the box was selected already, which a press
// let go where it was then takes out; and where the box was from the graph's top left,
// which snaps to the ground's lines. Or a corner of a box pressed, which a drag pulls
// while the opposite corner stays: whether it is a left one and whether a top one, and
// the boxes it pulls, the one pressed first, then the others selected.
struct Grab {
  std::size_t box = 0;
  glm::vec2 from{};
  std::vector<std::pair<std::size_t, glm::ivec2>> moving;
  bool moved = false;
  bool shifted = false;
  bool takes_out = false;
  glm::ivec2 at{};
  std::optional<glm::bvec2> corner;
  std::vector<Pulled> pulled;
  bool divider = false; // the divider over the box's preview, which a drag moves
};

// A file's rows a box shows under its own, and the file they were read from, opened as
// the graph cooks, and its version then, so they are read again once it changed on disk.
struct Previewed {
  std::vector<CodeRow> rows;
  VP::File file;
  std::uint64_t version = 0;
};

// How near a box's image shows, and which part of it (5c): at zoom 1 all that fills the
// box, nearer a part of that, from its top left, as fractions of it, so the same part
// shows as the box changes size, and no edge of the image shows.
struct Look {
  static constexpr float nearest = 16.0f;
  float zoom = 1.0f;
  glm::vec2 from{};
  // Up, a positive turn, zooms in about a point of the box, as a fraction of it, which
  // stays over the same place of the image, as the graph's wheel does (RV09).
  void wheel(float turn, glm::vec2 about) {
    const glm::vec2 under = from + about / zoom;
    zoom = std::clamp(zoom * std::pow(PanZoom::step, turn), 1.0f, nearest);
    from = under - about / zoom;
    keep();
  }
  // The image goes as far as the pointer went, as a fraction of the box.
  void drag(glm::vec2 by) {
    from -= by / zoom;
    keep();
  }
  void keep() {
    const float most = 1.0f - 1.0f / zoom;
    from = {std::clamp(from.x, 0.0f, most), std::clamp(from.y, 0.0f, most)};
  }
};

// The box under a point, and the corner of it the point is on, if any.
struct Under {
  std::size_t box = no_box;
  std::optional<glm::bvec2> corner;
  bool divider = false; // the divider over its preview
};

// Lays out and draws the graph of the current view, a level at a time: the nodes and the
// views it hosts at the top, or the inside of the node its inside param names. A box is
// a node, a view hosted, a file or a folder; a curve is a connection, or a relation
// between files. The manifest holds no places (V04), so the graph lays the boxes out
// itself. A box a person moves or sizes keeps that in .vulpen/graph.ini beside the
// manifest, because a place is a look at the graph, not its plumbing. It owns the
// selection, which select and selected reach as lines (V06). Its own shaders draw the
// ground; it writes Rects, Labels and Curves for the parts that draw over it, cut to its
// area. What presses, drags, the wheel and keys do is said at press(), drag(), pull(),
// turn() and key().
//
// Several graph nodes are several graphs. Each hands on the graphs a connection to its
// before brings, then itself. The last of the chain, whose graphs reach no other's
// before, registers the graph's commands and hands each line to the graph in focus, or
// whose terminal is, or the one of those in focus last, as the editors' chain does.
class Graph final : public VP::Operator, public VP_VIEW::Graph {
public:
  void bind(VP::Bind &node) override;
  void cook(VP::Cook &frame) override;
  void command(VP::Call &call) override;

private:
  const std::string &name() const override;
  bool focused(std::string_view focus) const override;
  const std::optional<std::string> &project() const override;
  std::string_view kind() const override;
  const VP_VIEW::Place &place() const override;
  const std::string &ini() const override;
  bool saved() override;
  void take(std::string_view text) override;
  void share(VP::Cook &frame);
  void select(VP::Call &call) override;
  void selected(VP::Call &call) override;
  void arrange(VP::Call &call) override;
  void answer_selection(VP::Call &call, bool choosing);
  template <class Find>
  VP_VIEW::Graph *target(const Find &view_of, std::string_view current);
  VP_VIEW::Graph *focused_graph(std::string_view focus) const;
  void chain(VP::Bind &node);
  void key(VP::Cook &frame, std::string_view key);
  void show(std::string_view name);
  void arrange(VP::Cook &frame, const std::filesystem::path &beside);
  void build(VP::FilePort &files,
             const VP::View *edited,
             const VP::View *flat,
             std::span<const VP::NodePort> ports);
  void name_tab(VP::Cook &frame);
  void show_view(VP::CommandPort &commands) const;
  void show_folder(VP::CommandPort &commands, const std::filesystem::path &folder) const;
  void home();
  std::optional<std::pair<glm::vec2, glm::vec2>> reach() const;
  void follow_font();
  void follow_menu();
  void follow(VP::Cook &frame, bool room, const VP::Event &event);
  void press(VP::Cook &frame, std::uint32_t presses);
  // A right press opens the menu of what lies under the pointer, as menu.ini names a kind
  // of thing, with the names its lines take; the ground's, its level's, for none. Whether
  // it asked for one.
  bool context(VP::Cook &frame);
  std::pair<std::string, std::string>
  menu_of(VP::Cook &frame, std::size_t at, bool by_row) const;
  std::pair<std::string, std::string> node_menu(VP::Cook &frame,
                                                std::string_view name) const;
  std::pair<std::string, std::string> path_kind(VP::Cook &frame,
                                                const std::filesystem::path &path) const;
  std::pair<std::string, std::string> ground(VP::Cook &frame) const;
  void go_in(VP::Cook &frame);
  std::size_t box_of(std::string_view left) const;
  void focus(std::string_view left);
  void show_asked(VP::Cook &frame);
  void fit_box(const Placed &placed);
  // A folder box's folder, as an absolute path.
  std::filesystem::path folder_of(std::size_t box) const;
  void grab_corner(VP::Cook &frame, const Under &under, bool focusing);
  void drag(glm::vec2 to);
  void pull(glm::vec2 to);
  void keep_preview(const Pulled &pulled, glm::ivec2 from, glm::ivec2 end, bool top);
  void move_divider(glm::vec2 to);
  void nudge(VP::Cook &frame, glm::ivec2 way);
  void remember();
  void undo(VP::Cook &frame, bool again);
  void keep_places(VP::Cook &frame);
  void place_all();
  void release(VP::Cook &frame, bool room);
  bool open(VP::Cook &frame, std::size_t at);
  void turn(VP::Cook &frame, float steps, glm::vec2 about);
  // A frame and a command both go into a box or up a level, as a press and cd do: each
  // the port it sends lines to and reads views from.
  template <class Port> bool enter(Port &port, std::size_t at);
  template <class Port> void into_folder(Port &port, const std::filesystem::path &folder);
  template <class Port> void leave(Port &port);
  bool selected(std::string_view node) const;
  void select(VP::CommandPort &commands, std::span<const std::string> nodes);
  void
  select_after(VP::CommandPort &commands, std::vector<std::string> nodes, bool focusing);
  void select_touched(VP::CommandPort &commands, glm::vec2 from);
  void arrange_anew(VP::FilePort &files);
  void find(VP::Call &call) override;
  void cd(VP::Call &call) override;
  void cd_terminal(VP::Call &call, std::string_view terminal);
  void show_path(VP::Call &call) override;
  void pin(VP::Call &call) override;
  std::string pins_for(const VP::View &own, std::string_view image) const;
  void preview(VP::Call &call) override;
  bool at_level(VP::Call &call, const std::filesystem::path &folder) const;
  void place(const VP::View *edited, const VP::View *flat);
  void erase(VP::Cook &frame, bool force);
  void save(VP::Cook &frame);
  void keep(VP::FilePort &files);
  void follow(VP::FilePort &files);
  void set_previewed(std::vector<std::string> previewed);
  void follow_previews(VP::Cook &frame);
  void write(VP::Cook &frame, glm::uvec2 cell);
  void
  write_box(std::span<VP_VIEW::Rect> rects, std::uint32_t &written, std::size_t at) const;
  void write_corners(std::span<VP_VIEW::Rect> rects, std::uint32_t &written) const;
  void write_select_box(std::span<VP_VIEW::Rect> rects, std::uint32_t &written) const;
  void follow_made(VP::Cook &frame);
  void write_previews(VP::Cook &frame);
  VP_VIEW::Rect preview_of(std::size_t at) const;
  float divider_of(std::size_t at) const;
  void lay_shows();
  std::optional<std::pair<std::size_t, bool>> marked(std::size_t at) const;
  const std::string *entry_in(std::size_t at) const;
  const std::string *shown_in(std::size_t at) const;
  std::size_t box_holding(std::string_view node) const;
  std::size_t image_under(glm::vec2 point) const;
  std::optional<VP_VIEW::Rect> toggle_of(std::size_t at) const;
  void preview_code(VP::Call &call);
  std::string file_in_view(VP::Call &call,
                           const std::filesystem::path &folder,
                           std::string_view word) const;
  std::vector<std::string> previews_now(VP::Call &call) const;
  std::string_view showing(VP::Call &call) const;
  bool makes(VP::Call &call, std::string_view shown, std::string_view image) const;
  void send_previews(VP::CommandPort &commands,
                     const std::vector<std::string> &previewed) const;
  void follow_code(VP::Cook &frame);
  const std::vector<CodeRow> *code_in(std::size_t at) const;
  bool drawn_alone(std::string_view entry) const;
  std::optional<std::uint32_t> alone_image(VP::Cook &frame,
                                           const std::string &entry,
                                           const VP_VIEW::Rect &room,
                                           std::size_t columns);
  void write_code(std::span<const CodeRow> code,
                  glm::vec2 text,
                  glm::uvec2 cell,
                  const VP_VIEW::Rect &room,
                  Labels &written) const;
  std::size_t toggle_under(glm::vec2 point) const;
  bool on_interacting(glm::vec2 point) const;
  void hand(VP::Cook &frame);
  void pan_image(glm::vec2 to);
  void write_labels(VP::Cook &frame, glm::uvec2 cell);
  void write_row(glm::vec2 at,
                 std::string_view row,
                 std::uint32_t role,
                 glm::uvec2 cell,
                 const VP_VIEW::Rect &room,
                 std::span<const VP_VIEW::Rect> over,
                 Labels &written) const;
  void write_curves(VP::Cook &frame);
  void write_tip();
  std::size_t more_under() const;
  std::string cut_under() const;
  std::size_t row_under(std::size_t at) const;
  bool on_text(std::size_t at, std::string_view text) const;
  std::string line_name(std::size_t at) const;
  // The curves near enough a point on screen, where no box lies; none while a drag goes
  // on.
  void curves_under(glm::vec2 point);
  bool hovered(std::size_t end) const;
  bool layer_shown(std::size_t end) const;
  float corner(std::span<const Waypoint> way, std::size_t at) const;
  // Where a place of the graph shows this frame, in pixels from the window's top left.
  glm::vec2 on_screen(glm::vec2 at) const;
  // The middle of a box's port row, at its left edge or its right, on screen.
  glm::vec2 port_of(std::size_t box, std::size_t row, bool right) const;
  // The box drawn last over a point on screen, or none, for the ground.
  std::size_t hit(glm::vec2 at) const;
  // That box, or one whose corner the point is on, as a frame's below its rows.
  Under under(glm::vec2 at) const;
  // Drawn over the others from now on, until another is.
  void raise(std::string_view name);
  VP_VIEW::Rect box(std::size_t at) const;
  // What of a box hides what lies under it: all of it, or of a frame its rows, as the
  // ground shows through below them.
  VP_VIEW::Rect solid(std::size_t at) const;
  VP_VIEW::Rect select_box(glm::vec2 from) const;

  const VP_VIEW::Rect *_area = nullptr;
  const VP_VIEW::Metrics *_font = nullptr;
  const VP_VIEW::Typed *_typed = nullptr;
  // What links the files shown, and the folder shown in place of the view, if any.
  const VP_VIEW::Relations *_relations = nullptr;
  std::string _name; // as the focus names it
  std::string _view; // the one it runs in, where its inside param is set
  // The node whose inside the graph shows, in the view shown; with none, or one that view
  // does not hold, the top.
  std::string _inside;
  VP::Command _select;
  VP::Command _selected;
  VP::Command _arrange;
  VP::Command _find;
  VP::Command _cd;
  VP::Command _show;
  VP::Command _pin;
  VP::Command _preview;
  std::string _pins; // the node keeping its desk's pins, as its pins param names it
  // What the boxes show behind their rows, as its previews param names them: an image by
  // node.port, or a file by its path from the view's folder and its range; a box shows
  // the first it holds. Then the node each is of, by its place.
  std::vector<std::string> _previewed;
  std::vector<std::string> _previewed_nodes;
  // The images the nodes of the view shown make, by node.port, and the ports they were
  // read from, so they are read again only as those change.
  std::vector<std::string> _made;
  const VP::NodePort *_made_from = nullptr;
  // The rows of each file previews names, by its entry, read as it is asked, and anew
  // once its file changed on disk or the boxes are built anew; then each entry whose
  // file could not be read, as that is said once.
  std::map<std::string, Previewed, std::less<>> _code;
  std::set<std::string, std::less<>> _unread;
  std::vector<Shows> _shows; // by box, what each shows under its rows, as laid out
  // How each image a box showed looks, by node.port, as control with the wheel or a drag
  // left it; one not here shows all that fills its box.
  std::map<std::string, Look, std::less<>> _looks;
  // The box whose image a drag with control moves, until the button is let go.
  std::size_t _panning = no_box;
  // The node whose box's image takes the pointer, as its interact param names it; none
  // for none. Whether a press on it hands its project the pointer till it is let go.
  std::string _interact;
  bool _handing = false;
  // A menu its right press asked for, by the focus as that press found it, until the
  // focus moves to the menu, or any press or key comes first, as a menu refused never
  // takes it. Then the node of the menu shown over it, by the focus it took, until the
  // focus leaves it, as a pick, a press elsewhere or escape shuts it; none for none.
  // While one shows no tip shows under it, and the next left press is the menu's.
  std::optional<std::string> _menu_asked;
  std::string _menu_shown;
  // The node of its own view that lends a lone .vert or .frag the stage it lacks, so a
  // box asked to show that file given no range draws it alone, as its stand_ins param
  // names it; none for none, and the box shows the file's rows, as for any file.
  std::string _stand_ins;
  // The files of the view shown that are their node's one draw stage, a .vert or a .frag
  // alone, by their path from the view's folder, as a previews entry names a file.
  std::vector<std::string> _lone;
  // Why each previews entry drawn alone draws nothing, said once, with the rows its box
  // shows in the image's place, laid out columns wide.
  struct Refusal {
    std::string why;
    std::size_t columns = 0;
    std::vector<CodeRow> rows;
  };
  std::map<std::string, Refusal, std::less<>> _alone_refused;
  const VP_VIEW::Graphs *_before = nullptr; // a connection's; none for none
  VP_VIEW::Graphs *_graphs = nullptr;       // those, then itself
  bool _head = false; // it answers the graph's commands for all of them
  std::string
      _last; // the graph in focus last, or its terminal, which the commands act on
  std::vector<std::string> _prompts; // the terminals its place reaches, as named
  // The first's folder param, as its bind read the view: where cd typed there moved it,
  // which the tab's words count from, as that terminal runs them; empty for none.
  std::string _prompt_own;
  VP_VIEW::Place *_place = nullptr;  // where it is, which its tab and the panels name
  VP_VIEW::Place *_here = nullptr;   // the last's: where the graph lines act on is
  std::string _placed;               // the folder asked as the place last followed it
  VP::Upload<VP_VIEW::Rect> _ground; // its area, which its own shaders draw lines on
  VP::Value<glm::vec2> _pan;
  VP::Value<float> _zoom;
  VP::Value<float> _spacing; // the ground's lines', which the boxes snap to
  VP::Upload<VP_VIEW::Rect> _rects;
  VP::Upload<VP_VIEW::Label> _labels;
  VP::Upload<VP_VIEW::Character> _characters;
  VP::Upload<VP_VIEW::Curve> _curves;
  // What each node's box shows of the image its node makes, behind its rows.
  VP::Upload<VP_VIEW::Preview> _previews;
  VP_VIEW::Items *_tabs = nullptr;
  // A layer each, a kind of cost each, manhattan and extras, along the graph's bottom
  // edge.
  VP_VIEW::Items *_buttons = nullptr;
  // The details of the curves under the pointer, a row an Item, and where they show.
  VP_VIEW::Items *_tip = nullptr;
  VP_VIEW::Rect *_tip_place = nullptr;
  // The curves the pointer is over, by end, each with how near, the nearest first.
  std::vector<std::pair<float, std::size_t>> _hovered_curves;
  std::size_t _hovered_more = no_box; // a box whose row for the rest the pointer is over
  Heating _heating; // what the boxes show the cost of, and what each costs this frame
  std::filesystem::path _base; // where the paths of the boxes built are named from
  Shown _layers = every_layer; // as its relations param names them
  bool _manhattan = true; // the curves turn in their lanes, as its manhattan param says
  bool _extras = true;    // outside boxes and dot files show, as its extras param says
  std::string _shown;     // the view the tab names; empty for the start view
  // The view its desk is for, : the start view, as its project param names it; none for
  // a graph following every view current.
  std::optional<std::string> _project;
  std::string _kind;       // of the panel its app shows it in, as its kind param names it
  bool _tab_named = false; // the tab names what shows, named again only as that changes
  // The boxes of the view shown, built again only when the views they were built from
  // change, which each edit replaces, and laid out again only then, as the font's cell
  // changes, or as a box is dragged, so a frame allocates nothing for them.
  Boxes _boxes;
  // Those views, told apart by where they are and never read: the frame after an edit
  // frees them, before the graph cooks, so what a later line or key needs of them the
  // boxes hold (F-400, A01).
  const void *_built_edited = nullptr;
  const void *_built_flat = nullptr;
  // The views the view shown hosts, as this frame reads them and as the boxes were built
  // from, each view's box listing its top nodes.
  std::vector<const VP::View *> _hosted;
  std::vector<const VP::View *> _built_hosted;
  std::string _built_inside;
  std::string _built_folder;
  std::uint64_t _built_changes = 0;
  const VP_VIEW::GitStatus *_git = nullptr; // a connection's; none for none
  std::uint64_t _built_git = 0;             // its readings the boxes showed
  bool _built_extras = true;
  // The ports of the view shown as the boxes were built from, which each rebuild of its
  // schedule replaces, its loose ones that a line could connect each a row.
  std::span<const VP::NodePort> _built_ports;
  Layout _layout;
  glm::uvec2 _laid_cell{};
  bool _laid = false;
  // The nodes selected, by name, in the view named, which select may name before the
  // graph shows it, as a script's does before the first frame.
  std::vector<std::string> _selection;
  std::string _selected_in;
  std::vector<std::string> _closing; // the views the last delete closed, as named then
  std::size_t _closing_done = 0;     // and what undo held then
  // The boxes raised by a press or select, by name, the last over the others, the order
  // the boxes are drawn in, and for each what of the boxes drawn after it hides it, kept
  // so a frame allocates nothing for them.
  std::vector<std::string> _raised;
  std::vector<std::size_t> _order;
  std::vector<VP_VIEW::Rect> _covers;
  std::vector<VP_VIEW::Rect> _over;
  std::string _title; // a box's title as its width shows it, kept so a frame allocates
                      // none
  std::string _more;  // and a box's row standing for the rest, as it counts them
  Arranged _arranged;
  std::map<std::string, History, std::less<>> _histories; // by the .ini each changed
  bool _saved = false;    // the .ini, since the last of the chain asked last
  std::size_t _lines = 0; // the lines undo could take back as this frame's cook began
  std::string _ini;       // where the view shown keeps what is arranged; empty for none
  bool _refused = false;  // its .ini holds a mistake, which no save writes over
  PanZoom _pan_zoom;
  float _home_zoom = 1.0f; // as near as home is, leave_share of which zooming out goes up
  float _drawn = 1.0f;     // the font's glyphs' zoom, cell over base wide, in _pan_zoom
  glm::uvec2 _homed{};     // the area's size home was worked out for
  // Until the frame home is worked out in, which needs the boxes laid out in the area.
  bool _homing = false;
  // Shown from home, or the box graph show asked for in focus, which no drag on the
  // ground or on a box and no wheel has left since.
  bool _at_home = false;
  // The box a level up was left from, which the level shown next shows in focus: a node's
  // or a view's name, or a folder, as an absolute path; empty for none.
  std::string _left;
  // The file or the folder graph show asked for, by its path, which the level shown next
  // keeps in focus, and whether it was selected there yet, once a box showed it; empty
  // for none, as a person moved the graph or went to another level.
  std::string _showing;
  bool _showing_selected = false;
  std::optional<Grab> _grab;
  // What a press that gave it the focus selects, sent at its next cook, once the focus
  // has taken effect, as the chain's last hands select to the graph in focus; none for
  // none.
  std::optional<std::vector<std::string>> _held_select;
  // Where a press on the ground with shift began the select box, until it is let go.
  std::optional<glm::vec2> _select_from;
  glm::vec2 _pointer{};   // as the events so far left it
  Under _hovered;         // what the pointer is over, once the frame laid the boxes out
  bool _dragging = false; // the ground, which the graph follows
  // Where a middle press began, which a drag sideways zooms about until it is let go.
  std::optional<glm::vec2> _zooming;
  bool _shift = false; // held, so a press adds a box to the selection or takes it out
  // Held, so a selects every box, and the wheel and a drag over a box's image move it.
  bool _control = false;
};

} // namespace
