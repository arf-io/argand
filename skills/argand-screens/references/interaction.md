# Interaction

## What the scene does for you

Stock controls (`button`, `item`, `checkbox`, `choice`, `editor`,
`prompt`, `scrollbar`, `window`, `notification`) take keys and the
pointer themselves and raise events. The scene names each event
`/element/<id>/<what>` (`activated`, `checkbox-changed`,
`selection-changed` and the others a control raises) and delivers it to
your rules. The application's part is what the events mean.

A control needs colours to be seen. `style` has `normal`, `focused` and
`engaged`, each a foreground and a background; give all three so focus
and a press are visible:

```json
"style": {"normal": {"foreground": "#a7cbd2"},
          "focused": {"foreground": "#e6f6f5", "background": "#0f232e"},
          "engaged": {"foreground": "#061118", "background": "#59b8b0"}}
```

## Rules on events

A `trigger` can wait for an event. It still needs a condition that is
true, so define a value for it to read:

```json
{"op": "define", "path": "/on", "value": 1},
{"op": "trigger", "id": 1, "source": "/on", "threshold": 0, "event": "/element/start/activated",
 "commands": [{"op": "label", "id": "state", "text": "running", "foreground": "#86d6ae"}]}
```

The rule's `commands` run in the same transaction. That is enough for
what stays inside the screen: a button that changes a label, a checkbox
that shows a panel, a list whose choice fills a detail pane. Anything
that touches the world (kill a process, save a file) belongs to the
host: it reads the same event and acts. A component pack's `rules` are
this, written once and placed many times.

`style-rule` changes fields while a state holds (`focused`, `hovered`,
`pressed`, `selected`, `checked`) or while a condition on values holds,
by selector and priority: a row that brightens under the pointer, a
panel whose frame turns to `warn` while a value is high.

## Focus

`{"op": "focus", "id": ...}` moves focus at the next render. A person
must always be able to see where focus is: use the `focused` colours,
and keep one visible focus on the screen. Whether Tab moves focus is the
host's dispatch policy, not the document's. Say on the screen what the
keys do, in a dim row at the bottom, and make that row true.

## Input as commands

`key`, `text`, `paste`, `pointer`, `wheel` and `time` are commands, so a
document can press its own buttons. In the runner, a step
`{"render": true}` publishes a frame where it stands; focus and pointer
positions are resolved against the last frame, so render before the
input that depends on them:

```json
{"op": "focus", "id": "start"},
{"render": true},
{"op": "key", "key": "enter"},
{"op": "time", "us": 200000}
```

[../examples/press-a-button.json](../examples/press-a-button.json) is
that whole test: after it runs, the label reads "running". The runner
also takes `{"click": [column, row]}`, which renders and then presses
and releases there (its other step forms are listed at the top of
`examples/scene-json/main.c`). An application is tested the same way
with `--script` ([../../argand/references/looking.md](../../argand/references/looking.md)).

## Things to get right

- **Every action has a key and says so.** The pointer is a convenience
  in a terminal, not the only way.
- **Destructive actions ask once**, in a `modal-layer` over the screen,
  with the safe choice focused.
- **Typing goes to one place.** While a `prompt` or an `editor` has
  focus, single-letter commands are text. Decide which keys still act
  (Escape, the arrows) and take them in the host before the scene does.
- **Nothing jumps under the pointer.** If rows reorder every second,
  hold the order while the pointer or the selection is on the list.
- **Small screens keep the actions.** A size class drops decoration
  before it drops a control.
