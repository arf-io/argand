# Prototyping an effect in an application

Contents: [why](#why-start-here) · [what you can register](#what-you-can-register) ·
[a worked prototype](#a-worked-prototype-a-backdrop-field) ·
[proving it](#proving-it) · [moving it into the SDK](#moving-it-into-the-sdk)

## Why start here

A scene document names formulas; it does not contain them. An application
can register a formula under a name with `argand_scene_register_callback`,
and from then on its documents use that name exactly where a stock effect
would go. You can try a look on real screens, with real data, without
touching the SDK, and when it is right you move the formula into the SDK
as a stock name. Until then it is not an effect anyone else can select:
AGENTS.md is explicit that looks belong in the SDK, not in an exhibit or
an example.

## What you can register

`ArgandSceneCallback` (`<argand/scene.h>`) has three kinds:

- `ARGAND_SCENE_CALLBACK_PAINT_HOOK`: an `ArgandPaintHook` (`<argand/paint.h>`:
  `glyph`, `fill`, `before`, `after`, `blend`, `repaint_us`) that a
  document installs on any element with `paintHook`. The widget looks
  `rule-hue` and `pulse-fill` are this kind.
- `ARGAND_SCENE_CALLBACK_DIGITS_INK`: a digits element's `ink`.
- `ARGAND_SCENE_CALLBACK_FUNCTION` with a `signature` string. For some
  signatures the function is the formula itself (`plot-ink`,
  `subcell-sample`, `caret-style`, `panel-content`). For the providers it
  is `ArgandResult provide(void *instance, void *record)`, which fills the
  callback members of the component's record: `backdrop-field` fills an
  `ArgandBackdropField`, `backdrop-stars` an `ArgandStarfield`, `layer-draw` an
  `ArgandLayerViewDraw`, `layer-paint` an `ArgandLayerViewPaint`, `text-effect`
  the transform and schedule of an `ArgandTextEffect`, `panel-mesh` the
  `place` and `shade` of an `ArgandPanelMesh`.

Every field that takes a callback says which signature in `help.json`:

```sh
python3 -c '
import json
def walk(op, fields, path=""):
    for f in fields:
        if f["type"] == "callback": print(op, path + f["name"], f["callbackKind"], "|", f.get("help", ""))
        walk(op, f.get("fields", []), path + f["name"] + ".")
d = json.load(open("help.json"))
for o in d["operations"]: walk(o["op"], o["fields"])
walk("(any element)", d["commonElementFields"])
'
```

Give a callback `make` and `release` when it takes parameters: `make`
receives the document's `params` (and the element's resolved fields) at
each realization and returns an instance; refuse bad parameters there.
A document then names it as `"formula": {"callback": "name", "params": {...}}`.

## A worked prototype: a backdrop field

A band of light that travels down the view once a period: a formula of
position and time, so a `backdrop-field` provider. This was compiled
against an installed SDK and run; the parts that matter:

```c
#include <argand/backdrop.h>
#include <argand/numeric.h>
#include <argand/scene.h>
#include <argand/scene_spatial.h>
#include <stdlib.h>

typedef struct ScanBand { double period_s; ArgandRgba paper, ink; } ScanBand;

static ArgandResult band_scalar(void *user, const ArgandBackdropView *view, ArgandBackdropSample at, double *out)
{
    const ScanBand *b = user;
    const double rows = view->size.rows ? view->size.rows : 1;
    double phase = (double)view->time / 1e6 / b->period_s;      /* time from the caller */
    phase -= (double)(int64_t)phase;
    const double d = (at.y + at.height * .5) / rows - phase;
    *out = argand_exp(-d * d * 400);                                 /* bundled math from the start */
    return ARGAND_RESULT_OK;
}

static ArgandResult band_color(void *user, const ArgandBackdropView *view, double v, ArgandRgba *out)
{
    (void)view;
    const ScanBand *b = user;
    *out = (ArgandRgba){(uint8_t)(b->paper.red + (b->ink.red - b->paper.red) * v + .5),
                    (uint8_t)(b->paper.green + (b->ink.green - b->paper.green) * v + .5),
                    (uint8_t)(b->paper.blue + (b->ink.blue - b->paper.blue) * v + .5), 255};
    return ARGAND_RESULT_OK;
}

static ArgandResult band_make(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user; (void)element;
    ScanBand *b = malloc(sizeof *b);
    if (!b) return ARGAND_RESULT_ALLOCATION_FAILED;
    *b = (ScanBand){.period_s = 4, .paper = {0x0c, 0x0d, 0x16, 255}, .ink = {0x2a, 0x4b, 0x52, 255}};
    const uint32_t p = params ? argand_json_field(params, at, "periodSeconds") : ARGAND_JSON_NONE;
    if (p != ARGAND_JSON_NONE) b->period_s = argand_json_token(params, p)->number;
    if (!(b->period_s >= .1 && b->period_s <= 3600)) { free(b); return ARGAND_RESULT_OUT_OF_RANGE; }   /* refuse */
    *instance = b;
    return ARGAND_RESULT_OK;
}

static void band_release(void *user, void *instance) { (void)user; free(instance); }

static ArgandResult band_provide(void *instance, void *record)
{
    ArgandBackdropField *field = record;          /* grid, sampling and average stay the document's */
    field->scalar = band_scalar;
    field->color = band_color;
    field->user = instance;
    return ARGAND_RESULT_OK;
}

/* after argand_scene_register_stock and argand_scene_register_spatial: */
static const ArgandSceneCallback band = {
    .name = "scan-band", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))band_provide,
    .signature = "backdrop-field", .make = band_make, .release = band_release,
    .help = "A band of light travelling down the view: params {periodSeconds}."};
/* argand_scene_register_callback(scene, &band); */
```

The document names it where a stock sky would go:

```json
[{"op": "backdrop", "id": "bg", "frameUs": 16666,
  "layers": [{"kind": "field", "field": {"formula": {"callback": "scan-band", "params": {"periodSeconds": 3}},
                                         "grid": "half-block"}}],
  "view": {"background": "#0c0d16"}}]
```

Build it like any program on the SDK (`find_package(Argand)`, link
`Argand::spatial`), send the document with `argand_scene_command`, then
`argand_scene_advance` and `argand_scene_render`. Observed: at 60x12, 480 of 720
cells differ between 0.5 s and 1.5 s; `"periodSeconds": 0` is refused as
`element bg.formula: Callback rejected its parameters`, and a misspelt
name as `$[0].layers[0].field.formula: No registered callback of this kind`.

Argand Stage's three formulas are stock callbacks of the scene
(`src/scene_formulas.c`): `argand-weave` is `panel-content`,
`argand-sway` a `panel-mesh` provider and `argand-tide` a
`subcell-sample` formula; `--help-doc` lists them with `"stock": true`.

## Proving it

Before it goes anywhere near `src/`:

- Dump its frames from your program in the runner's format (`x y scalar
  fg bg`, tab-separated) so `tools/render/cells2png.py` draws them, at
  80x24, 120x36 and 200x56 and at several times, and look.
- Change each parameter and confirm the frame changes; give each a bad
  value and confirm it is refused.
- Put it under text you care about and check legibility at its worst time.
- Note what it costs: its area, its cadence, its work per sample.

## Moving it into the SDK

1. Keep the prototype program and its documents. Dump the frames it draws
   (several times, several sizes) and keep the files.
2. Add the formula as a stock name (path A or B in
   [writing-one.md](writing-one.md)). For a field like this one, a new sky
   style whose scalar and colour are the prototype's.
3. Change the document from `"formula": {"callback": "scan-band", ...}` to
   the stock name and its options, run the same program on it, dump the
   same frames and `cmp` them with the kept files. They must be identical;
   if they are not, the move changed arithmetic (a libm call, an operation
   order, FMA contraction).
4. Delete the callback from the application. The SDK's test now carries
   the comparison of the scene field against the C call.
