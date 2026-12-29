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
Argand is a C library that fills a terminal with interfaces, charts, 3D models and shaders, all of them drawn in characters. The same program runs in a terminal, over SSH, in a window and in a web page such as this one, and there are bindings for Rust, Go, Python and TypeScript. It's fun, seriously, and there is a good deal to play with before you write a line of code.

<!-- front/where-it-runs/heading -->
WHERE
IT RUNS

<!-- front/where-it-runs/text -->
Write a screen once, and a host puts it where you want it. Here is one small program at one and the same moment, as it looks in a terminal, over SSH, in a web page, in a GTK window and in a Windows console. Over SSH nothing travels but text, so whoever looks at it has nothing to install. Type ssh -t host yourprogram: the -t asks for a terminal on the far side, because without one the program has nowhere to draw.

<!-- front/it-is-all-text/heading -->
IT IS ALL
TEXT

<!-- front/it-is-all-text/text -->
Everything in this window is made of characters, the sun included. Argand looks at the picture behind a cell at up to 32 points, compares it with the shapes a font can draw, and sets down the character and the two colours that come closest. Press V and the whole page is drawn again in another set of characters, programs and all.

<!-- front/half-blocks/heading -->
HALF
BLOCKS

<!-- front/half-blocks/text -->
The half block fills the upper half of its cell. Argand paints that half in the text colour and the rest in the background colour, which makes two nearly square pixels out of one character, and a picture of 80 by 48 out of an 80 by 24 terminal. The IBM PC had this character in 1981, and it still draws a very decent sun.

<!-- front/sextants/heading -->
SEXTANTS

<!-- front/sextants/text -->
A sextant cuts its cell into six blocks, two across and three down. These characters come from teletext, the pages of news and weather that a television could call up, and Unicode 13 made room for them in 2020. Compared with half blocks the sun has half again as many steps in its height and twice as many in its width, so its rim looks rounder.

<!-- front/wedges/heading -->
WEDGES

<!-- front/wedges/text -->
A wedge cuts its cell with a slanted edge and gives each side a colour of its own. Seen from close by, a curve is a row of short slants, and a wedge has just the slant for it. Follow the rim of the sun with your eye, and each cell along it holds the edge that lies nearest to the curve. A 3D model can be drawn in wedges too, which does wonders for its outline.

<!-- front/braille/heading -->
BRAILLE

<!-- front/braille/text -->
Unicode has 256 braille characters, one for every way to raise some of eight dots, so a cell can hold eight points of a picture. Here ordered dithering decides which of them are lit, and a dim, blurred copy of the picture fills the space in between. Braille is splendid for charts as well, because a line made of dots can climb by a quarter of a row.

<!-- front/alpha-channels/heading -->
ALPHA
CHANNELS

<!-- front/alpha-channels/text -->
Where no shape fits the picture, as in the glow around the sun, Argand takes a shade block, which mixes the two colours of a cell at a quarter, a half or three quarters. It gives a grid of solid cells something very like an alpha channel. Your own colours have a real one, so a pane of tinted glass can lie over whatever is beneath it.

<!-- front/get-started-quick-with-the-included-exhibits/heading -->
GET STARTED QUICK
WITH THE INCLUDED EXHIBITS

<!-- front/get-started-quick-with-the-included-exhibits/text -->
The SDK comes with 12 finished programs and the source of every one. Six of them run on this page: click one and it takes your keys, your wheel and your pointer, and Esc gives them back. When you have found the one that is nearest to what you would like to build, copy it and start taking it apart.

<!-- front/orrery/heading -->
FASHIONABLY
LATE

<!-- front/orrery/text -->
Twelve 3D models, made of nothing but characters, and eleven of them have an excuse. The top hat was held up by a rabbit, the cocktail came by way of the bar, and the other red shoe is still on the stairs. Drag a model or use the arrow keys to go around it, press N for the next arrival, and 1, 2 or 3 to see it solid, as a wireframe or as points.

<!-- front/signal/heading -->
SIGNAL
DESK

<!-- front/signal/text -->
A control desk for a network that does not exist. Sixty times a second the program sends five short commands in one batch, and the wave, the bars, the latency and the load all move with them. The wave is drawn in braille dots and the bars in half blocks, so both glide in steps smaller than a character. The feed behind it is 47 lines of C.

<!-- front/prompts/heading -->
PROMPTS

<!-- front/prompts/text -->
An input line can be an event. Argand has 16 looks for one, among them a field of stars, diagonal silk, a tidepool and a nebula that drifts behind your words, and each is a single name in a single command. Choose one from the list and type into it. Under the prompt you can read the command that asks for the look you are using.

<!-- front/departures/heading -->
DEPARTURES

<!-- front/departures/text -->
A station board for places you will not find on a map. It runs on your own clock, and when a departure is due its row scrambles out, the others move up and a new one flips into place letter by letter. Every cell that changes is one command with a starting time, and Argand plays the rest. Some departures are delayed, as on any real board.

<!-- front/radio/heading -->
NIGHT
RADIO

<!-- front/radio/text -->
A radio station that makes up its own programme. A small sequencer writes eight tunes while it plays them, with chords, a bass and a melody, and 32 bars show the notes from 55 Hz up to 7 kHz. There is no sound, so it will not wake anybody. Press the right arrow for the next tune, and the title and the whole background change with it.

<!-- front/oblique/heading -->
OBLIQUE
SKY

<!-- front/oblique/text -->
The whole sky is one command: a field of haze, a lattice of stars, and a camera that looks along a slant while the stars stream past and leave their trails. Drag it to look around. The up and down arrows choose one of nine settings and the left and right arrows change it, and then the program sends the same command again with a new number in it.

<!-- front/parts-text/heading -->
TEXT

<!-- front/parts-text/text -->
Titles flip over like a departures board, digits count up, colours run through a line, and a whole paragraph can weave itself together out of loose letters. A line of text can arrive or leave in any of 52 named ways, and you choose one by writing its name. Accented letters, wide characters and emoji always travel in one piece.

<!-- front/parts-charts/heading -->
CHARTS

<!-- front/parts-charts/text -->
Bars, donuts, lines, scatter plots, and graphs that work out for themselves where their nodes should go. Argand draws them in braille dots or half blocks, so a reading can move by a fraction of a character and a slow change looks slow. Send a chart new data whenever you have some, and only the cells that changed travel to the terminal.

<!-- front/parts-controls/heading -->
CONTROLS

<!-- front/parts-controls/text -->
Buttons, checkboxes, radio buttons, a colour wheel, and a prompt with a nebula behind it. They are all live, so click the screen and try them with the keyboard or the pointer, exactly as you would in a terminal. Each control is drawn in the glyphs and colours that you give it, and your program receives a typed event when somebody uses one.

<!-- front/parts-windows/heading -->
WINDOWS

<!-- front/parts-windows/text -->
Windows float, dock and stack, and there are 43 ways to open and close them. The six here are genie, petal, venetian, shard, origami and vortex fold. Argand lays the finished window on a mesh and bends the mesh, so the text in it is folded, poured or scattered along with everything else and ends up exactly where it belongs.

<!-- front/parts-skies/heading -->
SKIES

<!-- front/parts-skies/text -->
The SDK has 28 named weathers, and stars and slow fields of colour to put behind your own screen. The snow globe is one of them: its flakes are simulated at 120 steps a second, settle on the floor in drifts and can be thrown up again. You ask for it by name, and a progress bar looks very festive in front of it.

<!-- front/parts-space/heading -->
3D

<!-- front/parts-space/text -->
Models you can turn, a graph you can fly around, panels that hang in space, and a camera that follows a flight plan. The plan is a list of manoeuvres such as cruise, climb, turn and roll, each with the time it takes, and Argand works out where the camera is at every moment. A barrel roll is one step of it, and a loop is another.

<!-- front/shaders/heading -->
SHADERS

<!-- front/shaders/text -->
If you have ever lost an evening to Shadertoy, you already know how this works. Write a mainImage function in GLSL and Argand draws the result in characters, with iTime, iResolution and iMouse where you expect them. Your program can feed it up to 64 named values. The desert and the lights in this sky are one such shader, and your scrolling moves its camera.

<!-- front/backgrounds/heading -->
BACKGROUNDS

<!-- front/backgrounds/text -->
A shader can fill a panel, a window or the whole screen, with your text on top of it, and the passage you are flying through is one. In a terminal it needs OpenGL ES 3, or a Mac. Where there is neither, as on Windows, Argand draws a fallback that you choose. The 12 stage backgrounds and 15 window backgrounds need no graphics processor at all.

<!-- front/motion/heading -->
MOTION

<!-- front/motion/text -->
Springs, tweens, keyframes and paths all run on a clock that your program hands over. Argand never looks at the time by itself, so any moment can be drawn again exactly, and you can pause an animation, step through it, record it or test it like any other function. The lines on this screen come and go by 18 of the 36 text transitions, with the name under each.

<!-- front/studio/heading -->
ARGAND
STAGE

<!-- front/studio/text -->
Argand Stage is a drawing board for all of this, in the browser or in your terminal. Click a part to place it, drag it to where you want it, and set its values along a timeline until it moves the way you had in mind. Export gives you the screen as JSON and a program that plays it, in C, Rust, Go, Python or TypeScript.

<!-- front/five-languages/heading -->
FIVE
LANGUAGES

<!-- front/five-languages/text -->
Signal Desk once more, this time from the inside. Its layout is one JSON file, and here is the feed that keeps it moving, written in five languages. The shortest has 43 lines and the longest 61. The C, Rust, Go and Python players draw identical frames, byte for byte, so you can choose the language you enjoy and lose nothing.

<!-- front/build-argand-now/heading -->
BUILD
ARGAND
NOW

<!-- front/build-argand-now/text -->
Three commands build the library, the Gallery and Argand Stage, and there is a screen to watch while they work. The script makes the library first and shows the rest of the build with it. It needs a C compiler and CMake 3.20, and offers to fetch what your computer is missing. What plays here is a recording of one such build, at its own speed.

<!-- front/parts-example/heading -->
MADE FOR
HUMANS

<!-- front/parts-example/text -->
The quickstart ends with a program of your own that works, a small note-keeper. Every component has a page where it runs beside the code that draws it, so you can watch a thing move before you decide to use it. The Night Festival on this screen, with its donut, its ticket counter and its button, is six commands of JSON.

<!-- front/made-for-agents/heading -->
MADE FOR
AGENTS

<!-- front/made-for-agents/text -->
Coding agents are welcome here. The repository has seven skills for them, and an agent loads one when its task comes up: composing a screen, feeding it live data, choosing an effect, writing a component. The first one teaches it to render the screen and look at the picture. skills/install.sh puts them where Claude, Codex and Gemini look.

<!-- front/front/heading -->
BUILT WITH
ARGAND

<!-- front/front/text -->
This page is a terminal program. It was compiled to WebAssembly, and what you see is its grid of cells, painted on a canvas. The window here runs the whole page once more at its own smaller size and strolls from stop to stop by itself. Click it and the arrow keys move it. It does not open a third page inside the second, which is probably for the best.

<!-- front/start-here/heading -->
START
HERE

<!-- front/start-here/text -->
Argand is open source, under the Apache License 2.0, and there is plenty in it to take apart. Open a program, build a screen of your own, and tell us what you would like it to do next. Come play with us!

<!-- front/take-it-home/heading -->
TAKE IT
HOME

<!-- front/take-it-home/text -->
That was the whole page, and thank you for scrolling through all of it. The panes down here are tinted glass with a real alpha channel, so the desert goes on behind them. Point at a place to go there, or choose one with the left and right arrows and press Enter.

<!-- front/under/where-it-runs/title -->
Over a slow line

<!-- front/under/where-it-runs/text -->
Argand's own programs leave out pictures that do not fit, so a key is answered at once. Yours does it too, in C, once you set keep_up.

<!-- front/under/it-is-all-text/title -->
Glyph styles

<!-- front/under/it-is-all-text/text -->
A program chooses one for its whole tree, or one for a single chart: cell, half-block, quadrant, sextant, octant, wedge, braille, finest, shapes, glow or shades.

<!-- front/under/half-blocks/title -->
A whole chart

<!-- front/under/half-blocks/text -->
These five lines are all there is to a bar chart. The bars grow in halves of a row, and the scale follows the tallest one.

<!-- front/under/sextants/title -->
Big digits

<!-- front/under/sextants/text -->
Numbers are drawn with strokes, in seven segments or out of blocks, and in any glyph style. They can count, wipe in, and change colour from one segment to the next.

<!-- front/under/wedges/title -->
A pie

<!-- front/under/wedges/text -->
Wedges are at their best on something round. Change "pie" to "donut" and the middle opens.

<!-- front/under/braille/title -->
A line in dots

<!-- front/under/braille/text -->
Send the same id again with new points and the line moves. Signal Desk, a little further down, does that sixty times a second.

<!-- front/under/alpha-channels/title -->
Glass

<!-- front/under/alpha-channels/text -->
This is a pane of violet glass. Put it over anything, a chart, a starfield or a form, and what lies behind shows through it.

<!-- front/under/get-started-quick-with-the-included-exhibits/title -->
In the Gallery

<!-- front/under/get-started-quick-with-the-included-exhibits/text -->
The other six are Starwrite, a diary that keeps one plain text file a day; Tidewatch, which watches the computer it runs on; Logbook, which follows a log while it grows; the Writing Room, where a page arrives by ten transitions; and Palettes and Page Palettes, for anybody who can spend an afternoon on colour.

<!-- front/under/fashionably-late/title -->
Your own model

<!-- front/under/fashionably-late/text -->
Start it in a terminal with ARGAND_OBJ=your.obj and your model makes the first entrance. The stars behind it turn a fifth as far as the camera does, and that is where the depth comes from. The mirror ball reflects them: press m for clear, soft or off.

<!-- front/under/signal-desk/title -->
One batch

<!-- front/under/signal-desk/text -->
The first command with an id makes a part, and a later one changes it. What stands in one array happens together or not at all, so a screen is never half up to date.

<!-- front/under/prompts/title -->
Sixteen names

<!-- front/under/prompts/text -->
black-creme, lavender-hush, sage-embers, liquid-linen, diagonal-silk, tidepool, iris, dusk-plasma, nebula, chromatic-type, quiet-machinery, small-pocket, pearl-signal, split-light, braille-field and plasma-360.

<!-- front/under/departures/title -->
The short way

<!-- front/under/departures/text -->
On a screen of your own, "transition": "departure-board" does all of that with one name. Write "cipher-resolve" instead and the letters decipher themselves.

<!-- front/under/night-radio/title -->
Stage backgrounds

<!-- front/under/night-radio/text -->
One word changes the whole room: solid, linear, diagonal, wave, rotating-linear, plasma, concentric, moire, aurora, interference, chevrons or diamond.

<!-- front/under/oblique-sky/title -->
Nine settings

<!-- front/under/oblique-sky/text -->
Heading, slant, speed, streak, density, twinkle, haze, hue turn and roam. Space holds the camera, H hides the panel, and R puts everything back.

<!-- front/under/text/title -->
Some of the 52

<!-- front/under/text/text -->
glyph-rain, station-board, satellite-type, star-map-type, gravity-loom, elastic-type, curtain-type, ash-type, iris-type, ink-tide, orbital-type, folded-type, zipper-type, prism-weave, burst, comet and rain-in.

<!-- front/under/charts/title -->
What else it plots

<!-- front/under/charts/text -->
bars, pie, donut, scatter, line and edges, in any glyph style. A chart can be uncovered from one side, grow from its baseline or sweep open.

<!-- front/under/controls/title -->
Rules in the scene

<!-- front/under/controls/text -->
A scene can answer a control by itself. A rule in the same document watches a value and runs other commands when it crosses a threshold, so a small tool needs hardly any program around it.

<!-- front/under/windows/title -->
Some of the 43

<!-- front/under/windows/text -->
lamp-genie, shard-burst, concertina, portal-fold, orbital-bloom, venetian, ribbon-unfurl, circle-bloom, spring-pop, fragment-scatter, origami, vortex-fold, petal-bloom and gravity-well.

<!-- front/under/skies/title -->
Some of the 28

<!-- front/under/skies/text -->
silver-squall is simulated as well and goes in "draws" too. The others are painted and go in "paints", among them rain-threads, leaf-ribbon, lantern-motes, copper-cinders, chrysanthemum and storm-volume.

<!-- front/under/3d/title -->
A barrel roll

<!-- front/under/3d/text -->
This one flies the camera around its own axis in front of a model, again and again. The same plan steers a starfield, and the stars leave trails.

<!-- front/under/shaders/title -->
Bring your own

<!-- front/under/shaders/text -->
The shader finds the time, the date, the pointer and four channels of noise where Shadertoy has them. Outlines stay sharp, because the characters follow the edges in the picture.

<!-- front/under/backgrounds/title -->
Window backgrounds

<!-- front/under/backgrounds/text -->
linear, double-axis, wave, plasma, caustics, vortex, contours, aurora, woven, moire, tunnel, diamond, bilinear, checker and warp.

<!-- front/under/motion/title -->
A bar that breathes

<!-- front/under/motion/text -->
Any field of any part can be an expression like this one, and then it moves by itself. This bar rises and falls every four seconds for as long as you care to watch.

<!-- front/under/argand-stage/title -->
Starting points

<!-- front/under/argand-stage/text -->
The shelf is full of parts and effects to place, the packs add finished pieces that bring their own motion, and all 15 exhibits open there too, ready to be rearranged.

<!-- front/under/five-languages/title -->
The player

<!-- front/under/five-languages/text -->
This runs Signal Desk in your terminal, and --serve shows it in your browser at the same time. The players in Rust, Go and Python are in apps/players.

<!-- front/under/build-argand-now/title -->
While you wait

<!-- front/under/build-argand-now/text -->
Before it begins, the script compares your source with the latest release and can show you what differs. Add --test and it runs all the tests as well.

<!-- front/under/made-for-agents/title -->
How an agent looks

<!-- front/under/made-for-agents/text -->
An agent can draw any moment of a screen at any size, as text or as a picture, and play keys and clicks from a script. That way it has seen its own work before it shows it to you.

<!-- front/under/built-with-argand/title -->
In your terminal

<!-- front/under/built-with-argand/text -->
The same front opens in a terminal, where two of the exhibits hang in it and change places with the others from time to time.

<!-- front/way/in-a-terminal -->
posix_host, on Linux and macOS.

<!-- front/way/over-ssh -->
The same host, far away.

<!-- front/way/in-a-web-page -->
web_host, or WebAssembly as here.

<!-- front/way/in-a-gtk-window -->
gtk_host, with GTK 4.

<!-- front/way/in-a-windows-console -->
windows_host, from C.

<!-- front/way/quickstart -->
Build a note-keeper in C.

<!-- front/way/components -->
Each one running, with code.

<!-- front/way/examples -->
Small programs to take apart.

<!-- front/way/bindings -->
Rust, Go, Python, TypeScript.

<!-- front/way/reference -->
Every part of the library.

<!-- front/way/argand -->
Where to begin, and what to load.

<!-- front/way/argand-screens -->
Compose a screen for every size.

<!-- front/way/argand-live-data -->
Feed a screen, rewind it, test it.

<!-- front/way/argand-effects -->
Choose an effect, or invent one.

<!-- front/way/argand-components -->
Place a component, or write one.

<!-- front/way/argand-hosts -->
Terminal, window, web page.

<!-- front/way/argand-contributing -->
Change the SDK and get it merged.

<!-- front/way/llms-md -->
The whole SDK on one page.

<!-- front/way/agents-md -->
How to build, test and report.

<!-- front/way/claude-md -->
A few things more, for Claude.

<!-- front/way/gemini-md -->
The same, for Gemini.

<!-- front/way/contributing-md -->
What to put in a pull request.

<!-- front/way/gallery -->
Play with fifteen programs.

<!-- front/way/argand-stage -->
Draw a screen of your own.

<!-- front/way/documentation -->
Begin with the quickstart.

<!-- front/way/github -->
The source and the issues.

<!-- front/way/arf-io -->
The workshop behind it.

<!-- front/way/apache-2-0 -->
The licence, in full.

<!-- front/way/workshop -->
Put a scene together by hand.

<!-- front/way/docs -->
Guides, and every call.

<!-- front/way/catalogue -->
Each effect, with its settings.

<!-- front/way/licence -->
Apache License 2.0.

<!-- front/way/source -->
The library and this page.

<!-- front/way/releases -->
What is new, and archives.

<!-- front/way/alfa-slab-one -->
The letters of the headings.

## The documentation index

<!-- docs/overview/title -->
Overview

<!-- docs/overview/line -->
What is in the library, how to build it, and a useful program that fits on one page.

<!-- docs/quickstart/title -->
Quickstart

<!-- docs/quickstart/line -->
Build Field Log, a small program for keeping notes, then open it up and see how it works.

<!-- docs/install/title -->
Install and compatibility

<!-- docs/install/line -->
Install the SDK, choose the parts you want, check your platform, and mend a setup that fails.

<!-- docs/releases/title -->
Release builds

<!-- docs/releases/line -->
What is in a release archive, and how to build one yourself.

<!-- docs/run/title -->
Run the code

<!-- docs/run/line -->
Take the code from a component's page and run it in your terminal, as JSON, C, Rust, Go, Python or TypeScript.

<!-- docs/modules/title -->
Module catalog

<!-- docs/modules/line -->
The whole cupboard in one table, with the header of every piece and a program that uses it.

<!-- docs/custom-component/title -->
A custom component

<!-- docs/custom-component/line -->
Make a part that nobody has made yet, starting from a small pulse with a timer.

<!-- docs/scene/title -->
Scene documents

<!-- docs/scene/line -->
Build a whole screen by sending it JSON commands, then bring it to life by sending more.

<!-- docs/packs/title -->
Component packs

<!-- docs/packs/line -->
Finished gauges, prompts and titles to place by name, and how to write packs of your own.

<!-- docs/controls/title -->
Control reference

<!-- docs/controls/line -->
Buttons, choices, editors and the rest of the parts that answer back, with their keys.

<!-- docs/text-recipes/title -->
Text effect recipes

<!-- docs/text-recipes/line -->
Ways for a line of text to arrive, from a fade for each letter to the 52 named transitions.

<!-- docs/panel-recipes/title -->
Panel transition recipes

<!-- docs/panel-recipes/line -->
Slide a panel in, open it like an aperture, or take it apart and let the pieces go their own way.

<!-- docs/bindings/title -->
Language bindings

<!-- docs/bindings/line -->
Use Argand in the language you enjoy. What each binding covers, and how to install it.

<!-- docs/go/title -->
Go

<!-- docs/go/line -->
Charts, windows and weather from Go, through cgo.

<!-- docs/rust/title -->
Rust

<!-- docs/rust/line -->
Owned types for the common things, and every function of the C headers in a raw module.

<!-- docs/typescript/title -->
TypeScript

<!-- docs/typescript/line -->
One package for Node and the browser, with the library inside it as WebAssembly.

<!-- docs/python/title -->
Python

<!-- docs/python/line -->
Build a wheel that carries the C library, import it, and start trying things out.

<!-- docs/exhibits/title -->
Writing an exhibit

<!-- docs/exhibits/line -->
Hang a screen of your own in the Gallery, from one JSON document and the code that feeds it.

<!-- docs/catalogue/title -->
Catalogue and Workshop

<!-- docs/catalogue/line -->
Two web pages that hold every component and effect, each in a single file that works offline.

<!-- docs/workshop-projects/title -->
Workshop projects

<!-- docs/workshop-projects/line -->
The JSON file that the Workshop saves, loads and exports from.

<!-- docs/catalog-vocabulary/title -->
Catalog command vocabulary

<!-- docs/catalog-vocabulary/line -->
The short commands that the catalogue's screens are written in, and how they run over a scene.

<!-- docs/player-go/title -->
Go player

<!-- docs/player-go/line -->
Play a Gallery exhibit from Go, and find its cells the same as the C player's.

<!-- docs/player-rust/title -->
Rust player

<!-- docs/player-rust/line -->
Play a Gallery exhibit from Rust, and find its cells the same as the C player's.

<!-- docs/player-python/title -->
Python player

<!-- docs/player-python/line -->
Play a Gallery exhibit from Python, and find its cells the same as the C player's.

<!-- docs/example-widget-sheet/title -->
Widget sheet

<!-- docs/example-widget-sheet/line -->
A fitting room for nineteen kinds of widget, with the options that change how they look.

<!-- docs/example-stage-sheet/title -->
Stage sheet

<!-- docs/example-stage-sheet/line -->
Write a screen like a shopping list, one part to a line, and draw it at any moment.

<!-- docs/example-mixed-materials/title -->
Mixed materials

<!-- docs/example-mixed-materials/line -->
One donut baked three times, in whole cells, half blocks and braille, over moving waves.

<!-- docs/example-scenic-art/title -->
Scenic art

<!-- docs/example-scenic-art/line -->
Five landscapes to look out on, made of triangles, lines and points and drawn in braille.

<!-- docs/example-model-view/title -->
Model view

<!-- docs/example-model-view/line -->
Bring an OBJ file and have it in your terminal, lit, in three calls.

<!-- docs/example-model-bench/title -->
Model bench

<!-- docs/example-model-bench/line -->
A workbench for a textured 3D mesh that you turn and click while you type notes beside it.

<!-- docs/example-camera-sky/title -->
Camera and sky

<!-- docs/example-camera-sky/line -->
Fly a camera through seven skies, by hand or by flight plan. Barrel rolls are encouraged.

<!-- docs/example-graph-3d/title -->
Graph in space

<!-- docs/example-graph-3d/line -->
A plan of work that hangs among the stars, with an inspector for the card you select.

<!-- docs/example-surface-flow-float/title -->
Surface, flow and float

<!-- docs/example-surface-flow-float/line -->
A float on waves, a waterfall, rain on leaves and a channel that fills a pool.

<!-- docs/example-surface-lab/title -->
Surface lab

<!-- docs/example-surface-lab/line -->
One float on one small patch of waves, with all the numbers behind each step.

<!-- docs/example-scene-gallery/title -->
Scene gallery

<!-- docs/example-scene-gallery/line -->
Flight Deck, Tidal Console, Orbital Review and Signal Desk, four screens to pull apart.

<!-- docs/areas/title -->
Reference by area

<!-- docs/areas/line -->
One page for each part of the library, with its headers, options, example and tests.

<!-- docs/text-transitions/title -->
Text transitions

<!-- docs/text-transitions/line -->
Text that rains down, clatters like a station board or weaves itself together, in 52 named ways.

<!-- docs/windows/title -->
Windows

<!-- docs/windows/line -->
Windows that float, dock and stack, and 43 ways to open and close them, origami among them.

<!-- docs/widgets-and-prompts/title -->
Widgets and prompts

<!-- docs/widgets-and-prompts/line -->
The stock widgets and prompts, and the skins, carets and typing effects to dress them in.

<!-- docs/tables/title -->
Tables

<!-- docs/tables/line -->
Headings that stay and sort, numbers that line up, and a hundred thousand rows without the wait.

<!-- docs/lanes/title -->
Lanes over time

<!-- docs/lanes/line -->
Who did what and when, a line for each, with marks to point at and a wheel to zoom with.

<!-- docs/differences/title -->
Differences

<!-- docs/differences/line -->
What became of a text, down to the word, with the quiet parts folded away until you ask.

<!-- docs/terminals/title -->
A terminal

<!-- docs/terminals/line -->
The screen of a program inside yours: its bytes go in, and every key you press comes out.

<!-- docs/forms/title -->
Forms

<!-- docs/forms/line -->
Fields with their rules, each error under its field, and nothing sent until all of it holds up.

<!-- docs/code-and-markdown/title -->
Code and Markdown

<!-- docs/code-and-markdown/line -->
Programs in color, and Markdown that is laid out while it is still arriving, letter by letter if need be.

<!-- docs/keyboard/title -->
Tab goes everywhere

<!-- docs/keyboard/line -->
Everything a click can reach, without a mouse, in a terminal, a browser and a window.

<!-- docs/keys/title -->
Keys that are down

<!-- docs/keys/line -->
Hold two keys and walk in a curve, on any keyboard layout, and stand still when you let go.

<!-- docs/fingers/title -->
Fingers and gestures

<!-- docs/fingers/line -->
Pull a map wider with two fingers, turn it and push it about, or move two sliders at once.

<!-- docs/links-and-copy/title -->
Links and copying

<!-- docs/links-and-copy/line -->
Words that open a page, and the copy keys everybody knows, in a terminal, a browser and a window.

<!-- docs/reading/title -->
What the screen says

<!-- docs/reading/line -->
The whole screen in words, from top to bottom, for ears, for tests and for anybody who asks.

<!-- docs/letters/title -->
Bold, italic, underlined, struck

<!-- docs/letters/line -->
Four marks that a letter can have, and what a terminal, a browser and a window make of them.

<!-- docs/gradients/title -->
Gradients

<!-- docs/gradients/line -->
Colours that run into one another, behind your words, on their letters or inside each cell, in a terminal of any age.

<!-- docs/pictures/title -->
Pictures

<!-- docs/pictures/line -->
Photographs, GIFs that play and pixel art, in real pixels where the terminal has them and in characters everywhere.

<!-- docs/plots/title -->
Plots

<!-- docs/plots/line -->
Bars, pies, donuts, lines, scatter plots and very large digits, smoother than you would expect.

<!-- docs/graphs/title -->
Graphs

<!-- docs/graphs/line -->
Bring the nodes and the edges, and have them laid out in layers, in rings or by force, flat or in 3D.

<!-- docs/spatial/title -->
Spatial and 3D

<!-- docs/spatial/line -->
Cameras, meshes, projection and picking, and the rasterizer that turns 3D into characters.

<!-- docs/camera/title -->
Camera and backdrops

<!-- docs/camera/line -->
Fly through a starfield by hand or by flight plan, with seven skies and two starfields to choose from.

<!-- docs/stage/title -->
Stage components

<!-- docs/stage/line -->
Screens drawn like a poster, with every piece at an exact place over a slowly moving pattern.

<!-- docs/weather-and-particles/title -->
Weather and particles

<!-- docs/weather-and-particles/line -->
Ask for rain, embers or a snow globe by name. There are 28 weathers, and the parts to make more.

<!-- docs/simulation/title -->
Simulation

<!-- docs/simulation/line -->
Waves, channel flow, spray, foam, heat and things that float, stepped by your program.

<!-- docs/simulation-view/title -->
Simulation view

<!-- docs/simulation-view/line -->
A waterfall, its pool and a float that bobs on it, as one component that can be saved while it runs.

<!-- docs/assets/title -->
Assets

<!-- docs/assets/line -->
TheDraw and TrueType lettering, ANSI art, named palettes and 24 materials to paint with.

<!-- docs/scenes/title -->
Declarative scenes

<!-- docs/scenes/line -->
JSON commands, values, expressions, triggers and snapshots, with the headers behind them.

<!-- docs/watch-and-test/title -->
Watch and test a screen

<!-- docs/watch-and-test/line -->
Save the file and see it at once, with what you typed still there. Then let a test press the buttons.

<!-- docs/integer-core/title -->
The integer core

<!-- docs/integer-core/line -->
The haze, the stars and 36 text transitions without floating point, for a kernel console or a boot menu.

<!-- docs/web-host/title -->
Web host

<!-- docs/web-host/line -->
Serve a screen to the browsers on your computer, by itself or beside the terminal it runs in.

<!-- docs/gtk-host/title -->
GTK host

<!-- docs/gtk-host/line -->
The same screen in a GTK 4 window, with its keys, pointer, wheel and resizing.

<!-- docs/egui/title -->
egui

<!-- docs/egui/line -->
A sunset in letters, as a widget in your egui program.

<!-- docs/swift/title -->
Swift

<!-- docs/swift/line -->
A storm in letters, as a view in your Mac program.

<!-- docs/window-harness/title -->
Window harness

<!-- docs/window-harness/line -->
One program in a terminal, in a window, in both at once, in browsers or nowhere at all.

<!-- docs/catalogue-screens/title -->
Catalogue screens

<!-- docs/catalogue-screens/line -->
The flat command language of the catalogue, and the screens that are written in it.

<!-- docs/contributing/title -->
Contributing

<!-- docs/contributing/line -->
Come and join in. What a pull request needs before it can be merged.

<!-- docs/llms/title -->
For language models

<!-- docs/llms/line -->
The whole SDK on one page, for a model that has been asked to make something with it.

<!-- docs/agents/title -->
For agents

<!-- docs/agents/line -->
How an agent builds, tests and reports when it changes this repository.

<!-- docs/claude/title -->
For Claude

<!-- docs/claude/line -->
A few things more for Claude, on top of the instructions for agents.

<!-- docs/gemini/title -->
For Gemini

<!-- docs/gemini/line -->
A few things more for Gemini, on top of the instructions for agents.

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

<!-- docs/over-ssh/title -->
Over SSH

<!-- docs/over-ssh/line -->
Run a program on another machine and see it in the terminal you sit at: colours, characters, tmux and slow connections.

<!-- docs/binding-replay/title -->
Binding replay test

<!-- docs/binding-replay/line -->
One component tree, replayed in five languages, with every cell compared.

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
A station board on your own clock. Each departure flips into place letter by letter, for towns that you will not find on a map.

<!-- exhibits/dictation/title -->
DICTATION

<!-- exhibits/dictation/line -->
Three letters arrive a few characters at a time, marks and all, and look finished while they are still coming.

<!-- exhibits/logbook/title -->
LOGBOOK

<!-- exhibits/logbook/line -->
A log that you can search while it grows, with its newest 2000 entries at hand. In a browser it reads the console.

<!-- exhibits/oblique/title -->
OBLIQUE SKY

<!-- exhibits/oblique/line -->
Stars stream past at a slant and leave their trails behind them. Nine settings change their speed, their haze and their twinkle.

<!-- exhibits/orrery/title -->
FASHIONABLY LATE

<!-- exhibits/orrery/line -->
Twelve models who know how to make an entrance, a top hat and a mirror ball among them. Turn them around, or bring one of your own.

<!-- exhibits/palettes/title -->
PAGE PALETTES

<!-- exhibits/palettes/line -->
One small screen in nine palettes, with the job that each colour does written beside it. Press a number to change its clothes.

<!-- exhibits/postcard/title -->
WISH YOU WERE HERE

<!-- exhibits/postcard/line -->
A photograph, a film and a stamp, straight from their files. Where your terminal shows pixels they are pixels.

<!-- exhibits/prompts/title -->
PROMPT MATERIALS

<!-- exhibits/prompts/line -->
Sixteen looks for an input line, from a field of stars to a nebula. Choose one, type into it, and read the one command that makes it.

<!-- exhibits/radio/title -->
NIGHT RADIO

<!-- exhibits/radio/line -->
Eight tunes that a small sequencer writes while it plays them. You see every note and hear none, so the neighbours sleep well.

<!-- exhibits/ramps/title -->
PALETTES

<!-- exhibits/ramps/line -->
Forty-eight palettes, each as swatches, a ramp, a field of plasma and a chart. It is a fine way to lose an afternoon.

<!-- exhibits/signal/title -->
SIGNAL DESK

<!-- exhibits/signal/line -->
A control desk for a network that does not exist. Its wave, bars and big digits all move sixty times a second.

<!-- exhibits/starwrite/title -->
STARWRITE

<!-- exhibits/starwrite/line -->
A journal under a night sky. What you write is kept in one plain text file a day, which any editor can open.

<!-- exhibits/tidewatch/title -->
TIDEWATCH

<!-- exhibits/tidewatch/line -->
Processors, memory, load, network and disk of the computer it runs on, twice a second. In a browser it makes the numbers up.

<!-- exhibits/writing/title -->
WRITING ROOM

<!-- exhibits/writing/line -->
Write a draft by starlight, then choose one of ten transitions and watch the page set itself in type.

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

<!-- packs/gradients/title -->
Gradients

<!-- packs/gradients/description -->
Gradients behind, on and inside the characters: four shapes, every family of characters that draws inside a cell, and fills for terminals of 256 colours, sixteen or none.

<!-- packs/glass/title -->
Glass

<!-- packs/glass/description -->
Panes of glass over what is on the screen: tinted, frosted, moved aside, still or breathing; a modal card, an overlay and a window of glass.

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
