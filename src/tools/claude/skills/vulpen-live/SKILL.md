---
name: vulpen-live
description: Drive the Vulpen that runs from this folder, live, through the vulpen tools - run lines in its terminal (graph edits, params, views, probes) and read its log. Use when the person asks to look at, try, fix or change something in their running Vulpen, or after editing a node's code, to read what its live build said.
---

# Vulpen, live

The vulpen tools reach the Vulpen that runs from this folder. Use them to see the running graph before you guess from files.

- `run`: lines as typed at Vulpen's terminal, one a line. It returns each answer, or the refusal with its cause and the usage it missed. Each line is a step `undo` takes back, and the session log keeps its edits, so a replay rebuilds them (V08).
- `log`: the newest log lines, as the terminal showed them. `{!!!}` is an error, `{ ! }` a warning, `{out}` a node's own printed lines.

## How to work

1. Find the command. [interface.md](interface.md) names the line each control of the ide sends, so an ask to use the interface is one line. `help` lists them all, and `help <word>` lists one group, as `help view` or `help param`. Every action is a line (V06), so look for one before editing a view.vlp by hand.
2. Read the graph. `ls` lists the view as folders: each node with its files. `info <node>` shows a node's words, its folder and its files. `view list` names every hosted view. A line addresses another view as `<name>: <line>`.
3. Change it with lines: `param set <node> <key> <value>`, `node add`, `node set`, `connect`, `recipe drop`. Each answers one line naming what changed.
4. Change code in files. A node's C++ and shaders are in its folder (RV08), which `info <node>` names. Once you save one, the running Vulpen builds it and swaps it in. Read `log` for the build's errors, and `probe stats` for what each node costs.
5. For pictures, use the snapshot part, as AGENTS.md says.

## Rules

- Read AGENTS.md first. The principles and requirements it links decide every design, and on a conflict the lower ID wins.
- You propose, and the person decides (A00). Ask before adding a module, an include edge or an engine command.
- Never run `quit`, which ends the person's session. Never run `view remove` or `remove force` unless asked.
- A swap drops what the swapped part's nodes held: the agent part's ends an `ai` answer, the command-line part's clears the terminal, the text part's drops an editor's unsaved changes. So does `view close` with `view load`, which reloads a whole view. Ask the person before either, so they save first.
- Keep counts and sizes small on the person's GPU (RVK02).
