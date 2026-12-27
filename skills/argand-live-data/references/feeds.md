# The feed

## Contents

- What a feed is
- Pacing: readings and frames
- Sending what changed
- Easing shown values
- Scales that hold still
- When a reading is missing
- Keeping the reading off the frame

## What a feed is

A feed is the function that runs before each frame with the scene's
time and sends commands. In the Gallery it is one C function in an
`ExhibitSpec` (`feed(exhibit, now)`, with `open`, `close` and an optional
`input`); `apps/players/` has the same idea in Rust, Go and Python as a
small interface with `feed(scene, now_us)`. Your application's feed can
have any shape. What matters is the order each frame: feed, advance,
render.

`open` is where a feed registers callbacks and allocates its state,
before the document loads. `input` sees events before the scene does and
returns true to keep one: that is how a screen binds keys of its own
(the arrows that move through history) while a control has focus. It
runs between frames, so it records what was asked and lets the feed send
the commands with the scene's time.

## Pacing: readings and frames

Two clocks. The reading clock is set by the data: a processor load means
something twice a second, a disk's free space every few seconds, a log
line whenever it arrives. The frame clock is set by motion: thirty a
second when something is gliding, far fewer when nothing is.

The feed runs on the frame clock and asks "is there a new reading?".
Usually there is not, and it sends at most the eased values. Throttle
with the time you were given (`exhibit->last_feed` in the Gallery's
kit); ten sends a second is plenty for a chart.

## Sending what changed

```json
[{"op": "label", "id": "mem-text", "text": "19.7 / 32.0 GiB · 62%"},
 {"op": "progress", "id": "mem-bar", "value": 620},
 {"op": "plot", "id": "cpu-chart", "data": [{"x": 0, "y": 31.2}, {"x": 1, "y": 33.9}]}]
```

- Only the fields that changed. The rest of each element stays as the
  document wrote it.
- One array is one transaction. If one command in it is refused, none
  apply, and the error names the command. Build the whole tick's batch
  and send it once.
- Compare before formatting. If the reading is the same as the last one
  sent, send nothing for it.
- A plot's `data` is replaced whole. Keep the window of points you show
  and send that; `dataLimit` and `sampleStride` thin a long series.
- A refused command in a running application is easy to miss. The
  Gallery's kit prints them with `ARGAND_KIT_TRACE=1`; give your host the same
  switch.

## Easing shown values

Keep two numbers for anything a person reads: what was read and what is
shown. Each frame move the shown one toward the read one:

```c
shown += (target - shown) * (1.0 - exp(-seconds / tau));   /* application code; use argand_exp in library code */
```

with `tau` a few tenths of a second. Tidewatch does this for its big
number, its bars and its gauges (`approach` in its `feed.c`). The value
glides, a spike is seen rising, and the sent value changes a little each
frame until it settles, after which nothing is sent.

A chart can slide the same way: between readings, shift the points by
the fraction of a reading interval that has passed, so the line moves
steadily instead of stepping.

## Scales that hold still

A percentage has a domain of 0 to 100 and keeps it. A rate has no
natural top. Do not use `autoY` for it: one spike squashes everything
else and the whole line jumps. Keep a scale in the feed, raise it at
once when a reading exceeds it, lower it slowly when readings have been
small for a while, and send the plot's `domain` with its data. Two
charts that are compared (received and sent) share one scale.

## When a reading is missing

Every reading can fail: a file is absent, a permission is not granted, a
sensor does not exist on this machine. Decide for each what the screen
shows:

- a faint placeholder in the place of the value (`" --"` in digits, an
  em dash in a label), so the layout does not move;
- one line in `dim` saying why, if the reason is something the person
  can act on;
- never an old value shown as if it were current, and never a made-up
  value without the screen saying so. Tidewatch on a web page has no
  machine to read; it shows invented readings and says so on the screen.

## Keeping the reading off the frame

This is advice about your application, not something the SDK enforces.
A reading that blocks (a slow file, a subprocess, a network call) taken
inside the frame loop freezes the screen for as long as it takes. Take
readings on their own thread or timer, publish the latest result, and
let the feed read whatever is latest when it runs. The scene is touched
from one thread only: the one that advances and renders.
