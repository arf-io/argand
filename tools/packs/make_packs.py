#!/usr/bin/env python3
"""Write the component packs in packs/ (docs/PACKS.md, argand.pack.v1).

    python3 tools/packs/make_packs.py           write packs/*.json
    python3 tools/packs/make_packs.py --check   fail when packs/ differs from what this writes

Every component is composed from the SDK's own components and stock effects,
by name. Colours are page palette roles ("$ink" ... "$bad", "$a" ... "$e"),
so a component placed with another palette is drawn in that palette. Field
shapes that Argand Stage's shelf already proves (apps/studio/starters.json)
are taken from there by the starter's label.
"""

import copy
import json
import sys
from pathlib import Path

import exhibit_packs
import components_index
import flights
import glass
import gradients

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "packs"
VERSION = "1.0.0"
STARTERS = {entry["label"]: entry for entry in json.loads((ROOT / "apps" / "studio" / "starters.json").read_text(encoding="utf-8"))}
CONTROL = {"normal": {"foreground": "$text", "background": "$raised"},
           "focused": {"foreground": "$ink", "background": "$c"},
           "engaged": {"foreground": "$ink", "background": "$b"}}
ACCENTS = ["$a", "$b", "$c", "$d", "$e"]


def control(value):
    """The starters' "$control" token as the look it stands for."""
    if value == "$control":
        return copy.deepcopy(CONTROL)
    if isinstance(value, dict):
        return {k: control(v) for k, v in value.items()}
    if isinstance(value, list):
        return [control(v) for v in value]
    return value


def starter(label):
    entry = STARTERS[label]
    return entry["op"], control(copy.deepcopy(entry["fields"])), control(copy.deepcopy(entry.get("parts", [])))


def el(op, ident, parent=None, **fields):
    command = {"op": op, "id": ident}
    if parent:
        command["parent"] = parent
    command.update(fields)
    return command


def component(name, title, description, size, commands=None, **extra):
    out = {"name": name, "title": title, "description": description, "size": list(size)}
    for key in ("params",):
        if key in extra:
            out[key] = extra.pop(key)
    if commands is not None:
        out["commands"] = commands
    for key in ("targets", "rules", "hidden", "preview"):
        if key in extra:
            out[key] = extra.pop(key)
    assert not extra, extra
    return out


def from_starter(name, title, description, label, size=None, **change):
    """A component that is a shelf starter, with fields changed."""
    op, fields, parts = starter(label)
    fields.update(change)
    entry = STARTERS[label]
    commands = [c for c in parts if "parent" not in c] + [el(op, "$id", **fields)] + [c for c in parts if "parent" in c]
    return component(name, title, description, size or (entry["width"], entry["height"]), commands)


def wave(minimum, maximum, period_s, shape="sine", phase=0.0):
    return {"expression": {"wave": {"shape": shape, "periodUs": int(period_s * 1e6), "min": minimum, "max": maximum, "phase": phase}}}


def rounded(expression):
    """An expression rounded to a whole number, for integer fields."""
    return {"expression": {"round": expression["expression"]}}


def track(keys, repeat="loop"):
    return {"expression": {"track": {"keys": [{"atUs": int(t * 1e6), "value": v, **({"easing": e} if e else {})} for t, v, e in keys],
                                     "repeat": repeat}}}


def column(ident, parent=None, gap=0, padding=None, items=None, **fields):
    command = el("box", ident, parent, kind="column", **fields)
    if gap:
        command["gap"] = gap
    if padding:
        command["padding"] = padding
    command["items" if items is not None else "item"] = items if items is not None else {"growColumns": True}
    return command


def row(ident, parent=None, gap=0, items=None, **fields):
    command = el("box", ident, parent, kind="row", **fields)
    if gap:
        command["gap"] = gap
    command["items" if items is not None else "item"] = items if items is not None else {"growColumns": True, "growRows": True}
    return command


def pad(left=1, top=0, right=1, bottom=0):
    return {"left": left, "top": top, "right": right, "bottom": bottom}


def card(ident, parent=None, title=None, border="$line", fill="$deep", padding=None):
    fields = {"framed": True, "glyphs": {"style": "rounded"}, "border": {"foreground": border}, "fill": fill,
              "padding": padding or pad(2, 1, 2, 1)}
    if title:
        fields["title"] = {"text": title if title.startswith("$") else f" {title} ", "style": {"foreground": "$dim"}}
    return el("panel", ident, parent, **fields)


# ---- operations ---------------------------------------------------------

def operations():
    out = []
    ramps = [("eighths-right", "Smooth gauge", "A bar filled in eighths of a cell."),
             ("braille-right", "Braille gauge", "A bar filled in braille dots."),
             ("shade", "Shaded gauge", "A bar filled in shade blocks."),
             ("squares", "Square gauge", "A bar of squares."),
             ("line", "Line gauge", "A thin bar."),
             ("solid", "Solid gauge", "A bar of whole cells.")]
    for k, (ramp, title, description) in enumerate(ramps):
        out.append(component(
            f"gauge-{ramp}", title, description + " Its value breathes between two loads; give it a value to hold still.", (30, 2),
            [column("$id", items=[{"growColumns": True}, {"growColumns": True}]),
             el("label", "$id-label", "$id", text="$(label)", foreground="$dim"),
             el("progress", "$id-bar", "$id", value="$(value)", maximum=100, ramp={"kind": ramp},
                filled={"foreground": ACCENTS[k % 5], "background": "$raised"}, remaining={"foreground": "$line", "background": "$raised"})],
            params={"label": {"default": "LOAD", "help": "The word over the bar."},
                    "value": {"default": rounded(wave(22 + 6 * k, 78 - 4 * k, 5 + k, phase=0.1 * k)), "help": "The value, 0 to 100, or an expression."}}))
    out.append(component(
        "equalizer", "Equalizer", "Six upright bars, each moving at its own pace.", (18, 6),
        [row("$id", gap=1, items=[{"growRows": True, "columns": {"min": 2, "max": 2, "bounded": True}}] * 6)] +
        [el("progress", f"$id-bar{i}", "$id", vertical=True, reversed=True, ramp={"kind": "eighths-up"}, maximum=100,
            value=rounded(wave(10, 95, 1.4 + 0.37 * i, phase=0.17 * i)),
            filled={"foreground": ACCENTS[i % 5], "background": "$deep"}, remaining={"foreground": "$deep", "background": "$deep"})
         for i in range(6)]))
    out.append(component(
        "counter", "Counter", "A large number in braille segments that counts up to its value.", (28, 5),
        [el("digits", "$id", value=rounded(track([(0, 0, "ease-out"), (3, "$(value)", None)], "once")), face="segments",
            sampling="braille", stroke=1, foreground="$b")],
        params={"value": {"default": 2048, "help": "The number it counts to."}}))
    out.append(component(
        "uptime", "Uptime", "Seconds since the screen opened, in stage digits.", (24, 5),
        [el("digits", "$id", value={"expression": {"floor": {"time": "s"}}}, face="segments", sampling="braille", stroke=1, minimumDigits=4, foreground="$text")]))
    out.append(component(
        "block-meter", "Block meter", "A percentage in block digits, drifting.", (22, 5),
        [el("digits", "$id", value=rounded(wave(40, 96, 9)), face="blocks", foreground="$c")]))
    out.append(component(
        "hue-counter", "Hue counter", "Segment digits whose every segment turns through its own hue.", (24, 5),
        [el("digits", "$id", value="$(value)", face="segments", sampling="braille", stroke=1, foreground="$b", ink="segment-hue")],
        params={"value": {"default": 2030, "help": "The number shown."}}))
    out.append(component(
        "sparkline", "Sparkline", "A braille line whose points rise and fall.", (40, 8),
        [el("plot", "$id", kind="line", sampling="braille", foreground="$c", autoX=True,
            domain={"y": {"min": 0, "max": 10}},
            data=[{"x": i, "y": wave(2 + (i * 37 % 5), 6 + (i * 53 % 4), 3 + (i % 4), phase=i / 13)} for i in range(13)])]))
    out.append(component(
        "live-bars", "Live bars", "Five bars in the palette's accents, each moving with its own wave.", (28, 10),
        [el("plot", "$id", kind="bars", sampling="half-block", foreground="$d", barGap=1, sampleColors=True,
            domain={"y": {"min": 0, "max": 10}},
            data=[{"y": wave(2 + i, 8 + (i % 2), 4 + i, phase=0.2 * i), "color": ACCENTS[i]} for i in range(5)])]))
    out.append(component(
        "rising-bars", "Rising bars", "Bars that grow in when the screen opens and brighten as they rise.", (28, 10),
        [el("plot", "$id", kind="bars", sampling="braille", foreground="$d", domain={"x": {"min": 0, "max": 1}, "y": {"min": 0, "max": 1}},
            sampleCenters=True, barFill=1, barGap=2, barSnap=True, sampleColors=True,
            data=[{"x": 0, "y": 0.35}, {"x": 0.33, "y": 0.8}, {"x": 0.67, "y": 0.5}, {"x": 1, "y": 0.95}],
            reveal={"durationUs": 1600000, "style": "grow", "easing": "smooth"}, ink="bar-ink")]))
    for kind, title in (("donut", "Share donut"), ("pie", "Share pie")):
        out.append(component(
            f"share-{kind}", title, f"Shares of a whole as a {kind}, in the palette's accents.", (22, 10),
            [el("plot", "$id", kind=kind, sampling="braille", **({"holeRatio": 0.6} if kind == "donut" else {}), sampleColors=True,
                data=[{"y": wave(4, 6, 7, phase=0.0), "color": "$a"}, {"y": 3, "color": "$b"}, {"y": wave(3, 5, 5), "color": "$c"},
                      {"y": 2, "color": "$d"}])]))
    out.append(component(
        "scatter", "Scatter", "Points that drift slowly.", (30, 10),
        [el("plot", "$id", kind="scatter", sampling="braille", foreground="$b", autoX=True, domain={"y": {"min": 0, "max": 10}},
            data=[{"x": i, "y": wave(1 + i % 3, 6 + i % 4, 6 + i % 5, phase=i / 9)} for i in range(1, 10)])]))
    out.append(component(
        "status-line", "Status line", "One line of messages that arrive and fade.", (34, 1),
        [el("status-area", "$id", layout="ordered", fadeUs=600000, text={"color": "$text", "alpha": 1}, hideEmpty=False,
            messages=[{"id": 1, "text": "$(text)", "mode": "fade", "durationUs": 600000000}])],
        params={"text": {"default": "Connected · 12 ms", "help": "The message."}}))
    out.append(component(
        "status-queue", "Status queue", "A framed area of queued messages.", (36, 5),
        [el("status-area", "$id", layout="queue", fadeUs=500000, framed=True, border={"style": "rounded"},
            borderInk={"color": "$line", "alpha": 1}, text={"color": "$text", "alpha": 1}, hideEmpty=False,
            messages=[{"id": 1, "text": "Backup finished", "mode": "fade", "durationUs": 600000000},
                      {"id": 2, "text": "3 hosts healthy", "mode": "fade", "durationUs": 600000000}])]))
    services = [("api", "up", "$good"), ("queue", "slow", "$warn"), ("search", "down", "$bad"), ("mail", "up", "$good")]
    commands = [column("$id", items=[{"growColumns": True}] * 4)]
    for i, (name, state, color) in enumerate(services):
        commands.append(row(f"$id-row{i}", "$id", items=[{"growColumns": True}, {"columns": {"min": 5, "max": 5, "bounded": True}}]))
        commands.append(el("label", f"$id-name{i}", f"$id-row{i}", text=name, foreground="$dim"))
        commands.append(el("label", f"$id-state{i}", f"$id-row{i}", text=state, foreground=color, align="end"))
    out.append(component("service-board", "Service board", "Four services and their states, in good, warn and bad.", (24, 4), commands))
    alerts = [("departure-board", "Board alert", "A warning that flips in like a departure board.", "$warn", "DISK 91% FULL"),
              ("cipher-resolve", "Cipher alert", "An alarm that resolves out of cipher glyphs.", "$bad", "LINK DOWN: EDGE-2"),
              ("static-resolve", "Static alert", "A notice that settles out of static.", "$c", "DEPLOY STARTED"),
              ("station-board", "Station alert", "A split-flap board flipping to the message.", "$warn", "RETRY 3 OF 5"),
              ("ticker-type", "Ticker alert", "A message typed in like a ticker.", "$good", "ALL CHECKS PASSED")]
    for transition, title, description, color, text in alerts:
        out.append(component(
            f"alert-{transition}", title, description, (30, 3),
            [el("panel", "$id", framed=True, glyphs={"style": "rounded"}, border={"foreground": color}, fill="$deep", padding=pad(2, 0, 2, 0)),
             el("text-effect", "$id-text", "$id", text="$(text)", foreground=color, transition=transition, startUs=0, frameUs=16000)],
            params={"text": {"default": text, "help": "The alert."}}, preview={"atUs": 4000000}))
    out.append(component(
        "notice-card", "Notice card", "A card with a title, a message and actions.", (34, 5),
        [el("notification", "$id", notification=1, title="$(title)", message="$(message)", dismissLabel="OK",
            actions=[{"id": 1, "label": "Open"}], dismissible=True,
            style={"normal": {"foreground": "$text", "background": "$raised"}, "focused": {"foreground": "$ink", "background": "$c"},
                   "engaged": {"foreground": "$ink", "background": "$b"}})],
        params={"title": {"default": "Saved", "help": "The card's title."},
                "message": {"default": "The report is in your library.", "help": "The message."}}))
    out.append(component(
        "working", "Working", "A spinner and what it is waiting for.", (24, 1),
        [row("$id", gap=1, items=[{"columns": {"min": 2, "max": 2, "bounded": True}}, {"growColumns": True}]),
         el("wait", "$id-spin", "$id", foreground="$c"),
         el("label", "$id-text", "$id", text="$(text)", foreground="$dim")],
        params={"text": {"default": "Deploying to staging", "help": "What is happening."}}))
    out.append(component(
        "hue-divider", "Hue divider", "A rule whose hue travels along it and with time.", (30, 1),
        [el("rule", "$id", foreground="$c", pattern={"glyphs": ["─", "·", "─", "━"], "stepUs": 150000}, paintHook="rule-hue")]))
    out.append(component(
        "metric-tile", "Metric tile", "A framed tile: a caption, a number in segments and a gauge under it.", (28, 9),
        [card("$id", title="$(caption)", padding=pad(2, 0, 2, 0)),
         column("$id-col", "$id", gap=1, items=[{"growColumns": True, "growRows": True}, {"growColumns": True}]),
         el("digits", "$id-value", "$id-col", value=rounded(wave(38, 74, 8)), face="segments", sampling="braille",
            stroke=1, foreground="$bright"),
         el("progress", "$id-bar", "$id-col", value=rounded(wave(38, 74, 8)), maximum=100, ramp={"kind": "braille-right"},
            filled={"foreground": "$a", "background": "$deep"}, remaining={"foreground": "$line", "background": "$deep"})],
        params={"caption": {"default": " CPU % ", "help": "The tile's title."}}))
    return out


# ---- writing ------------------------------------------------------------

LOOKS = [("black-creme", "Black creme"), ("lavender-hush", "Lavender hush"), ("sage-embers", "Sage embers"),
         ("liquid-linen", "Liquid linen"), ("diagonal-silk", "Diagonal silk"), ("tidepool", "Tidepool"), ("iris", "Iris"),
         ("dusk-plasma", "Dusk plasma"), ("nebula", "Nebula"), ("chromatic-type", "Chromatic type"),
         ("quiet-machinery", "Quiet machinery"), ("small-pocket", "Small pocket"), ("pearl-signal", "Pearl signal"),
         ("split-light", "Split light"), ("braille-field", "Braille field"), ("plasma-360", "Plasma 360")]

READERS = [("ink-dissolve", "Ink dissolve"), ("velvet-dissolve", "Velvet dissolve"), ("rising-ink", "Rising ink"),
           ("ink-tide", "Ink tide"), ("curtain-type", "Curtain type"), ("iris-type", "Iris type"),
           ("satellite-type", "Satellite type"), ("constellation-type", "Constellation type"), ("comet-stitch", "Comet stitch"),
           ("prism-weave", "Prism weave"), ("weft-left", "Weft"), ("elastic-type", "Elastic type"), ("keystep", "Keystep"),
           ("orbital-type", "Orbital type")]


def writing():
    out = []
    for look, title in LOOKS:
        entry = STARTERS[f"{title} prompt"]
        fields = control(copy.deepcopy(entry["fields"]))
        options = fields.setdefault("lookOptions", {})
        options.update({"palette": list(ACCENTS), "base": "$ink", "foreground": "$text", "starPalette": ["$bright", "$c", "$e"]})
        out.append(component(f"prompt-{look}", f"{title} prompt", entry["hint"] + " Coloured from the palette.",
                             (entry["width"], entry["height"]), [el("prompt", "$id", **fields)]))
    op, fields, _ = starter("Prompt")
    out.append(component("command-prompt", "Command prompt", "A framed line to type a command into, with a prefix.", (40, 3),
                         [el(op, "$id", **fields)]))
    op, fields, parts = starter("Starlit prompt")
    out.append(component("starlit-prompt", "Starlit prompt", STARTERS["Starlit prompt"]["hint"], (40, 3), parts + [el(op, "$id", **fields)]))
    out.append(component(
        "notes", "Notes", "A framed editor to write in.", (36, 7),
        [card("$id", title="NOTES", padding=pad(1, 0, 1, 0)),
         el("editor", "$id-text", "$id", text="$(text)", wrap="word", style=copy.deepcopy(CONTROL))],
        params={"text": {"default": "Write here. The editor keeps its text in snapshots.", "help": "The starting text."}}))
    out.append(component(
        "reader", "Reader", "A read-only document in a frame, scrolled with the keys.", (40, 9),
        [card("$id", title="$(title)", padding=pad(1, 0, 1, 0)),
         el("editor", "$id-text", "$id", readOnly=True, wrap="word",
            text="Night shift notes.\n\nThe east array came back at 02:10. Two hosts still answer slowly; the queue drains by four.",
            style={"normal": {"foreground": "$text", "background": "$deep"}, "focused": {"foreground": "$bright", "background": "$deep"}})],
        params={"title": {"default": " READER ", "help": "The frame's title."}}))
    for transition, title in READERS:
        out.append(component(
            f"reader-{transition}", f"{title} reader", f"A paragraph that arrives in the {title.lower()} transition.", (36, 6),
            [card("$id", padding=pad(2, 1, 2, 1)),
             el("text-effect", "$id-text", "$id", text="$(text)", layout={"columns": {"max": 30, "bounded": True}, "wrap": "word"},
                foreground="$text", transition=transition, startUs=0, frameUs=16000)],
            params={"text": {"default": "Words arrive the way light does: a little at a time.", "help": "The paragraph."}},
            preview={"atUs": 5000000}))
    op, fields, parts = starter("Spectrum text")
    out.append(component("spectrum-title", "Spectrum title", "A title whose colour steps round the hue wheel and turns.", (30, 1),
                         parts + [el(op, "$id", **fields)]))
    out.append(component(
        "glass-caption", "Glass caption", "A caption mixed over whatever lies beneath it.", (24, 1),
        [el("mix-text", "$id", text="$(text)", ink={"color": "$bright", "alpha": 0.9}, scrim={"color": "$c", "alpha": 0.22})],
        params={"text": {"default": "Glass over the night", "help": "The caption."}}))
    out.append(component(
        "ink-in-title", "Ink-in title", "A title that scrambles in cluster by cluster.", (34, 1),
        [el("text-effect", "$id", text="$(text)", foreground="$bright", frameUs=16000,
            effect={"durationUs": 420000, "schedule": {"staggerUs": 28000}, "visibility": "reveal", "opacityEasing": "ease-out",
                    "glyphs": {"kind": "scramble", "alphabet": ["a", "e", "n", "r", "s", "t", "·", ":", "░", "▒"], "intervalUs": 40000}})],
        params={"text": {"default": "Every letter has an entrance", "help": "The title."}}))
    return out


# ---- sky and atmosphere ---------------------------------------------------

def flight_turn(yaw=20, pitch=-6, roll=-8, degrees=60, bank=18, seconds=24, speed=7):
    return {"kind": "steps", "origin": {"position": [0, 0, 0], "yaw": yaw, "pitch": pitch, "roll": roll},
            "lookPitchMin": -90, "lookPitchMax": 90,
            "steps": [{"kind": "turn", "durationUs": int(seconds * 1e6), "speed": speed, "degrees": degrees, "bank": bank, "coordinated": True}]}


def sky_view(flight=None):
    view = {"background": "$ink", "fovDegrees": 70, "nearDepth": 0.1, "farDepth": 1000}
    if flight:
        view["camera"] = {"flight": flight, "exposureUs": 100000}
    return view


SKIES = [("solid", "Solid sky", "A plain sky field of one colour."),
         ("linear", "Linear sky", "A slow linear sweep of the sky field."),
         ("plasma", "Plasma sky", "Plasma clouds drifting behind stars."),
         ("wave", "Wave sky", "Bands of the sky field bending in a travelling wave."),
         ("caustic", "Caustic sky", "Light caught in moving water."),
         ("contours", "Contour sky", "Contours drifting under the stars."),
         ("haze", "Haze sky", "Clouds of deep colour turning through every hue.")]

WEATHERS = [("chrysanthemum", "Chrysanthemum", "Chrysanthemum"), ("pearl-bloom", "Pearl bloom", "Pearl bloom"),
            ("starburst", "Starburst", "Starburst"), ("livewire", "Livewire", "Livewire"), ("snowglobe", "Snow globe", "Snow globe"),
            ("fractured-sun", "Fractured sun", None), ("hearth-spray", "Hearth spray", None), ("corona-flare", "Corona flare", None),
            ("autumn-drift", "Autumn drift", None), ("silver-squall", "Silver squall", None), ("copper-cinders", "Copper cinders", None),
            ("wire-rain", "Wire rain", None), ("pearl-flurry", "Pearl flurry", None), ("branchlight", "Branchlight", None)]

SURFACES = [("silk-tide", "Silk tide"), ("satin-rings", "Satin rings"), ("opal-fronts", "Opal fronts"), ("interference-tide", "Interference tide")]

STAGES = [("aurora", "Aurora stage"), ("concentric", "Ring stage"), ("chevrons", "Chevron stage"), ("interference", "Interference stage"),
          ("moire", "Moire stage"), ("diamond", "Diamond stage"),
          ("solid", "Solid stage"), ("linear", "Linear stage"), ("diagonal", "Diagonal stage"), ("wave", "Wave stage"),
          ("rotating-linear", "Turning stage")]


def sky():
    out = []
    for name, title, description in SKIES:
        options = {"background": "$ink"}
        if name == "haze":
            options.update({"hazeDepth": 0.7, "hazeTurnSeconds": 60})
        out.append(component(
            f"sky-{name}", title, description + " Stars in front, under a camera in a banked turn.", (60, 16),
            [el("backdrop", "$id", layers=[{"kind": "field", "field": {"sky": name, "skyOptions": options}},
                                         {"kind": "stars", "stars": {"sky": "source"}}],
                view=sky_view(flight_turn()), frameUs=16666)]))
    out.append(component(
        "study-stars", "Study stars", "A lattice of twinkling braille stars over drifting contours, turning slowly.", (60, 16),
        [el("backdrop", "$id", layers=[{"kind": "field", "field": {"sky": "solid", "skyOptions": {"background": "$ink"}}},
                                     {"kind": "stars", "stars": {"sky": "study"}}],
            view=sky_view(flight_turn(degrees=40, seconds=30, speed=4)), frameUs=16666)]))
    out.append(component(
        "source-stars", "Source stars", "Glyph stars streaking past a banking flight.", (60, 16),
        [el("backdrop", "$id", layers=[{"kind": "field", "field": {"sky": "solid", "skyOptions": {"background": "$ink"}}},
                                     {"kind": "stars", "stars": {"sky": "source"}}],
            view=sky_view(flight_turn(yaw=-18, pitch=8, roll=12, degrees=-90, bank=32, seconds=18, speed=9)), frameUs=16666)]))
    op, fields, _ = starter("Starfield")
    fields["layers"][0]["stars"]["style"]["palette"] = ["$bright", "$text", "$c", "$d", "$e"]
    fields["layers"][0]["stars"]["style"]["peak"] = "$bright"
    out.append(component("cruise-stars", "Cruising stars", "Twinkling stars in three dimensions, cruising forward.", (60, 16),
                         [el(op, "$id", **fields)]))
    out.append(component(
        "night-sky", "Night sky", "A flat sky of stars that flare and fade, fixed to the screen.", (60, 16),
        [el("backdrop", "$id", layers=[{"kind": "cells", "cells": {"stars": {
            "seed": 3, "density": 0.06, "glyphs": "·.+*", "palette": ["$bright", "$c", "$d"],
            "twinkle": {"shape": "pulse", "periodUs": 2600000, "periodRangeUs": 5800000, "exponent": 4, "peak": 1}}}}],
            view={"background": "$ink"})]))
    out.append(component(
        "warp", "Warp", "A starfield flying over the warp window background.", (60, 16),
        [el("backdrop", "$id", windowBackground="warp",
            windowBackgroundOptions={"palette": {"colors": list(ACCENTS), "background": "$ink", "ink": "$text"}},
            view={"background": "$ink", "camera": {"pose": {"position": [0, 10, 48], "pitch": -8}}, "fovDegrees": 65,
                  "nearDepth": 0.15, "farDepth": 500}, frameUs=16666)]))
    for weather, title, label in WEATHERS:
        if label:
            op, fields, _ = starter(label)
        else:
            stepped = weather in ("silver-squall", "snowglobe")
            if stepped:
                options = {"camera": {"position": [0, 8, 40], "yaw": 0, "pitch": 0}, "viewportRows": 16}
                op, fields = "layer-view", {"raster": {"sampling": "hybrid"}, "background": "$ink", "frameUs": 16666,
                                            "draws": [{"weather": weather, "weatherOptions": options}]}
            else:
                # The stock study camera, the emitter above the ground, drawn and painted as the weather catalogue shows it.
                options = {"emitter": [0, 9, 0], "viewportRows": 16, "repeatUs": 3000000}
                op, fields = "layer-view", {"raster": {"sampling": "hybrid"}, "background": "$ink", "frameUs": 16666,
                                            "draws": [{"weather": weather, "weatherOptions": options}],
                                            "paints": [{"weather": weather, "weatherOptions": options}]}
        out.append(component(f"weather-{weather}", title, f"The {title.lower()} weather on a layer view.", (48, 16), [el(op, "$id", **fields)]))
    for surface, title in SURFACES:
        out.append(component(
            f"surface-{surface}", title, f"The {title.lower()} surface field, rippling without end.", (40, 12),
            [el("layer-view", "$id", raster={"sampling": "hybrid"}, background="$ink", frameUs=16666,
                draws=[{"surfaceField": surface, "surfaceFieldOptions": {"x": 20, "y": 6, "continuous": True}}])],
            preview={"atUs": 5000000}))
    for stage, title in STAGES:
        out.append(component(
            f"stage-{stage}", title, f"The {stage} stage background in the palette's accents, under twinkling stars.", (60, 16),
            [el("backdrop", "$id", stage=stage, view={"background": "$ink"}, frameUs=16666,
                stageOptions={"pattern": {"palette": list(ACCENTS), "base": "$ink"}, "starColors": ["$bright", "$c"]})]))
    op, fields, _ = starter("Embers")
    out.append(component("embers", "Embers", "Sparks drifting upward and fading.", (40, 12), [el(op, "$id", **fields)]))
    op, fields, _ = starter("Drift")
    out.append(component("drift", "Drift", "Particles drifting across in straight lines.", (40, 12), [el(op, "$id", **fields)]))
    op, fields, parts = starter("Haze")
    out.append(component("haze-plate", "Haze plate", "A slow aurora of the palette's deepest colours behind everything.", (60, 16),
                         parts + [el(op, "$id", **fields)]))
    return out


# ---- windows ---------------------------------------------------------------

BACKGROUNDS = [("aurora", "Aurora"), ("plasma", "Plasma"), ("tunnel", "Tunnel"), ("moire", "Moire"), ("caustics", "Caustics"),
               ("vortex", "Vortex"), ("contours", "Contours"), ("woven", "Woven"), ("wave", "Wave"), ("diamond", "Diamond"),
               ("linear", "Linear"), ("double-axis", "Double axis"), ("bilinear", "Bilinear"), ("checker", "Checker")]

TRANSITIONS = [("lamp-genie", "Genie"), ("portal-fold", "Portal"), ("venetian", "Venetian"), ("petal-bloom", "Petal"),
               ("fragment-scatter", "Scatter"), ("origami", "Origami"), ("vortex-fold", "Vortex fold"), ("circular-iris", "Iris"),
               ("shard-burst", "Shard"), ("ribbon-unfurl", "Ribbon"), ("concertina", "Concertina"), ("gravity-well", "Gravity well")]


def window_frame(title, lines, columns=24, rows=10):
    """A window as a frame of cells (a panel mesh's source): a rounded border, a title and lines of text."""
    cells = []
    for y in range(rows):
        for x in range(columns):
            fill = "$raised" if y < 3 else "$deep"
            if y == 0 or y == rows - 1:
                glyph = {0: 0x256D if y == 0 else 0x2570, columns - 1: 0x256E if y == 0 else 0x256F}.get(x, 0x2500)
                cells.append([glyph, "$line", fill])
            elif x in (0, columns - 1):
                cells.append([0x2502, "$line", fill])
            else:
                text = title if y == 1 else lines[y - 3] if 3 <= y - 0 < 3 + len(lines) else ""
                k = x - 2
                ch = text[k] if 0 <= k < len(text) else " "
                cells.append([ord(ch), "$bright" if y == 1 else "$text", fill])
    return el("frame", "$id-frame", size={"columns": columns, "rows": rows}, cells=cells)


def windows():
    out = []
    for name, title in BACKGROUNDS:
        out.append(component(
            f"background-{name}", f"{title} window", f"A framed window over the {name} window background, in the palette's accents.", (40, 12),
            [el("box", "$id", kind="stack", item={"growColumns": True, "growRows": True}),
             el("shade", "$id-field", "$id", background=name, repaintUs=16666,
                backgroundOptions={"sampling": "braille", "palette": {"colors": list(ACCENTS), "background": "$ink", "ink": "$text"}}),
             el("mix-frame", "$id-frame", "$id", glyphs={"style": "rounded"}, ink={"color": "$line", "alpha": 1},
                scrim={"color": "$ink", "alpha": 0.15}),
             el("box", "$id-page", "$id", kind="column", padding=pad(2, 1, 2, 1), item={"growColumns": True}),
             el("mix-text", "$id-title", "$id-page", text="$(title)", ink={"color": "$bright", "alpha": 1}, scrim={"color": "$ink", "alpha": 0.6})],
            params={"title": {"default": title.upper(), "help": "The window's caption."}}))
    for name, title in TRANSITIONS:
        out.append(component(
            f"window-{name}", f"{title} window", f"A window that arrives in the {name} window transition, again and again.", (40, 14),
            [window_frame(title.upper(), ["A window arriving", "in a stock", "transition."]),
             el("panel-mesh", "$id", clock={"expression": {"time": "us"}},
                meshes=[{"source": "$id-frame", "region": {"x": 0, "y": 0, "columns": 24, "rows": 10},
                         "viewport": {"x": 0, "y": 0, "columns": 40, "rows": 14}, "transition": name,
                         "transitionOptions": {"width": 22, "height": 18, "camera": {"position": [0, 0, 22]}, "repeatUs": 2600000}}])],
            preview={"atUs": 600000}))
    op, fields, _ = starter("Glass pane")
    out.append(component("glass-pane", "Glass pane", "A translucent pane with a caption over what lies beneath.", (24, 2), [el(op, "$id", **fields)]))
    op, fields, parts = starter("Modal")
    out.append(component("modal-card", "Modal card", "A layer over the content holding a card.", (36, 9),
                         [el(op, "$id", **fields)] + parts))
    op, fields, parts = starter("Workspace")
    out.append(component("workspace", "Workspace", "A window you can drag and dock.", (40, 10), [el(op, "$id", **fields)] + parts))
    out.append(component(
        "titled-window", "Titled window", "A window with title-bar controls over its content.", (36, 8),
        [card("$id", padding=pad(1, 0, 1, 0)),
         column("$id-col", "$id", items=[{"growColumns": True}, {"growColumns": True, "growRows": True}]),
         row("$id-bar", "$id-col", items=[{"growColumns": True}, {"columns": {"min": 11, "max": 11, "bounded": True}}]),
         el("label", "$id-title", "$id-bar", text="$(title)", foreground="$dim"),
         el("window-chrome", "$id-chrome", "$id-bar", **starter("Window controls")[1]),
         el("label", "$id-body", "$id-col", text="The content of the window, wrapped to its width.", wrap="word", foreground="$text")],
        params={"title": {"default": "INSPECTOR", "help": "The window's title."}}))
    op, fields, parts = starter("Screened plate")
    out.append(component("screened-plate", "Screened plate", "A plate that screens its colour over whatever lies beneath it.", (24, 6),
                         parts + [el(op, "$id", **fields), el("label", "$id-caption", "$id", text="Screened plate", foreground="$bright")]))
    op, fields, _ = starter("Glass frame")
    out.append(component("glass-frame", "Glass frame", "A frame mixed over what lies beneath.", (24, 6), [el(op, "$id", **fields)]))
    out.append(component(
        "sky-window", "Sky window", "A panel of text in front of a haze sky with stars.", (48, 14),
        [el("box", "$id", kind="stack", item={"growColumns": True, "growRows": True}),
         el("backdrop", "$id-sky", "$id", hitTestable=False, frameUs=16666,
            layers=[{"kind": "field", "field": {"sky": "haze", "skyOptions": {"background": "$ink", "hazeDepth": 0.7, "hazeTurnSeconds": 60}}},
                    {"kind": "stars", "stars": {"sky": "source"}}], view=sky_view(flight_turn())),
         el("box", "$id-page", "$id", kind="column", padding=pad(6, 3, 6, 3), item={"growColumns": True, "growRows": True}),
         el("shade", "$id-pane", "$id-page", glass={"color": "$deep", "alpha": 0.8, "lines": ["$(title)", "Glass over a turning sky."],
                                                     "ink": ["$bright", "$dim"], "indent": 2})],
        params={"title": {"default": "ARRIVALS", "help": "The pane's first line."}}))
    return out


# ---- motion ----------------------------------------------------------------

FLIGHTS = {
    "cruise": ("Cruise", "Straight ahead at a steady speed.",
               {"kind": "cruise", "cruiseSpeed": 3},
               {"azimuth": {"expression": {"multiply": [{"time": "s"}, 0.15]}}, "elevation": 0.25}),
    "banked-turn": ("Banked turn", "A long coordinated turn, banked into it.",
                    {"kind": "steps", "origin": {"position": [0, 0, 0], "yaw": 0, "pitch": -4, "roll": 0}, "lookPitchMin": -90, "lookPitchMax": 90,
                     "steps": [{"kind": "turn", "durationUs": 40000000, "speed": 6, "degrees": 180, "bank": 28, "coordinated": True},
                               {"kind": "turn", "durationUs": 40000000, "speed": 6, "degrees": 180, "bank": 28, "coordinated": True}]},
                    {"azimuth": {"expression": {"multiply": [{"time": "s"}, 0.5]}}, "elevation": wave(0.1, 0.4, 10)}),
    "orbit": ("Orbit", "Circling a point ahead, always looking at it.",
              {"kind": "orbit", "origin": {"position": [0, 0, 30], "yaw": 0, "pitch": 0, "roll": 0},
               "orbit": {"law": "stable", "target": [0, 0, 0], "periodSeconds": 40, "bank": 10}},
              {"azimuth": {"expression": {"multiply": [{"time": "s"}, 0.4]}}, "elevation": 0.35}),
    "climb-dive": ("Climb and dive", "Climbing, levelling and diving, in turn.",
                   {"kind": "steps", "origin": {"position": [0, 0, 0], "yaw": 0, "pitch": 0, "roll": 0}, "lookPitchMin": -90, "lookPitchMax": 90,
                    "steps": [{"kind": "climb", "durationUs": 6000000, "speed": 6, "degrees": 25},
                              {"kind": "cruise", "durationUs": 4000000, "speed": 6},
                              {"kind": "dive", "durationUs": 6000000, "speed": 6, "degrees": 25},
                              {"kind": "cruise", "durationUs": 4000000, "speed": 6},
                              {"kind": "dive", "durationUs": 6000000, "speed": 6, "degrees": 25},
                              {"kind": "climb", "durationUs": 6000000, "speed": 6, "degrees": 25},
                              {"kind": "cruise", "durationUs": 30000000, "speed": 6}]},
                   {"elevation": wave(-0.45, 0.85, 12), "azimuth": {"expression": {"multiply": [{"time": "s"}, 0.1]}}}),
    "fly-by": ("Fly-by", "Fast past the scene, with a quick turn at the end.",
               {"kind": "steps", "origin": {"position": [0, 0, 0], "yaw": 25, "pitch": 0, "roll": 0}, "lookPitchMin": -90, "lookPitchMax": 90,
                "steps": [{"kind": "cruise", "durationUs": 5000000, "speed": 22},
                          {"kind": "turn", "durationUs": 4000000, "speed": 14, "degrees": -50, "bank": 35, "coordinated": True},
                          {"kind": "cruise", "durationUs": 5000000, "speed": 22},
                          {"kind": "turn", "durationUs": 4000000, "speed": 14, "degrees": 50, "bank": 35, "coordinated": True},
                          {"kind": "cruise", "durationUs": 60000000, "speed": 22}]},
               {"distance": track([(0, 7.5, "ease-in-out"), (4, 2.8, "ease-in-out"), (8, 7.5, None)]), "azimuth": wave(-0.9, 0.9, 8)}),
    "slow-pan": ("Slow pan", "Standing still and turning the view slowly across.",
                 {"kind": "steps", "origin": {"position": [0, 0, 0], "yaw": -30, "pitch": 0, "roll": 0}, "lookPitchMin": -90, "lookPitchMax": 90,
                  "steps": [{"kind": "turn", "durationUs": 30000000, "speed": 0.2, "degrees": 60, "bank": 0},
                            {"kind": "turn", "durationUs": 30000000, "speed": 0.2, "degrees": -60, "bank": 0}]},
                 {"azimuth": wave(-0.6, 0.6, 20), "elevation": 0.2}),
    "roam": ("Roam", "Wandering: turns, climbs, a roll and dives at different speeds.",
             {"kind": "steps", "origin": {"position": [0, 0, 0], "yaw": 10, "pitch": 0, "roll": 0}, "lookPitchMin": -90, "lookPitchMax": 90,
              "steps": [{"kind": "turn", "durationUs": 8000000, "speed": 5, "degrees": 70, "bank": 20, "coordinated": True},
                        {"kind": "climb", "durationUs": 5000000, "speed": 5, "degrees": 15},
                        {"kind": "roll", "durationUs": 4000000, "speed": 5, "degrees": 360},
                        {"kind": "dive", "durationUs": 5000000, "speed": 7, "degrees": 15},
                        {"kind": "turn", "durationUs": 9000000, "speed": 6, "degrees": -110, "bank": 30, "coordinated": True},
                        {"kind": "cruise", "durationUs": 5000000, "speed": 8},
                        {"kind": "turn", "durationUs": 20000000, "speed": 5, "degrees": 200, "bank": 18, "coordinated": True}]},
             {"azimuth": {"expression": {"add": [{"multiply": [{"time": "s"}, 0.2]}, {"wave": {"shape": "sine", "periodUs": 9000000, "min": -0.4, "max": 0.4}}]}},
              "elevation": wave(-0.2, 0.7, 13), "distance": wave(3.4, 6, 17)}),
}

EASINGS = ["linear", "ease-in", "ease-out", "ease-in-out", "smooth", "smoother", "sine", "step-start", "step-end", "cubic-in-out", "bounce-out", "spring"]


def motion():
    out = []
    for name, (title, description, flight, orbit) in FLIGHTS.items():
        camera = {"flight": flight, "exposureUs": 100000}
        out.append(component(
            f"flight-{name}", f"{title} flight", description + " Placed on its own it flies over stars; dropped on a backdrop, a layer view or a model view, it flies that camera.",
            (60, 16),
            [el("backdrop", "$id", frameUs=16666, layers=[{"kind": "field", "field": {"sky": "solid", "skyOptions": {"background": "$ink"}}},
                                                        {"kind": "stars", "stars": {"sky": "source"}}],
                view={"background": "$ink", "fovDegrees": 70, "nearDepth": 0.1, "farDepth": 1000, "camera": camera})],
            targets={"backdrop": {"view": {"camera": camera}}, "layer-view": {"view": {"camera": {"flight": flight}}}, "model-view": orbit}))
    for easing in EASINGS:
        out.append(component(
            f"ease-{easing}", f"Easing: {easing}", f"A bar that fills and empties with the {easing} easing.", (30, 2),
            [column("$id", items=[{"growColumns": True}, {"growColumns": True}]),
             el("label", "$id-name", "$id", text=easing, foreground="$dim"),
             el("progress", "$id-bar", "$id", maximum=100, ramp={"kind": "eighths-right"},
                value=rounded(track([(0, 0, easing), (1.6, 100, easing), (3.2, 0, None)])),
                filled={"foreground": "$c", "background": "$raised"}, remaining={"foreground": "$line", "background": "$raised"})],
            preview={"atUs": 800000}))
    out.append(component(
        "slide-in", "Slide in", "A title that slides in from the left and settles.", (40, 1),
        [el("box", "$id", kind="row", padding={"left": rounded(track([(0, 30, "ease-out"), (1.2, 0, None)], "once")),
                                               "top": 0, "right": 0, "bottom": 0}, item={"growColumns": True}),
         el("label", "$id-text", "$id", text="$(text)", foreground="$bright")],
        params={"text": {"default": "ARRIVING", "help": "The title."}}))
    out.append(component(
        "drop-in", "Drop in", "A line that drops from above and bounces into place.", (30, 6),
        [el("box", "$id", kind="column", padding={"left": 0, "right": 0, "bottom": 0,
                                                  "top": rounded(track([(0, 0, "bounce-out"), (1.4, 5, None)], "once"))},
            item={"growColumns": True}),
         el("label", "$id-text", "$id", text="$(text)", foreground="$bright")],
        params={"text": {"default": "Settled.", "help": "The line."}}))
    out.append(component(
        "count-up", "Count up", "Digits that count up from zero with an ease, once.", (28, 5),
        [el("digits", "$id", value=rounded(track([(0, 0, "ease-out"), (2.5, 9999, None)], "once")), face="segments",
            sampling="braille", stroke=1, foreground="$c")]))
    out.append(component(
        "breathing-bar", "Breathing bar", "A bar that breathes in and out on a sine.", (30, 1),
        [el("progress", "$id", value=rounded(wave(10, 90, 4)), maximum=100, ramp={"kind": "braille-right"},
            filled={"foreground": "$e", "background": "$deep"}, remaining={"foreground": "$line", "background": "$deep"})]))
    out.append(component(
        "marquee-rule", "Marquee rule", "A rule whose pattern travels along it.", (30, 1),
        [el("rule", "$id", foreground="$c", pattern={"glyphs": ["─", "─", "─", "━", "─", "─", "·", "─"], "stepUs": 90000})]))
    out.append(component(
        "ping-pong", "Ping-pong", "A bar that runs to the end and back, smoothly.", (30, 1),
        [el("progress", "$id", maximum=100, ramp={"kind": "eighths-right"},
            value=rounded(track([(0, 0, "smoother"), (2, 100, None)], "ping-pong")),
            filled={"foreground": "$b", "background": "$raised"}, remaining={"foreground": "$raised", "background": "$raised"})]))
    out.append(component(
        "staggered-lines", "Staggered lines", "Three lines that arrive one after another.", (34, 3),
        [column("$id", items=[{"growColumns": True}] * 3)] +
        [el("text-effect", f"$id-line{i}", "$id", text=text, foreground=color, transition="departure-board", startUs=600000 * i, frameUs=16000)
         for i, (text, color) in enumerate([("FIRST, THE TITLE", "$bright"), ("then the line under it", "$text"), ("and last the note", "$dim")])],
        preview={"atUs": 4000000}))
    return out


# ---- interaction -----------------------------------------------------------

def button(ident, parent, label):
    return el("button", ident, parent, label=label, style=copy.deepcopy(CONTROL))


def interaction():
    out = []
    out.append(component(
        "arm-button", "Arm button", "A button that arms what it controls: its state turns to armed, in the warning colour.", (20, 2),
        [column("$id", items=[{"growColumns": True}, {"growColumns": True}]),
         button("$id-button", "$id", "$(label)"),
         el("label", "$id-state", "$id", text="disarmed", foreground="$dim", background="$ink")],
        params={"label": {"default": "Arm", "help": "The button's label."}},
        rules=[{"when": "activated", "source": "$id-button", "do": "set", "target": "$id-state", "field": "text", "value": "ARMED"},
               {"when": "activated", "source": "$id-button", "do": "set", "target": "$id-state", "field": "foreground", "value": "$warn"}]))
    out.append(component(
        "confirm-dialog", "Confirm dialog", "A button that opens a confirmation layer; Cancel closes it, Delete records the choice.", (40, 10),
        [el("modal-stack", "$id", settle=True),
         column("$id-base", "$id", gap=1, padding=pad(1, 1, 1, 0), items=[{"columns": {"min": 12, "max": 12, "bounded": True}}, {"growColumns": True}]),
         button("$id-open", "$id-base", "Delete…"),
         el("label", "$id-state", "$id-base", text="Nothing deleted.", foreground="$dim"),
         el("modal-layer", "$id-layer", "$id", bounds={"x": 4, "y": 2, "columns": 32, "rows": 6}, dismissible=True),
         card("$id-card", "$id-layer", title="CONFIRM", border="$c", fill="$raised", padding=pad(2, 1, 2, 0)),
         column("$id-body", "$id-card", gap=1, items=[{"growColumns": True}, {"growColumns": True}]),
         el("label", "$id-question", "$id-body", text="Delete the report?", foreground="$text"),
         row("$id-buttons", "$id-body", gap=2, items=[{"columns": {"min": 10, "max": 10, "bounded": True}}] * 2),
         button("$id-cancel", "$id-buttons", "Cancel"),
         button("$id-ok", "$id-buttons", "Delete")],
        hidden=["$id-layer"],
        rules=[{"when": "activated", "source": "$id-open", "do": "show", "target": "$id-layer"},
               {"when": "activated", "source": "$id-cancel", "do": "hide", "target": "$id-layer"},
               {"when": "activated", "source": "$id-ok", "do": "set", "target": "$id-state", "field": "text", "value": "Report deleted."},
               {"when": "activated", "source": "$id-ok", "do": "set", "target": "$id-state", "field": "foreground", "value": "$bad"},
               {"when": "activated", "source": "$id-ok", "do": "hide", "target": "$id-layer"}]))
    out.append(component(
        "checkbox-meter", "Checkbox meter", "A checkbox that fills its bar when checked and empties it when not.", (24, 2),
        [column("$id", items=[{"growColumns": True}, {"growColumns": True}]),
         el("checkbox", "$id-box", "$id", label="$(label)", checked=False, style=copy.deepcopy(CONTROL)),
         el("progress", "$id-bar", "$id", value=0, maximum=1, ramp={"kind": "eighths-right"},
            filled={"foreground": "$good", "background": "$raised"}, remaining={"foreground": "$line", "background": "$raised"})],
        params={"label": {"default": "Telemetry", "help": "The checkbox's label."}},
        rules=[{"when": "checkbox-changed", "source": "$id-box", "do": "set", "target": "$id-bar", "field": "value", "from": "event-value"}]))
    for kind, title, rows_ in (("list", "Choice readout", 5), ("radio", "Radio readout", 4), ("select", "Select readout", 2)):
        entries = [{"label": x} for x in (["Velvet", "Tidal", "Copper", "Pearl"] if kind == "list" else ["Hourly", "Daily", "Weekly"])]
        out.append(component(
            f"{kind}-readout", title, f"A {kind} whose selection is read out as a number beside it.", (30, rows_),
            [row("$id", gap=2, items=[{"growColumns": True, "growRows": True}, {"columns": {"min": 8, "max": 8, "bounded": True}}]),
             el("choice", "$id-choice", "$id", kind=kind, entries=entries, selected=0, style=copy.deepcopy(CONTROL)),
             el("digits", "$id-index", "$id", value=0, face="segments", sampling="braille", stroke=1, foreground="$c")],
            rules=[{"when": "choice-changed", "source": "$id-choice", "do": "set", "target": "$id-index", "field": "value", "from": "event-value"}]))
    states = [("Start", "running", "$good"), ("Pause", "paused", "$warn"), ("Stop", "stopped", "$bad")]
    commands = [column("$id", items=[{"growColumns": True}, {"growColumns": True}]),
                row("$id-buttons", "$id", gap=1, items=[{"columns": {"min": 9, "max": 9, "bounded": True}}] * 3)]
    rules = []
    for label, state, color in states:
        commands.append(button(f"$id-{label.lower()}", "$id-buttons", label))
        rules.append({"when": "activated", "source": f"$id-{label.lower()}", "do": "set", "target": "$id-state", "field": "text", "value": state})
        rules.append({"when": "activated", "source": f"$id-{label.lower()}", "do": "set", "target": "$id-state", "field": "foreground", "value": color})
    commands.append(el("label", "$id-state", "$id", text="idle", foreground="$dim"))
    out.append(component("transport", "Transport", "Start, Pause and Stop buttons and the state they set.", (30, 2), commands, rules=rules))
    out.append(component(
        "search-box", "Search box", "A Search button that puts focus in the prompt beside it.", (40, 3),
        [row("$id", gap=1, items=[{"columns": {"min": 10, "max": 10, "bounded": True}, "growRows": True}, {"growColumns": True, "growRows": True}]),
         button("$id-go", "$id", "Search"),
         el("prompt", "$id-prompt", "$id", text="", lines="single-line", prefix="⌕ ", framed=True, border={"style": "rounded"},
            borderInk={"color": "$line", "alpha": 1}, prefixInk={"color": "$c", "alpha": 1}, textInk={"color": "$text", "alpha": 1},
            submitOnEnter=True)],
        rules=[{"when": "activated", "source": "$id-go", "do": "focus", "target": "$id-prompt"}]))
    out.append(component(
        "typing-sparks", "Typing sparks", "A prompt whose every keystroke throws sparks above it.", (40, 8),
        [el("box", "$id", kind="stack", item={"growColumns": True, "growRows": True}),
         el("particle-effect", "$id-sparks", "$id", hitTestable=False, frameIntervalUs=33000, paint={"glyph": "·"},
            emitter={"seed": 7, "startUs": 0, "periodUs": 40000, "birthsPerTick": 2, "emissionLimit": 24, "capacity": 64,
                     "lifetimeMinUs": 500000, "lifetimeMaxUs": 1100000, "origin": {"min": [6, 6], "max": [34, 6]},
                     "velocity": {"min": [-3, -8], "max": [3, -4]}, "acceleration": [0, 4], "birthColor": "$d", "endColor": "$ink",
                     "colorEasing": "ease-in"}),
         el("box", "$id-page", "$id", kind="column", padding=pad(0, 5, 0, 0), item={"growColumns": True, "growRows": True}),
         el("prompt", "$id-prompt", "$id-page", text="", lines="single-line", prefix="❯ ", framed=True, border={"style": "rounded"},
            borderInk={"color": "$line", "alpha": 1}, prefixInk={"color": "$c", "alpha": 1}, textInk={"color": "$text", "alpha": 1})],
        rules=[{"when": "input-effect", "source": "$id-prompt", "do": "set", "target": "$id-sparks", "field": "emitter.startUs", "from": "event-time"}]))
    out.append(component(
        "item-menu", "Item menu", "Three items; pressing one names it below.", (24, 4),
        [column("$id", items=[{"growColumns": True}] * 4)] +
        [el("item", f"$id-item{i}", "$id", label=label, style=copy.deepcopy(CONTROL)) for i, label in enumerate(["Overview", "Logs", "Settings"])] +
        [el("label", "$id-picked", "$id", text="Pick an item.", foreground="$dim")],
        rules=[{"when": "activated", "source": f"$id-item{i}", "do": "set", "target": "$id-picked", "field": "text", "value": f"Showing {label}."}
               for i, label in enumerate(["Overview", "Logs", "Settings"])]))
    out.append(component(
        "tabs", "Tabs", "Three tab buttons that change the page under them.", (36, 5),
        [column("$id", items=[{"growColumns": True}, {"growColumns": True, "growRows": True}]),
         row("$id-tabs", "$id", gap=1, items=[{"columns": {"min": 10, "max": 10, "bounded": True}}] * 3),
         button("$id-tab0", "$id-tabs", "Summary"), button("$id-tab1", "$id-tabs", "Events"), button("$id-tab2", "$id-tabs", "Owners"),
         card("$id-page", "$id", padding=pad(1, 0, 1, 0)),
         el("label", "$id-text", "$id-page", text="Twelve services, all answering.", wrap="word", foreground="$text")],
        rules=[{"when": "activated", "source": f"$id-tab{i}", "do": "set", "target": "$id-text", "field": "text", "value": text}
               for i, text in enumerate(["Twelve services, all answering.", "02:10 east array back. 02:14 queue drained.",
                                         "Platform team; on call: R. Ames."])]))
    out.append(component(
        "reveal-details", "Reveal details", "A More button that shows a panel of details; the panel's Less button hides it again.", (34, 6),
        [column("$id", items=[{"columns": {"min": 8, "max": 8, "bounded": True}}, {"growColumns": True, "growRows": True}]),
         button("$id-more", "$id", "More"),
         card("$id-details", "$id", fill="$raised", padding=pad(1, 0, 1, 0)),
         column("$id-body", "$id-details", items=[{"growColumns": True}, {"columns": {"min": 8, "max": 8, "bounded": True}}]),
         el("label", "$id-text", "$id-body", text="Build 4102 · 38 s · cache warm", foreground="$text"),
         button("$id-less", "$id-body", "Less")],
        hidden=["$id-details"],
        rules=[{"when": "activated", "source": "$id-more", "do": "show", "target": "$id-details"},
               {"when": "activated", "source": "$id-less", "do": "hide", "target": "$id-details"}]))
    out.append(component(
        "notify-button", "Notify button", "A button that brings up a notification card.", (36, 7),
        [column("$id", gap=1, items=[{"columns": {"min": 10, "max": 10, "bounded": True}}, {"growColumns": True, "growRows": True}]),
         button("$id-go", "$id", "Notify"),
         el("notification", "$id-card", "$id", notification=1, title="Heads up", message="The nightly copy has started.", dismissLabel="OK",
            dismissible=True, style=copy.deepcopy(CONTROL))],
        hidden=["$id-card"],
        rules=[{"when": "activated", "source": "$id-go", "do": "show", "target": "$id-card"}]))
    commands = [column("$id", items=[{"growColumns": True}] * 3)]
    rules = []
    for i, label in enumerate(["Alerts", "Digest", "Night mode"]):
        commands.append(row(f"$id-row{i}", "$id", items=[{"growColumns": True}, {"columns": {"min": 4, "max": 4, "bounded": True}}]))
        commands.append(el("checkbox", f"$id-box{i}", f"$id-row{i}", label=label, checked=False, style=copy.deepcopy(CONTROL)))
        commands.append(el("label", f"$id-dot{i}", f"$id-row{i}", text="●", foreground="$line", align="end"))
        rules.append({"when": "checkbox-changed", "source": f"$id-box{i}", "do": "set", "target": f"$id-dot{i}", "field": "foreground", "value": "$good"})
    out.append(component("settings-list", "Settings list", "Three settings; each lights its dot when switched on.", (26, 3), commands, rules=rules))
    out.append(component(
        "launch-sequence", "Launch sequence", "A Launch button that starts a counter and an arrival line.", (34, 7),
        [column("$id", gap=1, items=[{"columns": {"min": 10, "max": 10, "bounded": True}}, {"growColumns": True}, {"growColumns": True, "growRows": True}]),
         button("$id-go", "$id", "Launch"),
         el("text-effect", "$id-line", "$id", text="LAUNCHED", foreground="$good", transition="station-board", startUs=0, frameUs=16000),
         el("digits", "$id-count", "$id", value=0, face="segments", sampling="braille", stroke=1, foreground="$c")],
        hidden=["$id-line"],
        rules=[{"when": "activated", "source": "$id-go", "do": "show", "target": "$id-line"},
               {"when": "activated", "source": "$id-go", "do": "set", "target": "$id-count", "field": "value", "value": 3}]))
    return out


# ---- the colour picker ------------------------------------------------------

PICKER_ROLES = {role: f"${role}" for role in ("ink", "deep", "raised", "line", "dim", "text", "bright", "b", "c", "warn")}
PAGE_ROLES = {role: f"${role}" for role in ("ink", "deep", "raised", "line", "faint", "dim", "text", "bright", "a", "b", "c", "d", "e", "good", "warn", "bad")}
START = {"color": {"default": {"space": "oklch", "channels": [0.72, 0.13, 250]}, "help": "The colour it opens with."}}


def color_picker():
    """The whole picker in its forms, and pickers put together from its pieces, for taking apart."""
    words = {"title": "COLOUR", "neighbors": "neighbours\nnear", "colorsOf": "The colours of", "fewer": "this terminal shows fewer colours\nfewer colours here",
             "badColor": "Type #rrggbb, or a space and its channels: oklch 0.7 0.12 250."}
    grow = {"growColumns": True, "growRows": True}
    high = lambda n, **more: {"rows": {"min": n, "max": n, "bounded": True}, "growColumns": True, **more}
    wide = lambda n: {"columns": {"min": n, "max": n, "bounded": True}, "growRows": True}
    picker = lambda ident, parent=None, **fields: el("color-picker", ident, parent, colors=dict(PICKER_ROLES), **fields)
    piece = lambda op, ident, parent=None, **fields: el(op, ident, parent, colors=dict(PICKER_ROLES), **fields)
    readout = {"when": "color-changed", "do": "set", "from": "event-text", "field": "text"}
    out = []
    out.append(component(
        "sheet", "Colour picker", "All of it: seven colour spaces, a field, a track for each channel, the colour typed, the colours that go with it, and fifty-six palettes.", (90, 28),
        [picker("$id", color="$(color)", words=words)], params=START))
    # The other forms are the sheet with what differs (pack format 2): a mend in the sheet reaches them all.
    sheet = {"component": "sheet"}
    out.append({"name": "wheel", "title": "Colour wheel", "description": "The whole picker with hue round a wheel and chroma to its edge.",
                "base": sheet, "parts": {"$id": {"form": "wheel"}}})
    out.append({"name": "column", "title": "Colour picker column", "description": "The whole picker in one column, for the side of a page.",
                "base": sheet, "size": [34, 30], "parts": {"$id": {"form": "column"}}})
    out.append({"name": "strip", "title": "Colour strip", "description": "One row for each channel: the colour, its track and its number.",
                "base": sheet, "size": [54, 4], "parts": {"$id": {"form": "strip", "words": None}}})
    out.append({"name": "web-colours", "title": "Web colours",
                "description": "A picker for #rrggbb alone: red, green and blue, HSL and HSV, and no alpha. It can be laid over a picker you have.",
                "base": sheet, "params": {"color": {"default": "#3f8cd8"}},
                "parts": {"$id": {"space": "hsl", "spaces": ["srgb", "hsl", "hsv"], "opaque": True}},
                "targets": {"color-picker": {"space": "hsl", "spaces": ["srgb", "hsl", "hsv"], "opaque": True}}})
    out.append(component(
        "field-and-tracks", "Field and tracks", "A field with the hue and the alpha under it and the colour in words: four pieces that show one colour.", (40, 18),
        [column("$id", items=[grow, high(1), high(1), high(1), high(1)], gap=0),
         piece("color-field", "$id-field", "$id", color="$(color)"),
         el("label", "$id-gap", "$id", text=""),
         piece("color-track", "$id-hue", "$id", channel="hue", **{"with": "$id-field"}),
         piece("color-track", "$id-alpha", "$id", channel="alpha", **{"with": "$id-field"}),
         el("label", "$id-said", "$id", text="Drag a colour.", foreground="$text")],
        params=START, rules=[{**readout, "source": "$id-field", "target": "$id-said"}]))
    out.append(component(
        "wheel-and-tracks", "Wheel and tracks", "A wheel with lightness, chroma and hue beside it, and the colour itself under them.", (64, 18),
        [row("$id", gap=2, items=[wide(36), grow]),
         piece("color-wheel", "$id-wheel", "$id", color="$(color)"),
         column("$id-side", "$id", items=[high(1), high(2), high(1), high(2), high(1), high(2), high(1), grow]),
         el("label", "$id-light", "$id-side", text="lightness", foreground="$dim"),
         piece("color-track", "$id-lightness", "$id-side", channel="lightness", **{"with": "$id-wheel"}),
         el("label", "$id-strength", "$id-side", text="chroma", foreground="$dim"),
         piece("color-track", "$id-chroma", "$id-side", channel="chroma", **{"with": "$id-wheel"}),
         el("label", "$id-turn", "$id-side", text="hue", foreground="$dim"),
         piece("color-track", "$id-hue", "$id-side", channel="hue", **{"with": "$id-wheel"}),
         el("label", "$id-said", "$id-side", text="the colour", foreground="$text"),
         el("panel", "$id-shown", "$id-side", fill="$a")],
        params=START, rules=[{**readout, "source": "$id-wheel", "target": "$id-said"},
                             {"when": "color-changed", "source": "$id-wheel", "do": "set", "target": "$id-shown", "field": "fill", "from": "event-value"}]))
    out.append(component(
        "palette-chooser", "Palette chooser", "Fifty-six palettes to look through; u shows the page beside them in the one that is marked.", (90, 20),
        [row("$id", gap=2, items=[wide(60), grow]),
         picker("$id-list", "$id", parts=["palettes", "hints"], give=True, words=words),
         el("box", "$id-view", "$id", kind="stack", item=grow),
         card("$id-card", "$id-view", title="THE PAGE", border="$c", padding=pad(2, 1, 2, 1)),
         column("$id-page", "$id-card", gap=1, items=[high(1), high(2), high(1), high(1), grow]),
         el("label", "$id-title", "$id-page", text="Harbour lights", foreground="$bright"),
         el("label", "$id-line", "$id-page", text="Twelve boats in, two still out, and the wind going down.", wrap="word", foreground="$text"),
         el("progress", "$id-bar", "$id-page", value=62, maximum=100, ramp={"kind": "eighths-right"},
            filled={"foreground": "$c", "background": "$raised"}, remaining={"foreground": "$line", "background": "$raised"}),
         button("$id-button", "$id-page", "Call the boats"),
         el("label", "$id-note", "$id-page", text="Last call at half past nine.", foreground="$d"),
         el("shade", "$id-over", "$id-view", hitTestable=False, recolor={"roles": dict(PAGE_ROLES), "to": "velvet"})],
        hidden=["$id-over"],
        rules=[{"when": "palette-given", "source": "$id-list", "do": "set", "target": "$id-over", "field": "recolor.to", "from": "event-text"},
               {"when": "palette-given", "source": "$id-list", "do": "show", "target": "$id-over"}]))
    strip = lambda ident, color: picker(ident, "$id-side", form="strip", color=color)
    out.append(component(
        "colour-story", "Colour story", "A ground, an ink and an accent, each with its strip, on a card that wears them.", (84, 15),
        [row("$id", gap=2, items=[wide(50), grow]),
         column("$id-side", "$id", items=[high(1), high(4), high(1), high(4), high(1), high(4)]),
         el("label", "$id-one", "$id-side", text="ground", foreground="$dim"), strip("$id-ground", "$deep"),
         el("label", "$id-two", "$id-side", text="ink", foreground="$dim"), strip("$id-inks", "$bright"),
         el("label", "$id-three", "$id-side", text="accent", foreground="$dim"), strip("$id-accent", "$d"),
         el("panel", "$id-card", "$id", fill="$deep", padding=pad(3, 2, 3, 2)),
         column("$id-page", "$id-card", gap=1, items=[high(5), grow]),
         el("label", "$id-said", "$id-page", text="Every boat that left this morning is home, and the harbour lamps are lit.", wrap="word", foreground="$bright"),
         el("label", "$id-mark", "$id-page", text="●  last call at half past nine", foreground="$d")],
        rules=[{"when": "color-changed", "source": "$id-ground", "do": "set", "target": "$id-card", "field": "fill", "from": "event-value"},
               {"when": "color-changed", "source": "$id-inks", "do": "set", "target": "$id-said", "field": "foreground", "from": "event-value"},
               {"when": "color-changed", "source": "$id-accent", "do": "set", "target": "$id-mark", "field": "foreground", "from": "event-value"}]))
    out.append(component(
        "swatch-with-picker", "Swatch with picker", "A colour and a button; the button opens the picker over the page, Enter keeps the colour and Escape puts the old one back.", (90, 30),
        [el("modal-stack", "$id", settle=True),
         row("$id-base", "$id", gap=1, padding=pad(1, 1, 1, 0), items=[{**wide(6), "rows": {"min": 1, "max": 1, "bounded": True}, "growRows": False},
                                                                       {"columns": {"min": 10, "max": 10, "bounded": True}}, {"growColumns": True}]),
         el("panel", "$id-shown", "$id-base", fill="$a"),
         button("$id-open", "$id-base", "Colour…"),
         el("label", "$id-said", "$id-base", text="$a", foreground="$dim"),
         el("modal-layer", "$id-layer", "$id", bounds={"x": 3, "y": 2, "columns": 84, "rows": 28}),
         picker("$id-pick", "$id-layer", dialog=True, color="$a", words=words)],
        hidden=["$id-layer"],
        rules=[{"when": "activated", "source": "$id-open", "do": "show", "target": "$id-layer"},
               {"when": "activated", "source": "$id-open", "do": "focus", "target": "$id-pick"},
               {"when": "color-changed", "source": "$id-pick", "do": "set", "target": "$id-shown", "field": "fill", "from": "event-value"},
               {**readout, "source": "$id-pick", "target": "$id-said"},
               {"when": "color-kept", "source": "$id-pick", "do": "hide", "target": "$id-layer"},
               {"when": "color-kept", "source": "$id-pick", "do": "set", "target": "$id-pick", "field": "color", "from": "event-value"},
               {"when": "color-left", "source": "$id-pick", "do": "hide", "target": "$id-layer"}]))
    return out


PACKS = [
    ("operations", "Operations", "Gauges, counters, charts, status areas and alerts that arrive in stock transitions, for a screen that watches something.", operations),
    ("writing", "Writing", "Prompts in every stock prompt material, editors, a reader, and paragraphs that arrive in stock text transitions.", writing),
    ("sky", "Sky and atmosphere", "Stock skies and starfields under camera flights, weathers, surface fields, stage backgrounds, particles and hazes.", sky),
    ("windows", "Windows", "Windows over stock window backgrounds, windows that arrive in stock window transitions, glass, modal layers and workspaces.", windows),
    ("motion", "Motion", "Camera flights to drop on a backdrop, a layer view or a model view; an easing set; and timelines that move titles, bars and numbers.", motion),
    ("flights", "Camera flights", "Camera flights of many kinds, each flying a star sky on its own and able to fly a backdrop, a layer view or a model view that is already on the screen.",
     lambda: flights.build(el, component)),
    ("gradients", "Gradients", "Gradients behind, on and inside the characters: four shapes, every family of characters that draws inside a cell, and fills for terminals of 256 colours, sixteen or none.",
     lambda: gradients.build(el, component)),
    ("glass", "Glass", "Panes of glass over what is on the screen: tinted, frosted, moved aside, still or breathing; a modal card, an overlay and a window of glass.",
     lambda: glass.build(el, component)),
    ("interaction", "Interaction", "Buttons, lists, pickers, checkboxes and prompts wired with rules: what each one changes when it is used.", interaction),
    ("color-picker", "Colour picker", "The SDK's colour picker whole, in four forms, and put together from its pieces: a field, a wheel, tracks, palettes, a colour story, and a swatch that opens one.", color_picker),
]


def strings(value):
    if isinstance(value, str):
        yield value
    elif isinstance(value, dict):
        for v in value.values():
            yield from strings(v)
    elif isinstance(value, list):
        for v in value:
            yield from strings(v)


def documents():
    for name, title, description, make in PACKS:
        components = make()
        for c in components:
            if "base" in c:
                continue
            # An entry that arrives (a reveal, a transition, a text effect) is previewed once it has arrived.
            text = json.dumps(c.get("commands", ""))
            if "preview" not in c and any(w in text for w in ('"reveal"', '"transition"', '"effect"')) and "hidden" not in c:
                c["preview"] = {"size": list(c["size"]), "atUs": 5000000}
        names = [c["name"] for c in components]
        assert len(names) == len(set(names)), name
        for c in components:
            for text in strings([c.get("commands"), c.get("targets"), c.get("rules")]):
                assert "$" not in text[1:] or text.startswith("$$"), (c["name"], text)
            if "base" in c:
                continue
            parts = [x for x in c.get("commands", []) if x["id"] != "$id"]
            assert len(parts) <= 12, (c["name"], len(parts))
        lines = [json.dumps(c, ensure_ascii=False) for c in components]
        based = any("base" in c for c in components)
        head = {"format": "argand.pack.v2" if based else "argand.pack.v1", "name": name, "title": title, "version": VERSION, "description": description}
        text = json.dumps(head, ensure_ascii=False)[:-1] + ',\n "components": [\n  ' + ',\n  '.join(lines) + '\n ]}\n'
        json.loads(text)
        # A C symbol cannot hold a hyphen, and Argand Stage embeds a pack by its file's name.
        yield OUT / f"{name.replace('-', '_')}.json", text
    yield from exhibit_packs.documents()


def main():
    check = "--check" in sys.argv[1:]
    stale = []
    if not check:
        OUT.mkdir(exist_ok=True)
    for path, text in documents():
        if check:
            if not path.exists() or path.read_text(encoding="utf-8") != text:
                stale.append(path.name)
        else:
            path.write_text(text, encoding="utf-8")
    if stale:
        print("packs differ from tools/packs/make_packs.py: " + ", ".join(stale))
        return 1
    faults = exhibit_packs.verify()
    for fault in faults:
        print("exhibit pack: " + fault)
    # packs/components.json: arranged by components_index.py, checked against the packs and the starters here.
    index, labels, entries = components_index.build()
    problems = components_index.faults(index, labels, entries)
    for problem in problems:
        print("components index: " + problem)
    index_path = OUT / "components.json"
    index_text = components_index.text_of(index)
    if check:
        if not index_path.exists() or index_path.read_text(encoding="utf-8") != index_text:
            print("packs/components.json differs from tools/packs/components_index.py")
            problems.append("stale")
    elif not problems:
        index_path.write_text(index_text, encoding="utf-8")
    return 1 if faults or problems else 0


if __name__ == "__main__":
    sys.exit(main())
