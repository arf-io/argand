/* TheDraw fonts built in the test: color, block and outline lettering,
 * spacing, the descender mark and descender rows, literal ampersands,
 * malformed files at every truncation and under bit flips, and allocation
 * failure. */
#include <argand/tdf.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

typedef struct Bytes { unsigned char data[8192]; size_t count; } Bytes;

static void put(Bytes *b, const void *data, size_t n) { memcpy(b->data + b->count, data, n); b->count += n; }
static void byte(Bytes *b, unsigned v) { b->data[b->count++] = (unsigned char)v; }

/* One font: glyphs is a list of (character, stream) pairs, each stream a
 * width, a height and the cell bytes ending in zero. */
typedef struct Glyph { char character; const unsigned char *stream; size_t length; } Glyph;

static void font(Bytes *b, const char *name, unsigned kind, unsigned spacing, const Glyph *glyphs, size_t count)
{
    unsigned char block[2048];
    size_t used = 0;
    uint16_t offsets[94];
    for (int i = 0; i < 94; ++i) offsets[i] = 0xffff;
    for (size_t i = 0; i < count; ++i) {
        offsets[glyphs[i].character - 33] = (uint16_t)used;
        memcpy(block + used, glyphs[i].stream, glyphs[i].length);
        used += glyphs[i].length;
    }
    put(b, "\x55\xaa\x00\xff", 4);
    byte(b, (unsigned)strlen(name));
    char padded[12] = {0};
    memcpy(padded, name, strlen(name));
    put(b, padded, 12);
    put(b, "\0\0\0\0", 4);
    byte(b, kind);
    byte(b, spacing);
    byte(b, (unsigned)(used & 255));
    byte(b, (unsigned)(used >> 8));
    for (int i = 0; i < 94; ++i) { byte(b, offsets[i] & 255); byte(b, offsets[i] >> 8); }
    put(b, block, used);
}

static Bytes sample(void)
{
    Bytes b = {{0}, 0};
    put(&b, "\x13TheDraw FONTS file\x1a", 20);
    /* Color: 'A' is 2x2 with a red-on-blue full block and a yellow space;
     * 'B' is 1 wide, 1 tall, ending in a descender mark that takes no cell
     * and no attribute. */
    static const unsigned char a[] = {2, 2, 0xdb, 0x14, 0xdf, 0x0e, 13, ' ', 0x8e, 0};
    static const unsigned char bb[] = {1, 1, 0xb0, 0x02, '&', 0};
    const Glyph color[] = {{'A', a, sizeof a}, {'B', bb, sizeof bb}};
    font(&b, "Colour", 2, 1, color, 2);
    /* Block: 'A' as two rows of shade characters, with a hard blank. */
    static const unsigned char block_a[] = {2, 2, 0xb2, 0xb2, 13, 0xff, 0xb1, 0};
    const Glyph block[] = {{'A', block_a, sizeof block_a}};
    font(&b, "Block", 1, 0, block, 1);
    /* Outline: 'A' is a 3x2 box from outline codes. */
    static const unsigned char outline_a[] = {3, 2, 'E', 'A', 'F', 13, 'K', '@', 'L', 0};
    const Glyph outline[] = {{'A', outline_a, sizeof outline_a}};
    font(&b, "Outline", 0, 1, outline, 1);
    return b;
}

static uint32_t rgb(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }

static ArgandDrawnCell at(const ArgandCellArt *art, uint32_t x, uint32_t y)
{
    const ArgandCellArtView v = argand_cell_art_view(art);
    CHECK(x < v.size.columns && y < v.size.rows);
    return v.cells[(size_t)y * v.size.columns + x];
}

static ArgandCellArt *render(const ArgandTdfFontSet *set, const char *text, const ArgandTdfTextOptions *o)
{
    ArgandCellArt *art = NULL;
    CHECK(argand_tdf_render(set, (ArgandByteView){text, strlen(text)}, o, NULL, &art) == ARGAND_RESULT_OK);
    return art;
}

static void lettering(void)
{
    const Bytes file = sample();
    ArgandTdfFontSet *set;
    CHECK(argand_tdf_decode((ArgandByteView){(const char *)file.data, file.count}, NULL, &set) == ARGAND_RESULT_OK);
    CHECK(argand_tdf_font_count(set) == 3);
    ArgandTdfFontInfo info;
    CHECK(argand_tdf_font_info(set, 0, &info) == ARGAND_RESULT_OK && info.kind == ARGAND_TDF_COLOR && info.spacing == 1 &&
          info.height == 2 && info.glyphs == 2 && info.name.count == 6 && !memcmp(info.name.data, "Colour", 6));
    CHECK(argand_tdf_font_info(set, 3, &info) == ARGAND_RESULT_OUT_OF_RANGE);

    /* "AB A": A (2) + gap 1, B (1) + gap 1, space skipped, A + gap. */
    ArgandTdfTextOptions o = {0};
    ArgandCellArt *art = render(set, "AB A", &o);
    CHECK(argand_cell_art_view(art).size.columns == 8 && argand_cell_art_view(art).size.rows == 2);
    CHECK(at(art, 0, 0).scalar == 0x2588 && rgb(at(art, 0, 0).foreground) == 0xaa0000 &&
          rgb(at(art, 0, 0).background) == 0x0000aa);
    CHECK(at(art, 1, 0).scalar == 0x2580 && rgb(at(art, 1, 0).foreground) == 0xffff55);
    CHECK(at(art, 0, 1).scalar == ' ' && rgb(at(art, 0, 1).background) == 0x000000);   /* blink bit ignored */
    CHECK(at(art, 1, 1).scalar == ' ' && rgb(at(art, 1, 1).foreground) == 0);           /* padding, attr 0 */
    CHECK(at(art, 2, 0).scalar == ' ' && rgb(at(art, 2, 0).foreground) == 0xdddddd);    /* the gap */
    CHECK(at(art, 3, 0).scalar == 0x2591 && rgb(at(art, 3, 0).foreground) == 0x00aa00); /* the mark took no cell */
    CHECK(at(art, 3, 1).scalar == ' ');                                                 /* B is one row */
    CHECK(at(art, 5, 0).scalar == 0x2588);
    argand_cell_art_destroy(art);

    o.ice_colors = true;
    o.transparent_blanks = true;
    o.space_columns = 3;
    o.extra_spacing = -1;
    art = render(set, "A A\nB", &o);
    CHECK(argand_cell_art_view(art).size.columns == 7 && argand_cell_art_view(art).size.rows == 3);
    CHECK(rgb(at(art, 0, 1).background) == 0x555555 && at(art, 0, 1).scalar == 0);    /* ice background, transparent */
    CHECK(at(art, 2, 0).scalar == 0 && at(art, 5, 0).scalar == 0x2588 && at(art, 0, 2).scalar == 0x2591);
    argand_cell_art_destroy(art);

    o = (ArgandTdfTextOptions){.font = 1, .colors = {.foreground = {1, 2, 3, 255}, .background = {4, 5, 6, 255}}};
    art = render(set, "A", &o);
    CHECK(at(art, 0, 0).scalar == 0x2593 && rgb(at(art, 0, 0).foreground) == 0x010203 &&
          rgb(at(art, 0, 0).background) == 0x040506);
    CHECK(at(art, 0, 1).scalar == ' ' && at(art, 1, 1).scalar == 0x2592);               /* hard blank */
    argand_cell_art_destroy(art);

    o = (ArgandTdfTextOptions){.font = 2};
    CHECK(argand_tdf_render(set, (ArgandByteView){"A", 1}, &o, NULL, &art) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandTdfOutlineStyle line;
    for (int i = 0; i < 18; ++i) line.glyphs[i] = 'a' + (uint32_t)i;
    line.glyphs[4] = 0x250c; line.glyphs[0] = 0x2500; line.glyphs[5] = 0x2510;
    line.glyphs[10] = 0x2514; line.glyphs[11] = 0x2518;
    o.outline = &line;
    art = render(set, "A", &o);
    CHECK(at(art, 0, 0).scalar == 0x250c && at(art, 1, 0).scalar == 0x2500 && at(art, 2, 0).scalar == 0x2510);
    CHECK(at(art, 0, 1).scalar == 0x2514 && at(art, 1, 1).scalar == ' ' && at(art, 2, 1).scalar == 0x2518);
    argand_cell_art_destroy(art);
    line.glyphs[3] = 0xd800;
    CHECK(argand_tdf_render(set, (ArgandByteView){"A", 1}, &o, NULL, &art) == ARGAND_RESULT_INVALID_ARGUMENT);

    o = (ArgandTdfTextOptions){0};
    art = render(set, "zz", &o);                                                        /* nothing defined */
    CHECK(argand_cell_art_view(art).size.columns == 1 && at(art, 0, 0).scalar == 0);
    argand_cell_art_destroy(art);
    o.font = 9;
    CHECK(argand_tdf_render(set, (ArgandByteView){"A", 1}, &o, NULL, &art) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tdf_destroy(set);
    CHECK(argand_cp437_scalar(0xdb) == 0x2588 && argand_cp437_scalar(1) == 0x263a && argand_cp437_scalar('q') == 'q');
}

/* The descender mark (0x26 before a row separator or the terminator, one
 * byte, no cell, no attribute even in a color font) and descender rows
 * below the declared height; any other 0x26 is an ampersand cell. */
static void descenders(void)
{
    Bytes b = {{0}, 0};
    put(&b, "\x13TheDraw FONTS file\x1a", 20);
    /* Color 'Q': declared 2x2, its second row marked, then a descender row
     * that is also marked: three rows. */
    static const unsigned char q[] = {2, 2, 0xdb, 0x0c, 0xdb, 0x0c, 13, 0xdb, 0x0a, '&', 13, ' ', 0x00, 0xdf, 0x0e, '&', 0};
    /* Color 'R': a mark right before the terminator; 'S' follows in the
     * block and must not be read as R's cells. */
    static const unsigned char r[] = {1, 1, 0xb1, 0x09, '&', 0};
    static const unsigned char s[] = {1, 1, 0xb2, 0x0b, 0};
    /* Color '&': a literal ampersand cell (attribute 0x1e) between two
     * blocks, and an ampersand whose attribute byte is 0x0d: in character
     * position before a separator, that is the mark, as the format says. */
    static const unsigned char amp[] = {3, 2, 0xdb, 0x07, '&', 0x1e, 0xdb, 0x07, 13, '&', 13, 0};
    const Glyph color[] = {{'Q', q, sizeof q}, {'R', r, sizeof r}, {'S', s, sizeof s}, {'&', amp, sizeof amp}};
    font(&b, "Tails", 2, 0, color, 4);
    /* Block 'g': declared 2 wide and 1 tall with a descender row; block
     * '&': literal ampersands among cells; block 'a': declared zero rows,
     * its one row a descender. */
    static const unsigned char g[] = {2, 1, 0xdb, 0xdb, '&', 13, 0xdc, '&', 0};
    static const unsigned char block_amp[] = {4, 1, '&', 'x', '&', 'y', 0};
    static const unsigned char zero[] = {1, 0, 0x92, '&', 0};
    const Glyph block[] = {{'g', g, sizeof g}, {'&', block_amp, sizeof block_amp}, {'a', zero, sizeof zero}};
    font(&b, "Hang", 1, 0, block, 3);

    ArgandTdfFontSet *set;
    CHECK(argand_tdf_decode((ArgandByteView){(const char *)b.data, b.count}, NULL, &set) == ARGAND_RESULT_OK);
    ArgandTdfFontInfo info;
    CHECK(argand_tdf_font_info(set, 0, &info) == ARGAND_RESULT_OK && info.height == 3 && info.glyphs == 4);
    CHECK(argand_tdf_font_info(set, 1, &info) == ARGAND_RESULT_OK && info.height == 2 && info.glyphs == 3);

    ArgandTdfTextOptions o = {0};
    ArgandCellArt *art = render(set, "QRS", &o);
    CHECK(argand_cell_art_view(art).size.columns == 4 && argand_cell_art_view(art).size.rows == 3);
    CHECK(at(art, 0, 0).scalar == 0x2588 && rgb(at(art, 0, 0).foreground) == 0xff5555);
    CHECK(at(art, 0, 1).scalar == 0x2588 && rgb(at(art, 0, 1).foreground) == 0x55ff55);
    CHECK(at(art, 1, 1).scalar == ' ' && rgb(at(art, 1, 1).foreground) == 0);          /* the mark ended the row */
    CHECK(at(art, 0, 2).scalar == ' ' && at(art, 1, 2).scalar == 0x2580 &&            /* the descender row */
          rgb(at(art, 1, 2).foreground) == 0xffff55);
    CHECK(at(art, 2, 0).scalar == 0x2592 && rgb(at(art, 2, 0).foreground) == 0x5555ff); /* R alone */
    CHECK(at(art, 2, 1).scalar == ' ' && rgb(at(art, 2, 1).foreground) == 0);          /* R is one row */
    CHECK(at(art, 3, 0).scalar == 0x2593 && rgb(at(art, 3, 0).foreground) == 0x55ffff); /* S where it belongs */
    argand_cell_art_destroy(art);

    art = render(set, "&", &o);
    CHECK(argand_cell_art_view(art).size.columns == 3 && argand_cell_art_view(art).size.rows == 2);
    CHECK(at(art, 0, 0).scalar == 0x2588 && at(art, 1, 0).scalar == '&' && at(art, 2, 0).scalar == 0x2588);
    CHECK(rgb(at(art, 1, 0).foreground) == 0xffff55 && rgb(at(art, 1, 0).background) == 0x0000aa);
    CHECK(at(art, 0, 1).scalar == ' ' && rgb(at(art, 0, 1).foreground) == 0);          /* 0x26 0x0d was the mark */
    argand_cell_art_destroy(art);

    o.font = 1;
    art = render(set, "g&a", &o);
    CHECK(argand_cell_art_view(art).size.columns == 7 && argand_cell_art_view(art).size.rows == 2);
    CHECK(at(art, 0, 0).scalar == 0x2588 && at(art, 1, 0).scalar == 0x2588);
    CHECK(at(art, 0, 1).scalar == 0x2584 && at(art, 1, 1).scalar == ' ');             /* g's descender */
    CHECK(at(art, 2, 0).scalar == '&' && at(art, 3, 0).scalar == 'x' && at(art, 4, 0).scalar == '&' && at(art, 5, 0).scalar == 'y');
    CHECK(at(art, 2, 1).scalar == ' ');                                                /* '&' padded below */
    CHECK(at(art, 6, 0).scalar == 0xc6 && at(art, 6, 1).scalar == ' ');               /* zero declared rows */
    argand_cell_art_destroy(art);
    argand_tdf_destroy(set);

    /* A descender row is still held to the declared width. */
    Bytes wide = {{0}, 0};
    put(&wide, "\x13TheDraw FONTS file\x1a", 20);
    static const unsigned char too_wide[] = {1, 1, 0xdb, '&', 13, 0xdb, 0xdb, 0};
    const Glyph one[] = {{'W', too_wide, sizeof too_wide}};
    font(&wide, "Wide", 1, 0, one, 1);
    CHECK(argand_tdf_decode((ArgandByteView){(const char *)wide.data, wide.count}, NULL, &set) == ARGAND_RESULT_INVALID_ARGUMENT);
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

static void malformed(void)
{
    const Bytes file = sample();
    ArgandTdfFontSet *set = NULL;
    for (size_t cut = 0; cut < file.count; ++cut) {
        const ArgandResult r = argand_tdf_decode((ArgandByteView){(const char *)file.data, cut}, NULL, &set);
        /* A cut between fonts leaves a valid shorter file. */
        CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_INVALID_ARGUMENT);
        CHECK((set != NULL) == (r == ARGAND_RESULT_OK));
        argand_tdf_destroy(set);
        set = NULL;
    }
    Bytes broken = file;
    broken.data[20 + 21] = 7;                                                   /* unknown font kind */
    CHECK(argand_tdf_decode((ArgandByteView){(const char *)broken.data, broken.count}, NULL, &set) == ARGAND_RESULT_INVALID_ARGUMENT);
    broken = file;
    broken.data[20 + 4] = 13;                                                   /* name too long */
    CHECK(argand_tdf_decode((ArgandByteView){(const char *)broken.data, broken.count}, NULL, &set) == ARGAND_RESULT_INVALID_ARGUMENT);
    broken = file;
    broken.data[20 + 213] = 1;                                                  /* 'A' one column too narrow */
    CHECK(argand_tdf_decode((ArgandByteView){(const char *)broken.data, broken.count}, NULL, &set) == ARGAND_RESULT_INVALID_ARGUMENT);
    broken = file;
    broken.data[20 + 25] = 0xf0;                                                /* offset past the block */
    CHECK(argand_tdf_decode((ArgandByteView){(const char *)broken.data, broken.count}, NULL, &set) == ARGAND_RESULT_INVALID_ARGUMENT);
    broken = file;
    broken.data[20 + 23] = 0xff; broken.data[20 + 24] = 0xff;                   /* block beyond the file */
    CHECK(argand_tdf_decode((ArgandByteView){(const char *)broken.data, broken.count}, NULL, &set) == ARGAND_RESULT_INVALID_ARGUMENT);
    unsigned long long state = 2030;
    for (int round = 0; round < 30000; ++round) {
        broken = file;
        for (int f = 0; f < 1 + round % 5; ++f) {
            state ^= state << 13; state ^= state >> 7; state ^= state << 17;
            broken.data[20 + state % (file.count - 20)] ^= (unsigned char)(1u << (state >> 40) % 8);
        }
        const ArgandResult r = argand_tdf_decode((ArgandByteView){(const char *)broken.data, broken.count}, NULL, &set);
        CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_INVALID_ARGUMENT);
        if (set) {
            ArgandTdfOutlineStyle style;
            for (int i = 0; i < 18; ++i) style.glyphs[i] = '#';
            for (size_t f = 0; f < argand_tdf_font_count(set); ++f) {
                const ArgandTdfTextOptions o = {.font = f, .outline = &style, .space_columns = 2};
                ArgandCellArt *art = NULL;
                CHECK(argand_tdf_render(set, (ArgandByteView){"AB !~ \xff", 7}, &o, NULL, &art) == ARGAND_RESULT_OK);
                const ArgandCellArtView v = argand_cell_art_view(art);
                for (size_t i = 0; i < (size_t)v.size.columns * v.size.rows; ++i) CHECK(argand_art_cell_valid(v.cells[i]));
                argand_cell_art_destroy(art);
            }
        }
        argand_tdf_destroy(set);
        set = NULL;
    }
    for (long fail = 0;; ++fail) {
        Budget budget = {fail, 0};
        const ArgandAllocator counted = {.context = &budget, .allocate = allocate, .release = release};
        const ArgandResult r = argand_tdf_decode((ArgandByteView){(const char *)file.data, file.count}, &counted, &set);
        if (r == ARGAND_RESULT_OK) {
            argand_tdf_destroy(set);
            CHECK(budget.live == 0 && fail == 3);
            break;
        }
        CHECK(r == ARGAND_RESULT_ALLOCATION_FAILED && budget.live == 0);
    }
}

int main(void)
{
    lettering();
    descenders();
    malformed();
    return 0;
}
