/* The Argand app kit: what Argand Stage and the Gallery share.
 *
 * Everything here is application code built on the public SDK: a colour
 * story, drawing helpers over a paint context, a braille plotter, springs
 * with a little state, and a run loop that drives the same tree in a
 * terminal, in a browser, or headless into frame dumps. Nothing in the kit
 * is private to the SDK; read it as an example of extending Argand. */
#ifndef ARGAND_APP_KIT_H
#define ARGAND_APP_KIT_H

#include <argand/animation.h>
#include <argand/component.h>
#include <argand/focus.h>
#include <argand/page_palette.h>
#include <argand/paint.h>
#include <argand/paint_mix.h>
#include <argand/scene.h>
#include <argand/shade.h>
#include <argand/shader.h>

#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- colour ---------------------------------------------------------- */

#define ARGAND_KIT_RGB(hex) ((ArgandRgba){(uint8_t)((hex) >> 16), (uint8_t)((hex) >> 8), (uint8_t)(hex), 255})

/* A colour story: the handful of colours a whole application is drawn in,
 * one for each of the SDK's page palettes (<argand/page_palette.h>). */
typedef struct ArgandKitStory {
    const char *name, *subtitle;
    ArgandRgba ink;     /* the night itself */
    ArgandRgba deep;    /* a panel resting on it */
    ArgandRgba raised;  /* a panel lifted off it */
    ArgandRgba line;    /* hairlines */
    ArgandRgba faint, dim, text, bright;  /* four weights of type */
    ArgandRgba a, b, c, d, e;             /* the signature stops, in order */
    ArgandRgba good, warn, bad;
    ArgandRgba lead;    /* the one of the five that is seen best on ink: what Tab is on has a line in it */
} ArgandKitStory;

enum { ARGAND_KIT_STORY_VELVET, ARGAND_KIT_STORY_TIDAL, ARGAND_KIT_STORY_COPPER, ARGAND_KIT_STORY_PEARL, ARGAND_KIT_STORY_EMBER, ARGAND_KIT_STORY_MOSS, ARGAND_KIT_STORY_DUSK,
       ARGAND_KIT_STORY_FROST, ARGAND_KIT_STORY_DESERT, ARGAND_KIT_STORY_COUNT };
const ArgandKitStory *argand_kit_story(int index);
/* The story in force, cross-faded in OKLab while it changes. This is what a program draws its own words with, so the two
 * quiet weights of type are raised where the palette has them too dark to read: on a raised panel faint stands at
 * ARGAND_KIT_FAINT_CONTRAST to 1 and dim at ARGAND_KIT_DIM_CONTRAST to 1, or more. argand_kit_story has the palette as it is, for a document.
 * Of sixteen colours that are not the SDK's (argand_kit_story_show) the text and the grounds are moved too where it cannot be
 * read on them. */
const ArgandKitStory *argand_kit_now(void);
#define ARGAND_KIT_FAINT_CONTRAST 4.5
#define ARGAND_KIT_DIM_CONTRAST 6.0
/* The contrast of two opaque colours as WCAG 2 counts it, 1 to 21. */
double argand_kit_contrast(ArgandRgba a, ArgandRgba b);
void argand_kit_story_set(int index, ArgandTimeUs now);
/* Any sixteen colours as the story, such as one of argand_page_palette_make or a person's own. Its names are copied. */
void argand_kit_story_show(const ArgandPagePalette *palette, ArgandTimeUs now);
/* The story in force, as the sixteen roles of a page: for a component of the SDK that takes one. */
ArgandPagePalette argand_kit_story_page(void);
void argand_kit_story_tick(ArgandTimeUs now);
/* Whether it is on its way from one to the next, so that what is drawn in it has to be drawn again. */
bool argand_kit_story_fading(void);
/* Which story is in force, ARGAND_KIT_STORY_VELVET and so on; after argand_kit_story_show a number past those, another one for every
 * palette shown. */
int argand_kit_story_index(void);

ArgandRgba argand_kit_alpha(ArgandRgba color, double alpha);
/* Perceptual mix (OKLab), t in [0,1]; alpha interpolates linearly. */
ArgandRgba argand_kit_mix(ArgandRgba from, ArgandRgba to, double t);
ArgandRgba argand_kit_oklch(double lightness, double chroma, double hue_degrees);
/* The hues a story's accents lie among, in whole degrees of OKLCH: from which, -320 to 150, and how far, 60 to 280. */
void argand_kit_hues(const ArgandKitStory *story, double *first, double *range);
/* Lighten or darken in OKLab by a lightness delta. */
ArgandRgba argand_kit_shift(ArgandRgba color, double lightness_delta);
/* The story's five stops as a continuous ramp, t wraps. */
ArgandRgba argand_kit_ramp(const ArgandKitStory *story, double t);
/* Source-over in encoded sRGB. Nothing in the kit uses it now: every helper that
 * pre-flattens a translucent color (argand_kit_thumb included) uses argand_kit_flatten, so a
 * translucent color shows what the presenter would show. Kept for applications
 * that blend on purpose in encoded space. */
ArgandRgba argand_kit_over(ArgandRgba below, ArgandRgba above);
/* Source-over in linear light, as the terminal presenter flattens a cell
 * (docs/CONTRACTS.md, presentation). What a frame dump and the web page
 * show for a translucent color must be this, not argand_kit_over. */
ArgandRgba argand_kit_flatten(ArgandRgba below, ArgandRgba above);

/* ---- drawing --------------------------------------------------------- */

typedef struct ArgandKitInk {
    ArgandPaintContext *paint;
    int ox, oy;                 /* added to every coordinate */
    int x0, y0, x1, y1;         /* clip, in the caller's coordinates (x1, y1 exclusive) */
    ArgandTimeUs now;
    double t;                   /* now in seconds */
    bool still;                 /* reduced motion */
} ArgandKitInk;

ArgandKitInk argand_kit_ink(ArgandPaintContext *paint, ArgandCellSize assigned);
/* A sub-region: coordinates become relative to (x, y) and clip to it. */
ArgandKitInk argand_kit_sub(const ArgandKitInk *ink, int x, int y, int w, int h);
int argand_kit_w(const ArgandKitInk *ink);
int argand_kit_h(const ArgandKitInk *ink);

void argand_kit_fill(const ArgandKitInk *ink, int x, int y, int w, int h, ArgandRgba color);
/* One glyph (a NUL-terminated cluster). A zero-alpha background keeps what is beneath. */
void argand_kit_glyph(const ArgandKitInk *ink, int x, int y, const char *glyph, ArgandRgba fg, ArgandRgba bg);
void argand_kit_scalar(const ArgandKitInk *ink, int x, int y, uint32_t scalar, ArgandRgba fg, ArgandRgba bg);

enum { ARGAND_KIT_LEFT, ARGAND_KIT_CENTER, ARGAND_KIT_RIGHT };
typedef struct ArgandKitType {
    ArgandRgba fg, bg;          /* bg alpha 0: transparent */
    ArgandRgba fg_to;           /* with gradient: the far-end colour */
    bool gradient;
    int spacing;                /* blank cells between clusters (tracking) */
    int max;                    /* columns available; zero: to the clip. Longer text ends in an ellipsis */
    int align;                  /* within max */
    double reveal;              /* 0..1 of the clusters shown; zero means all (use reveal_on) */
    bool reveal_on;
} ArgandKitType;
/* Returns the columns the text occupies. */
int argand_kit_type(const ArgandKitInk *ink, int x, int y, const char *text, const ArgandKitType *type);
int argand_kit_text(const ArgandKitInk *ink, int x, int y, const char *text, ArgandRgba fg);
int argand_kit_textf(const ArgandKitInk *ink, int x, int y, ArgandRgba fg, const char *format, ...);
int argand_kit_spaced(const ArgandKitInk *ink, int x, int y, const char *text, ArgandRgba fg);
int argand_kit_measure(const char *text, int spacing);

/* Frames. A sheen is a highlight travelling round the perimeter. */
typedef struct ArgandKitFrame {
    ArgandRgba line, line_to;   /* perimeter gradient from top-left to bottom-right */
    ArgandRgba sheen;           /* alpha 0: none */
    double sheen_at;            /* 0..1 round the perimeter */
    double sheen_width;         /* fraction of the perimeter; zero: 0.12 */
    bool square, heavy;
} ArgandKitFrame;
void argand_kit_frame(const ArgandKitInk *ink, int x, int y, int w, int h, const ArgandKitFrame *frame);

/* Glass: what is beneath is pulled toward tint (ink too), so content behind
 * stays visible but quiet. veil is 0 (clear) to 1 (opaque tint). */
void argand_kit_glass(const ArgandKitInk *ink, int x, int y, int w, int h, ArgandRgba tint, double veil);
/* A soft light: cells near (cx, cy) are lifted toward color. Radius in cells (x), aspect corrected. */
void argand_kit_glow(const ArgandKitInk *ink, double cx, double cy, double radius, ArgandRgba color, double strength);

/* A horizontal bar with eighth-cell resolution. value in [0,1]. */
void argand_kit_bar(const ArgandKitInk *ink, int x, int y, int w, double value, ArgandRgba fill, ArgandRgba track);

/* Erase every glyph in a region and fill it: an opaque backing. */
void argand_kit_clear(const ArgandKitInk *ink, int x, int y, int w, int h, ArgandRgba color);
/* Copy a region of a frame, cell for cell, at an opacity (the SDK's panel projection). */
void argand_kit_blit(const ArgandKitInk *ink, int x, int y, int w, int h, const ArgandFrame *source, double opacity);
/* A soft miniature of a whole frame in w by h cells: each cell has eight
 * parts, two across and four down, each the area average of the source it
 * covers, and the block character that comes closest to them (argand_cell_fit),
 * so text reads as texture the way an out-of-focus screen does. fade pulls the result toward fade_to.
 *
 * Translucent cell colors are flattened in linear light (argand_kit_flatten), as the
 * presenter does. The rest is an estimate and is done on encoded sRGB values:
 * a glyph inks a guessed share of each half cell (glyph_cover), the foreground
 * is mixed with the background by that share, the shares are averaged over the
 * source cells, and fade is a mix toward fade_to. Those constants were chosen
 * by eye on encoded values, so the miniature is not a linear-light rendering
 * of the frame; only a cell with no glyph (a fill or a panel) is exact. */
void argand_kit_thumb(const ArgandKitInk *ink, int x, int y, int w, int h, const ArgandFrame *source, ArgandRgba fade_to, double fade);

/* One line of source with enough colour to read at a glance (comments,
 * strings, numbers, keywords and calls), up to max columns. */
void argand_kit_code(const ArgandKitInk *ink, int x, int y, const char *line, size_t n, int max);

/* ---- strokes --------------------------------------------------------- */

/* A drawing on points, 4 across and 8 down in each cell, which are about square. A cell of it becomes the octant,
 * the eighth or the wedge that is the closest to what is drawn there; what is not drawn on shows what is beneath. */
typedef struct ArgandKitStrokes {
    int w, h;                   /* cells */
    ArgandRgba *points;         /* cell by cell, 32 each */
    uint8_t *drawn;             /* the cells with anything in them */
    bool glow;                  /* drawn in lit braille dots (ARGAND_GLYPHS_GLOW), where the shapes are otherwise */
} ArgandKitStrokes;
enum { ARGAND_KIT_POINTS_ACROSS = 4, ARGAND_KIT_POINTS_DOWN = 8 };
bool argand_kit_strokes_init(ArgandKitStrokes *strokes, int w, int h);
void argand_kit_strokes_free(ArgandKitStrokes *strokes);
void argand_kit_strokes_clear(ArgandKitStrokes *strokes);
/* A round-ended line of the width, all of it in points. */
void argand_kit_stroke(ArgandKitStrokes *strokes, double x0, double y0, double x1, double y1, double width, ArgandRgba color);
void argand_kit_strokes_draw(const ArgandKitStrokes *strokes, const ArgandKitInk *ink, int x, int y);

/* ---- motion ---------------------------------------------------------- */

/* A critically damped spring that remembers its own clock. */
typedef struct ArgandKitSpring { ArgandSpring spring; bool live; double response; } ArgandKitSpring;
void argand_kit_spring_set(ArgandKitSpring *spring, double value, double response_seconds, ArgandTimeUs now);
void argand_kit_spring_to(ArgandKitSpring *spring, double target, ArgandTimeUs now);
double argand_kit_spring_at(const ArgandKitSpring *spring, ArgandTimeUs now);
bool argand_kit_spring_moving(const ArgandKitSpring *spring, ArgandTimeUs now);
double argand_kit_clamp(double v, double lo, double hi);
double argand_kit_smooth(double t);
/* A cheap value-noise in [0,1], smooth in x, y and t. */
double argand_kit_noise(double x, double y, double t);
uint32_t argand_kit_hash(uint32_t x);

/* ---- hit regions ----------------------------------------------------- */

/* Immediate-mode hit testing for a component that draws many targets: it
 * registers a rectangle per target while painting and asks which one a
 * pointer event landed on. */
typedef struct ArgandKitHit { int x, y, w, h; int id, data; } ArgandKitHit;
/* Something to click that is out of sight: *scroll = to brings it into view. */
typedef struct ArgandKitUnseen { int section, to; int *scroll; } ArgandKitUnseen;
typedef struct ArgandKitHits { ArgandKitHit items[1024]; int count, section, apart; bool partly; ArgandKitUnseen unseen[1024]; int unseen_count; } ArgandKitHits;
void argand_kit_hits_clear(ArgandKitHits *hits);
/* Something to click. Tab comes to it and Enter clicks it (argand/focus.h). */
void argand_kit_hits_add(ArgandKitHits *hits, const ArgandKitInk *ink, int x, int y, int w, int h, int id, int data);
/* A place where the pointer does something and that is nothing to go to by key: a background that takes a press, a list that
 * the wheel turns, a corner to drag. It covers what was added before it. */
void argand_kit_hits_area(ArgandKitHits *hits, const ArgandKitInk *ink, int x, int y, int w, int h, int id, int data);
/* A line of key hints that was drawn at x, y, "n next   esc back": each is a control. The pointer, a finger or Tab and Enter
 * press the key it names, and the program hears that key and no click (argand_key_hints in argand/focus.h). At most 511 bytes; what is beyond
 * the ink's width is left out (argand_kit_sub).
 * A scene's label has the field "keys" for it. */
void argand_kit_key_hints(ArgandKitHits *hits, const ArgandKitInk *ink, int x, int y, const char *text);
/* What is added from here on comes before what has a higher section, whatever row it is in. 0 after a clear. */
void argand_kit_hits_section(ArgandKitHits *hits, int section);
/* One row of a list that scrolls: *scroll rows are above its top, and y is where this row falls with that. True when it is
 * within the list's height, to be drawn. Its hits come in the section base + how far down the list it is. A row that is not
 * shown is kept in mind, and Tab goes on to it past what is shown: for that, give the node argand_kit_hits_reveal with the
 * hits as its user (argand_tree_set_focus_reveal). Only for rows that have something to click. */
bool argand_kit_hits_row(ArgandKitHits *hits, int base, int *scroll, int y, int top, int height);
/* From here on each row of a list comes so many sections after the one above it, 1 after a clear: room for what belongs to one
 * of them and is to come right after it, in the sections that follow that row's own. */
void argand_kit_hits_apart(ArgandKitHits *hits, int sections);
/* The same for a row of several lines. True when some of it is shown; Tab goes to it when all of it is. */
bool argand_kit_hits_rows(ArgandKitHits *hits, int base, int *scroll, int y, int lines, int top, int height);
/* What follows in this section is still on its way to its place: it can be clicked, and Tab waits until it is there. */
void argand_kit_hits_moving(ArgandKitHits *hits);
bool argand_kit_hits_reveal(void *hits, const ArgandFocusReveal *reveal, int32_t *section);
/* What is added from here on is a dialog: Tab stays in it, and the pointer finds nothing that was added before. */
void argand_kit_hits_alone(ArgandKitHits *hits, const ArgandKitInk *ink);
/* The one added last is what the program's own keys, or what it opened with, have chosen: Tab goes on from there. */
void argand_kit_hits_chosen(const ArgandKitHits *hits, const ArgandKitInk *ink);
/* They have chosen none, as when a list is new after its filter was typed: Tab begins at its first. */
void argand_kit_hits_unchosen(const ArgandKitInk *ink);
/* The topmost (last added) region containing the point, or NULL. */
const ArgandKitHit *argand_kit_hits_at(const ArgandKitHits *hits, int x, int y);

/* Every list that is cleared from here on, and what is added to it, a line each: for a test that compares what can be clicked
 * with what Tab comes to. NULL ends it. */
void argand_kit_hits_tell(FILE *file);

/* A root component that lays every child over the whole window, in mount
 * order: a sky, then the application, then whatever floats above it. */
ArgandResult argand_kit_shell_mount(ArgandTree *tree, ArgandNodeId *out);

/* ---- the run loop ---------------------------------------------------- */

typedef struct ArgandKitApp ArgandKitApp;
typedef struct ArgandKitAppOptions {
    const char *name;           /* window and page title */
    ArgandTree *tree;
    ArgandRgba matte;
    /* Called once per frame before the tree is ticked and published. */
    void (*frame)(void *user, ArgandTimeUs now, ArgandCellSize size);
    void *user;
    ArgandCellSize size;        /* headless, web-only and first window size; zero: 132x40 */
    /* The tree knows which keys are down (argand_tree_keys_down), wherever the program runs: the terminal is asked to
     * tell when a key is let go, the window and the browsers do. A terminal that cannot tell sends presses alone. */
    bool key_release;
    /* Each finger is a pointer of its own in the window and in the browsers (<argand/fingers.h> says what they mean
     * together), and every pointer says what it is, how hard it is pressed and how far it went in parts of a cell. */
    bool fingers;
} ArgandKitAppOptions;

/* Parses the common flags, then runs until argand_kit_app_quit (argand_kit_run, in
 * kit_run.h, with the same flags):
 *   (none), --tui          the terminal on stdin/stdout
 *   --gui                  a native window (builds with GTK 4); with --tui,
 *                          the terminal and the window show one tree
 *   --serve [PORT]         also serve the same tree to browsers
 *   --web-only [PORT]      no terminal at all
 *   --size CxR             frame size for headless and web-only runs, and
 *                          the window's first size
 *   --script FILE          headless: run a script of input and dump steps
 *   --dump PATH            headless: write the last frame as cells
 *   --record DIR           headless: write every frame as DIR/frame-NNNN.cells
 *   --fps N --seconds S    headless clock (default 30 fps, 4 s)
 *   --reduced              reduced motion
 *   --tab on|off           off: Tab is the program's own key, and goes nowhere
 *   --focus-mark HOW       calm, strong, fill or none: how what has the focus is marked
 *   --finger PIXELS        how large a hint of a key is for a finger, 44 as it comes
 *   --color CHOICE         auto, truecolor, 256, 16 or none: the colors for the terminal; F8 changes them while it runs
 *   --pictures WAY         ask, characters, kitty, iterm or sixel: how the terminal is given pictures; it is asked if this is not said,
 *                          and inside tmux, tmux is asked which terminal it is in
 *   --behind WAY           skip or send: what is done with pictures while the terminal is behind, as over a slow connection. Skipped if
 *                          this is not said: what is seen is then never old. Send shows every picture, however late
 * --gui is refused in a build without GTK 4 and together with --serve or
 * --web-only. Unknown flags are left in argv (argc is updated) for the
 * application. */
int argand_kit_app_run(const ArgandKitAppOptions *options, int *argc, char **argv);

/* The command line before anything opens: --help and -h print usage, and an
 * argument that is none of the kit's options and none of the program's own is
 * refused with a sentence. own lists the program's options, each with a '='
 * after it when it takes a value ("--exhibit="), and ends with NULL. Returns
 * -1 to go on, or the status to leave with. */
int argand_kit_app_options(const char *program, const char *usage, const char *const *own, int argc, char **argv);
/* Nobody watches: what is drawn is written down or checked, and is the same on every computer. Said before the first scene
 * is opened, which is before argand_kit_app_run; argand_kit_app_options says it for --script, --dump and --record. */
void argand_kit_app_no_screen(void);
void argand_kit_app_quit(void);
/* Ask the host to open an address: a page opens it; a terminal has nowhere to. */
void argand_kit_app_open(const char *url);
/* Text to the clipboard of where the last key or press came from: the terminal's, the window's or the page's, and
 * into the program's own copy (argand_tree_copied). False where there is none. */
bool argand_kit_app_copy(const char *text, size_t bytes);
/* ---- programs in places of their own --------------------------------- *
 *
 * A host may run other programs in places this one keeps for them, as a web
 * page does: each is a terminal of its own, with cells of its own size. All
 * that anybody sees is cells; a host draws nothing else. */
enum { ARGAND_KIT_SCREEN_NUMBERS = 8 };
/* The places from now on, as numbers the program and its page agree on (the front page: apps/front/page.c). The host
 * copies them, and looks again only if they differ from the last. A terminal has no use for them. */
void argand_kit_app_screens(const float *numbers, size_t count);
/* The names that numbers refer to by index (a screen's program). Borrowed for the program's life. */
void argand_kit_app_names(const char *const *names, size_t count);
/* How far a program that hangs in such a place is, as its host knows it, by the index of its name: a host may still be fetching
 * it, or may have failed to. Waiting is one that is fetched only when somebody asks for it. Unknown is what a host that says nothing leaves, and what a terminal has. */
typedef enum ArgandKitPartState { ARGAND_KIT_PART_UNKNOWN, ARGAND_KIT_PART_LOADING, ARGAND_KIT_PART_STARTING, ARGAND_KIT_PART_READY, ARGAND_KIT_PART_RETRYING, ARGAND_KIT_PART_FAILED, ARGAND_KIT_PART_WAITING } ArgandKitPartState;
typedef struct ArgandKitPart {
    ArgandKitPartState state;
    bool came;                  /* it is here, so that what failed is its start */
    int percent;                /* of it that is here; -1: nobody knows */
} ArgandKitPart;
ArgandKitPart argand_kit_app_part(size_t index);
/* Differs after any of them has changed: what shows them is then drawn again. */
uint32_t argand_kit_app_parts_version(void);
/* Ask the host for one that waits to be asked for, or to try one again that failed. */
void argand_kit_app_part_again(size_t index);
/* When the host fetches them: somebody's choice, which the host keeps for the next visit. Unknown is a host that has nothing
 * to fetch, and there a choice does nothing. */
typedef enum ArgandKitPartsWhen {
    ARGAND_KIT_PARTS_UNKNOWN,
    ARGAND_KIT_PARTS_EARLY,     /* all of them, before anybody is at their place */
    ARGAND_KIT_PARTS_REACHED,   /* each when somebody comes to its place */
    ARGAND_KIT_PARTS_ASKED      /* each when somebody asks for it at its place */
} ArgandKitPartsWhen;
ArgandKitPartsWhen argand_kit_app_parts_when(void);
void argand_kit_app_parts_when_choose(ArgandKitPartsWhen when);
/* A program that is longer than its window, as a page is: how many windows of scrolling it has after the first. The host
 * gives it that much room, and says where somebody is in it; a program asks to be taken to a place with
 * argand_kit_app_scroll_to. In a terminal nothing scrolls for it: argand_kit_app_scrolled is the place it last asked for. */
void argand_kit_app_scroll_length(double windows);
double argand_kit_app_scrolled(void);
void argand_kit_app_scroll_to(double windows);
/* What a host has this program drawn with, whatever the program says itself: the front page has one way to draw for all
 * that hangs on it. ARGAND_GLYPHS_AS_DRAWN is as the program likes, and what a terminal says. */
ArgandGlyphStyle argand_kit_app_glyphs(void);
/* The graphics processor for shaders and models, for argand_scene_set_shader_painter: the browser's in a page, else this
 * computer's. NULL where there is none, or only one that draws with the processor, which the SDK does better itself, and without a
 * screen, where pictures are compared. */
const ArgandShaderPainter *argand_kit_app_painter(void);
/* True for a key that types a character. The tree delivers a key's text only
 * when the key was not consumed, so a component that wants the text (it is
 * editing, or it forwards input to a scene) must leave such a key unconsumed.
 * Where the scene consumed the key itself (a modal editor inserts from it) the
 * text must not follow as well, or the character is typed twice. */
static inline bool argand_kit_key_types(const ArgandEvent *event)
{
    const uint32_t chord = ARGAND_MOD_ALT | ARGAND_MOD_CONTROL | ARGAND_MOD_SUPER | ARGAND_MOD_HYPER | ARGAND_MOD_META;
    return event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE && !(event->data.key.modifiers & chord) &&
           event->data.key.key >= 0x20 && event->data.key.key != 0x7f && event->data.key.key < 0x110000;
}
/* True for a key that pastes. Left unconsumed, the host pastes. */
bool argand_kit_key_pastes(const ArgandEvent *event);
/* The host's copy, cut or select all (a menu's, or a browser's event). */
static inline bool argand_kit_event_copies(const ArgandEvent *event)
{
    return event->kind == ARGAND_EVENT_COPY || event->kind == ARGAND_EVENT_CUT || event->kind == ARGAND_EVENT_SELECT_ALL;
}
/* The host asks whether text is taken now (argand_tree_takes_text): consume it
 * while something is being typed. */
static inline bool argand_kit_event_asks(const ArgandEvent *event) { return event->kind == ARGAND_EVENT_PASTE && !event->data.text.count; }
/* Tab, which goes on to what comes after the scene when the scene did not use it. */
static inline bool argand_kit_key_tabs(const ArgandEvent *event) { return event->kind == ARGAND_EVENT_KEY && event->data.key.key == ARGAND_KEY_TAB; }
/* What a component that shows a scene leaves unconsumed when the scene did
 * not use it: all of the above. */
static inline bool argand_kit_event_left(const ArgandEvent *event)
{
    return argand_kit_key_types(event) || argand_kit_key_pastes(event) || argand_kit_event_copies(event) || argand_kit_event_asks(event) || argand_kit_key_tabs(event);
}
/* Give an event to the scene a component shows, and pass on what the scene
 * copied. True when the scene used it. For a key that copies and otherwise
 * ends the program, ask argand_kit_scene_copied first. */
bool argand_kit_scene_dispatch(ArgandScene *scene, ArgandEventContext *context, const ArgandEvent *event, const ArgandDispatchPolicy *policy);
/* A key that was pressed on one of the scene's hints ("keys": true) comes to the program as if it had been typed.
 * argand_kit_scene_dispatch does it. */
void argand_kit_scene_key(ArgandScene *scene, ArgandEventContext *context);
/* For a key that asks to copy: true when the scene had text selected, which is
 * then copied; the key is done. False for any other event. */
bool argand_kit_scene_copied(ArgandScene *scene, ArgandEventContext *context, const ArgandEvent *event);
bool argand_kit_app_reduced(void);
/* The pixels of a cell where the program is shown, zero if nobody knows: argand_kit_scene_render hands them on, so that a
 * picture in a scene keeps its shape. */
ArgandCellSize argand_kit_app_cell(void);
/* The cells a finger takes, while one is on the screen; zero for a mouse (argand_tree_set_finger_size). */
ArgandCellSize argand_kit_app_finger(void);
bool argand_kit_app_headless(void);
/* Whether what is drawn goes out in true colour now: false where the terminal shows fewer, or the person chose fewer. */
bool argand_kit_app_truecolor(void);
/* True while a check asks for every frame to be drawn whether or not anything changed: the page's argand_kit_web_every_frame,
 * or ARGAND_KIT_EVERY_FRAME=1 in a terminal program's environment. */
bool argand_kit_app_every_frame(void);
/* How long a program waits between two steps of a motion it paces itself: usual, except where the host has a processor
 * to give it and asks for a step in every picture its display shows (ARGAND_KIT_PACE=display in the program's environment, as
 * the exhibits on the front page have it). Then it is the shortest time there is. In a terminal it is a whole number of
 * the pictures that are shown, less a half so that it is over when the last of them comes, and one in each where they
 * come less often than sixty a second. */
ArgandTimeUs argand_kit_app_step(ArgandTimeUs usual);
/* A scene's frame at size: argand_scene_render, except that under argand_kit_app_every_frame the scene is painted whether or not
 * anything changed, as every render was before a scene kept its unchanged frame. The unchanged-frame checks compare
 * the two. */
struct ArgandScene;
ArgandResult argand_kit_scene_render(struct ArgandScene *scene, ArgandCellSize size, const ArgandFrame **frame);
/* How many scene renders there have been, or how many of them kept the scene's last frame instead of painting: for
 * the speed measurement. */
unsigned long argand_kit_scene_renders(bool kept);
/* Write a frame as "x y scalar fg bg lead" rows, colours flattened over matte. A cell whose letters are bold, italic,
 * underlined or struck has a seventh number, their ARGAND_LETTERS_ bits; the second half of a wide glyph has its
 * first half's. */
bool argand_kit_dump_frame(const ArgandFrame *frame, ArgandRgba matte, const char *path);
/* The folder a program keeps a person's files of one kind in, such as "studio/screens": $XDG_DATA_HOME/argand/... or
 * ~/.local/share/argand/... , or the one an earlier version kept them in, where there is that and no other. False, with
 * nothing promised of out, when there is no home or no room. The folder need not be there yet. */
bool argand_kit_data_folder(const char *inside, char *out, size_t capacity);
/* A whole file, which is malloc'd and ends in a NUL that bytes does not count; NULL when there is none, when it is not a
 * plain file, or when it has more than limit bytes (*there says whether there is one then). */
char *argand_kit_file_read(const char *path, size_t limit, size_t *bytes, bool *there);
/* Writes a file whole, for this person alone (mode 0600), and makes the folders it is in: a reader, or a program that
 * ends halfway, never has half of it. A page's files have no second name to write under and are written at once. */
bool argand_kit_file_write(const char *path, const char *text, size_t bytes);

/* ---- the keyboard ---------------------------------------------------- */

/* What Tab does, and how what has the focus is marked. A person chooses with --tab and --focus-mark, with ARGAND_TAB and
 * ARGAND_FOCUS_MARK, or in the file "keyboard" of the data folder ("tab = off", "focus-mark = strong"), in this order. Zero is
 * what everybody has: Tab goes through everything that can be clicked, and the mark is the tree's own choice.
 * --finger, ARGAND_FINGER and "finger = 44" say how large a hint of a key is for a finger on a touch screen, in pixels; 1 is as
 * large as it is drawn, and zero here is 44. */
typedef struct ArgandKitKeyboard { bool tab_off; ArgandFocusMark mark; uint32_t finger; } ArgandKitKeyboard;
ArgandKitKeyboard argand_kit_keyboard(void);
/* "tab": "on" or "off"; "focus-mark": "calm" (a thin line, in the colours of what is shown), "strong" (a thick one), "fill" or "none"; "finger": "1" to "400". It holds from the next key and the next picture
 * on. False for what is not known. A value reads back as its word. */
bool argand_kit_keyboard_take(const char *name, const char *value);
const char *argand_kit_keyboard_value(const char *name);
/* Read what the person set (own: also their file), which argand_kit_run_open does; and write their file. */
void argand_kit_keyboard_open(bool own);
bool argand_kit_keyboard_keep(void);
/* Give a tree the mark, and say whether Tab goes out of it at its ends: the run loop does it for its own tree, and a program
 * that shows a scene in a component does it for the scene's, in each frame in which the keys go to it. */
void argand_kit_keyboard_tree(ArgandTree *tree, bool leaves);

/* What a person set for this program: the environment's ARGAND_ and the name. NULL when it is not set or is empty. */
const char *argand_kit_setting(const char *name);

#ifdef __cplusplus
}
#endif
#endif
