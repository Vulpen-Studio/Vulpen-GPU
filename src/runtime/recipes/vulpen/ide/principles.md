# ide: principles and requirements

<!-- "If ye love me, keep my commandments." John 14:15 -->

The ide's own rules. The ide runs on the cli, so the [cli's](../cli/principles.md) rank above them, and the [principles](../../../../../docs/architecture/principles.md) and [requirements](../../../../../docs/architecture/requirements.md) above both; the higher wins any conflict, as the top of the principles says.

## Principles

- **IDE00 The person decides what is shown.** Nothing closes, hides, moves or resizes what the person did not touch. A tab whose content ended, as a conversation removed or a file gone, stays and says what ended, until its x or a typed line closes it. `view remove` is such a line for the files of the project it takes away: their tabs close with it, but one with unsaved changes stays and says its file is gone. Only the divider a person drags moves.
- **IDE01 Alike things act alike.** Tabs of one kind are equal: an x removes its tab while another of its kind stays, and the last one hides its panel. A terminal and a conversation, as `ai #3`, belong to the desk they began in, and no tab goes to another desk, unless the person types `ai #3 /here` there. Every panel sizes as every other, none fixed and none flexing.
- **IDE02 Nothing gets stuck.** A state that waits for a closing event, as a release after a press, a drop after a grab or an answer, ends by itself when the event never comes: the pointer leaves the window, the focus goes, the part is swapped or gone, the desk switches.
- **IDE03 Work comes back.** A fresh start brings back the projects that were open, the desk shown, and each project's desk: its panels, the files its editors hold, where its graphs are, and its pins. A run with no window keeps and reads none of it, as a script's run starts from its own lines.
- **IDE04 One look.** Every colour is a role of the palette's `theme.ini`, and text keeps a contrast of at least 4.5:1 on its ground, measured on the picture.

## Requirements

Each names the check that holds it. None yet: a principle above becomes a requirement once a check holds it.
