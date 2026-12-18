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
#include <argand/page_palette.h>
#include <argand/paint.h>
#include <argand/paint_mix.h>
#include <argand/shade.h>
#include <argand/shader.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- colour ---------------------------------------------------------- */

#define AK_RGB(hex) ((ArgandRgba){(uint8_t)((hex) >> 16), (uint8_t)((hex) >> 8), (uint8_t)(hex), 255})

/* A colour story: the handful of colours a whole application is drawn in,
 * one for each of the SDK's page palettes (<argand/page_palette.h>). */
typedef struct AkStory {
    const char *name, *subtitle;
    ArgandRgba ink;     /* the night itself */
    ArgandRgba deep;    /* a panel resting on it */
    ArgandRgba raised;  /* a panel lifted off it */
    ArgandRgba line;    /* hairlines */
    ArgandRgba faint, dim, text, bright;  /* four weights of type */
    ArgandRgba a, b, c, d, e;             /* the signature stops, in order */
    ArgandRgba good, warn, bad;
} AkStory;

enum { AK_STORY_VELVET, AK_STORY_TIDAL, AK_STORY_COPPER, AK_STORY_PEARL, AK_STORY_EMBER, AK_STORY_MOSS, AK_STORY_DUSK,
       AK_STORY_FROST, AK_STORY_DESERT, AK_STORY_COUNT };
const AkStory *ak_story(int index);
/* The story in force, cross-faded in OKLab while it changes. This is what a program draws its own words with, so the two
 * quiet weights of type are raised where the palette has them too dark to read: on a raised panel faint stands at
 * AK_FAINT_CONTRAST to 1 and dim at AK_DIM_CONTRAST to 1, or more. ak_story has the palette as it is, for a document.
 * Of sixteen colours that are not the SDK's (ak_story_show) the text and the grounds are moved too where it cannot be
 * read on them. */
const AkStory *ak_now(void);
#define AK_FAINT_CONTRAST 4.5
#define AK_DIM_CONTRAST 6.0
/* The contrast of two opaque colours as WCAG 2 counts it, 1 to 21. */
double ak_contrast(ArgandRgba a, ArgandRgba b);
void ak_story_set(int index, ArgandTimeUs now);
/* Any sixteen colours as the story, such as one of argand_page_palette_make or a person's own. Its names are copied. */
void ak_story_show(const ArgandPagePalette *palette, ArgandTimeUs now);
/* The story in force, as the sixteen roles of a page: for a component of the SDK that takes one. */
ArgandPagePalette ak_story_page(void);
void ak_story_tick(ArgandTimeUs now);
/* Whether it is on its way from one to the next, so that what is drawn in it has to be drawn again. */
bool ak_story_fading(void);
/* Which story is in force, AK_STORY_VELVET and so on; after ak_story_show a number past those, another one for every
 * palette shown. */
int ak_story_index(void);

ArgandRgba ak_alpha(ArgandRgba color, double alpha);
/* Perceptual mix (OKLab), t in [0,1]; alpha interpolates linearly. */
ArgandRgba ak_mix(ArgandRgba from, ArgandRgba to, double t);
ArgandRgba ak_oklch(double lightness, double chroma, double hue_degrees);
/* The hues a story's accents lie among, in whole degrees of OKLCH: from which, -320 to 150, and how far, 60 to 280. */
void ak_hues(const AkStory *story, double *first, double *range);
/* Lighten or darken in OKLab by a lightness delta. */
ArgandRgba ak_shift(ArgandRgba color, double lightness_delta);
/* The story's five stops as a continuous ramp, t wraps. */
ArgandRgba ak_ramp(const AkStory *story, double t);
/* Source-over in encoded sRGB. Nothing in the kit uses it now: every helper that
 * pre-flattens a translucent color (ak_thumb included) uses ak_flatten, so a
 * translucent color shows what the presenter would show. Kept for applications
 * that blend on purpose in encoded space. */
ArgandRgba ak_over(ArgandRgba below, ArgandRgba above);
/* Source-over in linear light, as the terminal presenter flattens a cell
 * (docs/CONTRACTS.md, presentation). What a frame dump and the web page
 * show for a translucent color must be this, not ak_over. */
ArgandRgba ak_flatten(ArgandRgba below, ArgandRgba above);

/* ---- drawing --------------------------------------------------------- */

typedef struct AkInk {
    ArgandPaintContext *paint;
    int ox, oy;                 /* added to every coordinate */
    int x0, y0, x1, y1;         /* clip, in the caller's coordinates (x1, y1 exclusive) */
    ArgandTimeUs now;
    double t;                   /* now in seconds */
    bool still;                 /* reduced motion */
} AkInk;

AkInk ak_ink(ArgandPaintContext *paint, ArgandCellSize assigned);
/* A sub-region: coordinates become relative to (x, y) and clip to it. */
AkInk ak_sub(const AkInk *ink, int x, int y, int w, int h);
int ak_w(const AkInk *ink);
int ak_h(const AkInk *ink);

void ak_fill(const AkInk *ink, int x, int y, int w, int h, ArgandRgba color);
/* One glyph (a NUL-terminated cluster). A zero-alpha background keeps what is beneath. */
void ak_glyph(const AkInk *ink, int x, int y, const char *glyph, ArgandRgba fg, ArgandRgba bg);
void ak_scalar(const AkInk *ink, int x, int y, uint32_t scalar, ArgandRgba fg, ArgandRgba bg);

enum { AK_LEFT, AK_CENTER, AK_RIGHT };
typedef struct AkType {
    ArgandRgba fg, bg;          /* bg alpha 0: transparent */
    ArgandRgba fg_to;           /* with gradient: the far-end colour */
    bool gradient;
    int spacing;                /* blank cells between clusters (tracking) */
    int max;                    /* columns available; zero: to the clip. Longer text ends in an ellipsis */
    int align;                  /* within max */
    double reveal;              /* 0..1 of the clusters shown; zero means all (use reveal_on) */
    bool reveal_on;
} AkType;
/* Returns the columns the text occupies. */
int ak_type(const AkInk *ink, int x, int y, const char *text, const AkType *type);
int ak_text(const AkInk *ink, int x, int y, const char *text, ArgandRgba fg);
int ak_textf(const AkInk *ink, int x, int y, ArgandRgba fg, const char *format, ...);
int ak_spaced(const AkInk *ink, int x, int y, const char *text, ArgandRgba fg);
int ak_measure(const char *text, int spacing);

/* Frames. A sheen is a highlight travelling round the perimeter. */
typedef struct AkFrame {
    ArgandRgba line, line_to;   /* perimeter gradient from top-left to bottom-right */
    ArgandRgba sheen;           /* alpha 0: none */
    double sheen_at;            /* 0..1 round the perimeter */
    double sheen_width;         /* fraction of the perimeter; zero: 0.12 */
    bool square, heavy;
} AkFrame;
void ak_frame(const AkInk *ink, int x, int y, int w, int h, const AkFrame *frame);

/* Glass: what is beneath is pulled toward tint (ink too), so content behind
 * stays visible but quiet. veil is 0 (clear) to 1 (opaque tint). */
void ak_glass(const AkInk *ink, int x, int y, int w, int h, ArgandRgba tint, double veil);
/* A soft light: cells near (cx, cy) are lifted toward color. Radius in cells (x), aspect corrected. */
void ak_glow(const AkInk *ink, double cx, double cy, double radius, ArgandRgba color, double strength);

/* A horizontal bar with eighth-cell resolution. value in [0,1]. */
void ak_bar(const AkInk *ink, int x, int y, int w, double value, ArgandRgba fill, ArgandRgba track);

/* Erase every glyph in a region and fill it: an opaque backing. */
void ak_clear(const AkInk *ink, int x, int y, int w, int h, ArgandRgba color);
/* Copy a region of a frame, cell for cell, at an opacity (the SDK's panel projection). */
void ak_blit(const AkInk *ink, int x, int y, int w, int h, const ArgandFrame *source, double opacity);
/* A soft miniature of a whole frame in w by h cells: each cell has eight
 * parts, two across and four down, each the area average of the source it
 * covers, and the block character that comes closest to them (argand_cell_fit),
 * so text reads as texture the way an out-of-focus screen does. fade pulls the result toward fade_to.
 *
 * Translucent cell colors are flattened in linear light (ak_flatten), as the
 * presenter does. The rest is an estimate and is done on encoded sRGB values:
 * a glyph inks a guessed share of each half cell (glyph_cover), the foreground
 * is mixed with the background by that share, the shares are averaged over the
 * source cells, and fade is a mix toward fade_to. Those constants were chosen
 * by eye on encoded values, so the miniature is not a linear-light rendering
 * of the frame; only a cell with no glyph (a fill or a panel) is exact. */
void ak_thumb(const AkInk *ink, int x, int y, int w, int h, const ArgandFrame *source, ArgandRgba fade_to, double fade);

/* One line of source with enough colour to read at a glance (comments,
 * strings, numbers, keywords and calls), up to max columns. */
void ak_code(const AkInk *ink, int x, int y, const char *line, size_t n, int max);

/* ---- strokes --------------------------------------------------------- */

/* A drawing on points, 4 across and 8 down in each cell, which are about square. A cell of it becomes the octant,
 * the eighth or the wedge that is the closest to what is drawn there; what is not drawn on shows what is beneath. */
typedef struct AkStrokes {
    int w, h;                   /* cells */
    ArgandRgba *points;         /* cell by cell, 32 each */
    uint8_t *drawn;             /* the cells with anything in them */
    bool glow;                  /* drawn in lit braille dots (ARGAND_GLYPHS_GLOW), where the shapes are otherwise */
} AkStrokes;
enum { AK_POINTS_ACROSS = 4, AK_POINTS_DOWN = 8 };
bool ak_strokes_init(AkStrokes *strokes, int w, int h);
void ak_strokes_free(AkStrokes *strokes);
void ak_strokes_clear(AkStrokes *strokes);
/* A round-ended line of the width, all of it in points. */
void ak_stroke(AkStrokes *strokes, double x0, double y0, double x1, double y1, double width, ArgandRgba color);
void ak_strokes_draw(const AkStrokes *strokes, const AkInk *ink, int x, int y);

/* ---- motion ---------------------------------------------------------- */

/* A critically damped spring that remembers its own clock. */
typedef struct AkSpring { ArgandSpring spring; bool live; double response; } AkSpring;
void ak_spring_set(AkSpring *spring, double value, double response_seconds, ArgandTimeUs now);
void ak_spring_to(AkSpring *spring, double target, ArgandTimeUs now);
double ak_spring_at(const AkSpring *spring, ArgandTimeUs now);
bool ak_spring_moving(const AkSpring *spring, ArgandTimeUs now);
double ak_clamp(double v, double lo, double hi);
double ak_smooth(double t);
/* A cheap value-noise in [0,1], smooth in x, y and t. */
double ak_noise(double x, double y, double t);
uint32_t ak_hash(uint32_t x);

/* ---- hit regions ----------------------------------------------------- */

/* Immediate-mode hit testing for a component that draws many targets: it
 * registers a rectangle per target while painting and asks which one a
 * pointer event landed on. */
typedef struct AkHit { int x, y, w, h; int id, data; } AkHit;
typedef struct AkHits { AkHit items[1024]; int count; } AkHits;
void ak_hits_clear(AkHits *hits);
void ak_hits_add(AkHits *hits, const AkInk *ink, int x, int y, int w, int h, int id, int data);
/* The topmost (last added) region containing the point, or NULL. */
const AkHit *ak_hits_at(const AkHits *hits, int x, int y);

/* A root component that lays every child over the whole window, in mount
 * order: a sky, then the application, then whatever floats above it. */
ArgandResult ak_shell_mount(ArgandTree *tree, ArgandNodeId *out);

/* ---- the run loop ---------------------------------------------------- */

typedef struct AkApp AkApp;
typedef struct AkAppOptions {
    const char *name;           /* window and page title */
    ArgandTree *tree;
    ArgandRgba matte;
    /* Called once per frame before the tree is ticked and published. */
    void (*frame)(void *user, ArgandTimeUs now, ArgandCellSize size);
    void *user;
    ArgandCellSize size;        /* headless, web-only and first window size; zero: 132x40 */
} AkAppOptions;

/* Parses the common flags, then runs until ak_app_quit (ak_run, in
 * ak_run.h, with the same flags):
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
 *   --color MODE           mono, indexed or truecolor for the terminal
 * --gui is refused in a build without GTK 4 and together with --serve or
 * --web-only. Unknown flags are left in argv (argc is updated) for the
 * application. */
int ak_app_run(const AkAppOptions *options, int *argc, char **argv);

/* The command line before anything opens: --help and -h print usage, and an
 * argument that is none of the kit's options and none of the program's own is
 * refused with a sentence. own lists the program's options, each with a '='
 * after it when it takes a value ("--exhibit="), and ends with NULL. Returns
 * -1 to go on, or the status to leave with. */
int ak_app_options(const char *program, const char *usage, const char *const *own, int argc, char **argv);
void ak_app_quit(void);
/* Ask the host to open an address: a page opens it; a terminal has nowhere to. */
void ak_app_open(const char *url);
/* Text to the clipboard of where the last key or press came from: the terminal's, the window's or the page's. False
 * where there is none. */
bool ak_app_copy(const char *text, size_t bytes);
/* ---- programs in places of their own --------------------------------- *
 *
 * A host may run other programs in places this one keeps for them, as a web
 * page does: each is a terminal of its own, with cells of its own size. All
 * that anybody sees is cells; a host draws nothing else. */
enum { AK_SCREEN_NUMBERS = 8 };
/* The places from now on, as numbers the program and its page agree on (the front page: apps/front/page.c). The host
 * copies them, and looks again only if they differ from the last. A terminal has no use for them. */
void ak_app_screens(const float *numbers, size_t count);
/* The names that numbers refer to by index (a screen's program). Borrowed for the program's life. */
void ak_app_names(const char *const *names, size_t count);
/* A program that is longer than its window, as a page is: how many windows of scrolling it has after the first. The host
 * gives it that much room, and says where somebody is in it; a program asks to be taken to a place with
 * ak_app_scroll_to. In a terminal nothing scrolls for it: ak_app_scrolled is the place it last asked for. */
void ak_app_scroll_length(double windows);
double ak_app_scrolled(void);
void ak_app_scroll_to(double windows);
/* What a host has this program drawn with, whatever the program says itself: the front page has one way to draw for all
 * that hangs on it. ARGAND_GLYPHS_AS_DRAWN is as the program likes, and what a terminal says. */
ArgandGlyphStyle ak_app_glyphs(void);
/* The graphics processor for shaders and models, for argand_scene_set_shader_painter: the browser's in a page, else this
 * computer's. NULL where there is none, or only one that draws with the processor, which the SDK does better itself, and without a
 * screen, where pictures are compared. */
const ArgandShaderPainter *ak_app_painter(void);
/* True for a key that types a character. The tree delivers a key's text only
 * when the key was not consumed, so a component that wants the text (it is
 * editing, or it forwards input to a scene) must leave such a key unconsumed.
 * Where the scene consumed the key itself (a modal editor inserts from it) the
 * text must not follow as well, or the character is typed twice. */
static inline bool ak_key_types(const ArgandEvent *event)
{
    const uint32_t chord = ARGAND_MOD_ALT | ARGAND_MOD_CONTROL | ARGAND_MOD_SUPER | ARGAND_MOD_HYPER | ARGAND_MOD_META;
    return event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE && !(event->data.key.modifiers & chord) &&
           event->data.key.key >= 0x20 && event->data.key.key != 0x7f && event->data.key.key < 0x110000;
}
bool ak_app_reduced(void);
bool ak_app_headless(void);
/* Whether what is drawn goes out in true colour: false where the terminal says it shows fewer, or --color says so. */
bool ak_app_truecolor(void);
/* True while a check asks for every frame to be drawn whether or not anything changed: the page's aw_every_frame,
 * or AK_EVERY_FRAME=1 in a terminal program's environment. */
bool ak_app_every_frame(void);
/* How long a program waits between two steps of a motion it paces itself: usual, except where the host has a processor
 * to give it and asks for a step in every picture its display shows (AK_PACE=display in the program's environment, as
 * the exhibits on the front page have it). Then it is the shortest time there is. In a terminal it is a whole number of
 * the pictures that are shown, less a half so that it is over when the last of them comes, and one in each where they
 * come less often than sixty a second. */
ArgandTimeUs ak_app_step(ArgandTimeUs usual);
/* A scene's frame at size: argand_scene_render, except that under ak_app_every_frame the scene is painted whether or not
 * anything changed, as every render was before a scene kept its unchanged frame. The unchanged-frame checks compare
 * the two. */
struct ArgandScene;
ArgandResult ak_scene_render(struct ArgandScene *scene, ArgandCellSize size, const ArgandFrame **frame);
/* How many scene renders there have been, or how many of them kept the scene's last frame instead of painting: for
 * the speed measurement. */
unsigned long ak_scene_renders(bool kept);
/* Write a frame as "x y scalar fg bg lead" rows, colours flattened over matte. */
bool ak_dump_frame(const ArgandFrame *frame, ArgandRgba matte, const char *path);
/* The folder a program keeps a person's files of one kind in, such as "studio/screens": $XDG_DATA_HOME/argand/... or
 * ~/.local/share/argand/... , or the one an earlier version kept them in, where there is that and no other. False, with
 * nothing promised of out, when there is no home or no room. The folder need not be there yet. */
bool ak_data_folder(const char *inside, char *out, size_t capacity);
/* A whole file, which is malloc'd and ends in a NUL that bytes does not count; NULL when there is none, when it is not a
 * plain file, or when it has more than limit bytes (*there says whether there is one then). */
char *ak_file_read(const char *path, size_t limit, size_t *bytes, bool *there);
/* Writes a file whole, for this person alone (mode 0600), and makes the folders it is in: a reader, or a program that
 * ends halfway, never has half of it. A page's files have no second name to write under and are written at once. */
bool ak_file_write(const char *path, const char *text, size_t bytes);
/* What a person set for this program: the environment's ARGAND_ and the name. NULL when it is not set or is empty. */
const char *ak_setting(const char *name);

#ifdef __cplusplus
}
#endif
#endif
