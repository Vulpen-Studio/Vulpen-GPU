#!/usr/bin/env bash
# Build and run Vulpen: ./run.sh [--debug | --release] [--cli | --ide | --<project> |
#                                 view.vlp] [vulpen's options], or ./run.sh --install-desktop;
#                                 ./run.sh --help lists them, and the projects
set -euo pipefail
shopt -s lastpipe # a pipe's last command runs in this shell, so what it reads stays

default=--ide # what runs when no view is named; --cli runs the cli alone

# live is release's flags with the nodes swapped while vulpen runs, its containers checked
# and Vulkan's validation on; --debug builds unoptimized, for a debugger, and --release as
# it ships, every node linked in.
preset=live
if [[ ${1:-} == --debug || ${1:-} == --release ]]; then preset=${1#--}; shift; fi
# Absolute, so the paths vulpen logs read whole, never through ./ (as run.ps1's).
root=$(cd "$(dirname "$0")" && pwd)
recipes=$root/src/runtime/recipes/vulpen
projects=$root/projects
# --install-desktop gives this checkout a desktop entry, which the dock, alt+tab and the
# launcher show Vulpen by, named and with its icon, on Wayland as on X11: the entry's file
# name and StartupWMClass match the window's app id, vulpen (Platform.cpp), and it runs
# this script. It writes the entry and the icon where a desktop reads a person's own,
# names both, and runs nothing else; removing the two takes it back. The entry names the
# icon by its whole path, so a dock started before the icon's folder was made still finds
# it, where a name looked up in the icon theme waits for the dock's next start.
if [[ ${1:-} == --install-desktop ]]; then
  data=${XDG_DATA_HOME:-$HOME/.local/share}
  entry=$data/applications/vulpen.desktop
  icon=$data/icons/hicolor/512x512/apps/vulpen.png
  mkdir -p "${entry%/*}" "${icon%/*}"
  cp "$root/src/runtime/icon/vulpen.png" "$icon"
  cat > "$entry" <<EOF
[Desktop Entry]
Type=Application
Name=Vulpen
GenericName=Vulkan Engine
Comment=Write C++ and GLSL side by side, wire them as a graph, change them while they run
Exec="$root/run.sh"
Icon=$icon
Terminal=false
Categories=Development;IDE;
StartupWMClass=vulpen
EOF
  echo "wrote $entry and $icon"
  exit 0
fi
# The app and project flags are this script's own, and each stands for views, so vulpen
# knows no app or project by name (V05). --cli is the cli's view.vlp, which vulpen
# starts with; --ide adds the ide's, which vulpen hosts beside the projects, as it hosts
# each view named after the first. vulpen's options come before a project and each takes
# a value; any other word is a view, so a project named like an option runs by its path.
# A view.vlp outside projects/, as a project in a repository of its own, builds as one
# there: its folder goes into the build tree's mounted-views (CMakeLists.txt). The tree
# holds one view of each name, so it takes the place of a folder of its name there, as a
# second checkout of a repository does the first's, and one named like a project in
# projects/ is refused, as it would run that project's code.
# --log sets how much the build says too: all of it at debug; at any other level its
# newest line, in place on a terminal, and all of it when it fails (C09). So a long build
# says what it builds, and a quick one leaves nothing behind. Each run's log goes to
# docs/logs/, which git ignores, named for when it started, the newest 20 kept, so a run
# on another machine leaves behind what went wrong: the file keeps info lines whatever
# --log says, and a run that fails or crashes leaves its last lines there (RC09).
# --log-file names another file, and only that one is written.
app() { views=("$recipes/cli/view.vlp"); [[ $1 == --cli ]] || views+=("$recipes/ide/view.vlp"); }
# The project of that name in projects/, or in a folder there that groups projects, as
# triangles/ does: its view.vlp in project, and whether there is one.
project_of() {
  project=
  local found
  for found in "$projects/$1/view.vlp" "$projects"/*/"$1"/view.vlp; do
    [[ -f $found ]] && { project=$found; return 0; }
  done
  return 1
}
# What this script takes, for --help and for a word it does not know: its own words
# first, as vulpen's usage names none of them, then vulpen's, then the projects by name.
words() {
  local found names=()
  for found in "$projects"/*/view.vlp "$projects"/*/*/view.vlp; do
    [[ -f $found ]] && { found=${found%/view.vlp}; names+=("${found##*/}"); }
  done
  cat <<EOF
usage: ./run.sh [--debug | --release] [--cli | --ide | --<project> | view.vlp]
                [--frames N] [--fps N] [--size WxH] [--log error|warn|info|debug]
                [--log-file FILE] [--source FILE]
       ./run.sh --install-desktop
  nothing          the ide, in a window
  --cli            the command line alone, with no window: lines in, answers out
  --<project>      a project in projects/ by its name, as --wave
  view.vlp         a view by its path, as a project in a folder of your own
  --debug          builds unoptimized, for a debugger; --release as it ships
  --frames N       ends the run after N frames; --fps N paces it, 0 not at all
  --size WxH       the frame's size for a run with no window, as 1280x720
  --log LEVEL      how much the run says; --log-file FILE where its log goes
  --source FILE    runs a file of lines first
  --install-desktop  gives this checkout a desktop entry and its icon
projects: ${names[*]}
EOF
}
arguments=()
opened=() # the targets of the projects it opens, as nodes.cmake names them
mounted=() # the folders of those outside projects/
named=false
verbose=false
log=
while (($#)); do
  case $1 in
    --cli | --ide) app "$1"; arguments+=("${views[@]}"); named=true; shift ;;
    --log | --log-file | --frames | --fps | --first-frame | --source | --size | --restart)
      # Said here: vulpen would take the --log-file this script ends the line with for it.
      (($# > 1)) || { echo "$1 needs a value" >&2; words >&2; exit 2; }
      [[ $1 == --log && ${2:-} == debug ]] && verbose=true
      [[ $1 == --log-file ]] && log=${2:-}
      arguments+=("${@:1:2}")
      shift 2 ;;
    --help | -h) words; exit 0 ;;
    --*)
      if project_of "${1#--}"; then
        arguments+=("$project"); named=true
        opened+=("vulpen_view_${1#--}")
      else
        # Named here, before a build: vulpen's own usage names none of this script's
        # words, and every option of vulpen's is a case above.
        echo "$1 is no word of run.sh's, no option of vulpen's and no project in" \
             "${projects#"$root"/}/" >&2
        words >&2
        exit 2
      fi
      shift ;;
    *)
      arguments+=("$1"); named=true
      folder=$(cd "$(dirname -- "$1")" 2>/dev/null && pwd) || folder=
      above=${folder%/*}
      if [[ $above == "$projects" || (${above%/*} == "$projects" && ! -f $above/view.vlp) ]]; then
        opened+=("vulpen_view_${folder##*/}")
      elif [[ -f $folder/view.vlp && $folder != "$root"/src/* ]]; then
        if project_of "${folder##*/}"; then
          echo "$folder is named like the project in ${project%/*}, and a build tree" \
               "holds one view of each name: rename its folder to run it" >&2
          exit 1
        fi
        mounted+=("$folder")
        opened+=("vulpen_view_${folder##*/}")
      fi
      shift ;;
  esac
done
$named || { app "$default"; arguments=("${views[@]}" "${arguments[@]}"); }
if [[ -z $log ]]; then
  log=$root/docs/logs/run-$(date -u +%Y%m%dT%H%M%SZ).log
  runs=("$root"/docs/logs/run-*.log) # by name, so oldest first
  ((${#runs[@]} < 20)) || rm -f -- "${runs[@]:0:${#runs[@]}-19}"
  arguments+=(--log-file "$log")
fi
mkdir -p -- "$(dirname -- "$log")"
# Before the build, which reads them as it configures, each in place of a line of its
# name, as Live.cpp writes them too.
mounts=$root/out/build/$preset/mounted-views
for mount in "${mounted[@]}"; do
  mkdir -p -- "${mounts%/*}" && touch -- "$mounts"
  grep -qxF -- "$mount" "$mounts" && continue
  { awk -F/ -v name="${mount##*/}" '$NF != name' "$mounts"; printf '%s\n' "$mount"; } >"$mounts.new"
  mv -- "$mounts.new" "$mounts"
done

# What a build needs and this machine lacks, all of it at once, with the line that installs
# it on Ubuntu and Debian; 1 and nothing said where it lacks nothing. Asked before a build
# folder is first configured, which it then stops, and after a build failed; never of a
# tree that builds, as CMake may find a header in ways this does not know.
lacking() {
  local missing=() packages=() compiler=${CXX:-} each
  need() { missing+=("$1"); [[ -z ${2:-} ]] || packages+=("$2"); }
  tool() { command -v "$1" >/dev/null; }
  # A header, by its library's name to pkg-config, else in the system's own folder.
  header() { pkg-config --exists "$1" 2>/dev/null || [[ -f /usr/include/$2 ]]; }
  if [[ -z $compiler ]]; then
    for each in c++ g++ clang++; do tool "$each" && { compiler=$each; break; }; done
  fi
  compiler=${compiler%% *}
  if [[ -z $compiler ]] || ! tool "$compiler"; then
    need "a C++ compiler${CXX:+, as CXX names $CXX}" build-essential
  elif ! printf '#if !__has_include(<format>)\n#error\n#endif\n' |
    "$compiler" -std=c++20 -fsyntax-only -x c++ - 2>/dev/null; then
    need "a newer C++ compiler: $compiler has no std::format, as GCC has from 13 on"
  fi
  tool make || tool ninja || need "make" build-essential
  if ! tool cmake; then
    need "CMake" cmake
  elif ! printf '3.24\n%s\n' "$(cmake --version | sed -nE '1s/[^0-9]*([0-9.]+).*/\1/p')" | sort -CV; then
    need "a newer CMake: 3.24 on, and this is $(cmake --version | sed -n 1p)"
  fi
  tool python3 || need "Python 3" python3
  [[ -n ${VULKAN_SDK:-} && -f $VULKAN_SDK/include/vulkan/vulkan.h ]] ||
    header vulkan vulkan/vulkan.h || need "Vulkan's headers and loader" libvulkan-dev
  tool glslangValidator || need "glslangValidator, which compiles shaders" glslang-tools
  tool spirv-val || need "spirv-val, which checks them" spirv-tools
  tool pkg-config || need "pkg-config" pkg-config
  tool wayland-scanner && header wayland-client wayland-client.h ||
    need "Wayland's headers" libwayland-dev
  header xkbcommon xkbcommon/xkbcommon.h || need "xkbcommon's headers" libxkbcommon-dev
  header xrandr X11/extensions/Xrandr.h && header xinerama X11/extensions/Xinerama.h &&
    header xcursor X11/Xcursor/Xcursor.h && header xi X11/extensions/XInput2.h ||
    need "X11's headers" xorg-dev
  ((${#missing[@]})) || return 1
  echo "Vulpen builds itself as it starts, and this machine lacks:"
  printf '  %s\n' "${missing[@]}"
  if ((${#packages[@]})); then
    echo "On Ubuntu 24.04, Debian 13 and newer, this installs what is missing; elsewhere, the"
    echo "same under your system's names:"
    echo "  sudo apt install $(printf '%s\n' "${packages[@]}" | awk '!seen[$0]++' | paste -sd ' ')"
  fi
  echo "More, for older systems too: README.md, Prerequisites. Stuck here? Tell us which line:"
  echo "  https://github.com/Vulpen-Studio/Vulpen-GPU/issues/new?template=setup.yml"
}

# CMake reads the presets from the current folder; vulpen itself runs from the caller's,
# since nothing in it may depend on the working directory. One build runs on a tree at a
# time, as two at once corrupt it: the build folder's build.lock, which a running
# vulpen's builds take too, is held in a subshell, so it is let go before vulpen starts.
# vulpen's target builds the engine, the library and the apps. A project's nodes build
# only for the projects it opens, so a broken one, or one half typed when vulpen last
# quit, never keeps it from starting: its nodes name why, and the live build builds the
# project once it is opened or saved. A release vulpen links every project's nodes, so
# its target builds them all. The full build, cmake --build --preset debug, builds and
# checks every project, and the statistics. A tree an older or failed build left can
# fail where a clean one builds (a cache from another folder or CMake, a file since
# moved), so a failed build runs once more from a clean tree: the cache and every output
# dropped, about 20 s, the compilers the tree was first configured with kept, as
# CC=gcc-14 ./run.sh named them.
retry="the build failed; building once more from a clean tree"
build() (
  cd "$root" && mkdir -p "out/build/$preset"
  exec 9>"out/build/$preset/build.lock"
  if command -v flock >/dev/null; then flock 9; fi
  fresh=()
  if [[ ${2:-} == clean ]]; then
    mapfile -t fresh < <(sed -nE 's/^CMAKE_(C|CXX)_COMPILER:[A-Z]*=(.+)/-DCMAKE_\1_COMPILER=\2/p' \
                           "out/build/$preset/CMakeCache.txt" 2>/dev/null)
    # What --fresh drops, dropped by hand: a CMake before 3.24 refuses --fresh, and its
    # retry would then name the flag in place of the version CMakeLists.txt asks for.
    rm -rf "out/build/$preset/CMakeCache.txt" "out/build/$preset/CMakeFiles"
  fi
  if [[ $1 == vulpen ]]; then cmake --preset "$preset" "${fresh[@]}" || exit; fi
  # A count of jobs: with none, Unix Makefiles start every compile at once.
  cmake --build --preset "$preset" --parallel "$(getconf _NPROCESSORS_ONLN)" --target "$1" ${2:+--clean-first}
)
# Each line kept for a failure, and shown in place cut to the terminal's width, so it
# never wraps onto a row the next line would leave behind.
shown() {
  local line width
  width=$(stty size <&2 2>/dev/null | cut -d' ' -f2) || true
  ((${width:-0} > 1)) || width=80 # a terminal that gives no width
  while IFS= read -r line; do
    said+=$line$'\n'
    [[ -t 2 ]] && printf '\r\033[K%s' "${line:0:width-1}" >&2
  done
  [[ ! -t 2 ]] || printf '\r\033[K' >&2
}
built() {
  said=
  if $verbose; then
    { build vulpen || { echo "$retry"; build vulpen clean || { lacking; false; }; }; } 2>&1 |
      tee -a "$log" || return
    for target in "${opened[@]}"; do (build "$target") 2>&1 | tee -a "$log" || true; done
    return
  fi
  if ! build vulpen 2>&1 | shown; then
    printf '%s' "$said" >>"$log" # the first failure too, as what a clean tree mended
    echo "$retry" | tee -a "$log" >&2
    said=
    build vulpen clean 2>&1 | shown || {
      { printf '%s' "$said"; lacking || true; } | tee -a "$log" >&2
      return 1
    }
  fi
  for target in "${opened[@]}"; do
    said=
    build "$target" 2>&1 | shown && continue
    printf '%s' "$said" >>"$log"
    printf '%s failed to build, so its nodes say why as vulpen starts; the build said it in %s\n' \
      "${target#vulpen_view_}" "$log" >&2
  done
}
# A vulpen that cannot build or ends by a fault leaves no vulpen to ask ai from, so at a
# terminal, with Claude Code installed, the person is offered Claude Code there, told what
# failed and where the run's log is, and once it ends the build and the run start again.
# Any other caller, as a script or a test, gets vulpen in this shell's place, as before.
# vulpen's own codes say how the run ended, its last line why, and need no mending: 0 as
# all went well, 1 as it failed, as a line refused or a node in error, and 2 as it never
# started. So do a hang-up, an interrupt or a kill, 128 and its signal, which a person or
# the system sent; any other signal is a fault.
aboard=false
[[ -t 0 && -t 2 ]] && python3 "$root/src/tools/claude/agent.py" where >/dev/null 2>&1 && aboard=true
lifeboat() {
  $aboard || return 1
  stty sane 2>/dev/null || true # a vulpen that fell may have left the terminal raw
  printf '%s\nAsk Claude Code to mend it here? [y/N] ' "$1" >&2
  local reply
  read -r reply && [[ $reply == [yY]* ]] || return 1
  python3 "$root/src/tools/claude/agent.py" lifeboat "$1 The run's log is $log." || true
}
if [[ ! -f $root/out/build/$preset/CMakeCache.txt ]] && lacking | tee -a "$log" >&2; then
  exit 2
fi
signalled=128
hung_up=129
interrupted=130
killed=143
while :; do
  until built; do lifeboat "Vulpen's engine failed to build, so Vulpen cannot start." || exit 1; done
  $aboard || exec "$root/out/build/$preset/vulpen" "${arguments[@]}"
  status=0
  "$root/out/build/$preset/vulpen" "${arguments[@]}" || status=$?
  ((status < signalled || status == hung_up || status == interrupted || status == killed)) &&
    exit "$status"
  lifeboat "Vulpen ended by signal $((status - signalled)) (exit code $status)." || exit "$status"
done
