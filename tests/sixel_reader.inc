/* Sixels as a terminal reads them, for tests. Strict: a color that was not said, a pixel outside of the size that the
 * image says it has, or one drawn twice is an error. */
typedef struct SixelImage {
    const char *wrong;             /* What is, or NULL. */
    uint32_t width, height;
    unsigned colors;               /* How many are said. */
} SixelImage;

static bool sixel_number(const char *s, size_t count, size_t *at, uint32_t *out)
{
    const size_t start = *at;
    for (*out = 0; *at < count && s[*at] >= '0' && s[*at] <= '9'; ++*at) *out = *out * 10 + (uint32_t)(s[*at] - '0');
    return *at > start && *at - start < 8;
}

/* What stands between ESC P and ESC \. A pixel that is not drawn stays as it is in `pixels`. */
static SixelImage sixel_read(const char *s, size_t count, ArgandRgba *pixels, size_t stride, uint32_t most_columns, uint32_t most_rows)
{
#define WRONG(what) return (image.wrong = (what), image)
    SixelImage image = {0};
    static ArgandRgba colors[256];
    static bool said[256], drawn[1 << 20];
    static const char head[] = "0;1;0q\"1;1;";
    size_t at = sizeof head - 1;
    uint32_t color = 256, x = 0, y = 0;
    memset(said, 0, sizeof said);
    if (count < at || memcmp(s, head, at)) WRONG("the head");
    if (!sixel_number(s, count, &at, &image.width) || at == count || s[at++] != ';' || !sixel_number(s, count, &at, &image.height)) WRONG("the size");
    if (!image.width || !image.height || image.width > most_columns || image.height > most_rows || (uint64_t)image.width * image.height > sizeof drawn) WRONG("a size out of bounds");
    memset(drawn, 0, (size_t)image.width * image.height);
    while (at < count) {
        const char c = s[at++];
        uint32_t run = 1;
        if (c == '#') {
            uint32_t part[4];
            if (!sixel_number(s, count, &at, &color) || color > 255) WRONG("the number of a color");
            if (at == count || s[at] != ';') {
                if (!said[color]) WRONG("a color that was not said");
                continue;
            }
            for (int k = 0; k < 4; ++k) if (at == count || s[at++] != ';' || !sixel_number(s, count, &at, &part[k]) || part[k] > 100) WRONG("a color");
            if (part[0] != 2 || said[color]) WRONG("a color of another kind, or said twice");
            said[color] = true;
            ++image.colors;
            colors[color] = (ArgandRgba){(uint8_t)((part[1] * 255 + 50) / 100), (uint8_t)((part[2] * 255 + 50) / 100), (uint8_t)((part[3] * 255 + 50) / 100), 255};
            continue;
        }
        if (c == '$') {
            x = 0;
            continue;
        }
        if (c == '-') {
            x = 0;
            if ((y += 6) >= image.height) WRONG("a line below the last");
            continue;
        }
        char bits = c;
        if (c == '!') {
            if (!sixel_number(s, count, &at, &run) || !run || at == count) WRONG("a run");
            bits = s[at++];
        }
        if (bits < '?' || bits > '~' || color > 255 || run > image.width - x) WRONG("a sixel");
        for (uint32_t k = 0; k < run; ++k, ++x)
            for (uint32_t row = 0; row < 6; ++row) {
                if (!((bits - '?') >> row & 1)) continue;
                if (y + row >= image.height || drawn[(size_t)(y + row) * image.width + x]) WRONG("a pixel below the last row, or drawn twice");
                drawn[(size_t)(y + row) * image.width + x] = true;
                pixels[(size_t)(y + row) * stride + x] = colors[color];
            }
    }
    return image;
#undef WRONG
}
