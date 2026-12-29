/* The characters that are geometry, as pixels: the rules of the GTK window (gtk_host_paint.c) and of the web page
 * (gallery/web/glyphs.mjs), without cairo or a canvas. */
#include <argand/cell_shape.h>

#include <math.h>
#include <string.h>

#include "glyph_outlines.inc"

#define COUNT(a) (sizeof(a) / sizeof *(a))

/* `at` is NULL when only the question is asked whether there is a shape. */
typedef struct Pixels {
    uint8_t *at;
    int w, h;
} Pixels;

static void fill(const Pixels *p, double x, double y, double w, double h, uint8_t how)
{
    const int x0 = x > 0 ? (int)x : 0, y0 = y > 0 ? (int)y : 0;
    const int x1 = x + w < p->w ? (int)(x + w) : p->w, y1 = y + h < p->h ? (int)(y + h) : p->h;
    for (int row = y0; row < y1; ++row)
        if (x1 > x0) memset(p->at + (size_t)row * (size_t)p->w + x0, how, (size_t)(x1 - x0));
}

static void rect(const Pixels *p, double x0, double y0, double x1, double y1)
{
    const double a = round(x0), b = round(y0);
    fill(p, a, b, fmax(1, round(x1) - a), fmax(1, round(y1) - b), 255);
}

static double light(const Pixels *p) { return fmax(1, round(p->w / 9.0)); }

/* Arms of U+2500..U+257F as up, right, down, left: 1 light, 2 heavy, 3 double. */
static const char box_2500[][5] = {"0101", "0202", "1010", "2020"};
static const char box_250c[][5] = {
    "0110", "0210", "0120", "0220", "0011", "0012", "0021", "0022", "1100", "1200", "2100", "2200",
    "1001", "1002", "2001", "2002", "1110", "1210", "2110", "1120", "2120", "2210", "1220", "2220",
    "1011", "1012", "2011", "1021", "2021", "2012", "1022", "2022", "0111", "0112", "0211", "0212",
    "0121", "0122", "0221", "0222", "1101", "1102", "1201", "1202", "2101", "2102", "2201", "2202",
    "1111", "1112", "1211", "1212", "2111", "1121", "2121", "2112", "2211", "1122", "1221", "2212",
    "1222", "2122", "2221", "2222"};
static const char box_2550[][5] = {
    "0303", "3030", "0310", "0130", "0330", "0013", "0031", "0033", "1300", "3100", "3300", "1003",
    "3001", "3003", "1310", "3130", "3330", "1013", "3031", "3033", "0313", "0131", "0333", "1303",
    "3101", "3303", "1313", "3131", "3333"};
static const char box_2574[][5] = {"0001", "1000", "0100", "0010", "0002", "2000", "0200", "0020", "0201", "1020", "0102", "2010"};

static const char *box_arms(uint32_t cp)
{
    if (cp >= 0x2500 && cp < 0x2500 + COUNT(box_2500)) return box_2500[cp - 0x2500];
    if (cp >= 0x250c && cp < 0x250c + COUNT(box_250c)) return box_250c[cp - 0x250c];
    if (cp >= 0x2550 && cp < 0x2550 + COUNT(box_2550)) return box_2550[cp - 0x2550];
    if (cp >= 0x2574 && cp < 0x2574 + COUNT(box_2574)) return box_2574[cp - 0x2574];
    return NULL;
}

static void box_lines(const Pixels *p, const char *arms)
{
    const double w = p->w, h = p->h, t1 = light(p), t2 = fmax(t1 + 1, round(t1 * 2)), half = t1 / 2;
    const double cx = floor(w / 2), cy = floor(h / 2);
    const int up = arms[0] - '0', right = arms[1] - '0', down = arms[2] - '0', left = arms[3] - '0';
    const int vertical = up % 3 > down % 3 ? up % 3 : down % 3, horizontal = left % 3 > right % 3 ? left % 3 : right % 3;
    const bool double_v = up == 3 || down == 3, double_h = left == 3 || right == 3;
    /* How far an arm goes past the middle, so that it closes the corner with those across it. */
    const double past_h = double_v ? t1 + ceil(half) : vertical ? ceil((vertical == 2 ? t2 : t1) / 2) : 0;
    const double past_v = double_h ? t1 + ceil(half) : horizontal ? ceil((horizontal == 2 ? t2 : t1) / 2) : 0;
    const double r = right == 2 ? t2 : t1, l = left == 2 ? t2 : t1, d = down == 2 ? t2 : t1, u = up == 2 ? t2 : t1;
    if (right % 3) rect(p, cx - past_h, cy - r / 2, w, cy - r / 2 + r);
    if (left % 3) rect(p, 0, cy - l / 2, cx + past_h, cy - l / 2 + l);
    if (down % 3) rect(p, cx - d / 2, cy - past_v, cx - d / 2 + d, h);
    if (up % 3) rect(p, cx - u / 2, 0, cx - u / 2 + u, cy + past_v);
    for (int s = -1; s <= 1; s += 2) {
        const double x = cx + s * t1 - half, y = cy + s * t1 - half;
        if (right == 3) rect(p, ((s < 0 ? up : down) ? cx + t1 : cx - t1) - half, y, w, y + t1);
        if (left == 3) rect(p, 0, y, ((s < 0 ? up : down) ? cx - t1 : cx + t1) - half + t1, y + t1);
        if (down == 3) rect(p, x, ((s < 0 ? left : right) ? cy + t1 : cy - t1) - half, x + t1, h);
        if (up == 3) rect(p, x, 0, x + t1, ((s < 0 ? left : right) ? cy - t1 : cy + t1) - half + t1);
    }
}

/* Dashed lines come in fours: light and heavy, level and upright. */
static int dashes_of(uint32_t cp)
{
    return cp >= 0x2504 && cp <= 0x2507 ? 3 : cp >= 0x2508 && cp <= 0x250b ? 4 : cp >= 0x254c && cp <= 0x254f ? 2 : 0;
}

static void dash_lines(const Pixels *p, uint32_t cp, int n)
{
    const bool level = !(cp & 2);
    const double t = light(p) * (cp & 1 ? 2 : 1), step = (level ? p->w : p->h) / (double)n, on = step * 0.6;
    const double across = floor((level ? p->h : p->w) / 2.0) - t / 2;
    for (int i = 0; i < n; ++i) {
        const double a = i * step + (step - on) / 2;
        if (level) rect(p, a, across, a + on, across + t);
        else rect(p, across, a, across + t, a + on);
    }
}

/* The pixels of a line `thick` wide whose middle is `away` from them. */
static void stroke(uint8_t *at, double away, double thick)
{
    const double a = thick / 2 + 0.5 - away;
    const uint8_t how = a <= 0 ? 0 : a >= 1 ? 255 : (uint8_t)(a * 255 + 0.5);
    if (how > *at) *at = how;
}

/* A rounded corner: a quarter of a circle between two straight arms, which are at least a pixel long, so that the next
 * cell's line goes on from a whole one. */
static void arc_corner(const Pixels *p, uint32_t cp)
{
    const double t = light(p), odd = fmod(t, 2) != 0 ? 0.5 : 0, r = fmax((p->w < p->h ? p->w : p->h) / 2.0 - 1, 0);
    const double cx = floor(p->w / 2.0) + odd, cy = floor(p->h / 2.0) + odd;
    const double sx = cp == 0x256d || cp == 0x2570 ? 1 : -1, sy = cp == 0x256d || cp == 0x256e ? 1 : -1;
    for (int y = 0; y < p->h; ++y)
        for (int x = 0; x < p->w; ++x) {
            /* From the middle, along the arms. */
            const double ax = (x + 0.5 - cx) * sx, ay = (y + 0.5 - cy) * sy;
            uint8_t *at = p->at + (size_t)y * (size_t)p->w + x;
            if (ax < r && ay < r) stroke(at, fabs(sqrt((ax - r) * (ax - r) + (ay - r) * (ay - r)) - r), t);
            else if (ay >= r && ay >= ax) stroke(at, fabs(ax), t);
            else stroke(at, fabs(ay), t);
        }
}

static void diagonal(const Pixels *p, uint32_t cp)
{
    const double w = p->w, h = p->h, long_ = sqrt(w * w + h * h), t = light(p);
    for (int y = 0; y < p->h; ++y)
        for (int x = 0; x < p->w; ++x) {
            uint8_t *at = p->at + (size_t)y * (size_t)p->w + x;
            if (cp != 0x2572) stroke(at, fabs((x + 0.5) * h + (y + 0.5) * w - w * h) / long_, t);
            if (cp != 0x2571) stroke(at, fabs((x + 0.5) * h - (y + 0.5) * w) / long_, t);
        }
}

static void braille(const Pixels *p, unsigned bits)
{
    static const uint8_t dots[8][2] = {{0, 0}, {0, 1}, {0, 2}, {1, 0}, {1, 1}, {1, 2}, {0, 3}, {1, 3}};
    const double sw = p->w / 2.0, sh = p->h / 4.0, d = fmax(1, round((sw < sh ? sw : sh) * 0.62));
    for (unsigned k = 0; k < 8; ++k)
        if (bits & (1u << k)) fill(p, round(dots[k][0] * sw + (sw - d) / 2), round(dots[k][1] * sh + (sh - d) / 2), d, d, 255);
}

/* The parts of a cell cut in 2 x `rows`: bit k is part k, two to a row from the upper left. */
static void parts(const Pixels *p, unsigned bits, int rows)
{
    for (int k = 0; k < rows * 2; ++k)
        if (bits & (1u << k))
            rect(p, k % 2 * p->w / 2.0, k / 2 * p->h / (double)rows, (k % 2 + 1) * p->w / 2.0, (k / 2 + 1) * p->h / (double)rows);
}

static void blocks(const Pixels *p, uint32_t cp)
{
    static const uint8_t quadrants[] = {4, 8, 1, 13, 9, 7, 11, 2, 6, 14};
    const double w = p->w, h = p->h;
    if (cp == 0x2580) rect(p, 0, 0, w, h / 2);
    else if (cp <= 0x2588) rect(p, 0, h * (1 - (cp - 0x2580) / 8.0), w, h);
    else if (cp <= 0x258f) rect(p, 0, 0, w * ((0x2590 - cp) / 8.0), h);
    else if (cp == 0x2590) rect(p, w / 2, 0, w, h);
    else if (cp <= 0x2593) fill(p, 0, 0, w, h, (uint8_t)((cp - 0x2590) * 255 / 4.0 + 0.5));
    else if (cp == 0x2594) rect(p, 0, 0, w, h / 8);
    else if (cp == 0x2595) rect(p, w * 7 / 8, 0, w, h);
    else parts(p, quadrants[cp - 0x2596], 2);
}

static unsigned sextant_of(uint32_t cp)
{
    unsigned bits = cp - 0x1fb00 + 1;     /* The code points pass over the left half and the right half. */
    if (bits >= 21) ++bits;
    if (bits >= 42) ++bits;
    return bits;
}

static unsigned octant_of(uint32_t cp)
{
    if (cp >= 0x1cd00 && cp <= 0x1cde5) return octant_parts[cp - 0x1cd00];
    for (size_t i = 0; i < COUNT(octants_elsewhere); ++i)
        if (octants_elsewhere[i].scalar == cp) return octants_elsewhere[i].parts;
    return 0;
}

/* A shape with straight sides. Eight lines through each row of pixels, each measured exactly along the row. */
static void outline(const Pixels *p, const double (*at)[2], unsigned points)
{
    enum { LINES = 8, MOST = 6 };
    for (int y = 0; y < p->h; ++y) {
        double cuts[LINES][MOST];
        unsigned count[LINES] = {0};
        for (int i = 0; i < LINES; ++i) {
            const double line = y + (i + 0.5) / LINES;
            for (unsigned k = 0; k < points; ++k) {
                const double *a = at[k], *b = at[(k + 1) % points];
                if ((a[1] <= line) == (b[1] <= line)) continue;
                const double x = a[0] + (b[0] - a[0]) * (line - a[1]) / (b[1] - a[1]);
                unsigned n = count[i]++;
                for (; n && cuts[i][n - 1] > x; --n) cuts[i][n] = cuts[i][n - 1];
                cuts[i][n] = x;
            }
        }
        for (int x = 0; x < p->w; ++x) {
            double sum = 0;
            for (int i = 0; i < LINES; ++i)
                for (unsigned n = 0; n + 1 < count[i]; n += 2) sum += fmax(0, fmin(x + 1, cuts[i][n + 1]) - fmax(x, cuts[i][n]));
            p->at[(size_t)y * (size_t)p->w + x] = (uint8_t)(sum * 255 / LINES + 0.5);
        }
    }
}

static void wedge(const Pixels *p, uint32_t cp)
{
    double at[5][2];
    const unsigned n = cp - 0x1fb3c, points = wedge_outlines[n].points;
    for (unsigned i = 0; i < points; ++i) {
        at[i][0] = round(p->w * wedge_outlines[n].at[i][0] / 6.0);     /* Whole pixels: a slope goes on from cell to cell. */
        at[i][1] = round(p->h * wedge_outlines[n].at[i][1] / 6.0);
    }
    outline(p, (const double (*)[2])at, points);
}

static void corner(const Pixels *p, uint32_t cp)
{
    double at[3][2];
    for (unsigned i = 0, n = 0; i < 4; ++i) {
        if (i == cp - 0x25e2) continue;     /* The corner it does not reach. */
        at[n][0] = i == 1 || i == 2 ? p->w : 0;
        at[n++][1] = i >= 2 ? p->h : 0;
    }
    outline(p, (const double (*)[2])at, 3);
}

ArgandResult argand_cell_shape(uint32_t cp, uint32_t width, uint32_t height, uint8_t *coverage, size_t capacity, bool *drawn)
{
    if (!drawn || !width || !height || width > ARGAND_CELL_SHAPE_SIDE || height > ARGAND_CELL_SHAPE_SIDE) return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t size = (size_t)width * height;
    if (coverage ? capacity < size : capacity != 0) return ARGAND_RESULT_INVALID_ARGUMENT;
    const char *arms = box_arms(cp);
    const int dashes = dashes_of(cp);
    const unsigned octant = octant_of(cp);
    *drawn = arms || dashes || octant || (cp >= 0x256d && cp <= 0x2573) || (cp >= 0x2580 && cp <= 0x259f) || (cp >= 0x25e2 && cp <= 0x25e5) ||
             (cp >= 0x2800 && cp <= 0x28ff) || (cp >= 0x1fb00 && cp <= 0x1fb6f);
    if (!*drawn || !coverage) return ARGAND_RESULT_OK;
    memset(coverage, 0, size);
    const Pixels p = {coverage, (int)width, (int)height};
    if (arms) box_lines(&p, arms);
    else if (dashes) dash_lines(&p, cp, dashes);
    else if (octant) parts(&p, octant, 4);
    else if (cp >= 0x256d && cp <= 0x2570) arc_corner(&p, cp);
    else if (cp >= 0x2571 && cp <= 0x2573) diagonal(&p, cp);
    else if (cp >= 0x2580 && cp <= 0x259f) blocks(&p, cp);
    else if (cp >= 0x25e2 && cp <= 0x25e5) corner(&p, cp);
    else if (cp >= 0x2800 && cp <= 0x28ff) braille(&p, cp - 0x2800);
    else if (cp <= 0x1fb3b) parts(&p, sextant_of(cp), 3);
    else wedge(&p, cp);
    return ARGAND_RESULT_OK;
}
