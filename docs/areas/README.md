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
| [Plots](plots.md) | Bars, pies, donuts, scatter, lines, edges and digits, with sampling, reveals and grounds | `mixed-materials` |
| [Graphs](graphs.md) | Planar and 3D layouts, the graph view and the 3D graph scene | `graph-3d` |
| [Spatial and 3D](spatial.md) | Transforms, cameras, projection, meshes, the model view, the depth canvas and the layer raster | `scenic-art`, `model-view` |
| [Camera and backdrops](camera.md) | Camera rigs, flight plans, layered field and starfield backdrops, and 7 stock sky fields and 2 stock starfields | `camera-sky` |
| [Stage components](stage.md) | A screen of positioned nodes built from stock components, with compositing hooks, 12 stage backgrounds and colour reductions | `stage-sheet` |
| [Weather, particles and fields](weather.md) | Analytic and stepped emitters, deposits, optical fields, cell layers and 28 stock weathers, 4 surface fields and electrical arcs | `weather-catalog` |
| [Simulation](simulation.md) | Waves, flow, spray, wetness, foam, transport, hulls, floating bodies and contact | `surface-flow-float` |
| [Simulation view](simulation-view.md) | A whole surface simulation as one component, redefinable, captured and restored | `surface-flow-float`, `scene-json` |
| [Assets](assets.md) | TheDraw and TrueType fonts, cell art, palettes, 24 stock materials and the pattern material, and bundled math | `asset-lab` |
| [Declarative scenes](scenes.md) | JSON commands, values, expressions, resources, snapshots, and the document check | `scene-json` |
| [Web host](web-host.md) | A tree served to browsers on a loopback address, alone or beside a terminal, with keyboard, text, paste, pointer and wheel input | `web-mirror` |
| [GTK host](gtk-host.md) | A tree shown in a GTK 4 window, alone or beside a terminal or a browser, with keyboard, pointer, wheel, focus, resize and close input | `gtk-mirror` |
| [Window harness](window-harness.md) | The app kit's GTK 4 window: one executable in a terminal, a window, both at once, browsers or headless, with the same cells in each | `apps` with `--gui` |
| [Catalogue screens](catalogue-screens.md) | The catalog command vocabulary and the 160 catalogue documents written in it | `catalog_run` |

The contracts behind these pages are in [Public contracts](../CONTRACTS.md),
and the stock component list is in the [component catalog](../COMPONENTS.md).
