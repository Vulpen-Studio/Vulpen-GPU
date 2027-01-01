# Agents

What a coding agent needs in this repository on top of what people read. The [README](README.md) says what Vulpen is and how to run it, and [CONTRIBUTING.md](CONTRIBUTING.md) says how to build, test and send a change. This file links to them rather than repeating them.

## Read first

To build a project with Vulpen, read [Making things in Vulpen](src/tools/claude/skills/vulpen-live/composing.md) first: nodes, their files, wires and the library, on one page. To change Vulpen itself, read these:

1. [README.md](README.md): the manifest language and the example projects.
2. The [principles](docs/architecture/principles.md) and [requirements](docs/architecture/requirements.md): every design is checked against them, and on a conflict the lower ID wins. A change names the IDs it serves. A change to the cli or the ide meets that app's own page too ([cli](src/runtime/recipes/vulpen/cli/principles.md), [ide](src/runtime/recipes/vulpen/ide/principles.md)), which ranks below them.
3. [`projects/triangles/`](projects/triangles): the same triangle in each project, one idea further each time. Read each `view.vlp` first.

## Build and test with no GPU and no display

- Once the [prerequisites](README.md#prerequisites) are installed, `python3 src/tools/check.py quick` configures, builds and tests in about a minute. On Windows, use `python src\tools\check.py quick` and `.\run.ps1`, with the same flags as `./run.sh`.
- The tests run on lavapipe, Mesa's Vulkan on the CPU (`sudo apt install mesa-vulkan-drivers`), so a container or a CI runner needs no GPU.
- Set `DISPLAY=` and `WAYLAND_DISPLAY=` empty for builds and test runs. Otherwise some tests open windows on the person's screen.
- A change to the engine (`src/baseclasses/`, or `src/runtime/` outside `recipes/`) also needs `check.py full`, which takes about half an hour and most of the machine.

## Drive Vulpen as text

Every action is a command (V06), and every command answers (RV10).

- `./run.sh --cli` runs the command line with no window. Write lines to its input. Each line prints its answer, and a refused line names its cause and the usage it missed. `help` lists the commands. The run ends when its input ends, unless `--frames` gives its length, so keep the input open while a line still needs frames. Work no `view save` kept is then set aside in `.vulpen/` and the run exits 1, so end a script with `view save` or `quit force`. A run `--frames` ends has ended as asked: it exits 0 and sets nothing aside, and what no `view save` kept is gone. The exit code says how the run ended (0 well, 1 failed, 2 never started), and its last line says why.
- Flags: `--source <file>` runs a file of lines first, `--frames <n>` ends the run after n frames, `--size <w>x<h>` gives a run without a window its frame size, and `--log info` makes the run say more.
- `log save <file>` writes the session as lines. `--source <file>` replays them to the same graph (V08), so a bug report can carry one. It holds the lines that changed the graph, not the files they name, so send the project's files with it. A relative path in a line counts from the folder the prompt names: a project's once it is loaded, before that the start view's own, `src/runtime/recipes/vulpen/cli/`, so give the whole path of a file that is to land elsewhere. A name alone, as `log save bug.log`, goes beside the run's own log instead, in `docs/logs/`, and `source bug.log` finds it there.
- To get numbers, run `./run.sh --wave --log info --frames 120`: it fills a buffer on the GPU, and its `probe` node prints it. Without `--frames` it runs until it is stopped. `probe stats` prints what each node costs per frame on the CPU and the GPU.
- To get pictures, use the [`snapshot`](src/runtime/recipes/vulpen/library/parts/snapshot) part: it saves a PNG to the path in its `file` param, with no window open, and with `frames=N` it records N frames in a row for a video. A project that draws into the window has no window where no display is, and says so in two error lines as it loads. These lines take its picture all the same, at `./run.sh --cli --size 640x360`: `view load <project>`, `view switch`, `node add shot recipe=snapshot`, `connect <project>: shot.picture`, `param set shot file <whole path>.png`. The connection ends the error, and the file is written 30 frames on, as the part's `wait` param says, so keep the input open until it is there; `quit force` then leaves the cli's manifest as it was. To drive a run by lines from Python, use `Live` in [`harness.py`](src/tools/tests/harness.py), as [`update-readme-images.py`](src/tools/update-readme-images.py) does; do not write another.
- From Claude Code, the plugin in [`src/tools/claude/`](src/tools/claude/README.md) gives the tools `run` and `log` on a Vulpen running from your folder. Any other agent with an MCP client gets the same two: `python3 src/tools/claude/agent.py serve`, started in the tree, is that server over its standard streams. In the person's own tree that is their run, so ask before you drive it.

## Take care

- Keep counts and sizes small on the person's GPU, and try large ones on lavapipe. Vulpen refuses what does not fit the device's memory budget (RVK02), but a buffer the CPU can see comes out of the machine's RAM.
- You propose, and a person decides (A00). Keep each change small enough to read before it lands. Ask before adding a module, an include edge or an engine command.
- How designs are decided, style, commit subjects and the statistics file: see [CONTRIBUTING.md](CONTRIBUTING.md#how-designs-are-decided).
