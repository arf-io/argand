/* The differential presenter against a tiny VT screen model: a terminal that
 * only ever received differential output shows exactly what a full
 * argand_ansi_present of the same frame shows. The model understands CUP, CUF,
 * CR, LF, ED 2, SGR 0 / 1 / 7 / 38;2 / 48;2 / 38;5 / 48;5, the sixteen (30 to
 * 37, 90 to 97, and 40 to 47, 100 to 107 behind), DEC 2026 brackets and
 * printable UTF-8, taking each glyph's width from the frame's own columns. It
 * refuses anything else, including autowrap and scrolling, and marks the
 * orphaned half of a partly overwritten wide glyph as broken. */
#include <argand/present.h>
#include <argand/text.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(e) do { if (!(e)) { fprintf(stderr, "line %d: %s\n", __LINE__, #e); exit(1); } } while (0)
#define BYTES(s) ((ArgandByteView){s, sizeof(s) - 1})

/* ---- screen model ---- */

enum { TAIL = 1, WIDE = 2, BROKEN = 4 };
typedef struct Attr { uint8_t fk, bk, extra; uint32_t fv, bv; } Attr;   /* kind 0 default, 2 rgb, 5 index */
typedef struct VCell { char g[40]; uint8_t n, flags; Attr a; } VCell;
typedef struct Vt {
    uint32_t w, h, x, y;
    bool wrap;
    Attr attr;
    VCell *cells;
    const ArgandFrame *frame;
    int pending_esc;   /* bytes of an escape split across feeds are refused */
} Vt;

static void fail(const Vt *vt, const char *what)
{
    fprintf(stderr, "screen model: %s at %u,%u\n", what, vt->x, vt->y);
    exit(1);
}

static VCell *at(Vt *vt, uint32_t x, uint32_t y) { return &vt->cells[(size_t)y * vt->w + x]; }

static uint64_t seed = 0x9e3779b97f4a7c15u;
static uint32_t rnd(uint32_t n)
{
    seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17;
    return n ? (uint32_t)(seed % n) : 0;
}

static void garbage_cell(VCell *cell, char marker)
{
    *cell = (VCell){.n = 1, .a = {.fk = 2, .fv = rnd(1u << 24), .bk = 5, .bv = rnd(256), .extra = (uint8_t)rnd(4)}};
    cell->g[0] = marker;
}

static void vt_init(Vt *vt, uint32_t w, uint32_t h)
{
    *vt = (Vt){.w = w, .h = h};
    vt->cells = calloc((size_t)w * h + 1, sizeof(VCell));
    CHECK(vt->cells);
    for (size_t i = 0; i < (size_t)w * h; ++i) garbage_cell(&vt->cells[i], '\x03');
}

/* A terminal resize keeps the overlap; new cells hold an unset marker. */
static void vt_resize(Vt *vt, uint32_t w, uint32_t h)
{
    Vt next;
    vt_init(&next, w, h);
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
            if (y < vt->h && x < vt->w) *at(&next, x, y) = *at(vt, x, y);
            else garbage_cell(at(&next, x, y), '\x02');
        }
    for (uint32_t y = 0; y < h && y < vt->h; ++y)
        if ((at(&next, w - 1, y)->flags & WIDE)) {
            at(&next, w - 1, y)->flags = BROKEN;
            at(&next, w - 1, y)->g[0] = '\x01';
            at(&next, w - 1, y)->n = 1;
        }
    next.attr = vt->attr;
    free(vt->cells);
    *vt = next;
}

static void vt_free(Vt *vt) { free(vt->cells); vt->cells = NULL; }

static void broken(VCell *cell)
{
    cell->flags = BROKEN;
    cell->n = 1;
    cell->g[0] = '\x01';
}

/* Writing columns [lo, hi) orphans any wide glyph half outside them. */
static void unwide(Vt *vt, uint32_t lo, uint32_t hi)
{
    for (uint32_t c = lo; c < hi; ++c) {
        VCell *cell = at(vt, c, vt->y);
        if ((cell->flags & WIDE) && c + 1 >= hi && c + 1 < vt->w) broken(at(vt, c + 1, vt->y));
        if ((cell->flags & TAIL) && c == lo && c > 0) broken(at(vt, c - 1, vt->y));
    }
}

static void print_cluster(Vt *vt, ArgandByteView cluster)
{
    if (vt->wrap) fail(vt, "autowrap");
    uint32_t width = 1;
    if (cluster.count != 1 || (unsigned char)cluster.data[0] >= 0x80) {
        ArgandCellView view;
        if (argand_frame_cell(vt->frame, (ArgandCellPoint){(int32_t)vt->x, (int32_t)vt->y}, &view) != ARGAND_RESULT_OK ||
            view.lead.x != (int32_t)vt->x || view.lead.y != (int32_t)vt->y)
            fail(vt, "non-ASCII cluster away from a frame glyph lead");
        width = view.glyph_columns ? view.glyph_columns : 1;
    }
    if (vt->x + width > vt->w) fail(vt, "glyph past the right edge");
    if (cluster.count >= sizeof(vt->cells[0].g)) fail(vt, "cluster too long for the model");
    unwide(vt, vt->x, vt->x + width);
    VCell *lead = at(vt, vt->x, vt->y);
    *lead = (VCell){.n = (uint8_t)cluster.count, .flags = width == 2 ? WIDE : 0, .a = vt->attr};
    memcpy(lead->g, cluster.data, cluster.count);
    if (width == 2) *at(vt, vt->x + 1, vt->y) = (VCell){.flags = TAIL, .a = vt->attr};
    vt->x += width;
    if (vt->x == vt->w) {
        vt->x = vt->w - 1;
        vt->wrap = true;
    }
}

static void sgr(Vt *vt, const long *p, int n)
{
    if (!n) { vt->attr = (Attr){0}; return; }
    for (int i = 0; i < n; ++i) {
        const long v = p[i] < 0 ? 0 : p[i];
        if (v == 0) vt->attr = (Attr){0};
        else if (v == 1) vt->attr.extra |= 1;
        else if (v == 7) vt->attr.extra |= 2;
        else if ((v >= 30 && v <= 37) || (v >= 90 && v <= 97)) vt->attr.fk = 5, vt->attr.fv = (uint32_t)(v < 90 ? v - 30 : v - 90 + 8);
        else if ((v >= 40 && v <= 47) || (v >= 100 && v <= 107)) vt->attr.bk = 5, vt->attr.bv = (uint32_t)(v < 100 ? v - 40 : v - 100 + 8);
        else if (v == 39) vt->attr.fk = 0, vt->attr.fv = 0;
        else if (v == 49) vt->attr.bk = 0, vt->attr.bv = 0;
        else if ((v == 38 || v == 48) && i + 1 < n && p[i + 1] == 5 && i + 2 < n) {
            if (p[i + 2] < 0 || p[i + 2] > 255) fail(vt, "bad index");
            if (v == 38) vt->attr.fk = 5, vt->attr.fv = (uint32_t)p[i + 2];
            else vt->attr.bk = 5, vt->attr.bv = (uint32_t)p[i + 2];
            i += 2;
        } else if ((v == 38 || v == 48) && i + 1 < n && p[i + 1] == 2 && i + 4 < n) {
            for (int k = 2; k <= 4; ++k) if (p[i + k] < 0 || p[i + k] > 255) fail(vt, "bad rgb");
            const uint32_t rgb = (uint32_t)p[i + 2] << 16 | (uint32_t)p[i + 3] << 8 | (uint32_t)p[i + 4];
            if (v == 38) vt->attr.fk = 2, vt->attr.fv = rgb;
            else vt->attr.bk = 2, vt->attr.bv = rgb;
            i += 4;
        } else fail(vt, "unsupported SGR");
    }
}

static void vt_feed(Vt *vt, const char *data, size_t count)
{
    for (size_t i = 0; i < count;) {
        const unsigned char c = (unsigned char)data[i];
        if (c == 0x1b) {
            if (i + 1 >= count || data[i + 1] != '[') fail(vt, "escape other than CSI");
            i += 2;
            const bool private_mode = i < count && data[i] == '?';
            if (private_mode) ++i;
            long p[32];
            int n = 0;
            long value = -1;
            for (; i < count && ((data[i] >= '0' && data[i] <= '9') || data[i] == ';'); ++i) {
                if (data[i] == ';') {
                    if (n == 32) fail(vt, "too many parameters");
                    p[n++] = value;
                    value = -1;
                } else value = (value < 0 ? 0 : value * 10) + (data[i] - '0');
            }
            if (i >= count) fail(vt, "escape split across writes");
            if (value >= 0 || n) p[n++] = value;
            const char final = data[i++];
            if (private_mode) {
                if ((final == 'h' || final == 'l') && n == 1 && p[0] == 2026) continue;
                fail(vt, "unsupported private mode");
            }
            if (final == 'H') {
                const long row = n > 0 && p[0] > 0 ? p[0] : 1, col = n > 1 && p[1] > 0 ? p[1] : 1;
                vt->y = (uint32_t)(row > (long)vt->h ? vt->h : row) - 1;
                vt->x = (uint32_t)(col > (long)vt->w ? vt->w : col) - 1;
                vt->wrap = false;
            } else if (final == 'C') {
                const long move = n > 0 && p[0] > 0 ? p[0] : 1;
                vt->x = vt->x + (uint32_t)move >= vt->w ? vt->w - 1 : vt->x + (uint32_t)move;
                vt->wrap = false;
            } else if (final == 'm') {
                sgr(vt, p, n);
            } else if (final == 'J' && n == 1 && p[0] == 2) {
                for (size_t k = 0; k < (size_t)vt->w * vt->h; ++k)
                    vt->cells[k] = (VCell){.n = 1, .g = " ", .a = {.bk = vt->attr.bk, .bv = vt->attr.bv}};
            } else fail(vt, "unsupported control sequence");
        } else if (c == '\r') {
            vt->x = 0; vt->wrap = false; ++i;
        } else if (c == '\n') {
            if (vt->y + 1 >= vt->h) fail(vt, "scroll");
            ++vt->y; vt->wrap = false; ++i;
        } else if (c < 0x20 || c == 0x7f) {
            fail(vt, "unexpected control byte");
        } else {
            size_t end = i;
            while (end < count && (unsigned char)data[end] >= 0x20 && data[end] != 0x7f) ++end;
            ArgandGraphemeIterator iterator;
            CHECK(argand_grapheme_iterator_init(&iterator, (ArgandByteView){data + i, end - i}) == ARGAND_RESULT_OK);
            ArgandByteSpan span;
            bool available = true;
            for (;;) {
                CHECK(argand_grapheme_iterator_next(&iterator, &span, &available) == ARGAND_RESULT_OK);
                if (!available) break;
                print_cluster(vt, (ArgandByteView){data + i + span.begin, span.end - span.begin});
            }
            i = end;
        }
    }
}

/* Two colours no more than `allowed` levels apart in each channel; zero but in the test of the tolerance. */
static int allowed;
static bool same_color(uint8_t ak, uint32_t av, uint8_t bk, uint32_t bv)
{
    if (ak != bk) return false;
    if (av == bv) return true;
    if (ak != 2) return false;
    for (int shift = 0; shift < 24; shift += 8)
        if (abs((int)(av >> shift & 0xff) - (int)(bv >> shift & 0xff)) > allowed) return false;
    return true;
}

/* The foreground of a space is not seen, and need not be what it was asked to be. */
static bool same_look(const VCell *a, const VCell *b)
{
    return a->a.extra == b->a.extra && same_color(a->a.bk, a->a.bv, b->a.bk, b->a.bv) &&
           ((a->n == 1 && a->g[0] == ' ') || same_color(a->a.fk, a->a.fv, b->a.fk, b->a.fv));
}

static bool vt_equal(Vt *a, Vt *b, const char *label)
{
    if (a->w != b->w || a->h != b->h) {
        fprintf(stderr, "%s: model sizes differ\n", label);
        return false;
    }
    for (uint32_t y = 0; y < a->h; ++y)
        for (uint32_t x = 0; x < a->w; ++x) {
            const VCell *p = at(a, x, y), *q = at(b, x, y);
            if (p->flags != q->flags || p->n != q->n || memcmp(p->g, q->g, p->n) || !same_look(p, q)) {
                fprintf(stderr, "%s: cell %u,%u differs: '%.*s' flags %u attr %u:%06x/%u:%06x/%u vs "
                        "'%.*s' flags %u attr %u:%06x/%u:%06x/%u\n", label, x, y,
                        p->n, p->g, p->flags, p->a.fk, p->a.fv, p->a.bk, p->a.bv, p->a.extra,
                        q->n, q->g, q->flags, q->a.fk, q->a.fv, q->a.bk, q->a.bv, q->a.extra);
                return false;
            }
        }
    return true;
}

/* ---- capture sinks ---- */

typedef struct Capture {
    char *data;
    size_t count, capacity, calls;
    bool fail;              /* deliver a prefix then report a transport failure */
    Vt *partial;            /* where that prefix goes */
} Capture;

static ArgandResult capture(void *context, ArgandByteView bytes)
{
    Capture *c = context;
    ++c->calls;
    if (c->fail) {
        /* Cut at an escape so the model sees a whole prefix. */
        size_t cut = bytes.count / 2;
        while (cut && bytes.data[cut] != 0x1b) --cut;
        if (c->partial) vt_feed(c->partial, bytes.data, cut);
        return ARGAND_RESULT_TRANSPORT_FAILED;
    }
    if (c->count + bytes.count > c->capacity) {
        c->capacity = (c->count + bytes.count) * 2;
        c->data = realloc(c->data, c->capacity);
        CHECK(c->data);
    }
    memcpy(c->data + c->count, bytes.data, bytes.count);
    c->count += bytes.count;
    return ARGAND_RESULT_OK;
}

static void reset(Capture *c) { c->count = c->calls = 0; c->fail = false; c->partial = NULL; }

static bool contains(const Capture *c, const char *needle, size_t length)
{
    for (size_t i = 0; i + length <= c->count; ++i)
        if (!memcmp(c->data + i, needle, length)) return true;
    return false;
}

static bool equals(const Capture *c, ArgandByteView expected)
{
    if (c->count == expected.count && !memcmp(c->data, expected.data, c->count)) return true;
    fprintf(stderr, "got %zu bytes:", c->count);
    for (size_t i = 0; i < c->count; ++i)
        fprintf(stderr, (unsigned char)c->data[i] < 0x20 ? "\\x%02x" : "%c", (unsigned char)c->data[i]);
    fprintf(stderr, "\n");
    return false;
}

/* ---- fixtures ---- */

typedef struct Glyph { const char *text; uint8_t columns; } Glyph;
static const Glyph glyphs[] = {
    {"a", 1}, {"Z", 1}, {" ", 1}, {"#", 1}, {"\xe7\x95\x8c", 2}, {"\xe4\xb8\x96", 2},
    {"e\xcc\x81", 1}, {"\xcc\x81", 1}, {"\xcc\x80", 1},
    {"\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x9a\x80", 2}, {"\xf0\x9f\x87\xab", 2}, {"\xf0\x9f\x87\xab", 1},
    {"\xe1\x84\x80", 2}, {"\xea\xb0\x80", 2}, {"\xe1\x85\xa1", 1}, {"\xe2\xa0\xbf", 1}, {"\xe2\x96\x80", 1},
    {"\xc2\xa9", 1}, {"a", 2}, {"\xe7\x95\x8c", 1}, {"\xe2\x9d\xa4\xef\xb8\x8f", 2},
};
#define GLYPH_COUNT (sizeof(glyphs) / sizeof(glyphs[0]))
static const ArgandCellStyle styles[] = {
    {{230, 240, 255, 255}, {16, 24, 32, 255}}, {{255, 0, 0, 128}, {0, 128, 255, 64}},
    {{0, 255, 0, 255}, {0, 0, 0, 0}}, {{1, 2, 3, 0}, {200, 100, 50, 255}},
    {{250, 250, 0, 255}, {16, 24, 32, 255}}, {{230, 240, 255, 255}, {90, 10, 10, 255}},
};
#define STYLE_COUNT (sizeof(styles) / sizeof(styles[0]))

static ArgandResult put(ArgandFrame *frame, uint32_t x, uint32_t y, const char *text, uint8_t columns, ArgandCellStyle style)
{
    return argand_frame_set_glyph(frame, (ArgandCellPoint){(int32_t)x, (int32_t)y}, (ArgandByteView){text, strlen(text)},
                                  columns, style, 1);
}

static void mutate(ArgandFrame *frame, unsigned changes)
{
    const ArgandCellSize size = argand_frame_size(frame);
    for (unsigned i = 0; i < changes; ++i) {
        const uint32_t x = rnd(size.columns), y = rnd(size.rows);
        if (rnd(6) == 0) {
            (void)argand_frame_clear_glyph(frame, (ArgandCellPoint){(int32_t)x, (int32_t)y});
        } else {
            const Glyph *g = &glyphs[rnd(GLYPH_COUNT)];
            (void)put(frame, x, y, g->text, g->columns, styles[rnd(STYLE_COUNT)]);
        }
    }
}

static ArgandRgba palette_colors[ARGAND_XTERM256_COLORS];

static ArgandAnsiPresenter presenter_for(ArgandColorMode mode, int variant, Capture *sink)
{
    const ArgandTerminalCapabilities caps = {
        .color = mode, .interactive = true, .utf8 = variant != 1, .glyphs = variant != 2 ? ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE : 0,
        .width = variant == 2 ? (ArgandWidthPolicy){ARGAND_WIDTH_TWO, ARGAND_WIDTH_ONE} : (ArgandWidthPolicy){ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}};
    return (ArgandAnsiPresenter){.capabilities = caps, .matte = {10, 20, 30, 0},
                                 .palette = {palette_colors, ARGAND_XTERM256_COLORS}, .write = capture,
                                 .write_context = sink};
}

/* A full argand_ansi_present of `frame` on a screen of garbage. */
static void full_screen(const ArgandAnsiPresenter *presenter, const ArgandFrame *frame, Vt *out)
{
    Capture sink = {0};
    ArgandAnsiPresenter full = *presenter;
    full.write_context = &sink;
    CHECK(argand_ansi_present(&full, frame, NULL, 0) == ARGAND_RESULT_OK);
    const ArgandCellSize size = argand_frame_size(frame);
    vt_init(out, size.columns, size.rows);
    out->frame = frame;
    vt_feed(out, sink.data, sink.count);
    free(sink.data);
}

static void foreign_writer(Vt *vt)
{
    /* Another program moves the cursor, sets attributes and draws. */
    char bytes[64];
    const int n = snprintf(bytes, sizeof bytes, "\x1b[%u;%uH\x1b[1;7;38;5;9;48;2;1;2;3mZZ",
                           rnd(vt->h) + 1, rnd(vt->w > 2 ? vt->w - 2 : 1) + 1);
    vt_feed(vt, bytes, (size_t)n);
    vt->wrap = false;
    for (int i = 0; i < 4; ++i) garbage_cell(at(vt, rnd(vt->w), rnd(vt->h)), '\x04');
    if (vt->w >= 2) {
        const uint32_t x = rnd(vt->w - 1), y = rnd(vt->h);
        garbage_cell(at(vt, x, y), '\x05');
        at(vt, x, y)->flags = WIDE;
        *at(vt, x + 1, y) = (VCell){.flags = TAIL};
    }
}

static size_t area(const ArgandFrame *frame)
{
    const ArgandCellSize size = argand_frame_size(frame);
    return (size_t)size.columns * size.rows;
}

/* ---- the randomized equivalence ---- */

static void equivalence(ArgandColorMode mode, int variant, unsigned steps)
{
    Capture sink = {0};
    ArgandAnsiPresenter presenter = presenter_for(mode, variant, &sink);
    ArgandAnsiDiff *diff;
    CHECK(argand_ansi_diff_create(NULL, &diff) == ARGAND_RESULT_OK);
    ArgandFrame *frame;
    CHECK(argand_frame_create(NULL, (ArgandCellSize){24, 6}, &frame) == ARGAND_RESULT_OK);
    mutate(frame, 60);
    Vt screen;
    vt_init(&screen, 24, 6);
    bool repaint = true;
    size_t repaints = 0, quiet = 0, bytes = 0;
    for (unsigned step = 0; step < steps; ++step) {
        const uint32_t event = rnd(100);
        bool changed = repaint;
        if (event < 5) {
            const ArgandCellSize size = {2 + rnd(29), 1 + rnd(8)};
            const ArgandCellSize before = argand_frame_size(frame);
            CHECK(argand_frame_resize(frame, size) == ARGAND_RESULT_OK);
            vt_resize(&screen, size.columns, size.rows);
            changed = repaint = repaint || size.columns != before.columns || size.rows != before.rows;
            const uint32_t some = rnd(8);
            mutate(frame, some);
            changed = changed || some;                  /* The new size can be the old one. */
        } else if (event < 10) {
            foreign_writer(&screen);
            argand_ansi_diff_invalidate(diff);
            changed = repaint = true;
        } else if (event < 13) {
            argand_ansi_diff_invalidate(diff);
            changed = repaint = true;
        } else if (event < 15 && mode != ARGAND_COLOR_MONO) {
            presenter.matte.red = (uint8_t)(presenter.matte.red + 40);
            changed = repaint = true;
        } else if (event < 35) {
            /* nothing changes */
        } else {
            mutate(frame, 1 + rnd(12));
            changed = true;
        }
        const bool synchronized = rnd(2);
        const ArgandAnsiDiffStats before = argand_ansi_diff_stats(diff);
        reset(&sink);
        CHECK(argand_ansi_diff_present(diff, &presenter, frame, NULL, synchronized) == ARGAND_RESULT_OK);
        const ArgandAnsiDiffStats after = argand_ansi_diff_stats(diff);
        CHECK(sink.calls <= 1 && (sink.calls == 1) == (sink.count > 0));
        CHECK(!contains(&sink, "\x1b[2J", 4) && !contains(&sink, "\x1b[J", 3));
        CHECK(after.frames == before.frames + 1 && after.last_bytes == sink.count &&
              after.bytes == before.bytes + sink.count &&
              after.cells_changed == before.cells_changed + after.last_cells_changed);
        if (!changed) CHECK(sink.count == 0 && after.last_cells_changed == 0);
        if (repaint && area(frame)) {
            CHECK(after.last_cells_changed == area(frame));
            ++repaints;
        }
        if (sink.count && synchronized)
            CHECK(sink.count > 16 && !memcmp(sink.data, "\x1b[?2026h", 8) &&
                  !memcmp(sink.data + sink.count - 8, "\x1b[?2026l", 8));
        if (sink.count && !synchronized) CHECK(!contains(&sink, "\x1b[?2026", 7));
        quiet += sink.count == 0;
        bytes += sink.count;
        screen.frame = frame;
        vt_feed(&screen, sink.data, sink.count);
        screen.wrap = false;
        Vt full;
        full_screen(&presenter, frame, &full);
        if (!vt_equal(&full, &screen, "differential vs full")) {
            fprintf(stderr, "mode %d variant %d step %u event %u\n", mode, variant, step, event);
            exit(1);
        }
        vt_free(&full);
        repaint = area(frame) == 0 && repaint;
    }
    printf("equivalence mode %d variant %d: %u frames, %zu full repaints, %zu silent, %zu bytes\n",
           mode, variant, steps, repaints, quiet, bytes);
    vt_free(&screen);
    argand_frame_destroy(frame);
    argand_ansi_diff_destroy(diff);
    free(sink.data);
}

/* ---- the tolerance ---- */

/* A field of colours that drift a level now and then, as a sky does, with letters, half blocks and spaces on it. */
static void drift(ArgandFrame *frame, unsigned step)
{
    const ArgandCellSize size = argand_frame_size(frame);
    static const char *const marks[] = {"\xe2\x96\x80", "a", " ", "\xe2\x96\x80", "\xe2\x96\x84"};
    for (uint32_t y = 0; y < size.rows; ++y)
        for (uint32_t x = 0; x < size.columns; ++x) {
            const unsigned t = step * (1 + (x * 7 + y * 3) % 5) / 4 + x;
            const uint8_t r = (uint8_t)(20 + (t % 90 < 45 ? t % 90 : 90 - t % 90)), g = (uint8_t)(30 + t / 3 % 40), b = (uint8_t)(60 + y * 5);
            const ArgandCellStyle style = {{(uint8_t)(r + 90), (uint8_t)(g + 60), b, 255}, {r, g, (uint8_t)(b + step % 2), 255}};
            CHECK(put(frame, x, y, marks[(x + y) % 5], 1, style) == ARGAND_RESULT_OK);
        }
}

/* With the tree's damage the differ leaves the rows it does not touch; what it writes is what it writes without
 * damage, byte for byte, frame after frame: with changes inside the rectangles, a whole frame changed, a generation
 * missed, the same generation twice, wide glyphs, a tolerance, and after an invalidation. Damage that is not well
 * formed is refused. */
static void damaged(ArgandColorMode mode, uint8_t levels)
{
    enum { W = 40, H = 10 };
    Capture sinks[2] = {{0}, {0}};
    ArgandAnsiPresenter presenters[2] = {presenter_for(mode, 0, &sinks[0]), presenter_for(mode, 0, &sinks[1])};
    ArgandAnsiDiff *diffs[2];
    ArgandFrame *frame;
    CHECK(argand_frame_create(NULL, (ArgandCellSize){W, H}, &frame) == ARGAND_RESULT_OK);
    for (int i = 0; i < 2; ++i) {
        CHECK(argand_ansi_diff_create(NULL, &diffs[i]) == ARGAND_RESULT_OK);
        CHECK(argand_ansi_diff_set_tolerance(diffs[i], levels) == ARGAND_RESULT_OK);
    }
    static const char *const marks[] = {"a", "\xe2\x96\x80", " ", "\xe2\xa0\x81", "\xe4\xb8\x96", "#"};
    uint32_t seed = 12345u + mode * 7u + levels;
    uint64_t generation = 0;
    uint64_t kept = 0;
    for (unsigned step = 0; step < 300; ++step) {
        ArgandCellRect rects[ARGAND_DAMAGE_RECTS];
        ArgandDamageView damage = {.generation = ++generation, .reason = ARGAND_DAMAGE_PARTIAL, .rects = rects};
        if (step == 0 || step % 50 == 25) damage.reason = step ? ARGAND_DAMAGE_LAYOUT : ARGAND_DAMAGE_FIRST;
        if (step % 61 == 30) damage.generation = ++generation;           /* a generation missed */
        if (step % 47 == 20) damage.generation = --generation;           /* the same one again */
        if (step == 150) argand_ansi_diff_invalidate(diffs[0]);
        if (damage.reason == ARGAND_DAMAGE_PARTIAL) {
            seed = seed * 1103515245u + 12345u;
            damage.count = (seed >> 16) % 4;
            for (size_t r = 0; r < damage.count; ++r) {
                seed = seed * 1103515245u + 12345u;
                /* Rectangles of their own rows, so they do not overlap. */
                const uint32_t y = (uint32_t)(r * 3 + (seed >> 20) % 2), x = (seed >> 8) % (W - 6), w = 2 + (seed >> 12) % 5;
                rects[r] = (ArgandCellRect){{(int32_t)x, (int32_t)y}, {w, 1 + (seed >> 24) % 2}};
            }
        }
        for (uint32_t y = 0; y < H; ++y)
            for (uint32_t x = 0; x < W; ++x) {
                bool inside = damage.reason != ARGAND_DAMAGE_PARTIAL;
                for (size_t r = 0; r < damage.count; ++r)
                    inside = inside || (x >= (uint32_t)rects[r].origin.x && x < rects[r].origin.x + rects[r].size.columns &&
                                        y >= (uint32_t)rects[r].origin.y && y < rects[r].origin.y + rects[r].size.rows);
                if (!inside) continue;
                if (damage.reason == ARGAND_DAMAGE_PARTIAL) {
                    /* A wide glyph stays as it is: either half of it may lie outside the rectangle. */
                    ArgandCellView view;
                    CHECK(argand_frame_cell(frame, (ArgandCellPoint){(int32_t)x, (int32_t)y}, &view) == ARGAND_RESULT_OK);
                    if (view.glyph_columns == 2 || view.lead.x != (int32_t)x) continue;
                }
                seed = seed * 1103515245u + 12345u;
                const unsigned pick = (seed >> 16) % 6;
                const bool wide = pick == 4 && x + 1 < W && !(damage.reason == ARGAND_DAMAGE_PARTIAL);
                const uint8_t r8 = (uint8_t)(seed >> 8), g8 = (uint8_t)(seed >> 3);
                const ArgandCellStyle style = {{(uint8_t)(r8 | 128), g8, 200, 255}, {(uint8_t)(r8 / 4), (uint8_t)(g8 / 4), 40, 255}};
                CHECK(put(frame, x, y, wide ? marks[4] : marks[pick == 4 ? 0 : pick], wide ? 2 : 1, style) == ARGAND_RESULT_OK);
                if (wide) ++x;
            }
        for (int i = 0; i < 2; ++i) {
            reset(&sinks[i]);
            CHECK(argand_ansi_diff_present(diffs[i], &presenters[i], frame, i ? NULL : &damage, true) == ARGAND_RESULT_OK);
        }
        if (step == 150) {   /* the second differ forgets too, so both repaint */
            reset(&sinks[1]);
            argand_ansi_diff_invalidate(diffs[1]);
            argand_ansi_diff_invalidate(diffs[0]);
            for (int i = 0; i < 2; ++i) {
                reset(&sinks[i]);
                CHECK(argand_ansi_diff_present(diffs[i], &presenters[i], frame, i ? NULL : &damage, true) == ARGAND_RESULT_OK);
            }
            CHECK(argand_ansi_diff_stats(diffs[0]).last_rows_kept == 0);
        }
        if (sinks[0].count != sinks[1].count || memcmp(sinks[0].data, sinks[1].data, sinks[0].count)) {
            fprintf(stderr, "damage step %u: %zu bytes with damage and %zu without\n", step, sinks[0].count, sinks[1].count);
            exit(1);
        }
        CHECK(argand_ansi_diff_held(diffs[0]) == argand_ansi_diff_held(diffs[1]));
        const ArgandAnsiDiffStats with = argand_ansi_diff_stats(diffs[0]);
        if (damage.reason != ARGAND_DAMAGE_PARTIAL || step % 61 == 30 || step % 47 == 20) CHECK(with.last_rows_kept == 0);
        kept += with.last_rows_kept;
    }
    CHECK(kept > 0 && argand_ansi_diff_stats(diffs[0]).rows_kept == kept && argand_ansi_diff_stats(diffs[1]).rows_kept == 0);
    /* Damage that is not well formed. */
    const ArgandDamageView bad[] = {{.generation = generation + 1, .reason = (ArgandDamageReason)(ARGAND_DAMAGE_GAP + 1)},
                                    {.generation = generation + 1, .count = ARGAND_DAMAGE_RECTS + 1, .rects = NULL},
                                    {.generation = generation + 1, .count = 1, .rects = NULL}};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i)
        CHECK(argand_ansi_diff_present(diffs[0], &presenters[0], frame, &bad[i], true) == ARGAND_RESULT_INVALID_ARGUMENT);
    printf("damage mode %d, %u levels: %llu rows kept, output the same as without damage\n", mode, levels, (unsigned long long)kept);
    for (int i = 0; i < 2; ++i) {
        argand_ansi_diff_destroy(diffs[i]);
        free(sinks[i].data);
    }
    argand_frame_destroy(frame);
}

/* Columns that do not show the frame's own colours. */
static size_t columns_off(Vt *screen, Vt *full)
{
    size_t off = 0;
    allowed = 0;
    for (uint32_t y = 0; y < screen->h; ++y)
        for (uint32_t x = 0; x < screen->w; ++x) off += !same_look(at(screen, x, y), at(full, x, y));
    return off;
}

static void tolerance(ArgandColorMode mode, uint8_t levels)
{
    Capture sinks[2] = {{0}, {0}};
    ArgandAnsiPresenter presenters[2] = {presenter_for(mode, 0, &sinks[0]), presenter_for(mode, 0, &sinks[1])};
    ArgandAnsiDiff *diffs[2];
    ArgandFrame *frame;
    Vt screens[2], full;
    size_t bytes[2] = {0, 0}, most_held = 0;
    CHECK(argand_frame_create(NULL, (ArgandCellSize){48, 8}, &frame) == ARGAND_RESULT_OK);
    for (int i = 0; i < 2; ++i) {
        CHECK(argand_ansi_diff_create(NULL, &diffs[i]) == ARGAND_RESULT_OK);
        vt_init(&screens[i], 48, 8);
    }
    CHECK(argand_ansi_diff_set_tolerance(diffs[1], levels) == ARGAND_RESULT_OK && argand_ansi_diff_held(diffs[1]) == 0);
    for (unsigned step = 0; step < 400; ++step) {
        drift(frame, step);
        if (step == 200) {
            argand_ansi_diff_invalidate(diffs[1]);
            CHECK(argand_ansi_diff_held(diffs[1]) == 0);
        }
        full_screen(&presenters[0], frame, &full);
        for (int i = 0; i < 2; ++i) {
            reset(&sinks[i]);
            CHECK(argand_ansi_diff_present(diffs[i], &presenters[i], frame, NULL, true) == ARGAND_RESULT_OK);
            screens[i].frame = frame;
            vt_feed(&screens[i], sinks[i].data, sinks[i].count);
            screens[i].wrap = false;
            bytes[i] += sinks[i].count;
            /* However long it goes on, no colour is further off than was allowed. */
            allowed = i ? levels : 0;
            if (!vt_equal(&full, &screens[i], i ? "within the tolerance" : "exactly")) exit(1);
            const size_t off = columns_off(&screens[i], &full);
            if (argand_ansi_diff_held(diffs[i]) != off) {
                fprintf(stderr, "step %u: %zu columns are said to be off and %zu are\n", step, argand_ansi_diff_held(diffs[i]), off);
                exit(1);
            }
            if (i && off > most_held) most_held = off;
        }
        vt_free(&full);
    }
    /* Without it the same frame is put right, and then there is nothing to do. */
    const size_t held = argand_ansi_diff_held(diffs[1]);
    CHECK(argand_ansi_diff_set_tolerance(diffs[1], 0) == ARGAND_RESULT_OK);
    reset(&sinks[1]);
    CHECK(argand_ansi_diff_present(diffs[1], &presenters[1], frame, NULL, true) == ARGAND_RESULT_OK);
    CHECK((sinks[1].count > 0) == (held > 0) && argand_ansi_diff_stats(diffs[1]).last_cells_changed == held);
    vt_feed(&screens[1], sinks[1].data, sinks[1].count);
    full_screen(&presenters[0], frame, &full);
    CHECK(vt_equal(&full, &screens[1], "put right") && argand_ansi_diff_held(diffs[1]) == 0);
    reset(&sinks[1]);
    CHECK(argand_ansi_diff_present(diffs[1], &presenters[1], frame, NULL, true) == ARGAND_RESULT_OK && sinks[1].count == 0);
    /* Only truecolor has levels to be near in. */
    if (mode == ARGAND_COLOR_TRUECOLOR) CHECK(most_held > 0 && bytes[1] * 10 < bytes[0] * 6);
    else CHECK(most_held == 0 && bytes[1] >= bytes[0]);
    CHECK(argand_ansi_diff_set_tolerance(diffs[0], ARGAND_ANSI_TOLERANCE_LIMIT + 1) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_ansi_diff_set_tolerance(NULL, 1) == ARGAND_RESULT_INVALID_ARGUMENT && argand_ansi_diff_held(NULL) == 0);
    printf("tolerance mode %d, %u levels: %zu bytes where exact colours take %zu, at most %zu of 384 columns off\n", mode, levels, bytes[1],
           bytes[0], most_held);
    vt_free(&full);
    for (int i = 0; i < 2; ++i) {
        vt_free(&screens[i]);
        argand_ansi_diff_destroy(diffs[i]);
        free(sinks[i].data);
    }
    argand_frame_destroy(frame);
}

/* ---- explicit cases ---- */

typedef struct Fixture {
    Capture sink;
    ArgandAnsiPresenter presenter;
    ArgandAnsiDiff *diff;
    ArgandFrame *frame;
    Vt screen;
} Fixture;

static void fixture(Fixture *f, ArgandColorMode mode, uint32_t columns, uint32_t rows, const char *row0)
{
    memset(f, 0, sizeof(*f));
    f->presenter = presenter_for(mode, 0, &f->sink);
    CHECK(argand_ansi_diff_create(NULL, &f->diff) == ARGAND_RESULT_OK);
    CHECK(argand_frame_create(NULL, (ArgandCellSize){columns, rows}, &f->frame) == ARGAND_RESULT_OK);
    for (uint32_t x = 0; row0 && row0[x]; ++x) {
        const char glyph[2] = {row0[x], 0};
        CHECK(put(f->frame, x, 0, glyph, 1, styles[0]) == ARGAND_RESULT_OK);
    }
    vt_init(&f->screen, columns, rows);
}

/* Present, feed the model, compare with a full present, return the bytes in sink. */
static void step(Fixture *f)
{
    reset(&f->sink);
    CHECK(argand_ansi_diff_present(f->diff, &f->presenter, f->frame, NULL, false) == ARGAND_RESULT_OK);
    f->screen.frame = f->frame;
    vt_feed(&f->screen, f->sink.data, f->sink.count);
    f->screen.wrap = false;
    Vt full;
    full_screen(&f->presenter, f->frame, &full);
    CHECK(vt_equal(&full, &f->screen, "explicit case"));
    vt_free(&full);
}

static void release_fixture(Fixture *f)
{
    vt_free(&f->screen);
    argand_frame_destroy(f->frame);
    argand_ansi_diff_destroy(f->diff);
    free(f->sink.data);
}

static void wide_glyphs(void)
{
    Fixture f;
    /* ab界cd */
    fixture(&f, ARGAND_COLOR_TRUECOLOR, 8, 1, "ab");
    CHECK(put(f.frame, 2, 0, "\xe7\x95\x8c", 2, styles[0]) == ARGAND_RESULT_OK);
    CHECK(put(f.frame, 4, 0, "c", 1, styles[0]) == ARGAND_RESULT_OK);
    CHECK(put(f.frame, 5, 0, "d", 1, styles[0]) == ARGAND_RESULT_OK);
    CHECK(put(f.frame, 6, 0, "e", 1, styles[0]) == ARGAND_RESULT_OK);
    CHECK(put(f.frame, 7, 0, "f", 1, styles[0]) == ARGAND_RESULT_OK);
    step(&f);
    CHECK(f.sink.count && contains(&f.sink, "\x1b[0m", 4));
    /* A changed wide glyph is rewritten whole, from its first column. */
    CHECK(put(f.frame, 2, 0, "\xe4\xb8\x96", 2, styles[0]) == ARGAND_RESULT_OK);
    step(&f);
    CHECK(equals(&f.sink, BYTES("\x1b[1;3H\xe4\xb8\x96")));
    CHECK(argand_ansi_diff_stats(f.diff).last_cells_changed == 2);
    /* A style change of the glyph rewrites both columns too. */
    CHECK(put(f.frame, 2, 0, "\xe4\xb8\x96", 2, styles[4]) == ARGAND_RESULT_OK);
    step(&f);
    CHECK(equals(&f.sink, BYTES("\x1b[1;3H\x1b[38;2;250;250;0m\xe4\xb8\x96")));
    /* A narrow glyph on the second half removes the wide glyph; the first half is repaired. */
    CHECK(argand_frame_clear_glyph(f.frame, (ArgandCellPoint){3, 0}) == ARGAND_RESULT_OK);
    CHECK(put(f.frame, 3, 0, "x", 1, styles[4]) == ARGAND_RESULT_OK);
    step(&f);
    CHECK(f.sink.count > 7 && !memcmp(f.sink.data, "\x1b[1;3H", 6));
    CHECK(argand_ansi_diff_stats(f.diff).last_cells_changed == 2);
    /* A wide glyph replaced by two narrow cells writes both columns. */
    CHECK(put(f.frame, 2, 0, "\xe7\x95\x8c", 2, styles[0]) == ARGAND_RESULT_OK);
    step(&f);
    CHECK(put(f.frame, 2, 0, "p", 1, styles[0]) == ARGAND_RESULT_OK);
    CHECK(put(f.frame, 3, 0, "q", 1, styles[0]) == ARGAND_RESULT_OK);
    step(&f);
    CHECK(equals(&f.sink, BYTES("\x1b[1;3Hpq")));
    /* A wide glyph moved one column right: its old first column and the
     * whole new glyph, which covers the cell it displaced, are rewritten. */
    CHECK(put(f.frame, 1, 0, "\xe7\x95\x8c", 2, styles[0]) == ARGAND_RESULT_OK);
    step(&f);
    CHECK(argand_frame_clear_glyph(f.frame, (ArgandCellPoint){1, 0}) == ARGAND_RESULT_OK);
    CHECK(put(f.frame, 2, 0, "\xe7\x95\x8c", 2, styles[0]) == ARGAND_RESULT_OK);
    step(&f);
    CHECK(f.sink.count && !memcmp(f.sink.data, "\x1b[1;2H", 6));
    CHECK(argand_ansi_diff_stats(f.diff).last_cells_changed == 3);
    release_fixture(&f);

    /* The model is not vacuous: overwriting only the second half leaves the
     * first half broken, which a full present never shows. */
    fixture(&f, ARGAND_COLOR_MONO, 4, 1, NULL);
    CHECK(put(f.frame, 0, 0, "\xe7\x95\x8c", 2, styles[0]) == ARGAND_RESULT_OK);
    step(&f);
    f.screen.frame = f.frame;
    vt_feed(&f.screen, "\x1b[1;2Hx", 7);
    CHECK(at(&f.screen, 0, 0)->flags == BROKEN);
    release_fixture(&f);
}

static void relative_moves(void)
{
    Fixture f;
    fixture(&f, ARGAND_COLOR_TRUECOLOR, 20, 2, "abcdefghijklmnopqrst");
    for (uint32_t x = 0; x < 20; ++x) CHECK(put(f.frame, x, 1, "-", 1, styles[0]) == ARGAND_RESULT_OK);
    step(&f);
    step(&f);
    CHECK(f.sink.count == 0 && f.sink.calls == 0 && argand_ansi_diff_stats(f.diff).last_bytes == 0);
    /* A one-cell unchanged gap in the same colours is rewritten rather than skipped. */
    CHECK(put(f.frame, 0, 0, "X", 1, styles[0]) == ARGAND_RESULT_OK);
    CHECK(put(f.frame, 2, 0, "Z", 1, styles[0]) == ARGAND_RESULT_OK);
    step(&f);
    CHECK(equals(&f.sink, BYTES("\x1b[1HXbZ")));
    CHECK(argand_ansi_diff_stats(f.diff).last_cells_changed == 2 && argand_ansi_diff_stats(f.diff).runs > 0);
    /* A long gap is skipped with CUF; the next row is reached with CR LF. */
    CHECK(put(f.frame, 3, 0, "Q", 1, styles[0]) == ARGAND_RESULT_OK);
    CHECK(put(f.frame, 13, 0, "R", 1, styles[0]) == ARGAND_RESULT_OK);
    CHECK(put(f.frame, 1, 1, "S", 1, styles[0]) == ARGAND_RESULT_OK);
    step(&f);
    CHECK(equals(&f.sink, BYTES("\x1b[1;4HQ\x1b[9CR\r\n\x1b[CS")));
    /* Only the background changes: only the background is set. */
    const ArgandCellStyle shaded = {styles[0].foreground, {90, 10, 10, 255}};
    CHECK(put(f.frame, 5, 1, "-", 1, shaded) == ARGAND_RESULT_OK);
    step(&f);
    CHECK(equals(&f.sink, BYTES("\x1b[2;6H\x1b[48;2;90;10;10m-")));
    /* Attributes stay set across frames: the next change in that colour needs no SGR. */
    CHECK(put(f.frame, 7, 1, "-", 1, shaded) == ARGAND_RESULT_OK);
    step(&f);
    CHECK(equals(&f.sink, BYTES("\x1b[2;8H-")));
    /* Invalidation forgets the attributes and repaints in place. */
    argand_ansi_diff_invalidate(f.diff);
    step(&f);
    CHECK(f.sink.count > 40 && !memcmp(f.sink.data, "\x1b[1H\x1b[0m\x1b[38;2;", 15));
    CHECK(argand_ansi_diff_stats(f.diff).last_cells_changed == 40);
    release_fixture(&f);
}

static void mono_after_foreign_attributes(void)
{
    Fixture f;
    fixture(&f, ARGAND_COLOR_MONO, 6, 2, "mono");
    step(&f);
    CHECK(!contains(&f.sink, "38;", 3) && !contains(&f.sink, "48;", 3));
    f.screen.frame = f.frame;
    vt_feed(&f.screen, "\x1b[2;2H\x1b[1;7;38;5;9mQQ", 20);
    argand_ansi_diff_invalidate(f.diff);
    reset(&f.sink);
    CHECK(argand_ansi_diff_present(f.diff, &f.presenter, f.frame, NULL, true) == ARGAND_RESULT_OK);
    CHECK(f.sink.count > 20 && !memcmp(f.sink.data, "\x1b[?2026h\x1b[1H\x1b[0m", 16));
    vt_feed(&f.screen, f.sink.data, f.sink.count);
    Vt full;
    full_screen(&f.presenter, f.frame, &full);
    CHECK(vt_equal(&full, &f.screen, "mono after foreign attributes"));
    vt_free(&full);
    release_fixture(&f);
}

typedef struct Budget { long allow; size_t live; } Budget;   /* allow < 0: unlimited */

static void *budget_allocate(void *context, size_t size, size_t alignment)
{
    (void)alignment;
    Budget *b = context;
    if (b->allow == 0) return NULL;
    if (b->allow > 0) --b->allow;
    void *block = malloc(size);
    if (block) ++b->live;
    return block;
}

static void budget_release(void *context, void *address, size_t size, size_t alignment)
{
    (void)size;
    (void)alignment;
    Budget *b = context;
    --b->live;
    free(address);
}

static void failures(void)
{
    Budget budget = {-1, 0};
    const ArgandAllocator allocator = {.context = &budget, .allocate = budget_allocate, .release = budget_release};
    size_t failed = 0;
    for (long allow = 0; allow < 12; ++allow) {
        Fixture f;
        fixture(&f, ARGAND_COLOR_INDEXED, 6, 2, "abc");
        argand_ansi_diff_destroy(f.diff);
        CHECK(argand_ansi_diff_create(&allocator, &f.diff) == ARGAND_RESULT_OK);
        step(&f);
        mutate(f.frame, 4);
        step(&f);
        /* Grow: the grid, the glyph pool and the output buffer all have to grow. */
        CHECK(argand_frame_resize(f.frame, (ArgandCellSize){200, 30}) == ARGAND_RESULT_OK);
        vt_resize(&f.screen, 200, 30);
        for (uint32_t y = 0; y < 30; ++y)
            for (uint32_t x = 0; x < 200; x += 2) (void)put(f.frame, x, y, "\xe7\x95\x8c", 2, styles[y % STYLE_COUNT]);
        const ArgandAnsiDiffStats before = argand_ansi_diff_stats(f.diff);
        budget.allow = allow;
        reset(&f.sink);
        const ArgandResult result = argand_ansi_diff_present(f.diff, &f.presenter, f.frame, NULL, true);
        budget.allow = -1;
        if (result != ARGAND_RESULT_OK) {
            ++failed;
            CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED && f.sink.calls == 0);
            const ArgandAnsiDiffStats after = argand_ansi_diff_stats(f.diff);
            CHECK(!memcmp(&before, &after, sizeof before));
            step(&f);
        } else {
            f.screen.frame = f.frame;
            vt_feed(&f.screen, f.sink.data, f.sink.count);
            f.screen.wrap = false;
        }
        CHECK(argand_ansi_diff_stats(f.diff).last_cells_changed == 6000);
        step(&f);
        CHECK(f.sink.count == 0);
        release_fixture(&f);
        CHECK(budget.live == 0);
    }
    CHECK(failed >= 3);

    /* A transport failure after a partial write: the next present repaints in full. */
    Fixture f;
    fixture(&f, ARGAND_COLOR_TRUECOLOR, 12, 3, "partial");
    step(&f);
    mutate(f.frame, 20);
    const ArgandAnsiDiffStats before = argand_ansi_diff_stats(f.diff);
    reset(&f.sink);
    f.sink.fail = true;
    f.sink.partial = &f.screen;
    f.screen.frame = f.frame;
    CHECK(argand_ansi_diff_present(f.diff, &f.presenter, f.frame, NULL, false) == ARGAND_RESULT_TRANSPORT_FAILED);
    const ArgandAnsiDiffStats after = argand_ansi_diff_stats(f.diff);
    CHECK(!memcmp(&before, &after, sizeof before));
    f.screen.wrap = false;
    step(&f);
    CHECK(argand_ansi_diff_stats(f.diff).last_cells_changed == 36);
    CHECK(f.sink.count > 4 && !memcmp(f.sink.data, "\x1b[1H\x1b[0m", 8));
    release_fixture(&f);
    printf("failures: %zu of 12 allocation budgets failed cleanly; transport failure repainted in full\n", failed);
}

static void arguments_and_plain_rows(void)
{
    ArgandAnsiDiff *diff;
    CHECK(argand_ansi_diff_create(NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    const ArgandAllocator half = {.allocate = budget_allocate};
    CHECK(argand_ansi_diff_create(&half, &diff) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_ansi_diff_create(NULL, &diff) == ARGAND_RESULT_OK);
    const ArgandAnsiDiffStats zero = argand_ansi_diff_stats(NULL);
    CHECK(!zero.frames && !zero.bytes);
    argand_ansi_diff_invalidate(NULL);
    argand_ansi_diff_destroy(NULL);
    Capture sink = {0};
    ArgandAnsiPresenter presenter = presenter_for(ARGAND_COLOR_TRUECOLOR, 0, &sink);
    ArgandFrame *frame;
    CHECK(argand_frame_create(NULL, (ArgandCellSize){5, 2}, &frame) == ARGAND_RESULT_OK);
    mutate(frame, 6);
    CHECK(argand_ansi_diff_present(NULL, &presenter, frame, NULL, false) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_ansi_diff_present(diff, NULL, frame, NULL, false) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_ansi_diff_present(diff, &presenter, NULL, NULL, false) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandAnsiPresenter bad = presenter;
    bad.capabilities.color = ARGAND_COLOR_INDEXED;
    bad.palette = (ArgandPaletteView){.colors = NULL, .count = 2};
    CHECK(argand_ansi_diff_present(diff, &bad, frame, NULL, false) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(sink.calls == 0 && argand_ansi_diff_stats(diff).frames == 0);
    /* No palette at all is the reference xterm palette. */
    ArgandAnsiDiff *stock_diff;
    CHECK(argand_ansi_diff_create(NULL, &stock_diff) == ARGAND_RESULT_OK);
    Capture stock_sink = {0};
    ArgandAnsiPresenter stock = bad;
    stock.palette = (ArgandPaletteView){0};
    stock.write_context = &stock_sink;
    CHECK(argand_ansi_diff_present(stock_diff, &stock, frame, NULL, false) == ARGAND_RESULT_OK && stock_sink.calls > 0);
    argand_ansi_diff_destroy(stock_diff);
    free(stock_sink.data);

    /* Noninteractive: argand_ansi_present's plain rows, in one write, never bracketed. */
    presenter.capabilities.interactive = false;
    Capture expected = {0};
    ArgandAnsiPresenter reference = presenter;
    reference.write_context = &expected;
    CHECK(argand_ansi_present(&reference, frame, NULL, 0) == ARGAND_RESULT_OK);
    CHECK(argand_ansi_diff_present(diff, &presenter, frame, NULL, true) == ARGAND_RESULT_OK);
    CHECK(sink.calls == 1 && sink.count == expected.count && !memcmp(sink.data, expected.data, sink.count));
    CHECK(!contains(&sink, "\x1b", 1));

    /* An empty frame writes nothing. */
    presenter.capabilities.interactive = true;
    CHECK(argand_frame_resize(frame, (ArgandCellSize){0, 3}) == ARGAND_RESULT_OK);
    reset(&sink);
    CHECK(argand_ansi_diff_present(diff, &presenter, frame, NULL, true) == ARGAND_RESULT_OK && sink.calls == 0);
    argand_frame_destroy(frame);
    argand_ansi_diff_destroy(diff);
    free(sink.data);
    free(expected.data);
}

/* The presenter's ASCII shortcut assumes every printable byte measures as
 * one column of text and stands alone next to a space. */
static void ascii_assumption(void)
{
    const ArgandWidthPolicy policies[] = {{ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, {ARGAND_WIDTH_TWO, ARGAND_WIDTH_ONE}};
    for (int c = 0x20; c < 0x7f; ++c)
        for (int p = 0; p < 2; ++p) {
            const char glyph[3] = {(char)c, ' ', 0};
            ArgandGlyphMetrics metrics;
            CHECK(argand_glyph_measure((ArgandByteView){glyph, 1}, policies[p], &metrics) == ARGAND_RESULT_OK);
            CHECK(metrics.presentation == ARGAND_GLYPH_PRESENTATION_TEXT && metrics.columns == 1);
            ArgandGraphemeIterator iterator;
            ArgandByteSpan span;
            bool available;
            CHECK(argand_grapheme_iterator_init(&iterator, (ArgandByteView){glyph, 2}) == ARGAND_RESULT_OK);
            CHECK(argand_grapheme_iterator_next(&iterator, &span, &available) == ARGAND_RESULT_OK && available &&
                  span.begin == 0 && span.end == 1);
        }
}

int main(void)
{
    CHECK(argand_xterm256_palette(palette_colors, ARGAND_XTERM256_COLORS) == ARGAND_RESULT_OK);
    ascii_assumption();
    arguments_and_plain_rows();
    wide_glyphs();
    relative_moves();
    mono_after_foreign_attributes();
    failures();
    equivalence(ARGAND_COLOR_TRUECOLOR, 0, 400);
    equivalence(ARGAND_COLOR_INDEXED, 0, 400);
    equivalence(ARGAND_COLOR_SIXTEEN, 0, 400);
    equivalence(ARGAND_COLOR_MONO, 0, 400);
    equivalence(ARGAND_COLOR_TRUECOLOR, 1, 300);
    equivalence(ARGAND_COLOR_INDEXED, 2, 300);
    tolerance(ARGAND_COLOR_TRUECOLOR, 1);
    tolerance(ARGAND_COLOR_TRUECOLOR, ARGAND_ANSI_TOLERANCE_LIMIT);
    tolerance(ARGAND_COLOR_INDEXED, ARGAND_ANSI_TOLERANCE_LIMIT);
    tolerance(ARGAND_COLOR_SIXTEEN, ARGAND_ANSI_TOLERANCE_LIMIT);
    damaged(ARGAND_COLOR_TRUECOLOR, 0);
    damaged(ARGAND_COLOR_TRUECOLOR, 2);
    damaged(ARGAND_COLOR_INDEXED, 0);
    damaged(ARGAND_COLOR_SIXTEEN, 0);
    damaged(ARGAND_COLOR_MONO, 0);
    printf("present_diff: PASS\n");
    return 0;
}
