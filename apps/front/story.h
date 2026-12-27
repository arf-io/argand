/* What the front page says, in the order it is scrolled through: page.c draws it, and site/pages.mjs takes the same words
 * for the page's own text, which is what is read aloud and what there is without the program. So a string here stays
 * one a script can read: no macros inside the braces, and \n only in a heading. */
#ifndef ARGAND_FRONT_STORY_H
#define ARGAND_FRONT_STORY_H

#include <argand/base.h>

/* What there is beside the words: nothing, a program, lines that arrive, or a list. STOP_TAPE has its heading run across
 * the window, a line each way; STOP_BUILD and STOP_PEOPLE have a program, and the commands or doors under the words.
 * STOP_WHERE has one program in every place that a host puts it. STOP_FOOT is what a page has at its foot: every place of
 * the site, and whose it is. */
typedef enum StopKind { STOP_TOP, STOP_WHERE, STOP_PICTURE, STOP_TAPE, STOP_SCREEN, STOP_LINES, STOP_CODE, STOP_BUILD, STOP_PEOPLE, STOP_AGENTS, STOP_END, STOP_FOOT } StopKind;

/* Where the camera is and what it sees (desert.glsl). */
typedef struct Shot {
    float height, pitch, yaw, gone;
    float sun_x, sun_y, sun_r, sun_face;
    float sand, curtains, passage, light;
} Shot;

typedef struct Stop {
    const char *chapter;        /* of the marks at the side; NULL: the one before goes on */
    const char *heading, *text;
    StopKind kind;
    const char *piece;          /* the program that hangs there: an exhibit, Argand Stage, the recorded build, or "parts/NAME",
                                 * a screen of components (site/parts.mjs) */
    ArgandGlyphStyle style;     /* what the whole window is drawn with */
    float windows;              /* how long it is scrolled through */
    Shot shot;
} Stop;

#define SUN(turn) {0.6f, -0.95f, 0.1f * (turn), 2, 0.37f, 0.0f, 0.36f, 1, 0, 0, 0, 1}
#define DUNES(height, pitch, sun, size, sky, light) {height, pitch, 0.9f, 16, sun, -0.16f, size, 0.5f, 1, sky, 0, light}
#define CAMP(gone) {2.2f, -0.20f, 0.5f + 0.03f * (gone), 6 + 5 * (gone), 0.52f, -0.17f, 0.05f, 0, 1, 0.18f, 0, 0.62f}

static const Stop stops[] = {
    {"top", "ARGAND", "Argand is a C library that fills a terminal with interfaces, charts, 3D models and shaders, all of them drawn in characters. The same program runs in a terminal, over SSH, in a window and in a web page such as this one, and there are bindings for Rust, Go, Python and TypeScript. It's fun, seriously, and there is a good deal to play with before you write a line of code.",
     STOP_TOP, NULL, ARGAND_GLYPHS_SHAPES, 1.2f, {1.0f, -0.17f, 0, 0, 0, -0.10f, 0.27f, 0.7f, 1, 0.2f, 0, 1}},

    {"runs", "WHERE\nIT RUNS", "Write a screen once, and a host puts it where you want it. Here is one small program at one and the same moment, as it looks in a terminal, over SSH, in a web page, in a GTK window and in a Windows console. Over SSH nothing travels but text, so whoever looks at it has nothing to install. Type ssh -t host yourprogram: the -t asks for a terminal on the far side, because without one the program has nowhere to draw.",
     STOP_WHERE, NULL, ARGAND_GLYPHS_SHAPES, 1.0f, {1.6f, -0.20f, 0.05f, 1, 0.18f, -0.12f, 0.20f, 0.7f, 1, 0.2f, 0, 0.9f}},

    {"pictures", "IT IS ALL\nTEXT", "Everything in this window is made of characters, the sun included. Argand looks at the picture behind a cell at up to 32 points, compares it with the shapes a font can draw, and sets down the character and the two colours that come closest. Press V and the whole page is drawn again in another set of characters, programs and all.",
     STOP_PICTURE, NULL, ARGAND_GLYPHS_SHAPES, 1.0f, SUN(0)},
    {NULL, "HALF\nBLOCKS", "The half block fills the upper half of its cell. Argand paints that half in the text colour and the rest in the background colour, which makes two nearly square pixels out of one character, and a picture of 80 by 48 out of an 80 by 24 terminal. The IBM PC had this character in 1981, and it still draws a very decent sun.",
     STOP_PICTURE, NULL, ARGAND_GLYPHS_HALF_BLOCK, 0.7f, SUN(1)},
    {NULL, "SEXTANTS", "A sextant cuts its cell into six blocks, two across and three down. These characters come from teletext, the pages of news and weather that a television could call up, and Unicode 13 made room for them in 2020. Compared with half blocks the sun has half again as many steps in its height and twice as many in its width, so its rim looks rounder.",
     STOP_PICTURE, NULL, ARGAND_GLYPHS_SEXTANT, 0.7f, SUN(2)},
    {NULL, "WEDGES", "A wedge cuts its cell with a slanted edge and gives each side a colour of its own. Seen from close by, a curve is a row of short slants, and a wedge has just the slant for it. Follow the rim of the sun with your eye, and each cell along it holds the edge that lies nearest to the curve. A 3D model can be drawn in wedges too, which does wonders for its outline.",
     STOP_PICTURE, NULL, ARGAND_GLYPHS_WEDGE, 0.7f, SUN(3)},
    {NULL, "BRAILLE", "Unicode has 256 braille characters, one for every way to raise some of eight dots, so a cell can hold eight points of a picture. Here ordered dithering decides which of them are lit, and a dim, blurred copy of the picture fills the space in between. Braille is splendid for charts as well, because a line made of dots can climb by a quarter of a row.",
     STOP_PICTURE, NULL, ARGAND_GLYPHS_GLOW, 0.7f, SUN(4)},
    {NULL, "ALPHA\nCHANNELS", "Where no shape fits the picture, as in the glow around the sun, Argand takes a shade block, which mixes the two colours of a cell at a quarter, a half or three quarters. It gives a grid of solid cells something very like an alpha channel. Your own colours have a real one, so a pane of tinted glass can lie over whatever is beneath it.",
     STOP_PICTURE, NULL, ARGAND_GLYPHS_SHADES, 0.7f, SUN(5)},

    {"programs", "GET STARTED QUICK\nWITH THE INCLUDED EXHIBITS", "The SDK comes with 12 finished programs and the source of every one. Six of them run on this page: click one and it takes your keys, your wheel and your pointer, and Esc gives them back. When you have found the one that is nearest to what you would like to build, copy it and start taking it apart.",
     STOP_TAPE, NULL, ARGAND_GLYPHS_SHAPES, 1.5f, {2.8f, -0.16f, 0.2f, 2, 0.0f, -0.26f, 0.30f, 0.6f, 1, 0.1f, 0, 0.8f}},
    {NULL, "FASHIONABLY\nLATE", "Twelve 3D models, made of nothing but characters, and eleven of them have an excuse. The top hat was held up by a rabbit, the cocktail came by way of the bar, and the other red shoe is still on the stairs. Drag a model or use the arrow keys to go around it, press N for the next arrival, and 1, 2 or 3 to see it solid, as a wireframe or as points.",
     STOP_SCREEN, "orrery", ARGAND_GLYPHS_SHAPES, 1.0f, CAMP(0)},
    {NULL, "SIGNAL\nDESK", "A control desk for a network that does not exist. Sixty times a second the program sends five short commands in one batch, and the wave, the bars, the latency and the load all move with them. The wave is drawn in braille dots and the bars in half blocks, so both glide in steps smaller than a character. The feed behind it is 47 lines of C.",
     STOP_SCREEN, "signal", ARGAND_GLYPHS_SHAPES, 0.9f, CAMP(1)},
    {NULL, "PROMPTS", "An input line can be an event. Argand has 16 looks for one, among them a field of stars, diagonal silk, a tidepool and a nebula that drifts behind your words, and each is a single name in a single command. Choose one from the list and type into it. Under the prompt you can read the command that asks for the look you are using.",
     STOP_SCREEN, "prompts", ARGAND_GLYPHS_SHAPES, 0.9f, CAMP(2)},
    {NULL, "DEPARTURES", "A station board for places you will not find on a map. It runs on your own clock, and when a departure is due its row scrambles out, the others move up and a new one flips into place letter by letter. Every cell that changes is one command with a starting time, and Argand plays the rest. Some departures are delayed, as on any real board.",
     STOP_SCREEN, "departures", ARGAND_GLYPHS_SHAPES, 0.9f, CAMP(3)},
    {NULL, "NIGHT\nRADIO", "A radio station that makes up its own programme. A small sequencer writes eight tunes while it plays them, with chords, a bass and a melody, and 32 bars show the notes from 55 Hz up to 7 kHz. There is no sound, so it will not wake anybody. Press the right arrow for the next tune, and the title and the whole background change with it.",
     STOP_SCREEN, "radio", ARGAND_GLYPHS_SHAPES, 0.9f, CAMP(4)},
    {NULL, "OBLIQUE\nSKY", "The whole sky is one command: a field of haze, a lattice of stars, and a camera that looks along a slant while the stars stream past and leave their trails. Drag it to look around. The up and down arrows choose one of nine settings and the left and right arrows change it, and then the program sends the same command again with a new number in it.",
     STOP_SCREEN, "oblique", ARGAND_GLYPHS_SHAPES, 0.9f, CAMP(5)},

    {"parts", "TEXT", "Titles flip over like a departures board, digits count up, colours run through a line, and a whole paragraph can weave itself together out of loose letters. A line of text can arrive or leave in any of 52 named ways, and you choose one by writing its name. Accented letters, wide characters and emoji always travel in one piece.",
     STOP_SCREEN, "parts/text", ARGAND_GLYPHS_SHAPES, 0.9f, DUNES(6.0f, 0.02f, 0.62f, 0.10f, 0, 0.6f)},
    {NULL, "CHARTS", "Bars, donuts, lines, scatter plots, and graphs that work out for themselves where their nodes should go. Argand draws them in braille dots or half blocks, so a reading can move by a fraction of a character and a slow change looks slow. Send a chart new data whenever you have some, and only the cells that changed travel to the terminal.",
     STOP_SCREEN, "parts/charts", ARGAND_GLYPHS_SHAPES, 0.9f, DUNES(1.0f, -0.30f, -0.2f, 0.42f, 0, 0.75f)},
    {NULL, "CONTROLS", "Buttons, checkboxes, radio buttons, a colour wheel, and a prompt with a nebula behind it. They are all live, so click the screen and try them with the keyboard or the pointer, exactly as you would in a terminal. Each control is drawn in the glyphs and colours that you give it, and your program receives a typed event when somebody uses one.",
     STOP_SCREEN, "parts/controls", ARGAND_GLYPHS_SHAPES, 0.9f, DUNES(4.2f, -0.34f, 0.5f, 0.07f, 0.5f, 0.6f)},
    {NULL, "WINDOWS", "Windows float, dock and stack, and there are 43 ways to open and close them. The six here are genie, petal, venetian, shard, origami and vortex fold. Argand lays the finished window on a mesh and bends the mesh, so the text in it is folded, poured or scattered along with everything else and ends up exactly where it belongs.",
     STOP_SCREEN, "parts/windows", ARGAND_GLYPHS_SHAPES, 0.9f, DUNES(2.0f, -0.52f, 0.0f, 0.0f, 1.1f, 0.8f)},
    {NULL, "SKIES", "The SDK has 28 named weathers, and stars and slow fields of colour to put behind your own screen. The snow globe is one of them: its flakes are simulated at 120 steps a second, settle on the floor in drifts and can be thrown up again. You ask for it by name, and a progress bar looks very festive in front of it.",
     STOP_SCREEN, "parts/skies", ARGAND_GLYPHS_SHAPES, 0.9f, DUNES(8.0f, 0.10f, 0.55f, 0.16f, 0.15f, 0.5f)},
    {NULL, "3D", "Models you can turn, a graph you can fly around, panels that hang in space, and a camera that follows a flight plan. The plan is a list of manoeuvres such as cruise, climb, turn and roll, each with the time it takes, and Argand works out where the camera is at every moment. A barrel roll is one step of it, and a loop is another.",
     STOP_SCREEN, "parts/space", ARGAND_GLYPHS_SHAPES, 0.9f, {1.6f, -0.95f, 0.4f, 30, 0.7f, -0.12f, 0.12f, 0.2f, 0, 0.12f, 0, 0.9f}},

    {"shaders", "SHADERS", "If you have ever lost an evening to Shadertoy, you already know how this works. Write a mainImage function in GLSL and Argand draws the result in characters, with iTime, iResolution and iMouse where you expect them. Your program can feed it up to 64 named values. The desert and the lights in this sky are one such shader, and your scrolling moves its camera.",
     STOP_PICTURE, NULL, ARGAND_GLYPHS_SHAPES, 1.0f, {1.6f, -0.30f, 0.9f, 38, 0, -0.6f, 0, 0, 1, 1, 0, 1}},
    {NULL, "BACKGROUNDS", "A shader can fill a panel, a window or the whole screen, with your text on top of it, and the passage you are flying through is one. In a terminal it needs OpenGL ES 3, or a Mac. Where there is neither, as on Windows, Argand draws a fallback that you choose. The 12 stage backgrounds and 15 window backgrounds need no graphics processor at all.",
     STOP_PICTURE, NULL, ARGAND_GLYPHS_SHAPES, 0.9f, {1.6f, -0.45f, 1.2f, 46, 0, -0.6f, 0, 0, 0, 0, 1, 1}},

    {"motion", "MOTION", "Springs, tweens, keyframes and paths all run on a clock that your program hands over. Argand never looks at the time by itself, so any moment can be drawn again exactly, and you can pause an animation, step through it, record it or test it like any other function. The lines on this screen come and go by 18 of the 36 text transitions, with the name under each.",
     STOP_LINES, NULL, ARGAND_GLYPHS_SHAPES, 1.3f, {3.0f, -0.36f, 1.5f, 54, 0.5f, -0.5f, 0.04f, 0, 1, 0.45f, 0, 0.6f}},

    {"studio", "ARGAND\nSTAGE", "Argand Stage is a drawing board for all of this, in the browser or in your terminal. Click a part to place it, drag it to where you want it, and set its values along a timeline until it moves the way you had in mind. Export gives you the screen as JSON and a program that plays it, in C, Rust, Go, Python or TypeScript.",
     STOP_SCREEN, "studio", ARGAND_GLYPHS_SHAPES, 1.3f, {2.4f, -0.24f, 1.8f, 62, -0.6f, -0.2f, 0.05f, 0, 1, 0.1f, 0, 0.55f}},

    {"languages", "FIVE\nLANGUAGES", "Signal Desk once more, this time from the inside. Its layout is one JSON file, and here is the feed that keeps it moving, written in five languages. The shortest has 43 lines and the longest 61. The C, Rust, Go and Python players draw identical frames, byte for byte, so you can choose the language you enjoy and lose nothing.",
     STOP_CODE, NULL, ARGAND_GLYPHS_SHAPES, 2.6f, {2.4f, -0.22f, 2.1f, 70, 0.6f, -0.15f, 0.05f, 0, 1, 0, 0, 0.5f}},

    {"build", "BUILD\nARGAND\nNOW", "Three commands build the library, the Gallery and Argand Stage, and there is a screen to watch while they work. The script makes the library first and shows the rest of the build with it. It needs a C compiler and CMake 3.20, and offers to fetch what your computer is missing. What plays here is a recording of one such build, at its own speed.",
     STOP_BUILD, "build-argand-now", ARGAND_GLYPHS_SHAPES, 1.4f, {1.0f, -0.20f, 2.3f, 78, -0.34f, -0.06f, 0.22f, 0.7f, 1, 0.15f, 0, 0.85f}},

    {"humans", "MADE FOR\nHUMANS", "The quickstart ends with a program of your own that works, a small note-keeper. Every component has a page where it runs beside the code that draws it, so you can watch a thing move before you decide to use it. The Night Festival on this screen, with its donut, its ticket counter and its button, is six commands of JSON.",
     STOP_PEOPLE, "parts/example", ARGAND_GLYPHS_SHAPES, 1.2f, {3.4f, -0.02f, 2.6f, 84, 0.45f, -0.22f, 0.14f, 0.5f, 1, 0, 0, 0.95f}},

    {"agents", "MADE FOR\nAGENTS", "Coding agents are welcome here. The repository has seven skills for them, and an agent loads one when its task comes up: composing a screen, feeding it live data, choosing an effect, writing a component. The first one teaches it to render the screen and look at the picture. skills/install.sh puts them where Claude, Codex and Gemini look.",
     STOP_AGENTS, NULL, ARGAND_GLYPHS_SHAPES, 1.2f, {1.4f, -0.50f, 3.0f, 92, 0, -0.6f, 0, 0, 1, 0.9f, 0, 0.75f}},

    {"itself", "BUILT WITH\nARGAND", "This page is a terminal program. It was compiled to WebAssembly, and what you see is its grid of cells, painted on a canvas. The window here runs the whole page once more at its own smaller size and strolls from stop to stop by itself. Click it and the arrow keys move it. It does not open a third page inside the second, which is probably for the best.",
     STOP_SCREEN, "front", ARGAND_GLYPHS_SHAPES, 1.2f, {1.1f, -0.30f, 3.15f, 96, 0.2f, -0.12f, 0.2f, 0.6f, 1, 0.3f, 0, 0.9f}},

    {"end", "START\nHERE", "Argand is open source, under the Apache License 2.0, and there is plenty in it to take apart. Open a program, build a screen of your own, and tell us what you would like it to do next. Come play with us!",
     STOP_END, NULL, ARGAND_GLYPHS_SHAPES, 1.0f, {0.8f, -0.22f, 3.3f, 100, 0.30f, -0.04f, 0.34f, 0.7f, 1, 0.2f, 0, 1}},

    {NULL, "TAKE IT\nHOME", "That was the whole page, and thank you for scrolling through all of it. The panes down here are tinted glass with a real alpha channel, so the desert goes on behind them. Point at a place to go there, or choose one with the left and right arrows and press Enter.",
     STOP_FOOT, NULL, ARGAND_GLYPHS_SHAPES, 1.0f, {0.8f, -0.22f, 3.3f, 100, 0.30f, -0.04f, 0.34f, 0.7f, 1, 0.2f, 0, 1}},
};
enum { STOPS = sizeof stops / sizeof stops[0] };

/* Under the words, where the window has room for them: a few lines that make what the stop shows, and more to say about
 * it. The stop is named by its heading. Every line is one that runs (test/samples.c): no line is longer than 36
 * characters, which is what stands beside a picture in a window of 120 columns. */
enum { SAMPLE_LINES = 7, SAMPLE_COLUMNS = 36 };
typedef struct Sample {
    const char *of, *made;                  /* the stop, and what the lines are written in; NULL: there are none */
    const char *lines[SAMPLE_LINES];
    const char *title, *text;
} Sample;
static const Sample samples[] = {
    {"WHERE\nIT RUNS", NULL,
     {NULL},
     "Over a slow line",
     "Argand's own programs leave out pictures that do not fit, so a key is answered at once. Yours does it too, in C, once you set keep_up."},
    {"IT IS ALL\nTEXT", "C",
     {"argand_tree_set_glyph_style(tree,",
      "    ARGAND_GLYPHS_SHAPES);"},
     "Glyph styles",
     "A program chooses one for its whole tree, or one for a single chart: cell, half-block, quadrant, sextant, octant, wedge, braille, finest, shapes, glow or shades."},
    {"HALF\nBLOCKS", "JSON",
     {"{\"op\": \"plot\", \"id\": \"bars\",",
      " \"kind\": \"bars\", \"autoY\": true,",
      " \"sampling\": \"half-block\",",
      " \"foreground\": \"#ff5c9e\", \"data\":",
      " [{\"y\": 3}, {\"y\": 7}, {\"y\": 5}]}"},
     "A whole chart",
     "These five lines are all there is to a bar chart. The bars grow in halves of a row, and the scale follows the tallest one."},
    {"SEXTANTS", "JSON",
     {"{\"op\": \"digits\", \"id\": \"time\",",
      " \"text\": \"23:41\",",
      " \"face\": \"segments\",",
      " \"sampling\": \"sextant\",",
      " \"foreground\": \"#ff8b3d\"}"},
     "Big digits",
     "Numbers are drawn with strokes, in seven segments or out of blocks, and in any glyph style. They can count, wipe in, and change colour from one segment to the next."},
    {"WEDGES", "JSON",
     {"{\"op\": \"plot\", \"id\": \"pie\",",
      " \"kind\": \"pie\", \"sampling\": \"wedge\",",
      " \"sampleColors\": true, \"data\": [",
      "  {\"y\": 5, \"color\": \"#ff8b3d\"},",
      "  {\"y\": 3, \"color\": \"#c465f5\"}]}"},
     "A pie",
     "Wedges are at their best on something round. Change \"pie\" to \"donut\" and the middle opens."},
    {"BRAILLE", "JSON",
     {"{\"op\": \"plot\", \"id\": \"tide\",",
      " \"kind\": \"line\", \"autoX\": true,",
      " \"sampling\": \"braille\",",
      " \"foreground\": \"#ff8b3d\",",
      " \"autoY\": true, \"data\": [",
      "  {\"x\": 0}, {\"x\": 1, \"y\": 9},",
      "  {\"x\": 2, \"y\": 4}]}"},
     "A line in dots",
     "Send the same id again with new points and the line moves. Signal Desk, a little further down, does that sixty times a second."},
    {"ALPHA\nCHANNELS", "JSON",
     {"{\"op\": \"shade\", \"id\": \"pane\",",
      " \"glass\": {",
      "  \"color\": \"#c465f5\",",
      "  \"alpha\": 0.3}}"},
     "Glass",
     "This is a pane of violet glass. Put it over anything, a chart, a starfield or a form, and what lies behind shows through it."},
    {"GET STARTED QUICK\nWITH THE INCLUDED EXHIBITS", NULL,
     {NULL},
     "In the Gallery",
     "The other six are Starwrite, a diary that keeps one plain text file a day; Tidewatch, which watches the computer it runs on; Logbook, which follows a log while it grows; the Writing Room, where a page arrives by ten transitions; and Palettes and Page Palettes, for anybody who can spend an afternoon on colour."},
    {"FASHIONABLY\nLATE", "JSON",
     {"{\"op\": \"model-view\", \"id\": \"model\",",
      " \"mesh\": \"top-hat\",",
      " \"draw\": \"wire\",",
      " \"azimuth\": 0.6, \"elevation\": 0.35,",
      " \"turnPerSecond\": 0.4}"},
     "Your own model",
     "Start it in a terminal with ARGAND_OBJ=your.obj and your model makes the first entrance. The stars behind it turn a fifth as far as the camera does, and that is where the depth comes from. The mirror ball reflects them: press m for clear, soft or off."},
    {"SIGNAL\nDESK", "JSON",
     {"[{\"op\": \"digits\", \"id\": \"lat\",",
      "  \"value\": 1341},",
      " {\"op\": \"progress\", \"id\": \"load\",",
      "  \"value\": 62}]"},
     "One batch",
     "The first command with an id makes a part, and a later one changes it. What stands in one array happens together or not at all, so a screen is never half up to date."},
    {"PROMPTS", "JSON",
     {"{\"op\": \"prompt\", \"id\": \"stage\",",
      " \"look\": \"nebula\"}"},
     "Sixteen names",
     "black-creme, lavender-hush, sage-embers, liquid-linen, diagonal-silk, tidepool, iris, dusk-plasma, nebula, chromatic-type, quiet-machinery, small-pocket, pearl-signal, split-light, braille-field and plasma-360."},
    {"DEPARTURES", "JSON",
     {"{\"op\": \"text-effect\", \"id\": \"r0d\",",
      " \"text\": \"VELA LIGHTHOUSE\",",
      " \"startUs\": 4000000, \"effect\":",
      " {\"visibility\": \"reveal\", \"glyphs\":",
      "  {\"kind\": \"flipboard\", \"alphabet\":",
      "   [\"A\", \"V\"], \"intervalUs\": 42000},",
      "  \"durationUs\": 900000}}"},
     "The short way",
     "On a screen of your own, \"transition\": \"departure-board\" does all of that with one name. Write \"cipher-resolve\" instead and the letters decipher themselves."},
    {"NIGHT\nRADIO", "JSON",
     {"{\"op\": \"backdrop\", \"id\": \"room\",",
      " \"stage\": \"moire\"}"},
     "Stage backgrounds",
     "One word changes the whole room: solid, linear, diagonal, wave, rotating-linear, plasma, concentric, moire, aurora, interference, chevrons or diamond."},
    {"OBLIQUE\nSKY", "JSON",
     {"{\"op\": \"backdrop\", \"id\": \"sky\",",
      " \"frameUs\": 16666, \"layers\": [",
      "  {\"kind\": \"field\",",
      "   \"field\": {\"sky\": \"haze\"}},",
      "  {\"kind\": \"stars\",",
      "   \"stars\": {\"sky\": \"source\"}}]}"},
     "Nine settings",
     "Heading, slant, speed, streak, density, twinkle, haze, hue turn and roam. Space holds the camera, H hides the panel, and R puts everything back."},
    {"TEXT", "JSON",
     {"{\"op\": \"text-effect\", \"id\": \"title\",",
      " \"text\": \"Good evening, night owls\",",
      " \"foreground\": \"#ff8b3d\",",
      " \"transition\": \"comet-stitch\",",
      " \"frameUs\": 16666}"},
     "Some of the 52",
     "glyph-rain, station-board, satellite-type, star-map-type, gravity-loom, elastic-type, curtain-type, ash-type, iris-type, ink-tide, orbital-type, folded-type, zipper-type, prism-weave, burst, comet and rain-in."},
    {"CHARTS", "JSON",
     {"{\"op\": \"plot\", \"id\": \"seats\",",
      " \"kind\": \"donut\", \"holeRatio\": 0.6,",
      " \"sampling\": \"braille\",",
      " \"sampleColors\": true, \"data\": [",
      "  {\"y\": 5, \"color\": \"#ff8b3d\"},",
      "  {\"y\": 3, \"color\": \"#c465f5\"}]}"},
     "What else it plots",
     "bars, pie, donut, scatter, line and edges, in any glyph style. A chart can be uncovered from one side, grow from its baseline or sweep open."},
    {"CONTROLS", "JSON",
     {"{\"op\": \"button\", \"id\": \"book\",",
      " \"label\": \"Book a seat\"}"},
     "Rules in the scene",
     "A scene can answer a control by itself. A rule in the same document watches a value and runs other commands when it crosses a threshold, so a small tool needs hardly any program around it."},
    {"WINDOWS", "C",
     {"argand_window_transition_create(",
      "    NULL, \"origami\", 2030,",
      "    &options, &window);"},
     "Some of the 43",
     "lamp-genie, shard-burst, concertina, portal-fold, orbital-bloom, venetian, ribbon-unfurl, circle-bloom, spring-pop, fragment-scatter, origami, vortex-fold, petal-bloom and gravity-well."},
    {"SKIES", "JSON",
     {"{\"op\": \"layer-view\", \"id\": \"globe\",",
      " \"draws\": [{\"weather\": \"snowglobe\",",
      "  \"weatherOptions\": {",
      "   \"repeatUs\": 6000000, \"camera\":",
      "   {\"position\": [0, 8, 40],",
      "    \"yaw\": 0, \"pitch\": 0},",
      "   \"emitter\": [0, 14, 0]}}]}"},
     "Some of the 28",
     "silver-squall is simulated as well and goes in \"draws\" too. The others are painted and go in \"paints\", among them rain-threads, leaf-ribbon, lantern-motes, copper-cinders, chrysanthemum and storm-volume."},
    {"3D", "JSON",
     {"{\"op\": \"model-view\", \"id\": \"fly\",",
      " \"mesh\": \"knot\", \"flight\": {",
      "  \"kind\": \"steps\", \"repeat\": true,",
      "  \"origin\": {\"position\": [0, 0, 9]},",
      "  \"steps\": [{\"kind\": \"roll\",",
      "   \"degrees\": 360,",
      "   \"durationUs\": 9000000}]}}"},
     "A barrel roll",
     "This one flies the camera around its own axis in front of a model, again and again. The same plan steers a starfield, and the stars leave trails."},
    {"SHADERS", "GLSL",
     {"void mainImage(out vec4 c, vec2 p) {",
      "    vec2 uv = p / iResolution.xy;",
      "    float t = .5 + .5 * sin(iTime);",
      "    c = vec4(uv, t, 1.);",
      "}"},
     "Bring your own",
     "The shader finds the time, the date, the pointer and four channels of noise where Shadertoy has them. Outlines stay sharp, because the characters follow the edges in the picture."},
    {"BACKGROUNDS", "JSON",
     {"{\"op\": \"shade\", \"id\": \"back\",",
      " \"background\": \"aurora\",",
      " \"repaintUs\": 16666}"},
     "Window backgrounds",
     "linear, double-axis, wave, plasma, caustics, vortex, contours, aurora, woven, moire, tunnel, diamond, bilinear, checker and warp."},
    {"MOTION", "JSON",
     {"{\"op\": \"progress\", \"id\": \"tide\",",
      " \"maximum\": 100, \"filled\":",
      " {\"foreground\": \"#ff8b3d\"}, \"value\":",
      " {\"expression\": {\"round\": {\"wave\": {",
      "   \"shape\": \"sine\", \"min\": 10,",
      "   \"max\": 90, \"periodUs\": 4000000",
      " }}}}}"},
     "A bar that breathes",
     "Any field of any part can be an expression like this one, and then it moves by itself. This bar rises and falls every four seconds for as long as you care to watch."},
    {"ARGAND\nSTAGE", "Shell",
     {"build-apps/studio/argand-stage"},
     "Starting points",
     "The shelf is full of parts and effects to place, the packs add finished pieces that bring their own motion, and all 15 exhibits open there too, ready to be rearranged."},
    {"FIVE\nLANGUAGES", "Shell",
     {"build-apps/gallery/argand-play \\",
      "    signal --serve"},
     "The player",
     "This runs Signal Desk in your terminal, and --serve shows it in your browser at the same time. The players in Rust, Go and Python are in apps/players."},
    {"BUILD\nARGAND\nNOW", NULL,
     {NULL},
     "While you wait",
     "Before it begins, the script compares your source with the latest release and can show you what differs. Add --test and it runs all the tests as well."},
    {"MADE FOR\nAGENTS", "Shell",
     {"skills/install.sh --project ."},
     "How an agent looks",
     "An agent can draw any moment of a screen at any size, as text or as a picture, and play keys and clicks from a script. That way it has seen its own work before it shows it to you."},
    {"BUILT WITH\nARGAND", "Shell",
     {"build-apps/front/argand-front"},
     "In your terminal",
     "The same front opens in a terminal, where two of the exhibits hang in it and change places with the others from time to time."},
};

static const char *const build_lines[] = {
    "git clone https://github.com/arf-io/argand",
    "cd argand",
    "./build-argand-now",
};

/* Places to go to from here, and the stop that names each. */
typedef enum WayFrom { FROM_WHERE, FROM_PEOPLE, FROM_SKILLS, FROM_GUIDES, FROM_END, FROM_SITE, FROM_BOOKS, FROM_SOURCE } WayFrom;
typedef struct Way { WayFrom from; const char *label, *url, *line; } Way;
static const Way ways[] = {
    {FROM_WHERE, "In a terminal", "docs/quickstart/", "posix_host, on Linux and macOS."},
    {FROM_WHERE, "Over SSH", "docs/over-ssh/", "The same host, far away."},
    {FROM_WHERE, "In a web page", "docs/web-host/", "web_host, or WebAssembly as here."},
    {FROM_WHERE, "In a GTK window", "docs/gtk-host/", "gtk_host, with GTK 4."},
    {FROM_WHERE, "In a Windows console", "docs/windows-host/", "windows_host, from C."},
    {FROM_PEOPLE, "Quickstart", "docs/quickstart/", "Build a note-keeper in C."},
    {FROM_PEOPLE, "Components", "docs/components/", "Each one running, with code."},
    {FROM_PEOPLE, "Examples", "docs/example-widget-sheet/", "Small programs to take apart."},
    {FROM_PEOPLE, "Bindings", "docs/bindings/", "Rust, Go, Python, TypeScript."},
    {FROM_PEOPLE, "Reference", "docs/areas/", "Every part of the library."},
    {FROM_SKILLS, "argand", "https://github.com/arf-io/argand/blob/main/skills/argand/SKILL.md", "Where to begin, and what to load."},
    {FROM_SKILLS, "argand-screens", "https://github.com/arf-io/argand/blob/main/skills/argand-screens/SKILL.md", "Compose a screen for every size."},
    {FROM_SKILLS, "argand-live-data", "https://github.com/arf-io/argand/blob/main/skills/argand-live-data/SKILL.md", "Feed a screen, rewind it, test it."},
    {FROM_SKILLS, "argand-effects", "https://github.com/arf-io/argand/blob/main/skills/argand-effects/SKILL.md", "Choose an effect, or invent one."},
    {FROM_SKILLS, "argand-components", "https://github.com/arf-io/argand/blob/main/skills/argand-components/SKILL.md", "Place a component, or write one."},
    {FROM_SKILLS, "argand-hosts", "https://github.com/arf-io/argand/blob/main/skills/argand-hosts/SKILL.md", "Terminal, window, web page."},
    {FROM_SKILLS, "argand-contributing", "https://github.com/arf-io/argand/blob/main/skills/argand-contributing/SKILL.md", "Change the SDK and get it merged."},
    {FROM_GUIDES, "LLMs.md", "docs/llms/", "The whole SDK on one page."},
    {FROM_GUIDES, "AGENTS.md", "docs/agents/", "How to build, test and report."},
    {FROM_GUIDES, "CLAUDE.md", "docs/claude/", "A few things more, for Claude."},
    {FROM_GUIDES, "GEMINI.md", "docs/gemini/", "The same, for Gemini."},
    {FROM_GUIDES, "CONTRIBUTING.md", "docs/contributing/", "What to put in a pull request."},
    {FROM_END, "Gallery", "gallery/", "Play with fifteen programs."},
    {FROM_END, "Argand Stage", "stage/", "Draw a screen of your own."},
    {FROM_END, "Documentation", "docs/", "Begin with the quickstart."},
    {FROM_END, "GitHub", "https://github.com/arf-io/argand", "The source and the issues."},
    {FROM_END, "ARF.io", "https://arf.io", "The workshop behind it."},
    {FROM_END, "Apache 2.0", "docs/license/", "The licence, in full."},
    {FROM_SITE, "Gallery", "gallery/", "Play with fifteen programs."},
    {FROM_SITE, "Argand Stage", "stage/", "Draw a screen of your own."},
    {FROM_SITE, "Workshop", "workshop/", "Put a scene together by hand."},
    {FROM_BOOKS, "Docs", "docs/", "Guides, and every call."},
    {FROM_BOOKS, "Catalogue", "catalogue/", "Each effect, with its settings."},
    {FROM_BOOKS, "Licence", "docs/license/", "Apache License 2.0."},
    {FROM_SOURCE, "Source", "https://github.com/arf-io/argand", "The library and this page."},
    {FROM_SOURCE, "Releases", "https://github.com/arf-io/argand/releases", "What is new, and archives."},
    {FROM_SOURCE, "Alfa Slab One", "licences/alfa-slab-one.txt", "The letters of the headings."},
};

#endif
