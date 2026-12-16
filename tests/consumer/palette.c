/* Palette sets: decoding, lookup, malformed JSON and allocation failure.
 *   argand_palette --dump < palettes.json
 * prints "id background ink color..." per palette (hex), for comparison
 * with a reference JSON reader.
 *   argand_palette --shipped palettes/argand.json
 * checks the palettes the SDK ships. */
#include <argand/palette.h>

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

static const char sample[] =
    "[{\"id\": \"dusk\", \"name\": \"Dusk \\u2014 \\ud83c\\udf19\", \"group\": \"g\", \"background\": \"#11100e\",\n"
    "  \"ink\": \"#E2D9C9\", \"colors\": [\"#31354f\", 6649465, \"#abc\"], \"note\": \"\", \"extra\": {\"x\": [1, 2.5e3, null]}},\n"
    " {\"id\": \"plain\", \"colors\": [0]}]";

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

static uint32_t rgb(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }

static ArgandResult decode(const char *json, size_t length, const ArgandPaletteLimits *limits)
{
    ArgandPaletteSet *set = NULL;
    const ArgandResult r = argand_palette_set_decode_json((ArgandByteView){json, length}, limits, NULL, &set);
    CHECK((set != NULL) == (r == ARGAND_RESULT_OK));
    argand_palette_set_destroy(set);
    return r;
}

static void valid(void)
{
    ArgandPaletteSet *set;
    CHECK(argand_palette_set_decode_json(TEXT(sample), NULL, NULL, &set) == ARGAND_RESULT_OK);
    CHECK(argand_palette_set_count(set) == 2);
    ArgandNamedPalette p;
    CHECK(argand_palette_set_find(set, TEXT("dusk"), &p) == ARGAND_RESULT_OK);
    CHECK(p.name.count == strlen("Dusk \xe2\x80\x94 \xf0\x9f\x8c\x99") &&
          !memcmp(p.name.data, "Dusk \xe2\x80\x94 \xf0\x9f\x8c\x99", p.name.count));
    CHECK(rgb(p.background) == 0x11100e && rgb(p.ink) == 0xe2d9c9 && p.ink.alpha == 255 && p.note.count == 0);
    CHECK(p.colors.count == 3 && rgb(p.colors.colors[0]) == 0x31354f && rgb(p.colors.colors[1]) == 6649465 &&
          rgb(p.colors.colors[2]) == 0xaabbcc);
    CHECK(argand_palette_set_entry(set, 1, &p) == ARGAND_RESULT_OK && p.background.alpha == 0 && p.colors.count == 1);
    CHECK(argand_palette_set_entry(set, 2, &p) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_palette_set_find(set, TEXT("none"), &p) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_palette_set_destroy(set);

    ArgandRgba c;
    CHECK(argand_palette_xterm(196, &c) == ARGAND_RESULT_OK && rgb(c) == 0xff0000);
    CHECK(argand_palette_xterm(232, &c) == ARGAND_RESULT_OK && rgb(c) == 0x080808);
    CHECK(argand_palette_xterm(11, &c) == ARGAND_RESULT_OK && rgb(c) == 0xffff55);
    CHECK(argand_palette_xterm(256, &c) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_color_parse_hex(TEXT("#12345"), &c) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_color_parse_hex(TEXT("#12345g"), &c) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(decode("[]", 2, NULL) == ARGAND_RESULT_OK);
}

static void malformed(void)
{
    static const char *const bad[] = {
        "", "{}", "[{}]", "[{\"id\": \"a\"}]", "[{\"colors\": [1]}]", "[{\"id\": \"\", \"colors\": [1]}]",
        "[{\"id\": \"a\", \"colors\": []}]", "[{\"id\": \"a\", \"colors\": [16777216]}]",
        "[{\"id\": \"a\", \"colors\": [1.5]}]", "[{\"id\": \"a\", \"colors\": [-1]}]",
        "[{\"id\": \"a\", \"colors\": [\"#1234567\"]}]", "[{\"id\": \"a\", \"id\": \"b\", \"colors\": [1]}]",
        "[{\"id\": \"a\", \"colors\": [1]}, {\"id\": \"a\", \"colors\": [2]}]",
        "[{\"id\": \"a\\ud800\", \"colors\": [1]}]", "[{\"id\": \"\x80\", \"colors\": [1]}]",
        "[{\"id\": \"a\", \"colors\": [01]}]", "[{\"id\": \"a\", \"colors\": [1],}]", "[{\"id\": 1, \"colors\": [1]}]",
        "[{\"id\": \"a\", \"colors\": [1]}] x", "[{\"id\": \"a\nb\", \"colors\": [1]}]",
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        const ArgandResult r = decode(bad[i], strlen(bad[i]), NULL);
        if (r != ARGAND_RESULT_INVALID_ARGUMENT) {
            fprintf(stderr, "case %zu: %d\n", i, (int)r);
            exit(EXIT_FAILURE);
        }
    }
    char deep[300];
    size_t n = 0;
    n += (size_t)snprintf(deep, sizeof deep, "[{\"id\": \"a\", \"colors\": [1], \"x\": ");
    for (int i = 0; i < 100; ++i) deep[n++] = '[';
    for (int i = 0; i < 100; ++i) deep[n++] = ']';
    n += (size_t)snprintf(deep + n, sizeof deep - n, "}]");
    CHECK(decode(deep, n, NULL) == ARGAND_RESULT_OUT_OF_RANGE);
    const ArgandPaletteLimits one = {.max_palettes = 1, .max_colors = 2};
    CHECK(decode(sample, sizeof sample - 1, &one) == ARGAND_RESULT_OUT_OF_RANGE);
    const ArgandPaletteLimits few = {.max_palettes = 8, .max_colors = 2};
    CHECK(decode(sample, sizeof sample - 1, &few) == ARGAND_RESULT_OUT_OF_RANGE);

    for (size_t cut = 0; cut < sizeof sample - 1; ++cut) CHECK(decode(sample, cut, NULL) != ARGAND_RESULT_OK);
    unsigned long long state = 2030;
    char buffer[sizeof sample];
    for (int round = 0; round < 20000; ++round) {
        memcpy(buffer, sample, sizeof sample);
        for (int f = 0; f < 1 + round % 4; ++f) {
            state ^= state << 13; state ^= state >> 7; state ^= state << 17;
            buffer[state % (sizeof sample - 1)] ^= (char)(1u << (state >> 40) % 8);
        }
        ArgandPaletteSet *set = NULL;
        const ArgandResult r = argand_palette_set_decode_json((ArgandByteView){buffer, sizeof sample - 1}, NULL, NULL, &set);
        CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_INVALID_ARGUMENT || r == ARGAND_RESULT_OUT_OF_RANGE);
        if (set) {
            ArgandNamedPalette p;
            for (size_t i = 0; i < argand_palette_set_count(set); ++i)
                CHECK(argand_palette_set_entry(set, i, &p) == ARGAND_RESULT_OK && p.id.count && p.colors.count);
        }
        argand_palette_set_destroy(set);
    }
    for (long fail = 0;; ++fail) {
        Budget budget = {fail, 0};
        const ArgandAllocator counted = {.context = &budget, .allocate = allocate, .release = release};
        ArgandPaletteSet *set = NULL;
        const ArgandResult r = argand_palette_set_decode_json(TEXT(sample), NULL, &counted, &set);
        if (r == ARGAND_RESULT_OK) {
            argand_palette_set_destroy(set);
            CHECK(budget.live == 0 && fail == 4);
            break;
        }
        CHECK(r == ARGAND_RESULT_ALLOCATION_FAILED && budget.live == 0 && !set);
    }
}

static int dump(void)
{
    size_t capacity = 1 << 16, length = 0;
    char *bytes = malloc(capacity);
    for (size_t got; bytes && (got = fread(bytes + length, 1, capacity - length, stdin)) > 0;) {
        length += got;
        if (length == capacity) bytes = realloc(bytes, capacity *= 2);
    }
    ArgandPaletteSet *set;
    if (!bytes || argand_palette_set_decode_json((ArgandByteView){bytes, length}, NULL, NULL, &set) != ARGAND_RESULT_OK) return 1;
    for (size_t i = 0; i < argand_palette_set_count(set); ++i) {
        ArgandNamedPalette p;
        argand_palette_set_entry(set, i, &p);
        printf("%.*s %06x %06x", (int)p.id.count, p.id.data, rgb(p.background), rgb(p.ink));
        for (size_t k = 0; k < p.colors.count; ++k) printf(" %06x", rgb(p.colors.colors[k]));
        printf("\n");
    }
    argand_palette_set_destroy(set);
    free(bytes);
    return 0;
}

/* The palettes the SDK ships: forty-eight in eleven groups, each with a name, four to sixteen opaque colours, and an
 * ink that reads on its background. */
static int shipped(const char *path)
{
    static char text[1 << 16];
    FILE *file = fopen(path, "rb");
    CHECK(file);
    const size_t length = fread(text, 1, sizeof text, file);
    CHECK(feof(file) && !ferror(file));
    fclose(file);
    ArgandPaletteSet *set = NULL;
    CHECK(argand_palette_set_decode_json((ArgandByteView){text, length}, NULL, NULL, &set) == ARGAND_RESULT_OK);
    CHECK(argand_palette_set_count(set) == 48);
    ArgandNamedPalette p, before = {0};
    int groups = 0;
    for (size_t i = 0; i < argand_palette_set_count(set); ++i) {
        CHECK(argand_palette_set_entry(set, i, &p) == ARGAND_RESULT_OK);
        CHECK(p.id.count && p.name.count && p.group.count);
        CHECK(p.colors.count >= 4 && p.colors.count <= 16);
        CHECK(p.background.alpha == 255 && p.ink.alpha == 255);
        CHECK(p.ink.red > p.background.red + 128 && p.ink.green > p.background.green + 128);
        for (size_t k = 0; k < p.colors.count; ++k) CHECK(p.colors.colors[k].alpha == 255);
        if (!i || p.group.count != before.group.count || memcmp(p.group.data, before.group.data, p.group.count)) ++groups;
        before = p;
    }
    CHECK(groups == 11);
    CHECK(argand_palette_set_find(set, TEXT("molten-lava"), &p) == ARGAND_RESULT_OK && p.colors.count == 5 && rgb(p.colors.colors[3]) == 0xee7f2d);
    CHECK(argand_palette_set_find(set, TEXT("ansi16"), &p) == ARGAND_RESULT_OK && p.colors.count == 16);
    argand_palette_set_destroy(set);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "--shipped")) return shipped(argv[2]);
    if (argc == 2 && !strcmp(argv[1], "--dump")) return dump();
    valid();
    malformed();
    return 0;
}
