#!/usr/bin/env python3
"""packs/components.json: every shelf starter and every pack entry, arranged as components and their looks.

    components_index.py            write packs/components.json
    components_index.py --check    fail when it differs, or when the arrangement breaks a rule below

The index only arranges. Nothing is removed from apps/studio/starters.json or from the packs, so old
projects and packs keep working. It is written by this file: the arrangement below is the decision, the
checks are what keep it honest.

A component is one thing a person would name ("Prompt", "Progress bar", "Background"). Its looks are the
ways of showing it that differ in style or feeling; each has its own name and is found by it. A look
also has settings: variants that differ only in colour, speed, size or the sample they show; each is named
but is the same look. Sharing a routine does not make two things one look: a bounce and a slow start are
the same code and feel different, so each is a look. A look is drawn by its `from` entry; `same` lists entries that draw exactly what `from`
draws (found by drawing both at the same times and comparing the cells), `settings` the variants.

  {"name", "group", "what", "words": [...],
   "looks": [{"name", "words": [...], "fills"?, "from": SOURCE, "same": [SOURCE...], "settings": [{"name", "from": SOURCE}]}]}
  SOURCE = {"starter": "<label in apps/studio/starters.json>"} or {"pack": "<pack>", "entry": "<component>"}

Whole screens and the sections of the exhibit packs are arrangements of components, not components: they
are listed under `screens` with the exhibit they belong to, and every piece of an exhibit is a look of
the component it shows.
"""

import argparse
import glob
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(ROOT, "packs", "components.json")
STARTERS = os.path.join(ROOT, "apps", "studio", "starters.json")


def S(label):
    return {"starter": label}


def P(key):
    pack, entry = key.split("/", 1)
    return {"pack": pack, "entry": entry}


def L(name, source, same=(), settings=(), words="", fills=None):
    look = {"name": name, "words": words.split(), "from": source if isinstance(source, dict) else (S(source) if "/" not in source else P(source))}
    if fills:
        look["fills"] = fills
    look["same"] = [x if isinstance(x, dict) else (P(x) if "/" in x else S(x)) for x in same]
    look["settings"] = [{"name": n, "from": f if isinstance(f, dict) else (P(f) if "/" in f else S(f))} for n, f in settings]
    return look


def C(name, group, what, words, looks):
    return {"name": name, "group": group, "what": what, "words": words.split(), "looks": looks}


def prompts():
    names = [("Black creme", "black-creme"), ("Lavender hush", "lavender-hush"), ("Sage embers", "sage-embers"), ("Liquid linen", "liquid-linen"),
             ("Diagonal silk", "diagonal-silk"), ("Tidepool", "tidepool"), ("Iris", "iris"), ("Dusk plasma", "dusk-plasma"), ("Nebula", "nebula"),
             ("Chromatic type", "chromatic-type"), ("Quiet machinery", "quiet-machinery"), ("Small pocket", "small-pocket"),
             ("Pearl signal", "pearl-signal"), ("Split light", "split-light"), ("Braille field", "braille-field"), ("Plasma 360", "plasma-360")]
    out = []
    # The pack entry takes the page palette; the starter draws the same prompt in the stock look's own colours.
    for title, slug in names:
        out.append(L(title, f"writing/prompt-{slug}", same=[f"{title} prompt"], words=f"prompt look material {title.lower()}"))
    return out


EASINGS = ["linear", "ease-in", "ease-out", "ease-in-out", "smooth", "smoother", "sine", "step-start", "step-end", "cubic-in-out", "bounce-out", "spring"]
EASING_NAMES = {"linear": "Even", "ease-in": "Slow start", "ease-out": "Slow end", "ease-in-out": "Slow start and end", "smooth": "Smooth", "smoother": "Smoother",
                "sine": "Sine", "step-start": "Jump at the start", "step-end": "Jump at the end", "cubic-in-out": "Cubic", "bounce-out": "Bounce",
                "spring": "Spring"}
# The order a person meets the groups in.
GROUPS = ["Text", "Numbers", "Charts", "Controls", "Writing", "Layout", "Windows", "Messages", "Backgrounds", "Sky", "Space", "Camera", "Effects", "Pictures"]

READERS = [("Ink dissolve", "ink-dissolve"), ("Velvet dissolve", "velvet-dissolve"), ("Rising ink", "rising-ink"), ("Ink tide", "ink-tide"),
           ("Curtain type", "curtain-type"), ("Satellite type", "satellite-type"), ("Constellation type", "constellation-type"),
           ("Weft", "weft-left"), ("Elastic type", "elastic-type"), ("Keystep", "keystep"), ("Orbital type", "orbital-type")]

WINDOW_BACKGROUNDS = ["Aurora", "Plasma", "Tunnel", "Moire", "Caustics", "Vortex", "Contours", "Woven", "Wave", "Diamond", "Linear", "Double axis", "Bilinear", "Checker"]
STAGE_BACKGROUNDS = [("Solid", "stage-solid"), ("Linear", "stage-linear"), ("Diagonal", "stage-diagonal"), ("Wave", "stage-wave"),
                     ("Turning", "stage-rotating-linear")]
SKY_FIELDS = [("Solid", "sky-solid"), ("Linear", "sky-linear"), ("Plasma", "sky-plasma"), ("Wave", "sky-wave"), ("Caustic", "sky-caustic"),
              ("Contours", "sky-contours"), ("Haze", "sky-haze")]
WINDOWS = [("Genie", "window-lamp-genie", "Genie window"), ("Portal", "window-portal-fold", "Portal window"), ("Venetian", "window-venetian", "Venetian window"),
           ("Petal", "window-petal-bloom", "Petal window"), ("Scatter", "window-fragment-scatter", "Scatter window"), ("Origami", "window-origami", None),
           ("Vortex fold", "window-vortex-fold", None), ("Iris", "window-circular-iris", None), ("Shard", "window-shard-burst", None),
           ("Ribbon", "window-ribbon-unfurl", None), ("Concertina", "window-concertina", None), ("Gravity well", "window-gravity-well", None)]
WEATHERS = ["chrysanthemum", "pearl-bloom", "starburst", "livewire", "snowglobe", "fractured-sun", "hearth-spray", "corona-flare", "autumn-drift",
            "silver-squall", "copper-cinders", "wire-rain", "pearl-flurry", "branchlight"]
WEATHER_TITLES = {"snowglobe": "Snow globe", "chrysanthemum": "Chrysanthemum"}


def backgrounds():
    looks = []
    window_name = {"Moire": "Moire", "Caustics": "Caustics"}
    for n in WINDOW_BACKGROUNDS:
        slug = n.lower().replace(" ", "-")
        settings = []
        if f"{n} field" in STARTER_LABELS:
            settings.append(("Bare, without the frame", f"{n} field"))
        looks.append(L(f"{n} window", f"windows/background-{slug}", settings=settings, fills="one window", words=f"background window {n.lower()}"))
    looks.append(L("Warp window", "sky/warp", same=["Warp flight"], settings=[("Observatory", "Observatory warp")], fills="the whole screen", words="background warp stars"))
    stage = {"aurora": "stage-aurora", "concentric": "stage-concentric", "chevrons": "stage-chevrons", "interference": "stage-interference",
             "moire": "stage-moire", "diamond": "stage-diamond"}
    extra = {"aurora": [("Braille dots", "Aurora stage in braille")], "concentric": [("Rippling from two impulses", "Rippled stage")],
             "diamond": [("Novas in side-by-side halves", "Nova lattice")], "chevrons": [("Whole cells, dense stars", "Chevron stage")]}
    titles = {"aurora": "Aurora", "concentric": "Ring", "chevrons": "Chevron", "interference": "Interference", "moire": "Moire", "diamond": "Diamond"}
    for k, entry in stage.items():
        looks.append(L(f"{titles[k]} stage", f"sky/{entry}", settings=extra.get(k, []), fills="the whole screen", words=f"background stage {titles[k].lower()}"))
    looks.append(L("Plasma stage", "Plasma stage", fills="the whole screen", words="background stage plasma"))
    for n, entry in STAGE_BACKGROUNDS:
        looks.append(L(f"{n} stage", f"sky/{entry}", fills="the whole screen", words=f"background stage {n.lower()}"))
    for n, entry in SKY_FIELDS:
        same = {"Haze": ["Haze sky"], "Contours": ["Study stars"]}.get(n, [])
        settings = {"Plasma": [("Field alone", "Plasma sky")], "Caustic": [("Field alone", "Caustic sky")]}.get(n, [])
        looks.append(L(f"{n} sky", f"sky/{entry}", same=same, settings=settings, fills="the whole screen", words=f"background sky field {n.lower()}"))
    return C("Background", "Backgrounds",
             "Something to fill a window, or the whole screen behind everything: plasma, aurora, moire, skies and more.",
             "background backdrop field pattern behind fill wallpaper stage sky window", looks)


def windows_opening():
    looks = []
    for title, entry, starter in WINDOWS:
        looks.append(L(title, f"windows/{entry}", settings=[("Small window", starter)] if starter else [], words=f"window opening arrive transition {title.lower()}"))
    return looks


def weather():
    looks = []
    for w in WEATHERS:
        title = WEATHER_TITLES.get(w, w.replace("-", " ").capitalize())
        same = [title] if title in STARTER_LABELS else []
        looks.append(L(title, f"sky/weather-{w}", same=same, words=f"weather particles {title.lower()}"))
    return looks


# Pieces of the exhibit packs: key -> (component, look).
PIECES = {
    "exhibit-departures/piece-clock-digit": ("Digits", "Departures clock digit"),
    "exhibit-departures/piece-flip-title": ("Title", "Departures flip title"),
    "exhibit-departures/piece-date-line": ("Label", "Departures date line"),
    "exhibit-departures/piece-board-row": ("Departures board", "Row"),
    "exhibit-departures/piece-board-cell": ("Departures board", "Cell"),
    "exhibit-departures/piece-travelling-rule": ("Rule", "Departures travelling rule"),
    "exhibit-departures/piece-announcement": ("Status line", "Departures announcement"),
    "exhibit-oblique/piece-knob-list": ("Choice", "Oblique knob list"),
    "exhibit-oblique/piece-knob-bars": ("Progress bar", "Oblique knob bars"),
    "exhibit-oblique/piece-knob-bar": ("Progress bar", "Oblique knob bar"),
    "exhibit-oblique/piece-knob-values": ("Label", "Oblique knob values"),
    "exhibit-oblique/piece-title": ("Title", "Oblique title"),
    "exhibit-oblique/piece-readout": ("Label", "Oblique readout"),
    "exhibit-orrery/piece-title": ("Title", "Fashionably Late title"),
    "exhibit-orrery/piece-source-line": ("Label", "Fashionably Late source line"),
    "exhibit-orrery/piece-readout-names": ("Label", "Fashionably Late readout names"),
    "exhibit-orrery/piece-scale-rule": ("Rule", "Fashionably Late scale rule"),
    "exhibit-orrery/piece-readout-values": ("Label", "Fashionably Late readout values"),
    "exhibit-palettes/piece-title": ("Title", "Palettes title"),
    "exhibit-palettes/piece-palette-list": ("Choice", "Palette list"),
    "exhibit-palettes/piece-sample-title": ("Title", "Palettes sample title"),
    "exhibit-palettes/piece-sample-bars": ("Bar chart", "Palettes sample bars"),
    "exhibit-palettes/piece-status-line": ("Status line", "Palettes status line"),
    "exhibit-prompts/piece-title": ("Title", "Prompts title"),
    "exhibit-prompts/piece-materials-list": ("Choice", "Prompt look list"),
    "exhibit-prompts/piece-look-name": ("Title", "Prompt look name"),
    "exhibit-prompts/piece-look-line": ("Paragraph", "Prompt look line"),
    "exhibit-prompts/piece-prompt": ("Prompt", "Prompt stage"),
    "exhibit-prompts/piece-code-line": ("Label", "Prompt code line"),
    "exhibit-prompts/piece-record": ("Label", "Prompt record"),
    "exhibit-prompts/piece-count": ("Label", "Prompt count"),
    "exhibit-radio/piece-clock": ("Digits", "Radio clock"),
    "exhibit-radio/piece-title": ("Title", "Radio title"),
    "exhibit-radio/piece-artist": ("Label", "Radio artist"),
    "exhibit-radio/piece-spectrum": ("Bar chart", "Radio spectrum"),
    "exhibit-radio/piece-position-bar": ("Progress bar", "Radio position"),
    "exhibit-radio/piece-times": ("Label", "Radio times"),
    "exhibit-radio/piece-button": ("Button", "Radio transport button"),
    "exhibit-radio/piece-volume": ("Progress bar", "Radio volume"),
    "exhibit-radio/piece-wire": ("Rule", "Radio wire"),
    "exhibit-radio/piece-track-list": ("Choice", "Radio track list"),
    "exhibit-ramps/piece-title": ("Title", "Palette ramps title"),
    "exhibit-ramps/piece-lightness-chart": ("Bar chart", "Palette lightness"),
    "exhibit-ramps/piece-palette-field": ("Background", "Palette field"),
    "exhibit-logbook/piece-title": ("Title", "Logbook title"),
    "exhibit-logbook/piece-lines-chart": ("Bar chart", "Logbook lines over time"),
    "exhibit-logbook/piece-level-list": ("Choice", "Logbook levels"),
    "exhibit-collection/piece-ledger": ("Table", "Night collection"),
    "exhibit-collection/piece-title": ("Title", "Night collection title"),
    "exhibit-postcard/piece-photograph": ("Picture", "Harbour photograph"),
    "exhibit-postcard/piece-stamp": ("Picture", "Stamp"),
    "exhibit-postcard/piece-title": ("Title", "Postcard title"),
    "exhibit-dictation/piece-title": ("Title", "Dictation title"),
    "exhibit-signal/piece-title": ("Title", "Signal title"),
    "exhibit-signal/piece-state": ("Label", "Signal state"),
    "exhibit-signal/piece-panel-frame": ("Panel", "Signal panel frame"),
    "exhibit-signal/piece-throughput-plot": ("Line chart", "Signal throughput"),
    "exhibit-signal/piece-latency-digits": ("Digits", "Signal latency"),
    "exhibit-signal/piece-channel-bars": ("Bar chart", "Signal channels"),
    "exhibit-signal/piece-capacity-bar": ("Progress bar", "Signal capacity"),
    "exhibit-starwrite/piece-invitation": ("Paragraph", "Starwrite invitation"),
    "exhibit-starwrite/piece-writing-prompt": ("Prompt", "Starwrite writing prompt"),
    "exhibit-starwrite/piece-title": ("Title", "Starwrite title"),
    "exhibit-starwrite/piece-counts": ("Label", "Starwrite counts"),
    "exhibit-tidewatch/piece-title": ("Title", "Tidewatch title"),
    "exhibit-tidewatch/piece-cpu-number": ("Digits", "Tidewatch CPU number"),
    "exhibit-tidewatch/piece-cpu-chart": ("Line chart", "Tidewatch CPU chart"),
    "exhibit-tidewatch/piece-core-bars": ("Bar chart", "Tidewatch core bars"),
    "exhibit-tidewatch/piece-receive-row": ("Line chart", "Tidewatch receive row"),
    "exhibit-tidewatch/piece-send-row": ("Line chart", "Tidewatch send row"),
    "exhibit-tidewatch/piece-memory-bar": ("Progress bar", "Tidewatch memory bar"),
    "exhibit-tidewatch/piece-memory-area": ("Line chart", "Tidewatch memory area"),
    "exhibit-tidewatch/piece-load-columns": ("Bar chart", "Tidewatch load columns"),
    "exhibit-tidewatch/piece-disk-bar": ("Progress bar", "Tidewatch disk bar"),
    "exhibit-writing/piece-title": ("Title", "Writing title"),
    "exhibit-writing/piece-plasma-backdrop": ("Background", "Plasma sky"),   # an extra source of that look, see below
    "exhibit-writing/piece-draft-prompt": ("Prompt", "Writing draft prompt"),
    "exhibit-writing/piece-reader-text": ("Paragraph", "Writing reader text"),
    "exhibit-writing/piece-set-button": ("Button", "Writing set button"),
    "exhibit-writing/piece-word-count": ("Label", "Writing word count"),
}


def gradients():
    def G(name, slug, words, settings=(), same=()):
        return L(name, f"gradients/{slug}", same=same, settings=settings, fills="any box", words=f"gradient {words}")
    return C("Gradient", "Backgrounds", "Colours that run into one another, down, across, around a point or out from the middle, behind your text, on its letters, or drawn in characters.",
             "gradient colours blend fade ramp background fill linear radial conic diamond",
             [G("Sunset", "sunset", "down vertical", settings=[("Drawn in characters", "gradients/sunset-fine")], same=["Gradient"]),
              G("Across", "across", "sideways horizontal"), G("Silk", "silk", "moving bands light"), G("Glow", "glow", "radial circle light"),
              G("Rings", "rings", "radial circles hard edges"), G("Colour wheel", "wheel", "conic round hue oklch"),
              G("Facets", "facets", "diamond reflect"), G("Stripes", "stripes", "diagonal stripes hard edges"), G("Veil", "veil", "fade transparent overlay"),
              G("Inked page", "ink", "letters foreground text", settings=[("On the ground as well", "gradients/ink-and-ground")]),
              G("Edges by character", "edges-half-blocks", "glyphs blocks characters edges",
                settings=[("Quadrants", "gradients/edges-quadrants"), ("Eighth blocks", "gradients/edges-eighths"), ("Sextants", "gradients/edges-sextants"),
                          ("Wedges", "gradients/edges-wedges"), ("Octants", "gradients/edges-octants"), ("Shades", "gradients/edges-shades"),
                          ("Glowing dots", "gradients/edges-dots")]),
              G("Fewer colours", "sixteen-shades", "ansi sixteen 256 mono palette old terminal",
                settings=[("Sixteen, in dots", "gradients/sixteen-dots"), ("Sixteen, in eighths", "gradients/sixteen-eighths"),
                          ("256 colours", "gradients/two-hundred-and-fifty-six"), ("With and without colour", "gradients/no-colour")])])

STARTER_LABELS = set()
PACK_ENTRIES = {}   # "pack/entry" -> component dict


def components():
    comps = []
    add = comps.append

    add(C("Label", "Text", "One line of text, in your colours, that always says the latest thing you told it.", "text line caption label",
          [L("Plain", "Label", words="plain text"), L("Link", "Link", words="link url address web page open")]))
    add(C("Title", "Text", "A heading that stands out from the text under it, and can make an entrance.", "title heading header",
          [L("Plain", "Title", words="heading")]))
    add(C("Gradient text", "Text", "A line whose letters run from one colour to the next, still, moving, or over a gradient of its own.", "gradient text headline title colours hue",
          [L("Headline", "Gradient text", same=["gradients/headline"], words="headline title"), L("Moving headline", "gradients/headline-moving", words="light sweep shine moving"),
           L("Every hue", "gradients/headline-hues", words="hue rainbow oklch"), L("In sixteen colours", "gradients/headline-sixteen", words="ansi sixteen old terminal"),
           L("Banner", "gradients/banner", words="banner over ground")]))
    add(C("Paragraph", "Text", "Text that wraps to the width it is given, emoji and double-width letters included.", "paragraph body wrap text reader",
          [L("Plain", "Paragraph"), L("Reader", "writing/reader", words="document scroll read"),
           L("Notes", "writing/notes", words="editor write notes")]))
    add(C("Code", "Text", "The text of a program in the colours of its language, one of ten or one of your own, with its lines numbered if you like.", "code source program syntax highlight",
          [L("Plain", "Code", words="lines numbers")]))
    add(C("Markdown", "Text", "Headings, lists, quotes, tables and code out of plain text, laid out for the width there is, even while it is still being written.", "markdown md document text table list quote answer",
          [L("Plain", "Markdown")]))
    reveal = [L("Ink in", "Ink-in text", same=["writing/ink-in-title"], words="ink entrance letters"),
              L("Glyph rain", "Glyph rain", words="rain falling scatter wind"),
              L("Station board", "Station board", words="flipboard departures"),
              L("Comet stitch", "Comet stitch", settings=[("As a paragraph", "writing/reader-comet-stitch")], words="comet trail"),
              L("Prism weave", "Prism weave", settings=[("As a paragraph", "writing/reader-prism-weave")], words="prism light hue"),
              L("Cipher resolve", "Cipher resolve", words="cipher scramble decode"),
              L("Iris type", "Iris", settings=[("As a paragraph", "writing/reader-iris-type")], words="iris opening"),
              L("Comet", "Comet", words="light runs writes line"),
              L("Storm", "Storm", words="wind rain lightning blown letters")]
    for title, slug in READERS:
        reveal.append(L(title, f"writing/reader-{slug}", words=f"reveal paragraph {title.lower()}"))
    reveal += [L("Slide in", "motion/slide-in", words="slide arrive left"), L("Drop in", "motion/drop-in", words="drop bounce fall"),
               L("Staggered lines", "motion/staggered-lines", words="stagger arrive one after another"),
               L("Type weights", "exhibit-palettes/piece-type-weights", words="weights light bold")]
    add(C("Text reveal", "Text", "Text that arrives in style: its letters appear, dissolve, unscramble or fall into place.", "reveal transition entrance effect text arrive animation", reveal))

    inks = [L("OKLCH hue", "OKLCH hue ink", words="hue cycle rainbow even brightness"), L("OKLab swing", "OKLab swing ink", words="hue swing back and forth"),
            L("HSL hue", "HSL hue ink", words="hue cycle rainbow"), L("HSV hue, backward", "HSV backward hue ink", words="hue cycle rainbow reverse"),
            L("RGB bounce", "RGB bounce ink", words="two colours bounce back"), L("Linear light", "Linear-light ink", words="two colours mix light"),
            L("CMYK magenta", "CMYK magenta ink", words="print ink magenta"),
            L("Breathing violet", "Breathing violet ink", words="breathe pulse violet"),
            L("Indexed neon", "Indexed neon ink", words="indexed neon palette"),
            L("Gradient loop", "Gradient loop ink", words="gradient loop"),
            L("Random hue", "Random hue ink", words="random noise hue"), L("Random hue, drifting", "Drifting random ink", words="random noise hue slow"),
            L("Spectrum", "Spectrum text", same=["writing/spectrum-title"], words="spectrum one hue each character")]
    for n in ("Solid", "Linear", "Diagonal", "Wave", "Turning", "Plasma", "Ring", "Moire", "Aurora", "Interference", "Chevron", "Diamond"):
        inks.append(L(f"{n} field", f"{n} pattern field", words=f"pattern field {n.lower()} text"))
    inks += [L("Stage text, HSV", "HSV stage text", words="stage hsv"), L("Stage text, OKLCH", "OKLCH stage text", words="stage oklch"),
             L("Stage text, palette", "Palette stage text", words="stage palette")]
    add(C("Coloured text", "Text", "Text that wears a material: a hue that cycles, a moving pattern or the colours of a palette.", "colour color ink material text gradient hue rainbow", inks))

    add(C("Glass", "Effects", "A pane, frame, caption or shade of tinted glass, with what lies beneath it showing through.", "glass translucent frost blur shade pane frame modal overlay tint",
          [L("Tinted", "Glass panel", same=["glass/tinted"], words="tint coloured pane", settings=[("By whole cells", "glass/whole-cells")]),
           L("Frosted", "glass/frosted", words="frost blur pane", settings=[("Breathing", "glass/breathing")]), L("Smoked", "glass/smoked", words="dark dim pane"),
           L("Milk", "glass/milk", words="pale white frost pane"), L("Thick", "glass/thick", words="refraction lens bent pane"),
           L("Frosted caption", "glass/caption", words="caption line strip"), L("Frosted modal", "glass/modal", words="modal dialog card confirm"),
           L("Overlay", "glass/overlay", words="overlay tint picture moving"), L("Glass window", "glass/window", words="window frost picture"),
           L("Caption", "Glass text", same=["writing/glass-caption"], words="caption text"), L("Frame", "Glass frame", same=["windows/glass-frame"]),
           L("Pane", "Glass pane", same=["windows/glass-pane"]), L("Shade", "Shade", words="dim region")]))

    add(C("Digits", "Numbers", "A large number made of strokes, segments or blocks, for the one reading that everybody should see.", "digits number clock counter segment",
          [L("Segments", "Digits", same=["exhibit-palettes/piece-sample-digits"], words="segment display"),
           L("Hue segments", "Segment hue digits", same=["operations/hue-counter"], words="hue colour"),
           L("Counter", "operations/counter", words="count up"), L("Count up", "motion/count-up", words="count eased once"),
           L("Uptime", "operations/uptime", words="seconds clock"), L("Stage digits", "Stage digits", words="stage"),
           L("Block meter", "operations/block-meter", words="percent blocks")]))
    add(C("Metric tile", "Numbers", "A framed tile with a caption, a number and a gauge under it. Four of them make a dashboard.", "metric tile kpi card number gauge",
          [L("Plain", "operations/metric-tile"), L("Service board", "operations/service-board", words="services states good warn bad")]))

    add(C("Line chart", "Charts", "A line over time, drawn in braille dots or in blocks, that moves as your data does.", "line chart plot graph series sparkline",
          [L("Line", "Line chart"), L("Sparkline", "operations/sparkline", words="braille small")]))
    add(C("Bar chart", "Charts", "Bars side by side that grow by fractions of a character, so small changes show.", "bars chart equalizer columns histogram",
          [L("Bars", "Bars"), L("Equalizer", "operations/equalizer", words="upright moving"), L("Live bars", "operations/live-bars", words="wave accents"),
           L("Rising bars", "Brightening bars", same=["operations/rising-bars"], words="brighten rise")]))
    add(C("Donut chart", "Charts", "Shares of a whole as a ring, with room in the middle for a number.", "donut ring share chart", [L("Donut", "Donut", same=["operations/share-donut"])]))
    add(C("Pie chart", "Charts", "Shares of a whole as a pie, each slice in a colour of its own.", "pie share chart", [L("Pie", "operations/share-pie")]))
    add(C("Scatter plot", "Charts", "Points placed by two values, for looking at a crowd and seeing its shape.", "scatter points plot dots",
          [L("Scatter", "Scatter", settings=[("Drifting", "operations/scatter")])]))
    add(C("Graph", "Charts", "Nodes and edges that are laid out for you, in layers, in rings or by force.", "graph nodes edges network", [L("Graph", "Graph")]))

    gauges = [("Smooth", "gauge-eighths-right"), ("Braille", "gauge-braille-right"), ("Shaded", "gauge-shade"), ("Squares", "gauge-squares"),
              ("Line", "gauge-line"), ("Solid", "gauge-solid")]
    progress = [L("Plain", "Progress", same=["exhibit-palettes/piece-sample-bar"])]
    progress += [L(f"{n} gauge", f"operations/{e}", words=f"gauge bar {n.lower()}") for n, e in gauges]
    progress.append(L("Pulse fill", "Pulse fill", words="pulse plate"))
    add(C("Progress bar", "Controls", "A bar filled to a value, in eighths of a character if you like, with a ramp of your own.", "progress bar gauge meter fill level", progress))
    add(C("Moving bar", "Controls", "A bar that moves by itself, each with a feel of its own: a bounce, a step or a slow start.", "easing ease curve motion move bar feel",
          [L(EASING_NAMES[e], f"motion/ease-{e}", words=f"easing {e.replace('-', ' ')}") for e in EASINGS] +
          [L("Breathing", "motion/breathing-bar", words="breathe sine"), L("Ping-pong", "motion/ping-pong", words="back and forth")]))

    add(C("Button", "Controls", "A label to press, with the keyboard or the pointer, that tells your program when it was.", "button press action",
          [L("Plain", "Button"), L("Arm", "interaction/arm-button", words="arm state"), L("Launch sequence", "interaction/launch-sequence", words="launch counter"),
           L("Search", "interaction/search-box", words="search focus"), L("Notify", "interaction/notify-button", words="notification"),
           L("Reveal details", "interaction/reveal-details", words="more less details"), L("Transport", "interaction/transport", words="start pause stop")]))
    add(C("Checkbox", "Controls", "A label to tick, with the marks for yes and no that you choose.", "checkbox check toggle",
          [L("Plain", "Checkbox"), L("With a meter", "interaction/checkbox-meter", words="meter"), L("Settings list", "interaction/settings-list", words="switch dots")]))
    add(C("Choice", "Controls", "Several things of which to choose one, as a list, as radio buttons or as a select.", "choice list radio select menu tabs item",
          [L("List", "Choice list", settings=[("With a readout", "interaction/list-readout")]),
           L("Radio group", "Radio group", settings=[("With a readout", "interaction/radio-readout")]),
           L("Select", "Select", settings=[("With a readout", "interaction/select-readout")]),
           L("Item", "Item", words="selectable label"), L("Item menu", "interaction/item-menu", words="menu"), L("Tabs", "interaction/tabs", words="pages")]))
    add(C("Menu", "Controls", "A bar of names whose lists drop open below them, with lists beside their rows and a list at the pointer.",
          "menu bar dropdown submenu context", [L("Bar", "Menu")]))
    add(C("Tabs", "Controls", "A row of names, each with its own page below, and a list for the names that do not fit.",
          "tabs pages sections notebook", [L("Row", "Tabs")]))
    add(C("Slider", "Controls", "One value, or a range between two, dragged, stepped or typed.",
          "slider range volume number track", [L("Track", "Slider")]))
    add(C("Split", "Controls", "Parts side by side or stacked, with edges that drag, step and go back on a double press.",
          "split pane panes divider resize", [L("Edges", "Split")]))
    add(C("Tooltip", "Controls", "Tips that show beside what they tell of when the pointer rests there, or the keys bring the focus there.",
          "tooltip tip hint hover help", [L("Tips", "Tooltip")]))
    add(C("Popover", "Controls", "A card beside what opened it, on the side that has room, closed by Escape or a press outside it.",
          "popover popup flyout dropdown card", [L("Beside", "Popover")]))
    add(C("Accordion", "Controls", "Titles that open their sections below them, one at a time or many, sharing the rows or not.",
          "accordion collapse expand disclosure sections", [L("Sections", "Accordion")]))
    add(C("Breadcrumb", "Controls", "A path along the top row; parts that do not fit fold into an ellipsis that lists them.",
          "breadcrumb path crumbs trail navigation", [L("Path", "Breadcrumb")]))
    add(C("Pages", "Controls", "Page numbers along one row; the ones that do not fit fold into an ellipsis.",
          "pages pagination page numbers paging", [L("Numbers", "Pages")]))
    add(C("Toasts", "Controls", "Notification cards that come and go in a corner over the content, the newest nearest it.",
          "toasts toast snackbar notifications alerts cards", [L("Cards", "Toasts")]))
    add(C("Command palette", "Controls", "Everything a program can do, found by typing: a query over the commands, the best matches first.",
          "palette command commands search find fuzzy launcher quick open", [L("Commands", "Command palette")]))
    add(C("Colour picker", "Controls", "Choose a colour by typing it, dragging it, or taking it from a palette or from what goes with another.", "colour color picker chooser oklch rgb hsl palette",
          [L("Sheet", "Colour picker", same=["color-picker/sheet"], words="whole"), L("Wheel", "color-picker/wheel", words="round hue"), L("Column", "color-picker/column", words="side"),
           L("Strip", "Colour strip", same=["color-picker/strip"], words="rows small"), L("Web colours", "color-picker/web-colours", words="rgb hex css"),
           L("Field and tracks", "color-picker/field-and-tracks", words="pieces"), L("Wheel and tracks", "color-picker/wheel-and-tracks", words="pieces"),
           L("Palettes", "color-picker/palette-chooser", words="chooser recolour"), L("Colour story", "color-picker/colour-story", words="ground ink accent"),
           L("Swatch", "color-picker/swatch-with-picker", words="button opens dialog")]))
    add(C("Colour field", "Controls", "Two channels of a colour spread out over a field, to walk about in with the pointer.", "colour color field saturation", [L("Plain", "Colour field")]))
    add(C("Colour wheel", "Controls", "Every hue around a wheel, with the colours growing stronger towards its edge.", "colour color wheel hue", [L("Plain", "Colour wheel")]))
    add(C("Colour track", "Controls", "One channel of a colour as a track to slide along, drawn in the colours you would get.", "colour color track slider channel", [L("Plain", "Colour track")]))
    add(C("Swatches", "Controls", "The colours of a palette, each there for the taking.", "colour color swatch palette", [L("Plain", "Swatches")]))
    add(C("Spinner", "Controls", "A small thing that moves, so that people know something is going on.", "spinner wait busy working", [L("Spinner", "Spinner"), L("Working", "operations/working", words="waiting for")]))
    add(C("Caret", "Controls", "The cell that blinks where you type, in the shape and the rhythm you give it.", "caret cursor blink", [L("Blinking", "Caret"), L("Pulsing", "Pulsing caret", words="pulse")]))
    add(C("Editor", "Controls", "Text to write in, with selection, undo, pasting and, if you like, a key map of your own.", "editor text input write", [L("Plain", "Editor")]))
    add(C("Scrollbar", "Controls", "How far along you are, and a handle to go somewhere else.", "scrollbar scroll", [L("Plain", "Scrollbar")]))
    add(C("Scroll view", "Controls", "A window onto something larger than itself, to scroll about in.", "scroll view viewport clip", [L("Plain", "Scroll view")]))
    add(C("Table", "Controls", "Pick a row, wheel through the rest, and click the pinned headings to sort.", "table grid data row column sort", [L("Archive", "Table"), L("Numbers", "Table of numbers", words="number decimal price"),
           L("Kinds", "Table of kinds", words="bar sparkline time state cell")]))
    add(C("Lanes over time", "Controls", "A line for each thing that goes on and a mark for when it did, to point at, zoom into and drag along.",
          "lanes timeline time gantt trace mark zoom", [L("A night", "Lanes over time")]))
    add(C("Difference", "Controls", "What became of a text: what went, what came, the very letters that changed, and all the rest folded away.",
          "diff difference compare patch review change merge", [L("In one column", "Difference"), L("Side by side", "Difference side by side", words="split two")]))
    add(C("Terminal", "Controls", "The screen of a program that runs somewhere else: colors, scrolling back, selecting, and every key goes to it.",
          "terminal console shell pty screen program ansi", [L("A shell", "Terminal")]))
    add(C("Form", "Controls", "Fields with their rules, each error under its field, and a button that says what is still missing.", "form field input entry validate sign register", [L("Reservation", "Form")]))
    prompt = prompts() + [L("Command", "Prompt", same=["writing/command-prompt"], words="command"),
                          L("Starlit", "Starlit prompt", same=["writing/starlit-prompt"], words="stars"),
                          L("Typing sparks", "interaction/typing-sparks", words="sparks keystroke")]
    add(C("Prompt", "Writing", "A line to type into that can have silk, a tidepool or a field of stars behind your words.", "prompt input write look material chat command", prompt))

    add(C("Panel", "Layout", "A place for other things to stand, with a fill and, if you like, a frame and a title.", "panel plate card frame",
          [L("Panel", "Panel"), L("Plate", "Plate"), L("Screened plate", "Screened plate", settings=[("With a caption", "windows/screened-plate")], words="screen blend")]))
    add(C("Rule", "Layout", "A line across the screen made of any glyphs, still or with a pattern travelling along it.", "rule line divider",
          [L("Plain", "Rule"), L("Travelling", "Travelling rule", same=["motion/marquee-rule"], words="marquee travelling"),
           L("Hue", "Hue rule", settings=[("Divider", "operations/hue-divider")], words="hue colour")]))
    add(C("Row", "Layout", "A row, a column or a stack that shares its room out among what you put in it.", "row column stack layout box", [L("Plain", "Row")]))
    add(C("Cell art", "Layout", "Pictures made of cells, from ANSI art to the great lettering of TheDraw fonts.", "art cells ansi", [L("Plain", "Cell art")]))
    add(C("Colour reduction", "Effects", "Every colour on the screen taken down to a small set, for the look of an older machine.", "colour color reduction vga 16 256 green",
          [L("16 colours", "16-colour reduction"), L("256 colours", "256-colour reduction"), L("Four greens", "Four-green reduction")]))

    add(C("Notification", "Messages", "A card with a title, a message and things to press, that goes away when it is done.", "notification card toast message", [L("Plain", "Notification"), L("Notice card", "operations/notice-card")]))
    add(C("Status line", "Messages", "A line for passing messages, each with its own way to arrive and its own time to stay.", "status line message queue",
          [L("Plain", "Status line", same=["operations/status-line"]), L("Queue", "operations/status-queue")]))
    add(C("Alert", "Messages", "A message that arrives with a text effect, so it is hard to miss.", "alert message ticker board",
          [L("Board", "operations/alert-departure-board"), L("Cipher", "operations/alert-cipher-resolve"), L("Static", "operations/alert-static-resolve"),
           L("Station", "operations/alert-station-board"), L("Ticker", "operations/alert-ticker-type")]))
    add(C("Modal", "Messages", "A card on a layer above everything else, for the question that has to be answered first.", "modal dialog confirm layer",
          [L("Card", "Modal", same=["windows/modal-card"]), L("Confirm dialog", "interaction/confirm-dialog", words="confirm cancel delete")]))
    add(C("Window", "Windows", "A window to move, dock and close, with whatever you like inside it.", "window workspace titlebar dock",
          [L("Workspace", "Workspace", same=["windows/workspace"]), L("Titled window", "windows/titled-window"), L("Window controls", "Window controls"), L("Sky window", "windows/sky-window", words="sky glass haze")]))
    add(C("Window opening", "Windows", "The way a window arrives: out of a lamp, as a petal, through a portal, or in pieces.", "window opening transition arrive genie portal", windows_opening()))
    add(C("Departures board", "Layout", "Rows like those of a station board, whose letters flip over until they say where to go.", "departures board flip rows", []))

    add(backgrounds())
    add(gradients())
    add(C("Stars", "Sky", "Twinkling stars, and a camera to fly among them.", "stars starfield sky night",
          [L("Starfield", "Starfield", same=["sky/cruise-stars"]), L("Night sky", "Night sky", same=["sky/night-sky"]), L("Study stars", "sky/study-stars"),
           L("Source stars", "Source stars", same=["sky/source-stars"]),
           L("Oblique sky", "exhibit-oblique/piece-sky-backdrop"), L("Fashionably Late stars", "exhibit-orrery/piece-star-backdrop"),
           L("Starwrite sky", "exhibit-starwrite/piece-sky-backdrop"), L("Radio room", "exhibit-radio/piece-room-backdrop")]))
    add(C("Weather", "Sky", "Rain, embers, snow that settles, leaves or a firework, in front of your screen or behind it.", "weather fireworks rain snow", weather()))
    add(C("Surface", "Sky", "A surface that ripples without end, calm enough to put words on.", "surface field water ripple tide",
          [L("Silk tide", "sky/surface-silk-tide"), L("Satin rings", "sky/surface-satin-rings"), L("Opal fronts", "sky/surface-opal-fronts"),
           L("Interference tide", "sky/surface-interference-tide", settings=[("Band", "Tide band")]), L("Layer field", "Layer field")]))
    add(C("Particles", "Sky", "Sparks and drifting specks, for a screen that could do with a little life.", "particles embers sparks drift",
          [L("Embers", "Embers", same=["sky/embers"]), L("Drift", "Drift", same=["sky/drift"]), L("Starwrite embers", "exhibit-starwrite/piece-embers"),
           L("Starwrite ember", "exhibit-starwrite/piece-ember")]))
    add(C("Haze", "Sky", "A slow field of colour that drifts behind everything.", "haze aurora ground slow colour",
          [L("Haze plate", "Haze", same=["sky/haze-plate"], settings=[("Aurora ground", "exhibit-signal/piece-aurora-ground"), ("Haze ground", "exhibit-tidewatch/piece-haze-ground"),
                                                                       ("Pearl haze", "exhibit-departures/piece-pearl-haze")])]))
    add(C("Model", "Space", "A 3D model turning in view, solid, in wire or in points. Bring an OBJ file of your own.", "model mesh 3d", [L("Model", "Model"), L("Turning knot", "exhibit-orrery/piece-turning-model")]))
    add(C("Graph in space", "Space", "A graph laid out and drawn in three dimensions, to fly around.", "graph space 3d nodes", [L("Plain", "Graph in space"), L("Lit", "Lit graph in space", words="edge width label light pulse")]))
    add(C("Labels in space", "Space", "Words tied to points of a model or a graph: they turn with it, and go out of sight with what they name.", "label pin note callout model space 3d",
          [L("On a house", "Labels on a model")]))
    add(C("Hung panel", "Space", "A panel that hangs in space like a picture, and can be looked at from an angle.", "panel space 3d hung", [L("Plain", "Hung panel")]))
    add(C("Water", "Space", "Water that runs down a slope, simulated step by step.", "water simulation", [L("Plain", "Water")]))
    add(C("Drawn content", "Space", "A place where your own code draws whatever it likes.", "content custom draw", [L("Plain", "Drawn content")]))

    flights = [L(n, f"motion/{e}", words=f"camera flight {n.lower()}") for n, e in
               [("Cruise", "flight-cruise"), ("Banked turn", "flight-banked-turn"), ("Orbit", "flight-orbit"), ("Climb and dive", "flight-climb-dive"),
                ("Fly-by", "flight-fly-by"), ("Slow pan", "flight-slow-pan"), ("Roam", "flight-roam")]]
    add(C("Camera flight", "Camera", "A camera that flies by itself, over a sky, through the weather or around a model.", "camera flight fly orbit dolly crane pan cruise", flights))
    add(C("Picture", "Pictures", "A photograph, a GIF that plays or a bit of pixel art, with your terminal's own pixels where it has them. Bring a file of your own.",
          "picture image photo png jpeg jpg gif film pixel art", [L("Picture", "Picture"), L("Moving picture", "Moving picture"), L("Pixel art", "Pixel art")]))
    return comps


def load_sources():
    """starter labels and 'pack/entry' keys that exist."""
    with open(STARTERS, encoding="utf-8") as f:
        labels = [s["label"] for s in json.load(f)]
    entries = {}
    for path in sorted(glob.glob(os.path.join(ROOT, "packs", "*.json"))):
        with open(path, encoding="utf-8") as f:
            pack = json.load(f)
        if pack.get("format") not in ("argand.pack.v1", "argand.pack.v2"):
            continue
        for c in pack["components"]:
            entries[f"{pack['name']}/{c['name']}"] = c["title"]
    return labels, entries


def key_of(source):
    return "starter:" + source["starter"] if "starter" in source else f"{source['pack']}/{source['entry']}"


def build():
    global STARTER_LABELS
    labels, entries = load_sources()
    STARTER_LABELS = set(labels)
    comps = components()
    by_name = {c["name"]: c for c in comps}
    # Every flight of the flights pack is a look of the camera flight component, by its title.
    for key, title in entries.items():
        if key.startswith("flights/"):
            by_name["Camera flight"]["looks"].append(L(title, key, words=f"camera flight {title.lower()}"))
    # The pieces of the exhibit packs.
    for key, (component, name) in PIECES.items():
        if key not in entries:
            continue
        target = by_name.get(component)
        if target is None:
            raise SystemExit(f"{key}: no component {component}")
        existing = [l for l in target["looks"] if l["name"] == name]
        if existing:
            existing[0]["settings"].append({"name": "As in " + key.split("/")[0].replace("exhibit-", "the ").capitalize(), "from": P(key)})
        else:
            target["looks"].append(L(name, key, words=f"{key.split('/')[0].replace('exhibit-', '')} exhibit piece"))
    screens = []
    for key in entries:
        pack, entry = key.split("/", 1)
        if pack.startswith("exhibit-") and (entry == "whole-screen" or entry.startswith("section-")):
            screens.append({"pack": pack, "entry": entry, "kind": "whole" if entry == "whole-screen" else "section",
                            "exhibit": pack[len("exhibit-"):]})
    comps = [c for c in comps if c["looks"]]
    comps.sort(key=lambda c: GROUPS.index(c["group"]))
    doc = {"format": "argand.components.v1", "version": "1.0.0", "title": "Components",
           "description": "Every shelf starter and every pack entry, arranged as components, each once, with the looks of each. "
                          "Whole screens and the sections of the exhibit packs are listed under screens.",
           "components": comps, "screens": screens}
    return doc, labels, entries


def sources(look):
    yield look["from"]
    yield from look.get("same", [])
    for s in look.get("settings", []):
        yield s["from"]


def faults(doc, labels, entries):
    out = []
    seen = {}
    for comp in doc["components"]:
        for look in comp["looks"]:
            for src in sources(look):
                k = key_of(src)
                if "starter" in src and src["starter"] not in labels:
                    out.append(f"{comp['name']}/{look['name']}: no starter {src['starter']!r}")
                elif "pack" in src and k not in entries:
                    out.append(f"{comp['name']}/{look['name']}: no pack entry {k}")
                if k in seen:
                    out.append(f"{k} is in the index twice: {seen[k]} and {comp['name']}/{look['name']}")
                seen[k] = f"{comp['name']}/{look['name']}"
    for s in doc["screens"]:
        k = f"{s['pack']}/{s['entry']}"
        if k in seen:
            out.append(f"{k} is a screen and also a look")
        seen[k] = "screen"
    for label in labels:
        if "starter:" + label not in seen:
            out.append(f"starter {label!r} is not in the index")
    for k in entries:
        if k not in seen:
            out.append(f"pack entry {k} is not in the index")
    names = {}
    for comp in doc["components"]:
        if comp["name"].lower() in names:
            out.append(f"two components are named {comp['name']!r}")
        names[comp["name"].lower()] = 1
        if not comp["what"] or not comp["group"] or not comp["looks"]:
            out.append(f"{comp['name']}: needs a group, a line of what it is and a look")
        looks = set()
        for look in comp["looks"]:
            if look["name"].lower() in looks:
                out.append(f"{comp['name']}: two looks are named {look['name']!r}")
            looks.add(look["name"].lower())
            settings = set()
            for s in look.get("settings", []):
                if s["name"].lower() in settings:
                    out.append(f"{comp['name']}/{look['name']}: two settings are named {s['name']!r}")
                settings.add(s["name"].lower())
    return out


def text_of(doc):
    return json.dumps(doc, indent=1, ensure_ascii=False) + "\n"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--list", action="store_true", help="print what is not yet arranged")
    args = ap.parse_args()
    doc, labels, entries = build()
    problems = faults(doc, labels, entries)
    if problems:
        print("\n".join(problems), file=sys.stderr)
        return 1
    text = text_of(doc)
    if args.check:
        with open(OUT, encoding="utf-8") as f:
            if f.read() != text:
                print("packs/components.json is out of date: run tools/packs/components_index.py", file=sys.stderr)
                return 1
        print("packs/components.json is current")
        return 0
    with open(OUT, "w", encoding="utf-8") as f:
        f.write(text)
    looks = sum(len(c["looks"]) for c in doc["components"])
    print(f"{len(doc['components'])} components, {looks} looks, {len(doc['screens'])} screens")
    return 0


if __name__ == "__main__":
    sys.exit(main())
