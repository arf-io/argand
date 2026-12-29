/* Drawing a frame in a GTK 4 window with cairo and Pango.
 *
 * A cell is cell_width by cell_height logical pixels at the scale. Colours
 * were flattened over the matte when the frame was copied (gtk_host.c), as
 * the terminal presenter flattens them, so a cell has the same 24-bit
 * colours here as in a truecolor terminal. Braille, block elements,
 * sextants, octants, wedges and box drawing are drawn as cell geometry, with the rules of
 * the web host's page, so they do not depend on the fonts installed; other
 * glyphs are Pango text centred in their columns. */
#include "gtk_host_internal.h"

#include <limits.h>
#include <math.h>
#include <string.h>

#include "glyph_outlines.inc"

enum { DEFAULT_LAYOUTS = 4096 };

/* Rectangles are most of what a frame is, and a window's worth of them
 * through cairo costs several times what writing their pixels does. When
 * the target is an image of whole device pixels the rectangles are written
 * to it directly; the pen is the colour and target they use. GTK draws on
 * one thread, and one host draws at a time. */
static struct {
    uint32_t color;
    unsigned char *data;
    int stride, width, height, scale, top;    /* top: the logical row of the target's first pixel row */
    bool direct;
} pen;

static void source(cairo_t *cr, uint32_t c)
{
    (void)cr;
    pen.color = c;
}

/* The pen's colour as cairo's source, for what is drawn through cairo and not written directly. */
static void sync_cairo_source(cairo_t *cr)
{
    cairo_set_source_rgb(cr, (pen.color >> 16 & 255) / 255.0, (pen.color >> 8 & 255) / 255.0, (pen.color & 255) / 255.0);
}

/* Fill the pixels [x, x + w) by [y, y + h) of the target (in logical pixels) with the pen's colour. */
static void fill(cairo_t *cr, double x, double y, double w, double h)
{
    if (!pen.direct) {
        sync_cairo_source(cr);
        cairo_rectangle(cr, x, y, w, h);
        cairo_fill(cr);
        return;
    }
    int x0 = (int)x * pen.scale, y0 = ((int)y - pen.top) * pen.scale, x1 = (int)(x + w) * pen.scale,
        y1 = ((int)(y + h) - pen.top) * pen.scale;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > pen.width) x1 = pen.width;
    if (y1 > pen.height) y1 = pen.height;
    for (int row = y0; row < y1; ++row) {
        uint32_t *at = (uint32_t *)(pen.data + (size_t)row * pen.stride) + x0;
        for (int column = x0; column < x1; ++column) *at++ = pen.color | 0xFF000000u;
    }
}

/* ---- cell geometry (the rules of the web host's page, gallery/web/glyphs.mjs) -------------------------- */

static void rect(cairo_t *cr, double x0, double y0, double x1, double y1)
{
    const double a = round(x0), b = round(y0);
    const double w = fmax(1, round(x1) - a), h = fmax(1, round(y1) - b);
    fill(cr, a, b, w, h);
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
    sync_cairo_source(cr);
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
    sync_cairo_source(cr);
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
        fill(cr, px, py, d, d);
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
        source(cr, ((uint32_t)((fg >> 16 & 255) * a + (bg >> 16 & 255) * (1 - a) + 0.5) << 16) |
                   ((uint32_t)((fg >> 8 & 255) * a + (bg >> 8 & 255) * (1 - a) + 0.5) << 8) |
                   (uint32_t)((fg & 255) * a + (bg & 255) * (1 - a) + 0.5));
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
    sync_cairo_source(cr);
    cairo_new_path(cr);     /* Text leaves its point behind, and the outline would begin there. */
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
    sync_cairo_source(cr);
    cairo_new_path(cr);
    for (unsigned i = 0; i < 4; ++i)
        if (i != without) cairo_line_to(cr, at[i][0], at[i][1]);
    cairo_close_path(cr);
    cairo_fill(cr);
}

/* Paint cp as geometry in the current source; false for a scalar that is text. */
static bool geometric(cairo_t *cr, const GtkCell *cell, double x, double y, double w, double h)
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

/* A cache key: how bold and slanted it is, then the glyph's bytes, with the allocator that made it so the table can free it. */
typedef struct LayoutKey {
    ArgandAllocator allocator;
    size_t bytes;
    char text[];
} LayoutKey;

static guint key_hash(gconstpointer key) { return g_str_hash(((const LayoutKey *)key)->text); }
static gboolean key_equal(gconstpointer a, gconstpointer b) { return !strcmp(((const LayoutKey *)a)->text, ((const LayoutKey *)b)->text); }
static void key_free(gpointer key)
{
    LayoutKey *k = key;
    const ArgandAllocator allocator = k->allocator;
    argand_release(&allocator, k, k->bytes, 16);
}

static LayoutKey *key_make(ArgandGtkHost *g, uint8_t letters, const char *glyph, size_t length)
{
    const size_t bytes = sizeof(LayoutKey) + length + 2;
    LayoutKey *key = argand_allocate(&g->allocator, bytes, 16);
    if (!key) return NULL;
    key->allocator = g->allocator;
    key->bytes = bytes;
    key->text[0] = (char)('0' + (letters & (ARGAND_LETTERS_BOLD | ARGAND_LETTERS_ITALIC)));
    memcpy(key->text + 1, glyph, length);
    key->text[length + 1] = 0;
    return key;
}

/* A layout per distinct glyph and weight at the current pixel size and device scale, so a frame that repeats its glyphs is
 * shaped once. The cache starts again when it is full, or when the size or the scale changes (a window moved to
 * another monitor). NULL when memory for a key ran out. */
static PangoLayout *layout_for(ArgandGtkHost *g, cairo_t *cr, const GtkCell *cell, double px)
{
    double device = 1, unused = 1;
    cairo_surface_get_device_scale(cairo_get_target(cr), &device, &unused);
    const int units = (int)round(px * PANGO_SCALE);
    if (!g->layouts || g->layout_units != units || g->layout_device_scale != device ||
        g_hash_table_size(g->layouts) >= (g->options.layout_cache ? g->options.layout_cache : DEFAULT_LAYOUTS)) {
        if (g->layouts) g_hash_table_destroy(g->layouts);
        g->layouts = g_hash_table_new_full(key_hash, key_equal, key_free, g_object_unref);
        g->layout_units = units;
        g->layout_device_scale = device;
    }
    const char *glyph = g->glyphs + cell->glyph_offset;
    LayoutKey *key = key_make(g, cell->letters, glyph, cell->glyph_length);
    if (!key) return NULL;
    PangoLayout *layout = g_hash_table_lookup(g->layouts, key);
    if (layout) {
        key_free(key);
        return layout;
    }
    layout = pango_cairo_create_layout(cr);
    PangoFontDescription *font = pango_font_description_from_string(g->font_family);
    pango_font_description_set_absolute_size(font, units);
    if (cell->letters & ARGAND_LETTERS_BOLD) pango_font_description_set_weight(font, PANGO_WEIGHT_BOLD);
    if (cell->letters & ARGAND_LETTERS_ITALIC) pango_font_description_set_style(font, PANGO_STYLE_ITALIC);
    pango_layout_set_font_description(layout, font);
    pango_font_description_free(font);
    pango_layout_set_text(layout, glyph, (int)cell->glyph_length);
    g_hash_table_insert(g->layouts, key, layout);
    return layout;
}

/* The left (top) device pixel of column (row) i. */
static double edge(double origin, double step, uint32_t i) { return round(origin + step * i); }

/* The geometry of the frame in a window of this size: the cell size and where the grid starts. */
static void geometry(ArgandGtkHost *g, int width, int height)
{
    const double base_w = g->options.cell_width ? g->options.cell_width : ARGAND_GTK_DEFAULT_CELL_W;
    const double base_h = g->options.cell_height ? g->options.cell_height : ARGAND_GTK_DEFAULT_CELL_H;
    const double wanted = g->options.scale > 0 ? g->options.scale : 1;
    /* DRIVE draws at the scale asked for (the window is sized in whole
     * cells); MIRROR fits the frame it is given inside the window. */
    double scale = wanted;
    if (g->options.mode == ARGAND_HOST_MODE_MIRROR && g->columns && g->rows) {
        const double sx = width / (g->columns * base_w), sy = height / (g->rows * base_h);
        scale = sx < sy ? sx : sy;
    }
    g->scale = scale;
    g->cell_w = scale * base_w;
    g->cell_h = scale * base_h;
    g->origin_x = (width - g->cell_w * g->columns) / 2;
    g->origin_y = (height - g->cell_h * g->rows) / 2;
    if (g->options.mode == ARGAND_HOST_MODE_DRIVE) g->origin_x = g->origin_y = 0;
}

/* The rows of pixels a band of the picture covers: one band for each row of cells, the first
 * reaching up to the window's top and the last down to its bottom, so the bands tile the window. */
static void band_span(const ArgandGtkHost *g, int height, uint32_t row, int *top, int *bottom)
{
    *top = row == 0 ? 0 : (int)edge(g->origin_y, g->cell_h, row);
    *bottom = row + 1 >= g->rows ? height : (int)edge(g->origin_y, g->cell_h, row + 1);
    if (*bottom < *top) *bottom = *top;
}

/* The lines of underlined and struck letters, through all of the glyph's cells (gallery/web/glyphs.mjs has the same). */
static void lines(cairo_t *cr, const GtkCell *cell, double x, double y, double w, double h)
{
    const double thick = max2(1, round(h / 16));
    if (!(cell->letters & (ARGAND_LETTERS_UNDERLINE | ARGAND_LETTERS_STRIKE))) return;
    source(cr, cell->fg);
    if (cell->letters & ARGAND_LETTERS_UNDERLINE) fill(cr, x, y + round(h * 0.86), w, thick);
    if (cell->letters & ARGAND_LETTERS_STRIKE) fill(cr, x, y + round(h * 0.52), w, thick);
}

/* One band: the matte, then the row's backgrounds, then its glyphs. */
static void render_band(ArgandGtkHost *g, cairo_t *cr, int width, int top, int bottom, int64_t row)
{
    source(cr, g->matte);
    fill(cr, 0, top, width, bottom - top);
    if (row < 0 || !g->cells || !g->columns || !g->rows) return;
    const double font_px = g->options.font_size > 0 ? g->options.font_size : ARGAND_GTK_DEFAULT_FONT_PX;
    const double scale = g->scale;
    const double cw = g->cell_w, ch = g->cell_h;
    const uint32_t y = (uint32_t)row;
    cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
    {
        const double ctop = edge(g->origin_y, ch, y), cbottom = edge(g->origin_y, ch, y + 1);
        for (uint32_t x = 0; x < g->columns;) {
            const uint32_t bg = g->cells[y * g->columns + x].bg;
            uint32_t end = x + 1;
            while (end < g->columns && g->cells[y * g->columns + end].bg == bg) ++end;
            if (bg != g->matte) {
                source(cr, bg);
                fill(cr, edge(g->origin_x, cw, x), ctop, edge(g->origin_x, cw, end) - edge(g->origin_x, cw, x), cbottom - ctop);
            }
            x = end;
        }
    }
    for (uint32_t x = 0; x < g->columns; ++x) {
        const GtkCell *cell = &g->cells[y * g->columns + x];
        if (!cell->glyph_length || !cell->lead) continue;
        const bool space = cell->glyph_length == 1 && g->glyphs[cell->glyph_offset] == ' ';
        const uint32_t columns = cell->columns ? cell->columns : 1;
        const double left = edge(g->origin_x, cw, x), right = edge(g->origin_x, cw, x + columns);
        const double ctop = edge(g->origin_y, ch, y), cbottom = edge(g->origin_y, ch, y + 1);
        source(cr, cell->fg);
        cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
        lines(cr, cell, left, ctop, right - left, cbottom - ctop);
        if (space || geometric(cr, cell, left, ctop, right - left, cbottom - ctop)) continue;
        cairo_set_antialias(cr, CAIRO_ANTIALIAS_DEFAULT);
        PangoLayout *layout = layout_for(g, cr, cell, font_px * scale);
        if (!layout) {
            argand_gtk_host_paint_failed(g);
            continue;
        }
        PangoRectangle ink, logical;
        pango_layout_get_pixel_extents(layout, &ink, &logical);
        sync_cairo_source(cr);
        cairo_save(cr);
        cairo_rectangle(cr, left, ctop, right - left, cbottom - ctop);
        cairo_clip(cr);
        cairo_move_to(cr, left + (right - left - logical.width) / 2, ctop + (cbottom - ctop - logical.height) / 2);
        pango_cairo_show_layout(cr, layout);
        cairo_restore(cr);
    }
}

/* ---- the widget ------------------------------------------------------ */

/* The picture is a texture for each row of cells. A present marks the rows
 * whose cells changed; only those are drawn again, and GTK is handed the
 * same texture for every other row, so it composites and uploads only what
 * changed. */
static void free_bands(ArgandGtkHost *g)
{
    if (g->bands) {
        for (uint32_t i = 0; i < g->band_count; ++i) g_clear_object(&g->bands[i]);
        argand_gtk_host_free(g, g->bands, g->band_count * sizeof *g->bands);
    }
    g->bands = NULL;
    g->band_count = 0;
}

/* The pixels of one band: the host's allocator's memory, with the allocator in front of it so the texture
 * that holds them can free them whenever GTK lets go, even after the host. */
enum { PIXELS_HEADER = 32 };

static void pixels_free(gpointer block)
{
    char *base = block;
    ArgandAllocator allocator;
    size_t bytes;
    memcpy(&allocator, base, sizeof allocator);
    memcpy(&bytes, base + sizeof allocator, sizeof bytes);
    argand_release(&allocator, base, bytes, 16);
}

static GdkTexture *draw_band(ArgandGtkHost *g, int width, int top, int bottom, int scale, int64_t row)
{
    const int64_t pw64 = (int64_t)width * scale, ph64 = (int64_t)(bottom - top) * scale;
    if (pw64 <= 0 || ph64 <= 0) return NULL;
    if (pw64 > INT_MAX / 4 || ph64 > INT_MAX / 4 || (uint64_t)pw64 * (uint64_t)ph64 > (SIZE_MAX - PIXELS_HEADER) / 4) {
        argand_gtk_host_paint_failed(g);
        return NULL;
    }
    const int pw = (int)pw64, ph = (int)ph64;
    const size_t size = (size_t)pw * (size_t)ph * 4;
    char *base = argand_allocate(&g->allocator, PIXELS_HEADER + size, 16);
    if (!base) {
        argand_gtk_host_paint_failed(g);
        return NULL;
    }
    memcpy(base, &g->allocator, sizeof g->allocator);
    const size_t total = PIXELS_HEADER + size;
    memcpy(base + sizeof g->allocator, &total, sizeof total);
    guchar *data = (guchar *)base + PIXELS_HEADER;
    memset(data, 0, size);
    cairo_surface_t *surface = cairo_image_surface_create_for_data(data, CAIRO_FORMAT_ARGB32, pw, ph, pw * 4);
    cairo_surface_set_device_scale(surface, scale, scale);
    cairo_t *drawing = cairo_create(surface);
    cairo_translate(drawing, 0, -top);
    pen.scale = scale;
    pen.top = top;
    pen.direct = true;
    pen.data = data;
    pen.stride = pw * 4;
    pen.width = pw;
    pen.height = ph;
    render_band(g, drawing, width, top, bottom, row);
    pen.direct = false;
    cairo_destroy(drawing);
    cairo_surface_destroy(surface);
    GBytes *bytes = g_bytes_new_with_free_func(data, size, pixels_free, base);
    GdkTexture *texture = gdk_memory_texture_new(pw, ph,
                                                 G_BYTE_ORDER == G_LITTLE_ENDIAN ? GDK_MEMORY_B8G8R8A8_PREMULTIPLIED
                                                                                 : GDK_MEMORY_A8R8G8B8_PREMULTIPLIED,
                                                 bytes, (gsize)pw * 4);
    g_bytes_unref(bytes);
    return texture;
}

typedef struct ArgandGtkSurface {
    GtkWidget parent;
    ArgandGtkHost *host;
} ArgandGtkSurface;
typedef struct ArgandGtkSurfaceClass {
    GtkWidgetClass parent_class;
} ArgandGtkSurfaceClass;

G_DEFINE_TYPE(ArgandGtkSurface, argand_gtk_surface, GTK_TYPE_WIDGET)

static void surface_snapshot(GtkWidget *widget, GtkSnapshot *snapshot)
{
    ArgandGtkHost *g = ((ArgandGtkSurface *)widget)->host;
    if (!g || !g->open) return;
    const gint64 started = g_get_monotonic_time();
    const uint64_t cpu_started = argand_gtk_host_cpu_us();
    const int width = gtk_widget_get_width(widget), height = gtk_widget_get_height(widget);
    const int scale = gtk_widget_get_scale_factor(widget) > 0 ? gtk_widget_get_scale_factor(widget) : 1;
    g->width = width;
    g->height = height;
    if (width > 0 && height > 0) {
        const uint32_t count = g->rows ? g->rows : 1;
        if (g->bands && (g->texture_width != width || g->texture_height != height || g->texture_scale != scale ||
                         g->band_count != count || g->stale_all)) {
            free_bands(g);
        }
        if (!argand_gtk_host_reserve_rows(g, count)) {
            argand_gtk_host_paint_failed(g);
            ++g->stats.paint_failures;
            return;
        }
        if (!g->bands) {
            g->bands = argand_gtk_host_alloc(g, (size_t)count * sizeof *g->bands);
            if (!g->bands) {
                argand_gtk_host_paint_failed(g);
                ++g->stats.paint_failures;
                return;
            }
            g->band_count = count;
            g->texture_width = width;
            g->texture_height = height;
            g->texture_scale = scale;
            g->stale_all = false;
            for (uint32_t i = 0; i < count; ++i) g->dirty[i] = true;
        }
        geometry(g, width, height);
        for (uint32_t i = 0; i < count; ++i) {
            int top, bottom;
            band_span(g, height, i, &top, &bottom);
            if (g->dirty[i] || !g->bands[i]) {
                g_clear_object(&g->bands[i]);
                g->bands[i] = draw_band(g, width, top, bottom, scale, g->rows ? (int64_t)i : -1);
                if (g->bands[i]) {
                    g->dirty[i] = false;
                    ++g->stats.bands_drawn;
                } else if (g->paint_failed) {
                    ++g->stats.paint_failures;     /* the row stays dirty: the next paint draws it again */
                }
            }
            if (g->bands[i]) gtk_snapshot_append_texture(snapshot, g->bands[i], &GRAPHENE_RECT_INIT(0, top, width, bottom - top));
        }
    }
    const gint64 finished = g_get_monotonic_time();
    ++g->stats.paints;
    g->stats.paint_us += (uint64_t)(finished - started);
    g->stats.paint_cpu_us += argand_gtk_host_cpu_us() - cpu_started;
    if (!g->stats.first_paint_us) g->stats.first_paint_us = (uint64_t)finished;
    g->stats.last_paint_us = (uint64_t)finished;
}

static void surface_size_allocate(GtkWidget *widget, int width, int height, int baseline)
{
    (void)width; (void)height; (void)baseline;
    ArgandGtkHost *g = ((ArgandGtkSurface *)widget)->host;
    if (g) argand_gtk_host_resized(g);
}

static void surface_measure(GtkWidget *widget, GtkOrientation orientation, int for_size, int *minimum, int *natural,
                            int *minimum_baseline, int *natural_baseline)
{
    (void)widget; (void)orientation; (void)for_size;
    *minimum = *natural = 0;
    *minimum_baseline = *natural_baseline = -1;
}

static void argand_gtk_surface_class_init(ArgandGtkSurfaceClass *class)
{
    GtkWidgetClass *widget = GTK_WIDGET_CLASS(class);
    widget->snapshot = surface_snapshot;
    widget->size_allocate = surface_size_allocate;
    widget->measure = surface_measure;
}

static void argand_gtk_surface_init(ArgandGtkSurface *surface) { (void)surface; }

GtkWidget *argand_gtk_surface_new(ArgandGtkHost *host)
{
    GtkWidget *widget = g_object_new(argand_gtk_surface_get_type(), NULL);
    ((ArgandGtkSurface *)widget)->host = host;
    return widget;
}

void argand_gtk_surface_detach(GtkWidget *surface)
{
    ((ArgandGtkSurface *)surface)->host = NULL;
}

void argand_gtk_host_paint_free(ArgandGtkHost *g)
{
    if (g->layouts) g_hash_table_destroy(g->layouts);
    g->layouts = NULL;
    free_bands(g);
    argand_gtk_host_free(g, g->dirty, g->dirty_capacity * sizeof(bool));
    g->dirty = NULL;
    g->dirty_capacity = 0;
}
