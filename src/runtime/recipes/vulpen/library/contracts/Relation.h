#pragma once

#include "runtime/View.h"

#include <array>
#include <compare>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace VP_VIEW {

// "For there is one God, and one mediator between God and men, the man Christ Jesus;"
// 1 Timothy 2:5

// What links two files, by the layer the graph draws it in, a hue of the theme each,
// which its relations param turns on and off: flow, a connection, which the graph reads
// from the view itself; structure, what a manifest is made of, its nodes, the recipes
// they use, the views it hosts and the files its params name; code, a file including or
// importing another; build, a CMake file naming a file or a folder; docs, a document
// linking a file, or a file citing an id a document defines; engine, data the engine
// carries from one file to another, which no line of either shows whole, as a node's C++
// to the shader whose pass block takes what it binds, or a manifest's param to the file
// taking it; runs, how often a manifest has a shader run, its node's invocations to the
// .comp and its vertex_count and instance_count to the .vert, which the shader names
// nowhere: a param says what value, and these how many times.
enum class Layer : std::uint8_t { flow, structure, code, build, docs, engine, runs };
inline constexpr auto layer_names = std::to_array<std::string_view>(
    {"flow", "structure", "code", "build", "docs", "engine", "runs"});

// From the file that says it to the file or folder it names, by absolute path, so a
// relation reaching past the folder shown keeps both ends; and where the file says it,
// its line, counted from 1, and what there names the other, as an include's name, a
// cited id or a link's target, which the graph shows a developer. In the engine layer,
// from the file the data leaves, at the line that sends it, to the file it reaches, as
// the graph draws a relation from what is used to what uses it; in the runs layer, from
// the manifest, at the line that counts, to the shader run so often, said as the
// manifest's word and its count, as invocations 1024.
struct Relation {
  std::string from;
  std::string to;
  Layer layer = Layer::code;
  std::uint32_t line = 0;
  std::string said;
  // Drawn from the file that says it, in the structure layer and the runs layer too, as
  // a manifest comes before its nodes, which run as its sections say.
  bool onward = false;
  // What the file reached declares of what a manifest gives it or counts, and its line
  // there, so the graph shows both sides: the member of its pass block taking a param,
  // as float amplitude, the C++ asking for one, or the runs a workgroup a .comp gives
  // its node's invocations, as local_size_x = 64. Empty, at line 0, where it declares
  // nothing, as a .vert of its vertex_count, and of every other relation.
  std::string taken;
  std::uint32_t taken_line = 0;

  auto operator<=>(const Relation &) const = default;
};

// What the relations part hands the graph: the relations among the files of the view
// shown, or of the folder its folder param names, whose inside the graph then shows in
// place of the view, as a view's nodes: a node for it, one each folder in it, and one
// each folder in those, named by its path from the folder holding the repository's top,
// joined by /, so a folder keeps its name at every level; the folder going up stops at,
// the repository's top; and the node and its view, so the graph sends the line that
// shows another folder, or the view again.
struct Relations {
  std::string node;
  std::string view;
  std::string folder; // absolute; empty for the view
  // The folder its folder param names, absolute, as soon as a line sets it, which shows
  // once it is read; empty for the view. A level up goes up from it, so two in a row go
  // two levels up.
  std::string asked;
  // The folder going up from asked stops at, absolute, as soon as its reading starts;
  // empty for the view.
  std::string top;
  VP::View tree; // the folder's
  std::vector<Relation> relations;
  std::uint64_t changes = 0; // the readings that changed what it holds, so far
};

// The folder going up from one shown stops at, given the top of its repository, none
// outside one: that top; else the top before while the folder is inside it, so cd .. goes
// back up to the first folder gone into; else the folder itself. The relations part finds
// it as a reading starts, and the graph for a line that comes before one does (F-446), by
// one rule (RV09).
inline std::string top_from(const std::optional<std::filesystem::path> &repository,
                            const std::filesystem::path &shown,
                            const std::filesystem::path &before) {
  if (repository)
    return repository->string();
  return (!before.empty() && VP::inside(shown, before) ? before : shown).string();
}

} // namespace VP_VIEW
