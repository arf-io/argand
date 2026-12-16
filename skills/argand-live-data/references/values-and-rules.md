# Values and rules

The scene has a small store of named values and rules over them
([docs/SCENE.md](../../../docs/SCENE.md), "Values, rules and the clock").
`build-scene/scene_json any.json --help-doc help.json` lists the fields of
`define`, `set`, `bind`, `trigger`, `schedule` and `batch`.

## The parts

```json
{"op": "define", "path": "/queue/depth", "type": "number", "value": 20,
 "binding": {"element": "bar", "field": "value"}},
{"op": "trigger", "id": 1, "source": "/queue/depth", "comparison": "above", "threshold": 80, "hysteresis": 5,
 "target": "/queue/high", "value": 1,
 "commands": [{"op": "label", "id": "state", "text": "over 80: draining", "foreground": "#e58492"}]},
{"op": "schedule", "id": 1, "atUs": 2000000, "command": {"op": "set", "path": "/queue/depth", "value": 91}}
```

- **A value** is a number, a boolean, a string or a small piece of JSON
  under a path. `set` writes it.
- **A binding** ties a value to one field of one element: each write
  sets the field, and a write the field refuses fails the transaction.
- **A trigger** is a rule. In its scalar form it compares a number with
  a threshold, with `hysteresis` so a value hovering at the line does not
  fire it over and over, `debounceMs` so it must hold for a while and
  `cooldownMs` so it cannot fire again at once. It writes a number to a
  `target`, runs `commands`, or both. `when` and `whenExpression` take a
  condition over several values in place of the scalar form.
- **A schedule** runs one command at a scene time.
- **An expression** in any element field reads values, time and other
  elements (`{"expression": ...}`), and is resolved again whenever the
  scene settles.

[../examples/threshold.json](../examples/threshold.json) runs all of
them: render it at 500, 1500 and 2500 ms and the gauge reads 20, then
55, then 91 with the label changed.

## Things to know

- A trigger's `value` is a number. To write another kind, give an
  `expression`.
- A trigger on an `event` (a control's `/element/<id>/activated`, a host
  event sent with `emit-intent`) still needs a source that is true:
  define a value such as `/on` as 1 and compare it with a threshold of
  0.
- Rules are evaluated against the values as they were before the tick,
  so one rule's write is seen by the others on the next tick, not the
  same one. There are no cascades inside a tick.
- `set` runs a tick at once. `batch` runs several commands and one tick
  at the end: use it when a feed writes many values that rules read
  together.
- The stock limits are 32 rules and 64 values (`ArgandSceneOptions.triggers`
  and `.values` raise them). A pack's rules count against the same
  limits.
- Values, rules and schedules are in a snapshot. Packs, ops and
  callbacks are vocabulary, not state: register them before restoring.

## What belongs here and what does not

Good uses: a threshold that changes a colour and stays changed until the
value falls well below it; a card that removes itself after ten seconds
(`schedule`); a detail pane that follows a list's selection; a counter of
how many times something fired.

Poor uses: a table of two hundred rows as values; anything that must
call the operating system; long text. The value layer is for the state
of the screen, and it is deliberately small.
