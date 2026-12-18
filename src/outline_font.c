/* TrueType outlines rasterized onto a canvas's sample grid by coverage.
 * Every read of font data goes through checked accessors. */
#include <argand/outline_font.h>

#include "allocator.h"
#include "outline_cff.h"

#include <math.h>
#include <string.h>
#include "argand_math.h"

static const size_t max_font = 64u * 1024u * 1024u;
static const size_t max_edges = 1u << 22;
enum { max_component_depth = 8 };

struct ArgandOutlineFont {
    ArgandAllocator allocator;
    unsigned char *data;
    size_t size;
    size_t glyf, glyf_length, loca, hmtx, hmtx_length, cmap, cmap_length, kern_pairs;
    uint32_t kern_count, glyphs, metrics;
    int cmap_format;
    bool long_loca, cff;
    Cff outlines;
    ArgandOutlineFontMetrics info;
};
ARGAND_DECLARE_ALIGNMENT(ArgandOutlineFont);

static uint16_t u16(const unsigned char *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static int16_t s16(const unsigned char *p) { return (int16_t)u16(p); }
static uint32_t u32(const unsigned char *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/* A range [offset, offset + length) inside n bytes. */
static bool inside(size_t n, size_t offset, size_t length) { return offset <= n && length <= n - offset; }

typedef struct Table { size_t offset, length; bool found; } Table;

static ArgandResult find_tables(const unsigned char *d, size_t n, Table tables[9], bool *cff)
{
    static const char tags[9][5] = {"head", "maxp", "hhea", "hmtx", "loca", "glyf", "cmap", "kern", "CFF "};
    if (n < 12) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t version = u32(d);
    if (version == 0x74746366u) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    *cff = version == 0x4f54544fu;
    if (version != 0x00010000u && version != 0x74727565u && !*cff) return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t count = u16(d + 4);
    if (!inside(n, 12, count * 16)) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < count; ++i) {
        const unsigned char *r = d + 12 + 16 * i;
        const size_t offset = u32(r + 8), length = u32(r + 12);
        if (!inside(n, offset, length)) return ARGAND_RESULT_INVALID_ARGUMENT;
        for (int t = 0; t < 9; ++t)
            if (!memcmp(r, tags[t], 4)) {
                if (tables[t].found) return ARGAND_RESULT_INVALID_ARGUMENT;
                tables[t] = (Table){offset, length, true};
            }
    }
    for (int t = 0; t < 7; ++t)
        if (!tables[t].found && !(*cff && (t == 4 || t == 5))) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (*cff && !tables[8].found) return ARGAND_RESULT_INVALID_ARGUMENT;
    return ARGAND_RESULT_OK;
}

static bool loca_entry(const ArgandOutlineFont *f, uint32_t glyph, size_t *start, size_t *end)
{
    if (glyph >= f->glyphs) return false;
    const unsigned char *l = f->data + f->loca;
    if (f->long_loca) { *start = u32(l + 4 * glyph); *end = u32(l + 4 * glyph + 4); }
    else { *start = (size_t)u16(l + 2 * glyph) * 2; *end = (size_t)u16(l + 2 * glyph + 2) * 2; }
    return *start <= *end && *end <= f->glyf_length;
}

static ArgandResult check_cmap(ArgandOutlineFont *f, const Table *cmap)
{
    const unsigned char *c = f->data + cmap->offset;
    const size_t n = cmap->length;
    if (n < 4) return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t records = u16(c + 2);
    if (!inside(n, 4, records * 8)) return ARGAND_RESULT_INVALID_ARGUMENT;
    int best = 0;
    size_t chosen = 0;
    for (size_t i = 0; i < records; ++i) {
        const unsigned platform = u16(c + 4 + 8 * i), encoding = u16(c + 6 + 8 * i);
        const size_t offset = u32(c + 8 + 8 * i);
        if (!inside(n, offset, 4)) return ARGAND_RESULT_INVALID_ARGUMENT;
        const unsigned format = u16(c + offset);
        int rank = 0;
        if (format == 12 && ((platform == 3 && encoding == 10) || platform == 0)) rank = 4;
        else if (format == 4 && platform == 3 && encoding == 1) rank = 3;
        else if (format == 4 && platform == 0) rank = 2;
        if (rank > best) { best = rank; chosen = offset; }
    }
    if (!best) return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned char *s = c + chosen;
    const size_t room = n - chosen;
    f->cmap = cmap->offset + chosen;
    if (u16(s) == 4) {
        const size_t length = u16(s + 2), segments2 = u16(s + 6);
        if (length < 16 || length > room || !segments2 || segments2 % 2 || 16 + 4 * segments2 > length)
            return ARGAND_RESULT_INVALID_ARGUMENT;
        if (u16(s + 14 + segments2 - 2) != 0xffff) return ARGAND_RESULT_INVALID_ARGUMENT;
        f->cmap_length = length;
        f->cmap_format = 4;
    } else {
        if (room < 16) return ARGAND_RESULT_INVALID_ARGUMENT;
        const size_t length = u32(s + 4), groups = u32(s + 12);
        if (length < 16 || length > room || groups > (length - 16) / 12) return ARGAND_RESULT_INVALID_ARGUMENT;
        for (size_t g = 0; g < groups; ++g) {
            const unsigned char *r = s + 16 + 12 * g;
            if (u32(r) > u32(r + 4) || (g && u32(r) <= u32(r - 8))) return ARGAND_RESULT_INVALID_ARGUMENT;
        }
        f->cmap_length = length;
        f->cmap_format = 12;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult check_kern(ArgandOutlineFont *f, const Table *kern)
{
    if (!kern->found) return ARGAND_RESULT_OK;
    const unsigned char *k = f->data + kern->offset;
    size_t n = kern->length;
    if (n < 4 || u16(k) != 0) return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t tables = u16(k + 2);
    size_t at = 4;
    for (size_t t = 0; t < tables; ++t) {
        if (!inside(n, at, 6)) return ARGAND_RESULT_INVALID_ARGUMENT;
        const size_t length = u16(k + at + 2);
        const unsigned coverage = u16(k + at + 4);
        if (length < 6 || !inside(n, at, length)) return ARGAND_RESULT_INVALID_ARGUMENT;
        /* Horizontal, format 0, not minimum or cross-stream. */
        if (!f->kern_count && (coverage & 0xff07) == 0x0001) {
            if (length < 14) return ARGAND_RESULT_INVALID_ARGUMENT;
            const size_t pairs = u16(k + at + 6);
            if (14 + pairs * 6 > length) return ARGAND_RESULT_INVALID_ARGUMENT;
            const unsigned char *p = k + at + 14;
            for (size_t i = 1; i < pairs; ++i)
                if (u32(p + 6 * i) <= u32(p + 6 * (i - 1))) return ARGAND_RESULT_INVALID_ARGUMENT;
            f->kern_pairs = kern->offset + at + 14;
            f->kern_count = (uint32_t)pairs;
        }
        at += length;
    }
    return ARGAND_RESULT_OK;
}

void argand_outline_font_destroy(ArgandOutlineFont *font)
{
    if (!font) return;
    const ArgandAllocator a = font->allocator;
    if (font->cff) argand_cff_release(&font->outlines, &a);
    argand_release(&a, font->data, font->size, 1);
    argand_release(&a, font, sizeof *font, ARGAND_ALIGNMENT(ArgandOutlineFont));
}

ArgandResult argand_outline_font_decode(ArgandByteView bytes, const ArgandAllocator *allocator, ArgandOutlineFont **out)
{
    ArgandAllocator chosen;
    if (!out || (bytes.count && !bytes.data) || !argand_allocator_get(allocator, &chosen)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (bytes.count > max_font) return ARGAND_RESULT_OUT_OF_RANGE;
    const unsigned char *d = (const unsigned char *)bytes.data;
    const size_t n = bytes.count;
    Table t[9] = {{0}};
    bool cff;
    ArgandResult result = find_tables(d, n, t, &cff);
    if (result != ARGAND_RESULT_OK) return result;
    const Table head = t[0], maxp = t[1], hhea = t[2], hmtx = t[3], loca = t[4], glyf = t[5];
    if (head.length < 54 || u32(d + head.offset + 12) != 0x5f0f3cf5u) return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned units = u16(d + head.offset + 18), format = (unsigned)s16(d + head.offset + 50);
    if (units < 16 || units > 16384 || format > 1) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (maxp.length < 6 || hhea.length < 36) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t glyphs = u16(d + maxp.offset + 4), metrics = u16(d + hhea.offset + 34);
    if (!glyphs || !metrics || metrics > glyphs || hmtx.length < (size_t)metrics * 4) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!cff && loca.length < ((size_t)glyphs + 1) * (format ? 4 : 2)) return ARGAND_RESULT_INVALID_ARGUMENT;

    ArgandOutlineFont *font = argand_allocate(&chosen, sizeof *font, ARGAND_ALIGNMENT(ArgandOutlineFont));
    if (!font) return ARGAND_RESULT_ALLOCATION_FAILED;
    *font = (ArgandOutlineFont){.allocator = chosen, .size = n, .glyf = glyf.offset, .glyf_length = glyf.length,
                                .loca = loca.offset, .hmtx = hmtx.offset, .hmtx_length = hmtx.length,
                                .glyphs = glyphs, .metrics = metrics, .long_loca = format == 1};
    (void)cff;
    font->info = (ArgandOutlineFontMetrics){.units_per_em = (uint16_t)units, .ascender = s16(d + hhea.offset + 4), .descender = s16(d + hhea.offset + 6),
                                            .line_gap = s16(d + hhea.offset + 8), .glyphs = glyphs};
    font->data = argand_allocate(&chosen, n ? n : 1, 1);
    if (!font->data) {
        argand_release(&chosen, font, sizeof *font, ARGAND_ALIGNMENT(ArgandOutlineFont));
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    memcpy(font->data, d, n);
    if (cff) {
        result = argand_cff_parse(font->data + t[8].offset, t[8].length, glyphs, &chosen, &font->outlines);
        font->cff = result == ARGAND_RESULT_OK;
    }
    size_t previous = 0;
    for (uint32_t g = 0; g < glyphs && result == ARGAND_RESULT_OK && !cff; ++g) {
        size_t start, end;
        if (!loca_entry(font, g, &start, &end) || start < previous) result = ARGAND_RESULT_INVALID_ARGUMENT;
        previous = start;
    }
    if (result == ARGAND_RESULT_OK) result = check_cmap(font, &t[6]);
    if (result == ARGAND_RESULT_OK) result = check_kern(font, &t[7]);
    if (result != ARGAND_RESULT_OK) {
        argand_outline_font_destroy(font);
        return result;
    }
    *out = font;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_outline_font_metrics(const ArgandOutlineFont *font, ArgandOutlineFontMetrics *out)
{
    if (!font || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = font->info;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_outline_font_glyph(const ArgandOutlineFont *font, uint32_t scalar, uint32_t *out)
{
    if (!font || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned char *s = font->data + font->cmap;
    uint32_t glyph = 0;
    if (font->cmap_format == 12) {
        size_t low = 0, high = u32(s + 12);
        while (low < high) {
            const size_t mid = (low + high) / 2;
            const unsigned char *r = s + 16 + 12 * mid;
            if (scalar < u32(r)) high = mid;
            else if (scalar > u32(r + 4)) low = mid + 1;
            else { glyph = u32(r + 8) + (scalar - u32(r)); break; }
        }
    } else if (scalar <= 0xffff) {
        const size_t segments2 = u16(s + 6), length = font->cmap_length;
        for (size_t i = 0; i < segments2; i += 2) {
            const unsigned end = u16(s + 14 + i), start = u16(s + 16 + segments2 + i);
            if (scalar > end) continue;
            if (scalar < start) break;
            const unsigned delta = u16(s + 16 + 2 * segments2 + i);
            const size_t range_at = 16 + 3 * segments2 + i;
            const unsigned range = u16(s + range_at);
            if (!range) { glyph = (scalar + delta) & 0xffff; break; }
            const size_t at = range_at + range + 2 * (scalar - start);
            if (at + 2 > length) break;
            const unsigned value = u16(s + at);
            glyph = value ? (value + delta) & 0xffff : 0;
            break;
        }
    }
    *out = glyph < font->glyphs ? glyph : 0;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_outline_font_advance(const ArgandOutlineFont *font, uint32_t glyph, int32_t *out)
{
    if (!font || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (glyph >= font->glyphs) return ARGAND_RESULT_OUT_OF_RANGE;
    const uint32_t index = glyph < font->metrics ? glyph : font->metrics - 1;
    *out = u16(font->data + font->hmtx + 4 * index);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_outline_font_kerning(const ArgandOutlineFont *font, uint32_t left, uint32_t right, int32_t *out)
{
    if (!font || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = 0;
    if (left > 0xffff || right > 0xffff) return ARGAND_RESULT_OK;
    const uint32_t key = left << 16 | right;
    size_t low = 0, high = font->kern_count;
    const unsigned char *p = font->data + font->kern_pairs;
    while (low < high) {
        const size_t mid = (low + high) / 2;
        const uint32_t k = u32(p + 6 * mid);
        if (k == key) { *out = s16(p + 6 * mid + 4); break; }
        if (k < key) low = mid + 1; else high = mid;
    }
    return ARGAND_RESULT_OK;
}

/* Outline extraction into straight edges in sample space. */
typedef struct Edge { double x0, y0, x1, y1; } Edge;
ARGAND_DECLARE_ALIGNMENT(Edge);

typedef struct Edges {
    const ArgandAllocator *allocator;
    Edge *items;
    size_t count, capacity;
} Edges;

typedef struct Affine { double a, b, c, d, e, f; } Affine;   /* x' = a x + c y + e; y' = b x + d y + f */

static ArgandResult push_edge(Edges *edges, double x0, double y0, double x1, double y1)
{
    if (y0 == y1) return ARGAND_RESULT_OK;
    if (edges->count == edges->capacity) {
        if (edges->capacity >= max_edges) return ARGAND_RESULT_OUT_OF_RANGE;
        const size_t grown = edges->capacity ? edges->capacity * 2 : 256;
        Edge *items = argand_allocate(edges->allocator, grown * sizeof *items, ARGAND_ALIGNMENT(Edge));
        if (!items) return ARGAND_RESULT_ALLOCATION_FAILED;
        if (edges->count) memcpy(items, edges->items, edges->count * sizeof *items);
        argand_release(edges->allocator, edges->items, edges->capacity * sizeof *items, ARGAND_ALIGNMENT(Edge));
        edges->items = items;
        edges->capacity = grown;
    }
    edges->items[edges->count++] = (Edge){x0, y0, x1, y1};
    return ARGAND_RESULT_OK;
}

static ArgandResult quadratic(Edges *edges, double x0, double y0, double cx, double cy, double x1, double y1)
{
    const double dx = x0 - 2 * cx + x1, dy = y0 - 2 * cy + y1;
    double segments = ceil(sqrt(sqrt(dx * dx + dy * dy) / (8 * .05)));
    if (!(segments >= 1)) segments = 1;
    if (segments > 64) segments = 64;
    double px = x0, py = y0;
    for (int i = 1; i <= (int)segments; ++i) {
        const double t = i / segments, u = 1 - t;
        const double x = u * u * x0 + 2 * u * t * cx + t * t * x1, y = u * u * y0 + 2 * u * t * cy + t * t * y1;
        const ArgandResult result = push_edge(edges, px, py, x, y);
        if (result != ARGAND_RESULT_OK) return result;
        px = x;
        py = y;
    }
    return ARGAND_RESULT_OK;
}

typedef struct Point { double x, y; bool on; } Point;

static ArgandResult contour(Edges *edges, const Point *p, size_t m)
{
    if (m < 2) return ARGAND_RESULT_OK;
    size_t s = m;
    for (size_t i = 0; i < m; ++i) if (p[i].on) { s = i; break; }
    Point start = s < m ? p[s] : (Point){(p[m - 1].x + p[0].x) / 2, (p[m - 1].y + p[0].y) / 2, true};
    Point previous = start, control = {0, 0, false};
    bool pending = false;
    for (size_t k = 0; k < m; ++k) {
        const Point q = s < m ? p[(s + 1 + k) % m] : p[k];
        ArgandResult result = ARGAND_RESULT_OK;
        if (q.on) {
            result = pending ? quadratic(edges, previous.x, previous.y, control.x, control.y, q.x, q.y) :
                               push_edge(edges, previous.x, previous.y, q.x, q.y);
            previous = q;
            pending = false;
        } else if (pending) {
            const Point middle = {(control.x + q.x) / 2, (control.y + q.y) / 2, true};
            result = quadratic(edges, previous.x, previous.y, control.x, control.y, middle.x, middle.y);
            previous = middle;
            control = q;
        } else {
            control = q;
            pending = true;
        }
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (s == m) {
        return pending ? quadratic(edges, previous.x, previous.y, control.x, control.y, start.x, start.y) :
                         push_edge(edges, previous.x, previous.y, start.x, start.y);
    }
    return ARGAND_RESULT_OK;
}

ARGAND_DECLARE_ALIGNMENT(Point);
ARGAND_DECLARE_ALIGNMENT(uint16_t);

/* A glyph's points and contour ends, in the glyph's own units; composites
 * transform and offset what their components appended. */
typedef struct Points {
    const ArgandAllocator *allocator;
    Point *items;
    size_t count, capacity;
    size_t *ends;
    size_t end_count, end_capacity;
} Points;
ARGAND_DECLARE_ALIGNMENT(size_t);
static const size_t max_points = 1u << 20;

static bool grow(const ArgandAllocator *allocator, void **items, size_t *capacity, size_t need, size_t size,
                 size_t alignment)
{
    if (need <= *capacity) return true;
    if (need > max_points) return false;
    size_t grown = *capacity ? *capacity : 64;
    while (grown < need) grown *= 2;
    void *fresh = argand_allocate(allocator, grown * size, alignment);
    if (!fresh) return false;
    if (*capacity) memcpy(fresh, *items, *capacity * size);
    argand_release(allocator, *items, *capacity * size, alignment);
    *items = fresh;
    *capacity = grown;
    return true;
}

static ArgandResult reserve(Points *pts, size_t points, size_t ends)
{
    if (points > max_points - pts->count || ends > max_points - pts->end_count) return ARGAND_RESULT_OUT_OF_RANGE;
    void *items = pts->items, *end_items = pts->ends;
    if (!grow(pts->allocator, &items, &pts->capacity, pts->count + points, sizeof(Point), ARGAND_ALIGNMENT(Point)))
        return ARGAND_RESULT_ALLOCATION_FAILED;
    pts->items = items;
    if (!grow(pts->allocator, &end_items, &pts->end_capacity, pts->end_count + ends, sizeof(size_t),
              ARGAND_ALIGNMENT(size_t)))
        return ARGAND_RESULT_ALLOCATION_FAILED;
    pts->ends = end_items;
    return ARGAND_RESULT_OK;
}

static void release_points(Points *pts)
{
    argand_release(pts->allocator, pts->items, pts->capacity * sizeof(Point), ARGAND_ALIGNMENT(Point));
    argand_release(pts->allocator, pts->ends, pts->end_capacity * sizeof(size_t), ARGAND_ALIGNMENT(size_t));
}

static ArgandResult simple_glyph(const unsigned char *g, size_t n, int contours, Points *pts)
{
    const size_t ends_at = 10;
    if (!inside(n, ends_at, (size_t)contours * 2 + 2)) return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t points = 0;
    for (int i = 0; i < contours; ++i) {
        const size_t end = (size_t)u16(g + ends_at + 2 * i) + 1;
        if (end <= points && i) return ARGAND_RESULT_INVALID_ARGUMENT;
        points = end;
    }
    size_t at = ends_at + (size_t)contours * 2;
    const size_t instructions = u16(g + at);
    at += 2;
    if (!inside(n, at, instructions)) return ARGAND_RESULT_INVALID_ARGUMENT;
    at += instructions;
    if (!points) return ARGAND_RESULT_OK;
    ArgandResult result = reserve(pts, points, (size_t)contours);
    if (result != ARGAND_RESULT_OK) return result;
    Point *p = pts->items + pts->count;
    unsigned char *f = argand_allocate(pts->allocator, points, 1);
    if (!f) return ARGAND_RESULT_ALLOCATION_FAILED;
    size_t i = 0;
    while (i < points && result == ARGAND_RESULT_OK) {
        if (at >= n) { result = ARGAND_RESULT_INVALID_ARGUMENT; break; }
        const unsigned char flag = g[at++];
        size_t repeat = 1;
        if (flag & 8) {
            if (at >= n) { result = ARGAND_RESULT_INVALID_ARGUMENT; break; }
            repeat += g[at++];
        }
        if (repeat > points - i) { result = ARGAND_RESULT_INVALID_ARGUMENT; break; }
        while (repeat--) f[i++] = flag;
    }
    for (int axis = 0; axis < 2 && result == ARGAND_RESULT_OK; ++axis) {
        const unsigned short_bit = axis ? 4 : 2, same_bit = axis ? 32 : 16;
        int32_t value = 0;
        for (size_t k = 0; k < points; ++k) {
            if (f[k] & short_bit) {
                if (at >= n) { result = ARGAND_RESULT_INVALID_ARGUMENT; break; }
                value += (f[k] & same_bit) ? g[at] : -(int32_t)g[at];
                at += 1;
            } else if (!(f[k] & same_bit)) {
                if (!inside(n, at, 2)) { result = ARGAND_RESULT_INVALID_ARGUMENT; break; }
                value += s16(g + at);
                at += 2;
            }
            if (axis) p[k].y = value; else p[k].x = value;
            p[k].on = f[k] & 1;
        }
    }
    argand_release(pts->allocator, f, points, 1);
    if (result != ARGAND_RESULT_OK) return result;
    for (int c = 0; c < contours; ++c) pts->ends[pts->end_count++] = pts->count + (size_t)u16(g + ends_at + 2 * c) + 1;
    pts->count += points;
    return ARGAND_RESULT_OK;
}

static double f2dot14(const unsigned char *p) { return s16(p) / 16384.0; }

static void transform(Points *pts, size_t first, Affine m)
{
    for (size_t k = first; k < pts->count; ++k) {
        const double x = pts->items[k].x, y = pts->items[k].y;
        pts->items[k].x = m.a * x + m.c * y + m.e;
        pts->items[k].y = m.b * x + m.d * y + m.f;
    }
}

/* Append a glyph's points in its own units. Components either carry an
 * x/y offset or match one of their points to one already in the
 * composite (ARGS_ARE_XY_VALUES clear). */
static ArgandResult glyph_points(const ArgandOutlineFont *font, uint32_t glyph, int depth, Points *pts)
{
    if (depth > max_component_depth) return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t start, end;
    if (!loca_entry(font, glyph, &start, &end)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (start == end) return ARGAND_RESULT_OK;
    const unsigned char *g = font->data + font->glyf + start;
    const size_t n = end - start;
    if (n < 10) return ARGAND_RESULT_INVALID_ARGUMENT;
    const int contours = s16(g);
    if (contours >= 0) return simple_glyph(g, n, contours, pts);
    const size_t composite_first = pts->count;
    size_t at = 10;
    for (unsigned flags = 0x20; flags & 0x20;) {
        if (!inside(n, at, 4)) return ARGAND_RESULT_INVALID_ARGUMENT;
        flags = u16(g + at);
        const uint32_t child = u16(g + at + 2);
        at += 4;
        int32_t arg1, arg2;
        if (flags & 1) {
            if (!inside(n, at, 4)) return ARGAND_RESULT_INVALID_ARGUMENT;
            arg1 = (flags & 2) ? s16(g + at) : u16(g + at);
            arg2 = (flags & 2) ? s16(g + at + 2) : u16(g + at + 2);
            at += 4;
        } else {
            if (!inside(n, at, 2)) return ARGAND_RESULT_INVALID_ARGUMENT;
            arg1 = (flags & 2) ? (int8_t)g[at] : g[at];
            arg2 = (flags & 2) ? (int8_t)g[at + 1] : g[at + 1];
            at += 2;
        }
        Affine local = {1, 0, 0, 1, 0, 0};
        if (flags & 0x8) {
            if (!inside(n, at, 2)) return ARGAND_RESULT_INVALID_ARGUMENT;
            local.a = local.d = f2dot14(g + at);
            at += 2;
        } else if (flags & 0x40) {
            if (!inside(n, at, 4)) return ARGAND_RESULT_INVALID_ARGUMENT;
            local.a = f2dot14(g + at);
            local.d = f2dot14(g + at + 2);
            at += 4;
        } else if (flags & 0x80) {
            if (!inside(n, at, 8)) return ARGAND_RESULT_INVALID_ARGUMENT;
            local.a = f2dot14(g + at);
            local.b = f2dot14(g + at + 2);
            local.c = f2dot14(g + at + 4);
            local.d = f2dot14(g + at + 6);
            at += 8;
        }
        const size_t first = pts->count;
        const ArgandResult result = glyph_points(font, child, depth + 1, pts);
        if (result != ARGAND_RESULT_OK) return result;
        transform(pts, first, local);
        double dx, dy;
        if (flags & 2) {
            dx = arg1;
            dy = arg2;
            if (flags & 0x800) {    /* SCALED_COMPONENT_OFFSET */
                dx = local.a * arg1 + local.c * arg2;
                dy = local.b * arg1 + local.d * arg2;
            }
        } else {
            /* Point matching: composite point arg1 meets component point arg2. */
            const size_t parent = composite_first + (size_t)arg1, own = first + (size_t)arg2;
            if (arg1 < 0 || arg2 < 0 || parent >= first || own >= pts->count) return ARGAND_RESULT_INVALID_ARGUMENT;
            dx = pts->items[parent].x - pts->items[own].x;
            dy = pts->items[parent].y - pts->items[own].y;
        }
        transform(pts, first, (Affine){1, 0, 0, 1, dx, dy});
    }
    return ARGAND_RESULT_OK;
}

/* CFF paths, transformed to samples and flattened into edges. */
typedef struct CffEdges { Edges *edges; Affine m; double x, y, start_x, start_y; } CffEdges;

static void apply(Affine m, double x, double y, double *ox, double *oy)
{
    *ox = m.a * x + m.c * y + m.e;
    *oy = m.b * x + m.d * y + m.f;
}

static ArgandResult cff_move(void *user, double x, double y)
{
    CffEdges *c = user;
    apply(c->m, x, y, &c->x, &c->y);
    c->start_x = c->x;
    c->start_y = c->y;
    return ARGAND_RESULT_OK;
}

static ArgandResult cff_line(void *user, double x, double y)
{
    CffEdges *c = user;
    double nx, ny;
    apply(c->m, x, y, &nx, &ny);
    const ArgandResult r = push_edge(c->edges, c->x, c->y, nx, ny);
    c->x = nx;
    c->y = ny;
    return r;
}

static ArgandResult cff_cubic(void *user, double x1, double y1, double x2, double y2, double x3, double y3)
{
    CffEdges *c = user;
    double ax, ay, bx, by, ex, ey;
    apply(c->m, x1, y1, &ax, &ay);
    apply(c->m, x2, y2, &bx, &by);
    apply(c->m, x3, y3, &ex, &ey);
    const double d1 = argand_hypot(c->x - 2 * ax + bx, c->y - 2 * ay + by), d2 = argand_hypot(ax - 2 * bx + ex, ay - 2 * by + ey);
    double segments = ceil(sqrt(fmax(d1, d2) * .75 / (8 * .05)));
    if (!(segments >= 1)) segments = 1;
    if (segments > 64) segments = 64;
    const double x0 = c->x, y0 = c->y;
    for (int i = 1; i <= (int)segments; ++i) {
        const double t = i / segments, u = 1 - t;
        const double x = u * u * u * x0 + 3 * u * u * t * ax + 3 * u * t * t * bx + t * t * t * ex;
        const double y = u * u * u * y0 + 3 * u * u * t * ay + 3 * u * t * t * by + t * t * t * ey;
        const ArgandResult r = push_edge(c->edges, c->x, c->y, x, y);
        if (r != ARGAND_RESULT_OK) return r;
        c->x = x;
        c->y = y;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult cff_close(void *user)
{
    CffEdges *c = user;
    const ArgandResult r = push_edge(c->edges, c->x, c->y, c->start_x, c->start_y);
    c->x = c->start_x;
    c->y = c->start_y;
    return r;
}

static ArgandResult glyph_edges(const ArgandOutlineFont *font, uint32_t glyph, Affine m, Edges *edges)
{
    if (font->cff) {
        CffEdges sink = {edges, m, 0, 0, 0, 0};
        const CffPath path = {cff_move, cff_line, cff_cubic, cff_close, &sink};
        return argand_cff_glyph(&font->outlines, glyph, &path);
    }
    Points pts = {edges->allocator, NULL, 0, 0, NULL, 0, 0};
    ArgandResult result = glyph_points(font, glyph, 0, &pts);
    if (result == ARGAND_RESULT_OK) transform(&pts, 0, m);
    size_t first = 0;
    for (size_t c = 0; c < pts.end_count && result == ARGAND_RESULT_OK; ++c) {
        result = contour(edges, pts.items + first, pts.ends[c] - first);
        first = pts.ends[c];
    }
    release_points(&pts);
    return result;
}

typedef struct Crossing { double x; int winding; } Crossing;
ARGAND_DECLARE_ALIGNMENT(Crossing);
ARGAND_DECLARE_ALIGNMENT(uint32_t);
ARGAND_DECLARE_ALIGNMENT(double);

static void sort_crossings(Crossing *c, size_t n)
{
    for (size_t i = 1; i < n; ++i) {
        const Crossing v = c[i];
        size_t j = i;
        while (j && c[j - 1].x > v.x) { c[j] = c[j - 1]; --j; }
        c[j] = v;
    }
}

static ArgandResult rasterize(ArgandCanvas *canvas, const Edges *edges, const ArgandOutlineTextOptions *o,
                              const ArgandAllocator *allocator)
{
    if (!edges->count) return ARGAND_RESULT_OK;
    const ArgandCellSize size = argand_canvas_size(canvas);
    double top = INFINITY, bottom = -INFINITY, left = INFINITY, right = -INFINITY;
    for (size_t i = 0; i < edges->count; ++i) {
        const Edge e = edges->items[i];
        top = fmin(top, fmin(e.y0, e.y1)); bottom = fmax(bottom, fmax(e.y0, e.y1));
        left = fmin(left, fmin(e.x0, e.x1)); right = fmax(right, fmax(e.x0, e.x1));
    }
    const int64_t y0 = (int64_t)fmax(0, floor(top)), y1 = (int64_t)fmin(size.rows, ceil(bottom));
    const int64_t x0 = (int64_t)fmax(0, floor(left)), x1 = (int64_t)fmin(size.columns, ceil(right));
    if (y0 >= y1 || x0 >= x1) return ARGAND_RESULT_OK;
    const unsigned grid = o->oversample ? o->oversample : 16;
    const size_t columns = (size_t)(x1 - x0);
    double *coverage = argand_allocate(allocator, columns * sizeof *coverage, ARGAND_ALIGNMENT(double));
    Crossing *crossings = argand_allocate(allocator, edges->count * sizeof *crossings, ARGAND_ALIGNMENT(Crossing));
    ArgandResult result = coverage && crossings ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    const double threshold = o->threshold > 0 ? o->threshold : .5;
    for (int64_t y = y0; y < y1 && result == ARGAND_RESULT_OK; ++y) {
        memset(coverage, 0, columns * sizeof *coverage);
        for (unsigned sub = 0; sub < grid; ++sub) {
            const double sy = (double)y + (sub + .5) / grid;
            size_t count = 0;
            for (size_t i = 0; i < edges->count; ++i) {
                const Edge e = edges->items[i];
                const double low = fmin(e.y0, e.y1), high = fmax(e.y0, e.y1);
                if (sy < low || sy >= high) continue;
                crossings[count++] = (Crossing){e.x0 + (sy - e.y0) * (e.x1 - e.x0) / (e.y1 - e.y0),
                                                e.y1 > e.y0 ? 1 : -1};
            }
            sort_crossings(crossings, count);
            int winding = 0;
            for (size_t i = 0; i + 1 < count; ++i) {
                winding += crossings[i].winding;
                if (!winding) continue;
                /* The span's exact length inside each sample column. */
                const double a = fmax(crossings[i].x - (double)x0, 0);
                const double b = fmin(crossings[i + 1].x - (double)x0, (double)columns);
                for (int64_t k = (int64_t)floor(a); k < b && k < (int64_t)columns; ++k)
                    coverage[k] += fmin(b, (double)k + 1) - fmax(a, (double)k);
            }
        }
        for (size_t x = 0; x < columns && result == ARGAND_RESULT_OK; ++x) {
            if (!(coverage[x] > 1e-12)) continue;
            const double share = coverage[x] / grid;
            ArgandCanvasInk ink = o->ink;
            if (o->coverage_alpha) ink.color.alpha = (uint8_t)(ink.color.alpha * fmin(share, 1) + .5);
            else if (share < threshold) continue;
            if (!ink.color.alpha) continue;
            result = argand_canvas_point(canvas, (ArgandCellPoint){(int32_t)(x0 + (int64_t)x), (int32_t)y}, ink);
        }
    }
    argand_release(allocator, coverage, columns * sizeof *coverage, ARGAND_ALIGNMENT(double));
    argand_release(allocator, crossings, edges->count * sizeof *crossings, ARGAND_ALIGNMENT(Crossing));
    return result;
}

static bool options_valid(const ArgandOutlineTextOptions *o)
{
    return o && isfinite(o->size) && o->size > 0 && o->size <= 1e6 && isfinite(o->x) && isfinite(o->y) &&
           isfinite(o->aspect) && o->aspect >= 0 && o->aspect <= 100 && isfinite(o->threshold) &&
           o->threshold >= 0 && o->threshold <= 1 && o->oversample <= 64 && isfinite(o->tracking) &&
           fabs(o->tracking) <= 1e6;
}

static bool utf8_next(const unsigned char *s, size_t n, size_t *at, uint32_t *out)
{
    const unsigned c = s[*at];
    size_t more;
    uint32_t v, minimum;
    if (c < 0x80) { *out = c; ++*at; return true; }
    if (c >= 0xc2 && c <= 0xdf) { more = 1; v = c & 31u; minimum = 0x80; }
    else if (c >= 0xe0 && c <= 0xef) { more = 2; v = c & 15u; minimum = 0x800; }
    else if (c >= 0xf0 && c <= 0xf4) { more = 3; v = c & 7u; minimum = 0x10000; }
    else return false;
    if (n - *at - 1 < more) return false;
    for (size_t i = 1; i <= more; ++i) {
        if ((s[*at + i] & 0xc0) != 0x80) return false;
        v = v << 6 | (s[*at + i] & 63u);
    }
    if (v < minimum || v > 0x10ffff || (v >= 0xd800 && v <= 0xdfff)) return false;
    *at += more + 1;
    *out = v;
    return true;
}

static ArgandResult run_text(const ArgandOutlineFont *font, ArgandCanvas *canvas, ArgandByteView utf8,
                             const ArgandOutlineTextOptions *o, double *advance)
{
    if (!font || !options_valid(o) || (utf8.count && !utf8.data)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned char *s = (const unsigned char *)utf8.data;
    for (size_t at = 0; at < utf8.count;) {
        uint32_t ignored;
        if (!utf8_next(s, utf8.count, &at, &ignored)) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    const double sx = o->size / font->info.units_per_em, sy = sx * (o->aspect > 0 ? o->aspect : 1);
    double pen = o->x;
    uint32_t previous = 0;
    bool first = true;
    for (size_t at = 0; at < utf8.count;) {
        uint32_t scalar, glyph;
        utf8_next(s, utf8.count, &at, &scalar);
        argand_outline_font_glyph(font, scalar, &glyph);
        if (o->kerning && !first) {
            int32_t kern;
            argand_outline_font_kerning(font, previous, glyph, &kern);
            pen += kern * sx;
        }
        if (canvas) {
            Edges edges = {&font->allocator, NULL, 0, 0};
            ArgandResult result = glyph_edges(font, glyph, (Affine){sx, 0, 0, -sy, pen, o->y}, &edges);
            if (result == ARGAND_RESULT_OK) result = rasterize(canvas, &edges, o, &font->allocator);
            argand_release(&font->allocator, edges.items, edges.capacity * sizeof *edges.items, ARGAND_ALIGNMENT(Edge));
            if (result != ARGAND_RESULT_OK) return result;
        }
        int32_t width = 0;
        argand_outline_font_advance(font, glyph, &width);
        pen += width * sx + o->tracking;
        previous = glyph;
        first = false;
    }
    if (advance) *advance = pen - o->x;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_outline_text_draw(const ArgandOutlineFont *font, ArgandCanvas *canvas, ArgandByteView utf8,
                                      const ArgandOutlineTextOptions *options, double *advance)
{
    if (!canvas) return ARGAND_RESULT_INVALID_ARGUMENT;
    return run_text(font, canvas, utf8, options, advance);
}

ArgandResult argand_outline_text_measure(const ArgandOutlineFont *font, ArgandByteView utf8,
                                         const ArgandOutlineTextOptions *options, double *advance)
{
    if (!advance) return ARGAND_RESULT_INVALID_ARGUMENT;
    return run_text(font, NULL, utf8, options, advance);
}
