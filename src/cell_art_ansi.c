/* ANSI art import: which sequences are read and which are discarded,
 * how a malformed SGR is ignored and how rows are bounded. */
#include "cell_art_internal.h"

#include <string.h>

ARGAND_DECLARE_ALIGNMENT(uint32_t);

enum { ESC = 0x1b, BEL = 0x07 };
static const size_t max_input = 8u * 1024u * 1024u;
static const uint64_t default_cells = 8u * 1024u * 1024u;
static const uint32_t unstyled_ink = 0xddddddu;
static const uint32_t ansi16[16] = {
    0x000000, 0xaa0000, 0x00aa00, 0xaa5500, 0x0000aa, 0xaa00aa, 0x00aaaa, 0xaaaaaa,
    0x555555, 0xff5555, 0x55ff55, 0xffff55, 0x5555ff, 0xff55ff, 0x55ffff, 0xffffff
};

static ArgandResult decode_utf8(const unsigned char *b, size_t n, uint32_t *out, size_t *count)
{
    size_t k = 0;
    for (size_t i = 0; i < n;) {
        const unsigned c = b[i];
        uint32_t scalar, minimum;
        size_t more;
        if (c < 0x80) { scalar = c; more = 0; minimum = 0; }
        else if (c >= 0xc2 && c <= 0xdf) { scalar = c & 31u; more = 1; minimum = 0x80; }
        else if (c >= 0xe0 && c <= 0xef) { scalar = c & 15u; more = 2; minimum = 0x800; }
        else if (c >= 0xf0 && c <= 0xf4) { scalar = c & 7u; more = 3; minimum = 0x10000; }
        else return ARGAND_RESULT_INVALID_ARGUMENT;
        if (more > n - i - 1) return ARGAND_RESULT_INVALID_ARGUMENT;
        for (size_t m = 1; m <= more; ++m) {
            if ((b[i + m] & 0xc0) != 0x80) return ARGAND_RESULT_INVALID_ARGUMENT;
            scalar = (scalar << 6) | (b[i + m] & 63u);
        }
        if (scalar < minimum || scalar > 0x10ffff || (scalar >= 0xd800 && scalar <= 0xdfff))
            return ARGAND_RESULT_INVALID_ARGUMENT;
        out[k++] = scalar;
        i += more + 1;
    }
    *count = k;
    return ARGAND_RESULT_OK;
}

/* Python's str.isspace, which str.strip uses. */
static bool python_space(uint32_t c)
{
    return (c >= 0x09 && c <= 0x0d) || (c >= 0x1c && c <= 0x20) || c == 0x85 || c == 0xa0 ||
           c == 0x1680 || (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 ||
           c == 0x202f || c == 0x205f || c == 0x3000;
}

/* re.sub(r'\x1b\][^\x07\x1b]*(?:\x07|\x1b\\|$)', '', s) in place. */
static size_t remove_osc(uint32_t *s, size_t n)
{
    size_t w = 0;
    for (size_t i = 0; i < n;) {
        if (s[i] == ESC && i + 1 < n && s[i + 1] == ']') {
            size_t j = i + 2;
            while (j < n && s[j] != BEL && s[j] != ESC) ++j;
            if (j == n) { i = n; continue; }
            if (s[j] == BEL) { i = j + 1; continue; }
            if (j + 1 < n && s[j + 1] == '\\') { i = j + 2; continue; }
        }
        s[w++] = s[i++];
    }
    return w;
}

/* re.sub(r'\x1b[P^_].*?(?:\x1b\\|$)', '', s, flags=re.S) in place. The
 * end anchor also matches before a final newline. */
static size_t remove_strings(uint32_t *s, size_t n)
{
    size_t w = 0;
    for (size_t i = 0; i < n;) {
        if (s[i] == ESC && i + 1 < n && (s[i + 1] == 'P' || s[i + 1] == '^' || s[i + 1] == '_')) {
            size_t p = i + 2, end = n;
            for (; p <= n; ++p) {
                if (p + 1 < n && s[p] == ESC && s[p + 1] == '\\') { end = p + 2; break; }
                if (p == n || (p == n - 1 && s[p] == '\n')) { end = p; break; }
            }
            i = end;
            continue;
        }
        s[w++] = s[i++];
    }
    return w;
}

static uint32_t indexed(uint32_t index)
{
    if (index < 16) return ansi16[index];
    if (index >= 232) return (8 + (index - 232) * 10) * 0x10101u;
    static const uint32_t level[6] = {0, 95, 135, 175, 215, 255};
    const uint32_t n = index - 16;
    return level[n / 36] << 16 | level[n / 6 % 6] << 8 | level[n % 6];
}

typedef struct Pen { uint32_t fg, bg; bool bold; int ansi_fg; } Pen;

/* Parse the parameters of CSI ... m as Python's int() would, saturating
 * values that cannot matter. Returns false when the sequence is ignored. */
static bool sgr_values(const uint32_t *raw, size_t n, uint32_t *values, size_t *count)
{
    size_t k = 0;
    for (size_t i = 0; i < n; ++i) if (raw[i] == ':') return false;
    size_t start = 0;
    for (size_t i = 0; i <= n; ++i) {
        if (i < n && raw[i] != ';') continue;
        size_t end = i;
        const bool empty = end == start;
        while (end > start && raw[end - 1] == ' ') --end;
        if (!empty && end == start) return false;
        uint32_t value = 0;
        for (size_t p = start; p < end; ++p) {
            if (raw[p] < '0' || raw[p] > '9') return false;
            const uint32_t digit = raw[p] - '0';
            value = value > (UINT32_MAX - digit) / 10 ? UINT32_MAX : value * 10 + digit;
        }
        values[k++] = value;
        start = i + 1;
    }
    *count = k;
    return true;
}

static ArgandResult apply_sgr(Pen *pen, const uint32_t *v, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        const uint32_t value = v[i];
        if (value == 0) *pen = (Pen){unstyled_ink, 0, false, -1};
        else if (value == 1) pen->bold = true;
        else if (value == 22) pen->bold = false;
        else if (value >= 30 && value <= 37) { pen->ansi_fg = (int)(value - 30); pen->fg = ansi16[pen->ansi_fg + (pen->bold ? 8 : 0)]; }
        else if (value >= 90 && value <= 97) { pen->ansi_fg = -1; pen->fg = ansi16[value - 90 + 8]; }
        else if (value >= 40 && value <= 47) pen->bg = ansi16[value - 40];
        else if (value >= 100 && value <= 107) pen->bg = ansi16[value - 100 + 8];
        else if (value == 39) { pen->fg = unstyled_ink; pen->ansi_fg = -1; }
        else if (value == 49) pen->bg = 0;
        else if ((value == 38 || value == 48) && i + 1 < count) {
            bool set = false;
            uint32_t color = 0;
            if (v[i + 1] == 5 && i + 2 < count) {
                if (v[i + 2] > 255) return ARGAND_RESULT_INVALID_ARGUMENT;
                color = indexed(v[i + 2]);
                set = true;
                i += 2;
            } else if (v[i + 1] == 2 && i + 4 < count) {
                if (v[i + 2] > 255 || v[i + 3] > 255 || v[i + 4] > 255) return ARGAND_RESULT_INVALID_ARGUMENT;
                color = v[i + 2] << 16 | v[i + 3] << 8 | v[i + 4];
                set = true;
                i += 4;
            }
            if (set) {
                if (value == 38) { pen->fg = color; pen->ansi_fg = -1; }
                else pen->bg = color;
            }
        }
        if (pen->ansi_fg >= 0) pen->fg = ansi16[pen->ansi_fg + (pen->bold ? 8 : 0)];
    }
    return ARGAND_RESULT_OK;
}

typedef struct Scan {
    uint32_t width, rows, last_filled;  /* rows counts from one; last_filled is a row index + 1. */
} Scan;

/* One pass over the tokens. Without a grid it measures and validates;
 * with one it writes cells. */
static ArgandResult scan(const uint32_t *s, size_t n, uint32_t *values, const ArgandAnsiArtOptions *o,
                         size_t last_visible, ArgandDrawnCell *grid, uint32_t grid_width, Scan *out)
{
    Pen pen = {unstyled_ink, 0, false, -1};
    uint32_t row = 0, column = 0;
    Scan result = {0, 1, 0};
    for (size_t i = 0; i < n;) {
        const uint32_t c = s[i];
        if (c == ESC) {
            if (i + 1 >= n) { ++i; continue; }
            if (s[i + 1] == '[') {
                size_t j = i + 2;
                while (j < n && s[j] >= 0x30 && s[j] <= 0x3f) ++j;
                while (j < n && s[j] >= 0x20 && s[j] <= 0x2f) ++j;
                if (j < n && s[j] >= 0x40 && s[j] <= 0x7e) {
                    size_t count;
                    if (s[j] == 'm' && sgr_values(s + i + 2, j - i - 2, values, &count)) {
                        const ArgandResult status = apply_sgr(&pen, values, count);
                        if (status != ARGAND_RESULT_OK) return status;
                    }
                    i = j + 1;
                    continue;
                }
            }
            i += 2;
            continue;
        }
        ++i;
        if (c == '\n') {
            if (o->max_rows && result.rows >= o->max_rows && last_visible != SIZE_MAX && last_visible >= i)
                return ARGAND_RESULT_OUT_OF_RANGE;
            ++row;
            ++result.rows;
            column = 0;
            continue;
        }
        if (c == '\r' || c < 32 || (c >= 0x7f && c < 0xa0)) continue;
        if (o->max_columns && column >= o->max_columns) return ARGAND_RESULT_OUT_OF_RANGE;
        if (grid) {
            grid[(size_t)row * grid_width + column] = (ArgandDrawnCell){
                .scalar = c, .foreground = {(uint8_t)(pen.fg >> 16), (uint8_t)(pen.fg >> 8), (uint8_t)pen.fg, 255},
                .background = {(uint8_t)(pen.bg >> 16), (uint8_t)(pen.bg >> 8), (uint8_t)pen.bg, 255}};
        }
        if (column == UINT32_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
        ++column;
        if (column > result.width) result.width = column;
        result.last_filled = row + 1;
    }
    *out = result;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_cell_art_decode_ansi(ArgandByteView utf8, const ArgandAnsiArtOptions *options,
                                         const ArgandAllocator *allocator, ArgandCellArt **out)
{
    ArgandAllocator chosen;
    if (!out || (utf8.count && !utf8.data) || !argand_allocator_get(allocator, &chosen))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (utf8.count > max_input) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandAnsiArtOptions o = options ? *options : (ArgandAnsiArtOptions){0};
    if (!o.max_cells) o.max_cells = default_cells;

    const size_t capacity = utf8.count ? utf8.count : 1;
    uint32_t *s = argand_allocate(&chosen, 2 * capacity * sizeof *s, ARGAND_ALIGNMENT(uint32_t));
    if (!s) return ARGAND_RESULT_ALLOCATION_FAILED;
    uint32_t *values = s + capacity;
    size_t n;
    ArgandResult result = decode_utf8((const unsigned char *)utf8.data, utf8.count, s, &n);
    if (result == ARGAND_RESULT_OK) {
        n = remove_strings(s, remove_osc(s, n));
        size_t last_visible = SIZE_MAX;
        for (size_t i = n; i-- > 0;) if (!python_space(s[i])) { last_visible = i; break; }
        Scan measured;
        result = scan(s, n, values, &o, last_visible, NULL, 0, &measured);
        if (result == ARGAND_RESULT_OK) {
            const uint32_t height = measured.last_filled > 1 ? measured.last_filled : 1;
            const ArgandCellSize size = measured.width ? (ArgandCellSize){measured.width, height} : (ArgandCellSize){1, 1};
            ArgandCellArt *art = NULL;
            if (measured.width && (uint64_t)size.columns * size.rows > o.max_cells) result = ARGAND_RESULT_OUT_OF_RANGE;
            else result = argand_cell_art_allocate(allocator, size, &art);
            if (result == ARGAND_RESULT_OK) {
                const ArgandDrawnCell blank = {.scalar = 0, .foreground = {0xdd, 0xdd, 0xdd, 255}, .background = {0, 0, 0, 255}};
                for (size_t i = 0; i < art->count; ++i) art->cells[i] = blank;
                if (measured.width) {
                    /* Rows past the last filled one are empty and were dropped. */
                    ArgandAnsiArtOptions unbounded = o;
                    unbounded.max_rows = 0;
                    Scan ignored;
                    result = scan(s, n, values, &unbounded, last_visible, art->cells, size.columns, &ignored);
                }
                if (result == ARGAND_RESULT_OK) *out = art;
                else argand_cell_art_destroy(art);
            }
        }
    }
    argand_release(&chosen, s, 2 * capacity * sizeof *s, ARGAND_ALIGNMENT(uint32_t));
    return result;
}
