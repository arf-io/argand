# Component packs

Some days you would like to draw a gauge, and on others you would like to have
one. A pack is a set of finished pieces you can place by name: a CPU gauge, a
prompt, a title that writes itself. Each comes with its movement, its colours
(from a page palette you choose) and what it does when somebody uses it, and
takes parameters such as its label. A pack is one JSON file with a name and a
version, so it works anywhere a scene does: in C, in the four bindings and in
Argand Stage.

The packs that ship with Argand are in [`packs/`](../packs) and are
installed to `share/argand/packs`.
What every entry is made of, as a list and a tree, is in [PACK-CONTENTS.md](PACK-CONTENTS.md).

## Using a pack

```c
argand_scene_register_pack(scene, (ArgandByteView){pack_json, pack_length});
argand_scene_command(scene, json("{\"op\": \"place\", \"pack\": \"operations\", \"component\": \"cpu-gauge\","
                             " \"id\": \"cpu\", \"parent\": \"page\", \"palette\": \"tidal\","
                             " \"params\": {\"label\": \"CPU\"}}"));
```

- `argand_scene_register_pack(scene, bytes)` reads a pack and keeps a copy. A
  pack with the name of a registered pack replaces it. A pack is vocabulary,
  like an op or a callback: it is not part of the scene model, so snapshots
  never contain packs, `reset` and `restore` keep them, and a transaction
  that fails does not touch them. It returns `WRONG_PHASE` while a
  transaction is open and `INVALID_ARGUMENT`, with `argand_scene_error`
  explaining, for a document that is not a valid pack.
- `argand_scene_unregister_pack(scene, name)` forgets one. Elements placed from
  it stay: once placed they are ordinary elements.
- `argand_scene_pack_put(scene, pack, component)` puts one component (as a
  pack of format 2 holds it) into the pack of that name, in place of one of
  the same name, and makes the pack when there is none.
  `argand_scene_pack_remove(scene, pack, component)` takes one out; a pack
  left with none is unregistered. `argand_scene_pack_write(scene, pack,
  writer)` writes the pack's document, to keep in a file and register
  another day. A put that is refused changes no pack, and the library opens
  no file. The bindings have `pack_put`, `pack_remove` and `pack_write`
  (`PackPut` in Go, `packPut` in TypeScript).
- `argand_scene_make_component(scene, request, writer)` writes a component
  made from an element of the scene and everything inside it, ready for
  `pack_put`: the palette's colours as its roles, the element's ids as
  `$id`, text that begins with `$` as `$$`, and the resources its parts name.
  The request is `{"element", "name"}` with, if wanted, `title`,
  `description`, `palette` (velvet when none is named), `size` (the
  element's on the screen when none is given), `params`
  (`{"NAME": {"part": "$id-...", "field": "text", "help": "..."}}`, each with
  the field's value now as its default), `rules`, `hidden`, and `base`
  (`{"pack", "component"}`): with a base, only what differs from that
  component at its defaults is written, as `parts`, `commands` and
  `without`. The bindings have `make_component` (`MakeComponent`,
  `makeComponent`).
- `{"op": "place", ...}` is a command op. It places one component in the
  same transaction as the commands around it, so a place that fails changes
  nothing.
- `argand_scene_expand(scene, request, writer)` writes what `place` would run,
  without running it (see [Expanding](#expanding)). Argand Stage places
  components this way, so it can edit every part afterwards.
- `argand_scene_help` lists the registered packs under `"packs"` (only when at
  least one is registered): each pack's name, title, version and
  description, and each component's name, title, description, size,
  parameters with their defaults and help, the element kinds it can be
  applied to, and whether it stands on its own.

### `place`

| Field | Type | Meaning |
|---|---|---|
| `pack` | string, required | The registered pack's name. |
| `component` | string, required | The component's name within the pack. |
| `id` | string, required | The id of the component's root element. Every other element and resource it makes gets an id that begins with this id and `-`. |
| `parent` | element | The element the root goes in; absent, it mounts at the tree root. |
| `target` | element | Apply the component to this existing element instead of making a new one (camera flights and other motion). |
| `palette` | choice | One of the nine page palettes (`<argand/page_palette.h>`): `velvet` (the default), `tidal`, `copper`, `pearl`, `ember`, `moss`, `dusk`, `frost`, `desert`. |
| `params` | object | Values for the component's parameters; absent ones take their defaults. |
| `parts` | object | Part id (`$id`, `$id-...`) to the fields that differ, merged as a component made from it merges them (see [Format 2](#format-2-components-made-from-components)). A part it does not have is refused by name. |

A place without `target` refuses an id that an element or a resource
already has, so a component cannot overwrite another by accident.

## In Argand Stage

`p`, or the packs button, opens the packs: every component of every pack,
filtered by typing, with what it is, what it applies to and its rules, and
the component itself running in the screen's palette. Enter places it at
the centre of the stage as a piece whose parts and rules are edited on the
desk like any other; with a backdrop, a layer view or a model view
selected, Enter flies that one with a camera flight instead, and Tab
places the flight on its own. Ctrl+S in the sheet saves the selected
piece as a component of your own pack, `my-components`, in the library
(`packs/my-components.json`): its colours written as palette roles and its
ids as `$id`, so it re-themes and places again like the shipped ones.

A component placed from the packs stays tied to its component, and the
screen's file says which (`placed` on the piece), with the component as it
was and the components of your own it is made from as they were
(`bases`). Save that component again, changed, or one of yours it is made
from, and every piece placed from it takes the change, keeping what was
changed on the piece itself; a screen opened later takes what changed
since it was saved. A tied piece saved with Ctrl+S is made from
the component it was placed from, and says only what differs (format 2,
`base` and `parts`). Ctrl+T in the sheet takes the selected one apart into
ordinary pieces that follow nothing.

The desk of a tied piece says what it was placed from and what that is made
from, and under each of its fields who set the value: `from` the component
of the chain that did (by its title), `stock` where none did, or `set here`,
bright, where the piece's value differs from what its component gives. The
`x` beside `set here`, or Backspace on the row, puts back what the component
gives (or the op's own where it gives nothing), as one step of undo;
Backspace on a value the component gives clears nothing. Under them, `keep
as a component` makes a new component of your own from the piece, made from
the one it follows, and `change the base` writes the piece's changes into
the component it follows, if it is one of yours: every piece placed from it,
or from one made from it, takes them, and undo puts the component back. A
component that ships with Argand is not changed.
`argand-stage --check-packs` places every component in two palettes,
compares each with what the place op draws in the same screen, and applies
every flight to a backdrop, a layer view and a model view.

## The format, version 1

```json
{
  "format": "argand.pack.v1",
  "name": "operations",
  "title": "Operations",
  "version": "1.0.0",
  "description": "Gauges, charts, status areas and alerts for a screen that watches something.",
  "components": [
    {
      "name": "cpu-gauge",
      "title": "CPU gauge",
      "description": "A labelled bar that breathes between two loads.",
      "size": [30, 2],
      "params": {"label": {"default": "CPU", "help": "The word over the bar."}},
      "commands": [
        {"op": "box", "id": "$id", "kind": "column", "items": [{"growColumns": true}, {"growColumns": true}]},
        {"op": "label", "id": "$id-label", "parent": "$id", "text": "$(label)", "foreground": "$dim"},
        {"op": "progress", "id": "$id-bar", "parent": "$id", "maximum": 100,
         "value": {"expression": {"wave": {"shape": "sine", "periodUs": 6000000, "min": 30, "max": 70}}},
         "filled": {"foreground": "$a", "background": "$deep"}, "remaining": {"foreground": "$line", "background": "$deep"}}
      ],
      "rules": [],
      "preview": {"size": [34, 4], "atUs": 1500000}
    }
  ]
}
```

| Member | Required | Meaning |
|---|---|---|
| `format` | yes | `"argand.pack.v1"`. |
| `name` | yes | `a-z 0-9 -`, up to the scene's `packs.names` (255 bytes); how `place` names the pack. |
| `title`, `description` | yes | What a person browsing packs reads. |
| `version` | yes | Text, such as `"1.0.0"`; a pack registered again under its name replaces the old one whatever the version. |
| `components` | yes | 1 to 1024 components with different names. |

A component:

| Member | Required | Meaning |
|---|---|---|
| `name` | yes | `a-z 0-9 -`, up to `packs.names`, unique in the pack. |
| `title`, `description` | yes | What it is and what it does. |
| `size` | yes | `[columns, rows]`, 1 to 1000 each: the cells it is made for. Argand Stage gives the placed piece this size and previews it at this size. |
| `params` | no | Parameter name (`a-z A-Z 0-9 -`, up to `packs.names`) to `{"default": value, "help": text}`. The default is required and is any JSON value. |
| `commands` | one of these two | Scene commands: element and resource ops only. Exactly one is an element with `"id": "$id"`, the root, and it has no `parent`. Every other command has an id that begins `$id-`; an element among them names its parent (`$id` or another part). Resources come before what names them, as in any document. |
| `targets` | one of these two | Element op name to a fields object: what to merge into an existing element of that kind when the component is placed with `target`. Objects merge member by member; any other value replaces. |
| `rules` | no | Interaction rules (below). |
| `hidden` | no | Ids of element parts (`$id-...`) that are not made when the component is placed; a `show` rule makes them. |
| `preview` | no | `{"size": [columns, rows], "atUs": time}`: how to show it in a browser of packs (stock: its `size`, at 1.5 s). |

A component with both `commands` and `targets` stands on its own and can
also be applied: a camera flight is a starfield flying that flight, and the
same flight merged into a backdrop you already have.

### Tokens

Substitution is done on string values of the parsed document, never on keys
and never inside text, so a label reading "$identity" or "cost: $5" cannot
be changed by accident. A string that begins with `$` must be one of these;
anything else is refused when the pack is registered. Write `$$` to begin a
string with a literal `$`.

| String | Becomes |
|---|---|
| `"$id"`, `"$id-…"` | The placed id, then the rest: `"$id-bar"` placed as `cpu` is `"cpu-bar"`. |
| `"$ink"`, `"$deep"`, `"$raised"`, `"$line"`, `"$faint"`, `"$dim"`, `"$text"`, `"$bright"`, `"$a"` … `"$e"`, `"$good"`, `"$warn"`, `"$bad"` | That role of the chosen page palette, as `"#rrggbb"`. |
| `"$role/hh"`, such as `"$deep/c0"` | The role with two hex digits of alpha: `"#rrggbbc0"`. |
| `"$(name)"` | The parameter's value, whatever its type: `"$(value)"` with the value 62 is the number 62. |
| `"$$…"` | The same string with one `$` fewer. |

Colours written as page palette roles are what make a component re-theme:
the same component placed with `"palette": "ember"` draws in ember.

### Rules

A rule is what an element does when one of its events arrives. It has the
same shape as Argand Stage's rules:

| Member | Meaning |
|---|---|
| `when` | The event's name: `activated`, `checkbox-changed`, `selection-changed`, `input-effect` and the others an element raises (`/element/<id>/<when>`). |
| `source` | The element that raises it; stock the root. |
| `do` | `set` (a field of the target; a hidden target has it when it is next shown), `show` (make a hidden part and the parts inside it; nothing when it is shown), `hide` (remove the target; nothing when it is hidden), `focus` (focus the target; nothing when it is hidden). |
| `target` | The element acted on; stock the root. |
| `field` | For `set`: the field, a dotted path for a member of an object (`style.foreground`). |
| `value` | For `set`: a string, number or boolean. |
| `from` | For `set`: `event-value`, `event-text` or `event-time` to write the event's value, the `text` of its payload or its time instead of `value`. |

`place` turns each rule into a scene `trigger` on the event, with ids it
takes from the top of the trigger range (65535 down) that no rule of the
scene holds, and values under `/pack/<id>/`. A scene made with stock
options holds 32 rules and 64 values, so count them when a screen holds
many interactive components (`ArgandSceneOptions.triggers` and `.values` raise
both).

## Format 2: components made from components

A pack of `"format": "argand.pack.v2"` holds the components of format 1, and
components made from another one, their **base**, that say only what differs.
What a component sets wins; what it does not set comes from its base. A mend
in the base reaches every component made from it.

```json
{
  "name": "memory-gauge",
  "title": "Memory gauge",
  "description": "The gauge in the third accent.",
  "base": {"pack": "operations", "component": "cpu-gauge"},
  "params": {"label": {"default": "MEMORY"}},
  "parts": {
    "$id-bar": {"filled": {"foreground": "$c"}},
    "$id-label": {"foreground": null}
  }
}
```

| Member | With a base |
|---|---|
| `name`, `title`, `description` | Required, its own. |
| `base` | `{"component"}` in the same pack, or `{"pack", "component"}`. |
| `params` | Merged by name: a parameter of the base can get another `default` or `help`; a new one needs a `default`. |
| `parts` | Part id to the fields that differ. Objects merge member by member; a list, an expression or any other value replaces the whole value; `null` takes the base's setting away, so that the op's own default holds. A part keeps its `op`, `id` and `parent`. A part you do not name is the base's, as it is. |
| `commands` | Parts that are added. Each id begins with `$id-` and is not one of the base's; the root stays the base's. |
| `without` | Parts of the base that are left out, each with everything inside it. Its entry in its box's `items` goes with it, so the parts after it keep theirs. The root cannot be left out. |
| `size`, `preview`, `hidden`, `rules` | Replace the base's whole; absent, the base's hold. |
| `targets` | Merged by element op, then member by member. |

A component with a base is worked out into an ordinary component when its
pack is registered, and again whenever a pack is registered or unregistered,
so placing it costs no more than placing one written out. What it makes is
checked as any component is: a rule that acts on a part that was left out,
or a token for a parameter nobody declares, is refused in the same words.

- A base whose pack is not registered yet: the pack is taken, `help` lists the
  component with `"waits"`, and placing it is refused with what it waits for.
  It works as soon as that pack comes.
- A base that changes so that the component no longer fits it (a part it
  changes is gone): the new pack is taken, `help` lists the component with
  `"broken"` and the reason, and placing it is refused with that reason. What
  was placed before stays as it is.
- A component that is made from itself, through any number of others, is
  refused with the names along the way. A chain may be as long as the scene's
  `packs.chain` allows (64 when it says nothing).

`help` names the base of each component made from another (`"base":
"operations/cpu-gauge"`).

## Limits

Every limit of a pack is the scene's, in `ArgandSceneOptions.packs`
(`ArgandPackLimits`), where a zero member is the stock value:

| Member | Stock | What it bounds |
|---|---|---|
| `document` | 16 MiB, 2^21 tokens, depth 40 | The text of a pack, and of a component worked out from its base. |
| `components` | 1024 | Components in one pack. |
| `size` | 1000 | The columns and the rows of a component's `size`. |
| `chain` | 64 | Components made one from another, below the one placed. |
| `names` | 255 bytes | The names of packs, components and parameters. |

The bindings have the same: `SceneOptions(packs=PackLimits(...))` in Python,
`SceneOptions{Packs: PackLimits{...}}` in Go, `{packs: {...}}` in TypeScript
and `SceneOptions { packs: PackLimits { .. } }` in Rust. Names are made of
`a-z`, `0-9` and `-` (parameters also `A-Z`).

## Expanding

`argand_scene_expand(scene, request, writer)` takes the fields of `place` (with
`parts`), and `targetOp` (the op of the element named by `target`) in place
of looking the target up, and writes:

```json
{"pack": "operations", "component": "cpu-gauge", "root": "cpu", "size": [30, 2],
 "commands": [...], "hidden": [...], "rules": [...], "fields": {...}}
```

`commands` are the component's commands with every token replaced, hidden
parts included; `hidden` names the parts `place` leaves out; `rules` are
the rules with their ids replaced, not yet turned into triggers; `fields`
(present with `targetOp`) is what `place` merges into the target. It reads
nothing of the scene's model, so it can be called at any time outside a
transaction.

With `"origins": true` it also says, for every field of every part, who set
it: `"here"` (the request's `parts`), or the component of the chain that
did, as `pack/component`:

```json
"origins": {"mem-bar": {"value": "here", "filled.foreground": "operations/memory-gauge", "maximum": "operations/cpu-gauge"}}
```

## The colour picker's pack

`packs/color_picker.json` (pack `color-picker`) has ten entries. Five are the
whole picker in one of its forms: a sheet, a wheel, a column, a strip, and the
sheet with web colours. Five are built from its pieces, to be changed: a field
with its tracks, a wheel with its tracks, a palette chooser that redraws a
sample screen, a colour story (ground, text and accent, each a picker that
colours a card) and a swatch that opens the picker over the page. The
[colour picker](areas/widgets-and-prompts.md#the-colour-picker) is also a
component of its own; the pack is for a picker that should look or behave
another way.

## Exhibit packs

Each exhibit in [`apps/exhibits/ORDER`](../apps/exhibits/ORDER) has a pack of
its own, `exhibit-<id>`, held in `packs/exhibit_<id>.json` (a C symbol cannot
hold a hyphen, and Argand Stage embeds a pack by its file name). They are
written by `tools/packs/exhibit_packs.py`, called from `make_packs.py`, out of
the exhibit's own `scene.json`: when an exhibit changes, `make_packs.py
--check` (test `packs_current`) fails until the pack is written again.

Every pack holds the exhibit at three sizes of piece, named by the size:

| Name begins | What it is |
|---|---|
| `whole-screen` | The whole screen, as the exhibit draws it. |
| `section-` | One region of it with everything inside: a framed panel with its chart, a list with its style, the header, a footer. Sections can hold sections. |
| `piece-` | One element, with the resources it uses: one plot, one animated title, one list style, one bar, a backdrop. |

The pack format has no member for "part of", and none was added. The
description of every entry says it instead: `Part of: whole-screen >
section-board.` names the entries it sits in, from the whole down, and
`Element: board.` names the element of the exhibit it is cut from. The check
in `make_packs.py` reads both back and tests them against `scene.json`: the
element is in the exhibit, every part is the same op under the same parent as
in the exhibit and lies inside the element, and the element of each entry lies
inside the element of the entry it is part of. `tests/consumer/scene_pack_shipped.c`
tests the shape: one whole, sections and pieces by name, and a chain of names
of entries in the same pack that begins at the whole.

Colours that are roles of the exhibit's story are written as page palette
roles (`$ink`, `$a`, `$deep/cc` ...), so each entry takes the palette it is
placed in. A colour that is no role stays as it is: a haze's two mid tones,
fully transparent backgrounds, and the colours inside text (an OBJ mesh).

Nothing needs the exhibit's program. The pieces that the program fills with
data run on their own: numbers move by `wave` and `track` expressions, plot
samples are expressions or a fixed series, text is a sample line, a board is
filled with sample rows that flip in. Where the program registers a formula,
the entry uses a stock effect that gives the same kind of picture: glyph
stars in place of Starwrite's sky formula, one mesh made in the pack in place
of Fashionably Late's twelve, a continuous ember emitter in place of the one
the program fires, and the stock lattice in place of Fashionably Late's warm
stars. Parts that only mean something to the program (its input provider, the
ring emitters of Starwrite, the inspection mark of Tidewatch) are not in the
pack.

| Exhibit | Pack | Whole | Sections | Pieces |
|---|---|---|---|---|
| Signal desk | `exhibit-signal` | 1 | 6 | 8 |
| Fashionably Late | `exhibit-orrery` | 1 | 2 | 7 |
| Departures board | `exhibit-departures` | 1 | 7 | 8 |
| Starwrite | `exhibit-starwrite` | 1 | 3 | 7 |
| Prompt materials | `exhibit-prompts` | 1 | 4 | 8 |
| Oblique sky | `exhibit-oblique` | 1 | 3 | 7 |
| Page palettes | `exhibit-palettes` | 1 | 6 | 8 |
| Night radio | `exhibit-radio` | 1 | 5 | 11 |
| Writing room | `exhibit-writing` | 1 | 4 | 6 |
| Tidewatch | `exhibit-tidewatch` | 1 | 7 | 11 |
| Palette ramps | `exhibit-ramps` | 1 | 4 | 3 |
| Logbook | `exhibit-logbook` | 1 | 6 | 3 |
| The Night Collection | `exhibit-collection` | 1 | 0 | 2 |
| Postcard | `exhibit-postcard` | 1 | 1 | 3 |
| Dictation | `exhibit-dictation` | 1 | 2 | 1 |

## Camera flights

`packs/flights.json` holds 19 flight plans of the scene vocabulary: push in, pull out, crane up, dolly sideways, orbit (level, high, low), spiral in and out, figure of eight, slalom, barrel roll, dive and recover, whip pan, reveal from behind, slow drift, handheld sway, square circuit and landing approach. The seven flights of `motion.json` stay where they are. The entries are made by `tools/packs/flights.py`.

Each entry flies a star sky when placed on its own. Each also has `targets` for the three ops whose camera takes a flight: `backdrop` and `layer-view` (the `view.camera.flight` field) and, for a `model-view`, the move written as the azimuth, elevation and distance that give the same look (a model view has no flight field; it takes those three). Speed, sweep, period and closing rate are parameters where the plan's field is a number.

Made only from the plan steps `cruise`, `turn`, `climb`, `dive`, `roll` and `orbit`, the `cruise` and `orbit` plans, the `heading` of a cruise plan, the `yaw`, `pitch` and `roll` of a step, `repeat`, and the eased profile. A step has no field for a path through points, so a flight through given points is built from legs and turns (the square circuit). A chase, a crane and a dolly exist as camera rigs, which follow input and have no clock, so they are not flights here.

## Gradients

`packs/gradients.json` holds the fills and lines of `gradient-fill` and `gradient-text` ([areas/gradients.md](areas/gradients.md)), 30 entries made by `tools/packs/gradients.py`:

- Fills behind a screen: sunset, across, silk (which moves), veil (which thins to nothing over the words beneath).
- Fills drawn in characters: a finer sunset, glow, rings, a colour wheel, facets, stripes. They take a parameter `depth`: `terminal` mixes the colours the terminal has, and `truecolor`, `xterm256`, `ansi16` or `mono` name the colours themselves.
- Letters: a page whose letters take the gradient, and one with a second gradient beneath them.
- One entry for each family of characters that can draw inside a cell, `edges-half-blocks` to `edges-dots`, to see what a font shows.
- Fills for 256 colours, for sixteen (in shades, in dots, in eighths) and for none.
- Lines: a headline, one with a light passing along it, one through every hue, one in colours an old terminal has, and a banner over a gradient of its own.

A fill can be applied with `place` and `target` to a `gradient-fill` that is already on the screen.

## Glass

`packs/glass.json` holds the panes of `glass-panel` ([areas/gradients.md](areas/gradients.md#glass)), 11 entries made by `tools/packs/glass.py`:

- Panes to put over anything: tinted, frosted, smoked, milk, thick (through which things are seen moved aside by a part of a cell), breathing (whose frost comes and goes) and whole-cells, which colours the characters behind it and does not mix them.
- Panes with something in them: a caption, a question that dims the page behind it, a layer over a whole screen, and a window.

Each lets through what stands before it in the same `box` of kind `stack`. A pane can be applied with `place` and `target` to a `glass-panel` that is already on the screen. Colours are roles of the page's palette.

## Components and looks

The shelf of Argand Stage and the packs name the same things more than once: sixteen prompts are on the shelf and in `writing`, a window background is a shelf field, a framed window and a stage. [`packs/components.json`](../packs/components.json) arranges every starter of `apps/studio/starters.json` and every entry of every pack as components, each once, with its looks. It only arranges: nothing is removed from the starters or the packs, so old projects and packs keep working. It is written by `tools/packs/components_index.py` and read by Argand Stage's shelf and by the documentation.

Argand Stage's shelf is this list: under BUILD, each group and its components, with how many looks each has. Point at one and every look stands there drawn live, a click away from the screen. Your own components join them: one made from a look, or from one of yours made from a look, stands under that look's component, however long the chain. One made from nothing has its own heading, YOUR OWN, and the exhibits' whole screens have theirs, SCREENS. Type `/` and the shelf finds any of it by name.

- **Component.** One thing a person would name: Prompt, Progress bar, Bar chart, Background. A line chart, a donut and a scatter plot are different representations and each is a component; so are a title and a paragraph. Colour, speed and sampling never make a component.
- **Look.** A way of showing the component that differs in style or feeling: a braille gauge and a solid one, a dissolve and a glyph rain, an orbit and a whip pan, a plasma and an aurora background. Every look has its own name, unique inside its component, and its `from`: the starter (`{"starter": "Label"}`) or the pack entry (`{"pack": "writing", "entry": "prompt-iris"}`) that draws it. `words` are what a person might search for. A Background look also says what it `fills`: one window, or the whole screen.
- **Same.** `same` lists entries that draw what `from` draws. They were found by placing both at three moments and comparing the cells, not by title. Where the glyphs agree and only the colours differ (a pack prompt takes the page palette, the starter's stock look has its own colours), the pack entry is the `from`.
- **Setting.** A variant of a look that differs only in colour, speed, size or the sample it shows ("Comet stitch" has one, "As a paragraph"). A setting has a name and a `from`, and is found by that name, but is not a look. Two things that share a routine and feel different are two looks: a bar that bounces and a bar that starts slowly run the same code.
- **Screens.** Whole screens and the sections of the exhibit packs are arrangements of components, so they are not components: they are listed under `screens` with their exhibit. Each piece of an exhibit is a look of the component it shows.

`make_packs.py --check` (the test `packs_current`) fails when an entry or a starter is missing from the index or is in it twice, when a source does not exist, when two components or two looks of one component share a name, when a component has no group, no line or no look, or when `components.json` differs from what `components_index.py` writes. That every source draws is covered by the tests that place them: `scene_pack_shipped` for pack entries and Argand Stage's starter test for starters.

## Contents and tree

[PACK-CONTENTS.md](PACK-CONTENTS.md) lists, for every entry of every shipped pack, what it is made of. It is generated, never typed: `tools/packs/contents.py` reads the pack files and the scene vocabulary of the library (the JSON that `scene_json --help-doc` writes) and the test `pack_contents_current` fails when the document differs.

```sh
python3 tools/packs/contents.py --vocabulary vocabulary.json packs/exhibit_signal.json   # text, every part of the tree
python3 tools/packs/contents.py --vocabulary vocabulary.json --json packs/flights.json   # the same for a program
python3 tools/packs/contents.py --vocabulary vocabulary.json --markdown docs/PACK-CONTENTS.md
```

How it is worked out:

- **Parts.** A command is a part when its op is an element op in the vocabulary. The parts are counted by op, and each op is named by the first sentence of its help in the vocabulary, cut where it starts to explain ("Pressable label", "Row, column or stack layout"), with the op's name beside it when they differ.
- **Tree.** A part is a child of the part named by its `parent`. The part with no parent is the root, `$id`. Children are in the order of the commands. Each line is the part's id (with the tokens still in it) and its op. The document shows the first 14 parts of an entry and says how many more there are; the tool prints all.
- **Resources.** Commands of resource ops (`paint`, `material`, `mesh`, `image`, `frame`, fonts and the like) are not in the tree: they are listed apart with their title and the number of commands that name them by id.
- **Hidden parts.** A part in the component's `hidden` list is shown with `[hidden]`; its children carry `[inside a hidden part]`. They are in the tree because the commands hold them, but `place` does not make them until a `show` rule does. The entry also says so in a line of its own, and the rules are listed.
- **Materials, transitions, effects and scenery.** Collected by name from the commands: a stock material named by a `look` or the `stock` of a `material` op, a `paint` by its kind and pattern, a `transition`, a text or glyph `effect`, a `reveal` style, the kinds of `fillEffects` and `inkEffects`, a particle `emitter`, a camera `flight`, the kinds of expression (`wave`, `track` and the like), a `paintHook`, and the stock `sky`, `stage`, `weather`, `surfaceField` and `windowBackground` that an element names. A name that is a token (`$...`) is a parameter and is not listed.
- **Rules, parameters, targets.** Copied from the component: each rule as "when ... from ...: do target.field", each parameter with its default, and the ops the entry can be dropped on.

The exhibit packs have no `partOf` member (see above), so the tree of a whole screen, its sections and its pieces is the one in each entry's description ("Part of: ..."); the tree here is the tree of one entry's own parts.

## Tests

| Invariant | Test |
|---|---|
| A pack registers, lists in help, places, draws in the colours of the palette named, and a failed place changes nothing | `tests/consumer/scene_pack.c` |
| Malformed packs, unknown tokens, undeclared parameters, ids without the `$id` prefix, unknown packs and components, a used id, and a target of a kind the component does not take are refused | `tests/consumer/scene_pack.c` |
| Two placements of one interactive component get their own rules and answer their own input | `tests/consumer/scene_pack.c` |
| Packs survive reset and restore, never enter a snapshot, and refuse to register during a transaction | `tests/consumer/scene_pack.c` |
| Every shipped pack registers, every component places in every palette and draws, and the palettes give different frames | `tests/consumer/scene_pack.c` (`packs/`) |
| Every exhibit pack has one whole screen, sections and pieces by name, and each entry names an exhibit element and the entries it is part of; the element and the chain agree with the exhibit's `scene.json` | `tools/packs/make_packs.py --check` (`packs_current`) and `tests/consumer/scene_pack_shipped.c` |
| Every starter and pack entry is in `packs/components.json` once, every look resolves, and no two components or looks of one component share a name | `packs_current` (`tools/packs/components_index.py`) |
| `docs/PACK-CONTENTS.md` is what `tools/packs/contents.py` writes from the packs and the library's vocabulary | `pack_contents_current` (after `pack_vocabulary`) |
| Every entry of every pack has a preview whose moment draws more than a background, and one that moves differs between two moments | `tests/consumer/scene_pack_shipped.c` |
| Argand Stage places every shipped component in two palettes, and the frame it draws equals `place` in the same screen, cell for cell; every flight applies to a backdrop, a layer view and a model view | `apps/studio/test` (`packs`) |
| Argand Stage's packs sheet opens, places, applies a flight to a selected backdrop and saves the selection as a component of your own, made from the night sky it was placed from | `apps/studio/test` (`pack_sheet`) |
| A component saved again reaches every piece placed from it, which keeps what was changed on it; Ctrl+T takes one apart | `apps/studio/test` (`pack_follow`) |
