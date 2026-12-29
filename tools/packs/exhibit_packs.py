"""The Gallery exhibits as component packs (docs/PACKS.md, "Exhibit packs").

make_packs.py calls documents() and writes one pack per exhibit in
apps/exhibits/ORDER, named exhibit-<id> and stored as packs/exhibit_<id>.json
(a C symbol cannot hold a hyphen, and Argand Stage embeds a pack by its file
name). Every component is cut from the exhibit's own scene.json:

  whole-*    the whole screen
  section-*  one region of it, with everything inside
  piece-*    one element (or one element with the resources it uses)

A component is one subtree of the exhibit with its resources, its ids
rewritten under $id, its colours written as page palette roles, and the
changes that let it run without the exhibit's feed.c (a still or a moving
value in place of data the feed sends, a stock effect in place of a formula
only the feed registers). The format has no "part of" member, so the
description says it: "Part of: whole-screen > section-board." and
"Element: board." The checks (verify) read those two sentences back and
test them against scene.json.
"""

import copy
import json
import math
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
EXHIBITS = ROOT / "apps" / "exhibits"
VERSION = "1.0.0"
ROLES = ["ink", "deep", "raised", "line", "faint", "dim", "text", "bright", "a", "b", "c", "d", "e", "good", "warn", "bad"]
RESOURCE_OPS = {"paint", "mesh", "material", "image"}
DROPPED_OPS = {"focus"}
REF_KEYS = {"fill", "material", "fillPaint", "inkPaint", "mesh", "image", "texture"}
DESCRIPTION_MAX = 390  # Argand Stage keeps 400 bytes of a description


def palettes():
    source = (ROOT / "src" / "page_palette.c").read_text(encoding="utf-8")
    table = {}
    for name, body in re.findall(r'\{"(\w+)", "[^"]*", "[^"]*",\s*\{([^}]*)\}\}', source):
        values = [int(v, 16) for v in re.findall(r"0x([0-9a-f]{6})", body)]
        assert len(values) == 16, name
        table[name] = {f"#{v:06x}": ROLES[i] for i, v in enumerate(values)}
    return table


PALETTES = palettes()


# ---- data the feed would send, as still or moving values ------------------

def series(count, low, high, seed, drift=0.12):
    """A smooth deterministic walk, one decimal, from integer arithmetic only."""
    state, value, out = seed, (low + high) / 2, []
    for _ in range(count):
        state = (state * 1103515245 + 12345) & 0x7FFFFFFF
        value += ((state >> 8) % 2001 - 1000) / 1000 * (high - low) * drift
        value = min(high, max(low, value))
        out.append(round(value, 1))
    return out


def wave(minimum, maximum, period_s, shape="sine", phase=0.0):
    return {"expression": {"wave": {"shape": shape, "periodUs": int(period_s * 1e6), "min": minimum, "max": maximum, "phase": phase}}}


def rounded(expression):
    return {"expression": {"round": expression["expression"]}}


def floored(expression):
    return {"expression": {"floor": expression["expression"]}}


def track(keys, repeat="loop"):
    return {"expression": {"track": {"keys": [{"atUs": int(t * 1e6), "value": v, **({"easing": e} if e else {})} for t, v, e in keys],
                                     "repeat": repeat}}}


def line_data(values):
    return [{"x": i, "y": v} for i, v in enumerate(values)]


def bar_data(values):
    return [{"y": v} for v in values]


def centred(values):
    n = len(values)
    return [{"x": round((i + 0.5) / n, 4), "y": v} for i, v in enumerate(values)]


def live_bars(count, low, high, seed, slow=1.0):
    """Bars at 1/n centres whose heights move, each at its own pace (a plot sample may be an expression)."""
    state, out = seed, []
    for i in range(count):
        state = (state * 1103515245 + 12345) & 0x7FFFFFFF
        top = round(low + (high - low) * (0.45 + 0.55 * ((state >> 8) % 1000) / 1000), 3)
        bottom = round(low + (top - low) * (0.15 + 0.4 * ((state >> 4) % 100) / 100), 3)
        period = round((1.1 + ((state >> 12) % 7) * 0.35) * slow, 2)
        out.append({"x": round((i + 0.5) / count, 4), "y": wave(bottom, top, period, phase=round(i * 0.13, 2))})
    return out


def moving_samples(command):
    """The exhibit's own bars, each sample's height moving about its value."""
    for i, sample in enumerate(command["data"]):
        y = sample["y"]
        sample["y"] = wave(round(y * 0.55, 2), round(y * 1.3, 2), 3 + i % 4, phase=round(i * 0.17, 2))
    return command


def knot_obj():
    """A trefoil knot tube in a grey run; the entry tints it with a palette role."""
    rings, sides = 60, 8
    grey = [0.62, 0.82, 1.0, 0.74]
    lines = []
    for i in range(rings):
        t = 2 * math.pi * i / rings
        p = [math.sin(t) + 2 * math.sin(2 * t), math.cos(t) - 2 * math.cos(2 * t), -math.sin(3 * t)]
        d1 = [math.cos(t) + 4 * math.cos(2 * t), -math.sin(t) + 4 * math.sin(2 * t), -3 * math.cos(3 * t)]
        d2 = [-math.sin(t) - 8 * math.sin(2 * t), -math.cos(t) + 8 * math.cos(2 * t), 9 * math.sin(3 * t)]
        l1 = math.sqrt(sum(x * x for x in d1))
        d1 = [x / l1 for x in d1]
        along = sum(a * b for a, b in zip(d2, d1))
        d2 = [a - along * b for a, b in zip(d2, d1)]
        l2 = math.sqrt(sum(x * x for x in d2))
        d2 = [x / l2 for x in d2]
        b = [d1[1] * d2[2] - d1[2] * d2[1], d1[2] * d2[0] - d1[0] * d2[2], d1[0] * d2[1] - d1[1] * d2[0]]
        radius = 0.34 + 0.07 * math.sin(3 * t + 0.8)
        u = 4.0 * i / rings
        s0 = int(u) % 4
        f = u - math.floor(u)
        e = f * f * (3 - 2 * f)
        level = grey[s0] + (grey[(s0 + 1) % 4] - grey[s0]) * e
        for j in range(sides):
            phi = 2 * math.pi * j / sides
            v = [p[k] + radius * (math.cos(phi) * d2[k] + math.sin(phi) * b[k]) for k in range(3)]
            lines.append(("v %.3f %.3f %.3f %.2f %.2f %.2f" % (v[0], v[1], v[2], level, level, level)).replace("-0.000", "0.000"))
    for i in range(rings):
        for j in range(sides):
            i2, j2 = (i + 1) % rings, (j + 1) % sides
            lines.append("f %d %d %d %d" % (i * sides + j + 1, i2 * sides + j + 1, i2 * sides + j2 + 1, i * sides + j2 + 1))
    return "\n".join(lines) + "\n", rings * sides


# ---- the exhibits ---------------------------------------------------------

def entry(kind, name, title, root, parent, size, text, only=False, params=None, bind=None, patch=None, rules=None):
    return {"kind": kind, "name": name, "title": title, "root": root, "parent": parent, "size": size, "text": text,
            "only": only, "params": params or {}, "bind": bind or [], "patch": patch or {}, "rules": rules or []}


def whole(root, size, text, title="The whole screen"):
    return entry("whole", "screen", title, root, None, size, text)


def section(name, title, root, parent, size, text, **kw):
    return entry("section", name, title, root, parent, size, text, **kw)


def piece(name, title, root, parent, size, text, **kw):
    return entry("piece", name, title, root, parent, size, text, **kw)


W = "whole-screen"


def bar_values(count, values):
    return {f"bar{i}": {"value": rounded(wave(max(0, v - 12), min(100, v + 12), 5 + i % 4 * 2, phase=0.11 * i))} for i, v in enumerate(values)}


def signal():
    return dict(
        title="Signal desk", story="desert",
        still={"lat": {"value": rounded(wave(1100, 1420, 7))}, "bars": moving_samples,
               "load": {"value": rounded(wave(40, 86, 9))}, "hint": {"text": "capacity"}},
        drop=[], entries=[
            whole("screen", (120, 36), "The signal desk: a line chart, a latency readout, channel bars and a capacity bar over a slow aurora haze."),
            section("header", "Header", "head", W, (114, 1), "The title and the live state, in one row."),
            section("throughput-panel", "Throughput panel", "wave-panel", W, (76, 30), "A framed panel holding the throughput line chart."),
            section("readouts", "Readout column", "side", W, (36, 30), "The latency panel over the channels panel."),
            section("latency-panel", "Latency panel", "lat-panel", "section-readouts", (36, 9), "A framed panel with a large latency number in braille segments."),
            section("channels-panel", "Channels panel", "bars-panel", "section-readouts", (36, 20), "A framed panel with six coloured channel bars."),
            section("footer", "Footer", "foot", W, (114, 1), "A capacity bar and its hint."),
            piece("aurora-ground", "Aurora ground", "screen", W, (60, 18), "The slow aurora haze alone: a panel on a moving palette material, with no opaque fill over it.", only=True, patch={"screen": {"fill": None}}),
            piece("title", "Title", "title", "section-header", (30, 1), "The letter-spaced title.",
                  bind=[("text", "title", "text")], params={"text": ("S I G N A L   D E S K", "The title.")}),
            piece("state", "State line", "state", "section-header", (24, 1), "The live state line, in the story's orange.",
                  bind=[("text", "state", "text")], params={"text": ("live · 6 channels", "The state.")}),
            piece("panel-frame", "Translucent frame", "wave-panel", "section-throughput-panel", (40, 10),
                  "A rounded frame in the line colour with a small-capitals title, over a translucent fill.", only=True,
                  bind=[("title", "wave-panel", "title.text")], params={"title": (" THROUGHPUT ", "The title on the frame.")}),
            piece("throughput-plot", "Throughput line chart", "wave", "section-throughput-panel", (60, 14),
                  "A braille line chart that scales itself to its data, in orange."),
            piece("latency-digits", "Latency number", "lat", "section-latency-panel", (24, 5),
                  "A large number in braille segments that wanders between two latencies."),
            piece("channel-bars", "Channel bars", "bars", "section-channels-panel", (30, 12),
                  "Six half-block bars, each in its own accent."),
            piece("capacity-bar", "Capacity bar", "load", "section-footer", (40, 1),
                  "A bar in eighths that breathes between two loads.",
                  bind=[("value", "load", "value")], params={"value": (rounded(wave(40, 86, 9)), "The value, 0 to 100, or an expression.")}),
        ])


def writing():
    return dict(
        title="Writing room", story="pearl",
        still={"hint": {"text": "type in the draft   tab moves between the buttons"}, "counts": {"text": "42 words  ·  draft 1"},
               "set": {"text": "The harbour lights came on one by one. Somewhere a radio was playing low, and the water carried it from quay to quay until the whole bay hummed."}},
        drop=[], entries=[
            whole("screen", (120, 36), "The writing room: a drafting prompt on a moving paper, a reader that sets the text in type, and two buttons, over a plasma backdrop."),
            section("header", "Header", "head", W, (114, 1), "The room's title and its word count."),
            section("draft-panel", "Draft panel", "desk", W, (56, 28), "A framed panel holding the drafting prompt, with its paper and its ink."),
            section("reader-panel", "Reader panel", "reader", W, (56, 28), "A framed panel where the draft is set in type, arriving by a stock transition."),
            section("buttons", "Buttons row", "foot", W, (114, 1), "The two buttons and their hint."),
            piece("title", "Title", "title", "section-header", (30, 1), "The letter-spaced title.",
                  bind=[("text", "title", "text")], params={"text": ("W R I T I N G   R O O M", "The title.")}),
            piece("plasma-backdrop", "Plasma backdrop", "outside", W, (80, 10), "A plasma stage in the story's pale accents, as the room's window onto the night."),
            piece("draft-prompt", "Drafting prompt", "draft", "section-draft-panel", (52, 12),
                  "A multi-line prompt on a moving paper, its ink turning hue by hue, with twinkling stars, a breathing caret and a burst when text is pasted."),
            piece("reader-text", "Ink-tide text", "set", "section-reader-panel", (50, 8),
                  "Text set in type with the stock ink-tide transition.",
                  patch={"set": {"layout": {"wrap": "word", "columns": {"max": 46, "bounded": True}, "rows": {"max": 8, "bounded": True}}}},
                  bind=[("text", "set", "text")], params={"text": ("The harbour lights came on one by one. Somewhere a radio was playing low, and the water carried it from quay to quay until the whole bay hummed.", "The text.")}),
            piece("set-button", "Set-in-type button", "typeset", "section-buttons", (14, 1), "A button with a bright focus look.",
                  bind=[("label", "typeset", "label")], params={"label": ("set in type", "The label.")}),
            piece("word-count", "Word count", "counts", "section-header", (30, 1), "A right-aligned count line.",
                  bind=[("text", "counts", "text")], params={"text": ("42 words  ·  draft 1", "The text.")}),
        ])


def prompts():
    return dict(
        title="Prompt materials", story="desert",
        still={"line": {"text": "Warm black under a sparse field of mixed glyph stars."}, "hint": {"text": "tab moves between the list and the prompt"}, "stage": {"lookOptions": {"palette": ["$a", "$b", "$c", "$d", "$e"], "base": "$ink", "foreground": "$text", "starPalette": ["$bright", "$c", "$e"]}}},
        drop=[], entries=[
            whole("screen", (120, 36), "The prompt materials catalogue: a list of the sixteen stock looks, its record, and a prompt drawn in the chosen look under an animated name."),
            section("header", "Header", "head", W, (116, 1), "An animated title and a count."),
            section("materials-panel", "Materials panel", "list-panel", W, (26, 19), "A framed panel holding the list of the sixteen prompt looks."),
            section("record-card", "Record card", "card", W, (26, 12), "A framed card that records a look's effect, colour and cursor."),
            section("prompt-stage", "Prompt stage", "main", W, (88, 30), "The look's name and line, a prompt drawn in it, and the JSON that makes it."),
            piece("title", "Prism-stitch title", "title", "section-header", (34, 1), "A title that arrives by the stock prism-stitch transition.",
                  bind=[("text", "title", "text")], params={"text": ("P R O M P T   M A T E R I A L S", "The title.")}),
            piece("materials-list", "Materials list", "materials", "section-materials-panel", (24, 16),
                  "A list in dim type whose focused row brightens and whose picked row takes the accent, with a ▸ mark."),
            piece("look-name", "Look name", "name", "section-prompt-stage", (16, 2), "A name that arrives on a departure board.",
                  bind=[("text", "name", "text")], params={"text": ("black-creme", "The name.")}),
            piece("look-line", "Look description", "line", "section-prompt-stage", (70, 2), "A line that dissolves in from its ink.",
                  bind=[("text", "line", "text")], params={"text": ("Warm black under a sparse field of mixed glyph stars.", "The line.")}),
            piece("prompt", "Prompt in a look", "stage", "section-prompt-stage", (60, 8),
                  "A prompt drawn in one of the sixteen stock looks; change the look name to try the others.",
                  bind=[("look", "stage", "look")], params={"look": ("black-creme", "One of the sixteen stock prompt looks.")}),
            piece("code-line", "Code line", "code", "section-prompt-stage", (88, 2), "The JSON that makes the prompt, in the story's orange."),
            piece("record", "Record", "record", "section-record-card", (24, 6), "Six lines of facts in two columns."),
            piece("count", "Count", "count", "section-header", (24, 1), "A dim count line."),
        ])


def palettes_exhibit():
    # One row for each role of the palette the entry is placed in: the role's own colour as the row's ground, its name on it.
    still = {f"role-{r}": {"text": "  " + r, "background": "$" + r, "foreground": "$bright" if i < 5 else "$ink"} for i, r in enumerate(ROLES)}
    still["hint"] = {"text": "a list of palettes   a sample screen in the palette it is placed in"}
    still["p-title"] = {"text": "S A M P L E   S C R E E N"}
    still["preview"] = {"title": {"text": " A SAMPLE SCREEN ", "style": {"foreground": "$dim"}}}
    still["p-bars"] = moving_samples
    still["all"] = {"text": "velvet   tidal   copper   pearl   ember   moss   dusk   frost   desert"}
    return dict(
        title="Page palettes", story="velvet", still=still, drop=[], entries=[
            whole("screen", (120, 36), "The page palettes screen: a list of the nine palettes, the sixteen roles of one, and a small screen drawn in them."),
            section("header", "Header", "head", W, (114, 1), "An animated title and a count."),
            section("palette-list", "Palette list", "list-panel", W, (22, 12), "A framed panel listing the nine palettes."),
            section("role-list", "Role list", "roles-panel", W, (30, 20), "The sixteen roles of the page palette, each row on its own colour."),
            section("sample-screen", "Sample screen", "preview", W, (66, 20), "A small screen in the page's roles: a title, four weights of type, a number, bars, a bar and a status line."),
            section("every-palette", "Every palette", "all-panel", W, (114, 3), "A framed strip naming every palette."),
            section("sample-numbers", "Sample number and bars", "p-numbers", "section-sample-screen", (62, 5), "A segment number beside a bar chart."),
            piece("title", "Weft title", "title", "section-header", (30, 1), "A title that arrives by the stock weft-left transition.",
                  bind=[("text", "title", "text")], params={"text": ("P A G E   P A L E T T E S", "The title.")}),
            piece("palette-list", "Palette list", "palettes", "section-palette-list", (20, 10), "A list whose picked row takes the first accent."),
            piece("type-weights", "Four weights of type", "p-type", "section-sample-screen", (40, 4), "faint, dim, text and bright, one per line.", ),
            piece("sample-title", "Spaced title", "p-title", "section-sample-screen", (40, 1), "A letter-spaced title in the bright weight."),
            piece("sample-digits", "Segment number", "p-digits", "section-sample-numbers", (24, 5), "A number in braille segments in the second accent."),
            piece("sample-bars", "Coloured bars", "p-bars", "section-sample-numbers", (30, 5), "Five bars, one in each accent."),
            piece("sample-bar", "Progress bar", "p-bar", "section-sample-screen", (40, 1), "A bar in eighths."),
            piece("status-line", "Status line", "p-status", "section-sample-screen", (30, 1), "Dots for good, warn and bad."),
        ])


def oblique():
    return dict(
        title="Oblique sky", story="desert",
        still={**bar_values(9, [70, 71, 23, 27, 38, 80, 72, 30, 70]), "hint": {"text": "nine knobs, their bars and their values"}},
        drop=[], entries=[
            whole("screen", (120, 36), "The oblique sky: a haze and a drifting star field with streaks, under a header and a glass control panel of nine moving bars."),
            section("header", "Header", "head", W, (114, 1), "An animated title and the readout."),
            section("control-panel", "Control panel", "dock", W, (46, 13), "A pane of glass with a framed panel of nine knobs, their bars and their values."),
            section("knob-rows", "Knobs, bars and values", "rows", "section-control-panel", (42, 9), "The list of knobs, their bars and their values side by side."),
            piece("sky-backdrop", "Sky backdrop", "sky", W, (120, 36), "A coloured haze field under glyph stars that drift and leave trails, twinkling in the story's accents."),
            piece("knob-list", "Knob list", "knobs", "section-knob-rows", (10, 9), "A list of nine knob names in a quiet look."),
            piece("knob-bars", "Nine bars", "bars", "section-knob-rows", (24, 9), "Nine bars in eighths, each in an accent and each moving at its own pace."),
            piece("knob-bar", "One bar", "bar0", "piece-knob-bars", (24, 1), "A single bar in eighths that breathes about its value.",
                  bind=[("value", "bar0", "value")], params={"value": (rounded(wave(58, 82, 5)), "The value, 0 to 100, or an expression.")}),
            piece("knob-values", "Values column", "values", "section-knob-rows", (7, 9), "Nine right-aligned values."),
            piece("title", "Ink-dissolve title", "title", "section-header", (30, 1), "A title that arrives by the stock ink-dissolve transition.",
                  bind=[("text", "title", "text")], params={"text": ("O B L I Q U E   S K Y", "The title.")}),
            piece("readout", "Readout", "readout", "section-header", (40, 1), "A right-aligned dim line."),
        ])


def radio():
    return dict(
        title="Night radio", story="copper",
        still={"clock": {"text": "3:47"},
               "artist": {"text": "The Lantern Keepers"},
               "spectrum": {"data": live_bars(30, 0.05, 0.95, 7)},
               "position": {"value": rounded(track([(0, 0, None), (60, 1000, None)]))},
               "times": {"text": "1:12 / 3:41"},
               "station": {"text": "01 / 08  ·  playing"}, "hint": {"text": "tonight's tracks   previous, pause and next"}},
        drop=[], entries=[
            whole("screen", (120, 36), "The night radio: a clock, the title and artist, a spectrum, a position bar, transport buttons and a volume, beside a list of tonight's tracks, over a plasma room."),
            section("header", "Header", "head", W, (114, 1), "The brand and the station line."),
            section("deck", "Player deck", "deck", W, (80, 30), "The clock, the title and artist, the spectrum, the position bar and the transport."),
            section("position", "Position row", "position-row", "section-deck", (80, 1), "A position bar with the times beside it."),
            section("transport", "Transport row", "transport", "section-deck", (80, 1), "Previous, pause and next buttons, a volume bar and a lit wire."),
            section("track-list", "Track list", "dock", W, (30, 20), "A pane of glass with a framed list of tonight's tracks."),
            piece("room-backdrop", "Plasma room", "room", W, (80, 24), "A dark plasma stage in the story's browns, as the room behind the player."),
            piece("clock", "Segment clock", "clock", "section-deck", (30, 5), "Time in braille segments, each segment turning its own hue.",
                  bind=[("text", "clock", "text")], params={"text": ("3:47", "The time.")}),
            piece("title", "Departure-board title", "title", "section-deck", (60, 1), "A title that arrives on a departure board.",
                  bind=[("text", "title", "text")], params={"text": ("H A R B O U R   L I G H T S", "The title.")}),
            piece("artist", "Ink-dissolve artist", "artist", "section-deck", (40, 1), "A line that dissolves in from its ink.",
                  bind=[("text", "artist", "text")], params={"text": ("The Lantern Keepers", "The text.")}),
            piece("spectrum", "Spectrum", "spectrum", "section-deck", (80, 10), "Thirty braille bars that brighten with their height."),
            piece("position-bar", "Position bar", "position", "section-position", (66, 1), "A bar in eighths that fills over a minute and starts again."),
            piece("times", "Times", "times", "section-position", (13, 1), "Elapsed and total time."),
            piece("button", "Transport button", "prev", "section-transport", (9, 1), "A button with a lit focus look.",
                  bind=[("label", "prev", "label")], params={"label": ("◂ prev", "The label.")}),
            piece("volume", "Volume bar", "volume", "section-transport", (14, 1), "A bar in eighths in the third accent."),
            piece("wire", "Lit wire", "wire", "section-transport", (30, 1), "A rule whose glyphs turn hue and travel."),
            piece("track-list", "Track list", "tracks", "section-track-list", (26, 10), "A list whose focused row brightens and whose picked row is lit, with a ▸ mark."),
        ])


def tidewatch():
    return dict(
        title="Tidewatch", story="tidal",
        still={"host": {"text": "harbour-01"}, "uptime": {"text": "up 12d 4h"}, "clock": {"text": "22:41:07"},
               "cpu-digits": {"text": None, "value": rounded(wave(24, 72, 9)), "foreground": "$bright"},
               "cpu-area": {"data": bar_data(series(90, 20, 80, 3))},
               "cpu-chart": {"data": line_data(series(90, 20, 80, 3))},
               "cores": {"data": live_bars(8, 0.1, 0.95, 5, 2.5)},
               "rx-chart": {"data": line_data(series(60, 1500, 14000, 11, 0.25))},
               "tx-chart": {"data": line_data(series(60, 800, 9000, 13, 0.25))},
               "rx-rate": {"text": "1.2 MB/s"}, "tx-rate": {"text": "310 KB/s"},
               "mem-text": {"text": "6.4 of 16.0 GB"}, "mem-bar": {"value": rounded(wave(380, 440, 11))},
               "mem-area": {"data": bar_data(series(60, 32, 48, 17, 0.2))},
               "swap-text": {"text": "swap 0.2 of 4.0 GB"},
               "load-1-v": {"text": "0.42"}, "load-5-v": {"text": "0.51"}, "load-15-v": {"text": "0.48"}, "load-p-v": {"text": "312"},
               "disk-text": {"text": "412 of 931 GB"}, "disk-bar": {"value": 442},
               "hint": {"text": "reading the machine"}},
        drop=["cpu-mark"], entries=[
            whole("screen", (120, 36), "The tidewatch machine monitor: CPU with its cores, network, memory, load and disk, in a tidal haze."),
            section("header", "Header", "head", W, (114, 1), "A title that scrambles in, the host, the uptime and the clock."),
            section("cpu-panel", "CPU panel", "cpu-panel", W, (84, 23), "A framed panel with a large CPU number, an area and line chart, and one bar per core."),
            section("network-panel", "Network panel", "net-panel", W, (84, 6), "A framed panel with a receive row and a send row, each a line chart and a rate."),
            section("memory-panel", "Memory panel", "mem-panel", W, (28, 20), "A framed panel with a memory line, a bar, an area chart and the swap line."),
            section("load-panel", "Load panel", "load-panel", W, (28, 4), "Three load averages and the process count."),
            section("disk-panel", "Disk panel", "disk-panel", W, (28, 4), "A disk line and a bar."),
            section("cpu-readout", "CPU number and chart", "cpu-top", "section-cpu-panel", (80, 14), "The big CPU number beside the stacked area and line chart."),
            piece("title", "Scramble title", "title", "section-header", (19, 1), "A title that scrambles in through shade glyphs.",
                  bind=[("text", "title", "text")], params={"text": ("T I D E W A T C H", "The title.")}),
            piece("cpu-number", "CPU number", "cpu-big", "section-cpu-readout", (22, 5), "A number in braille segments with a percent sign, wiped in."),
            piece("cpu-chart", "CPU area and line", "cpu-plot", "section-cpu-readout", (56, 12), "An area of half blocks under a braille line, both wiped in."),
            piece("core-bars", "Core bars", "cores", "section-cpu-panel", (80, 2), "One thin braille bar per core."),
            piece("receive-row", "Receive row", "rx-row", "section-network-panel", (80, 1), "A name, a braille line chart and a rate."),
            piece("send-row", "Send row", "tx-row", "section-network-panel", (80, 1), "The same row in the story's sand."),
            piece("memory-bar", "Memory bar", "mem-bar", "section-memory-panel", (26, 1), "A bar in eighths that rises and falls a little."),
            piece("memory-area", "Memory area chart", "mem-area", "section-memory-panel", (26, 8), "An area of half blocks, wiped in."),
            piece("load-columns", "Load columns", "load-col", "section-load-panel", (26, 2), "Four values over four small labels."),
            piece("disk-bar", "Disk bar", "disk-bar", "section-disk-panel", (26, 1), "A bar in eighths."),
            piece("haze-ground", "Tidal haze", "screen", W, (60, 18), "The slow tidal haze alone: a panel on a moving palette material, with no opaque fill over it.", only=True, patch={"screen": {"fill": None}}),
        ])


def departures():
    destinations = ["Cassiopeia Reach", "Perseid Pier", "Orion Harbour", "Lyra Strand", "Nereid Station", "Halcyon Deep",
                    "Antares Roads", "Selkie Sound", "Vela Lighthouse"]
    times = ["22:40", "22:48", "22:55", "23:05", "23:10", "23:25", "23:40", "23:52", "00:05"]
    plats = ["2", "4", "1", "3", "5", "2", "6", "1", "4"]
    status = ["DEPARTED", "FINAL CALL", "BOARDING", "ON TIME", "ON TIME", "DELAYED", "ON TIME", "ON TIME", "ON TIME"]
    color = {"DEPARTED": "$dim", "FINAL CALL": "$d", "BOARDING": "$bright", "ON TIME": "$c", "DELAYED": "$d"}
    digits = ["0", "1", "2", "3", "4", "5", "6", "7", "8", "9"]
    letters = [chr(c) for c in range(65, 91)]
    still = {"hint": {"text": "the board flips as its rows change"}, "date": {"text": "FRIDAY 11 DECEMBER"}, "next": {"text": "next departure 22:55"},
             }
    for i in range(9):
        for k, (letter, text, hue, alphabet) in enumerate([("t", times[i], "$bright", digits), ("d", destinations[i].upper(), "$text", letters),
                                                          ("p", plats[i], "$a", digits), ("s", status[i], color[status[i]], letters)]):
            still[f"r{i}{letter}"] = {"text": text, "foreground": hue, "doneUs": 2400000,
                                      "effect": {"visibility": "reveal", "delayUs": 300000 + 180000 * i, "durationUs": 420000, "schedule": {"staggerUs": 32000},
                                                 "opacityEasing": "smooth", "glyphs": {"kind": "flipboard", "alphabet": alphabet, "intervalUs": 42000}, "seed": i * 4 + k + 1}}
    for n, (period, top) in enumerate([(None, 2), (None, 2), (3600, 6), (600, 10), (60, 6), (10, 10)]):
        still[f"clock{n}"] = {"text": None, "value": 2, "foreground": "$bright"} if period is None else {"text": None, "value": floored(wave(0, top, period, "saw")), "foreground": "$bright"}
    still["colon0"] = still["colon1"] = {"foreground": "$dim"}
    still["announce"] = {"messages": [{"id": 1, "text": "Now boarding  ·  Orion Harbour  ·  platform 1", "mode": "fade", "durationUs": 3600000000}]}
    return dict(
        title="Departures board", story="pearl", still=still, drop=[], entries=[
            whole("screen", (120, 36), "The departures board: a six-digit clock and a flipping title over a board of nine rows that flip in, in a pearl haze."),
            section("clock-and-title", "Clock and captions", "clock-row", W, (114, 12), "The clock in braille segments beside the flipping title, the date and the next departure."),
            section("clock", "Segment clock", "clock", "section-clock-and-title", (39, 12), "Six digits and two colons that count the time."),
            section("captions", "Captions", "captions", "section-clock-and-title", (60, 4), "A flipping title, the date, the zone and the next departure."),
            section("board", "Board", "board", W, (114, 12), "A framed panel with a header row and nine rows whose text flips in."),
            section("board-header", "Board header", "heads", "section-board", (110, 1), "The four column heads."),
            section("board-rows", "Board rows", "rows", "section-board", (110, 9), "Nine rows of time, destination, platform and status."),
            section("footer", "Footer", "foot", W, (114, 3), "A travelling rule, an announcement line and a hint."),
            piece("clock-digit", "Clock digit", "clock5", "section-clock", (8, 12), "One segment digit that counts and was wiped in.",
                  bind=[("value", "clock5", "value")], params={"value": (floored(wave(0, 10, 10, "saw")), "The digit, 0 to 9, or an expression.")}),
            piece("flip-title", "Flipboard title", "title", "section-captions", (40, 1), "A title that flips in on a board.",
                  bind=[("text", "title", "text")], params={"text": ("D E P A R T U R E S", "The title.")}),
            piece("date-line", "Date line", "date", "section-captions", (40, 1), "A line of text.",
                  bind=[("text", "date", "text")], params={"text": ("FRIDAY 11 DECEMBER", "The text.")}),
            piece("board-row", "Board row", "row0", "section-board-rows", (110, 1), "One row: time, destination, platform and status that flip in."),
            piece("board-cell", "Flipping cell", "r1d", "section-board-rows", (30, 1), "One cell whose letters flip in on a board.",
                  bind=[("text", "r1d", "text")], params={"text": ("PERSEID PIER", "The text.")}),
            piece("travelling-rule", "Travelling rule", "rule", "section-footer", (114, 1), "A rule whose glyphs change from light to heavy and travel."),
            piece("announcement", "Announcement line", "announce", "section-footer", (114, 1), "A status line that fades its message in."),
            piece("pearl-haze", "Pearl haze", "screen", W, (60, 18), "The slow pearl haze alone: a panel on a moving palette material, with no opaque fill over it.", only=True, patch={"screen": {"fill": None}}),
        ])


def orrery():
    obj, vertices = knot_obj()
    return dict(
        title="Fashionably Late", story="copper",
        still={"hint": {"text": "a model on the bench"}, "source": {"text": "trefoil knot"}, "scale-name": {"text": "1 unit"},
               "readout-values": {"text": "1 / 12\n%d\n%d\n34°\n20°\nsolid\nauto" % (vertices, vertices)},
               "model": {"tint": "$b", "azimuth": {"expression": {"multiply": [{"time": "s"}, 0.35]}}},
               "sky": lambda c: c["layers"][0]["stars"].pop("formula", None) and c},
        supplied=[{"op": "mesh", "id": "orrery-mesh", "obj": obj}],
        drop=["input"], entries=[
            whole("screen", (120, 36), "A model making its entrance: a trefoil knot turning among stars, with a title, a scale and a readout."),
            section("title-block", "Title block", "name", W, (60, 7), "The title, a source line and a scale rule."),
            section("readout", "Readout", "readout", W, (26, 7), "Seven names beside their values."),
            piece("star-backdrop", "Star backdrop", "sky", W, (120, 36), "A lattice of stars in depth layers, drawn as braille dots."),
            piece("turning-model", "Turning model", "model", W, (100, 30), "A lit mesh drawn in half blocks, turning about its axis, tinted by a palette role.", only=True),
            piece("title", "Revealed title", "title", "section-title-block", (34, 1), "A title whose letters reveal one after another.",
                  bind=[("text", "title", "text")], params={"text": ("F A S H I O N A B L Y   L A T E", "The title.")}),
            piece("source-line", "Source line", "source", "section-title-block", (30, 1), "A dim line naming the model.",
                  bind=[("text", "source", "text")], params={"text": ("trefoil knot", "The text.")}),
            piece("readout-names", "Readout names", "readout-names", "section-readout", (10, 7), "Seven dim names, one per line."),
            piece("scale-rule", "Scale rule", "scale", "section-title-block", (30, 1), "A rule with a tick and its name."),
            piece("readout-values", "Readout values", "readout-values", "section-readout", (10, 7), "Seven right-aligned values."),
        ])


def starwrite():
    def embers(command):
        command["paint"] = {"glyph": "∙"}
        command["emitter"].update({"startUs": 0, "periodUs": 300000, "birthsPerTick": 6, "capacity": 40, "birthColor": "$d", "endColor": "$d/00",
                                   "origin": {"min": [6, 14], "max": [80, 17]}})
        return command

    def quiet(command):
        command["emitter"].update({"startUs": 9007199254740991, "periodUs": 60000, "emissionLimit": 8, "birthsPerTick": 3})
        return command

    still = {f"ember{i}": embers for i in range(4)}
    still["hint"] = {"text": "ctrl+a select all"}
    still["sky"] = lambda c: c.update({"layers": [{"kind": "field", "field": {"grid": "cell", "background": "$ink"}},
                                                  {"kind": "stars", "stars": {"source": "lattice", "cellSize": 8, "radius": 60, "perCell": 3, "output": "glyphs",
                                                                              "hashSeed": 7, "style": {"palette": ["$a", "$b", "$c", "$d", "$e", "$bright"], "peak": "$bright", "glyph": "·", "glyphs": "∙⋆✦",
                                                                                                       "twinkle": {"shape": "sine", "periodUs": 3200000, "periodRangeUs": 4000000, "floor": 0.3, "peak": 1, "exponent": 1.6}}}}]}) or c
    return dict(
        title="Starwrite", story="desert", still=still,
        drop=[f"ring{i}" for i in range(16)] + [f"ember{i}" for i in range(4, 10)], entries=[
            entry("whole", "screen", "The whole screen", "screen", None, (120, 36),
                  "Starwrite: a writing sheet over a sky of glyph stars; typing in the prompt sends embers up behind it.",
                  patch={f"ember{i}": quiet for i in range(4)},
                  rules=[{"when": "input-effect", "source": "$id-writing", "do": "set", "target": f"$id-ember{i}", "field": "emitter.startUs", "from": "event-time"}
                         for i in range(4)]),
            section("header", "Header", "head", W, (112, 1), "The title and a key hint."),
            section("sheet", "Writing sheet", "sheet", W, (84, 28), "A translucent framed page holding an invitation that arrives and a multi-line prompt."),
            section("footer", "Footer", "foot", W, (112, 1), "A focus toggle and the counts."),
            piece("embers", "Rising embers", "weather", W, (100, 30), "Four emitters of sparks that rise from the lower page and fall back."),
            piece("sky-backdrop", "Glyph sky", "sky", W, (120, 36), "A cell grid under glyph stars that twinkle slowly in the story's accents.", only=True),
            piece("invitation", "Arriving invitation", "invite", "section-sheet", (60, 8), "Text that arrives word by word with a jitter.",
                  bind=[("text", "invite", "text")], params={"text": ("\n\nA quiet page.\n\nBegin anywhere. Each word you set down\nleaves a little weather behind.", "The text.")}),
            piece("writing-prompt", "Writing prompt", "writing", "section-sheet", (76, 12),
                  "A multi-line prompt that grows with its text, with a pulsing tint caret and a burst when text is pasted.",
                  patch={"writing": {"draft": {"text": "The harbour lights came on one by one.\nSomewhere a radio was playing low.\n", "caret": 74}}}),
            piece("ember", "Rising embers (one)", "ember0", "piece-embers", (60, 20), "One emitter of embers that rise and fade."),
            piece("title", "Title", "title", "section-header", (30, 1), "A quiet letter-spaced title.",
                  bind=[("text", "title", "text")], params={"text": ("S T A R W R I T E", "The title.")}),
            piece("counts", "Counts", "counts", "section-footer", (30, 1), "A count line of words, characters and lines.",
                  bind=[("text", "counts", "text")], params={"text": ("0 words  0 chars  1 line", "The text.")}),
        ])


def ramps():
    return dict(
        title="Palette ramps", story="desert", drop=[],
        still={"count": {"text": "forty-eight palettes"}, "hint": {"text": "a list of palettes and the picked one, drawn large"},
               "field": {"stageOptions": {"pattern": {"palette": ["$a", "$b", "$c", "$d", "$e"], "base": "$ink", "brightness": 1000}, "starDensity": 0},
                         "view": {"background": "$ink"}},
               "swatches": {"text": "██████  ██████  ██████  ██████  ██████"}, "ramp": {"text": "░░░░▒▒▒▒▓▓▓▓████████▓▓▓▓▒▒▒▒░░░░"},
               "all": {"text": "velvet   tidal   copper   pearl   ember   moss   dusk   frost   desert"},
               "chart": {"data": [{"y": round(0.2 + 0.7 * i / 23, 3), "color": "$" + "abcde"[i * 5 // 24]} for i in range(24)]}},
        entries=[
            whole("screen", (120, 36), "The palettes by name: a list to pick from, the picked one over a moving field, its colours, its ramp and a strip of all of them."),
            section("header", "Header", "head", W, (114, 1), "An animated title and a count."),
            section("palette-list", "Palette list", "list-panel", W, (28, 26), "A framed panel with a list of palettes."),
            section("palette-detail", "Palette detail", "detail", W, (60, 12), "A framed panel with a palette's colours, its ramp and a chart of its lightness."),
            section("every-palette", "Every palette", "all-panel", W, (114, 4), "A framed strip of every palette."),
            piece("title", "Title", "title", "section-header", (40, 1), "A title that arrives by a stock text transition."),
            piece("lightness-chart", "Lightness chart", "chart", "section-palette-detail", (40, 5), "Bars of a palette's lightness from one end to the other, each in its own colour."),
            piece("palette-field", "Palette field", "field", W, (80, 20), "A moving field coloured by a palette."),
        ])


def logbook():
    return dict(
        title="Logbook", story="frost", drop=[],
        still={"source": {"text": "a program's own lines"}, "hint": {"text": "levels, repeats and the lines themselves"},
               "chart": {"data": [{"y": y, "color": "$c" if y < 3 else "$e"} for y in (1, 0, 2, 1, 1, 3, 2, 0, 1, 4, 2, 1, 0, 1, 2, 3, 1, 1, 2, 0, 1, 3, 2, 1)]},
               "repeats": {"entries": [{"label": "  6  reading the tide table"}, {"label": "  3  the lamp did not answer"}, {"label": "  2  saved"}]},
               "lines": {"text": "09:41:02  info   reading the tide table\n09:41:02  debug  forty-two stations\n09:41:05  warn   the lamp did not answer, asking again\n"
                                 "09:41:06  info   the lamp is lit\n09:41:11  info   saved"}},
        entries=[
            whole("screen", (120, 36), "A log reader: lines over time, levels to show or hide, the messages that repeat, and the lines themselves."),
            section("header", "Header", "head", W, (114, 1), "An animated title and where the lines come from."),
            section("time-panel", "Lines over time", "chart-panel", W, (114, 8), "A framed chart of how many lines came and when."),
            section("levels-panel", "Levels", "levels-panel", W, (30, 8), "A framed list of levels with their counts."),
            section("repeats-panel", "Repeats", "repeats-panel", W, (30, 12), "A framed list of the messages that came more than once."),
            section("lines-panel", "Lines", "lines-panel", W, (82, 20), "A framed page of log lines."),
            section("footer", "Footer", "foot", W, (114, 1), "What is searched for and the keys."),
            piece("title", "Title", "title", "section-header", (30, 1), "A title that arrives by a stock text transition."),
            piece("lines-chart", "Lines chart", "chart", "section-time-panel", (100, 6), "A chart of counts over time."),
            piece("level-list", "Level list", "levels", "section-levels-panel", (26, 6), "A list whose picked row is lit."),
        ])


def collection():
    return dict(title="The Night Collection", story="copper", still={}, drop=[], entries=[
        whole("screen", (120, 36), "An accession register for oddments from the night collection."),
        piece("ledger", "Accession table", "ledger", W, (76, 10), "A pinned heading over sortable accessions, with a row to pick."),
        piece("title", "Collection title", "title", W, (42, 1), "The letter-spaced collection name."),
    ])


def postcard():
    return dict(title="Postcard", story="dusk", still={}, drop=[], entries=[
        whole("screen", (120, 36), "A picture postcard: a photograph, a stamp and a few words from the harbour."),
        section("writing", "Writing side", "writing", W, (28, 20), "A greeting beside a stamp, a message that arrives and a signature."),
        piece("photograph", "Harbour photograph", "view", W, (60, 18), "A JPEG that covers its box, whatever the shape of it."),
        piece("stamp", "Stamp", "corner", "section-writing", (22, 13), "Pixel art of 22 by 26 pixels, with clear ones between its teeth."),
        piece("title", "Postcard title", "title", W, (40, 1), "A letter-spaced title that arrives thread by thread."),
    ])


def dictation():
    return dict(title="Dictation", story="moss", still={}, drop=[], entries=[
        whole("screen", (120, 36), "A letter as it is written and as it is read, side by side: a recipe with a list, a quote and a table."),
        section("reading", "Reading side", "readspanel", W, (62, 30), "A letter in Markdown, laid out for the width there is, in a frame that scrolls."),
        section("writing", "Writing side", "comespanel", W, (46, 30), "The same letter as plain text, marks and all."),
        piece("title", "Dictation title", "title", W, (30, 1), "A letter-spaced title."),
    ])


EXHIBITS_SPEC = {"signal": signal, "writing": writing, "prompts": prompts, "palettes": palettes_exhibit, "oblique": oblique,
                 "radio": radio, "tidewatch": tidewatch, "departures": departures, "orrery": orrery, "starwrite": starwrite,
                 "ramps": ramps, "logbook": logbook, "collection": collection, "postcard": postcard, "dictation": dictation}


# ---- cutting -----------------------------------------------------------------

HEX = re.compile(r"^#([0-9a-fA-F]{6})([0-9a-fA-F]{2})?$")


class Exhibit:
    def __init__(self, ident, spec):
        self.id = ident
        self.spec = spec
        scene = json.loads((EXHIBITS / ident / "scene.json").read_text(encoding="utf-8"))
        self.time_us = scene["timeUs"]
        self.steps = [s for s in scene["steps"] if s["op"] not in DROPPED_OPS]
        self.steps = [s for s in self.steps if s["id"] not in spec["drop"]]
        for extra in spec.get("supplied", []):
            self.steps.insert(0, copy.deepcopy(extra))
        self.supplied = {s["id"] for s in spec.get("supplied", [])}
        self.by_id = {}
        for s in self.steps:
            assert s["id"] not in self.by_id, (ident, s["id"])
            self.by_id[s["id"]] = s
        self.resources = {i for i, s in self.by_id.items() if s["op"] in RESOURCE_OPS}
        self.children = {}
        for s in self.steps:
            if s["id"] not in self.resources and "parent" in s:
                assert s["parent"] in self.by_id, (ident, s["id"], s["parent"])
                self.children.setdefault(s["parent"], []).append(s["id"])
        self.story = self.detect_story(scene)
        self.not_roles = {}
        for key in spec["still"]:
            assert key in self.by_id, (ident, "still", key)
        for e in spec["entries"]:
            assert e["root"] in self.by_id and e["root"] not in self.resources, (ident, e["root"])

    def detect_story(self, scene):
        text = json.dumps(scene)
        found = {h.lower() for h in re.findall(r'"(#[0-9a-fA-F]{6})(?:[0-9a-fA-F]{2})?"', text)}
        best = max(PALETTES, key=lambda p: len(found & set(PALETTES[p])))
        assert best == self.spec["story"], (self.id, best, self.spec["story"])
        return best

    def subtree(self, root, only):
        out = [root]
        if not only:
            for child in self.children.get(root, []):
                out += self.subtree(child, False)
        return out

    def references(self, command):
        refs = set()
        for key, value in command.items():
            if key in REF_KEYS and isinstance(value, str) and value in self.resources:
                refs.add(value)
        return refs

    def needed_resources(self, ids):
        need, queue = [], []
        for i in ids:
            queue += sorted(self.references(self.by_id[i]))
        while queue:
            r = queue.pop(0)
            if r not in need:
                need.append(r)
                queue += sorted(self.references(self.by_id[r]))
        order = [s["id"] for s in self.steps]
        return sorted(need, key=order.index)

    def roles(self, value):
        if isinstance(value, str):
            m = HEX.match(value)
            if not m:
                return value
            rgb = "#" + m.group(1).lower()
            role = PALETTES[self.story].get(rgb)
            if role is None:
                self.not_roles[value.lower()] = self.not_roles.get(value.lower(), 0) + 1
                return value
            return "$" + role + ("/" + m.group(2).lower() if m.group(2) else "")
        if isinstance(value, dict):
            return {k: self.roles(v) for k, v in value.items()}
        if isinstance(value, list):
            return [self.roles(v) for v in value]
        return value

    def cut(self, e):
        ids = self.subtree(e["root"], e["only"])
        resources = self.needed_resources(ids)
        everything = resources + ids
        mapping = {i: ("$id" if i == e["root"] else "$id-" + i) for i in everything}
        commands = []
        for i in everything:
            command = copy.deepcopy(self.by_id[i])
            command = self.roles(command)
            fix = self.spec["still"].get(i)
            if callable(fix):
                command = fix(command) or command
            elif fix:
                for k, v in fix.items():
                    if v is None:
                        command.pop(k, None)
                    else:
                        command[k] = copy.deepcopy(v)
            if callable(e["patch"].get(i)):
                command = e["patch"][i](command) or command
            for k, v in (e["patch"].get(i, {}) if not callable(e["patch"].get(i)) else {}).items():
                if v is None:
                    command.pop(k, None)
                else:
                    command[k] = copy.deepcopy(v)
            command["id"] = mapping[i]
            if i == e["root"]:
                command.pop("parent", None)
            elif "parent" in command:
                command["parent"] = mapping[command["parent"]]
            for key in REF_KEYS:
                if isinstance(command.get(key), str) and command[key] in mapping:
                    command[key] = mapping[command[key]]
            commands.append(command)
        by_new = {c["id"]: c for c in commands}
        params = {}
        for name, (default, helptext) in e["params"].items():
            params[name] = {"default": default, "help": helptext}
        for name, element, path in e["bind"]:
            target = by_new["$id" if element == e["root"] else "$id-" + element]
            keys = path.split(".")
            for k in keys[:-1]:
                target = target[k]
            target[keys[-1]] = "$(" + name + ")"
            assert name in e["params"], (self.id, e["name"], name)
        return commands, params, copy.deepcopy([r for r in e["rules"]])


# ---- documents --------------------------------------------------------------

def named(spec):
    """An exhibit in a sentence: "the Signal exhibit", and "the Night Collection exhibit" of a title with its own The."""
    return f"the {re.sub('^The ', '', spec['title'])} exhibit"


def check_text(exhibit, text):
    assert len(text.encode("utf-8")) <= DESCRIPTION_MAX, (exhibit, len(text), text)


def build(ident):
    ex = Exhibit(ident, EXHIBITS_SPEC[ident]())
    names = {}
    entries = ex.spec["entries"]
    for e in entries:
        full = f"{e['kind']}-{e['name']}"
        assert full not in names, (ident, full)
        names[full] = e
    components = []
    for e in entries:
        full = f"{e['kind']}-{e['name']}"
        chain = []
        parent = e["parent"]
        while parent:
            chain.insert(0, parent)
            parent = names[parent]["parent"]
        if chain:
            assert e["root"] in ex.subtree(names[chain[-1]]["root"], False), (ident, full)
        commands, params, rules = ex.cut(e)
        kids = [f"{k['kind']}-{k['name']}" for k in entries if k["parent"] == full]
        if e["kind"] == "whole":
            text = f"{e['text']} From {named(ex.spec)}."
            if kids:
                text += " Its parts: " + ", ".join(kids) + "."
        else:
            label = "Section" if e["kind"] == "section" else "Piece"
            text = f"{e['text']} {label} of {named(ex.spec)}. Part of: {' > '.join(chain)}."
            if kids and len(text) < 250:
                text += " Its parts: " + ", ".join(kids) + "."
        text += f" Element: {e['root']}."
        check_text(ident, text)
        component = {"name": full, "title": f"{ex.spec['title']}: {e['title'] if e['kind'] != 'whole' else 'the whole screen'}",
                     "description": text, "size": list(e["size"])}
        if params:
            component["params"] = params
        component["commands"] = commands
        if rules:
            component["rules"] = rules
        slow = ex.by_id[e["root"]]["op"] == "text-effect"
        component["preview"] = {"size": list(e["size"]), "atUs": max(ex.time_us, 6000000) if slow else ex.time_us}
        components.append(component)
    return ex, components


def pack_text(ident, ex, components):
    name = "exhibit-" + ident.replace("_", "-")
    head = {"format": "argand.pack.v1", "name": name, "title": f"Exhibit: {ex.spec['title']}", "version": VERSION,
            "description": (f"T{named(ex.spec)[1:]} as ready pieces: the whole screen, its sections and its single pieces. "
                            f"Each takes the colours of the page palette it is placed in and runs without the exhibit's program.")}
    lines = [json.dumps(c, ensure_ascii=False) for c in components]
    return json.dumps(head, ensure_ascii=False)[:-1] + ',\n "components": [\n  ' + ',\n  '.join(lines) + '\n ]}\n'


def order():
    return [line.strip() for line in (EXHIBITS / "ORDER").read_text(encoding="utf-8").split() if line.strip()]


def documents():
    ids = order()
    assert sorted(ids) == sorted(EXHIBITS_SPEC), (ids, sorted(EXHIBITS_SPEC))
    for ident in ids:
        ex, components = build(ident)
        text = pack_text(ident, ex, components)
        json.loads(text)
        yield ROOT / "packs" / f"exhibit_{ident}.json", text


def leftovers():
    """Colours that are no role of the exhibit's story, per exhibit (for the report)."""
    out = {}
    for ident in order():
        ex, _ = build(ident)
        out[ident] = ex.not_roles
    return out


def verify():
    """Read the shipped packs back and test each component against its exhibit's scene.json. Returns a list of faults."""
    faults = []
    for ident in order():
        path = ROOT / "packs" / f"exhibit_{ident}.json"
        if not path.exists():
            faults.append(f"{path.name} is missing")
            continue
        pack = json.loads(path.read_text(encoding="utf-8"))
        scene = json.loads((EXHIBITS / ident / "scene.json").read_text(encoding="utf-8"))
        original = {s["id"]: s for s in scene["steps"] if s["op"] not in DROPPED_OPS}
        spec = EXHIBITS_SPEC[ident]()
        extra = {s["id"] for s in spec.get("supplied", [])}
        element = {}
        names = {c["name"] for c in pack["components"]}
        root_of = {}
        wholes = [c for c in pack["components"] if c["name"] == "whole-screen"]
        if len(wholes) != 1:
            faults.append(f"{path.name}: needs exactly one whole-screen")
        for c in pack["components"]:
            where = f"{path.name}/{c['name']}"
            if not c["name"].startswith(("whole-", "section-", "piece-")):
                faults.append(f"{where}: name is not whole-, section- or piece-")
            d = c["description"]
            m = re.search(r"Element: ([A-Za-z0-9_-]+)\.", d)
            if not m or m.group(1) not in original:
                faults.append(f"{where}: its element {m and m.group(1)} is not in {ident}/scene.json")
                continue
            root = m.group(1)
            root_of[c["name"]] = root
            if named(spec) not in d:
                faults.append(f"{where}: description does not name the exhibit")
            parts = set()
            for cmd in c["commands"]:
                oid = cmd["id"]
                orig = "$id" == oid and root or oid[len("$id-"):]
                if orig not in original and orig not in extra:
                    faults.append(f"{where}: part {orig} is not in the exhibit")
                    continue
                if orig in original and original[orig]["op"] != cmd["op"]:
                    faults.append(f"{where}: part {orig} is a {cmd['op']}, the exhibit has a {original[orig]['op']}")
                parts.add(orig)
                if orig in original and original[orig]["op"] not in RESOURCE_OPS and orig != root:
                    if cmd.get("parent") != ("$id" if original[orig]["parent"] == root else "$id-" + original[orig]["parent"]):
                        faults.append(f"{where}: part {orig} sits under {cmd.get('parent')}, not under {original[orig]['parent']}")
            element[c["name"]] = parts

            def below(root_id, ident_):
                while ident_ in original:
                    if ident_ == root_id:
                        return True
                    ident_ = original[ident_].get("parent")
                return False
            for part in parts:
                if part in original and original[part]["op"] not in RESOURCE_OPS and not below(root, part):
                    faults.append(f"{where}: part {part} is not inside {root}")
        for c in pack["components"]:
            where = f"{path.name}/{c['name']}"
            m = re.search(r"Part of: ([a-z0-9 >-]+)\.", c["description"])
            if c["name"] == "whole-screen":
                if m:
                    faults.append(f"{where}: the whole is part of nothing")
                continue
            if not m:
                faults.append(f"{where}: no 'Part of:'")
                continue
            chain = [x.strip() for x in m.group(1).split(">")]
            if chain[0] != "whole-screen" or any(x not in names for x in chain):
                faults.append(f"{where}: its chain {chain} names an entry that is not in the pack")
                continue
            parent = chain[-1]
            if not element[c["name"]] - {p for p in element[c["name"]] if p in original and original[p]["op"] in RESOURCE_OPS} <= element[parent] | extra:
                faults.append(f"{where}: its parts are not all parts of {parent}")
        # every ancestor named is an ancestor in the exhibit
            if parent in root_of:
                a, p = root_of[c["name"]], root_of[parent]
                x = a
                while x and x != p:
                    x = original.get(x, {}).get("parent")
                if x != p:
                    faults.append(f"{where}: element {a} is not inside {p}, the element of {parent}")
    # The table of docs/PACKS.md states what the packs hold; it is compared with them here.
    table = {}
    for row in (ROOT / "docs" / "PACKS.md").read_text(encoding="utf-8").splitlines():
        m = re.match(r"\| [^|]+ \| `(exhibit-[a-z]+)` \| (\d+) \| (\d+) \| (\d+) \|", row)
        if m:
            table[m.group(1)] = tuple(int(g) for g in m.groups()[1:])
    for ident in order():
        path = ROOT / "packs" / f"exhibit_{ident}.json"
        if not path.exists():
            continue
        names = [c["name"] for c in json.loads(path.read_text(encoding="utf-8"))["components"]]
        counted = tuple(sum(n.startswith(prefix) for n in names) for prefix in ("whole-", "section-", "piece-"))
        if table.get(f"exhibit-{ident}") != counted:
            faults.append(f"docs/PACKS.md says {table.get(f'exhibit-{ident}')} for exhibit-{ident}; the pack holds {counted}")
    return faults
