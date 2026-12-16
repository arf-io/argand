# History, rewind and replay

## Contents

- Keep readings
- One cursor
- Holding and stepping
- Snapshots of a scene
- Recording and replay
- Showing that the screen is in the past

## Keep readings

The past of a live screen is its readings. A frame is a function of the
commands sent and the time, so with the readings kept, any frame can be
drawn again; frames themselves need not be stored.

Keep a ring for each series at the resolution you show it, and decide
how far back matters. A second's resolution for an hour is 3600 numbers
a series. Older history can be thinned (keep the minimum, mean and
maximum of each minute) because a chart that covers a day cannot show a
second anyway. Events (something started, something failed) are kept as
they are, with their times: they are what a person looks for.

## One cursor

Give the application one position in its history and draw every panel
from it. Live is the cursor following the newest reading. Every other
mode is the cursor somewhere else:

- **held**: the cursor stops while readings keep arriving behind it;
- **inspecting**: the cursor is moved back by the arrow keys or the
  wheel;
- **playing**: the cursor advances through the past at some speed.

A panel that reads "the latest value" directly cannot be rewound. A
panel that reads "the value at the cursor" can, with no more work. Make
that choice once, in the feed, before the second panel is written.

Tidewatch is the small version: space holds its charts while it goes on
reading, the arrows and the wheel move a mark back through the readings,
and the numbers show what was read at the mark (`frozen` and `cursor` in
its `feed.c`).

## Holding and stepping

Readings do not stop when the screen is held. Keep recording, show that
the screen is behind (how far, in words a person reads at a glance), and
make one key return to live.

Stepping by one reading is less useful than stepping to the next event.
Offer both: a small step, and "previous thing that happened".

## Snapshots of a scene

`argand_scene_snapshot` writes the scene as JSON: values, rules with their
state, schedules, events, elements in creation order, the live state
input made (editor text, selection, focus) and resources. Expressions
are kept, so a restored scene keeps moving.

`argand_scene_restore` reads one. It treats the snapshot as hostile JSON,
builds it in a fresh tree, and replaces the old tree only on success.
**Restoring is how scene time goes backward.** Advancing to an earlier
time is refused:

```
advance failed: $: Time must be monotonic; restore a snapshot to seek backward
```

A snapshot restored and then advanced draws the frames a straight run
would have:

```sh
build-scene/scene_json skills/argand-live-data/examples/threshold.json --time 1500 --snapshot snap.json
echo '{"size": [60, 9], "steps": []}' > resume.json
build-scene/scene_json resume.json --restore snap.json --time 2500 --dump restored.cells
build-scene/scene_json skills/argand-live-data/examples/threshold.json --time 2500 --dump straight.cells
cmp restored.cells straight.cells        # identical
```

The scheduled write at 2 s and the rule it trips are in the snapshot,
so the restored run fires them.

Use snapshots for what the scene itself holds: a screen a person
arranged, a simulation's state, a point to return to. For the history of
your data, the cursor over your own readings is simpler and smaller than
a snapshot per moment.

## Recording and replay

Record what the feed was given: each reading and event with the scene
time it arrived. To replay, run the same feed over the record with the
same times. Because the scene's time is passed in and library math is
the SDK's own, the frames are the same on another day and another
machine.

That gives three things for the price of one: a person can save an
incident and look at it later; a bug report can carry the record that
shows it; and a test is a record plus the dumps it should produce.

Keep the format boring: a header that says what machine and what
version wrote it, then records in time order, appended as they happen
so a crash loses at most the last one. Version the header; a recording
outlives the program that wrote it.

## Showing that the screen is in the past

A person must never mistake an old number for a current one.

- Say how far back, at the top, in the place "live" was.
- Change one accent role for the whole screen and stop anything that
  moves on its own (the ground, a spinner).
- Draw what has not happened yet, from the cursor's point of view, in a
  dimmer weight: the part of a chart to the right of the playhead.
- Keep the way back to live one key, and say which.
