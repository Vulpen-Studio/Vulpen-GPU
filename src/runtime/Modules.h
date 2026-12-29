#pragma once

#include "runtime/Operator.h"

#include <array>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace VP {

// "Hath in these last days spoken unto us by his Son, whom he hath appointed heir of all
// things, by whom also he made the worlds;" Hebrews 1:2

// A module a release build links in, by "view/folder", and the entry that registers it.
struct LinkedModule {
  std::string_view module;
  void (*entry)(Registry &);
};

// The C++ of every node's folder, which builds as one module (RV08): each registers its
// operators by the names a manifest's operator word uses.
//
// A dev build loads each folder's module from the build tree, and can swap it; a release
// build finds the same code linked in.
class Modules final : public Registry {
public:
  // A module built against older engine headers than this vulpen's, while the build
  // tree's are its own: a build makes it again, so a node waits for it as for one not
  // built yet. One built against other headers asks for a restart instead.
  struct Outdated : std::runtime_error {
    using std::runtime_error::runtime_error;
  };

  Modules();
  ~Modules();
  Modules(const Modules &) = delete;
  Modules &operator=(const Modules &) = delete;

  // module: "view/folder", the folder from the view's root as the build tree mirrors it;
  // folder: where the build put the module. Throws naming what the module does register
  // when it lacks the class (A02).
  std::unique_ptr<Operator> make(const std::string &module,
                                 const std::filesystem::path &folder,
                                 std::string_view name);
  // The name of the one operator the module registers, which a node naming none runs.
  // Throws naming what it registers when that is none or several (A02).
  std::string sole(const std::string &module, const std::filesystem::path &folder);
  // Modules, as "view/folder", that the build rewrote since they loaded.
  std::vector<std::string> rewritten() const;
  // When the build wrote the module loaded now, which a C++ file of its folder saved
  // since is newer than; none for one linked in, or not loaded.
  std::optional<std::filesystem::file_time_type>
  built_at(const std::string &module) const;
  // Whether the build made the module: linked in, or in the build tree, where a dev build
  // puts it once it first builds the node's folder.
  bool built(const std::string &module, const std::filesystem::path &folder) const;
  // When the build wrote the module in the build tree, loaded or not; none for one
  // linked in, or none built.
  std::optional<std::filesystem::file_time_type>
  written(const std::string &module, const std::filesystem::path &folder) const;
  // Whether the build tree builds modules this vulpen loads: the stamp the build writes
  // beside vulpen from the engine headers is its own (live code rule 6).
  static bool builds_loadable();
  // A live build for these views ended, failed on those, so a node of a view it failed
  // on that it made none of the code of is in error, naming the code missing, where it
  // waited while a build could still make it (A02). A view no build was for keeps what
  // its last build ended as. Unsettled: it failed while files changed under the views, so
  // the views it failed on build again once the files settle, and their nodes wait for
  // that build quietly, not in error. Not loadable: the build tree's engine headers are
  // no longer this vulpen's (builds_loadable), so no shader a build wrote since this one
  // began is read, till a build finds the headers its own again, or a restart.
  void builds_ended(std::span<const std::string> built,
                    std::span<const std::string> failed,
                    bool unsettled = false,
                    bool loadable = true);
  bool build_failed(std::string_view view) const;
  // Whether the last build ended not loadable.
  bool headers_changed() const;
  // The next make() loads the rebuilt module. The caller has destroyed the module's
  // operators first: their code is in it.
  void unload(const std::string &module);
  // While a live build runs, a module it rewrote already is not loaded: the build
  // rewrites the modules one by one, so one loaded midway would run its new code beside
  // the old code of those loaded before, and where a contract they share changed, calls
  // would land in the wrong methods. A node of such a module waits for the build's end,
  // which every build has. So does one of a module a failed build of its view rewrote,
  // which no swap took, till a build of the view succeeds, unsettled or not.
  void building(bool runs);
  // Whether a node of the view must wait to load the module, the view noted if so.
  bool held(const std::string &module,
            const std::filesystem::path &folder,
            std::string_view view);
  // The same for a shader's SPIR-V, which the running build wrote, or is writing still,
  // so a node reading it now could read half of it; and for one a build wrote against
  // other engine headers than this vulpen's, whose frame block this engine does not
  // write.
  bool held(const std::filesystem::path &spirv, std::string_view view);
  // The views whose nodes waited, given once, to bind again as the build ends.
  std::vector<std::string> waited();

private:
  // A module of a dev build. It holds the platform's Library, so Modules.cpp defines it
  // and this header includes no platform code.
  struct Loaded;
  // A module's operators, by the names it registers them under.
  using Registered = std::map<std::string, Make, std::less<>>;

  void add(std::string_view name, Make make) override;
  // What the module registers, entering it first.
  const Registered &entered(const std::string &module,
                            const std::filesystem::path &folder);
  void enter(const std::string &module, const std::filesystem::path &folder);
  void waits(std::string_view view);
  void load(Loaded &loaded);
  void run(const std::string &module, void (*entry)(Registry &));

  std::vector<Loaded> _loaded;
  std::map<std::string, Registered, std::less<>> _operators;
  std::string _entering;
  std::vector<std::string> _failed; // the views whose last live build failed
  bool _building = false;
  std::filesystem::file_time_type _began; // as the last build began
  // A failed view's: as the first of its builds that failed in a row began.
  std::map<std::string, std::filesystem::file_time_type, std::less<>> _failed_since;
  // As the first build began that ended with engine headers not this vulpen's.
  std::optional<std::filesystem::file_time_type> _headers_changed_since;
  std::vector<std::string> _waited;
};

} // namespace VP
