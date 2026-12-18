# cli: principles and requirements

<!-- "This is the stone which was set at nought of you builders, which is become the head
of the corner." Acts 4:11 -->

The cli's own rules. The [principles](../../../../../docs/architecture/principles.md) and [requirements](../../../../../docs/architecture/requirements.md) rank above them and win any conflict; the top of the principles says how a page like this ranks. The ide is built on the cli, so the ide's page ranks below this one.

## Principles

- **CLI00 The ground the ide stands on.** `--cli` runs the cli alone, and `--ide` starts the cli and hosts the ide beside it, so the ide runs on the cli and never the other way. The cli is whole without a window: its terminal reaches every command of the engine and of its own parts (files, projects, library, declare, open, diff, search, ai). The ide adds what a window shows and the commands of its panels, and never a command a person without a window would need.
- **CLI01 The terminal is the person's.** The cli leaves the terminal it runs at as it found it, however the run ends, so the shell it came from takes lines again.

## Requirements

Each names the check that holds it.

- **RCLI00** The cli's view runs alone, with no ide and no window, and control+d on an empty line ends it with exit 0. Check: [keys.py](../../../../tools/tests/keys.py).
- **RCLI01** At that end the terminal's modes are back as they were: it echoes and takes whole lines. Check: [keys.py](../../../../tools/tests/keys.py).
