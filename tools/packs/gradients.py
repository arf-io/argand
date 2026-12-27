"""The gradients pack (packs/gradients.json), called from make_packs.py.

Fills and text of `gradient-fill` and `gradient-text` (docs/areas/gradients.md):
the four targets, the four shapes, one entry for each family of characters that
can draw inside a cell, and fills for a terminal that has 256 colours, sixteen
or none. Every fill can also be given, with `place` and `target`, to a
gradient-fill that is already on the screen.
"""

SIZE = (60, 16)
STACK = {"growColumns": True, "growRows": True}
SHOWN = {"depth": {"default": "terminal", "help": "The colours it mixes: terminal (what the terminal shows), truecolor, xterm256, ansi16 or mono."}}
DOWN = {"rows": {"default": 16, "help": "How many rows down the last colour is."}}
OPAL = ["$ink", "$deep", "$a", "$e"]
SUNSET = [(0, "$ink"), (0.45, "$a"), (0.75, "$d"), (1, "$bright")]


def stops(colors):
    """Colours spread evenly, or (position, colour) pairs."""
    pairs = colors if isinstance(colors[0], tuple) else [(i / (len(colors) - 1), c) for i, c in enumerate(colors)]
    return [{"position": round(at, 6), "color": color} for at, color in pairs]


def bars(colors):
    """Hard edges: each colour from one place to the next."""
    n = len(colors)
    return stops([(at / n, c) for i, c in enumerate(colors) for at in (i, i + 1)])


def moving(period_s, distance):
    """A line that travels `distance` cells to the right every `period_s` seconds."""
    def at(minimum):
        return {"expression": {"wave": {"shape": "saw", "periodUs": int(period_s * 1e6), "min": minimum, "max": minimum + distance}}}
    return {"from": [at(0), 0], "to": [at(distance), 0]}


# Families of characters that draw inside a cell: name -> (title, what it can draw, glyphs).
FAMILIES = {
    "half-blocks": ("Half blocks", "Two halves to a cell, one over the other. Nearly every font has them.", ["half-blocks"]),
    "quadrants": ("Quadrants", "Four quarters to a cell. Most fonts have them.", ["quadrants"]),
    "eighths": ("Eighth blocks", "An edge at any of eight heights, for lines that lie nearly flat.", ["eighths"]),
    "sextants": ("Sextants", "Six parts to a cell (Unicode 13).", ["sextants"]),
    "wedges": ("Wedges", "Edges at an angle (Unicode 13), which follow a slanted line.", ["wedges"]),
    "octants": ("Octants", "Eight parts to a cell (Unicode 16).", ["octants"]),
    "shades": ("Shades", "Shapes, and the shade blocks where two colours should mix.", ["shades"]),
    "dots": ("Glowing dots", "Braille dots lit by the gradient over a dim copy of it.", ["glow"]),
}

# Fills for a terminal of fewer colours: name -> (title, description, depth, glyphs).
FEWER = {
    "sixteen-shades": ("Sixteen colours in shades", "The sixteen colours of an old terminal, mixed with shade blocks.", "ansi16", ["shades", "quadrants"]),
    "sixteen-dots": ("Sixteen colours in dots", "The sixteen colours of an old terminal, mixed with braille dots.", "ansi16", ["braille"]),
    "sixteen-eighths": ("Sixteen colours in eighths", "The sixteen colours of an old terminal, mixed with blocks of an eighth of a cell.", "ansi16", ["eighths"]),
    "two-hundred-and-fifty-six": ("256 colours", "The 256 colours that nearly every terminal has, mixed so that the steps between them are hard to find.", "xterm256", None),
}


def build(el, component):
    out = []

    def fill(name, title, description, params=None, **fields):
        out.append(component(name, title, description, SIZE, [el("gradient-fill", "$id", **fields)],
                             **({"params": params} if params else {}), targets={"gradient-fill": fields}))

    fill("sunset", "Sunset", "Four colours from the top to the bottom, one to a row.", params=DOWN,
         stops=stops(SUNSET), target="background", to=[0, "$(rows)"])
    fill("sunset-fine", "Fine sunset", "The sunset at eight steps to a row, drawn with characters.", params={**DOWN, **SHOWN},
         stops=stops(SUNSET), target="cell", to=[0, "$(rows)"], depth="$(depth)")
    fill("across", "Across", "Four colours from the left to the right.", stops=stops(OPAL), target="background")
    fill("silk", "Silk", "Bands of light that travel to the right and never end.",
         params={"rows": {"default": 12, "help": "How far the bands lean, in rows."}},
         stops=stops(["$deep", "$a", "$b", "$deep"]), target="background", address="repeat",
         **{"from": moving(9, 48)["from"], "to": [moving(9, 48)["to"][0], "$(rows)"]})
    fill("glow", "Glow", "Light from the middle, in circles.", params=SHOWN, shape="radial",
         stops=stops([(0, "$bright"), (0.25, "$d"), (0.6, "$a"), (1, "$ink")]), target="cell", depth="$(depth)")
    fill("rings", "Rings", "Circles with sharp edges that widen from the middle.", params=SHOWN, shape="radial", address="repeat",
         stops=bars(["$raised", "$a", "$deep", "$b"]), target="cell", depth="$(depth)",
         **{"from": [30, 8], "to": [44, 8]})
    fill("wheel", "Colour wheel", "The palette's five colours around a point, by way of the hues between them.", params=SHOWN, shape="conic",
         stops=stops(["$a", "$b", "$c", "$d", "$e", "$a"]), interpolation={"space": "oklch", "gamut": "reduce-chroma"}, target="cell",
         depth="$(depth)")
    fill("facets", "Facets", "Diamonds inside diamonds, back and forth.", params=SHOWN, shape="diamond", address="reflect",
         stops=stops(["$ink", "$c", "$e"]), target="cell", depth="$(depth)", **{"from": [30, 8], "to": [42, 8]})
    fill("stripes", "Stripes", "Slanted stripes whose edges run through the cells.", params=SHOWN, address="repeat",
         stops=bars(["$a", "$b", "$c", "$d", "$e"]), target="cell", depth="$(depth)", **{"from": [0, 0], "to": [26, 6]})

    text = "Tide tables, lamp oil, rope by the fathom, and one good chair by the window. "
    page = {"text": {"default": text * 4, "help": "What is written beneath the gradient."}}
    beneath = el("label", "$id-text", "$id", text="$(text)", wrap="word", foreground="$text", background="$ink")
    out.append(component("ink", "Inked page", "A page of text whose letters take the gradient; the ground stays as it was.", SIZE,
                         [el("box", "$id", kind="stack", item=STACK), beneath,
                          el("gradient-fill", "$id-ink", "$id", hitTestable=False, stops=stops(["$c", "$e", "$d"]), target="foreground")], params=page))
    out.append(component("ink-and-ground", "Ink and ground", "One gradient on the letters and another beneath them.", SIZE,
                         [el("box", "$id", kind="stack", item=STACK), beneath,
                          el("gradient-fill", "$id-both", "$id", hitTestable=False, stops=stops(["$bright", "$d"]), target="both",
                             background={"stops": stops(["$deep", "$raised", "$ink"])})], params=page))

    veil = {"stops": stops(["$a", "$a/00"]), "target": "background"}
    out.append(component("veil", "Veil", "A colour that thins to nothing over what is there; the words stay.", SIZE,
                         [el("box", "$id", kind="stack", item=STACK), beneath, el("gradient-fill", "$id-veil", "$id", hitTestable=False, **veil)],
                         params=page, targets={"gradient-fill": veil}))

    for name, (title, description, glyphs) in FAMILIES.items():
        fill(f"edges-{name}", title, description, stops=bars(["$deep", "$a", "$raised", "$e"]), address="repeat", target="cell",
             glyphs=glyphs, depth="truecolor", **{"from": [0, 0], "to": [40, 9]})
    for name, (title, description, depth, glyphs) in FEWER.items():
        fill(name, title, description, stops=stops(OPAL), target="cell", depth=depth, **({"glyphs": glyphs} if glyphs else {}))
    # Without colours nothing is left of a palette but its light, so the same run stands above it in colour.
    without = {"stops": stops(OPAL), "target": "cell", "depth": "mono"}
    out.append(component("no-colour", "With and without colour", "One run of colours, and below it what is left on a terminal without any: light and dark, as shades.", SIZE,
                         [el("box", "$id", kind="column", item=STACK), el("gradient-fill", "$id-with", "$id", stops=stops(OPAL), target="cell"),
                          el("gradient-fill", "$id-without", "$id", **without)], targets={"gradient-fill": without}))

    words = {"text": {"default": "The lamp is lit and the kettle is on", "help": "The line."}}
    line = (44, 1)
    out.append(component("headline", "Headline", "A line whose letters run from one colour to the next.", line,
                         [el("gradient-text", "$id", text="$(text)", stops=stops(["$c", "$e", "$d"]), bold=True)], params=words))
    out.append(component("headline-moving", "Moving headline", "A line with a light that passes along the letters.", line,
                         [el("gradient-text", "$id", text="$(text)", stops=stops(["$dim", "$bright", "$dim"]), address="repeat", **moving(4, 40))], params=words))
    out.append(component("headline-hues", "Every hue", "A line that goes through all the hues.", line,
                         [el("gradient-text", "$id", text="$(text)", bold=True,
                             stops=stops([{"space": "oklch", "channels": [0.8, 0.13, h], "alpha": 1} for h in (20, 140, 260, 340)]),
                             interpolation={"space": "oklch", "hue": "increasing"})], params=words))
    out.append(component("headline-sixteen", "Headline in sixteen colours", "A line in colours an old terminal has, one after the other, so that it looks the same there.", line,
                         [el("gradient-text", "$id", text="$(text)", bold=True, stops=bars(["#55ffff", "#5555ff", "#ff55ff"]))], params=words))
    out.append(component("banner", "Banner", "Words over a gradient of their own.", (44, 3),
                         [el("gradient-text", "$id", text="$(text)", align="center", stops=stops(["$bright", "$d"]),
                             under={"stops": stops(["$ink", "$a", "$ink"]), "target": "cell", "depth": "$(depth)"}, bold=True)],
                         params={"text": {"default": "\n  Last boat at half past nine  ", "help": "The words; the empty line above keeps them in the middle row."}, **SHOWN}))
    return out
