#pragma once

#include "shared/PanZoom.h"
#include "Layout.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>

// Only Graph.h includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: how near the graph shows, which
// part of it, and what it goes to once the boxes are laid out.
namespace {

// "I will instruct thee and teach thee in the way which thou shalt go: I will guide thee
// with mine eye." Psalm 32:8

// Zoomed in this near, the graph shows the inside of the box under the pointer, however
// many boxes home made room for, so a box is gone into as close at every level; zoomed
// out to this share of as near as home is, as far as the wheel goes here, a level up: a
// quarter, then 1.3 times as far again, so a few turns past where the boxes grow small do
// not leave by chance.
constexpr float enter_zoom = 3.0f;
constexpr float leave_share = 0.25f / 1.3f;
// The steps of the wheel a level gone up to stops short of going in again, so a little
// more zoom goes back where the zooming out began.
constexpr int focus_steps = 2;

// What the graph goes to next: home, all it draws; the box a level up was left from,
// which the level shown next has in focus, by a node's or a view's name, or a folder's
// absolute path; or the box of the file or the folder graph show asked for, by its path,
// kept in focus as home is kept, and selected the first time a box shows it.
struct Aim {
  enum class Kind { home, left, asked };
  Kind kind = Kind::home;
  std::string name;
  bool selected = false;
};

// The one owner of the pan and the zoom. A place on the screen is in pixels from the
// area's top left, which is as large as extent says; one on the ground is a box's, at
// zoom 1.
class Eye {
public:
  // How far a turn of the wheel took it: as far out as it goes, where the graph goes a
  // level up, or so near that it goes into the box there.
  enum class Reached { neither, out, in };

  const PanZoom &look() const {
    return _look;
  }

  float zoom() const {
    return _look.zoom;
  }

  // How much larger than the font's glyphs text shows, which is 1 at the font's zoom.
  float text_scale() const {
    return _look.zoom / _font;
  }

  const Aim &aim() const {
    return _aim;
  }

  // Whether it shows home, or the box asked for, as no drag and no wheel moved it since.
  bool kept() const {
    return _kept;
  }

  // Home once the boxes are laid out, whatever was in focus.
  void go_home() {
    _aim = {};
    _due = true;
  }

  // To its aim once the boxes are laid out, as they may lie elsewhere then.
  void aim_again() {
    _due = true;
  }

  // The level shown next shows from home.
  void forget() {
    _aim = {};
  }

  // The level shown next has the box left in focus.
  void leave(std::string box) {
    _aim = {Aim::Kind::left, std::move(box)};
  }

  // The box of a path in focus: at once on the level shown, else once its level shows.
  void ask(std::string path, bool there) {
    _aim = {Aim::Kind::asked, std::move(path)};
    _kept = true;
    _due = _due || there;
  }

  // Whether the box asked for is to be selected, which it is once.
  bool selects() {
    return _aim.kind == Aim::Kind::asked && !std::exchange(_aim.selected, true);
  }

  // It stays where a person sees it, as they moved it or the boxes on it, and lets go of
  // the box asked for.
  void stay() {
    _kept = false;
    if (_aim.kind == Aim::Kind::asked && !_due)
      _aim = {};
  }

  void move(glm::vec2 by) {
    _look.pan += by;
    stay();
  }

  // The wheel's steps, about a place on the screen.
  Reached turn(float steps, glm::vec2 about) {
    const float farthest = _home * leave_share;
    _look.wheel(steps, about, farthest, PanZoom::most * _font);
    stay();
    if (steps < 0.0f && _look.zoom <= farthest)
      return Reached::out;
    return steps > 0.0f && _look.zoom >= std::min(enter_zoom, PanZoom::most) * _font
               ? Reached::in
               : Reached::neither;
  }

  // The area's size, as a panel beside it is dragged wider or narrower: the graph's
  // middle stays in the middle, as the output panel's image does. At home, or at the box
  // asked for, it fits again once due says so.
  void follow_area(glm::uvec2 extent) {
    if (_extent.x != 0)
      _look.recenter(_extent, extent);
    _extent = extent;
  }

  // The font's zoom, as zoom in changes it, is the graph's too, as a browser's zoom is
  // the page's: the boxes keep their size on the ground, laid out in the font's cell at
  // zoom 1, and the graph draws as much nearer or farther as the font's glyphs grew wide,
  // so at home its text is the editor's, glyph for glyph, and control with + never
  // changes how a box fits the ground's lines. At home it goes home again, as the panels'
  // bars grow with the text; elsewhere it zooms about the area's middle.
  void follow_font(float font, glm::vec2 extent) {
    if (font == _font)
      return;
    const float by = font / std::exchange(_font, font);
    const glm::vec2 middle = extent / 2.0f;
    _look.pan = glm::round(middle - (middle - _look.pan) * by);
    _look.zoom *= by;
    _home *= by;
    _due = _due || _kept;
  }

  // Whether it goes to its aim this frame, asked once the boxes are laid out: as
  // something asked it, or as the area changed size while it was kept there, as a window
  // maximized does.
  bool due(glm::uvec2 extent) {
    return std::exchange(_due, false) || (_kept && extent != _homed);
  }

  // All the graph draws, from its top left to its bottom right on the ground, in the
  // middle of the area, a margin round it, whatever the area's shape: at the font's zoom,
  // so the boxes' text is the size the editor's is, the font's glyphs one to one, or as
  // much farther as it needs to fit, wide or tall. Whole pixels, so text at the font's
  // zoom stays as sharp as the font made it. With nothing drawn, as it starts.
  void home(const std::optional<std::pair<glm::vec2, glm::vec2>> &drawn,
            glm::uvec2 extent) {
    _look.home();
    _homed = extent;
    _kept = _aim.kind != Aim::Kind::left;
    if (drawn)
      fit(drawn->first, drawn->second, extent, 0.0f);
    _home = _look.zoom;
  }

  // A box as home shows all of them, but never farther than home.
  void fit(const Placed &box, glm::uvec2 extent) {
    fit(glm::vec2(box.at), glm::vec2(box.at + glm::ivec2(box.extent)), extent, _home);
  }

  // The box a level up was left from in the middle of a place on the screen, as near as
  // two steps of the wheel short of going into it, but never farther than home. Home
  // stays as near as home was, so the steps to go up again stay as many.
  void focus(const Placed &box, glm::vec2 middle) {
    _look.zoom = std::max(std::min(enter_zoom, PanZoom::most) * _font /
                              std::pow(PanZoom::step, static_cast<float>(focus_steps)),
                          _home);
    const glm::vec2 centre = glm::vec2(box.at) + glm::vec2(box.extent) / 2.0f;
    _look.pan = middle - centre * _look.zoom;
  }

private:
  void fit(glm::vec2 low, glm::vec2 high, glm::uvec2 extent, float farthest) {
    const glm::vec2 room(extent);
    const glm::vec2 size = glm::max(high - low, 1.0f);
    const glm::vec2 fits = glm::max(room - 2.0f * glm::vec2(margin_of()), 1.0f) / size;
    _look.zoom = std::max(std::min({_font, fits.x, fits.y}), farthest);
    _look.pan = glm::round((room - size * _look.zoom) / 2.0f - low * _look.zoom);
  }

  PanZoom _look;
  float _home = 1.0f;  // as near as home is, leave_share of which zooming out goes up
  float _font = 1.0f;  // the font's glyphs' zoom, cell over base wide, in _look
  glm::uvec2 _homed{}; // the area's size home was worked out for
  glm::uvec2 _extent{}; // and as follow_area last saw it; zero before the first
  Aim _aim;
  bool _due = false; // until the frame it goes there, which needs the boxes laid out
  bool _kept = false;
};

} // namespace
