# Reference by area

A page for each part of the SDK: what it does, its headers and functions, the
options you have, an example program and how to run it, and the tests that
cover it. If you came to look around, [windows](windows.md),
[weather](weather.md) and [cameras](camera.md) are good places to begin.

The examples build against an installed SDK:

```sh
cmake -S . -B build -DARGAND_BUILD_POSIX_HOST=ON && cmake --build build -j
cmake --install build --prefix "$PWD/install"
cmake -S examples/text-transitions -B build-text -DCMAKE_PREFIX_PATH="$PWD/install" && cmake --build build-text
```

Every example writes its frame as ANSI text, or with `--dump PATH` as one
`x y scalar fg bg` line per cell. `python3 tools/render/cells2png.py
frame.tsv frame.png` turns a dump into an image; the pictures on these
pages were made that way.

| Area | What it covers | Example |
|---|---|---|
| [Text transitions](text-transitions.md) | Grapheme-by-grapheme reveals, hides, poses, trails and hue on an explicit clock | `text-transitions` |
| [Windows](windows.md) | Workspaces, docking, title-bar chrome, modal layers, panel meshes, splat panels and shades | `window-catalog` |
| [Widgets and prompts](widgets-and-prompts.md) | Stock widgets and their skins, paint hooks, the prompt, 16 stock prompt materials and the prompt surface, a breathing cursor, modal editing and status areas | `widget-sheet`, `prompt-catalog` |
| [Tables](tables.md) | A pinned heading over rows that are chosen, sorted and scrolled, given together, a page at a time, or asked for by index | `apps` with `--exhibit collection` |
| [Lanes over time](lanes.md) | A line for each thing that goes on, marks for when it did, one axis, zoom and a cursor | `tests/consumer/lanes.c` |
| [Differences](differences.md) | Two texts or a patch, in one column or side by side, with changed words marked and quiet stretches folded; the comparison by itself | `tests/consumer/diff_view.c` |
| [A terminal](terminal.md) | The screen of a program: its bytes in, cells and typed bytes out, with scrolling back, selecting and copying; also alone, without a tree | `tests/consumer/terminal_view.c` |
| [Code and Markdown](markdown.md) | Programs in color and Markdown laid out for the width there is, while the text is still arriving | `apps` with `--exhibit dictation` |
| [Forms](forms.md) | Fields with their rules, each error under its field, the first wrong one brought into view; text entry with wide letters, words, undo; steps | `tests/consumer/form.c` |
| [Tab goes everywhere](keyboard.md) | Tab, Shift+Tab, Enter and Space for everything a click can reach, also in a page that you draw yourself; the mark, the way out, and the choices of whoever is typing | `tests/consumer/focus_stops.c` |
| [Keys that are down](keys.md) | Several keys at once, when each is let go, and where it sits on any keyboard | `tests/consumer/keys_down.c` |
| [Fingers and gestures](fingers.md) | Each finger a pointer of its own; pan, pinch, turn, long press and swipe | `tests/consumer/fingers.c` |
| [Links and copying](links-and-copy.md) | Text that leads to an address, and copy, cut, paste and select all, in terminals, browsers and windows | |
| [What the screen says](reading.md) | The visible screen as a list of texts with roles, names and states, in the order a person reads it; names for what has no words | `tests/consumer/reading.c` |
| [Bold, italic, underlined, struck](letters.md) | The four marks of a letter, where a scene and a program set them, and who shows them | |
| [Gradients](gradients.md) | Color that runs from one to the next, behind the text, on it, or drawn inside the cells, on terminals of every color depth | |
| [Pictures](pictures.md) | PNG, JPEG and GIF files, still or playing, in characters or in a terminal's own pixels (kitty, iTerm2, sixels) | `apps` with `--exhibit postcard` |
| [Plots](plots.md) | Bars, pies, donuts, scatter, lines, edges and digits, with sampling, reveals and grounds | `mixed-materials` |
| [Graphs](graphs.md) | Planar and 3D layouts, the graph view and the 3D graph scene | `graph-3d` |
| [Spatial and 3D](spatial.md) | Transforms, cameras, projection, meshes, the model view, labels tied to points, the depth canvas and the layer raster | `scenic-art`, `model-view` |
| [Camera and backdrops](camera.md) | Camera rigs, flight plans, layered field and starfield backdrops, and 7 stock sky fields and 2 stock starfields | `camera-sky` |
| [Stage components](stage.md) | A screen of positioned nodes built from stock components, with compositing hooks, 12 stage backgrounds and colour reductions | `stage-sheet` |
| [Weather, particles and fields](weather.md) | Analytic and stepped emitters, deposits, optical fields, cell layers and 28 stock weathers, 4 surface fields and electrical arcs | `weather-catalog` |
| [Integer core](integer.md) | Haze, stars and the stock text transitions without floating point, allocation or a C library, in cells and pixels, for a kernel console or a boot menu | |
| [Simulation](simulation.md) | Waves, flow, spray, wetness, foam, transport, hulls, floating bodies and contact | `surface-flow-float` |
| [Simulation view](simulation-view.md) | A whole surface simulation as one component, redefinable, captured and restored | `surface-flow-float`, `scene-json` |
| [Assets](assets.md) | TheDraw and TrueType fonts, cell art, palettes, 24 stock materials and the pattern material, and bundled math | `asset-lab` |
| [Declarative scenes](scenes.md) | JSON commands, values, expressions, resources, snapshots, and the document check | `scene-json` |
| [Watch and test a screen](scene-tests.md) | A scene file that is drawn again when it is saved, and tests that press, type and look without a terminal | `scene-json` |
| [Web host](web-host.md) | A tree served to browsers on a loopback address, alone or beside a terminal, with keyboard, text, paste, pointer and wheel input | `web-mirror` |
| [GTK host](gtk-host.md) | A tree shown in a GTK 4 window, alone or beside a terminal or a browser, with keyboard, pointer, wheel, focus, resize and close input | `gtk-mirror` |
| [egui](egui.md) | A tree or a scene as a widget in an egui program, with keys, mouse, wheel, clipboard and Tab, and the cell shapes for whoever draws cells alone | `bindings/rust/egui/example` |
| [Swift](swift.md) | A tree or a scene as a view in SwiftUI, AppKit and UIKit, with keys, mouse, wheel, input methods, clipboard, Tab and VoiceOver; the package compiles the library itself | `swift run ArgandExample` |
| [Window harness](window-harness.md) | The app kit's GTK 4 window: one executable in a terminal, a window, both at once, browsers or headless, with the same cells in each | `apps` with `--gui` |
| [Catalogue screens](catalogue-screens.md) | The catalog command vocabulary and the 160 catalogue documents written in it | `catalog_run` |

The contracts behind these pages are in [Public contracts](../CONTRACTS.md),
and the stock component list is in the [component catalog](../COMPONENTS.md).
