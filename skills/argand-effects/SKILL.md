---
name: argand-effects
description: Covers choosing, configuring and combining Argand's stock effects (text and window transitions, window backgrounds, weather, skies, prompt and pattern materials, stage backgrounds, widget looks, stage inks, colour reductions, page palettes) and writing a new effect into the SDK and giving it back. It applies when a screen needs motion or a look, when deciding between effects, or when an effect the screen needs does not exist yet.
---

# Argand effects

An effect in Argand is part of the SDK, selected by name, with
parameters, from C or from a scene document. You do not draw a look by
hand in a screen: you pick one, set its parameters and check the frames.
When the look you need is not there, you prototype it as a named formula
in an application, prove it, and move it into the SDK where everyone can
select it.

Load [`../argand/SKILL.md`](../argand/SKILL.md) first for the build
and the render-and-look loop. Composition (layout, colour, quiet versus
dynamic screens) is [`../argand-screens/SKILL.md`](../argand-screens/SKILL.md);
binding effects to changing values is
[`../argand-live-data/SKILL.md`](../argand-live-data/SKILL.md).

## Find what exists; do not copy lists

The names change between commits. Ask the build you have:

```sh
build-scene/scene_json any.json --help-doc help.json
python3 -c '
import json
def walk(op, fields, path=""):
    for f in fields:
        p = path + f["name"]
        if f.get("choices"): print(op, p, len(f["choices"]), " ".join(f["choices"]))
        walk(op, f.get("fields", []), p + ".")
for o in json.load(open("help.json"))["operations"]: walk(o["op"], o["fields"])
' | grep -E "^[a-z-]+ ([a-zA-Z]+\.)*(transition|weather|sky|look|stock|stage|stageInk|background|windowBackground|surfaceField|reduction) "
```

That prints every effect field with its count and names (at this commit:
`text-effect transition 36`, `panel-mesh meshes.transition 43`,
`layer-view paints.weather 28`, `backdrop layers.field.sky 7`, and so on).
Then, for what a name does and what it takes:

- the header under `include/argand/`: every family has a `count`, an
  `info` (name and one-line description) and a `find`; the comment at the
  top states the formulas, the stock values and the ranges;
- the field's help text in `help.json` (absent values are stated there);
- `apps/studio/starters.json`: a working fragment for most families,
  grouped (`TRANSITIONS`, `WINDOWS`, `WEATHER`, `SKY`, `MATERIALS`,
  `STAGE`, `WIDGET LOOKS`, `PROMPTS`);
- `docs/areas/*.md`: a table per family with a sentence for each name.

Widget looks are callbacks: four of the eight `"stock": true` entries of
`callbacks` in `help.json` (`caret-breathe` styles a caret; `argand-weave`,
`argand-sway` and `argand-tide` are Argand Stage's three formulas).

## How to choose

Decide what the effect is for before which one. An arrival (a value
changed, a message came in) wants a transition that ends. A condition
(load, weather, time of day) wants a field or a weather whose parameter
follows a value. A surface (a prompt, a plate, a plot) wants a material.
A whole-screen mood wants a sky or a stage background, kept dark where
text sits. If you cannot name the reason, leave the screen still.

The decisions that matter, each covered in
[references/choosing-and-combining.md](references/choosing-and-combining.md):

- **Room.** A transition draws only inside its node. In a one-row box
  entry, a falling or orbiting transition is clipped to that row and reads
  as a pop; in a tall node or a stack it crosses whatever is in those rows.
- **Cadence.** Nothing moves on its own without `frameUs` or `repaintUs`
  (the zero meaning differs by op; read the field's help).
- **Reduced motion.** Families differ: a text transition settles, a
  backdrop holds where it stopped, materials and prompt looks draw clock
  zero, and a panel mesh driven by a time expression keeps playing unless
  you hold it with `visibility`.
- **Legibility.** Keep a moving field dark and low in energy behind text
  (`hazeEnergy`, `brightness`, a glass pane, `textScrim`). Look at it at
  several times, not one.
- **One arrival at a time.** Stagger with `startUs`; give slow things
  slow periods; let depth (a stack of backdrop and page) do the rest.

## Traps that cost an hour

- A `text-effect`, `panel-mesh`, `shade` or `layer-view` fills a bounded
  axis. In a column, give it a box entry with bounded `rows`, or it takes
  the whole column and its siblings get no rows; `preferred` does not help.
- A `panel-mesh` mesh with no `viewport` draws nothing. Its window's cell
  size comes from `width`, `height` and the camera: check the settled
  frame against the texture.
- A stock weather is an event with a lifetime, not a climate. Use
  `repeatUs`, and put painted weathers in `paints` and stepped ones in
  `draws`. A weather refuses a parameter it does not take.
- Records with a `set` mask (sky, weather, text and window transitions,
  window backgrounds) treat an explicit zero as a value only when its bit
  is set. In a document an absent member is the stock and a present one
  is used.
- Widget looks, stage backgrounds, stage inks, prompt materials and stock
  materials are filled in C by a `_stock` function (`argand_rule_hue_stock()`,
  `argand_stage_background_stock(name, &record)`): their zero record is not
  the stock.
- A second element without a `parent` failed with "Element rejected its
  options" (observed); give every element but the first a parent.
- A colour reduction flattens dim, low-chroma fields to black and grey.
  Look before you rely on subtle colour under `ansi16`.

## The loop

Change one thing, render, look. For anything that moves, render at least
three times (early, mid-arrival, settled) and at 80x24, 120x36 and 200x56:

```sh
build-scene/scene_json screen.json --time 1500 --dump out.cells
python3 tools/render/cells2png.py out.cells out.png
```

`scene_json` paints every node at the time it renders, so it shows what a
frame looks like at a time. Whether a live host repaints that node is the
cadence (`frameUs`, `repaintUs`), which you read from the help, not from
the runner. A `{"op": "time", "us": N, "motion": "reduced"}` step shows
what a family draws under reduced motion.

## Writing a new effect

Every stock effect has the same six parts (LLMs.md, "Extending the
engine"): a header that lists and builds by name with a parameters record,
replaceable formulas, a scene field whose choices are the names, a
consumer test, an Argand Stage starter and a docs row. Start in an application:
register the formula by name with `argand_scene_register_callback`, drive it
from a document, and only then move it into the SDK, comparing frames
byte for byte.

## Where to go next

| Open | When |
|---|---|
| [references/families.md](references/families.md) | You know the family and need where it is named, its parameters and its traps |
| [references/choosing-and-combining.md](references/choosing-and-combining.md) | You are choosing between effects, layering them, or checking travel, cost, reduced motion and legibility |
| [references/prototype-in-an-app.md](references/prototype-in-an-app.md) | The look you need does not exist and you want to try it without changing the SDK |
| [references/anatomy.md](references/anatomy.md) | You are about to add an effect to the SDK and want the worked model (the sky family) |
| [references/writing-one.md](references/writing-one.md) | You are adding a name to a family or a new family: the steps, the files and the commands |
| [references/giving-back.md](references/giving-back.md) | You are preparing the pull request and the report |
| [references/ideas.md](references/ideas.md) | You want effects that data screens might use and the SDK might not have yet |
| [examples/README.md](examples/README.md) | You want a small document that runs, one per kind of use |

Repository-wide rules for a pull request (build, coverage, the checks) are
in [`../argand-contributing/SKILL.md`](../argand-contributing/SKILL.md);
components and scene ops are
[`../argand-components/SKILL.md`](../argand-components/SKILL.md); terminals,
windows, web pages and bindings are
[`../argand-hosts/SKILL.md`](../argand-hosts/SKILL.md).
