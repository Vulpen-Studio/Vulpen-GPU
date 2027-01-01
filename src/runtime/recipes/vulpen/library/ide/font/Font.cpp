#include "contracts/Font.h"
#include "runtime/Operator.h"
#include "shared/Ini.h"
#include "shared/Params.h"

// Static, so each view's copy of this part keeps stb_truetype to itself, and copies in
// two views link into one release binary.
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "He answered and said, Lo, I see four men loose, walking in the midst of the fire, and
// they have no hurt; and the form of the fourth is like the Son of God." Daniel 3:25

// The printable ASCII the Font contract names.
constexpr std::uint32_t first_code = VP_VIEW::first_printable;
constexpr std::uint32_t glyph_count = VP_VIEW::last_printable - first_code + 1;
constexpr std::uint32_t columns = 16; // of glyphs in a row of the atlas
constexpr std::uint32_t glyph_rows = (glyph_count + columns - 1) / columns;
// The tallest cell it bakes: an atlas glyph_rows cells that tall stays under 4096 pixels
// tall and some tens of MB, where a height sized to a tall frame, or zoomed, could ask
// for GB, as the atlas's pixels are made on the CPU before any budget is asked.
constexpr std::uint32_t tallest = 4096 / glyph_rows;
constexpr float zoom_step = 1.1f; // how much larger a step of zoom in draws
constexpr float zoom_least = 0.5f;
constexpr float zoom_most = 4.0f;
constexpr std::string_view kept_file = ".vulpen/font.ini"; // which no build or scan reads
constexpr std::string_view kept_header =
    "# How much larger than its height param the font draws the text, which a restart\n"
    "# keeps. zoom in, zoom out and zoom reset write it; delete it to draw the text at\n"
    "# the font's height again.\n";

// The row zoom = z, as a zoom writes it; with none the font draws at its height. Throws
// naming the first row that is no such zoom (A02).
float zoom_of(std::string_view text) {
  float zoom = 1.0f;
  for (const Row &row : rows_of(text)) {
    const auto pair = key_value(row.text);
    const std::vector<float> numbers =
        pair ? numbers_of(pair->second) : std::vector<float>{};
    if (!pair || pair->first != "zoom" || numbers.size() != 1 ||
        !(numbers[0] >= zoom_least && numbers[0] <= zoom_most))
      throw std::runtime_error(std::format("{}:{}: {} is no zoom = z from {} to {}",
                                           kept_file,
                                           row.line,
                                           row.text,
                                           zoom_least,
                                           zoom_most));
    zoom = numbers[0];
  }
  return zoom;
}

// Whether stb_truetype reads inside a face's bytes as far as it trusts the file: the
// font's tag, the table directory after it, and each table that lists, which a face cut
// short or a file of no font sends past them. Past those it trusts the font, as its own
// warning says, a face being a file a person chose.
bool whole(std::string_view bytes) {
  constexpr std::size_t directory = 12; // an offset table's bytes, before its records
  constexpr std::size_t record = 16;    // a table's: its tag, sum, offset and length
  // A collection's first font's offset follows its own 12 bytes.
  if (bytes.size() < directory + 4)
    return false;
  const auto *const data = reinterpret_cast<const unsigned char *>(bytes.data());
  const auto big_endian = [&](std::size_t at, std::size_t width) {
    std::size_t value = 0;
    for (std::size_t byte = 0; byte < width; ++byte)
      value = value << 8 | data[at + byte];
    return value;
  };
  const int start = stbtt_GetFontOffsetForIndex(data, 0);
  if (start < 0 || static_cast<std::size_t>(start) + directory > bytes.size())
    return false;
  const std::size_t from = static_cast<std::size_t>(start) + directory;
  const std::size_t tables = big_endian(static_cast<std::size_t>(start) + 4, 2);
  if (from + tables * record > bytes.size())
    return false;
  for (std::size_t table = 0; table < tables; ++table) {
    const std::size_t at = from + table * record;
    if (big_endian(at + 8, 4) + big_endian(at + 12, 4) > bytes.size())
      return false;
  }
  return true;
}

// Bakes the font file its face param names at the height its height param gives, times
// its zoom, a cell a glyph, each as wide as the widest, into an atlas that glyphs samples
// a texel a pixel; and how far each glyph moves the next on, its advance, for the parts
// that lay text out (Metrics), as a proportional face's letters are as wide as they are
// drawn. It bakes once the face's bytes or the height change, as an edit of either param
// or a new file does, or the frame's height with a frame_height param, once the zoom
// changes the height, and once image clear empties the
// atlas, so neither a frame nor a rebind for another node's edit bakes (CPP10, C03).
// With zoom = yes it takes the zoom commands, as the one font of an app a person reads
// in, so a view may hold several fonts, and no key of the ide reaches a game's. The
// zoom is a look at the text, not the view, so it stays out of the manifest, in
// .vulpen/font.ini in the node's folder, which a restart reads, and every part that lays
// text out in cells grows with it.
class Font final : public VP::Operator {
  // The ports first, so a face refused leaves no other error.
  void bind(VP::Bind &node) override {
    _atlas = node.texture<std::uint8_t>("atlas");
    _font = node.upload<VP_VIEW::Font>("font", 1);
    _metrics = &node.output<VP_VIEW::Metrics>("metrics");
    const std::string zoom = node.param<std::string>("zoom", "no");
    check_word("zoom", zoom, {"yes", "no"});
    _zooms = zoom == "yes";
    if (_zooms) {
      _zoom_in = node.command("zoom in",
                              "draws the text a step larger, and with it every part that "
                              "lays text out in cells");
      _zoom_out = node.command("zoom out", "draws the text a step smaller");
      _zoom_reset =
          node.command("zoom reset", "draws the text at the font's height again");
      _kept = node.file(kept_file);
    }
    _height = node.param<std::uint32_t>("height");
    if (_height > tallest)
      throw std::runtime_error(std::format(
          "param height = {}: at most {} pixels, as its atlas holds cells that tall",
          _height,
          tallest));
    _frame_height = node.param<std::uint32_t>("frame_height", 0);
    _face = node.param<std::string>("face");
    _rebound = true;
    // In its folder, so the font moves with its view (V03).
    if (_face.find_first_of("/\\") != std::string::npos)
      throw std::runtime_error(std::format(
          "param face = {}: a file of the node's folder, named without a folder", _face));
    if (!_face.empty()) // the loader names a face left unset
      _file = node.file(_face);
  }
  // Written every frame, as it is a few bytes, so a buffer made anew for a connection
  // holds the Font too. Shaders read it from the buffer, and C++ that lays text out
  // from metrics, so both measure with the font that draws.
  void cook(VP::Cook &frame) override {
    look(frame);
    _sized = sized(frame.resolution().y);
    // Once after a bind: another face, or its file changed on disk, reads as new bytes.
    if (std::exchange(_rebound, false) && frame.files().text(_file) != _baked_from)
      _baked = {};
    if (_baked.font.count == 0 || _baked.font.cell.y != height() || frame.empty(_atlas)) {
      _baked = bake(frame);
      _baked_from = frame.files().text(_file);
    }
    frame.write(_font).front() = _baked.font;
    *_metrics = _baked;
  }

  // The zoom the .ini holds, read again once it changes on disk. One that holds a
  // mistake is named in the log, and the font draws at its height, as one does that takes
  // no zoom.
  void look(VP::Cook &frame) {
    if (!_zooms) {
      _zoom = 1.0f;
      _read.reset();
      return;
    }
    const std::string_view kept = frame.files().text(_kept);
    if (_read && kept == *_read)
      return;
    _read.emplace(kept);
    try {
      _zoom = zoom_of(kept);
    } catch (const std::runtime_error &mistake) {
      _zoom = 1.0f;
      frame.log(VP::Level::error,
                std::format("{}; the font draws at its height", mistake.what()));
    }
  }

  // From what the .ini holds now, so two zooms in a frame make two steps, written whole
  // (RA04); the font draws it from its next frame. It answers the zoom it leaves, naming
  // the bound that held it (RV10), as a key's chord sends it once a press, no line a
  // front end sends at a high rate. An .ini that holds a mistake refuses it, naming the
  // line, so no zoom writes over what a person typed.
  void command(VP::Call &call) override {
    const float zoom = zoom_of(call.files().text(_kept));
    float to = 1.0f;
    if (call.is(_zoom_in))
      to = std::min(zoom * zoom_step, zoom_most);
    else if (call.is(_zoom_out))
      to = std::max(zoom / zoom_step, zoom_least);
    call.files().save(_kept, std::format("{}zoom = {:.3f}\n", kept_header, to));
    const std::string drawn = std::format("{:.3f} times the font's height", to);
    if (drawn != std::format("{:.3f} times the font's height", zoom))
      call.reply(std::format("{} {}",
                             call.is(_zoom_in)    ? "zoomed in to"
                             : call.is(_zoom_out) ? "zoomed out to"
                                                  : "reset the zoom to",
                             drawn));
    else
      call.reply(std::format("left the zoom at {}{}",
                             drawn,
                             to == zoom_most    ? ", the most it takes"
                             : to == zoom_least ? ", the least it takes"
                                                : ""));
  }

  // The height param, or with a frame_height param that height for a frame as tall as
  // it, sized to this frame's: so the text keeps its size beside what the frame shows,
  // on whole pixels, as a value worked out while it runs, which no edit of the view
  // writes; at least a pixel and at most the tallest, and the param's own for a frame of
  // no height, as a panel shut leaves.
  std::uint32_t sized(std::uint32_t frame_height) const {
    if (_frame_height == 0 || _height == 0 || frame_height == 0)
      return _height;
    return static_cast<std::uint32_t>(std::clamp(
        std::lround(static_cast<float>(_height) * (static_cast<float>(frame_height) /
                                                   static_cast<float>(_frame_height))),
        1L,
        static_cast<long>(tallest)));
  }
  // At least a pixel for a height of one, as zoom_least is a half, and at most the
  // tallest; 0 stays 0, which bake refuses.
  std::uint32_t height() const {
    return std::min(
        tallest,
        static_cast<std::uint32_t>(std::lround(static_cast<float>(_sized) * _zoom)));
  }
  VP_VIEW::Metrics bake(VP::Cook &frame) const;

  VP::Texture<std::uint8_t> _atlas;
  VP::Upload<VP_VIEW::Font> _font;
  VP_VIEW::Metrics *_metrics = nullptr;
  VP::Command _zoom_in, _zoom_out, _zoom_reset;
  bool _zooms = false; // whether it takes the zoom commands
  VP::File _kept;
  std::optional<std::string> _read; // the .ini the zoom is from
  float _zoom = 1.0f;
  std::uint32_t _height = 0;
  std::uint32_t _frame_height = 0; // the frame's height its height is for; 0: any
  std::uint32_t _sized = 0;        // the height sized to the frame, before the zoom
  std::string _face;
  VP::File _file;
  VP_VIEW::Metrics _baked;
  std::string _baked_from; // the face's bytes
  bool _rebound = false;
};

// A cell is as wide as the widest glyph's advance and as tall as the height, sized to the
// frame, times the zoom, its baseline where the font's ascent puts it. Ink past a cell's
// edge is cut, so no glyph reaches into its neighbor's cell in the atlas.
VP_VIEW::Metrics Font::bake(VP::Cook &frame) const {
  const std::string_view bytes = frame.files().text(_file);
  if (bytes.empty())
    throw std::runtime_error(
        std::format("face {} is no file of the node's folder, or an empty one", _face));
  const auto *const data = reinterpret_cast<const unsigned char *>(bytes.data());
  stbtt_fontinfo font{};
  if (!whole(bytes) || !stbtt_InitFont(&font, data, stbtt_GetFontOffsetForIndex(data, 0)))
    throw std::runtime_error(std::format("face {} is no font stb_truetype reads", _face));
  const std::uint32_t tall = height();
  const float scale = stbtt_ScaleForPixelHeight(&font, static_cast<float>(tall));
  int ascent = 0, descent = 0, gap = 0, widest = 0;
  stbtt_GetFontVMetrics(&font, &ascent, &descent, &gap);
  VP_VIEW::Metrics metrics;
  for (std::uint32_t glyph = 0; glyph < glyph_count; ++glyph) {
    int advance = 0;
    stbtt_GetCodepointHMetrics(
        &font, static_cast<int>(first_code + glyph), &advance, nullptr);
    widest = std::max(widest, advance);
    metrics.advance[glyph] =
        static_cast<std::uint32_t>(std::lround(static_cast<float>(advance) * scale));
  }
  // A pixel wide at least, as a height of a few pixels rounds a cell's width to none,
  // and the graph divides by the base's.
  const glm::ivec2 cell(
      tall == 0 ? 0 : std::max(1L, std::lround(static_cast<float>(widest) * scale)),
      tall);
  const float unzoomed = stbtt_ScaleForPixelHeight(&font, static_cast<float>(_sized));
  const glm::uvec2 base(
      _sized == 0 ? 0 : std::max(1L, std::lround(static_cast<float>(widest) * unzoomed)),
      _sized);
  if (cell.x <= 0 || cell.y <= 0)
    throw std::runtime_error(std::format("height = {} makes a cell of no size", tall));
  const glm::ivec2 size = cell * glm::ivec2(columns, glyph_rows);
  const int baseline = static_cast<int>(std::lround(static_cast<float>(ascent) * scale));
  std::vector<std::uint8_t> pixels(static_cast<std::size_t>(size.x) * size.y);
  std::vector<unsigned char> ink;
  for (std::uint32_t glyph = 0; glyph < glyph_count; ++glyph) {
    const int code = static_cast<int>(first_code + glyph);
    glm::ivec2 low{}, high{};
    stbtt_GetCodepointBitmapBox(
        &font, code, scale, scale, &low.x, &low.y, &high.x, &high.y);
    const glm::ivec2 box = high - low;
    ink.assign(static_cast<std::size_t>(box.x) * box.y, 0);
    stbtt_MakeCodepointBitmap(&font, ink.data(), box.x, box.y, box.x, scale, scale, code);
    const glm::ivec2 corner = cell * glm::ivec2(glyph % columns, glyph / columns);
    for (int y = 0; y < box.y; ++y)
      for (int x = 0; x < box.x; ++x) {
        const glm::ivec2 at(low.x + x, baseline + low.y + y);
        if (at.x >= 0 && at.y >= 0 && at.x < cell.x && at.y < cell.y)
          pixels[static_cast<std::size_t>(corner.y + at.y) * size.x + corner.x + at.x] =
              ink[static_cast<std::size_t>(y) * box.x + x];
      }
  }
  frame.upload(_atlas, pixels, glm::uvec2(size));
  metrics.font = {.cell = glm::uvec2(cell),
                  .base = base,
                  .atlas = glm::uvec2(size),
                  .columns = columns,
                  .first = first_code,
                  .count = glyph_count};
  return metrics;
}

} // namespace

VP_OPERATOR(Font);
