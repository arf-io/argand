/* Two font files built from one 3 x 5 letter design, so the example ships
 * no third-party font: a TheDraw font (color half-block lettering and a
 * block-shade variant) and a TrueType font whose lit pixels are rounded
 * quadratic blobs that merge into strokes. */
#include "asset_lab.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

static const char *const letters[26][5] = {
    {".#.", "#.#", "###", "#.#", "#.#"}, {"##.", "#.#", "##.", "#.#", "##."}, {".##", "#..", "#..", "#..", ".##"},
    {"##.", "#.#", "#.#", "#.#", "##."}, {"###", "#..", "##.", "#..", "###"}, {"###", "#..", "##.", "#..", "#.."},
    {".##", "#..", "#.#", "#.#", ".##"}, {"#.#", "#.#", "###", "#.#", "#.#"}, {"###", ".#.", ".#.", ".#.", "###"},
    {"..#", "..#", "..#", "#.#", ".#."}, {"#.#", "#.#", "##.", "#.#", "#.#"}, {"#..", "#..", "#..", "#..", "###"},
    {"#.#", "###", "###", "#.#", "#.#"}, {"##.", "#.#", "#.#", "#.#", "#.#"}, {".#.", "#.#", "#.#", "#.#", ".#."},
    {"##.", "#.#", "##.", "#..", "#.."}, {".#.", "#.#", "#.#", "##.", ".##"}, {"##.", "#.#", "##.", "#.#", "#.#"},
    {".##", "#..", ".#.", "..#", "##."}, {"###", ".#.", ".#.", ".#.", ".#."}, {"#.#", "#.#", "#.#", "#.#", "###"},
    {"#.#", "#.#", "#.#", "#.#", ".#."}, {"#.#", "#.#", "###", "###", "#.#"}, {"#.#", "#.#", ".#.", "#.#", "#.#"},
    {"#.#", "#.#", ".#.", ".#.", ".#."}, {"###", "..#", ".#.", "#..", "###"},
};

static bool lit(int letter, int row, int column)
{
    return row < 5 && letters[letter][row][column] == '#';
}

typedef struct Out { unsigned char *data; size_t count, capacity; bool full; } Out;
static void w8(Out *o, unsigned v) { if (o->count < o->capacity) o->data[o->count++] = (unsigned char)v; else o->full = true; }
static void w16le(Out *o, unsigned v) { w8(o, v & 255); w8(o, (v >> 8) & 255); }
static void w16(Out *o, unsigned v) { w8(o, (v >> 8) & 255); w8(o, v & 255); }
static void w32(Out *o, uint32_t v) { w16(o, v >> 16); w16(o, v & 0xffff); }
static void bytes(Out *o, const void *data, size_t n) { for (size_t i = 0; i < n; ++i) w8(o, ((const unsigned char *)data)[i]); }

/* One TheDraw font: kind 2 draws pixel pairs as half blocks in three
 * shades of cyan, kind 1 draws each pixel as a dark-shade cell. */
static void tdf_font(Out *o, const char *name, unsigned kind)
{
    unsigned char block[8192];
    size_t used = 0;
    uint16_t offsets[94];
    for (int i = 0; i < 94; ++i) offsets[i] = 0xffff;
    for (int letter = 0; letter < 26; ++letter) {
        offsets['A' + letter - 33] = (uint16_t)used;
        const unsigned rows = kind == 2 ? 3 : 5, width = kind == 2 ? 6 : 3;
        block[used++] = (unsigned char)width;
        block[used++] = (unsigned char)rows;
        for (unsigned row = 0; row < rows; ++row) {
            if (row) block[used++] = 13;
            for (unsigned column = 0; column < width; ++column) {
                if (kind == 2) {
                    const bool top = lit(letter, 2 * (int)row, (int)column / 2);
                    const bool bottom = lit(letter, 2 * (int)row + 1, (int)column / 2);
                    static const unsigned char shades[3] = {0x0b, 0x03, 0x09};
                    block[used++] = top && bottom ? 0xdb : top ? 0xdf : bottom ? 0xdc : ' ';
                    block[used++] = shades[row];
                } else {
                    block[used++] = lit(letter, (int)row, (int)column) ? 0xb2 : ' ';
                }
            }
        }
        block[used++] = 0;
    }
    bytes(o, "\x55\xaa\x00\xff", 4);
    w8(o, (unsigned)strlen(name));
    char padded[12] = {0};
    memcpy(padded, name, strlen(name));
    bytes(o, padded, 12);
    bytes(o, "\0\0\0\0", 4);
    w8(o, kind);
    w8(o, 1);
    w16le(o, (unsigned)used);
    for (int i = 0; i < 94; ++i) w16le(o, offsets[i]);
    bytes(o, block, used);
}

size_t lab_tdf_font(unsigned char *out, size_t capacity)
{
    Out o = {out, 0, capacity, false};
    bytes(&o, "\x13TheDraw FONTS file\x1a", 20);
    tdf_font(&o, "Lab halves", 2);
    tdf_font(&o, "Lab shade", 1);
    return o.full ? 0 : o.count;
}

/* TrueType: glyph 0 is empty, 1..26 are A..Z, 27 is space. Each lit
 * pixel is four off-curve corners, a rounded blob 260 units across on a
 * 200-unit grid, so neighbouring blobs merge. */
enum { grid = 200, blob = 130, glyph_count = 28 };

static void glyph(Out *o, int letter)
{
    int count = 0;
    for (int r = 0; r < 5; ++r) for (int c = 0; c < 3; ++c) count += lit(letter, r, c);
    w16(o, (unsigned)count);
    w16(o, 0); w16(o, 0); w16(o, 3 * grid); w16(o, 5 * grid);
    for (int i = 0; i < count; ++i) w16(o, (unsigned)(4 * i + 3));
    w16(o, 0);
    for (int i = 0; i < 4 * count; ++i) w8(o, 0);
    int xs[60], ys[60], n = 0;
    for (int r = 0; r < 5; ++r)
        for (int c = 0; c < 3; ++c) {
            if (!lit(letter, r, c)) continue;
            const int cx = c * grid + grid / 2, cy = (4 - r) * grid + grid / 2;
            const int dx[4] = {-blob, -blob, blob, blob}, dy[4] = {-blob, blob, blob, -blob};
            for (int k = 0; k < 4; ++k) { xs[n] = cx + dx[k]; ys[n] = cy + dy[k]; ++n; }
        }
    int previous = 0;
    for (int i = 0; i < n; ++i) { w16(o, (unsigned)(xs[i] - previous) & 0xffff); previous = xs[i]; }
    previous = 0;
    for (int i = 0; i < n; ++i) { w16(o, (unsigned)(ys[i] - previous) & 0xffff); previous = ys[i]; }
    while (o->count % 4) w8(o, 0);
}

size_t lab_ttf_font(unsigned char *out, size_t capacity)
{
    static unsigned char scratch[8][16384];
    Out t[8];
    for (int i = 0; i < 8; ++i) t[i] = (Out){scratch[i], 0, sizeof scratch[i], false};
    Out *cmap = &t[0], *glyf = &t[1], *head = &t[2], *hhea = &t[3], *hmtx = &t[4], *kern = &t[5], *loca = &t[6], *maxp = &t[7];
    uint32_t offsets[glyph_count + 1];
    offsets[0] = 0;
    for (int g = 1; g <= 26; ++g) { offsets[g] = (uint32_t)glyf->count; glyph(glyf, g - 1); }
    offsets[27] = offsets[28] = (uint32_t)glyf->count;
    for (int g = 0; g <= glyph_count; ++g) w32(loca, offsets[g]);
    w32(head, 0x00010000); w32(head, 0x00010000); w32(head, 0); w32(head, 0x5f0f3cf5); w16(head, 3); w16(head, 1000);
    for (int i = 0; i < 8; ++i) w16(head, 0);
    w16(head, 0); w16(head, 0); w16(head, 3 * grid); w16(head, 5 * grid);
    w16(head, 0); w16(head, 8); w16(head, 2); w16(head, 1); w16(head, 0);
    w32(maxp, 0x00010000); w16(maxp, glyph_count); w16(maxp, 60); w16(maxp, 15);
    w16(maxp, 0); w16(maxp, 0); w16(maxp, 2);
    for (int i = 0; i < 8; ++i) w16(maxp, 0);
    w32(hhea, 0x00010000); w16(hhea, 1000); w16(hhea, 0); w16(hhea, 200); w16(hhea, 800);
    w16(hhea, 0); w16(hhea, 0); w16(hhea, 3 * grid);
    for (int i = 0; i < 8; ++i) w16(hhea, i == 0 ? 1 : 0);
    w16(hhea, glyph_count);
    for (int g = 0; g < glyph_count; ++g) { w16(hmtx, g == 27 ? 400 : 4 * grid); w16(hmtx, 0); }
    /* cmap format 4: space -> 27, 'A'..'Z' -> 1..26, then 0xffff. */
    w16(cmap, 0); w16(cmap, 1); w16(cmap, 3); w16(cmap, 1); w32(cmap, 12);
    w16(cmap, 4); w16(cmap, 40); w16(cmap, 0); w16(cmap, 6); w16(cmap, 4); w16(cmap, 1); w16(cmap, 2);
    w16(cmap, ' '); w16(cmap, 'Z'); w16(cmap, 0xffff); w16(cmap, 0);
    w16(cmap, ' '); w16(cmap, 'A'); w16(cmap, 0xffff);
    w16(cmap, (27 - ' ') & 0xffff); w16(cmap, (unsigned)(1 - 'A') & 0xffff); w16(cmap, 1);
    w16(cmap, 0); w16(cmap, 0); w16(cmap, 0);
    /* One kern pair, A then V, pulled in by 120 units. */
    w16(kern, 0); w16(kern, 1); w16(kern, 0); w16(kern, 20); w16(kern, 1);
    w16(kern, 1); w16(kern, 6); w16(kern, 0); w16(kern, 0);
    w16(kern, 1); w16(kern, 22); w16(kern, (unsigned)-120 & 0xffff);
    static const char tags[8][5] = {"cmap", "glyf", "head", "hhea", "hmtx", "kern", "loca", "maxp"};
    Out o = {out, 0, capacity, false};
    w32(&o, 0x00010000); w16(&o, 8); w16(&o, 128); w16(&o, 3); w16(&o, 0);
    size_t at = 12 + 16 * 8;
    for (int i = 0; i < 8; ++i) {
        if (t[i].full) return 0;
        bytes(&o, tags[i], 4);
        w32(&o, 0); w32(&o, (uint32_t)at); w32(&o, (uint32_t)t[i].count);
        at += (t[i].count + 3) / 4 * 4;
    }
    for (int i = 0; i < 8; ++i) {
        bytes(&o, t[i].data, t[i].count);
        while (o.count % 4) w8(&o, 0);
    }
    return o.full ? 0 : o.count;
}
