/* Named palette sets from JSON, hex colors and the xterm palette. The
 * decoder reads untrusted text in two passes over one strict JSON reader:
 * the first validates and sizes, the second fills storage it allocated
 * from those sizes. */
#include <argand/json.h>
#include <argand/palette.h>

#include "allocator.h"

#include <string.h>

ARGAND_DECLARE_ALIGNMENT(ArgandNamedPalette);
ARGAND_DECLARE_ALIGNMENT(ArgandRgba);
struct ArgandPaletteSet {
    ArgandAllocator allocator;
    ArgandNamedPalette *entries;
    size_t count;
    ArgandRgba *colors;
    size_t color_count;
    char *strings;
    size_t string_bytes;
};
ARGAND_DECLARE_ALIGNMENT(ArgandPaletteSet);

static const size_t max_input = 16u * 1024u * 1024u;
enum { max_depth = 64 };

typedef struct Reader {
    const unsigned char *at, *end;
    ArgandResult error;
} Reader;

typedef struct Fill {           /* NULL members during the sizing pass. */
    ArgandNamedPalette *entries;
    ArgandRgba *colors;
    char *strings;
    size_t entry, color, bytes;
} Fill;

static bool fail(Reader *r, ArgandResult error)
{
    if (r->error == ARGAND_RESULT_OK) r->error = error;
    return false;
}

static void space(Reader *r)
{
    while (r->at < r->end && (*r->at == ' ' || *r->at == '\t' || *r->at == '\n' || *r->at == '\r')) ++r->at;
}

static bool expect(Reader *r, char c)
{
    space(r);
    if (r->at < r->end && *r->at == (unsigned char)c) { ++r->at; return true; }
    return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
}

static bool peek(Reader *r, char c)
{
    space(r);
    return r->at < r->end && *r->at == (unsigned char)c;
}

static int hex_digit(unsigned c)
{
    return c >= '0' && c <= '9' ? (int)(c - '0') : c >= 'a' && c <= 'f' ? (int)(c - 'a' + 10) :
           c >= 'A' && c <= 'F' ? (int)(c - 'A' + 10) : -1;
}

static bool read_hex4(Reader *r, uint32_t *out)
{
    if (r->end - r->at < 4) return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) {
        const int d = hex_digit(r->at[i]);
        if (d < 0) return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
        v = v << 4 | (uint32_t)d;
    }
    r->at += 4;
    *out = v;
    return true;
}

static size_t put_utf8(uint32_t c, char *out)
{
    char b[4];
    size_t n;
    if (c < 0x80) { b[0] = (char)c; n = 1; }
    else if (c < 0x800) { b[0] = (char)(0xc0 | c >> 6); b[1] = (char)(0x80 | (c & 63)); n = 2; }
    else if (c < 0x10000) {
        b[0] = (char)(0xe0 | c >> 12); b[1] = (char)(0x80 | ((c >> 6) & 63)); b[2] = (char)(0x80 | (c & 63)); n = 3;
    } else {
        b[0] = (char)(0xf0 | c >> 18); b[1] = (char)(0x80 | ((c >> 12) & 63));
        b[2] = (char)(0x80 | ((c >> 6) & 63)); b[3] = (char)(0x80 | (c & 63)); n = 4;
    }
    if (out) memcpy(out, b, n);
    return n;
}

/* A JSON string, decoded to UTF-8 into out (when not NULL). */
static bool read_string(Reader *r, char *out, size_t *length)
{
    if (!expect(r, '"')) return false;
    size_t n = 0;
    while (r->at < r->end) {
        unsigned c = *r->at++;
        if (c == '"') { *length = n; return true; }
        if (c < 0x20) return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
        uint32_t scalar;
        if (c == '\\') {
            if (r->at >= r->end) break;
            c = *r->at++;
            switch (c) {
            case '"': case '\\': case '/': scalar = c; break;
            case 'b': scalar = 8; break;
            case 'f': scalar = 12; break;
            case 'n': scalar = 10; break;
            case 'r': scalar = 13; break;
            case 't': scalar = 9; break;
            case 'u':
                if (!read_hex4(r, &scalar)) return false;
                if (scalar >= 0xdc00 && scalar <= 0xdfff) return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
                if (scalar >= 0xd800 && scalar <= 0xdbff) {
                    uint32_t low;
                    if (r->end - r->at < 2 || r->at[0] != '\\' || r->at[1] != 'u') return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
                    r->at += 2;
                    if (!read_hex4(r, &low)) return false;
                    if (low < 0xdc00 || low > 0xdfff) return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
                    scalar = 0x10000 + ((scalar - 0xd800) << 10) + (low - 0xdc00);
                }
                break;
            default: return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
            }
            n += put_utf8(scalar, out ? out + n : NULL);
            continue;
        }
        /* Raw UTF-8, validated strictly. */
        size_t more;
        uint32_t minimum;
        if (c < 0x80) { scalar = c; more = 0; minimum = 0; }
        else if (c >= 0xc2 && c <= 0xdf) { scalar = c & 31u; more = 1; minimum = 0x80; }
        else if (c >= 0xe0 && c <= 0xef) { scalar = c & 15u; more = 2; minimum = 0x800; }
        else if (c >= 0xf0 && c <= 0xf4) { scalar = c & 7u; more = 3; minimum = 0x10000; }
        else return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
        if ((size_t)(r->end - r->at) < more) break;
        for (size_t i = 0; i < more; ++i) {
            if ((r->at[i] & 0xc0) != 0x80) return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
            scalar = scalar << 6 | (r->at[i] & 63u);
        }
        if (scalar < minimum || scalar > 0x10ffff || (scalar >= 0xd800 && scalar <= 0xdfff))
            return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
        if (out) memcpy(out + n, r->at - 1, more + 1);
        n += more + 1;
        r->at += more;
    }
    return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
}

/* A JSON number that is an integer in [0, maximum]. Fractions and
 * exponents are valid JSON but not a color. */
static bool read_number(Reader *r, bool check_only, uint64_t maximum, uint64_t *out)
{
    space(r);
    const unsigned char *start = r->at;
    if (r->at < r->end && *r->at == '-') ++r->at;
    if (r->at >= r->end || *r->at < '0' || *r->at > '9') return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
    if (*r->at == '0' && r->at + 1 < r->end && r->at[1] >= '0' && r->at[1] <= '9')
        return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
    uint64_t value = 0;
    bool integer = *start != '-', large = false;
    while (r->at < r->end && *r->at >= '0' && *r->at <= '9') {
        const unsigned digit = *r->at++ - '0';
        if (value > (UINT64_MAX - digit) / 10) large = true;
        else value = value * 10 + digit;
    }
    if (r->at < r->end && *r->at == '.') {
        ++r->at;
        if (r->at >= r->end || *r->at < '0' || *r->at > '9') return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
        while (r->at < r->end && *r->at >= '0' && *r->at <= '9') if (*r->at++ != '0') integer = false;
    }
    if (r->at < r->end && (*r->at == 'e' || *r->at == 'E')) {
        ++r->at;
        if (r->at < r->end && (*r->at == '+' || *r->at == '-')) ++r->at;
        if (r->at >= r->end || *r->at < '0' || *r->at > '9') return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
        while (r->at < r->end && *r->at >= '0' && *r->at <= '9') ++r->at;
        integer = false;
    }
    if (check_only) return true;
    if (!integer || large || value > maximum) return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
    *out = value;
    return true;
}

static bool literal(Reader *r, const char *word)
{
    const size_t n = strlen(word);
    if ((size_t)(r->end - r->at) < n || memcmp(r->at, word, n)) return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
    r->at += n;
    return true;
}

static bool skip_value(Reader *r, unsigned depth)
{
    if (depth > max_depth) return fail(r, ARGAND_RESULT_OUT_OF_RANGE);
    space(r);
    if (r->at >= r->end) return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
    size_t ignored;
    switch (*r->at) {
    case '"': return read_string(r, NULL, &ignored);
    case 't': return literal(r, "true");
    case 'f': return literal(r, "false");
    case 'n': return literal(r, "null");
    case '[':
        ++r->at;
        if (peek(r, ']')) { ++r->at; return true; }
        do { if (!skip_value(r, depth + 1)) return false; } while (peek(r, ',') && ++r->at);
        return expect(r, ']');
    case '{':
        ++r->at;
        if (peek(r, '}')) { ++r->at; return true; }
        do {
            if (!read_string(r, NULL, &ignored) || !expect(r, ':') || !skip_value(r, depth + 1)) return false;
        } while (peek(r, ',') && ++r->at);
        return expect(r, '}');
    default: {
        uint64_t unused;
        return read_number(r, true, 0, &unused);
    }
    }
}

ArgandResult argand_color_parse_hex(ArgandByteView text, ArgandRgba *out)
{
    if (!out || (text.count && !text.data)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned char *s = (const unsigned char *)text.data;
    if ((text.count != 7 && text.count != 4) || s[0] != '#') return ARGAND_RESULT_INVALID_ARGUMENT;
    int d[6];
    for (size_t i = 1; i < text.count; ++i) if ((d[i - 1] = hex_digit(s[i])) < 0) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (text.count == 4) *out = (ArgandRgba){(uint8_t)(d[0] * 17), (uint8_t)(d[1] * 17), (uint8_t)(d[2] * 17), 255};
    else *out = (ArgandRgba){(uint8_t)(d[0] << 4 | d[1]), (uint8_t)(d[2] << 4 | d[3]), (uint8_t)(d[4] << 4 | d[5]), 255};
    return ARGAND_RESULT_OK;
}

/* A color value: "#rrggbb" or an RGB24 integer. Strings are short, so a
 * bounded local copy keeps the sizing pass allocation-free. */
static bool read_color(Reader *r, ArgandRgba *out)
{
    space(r);
    if (peek(r, '"')) {
        const Reader saved = *r;
        size_t length;
        if (!read_string(r, NULL, &length)) return false;
        if (length > 7) return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
        char text[8];
        Reader again = saved;
        if (!read_string(&again, text, &length)) return false;
        return argand_color_parse_hex((ArgandByteView){text, length}, out) == ARGAND_RESULT_OK ? true :
               fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
    }
    uint64_t value;
    if (!read_number(r, false, 0xffffff, &value)) return false;
    *out = (ArgandRgba){(uint8_t)(value >> 16), (uint8_t)(value >> 8), (uint8_t)value, 255};
    return true;
}

static bool key_is(const char *key, size_t length, const char *name)
{
    return strlen(name) == length && !memcmp(key, name, length);
}

/* A number of a member of "apart". */
static bool read_decimal(Reader *r, double *out)
{
    uint64_t unused;
    space(r);
    const unsigned char *start = r->at;
    if (!read_number(r, true, 0, &unused)) return false;
    return argand_json_decimal((ArgandByteView){(const char *)start, (size_t)(r->at - start)}, out) == ARGAND_RESULT_OK ? true :
           fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
}

/* The object "apart": how many colors to make, and how (argand_colors_apart). */
static bool read_apart(Reader *r, size_t *count, ArgandColorsApart *options)
{
    static const char *const names[] = {"count", "contrast", "lightness", "chroma", "turn"};
    double given[5] = {0};
    unsigned seen = 0;
    if (!expect(r, '{')) return false;
    if (peek(r, '}')) return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
    do {
        const Reader key_start = *r;
        size_t length;
        if (!read_string(r, NULL, &length)) return false;
        char key[16] = {0};
        if (length < sizeof key) {
            Reader again = key_start;
            if (!read_string(&again, key, &length)) return false;
        }
        if (!expect(r, ':')) return false;
        int which = -1;
        for (int i = 0; i < 5; ++i) if (length < sizeof key && key_is(key, length, names[i])) which = i;
        if (which < 0) {
            if (!skip_value(r, 3)) return false;
            continue;
        }
        if (seen & (1u << which)) return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
        seen |= 1u << which;
        if (!read_decimal(r, &given[which])) return false;
    } while (peek(r, ',') && ++r->at);
    if (!expect(r, '}')) return false;
    if (!(given[0] >= 1 && given[0] <= UINT32_MAX) || given[0] != (double)(uint32_t)given[0]) return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
    *count = (size_t)given[0];
    *options = (ArgandColorsApart){.contrast = given[1], .lightness = given[2], .chroma = given[3], .turn = given[4]};
    return true;
}

/* One palette object. Keys are decoded into a bounded buffer; a longer
 * key cannot be a member this reader uses and is skipped. */
static bool read_palette(Reader *r, const ArgandPaletteLimits *limits, Fill *fill)
{
    if (!expect(r, '{')) return false;
    ArgandNamedPalette entry = {0};
    unsigned seen = 0;
    size_t colors = 0;
    ArgandColorsApart apart = {0};
    if (peek(r, '}')) return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
    do {
        const Reader key_start = *r;
        size_t key_length;
        if (!read_string(r, NULL, &key_length)) return false;
        char key[16] = {0};
        if (key_length < sizeof key) {
            Reader again = key_start;
            if (!read_string(&again, key, &key_length)) return false;
        }
        if (!expect(r, ':')) return false;
        static const char *const names[] = {"id", "name", "group", "note", "background", "ink", "colors", "apart"};
        int which = -1;
        for (int i = 0; i < 8; ++i) if (key_length < sizeof key && key_is(key, key_length, names[i])) which = i;
        if (which < 0) {
            if (!skip_value(r, 2)) return false;
            continue;
        }
        if (seen & (1u << which)) return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
        seen |= 1u << which;
        if (which <= 3) {
            char *destination = fill->strings ? fill->strings + fill->bytes : NULL;
            size_t length;
            if (!read_string(r, destination, &length)) return false;
            const ArgandByteView view = {destination, length};
            if (which == 0) entry.id = view;
            else if (which == 1) entry.name = view;
            else if (which == 2) entry.group = view;
            else entry.note = view;
            fill->bytes += length;
        } else if (which <= 5) {
            if (!read_color(r, which == 4 ? &entry.background : &entry.ink)) return false;
        } else if (which == 7) {
            if (!read_apart(r, &colors, &apart)) return false;
        } else {
            if (!expect(r, '[')) return false;
            if (peek(r, ']')) return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
            do {
                ArgandRgba color;
                if (!read_color(r, &color)) return false;
                if (++colors > limits->max_colors) return fail(r, ARGAND_RESULT_OUT_OF_RANGE);
                if (fill->colors) fill->colors[fill->color + colors - 1] = color;
            } while (peek(r, ',') && ++r->at);
            if (!expect(r, ']')) return false;
        }
    } while (peek(r, ',') && ++r->at);
    if (!expect(r, '}')) return false;
    const bool listed = seen & (1u << 6), made = seen & (1u << 7);
    if (!(seen & 1u) || listed == made || !entry.id.count) return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
    if (made) {
        apart.ground = entry.background;                     /* Which can come after it. */
        if (colors > limits->max_colors) return fail(r, ARGAND_RESULT_OUT_OF_RANGE);
        ArgandRgba one;
        const ArgandResult result = argand_colors_apart(&apart, fill->colors ? fill->colors + fill->color : &one, fill->colors ? colors : 1);
        if (result != ARGAND_RESULT_OK) return fail(r, result);
    }
    if (fill->entries) {
        entry.colors = (ArgandPaletteView){.colors = fill->colors + fill->color, .count = colors};
        for (size_t i = 0; i < fill->entry; ++i)
            if (fill->entries[i].id.count == entry.id.count && !memcmp(fill->entries[i].id.data, entry.id.data, entry.id.count))
                return fail(r, ARGAND_RESULT_INVALID_ARGUMENT);
        fill->entries[fill->entry] = entry;
    }
    fill->entry += 1;
    fill->color += colors;
    return true;
}

static ArgandResult read_set(ArgandByteView json, const ArgandPaletteLimits *limits, Fill *fill)
{
    Reader r = {(const unsigned char *)json.data, (const unsigned char *)json.data + json.count, ARGAND_RESULT_OK};
    if (!expect(&r, '[')) return r.error;
    if (!peek(&r, ']')) {
        do {
            if (fill->entry >= limits->max_palettes) return ARGAND_RESULT_OUT_OF_RANGE;
            if (!read_palette(&r, limits, fill)) return r.error;
        } while (peek(&r, ',') && ++r.at);
    }
    if (!expect(&r, ']')) return r.error;
    space(&r);
    return r.at == r.end ? ARGAND_RESULT_OK : ARGAND_RESULT_INVALID_ARGUMENT;
}

void argand_palette_set_destroy(ArgandPaletteSet *set)
{
    if (!set) return;
    const ArgandAllocator a = set->allocator;
    argand_release(&a, set->entries, set->count * sizeof *set->entries, ARGAND_ALIGNMENT(ArgandNamedPalette));
    argand_release(&a, set->colors, set->color_count * sizeof *set->colors, ARGAND_ALIGNMENT(ArgandRgba));
    argand_release(&a, set->strings, set->string_bytes, 1);
    argand_release(&a, set, sizeof *set, ARGAND_ALIGNMENT(ArgandPaletteSet));
}

ArgandResult argand_palette_set_decode_json(ArgandByteView json, const ArgandPaletteLimits *limits,
                                            const ArgandAllocator *allocator, ArgandPaletteSet **out)
{
    ArgandAllocator chosen;
    if (!out || (json.count && !json.data) || !argand_allocator_get(allocator, &chosen)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (json.count > max_input) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandPaletteLimits l = limits ? *limits : (ArgandPaletteLimits){0};
    if (!l.max_palettes) l.max_palettes = 4096;
    if (!l.max_colors) l.max_colors = 256;
    Fill sizes = {0};
    ArgandResult result = read_set(json, &l, &sizes);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandPaletteSet *set = argand_allocate(&chosen, sizeof *set, ARGAND_ALIGNMENT(ArgandPaletteSet));
    if (!set) return ARGAND_RESULT_ALLOCATION_FAILED;
    *set = (ArgandPaletteSet){chosen, NULL, sizes.entry, NULL, sizes.color, NULL, sizes.bytes};
    Fill fill = {0};
    if (set->count) fill.entries = set->entries = argand_allocate(&chosen, set->count * sizeof *set->entries,
                                                                  ARGAND_ALIGNMENT(ArgandNamedPalette));
    if (set->color_count) fill.colors = set->colors = argand_allocate(&chosen, set->color_count * sizeof *set->colors,
                                                                      ARGAND_ALIGNMENT(ArgandRgba));
    if (set->string_bytes) fill.strings = set->strings = argand_allocate(&chosen, set->string_bytes, 1);
    if ((set->count && !set->entries) || (set->color_count && !set->colors) || (set->string_bytes && !set->strings)) {
        argand_palette_set_destroy(set);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    /* Strings must be addressable even when every one is empty. */
    if (!fill.strings) fill.strings = (char *)"";
    result = read_set(json, &l, &fill);
    if (result != ARGAND_RESULT_OK) {
        argand_palette_set_destroy(set);
        return result;
    }
    *out = set;
    return ARGAND_RESULT_OK;
}

size_t argand_palette_set_count(const ArgandPaletteSet *set)
{
    return set ? set->count : 0;
}

ArgandResult argand_palette_set_entry(const ArgandPaletteSet *set, size_t index, ArgandNamedPalette *out)
{
    if (!set || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= set->count) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = set->entries[index];
    return ARGAND_RESULT_OK;
}

ArgandResult argand_palette_set_find(const ArgandPaletteSet *set, ArgandByteView id, ArgandNamedPalette *out)
{
    if (!set || !out || (id.count && !id.data)) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < set->count; ++i)
        if (set->entries[i].id.count == id.count && !memcmp(set->entries[i].id.data, id.data, id.count)) {
            *out = set->entries[i];
            return ARGAND_RESULT_OK;
        }
    return ARGAND_RESULT_OUT_OF_RANGE;
}

ArgandResult argand_palette_xterm(uint32_t index, ArgandRgba *out)
{
    static const uint32_t vga[16] = {
        0x000000, 0xaa0000, 0x00aa00, 0xaa5500, 0x0000aa, 0xaa00aa, 0x00aaaa, 0xaaaaaa,
        0x555555, 0xff5555, 0x55ff55, 0xffff55, 0x5555ff, 0xff55ff, 0x55ffff, 0xffffff
    };
    static const uint8_t level[6] = {0, 95, 135, 175, 215, 255};
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index > 255) return ARGAND_RESULT_OUT_OF_RANGE;
    if (index < 16) {
        const uint32_t v = vga[index];
        *out = (ArgandRgba){(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255};
    } else if (index >= 232) {
        const uint8_t g = (uint8_t)(8 + (index - 232) * 10);
        *out = (ArgandRgba){g, g, g, 255};
    } else {
        const uint32_t n = index - 16;
        *out = (ArgandRgba){level[n / 36], level[n / 6 % 6], level[n % 6], 255};
    }
    return ARGAND_RESULT_OK;
}
