"""The glass pack (packs/glass.json), called from make_packs.py.

Panes of `glass-panel` (docs/areas/gradients.md, Glass): what lies beneath is
tinted, blurred or moved aside inside the cells, by the blend that chooses each
character again. A pane stands alone, to lay over what is on the screen; its
glass can also be given, with `place` and `target`, to a glass-panel that is
already there. The last entries show glass over something of their own.
"""

STACK = {"growColumns": True, "growRows": True}
PANE = (30, 8)
ROUND = {"framed": True, "glyphs": {"style": "rounded"}}


def slow(low, high, period_s):
    """A number that goes from one value to another and back."""
    return {"expression": {"wave": {"shape": "sine", "periodUs": int(period_s * 1e6), "min": low, "max": high}}}


# A pane of its own: name -> (title, description, fields).
PANES = {
    "tinted": ("Tinted pane", "Coloured glass. Letters beneath it stay to be read.",
               {"tint": "$a/55", **ROUND, "border": {"foreground": "$a"}}),
    "frosted": ("Frosted pane", "Frosted glass: colours come through softly, letters do not.",
                {"tint": "$raised/99", "frost": 2, **ROUND, "border": {"foreground": "$line"}}),
    "smoked": ("Smoked pane", "Dark glass that quiets what is beneath it.",
               {"tint": "$ink/b0", "frost": 0.6, **ROUND, "border": {"foreground": "$faint"}}),
    "milk": ("Milk glass", "Pale and strongly frosted, for words in a dark ink.",
             {"tint": "$bright/c0", "frost": 4}),
    "thick": ("Thick glass", "What lies beneath is seen moved aside, by a part of a cell.",
              {"tint": "$c/33", "refraction": {"x": 1.5, "y": 0.5}, **ROUND, "border": {"foreground": "$c"}}),
    "breathing": ("Breathing glass", "Frost that comes and goes, slowly.",
                  {"tint": "$deep/88", "frost": slow(0, 5, 9), **ROUND, "border": {"foreground": "$line"}}),
    "whole-cells": ("Glass by whole cells", "The tint of a terminal without small characters: every character stays, only its colours change.",
                    {"tint": "$b/66", "composite": {"method": "channels"}, **ROUND, "border": {"foreground": "$b"}}),
}


def build(el, component):
    out = []
    for name, (title, description, fields) in PANES.items():
        out.append(component(name, title, description, PANE, [el("glass-panel", "$id", **fields)], targets={"glass-panel": fields}))

    said = {"text": {"default": "Boat leaves at half past nine", "help": "What the glass says."}}
    out.append(component("caption", "Frosted caption", "A line on a strip of frosted glass.", (34, 1),
                         [el("glass-panel", "$id", tint="$deep/aa", frost=1.5, padding={"left": 2, "right": 2}),
                          el("label", "$id-text", "$id", text="$(text)", foreground="$bright")], params=said))

    # A picture that reaches into the cells, for glass to lie on.
    def picture(ident, parent):
        return el("gradient-fill", ident, parent, shape="diamond", address="reflect", target="cell",
                  stops=[{"position": 0, "color": "$ink"}, {"position": 0.5, "color": "$a"}, {"position": 1, "color": "$d"}],
                  **{"from": [18, 6], "to": [30, 6]})

    page = "Tide tables, lamp oil, rope by the fathom, and one good chair by the window. " * 4
    asked = {"question": {"default": "Leave without saving?", "help": "What the card asks."},
             "page": {"default": page, "help": "What is written beneath the card."}}
    out.append(component("modal", "Frosted modal", "A card of frosted glass over a page that goes on beneath it.", (48, 13),
                         [el("modal-stack", "$id", settle=True),
                          el("label", "$id-page", "$id", text="$(page)", wrap="word", foreground="$dim", background="$deep"),
                          el("modal-layer", "$id-layer", "$id", bounds={"x": 8, "y": 3, "columns": 32, "rows": 6}, dismissible=True),
                          el("glass-panel", "$id-card", "$id-layer", tint="$raised/a0", frost=2, padding={"left": 2, "top": 1, "right": 2, "bottom": 1},
                             title={"text": " CONFIRM ", "style": {"foreground": "$bright"}}, border={"foreground": "$c"}, **ROUND),
                          el("label", "$id-text", "$id-card", text="$(question)", foreground="$bright")], params=asked))
    out.append(component("overlay", "Tinted overlay", "A tint over a picture that sways beneath it and keeps its shape inside the cells.", (36, 12),
                         [el("box", "$id", kind="stack", item=STACK), picture("$id-picture", "$id"),
                          el("glass-panel", "$id-glass", "$id", hitTestable=False, tint="$deep/77", refraction={"x": slow(-1.5, 1.5, 8), "y": 0})]))
    out.append(component("window", "Window of glass", "A window whose ground is glass, over a picture.", (36, 12),
                         [el("box", "$id", kind="stack", item=STACK), picture("$id-picture", "$id"),
                          el("box", "$id-room", "$id", kind="stack", padding={"left": 5, "top": 2, "right": 5, "bottom": 2}, item=STACK),
                          el("glass-panel", "$id-glass", "$id-room", tint="$ink/88", frost=1, title={"text": " HARBOUR ", "style": {"foreground": "$bright"}},
                             border={"foreground": "$e"}, padding={"left": 2, "top": 1, "right": 2, "bottom": 1}, **ROUND),
                          el("label", "$id-text", "$id-glass", text="$(text)", wrap="word", foreground="$bright")], params=said))
    return out
