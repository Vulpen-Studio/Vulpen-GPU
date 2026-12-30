#pragma once

#include "contracts/Relation.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Paths.h"
#include "shared/Poll.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Relations.cpp includes this header, so the class stays in the unnamed namespace,
// and two copies of the part in one binary never clash.
namespace {

// "Whosoever denieth the Son, the same hath not the Father: but he that acknowledgeth the
// Son hath the Father also." 1 John 2:23

// A name a node's C++ binds, as upload<glm::vec2>("corners"), by the file and the line
// that bind it: in its shaders' pass block, which the shader declaring it takes, or a
// port of a C++ connection, input or output; and whether the data leaves the C++ there,
// as an upload's, or reaches it, as a readback's; or a param, which the manifest gives;
// and the call as the line says it, as param<float>("speed").
struct Bound {
  std::filesystem::path file;
  std::string name;
  std::uint32_t line = 0;
  bool sends = false;
  bool pass = false;
  bool param = false;
  std::string said;
};

// A member a shader's pass block declares, by its name and its line, and as the line
// says it, as float speed; and of a .comp the runs a workgroup, by the name workgroup
// below, which no member has, as local_size_x = 64.
struct Declared {
  std::string name;
  std::uint32_t line = 0;
  std::string said;
};
constexpr std::string_view workgroup = "local_size_x";

// A connection a manifest makes, by its name: its writer's port and its readers', as the
// manifest writes them, and the line naming the writer.
struct Wired {
  std::filesystem::path manifest;
  std::string name;
  std::string from;
  std::vector<std::string> to;
  std::uint32_t line = 0;
};

// A param or an image's format a manifest gives a node, by its name and its line, and the
// folder whose files take it; or how often it has the node's shader run, named as its
// word and its count, as invocations 1024, with the ending of the shader run so often.
struct Given {
  std::filesystem::path manifest;
  std::filesystem::path folder;
  std::string name;
  std::uint32_t line = 0;
  std::string_view runs; // a count's: the ending of the shader it runs; empty for none
  bool param = false;    // a param, whose value the files taking it read
};

// What a stage of a draw writes out to the next stage, or reads in from the one before,
// as out vec3 color, by its location, or its name where it gives none, and its line.
struct Varying {
  std::string name;
  std::optional<std::uint32_t> location;
  std::uint32_t line = 0;
  bool out = false;
};

// What the files of a folder bind, declare in their pass blocks and pass from stage to
// stage, as only the files of one folder relate through them, a node's folder holding
// its C++ and its shaders (RV08).
struct InFolder {
  std::vector<const Bound *> bound;
  std::vector<std::pair<const std::filesystem::path *, const std::vector<Declared> *>>
      declared;
  std::vector<std::pair<const std::filesystem::path *, const std::vector<Varying> *>>
      varyings;
};

// The relations a reading of a folder found, kept to show at once when it shows again.
struct Known {
  std::string folder;
  std::vector<VP_VIEW::Relation> relations;
};

// Finds what links the files the graph shows, of the current view or of the folder its
// folder param names, and hands them to the graph as Relations, with the folder's files
// a level deep, hidden ones too, and the top of its repository. A relation is a file
// including or importing another, a CMake file naming one, a document linking one or
// citing an id a document of its docs param's folder defines, or a manifest naming a
// node, a recipe it uses, a view it hosts or a param's file. Or it is what the engine
// carries between files: a node's C++ binding a name its shader's pass block declares, a
// stage of a draw reading what the stage before it writes, C++ loading a shader by its
// SPIR-V's name, a manifest's param to the files taking it, and in a folder shown, a
// manifest's connection between the files of its nodes. Or how often a manifest has a
// shader run, its node's count to that shader. No compiler is asked: it reads
// the lines that say so, as they are on disk, a little a frame, again as what is shown
// changes and as Poll says, a large folder only once a name in it changed. A folder read
// lately shows what was found then at once, while it is read again.
class Relations final : public VP::Operator {
public:
  void bind(VP::Bind &node) override;
  void cook(VP::Cook &frame) override;

private:
  bool renamed(VP::FilePort &files);
  void start(VP::FilePort &files, const VP::View *view);
  bool step(VP::FilePort &files, std::chrono::steady_clock::time_point until);
  bool read_slice(VP::FilePort &files, Listed &listed);
  bool recall();
  void index_folders();
  void publish_tree();
  void publish(VP::Cook &frame);
  void relate_seams();
  void relate_stages();
  void relate_wires();
  void relate_given();
  std::optional<std::pair<std::filesystem::path, std::uint32_t>> port_file(
      const std::filesystem::path &folder, std::string_view port, bool writes) const;

  VP_VIEW::Relations *_relations = nullptr;
  std::string _folder;
  std::string _docs;  // the folder whose documents define the ids a file cites
  std::string _shown; // the view read last
  // The view a desk's graph is for, : the start view, as its project param names it; none
  // for one following every view current.
  std::optional<std::string> _project;
  const void *_read_view = nullptr;
  // Its nodes' names and files, as its address may come back for an edited view after two
  // edits between cooks (F-188).
  VP::View _read_nodes;
  bool _stale = true;
  std::uint64_t _frames = 0; // the reading under way took
  std::size_t _bytes = 0;    // the last reading read
  Poll _poll;                // when the next is due
  // A reading under way, which may take frames: the folder's tree and its top, the
  // folders below it to walk and the next of them, the files to read and the next of
  // them, the folders listed, the ids the documents define, the relations found so far,
  // and what was read, a folder listed counting as a page.
  bool _reading = false;
  bool _holding = false; // a folder shown anew, which waits for its relations
  VP::View _tree;
  std::string _top;
  std::vector<std::filesystem::path> _walk;
  std::size_t _walked = 0;
  std::vector<std::filesystem::path> _sources;
  std::size_t _next = 0;
  // The file being read, how much of it is, and how many of its lines.
  std::string _text;
  std::size_t _sliced = 0;
  std::uint32_t _lines = 0;
  std::map<std::string, std::vector<std::string>> _listed;
  std::map<std::string, std::string, std::less<>> _ids;
  std::vector<VP_VIEW::Relation> _found;
  std::size_t _read = 0;
  // The seam between a node's C++ and its shaders, which only both files say together:
  // what C++ binds, and the names each shader's pass block declares, by the shader.
  std::vector<Bound> _bound;
  std::map<std::filesystem::path, std::vector<Declared>> _declared;
  // And between a draw's stages, which only both shaders say together: what each stage
  // writes out and reads in, by the shader.
  std::map<std::filesystem::path, std::vector<Varying>> _varyings;
  // And between the nodes of a folder shown, which its manifests join.
  std::vector<Wired> _wired;
  std::vector<Given> _given; // and what each manifest gives its nodes
  // Those of each folder, while a reading is handed on.
  std::map<std::filesystem::path, InFolder> _in_folder;
  // The folders read last, the newest last.
  std::vector<Known> _known;
};

} // namespace
