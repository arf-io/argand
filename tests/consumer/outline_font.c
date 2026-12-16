/* TrueType fonts built in the test: cmap, metrics, kerning, simple and
 * composite glyphs drawn with coverage onto a canvas, and malformed fonts
 * (every truncation, bit flips, loca order, cmap overrun, a component
 * cycle, CFF) and allocation failure. */
#include <argand/outline_font.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

typedef struct Buffer { unsigned char data[4096]; size_t count; } Buffer;
static void w8(Buffer *b, unsigned v) { b->data[b->count++] = (unsigned char)v; }
static void w16(Buffer *b, unsigned v) { w8(b, v >> 8); w8(b, v); }
static void w32(Buffer *b, uint32_t v) { w16(b, v >> 16); w16(b, v & 0xffff); }
static void pad(Buffer *b) { while (b->count % 4) w8(b, 0); }

/* Glyph 1: square 100..600 x 0..700. Glyph 2: a ring with quadratic
 * curves, outer and inner contours. Glyph 3: composite of glyph 1 twice,
 * the second offset by 700 and scaled by 0.5. */
static void glyphs(Buffer *glyf, uint32_t loca[6], bool cycle)
{
    loca[0] = loca[1] = 0;
    /* Square: 4 on-curve points, flags 1 each, x and y as words. */
    w16(glyf, 1); w16(glyf, 100); w16(glyf, 0); w16(glyf, 600); w16(glyf, 700);
    w16(glyf, 3); w16(glyf, 0);
    for (int i = 0; i < 4; ++i) w8(glyf, 1);
    const int xs[] = {100, 100, 600, 600}, ys[] = {0, 700, 700, 0};
    int px = 0, py = 0;
    for (int i = 0; i < 4; ++i) { w16(glyf, (unsigned)(xs[i] - px) & 0xffff); px = xs[i]; }
    for (int i = 0; i < 4; ++i) { w16(glyf, (unsigned)(ys[i] - py) & 0xffff); py = ys[i]; }
    pad(glyf);
    loca[2] = (uint32_t)glyf->count;
    /* Ring: outer diamond of off-curve points (a circle-ish), inner square. */
    w16(glyf, 2); w16(glyf, 0); w16(glyf, 0); w16(glyf, 800); w16(glyf, 800);
    w16(glyf, 3); w16(glyf, 7); w16(glyf, 0);
    const int rx[] = {0, 0, 800, 800, 300, 500, 500, 300}, ry[] = {0, 800, 800, 0, 300, 300, 500, 500};
    const int on[] = {0, 0, 0, 0, 1, 1, 1, 1};
    for (int i = 0; i < 8; ++i) w8(glyf, (unsigned)on[i]);
    px = py = 0;
    for (int i = 0; i < 8; ++i) { w16(glyf, (unsigned)(rx[i] - px) & 0xffff); px = rx[i]; }
    for (int i = 0; i < 8; ++i) { w16(glyf, (unsigned)(ry[i] - py) & 0xffff); py = ry[i]; }
    pad(glyf);
    loca[3] = (uint32_t)glyf->count;
    w16(glyf, 0xffff); w16(glyf, 0); w16(glyf, 0); w16(glyf, 1000); w16(glyf, 700);
    w16(glyf, 0x0020 | 0x0002 | 0x0001); w16(glyf, cycle ? 3 : 1); w16(glyf, 0); w16(glyf, 0);
    w16(glyf, 0x0008 | 0x0002 | 0x0001); w16(glyf, 1); w16(glyf, 700); w16(glyf, 0); w16(glyf, 0x2000);
    pad(glyf);
    loca[4] = (uint32_t)glyf->count;
    /* Glyph 4: the square, then the ring placed by point matching: the
     * ring's point 0 (its (0, 0) corner) meets the square's point 2
     * (600, 700). */
    w16(glyf, 0xffff); w16(glyf, 0); w16(glyf, 0); w16(glyf, 1400); w16(glyf, 1500);
    w16(glyf, 0x0020 | 0x0002); w16(glyf, 1); w8(glyf, 0); w8(glyf, 0);
    w16(glyf, 0x0000); w16(glyf, 2); w8(glyf, 2); w8(glyf, 0);
    pad(glyf);
    loca[5] = (uint32_t)glyf->count;
}

static Buffer build(bool cycle, bool backwards_loca)
{
    Buffer tables[8] = {{{0}, 0}};
    static const char *const tags[8] = {"cmap", "glyf", "head", "hhea", "hmtx", "kern", "loca", "maxp"};
    Buffer *cmap = &tables[0], *glyf = &tables[1], *head = &tables[2], *hhea = &tables[3];
    Buffer *hmtx = &tables[4], *kern = &tables[5], *loca = &tables[6], *maxp = &tables[7];
    uint32_t offsets[6];
    glyphs(glyf, offsets, cycle);
    if (backwards_loca) offsets[2] = offsets[3] + 4;
    for (int i = 0; i < 6; ++i) w32(loca, offsets[i]);
    w32(head, 0x00010000); w32(head, 0); w32(head, 0); w32(head, 0x5f0f3cf5); w16(head, 0); w16(head, 1000);
    for (int i = 0; i < 14; ++i) w16(head, 0);  /* dates, bounds, macStyle, lowestRecPPEM */
    w16(head, 0); w16(head, 1); w16(head, 0);  /* fontDirectionHint, indexToLocFormat long, glyphDataFormat */
    w32(maxp, 0x00010000); w16(maxp, 5);
    for (int i = 0; i < 13; ++i) w16(maxp, 0);
    w32(hhea, 0x00010000); w16(hhea, 800); w16(hhea, 0xff38); w16(hhea, 90);
    for (int i = 0; i < 12; ++i) w16(hhea, 0);
    w16(hhea, 5);
    const unsigned advances[] = {500, 700, 900, 1100, 1500};
    for (int i = 0; i < 5; ++i) { w16(hmtx, advances[i]); w16(hmtx, 0); }
    /* cmap format 4: 'A'..'C' -> 1..3 by delta, then the final segment. */
    w16(cmap, 0); w16(cmap, 1); w16(cmap, 3); w16(cmap, 1); w32(cmap, 12);
    w16(cmap, 4); w16(cmap, 32); w16(cmap, 0); w16(cmap, 4); w16(cmap, 4); w16(cmap, 1); w16(cmap, 0);
    w16(cmap, 'D'); w16(cmap, 0xffff); w16(cmap, 0);
    w16(cmap, 'A'); w16(cmap, 0xffff);
    w16(cmap, (unsigned)(1 - 'A') & 0xffff); w16(cmap, 1);
    w16(cmap, 0); w16(cmap, 0);
    w16(kern, 0); w16(kern, 1); w16(kern, 0); w16(kern, 20); w16(kern, 1);
    w16(kern, 1); w16(kern, 6); w16(kern, 0); w16(kern, 0);
    w16(kern, 1); w16(kern, 2); w16(kern, 0xff9c);
    Buffer font = {{0}, 0};
    w32(&font, 0x00010000); w16(&font, 8); w16(&font, 128); w16(&font, 3); w16(&font, 0);
    size_t at = 12 + 16 * 8;
    for (int i = 0; i < 8; ++i) {
        for (int c = 0; c < 4; ++c) w8(&font, (unsigned char)tags[i][c]);
        w32(&font, 0); w32(&font, (uint32_t)at); w32(&font, (uint32_t)tables[i].count);
        at += (tables[i].count + 3) / 4 * 4;
    }
    for (int i = 0; i < 8; ++i) {
        memcpy(font.data + font.count, tables[i].data, tables[i].count);
        font.count += tables[i].count;
        pad(&font);
    }
    return font;
}

/* An OpenType CFF font: glyph 1 a square (with a stem hint and a hint
 * mask), glyph 2 a circle of four curves in a local subroutine, glyph 3 a
 * rectangle in a global subroutine. 'A'..'C' map to 1..3. */
static void num(Buffer *b, int v) { w8(b, 28); w16(b, (unsigned)v & 0xffff); }
static void index1(Buffer *b, const Buffer *items, int count)
{
    w16(b, (unsigned)count);
    if (!count) return;
    w8(b, 2);
    unsigned offset = 1;
    w16(b, offset);
    for (int i = 0; i < count; ++i) { offset += (unsigned)items[i].count; w16(b, offset); }
    for (int i = 0; i < count; ++i) { memcpy(b->data + b->count, items[i].data, items[i].count); b->count += items[i].count; }
}

static Buffer build_cff_table(void)
{
    Buffer glyphs[4] = {{{0}, 0}}, local[1] = {{{0}, 0}}, global[1] = {{{0}, 0}};
    w8(&glyphs[0], 14);
    num(&glyphs[1], 0); num(&glyphs[1], 700); w8(&glyphs[1], 1);
    num(&glyphs[1], 100); num(&glyphs[1], 0); w8(&glyphs[1], 21);
    w8(&glyphs[1], 19); w8(&glyphs[1], 0x80);
    const int square[] = {0, 700, 500, 0, 0, -700};
    for (int i = 0; i < 6; ++i) num(&glyphs[1], square[i]);
    w8(&glyphs[1], 5); w8(&glyphs[1], 14);
    num(&glyphs[2], 400); num(&glyphs[2], 0); w8(&glyphs[2], 21); num(&glyphs[2], -107); w8(&glyphs[2], 10); w8(&glyphs[2], 14);
    const int circle[] = {220, 0, 180, 180, 0, 220, 0, 220, -180, 180, -220, 0,
                          -220, 0, -180, -180, 0, -220, 0, -220, 180, -180, 220, 0};
    for (int i = 0; i < 24; ++i) num(&local[0], circle[i]);
    w8(&local[0], 8); w8(&local[0], 11);
    num(&glyphs[3], 0); num(&glyphs[3], 0); w8(&glyphs[3], 21); num(&glyphs[3], -107); w8(&glyphs[3], 29); w8(&glyphs[3], 14);
    const int rect[] = {1000, 0, 0, 700, -1000, 0};
    for (int i = 0; i < 6; ++i) num(&global[0], rect[i]);
    w8(&global[0], 5); w8(&global[0], 11);

    Buffer name = {{0}, 0}, top = {{0}, 0}, gsubrs = {{0}, 0}, charstrings = {{0}, 0}, privates = {{0}, 0};
    memcpy(name.data, "Test", 4); name.count = 4;
    index1(&gsubrs, global, 1);
    index1(&charstrings, glyphs, 4);
    w8(&privates, 29); w32(&privates, 6); w8(&privates, 19);           /* Subrs right after the dict */
    index1(&privates, local, 1);
    /* Header 4, name INDEX, top INDEX (17-byte dict), empty strings,
     * global subrs, charstrings, private dict with its subrs. */
    const unsigned header = 4, names = 2 + 1 + 4 + 4, tops = 2 + 1 + 4 + 17, strings = 2;
    const unsigned at_charstrings = header + names + tops + strings + (unsigned)gsubrs.count;
    const unsigned at_private = at_charstrings + (unsigned)charstrings.count;
    w8(&top, 29); w32(&top, at_charstrings); w8(&top, 17);
    w8(&top, 29); w32(&top, 6); w8(&top, 29); w32(&top, at_private); w8(&top, 18);
    Buffer cff = {{0}, 0};
    w8(&cff, 1); w8(&cff, 0); w8(&cff, 4); w8(&cff, 2);
    index1(&cff, &name, 1);
    index1(&cff, &top, 1);
    w16(&cff, 0);
    memcpy(cff.data + cff.count, gsubrs.data, gsubrs.count); cff.count += gsubrs.count;
    memcpy(cff.data + cff.count, charstrings.data, charstrings.count); cff.count += charstrings.count;
    memcpy(cff.data + cff.count, privates.data, privates.count); cff.count += privates.count;
    return cff;
}

static Buffer build_cff(void)
{
    Buffer tables[6] = {{{0}, 0}};
    static const char *const tags[6] = {"CFF ", "cmap", "head", "hhea", "hmtx", "maxp"};
    tables[0] = build_cff_table();
    Buffer *cmap = &tables[1], *head = &tables[2], *hhea = &tables[3], *hmtx = &tables[4], *maxp = &tables[5];
    w32(head, 0x00010000); w32(head, 0); w32(head, 0); w32(head, 0x5f0f3cf5); w16(head, 0); w16(head, 1000);
    for (int i = 0; i < 14; ++i) w16(head, 0);
    w16(head, 0); w16(head, 0); w16(head, 0);
    w32(maxp, 0x00005000); w16(maxp, 4);
    w32(hhea, 0x00010000); w16(hhea, 800); w16(hhea, 0xff38); w16(hhea, 0);
    for (int i = 0; i < 12; ++i) w16(hhea, 0);
    w16(hhea, 4);
    for (int i = 0; i < 4; ++i) { w16(hmtx, 700 + 100 * (unsigned)i); w16(hmtx, 0); }
    w16(cmap, 0); w16(cmap, 1); w16(cmap, 3); w16(cmap, 1); w32(cmap, 12);
    w16(cmap, 4); w16(cmap, 32); w16(cmap, 0); w16(cmap, 4); w16(cmap, 4); w16(cmap, 1); w16(cmap, 0);
    w16(cmap, 'C'); w16(cmap, 0xffff); w16(cmap, 0);
    w16(cmap, 'A'); w16(cmap, 0xffff);
    w16(cmap, (unsigned)(1 - 'A') & 0xffff); w16(cmap, 1);
    w16(cmap, 0); w16(cmap, 0);
    Buffer font = {{0}, 0};
    w32(&font, 0x4f54544f); w16(&font, 6); w16(&font, 64); w16(&font, 2); w16(&font, 32);
    size_t at = 12 + 16 * 6;
    for (int i = 0; i < 6; ++i) {
        for (int c = 0; c < 4; ++c) w8(&font, (unsigned char)tags[i][c]);
        w32(&font, 0); w32(&font, (uint32_t)at); w32(&font, (uint32_t)tables[i].count);
        at += (tables[i].count + 3) / 4 * 4;
    }
    for (int i = 0; i < 6; ++i) {
        memcpy(font.data + font.count, tables[i].data, tables[i].count);
        font.count += tables[i].count;
        pad(&font);
    }
    return font;
}

static ArgandByteView view(const Buffer *b) { return (ArgandByteView){(const char *)b->data, b->count}; }

static size_t covered(const ArgandCanvas *canvas, int x0, int y0, int x1, int y1)
{
    size_t n = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            ArgandCanvasPixel p;
            CHECK(argand_canvas_pixel(canvas, (ArgandCellPoint){x, y}, &p) == ARGAND_RESULT_OK);
            n += p.covered;
        }
    return n;
}

static void drawing(void)
{
    const Buffer bytes = build(false, false);
    ArgandOutlineFont *font;
    CHECK(argand_outline_font_decode(view(&bytes), NULL, &font) == ARGAND_RESULT_OK);
    ArgandOutlineFontMetrics m;
    CHECK(argand_outline_font_metrics(font, &m) == ARGAND_RESULT_OK && m.units_per_em == 1000 && m.ascender == 800 &&
          m.descender == -200 && m.glyphs == 5);
    uint32_t g;
    CHECK(argand_outline_font_glyph(font, 'B', &g) == ARGAND_RESULT_OK && g == 2);
    CHECK(argand_outline_font_glyph(font, 'Z', &g) == ARGAND_RESULT_OK && g == 0);
    CHECK(argand_outline_font_glyph(font, 0x1f319, &g) == ARGAND_RESULT_OK && g == 0);
    int32_t v;
    CHECK(argand_outline_font_advance(font, 3, &v) == ARGAND_RESULT_OK && v == 1100);
    CHECK(argand_outline_font_advance(font, 5, &v) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_outline_font_kerning(font, 1, 2, &v) == ARGAND_RESULT_OK && v == -100);
    CHECK(argand_outline_font_kerning(font, 2, 1, &v) == ARGAND_RESULT_OK && v == 0);

    ArgandCanvas *canvas;
    CHECK(argand_canvas_create(NULL, (ArgandCellSize){200, 100}, &canvas) == ARGAND_RESULT_OK);
    const ArgandOutlineTextOptions square = {.size = 100, .x = 0, .y = 80, .ink = {.color = {255, 255, 255, 255}, .owner = 7, .composite = NULL}};
    double advance;
    CHECK(argand_outline_text_draw(font, canvas, (ArgandByteView){"A", 1}, &square, &advance) == ARGAND_RESULT_OK && advance == 70);
    /* The square covers x 10..60 and y 10..80 exactly. */
    CHECK(covered(canvas, 0, 0, 200, 100) == 50 * 70 && covered(canvas, 10, 10, 60, 80) == 50 * 70);
    ArgandCanvasPixel pixel;
    CHECK(argand_canvas_pixel(canvas, (ArgandCellPoint){30, 30}, &pixel) == ARGAND_RESULT_OK && pixel.owner == 7);

    /* The ring keeps its hole; curves stay inside the bounding box. */
    CHECK(argand_canvas_clear(canvas, (ArgandRgba){0}) == ARGAND_RESULT_OK);
    const ArgandOutlineTextOptions ring = {.size = 100, .x = 0, .y = 90, .ink = {.color = {255, 255, 255, 255}, .owner = 0, .composite = NULL}};
    CHECK(argand_outline_text_draw(font, canvas, (ArgandByteView){"B", 1}, &ring, NULL) == ARGAND_RESULT_OK);
    CHECK(covered(canvas, 35, 45, 45, 55) == 0);                  /* the hole */
    CHECK(covered(canvas, 0, 0, 200, 100) == covered(canvas, 0, 10, 80, 90));
    CHECK(covered(canvas, 38, 10, 42, 14) > 0 && covered(canvas, 0, 10, 3, 13) == 0);  /* rounded corner */

    /* Composite: the second square is offset 70 samples and half size. */
    CHECK(argand_canvas_clear(canvas, (ArgandRgba){0}) == ARGAND_RESULT_OK);
    CHECK(argand_outline_text_draw(font, canvas, (ArgandByteView){"C", 1}, &square, NULL) == ARGAND_RESULT_OK);
    CHECK(covered(canvas, 0, 0, 200, 100) == 50 * 70 + 25 * 35 && covered(canvas, 75, 45, 100, 80) == 25 * 35);

    /* Point matching at half size: the ring lands with its (0, 0) corner on
     * the square's top-right corner (600, 700): x 30..70, y 20..60. */
    CHECK(argand_canvas_clear(canvas, (ArgandRgba){0}) == ARGAND_RESULT_OK);
    const ArgandOutlineTextOptions matched = {.size = 50, .x = 0, .y = 95, .ink = {.color = {255, 255, 255, 255}, .owner = 0, .composite = NULL}};
    CHECK(argand_outline_text_draw(font, canvas, (ArgandByteView){"D", 1}, &matched, NULL) == ARGAND_RESULT_OK);
    const size_t placed = covered(canvas, 30, 20, 70, 60);
    CHECK(covered(canvas, 5, 60, 30, 95) == 25 * 35 && placed > 0);
    CHECK(covered(canvas, 0, 0, 200, 100) == 25 * 35 + placed);
    CHECK(covered(canvas, 46, 36, 54, 44) == 0 && covered(canvas, 66, 38, 70, 42) > 0);

    /* Kerning moves the second glyph; measuring matches drawing. */
    ArgandOutlineTextOptions kerned = square;
    kerned.kerning = true;
    kerned.tracking = 2;
    CHECK(argand_outline_text_measure(font, (ArgandByteView){"AB", 2}, &kerned, &advance) == ARGAND_RESULT_OK &&
          advance == 70 + 2 - 10 + 90 + 2);
    /* Coverage alpha: edges of the ring get partial alpha. */
    CHECK(argand_canvas_clear(canvas, (ArgandRgba){0}) == ARGAND_RESULT_OK);
    ArgandOutlineTextOptions soft = ring;
    soft.coverage_alpha = true;
    soft.oversample = 8;
    CHECK(argand_outline_text_draw(font, canvas, (ArgandByteView){"B", 1}, &soft, NULL) == ARGAND_RESULT_OK);
    size_t partial = 0;
    for (int y = 0; y < 100; ++y)
        for (int x = 0; x < 100; ++x) {
            CHECK(argand_canvas_pixel(canvas, (ArgandCellPoint){x, y}, &pixel) == ARGAND_RESULT_OK);
            partial += pixel.covered && pixel.color.alpha < 255;
        }
    CHECK(partial > 20);

    ArgandOutlineTextOptions bad = square;
    bad.size = 0;
    CHECK(argand_outline_text_draw(font, canvas, (ArgandByteView){"A", 1}, &bad, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    bad = square;
    bad.oversample = 65;
    CHECK(argand_outline_text_draw(font, canvas, (ArgandByteView){"A", 1}, &bad, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_outline_text_draw(font, canvas, (ArgandByteView){"\xc3", 1}, &square, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_canvas_destroy(canvas);
    argand_outline_font_destroy(font);

    /* CFF: the same square, a circle from a local subroutine and a
     * rectangle from a global one. */
    const Buffer otf = build_cff();
    CHECK(argand_outline_font_decode(view(&otf), NULL, &font) == ARGAND_RESULT_OK);
    CHECK(argand_outline_font_glyph(font, 'C', &g) == ARGAND_RESULT_OK && g == 3);
    CHECK(argand_canvas_create(NULL, (ArgandCellSize){200, 100}, &canvas) == ARGAND_RESULT_OK);
    CHECK(argand_outline_text_draw(font, canvas, (ArgandByteView){"A", 1}, &square, &advance) == ARGAND_RESULT_OK && advance == 80);
    CHECK(covered(canvas, 0, 0, 200, 100) == 50 * 70 && covered(canvas, 10, 10, 60, 80) == 50 * 70);
    CHECK(argand_canvas_clear(canvas, (ArgandRgba){0}) == ARGAND_RESULT_OK);
    CHECK(argand_outline_text_draw(font, canvas, (ArgandByteView){"B", 1}, &ring, NULL) == ARGAND_RESULT_OK);
    const size_t disc = covered(canvas, 0, 0, 200, 100);
    CHECK(disc > 4900 && disc < 5150 && covered(canvas, 38, 48, 42, 52) == 16 && covered(canvas, 0, 10, 6, 16) == 0);
    CHECK(argand_canvas_clear(canvas, (ArgandRgba){0}) == ARGAND_RESULT_OK);
    CHECK(argand_outline_text_draw(font, canvas, (ArgandByteView){"C", 1}, &square, NULL) == ARGAND_RESULT_OK);
    CHECK(covered(canvas, 0, 0, 200, 100) == 100 * 70);
    argand_canvas_destroy(canvas);
    argand_outline_font_destroy(font);
}

typedef struct Budget { long remaining, live; } Budget;
static void *allocate(void *c, size_t bytes, size_t alignment)
{
    Budget *b = c;
    (void)alignment;
    if (b->remaining == 0) return NULL;
    if (b->remaining > 0) --b->remaining;
    ++b->live;
    return malloc(bytes);
}
static void release(void *c, void *address, size_t bytes, size_t alignment)
{
    (void)bytes; (void)alignment;
    --((Budget *)c)->live;
    free(address);
}

static void draw_all(const ArgandOutlineFont *font)
{
    ArgandCanvas *canvas;
    CHECK(argand_canvas_create(NULL, (ArgandCellSize){64, 32}, &canvas) == ARGAND_RESULT_OK);
    const ArgandOutlineTextOptions o = {.size = 20, .x = 1, .y = 24, .ink = {.color = {255, 255, 255, 255}, .owner = 0, .composite = NULL},
                                        .kerning = true};
    const ArgandResult r = argand_outline_text_draw(font, canvas, (ArgandByteView){"ABCZ", 4}, &o, NULL);
    CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_INVALID_ARGUMENT || r == ARGAND_RESULT_OUT_OF_RANGE ||
          r == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    argand_canvas_destroy(canvas);
}

static void malformed(void)
{
    const Buffer good = build(false, false);
    ArgandOutlineFont *font = NULL;
    for (size_t cut = 0; cut < good.count; ++cut) {
        const ArgandResult r = argand_outline_font_decode((ArgandByteView){(const char *)good.data, cut}, NULL, &font);
        CHECK(r == ARGAND_RESULT_INVALID_ARGUMENT && !font);
    }
    Buffer b = build(true, false);
    CHECK(argand_outline_font_decode(view(&b), NULL, &font) == ARGAND_RESULT_OK);
    ArgandCanvas *canvas;
    CHECK(argand_canvas_create(NULL, (ArgandCellSize){16, 16}, &canvas) == ARGAND_RESULT_OK);
    const ArgandOutlineTextOptions o = {.size = 10, .y = 10, .ink = {.color = {255, 255, 255, 255}, .owner = 0, .composite = NULL}};
    CHECK(argand_outline_text_draw(font, canvas, (ArgandByteView){"C", 1}, &o, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_canvas_destroy(canvas);
    argand_outline_font_destroy(font);
    b = build(false, true);
    CHECK(argand_outline_font_decode(view(&b), NULL, &font) == ARGAND_RESULT_INVALID_ARGUMENT);
    b = good;
    memcpy(b.data, "OTTO", 4);                                       /* CFF flavor without a CFF table */
    CHECK(argand_outline_font_decode(view(&b), NULL, &font) == ARGAND_RESULT_INVALID_ARGUMENT);
    memcpy(b.data, "ttcf", 4);
    CHECK(argand_outline_font_decode(view(&b), NULL, &font) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    b = good;
    b.data[12 + 16 * 0 + 12] = 0x7f;                                 /* cmap length past the file */
    CHECK(argand_outline_font_decode(view(&b), NULL, &font) == ARGAND_RESULT_INVALID_ARGUMENT);
    unsigned long long state = 2030;
    for (int round = 0; round < 20000; ++round) {
        b = good;
        for (int f = 0; f < 1 + round % 4; ++f) {
            state ^= state << 13; state ^= state >> 7; state ^= state << 17;
            b.data[state % good.count] ^= (unsigned char)(1u << (state >> 40) % 8);
        }
        const ArgandResult r = argand_outline_font_decode(view(&b), NULL, &font);
        CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_INVALID_ARGUMENT || r == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
        if (font) draw_all(font);
        argand_outline_font_destroy(font);
        font = NULL;
    }
    const Buffer otf = build_cff();
    for (size_t cut = 0; cut < otf.count; ++cut) {
        const ArgandResult r = argand_outline_font_decode((ArgandByteView){(const char *)otf.data, cut}, NULL, &font);
        /* Only the last table's padding may be cut. */
        CHECK(r == ARGAND_RESULT_INVALID_ARGUMENT || (r == ARGAND_RESULT_OK && cut + 2 >= otf.count));
        argand_outline_font_destroy(font);
        font = NULL;
    }
    for (int round = 0; round < 20000; ++round) {
        b = otf;
        for (int f = 0; f < 1 + round % 4; ++f) {
            state ^= state << 13; state ^= state >> 7; state ^= state << 17;
            b.data[state % otf.count] ^= (unsigned char)(1u << (state >> 40) % 8);
        }
        const ArgandResult r = argand_outline_font_decode(view(&b), NULL, &font);
        CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_INVALID_ARGUMENT || r == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
        if (font) draw_all(font);
        argand_outline_font_destroy(font);
        font = NULL;
    }
    for (long fail = 0;; ++fail) {
        Budget budget = {fail, 0};
        const ArgandAllocator counted = {.context = &budget, .allocate = allocate, .release = release};
        const ArgandResult r = argand_outline_font_decode(view(&otf), &counted, &font);
        if (r == ARGAND_RESULT_OK) { argand_outline_font_destroy(font); font = NULL; CHECK(budget.live == 0); break; }
        CHECK(r == ARGAND_RESULT_ALLOCATION_FAILED && budget.live == 0);
    }
    for (long fail = 0;; ++fail) {
        Budget budget = {fail, 0};
        const ArgandAllocator counted = {.context = &budget, .allocate = allocate, .release = release};
        const ArgandResult r = argand_outline_font_decode(view(&good), &counted, &font);
        if (r != ARGAND_RESULT_OK) { CHECK(r == ARGAND_RESULT_ALLOCATION_FAILED && budget.live == 0); continue; }
        ArgandCanvas *target;
        CHECK(argand_canvas_create(NULL, (ArgandCellSize){128, 64}, &target) == ARGAND_RESULT_OK);
        const ArgandOutlineTextOptions text = {.size = 40, .y = 40, .ink = {.color = {255, 255, 255, 255}, .owner = 0, .composite = NULL}};
        budget.remaining = fail > 2 ? fail - 2 : 0;
        const ArgandResult drawn = argand_outline_text_draw(font, target, (ArgandByteView){"ABC", 3}, &text, NULL);
        argand_canvas_destroy(target);
        argand_outline_font_destroy(font);
        font = NULL;
        CHECK(budget.live == 0);
        if (drawn == ARGAND_RESULT_OK) break;
        CHECK(drawn == ARGAND_RESULT_ALLOCATION_FAILED);
    }
}

int main(int argc, char **argv)
{
    /* --write-cff PATH: the test's CFF font, for a FreeType cross-check. */
    if (argc == 3 && !strcmp(argv[1], "--write-cff")) {
        const Buffer otf = build_cff();
        FILE *f = fopen(argv[2], "wb");
        const bool ok = f && fwrite(otf.data, 1, otf.count, f) == otf.count;
        if (f) fclose(f);
        return ok ? 0 : 1;
    }
    drawing();
    malformed();
    return 0;
}
