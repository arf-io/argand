# Colour

## Roles, not colours

A page palette (`<argand/page_palette.h>`) is sixteen colours, each
with a job:

| Role | Its job |
|---|---|
| `ink` | the ground of the whole screen |
| `deep` | a panel resting on the ground |
| `raised` | something lifted off a panel: a selected row, a card, a bar's track |
| `line` | hairlines: frames, rules, the unlit part of a bar |
| `faint` `dim` `text` `bright` | four weights of type: furniture, labels, content, the one thing that matters |
| `a` `b` `c` `d` `e` | five accents, in order |
| `good` `warn` `bad` | state |

Nine palettes ship (`argand_page_palette_count`, `argand_page_palette_get`). A
screen that uses only one palette's colours can be redrawn in another,
role for role: `argand_page_palette_recolor` rewrites every `#rrggbb` in a
piece of text that is a role of one palette as the same role of another.
It takes the two palettes as records, so a palette of your own, sixteen
colours in the same order, works the same way. A colour that is not a
role is left as it is, and a colour written as a number is never
recoloured: write a colour as a number when it must not change.

To show a running screen in another palette, give its tree a colour map:
`argand_color_map_story(NULL, &from, &to, &map)` and
`argand_tree_set_color_map(tree, map)`. Nothing is rebuilt, so what a person
typed stays, and colours between two roles follow both. Mark what must keep
its colours (swatches, a picture) with `"ownColors": true` on the element.
`argand_tree_set_glyph_style` is the same idea for shapes: half blocks,
quadrants, sextants, octants, wedges, braille or the finest fit for
everything that is sampled. In a scene, the shade op's `recolor` maps one
region. Apply both when the person asks for them, and keep their choice.

For one colour running into another, use `gradient-fill` (behind text, on it
with `"target": "foreground"`, or drawn inside the cells with `"target":
"cell"`) and `gradient-text` for a line of letters. Give `stops` as roles, and
a role with alpha to let the screen through. Put a `gradient-fill` in a `box`
of kind `stack`, before what stands on it (docs/areas/gradients.md).

For a panel that lets the screen through, use `glass-panel` with a `tint` that
has alpha, `frost` when words stand on it, and put it after what lies behind it.

To let a person choose a colour, place `{"op": "color-picker"}`
(`<argand/color_picker.h>`, docs/areas/widgets-and-prompts.md). Do not
build one from bars.

In a component pack, write roles as tokens (`"$dim"`, `"$a"`,
`"$deep/c0"` for a role with alpha) and `place` resolves them.

## Using the weights and accents

- Large areas stay at `ink` and `deep`. Frames are `line`, never bright.
- `dim` for a label, `text` for its value, `bright` for the one value on
  the screen that matters most. If everything is bright, nothing is.
- One accent means one thing across the whole screen: this colour is
  received bytes, that one is sent. At most three accents in view.
- `good`, `warn` and `bad` are for state only. A number turns `warn`
  when it crosses a line; decoration never does.
- Check a screen in a light palette if you support one. Roles make it
  possible; only looking tells you it reads.

## Transparency and glass

An absent background is transparent. A colour with alpha (`"#0a1921cc"`)
mixes over what lies beneath, so a panel filled that way is glass over a
moving ground:

```json
{"op": "paint", "id": "haze", "kind": "palette",
 "field": {"pattern": "aurora", "scaleX": 100, "scaleY": 34, "rotation": "swing", "rotationPeriodUs": 30000000, "swingDegrees": 16},
 "palette": {"colors": ["#061118", "#08161e", "#0a1921", "#061118"], "address": "reflect"}},
{"op": "material", "id": "haze-mat", "fill": "haze", "repaintUs": 16666},
{"op": "panel", "id": "screen", "fill": "#061118", "material": "haze-mat"}
```

That is the ground of Tidewatch and of
[../examples/area-chart.json](../examples/area-chart.json): the darkest
roles of the palette turning slowly, with panels of `deep` at about 80%
over it. Keep such a ground within the darkest two or three roles, or
text over it stops being readable.

## Fewer colours

Not every terminal shows 24-bit colour. A `color-reduction` element
shows the whole frame as a 16-colour or 256-colour terminal would
(`"reduction": "ansi16"` or `"xterm256"`), or in a list of `colors` of
your own, for as long as it exists. Use it to see what a reduced
terminal will show before a person does; the host chooses the real
reduction from what the terminal reports
([argand-hosts](../../argand-hosts/SKILL.md)).
