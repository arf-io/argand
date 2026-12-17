/* Cell art: ANSI and word decoding, malformed input, allocation failure,
 * and the flatten-and-mix composition inside a tree.
 *   argand_cell_art --ansi MAX_COLUMNS MAX_ROWS MAX_CELLS < art
 * prints the decoded art as JSON, for comparison with another ANSI reader. */
#include <argand/cell_art.h>
#include <argand/layout.h>
#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

#define TEXT(s) ((ArgandByteView){(s), sizeof(s) - 1})

typedef struct Budget { long remaining, live, allocations; } Budget;

static void *budget_allocate(void *context, size_t bytes, size_t alignment)
{
    Budget *b = context;
    (void)alignment;
    if (b->remaining == 0) return NULL;
    if (b->remaining > 0) --b->remaining;
    ++b->live;
    ++b->allocations;
    return malloc(bytes);
}

static void budget_release(void *context, void *address, size_t bytes, size_t alignment)
{
    Budget *b = context;
    (void)bytes; (void)alignment;
    --b->live;
    free(address);
}

static uint32_t rgb(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }

static ArgandDrawnCell at(const ArgandCellArt *art, uint32_t x, uint32_t y)
{
    const ArgandCellArtView v = argand_cell_art_view(art);
    return v.cells[(size_t)y * v.size.columns + x];
}

static ArgandCellArt *ansi(const char *text, const ArgandAnsiArtOptions *options, ArgandResult expect)
{
    ArgandCellArt *art = NULL;
    const ArgandResult result = argand_cell_art_decode_ansi((ArgandByteView){text, strlen(text)}, options, NULL, &art);
    if (result != expect) {
        fprintf(stderr, "decode %d, expected %d for \"%s\"\n", (int)result, (int)expect, text);
        exit(EXIT_FAILURE);
    }
    CHECK((art != NULL) == (result == ARGAND_RESULT_OK));
    return art;
}

static void decoding(void)
{
    ArgandCellArt *art = ansi("\x1b[31mA\x1b[1mB\x1b[0;44mC\n\x1b[38;5;196;48;2;1;2;3mD", NULL, ARGAND_RESULT_OK);
    CHECK(argand_cell_art_view(art).size.columns == 3 && argand_cell_art_view(art).size.rows == 2);
    CHECK(at(art, 0, 0).scalar == 'A' && rgb(at(art, 0, 0).foreground) == 0xaa0000);
    CHECK(rgb(at(art, 1, 0).foreground) == 0xff5555);              /* bold brightens 31 */
    CHECK(rgb(at(art, 2, 0).foreground) == 0xdddddd && rgb(at(art, 2, 0).background) == 0x0000aa);
    CHECK(rgb(at(art, 0, 1).foreground) == 0xff0000 && rgb(at(art, 0, 1).background) == 0x010203);
    CHECK(at(art, 1, 1).scalar == 0 && rgb(at(art, 1, 1).foreground) == 0xdddddd);  /* padding */
    argand_cell_art_destroy(art);

    /* OSC, DCS and other sequences are dropped; cursor movement is not art. */
    art = ansi("\x1b]0;title\x07" "a\x1b[2Kb\x1bPdata\x1b\\c\x1b[5;5Hd\x1b(Be", NULL, ARGAND_RESULT_OK);
    /* ESC ( takes one character and leaves the B. */
    CHECK(argand_cell_art_view(art).size.columns == 6);
    CHECK(at(art, 0, 0).scalar == 'a' && at(art, 1, 0).scalar == 'b' && at(art, 2, 0).scalar == 'c' &&
          at(art, 3, 0).scalar == 'd' && at(art, 4, 0).scalar == 'B' && at(art, 5, 0).scalar == 'e');
    argand_cell_art_destroy(art);

    art = ansi("", NULL, ARGAND_RESULT_OK);
    CHECK(argand_cell_art_view(art).size.columns == 1 && argand_cell_art_view(art).size.rows == 1 && at(art, 0, 0).scalar == 0);
    argand_cell_art_destroy(art);
    art = ansi("x\n\n\n", NULL, ARGAND_RESULT_OK);                   /* trailing empty rows dropped */
    CHECK(argand_cell_art_view(art).size.rows == 1);
    argand_cell_art_destroy(art);

    /* A malformed SGR is ignored; out-of-range colors are errors. */
    art = ansi("\x1b[3:1m\x1b[1;x\x1b[99999999999999999999mz", NULL, ARGAND_RESULT_OK);
    /* ESC [ 1 ; x is a whole CSI with final byte x, so only z is art. */
    CHECK(argand_cell_art_view(art).size.columns == 1 && at(art, 0, 0).scalar == 'z' &&
          rgb(at(art, 0, 0).foreground) == 0xdddddd);
    argand_cell_art_destroy(art);
    ansi("\x1b[38;5;256mz", NULL, ARGAND_RESULT_INVALID_ARGUMENT);
    ansi("\x1b[38;5;99999999999999999999mz", NULL, ARGAND_RESULT_INVALID_ARGUMENT);
    ansi("\x1b[48;2;1;256;3mz", NULL, ARGAND_RESULT_INVALID_ARGUMENT);
    ansi("\xff", NULL, ARGAND_RESULT_INVALID_ARGUMENT);
    ansi("\xc0\x80", NULL, ARGAND_RESULT_INVALID_ARGUMENT);          /* overlong */
    ansi("\xed\xa0\x80", NULL, ARGAND_RESULT_INVALID_ARGUMENT);      /* surrogate */
    ansi("\xf4\x90\x80\x80", NULL, ARGAND_RESULT_INVALID_ARGUMENT);  /* above U+10FFFF */

    const ArgandAnsiArtOptions narrow = {.max_columns = 3, .max_rows = 2, .max_cells = 0};
    ansi("abcd", &narrow, ARGAND_RESULT_OUT_OF_RANGE);
    ansi("a\nb\nc", &narrow, ARGAND_RESULT_OUT_OF_RANGE);
    art = ansi("a\nb\n \n", &narrow, ARGAND_RESULT_OK);              /* blank rows past the bound pass */
    argand_cell_art_destroy(art);

    /* The cell budget is checked before the grid is allocated. */
    Budget budget = {-1, 0, 0};
    const ArgandAllocator counted = {.context = &budget, .allocate = budget_allocate, .release = budget_release};
    const ArgandAnsiArtOptions tight = {.max_columns = 0, .max_rows = 0, .max_cells = 5};
    ArgandCellArt *none = NULL;
    CHECK(argand_cell_art_decode_ansi(TEXT("abc\nabc"), &tight, &counted, &none) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(!none && budget.allocations == 1 && budget.live == 0);

    const uint32_t words[] = {'N', 0x112233, 0x445566, 0, 0, 0};
    CHECK(argand_cell_art_from_words(words, 6, (ArgandCellSize){2, 1}, NULL, &art) == ARGAND_RESULT_OK);
    CHECK(at(art, 0, 0).scalar == 'N' && rgb(at(art, 0, 0).background) == 0x445566 && at(art, 1, 0).scalar == 0);
    argand_cell_art_destroy(art);
    const uint32_t surrogate[] = {0xd800, 0, 0}, wide[] = {'A', 0x1000000, 0}, control[] = {7, 0, 0};
    CHECK(argand_cell_art_from_words(surrogate, 3, (ArgandCellSize){1, 1}, NULL, &art) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_art_from_words(wide, 3, (ArgandCellSize){1, 1}, NULL, &art) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_art_from_words(control, 3, (ArgandCellSize){1, 1}, NULL, &art) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_art_from_words(words, 5, (ArgandCellSize){2, 1}, NULL, &art) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_art_from_words(words, 6, (ArgandCellSize){0x80000000u, 0x80000000u}, NULL, &art) ==
          ARGAND_RESULT_INVALID_ARGUMENT);
}

static uint64_t next(uint64_t *state)
{
    *state ^= *state << 13;
    *state ^= *state >> 7;
    *state ^= *state << 17;
    return *state;
}

/* Every prefix and thousands of seeded corruptions decode or fail cleanly,
 * and every failed allocation releases what came before it. */
static void malformed(void)
{
    static const char sample[] = "\x1b[1;31m\xe2\x96\x88\xe2\x96\x80\x1b[0m \x1b[38;2;10;20;30;48;5;17m\xc3\xa9x\r\n"
                                 "\x1b]8;;link\x1b\\\x1b[7m\xf0\x9f\x8c\x99\x1bP+q\x1b\\\x1b[m end";
    const size_t length = sizeof sample - 1;
    for (size_t cut = 0; cut <= length; ++cut) {
        ArgandCellArt *art = NULL;
        const ArgandResult r = argand_cell_art_decode_ansi((ArgandByteView){sample, cut}, NULL, NULL, &art);
        CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_INVALID_ARGUMENT);
        argand_cell_art_destroy(art);
    }
    uint64_t state = 2030;
    char buffer[sizeof sample];
    for (int round = 0; round < 20000; ++round) {
        memcpy(buffer, sample, length);
        const int flips = 1 + (int)(next(&state) % 6);
        for (int f = 0; f < flips; ++f) buffer[next(&state) % length] ^= (char)(1u << (next(&state) % 8));
        const ArgandAnsiArtOptions bounds = {.max_columns = (uint32_t)(next(&state) % 8), .max_rows = (uint32_t)(next(&state) % 3),
                                             .max_cells = next(&state) % 40};
        ArgandCellArt *art = NULL;
        const ArgandResult r = argand_cell_art_decode_ansi((ArgandByteView){buffer, length}, round % 2 ? &bounds : NULL,
                                                           NULL, &art);
        CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_INVALID_ARGUMENT || r == ARGAND_RESULT_OUT_OF_RANGE);
        CHECK((art != NULL) == (r == ARGAND_RESULT_OK));
        if (art) {
            const ArgandCellArtView v = argand_cell_art_view(art);
            for (size_t i = 0; i < (size_t)v.size.columns * v.size.rows; ++i) CHECK(argand_art_cell_valid(v.cells[i]));
        }
        argand_cell_art_destroy(art);
    }
    for (long fail = 0;; ++fail) {
        Budget budget = {fail, 0, 0};
        const ArgandAllocator counted = {.context = &budget, .allocate = budget_allocate, .release = budget_release};
        ArgandCellArt *art = NULL;
        const ArgandResult r = argand_cell_art_decode_ansi((ArgandByteView){sample, length}, NULL, &counted, &art);
        if (r == ARGAND_RESULT_OK) {
            argand_cell_art_destroy(art);
            CHECK(budget.live == 0 && fail >= 3);
            break;
        }
        CHECK(r == ARGAND_RESULT_ALLOCATION_FAILED && budget.live == 0 && !art);
    }
}

static ArgandRgba hex(uint32_t v) { return (ArgandRgba){(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255}; }

/* The reference mix, per channel. */
static uint32_t reference_mix(uint32_t a, uint32_t b, double t)
{
    uint32_t o = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        const double x = (a >> shift) & 255, y = (b >> shift) & 255;
        o |= (uint32_t)(x + (y - x) * t + .5) << shift;
    }
    return o;
}

/* Art over a half block, braille, a full block and plain text, in a tree,
 * at several opacities: the result equals the reference rule. */
static void composition(void)
{
    static const uint32_t under_scalars[] = {0x2580, 0x28d5, 0x2588, 'q'};
    const uint32_t under_fg = 0x42b8bc, under_bg = 0x101319, art_fg = 0xe2d9c9, art_bg = 0x7e2244;
    ArgandDrawnCell under[4], over[4];
    for (int i = 0; i < 4; ++i) {
        under[i] = (ArgandDrawnCell){.scalar = under_scalars[i], .foreground = hex(under_fg), .background = hex(under_bg)};
        over[i] = (ArgandDrawnCell){.scalar = i == 3 ? 0 : (uint32_t)('A' + i), .foreground = hex(art_fg), .background = hex(art_bg)};
    }
    const double opacities[] = {0, .25, .5, .7, 1};
    for (size_t k = 0; k < sizeof opacities / sizeof *opacities; ++k) {
        ArgandTree *tree;
        CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
        ArgandNodeId root, a, b;
        const ArgandPanelOptions panel = {.fill = hex(0x0b1528)};
        const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_STACK};
        CHECK(argand_box_layout_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &stack, &root) == ARGAND_RESULT_OK);
        ArgandNodeId fill;
        CHECK(argand_panel_mount(tree, root, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &panel, &fill) == ARGAND_RESULT_OK);
        const ArgandCellArtOptions bottom = {.art = {.cells = under, .size = {4, 1}}, .opacity = 1, .mix = {.rounding = ARGAND_MIX_ROUND_NEAREST, .flatten = ARGAND_FLATTEN_COVERAGE}};
        const ArgandCellArtOptions top = {.art = {.cells = over, .size = {4, 1}}, .opacity = opacities[k], .mix = {.rounding = ARGAND_MIX_ROUND_NEAREST, .flatten = ARGAND_FLATTEN_COVERAGE}};
        CHECK(argand_cell_art_mount(tree, root, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &bottom, &a) == ARGAND_RESULT_OK);
        CHECK(argand_cell_art_mount(tree, root, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &top, &b) == ARGAND_RESULT_OK);
        CHECK(argand_tree_tick(tree, 0, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
        CHECK(argand_tree_publish(tree, (ArgandCellSize){6, 2}) == ARGAND_RESULT_OK);
        const ArgandFrame *frame = argand_tree_frame(tree);
        const double t = opacities[k];
        const uint32_t flat[4] = {reference_mix(under_bg, under_fg, .5), reference_mix(under_bg, under_fg, 5 / 8.0),
                                  under_fg, under_bg};
        for (int x = 0; x < 4; ++x) {
            ArgandCellView cell;
            CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, 0}, &cell) == ARGAND_RESULT_OK);
            if (x == 3 || t == 0) {   /* transparent art cell, or nothing drawn */
                CHECK(rgb(cell.style.background) == under_bg && rgb(cell.style.foreground) == under_fg);
                continue;
            }
            CHECK(cell.glyph.count == 1 && cell.glyph.data[0] == 'A' + x);
            if (rgb(cell.style.foreground) != reference_mix(flat[x], art_fg, t) ||
                rgb(cell.style.background) != reference_mix(flat[x], art_bg, t)) {
                fprintf(stderr, "opacity %g cell %d: %06x/%06x expected %06x/%06x\n", t, x,
                        rgb(cell.style.foreground), rgb(cell.style.background),
                        reference_mix(flat[x], art_fg, t), reference_mix(flat[x], art_bg, t));
                exit(EXIT_FAILURE);
            }
        }
        ArgandCellView beyond;
        CHECK(argand_frame_cell(frame, (ArgandCellPoint){4, 0}, &beyond) == ARGAND_RESULT_OK);
        CHECK(beyond.style.background.alpha == 0 && !beyond.glyph.count);   /* nothing past the art */
        /* Updating replaces the copy; invalid options leave the node alone. */
        ArgandCellArtOptions bad = top;
        bad.opacity = 2;
        CHECK(argand_cell_art_update(tree, b, &bad) == ARGAND_RESULT_INVALID_ARGUMENT);
        CHECK(argand_cell_art_update(tree, fill, &top) == ARGAND_RESULT_INVALID_ARGUMENT);
        CHECK(argand_cell_art_update(tree, b, &bottom) == ARGAND_RESULT_OK);
        argand_tree_destroy(tree);
    }
}

static int dump_ansi(int argc, char **argv)
{
    size_t capacity = 1 << 16, length = 0;
    char *bytes = malloc(capacity);
    for (size_t got; bytes && (got = fread(bytes + length, 1, capacity - length, stdin)) > 0;) {
        length += got;
        if (length == capacity) bytes = realloc(bytes, capacity *= 2);
    }
    if (!bytes) return EXIT_FAILURE;
    const ArgandAnsiArtOptions options = {.max_columns = (uint32_t)strtoul(argv[2], NULL, 10), .max_rows = (uint32_t)strtoul(argv[3], NULL, 10),
                                          .max_cells = strtoull(argv[4], NULL, 10)};
    (void)argc;
    ArgandCellArt *art = NULL;
    const ArgandResult r = argand_cell_art_decode_ansi((ArgandByteView){bytes, length}, &options, NULL, &art);
    free(bytes);
    if (r != ARGAND_RESULT_OK) {
        printf("{\"error\": \"%s\"}\n", r == ARGAND_RESULT_INVALID_ARGUMENT ? "invalid" :
               r == ARGAND_RESULT_OUT_OF_RANGE ? "range" : "other");
        return 0;
    }
    const ArgandCellArtView v = argand_cell_art_view(art);
    printf("{\"width\": %u, \"height\": %u, \"cells\": [", v.size.columns, v.size.rows);
    for (size_t i = 0; i < (size_t)v.size.columns * v.size.rows; ++i)
        printf("%s%u, %u, %u, 0", i ? ", " : "", v.cells[i].scalar, rgb(v.cells[i].foreground),
               rgb(v.cells[i].background));
    printf("]}\n");
    argand_cell_art_destroy(art);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 5 && !strcmp(argv[1], "--ansi")) return dump_ansi(argc, argv);
    decoding();
    malformed();
    composition();
    return 0;
}
