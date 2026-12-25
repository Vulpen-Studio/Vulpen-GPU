#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace VP {

struct Recipes;
struct View;

// "Heaven and earth shall pass away, but my words shall not pass away." Matthew 24:35

// What a person wrote around one line of a manifest, so a save puts it back.
struct Note {
  std::string above;    // the comment lines over it
  std::string after;    // the comment that ends it, with the blanks before it
  bool written = false; // by the save running
};
// By the place of the line each belongs to; "" holds the comments after the last line.
using Notes = std::map<std::string, Note, std::less<>>;

// What a manifest's next save knows of its comments beside the file: those of the lines
// its saves took out, which come back with those lines, as undo brings a node back, and
// each node whose folder was renamed since the last, by its old name and its new, whose
// comments go along, as a node's folder is its name (RV08).
struct Comments {
  Notes out;
  std::vector<std::pair<std::string, std::string>> renamed;
};

// The .vlp text of a view, both ways, and the folders it names. Load, save and migrate
// are its own commands, so they land in the command log like any edit.
class Manifest {
public:
  // Throws naming the file and line of the first mistake (A02).
  static View load(const std::filesystem::path &file);
  // As load reads the file, but holding the text, as a project's as last saved.
  static View load(const std::filesystem::path &file, const std::string &text);
  // A view with nothing in it yet, named as load names it, which a save writes.
  static View empty(const std::filesystem::path &file);
  // Writes the view over its file in the words load reads, through Files::save (RA04).
  // A comment a person wrote stays over the line it was written over, or at the end of
  // the line it ended, while that line's section or word lives on; comments, where given,
  // keeps those of a line that does not, for the save that writes it again. Returns, for
  // the log, that a file which no longer loads lost its comments, as the view is saved
  // over it.
  static std::vector<std::string> save(const View &view);
  static std::vector<std::string> save(const View &view, Comments &comments);
  // Each node's files as its folder holds them now (RV08), so a file put there is one of
  // them. Returns what changed since the view last listed them, for the log.
  static std::vector<std::string> refresh(View &view);
  // Each folder in the view that no node names, for the log: every folder is a node.
  static std::vector<std::string> unnamed(const View &view);
  // The view as the schedule runs it: each node with its folder, and in a recipe of the
  // library each recipe a node uses unfolded into that node and the nodes inside it,
  // with the params the node sets (V11). Throws naming what does not unfold: a recipe
  // the library lacks, uses that form a cycle (RV06), a node inside no node. A recipe
  // recipes holds is taken from there while the files it was read from are unchanged.
  static View flatten(const View &view, Recipes &recipes);
  // The folder a view's files are in, which the live scan watches: the view's own, or
  // every recipe's, the library's and the apps', for a recipe or an app run as a view.
  static std::filesystem::path root(const View &view);
  // Whether it is one of vulpen's own apps, as the cli or the ide.
  static bool app(const View &view);
};

// The library's recipes as flatten unfolded them, each with the times its manifest, its
// nodes' folders and those of the recipes it uses were written, so a flatten reads again
// only a recipe whose files changed since: every edit flattens its view (C03).
struct Recipes {
  struct Kept; // in Manifest.cpp, which alone reads them

  Recipes();
  ~Recipes();
  Recipes(const Recipes &) = delete;
  Recipes &operator=(const Recipes &) = delete;

  std::vector<Kept> kept;
};

} // namespace VP
