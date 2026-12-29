# Scenes: a screen from JSON commands

A scene is a whole screen that you build by sending it JSON commands, with
`<argand/scene.h>`. The first command with an `id` makes a part, and a later one
with the same `id` changes it, so one small vocabulary builds a screen, sets it
in motion and keeps it up to date. Every screen in the Gallery is made in this
way, and because a command is only text, it can come from any language, from a
file, or from an agent.

The scene keeps the tree, the values the parts read, the rules that fire when a
value changes, the commands set for later and the events that came in. The JSON
reader and writer (`<argand/json.h>`) and the expressions
(`<argand/expression.h>`) can also be used on their own.

The value layer (`define`, `set`, `bind`, `remove-value`, `trigger`,
`remove-trigger`, `schedule`, `cancel-schedule`, `batch`, `emit-intent`,
`ack-intent`) is described below. The component vocabulary is
the SDK's own: one element op per stock component, with fields that mirror
the component's options record, and resource ops for the objects elements
share (art, fonts, palettes, paints, materials, frames, meshes, images, rows).

For a scrollable, sortable collection, see the [table op](areas/tables.md).
It accepts literal rows, a page of an indexed collection, a named row
callback, or a `rows` resource that `rows-write` adds to. `lane-view` shows
[when things went on](areas/lanes.md), and `diff-view` shows
[what became of a text](areas/differences.md). `terminal-view` is
[the screen of a program](areas/terminal.md), and `terminal-write` gives it the
program's bytes. `pins` holds a `model-view` or a `graph-scene` and
[labels tied to its points](areas/spatial.md#labels-in-space). Text that leads to an address takes a `link`
([links and copying](areas/links-and-copy.md)), and `bold`, `italic`,
`underline` and `strike` say how [its letters](areas/letters.md) look. A photograph, a GIF or pixel
art is an `image` that an `image-view` shows ([pictures](areas/pictures.md)).
A program with more than one screen is a [project](PROJECTS.md): several scenes in
one document, with the data they share and the ways between them.

## Using a scene

```c
ArgandScene *scene;
argand_scene_create(NULL, NULL, &scene);          /* zero options: stock limits, 120 value steps/s */
argand_scene_register_stock(scene);               /* value layer + stock components */
argand_scene_register_spatial(scene);             /* optional: model view, 3D graph, backdrop, layer view */
argand_scene_register_simulation(scene);          /* optional: the simulation view (simulation library) */
argand_scene_command(scene, (ArgandByteView){json, length});   /* one object or an array: one transaction */
argand_scene_advance(scene, now_us, ARGAND_MOTION_FULL);
argand_scene_render(scene, (ArgandCellSize){80, 24}, &frame);
argand_scene_dispatch(scene, &event, key_text, NULL, &routed);
argand_scene_info(scene, writer);  argand_scene_help(scene, writer);
argand_scene_blank(scene, writer);                             /* what the last picture does not show although the document says it */
argand_scene_snapshot(scene, writer);  argand_scene_restore(scene, bytes);
```

`examples/scene-json` is a standalone runner that feeds a document of steps to
a scene and renders or dumps it.

## Elements

An element op creates an element the first time an `id` is used. Later
commands with the same `id` update it, and their fields replace the
authored ones. A `null` on a nullable field resets it to its default.
A panel shows the fill it was given last: its own `fill` lies over its
material's, and a later command with a `material` that fills drops it.
Common fields:
`id` (`A-Z a-z 0-9 _ - .`, up to 255 bytes or the scene's `id_bytes`), `parent` (fixed at creation, absent
mounts at the tree root, which holds one element), `role`, `enabled`,
`focusable`, `hitTestable`, `ownColors` (the element and what is in it keep
their colours when the scene is shown through a colour map, as a swatch
must), `paintHook` (a registered paint hook), `material` (a material
resource, exclusive with `paintHook`), `tip` (a tip shown beside the
element by the nearest `tooltip` element it is inside; refused with none) and
`says` (what the element is called when [the screen is read](areas/reading.md);
nothing is drawn differently).
`{"op":"remove","id":...}` removes an element and its descendants.
`{"op":"focus","id":...}` moves focus to an element at the next render:
to its node, or, when that node takes no focus, to the first node inside
it that does (a prompt with a `look` focuses its input row).

`{"op":"look","glyphs":"braille","made":"desert","colors":"tidal"}` says how
the whole scene is shown. `glyphs` is what its pictures are drawn with (3D
views, simulations, plots, big digits, layers, skies, shades), whatever each
of them asks for: text and borders stay. `colors` shows it in the colors of
another palette, every role of `made`, the palette it was made in, as the
same role there; each is a page palette by name or a shipped palette by id,
and they are given together. A look replaces the one before, so
`{"op":"look"}` shows the scene as it was made. A scene that says nothing of
it leaves both to the host (`argand_tree_set_glyph_style`,
`argand_tree_set_color_map`), and what the host sets after a look stays until
the next one that differs. `reset` ends it, and a snapshot holds it.

`gradient-fill` and `gradient-text` run one colour into another over a box or
along the letters of a text. `stops` are positions from 0 to 1 with a colour
each, `target` says whether the ground, the characters or the inside of the
cells takes them ([Gradients](areas/gradients.md)).

`glass-panel` is a panel of glass over what lies beneath it: `tint` colours it,
`frost` blurs what is behind it, `refraction` displaces it. `composite`, here and in
a material or a gradient, takes a `method`: `channels` mixes colour with colour,
`subcell` mixes the shapes inside the cells ([Glass](areas/gradients.md#glass)).

A later command for an existing element updates the node through the
component's setter: node, focus and pressed state are kept. A node is
mounted again only when the component kind changes (or, for `content`, the
content's shape). Property-backed fields the command leaves unchanged keep
the value input gave them.

Absent fields read as the zero value of the C record, exactly as a
zero-initialized options struct. A part that would be drawn in nothing then has
an ink all the same: a `label` or a `text-effect` that names no `foreground` is
drawn in the `text` of the scene's palette, `digits` and a `cursor` in `bright`,
a `rule` in `faint`, a panel's frame in `line`, a `plot` in `b`, a `progress`
bar in `c` on `raised`; `wait`, `scrollbar` and `graph` have theirs. The scene's
palette is the one its `look` names as `made`, and velvet without one, as for a
component that is placed. Only the ink is filled in: a background that is absent
is transparent, and so is a color written as `"#00000000"`. A part that a
material, a paint hook or an ink formula draws gets nothing. `argand_scene_info`
shows the ink among an element's resolved fields, and the vocabulary names it as
the field's `ink`. This is the scene's doing: an options struct of zeros in C
stays transparent. Colors are `"#rrggbb"`, `"#rrggbbaa"`, `0xRRGGBB` as a number, or
`{"space":"oklch","channels":[l,c,h],"alpha":1,"gamut":"clip"}`.

**Any element field, at any depth, may be `{"expression": E}`**, where E is a
data expression. Besides values it can read `{"time":"us"|"ms"|"s"}`,
`{"element":id,"property":"text|value|checked|selected|offset|foreground|background"}`
(a live node property) and `{"element":id,"field":name}` (another element's
resolved field). E has at most 31 steps, eight deep, where a step is an
operator, a number or anything read. The scene settles after each command, advance and
dispatch: it re-resolves every element with expressions, and realizes again
each element whose resolved fields changed. A field declared with a
`property` id is written through `argand_tree_properties_apply` when it is the
only kind of change. Otherwise the op's apply updates the node, through the
component's setter or by mounting again.

### Motion as data

Two more leaves move numbers with the scene clock, so a document animates
without a callback and plays the same in every binding:

```json
{"track": {"keys": [{"atUs": 0, "value": 4, "easing": "ease-out"},
                    {"atUs": 600000, "value": 30}],
           "repeat": "once", "startUs": 0}}
{"wave": {"shape": "sine", "periodUs": 4000000, "min": 0.2, "max": 0.8, "phase": 0, "startUs": 0}}
```

- **`track`** is a keyframe track: 1 to 64 keys in strictly ascending
  `atUs` (absent is zero). A key's `easing` shapes the segment that starts
  at it (the easing names of every other field: `linear`, `ease-in`,
  `ease-out`, `ease-in-out`, `smooth`, `smoother`, `sine`, `step-start`,
  `step-end`, `cubic-in-out`, `bounce-out`, `spring`). A `spring` passes the
  next key by a tenth of the way, comes back and rests on it; a field with a
  least or a greatest value is held there meanwhile, and the channel of a
  color stays between the track's keys. Before the first key the track holds
  its value. `repeat` is `once` (hold the last value), `loop` or
  `ping-pong`. `startUs` is the scene time the keys count from, so a
  command sent at scene time T with `startUs: T` starts a motion now.
- **`wave`** oscillates between `min` (default 0) and `max` (default 1)
  with period `periodUs`: `sine` (starting at `min`), `triangle`, `saw`
  (rising) or `square`. `phase` is in turns.

Both yield numbers, so they compose with the numeric operators
(`{"round": {"track": ...}}` for an integer field, `{"add": [...]}` to
offset one motion by another) and can drive any field at any depth: a
progress value, a box `padding.left` (position), a plot sample, an OKLCH
channel of a color. In an element's color, and in each color of a color
list, every channel and the `alpha` of the object form may be an expression
of its own, so a color is keyed as numbers are:
`{"space":"oklch","channels":[{"expression":{"track":...}},0.12,{"expression":{"track":...}}],"alpha":1}`
resolves to a plain color at each settle. Resource colors hold still.
Unknown members, an empty or unordered key list and a
zero period are refused when the command is validated. Snapshots carry the
expressions, so restored scenes keep moving
(`tests/consumer/scene_motion.c`).

Data and art are kept apart. Glyph ramps, patterns, border sets, marks,
colors, averaging rules and chart options are fields, and so are the SDK's
stock effects: a `text-effect` names one of its 52 transitions with
`transition` and its parameters with `transitionOptions`, and a
`panel-mesh` item names one of its 43 window transitions the same way, a
`shade` names one of its 15 window backgrounds or draws its glass, a
`backdrop` flies its warp starfield over a window background (in the
workspace or observatory variant), a backdrop layer names one of its 7 sky
fields with `field.sky` or one of its 2 sky starfields with `stars.sky`, and
`skyOptions`, wherever backdrop layers are taken, a `backdrop` names one
of its 12 stage backgrounds with `stage` and its members with
`stageOptions`, a `color-reduction` element reduces every frame to the
16-colour or 256-colour palette or `colors` of its own while it exists, a
`paint` resource names one of its 4 stage inks with `stageInk` and
`stageInkOptions`, a `digits` element takes the stage face with
`"face": "stage"`, and a
`layer-view` draw or paint item names one of its 28 weathers with `weather`
and `weatherOptions` or one of its 4 surface fields with `surfaceField` and
`surfaceFieldOptions`, in place of a `formula` (the simulated weathers
`snowglobe` and `silver-squall` belong in `draws`, the other 26 in `paints`,
and in the wrong list a weather draws nothing), and a `prompt` names one of
its 16 prompt materials with `look` and changes its members with
`lookOptions` (the element becomes a prompt surface; focus on it reaches
the input row), and a `material` resource names one of its 24 stock
materials with `stock` and its parameters and pattern members with
`stockOptions` (a `paint` resource takes the same two fields for the
stock ink alone); the material's other fields, when present, then
replace the stock's.
The stock vocabulary registers eight callbacks itself, marked `"stock": true`
in `argand_scene_help`: `caret-breathe` (`argand_caret_breathe`) for a caret's
`style`; the widget looks of `<argand/widget_look.h>`: `rule-hue` and
`pulse-fill` for a `paintHook`, `segment-hue` for a digits `ink` and
`bar-ink` for a plot `ink`, each taking its record's members as `params`;
and three formulas: `argand-weave` (a `content` provider: a slow
interference field in braille), `argand-sway` (a `panel-mesh` formula: a
texture hung from its top edge, swinging with the element's `clock`) and
`argand-tide` (a shade's subcell `sample`: bands drifting between its
`ink` and `paper`).
An application that registers one of these names replaces it. Other formulas are
callbacks that the application registers by name with
`argand_scene_register_callback`: a paint hook (`ARGAND_SCENE_CALLBACK_PAINT_HOOK`),
a digits ink, or a `FUNCTION` with a signature string that another op
interprets. Documents name them, as `"name"` or
`{"callback": name, "params": {...}}`. A callback with `make` gets the
params and the element's resolved fields at each realization and returns
an instance, which its function receives; `release` frees it after the next
successful realization or on removal. Providers (signatures such as
`panel-mesh`, `backdrop-field`, `backdrop-stars`, `layer-draw`,
`layer-paint`, `text-effect`, `camera-math`, `particle-program`) fill the
callback members of the component's record from their instance.

## Component packs

A component pack is a named, versioned set of ready components in this
vocabulary: commands with their resources, colours named by page palette
role, parameters and interaction rules. `argand_scene_register_pack` keeps a
pack beside the model (like an op, never in a snapshot) and the `place`
command op makes one of its components, or merges a motion component into
an element that is there. [PACKS.md](PACKS.md) has the format and the
packs that ship in `packs/`.

## Resources

A resource op (`ARGAND_SCENE_OP_RESOURCE`) makes a shared object under an `id`.
Fields of type `resource` name one; the op reads it with
`argand_scene_context_resource`. Rules:

- create dependencies before consumers: a field naming a missing resource,
  or one of the wrong kind, fails validation;
- remove consumers before resources: `remove-resource` of a resource that
  an element or another resource names fails;
- a command for an existing id replaces the object when only elements
  consume it, and those elements are realized again in the same
  transaction (or the whole command rolls back); a resource other
  resources depend on cannot be replaced;
- objects are refcounted, so a consumer's old realization keeps its object
  until it is replaced.

`reset` returns the scene to its initial state: no values, rules,
schedules, events, elements or resources, and a fresh tree.

## Values, rules and the clock

Values are numbers (within +-1e12), booleans, strings or JSON (4095 bytes,
128 tokens, 8 levels). A formula that reads the clock (`{"time":"us"}`), or
a value such a formula wrote, may go past 1e12: its result may be as large
as the clock, 2^53 - 1. `{"text": number, "decimals": 1}` in an
expression makes a text of a number. A value can be bound to an element field
(`"binding":{"element":id,"field":name}`): each write sets that field, and a
write the field rejects fails the transaction.

Time advances in steps of `1/steps_per_second` (stock 120):
`step(t) = ((t+1)*hz - 1) / 1e6` and `timeUs(step) = step*1e6/hz`, in exact
integers. The latest scene time is 2^53 - 1 microseconds (285 years), the
last one a JSON number holds exactly; `argand_scene_advance` returns
`ARGAND_RESULT_OUT_OF_RANGE` after it. A scene can therefore run for as long as
its machine is up, and something with a period looks the same on its
thousandth day as on its first. Absolute times (`atUs`, `startUs`) have the
same limit; durations and periods keep their own.
`argand_scene_advance` runs these steps in order:

1. Each step runs the due scheduled commands, ordered by `atUs` then by
   registration, and then one value tick. With
   `ArgandSceneOptions.advance_chunk_steps` set (the catalog vocabulary uses 240),
   every chunk of that many steps commits on its own, so a failure in a
   later chunk keeps the earlier ones; otherwise the advance is one
   transaction.
2. After the last step, one more tick runs at the exact target time.
3. Then the tree ticks.

Steps that can do nothing are passed over in one go, with the same result
as running them: the scene knows when the next scheduled command is due and
when a rule's debounce or cooldown ends. So an advance over a long time
(a machine that slept) costs what the changes in it cost, not what its
steps would. Two kinds of rule are still run at every step of the jump: one
whose guard reads the time, a wave or a track, and a level rule with no
cooldown, which fires at each of them. They cost seconds for each day
passed over (a day is 10.4 million steps at 120 a second). With
`advance_chunk_steps` and an element that follows the time, each chunk of a
jump still commits.

A tick evaluates every trigger in slot order against a copy of the values
taken before the tick, so there are no cascades within a tick. A tick:

- applies Schmitt hysteresis per condition leaf, and debounce and cooldown;
- applies the rising, falling, change and level edges;
- consumes events once per rule;
- writes the rule's target, with set or increment, from a constant, the
  event value or an expression;
- runs the rule's `commands` (an extension) without a nested tick.

A rule may name a part that is hidden, that is, an element the scene does
not have now. The rest of the change happens in every case:

- `remove` changes nothing, so "show this page, hide the others" works
  whichever page is shown;
- `focus` changes nothing;
- an element command without a `parent`, in a scene that has its root, sets
  fields of the hidden part. They are kept, the last value of each field,
  and given to the part when a command makes it, over what that command
  says. They are given once: hidden and shown again, the part is as it was
  written;
- an element command whose `parent` is hidden shows a part inside a hidden
  page. It is kept too, and runs at the end of the change that shows the
  page, after the page's own commands; when those make the part themselves,
  as the commands of Argand Stage and of packs do, it is not needed. A
  `remove` of the part before then takes it back.

A part may refuse what was kept once it is made. The change that shows it
then fails, with the reason, and the next one that shows it leaves that out.

Sent by the host, each of these is an error.

Each of these other paths runs one tick right away:

- `set`
- `emit-intent`
- `argand_scene_dispatch`, whose control intents become events named
  `/element/<id>/<activated|checkbox-changed|...>`; intents from nodes the
  host mounted become `/host/<name>/<what>` when the host named the node
  (`argand_scene_name_node`), else `/host/node/<what>` with payload
  `{slot, generation}`

`batch` defers to one tick at its end. With `"unless": "<element>"` it runs
only while the scene has no such element: a rule that shows a part wraps the
part's commands in one, and showing a part that is shown changes nothing.

## Events

A rule with an `event` runs once for every event of that name. Parts send
`/element/<id>/activated` and the like, a host sends `/app/<name>` with
`emit-intent`. Three more come from the scene, and only when something in the
document asks for them, so an older document gets none of them.

What a rule's commands work out may read the event that set it off, so an event
can be kept, or passed on with more in it:

`{"op":"trigger","id":1,"event":"/app/in","whenExpression":true,"commands":[{"op":"set","path":"/boat","expression":{"intentPath":"/name"}},{"op":"emit-intent","event":"/out/seen","expression":{"object":{"boat":{"intentPath":"/name"}}}}]}`

`emit-intent` has a `payload`, sent as it is written, or an `expression`, worked
out as it is sent; never both. An event that does not have what the rule reads is
refused.

### Keys

`{"op":"trigger","id":1,"event":"/key/ctrl+s","whenExpression":true,"commands":[...]}`

| Key | Written |
|---|---|
| One that types | The character: `/key/b`, `/key/B`, `/key/?`, `/key/+`. What is held to type it is left out |
| The slash, the space bar | `/key/slash`, `/key/space` |
| One that types nothing | Its name as in the `key` command: `/key/f3`, `/key/page-up`, `/key/shift+tab` |
| Held with another | `ctrl+`, `alt+`, `shift+`, `super+`, `hyper+`, `meta+` before it, in this order, and a letter small: `/key/ctrl+shift+s` |

There is one way to write each key. Another way (`/key/shift+b`) is refused,
and the error says the right one.

- **The part with the focus has the first say.** A key that it takes is no
  event, so a "b" typed into a prompt stays there. A rule with
  `"whileTyping": true` gets the key also then. Only a function key, or one held
  with ctrl, alt, super, hyper or meta, can have that.
- **A press counts**, a repeat or a release does not.
- **The program goes before the scene.** A key in
  `ArgandDispatchPolicy.reserved` reaches no rule. A key that a rule took is
  `consumed` in `ArgandDispatchResult`.
- **Text can come after its key.** A host may send a key with its text, or the
  key first and then a `text` event if nobody took the key, or only the text.
  Each is one press. A key that types, sent without its text while a part has
  the focus, waits for the text.

### Clicks

`/element/<id>/clicked` is a press and a release of the primary button on the
same part, where no control took it. It goes to the nearest part outward that
has a rule for it, so a click on a label counts for its panel. The payload is
the cell in the part: `{"column":3,"row":0}`.

A part with such a rule can be focused and pointed at, unless the document says
`focusable` or `hitTestable` itself. A click gives it the focus, and Enter or
Space on it is the same event, with the cell in its middle.

### The words of a control

A list says which row by its number. A rule that asks for the words gets them:

`{"op":"trigger","id":1,"event":"/element/boats/choice-changed","whenExpression":true,"target":"/chosen","expression":{"intentPath":"/text"}}`

| Event | `/text` |
|---|---|
| `choice-changed`, `tab-selected`, `crumb-chosen`, `menu-chosen` | the entry, the name, the step or the item |
| `activated`, `item-changed`, `checkbox-changed` | the label |
| `row-selected` | the first cell of the row on display; `/cells/2` is its third |
| `editor-changed`, `editor-submitted` | the text; nothing of a `private` one |

Words longer than a value can hold are cut after a whole letter. Without such a
rule the events carry what they always did.

### Timers

| Command | Fields |
|---|---|
| `timer` | `id`, `afterUs`, and `restart`: `once` (the default) rings one time; `every`, again and again; `input`, when there was no key, text or pointer for that long |
| `stop-timer` | `id` |

A timer rings as `/timer/<id>`. The same command starts it again, also from a
rule, which `schedule` cannot do. There can be as many timers as schedules
(`ArgandSceneOptions.schedules`). A snapshot holds how much of the time is left.

## Showing and hiding

A part can be away without being removed. It keeps what was typed, scrolled and
chosen in it, and its own time goes on, so a clock that comes back shows the
right time. While it is away it is not painted, not clicked, not reached by Tab,
and it asks for no frames. What is in it goes with it.

| Field, on every element | Meaning |
|---|---|
| `shownWhen` | `true`, `false` or an expression that gives one of them: `{"expression": {"greaterThan": [{"path": "/wind"}, 30]}}`. Another answer is refused |
| `shownAfterUs` | How long a new answer has to hold before the part follows it. It keeps a banner from flickering while the wind goes 29, 31, 29 |
| `hiddenSpace` | `keep` (the default) leaves the place empty. `close` moves the others together, in a `box` that is a row, a column or a stack |
| `enter` | The transition the part comes by. Without it, it is there at once |
| `leave` | The transition it goes by, or `"reversed"`: the way it came, backwards. Without it, it is gone at once |

| Command | Fields |
|---|---|
| `hide` | `id` |
| `show` | `id`, and `fromStart`: `true` makes the part anew, so what was typed in it is gone and its motion begins now |

A part with both is there only when the condition and the commands allow it. In
a rule's commands, one that is gone changes nothing.

If the focused part goes, the focus moves to the next one in Tab order, or else
the one before, or else none. It does not jump back when the part returns. A
press that is held on the part is let go. `argand_scene_info` says `"shown"` for
a part that has a condition or is away.

### Coming and going

```json
{"op": "panel", "id": "alarm", "parent": "all", "fill": "#802020",
 "shownWhen": {"expression": {"greaterThan": [{"path": "/wind"}, 30]}},
 "enter": {"transition": "scroll-down", "durationUs": 400000}, "leave": "reversed"}
```

| Member of `enter` and `leave` | Meaning |
|---|---|
| `transition` | One of the 43 stock window transitions. It has to be there |
| `durationUs` | 50000 to 5000000 microseconds; 400000 when it is not said |
| `seed`, `geometry`, `shape`, `overshoot`, `bend`, `scatter`, `anchorX`, `anchorY`, `folds` | As in the `transitionOptions` of a `panel-mesh` |

They are said once, not by expressions. Any element can have them, with
everything in it.

- A part that is there when it is made does not move. `show` with `fromStart`
  brings it in again, even if it was there.
- Told to go while it still comes, it turns round and goes back from where it
  is, by the same transition.
- One that goes takes no more input: focus moves on and a held press is let go.
  One that comes takes input at its place at once.
- With `hiddenSpace` `close` the place opens before the part comes and closes
  after it is gone.
- What the part does not paint is what lies beneath it, on the way too. What the
  transition draws outside the part stays within its parent.
- `circle-bloom` and the four `pocket-` ones cut the part at an edge or by a
  circle, and they cut whole patches of it. The patches at the cut fill little
  by little over about the last tenth of the time, and are whole before the end.
  With a window they fill with the last frame, unless `settle` in its
  `transitionOptions` says over how much of the way.
- With reduced motion it comes and goes at once. A snapshot keeps a part that is
  on its way.

## Live data

`<argand/scene_feed.h>` writes live values into a scene from a list
that is itself data, so a document and its data travel together:

```json
[{"op": "progress", "id": "cpu", "field": "value", "source": "walk", "min": 10, "max": 90, "step": 6, "intervalUs": 400000, "round": true},
 {"op": "label", "id": "time", "field": "text", "source": "clock", "format": "%a %H:%M:%S", "intervalUs": 1000000}]
```

`argand_scene_feeds_create` reads the list and refuses one with an unknown
source or a missing `op`, `id` or `field`; `argand_scene_feeds_run` sends, as
ordinary commands, every write that is due at the given scene time. The
sources are seeded random walks, series and bars, a clock, a counter, a
cycle of lines, a log of templated lines (filtered by what is typed into
another element), status-area messages, and `follow`, which writes the
line chosen by another element's selection. The library reads no clock:
the clock source shows `wall_seconds` from the options, shifted by
`utc_offset_seconds`, plus the scene's time, so two hosts that call
`argand_scene_feeds_run` at the same times show the same values. The writes of
an entry fall on a grid of `intervalUs` from its first one. A frame that
comes late writes once and does not move the grid, and after a pause of any
length there is one write, not one for each interval missed. Argand Stage's
preview and every program it exports run their live data this way.

A text effect or any element with a `startUs` can play again as its value
is written. `"restart"` says when:

| `restart` | The effect starts |
|---|---|
| absent or `false` | once, when the element appears |
| `true` | at every write, whether the value changed or not: give it an `intervalUs` longer than the effect |
| `"change"` | at the first write, and then only when the value differs from the one written before |

A clock that shows minutes and is read every 100 ms takes `"change"`: with
`true` its effect would begin again ten times a second and the words would
never appear.

## Importing a program

`argand_scene_import(scene, name, source, writer)` reads the source of a program
in C, Rust, Go, Python or TypeScript and writes the scene commands in its
string literals, in the order they are written. The language is the
extension of `name`: `.c .h .rs .go .py .ts .mts .tsx`. The source is never
compiled, run or evaluated. Each language's literals are decoded as that
language decodes them: C escapes and adjacent literals, Rust raw strings and
`concat!`, Go back-quoted strings, Python prefixes, triple quotes and
f-strings, and TypeScript templates. Literals joined with `+` are read as one.
C text the compiler never reads is not read either: a `//` comment carried
on by a backslash at the end of its line, and `#if 0` blocks up to their
`#else`, `#elif` or `#endif`. The text may be any bytes, and nothing past
its length is read.

A literal that reads as JSON is one of these:

- a command: an object with an `op`, or an array of them (a transaction);
- a scene document: an object with `steps`, whose `size` is reported;
- live data: an array whose entries all have `field` and `source`
  ([Live data](#live-data));
- a component pack: an object with `"format": "argand.pack.v1"`;
- a document of several screens ([PROJECTS.md](PROJECTS.md)): an object with
  `"schema": "argand.screens.v1"`. It is listed whole under `screens`, with its
  line, and only when all of it is written out in the program. A program
  without one has no such list.

A part put together at run time is set aside. That includes a `printf`,
`fmt.Sprintf`, `format!`, `%` or `.format` placeholder, a variable joined
with `+`, and a template's or f-string's `{...}`. When the file gives that
name exactly one literal value, the value is used and listed under
`assumed`. Otherwise computed text is shown as `…`, a computed value is left
out so the element takes its default, and either is listed under `unread`,
with its line:

```json
{"language": "go",
 "commands": [{"line": 22, "command": {"op": "label", "id": "hint", "text": "capacity …%"}}],
 "feeds": [], "packs": [],
 "unread": [{"line": 22, "what": "the text of label `hint` is computed (from `load`); shown as `…`"}],
 "assumed": [], "typed": [], "calls": 3}
```

Each of `unread`, `assumed` and `typed` lists at most 1,000 entries. A last
note says how many more there were (`calls` counts every `argand_` call).
Strings and templates nested more than 256 deep make the rest of the file
one computed part, with a note.

A text passed to a function of the program's own that has `%` placeholders
and values after it is read as a format, and that is listed under `assumed`
too. A program Argand Stage exported carries its project in comments, as
base64 between `argand-project-base64 begin` and `end`. The import
returns that project's text under `project`. Argand Stage opens it when the
project's scene is the one the file's literals hold.

A call of the typed API that an op of the scene stands for (each op's
`realizes` in `argand_scene_help`, such as `argand_label_mount` for `label`) is
listed under `typed` with its line and op. Its arguments are not read, so
a program that builds its tree with typed calls imports none of it yet.

The commands are not run. Check them with `argand_scene_command` on a scene of
your own: the line of each command says where a refusal comes from. The
import refuses, with `INVALID_ARGUMENT` and `argand_scene_error`, these cases:

- a name with another extension;
- a file over `ARGAND_SCENE_IMPORT_BYTES` (16 MiB);
- a NUL byte or invalid UTF-8;
- a command that is not valid JSON (`line N: ...`);
- a file with no scene commands and no Argand calls;
- a file past what the reader holds: more than 1,048,576 names, literals
  and marks, more than 524,288 parts of strings (each format placeholder
  is one), or strings over more than 1,048,576 lines (`line N: ...`);
- an object with more than 4,096 members (`line N: ...`);
- a literal holding private-use characters of all three ranges the reader
  marks computed parts with (U+E000, U+F0000 and U+100000 on), beside a
  computed part. A private-use character is otherwise text like any other,
  also when its bytes or its escape are split between two literals.

Running out of memory is `ALLOCATION_FAILED`, never a refusal and never an
OK with less read: the test fails each allocation in turn, alone and with
every one after it.

The Debug tests allow 10 s for each of nine 16 MiB import fixtures, or
100 s with the sanitizers. The fixtures include a hole, a format or a
typed call on every line, and brackets that never close.

The JSON parser and scene importer also check two large objects. Both tests
allow 10 s for 500,000 members and 5 s for 100,000 keys chosen to collide.
With the sanitizers these limits are 100 s and 50 s, respectively. In the
original measurement the scene importer refused the two commands in 0.93 s
and 0.17 s. CTest runs each timed consumer serially.

Repeated keys are found by sorting an object's keys, so no choice of keys
makes the reader slower. The reviewer's 28 hostile files of up to 16 MiB
each took at most 0.59 s. Memory is bounded by the caps above more than by
the file's size. The most the reader held was 147 MiB, for 16 MiB of one
array, and 141 MiB in
the test's memory cases, against a bound of 192 MiB. A 1 MiB literal
whose every part is a placeholder takes 55 MB: the caps allow about
524,000 such parts.

### In Argand Stage

`argand-stage --import FILE` opens a program as a project. With
`--export DIR` it writes the project as programs in all five languages
without opening Argand Stage. In Argand Stage, `I` opens the import sheet,
which takes a path and lists what the last import read and each line it
could not read, until another project is opened. A file dropped on the
terminal, or picked or dropped on Argand Stage page, is imported the same
way. Argand Stage checks the commands in a scene of its own first, 200 to a
transaction, and one at a time only to find the line of one the scene
refuses. Then it says which line and why, and the open project is left as
it was. Every refusal names the file. Each root element becomes a piece
holding the elements inside it.
Elements nested more than 125 deep below a piece's root are refused with
the line, because the stage does not draw deeper. A screen is checked in
the scene as one transaction. A piece with more parts than one transaction
holds is refused with the scene's reason, never opened without them. A
stack of 1,810 one-line labels fits; 1,820 do not. A `place` command becomes
the component's parts, with its rules. A screen saved to the library never
replaces another of the same name: it is saved beside it as `NAME-2` and so
on. The import ends by saving the project it made and opening that again,
as a save and an undo will. A project that cannot be saved is refused
there, with the reason.

A screen is 4 to 4,000 columns, 2 to 2,000 rows and at most 1,048,576
cells. That holds for an import, a `project.json` and the screen's form
alike. At that size Argand Stage holds about 130 MB and draws a frame in
2.6 s. On the reviewer's 48 hostile programs for Argand Stage,
`--import --export` took at most 3.96 s and 79 MiB. Its four programs of
12,500 to 100,000 keys chosen to collide took at most 0.24 s.

A program's carried project is opened only when it loads as a
`project.json` does (below) and compiles to the program's own scene and
live data. Then Argand Stage keeps:
- its pieces, their parts, rules and hidden parts;
- the screen's size and colour, and its name;
- its note, its colour story, and a timeline length the person chose.
The report says that each of these was taken, with its value. Argand Stage
always leaves out, and says so:
- a Gallery feed, because that is code that runs with the screen;
- the list of where its files came from;
- the Gallery answer.
A carried project that does not load is not used. The program is then
read from its scene commands, and the report gives the reason.

A `project.json`, opened directly or carried, is read in one parse.
Everything Argand Stage copies into what it builds is checked for its type
and for the members it may hold before it is copied:
- the screen's commands, and a piece's parts, are lists of commands of an
  op the scene has. A screen command is a resource, and a part is an
  element or a resource. A command of the scene (`batch`, `trigger`,
  `schedule`, `set`, `reset` and the rest) is held nowhere.
  `argand-stage --check-ops` lists every op with where it may be held.
  Its id, and an element's parent, are scene ids. Its other members are
  fields of its op, and none of them holds a command, an object with an
  `op`;
- a piece's fields are an object of its op's fields, without `op`, `id`
  or `parent`, none holding a command. The piece's command is built from
  these members one by one;
- its motion is an object of `x`, `y`, `width` and `height`, each an
  object holding no command;
- its data is an object of `feeds`, `rules`, `hidden` and `focus`. Live
  data and rules hold only the members Argand Stage's form lists, each of
  its kind. `hidden` is a list of scene ids, and `focus` is a scene id.
  A rule's typed value is a number only when it is a JSON number.
- its script, which a screen opened from a Gallery document keeps, is a list
  of steps, each `{"advance": microseconds}`, `{"render": true}`,
  `{"text": text}` or `{"paste": text}`. Argand Stage plays it after the
  screen's commands as the Gallery's player does, up to the playhead: an
  advance goes to its time, a render draws a frame, and text and paste go
  to what has the focus. An export writes it after the commands in
  `scene.json` and keeps it in `project.json`. Each exported program
  holds what it types and pastes, with the time of the advance before
  each, and its `feed()` sends each once its time has come: by any frame,
  the program shows what Argand Stage shows. A program carries the script
  back when it is imported.
The file is also refused, with the reason, when:
- it is not valid JSON, a repeated key among them, or an object of it has
  more than 4,096 members;
- its name holds a control, a line or paragraph separator, a bidi control,
  a byte order mark or a slash;
- its pieces are not elements;
- its colour, story or Gallery feed is not one this Argand Stage has;
- its screen is out of the size above;
- a place or size is past 1,000,000 cells, or the timeline length is
  outside 0.5 to 3,600 s;
- it holds more than the scene does: 32 rules in all and 256 resources in
  all, the screen's own commands and the pieces' resource parts together
  (the stock capacities of a scene);
- it holds more than it may list: 4,096 sources, and per piece 256 lists
  of live data, 32 rules and 256 hidden parts.
A file at all these bounds opens and exports in 0.40 s.
Each source is an object of `id` and `from`, both text.
A source label that is not one line is dropped. Whether the public Gallery
may show a screen is the person's answer: it is kept only for a file in
the library, and never taken from a program.

A program exported by an Argand Stage from before projects were carried has
nothing in its comments, so it is read from its scene commands. So is
one whose carried project is not valid or no longer matches. The frames
are the same, but rules, parts that start hidden and a Gallery screen's
feed come back only through the export's `project.json`. A program whose
scene uses a field the scene has since changed, such as a paint's `solid`
written as a colour where it is now an object, is refused with the
scene's message and its line, as any other command the scene refuses.

Every program Argand Stage exports carries its project, and `export` also
writes each program as one file with its runtime in `single/` (`NAME.c`,
`.rs`, `.go`, `.py`, `.ts`). One of those files and the language's binding
are enough to build it, and the file imports back to the same project.
Exported again, it gives the same files, byte for byte, when the project
has no Gallery feed and no list of where its files came from.

A program leaves its project out when carrying it would take the program
past 16 MiB, the import's limit. How large a project that is depends on
what it holds. For the six samples and the signal desk (4 to 15 KB of
project), the largest program is 2.7 to 3.0 times the project file. For
projects that are mostly one model's mesh, the measured ratio is 2.4.
A 5.7 MiB project of that kind was carried in a 13.6 MiB program, and a
7.1 MiB one was not. Without its project, `export` writes the programs
and says so. `--import` then reads their scene commands, which give the
same frames but not what only the project holds: rules, parts that start
hidden, the timeline's length, the note and a Gallery screen's feed. A
program over 16 MiB even without its project is refused by `--import`.

`tests/consumer/scene_import.c` reads programs in all five languages: the
Argand Stage's exports, programs written by hand, the Gallery's signal desk feed
and literals made to mislead a reader. It also covers:
- files cut at every byte;
- each allocation failing in turn;
- private-use characters;
- the time and memory bounds.
`--fuzz` runs 3,000 mutated programs per language from fixed seeds, each
from a buffer of its exact length, and checks that the output of every
one read is valid JSON.

## Input and time as commands

A host that speaks only JSON sends input through `argand_scene_command` too.
These are top-level commands; each runs once its transaction has
committed, in order, exactly as `argand_scene_dispatch` and `argand_scene_advance`
would, and a failed transaction runs none of them.

| Command | Fields |
|---|---|
| `pointer` | `kind` (`down`, `move`, `up`, `cancel`), `x`, `y` in cells of the last rendered frame, `button`, `held` (a move with the button held is a drag), `modifiers`, `id` |
| `wheel` | `x`, `y`, `dx`, `dy`, `modifiers` |
| `key` | `key` (a name such as `backspace`, or one character), `modifiers`, `state` (`press`, `repeat`, `release`), `text` (what the key types, if anything) |
| `text`, `paste` | `text`, at most 512 bytes a command |
| `time` | `us`, the scene time to advance to; `motion` (`full`, `reduced`) |

```json
[{"op": "pointer", "kind": "down", "x": 4, "y": 1}, {"op": "pointer", "kind": "up", "x": 4, "y": 1},
 {"op": "text", "text": "hello"}, {"op": "key", "key": "enter"}, {"op": "time", "us": 1500000}]
```

## Style rules

`style-rule` overrides element fields while its guard holds:

- **Selector.** It selects elements by `op`, plus optional `id`, `role`, and
  `states` (`selected`, `checked`, `focused`, read from the live node;
  `hovered` and `pressed`, true for the element nearest above the tree's
  hover or press node).
- **Values.** Each style member is a literal of the field's type, or
  `{"path","inputMin","inputMax","outputMin","outputMax"}`, which maps a
  number value onto a number field.
- **Priority.** Per field, the highest `priority` wins, and a later slot
  wins a tie.
- **Guard.** The guard is a condition tree (`when`) or a boolean expression
  (`whenExpression`). It is evaluated when the scene settles.
- **Validation.** Styled values go through the field's own validation.

## Transactions

`argand_scene_command`, `argand_scene_advance` and `argand_scene_dispatch` each run as
one transaction:

1. The commands run against a deep copy of the model.
2. Elements are reconciled into the tree (sync).
3. The copy is committed.

If a command fails, the tree is not touched. If a realization fails, every
element the sync touched is realized again from its committed fields. Nodes
created only by the trial are removed. Removals are applied only at commit.
On any failure, info, snapshot and frame are byte-identical to before, and
`argand_scene_error` reports `"<path>: <reason>"`. The path is a command path
such as `$[2].fill`, or `element <id>.field` for a realization error.

`schedule` validates its command on a throwaway copy, realized and then
rolled back, against the current state. A scheduled command never
stops the time. One that removes an element that is gone by the time it
falls due does nothing. Any other that is refused then is dropped, with all
it did, and the advance goes on: `argand_scene_advance` returns success, and
until the next command, event or advance `argand_scene_error` gives
`schedule <id>: <reason>`, or `schedule <id>.<path>: <reason>` (several are
separated by `; `). A program that reads only results sees nothing; one that
reads the error after each advance sees each refusal once. A rule or a
formula that fails by itself still fails the advance.

Snapshots are JSON. A snapshot holds:

- the model: values in their slots, rules with their runtime state and the
  per-leaf condition state, schedules, events, and element records in
  creation order; also `hidden`, what rules said of hidden parts, as
  commands, when there is any;
- the live component state that input changed: property-backed fields,
  editor text and carets (an op's `save`/`load`), and focus;
- resources, as their commands in creation order.

`argand_scene_restore` treats the snapshot as hostile JSON. It realizes the
snapshot in a fresh tree, which replaces the old one only on success. That
is how time goes backward. `argand_scene_tree` returns the new tree afterwards.

## Adding vocabulary

Everything is table driven. To add an op, call `argand_scene_register` with an
`ArgandSceneOp`:

```c
static const ArgandSceneField gauge_fields[] = {
    {"value", ARGAND_SCENE_NUMBER, ARGAND_SCENE_BOUNDED, 0, 1, NULL, NULL, "Fill fraction.", NULL, 0, 0, 0, 0},
    {"face",  ARGAND_SCENE_OBJECT, 0, 0, 0, NULL, NULL, "Colors.", style_fields, 2, 0, 0, 0},
    {"ink",   ARGAND_SCENE_CALLBACK, 0, 0, 0, "paint-hook", NULL, "Optional art.", NULL, 0, 0, 0, 0},
};
static ArgandResult gauge(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    MyGaugeOptions o = {argand_scene_number(argand_scene_get(a, "value")) /* ... */};
    ArgandNodeId node = argand_scene_context_node(c);           /* zero on first realization */
    if (node.tree) return my_gauge_set(argand_scene_context_tree(c), node, &o);
    ArgandResult r = my_gauge_mount(argand_scene_context_tree(c), argand_scene_context_parent(c),
                                argand_scene_context_mount(c), &o, &node);
    return r ? r : argand_scene_context_bind(c, node);
}
argand_scene_register(scene, &(ArgandSceneOp){"gauge", "A gauge.", ARGAND_SCENE_OP_ELEMENT,
                                      gauge_fields, 3, NULL, gauge, NULL, 0});
```

How the table is used:

- **Validation.** Every command is validated against the table before
  `apply` runs. Unknown fields, type, range, choice, required members, item
  counts, element and callback references are all checked.
- **Defaults.** Fallbacks fill the normalized arguments.
- **Help.** The same table generates `argand_scene_help`.
- **Cross-field rules.** "a OR b", "x requires y" and similar rules go in
  the optional `check` callback.
- **Command ops.** `ARGAND_SCENE_OP_COMMAND` runs inside the transaction. It
  can run other commands with `argand_scene_context_command`, so an
  op of another vocabulary can be written as a translation to scene ops
  (the catalog vocabulary in `catalog/` does this).

Registering an existing name replaces the op; stock ops are no exception.
`argand_scene_unregister` removes an op that no element uses.

Field types are number, integer, boolean, string, choice, color, glyph,
element, path, json, object (a member table), map (any keys, one value
type), tuple (an array of exactly `field_count` items, item k described by
`fields[k]`), expression, condition, command, callback and resource (the id
of a resource made by one of the ops in `choices`). Flags are required,
list, dynamic, nullable and bounded. A field's `property` id lets the scene
write it as a node property.

An op also declares `realizes` (the public mount function it wraps, which
`tests/consumer/scene_vocabulary.c` checks against the headers), optional
`save`/`load` for live state that has no property, and `collect`, run after
dispatch to emit events from component state (`argand_scene_context_emit`).

Libraries outside the core register their own ops the same way, from
their own library, against the public API:
`argand_scene_register_graph` (`<argand/scene_graph.h>`),
`argand_scene_register_spatial` (`<argand/scene_spatial.h>`) and
`argand_scene_register_simulation` (`<argand/scene_simulation.h>`: the
`simulation-view` element, a whole surface simulation as data, whose running
state snapshots carry).

What an op can use from its context:

- `argand_scene_context_lookup` finds another element's node by id.
- `argand_scene_context_authored_time` is the scene time of the last command that
  changed the element's fields. An advance realizes elements once, at its
  end; an op whose component keeps time-dependent state (the simulation
  view) applies a change scheduled within the advance at that time.
- `argand_scene_context_memory`, with a release callback, gives an element
  memory that persists across realizations. The editor op keeps its
  `ArgandEditor` there.
- `argand_scene_context_keep` keeps memory for one realization (text and
  arrays a component borrows).
- `argand_scene_context_instance` returns a callback field's instance;
  `argand_scene_context_resource` and `argand_scene_context_provide` read and make
  resources.

## Invariants and their tests

| Invariant | Test |
|---|---|
| A failed command, batch or late realization leaves info, snapshot and frame byte-identical | `tests/consumer/scene.c` (rollback blocks) |
| Malformed and hostile JSON is rejected with a located error and changes nothing | `scene.c` hostile list, `tests/consumer/json.c` |
| Exact numbers in and out | `tests/consumer/json.c` (decimal conversion and number formatting) |
| Expressions and conditions evaluate over typed values and payload paths | `tests/consumer/expression.c` |
| Updates keep node, focus and pressed state; rollback restores input-made live state | `tests/consumer/scene_layer.c` (setters, rollback) |
| Resources: dependencies first, consumers removed first, replacement re-realizes consumers, nothing leaks, snapshots restore them | `scene_layer.c` (resources) |
| Reset equals a new scene; a chunked advance keeps committed chunks | `scene_layer.c` (reset, chunks) |
| Hover and pressed selectors follow the pointer; editor text survives a snapshot; host intents are delivered | `scene_layer.c` |
| Every public mount function has an op; help lists every op and field | `tests/consumer/scene_vocabulary.c` |
| The scene documents in `examples/scene-json/scenes` render the same cells as the C examples they describe | `tools/scenes/check_documents.py` (52 documents) |
| A hidden part keeps its state, is not painted, hit or focused and asks for no frames; it comes and goes at the same step however the time is cut | `tests/consumer/scene_shown.c` |
| A part comes and goes by every stock transition: it begins with nothing, ends on its own cells and draws nothing outside its parent; turned round it goes back from where it is | `tests/consumer/scene_moves.c` |
| A text-effect's `transition` field paints the frames `argand_text_transition_create` does, for every option | `tests/consumer/text_transition.c` |
| A panel-mesh item's `transition` field draws the frames `argand_window_transition_mesh` does, for every option | `tests/consumer/window_transition.c` |
| A shade's `background` and `glass` and a backdrop's `windowBackground` draw the frames the C calls do | `tests/consumer/window_background.c` |
| A backdrop layer's `sky` and `skyOptions`, and a window background's `variant` and `cellInk`, draw the frames `argand_sky_layers` and `argand_window_background_warp` do | `tests/consumer/sky.c` |
| A layer-view item's `weather` and `surfaceField` draw the frames `argand_weather_draw`, `argand_weather_paint` and the surface field calls do | `tests/consumer/weather.c` |
| A material or paint resource's `stock` and `stockOptions` draw the frames `argand_material_stock` does | `tests/consumer/pattern_material.c` |
| The editor a `prompt` or `editor` element creates keeps 256 undo records: Control+Z and Control+Y (or Control+Shift+Z) through the conventional keys and the `undo` and `redo` actions of a key map or modal mode undo and redo; a `draft` or a restored snapshot starts a new history, and a snapshot does not hold the history | `tests/consumer/scene_undo.c` |
| A prompt's `look` and `lookOptions` draw the frames `argand_prompt_surface_mount` does, update in place, switch between a look and a plain prompt, and take typing through focus | `tests/consumer/prompt_look.c` |
| A simulation-view keeps its running state through a failed transaction, lands scheduled changes at their time, and resumes from a snapshot exactly | `tests/consumer/simulation_view.c` |
| Packs register, place in a palette, roll back, keep their rules apart, merge into a target, survive reset and restore and stay out of snapshots | `tests/consumer/scene_pack.c`, `scene_pack_shipped.c` |
| A program's scene commands are read without running it: every literal form of five languages, the lines of commands and of what could not be read, Argand Stage's exports to their scene document, and each refusal | `tests/consumer/scene_import.c` |
| Timers ring once, every time or without input, and go on from a snapshot; a key is one event however the host tells it, after the focused part; a click goes to the nearest part with a rule, and Enter and Space do the same | `tests/consumer/scene_events.c` |
| A `rows` resource written a few rows at a time draws only the cells that differ, survives a snapshot, and refuses what does not fit | `tests/consumer/scene_rows.c` |
| Op override, unregister and op composition | `scene.c` |
| A snapshot taken mid-run and restored into a fresh scene continues identically; a failed restore changes nothing; restore seeks back | `scene.c` |
| Element expressions re-evaluate on values, time and element state; bindings write element fields | `scene.c` |
| The widget documents in `examples/scene-json/widgets` render the same cells as `widget_sheet` (38 of 38) | `tools/scenes/check_documents.py` |
