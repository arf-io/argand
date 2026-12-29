/* Cell shapes: every one there is, how they meet, and what is refused. */
#include <argand/cell_shape.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

enum { W = 18, H = 38 };

typedef struct Shape { uint8_t at[H][W]; } Shape;

static Shape shape(uint32_t scalar)
{
    Shape s;
    bool drawn = false;
    memset(&s, 7, sizeof s);
    CHECK(argand_cell_shape(scalar, W, H, &s.at[0][0], sizeof s, &drawn) == ARGAND_RESULT_OK && drawn);
    return s;
}

static bool has(uint32_t scalar)
{
    bool drawn = false;
    CHECK(argand_cell_shape(scalar, W, H, NULL, 0, &drawn) == ARGAND_RESULT_OK);
    return drawn;
}

static double mean(const Shape *s)
{
    double sum = 0;
    for (int i = 0; i < W * H; ++i) sum += (&s->at[0][0])[i];
    return sum / (W * H) / 255;
}

static bool near(double a, double b, double most) { return a - b < most && b - a < most; }

static void all_of_them(void)
{
    static const uint32_t ranges[][2] = {{0x2500, 0x259f}, {0x25e2, 0x25e5}, {0x2801, 0x28ff}, {0x1fb00, 0x1fb6f}, {0x1cd00, 0x1cde5}};
    static const uint32_t alone[] = {0x1cea0, 0x1cea3, 0x1cea8, 0x1ceab, 0x1fb82, 0x1fb85, 0x1fbe6, 0x1fbe7};
    static const uint32_t text[] = {0, ' ', 'A', 0x24ff, 0x25a0, 0x25e1, 0x25e6, 0x27ff, 0x2900, 0x1caff, 0x1fb70, 0x1cde6, 0x4e00, 0x10ffff, 0xffffffff};
    for (size_t i = 0; i < sizeof ranges / sizeof *ranges; ++i)
        for (uint32_t c = ranges[i][0]; c <= ranges[i][1]; ++c) {
            const Shape s = shape(c);
            CHECK(has(c) && mean(&s) > 0.005);
            /* The smallest and the largest that a host may ask for. */
            uint8_t one = 0;
            bool drawn = false;
            CHECK(argand_cell_shape(c, 1, 1, &one, 1, &drawn) == ARGAND_RESULT_OK && drawn);
        }
    for (size_t i = 0; i < sizeof alone / sizeof *alone; ++i) CHECK(has(alone[i]));
    for (size_t i = 0; i < sizeof text / sizeof *text; ++i) {
        uint8_t kept[4] = {1, 2, 3, 4};
        bool drawn = true;
        CHECK(argand_cell_shape(text[i], 2, 2, kept, 4, &drawn) == ARGAND_RESULT_OK && !drawn);
        CHECK(kept[0] == 1 && kept[3] == 4);
    }
    const Shape none = shape(0x2800);
    CHECK(mean(&none) == 0);
}

static void blocks(void)
{
    const Shape full = shape(0x2588), up = shape(0x2580), down = shape(0x2584), left = shape(0x258c), right = shape(0x2590);
    CHECK(mean(&full) == 1);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            CHECK(up.at[y][x] == (y < H / 2 ? 255 : 0) && up.at[y][x] + down.at[y][x] == 255);
            CHECK(left.at[y][x] == (x < W / 2 ? 255 : 0) && left.at[y][x] + right.at[y][x] == 255);
        }
    for (int n = 1; n <= 3; ++n) {
        const Shape shade = shape(0x2590 + (uint32_t)n);
        CHECK(near(mean(&shade), n / 4.0, 0.003));
    }
    for (int n = 1; n <= 8; ++n) {
        const Shape high = shape(0x2580 + (uint32_t)n), wide = shape(0x2590 - (uint32_t)n);
        CHECK(near(mean(&high), n / 8.0, 0.03) && high.at[H - 1][0] == 255);
        CHECK(near(mean(&wide), n / 8.0, 0.03) && wide.at[0][0] == 255);
    }
    /* A part is where its bit says: the sextants pass over the two halves, the octants stand in several places. */
    const Shape sextant = shape(0x1fb00), last = shape(0x1fb3b), octant = shape(0x1cea8), dot = shape(0x2801);
    CHECK(sextant.at[0][0] == 255 && !sextant.at[0][W - 1] && !sextant.at[H - 1][0] && near(mean(&sextant), 1 / 6.0, 0.03));
    CHECK(!last.at[0][0] && last.at[0][W - 1] == 255 && last.at[H - 1][0] == 255 && near(mean(&last), 5 / 6.0, 0.03));
    CHECK(octant.at[0][0] == 255 && !octant.at[H / 2][0] && !octant.at[0][W - 1] && near(mean(&octant), 1 / 8.0, 0.03));
    CHECK(dot.at[4][4] == 255 && !dot.at[4][W - 4] && !dot.at[H - 4][4]);
}

static void slopes(void)
{
    /* Two halves of a cell are the whole cell, and a wedge and the one that is cut out of it too. */
    static const uint32_t pairs[][2] = {{0x25e2, 0x25e4}, {0x25e3, 0x25e5}, {0x1fb3c, 0x1fb52}, {0x1fb41, 0x1fb57}, {0x1fb68, 0x1fb6c}};
    for (size_t i = 0; i < sizeof pairs / sizeof *pairs; ++i) {
        const Shape a = shape(pairs[i][0]), b = shape(pairs[i][1]);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const int both = a.at[y][x] + b.at[y][x];
                CHECK(both >= 253 && both <= 257);
            }
    }
    const Shape corner = shape(0x25e2), back = shape(0x25e3), rise = shape(0x2571), fall = shape(0x2572), cross = shape(0x2573);
    CHECK(near(mean(&corner), 0.5, 0.01) && corner.at[H - 1][W - 1] == 255 && !corner.at[0][0] && back.at[H - 1][0] == 255);
    CHECK(rise.at[0][W - 1] > 100 && rise.at[H - 1][0] > 100 && !rise.at[0][0] && rise.at[H / 2][W / 2] > 100);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            CHECK(rise.at[y][x] == fall.at[y][W - 1 - x]);
            CHECK(cross.at[y][x] == (rise.at[y][x] > fall.at[y][x] ? rise.at[y][x] : fall.at[y][x]));
        }
}

/* What a shape has at one side of the cell: 0 up, 1 right, 2 down, 3 left. */
static void side(uint32_t scalar, int which, uint8_t out[H])
{
    const Shape s = shape(scalar);
    memset(out, 0, H);
    for (int i = 0; i < (which % 2 ? H : W); ++i) out[i] = which == 0 ? s.at[0][i] : which == 1 ? s.at[i][W - 1] : which == 2 ? s.at[H - 1][i] : s.at[i][0];
}

static void meets(uint32_t a, int from, uint32_t b, int to)
{
    uint8_t one[H], other[H];
    side(a, from, one);
    side(b, to, other);
    if (memcmp(one, other, H)) { fprintf(stderr, "U+%04X does not meet U+%04X\n", (unsigned)a, (unsigned)b); exit(1); }
}

static void lines(void)
{
    uint8_t empty[H] = {0}, at[H];
    meets(0x2500, 1, 0x2500, 3);
    meets(0x2500, 1, 0x253c, 3);
    meets(0x2502, 2, 0x253c, 0);
    meets(0x2501, 1, 0x254b, 3);
    meets(0x2550, 1, 0x256c, 3);
    meets(0x2551, 2, 0x2566, 2);
    meets(0x2500, 3, 0x250c, 1);
    meets(0x2500, 1, 0x2510, 3);
    /* Rounded corners go into the same straight lines. */
    meets(0x256d, 1, 0x2500, 3);
    meets(0x256d, 2, 0x2502, 0);
    meets(0x256e, 3, 0x2500, 1);
    meets(0x256f, 0, 0x2502, 2);
    meets(0x2570, 1, 0x2500, 3);
    side(0x256d, 0, at);
    CHECK(!memcmp(at, empty, H));
    side(0x250c, 3, at);
    CHECK(!memcmp(at, empty, H));
    const Shape light = shape(0x2500), heavy = shape(0x2501), twice = shape(0x2550), dashed = shape(0x2504), upright = shape(0x2506);
    CHECK(near(mean(&heavy), mean(&light) * 2, 0.002) && near(mean(&twice), mean(&light) * 2, 0.002) && mean(&dashed) < mean(&light));
    int gaps = 0;
    for (int y = 1; y < H; ++y) gaps += upright.at[y - 1][W / 2] && !upright.at[y][W / 2];
    CHECK(gaps == 3);
}

static void refused(void)
{
    uint8_t at[16];
    bool drawn = false;
    CHECK(argand_cell_shape(0x2588, 4, 4, at, 16, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_shape(0x2588, 0, 4, at, 16, &drawn) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_shape(0x2588, 4, 0, at, 16, &drawn) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_shape(0x2588, 4, 4, at, 15, &drawn) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_shape(0x2588, 4, 4, NULL, 16, &drawn) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_shape(0x2588, ARGAND_CELL_SHAPE_SIDE + 1, 1, at, 16, &drawn) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_shape(0x2588, 1, UINT32_MAX, at, 16, &drawn) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(!drawn);
}

int main(void)
{
    all_of_them();
    blocks();
    slopes();
    lines();
    refused();
    puts("cell shapes: ok");
    return 0;
}
