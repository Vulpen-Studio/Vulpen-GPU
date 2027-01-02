<p align="center"><i>"And God said, Let there be light: and there was light."</i> Genesis 1:3</p>
<br />
<p align="center"><picture>
  <source srcset="docs/images/logo.avif" type="image/avif" />
  <img src="src/runtime/icon/vulpen.png" alt="Vulpen's logo: a white V on a disc, a low light behind it running from gold to night blue in dots, swelling and sinking" width="96" />
</picture></p>
<h1 align="center">Vulpen-GPU</h1>


<p align="center">
  <img src="docs/images/logos/vulkan.svg" alt="Vulkan" height="80" align="middle" />
  &nbsp;&nbsp;&nbsp;
  <img src="docs/images/logos/cplusplus.svg" alt="C++" height="34" align="middle" />
  &nbsp;&nbsp;&nbsp;
  <img src="docs/images/logos/cmake.svg" alt="CMake" height="34" align="middle" />
  &nbsp;&nbsp;&nbsp;
  <img src="docs/images/logos/GLSL_Logo_(Unofficial).svg" alt="GLSL" height="34" align="middle" />
</p>

<picture>
  <source srcset="docs/images/hero.avif" type="image/avif" />
  <img src="docs/images/hero.png" alt="The Vulpen ide: on the left the GLSL of the lamp in the ray-cubes example, and on the right the project's graph and what it ray traces: one light over dark water, mirrored in the waves and in the cubes afloat around it" width="100%" />
</picture>

<p align="center">
  <b><br />Write C++ and GLSL side by side. Wire them as a graph. Change them while they run.</b><br />
  A platform for GPU programs on Vulkan, for real-time graphics and compute alike. A program is raw C++ and GLSL that share names, structs and buffers, wired as nodes in a small manifest. A project is nothing but readable files, and every action is a command, so it lives in git, runs with or without a window, and is scripted, replayed and tested with no GPU at all. For games, simulations and live visuals, on Linux and Windows.
</p>

<p align="center">
  <a href="#quick-start">Try it</a> ·
  <a href="#change">Change</a> ·
  <a href="#how-it-works">How it works</a> ·
  <a href="#write">Write</a> ·
  <a href="#wire">Wire</a> ·
  <a href="#run">Run</a> ·
  <a href="#how-it-is-made">How it is made</a> ·
  <a href="#license">License</a>
</p>

<p align="center">
  <a href="https://github.com/Vulpen-Studio/Vulpen-GPU/actions/workflows/ci.yml"><img src="https://github.com/Vulpen-Studio/Vulpen-GPU/actions/workflows/ci.yml/badge.svg?branch=main" alt="CI: Linux x64 and arm64 tests on lavapipe, Windows build" /></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-Apache--2.0-blue" alt="License: Apache-2.0" /></a>
</p>

<a id="quick-start"></a>
## Try it

With the [prerequisites](#prerequisites) below installed:

```bash
git clone https://github.com/Vulpen-Studio/Vulpen-GPU.git Vulpen
cd Vulpen
./run.sh                 # builds the live preset and opens the ide
```

On Windows, in PowerShell, the last line is `.\run.ps1`.

Then make the light your own, in a minute:

1. **Load it.** In the ide's terminal, type `view load ray-cubes`: one light over dark water, ray traced while you watch.
2. **Open its shader.** Type `open Lamp.comp`, and the light's GLSL opens in the editor.
3. **Change it while it runs.** In the line that sets `bright`, change `1.0` to `0.2`, and save. The light dims while it runs.
4. **See it whole.** <kbd>F1</kbd> gives the project the whole window. <kbd>F1</kbd> or <kbd>Shift</kbd>+<kbd>Esc</kbd> brings the ide back, since <kbd>Esc</kbd> alone goes to the project.

Next, [make your own node](#write) in four steps.

<a href="projects/wallpapers"><img src="docs/images/strip-wallpapers.png" alt="Five scenes in pixel art, side by side: a sunset over a lake, northern lights over a cabin, a neon city in the rain, Mount Fuji behind a red torii, and a waterfall under a full moon" width="100%" /></a>

*Five looping scenes that compute shaders draw: type `view load wallpapers`. [Take them as videos](projects/wallpapers) for your own desktop.*

<a id="prerequisites"></a>
<details>
<summary><b>Prerequisites</b></summary>

> [!NOTE]
> Vulpen needs a driver with Vulkan 1.1 or newer, descriptor indexing and buffer device address.

On every system: CMake 3.24 or newer, Python 3, and the Vulkan headers and loader with `glslangValidator` and `spirv-val`, as the [LunarG Vulkan SDK](https://vulkan.lunarg.com/) installs them. Not sure what you have? Start Vulpen: before its first build it names everything missing at once, with the line that installs it.

**Linux:** GCC 13 or newer, or Clang with a standard library that has `std::format`, and the X11 and Wayland headers the bundled GLFW builds against. PulseAudio's headers add sound, which PipeWire desktops play too; without them, Vulpen builds and runs silent. On Ubuntu 24.04 and Debian 13 or newer, the distribution's packages hold all of it:

```bash
sudo apt install build-essential cmake python3 libvulkan-dev glslang-tools spirv-tools \
                 libwayland-dev libxkbcommon-dev xorg-dev libpulse-dev
```

`sudo apt install vulkan-validationlayers` adds Vulkan's validation, which `./run.sh` and a debug build turn on when they find it.

Older releases, such as Ubuntu 22.04 and Debian 12, need a newer GCC beside their own (Ubuntu 22.04 a newer CMake too), named when a build folder is first configured: `CC=gcc-13 CXX=g++-13 ./run.sh`. On Ubuntu 22.04, GCC 13 comes from the toolchain PPA, and CMake from pip, into `~/.local/bin`, which must come before `/usr/bin` on the `PATH`:

```bash
sudo add-apt-repository ppa:ubuntu-toolchain-r/test
sudo apt install g++-13
pip3 install --user cmake    # then cmake --version names 3.24 or newer
```

**Windows:** Visual Studio 2022, or its Build Tools, with the C++ workload, the LunarG Vulkan SDK, CMake and Python. `winget` installs them all; then open a new terminal, which sees them:

```powershell
winget install Microsoft.VisualStudio.2022.BuildTools --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
winget install Kitware.CMake
winget install KhronosGroup.VulkanSDK
winget install Python.PythonInstallManager
```

The ide's parts and `ai` call Python as `python3`. Where yours answers only to `python` or `py`, `run.ps1` makes a `python3` for itself in `out\python3\`. If PowerShell refuses to run `run.ps1`, allow local scripts once with `Set-ExecutionPolicy -Scope CurrentUser RemoteSigned`.

GLFW, GLM, stb, tinyobjloader, sokol_audio and the Vulkan Memory Allocator come with the repository, pinned in [`src/external-libraries/`](src/external-libraries) ([licenses](docs/licenses/README.md)).

Stuck here? [Tell us which line](https://github.com/Vulpen-Studio/Vulpen-GPU/issues/new?template=setup.yml).

</details>

<details>
<summary><b>On a slow GPU</b></summary>

Ray-cubes casts 1920 by 1080 rays whatever the window's size, which an integrated GPU draws slowly. These five lines cast a quarter of them, about three times as fast and less sharp:

```
param set rays size 960,540
node set rays invocations=518400
param set smooth size 960,540
param set tone size 960,540
param set meter size 960,540
```

</details>

<a id="change"></a>
## Change them while they run

<picture>
  <source srcset="docs/images/change.avif" type="image/avif" />
  <img src="docs/images/change.png" alt="Life's lamp shader in the editor beside life running, the terminal under them" width="100%" />
</picture>

*Animated: the `1.0` in life's `Lamp.comp` becomes `0.2` and is saved. The light dims while the cells live on; undo and a second save bring it back. A save takes a second or two to build, shortened here.*

- **Real-time edits.** Save C++ or GLSL while the project runs, and it swaps in.
- **Fractal development.** Develop Vulpen itself the way you develop your project: in Vulpen, while it runs.
- **Agent optimized.** Text commands with one-line answers, headless runs and a quick check make building with coding agents fast, as [`AGENTS.md`](AGENTS.md) shows. In the terminal, `ai` asks [Claude Code](#claude-in-the-terminal) on your own login.

![The ide: the file tree beside the graph of life, one of its boxes showing rows of its shader; under them the terminal, a conversation with Claude Code and the project running](docs/images/ide.png)
*`./run.sh`, or `.\run.ps1` on Windows, opens the ide: a file tree, the graph, a terminal, `ai` and the project running. Double-click a file in the tree or in the graph to open it in the editor, and change it while the project runs.*

<details>
<summary><b>Fractal development</b></summary>

![A dive through Vulpen in its own graph: the repository, src, the runtime, the recipes, the library, its parts, the graph part, and the ide inside its own graph](docs/images/dive.png)
*Animated: the repository, `src/`, the runtime, the recipes, the library, its parts and the part that draws the graph, then the ide inside its own graph.*

We call it fractal development: in a running Vulpen you develop your own project, and Vulpen itself. Vulpen is fractal and extends itself from itself at the lowest possible abstraction level, so one editor and one graph reach every layer of the run: your project's nodes swap in as you save them, the ide's own panels are recipes that swap in the same way, and even the engine's base classes in [`src/baseclasses/`](src/baseclasses) change from inside the run. `quit restart` builds Vulpen again, and the new Vulpen goes on in the same view from the same frame, replaying the edits not yet saved.

</details>

<a id="claude-in-the-terminal"></a>
<details>
<summary><b>Claude in the terminal</b></summary>

Type `ai` and your words at either terminal, and Claude Code answers there, on your own Claude login. It can run lines in the running Vulpen, read its log, and change the code the live build swaps in. Each line it runs is a step `undo` takes back. [`src/tools/claude`](src/tools/claude/README.md) says how to set it up, and how your own Claude Code drives a running Vulpen through the same plugin.

</details>

<details>
<summary><b>More of the ide</b></summary>

- <kbd>F2</kbd> to <kbd>F5</kbd> focus the terminal, the graph, the editor or the output panel.
- Drag a tab to move it alone, or the empty part of a panel's tab strip to move the panel.
- `graph preview` shows a node's image, or rows of a file, in its box in the graph.

![The ray-cubes example in perform mode, filling the window](docs/images/perform.png)
*Perform mode, <kbd>F1</kbd>: the project in the whole window, as it would run on its own.*

![The repository's top in the graph, its folders and the relations between them](docs/images/graph-repository.png)
*`open ./` shows any folder in the graph, with what links its files, a layer each: flow, structure, code, build, docs, engine and runs.*

![The ide's own graph: its recipes and the wires between them](docs/images/graph-ide.png)
*The ide is a view too, made of the library's recipes, so Vulpen is edited with Vulpen.*

</details>

## How it works

<p align="center">
  <img src="docs/images/tile-graph.png" alt="Animated: the last nodes of the ray-cubes example in the graph, smooth, tone and screen; a right press on tone opens its menu, and graph, preview and tone.picture there show the picture tone makes in its box; the same again hides it" width="32%" />
  <img src="docs/images/tile-code.png" alt="Animated: Lamp.comp, the compute shader of the light in the ray-cubes example, in the editor, a value in its main changed by hand, then taken back" width="32%" />
  <img src="docs/images/tile-terminal.png" alt="Animated: the terminal, ls and info rays typed and answered on the ray-cubes example" width="32%" />
</p>

- **Programs are graphs.** A small manifest names the nodes and the connections between them. The graph is that manifest as it runs, and Vulpen places every Vulkan barrier from it.
- **C++ and GLSL meet by name.** A node's C++ asks for its shaders' values, buffers and images by the names the shaders give them, checked against SPIR-V reflection before the first frame.
- **Every action is a command.** Anything the ide does, its presses and drags included, can be typed, scripted with `--source`, or replayed from a log, with no window at all.

<a id="write"></a>
## Write C++ and GLSL side by side

![Inside a node, phase in Sway.cpp fills phase in Sway.vert by name; between nodes, a wire hands wave's results to echo's values](docs/images/strip-two-rules.svg)
*A node is a folder whose files are its code: a C++ class, shaders, or both. Two rules carry all data.*

- **Inside a node, files join by name.** `node.value<float>("phase")` in `Sway.cpp` fills `float phase;` in `Sway.vert`.
- **Between nodes, a wire joins them.** `connect wave.results echo.values` hands node `wave`'s results to node `echo`, and `view save` writes it into the manifest.
- **Contracts, not copies.** What two nodes share is a contract in `contracts/`: a struct that can be written once, in a header both C++ and GLSL include. Vulpen checks that the two agree on it before the first frame.
- **C++ runs its own compute.** In `cook`, a node's C++ can call `frame.dispatch(n)` to run its compute shader over `n` invocations: once for each call, so several times in a frame, or not at all. Vulpen places the barriers between the runs.

<details>
<summary><b>Make your own node, in four steps</b></summary>

Now make your own, in the same terminal. <kbd>F2</kbd>, or a click on it, gives it the keys:

1. **Start a project.** `view new hello` makes the project `hello` in `projects/`, and the lines you type go to it from now on.
2. **Add a node.** `new sway/Sway.cpp sway/Sway.vert sway/Sway.frag` makes the node `sway`: a folder whose files are its code. A triangle sways in the output panel, as `Sway.cpp` hands `Sway.vert` the time each frame.
3. **Change it while it runs.** Double-click `Sway.vert` in the graph, change `0.25` to `0.5` in its `main`, and save: the triangle sways twice as far.
4. **Keep it.** `view save` writes the node into the project's `view.vlp`. Git ignores your projects in `projects/`, so they stay yours: to keep one's history, make its folder a repository of its own.

Every other way data can go is already in your files, commented out and numbered alike in each: `[1]` a param from you, `[2]` a value from C++, `[3]` a buffer from C++, `[4]` a buffer from another node, `[5]` results back to C++, `[6]` and `[7]` images, `[8]` what a draw's stages hand on. To use one, uncomment its lines as the header of each file says, and save. `new wave/Wave.cpp wave/Wave.comp` starts a compute node instead, whose C++ prints what it computed.

</details>

<details>
<summary><b>Learn it from the triangles</b></summary>

<img src="docs/images/strip-triangles.png" alt="The graphs of the seven triangle projects in projects/triangles, each one idea further than the last" width="100%" />

The projects in [`projects/triangles/`](projects/triangles) draw the same turning triangle, each one idea further than the last. Run one with `./run.sh --<name>`, or type `view load <name>` in the ide, and read its `view.vlp` first.

| Project | What it adds | Stands for |
|---|---|---|
| `triangle-shaders` | a node: a folder, whose files are its code; GLSL alone, swapped in as you save, each corner's place and color a param that `param set` changes while it runs | a shader sketch, live tuning |
| `triangle-wire` | a wire: one node's buffer drawn by another | a simulation feeding a picture |
| `triangle-compute` | a wire carrying an image a compute shader fills | image processing, ray tracing as in ray-cubes |
| `triangle` | C++ in a node, writing a buffer its shaders draw | app or game logic on the CPU |
| `triangle-points` | nodes inside a node, which the graph shows as one box | a large graph kept readable |
| `triangle-files` | every file a node of its own: a C++ object between C++ nodes, a contract C++ and GLSL read from one header, a varying between a vertex and a fragment node | parts to swap and reuse |
| `triangle-twin` | one header that both C++ and GLSL include | tables and math the CPU and GPU share |

</details>

<a id="wire"></a>
## Wire them as a graph

<picture>
  <source srcset="docs/images/wire.avif" type="image/avif" />
  <img src="docs/images/wire.png" alt="Animated: in the wallpapers example, its scenes moving, disconnect typed in the terminal takes the wire off the sunset lake, and the output panel goes black; connect joins the city's canvas to the screen's picture, and the wire shows in the graph, the connection in the manifest and the city in the output panel; view save keeps it; then the same lines bring the lake back" width="100%" />
</picture>

*A project is a view: one manifest, `view.vlp`, and a folder for each node. A connection, a wire in the graph, carries a GPU buffer, an image or a C++ object from one node's port to another's: `connect` makes one while the project runs, and `view save` keeps it. Here it moves the screen from the sunset lake of [`wallpapers`](projects/wallpapers) to the city, and back.*

- **Barriers come from the graph.** Each node declares what it reads and writes, and Vulpen places the Vulkan barriers between passes. The graph's `steps` button numbers each node by them: what waits for what, and what may run at the same time.
- **Data stays on the GPU** from node to node, until C++ reads it back.
- **Compute and graphics.** Compute passes and draws in one graph, with depth, multisampling, indirect draws and mip levels.
- **A library of recipes.** A camera, OBJ models, pictures, sound, text and snapshots, each dropped in with `recipe drop` as the project's own copy. `recipe make` turns any node you build into a recipe you can drop into any project.
- **Readable files on open standards.** A project is a manifest and folders of C++20 and GLSL on Vulkan 1.1, so it diffs, reviews and merges like any other code. The host's own compiler builds the C++, and glslang the shaders.

<details>
<summary><b>More on the language</b></summary>

- **A small manifest language.** A few words, each with a closed set of values.
- **Recipes grow by addition.** In the library, the smallest recipes are parts, and a bigger recipe uses smaller ones and connects them, never copying their code.
- **Two nodes can feed each other.** Given `before` ahead of a reader, as `connect wave.results before echo.values`, `echo` runs first and reads what `wave` wrote the frame before, so two nodes can feed each other.

</details>

<a id="run"></a>
## Run it anywhere

![Animated: the terminal, help, then ls and info rays typed and answered on a project](docs/images/cli.png)
*`./run.sh --cli`, or `.\run.ps1 --cli`, runs the same command line at a terminal, with no window: batch compute, tests, scripts and agents need no display.*

- **Headless and scriptable.** Every action is a command: run with no window, script with `--source`, and replay a session saved with `log save` to the same graph. The log holds the lines that changed the graph, not the files they name, so a replay wants the project's files beside it.
- **Deterministic and measurable.** Time counts frames, not the clock, so a script draws the same frames on every run. `probe stats` shows each node's cost on the CPU and the GPU.
- **Broad hardware support.** Vulkan 1.1 and up: x64 and ARM64 processors on Linux, x64 on Windows, NVIDIA and AMD graphics cards, and even the CPU alone, with no graphics card, through lavapipe.
- **Exportable.** `view export` builds a project as a program of its own, for Linux or Windows; its players get none of its source code.

### Build and test

`python3 src/tools/check.py quick`, or `python src\tools\check.py quick` on Windows, configures, builds and tests in about a minute, as CI does on every push. The tests run on lavapipe, Mesa's Vulkan on the CPU, so they need no GPU.

<details>
<summary><b>The commands, and how a run ends</b></summary>

`--size 1280x720` gives a run with no window its frame size, for the pictures the [`snapshot`](src/runtime/recipes/vulpen/library/parts/snapshot) part saves.

`help` lists every command and what it does; `help view` lists those that start with `view`.

| Commands | What they do |
| --- | --- |
| `view new`, `view load`, `view save`, `view save as`, `view rename`, `view remove`, `view list`, `view export` | make, load, save, copy, rename, delete, list and export projects |
| `node add`, `node set`, `node move`, `connect`, `disconnect`, `param set`, `param unset` | change the graph, in the manifest's own words |
| `new`, `copy`, `rename`, `remove`, `open` | make, copy, rename, delete and open a project's files; a folder in a view is a node |
| `param declare`, `connect declare` | write the field a param or a connection fills into a shader, or a connection's input into a node's C++ |
| `recipe list`, `recipe drop`, `recipe make`, `recipe sync` | the library: list, drop in, make your own, bring a drop up to date |
| `ls`, `info`, `view show`, `probe stats`, `gpu` | what runs: the view's nodes and files, a node's connections, one image, each node's cost, the GPU |
| `undo`, `redo`, `log save`, `source` | take a change back and redo it, save the session as lines, replay lines |
| `search`, `diff`, `git` | the repository the prompt's folder is in |
| `input …`, `window …` | keys, pointer, gamepad and text; the window's title, pointer, vsync, fullscreen and samples |
| `ai …` | ask [Claude Code](#claude-in-the-terminal) |
| `quit`, `quit force`, `quit restart` | end the run, or build Vulpen again and go on where it was |

The ide adds its panels' commands, such as `panel move` and `cd`.

- **When it ends.** A piped run ends when its input ends, unless `--frames` gives the run its length; a `--frames` run leaves the files as the session left them.
- **Unsaved work.** A run that ends with nobody there to answer (the end of input, Ctrl+C, or the close button pressed twice) first sets aside the work no `view save` kept, in `.vulpen/unsaved-<time>.log` beside the start view, which `--source` replays, and then puts each project back as its last save left it. A file a node wrote where its param says, as a picture, stays. `quit force` does the same before it ends the run.
- **What the ide keeps.** How you left the ide is kept beside each view, in its `.vulpen/` folder, and the next run comes back to it. Git ignores that folder but for `graph.ini`, where the graph's boxes are, so a project can carry its arrangement; move a box in one that does and `git status` shows that file, changed or new. It holds a look, not the project: `git restore` takes it back, or leave it.
- **Exit codes.** `vulpen` exits with 0 when all went well, 1 when the run failed (a piped or `--source` line refused, a node in error or on old code, work set aside or lost), and 2 when it never started; its last line says why.

</details>

<details>
<summary><b>Input, window and logs</b></summary>

- **Input and window.** Keyboard, mouse and gamepads; fullscreen, vsync and pointer lock.
- **Extensive logging.** Every run's log names the machine and its GPU driver. A failed run leaves its last lines and a session to replay; a crash leaves its stack as well, and the next start says what crashed and where its report is. The ide then leaves out the project whose node the report names, and says the line that brings it back.

</details>

<details>
<summary><b>Every way to run, build and check</b></summary>

![Ray-cubes on lavapipe: its graph twice, each box filled by what its node costs a frame, on the GPU and on the CPU; under them the terminal answering probe stats, and the project as it draws there](docs/images/heat.png)
*The gpu and cpu buttons under the graph fill each box by what its node costs a frame, and `probe stats` prints the numbers. Here lavapipe draws it all on the CPU.*

| Linux | Windows | What it does |
| --- | --- | --- |
| `./run.sh` | `.\run.ps1` | builds Vulpen and opens the ide (`--ide`, the default) |
| `./run.sh --cli` | `.\run.ps1 --cli` | the command line alone, at the terminal |
| `./run.sh --triangle` | `.\run.ps1 --triangle` | one project of [`projects/`](projects) alone, in its own window |
| `./run.sh --life` | `.\run.ps1 --life` | Conway's Game of Life, its cells stepped on the GPU; a click sets a glider, and `engine seed` sows the cells anew |
| `./run.sh --ray-cubes` | `.\run.ps1 --ray-cubes` | a light over water and mirror cubes, ray traced in compute shaders, three bounces deep: the project in most of the pictures above |
| `./run.sh --wave --log info` | `.\run.ps1 --wave --log info` | headless compute: `wave` fills a buffer and `probe` prints it, until <kbd>Ctrl</kbd>+<kbd>C</kbd>, or for `--frames N` frames |
| `./run.sh ../game/view.vlp` | `.\run.ps1 ..\game\view.vlp` | a project outside `projects/`, such as one in a repository of its own: from then on the build compiles it like one in `projects/`. The build holds one folder of each name, so a second checkout of it, started or loaded, takes the first one's place, and a folder named like a project in `projects/` is refused |
| `./run.sh --debug …` | `.\run.ps1 --debug …` | the `debug` preset, unoptimized, for a debugger, in place of `live`, which is optimized, checks its containers on Linux and swaps a saved node in while it runs |
| `./run.sh --release …` | `.\run.ps1 --release …` | the `release` preset, as it ships: every node linked in, and none swapped |
| `./run.sh --install-desktop` | `.\run.ps1 --install-desktop` | Vulpen in the launcher, by its name and icon, which the dock and alt+tab show too; on Windows a Start menu entry, as `vulpen.exe` carries its icon itself. It writes the files it names, and nothing else |
| `cmake --build --preset debug` | `cmake --build --preset debug` | builds everything the tests run, while `./run.sh` builds only `vulpen` and the projects it opens |
| `ctest --preset debug` | `ctest --preset debug` | the tests, after that build; also `release` and `gpu-validation` (on a GPU, since lavapipe cannot run it), and on Linux `asan`, `asan-kept` and `tsan` |
| `python3 src/tools/check.py quick` | `python src\tools\check.py quick` | configure, build and test, as CI does on every push, and on Linux the names MSVC would refuse, about a minute; `install-hook` runs it before each `git push` |
| `python3 src/tools/check.py full` | | quick, every example made again by typing, every command swept in each state, every engine function's rows against the [bench](src/tools/bench/bench.py)'s records, and the `asan` preset, side by side, about twenty minutes |
| `python3 src/tools/check.py nightly` | | every preset, GPU-assisted validation, the soaks, the long fuzz, the whole command sweep, and every engine function's rows in each context and build, some hours |
| `python3 src/tools/check.py release` | | before `main` moves to a commit, in a worktree of it: the maintainers' verdict on every engine function, then nightly, the commit built as GitHub's source download, and main's own lines and projects run on main's build and this one, compared, some hours |

`--log error|warn|info|debug` sets how much a run says; each run keeps its log in `docs/logs/`, the newest 20.

The tests run headless, and on lavapipe the `wave` golden reads the same on every machine. On Ubuntu and Debian, `sudo apt install mesa-vulkan-drivers` installs it, and CMake finds it as it configures; any other build of it is named with `cmake --preset debug -DVULPEN_TEST_DRIVER=<path>/lvp_icd.json`. Without lavapipe, they run on the machine's own GPU, and the golden compares within its tolerance rather than bit for bit.

</details>

## How it is made

- **Documentation.** [Principles](docs/architecture/principles.md) and [requirements](docs/architecture/requirements.md) decide every design; the [include map](docs/architecture/include-map.md) is the engine on one page. [Statistics](docs/statistics) keep the line counts, start-up times and soak results.
- **Upstream.** Vulpen stays with GLSL and carries its share of it. Whatever its development finds wrong in the shader compiler is reported and fixed upstream, in Khronos' [glslang](https://github.com/KhronosGroup/glslang).
  - Merged: [#4594](https://github.com/KhronosGroup/glslang/pull/4594), a write to a readonly member through a buffer reference is refused.
- **Versions.** Vulpen's versions follow [Semantic Versioning](https://semver.org/). Its public API is the manifest language, the commands, the node API in C++ and GLSL, and the library parts' names, params and contracts. By [principle](docs/architecture/principles.md), a change keeps what a project touches as it was wherever it reasonably can. While the major version is 0, a minor release (0.2 to 0.3) may break a project, and its [release notes](https://github.com/Vulpen-Studio/Vulpen-GPU/releases) say what to change; a patch release (0.2.0 to 0.2.1) only fixes bugs.
- **Thanks.** To [Sascha Willems](https://github.com/SaschaWillems) for the [Vulkan examples](https://github.com/SaschaWillems/Vulkan), and to [Johannes Unterguggenberger](https://github.com/johannesugb) and [Jos Onokiewicz](https://github.com/josokw) for their teaching and early contributions.

<img src="docs/images/strip-closing.png" alt="Game of Life's cells on a sphere of light, rising over a dusk horizon" width="100%" />

## License

*"Let your light so shine before men, that they may see your good works, and glorify your Father which is in heaven."* Matthew 5:16

Copyright 2026 Vulpen Studio, to the glory of Jesus Christ our Lord.

<details>
<summary><b>Apache License 2.0</b></summary>

Vulpen is licensed under the [Apache License 2.0](LICENSE): use it in any project, open or closed source, changed or not. Whoever passes Vulpen on, or a program built with it, gives its license and its [NOTICE](NOTICE) with it, and marks the files they changed; `view export` puts both beside the program. Versions before 0.2.0 were released under the Mozilla Public License 2.0. The libraries in [`src/external-libraries/`](src/external-libraries) keep their own licenses, listed in [`docs/licenses/`](docs/licenses/README.md). The Vulkan, C++ and CMake logos above are [Simple Icons](https://simpleicons.org/) drawings, CC0 1.0; the GLSL logo is [GLSL Logo (Unofficial)](https://commons.wikimedia.org/wiki/File:GLSL_Logo_(Unofficial).svg) by Jim McKeeth, [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/), unchanged. Vulkan and the Vulkan logo are registered trademarks of the Khronos Group Inc.

</details>

<sub>Every release build retakes most of these pictures with [`update-readme-images.py`](src/tools/update-readme-images.py), which replays the commands that make them with no window open.</sub>
