/* The kit's window harness, on GTK 4.
 *
 * The window paints the published frame with cairo and Pango in cells of 9
 * by 19 pixels at the window's scale. Colours are flattened over the matte
 * as the terminal presenter flattens them (linear-light source-over), so a
 * cell has the same 24-bit colours in the window as in a truecolor
 * terminal, and a wide glyph's cells take its lead's background as they do
 * there. Braille, block elements, sextants and box drawing are drawn as
 * cell geometry with the rules of the web host's page, so they do not
 * depend on the fonts installed; other glyphs are Pango text centred in
 * their columns.
 *
 * With a terminal attached the terminal's size is published and the window
 * scales the frame to fit, letterboxed in the matte; without one the
 * window's size in cells is published. Input is queued by GTK's callbacks
 * and delivered at the start of the next step, so the tree is only touched
 * inside argand_kit_run_step. The window's frame clock paces the steps
 * (argand_kit_run_frame_tick), so motion advances once per displayed frame.
 *
 * ARGAND_KIT_GTK_CAPTURE=FILE.png renders the window through GTK's own renderer
 * once a second after the first frame is shown, and once more as the
 * window closes, and writes it to FILE.png (a %d in the name numbers the
 * images), for checking what the window shows where no screen capture is
 * available. */
#include "kit_harness.h"

#include <argand/blend.h>
#include <argand/text.h>

#include <gtk/gtk.h>
#include <math.h>
#include <string.h>

#include "kit_glyph_outlines.inc"

enum { CELL_W = 9, CELL_H = 19, FONT_PX = 14, QUEUE = 256, PER_STEP = 64, GLYPH = 32, LAYOUTS = 4096 };

typedef struct Cell {
    uint32_t fg, bg;
    uint32_t scalar;            /* the glyph's first scalar */
    uint8_t length, columns;
    bool lead, cluster;         /* cluster: more than one scalar */
    char glyph[GLYPH];
} Cell;

typedef struct Queued { ArgandEvent event; char text[8]; uint8_t length; } Queued;

typedef struct Gtk {
    ArgandKitHarness harness;
    ArgandKitRun *run;
    GtkWidget *window, *area;
    Cell *cells;
    uint32_t columns, rows;
    uint32_t matte;
    Queued queue[QUEUE];
    size_t head, count;
    uint32_t held;      /* buttons the tree holds for the window's pointer */
    uint32_t cancels;   /* argand_kit_run_cancels when held was last right */
    double px, py;   /* where the pointer was last seen, for the wheel */
    bool seen;
    bool closing;
    double scale, ox, oy;
    int width, height;
    guint tick;
    GHashTable *layouts;        /* glyph text -> PangoLayout at layout_px */
    double layout_px;
    const char *capture;
    guint capture_timer, captured;
    bool capture_due;
    unsigned painted;
} Gtk;

static uint32_t rgb(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }

/* What the terminal presenter does: source-over in linear light, RGBA8. */
static ArgandRgba flatten(ArgandRgba below, ArgandRgba above)
{
    ArgandRgba color = below;
    (void)argand_rgba_composite(below, above, NULL, &color);
    return color;
}

static void source(cairo_t *cr, uint32_t c)
{
    cairo_set_source_rgb(cr, (c >> 16 & 255) / 255.0, (c >> 8 & 255) / 255.0, (c & 255) / 255.0);
}

/* ---- cell geometry (gallery/web/glyphs.mjs) -------------------------- */

static void rect(cairo_t *cr, double x0, double y0, double x1, double y1)
{
    const double a = round(x0), b = round(y0);
    const double w = fmax(1, round(x1) - a), h = fmax(1, round(y1) - b);
    cairo_rectangle(cr, a, b, w, h);
    cairo_fill(cr);
}

/* Arms of U+2500..U+257F as up, right, down, left: 1 light, 2 heavy, 3 double. */
static const char *const box_2500[] = {"0101", "0202", "1010", "2020"};
static const char *const box_250c[] = {
    "0110", "0210", "0120", "0220", "0011", "0012", "0021", "0022", "1100", "1200", "2100", "2200",
    "1001", "1002", "2001", "2002", "1110", "1210", "2110", "1120", "2120", "2210", "1220", "2220",
    "1011", "1012", "2011", "1021", "2021", "2012", "1022", "2022", "0111", "0112", "0211", "0212",
    "0121", "0122", "0221", "0222", "1101", "1102", "1201", "1202", "2101", "2102", "2201", "2202",
    "1111", "1112", "1211", "1212", "2111", "1121", "2121", "2112", "2211", "1122", "1221", "2212",
    "1222", "2122", "2221", "2222"};
static const char *const box_2550[] = {
    "0303", "3030", "0310", "0130", "0330", "0013", "0031", "0033", "1300", "3100", "3300", "1003",
    "3001", "3003", "1310", "3130", "3330", "1013", "3031", "3033", "0313", "0131", "0333", "1303",
    "3101", "3303", "1313", "3131", "3333"};
static const char *const box_2574[] = {"0001", "1000", "0100", "0010", "0002", "2000", "0200", "0020", "0201", "1020", "0102", "2010"};

static const char *box_arms(uint32_t cp)
{
    if (cp >= 0x2500 && cp < 0x2504) return box_2500[cp - 0x2500];
    if (cp >= 0x250c && cp < 0x250c + G_N_ELEMENTS(box_250c)) return box_250c[cp - 0x250c];
    if (cp >= 0x2550 && cp < 0x2550 + G_N_ELEMENTS(box_2550)) return box_2550[cp - 0x2550];
    if (cp >= 0x2574 && cp < 0x2574 + G_N_ELEMENTS(box_2574)) return box_2574[cp - 0x2574];
    return NULL;
}

static double max2(double a, double b) { return a > b ? a : b; }

static void box_lines(cairo_t *cr, const char *arms, double x, double y, double w, double h)
{
    const double t1 = max2(1, round(w / 9)), t2 = max2(t1 + 1, round(t1 * 2));
    const double cx = x + floor(w / 2), cy = y + floor(h / 2);
    const int up = arms[0] - '0', right = arms[1] - '0', down = arms[2] - '0', left = arms[3] - '0';
#define WIDTH(k) ((k) == 2 ? t2 : t1)
    const double off = t1;
    const int vertical = (int)max2(up == 3 ? 0 : up, down == 3 ? 0 : down);
    const int horizontal = (int)max2(left == 3 ? 0 : left, right == 3 ? 0 : right);
    const bool double_v = up == 3 || down == 3, double_h = left == 3 || right == 3;
    const double reach_h = vertical ? ceil(WIDTH(vertical) / 2) : 0, reach_v = horizontal ? ceil(WIDTH(horizontal) / 2) : 0;
    const double ext_h = double_v ? off + ceil(t1 / 2) : reach_h, ext_v = double_h ? off + ceil(t1 / 2) : reach_v;
    if (right && right != 3) { const double t = WIDTH(right); rect(cr, cx - ext_h, cy - t / 2, x + w, cy - t / 2 + t); }
    if (left && left != 3) { const double t = WIDTH(left); rect(cr, x, cy - t / 2, cx + ext_h, cy - t / 2 + t); }
    if (down && down != 3) { const double t = WIDTH(down); rect(cr, cx - t / 2, cy - ext_v, cx - t / 2 + t, y + h); }
    if (up && up != 3) { const double t = WIDTH(up); rect(cr, cx - t / 2, y, cx - t / 2 + t, cy + ext_v); }
#undef WIDTH
    const double h1 = t1 / 2;
    for (int s = -1; s <= 1; s += 2) {
        if (right == 3) {
            const int side = s < 0 ? up : down;
            rect(cr, side ? cx + off - h1 : cx - off - h1, cy + s * off - h1, x + w, cy + s * off - h1 + t1);
        }
        if (left == 3) {
            const int side = s < 0 ? up : down;
            rect(cr, x, cy + s * off - h1, (side ? cx - off - h1 : cx + off - h1) + t1, cy + s * off - h1 + t1);
        }
        if (down == 3) {
            const int side = s < 0 ? left : right;
            rect(cr, cx + s * off - h1, side ? cy + off - h1 : cy - off - h1, cx + s * off - h1 + t1, y + h);
        }
        if (up == 3) {
            const int side = s < 0 ? left : right;
            rect(cr, cx + s * off - h1, y, cx + s * off - h1 + t1, (side ? cy - off - h1 : cy + off - h1) + t1);
        }
    }
}

/* Dashed lines: horizontal, weight, dashes. */
static bool dash_of(uint32_t cp, int *horizontal, int *weight, int *n)
{
    static const struct { uint32_t cp; int horizontal, weight, n; } dashes[] = {
        {0x2504, 1, 1, 3}, {0x2505, 1, 2, 3}, {0x2506, 0, 1, 3}, {0x2507, 0, 2, 3}, {0x2508, 1, 1, 4}, {0x2509, 1, 2, 4},
        {0x250a, 0, 1, 4}, {0x250b, 0, 2, 4}, {0x254c, 1, 1, 2}, {0x254d, 1, 2, 2}, {0x254e, 0, 1, 2}, {0x254f, 0, 2, 2}};
    for (size_t i = 0; i < G_N_ELEMENTS(dashes); ++i)
        if (dashes[i].cp == cp) {
            *horizontal = dashes[i].horizontal;
            *weight = dashes[i].weight;
            *n = dashes[i].n;
            return true;
        }
    return false;
}

static void dash_lines(cairo_t *cr, int horizontal, int weight, int n, double x, double y, double w, double h)
{
    const double t = max2(1, round(w / 9)) * weight;
    const double cx = x + floor(w / 2), cy = y + floor(h / 2);
    const double length = horizontal ? w : h, step = length / n, on = step * 0.6;
    for (int i = 0; i < n; ++i) {
        const double a = i * step + (step - on) / 2;
        if (horizontal) rect(cr, x + a, cy - t / 2, x + a + on, cy - t / 2 + t);
        else rect(cr, cx - t / 2, y + a, cx - t / 2 + t, y + a + on);
    }
}

static void arc_corner(cairo_t *cr, uint32_t cp, double x, double y, double w, double h)
{
    const double t = max2(1, round(w / 9));
    const double odd = fmod(t, 2) != 0 ? 0.5 : 0;
    const double cx = x + floor(w / 2) + odd, cy = y + floor(h / 2) + odd;
    const double r = (w < h ? w : h) / 2;
    const double to_x = cp == 0x256d || cp == 0x2570 ? x + w : x, to_y = cp == 0x256d || cp == 0x256e ? y + h : y;
    const double sx = to_x > cx ? 1 : -1, sy = to_y > cy ? 1 : -1;
    cairo_save(cr);
    cairo_set_line_width(cr, t);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_BUTT);
    cairo_move_to(cr, cx, to_y);
    cairo_line_to(cr, cx, cy + sy * r);
    /* The quarter circle tangent to both arms, as canvas arcTo draws it. */
    cairo_curve_to(cr, cx, cy + sy * r * 0.447715, cx + sx * r * 0.447715, cy, cx + sx * r, cy);
    cairo_line_to(cr, to_x, cy);
    cairo_stroke(cr);
    cairo_restore(cr);
}

static void diagonal(cairo_t *cr, uint32_t cp, double x, double y, double w, double h)
{
    cairo_save(cr);
    cairo_set_line_width(cr, max2(1, round(w / 9)));
    if (cp != 0x2572) { cairo_move_to(cr, x + w, y); cairo_line_to(cr, x, y + h); }
    if (cp != 0x2571) { cairo_move_to(cr, x, y); cairo_line_to(cr, x + w, y + h); }
    cairo_stroke(cr);
    cairo_restore(cr);
}

/* Braille: the eight dots on a 2 x 4 lattice of equal squares. */
static void braille(cairo_t *cr, unsigned bits, double x, double y, double w, double h)
{
    static const int dots[8][2] = {{0, 0}, {0, 1}, {0, 2}, {1, 0}, {1, 1}, {1, 2}, {0, 3}, {1, 3}};
    const double sw = w / 2, sh = h / 4;
    const double d = max2(1, round((sw < sh ? sw : sh) * 0.62));
    for (int k = 0; k < 8; ++k) {
        if (!(bits & (1u << k))) continue;
        const double px = round(x + dots[k][0] * sw + (sw - d) / 2), py = round(y + dots[k][1] * sh + (sh - d) / 2);
        cairo_rectangle(cr, px, py, d, d);
        cairo_fill(cr);
    }
}

static void blocks(cairo_t *cr, uint32_t cp, uint32_t fg, uint32_t bg, double x, double y, double w, double h)
{
#define X(f) (x + w * (f))
#define Y(f) (y + h * (f))
    if (cp == 0x2580) rect(cr, x, y, x + w, Y(0.5));
    else if (cp >= 0x2581 && cp <= 0x2588) rect(cr, x, Y(1 - (cp - 0x2580) / 8.0), x + w, y + h);
    else if (cp >= 0x2589 && cp <= 0x258f) rect(cr, x, y, X((0x2590 - cp) / 8.0), y + h);
    else if (cp == 0x2590) rect(cr, X(0.5), y, x + w, y + h);
    else if (cp >= 0x2591 && cp <= 0x2593) {
        /* Shades: the foreground at a quarter, a half and three quarters. */
        const double a = (cp - 0x2590) / 4.0;
        cairo_set_source_rgb(cr, ((fg >> 16 & 255) * a + (bg >> 16 & 255) * (1 - a)) / 255.0,
                             ((fg >> 8 & 255) * a + (bg >> 8 & 255) * (1 - a)) / 255.0, ((fg & 255) * a + (bg & 255) * (1 - a)) / 255.0);
        rect(cr, x, y, x + w, y + h);
        source(cr, fg);
    } else if (cp == 0x2594) rect(cr, x, y, x + w, Y(1.0 / 8));
    else if (cp == 0x2595) rect(cr, X(7.0 / 8), y, x + w, y + h);
    else {
        /* Quadrants U+2596..U+259F: upper left 1, upper right 2, lower left 4, lower right 8. */
        static const unsigned quadrants[] = {4, 8, 1, 1 | 4 | 8, 1 | 8, 1 | 2 | 4, 1 | 2 | 8, 2, 2 | 4, 2 | 4 | 8};
        const unsigned q = quadrants[cp - 0x2596];
        if (q & 1) rect(cr, x, y, X(0.5), Y(0.5));
        if (q & 2) rect(cr, X(0.5), y, x + w, Y(0.5));
        if (q & 4) rect(cr, x, Y(0.5), X(0.5), y + h);
        if (q & 8) rect(cr, X(0.5), Y(0.5), x + w, y + h);
    }
#undef X
#undef Y
}

/* Sextants U+1FB00..U+1FB3B: 2 x 3 cells, the code points skipping the
 * patterns that already exist (empty, left half, right half, full). */
static void sextant(cairo_t *cr, uint32_t cp, double x, double y, double w, double h)
{
    unsigned bits = cp - 0x1fb00 + 1;
    if (bits >= 21) ++bits;
    if (bits >= 42) ++bits;
    for (unsigned k = 0; k < 6; ++k)
        if (bits & (1u << k))
            rect(cr, x + (k % 2) * w / 2, y + (k / 2) * h / 3, x + (k % 2 + 1) * w / 2, y + (k / 2 + 1) * h / 3);
}

/* The parts of an octant: bit k is part k + 1 of 2 x 4, two to a row from the upper left; 0 for any other scalar. */
static unsigned octant_of(uint32_t cp)
{
    if (cp >= 0x1cd00 && cp <= 0x1cde5) return octant_parts[cp - 0x1cd00];
    for (size_t i = 0; i < sizeof octants_elsewhere / sizeof *octants_elsewhere; ++i)
        if (octants_elsewhere[i].scalar == cp) return octants_elsewhere[i].parts;
    return 0;
}

static void octant(cairo_t *cr, unsigned parts, double x, double y, double w, double h)
{
    for (unsigned k = 0; k < 8; ++k)
        if (parts & (1u << k))
            rect(cr, x + (k % 2) * w / 2, y + (k / 2) * h / 4, x + (k % 2 + 1) * w / 2, y + (k / 2 + 1) * h / 4);
}

/* Wedges U+1FB3C..U+1FB6F: a straight cut across the cell. The corners lie on whole pixels, where the parts of a
 * sextant end, so that a slope goes on from cell to cell. */
static void wedge(cairo_t *cr, uint32_t cp, double x, double y, double w, double h)
{
    const size_t n = cp - 0x1fb3c;
    for (unsigned i = 0; i < wedge_outlines[n].points; ++i)
        cairo_line_to(cr, round(x + w * wedge_outlines[n].at[i][0] / 6), round(y + h * wedge_outlines[n].at[i][1] / 6));
    cairo_close_path(cr);
    cairo_fill(cr);
}

/* Corner triangles U+25E2..U+25E5: half of the cell, cut from corner to corner. */
static void corner(cairo_t *cr, uint32_t cp, double x, double y, double w, double h)
{
    const double at[4][2] = {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}};
    const unsigned without = cp == 0x25e2 ? 0 : cp == 0x25e3 ? 1 : cp == 0x25e4 ? 2 : 3;     /* The corner it does not reach. */
    cairo_new_path(cr);
    for (unsigned i = 0; i < 4; ++i)
        if (i != without) cairo_line_to(cr, at[i][0], at[i][1]);
    cairo_close_path(cr);
    cairo_fill(cr);
}

/* Paint cp as geometry in the current source; false for a scalar that is text. */
static bool geometric(cairo_t *cr, const Cell *cell, double x, double y, double w, double h)
{
    const uint32_t cp = cell->scalar;
    int horizontal, weight, n;
    unsigned parts;
    const char *arms;
    if (cell->cluster) return false;
    if (cp >= 0x2800 && cp <= 0x28ff) braille(cr, cp - 0x2800, x, y, w, h);
    else if (cp >= 0x2580 && cp <= 0x259f) blocks(cr, cp, cell->fg, cell->bg, x, y, w, h);
    else if ((arms = box_arms(cp)) != NULL) box_lines(cr, arms, x, y, w, h);
    else if (dash_of(cp, &horizontal, &weight, &n)) dash_lines(cr, horizontal, weight, n, x, y, w, h);
    else if (cp >= 0x256d && cp <= 0x2570) arc_corner(cr, cp, x, y, w, h);
    else if (cp >= 0x2571 && cp <= 0x2573) diagonal(cr, cp, x, y, w, h);
    else if (cp >= 0x1fb00 && cp <= 0x1fb3b) sextant(cr, cp, x, y, w, h);
    else if (cp >= 0x1fb3c && cp <= 0x1fb6f) wedge(cr, cp, x, y, w, h);
    else if (cp >= 0x25e2 && cp <= 0x25e5) corner(cr, cp, x, y, w, h);
    else if ((parts = octant_of(cp)) != 0) octant(cr, parts, x, y, w, h);
    else return false;
    return true;
}

/* ---- painting -------------------------------------------------------- */

/* A layout per distinct glyph at the current pixel size, so a frame that
 * repeats its glyphs is shaped once. */
static PangoLayout *layout_for(Gtk *g, cairo_t *cr, const Cell *cell, double px)
{
    if (!g->layouts || g->layout_px != px || g_hash_table_size(g->layouts) >= LAYOUTS) {
        if (g->layouts) g_hash_table_destroy(g->layouts);
        g->layouts = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_object_unref);
        g->layout_px = px;
    }
    char key[GLYPH + 1];
    memcpy(key, cell->glyph, cell->length);
    key[cell->length] = 0;
    PangoLayout *layout = g_hash_table_lookup(g->layouts, key);
    if (layout) return layout;
    layout = pango_cairo_create_layout(cr);
    PangoFontDescription *font = pango_font_description_from_string("Monospace");
    pango_font_description_set_absolute_size(font, px * PANGO_SCALE);
    pango_layout_set_font_description(layout, font);
    pango_font_description_free(font);
    pango_layout_set_text(layout, cell->glyph, cell->length);
    g_hash_table_insert(g->layouts, g_strdup(key), layout);
    return layout;
}

/* The left (top) device pixel of column (row) i. */
static double edge(double origin, double step, uint32_t i) { return round(origin + step * i); }

static void paint(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer data)
{
    (void)area;
    Gtk *g = data;
    g->width = width;
    g->height = height;
    source(cr, g->matte);
    cairo_paint(cr);
    if (!g->cells || !g->columns || !g->rows) return;
    const double sx = (double)width / (g->columns * CELL_W), sy = (double)height / (g->rows * CELL_H);
    g->scale = sx < sy ? sx : sy;
    g->ox = (width - g->scale * g->columns * CELL_W) / 2;
    g->oy = (height - g->scale * g->rows * CELL_H) / 2;
    const double cw = g->scale * CELL_W, ch = g->scale * CELL_H;
    cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
    for (uint32_t y = 0; y < g->rows; ++y) {
        const double top = edge(g->oy, ch, y), bottom = edge(g->oy, ch, y + 1);
        for (uint32_t x = 0; x < g->columns;) {
            const uint32_t bg = g->cells[y * g->columns + x].bg;
            uint32_t end = x + 1;
            while (end < g->columns && g->cells[y * g->columns + end].bg == bg) ++end;
            if (bg != g->matte) {
                source(cr, bg);
                cairo_rectangle(cr, edge(g->ox, cw, x), top, edge(g->ox, cw, end) - edge(g->ox, cw, x), bottom - top);
                cairo_fill(cr);
            }
            x = end;
        }
    }
    for (uint32_t y = 0; y < g->rows; ++y)
        for (uint32_t x = 0; x < g->columns; ++x) {
            const Cell *cell = &g->cells[y * g->columns + x];
            if (!cell->length || !cell->lead || (cell->length == 1 && cell->glyph[0] == ' ')) continue;
            const uint32_t columns = cell->columns ? cell->columns : 1;
            const double left = edge(g->ox, cw, x), right = edge(g->ox, cw, x + columns);
            const double top = edge(g->oy, ch, y), bottom = edge(g->oy, ch, y + 1);
            source(cr, cell->fg);
            cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
            if (geometric(cr, cell, left, top, right - left, bottom - top)) continue;
            cairo_set_antialias(cr, CAIRO_ANTIALIAS_DEFAULT);
            PangoLayout *layout = layout_for(g, cr, cell, round(FONT_PX * g->scale * 4) / 4);
            PangoRectangle ink, logical;
            pango_layout_get_pixel_extents(layout, &ink, &logical);
            cairo_save(cr);
            cairo_rectangle(cr, left, top, right - left, bottom - top);
            cairo_clip(cr);
            cairo_move_to(cr, left + (right - left - logical.width) / 2, top + (bottom - top - logical.height) / 2);
            pango_cairo_show_layout(cr, layout);
            cairo_restore(cr);
        }
    ++g->painted;
}

/* ---- input ----------------------------------------------------------- */

static void enqueue(Gtk *g, const ArgandEvent *event, const char *text, size_t length)
{
    /* Pointer motion collapses to the latest. */
    if (event->kind == ARGAND_EVENT_POINTER_MOVE && g->count) {
        Queued *last = &g->queue[(g->head + g->count - 1) % QUEUE];
        if (last->event.kind == ARGAND_EVENT_POINTER_MOVE) { last->event = *event; return; }
    }
    if (g->count == QUEUE) return;   /* a flood: drop the newest */
    Queued *q = &g->queue[(g->head + g->count) % QUEUE];
    q->event = *event;
    q->length = (uint8_t)(length < sizeof q->text ? length : 0);
    if (q->length) memcpy(q->text, text, q->length);
    ++g->count;
}

static uint32_t modifiers(GdkModifierType mods)
{
    return (mods & GDK_CONTROL_MASK ? ARGAND_MOD_CONTROL : 0u) | (mods & GDK_SHIFT_MASK ? ARGAND_MOD_SHIFT : 0u) |
           (mods & GDK_ALT_MASK ? ARGAND_MOD_ALT : 0u) | (mods & (GDK_SUPER_MASK | GDK_META_MASK) ? ARGAND_MOD_SUPER : 0u);
}

static gboolean key_pressed(GtkEventControllerKey *controller, guint sym, guint code, GdkModifierType mods, gpointer data)
{
    (void)controller; (void)code;
    Gtk *g = data;
    uint32_t key = 0;
    switch (sym) {
    case GDK_KEY_Escape: key = ARGAND_KEY_ESCAPE; break;
    case GDK_KEY_BackSpace: key = ARGAND_KEY_BACKSPACE; break;
    case GDK_KEY_Insert: case GDK_KEY_KP_Insert: key = ARGAND_KEY_INSERT; break;
    case GDK_KEY_Delete: case GDK_KEY_KP_Delete: key = ARGAND_KEY_DELETE; break;
    case GDK_KEY_Home: case GDK_KEY_KP_Home: key = ARGAND_KEY_HOME; break;
    case GDK_KEY_End: case GDK_KEY_KP_End: key = ARGAND_KEY_END; break;
    case GDK_KEY_Up: case GDK_KEY_KP_Up: key = ARGAND_KEY_UP; break;
    case GDK_KEY_Down: case GDK_KEY_KP_Down: key = ARGAND_KEY_DOWN; break;
    case GDK_KEY_Left: case GDK_KEY_KP_Left: key = ARGAND_KEY_LEFT; break;
    case GDK_KEY_Right: case GDK_KEY_KP_Right: key = ARGAND_KEY_RIGHT; break;
    case GDK_KEY_Page_Up: case GDK_KEY_KP_Page_Up: key = ARGAND_KEY_PAGE_UP; break;
    case GDK_KEY_Page_Down: case GDK_KEY_KP_Page_Down: key = ARGAND_KEY_PAGE_DOWN; break;
    case GDK_KEY_Tab: case GDK_KEY_ISO_Left_Tab: key = ARGAND_KEY_TAB; break;
    case GDK_KEY_Return: case GDK_KEY_KP_Enter: key = ARGAND_KEY_ENTER; break;
    default:
        if (sym >= GDK_KEY_F1 && sym <= GDK_KEY_F12) key = ARGAND_KEY_F1 + (uint32_t)(sym - GDK_KEY_F1);
        else key = gdk_keyval_to_unicode(sym);
        if (!key) return FALSE;
    }
    ArgandEvent event = {.kind = ARGAND_EVENT_KEY, .at = argand_kit_run_clock(g->run)};
    event.data.key = (ArgandKeyInput){key, modifiers(mods), ARGAND_KEY_PRESS};
    char text[8] = {0};
    size_t length = 0;
    if (key >= 0x20 && key < 0x110000 && key != 0x7f && !(mods & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK | GDK_META_MASK)))
        length = (size_t)g_unichar_to_utf8(key, text);
    enqueue(g, &event, text, length);
    return TRUE;
}

/* The cell under a window point, clamped to the frame. */
static bool cell_at(const Gtk *g, double x, double y, ArgandCellPoint *out)
{
    if (g->scale <= 0 || !g->columns || !g->rows || !isfinite(x) || !isfinite(y)) return false;
    double cx = floor((x - g->ox) / (g->scale * CELL_W)), cy = floor((y - g->oy) / (g->scale * CELL_H));
    cx = cx < 0 ? 0 : cx > g->columns - 1 ? g->columns - 1 : cx;
    cy = cy < 0 ? 0 : cy > g->rows - 1 ? g->rows - 1 : cy;
    *out = (ArgandCellPoint){(int32_t)cx, (int32_t)cy};
    return true;
}

static uint32_t button_of(guint button)
{
    return button == GDK_BUTTON_PRIMARY ? ARGAND_BUTTON_PRIMARY : button == GDK_BUTTON_SECONDARY ? ARGAND_BUTTON_SECONDARY : ARGAND_BUTTON_MIDDLE;
}

static void pointer(Gtk *g, ArgandEventKind kind, double x, double y, uint32_t button, GdkModifierType mods)
{
    ArgandCellPoint at;
    if (!cell_at(g, x, y, &at)) return;
    g->px = x;
    g->py = y;
    g->seen = true;
    ArgandEvent event = {.kind = kind, .at = argand_kit_run_clock(g->run)};
    /* pressed is filled in when the event is delivered. */
    event.data.pointer = (ArgandPointerInput){.id = ARGAND_KIT_POINTER_GUI, .position = at, .button = button,
                                              .has_position = true, .modifiers = modifiers(mods)};
    enqueue(g, &event, NULL, 0);
}

static void pressed(GtkGestureClick *gesture, int n, double x, double y, gpointer data)
{
    (void)n;
    pointer(data, ARGAND_EVENT_POINTER_DOWN, x, y, button_of(gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(gesture))),
            gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(gesture)));
}

static void released(GtkGestureClick *gesture, int n, double x, double y, gpointer data)
{
    (void)n;
    pointer(data, ARGAND_EVENT_POINTER_UP, x, y, button_of(gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(gesture))),
            gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(gesture)));
}

static void motion(GtkEventControllerMotion *controller, double x, double y, gpointer data)
{
    pointer(data, ARGAND_EVENT_POINTER_MOVE, x, y, 0, gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(controller)));
}

static void entered(GtkEventControllerMotion *controller, double x, double y, gpointer data)
{
    (void)controller;
    Gtk *g = data;
    g->px = x;
    g->py = y;
    g->seen = true;
}

/* One notch is one step, as a terminal reports a wheel. A scroll event
 * carries no position on every backend (X11 gives NaN), so the wheel is at
 * the cell the pointer was last seen over; before any, there is none and
 * the wheel is not delivered. */
static gboolean scrolled(GtkEventControllerScroll *controller, double dx, double dy, gpointer data)
{
    Gtk *g = data;
    ArgandCellPoint at;
    if (!g->seen || !cell_at(g, g->px, g->py, &at)) return TRUE;
    ArgandEvent wheel = {.kind = ARGAND_EVENT_WHEEL, .at = argand_kit_run_clock(g->run)};
    wheel.data.wheel = (ArgandWheelInput){at, (int32_t)dx, (int32_t)dy,
                                          modifiers(gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(controller)))};
    if (wheel.data.wheel.dx || wheel.data.wheel.dy) enqueue(g, &wheel, NULL, 0);
    return TRUE;
}

static gboolean close_request(GtkWindow *window, gpointer data)
{
    (void)window;
    ((Gtk *)data)->closing = true;
    return TRUE;   /* the run closes it at the end of the step */
}

/* The most GLib events a step takes for a run without a GLib loop. */
enum { PENDING_PER_STEP = 256 };

/* The buttons held are counted as the tree receives them, not as GTK
 * reports them: when the terminal closes (it is lent, detached or fails)
 * the tree cancels every press, the window's too, and the release of a
 * cancelled press is not delivered. */
static ArgandResult input(ArgandKitHarness *harness, ArgandKitRun *run, ArgandTimeUs now)
{
    (void)now;
    Gtk *g = (Gtk *)harness;
    /* A run its application steps from a loop of its own (argand_kit_run_step, not
     * argand_kit_run_glib_source) has no GLib loop to deliver the window's events,
     * tick its frame clock and paint it: each step takes what is pending,
     * up to a bound, so a flood of events cannot hold the step. */
    if (!argand_kit_run_glib_driven(run))
        for (int n = 0; n < PENDING_PER_STEP && g_main_context_pending(NULL); ++n) g_main_context_iteration(NULL, FALSE);
    if (g->cancels != argand_kit_run_cancels(run)) {
        g->cancels = argand_kit_run_cancels(run);
        g->held = 0;
    }
    for (int n = 0; n < PER_STEP && g->count; ++n) {
        Queued q = g->queue[g->head];
        g->head = (g->head + 1) % QUEUE;
        --g->count;
        const ArgandEventKind kind = q.event.kind;
        if (kind == ARGAND_EVENT_POINTER_DOWN || kind == ARGAND_EVENT_POINTER_MOVE || kind == ARGAND_EVENT_POINTER_UP) {
            const uint32_t button = q.event.data.pointer.button;
            if (kind == ARGAND_EVENT_POINTER_DOWN) {
                if (g->held & button) continue;
                g->held |= button;
            } else if (kind == ARGAND_EVENT_POINTER_UP) {
                if (!(g->held & button)) continue;
                g->held &= ~button;
            }
            q.event.data.pointer.pressed = g->held;
        }
        const ArgandResult status = argand_kit_run_deliver(run, (ArgandKitOrigin){ARGAND_KIT_HARNESS_GUI, 0}, &q.event, (ArgandByteView){q.text, q.length});
        if (status != ARGAND_RESULT_OK) return status;
    }
    return ARGAND_RESULT_OK;
}

static bool capture_now(Gtk *g);

static gboolean frame_tick(GtkWidget *widget, GdkFrameClock *clock, gpointer data)
{
    (void)widget; (void)clock;
    Gtk *g = data;
    argand_kit_run_frame_tick(g->run);
    if (g->capture_due && capture_now(g)) g->capture_due = false;
    return G_SOURCE_CONTINUE;
}

/* ---- output ---------------------------------------------------------- */

/* Render the drawing area through the window's renderer and write it.
 * False when nothing was written: the window has not shown a frame yet, or
 * GTK has no render node for it at this moment (it is between a queued
 * redraw and its paint); the next frame tries again. */
static bool capture_now(Gtk *g)
{
    if (!g->capture || !g->width || !g->height || !g->painted) return false;
    GtkNative *native = gtk_widget_get_native(g->area);
    GskRenderer *renderer = native ? gtk_native_get_renderer(native) : NULL;
    if (!renderer) return false;
    GdkPaintable *paintable = gtk_widget_paintable_new(g->area);
    GtkSnapshot *snapshot = gtk_snapshot_new();
    gdk_paintable_snapshot(paintable, GDK_SNAPSHOT(snapshot), g->width, g->height);
    GskRenderNode *node = gtk_snapshot_free_to_node(snapshot);
    g_object_unref(paintable);
    if (!node) return false;
    GdkTexture *texture = gsk_renderer_render_texture(renderer, node, NULL);
    gsk_render_node_unref(node);
    if (!texture) return false;
    char path[1024];
    if (strstr(g->capture, "%d")) {
        GString *name = g_string_new(g->capture);
        char number[16];
        g_snprintf(number, sizeof number, "%03u", g->captured);
        g_string_replace(name, "%d", number, 1);
        g_strlcpy(path, name->str, sizeof path);
        g_string_free(name, TRUE);
    } else g_strlcpy(path, g->capture, sizeof path);
    const bool saved = gdk_texture_save_to_png(texture, path);
    g_object_unref(texture);
    if (saved) ++g->captured;
    return saved;
}

/* Once a second: a capture is due, written now or at the next frame. */
static gboolean capture(gpointer data)
{
    Gtk *g = data;
    g->capture_due = !capture_now(g);
    return G_SOURCE_CONTINUE;
}

static size_t scalar_bytes(unsigned char lead) { return lead < 0x80 ? 1 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4; }

static ArgandResult present(ArgandKitHarness *harness, const ArgandFrame *frame, ArgandRgba matte, ArgandTimeUs now)
{
    (void)now;
    Gtk *g = (Gtk *)harness;
    if (!frame) return ARGAND_RESULT_OK;
    const ArgandCellSize size = argand_frame_size(frame);
    if (!size.columns || !size.rows) return ARGAND_RESULT_OK;
    matte.alpha = 255;
    g->matte = rgb(matte);
    bool changed = size.columns != g->columns || size.rows != g->rows;
    if (changed) {
        Cell *grown = g_try_new0(Cell, (gsize)size.columns * size.rows);
        if (!grown) return ARGAND_RESULT_ALLOCATION_FAILED;
        g_free(g->cells);
        g->cells = grown;
        g->columns = size.columns;
        g->rows = size.rows;
    }
    for (uint32_t y = 0; y < size.rows; ++y)
        for (uint32_t x = 0; x < size.columns; ++x) {
            Cell next = {0};
            ArgandCellView view;
            next.bg = next.fg = g->matte;
            if (argand_frame_cell(frame, (ArgandCellPoint){(int32_t)x, (int32_t)y}, &view) == ARGAND_RESULT_OK) {
                next.lead = view.lead.x == (int32_t)x && view.lead.y == (int32_t)y;
                next.columns = view.glyph_columns;
                if (!next.lead && view.lead.y == (int32_t)y && view.lead.x >= 0 && view.lead.x < (int32_t)x) {
                    /* A wide glyph's other cell: the terminal paints it with the lead's colours. */
                    const Cell *lead = &g->cells[y * size.columns + (uint32_t)view.lead.x];
                    next.bg = lead->bg;
                    next.fg = lead->fg;
                } else {
                    const ArgandRgba bg = flatten(matte, view.style.background);
                    next.bg = rgb(bg);
                    next.fg = rgb(flatten(bg, view.style.foreground));
                }
                if (view.glyph.count && view.style.foreground.alpha) {
                    const unsigned char first = *(const unsigned char *)view.glyph.data;
                    const size_t n = view.glyph.count < GLYPH ? view.glyph.count : scalar_bytes(first);
                    memcpy(next.glyph, view.glyph.data, n);
                    next.length = (uint8_t)n;
                    size_t offset = 0;
                    (void)argand_utf8_decode(view.glyph, &offset, &next.scalar);
                    next.cluster = view.glyph.count > scalar_bytes(first);
                }
            }
            Cell *cell = &g->cells[y * size.columns + x];
            if (memcmp(cell, &next, sizeof next)) { *cell = next; changed = true; }
        }
    if (changed) gtk_widget_queue_draw(g->area);
    return ARGAND_RESULT_OK;
}

static bool viewport(const ArgandKitHarness *harness, ArgandCellSize *out)
{
    const Gtk *g = (const Gtk *)harness;
    const int w = gtk_widget_get_width(g->area), h = gtk_widget_get_height(g->area);
    if (w <= 0 || h <= 0) return false;
    *out = (ArgandCellSize){(uint32_t)(w / CELL_W > 8 ? w / CELL_W : 8), (uint32_t)(h / CELL_H > 4 ? h / CELL_H : 4)};
    return true;
}

static ArgandResult copy(ArgandKitHarness *harness, ArgandByteView text)
{
    Gtk *g = (Gtk *)harness;
    char *owned = g_strndup(text.data, text.count);
    gdk_clipboard_set_text(gtk_widget_get_clipboard(g->window), owned);
    g_free(owned);
    return ARGAND_RESULT_OK;
}

static ArgandResult open_url(ArgandKitHarness *harness, const char *url)
{
    Gtk *g = (Gtk *)harness;
#if GTK_CHECK_VERSION(4, 10, 0)
    GtkUriLauncher *launcher = gtk_uri_launcher_new(url);
    gtk_uri_launcher_launch(launcher, GTK_WINDOW(g->window), NULL, NULL, NULL);
    g_object_unref(launcher);
#else
    /* GTK before 4.10 has no launcher object: this is its call for the same thing. */
    gtk_show_uri(GTK_WINDOW(g->window), url, GDK_CURRENT_TIME);
#endif
    return ARGAND_RESULT_OK;
}

static bool closing(const ArgandKitHarness *harness) { return ((const Gtk *)harness)->closing; }

static void close_window(ArgandKitHarness *harness)
{
    Gtk *g = (Gtk *)harness;
    /* A press in progress ends with the window. */
    if (g->held && g->cancels == argand_kit_run_cancels(g->run)) {
        ArgandEvent cancel = {.kind = ARGAND_EVENT_POINTER_CANCEL, .at = argand_kit_run_clock(g->run)};
        cancel.data.pointer_cancel = (ArgandPointerCancel){ARGAND_KIT_POINTER_GUI, ARGAND_CANCEL_HOST};
        (void)argand_kit_run_deliver(g->run, (ArgandKitOrigin){ARGAND_KIT_HARNESS_GUI, 0}, &cancel, (ArgandByteView){0});
    }
    /* The last frame the window showed. */
    for (int attempt = 0; attempt < 10 && g->capture && !capture_now(g); ++attempt) g_main_context_iteration(NULL, FALSE);
    if (g->capture_timer) g_source_remove(g->capture_timer);
    if (g->tick) gtk_widget_remove_tick_callback(g->area, g->tick);
    gtk_window_destroy(GTK_WINDOW(g->window));
    while (g_main_context_pending(NULL)) g_main_context_iteration(NULL, FALSE);
    if (g->layouts) g_hash_table_destroy(g->layouts);
    g_free(g->cells);
    g_free(g);
}

static const ArgandKitHarnessOps ops = {ARGAND_KIT_HARNESS_GUI, input, present, viewport, copy, open_url, closing, close_window};

ArgandResult argand_kit_gtk_open(ArgandKitRun *run, const char *title, ArgandCellSize size, ArgandKitHarness **out)
{
    *out = NULL;
    if (!gtk_init_check()) return ARGAND_RESULT_TRANSPORT_FAILED;
    Gtk *g = g_new0(Gtk, 1);
    g->harness.ops = &ops;
    g->run = run;
    g->capture = g_getenv("ARGAND_KIT_GTK_CAPTURE");
    g->window = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(g->window), title);
    const int w = (int)(size.columns ? size.columns : 132) * CELL_W, h = (int)(size.rows ? size.rows : 40) * CELL_H;
    gtk_window_set_default_size(GTK_WINDOW(g->window), w < 1400 ? w : 1400, h < 900 ? h : 900);
    g->area = gtk_drawing_area_new();
    gtk_widget_set_focusable(g->area, TRUE);
    gtk_window_set_child(GTK_WINDOW(g->window), g->area);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(g->area), paint, g, NULL);
    GtkEventController *keyboard = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(keyboard, GTK_PHASE_CAPTURE);
    g_signal_connect(keyboard, "key-pressed", G_CALLBACK(key_pressed), g);
    gtk_widget_add_controller(g->window, keyboard);
    GtkGesture *click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), 0);
    g_signal_connect(click, "pressed", G_CALLBACK(pressed), g);
    g_signal_connect(click, "released", G_CALLBACK(released), g);
    gtk_widget_add_controller(g->area, GTK_EVENT_CONTROLLER(click));
    GtkEventController *moving = gtk_event_controller_motion_new();
    g_signal_connect(moving, "motion", G_CALLBACK(motion), g);
    g_signal_connect(moving, "enter", G_CALLBACK(entered), g);
    gtk_widget_add_controller(g->area, moving);
    GtkEventController *scroll = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES | GTK_EVENT_CONTROLLER_SCROLL_DISCRETE);
    g_signal_connect(scroll, "scroll", G_CALLBACK(scrolled), g);
    gtk_widget_add_controller(g->area, scroll);
    g_signal_connect(g->window, "close-request", G_CALLBACK(close_request), g);
    g->tick = gtk_widget_add_tick_callback(g->area, frame_tick, g, NULL);
    gtk_window_present(GTK_WINDOW(g->window));
    if (g->capture) g->capture_timer = g_timeout_add(1000, capture, g);
    *out = &g->harness;
    return ARGAND_RESULT_OK;
}
