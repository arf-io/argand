# Workshop projects: `argand.project.v2`

The Workshop saves what you make as a plain JSON file. There is no code in
it: it names the callbacks it needs, and the program that loads it has to
have them. `gallery/web/project.mjs`
validates, imports, exports and compiles projects for the Workshop, the
program exports and the tests.

```json
{
 "schema": "argand.project.v2",
 "name": "Launch console",
 "viewport": {"columns": 72, "rows": 22},
 "background": "#0b1016",
 "timeUs": 400000,
 "seed": 2030,
 "commands": [{"op": "define", "path": "/level", "value": 35}],
 "elements": [
  {"id": "fuel", "op": "progress", "name": "Fuel", "x": 4, "y": 10, "width": 30, "height": 1,
   "fields": {"value": {"expression": {"path": "/level"}}, "maximum": 100},
   "activation": []}
 ],
 "timeline": [{"timeUs": 300000, "command": {"op": "set", "path": "/level", "value": 80}}]
}
```

| Field | Meaning |
|---|---|
| `schema` | Always `"argand.project.v2"`. |
| `name` | Display name; also names the exported program. |
| `viewport` | `columns` 4–512 and `rows` 2–256: the frame size. |
| `background` | `"#rrggbb"` (or `#rrggbbaa`), the screen fill. |
| `timeUs` | The time the project is shown and exported at, in microseconds. |
| `seed` | Kept from v1 for round trips. The scene layer has no global seed: seeds belong to the ops that take one. |
| `commands` | Scene commands that run before the elements: values (`define`), resources (`mesh`, `art`, `material`...), style rules, triggers. |
| `elements` | Ordered, bottom to top. Each element is one element op of the registry. |
| `timeline` | `{timeUs, command}` in time order. Each command runs when the scene reaches its time. |
| `vocabulary` | Optional. `"scene"` (the default) or `"catalog"`: the catalog command vocabulary (see [Catalog projects](#catalog-projects)). |
| `old` | Catalog projects only: `{prompt, initialPromptText?, final, resources}` of the v1 project, kept as they were. |

An element:

| Field | Meaning |
|---|---|
| `id` | 1–63 of `A-Z a-z 0-9 _ - .`, unique. Ids ending `__at`, and `__screen` and `__layers`, are reserved. |
| `op` | An element op from the registry's help document, such as `label`, `plot` or `status-area`. |
| `name` | Display name. |
| `x`, `y`, `width`, `height` | Cell geometry. The element gets exactly `width` × `height` cells at `x`, `y`. |
| `fields` | The op's fields, exactly as the op takes them in a scene command. Any field may be an `{"expression": ...}`. `id` and `parent` are owned by the project. |
| `activation` | Commands that run when the element raises `activated`, for example a button press. |
| `parent` | Optional: an earlier element this one goes into, for ops placed by their parent (a `window` in a `workspace`, a `modal-layer` on a `modal-stack`, a label in a layer). Such an element gets no slot; it moves, resizes, reorders, duplicates and is deleted with its root, and keeps the root's geometry. |
| `appearance` | Catalog projects only: the v1 element's `foreground`, `background`, `opacity`, `border`. |

## Compiling to a scene document

`compileProject` returns `{size, timeUs, steps}`, the same document shape the
scene-json runner and the Gallery play. The steps are:

1. `{"op": "panel", "id": "__screen", "fill": background}`
2. `{"op": "box", "id": "__layers", "parent": "__screen", "kind": "stack", ...}`. This box spans the viewport and layers its children.
3. The project's `commands`.
4. For each element, in order:
   - a slot `{"op": "box", "id": "<id>__at", "parent": "__layers", "kind": "stack", "padding": {"left": x, "top": y}, "item": <width × height exactly>}`
   - then `{"op": <op>, "id": <id>, "parent": "<id>__at", ...fields}`

   This is how the widget documents place their widgets. An element with a
   `parent` gets no slot: `{"op": <op>, "id": <id>, "parent": <parent>, ...fields}`.
5. Activation. If any element has activation:
   - first `{"op": "define", "path": "/__activation", "value": 1}`
   - then, per element with activation, `{"op": "trigger", "id": 60000 + index, "source": "/__activation", "threshold": 0, "event": "/element/<id>/activated", "commands": activation}`

   An event trigger fires while its source condition holds, so the source is a constant that always holds. At most 5,535 elements can carry activation.
6. For each timeline event: `{"advance": timeUs}`, then its command.

A document plays the way the runner plays one. Steps run until an advance
beyond the sample time; then the scene advances to the sample time. The
Workshop applies every edit in a fresh trial scene and adopts the edit only
when every step succeeds. A failure names the element and keeps the
previous project.

## Placing every element op

The palette lists every element op of the registry, and every one can be
placed. Most start from their catalogue look (`starters.mjs` plays each widget
document and takes its subject's fields) or from their required fields. The
ops that cannot stand on their fields alone have a starter in `NEEDS`
(`starters.mjs`) that creates what they need:

| Op | Placed with |
|---|---|
| `cell-art` | an `art` resource (project command) |
| `model-view` | a `mesh` resource (a small tetrahedron, OBJ with vertex colours) and lit, sampled faces |
| `window` | a `workspace` parent element |
| `modal-layer` | a `modal-stack` parent element and a `label` inside the layer |
| `window-chrome`, `particle-view`, `particle-effect` | fields that draw (controls with ink; an emitter with a capacity, lifetime and colours) |
| `shade` | the `window-glass` cell shade (a stream callback) |
| `content` | the `window-glass-content` panel-content provider (a stream callback, `examples/scene-json/streams/window.c`) |

Resource ids are fresh (`<element>-art1`, ...). The `content` and `shade`
examples need stream callbacks. The TypeScript export includes these callbacks
in the module. The C export needs the callback registered by its host. The
Python, Go and Rust exports show which callbacks prevent export.

## Catalog projects

A project with `"vocabulary": "catalog"` is in the catalog command
vocabulary (`catalog/`). It is how an `argand.project.v1` project opens
unchanged:

- Elements are the v1 component kinds (all 29: the 18 widget kinds and
  `window`, `emitter`, `field`, `text-transition`, `graph-node`, `area`,
  `indicator`, `mesh`, `surface`, `cell-art`, `stage-component`), with ids
  `e<v1 id>`, the v1 geometry, `fields` = the v1 `props`, the v1
  `appearance` and `activation` = the v1 `events.activate`.
- `commands`, `timeline` and `old.final` are catalog commands; `old.prompt`
  and `old.initialPromptText` are the v1 prompt.
- `compileProject` compiles it as the v1 format defines it
  (reset to the seed, resize, the catalog's default world, materials 1 and 2, the
  base commands, the prompt and draft, each element's commands with its
  appearance folded into materials, the timeline up to `timeUs` as `time`
  ops, the final commands), then later timeline events as advances. The
  result is `{vocabulary: "catalog", seed, size, timeUs, steps}`, the document
  shape of `catalog/scenes/`; it plays in a catalog scene
  (`gw_create_catalog`). Every command goes to the vocabulary as it is: the
  Workshop translates none, so a project draws more as the vocabulary's ops
  land.
- The vocabulary does not take every op yet. The Workshop plays the rest
  and lists the rejected steps (Project tab, "Not drawn yet"). An edit is
  adopted unless it brings a failure reason the project did not already show.
- The inspector shows the catalog op's field table from the catalog scene's help
  (`widget` for the widget kinds, `window`, `emitter`, `text`, `node`, ...) and
  the appearance; v1 activation runs from the inspector as one `batch`.
- **Export v1** writes `argand.project.v1` back: an imported v1
  project exports byte for byte as the file it was. The JSON export and import
  keep it as v2. C, Python, Go and Rust exports refuse it (the installed SDK
  and its bindings have no catalog vocabulary); the TypeScript export plays it on
  the module and reports the rejected commands on stderr (`--strict` exits 1).

`gallery/test/projects/catalog-{signal-desk,flight-deck,tidal-console}.v1.json`
are three v1 presets, kept byte for byte.

## Importing `argand.project.v1`

A v1 project in the v1 schema's own shape (`width`, `height`, `geometry`,
`props`, `events`, `prompt`) opens in the catalog vocabulary, as above. With
**Import v1 projects as stock components** checked (or a v1 project in the
flat shape), the importer instead translates widgets to stock ops. It reads:

- `name`, `seed`, `timeUs`
- the viewport from `viewport` (`{width, height}`, `{columns, rows}` or
  `[columns, rows]`) or from top-level `width` and `height`
- `background`, a 24-bit integer
- `commands`, `timeline`
- elements with `id`, `kind`, `name`, and their geometry either flat (`x`, `y`, `width`, `height`) or in `geometry`
- element properties from `properties` or `props`
- element activation from `activation` or `events.activate`

Catalog commands and v1 component kinds are not the scene vocabulary,
so the import carries over what has a meaning here and reports the rest.
**It never guesses.**

- **Element ids.** A v1 id `n` becomes element `e<n>`.
- **Defaults are reported.** Whenever the importer substitutes a value, it
  adds a note: a viewport outside 4–512 × 2–256 becomes 80 × 24, a
  background that is not a colour becomes `#0b1016`, a negative or
  missing coordinate becomes 0, and a missing size becomes 1.
- **Widget kinds.** The 18 v1 widget kinds (`text`, `box`, `rule`, `button`,
  ..., `scrollbar`) take their op and starting fields from the catalogue's
  widget documents, so an imported button looks like the catalogue's
  button.
- **Properties carried over.**
  - `text` sets `label` or `text`, or the first entry of a `choice`.
  - `value` is scaled from `min`..`max` onto `progress.maximum`.
  - `data` becomes plot points.
  - `enabled` is carried as it is.
  - `active` sets `cursor.visible`.
- **Properties reported, not carried.** `material`, `backgroundMaterial`,
  `alpha`, `padding` and `border` are indices into the catalog's
  material table and adapter options. The element keeps its catalogue look.
- **Commands.** An `environment` command's `background` becomes the
  project background. Every other command, timeline command and
  activation command is reported and left out, and so is v1 prompt text.
- **Other kinds.** The v1 non-widget kinds have no stock counterpart; they
  are reported and left out. Importing in the catalog vocabulary keeps them.

The Workshop's Project tab lists the import notes. The export test imports
two v1 projects from `gallery/test/projects/`, builds each as C and compares
it:

- `status-board.v1.json`, in the v1 schema's `geometry`/`props`/`events` shape
- `flight-deck.v1.json`, in the flat `x`/`y`/`properties`/`activation` shape

## Exports

The Workshop's Code tab generates the programs (`gallery/web/codegen.mjs`):

- **C:** `main.c` and `CMakeLists.txt`.
  - `find_package(Argand 0.3 CONFIG REQUIRED COMPONENTS spatial graph simulation)` loads the installed SDK. The scene registers the stock, spatial, graph and simulation vocabularies.
  - The program feeds the compiled steps to `ArgandScene` and renders.
  - `--time MS` selects the render time. `--dump PATH` writes `x y scalar fg bg`
    per cell. A terminal receives styled ANSI, and redirected output uses plain text.
- **TypeScript:** `main.ts` with the Workshop's `argand.mjs` loader and `argand.wasm`.
  - Run it with `node main.ts` for styled terminal output, or import
    `createScene` in a page.
- **Python, Go and Rust** use the installed Argand 3 bindings.
  - Keep the generated program, any build manifest and `scene.json` together.
    The README gives the commands for the installed packages.
  - `--time MS` selects a nonnegative whole millisecond. The runner applies
    scene steps up to that time, including events at the selected instant.
    The default is the time in the project.
  - `--dump PATH` writes the same `x`, `y`, scalar, foreground and background
    columns the Workshop uses. Cells with multiple Unicode scalars use U+FFFD
    in the dump. Terminal output preserves the actual glyph text.

Each export includes `project.json` with the complete authored project for
re-import. `scene.json` in the Python, Go and Rust exports contains the compiled
commands those programs run.

The Code tab identifies callback fields that need a host. Choose TypeScript
for the callbacks packaged with the Workshop, or remove those fields for
Python, Go or Rust. The generated C program can register them before running
the scene steps. The starting demo uses stock components and runs in all five
languages.

Every export includes `project.json`, which reopens in the Workshop.
