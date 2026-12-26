# The ide, as lines

What each control of Vulpen's ide sends, so an ask to use it is one line. Every button sends the line its label names (V06), and a line typed at the cli's prompt reaches the ide by `ide:` before it. `help <word>` lists the rest of a group, as `help panel`.

`<desk>` is the desk shown, named for the view the person works in: the start view's for its folder, as `cli`, and a project's for its name, as `wave`. The <vulpen> block's view names it.

- Panels, the buttons along the top: `ide: panel show ide.desks.<desk>.graph-panel`, `ide: panel hide ide.desks.<desk>.graph-panel`, `ide: panel maximize ide.desks.<desk>.graph-panel`; the panels are `ide.desks.<desk>.tree-panel`, `ide.desks.<desk>.editor-panel`, `ide.desks.<desk>.graph-panel`, `ide.desks.<desk>.output-panel` and `ide.desks.<desk>.terminal-panel`.
- Modes, edit and perform: `ide: mode edit`, `ide: mode perform`, `ide: mode toggle`. The gpu button: `ide: gpu toggle`, which the next launch takes.
- Text size: `ide: zoom in`, `ide: zoom out`, `ide: zoom reset`.
- The graph's layers, the buttons along its bottom (flow, structure, code, build, docs, engine): `ide: param set ide.desks.<desk>.graph.graph relations structure,code,build,docs,engine` shows those named, joined by commas; `ide: param unset ide.desks.<desk>.graph.graph relations` shows every layer again, and `relations none` none.
- The graph's heat, gpu and cpu: `ide: param set ide.desks.<desk>.graph.graph heat gpu`, or `heat cpu`; `ide: param unset ide.desks.<desk>.graph.graph heat` shows none.
- The graph's heat from a table, a file of rows, a path and its numbers with tabs between: `ide: param set ide.desks.<desk>.graph.graph table <file>`, by its path from the top of the repository shown, then `heat <column>`, by its name in the table's first row or by its number, fills each box by what the rows of its files sum to; `table_root <folder>` names the folder under that top the rows' paths count from, as `src`.
- The graph's curves, manhattan: `ide: param set ide.desks.<desk>.graph.graph manhattan no` draws them straight, `ide: param unset ide.desks.<desk>.graph.graph manhattan` in their lanes again; `ide: arrange` lays the boxes out anew.
- The graph's extras: `ide: param set ide.desks.<desk>.graph.graph extras no` hides the boxes of what lies outside the level, and the files and folders named from a dot; `ide: param unset ide.desks.<desk>.graph.graph extras` shows them again.
- A few boxes only: `ide: param set ide.desks.<desk>.graph.graph only src/runtime/Text.h,src/runtime/View.h` shows the boxes named alone, each by its path from the top of the repository shown, or by its name, and what they use and what uses them as rows of what lies outside; `ide: param unset ide.desks.<desk>.graph.graph only`, or the only button, shows every box again.
- Where the graph is: `ide: cd <folder>` shows a folder, or a node's inside; `ide: cd ..` goes up. `ide: select <node>` selects a box, `ide: select find <words>` the next whose name holds them.
- Where the terminal is: its own folder, which its prompt shows and its lines count from. `cd <folder>` the person types there and sends moves it alone, and `cd /` there goes back to the view's folder; a `cd` sent any other way, as yours, moves the graph.
- A terminal more: `ide: cli new` adds one at the right of the terminal in focus, its rows and its line its own, and gives it the keys; its tab's x lets it go. `ai /new` starts a conversation in a tab of the terminal instead.
- The file tree, the Tree panel: a press selects a row and gives the tree the keys; on a folder it sends `ide: param set ide.desks.<desk>.tree.folders open src,src/runtime`, every folder open from the top, joined by commas; `ide: param unset ide.desks.<desk>.tree.folders open` shuts them all. A double click on a file sends `open <file>`, by its whole path, so the editor holding it shows it, or a picture's preview. Then up and down move the selection, right and left open and shut a folder, enter opens, delete sends `remove`, escape lets go. `ide: tree show <path>` selects a row from a line.
- The editor: `ide: open <file>`, `ide: close`, `ide: write`, `ide: find <words>`.
- Views and projects: `view list`, `view switch <view>`, `view load <project>`, `view save`.
- `undo` and `redo` take a line back and make it again.
