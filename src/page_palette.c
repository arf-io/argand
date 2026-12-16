/* The stock page palettes and redrawing text from one to another. */
#include <argand/page_palette.h>

#include "color_internal.h"

#include <string.h>

typedef struct Stock { const char *name, *title, *subtitle; uint32_t roles[ARGAND_PAGE_ROLES]; } Stock;

static const Stock STOCK[] = {
    {"velvet", "Velvet Circuitry", "smart dark",
     {0x0c0d16, 0x11121d, 0x191a2a, 0x2a2b42, 0x3c3e5a, 0x6d6f90, 0xb7b8d2, 0xeeedf8,
      0x647795, 0xaf88bb, 0x69a9a5, 0xb89477, 0x7f73ad, 0x7fd1a6, 0xe2b46a, 0xe07a86}},
    {"tidal", "Tidal Glass", "sea at night",
     {0x061118, 0x0a1921, 0x0f232e, 0x1b3845, 0x2d505e, 0x5a8491, 0xa7cbd2, 0xe6f6f5,
      0x3a7d9c, 0x59b8b0, 0x8fd6c2, 0xd9c08a, 0x4d6fa3, 0x86d6ae, 0xe4bd76, 0xe58492}},
    {"copper", "Copper Causeway", "ember and slate",
     {0x110c0a, 0x19120f, 0x231914, 0x3a2a21, 0x574132, 0x92725b, 0xd6baa4, 0xf7ece2,
      0xb5653a, 0xd99a5b, 0xe7c88f, 0x7fa39a, 0x8d5a6b, 0x8ccf9c, 0xe9c06c, 0xe7796c}},
    {"pearl", "Pearl Cascade", "moon on water",
     {0x0d0e11, 0x131519, 0x1b1e24, 0x2f333b, 0x464b56, 0x7b8290, 0xc3c8d2, 0xf4f5f8,
      0x9aa7c7, 0xd7b9c9, 0xbfd8d2, 0xe3d3b0, 0xa99fc9, 0x8fd3b3, 0xe6c383, 0xe38c9a}},
    {"ember", "Ember Hearth", "night fire",
     {0x140b0c, 0x1c1012, 0x27161a, 0x402429, 0x5e383e, 0x9a6a70, 0xdcc0c2, 0xfbeeee,
      0xc8553d, 0xe08a4f, 0xf0c27b, 0x8fb3a6, 0xa45a7a, 0x8fd19e, 0xecbf6a, 0xea7a74}},
    {"moss", "Moss Lantern", "forest at night",
     {0x0b100c, 0x10170f, 0x172117, 0x273826, 0x3d543b, 0x6f8c6a, 0xbdd2b6, 0xeef6ea,
      0x6f9a5b, 0xa9c46c, 0xd8cf8a, 0x6aa7a0, 0x9a86b8, 0x9fd99a, 0xe2c06e, 0xe0857b}},
    {"dusk", "Dusk Orchid", "violet hour",
     {0x100c16, 0x17111f, 0x21192c, 0x382a48, 0x54416a, 0x8b77a6, 0xcfc2e2, 0xf6f0fc,
      0x8f6fc2, 0xd07fa8, 0xf0a98a, 0x6fa3c9, 0xb9a4e8, 0x8ed6ae, 0xe8be78, 0xec7f97}},
    {"frost", "Frost Signal", "ice and starlight",
     {0x0a0e14, 0x0e141c, 0x141c27, 0x223042, 0x34485f, 0x6884a3, 0xb9cde2, 0xf0f6fc,
      0x6fa8dc, 0x9fc9e8, 0xd8e8f2, 0x8fd0c4, 0xa3a0dc, 0x89d6b4, 0xe0c27c, 0xe2808f}},
    {"desert", "Desert Night", "lights over the dust",
     {0x120a13, 0x1b0f1c, 0x281629, 0x452742, 0x633b5d, 0x9d6d90, 0xe2c1d1, 0xfff1ea,
      0xf0434f, 0xc465f5, 0xff8b3d, 0xff5c9e, 0x8a5be8, 0x8fd8a4, 0xf7c65f, 0xff7468}},
};
enum { COUNT = sizeof STOCK / sizeof *STOCK };

static const char *const ROLE_NAMES[ARGAND_PAGE_ROLES] = {"ink", "deep", "raised", "line", "faint", "dim", "text", "bright",
                                                          "a", "b", "c", "d", "e", "good", "warn", "bad"};

size_t argand_page_palette_count(void) { return COUNT; }

ArgandResult argand_page_palette_get(size_t index, ArgandPagePalette *out)
{
    if (!out || index >= COUNT) return ARGAND_RESULT_INVALID_ARGUMENT;
    const Stock *s = &STOCK[index];
    out->name = s->name;
    out->title = s->title;
    out->subtitle = s->subtitle;
    for (int i = 0; i < ARGAND_PAGE_ROLES; ++i)
        out->roles[i] = (ArgandRgba){(uint8_t)(s->roles[i] >> 16), (uint8_t)(s->roles[i] >> 8), (uint8_t)s->roles[i], 255};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_page_palette_find(const char *name, size_t *index)
{
    if (!name || !index) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < COUNT; ++i)
        if (!strcmp(STOCK[i].name, name)) { *index = i; return ARGAND_RESULT_OK; }
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

const char *argand_page_role_name(ArgandPageRole role) { return (unsigned)role < ARGAND_PAGE_ROLES ? ROLE_NAMES[role] : NULL; }

static int hex(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* ---- a palette from a list ---- */

typedef struct Shade { double v[3]; } Shade;

static Shade shade_of(ArgandRgba c)
{
    ArgandColor lab = {0};
    c.alpha = 255;
    (void)argand_color_convert(argand_color_from_rgba(c), ARGAND_COLOR_OKLAB, ARGAND_GAMUT_CLIP, &lab);
    return (Shade){{lab.channel[0], lab.channel[1], lab.channel[2]}};
}

static ArgandRgba color_at(double light, double a, double b)
{
    ArgandRgba out = {0, 0, 0, 255};
    (void)argand_color_to_rgba((ArgandColor){.space = ARGAND_COLOR_OKLAB, .channel = {light < 0 ? 0 : light > 1 ? 1 : light, a, b}, .alpha = 1}, ARGAND_GAMUT_REDUCE_CHROMA, &out);
    return out;
}

static double apart(Shade a, Shade b)
{
    double sum = 0;
    for (int k = 0; k < 3; ++k) sum += (a.v[k] - b.v[k]) * (a.v[k] - b.v[k]);
    return sum;
}

static bool equal(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue; }

/* The accents of a list: five that differ most, in the order of the list. */
static size_t accents_of(ArgandPaletteView colors, ArgandRgba ground, ArgandRgba ink, ArgandRgba out[5])
{
    bool taken[256] = {false};
    size_t left = 0, count = 0;
    for (size_t i = 0; i < colors.count; ++i) {
        taken[i] = equal(colors.colors[i], ground) || equal(colors.colors[i], ink);
        for (size_t k = 0; k < i && !taken[i]; ++k) taken[i] = equal(colors.colors[i], colors.colors[k]);
        left += !taken[i];
    }
    bool chosen[256] = {false};
    const Shade page = shade_of(ground);
    for (; count < 5 && count < left; ++count) {
        size_t best = colors.count;
        double most = -1;
        for (size_t i = 0; i < colors.count; ++i) {
            if (taken[i] || chosen[i]) continue;
            const Shade shade = shade_of(colors.colors[i]);
            double nearest = apart(shade, page);
            for (size_t k = 0; k < colors.count; ++k)
                if (chosen[k]) nearest = fmin(nearest, apart(shade, shade_of(colors.colors[k])));
            if (left <= 5) nearest = 1;
            if (nearest > most) { most = nearest; best = i; }
        }
        chosen[best] = true;
    }
    count = 0;
    for (size_t i = 0; i < colors.count; ++i)
        if (chosen[i]) out[count++] = colors.colors[i];
    return count;
}

ArgandResult argand_page_palette_make(ArgandPaletteView colors, ArgandRgba ground, ArgandRgba ink, ArgandPagePalette *out)
{
    if (!out || (colors.count && !colors.colors) || colors.count > 256 || (!colors.count && (!ground.alpha || !ink.alpha))) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!ground.alpha)
        for (size_t i = 0; i < colors.count; ++i)
            if (!ground.alpha || shade_of(colors.colors[i]).v[0] < shade_of(ground).v[0]) { ground = colors.colors[i]; ground.alpha = 255; }
    const Shade page = shade_of(ground);
    if (!ink.alpha) {
        ink = ground;
        for (size_t i = 0; i < colors.count; ++i)
            if (fabs(shade_of(colors.colors[i]).v[0] - page.v[0]) > fabs(shade_of(ink).v[0] - page.v[0])) ink = colors.colors[i];
    }
    ground.alpha = ink.alpha = 255;
    ArgandRgba accent[5];
    const size_t accents = accents_of(colors, ground, ink, accent);
    Shade type = shade_of(ink);
    const double side = type.v[0] > page.v[0] || (type.v[0] == page.v[0] && page.v[0] < .6) ? 1 : -1;
    if (fabs(type.v[0] - page.v[0]) < .4) {
        /* Away from the ground to where there is room, on the ink's own side first. */
        const double room = side > 0 ? 1 - page.v[0] : page.v[0];
        type.v[0] = room >= .5 ? page.v[0] + side * fmin(room, .75) : page.v[0] - side * .75;
        type.v[0] = type.v[0] < 0 ? 0 : type.v[0] > 1 ? 1 : type.v[0];
    }
    ArgandPagePalette p = {0};
    /* How far from ink to bright the eight grounds and weights of velvet stand, in lightness. */
    static const double STEP[ARGAND_PAGE_BRIGHT + 1] = {0, .031, .079, .173, .269, .495, .797, 1};
    for (int i = 0; i <= ARGAND_PAGE_BRIGHT; ++i)
        p.roles[i] = i ? color_at(page.v[0] + (type.v[0] - page.v[0]) * STEP[i], page.v[1] + (type.v[1] - page.v[1]) * STEP[i],
                                  page.v[2] + (type.v[2] - page.v[2]) * STEP[i]) : ground;
    if (fabs(shade_of(ink).v[0] - page.v[0]) >= .4) p.roles[ARGAND_PAGE_BRIGHT] = ink;
    const double away = type.v[0] > page.v[0] ? 1 : -1;
    for (size_t i = 0; i < 5; ++i) {
        Shade s;
        if (accents) s = shade_of(accent[i % accents]);
        else for (int k = 0; k < 3; ++k) s.v[k] = page.v[k] + (type.v[k] - page.v[k]) * (.5 + .08 * (double)i);
        const size_t again = accents ? i / accents : 0;
        const double light = s.v[0] + away * .09 * (double)again;
        p.roles[ARGAND_PAGE_A + i] = again || !accents ? color_at(light > 1 || light < 0 ? s.v[0] - away * .09 * (double)again : light, s.v[1], s.v[2]) : accent[i % accents];
        p.roles[ARGAND_PAGE_A + i].alpha = 255;
    }
    static const double HUE[3] = {157, 80, 15};
    for (int i = 0; i < 3; ++i) {
        const double light = away > 0 ? fmax(page.v[0] + .42, i == 2 ? .71 : .79) : fmin(page.v[0] - .42, .52), turn = HUE[i] * 3.14159265358979323846 / 180;
        p.roles[ARGAND_PAGE_GOOD + i] = color_at(light, .115 * argand_cos(turn), .115 * argand_sin(turn));
    }
    /* Sixteen roles, sixteen colors: one that is there already moves by the least step that is free. */
    for (int i = 1; i < ARGAND_PAGE_ROLES; ++i) {
        const int step = p.roles[i].blue < 128 ? 1 : -1;
        for (int k = 0; k < i; ++k)
            if (equal(p.roles[i], p.roles[k])) {
                p.roles[i].blue = (uint8_t)(p.roles[i].blue + step);
                k = -1;
            }
    }
    *out = p;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_page_palette_recolor(const ArgandPagePalette *from, const ArgandPagePalette *to, ArgandByteView text, char *out, size_t size,
                                         size_t *written)
{
    if (!from || !to || !written || (!text.data && text.count) || (!out && size)) return ARGAND_RESULT_INVALID_ARGUMENT;
    static const char digits[] = "0123456789abcdef";
    size_t n = 0;
#define PUT(c) do { if (n + 1 < size) out[n] = (c); ++n; } while (0)
    for (size_t i = 0; i < text.count;) {
        const char *p = text.data + i;
        if (*p == '#' && i + 7 <= text.count) {
            uint32_t value = 0;
            bool ok = true;
            for (int k = 1; k <= 6 && ok; ++k) {
                const int d = hex(p[k]);
                ok = d >= 0;
                value = value << 4 | (uint32_t)(d < 0 ? 0 : d);
            }
            /* Exactly six or eight digits: not part of a longer token. */
            const bool eight = ok && i + 9 <= text.count && hex(p[7]) >= 0 && hex(p[8]) >= 0;
            const size_t length = eight ? 9 : 7;
            ok = ok && (i + length >= text.count || hex(p[length]) < 0) && (eight || i + 7 >= text.count || hex(p[7]) < 0);
            int role = -1;
            for (int r = 0; ok && r < ARGAND_PAGE_ROLES && role < 0; ++r) {
                const ArgandRgba c = from->roles[r];
                if (value == ((uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue)) role = r;
            }
            if (role >= 0) {
                const ArgandRgba c = to->roles[role];
                const uint8_t bytes[3] = {c.red, c.green, c.blue};
                PUT('#');
                for (int k = 0; k < 3; ++k) { PUT(digits[bytes[k] >> 4]); PUT(digits[bytes[k] & 15]); }
                if (eight) { PUT(p[7]); PUT(p[8]); }
                i += length;
                continue;
            }
        }
        PUT(*p);
        ++i;
    }
#undef PUT
    if (size) out[n < size ? n : size - 1] = 0;
    *written = n;
    return n < size ? ARGAND_RESULT_OK : ARGAND_RESULT_OUT_OF_RANGE;
}
