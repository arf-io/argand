# Descriptions

Every description of the product, in one place. Change the text under a comment and keep the comment; a
blank line ends a text, and a line break inside a heading is a new line. Then run

    python3 tools/descriptions.py apply
    python3 tools/packs/make_packs.py

to put them back where they come from. `tools/descriptions.py export` writes this file again from the
sources.

## The front page

<!-- front/argand/heading -->
ARGAND

<!-- front/argand/text -->
Argand is a C library that draws interfaces, charts, 3D models and shaders in terminal characters. It has bindings for Rust, Go, Python and TypeScript.

<!-- front/it-is-all-text/heading -->
IT IS ALL
TEXT

<!-- front/it-is-all-text/text -->
Everything in this window, the sun included, is characters with two colours each. Argand samples the picture at up to 32 points a cell and keeps the character that fits best.

<!-- front/half-blocks/heading -->
HALF
BLOCKS

<!-- front/half-blocks/text -->
The half block splits a cell into two pixels, one above the other. The text colour paints one and the background colour paints the other.

<!-- front/sextants/heading -->
SEXTANTS

<!-- front/sextants/text -->
Unicode 13 added characters that cut a cell into six parts, two across and three down. A curve gets three steps in the height of one line of text.

<!-- front/wedges/heading -->
WEDGES

<!-- front/wedges/text -->
A wedge cuts its cell along a slant, and a curve seen up close is a row of slants. Check the rim of the sun.

<!-- front/braille/heading -->
BRAILLE

<!-- front/braille/text -->
A braille character has eight dots, so one cell holds eight points of the picture. Each dot is lit by ordered dithering over a dim, blurred copy of the picture, which fills the space between the dots.

<!-- front/alpha-channels/heading -->
ALPHA
CHANNELS

<!-- front/alpha-channels/text -->
Where no shape fits the picture, Argand mixes the cell's two colours with a shade block, at a quarter, a half or three quarters: an alpha channel drawn in characters.

<!-- front/get-started-quick-with-the-included-exhibits/heading -->
GET STARTED QUICK
WITH THE INCLUDED EXHIBITS

<!-- front/get-started-quick-with-the-included-exhibits/text -->
The SDK comes with 12 finished programs and the source of each. Six of them run on this page: click one and it takes your keys and your pointer. Start from the one that is nearest to what you want to build.

<!-- front/orrery/heading -->
ORRERY

<!-- front/orrery/text -->
This trefoil knot has 1320 vertices. Turn it with the arrow keys, zoom with + and -, and press 2 to see the wireframe.

<!-- front/signal/heading -->
SIGNAL
DESK

<!-- front/signal/text -->
Invented traffic, charted about ten times a second. The line is plotted in braille dots and the bars in half blocks, so both move in steps smaller than a cell.

<!-- front/prompts/heading -->
PROMPTS

<!-- front/prompts/text -->
Argand has 16 looks for an input line. Choose one from the list and type in it. The screen also shows the scene command that asks for it.

<!-- front/departures/heading -->
DEPARTURES

<!-- front/departures/text -->
The board runs on your clock and serves places that do not exist. When a departure is due, its row scrambles out and the rest move up. Some are delayed.

<!-- front/radio/heading -->
NIGHT
RADIO

<!-- front/radio/text -->
A small sequencer writes eight tunes as it plays them, and the bars follow the notes. There is no sound. Press the right arrow for the next tune.

<!-- front/oblique/heading -->
OBLIQUE
SKY

<!-- front/oblique/text -->
Stars stream past the camera at a slant. Drag to look around. The up and down arrows pick one of nine settings, and left and right change it.

<!-- front/parts-text/heading -->
TEXT

<!-- front/parts-text/text -->
Titles that flip like a departures board, paragraphs that wrap to their window and digits that count up. A line of text can arrive or leave in any of 36 named ways.

<!-- front/parts-charts/heading -->
CHARTS

<!-- front/parts-charts/text -->
Lines, bars, scatter plots, donuts and graphs of nodes. They draw in braille dots or half blocks, so a line moves in steps smaller than a cell. Feed one a new reading and only what changed is drawn.

<!-- front/parts-controls/heading -->
CONTROLS

<!-- front/parts-controls/text -->
Buttons, checkboxes, choices, prompts and a colour wheel. Click the screen and try them: they take the keyboard and the pointer, here as in a terminal.

<!-- front/parts-windows/heading -->
WINDOWS

<!-- front/parts-windows/text -->
Windows float, dock and stack, and there are 43 ways to open and close them. These are genie, petal, venetian, shard, origami and vortex fold.

<!-- front/parts-skies/heading -->
SKIES

<!-- front/parts-skies/text -->
Stars that stream past a camera, fields of colour that drift behind your text, and 28 named weathers. Flakes and sparks can settle on what they land on, and a gust throws them up again.

<!-- front/parts-space/heading -->
3D

<!-- front/parts-space/text -->
Models you can turn, a graph you can fly around, panels that hang in space and a camera that follows a flight plan. All of it ends up as characters.

<!-- front/shaders/heading -->
SHADERS

<!-- front/shaders/text -->
Write GLSL the way Shadertoy does, with a mainImage function, and Argand draws it in characters. Your program can feed it live values through uniforms, up to 64 of them.

<!-- front/backgrounds/heading -->
BACKGROUNDS

<!-- front/backgrounds/text -->
A shader can fill a panel, a window or the whole screen. A terminal program needs OpenGL ES 3 for that. Where there is none, as on macOS and Windows, your fallback is drawn.

<!-- front/motion/heading -->
MOTION

<!-- front/motion/text -->
Springs, tweens, keyframes and paths run on a clock that your program supplies, so it can draw any moment again exactly. Text can arrive by any of 36 named transitions.

<!-- front/studio/heading -->
STUDIO

<!-- front/studio/text -->
Click a part to place it, drag it into position and set its values along a timeline. Export gives you the screen and a program that plays it, in each of five languages.

<!-- front/five-languages/heading -->
FIVE
LANGUAGES

<!-- front/five-languages/text -->
The layout of Signal Desk is one JSON file. A feed sends it data, and the longest of the five is 61 lines. The C, Rust, Go and Python players write identical frames.

<!-- front/build-argand-now/heading -->
BUILD
ARGAND
NOW

<!-- front/build-argand-now/text -->
You need a C99 compiler and CMake 3.20 or newer. The last command builds the library, the Gallery and the Studio, on a screen drawn by the library it has just built. The one beside this was recorded, and plays at its own speed.

<!-- front/parts-example/heading -->
MADE FOR
HUMANS

<!-- front/parts-example/text -->
A quickstart that ends in a working program, and a page for every component with the component running on it, beside the code that draws it. Here is a short example, and what it draws.

<!-- front/made-for-agents/heading -->
MADE FOR
AGENTS

<!-- front/made-for-agents/text -->
The repository has skills that a coding agent loads when it needs them: how to compose a screen, feed it live data and check the picture it made. skills/install.sh puts them where Claude, Codex and Gemini look.

<!-- front/front/heading -->
BUILT WITH
ARGAND

<!-- front/front/text -->
This page is one terminal program, compiled to WebAssembly and drawn in cells on a canvas. The window beside this runs the same program again, at its own size, and goes from part to part by itself. Click it and the arrow keys move it.

<!-- front/start-here/heading -->
START
HERE

<!-- front/start-here/text -->
Argand is open source, under the Apache License 2.0.

<!-- front/way/quickstart -->
A note-keeping program in C.

<!-- front/way/components -->
Every one, beside its code.

<!-- front/way/examples -->
Small programs to change.

<!-- front/way/bindings -->
Rust, Go, Python and TypeScript.

<!-- front/way/reference -->
Each part of the library.

<!-- front/way/argand -->
Where to begin, and which of the others to load.

<!-- front/way/argand-screens -->
Compose a screen that holds at every size.

<!-- front/way/argand-live-data -->
Feed a screen, keep its history, test it.

<!-- front/way/argand-effects -->
Choose a stock effect, or write one.

<!-- front/way/argand-components -->
Use components and packs, or add your own.

<!-- front/way/argand-hosts -->
A terminal, a window, a web page; five languages.

<!-- front/way/argand-contributing -->
Change the SDK itself, and get it merged.

<!-- front/way/llms-md -->
The whole SDK in one page, for a model.

<!-- front/way/agents-md -->
Build, test and report in this repository.

<!-- front/way/claude-md -->
What Claude needs on top of that.

<!-- front/way/gemini-md -->
The same, for Gemini.

<!-- front/way/contributing-md -->
What a pull request needs.

<!-- front/way/gallery -->
Twelve programs you can use.

<!-- front/way/studio -->
Build a screen in the browser.

<!-- front/way/documentation -->
Start with the quickstart.

<!-- front/way/github -->
The source, and where to report a bug.

<!-- front/way/arf-io -->
Augment Research Foundry, who make it.

<!-- front/way/apache-2-0 -->
The licence, in full.

## The documentation index

<!-- docs/overview/title -->
Overview

<!-- docs/overview/line -->
What the library contains, how to build it, and a complete program in one page.

<!-- docs/quickstart/title -->
Quickstart

<!-- docs/quickstart/line -->
Build Field Log, a note-keeping program in C, and read how it is put together.

<!-- docs/install/title -->
Install and compatibility

<!-- docs/install/line -->
Install the SDK, choose the optional parts, check your platform, and fix a setup that fails.

<!-- docs/releases/title -->
Release builds

<!-- docs/releases/line -->
What each release archive holds, and how to build one.

<!-- docs/run/title -->
Run the code

<!-- docs/run/line -->
Take the code from a component's page and run it: as a JSON file, or as a program in C, Rust, Go, Python or TypeScript.

<!-- docs/modules/title -->
Module catalog

<!-- docs/modules/line -->
Every module in one table, with its headers, its contract and a program that uses it.

<!-- docs/custom-component/title -->
A custom component

<!-- docs/custom-component/line -->
Write a component with state, a paint callback and a timer, using the pulse in Field Log.

<!-- docs/scene/title -->
Scene documents

<!-- docs/scene/line -->
Describe a screen in JSON commands, then change it by sending more.

<!-- docs/packs/title -->
Component packs

<!-- docs/packs/line -->
Place finished gauges, prompts and titles by name, and write packs of your own.

<!-- docs/controls/title -->
Control reference

<!-- docs/controls/line -->
The functions that mount and change each control, and the keys it answers to.

<!-- docs/text-recipes/title -->
Text effect recipes

<!-- docs/text-recipes/line -->
Effects for a line of text, from a fade per character to the 36 named transitions.

<!-- docs/panel-recipes/title -->
Panel transition recipes

<!-- docs/panel-recipes/line -->
Poses and masks that open, move and close a panel.

<!-- docs/bindings/title -->
Language bindings

<!-- docs/bindings/line -->
What each binding covers, and how to install it. All of them run the same C library.

<!-- docs/go/title -->
Go

<!-- docs/go/line -->
Install the module and call Argand through cgo.

<!-- docs/rust/title -->
Rust

<!-- docs/rust/line -->
Build the crate against an installed SDK. Functions it does not wrap are in its raw module.

<!-- docs/typescript/title -->
TypeScript

<!-- docs/typescript/line -->
One package for Node and the browser, with the library inside it as WebAssembly.

<!-- docs/python/title -->
Python

<!-- docs/python/line -->
Build a wheel that carries the C library, then import it.

<!-- docs/exhibits/title -->
Writing an exhibit

<!-- docs/exhibits/line -->
Make a Gallery screen from one JSON document and the code that feeds it.

<!-- docs/catalogue/title -->
Catalogue and Workshop

<!-- docs/catalogue/line -->
How the Catalogue and the Workshop are built, each into a single HTML file that works offline.

<!-- docs/workshop-projects/title -->
Workshop projects

<!-- docs/workshop-projects/line -->
The JSON file that the Workshop saves, loads and exports from.

<!-- docs/catalog-vocabulary/title -->
Catalog command vocabulary

<!-- docs/catalog-vocabulary/line -->
The command vocabulary the catalogue screens are written in, and how it runs over a scene.

<!-- docs/player-go/title -->
Go player

<!-- docs/player-go/line -->
Run a Gallery exhibit from Go and compare its cells with the C player.

<!-- docs/player-rust/title -->
Rust player

<!-- docs/player-rust/line -->
Run a Gallery exhibit from Rust and compare its cells with the C player.

<!-- docs/player-python/title -->
Python player

<!-- docs/player-python/line -->
Run a Gallery exhibit from Python and compare its cells with the C player.

<!-- docs/example-widget-sheet/title -->
Widget sheet

<!-- docs/example-widget-sheet/line -->
Nineteen kinds of widget, one at a time, with the options that restyle them.

<!-- docs/example-stage-sheet/title -->
Stage sheet

<!-- docs/example-stage-sheet/line -->
Describe a screen in a text file, one part to a line, and draw it at any moment.

<!-- docs/example-mixed-materials/title -->
Mixed materials

<!-- docs/example-mixed-materials/line -->
One donut in whole cells, half blocks and braille, over moving waves.

<!-- docs/example-scenic-art/title -->
Scenic art

<!-- docs/example-scenic-art/line -->
Five landscapes made of triangles, lines and points, drawn in braille.

<!-- docs/example-model-view/title -->
Model view

<!-- docs/example-model-view/line -->
Load an OBJ file and show it lit, in three calls.

<!-- docs/example-model-bench/title -->
Model bench

<!-- docs/example-model-bench/line -->
Type notes beside a textured 3D mesh that you can turn and click.

<!-- docs/example-camera-sky/title -->
Camera and sky

<!-- docs/example-camera-sky/line -->
Fly a camera through seven skies, by hand or by flight plan.

<!-- docs/example-graph-3d/title -->
Graph in space

<!-- docs/example-graph-3d/line -->
A work graph in three dimensions, with an inspector for the card you select.

<!-- docs/example-surface-flow-float/title -->
Surface, flow and float

<!-- docs/example-surface-flow-float/line -->
A float on waves, a waterfall, rain on leaves and a channel that fills a pool.

<!-- docs/example-surface-lab/title -->
Surface lab

<!-- docs/example-surface-lab/line -->
One float on a small patch of waves, with the numbers behind each step.

<!-- docs/example-scene-gallery/title -->
Scene gallery

<!-- docs/example-scene-gallery/line -->
Flight Deck, Tidal Console, Orbital Review and Signal Desk, in one program.

<!-- docs/areas/title -->
Reference by area

<!-- docs/areas/line -->
One page for each part of the library, with its headers, options, example and tests.

<!-- docs/text-transitions/title -->
Text transitions

<!-- docs/text-transitions/line -->
Reveal, hide and move text one character at a time, by 36 named transitions or your own.

<!-- docs/windows/title -->
Windows

<!-- docs/windows/line -->
Windows that float, dock and stack, with 43 ways to open and close them.

<!-- docs/widgets-and-prompts/title -->
Widgets and prompts

<!-- docs/widgets-and-prompts/line -->
The stock widgets, the skins that restyle them, the prompt and the status area.

<!-- docs/plots/title -->
Plots

<!-- docs/plots/line -->
Bars, pies, donuts, scatter plots, lines and large digits, in whole cells, half blocks or braille.

<!-- docs/graphs/title -->
Graphs

<!-- docs/graphs/line -->
Lay out nodes and edges in layers, in rings or by force, flat or in 3D.

<!-- docs/spatial/title -->
Spatial and 3D

<!-- docs/spatial/line -->
Cameras, meshes, projection, picking and the rasterizer that writes 3D into cells.

<!-- docs/camera/title -->
Camera and backdrops

<!-- docs/camera/line -->
Camera rigs, flight plans, seven skies and two starfields.

<!-- docs/stage/title -->
Stage components

<!-- docs/stage/line -->
Put text, plots and controls at exact positions over a patterned background.

<!-- docs/weather-and-particles/title -->
Weather and particles

<!-- docs/weather-and-particles/line -->
Particles, 28 named weathers, and deposits that settle and can be thrown up again.

<!-- docs/simulation/title -->
Simulation

<!-- docs/simulation/line -->
Waves, channel flow, spray, foam, heat and floating bodies, stepped by your program.

<!-- docs/simulation-view/title -->
Simulation view

<!-- docs/simulation-view/line -->
A whole surface simulation as one component, which can be saved and restored while it runs.

<!-- docs/assets/title -->
Assets

<!-- docs/assets/line -->
Read TheDraw and TrueType fonts, ANSI art and palettes, and paint with 24 materials.

<!-- docs/scenes/title -->
Declarative scenes

<!-- docs/scenes/line -->
JSON commands, values, expressions, triggers and snapshots, with the headers behind them.

<!-- docs/catalogue-screens/title -->
Catalogue screens

<!-- docs/catalogue-screens/line -->
The flat command language of the catalogue, and the screens written in it.

<!-- docs/contributing/title -->
Contributing

<!-- docs/contributing/line -->
What a pull request needs before it can be merged.

<!-- docs/llms/title -->
For language models

<!-- docs/llms/line -->
A guide for a model that has been asked to make a screen, a component or an effect.

<!-- docs/agents/title -->
For agents

<!-- docs/agents/line -->
How to build, test and report when an agent changes this repository.

<!-- docs/claude/title -->
For Claude

<!-- docs/claude/line -->
Instructions that apply to Claude, on top of the ones for agents.

<!-- docs/gemini/title -->
For Gemini

<!-- docs/gemini/line -->
Instructions that apply to Gemini, on top of the ones for agents.

<!-- docs/license/title -->
Licence

<!-- docs/license/line -->
Apache License 2.0, in full.

<!-- docs/contracts/title -->
Public contracts

<!-- docs/contracts/line -->
What each function promises about ownership, time and errors.

<!-- docs/component-protocol/title -->
Component and host contracts

<!-- docs/component-protocol/line -->
The order of events between a component, the tree and its host, and what happens on failure.

<!-- docs/abi/title -->
C ABI

<!-- docs/abi/line -->
For the author of a binding: version checks, ownership and the lifetime of callbacks.

<!-- docs/abi-changes/title -->
Changes since the first release

<!-- docs/abi-changes/line -->
Every identifier of the C interface that changed since Argand's first release, and what takes its place.

<!-- docs/packages/title -->
Package dependencies

<!-- docs/packages/line -->
Which part of the SDK uses which, and the CMake target each one is in.

<!-- docs/windows-host/title -->
Windows console host

<!-- docs/windows-host/line -->
Run a C program in a Windows console that it owns.

<!-- docs/binding-replay/title -->
Binding replay test

<!-- docs/binding-replay/line -->
The same component tree replayed in five languages, with the cells compared.

<!-- docs/windows-console-test/title -->
Windows console test

<!-- docs/windows-console-test/line -->
A check, run by hand, that a live Windows console takes input and is restored afterwards.

<!-- docs/site/title -->
This site

<!-- docs/site/line -->
How the website and its WebAssembly programs are built, tested and published.

## The exhibits

<!-- exhibits/departures/title -->
DEPARTURES

<!-- exhibits/departures/line -->
A departure board on your own clock, serving places that do not exist.

<!-- exhibits/logbook/title -->
LOGBOOK

<!-- exhibits/logbook/line -->
A log you can search while it grows. In a browser it reads the console.

<!-- exhibits/oblique/title -->
OBLIQUE SKY

<!-- exhibits/oblique/line -->
Stars at a slant, with nine settings you can change as they pass.

<!-- exhibits/orrery/title -->
ORRERY

<!-- exhibits/orrery/line -->
A 3D model to turn with the arrow keys. It opens on a trefoil knot.

<!-- exhibits/palettes/title -->
PAGE PALETTES

<!-- exhibits/palettes/line -->
One small screen in nine palettes, with the job each colour does.

<!-- exhibits/prompts/title -->
PROMPT MATERIALS

<!-- exhibits/prompts/line -->
Sixteen looks for an input line. Choose one and type in it.

<!-- exhibits/radio/title -->
NIGHT RADIO

<!-- exhibits/radio/line -->
Eight tunes, written as they play. You see the notes; there is no sound.

<!-- exhibits/ramps/title -->
PALETTES

<!-- exhibits/ramps/line -->
Forty-eight palettes, each shown as swatches, a ramp, a field and a chart.

<!-- exhibits/signal/title -->
SIGNAL DESK

<!-- exhibits/signal/line -->
Invented traffic, charted sixty times a second.

<!-- exhibits/starwrite/title -->
STARWRITE

<!-- exhibits/starwrite/line -->
A journal with one plain-text file a day, under a night sky.

<!-- exhibits/tidewatch/title -->
TIDEWATCH

<!-- exhibits/tidewatch/line -->
Processors, memory, load, network and disk, updated twice a second.

<!-- exhibits/writing/title -->
WRITING ROOM

<!-- exhibits/writing/line -->
Write a draft, then set it in type by one of ten transitions.

## The packs

<!-- packs/operations/title -->
Operations

<!-- packs/operations/description -->
Gauges, counters, charts, status areas and alerts that arrive in stock transitions, for a screen that watches something.

<!-- packs/writing/title -->
Writing

<!-- packs/writing/description -->
Prompts in every stock prompt material, editors, a reader, and paragraphs that arrive in stock text transitions.

<!-- packs/sky/title -->
Sky and atmosphere

<!-- packs/sky/description -->
Stock skies and starfields under camera flights, weathers, surface fields, stage backgrounds, particles and hazes.

<!-- packs/windows/title -->
Windows

<!-- packs/windows/description -->
Windows over stock window backgrounds, windows that arrive in stock window transitions, glass, modal layers and workspaces.

<!-- packs/motion/title -->
Motion

<!-- packs/motion/description -->
Camera flights to drop on a backdrop, a layer view or a model view; an easing set; and timelines that move titles, bars and numbers.

<!-- packs/flights/title -->
Camera flights

<!-- packs/flights/description -->
Camera flights of many kinds, each flying a star sky on its own and able to fly a backdrop, a layer view or a model view that is already on the screen.

<!-- packs/interaction/title -->
Interaction

<!-- packs/interaction/description -->
Buttons, lists, pickers, checkboxes and prompts wired with rules: what each one changes when it is used.

<!-- packs/color-picker/title -->
Colour picker

<!-- packs/color-picker/description -->
The SDK's colour picker whole, in four forms, and put together from its pieces: a field, a wheel, tracks, palettes, a colour story, and a swatch that opens one.

## The components of the packs

<!-- pack-components/equalizer/title -->
Equalizer

<!-- pack-components/equalizer/description -->
Six upright bars, each moving at its own pace.

<!-- pack-components/counter/title -->
Counter

<!-- pack-components/counter/description -->
A large number in braille segments that counts up to its value.

<!-- pack-components/uptime/title -->
Uptime

<!-- pack-components/uptime/description -->
Seconds since the screen opened, in stage digits.

<!-- pack-components/block-meter/title -->
Block meter

<!-- pack-components/block-meter/description -->
A percentage in block digits, drifting.

<!-- pack-components/hue-counter/title -->
Hue counter

<!-- pack-components/hue-counter/description -->
Segment digits whose every segment turns through its own hue.

<!-- pack-components/sparkline/title -->
Sparkline

<!-- pack-components/sparkline/description -->
A braille line whose points rise and fall.

<!-- pack-components/live-bars/title -->
Live bars

<!-- pack-components/live-bars/description -->
Five bars in the palette's accents, each moving with its own wave.

<!-- pack-components/rising-bars/title -->
Rising bars

<!-- pack-components/rising-bars/description -->
Bars that grow in when the screen opens and brighten as they rise.

<!-- pack-components/scatter/title -->
Scatter

<!-- pack-components/scatter/description -->
Points that drift slowly.

<!-- pack-components/status-line/title -->
Status line

<!-- pack-components/status-line/description -->
One line of messages that arrive and fade.

<!-- pack-components/status-queue/title -->
Status queue

<!-- pack-components/status-queue/description -->
A framed area of queued messages.

<!-- pack-components/service-board/title -->
Service board

<!-- pack-components/service-board/description -->
Four services and their states, in good, warn and bad.

<!-- pack-components/notice-card/title -->
Notice card

<!-- pack-components/notice-card/description -->
A card with a title, a message and actions.

<!-- pack-components/working/title -->
Working

<!-- pack-components/working/description -->
A spinner and what it is waiting for.

<!-- pack-components/hue-divider/title -->
Hue divider

<!-- pack-components/hue-divider/description -->
A rule whose hue travels along it and with time.

<!-- pack-components/metric-tile/title -->
Metric tile

<!-- pack-components/metric-tile/description -->
A framed tile: a caption, a number in segments and a gauge under it.

<!-- pack-components/command-prompt/title -->
Command prompt

<!-- pack-components/command-prompt/description -->
A framed line to type a command into, with a prefix.

<!-- pack-components/notes/title -->
Notes

<!-- pack-components/notes/description -->
A framed editor to write in.

<!-- pack-components/reader/title -->
Reader

<!-- pack-components/reader/description -->
A read-only document in a frame, scrolled with the keys.

<!-- pack-components/spectrum-title/title -->
Spectrum title

<!-- pack-components/spectrum-title/description -->
A title whose colour steps round the hue wheel and turns.

<!-- pack-components/glass-caption/title -->
Glass caption

<!-- pack-components/glass-caption/description -->
A caption mixed over whatever lies beneath it.

<!-- pack-components/ink-in-title/title -->
Ink-in title

<!-- pack-components/ink-in-title/description -->
A title that scrambles in cluster by cluster.

<!-- pack-components/study-stars/title -->
Study stars

<!-- pack-components/study-stars/description -->
A lattice of twinkling braille stars over drifting contours, turning slowly.

<!-- pack-components/source-stars/title -->
Source stars

<!-- pack-components/source-stars/description -->
Glyph stars streaking past a banking flight.

<!-- pack-components/cruise-stars/title -->
Cruising stars

<!-- pack-components/cruise-stars/description -->
Twinkling stars in three dimensions, cruising forward.

<!-- pack-components/night-sky/title -->
Night sky

<!-- pack-components/night-sky/description -->
A flat sky of stars that flare and fade, fixed to the screen.

<!-- pack-components/warp/title -->
Warp

<!-- pack-components/warp/description -->
A starfield flying over the warp window background.

<!-- pack-components/embers/title -->
Embers

<!-- pack-components/embers/description -->
Sparks drifting upward and fading.

<!-- pack-components/drift/title -->
Drift

<!-- pack-components/drift/description -->
Particles drifting across in straight lines.

<!-- pack-components/haze-plate/title -->
Haze plate

<!-- pack-components/haze-plate/description -->
A slow aurora of the palette's deepest colours behind everything.

<!-- pack-components/glass-pane/title -->
Glass pane

<!-- pack-components/glass-pane/description -->
A translucent pane with a caption over what lies beneath.

<!-- pack-components/modal-card/title -->
Modal card

<!-- pack-components/modal-card/description -->
A layer over the content holding a card.

<!-- pack-components/workspace/title -->
Workspace

<!-- pack-components/workspace/description -->
A window you can drag and dock.

<!-- pack-components/titled-window/title -->
Titled window

<!-- pack-components/titled-window/description -->
A window with title-bar controls over its content.

<!-- pack-components/screened-plate/title -->
Screened plate

<!-- pack-components/screened-plate/description -->
A plate that screens its colour over whatever lies beneath it.

<!-- pack-components/glass-frame/title -->
Glass frame

<!-- pack-components/glass-frame/description -->
A frame mixed over what lies beneath.

<!-- pack-components/sky-window/title -->
Sky window

<!-- pack-components/sky-window/description -->
A panel of text in front of a haze sky with stars.

<!-- pack-components/slide-in/title -->
Slide in

<!-- pack-components/slide-in/description -->
A title that slides in from the left and settles.

<!-- pack-components/drop-in/title -->
Drop in

<!-- pack-components/drop-in/description -->
A line that drops from above and bounces into place.

<!-- pack-components/count-up/title -->
Count up

<!-- pack-components/count-up/description -->
Digits that count up from zero with an ease, once.

<!-- pack-components/breathing-bar/title -->
Breathing bar

<!-- pack-components/breathing-bar/description -->
A bar that breathes in and out on a sine.

<!-- pack-components/marquee-rule/title -->
Marquee rule

<!-- pack-components/marquee-rule/description -->
A rule whose pattern travels along it.

<!-- pack-components/ping-pong/title -->
Ping-pong

<!-- pack-components/ping-pong/description -->
A bar that runs to the end and back, smoothly.

<!-- pack-components/staggered-lines/title -->
Staggered lines

<!-- pack-components/staggered-lines/description -->
Three lines that arrive one after another.

<!-- pack-components/arm-button/title -->
Arm button

<!-- pack-components/arm-button/description -->
A button that arms what it controls: its state turns to armed, in the warning colour.

<!-- pack-components/confirm-dialog/title -->
Confirm dialog

<!-- pack-components/confirm-dialog/description -->
A button that opens a confirmation layer; Cancel closes it, Delete records the choice.

<!-- pack-components/checkbox-meter/title -->
Checkbox meter

<!-- pack-components/checkbox-meter/description -->
A checkbox that fills its bar when checked and empties it when not.

<!-- pack-components/transport/title -->
Transport

<!-- pack-components/transport/description -->
Start, Pause and Stop buttons and the state they set.

<!-- pack-components/search-box/title -->
Search box

<!-- pack-components/search-box/description -->
A Search button that puts focus in the prompt beside it.

<!-- pack-components/typing-sparks/title -->
Typing sparks

<!-- pack-components/typing-sparks/description -->
A prompt whose every keystroke throws sparks above it.

<!-- pack-components/item-menu/title -->
Item menu

<!-- pack-components/item-menu/description -->
Three items; pressing one names it below.

<!-- pack-components/tabs/title -->
Tabs

<!-- pack-components/tabs/description -->
Three tab buttons that change the page under them.

<!-- pack-components/reveal-details/title -->
Reveal details

<!-- pack-components/reveal-details/description -->
A More button that shows a panel of details; the panel's Less button hides it again.

<!-- pack-components/notify-button/title -->
Notify button

<!-- pack-components/notify-button/description -->
A button that brings up a notification card.

<!-- pack-components/settings-list/title -->
Settings list

<!-- pack-components/settings-list/description -->
Three settings; each lights its dot when switched on.

<!-- pack-components/launch-sequence/title -->
Launch sequence

<!-- pack-components/launch-sequence/description -->
A Launch button that starts a counter and an arrival line.

<!-- pack-components/sheet/title -->
Colour picker

<!-- pack-components/sheet/description -->
All of it: seven colour spaces, a field, a track for each channel, the colour typed, the colours that go with it, and fifty-six palettes.

<!-- pack-components/field-and-tracks/title -->
Field and tracks

<!-- pack-components/field-and-tracks/description -->
A field with the hue and the alpha under it and the colour in words: four pieces that show one colour.

<!-- pack-components/wheel-and-tracks/title -->
Wheel and tracks

<!-- pack-components/wheel-and-tracks/description -->
A wheel with lightness, chroma and hue beside it, and the colour itself under them.

<!-- pack-components/palette-chooser/title -->
Palette chooser

<!-- pack-components/palette-chooser/description -->
Fifty-six palettes to look through; u shows the page beside them in the one that is marked.

<!-- pack-components/colour-story/title -->
Colour story

<!-- pack-components/colour-story/description -->
A ground, an ink and an accent, each with its strip, on a card that wears them.

<!-- pack-components/swatch-with-picker/title -->
Swatch with picker

<!-- pack-components/swatch-with-picker/description -->
A colour and a button; the button opens the picker over the page, Enter keeps the colour and Escape puts the old one back.

<!-- pack-components/wheel/title -->
Colour wheel

<!-- pack-components/wheel/description -->
The whole picker with hue round a wheel and chroma to its edge.

<!-- pack-components/column/title -->
Colour picker column

<!-- pack-components/column/description -->
The whole picker in one column, for the side of a page.

<!-- pack-components/strip/title -->
Colour strip

<!-- pack-components/strip/description -->
One row for each channel: the colour, its track and its number.

<!-- pack-components/web-colours/title -->
Web colours

<!-- pack-components/web-colours/description -->
A picker for #rrggbb alone: red, green and blue, HSL and HSV, and no alpha. It can be laid over a picker you have.
