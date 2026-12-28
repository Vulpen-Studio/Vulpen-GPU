# Claude in Vulpen

One plugin, two ways in:

- **`ai` in Vulpen's terminal.** Type `ai` and your words at the cli or in the ide's terminal panel. Claude Code answers there, a message at a time, on your own Claude login. It can run lines in that Vulpen as you would type them, read its log, and change the code, which the live build swaps in.
- **A live Vulpen in your own Claude Code.** Once the plugin is installed, Claude gets the tools `run` and `log` on the Vulpen that runs from the folder it works in.

## Set up

1. Install Claude Code and sign in: `claude auth login` in a shell, or `/login` in a session. `claude auth status` names the account. The VS Code extension's sign-in works too: when no `claude` is on the PATH, the bridge finds the extension's own. That copy goes with VS Code, so to work without VS Code, install Claude Code on its own; `python3 src/tools/claude/agent.py where` names the one `ai` runs.
2. Have Python 3.10 or newer on the PATH as `python3`.

That is all `ai` needs. The bridge leaves `ANTHROPIC_API_KEY` and `ANTHROPIC_AUTH_TOKEN` out of Claude Code's environment. So `ai` always runs on the login `claude auth status` names, never on an API key's account.

## When Vulpen cannot start

`ai` needs a Vulpen that runs. When `./run.sh` is started at a terminal and the engine fails to build, or Vulpen ends by a fault, it says what failed and asks whether Claude Code should mend it there. Answer `y`, and Claude Code starts in that terminal, told what failed and where the run's log is. Once you end it, `run.sh` builds and runs Vulpen again. Run `claude` once at a terminal beforehand: its first start asks for a theme. A script or a test that runs `run.sh` gets Vulpen's own exit, as before.

## Use

| Line | What it does |
|---|---|
| `ai <words>` | asks Claude; the first starts a conversation, and each one after goes on with it, in the view it is typed in |
| `ai` | says what Claude does now in each conversation it works in, every way to use it, its settings, and the conversations held |
| `ai #<n> [<words>]` | asks in conversation n, or starts it where none is held; alone, goes back to it and shows the card, as `ai` alone does, with the `claude --resume <session>` line that goes on in it in a shell outside Vulpen |
| `ai new` | starts a new conversation, which the next `ai` asks in; one that still answers goes on beside it |
| `ai remove <n>...` | removes conversations and their logs, as `ai remove #3 5`, or each held in a range, as `ai remove 1-20` |
| `ai stop` | ends the answer that runs, as `ai #<n> stop` ends n's; the conversation keeps what it said so far |
| `ai diff` | opens what the conversation's newest turn that changed files changed, as a diff, as `ai #<n> diff` opens n's; the step after each such turn names the ref whose `git log` holds them all |
| `ai revert` | takes back the changes of the conversation's newest turn not taken back yet, as `ai #<n> revert` does n's: the files its own edits and Bash lines wrote, not one you saved meanwhile in Vulpen's editor, each merged three ways, so what changed beside its lines since stays; refused, naming the files, where lines changed since where it changed them, or naming the turn, where it would change lines a turn that runs changed |
| `ai jobs` | lists the jobs Claude started, which run apart from its turns; `ai jobs <n>` opens a job's log, `ai jobs stop <n>` stops it |
| `ai yes`, `ai no <words>` | answers what Claude asks before it acts, shown whole above, as `ai #<n> yes` answers n; the words after `no` tell it what to do instead |
| `ai usage` | the plan's use: the five-hour session's and the week's; after each answer, a conversation's tab in a terminal in a window also shows both at the right of its line, the session's under the time it has left, as `2h [===-------] 28%, week [======----] 61%` |
| `ai context` | how full the conversation's context is, and with what |
| `ai compact [<words>]` | compacts the conversation into a summary; the words say what to keep |
| `ai model <name>`, `ai effort <level>` | keeps it as the conversation's own for every turn after, as a turn of Claude Code forgets either as it ends; `default` gives it the agent node's param again. A model left to Claude Code reads `default=<model>`, the model it takes now, in `ai`'s answer and in the tab |
| `ai /<command>` | any other of Claude Code's own commands, as typed; `ai /usage` and the rest work too |

Tab completes these after `ai`, and after `ai #<n>` too, and `help ai` lists them. Each question takes along what you point at: the nodes the graph has selected, as `selected` answers, and the file, caret and selected rows of the editor in focus, as `caret` answers, so "this" in a question means what you selected. In a window, an error or a warning in the terminal shows `ai fix` at its right while the pointer is over it: a press begins `ai fix: <the problem>` in the field, which asks once you send it, as it is or with words added.

Conversations answer at once, a turn each: `ai #2 <words>` asks in #2 while #1 still answers, and each asks its own questions. They edit side by side, and the lines a turn changed are its own until it ends. An edit of #2 that would change lines #1's running turn changed waits for that turn to end, the step `· waits for #1, which changed lines 12-30 of src/x.cpp` saying so, and after five minutes is refused, naming them; an edit of other lines, in the same file too, goes at once. A Bash line runs freely, but where it changed lines another running turn owns, as a stale write of a whole file does, those lines are put back, its other changes kept, and a step and Claude are told. Your own edits are never held up. A file you save in Vulpen's editor while a turn's Bash line runs stays yours, and `ai revert` leaves it, though the line wrote it too; one another program writes meanwhile, as an editor outside Vulpen, counts as the line's, as nothing tells it from the line's own. So no turn writes over another's lines, and the changes `ai diff` and `ai revert` take are the turn's own. Where a turn's lines touch lines another changed at or beside them, git cannot take the two apart: both stay, a step before the turn's last line names the files, and `ai revert` leaves those lines as they are. A turn never changes what its conversation runs through: Claude Code refuses its edits of the agent, command-line and text parts, whose swap would cut the conversation, and of any `.vulpen/` folder under where Vulpen started, which holds the run's own state, and refuses a Bash line naming one. Claude reads them and leaves such a change to you, saying what to change. Its `run` tool refuses a `git` line, which the terminal would run past your permissions: Claude runs git through Claude Code's Bash, where they decide, and hands you a git line to type only where you asked to run it yourself. A bare `ai stop`, `ai yes` or `ai no` acts in the conversation the view goes on in, or in the only one that answers or asks; where several do, it is refused, naming them. Each view goes on in a conversation of its own: `ai <words>` typed in a project goes on in that project's, and the lines of a turn run in the view it was asked in, though another shows meanwhile.

Each conversation keeps a log of what the terminal showed of it, its last 500 rows, in `.vulpen/agent/` beside the agent part. `ai #<n>` shows it again where none of it showed in this run, and `quit restart` goes on in the conversation each view went on in and shows its log; a run started anew starts with none. A conversation and its log go 30 days after it was last asked in, as Claude Code keeps its own transcripts by default. One run of a folder holds its conversations: `ai` in a second run started there is refused, naming when the first started, until that run ends. As a run ends, restarts or swaps the agent part's module, each turn still answering stops, as `ai stop` stops one.

Claude's text prints as the `{out}` lines of `cli.agent`, each after its conversation's mark, as `#3`, which a terminal in a window shows as part of who speaks, `cli.agent #3`. In the ide, each conversation has a tab, `ai #3`, in the terminal of the desk it goes on in, beside the terminal's own: its rows show there alone, and its line is begun `ai #3`. A press on the tab sends `ai #3`; its close mark closes the tab, not the conversation. A press on the terminal's own tab sends `panel focus terminal`, which shows that tab again. A conversation stays with the project it is about: `ai #3` from another project's desk is refused, naming the `view switch` that goes there, as a file another desk holds is. Its lines run in that project, or in no project, as `ide: …` does: one naming another project is refused, as the terminal of a project's desk refuses one, and a line that moves where lines go leaves the conversation where it began. One begun in the start view's terminal runs its lines where lines go, as that terminal does. A desk keeps its tabs, as its other panels, in its `desk.log`. Claude Code starts each turn in the top of the git repository of the folder your prompt shows, so that repository's `AGENTS.md` and Claude Code's notes for it apply, as in a session started there, and its Bash lines count from there; outside a repository, it starts where Vulpen started. A turn that changed files in a git repository names them in a step before its last line, with the lines that show and take back its changes: Vulpen keeps the working tree as it was before and after each turn, through an index of its own, so your stage stays as it is. Each such turn is also kept as two commits on a ref of its conversation's own, `refs/vulpen/ai/<key>/<n>`, the step naming it: the tree as the turn found it, then its own changes on it, under the name `Vulpen ai #<n>`, so `git log -p` on the ref reads the conversation's history, which lasts across restarts. No branch, index or stage of yours sees it, and a push leaves it out. `ai revert` adds its taking back there too, and a conversation's ref goes with it. Each turn ends with how full its context is, as `#3 · done at 15:39:51 in 5 s, context [=---------] 5% 47.7k of 1m`. Each line it runs shows as `> <line>`, with its answer below. Each other step, as a command it runs or a search, shows as one row after a dot, with the first four rows of what it printed under it, joined to the dot by a bar, and how many more there were; an edit shows what it printed only when it failed. Such a line is a step `undo` takes back. The session log keeps its edits but never `ai` itself, so a replay rebuilds what Claude did without asking it again.

The part's `mode` param is Claude Code's permission mode, which decides what Claude does without asking. It is `auto` by default: Claude Code's auto mode decides, as in an interactive session. `: param set cli.agent mode manual` makes Claude ask before every edit and command, the lines it runs in Vulpen included; `acceptEdits` lets edits through and asks before commands; `plan` only plans. Under `plan`, Claude hands its plan over as a question, the plan shown whole: `ai yes` starts on it in the same turn, asking before each edit as `manual` does, and `ai no <words>` says what to change. The next turn plans again.

A folder's own files can make Claude Code run a program or allow a tool with nobody asked: the hooks, the environment and the helper commands in its `.claude/settings.json` and `.claude/settings.local.json`, and the hooks and allowed tools in the head of a skill or a command in it. Started as Vulpen starts it, Claude Code shows no trust dialog and takes them as they are. So before Claude Code starts in a folder that holds any, `ai` asks you once, showing all of it but the rules that only deny or ask: `ai /yes` starts it and is kept, so the next turn there asks nothing, and `ai /no` starts nothing. Once what you read has changed, it asks again. `ai /remote` asks the same. Your own `~/.claude` is yours and never asked about. Read what is shown before you say yes in a repository you did not write.

A command longer than a turn should wait, as `check.py full`, runs as a job: Claude starts it with the tool `job`, which asks you first as a command does, showing the command and what it asks once it ends. It runs apart from the turn and from Vulpen, its output in a log in `.vulpen/agent/jobs/`. Once it ends, its conversation shows how it ended, and is asked what Claude gave the job to ask, as if you typed it, unless you stopped it. At most four run at once, each for at most four hours, and a job's files go a month after it ended.

The part's `tools` param says which of Claude Code's own tools a turn has. `lean`, the default, gives those that read and change files, whose descriptions cost each request least. `full` gives Claude Code's own set, with its helpers, task list and web search: `: param set cli.agent tools full`.

## A live Vulpen in your own Claude Code

In a Claude Code session in this repository:

```
/plugin marketplace add ./src/tools/claude
/plugin install vulpen@vulpen
```

Or, for one session only: `claude --plugin-dir src/tools/claude`. Then run Vulpen from the same folder (`./run.sh`) and ask Claude to look at it or change it; the plugin's `vulpen-live` skill tells Claude how. The tools find the run by the folder it started in. When several run there, they pick the newest.

## How it works

[`agent.py`](agent.py) is both halves, with no package to install. The [`agent`](../../runtime/recipes/vulpen/library/parts/agent) part answers `ai` by starting `agent.py ask` apart, as `view export` starts its build, so no frame waits on Claude. That runs `claude -p` with this plugin, the conversation to resume and the part's mode, and Claude Code's permission questions go to the tool `ask`. `agent.py serve` is the MCP server behind `run`, `log` and `ask`.

The two halves pass files through a mailbox, `.vulpen/agent/<run>/` beside the agent part's manifest, in your own tree, which no other user can write to. The part looks into it every tenth of a second and answers into it. It uses only the process and file ports every part has, so the engine gained nothing for it (V05).

Tested on Linux. On Windows, the bridge has run turns, with less testing than on Linux.
