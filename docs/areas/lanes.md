# Lanes over time

Who did what, and when. Every lane is a line, every mark on it began at some
time and was over at another, and all of them share one axis. Good for the
jobs of a build, the trains of a day, or whatever an owl does at night.

## In a scene

```json
{"op":"lane-view","id":"night","time":true,"detail":true,
 "lanes":[{"name":"Baker","ink":"#ffb86c"},{"name":"Owl","ink":"#8ab4f8"}],
 "marks":[{"id":"dough","lane":"Baker","start":0,"end":2100,"label":"dough","action":"show"},
          {"id":"bell","lane":"Baker","start":6300,"label":"bell"},
          {"id":"watch","lane":"Owl","start":1800,"open":true,"label":"keeping watch"}]}
```

- A mark from `start` to `end` is a bar. Without an `end` it is a moment, drawn
  as a diamond. With `open` it still goes on, and reaches to the end of the
  view.
- The numbers are of any unit. With `time` they are seconds, and the axis says
  `0:42` and `2h 14m`.
- `stack` puts marks that overlap under one another, in up to so many lines.
  Without it the later one covers the earlier.
- `detail` keeps a line at the bottom that tells all about the mark under the
  pointer, or else about the selected one.
- `first` and `last` say what everything reaches over at least. `start` and
  `end` say what is in view.
- `follow` moves along while later marks come, as long as the end is in view.
- `ascii` draws `*`, `>` and `|` for a terminal without the finer marks.

A short mark among long ones takes one cell, so it is still there to be found.

## Marks that arrive

Give a `rows` resource in `source` in place of `marks`. A row holds the name of
the lane, the start, the end, and if you like the label. An empty end is a
moment, and `+` goes on. A name no lane has yet gets a lane of its own.

```json
[{"op":"rows","id":"runs","columns":4,"rows":[{"cells":["Baker","0","2100","dough"]}]},
 {"op":"lane-view","id":"night","source":"runs","time":true,"follow":true},
 {"op":"rows-write","id":"runs","keep":500,"rows":[{"cells":["Fox","2400","+","at the bins"]}]}]
```

[Tables](tables.md) shows what else such rows can do. One resource can feed a
table and lanes at once.

## Getting about

| Key or button | What it does |
| --- | --- |
| Left, Right | the mark before or after in the lane |
| Up, Down | the nearest one in the next lane that has any |
| Home, End | the first and the last mark |
| Enter, Space, a click | activate the mark |
| `+`, `-`, `0` | zoom in, out, and to everything |
| Page Up, Page Down | back and forth in time |
| the wheel | scroll the lanes; with Ctrl zoom, with Shift or sideways go along |
| a drag | on a lane it moves what is in view, on the axis the cursor |

## What it tells you

| Event | Its value | In its payload |
| --- | --- | --- |
| `mark-selected`, `mark-activated`, `mark-pointed` | the place of the mark in the list, or -1 | `id`, `lane` and `action`, as the mark has them |
| `lanes-viewed` | where the view begins | `start` and `end` |
| `lanes-cursor` | where the cursor is | |
| `lanes-scrolled` | the first line | |

## In an application

Include [`<argand/lanes.h>`](../../include/argand/lanes.h) and mount with
`argand_lanes_mount`. The view owns copies of names, marks and colors. A row
source is borrowed, and may be destroyed first: the view then shows no marks.

`argand_lanes_set` writes the state without an event, and `argand_lanes_view`
reads it. `argand_lanes_place` tells where a mark stands on the screen, for a
note beside it. Read what a person did with `argand_lanes_event_decode`.
To change a few of the stock colors, begin with `argand_lanes_style_default`.

Go has `MountLanes`, Rust and Python `mount_lanes`, TypeScript `mountLanes`.

| Setting | Stock value |
| --- | --- |
| Lanes | at most 1,024 |
| Marks | at most 65,536; of a longer source the last ones |
| Width of the names | as the longest, up to a third |
| Height | all lines, up to 24 |
