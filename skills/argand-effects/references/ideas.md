# Ideas for effects data screens might use

These are ideas, not plans. Each was checked against the headers and
`scene_json --help-doc` at the commit this skill was written against, and
is phrased as what was not found there. Check the current vocabulary
before you start one: it may have landed since, under another name.

Most of them extend something that exists. Building on the existing
family (a new name, a new parameter) is less work and reaches every place
the family is already named; see [writing-one.md](writing-one.md).

## Weather that follows a value

**What exists.** Any field may be an expression, so a weather's
`intensity` (or `speed`, `count`, where the weather takes it) follows a
value: `{"expression": {"path": "/queue/load"}}`. A changed value redrew
`rain-threads` without restarting its clock
([examples/weather-bound.json](../examples/weather-bound.json)).

**What was not found.** Every stock weather is an event with a life; a
steady condition is an event repeated with `repeatUs`, and the repeat
shows as the event starting over. A weather whose painted particles are
born steadily for as long as it runs (as a stepped weather's `runningMs`
spreads births) would make a calm backlog look calm.

## Alert pulse

**What exists.** `pulse-fill` breathes a fill continuously (a sine of
`periodUs`); stage inks have `pulse`; `ArgandTwinkle` has a brief pulse and an
attack-and-decay envelope for lights.

**What was not found.** A pulse that fires once at a given time and
decays, on any element, so a threshold crossing can be marked by a single
flash and then leave the screen still. The natural home is a parameter of
`pulse-fill` (a start time and a count) or a widget look of its own.

## Heat shimmer and refraction

**What exists.** Shades and materials recolour cells; panel meshes move a
texture's cells.

**What was not found.** A shade that reads the cells beneath at an offset
that moves with time, so what is behind it wavers (heat over a hot
service, water over a map). It would need to read the frame beneath
deterministically from the paint's time, as the shades do.

## Scanlines and phosphor decay

**What exists.** `scanline-type` (a text transition) and colour reductions
as frame post-processes (`argand_tree_set_post_process`).

**What was not found.** A post-process that darkens alternate rows or sample
rows, or one that leaves a fading afterimage. An afterimage must be drawn
as the same formula at earlier times (as text echo trails and star trails
are), not by keeping old frames, or the frame at a time stops being a
function of that time.

## Numbers that change

**What exists.** Text transitions reveal and hide text; `departure-board`
and `station-board` flip each glyph to its letter; `digits` has a
`reveal` (`wipe` or `grow`); an expression `track` can count a number up.

**What was not found.** A transition from the previous value to the next
in which only the changed digits move (an odometer roll, a flip of the
digits that differ), for a counter that updates every second without the
whole number re-arriving.

## Connection arcs

**What exists.** Electrical arcs in C (`argand_weather_arc_draw`: a tree of
points whose leader grows, holds and fades); ribbons along a polyline
(`<argand/spatial_ribbon.h>`); graph views with edges.

**What was not found.** A scene field for arcs at all (no layer-view item
names them), and an arc between two cells of the screen that carries a
mark along it at a rate, for traffic between services on a map or a
topology.

## Other directions

- A sparkline whose newest sample arrives with a short transition and the
  rest stay still.
- A row highlight that sweeps once across a table row that changed.
- A sky or stage parameter bound to the time of day of the data, not of
  the clock, so a replay shows the night it records.
