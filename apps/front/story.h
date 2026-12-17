/* What the front page says, in the order it is scrolled through: page.c draws it, and site/pages.mjs takes the same words
 * for the page's own text, which is what is read aloud and what there is without the program. So a string here stays
 * one a script can read: no macros inside the braces, and \n only in a heading. */
#ifndef ARGAND_FRONT_STORY_H
#define ARGAND_FRONT_STORY_H

#include <argand/base.h>

/* What there is beside the words: nothing, a program, lines that arrive, or a list. STOP_TAPE has its heading run across
 * the window, a line each way; STOP_BUILD and STOP_PEOPLE have a program, and the commands or doors under the words. */
typedef enum StopKind { STOP_TOP, STOP_PICTURE, STOP_TAPE, STOP_SCREEN, STOP_LINES, STOP_CODE, STOP_BUILD, STOP_PEOPLE, STOP_AGENTS, STOP_END } StopKind;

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
    const char *piece;          /* the program that hangs there: an exhibit, the Studio, the recorded build, or "parts/NAME",
                                 * a screen of components (site/parts.mjs) */
    ArgandGlyphStyle style;     /* what the whole window is drawn with */
    float windows;              /* how long it is scrolled through */
    Shot shot;
} Stop;

#define SUN(turn) {0.6f, -0.95f, 0.1f * (turn), 2, 0.37f, 0.0f, 0.36f, 1, 0, 0, 0, 1}
#define DUNES(height, pitch, sun, size, sky, light) {height, pitch, 0.9f, 16, sun, -0.16f, size, 0.5f, 1, sky, 0, light}
#define CAMP(gone) {2.2f, -0.20f, 0.5f + 0.03f * (gone), 6 + 5 * (gone), 0.52f, -0.17f, 0.05f, 0, 1, 0.18f, 0, 0.62f}

static const Stop stops[] = {
    {"top", "ARGAND", "Argand is a C library that draws interfaces, charts, 3D models and shaders in terminal characters. It has bindings for Rust, Go, Python and TypeScript.",
     STOP_TOP, NULL, ARGAND_GLYPHS_SHAPES, 1.2f, {1.0f, -0.17f, 0, 0, 0, -0.10f, 0.27f, 0.7f, 1, 0.2f, 0, 1}},

    {"pictures", "IT IS ALL\nTEXT", "Everything in this window, the sun included, is characters with two colours each. Argand samples the picture at up to 32 points a cell and keeps the character that fits best.",
     STOP_PICTURE, NULL, ARGAND_GLYPHS_SHAPES, 1.0f, SUN(0)},
    {NULL, "HALF\nBLOCKS", "The half block splits a cell into two pixels, one above the other. The text colour paints one and the background colour paints the other.",
     STOP_PICTURE, NULL, ARGAND_GLYPHS_HALF_BLOCK, 0.7f, SUN(1)},
    {NULL, "SEXTANTS", "Unicode 13 added characters that cut a cell into six parts, two across and three down. A curve gets three steps in the height of one line of text.",
     STOP_PICTURE, NULL, ARGAND_GLYPHS_SEXTANT, 0.7f, SUN(2)},
    {NULL, "WEDGES", "A wedge cuts its cell along a slant, and a curve seen up close is a row of slants. Check the rim of the sun.",
     STOP_PICTURE, NULL, ARGAND_GLYPHS_WEDGE, 0.7f, SUN(3)},
    {NULL, "BRAILLE", "A braille character has eight dots, so one cell holds eight points of the picture. Each dot is lit by ordered dithering over a dim, blurred copy of the picture, which fills the space between the dots.",
     STOP_PICTURE, NULL, ARGAND_GLYPHS_GLOW, 0.7f, SUN(4)},
    {NULL, "ALPHA\nCHANNELS", "Where no shape fits the picture, Argand mixes the cell's two colours with a shade block, at a quarter, a half or three quarters: an alpha channel drawn in characters.",
     STOP_PICTURE, NULL, ARGAND_GLYPHS_SHADES, 0.7f, SUN(5)},

    {"programs", "GET STARTED QUICK\nWITH THE INCLUDED EXHIBITS", "The SDK comes with 12 finished programs and the source of each. Six of them run on this page: click one and it takes your keys and your pointer. Start from the one that is nearest to what you want to build.",
     STOP_TAPE, NULL, ARGAND_GLYPHS_SHAPES, 1.5f, {2.8f, -0.16f, 0.2f, 2, 0.0f, 0.02f, 0.30f, 0.6f, 1, 0.1f, 0, 0.8f}},
    {NULL, "ORRERY", "This trefoil knot has 1320 vertices. Turn it with the arrow keys, zoom with + and -, and press 2 to see the wireframe.",
     STOP_SCREEN, "orrery", ARGAND_GLYPHS_SHAPES, 1.0f, CAMP(0)},
    {NULL, "SIGNAL\nDESK", "Invented traffic, charted about ten times a second. The line is plotted in braille dots and the bars in half blocks, so both move in steps smaller than a cell.",
     STOP_SCREEN, "signal", ARGAND_GLYPHS_SHAPES, 0.9f, CAMP(1)},
    {NULL, "PROMPTS", "Argand has 16 looks for an input line. Choose one from the list and type in it. The screen also shows the scene command that asks for it.",
     STOP_SCREEN, "prompts", ARGAND_GLYPHS_SHAPES, 0.9f, CAMP(2)},
    {NULL, "DEPARTURES", "The board runs on your clock and serves places that do not exist. When a departure is due, its row scrambles out and the rest move up. Some are delayed.",
     STOP_SCREEN, "departures", ARGAND_GLYPHS_SHAPES, 0.9f, CAMP(3)},
    {NULL, "NIGHT\nRADIO", "A small sequencer writes eight tunes as it plays them, and the bars follow the notes. There is no sound. Press the right arrow for the next tune.",
     STOP_SCREEN, "radio", ARGAND_GLYPHS_SHAPES, 0.9f, CAMP(4)},
    {NULL, "OBLIQUE\nSKY", "Stars stream past the camera at a slant. Drag to look around. The up and down arrows pick one of nine settings, and left and right change it.",
     STOP_SCREEN, "oblique", ARGAND_GLYPHS_SHAPES, 0.9f, CAMP(5)},

    {"parts", "TEXT", "Titles that flip like a departures board, paragraphs that wrap to their window and digits that count up. A line of text can arrive or leave in any of 36 named ways.",
     STOP_SCREEN, "parts/text", ARGAND_GLYPHS_SHAPES, 0.9f, DUNES(6.0f, 0.02f, 0.62f, 0.10f, 0, 0.6f)},
    {NULL, "CHARTS", "Lines, bars, scatter plots, donuts and graphs of nodes. They draw in braille dots or half blocks, so a line moves in steps smaller than a cell. Feed one a new reading and only what changed is drawn.",
     STOP_SCREEN, "parts/charts", ARGAND_GLYPHS_SHAPES, 0.9f, DUNES(1.0f, -0.30f, -0.2f, 0.42f, 0, 0.75f)},
    {NULL, "CONTROLS", "Buttons, checkboxes, choices, prompts and a colour wheel. Click the screen and try them: they take the keyboard and the pointer, here as in a terminal.",
     STOP_SCREEN, "parts/controls", ARGAND_GLYPHS_SHAPES, 0.9f, DUNES(4.2f, -0.34f, 0.5f, 0.07f, 0.5f, 0.6f)},
    {NULL, "WINDOWS", "Windows float, dock and stack, and there are 43 ways to open and close them. These are genie, petal, venetian, shard, origami and vortex fold.",
     STOP_SCREEN, "parts/windows", ARGAND_GLYPHS_SHAPES, 0.9f, DUNES(2.0f, -0.52f, 0.0f, 0.0f, 1.1f, 0.8f)},
    {NULL, "SKIES", "Stars that stream past a camera, fields of colour that drift behind your text, and 28 named weathers. Flakes and sparks can settle on what they land on, and a gust throws them up again.",
     STOP_SCREEN, "parts/skies", ARGAND_GLYPHS_SHAPES, 0.9f, DUNES(8.0f, 0.10f, 0.55f, 0.16f, 0.15f, 0.5f)},
    {NULL, "3D", "Models you can turn, a graph you can fly around, panels that hang in space and a camera that follows a flight plan. All of it ends up as characters.",
     STOP_SCREEN, "parts/space", ARGAND_GLYPHS_SHAPES, 0.9f, {1.6f, -0.95f, 0.4f, 30, 0.7f, -0.12f, 0.12f, 0.2f, 0, 0.12f, 0, 0.9f}},

    {"shaders", "SHADERS", "Write GLSL the way Shadertoy does, with a mainImage function, and Argand draws it in characters. Your program can feed it live values through uniforms, up to 64 of them.",
     STOP_PICTURE, NULL, ARGAND_GLYPHS_SHAPES, 1.0f, {1.6f, -0.30f, 0.9f, 38, 0, -0.6f, 0, 0, 1, 1, 0, 1}},
    {NULL, "BACKGROUNDS", "A shader can fill a panel, a window or the whole screen. A terminal program needs OpenGL ES 3 for that. Where there is none, as on macOS and Windows, your fallback is drawn.",
     STOP_PICTURE, NULL, ARGAND_GLYPHS_SHAPES, 0.9f, {1.6f, -0.45f, 1.2f, 46, 0, -0.6f, 0, 0, 0, 0, 1, 1}},

    {"motion", "MOTION", "Springs, tweens, keyframes and paths run on a clock that your program supplies, so it can draw any moment again exactly. Text can arrive by any of 36 named transitions.",
     STOP_LINES, NULL, ARGAND_GLYPHS_SHAPES, 1.3f, {3.0f, -0.36f, 1.5f, 54, 0.5f, -0.5f, 0.04f, 0, 1, 0.45f, 0, 0.6f}},

    {"studio", "STUDIO", "Click a part to place it, drag it into position and set its values along a timeline. Export gives you the screen and a program that plays it, in each of five languages.",
     STOP_SCREEN, "studio", ARGAND_GLYPHS_SHAPES, 1.3f, {2.4f, -0.24f, 1.8f, 62, -0.6f, -0.2f, 0.05f, 0, 1, 0.1f, 0, 0.55f}},

    {"languages", "FIVE\nLANGUAGES", "The layout of Signal Desk is one JSON file. A feed sends it data, and the longest of the five is 61 lines. The C, Rust, Go and Python players write identical frames.",
     STOP_CODE, NULL, ARGAND_GLYPHS_SHAPES, 2.6f, {2.4f, -0.22f, 2.1f, 70, 0.6f, -0.15f, 0.05f, 0, 1, 0, 0, 0.5f}},

    {"build", "BUILD\nARGAND\nNOW", "You need a C99 compiler and CMake 3.20 or newer. The last command builds the library, the Gallery and the Studio, on a screen drawn by the library it has just built. The one beside this was recorded, and plays at its own speed.",
     STOP_BUILD, "build-argand-now", ARGAND_GLYPHS_SHAPES, 1.4f, {1.0f, -0.20f, 2.3f, 78, -0.34f, -0.06f, 0.22f, 0.7f, 1, 0.15f, 0, 0.85f}},

    {"humans", "MADE FOR\nHUMANS", "A quickstart that ends in a working program, and a page for every component with the component running on it, beside the code that draws it. Here is a short example, and what it draws.",
     STOP_PEOPLE, "parts/example", ARGAND_GLYPHS_SHAPES, 1.2f, {3.4f, -0.02f, 2.6f, 84, 0.45f, -0.22f, 0.14f, 0.5f, 1, 0, 0, 0.95f}},

    {"agents", "MADE FOR\nAGENTS", "The repository has skills that a coding agent loads when it needs them: how to compose a screen, feed it live data and check the picture it made. skills/install.sh puts them where Claude, Codex and Gemini look.",
     STOP_AGENTS, NULL, ARGAND_GLYPHS_SHAPES, 1.2f, {1.4f, -0.50f, 3.0f, 92, 0, -0.6f, 0, 0, 1, 0.9f, 0, 0.75f}},

    {"itself", "BUILT WITH\nARGAND", "This page is one terminal program, compiled to WebAssembly and drawn in cells on a canvas. The window beside this runs the same program again, at its own size, and goes from part to part by itself. Click it and the arrow keys move it.",
     STOP_SCREEN, "front", ARGAND_GLYPHS_SHAPES, 1.2f, {1.1f, -0.30f, 3.15f, 96, 0.2f, -0.12f, 0.2f, 0.6f, 1, 0.3f, 0, 0.9f}},

    {"end", "START\nHERE", "Argand is open source, under the Apache License 2.0.",
     STOP_END, NULL, ARGAND_GLYPHS_SHAPES, 1.0f, {0.8f, -0.22f, 3.3f, 100, 0.30f, -0.04f, 0.34f, 0.7f, 1, 0.2f, 0, 1}},
};
enum { STOPS = sizeof stops / sizeof stops[0] };

static const char *const build_lines[] = {
    "git clone https://github.com/arf-io/argand",
    "cd argand",
    "./build-argand-now",
};

/* Places to go to from here, and the stop that names each. */
typedef enum WayFrom { FROM_PEOPLE, FROM_SKILLS, FROM_GUIDES, FROM_END } WayFrom;
typedef struct Way { WayFrom from; const char *label, *url, *line; } Way;
static const Way ways[] = {
    {FROM_PEOPLE, "Quickstart", "docs/quickstart/", "A note-keeping program in C."},
    {FROM_PEOPLE, "Components", "docs/components/", "Every one, beside its code."},
    {FROM_PEOPLE, "Examples", "docs/example-widget-sheet/", "Small programs to change."},
    {FROM_PEOPLE, "Bindings", "docs/bindings/", "Rust, Go, Python and TypeScript."},
    {FROM_PEOPLE, "Reference", "docs/areas/", "Each part of the library."},
    {FROM_SKILLS, "argand", "https://github.com/arf-io/argand/blob/main/skills/argand/SKILL.md", "Where to begin, and which of the others to load."},
    {FROM_SKILLS, "argand-screens", "https://github.com/arf-io/argand/blob/main/skills/argand-screens/SKILL.md", "Compose a screen that holds at every size."},
    {FROM_SKILLS, "argand-live-data", "https://github.com/arf-io/argand/blob/main/skills/argand-live-data/SKILL.md", "Feed a screen, keep its history, test it."},
    {FROM_SKILLS, "argand-effects", "https://github.com/arf-io/argand/blob/main/skills/argand-effects/SKILL.md", "Choose a stock effect, or write one."},
    {FROM_SKILLS, "argand-components", "https://github.com/arf-io/argand/blob/main/skills/argand-components/SKILL.md", "Use components and packs, or add your own."},
    {FROM_SKILLS, "argand-hosts", "https://github.com/arf-io/argand/blob/main/skills/argand-hosts/SKILL.md", "A terminal, a window, a web page; five languages."},
    {FROM_SKILLS, "argand-contributing", "https://github.com/arf-io/argand/blob/main/skills/argand-contributing/SKILL.md", "Change the SDK itself, and get it merged."},
    {FROM_GUIDES, "LLMs.md", "docs/llms/", "The whole SDK in one page, for a model."},
    {FROM_GUIDES, "AGENTS.md", "docs/agents/", "Build, test and report in this repository."},
    {FROM_GUIDES, "CLAUDE.md", "docs/claude/", "What Claude needs on top of that."},
    {FROM_GUIDES, "GEMINI.md", "docs/gemini/", "The same, for Gemini."},
    {FROM_GUIDES, "CONTRIBUTING.md", "docs/contributing/", "What a pull request needs."},
    {FROM_END, "Gallery", "gallery/", "Twelve programs you can use."},
    {FROM_END, "Studio", "studio/", "Build a screen in the browser."},
    {FROM_END, "Documentation", "docs/", "Start with the quickstart."},
    {FROM_END, "GitHub", "https://github.com/arf-io/argand", "The source, and where to report a bug."},
    {FROM_END, "ARF.io", "https://arf.io", "Augment Research Foundry, who make it."},
    {FROM_END, "Apache 2.0", "docs/license/", "The licence, in full."},
};

#endif
