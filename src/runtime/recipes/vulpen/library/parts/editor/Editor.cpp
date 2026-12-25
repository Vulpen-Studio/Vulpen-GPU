#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Chains.h"
#include "shared/Ini.h"
#include "shared/Presented.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "I know thy works: behold, I have set before thee an open door, and no man can shut it:
// for thou hast a little strength, and hast kept my word, and hast not denied my name."
// Revelation 3:8

// The port by which each text node hands the chain of editors on to the next one's
// before, as the desks part chains a desk's editors: open hands a file to the chain's
// head, which answers the chain's commands, wherever it is.
constexpr std::string_view editors_port = "editors";

// The frames a node panel focus brings back may take to come, as the docking adds a kind
// its desk left out at its next cook, before the line waiting for it is dropped.
constexpr std::size_t come_back_frames = 120;

// The endings of the image files open hands to the node its images param names, as
// stb_image reads them there, in lower case, as an ending of any case is.
constexpr std::array<std::string_view, 6> image_endings{
    ".png", ".jpg", ".jpeg", ".bmp", ".tga", ".gif"};

bool image(const std::filesystem::path &path) {
  std::string ending = path.extension().string();
  std::ranges::transform(ending, ending.begin(), [](unsigned char letter) {
    return static_cast<char>(std::tolower(letter));
  });
  return std::ranges::find(image_endings, ending) != image_endings.end();
}

// A file's first bytes, which tell whether it is text, as many as git reads to tell.
constexpr std::size_t sniffed_bytes = 8000;
// UTF-8 (RFC 3629): a byte that goes on a character starts with one 1 bit, and a
// character's first byte with none, for ASCII's one byte, or as many as the bytes it
// takes, two to four.
constexpr int going_on = 1;
constexpr int longest_character = 4;

// Where a file's first bytes show it is not text: a zero byte, or a byte that starts no
// UTF-8 character where one starts, or goes on none where one goes on; none for text. A
// character the sniffed bytes cut off counts as text, as its rest lies past them, and
// one the file's end cuts off does not.
std::optional<std::size_t> not_text_at(std::string_view bytes) {
  const std::string_view head = bytes.substr(0, sniffed_bytes);
  for (std::size_t at = 0; at < head.size();) {
    const auto first = static_cast<unsigned char>(head[at]);
    const int ones = std::countl_one(first);
    if (first == 0 || ones == going_on || ones > longest_character)
      return at;
    const std::size_t end = at + (ones == 0 ? 1 : static_cast<std::size_t>(ones));
    if (end > bytes.size())
      return at;
    for (++at; at < std::min(end, head.size()); ++at)
      if (std::countl_one(static_cast<unsigned char>(head[at])) != going_on)
        return at;
  }
  return std::nullopt;
}

// Whether a file or a folder is there, as its folder lists it; normal first, so ./ names
// the folder it stands in, which lists no . in it. A root, as / or C:\, which no folder
// lists, is there while it lists anything.
bool named(VP::FilePort &files, std::filesystem::path path) {
  path = path.lexically_normal();
  if (path.filename().empty())
    path = path.parent_path();
  const std::vector<std::string> names = files.list(path.parent_path().string());
  if (path == path.parent_path())
    return !names.empty();
  const std::string name = path.filename().string();
  return std::ranges::find(names, name) != names.end() ||
         std::ranges::find(names, name + '/') != names.end();
}

// Whether a path names a folder, as its folder lists it with a / after its name, or a
// root, as named finds one.
bool folder(VP::FilePort &files, std::filesystem::path path) {
  path = path.lexically_normal();
  if (path.filename().empty())
    path = path.parent_path();
  const std::vector<std::string> names = files.list(path.parent_path().string());
  if (path == path.parent_path())
    return !names.empty();
  return std::ranges::find(names, path.filename().string() + '/') != names.end();
}

// A target of open's, <view>:<node>, while that view runs: the view and the node.
std::optional<std::pair<std::string, std::string>> running(VP::Call &call,
                                                           std::string_view target) {
  const std::size_t colon = target.find(':');
  if (colon == std::string_view::npos || !call.view(target.substr(0, colon)))
    return std::nullopt;
  return std::pair{std::string(target.substr(0, colon)),
                   std::string(target.substr(colon + 1))};
}

// The kind of panel the editor open hands a file to sits in, as its app names it by the
// kind param of the node named, or, where the desk named left that panel out, of the
// node in its place in another desk; else the kind given: the window_kind param's, for a
// node gone, or the recipe's name, as the part goes by with none.
std::string
kind_named(const VP::View &view, std::string_view named, std::string_view own) {
  if (const std::string_view kind = held_param(view, named, kind_param); !kind.empty())
    return std::string(kind);
  std::string found;
  desk_members(
      view, named, [&](const VP::Node &node, std::string_view inside, const VP::Param &) {
        if (found.empty())
          found = held_param(view, node.name + std::string(inside), kind_param);
      });
  return found.empty() ? std::string(own) : found;
}

// A target of open's in the desk shown, the one for the current view, where the view
// holds desks, each node of them naming the view its desk is for; else the target itself.
// So a picture opened in a project's desk previews there, and the editor's panel shown
// is that desk's. Refused while the desk shown holds none, as it left the kind of panel
// holding it out, as the ide's desks name the kinds: a file opened never goes to another,
// hidden desk.
std::pair<std::string, std::string>
of_desk_shown(VP::Call &call,
              const std::pair<std::string, std::string> &target,
              std::string_view what,
              std::string_view kind) {
  const std::string node =
      desk_node([&](std::string_view name) { return call.view(name); },
                *call.view(target.first),
                target.second,
                call.commands().current());
  if (node.empty())
    throw std::runtime_error(desk_left_out(what, kind));
  return {target.first, node};
}

// Refused while an editor of another desk than the one shown holds the file, as its
// files param names it: a file is open in one editor at a time (A01), so the person
// closes it there first. Said at once, as open is typed, where the editor that would
// take it sees its file param only at its next cook.
void refuse_elsewhere(VP::Call &call,
                      const std::pair<std::string, std::string> &target,
                      std::string_view file) {
  const VP::View *const view = call.view(target.first);
  if (!view)
    return;
  if (const std::optional<std::string> desk =
          listed_elsewhere([&](std::string_view name) { return call.view(name); },
                           *view,
                           target.second,
                           "files",
                           std::filesystem::path(file).lexically_normal().string(),
                           call.commands().current()))
    throw std::runtime_error(open_elsewhere(file, *desk));
}

// The files of that name a view holds, in its nodes' folders (RV08), as it runs, each
// recipe a node uses unfolded, so the ide's nodes hold their recipes' files. A recipe two
// nodes use shows once.
std::vector<std::filesystem::path> held(VP::Call &call, const std::string &name) {
  std::vector<std::filesystem::path> found;
  for (const VP::Node &node : call.unfolded().nodes)
    if (std::ranges::find(node.files, name) != node.files.end() &&
        std::ranges::find(found, node.folder / name) == found.end())
      found.push_back(node.folder / name);
  return found;
}

// A path as the prompt names a folder, from where vulpen started.
std::string shown(const std::filesystem::path &path) {
  return path.lexically_proximate(std::filesystem::current_path()).generic_string();
}

// The person's editor: open hands a file or a folder to the program its program param
// names, or, while the view its window param names runs, a file to the editor there,
// through that editor's file param, as a seam's drag sets a split's ratio, and while a
// graph runs, a folder to the graph by cd, which the graph a line is typed at takes, or
// the one in focus last, so open names no graph, however many a view seats, and while
// the view its images param names runs, an image file to the node there, through its
// file param, as an image-file part previews one. So open is one command with one owner,
// whichever takes the file or the folder (V06). In a window, the panel holding the node
// it goes to shows too, by that view's panel show, or by cd's for the graph, as a person
// who opens a file looks at it, and whatever sent the line, a press, a menu or a script,
// shows it the same way. Where the view holds desks, as the ide holds one each project,
// each node's project param naming the view its desk is for, it is the node of the desk
// shown, as each panel's lines act there.
class Editor final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _program = node.param<std::string>("program");
    // <view>:<node>, with no view for the start view; unset, every file goes
    // to the program, and every folder.
    _window = node.sets("window") ? node.param<std::string>("window") : std::string();
    _images = node.sets("images") ? node.param<std::string>("images") : std::string();
    // The kind of panel the images param's node sits in, which a picture opened while
    // the desk shown has none names; unset, that node's recipe's name.
    _images_kind = node.sets("images_kind") ? node.param<std::string>("images_kind")
                                            : std::string("image-file");
    // The kind of panel the window param's node sits in where no node names it, as once
    // panel close force let it go, which open brings back; unset, its recipe's name.
    _window_kind = node.sets("window_kind") ? node.param<std::string>("window_kind")
                                            : std::string("text");
    _name = node.name();
    _open = node.command("open [<path>]",
                         "opens a text file in the editor in a window while one runs, a "
                         "folder in the graph there and a picture as a preview, showing "
                         "the panel it goes to, else either in the person's editor; with "
                         "none, the view's manifest there, or its folder here");
  }

  // A word that names no folder names a file the view holds, as a project's name does
  // for view load, which two of that name make a mistake; a path names any, by either
  // separator the system knows. A path that names nothing is refused, whichever editor
  // takes it, so a misspelt one fails loud rather than opening as a new, empty file
  // (A02).
  void command(VP::Call &call) override {
    const std::string path = path_of(call);
    const auto images = running(call, _images);
    const auto window = running(call, _window);
    const std::string named =
        shown(path.empty() ? call.view().file : std::filesystem::path(path));
    if (!path.empty() && folder(call.files(), path) &&
        registered("cd", call.commands().usages())) {
      call.commands().send(std::format("cd {}", VP::quoted(path)));
      call.reply(std::format("opened {} by cd", named));
    } else if (images && !path.empty() && image(path)) {
      const auto previewer = of_desk_shown(call, *images, "preview", _images_kind);
      handed(call, _images_kind, previewer, previewer, "file", path);
      call.reply(std::format("opened {} as a preview", named));
    } else if (window) {
      const std::string file = path.empty() ? call.view().file.string() : path;
      readable(call, file);
      refuse_elsewhere(call, *window, file);
      const std::string kind =
          kind_named(*call.view(window->first), window->second, _window_kind);
      const auto editor = of_desk_shown(call, *window, kind, kind);
      handed(call,
             kind,
             editor,
             {editor.first,
              chain_head(*call.view(editor.first), editor.second, editors_port)},
             "file",
             file);
      call.reply(std::format("opened {} in the {}", named, kind));
    } else {
      in_program(call, path);
      call.reply(std::format("opened {} with {}",
                             path.empty() ? shown(call.view().file.parent_path()) : named,
                             _program));
    }
  }

  // The file or folder open names, or none.
  std::string path_of(VP::Call &call) const {
    if (call.arguments().empty())
      return {};
    const std::string word(call.arguments()[0]);
    if (!std::filesystem::path(word).has_parent_path()) {
      const std::vector<std::filesystem::path> found = held(call, word);
      if (found.size() == 1)
        return found.front().string();
      std::string files;
      for (const std::filesystem::path &file : found)
        files.append(files.empty() ? "" : ", ").append(shown(file));
      throw std::runtime_error(
          found.empty()
              ? std::format("the view holds no file named {}; a path names any, as ./{} "
                            "in the folder the prompt shows",
                            word,
                            word)
              : std::format("the view holds {} files named {}: {}; a path names one",
                            found.size(),
                            word,
                            files));
    }
    if (!named(call.files(), word)) {
      const std::filesystem::path path(word);
      const std::vector<std::filesystem::path> there =
          held(call, path.filename().string());
      throw std::runtime_error(std::format(
          "{} names nothing, as a typed path counts from the folder the prompt shows{}",
          path.string(),
          there.empty() ? "" : std::format("; the view holds {}", shown(there.front()))));
    }
    return word;
  }

  // The editor in the window opens text files, so a folder or a file it cannot read is
  // refused here, naming the program's way, before the editor's param names it; and so is
  // a file that is not text, as a picture, a font or a video, which it would show as
  // noise, and a save could write back broken (A02). Only the bytes sniffed are read,
  // and those of a character the last of them starts, so a file of gigabytes costs a
  // page.
  void readable(VP::Call &call, const std::string &file) const {
    std::string bytes;
    try {
      bytes = call.files().first_bytes(file, sniffed_bytes + longest_character);
    } catch (const std::runtime_error &failure) {
      throw std::runtime_error(
          std::format("{}; the editor in the window opens files, and `: param unset {} "
                      "window` sends each to {}",
                      failure.what(),
                      _name,
                      _program));
    }
    if (const std::optional<std::size_t> at = not_text_at(bytes))
      throw std::runtime_error(
          std::format("{} is not text: {} at offset {}; the editor in the window opens "
                      "text files",
                      shown(file),
                      bytes[*at] == '\0' ? "a zero byte" : "no UTF-8",
                      *at));
  }

  // A file or a folder handed to a node through its param, after the panel holding the
  // node shown shows, so a line the docking part refuses changes nothing: the same node,
  // or the last of the chain of editors, wherever it is, which hands a file to the editor
  // holding it, else to the desk shown's. A node its desk let go, as panel close force
  // lets an editor go, comes back as panel focus of its kind, as open names it, adds the
  // kind back, at the docking's next cook, so its param waits for it there (cook) rather
  // than being refused now: each line that came for it, though focus asks for it once.
  // And a node takes one file a frame, as it reads its param at the rebuild a frame
  // begins with, so of several opened at once, as by a menu for each file selected, the
  // ones past the first wait too (F-434).
  void handed(VP::Call &call,
              std::string_view kind,
              const std::pair<std::string, std::string> &shown,
              const std::pair<std::string, std::string> &node,
              std::string_view param,
              const std::string &path) {
    std::string line = std::format(
        "{}: param set {} {} {}", node.first, node.second, param, VP::quoted(path));
    const bool awaited = std::ranges::any_of(_waiting, [&](const Waiting &each) {
      return each.view == node.first && each.node == node.second;
    });
    if (holds(*call.view(node.first), node.second)) {
      call.commands().send(std::format("{}: panel show {}", shown.first, shown.second));
      if (!awaited && !handed_lately(node)) {
        call.commands().send(line);
        _handed.push_back(node);
        return;
      }
    } else if (!awaited) {
      call.commands().send(std::format("{}: panel focus {}", shown.first, kind));
    }
    _waiting.push_back(
        {.view = node.first, .node = node.second, .line = std::move(line)});
  }

  // Whether the view holds the node, as its own or inside the recipe a node of its own
  // uses, as text inside ide.desks.cli.editor, whose name a desk's other nodes start; not
  // inside a group, a node using none, as ide.desks.cli, which a preview-file gone
  // leaves.
  static bool holds(const VP::View &view, std::string_view node) {
    const VP::Node *const holding = holding_node(view, node);
    return holding &&
           (holding->name == node || (!holding->recipe.empty() &&
                                      holding->name == node.substr(0, node.rfind('.'))));
  }

  // Whether a node was handed a file since the cook before, or in it.
  bool handed_lately(const std::pair<std::string, std::string> &node) const {
    return std::ranges::find(_handed, node) != _handed.end();
  }

  // Each line waiting goes, in the order its opens came, once its node is back and took
  // the one before, or is dropped, said, once the node stays away too long (a held state
  // ends).
  void cook(VP::Cook &frame) override {
    const std::vector<std::pair<std::string, std::string>> before =
        std::exchange(_handed, {});
    for (auto each = _waiting.begin(); each != _waiting.end();) {
      const std::pair node(each->view, each->node);
      if (const VP::View *const view = frame.view(each->view);
          view && holds(*view, each->node)) {
        if (handed_lately(node) || std::ranges::find(before, node) != before.end()) {
          ++each;
          continue;
        }
        frame.commands().send(each->line);
        _handed.push_back(node);
      } else if (++each->frames > come_back_frames) {
        frame.log(VP::Level::warn,
                  std::format("{} did not come back, so `{}` was not sent; open again",
                              each->node,
                              each->line));
      } else {
        ++each;
        continue;
      }
      each = _waiting.erase(each);
    }
  }

  void in_program(VP::Call &call, const std::string &path) const {
    const std::vector<std::string> arguments{
        path.empty() ? call.view().file.parent_path().string() : path};
    try {
      call.processes().start(_program, arguments);
    } catch (const std::runtime_error &failure) {
      throw std::runtime_error(std::format(
          "{}; `: param set {} program <name>` names another", failure.what(), _name));
    }
  }

  std::string _program;
  std::string _window;
  std::string _images;
  std::string _images_kind;
  std::string _window_kind;
  std::string _name;
  VP::Command _open;
  struct Waiting {
    std::string view;
    std::string node;
    std::string line;
    std::size_t frames = 0;
  };
  // Param lines for nodes a panel focus brings back, or handed another file lately.
  std::vector<Waiting> _waiting;
  // The nodes handed a file since the cook before, or in it, each by its view and name.
  std::vector<std::pair<std::string, std::string>> _handed;
};

} // namespace

VP_OPERATOR(Editor);
