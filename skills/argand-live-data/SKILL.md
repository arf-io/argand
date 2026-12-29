---
name: argand-live-data
description: Building an Argand application that shows data as it changes - the feed that turns readings into scene commands, values and rules inside the scene, keeping history so a screen can be held, rewound and replayed, and testing a live screen without a terminal. Use it for dashboards, monitors, log and event views, players, and anything that redraws from a stream of readings.
---

# Screens that show changing data

A live screen is a document that is built once and then told what
changed. This skill is about the part that tells it: where readings come
from, how they become commands, how the past is kept, and how to prove it
works. Load [argand](../argand/SKILL.md) first, and
[argand-screens](../argand-screens/SKILL.md) for the screen itself.

## The shape of a live application

```
readings  ->  feed  ->  scene  ->  frame  ->  host
(a clock of    (what       (advance to    (cells)    (terminal,
 their own)     changed)    now, render)              window, page)
```

Every frame, in this order: the feed runs with the scene's time and
sends commands; the scene advances to that time; the frame is rendered.
`apps/exhibits/README.md` describes this for an exhibit, and
`apps/exhibits/tidewatch/feed.c` is a complete one that reads a real
machine. Read it before writing your own.

Four things to hold on to:

1. **Send what changed.** A command for an existing `id` merges into the
   element. A feed sends a label's new text, a plot's new points, a
   gauge's new value, and nothing else. One array of commands is one
   transaction: all of it applies or none of it does.
2. **Readings have their own pace.** Read as often as the data means
   something (Tidewatch reads the machine twice a second) and draw as
   often as motion needs. The feed runs every frame and mostly finds
   nothing new.
3. **Ease in the feed.** A number that jumps from 31 to 78 is harder to
   read than one that glides there in a third of a second. Keep the value
   shown apart from the value read and move one toward the other each
   frame. Do the same for a chart's scale.
4. **Time is the scene's.** The feed is given `now`; it does not read a
   clock to animate. Then a recording replays exactly.

[references/feeds.md](references/feeds.md) goes through each.

## Where logic lives

| Put it in | When |
|---|---|
| the scene (`define`, `bind`, `trigger`, `schedule`, expressions) | it is about the screen: a bar follows a number, a label changes past a threshold, a card leaves after ten seconds. It then works the same in every binding and is carried by a snapshot |
| the feed | it turns readings into what the screen shows: units, rounding, easing, which rows are in the table |
| the host | it touches the world: files, processes, the network, anything that needs permission |

[examples/threshold.json](examples/threshold.json) is the first row: a
value bound to a gauge, a rule with hysteresis that fires when it passes
80, and two scheduled writes standing in for a feed.
[references/values-and-rules.md](references/values-and-rules.md) covers
the value layer and its limits.

## The past

People want to stop a live screen, look at a moment ago, and go back
further. Decide early how, because it shapes the feed.

- **Keep readings, not frames.** A ring of readings is small, and any
  frame can be drawn again from it. Tidewatch keeps its series and lets
  the arrow keys move a mark back through them while new readings keep
  arriving.
- **One cursor drives every panel.** "Now" is a position in the history.
  Live means the cursor follows the newest reading. Held or rewound means
  it does not, and every panel draws from the cursor, not from the latest
  reading.
- **A scene can be snapshotted and restored**, and that is how scene time
  goes backward: advancing to an earlier time is refused. A snapshot
  restored and advanced gives the same frames as a run that never
  stopped.
- **Record what you were told, with its time.** Replaying the same
  readings at the same scene times draws the same frames.

[references/history-and-replay.md](references/history-and-replay.md) has
the detail and the commands that show each of these.

## Proving it

A live screen is tested without a terminal: feed it known readings at
known times, dump frames, compare them. The dump is text, so `cmp`
answers "did anything change". [references/testing.md](references/testing.md)
covers fixtures, scripted input, comparing a feed across languages, and
what to assert.

## Traps

- A reading taken inside the frame loop stalls the screen when the
  reading stalls. Take readings elsewhere and let the feed pick up the
  latest.
- `autoY` on a history rescales on every spike. Fix the domain and ease
  it when it must change.
- Rows that reorder every second cannot be clicked or read. Hold the
  order while the selection or the pointer is on them.
- A scene made with stock options holds 32 rules and 64 values; raise
  `ArgandSceneOptions.triggers` and `.values` for a screen with many.
- A value is at most 4095 bytes of JSON and a `text` command 512 bytes.
  Tables go to elements, not into values.
- Text that arrives in pieces, such as a model's answer, goes to a `markdown`
  element: send all of the text so far with `open` set, and without it when the
  last piece is there. Only what is new is read. Do not cut it into lines
  or strip its marks yourself.
- Made-up data must say that it is made up, on the screen.
- A feed that formats text every frame for a value that did not change
  is wasted work that also defeats "send what changed". Compare, then
  send.

## References

- [feeds.md](references/feeds.md): the feed loop, pacing, easing,
  batching, and what to show when a reading is missing.
- [values-and-rules.md](references/values-and-rules.md): values,
  bindings, triggers, schedules, expressions, limits.
- [history-and-replay.md](references/history-and-replay.md): history
  rings, the cursor, snapshots, recording and replay.
- [testing.md](references/testing.md): headless runs, fixtures, golden
  frames, scripted input, cross-language checks.
