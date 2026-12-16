# Motion

## Contents

- The clock
- Numbers that move: track and wave
- Things that arrive
- Choreography
- Motion from data
- Less motion
- When nothing moves

## The clock

Time is the scene's, passed in by the host. Every motion is written
against it, so a frame at a given time is always the same frame and an
animation can be checked by rendering it at chosen times.

Three things repaint only when told how often: a `backdrop` or
`layer-view` (`frameUs`), a `text-effect` (`frameUs`), a `material` or a
moving ink (`repaintUs`, `inkRepaintUs`). 33000 microseconds is thirty
frames a second; a slow ground needs no more than ten.

## Numbers that move: track and wave

Any field, at any depth, may be an expression. Two leaves make numbers
move:

```json
{"expression": {"track": {"keys": [{"atUs": 0, "value": 0, "easing": "ease-out"}, {"atUs": 1200000, "value": 624}], "repeat": "once"}}}
{"expression": {"wave": {"shape": "sine", "periodUs": 6000000, "min": 30, "max": 70}}}
```

- A `track` is keyframes: use it for something that happens once. Its
  `startUs` is the scene time its keys count from, so a command sent at
  time T with `startUs: T` starts a motion now.
- A `wave` repeats: breathing, drifting, a dot riding an edge (`saw`).
- Both are numbers, so they compose (`round` for an integer field, `add`
  to offset) and can drive a gauge's value, a padding (a position), a
  plot sample, or one channel of a colour written in OKLCH.

[../../argand/examples/quiet.json](../../argand/examples/quiet.json)
fills a bar with a track.

## Things that arrive

| What arrives | With |
|---|---|
| a plot or big digits | `reveal`: `startUs`, `durationUs`, `easing`, `wipe` or `grow` |
| a line of text | `text-effect` with a `transition` by name, or an `effect` of its own |
| a window or card | a `panel-mesh` item with a window `transition` |
| a message | a `status-area` message with a `mode` (`fade`, `pop`, scrolling) |
| nodes of a graph | `from` positions and `transitionUs` |

A window transition projects a picture of the window and resamples it
as it moves, so its text is only approximately right in flight. For the
transition to end exactly on the cells of the real thing, size it so one
source cell lands on one screen cell, and when the clock passes its
duration replace the mesh with the real element. A `schedule` does the
swap ([../examples/land-a-card.json](../examples/land-a-card.json)).

[argand-effects](../../argand-effects/SKILL.md) covers choosing among
the transitions, weathers, skies and materials.

## Choreography

- **One arrival at a time.** Stagger with `startUs`: the title, then the
  number, then each chart 100 to 200 ms after the last. Things that
  arrive together are not seen arriving.
- **Different speeds.** A ground that turns over half a minute, a chart
  that updates each second, an arrival that settles in one. One speed
  everywhere looks mechanical.
- **Slow and continuous.** Values glide; nothing blinks or bounces for
  attention. An alert changes colour and stays changed.
- **A reason for each.** It arrived, it changed, or the person did
  something. Motion with no cause is noise on a working screen.
- **Stillness is a state.** A dashboard that is not live (paused,
  looking at the past) should look different at a glance: a ground that
  stops, an accent that changes.

## Motion from data

The best motion on a data screen is the data's. A dot's pace on an edge
is the traffic; a weather's density is the load; a bar eases toward its
new value over a fraction of a second, in the feed, instead of jumping.
[argand-live-data](../../argand-live-data/SKILL.md) covers the feed.

## Less motion

A host passes `ARGAND_MOTION_REDUCED` for a person who asks for less motion
(`{"op": "time", "us": T, "motion": "reduced"}` in a document). Text
and window transitions and reveals then show their end state; not every
stock effect holds still (see [argand-effects](../../argand-effects/SKILL.md)).
Check your screen that way: it must be complete and readable, and what
still moves must be something you chose.

## When nothing moves

1. Render at two times and compare (`look.py` prints the count).
2. No `frameUs` or `repaintUs` on the element.
3. A `track` whose keys ended before the time you looked, or whose
   `startUs` is in the future.
4. A `reveal` or transition whose start plus duration is before your
   first frame: it already happened. Look at time zero.
5. A `clock` field that was given a constant in place of an expression
   of time.
