/* The stock page palettes (<argand/page_palette.h>): every name resolves,
 * every palette has sixteen opaque roles that differ from each other, dark
 * pages with type that reads (each weight lighter than the last, all
 * lighter than the paper); and recolor maps each role of one palette to
 * the same role of another in any text, keeping alpha digits and leaving
 * every other colour and longer hex runs alone. A palette made of any list of
 * colours has the same sixteen roles, in order from ground to type. */
#include <argand/page_palette.h>
#include <argand/palette.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(condition) do { if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static double light(ArgandRgba c) { return .2126 * c.red + .7152 * c.green + .0722 * c.blue; }

static void palettes(void)
{
    static const char *const names[] = {"velvet", "tidal", "copper", "pearl", "ember", "moss", "dusk", "frost", "desert"};
    CHECK(argand_page_palette_count() == 9);
    for (size_t i = 0; i < argand_page_palette_count(); ++i) {
        ArgandPagePalette p;
        size_t index = 99;
        OK(argand_page_palette_get(i, &p));
        CHECK(!strcmp(p.name, names[i]) && p.title && p.title[0] && p.subtitle && p.subtitle[0]);
        OK(argand_page_palette_find(p.name, &index));
        CHECK(index == i);
        for (int r = 0; r < ARGAND_PAGE_ROLES; ++r) {
            CHECK(p.roles[r].alpha == 255);
            for (int q = 0; q < r; ++q) CHECK(memcmp(&p.roles[r], &p.roles[q], sizeof p.roles[r]) != 0);
        }
        CHECK(light(p.roles[ARGAND_PAGE_INK]) < 30);
        for (int r = ARGAND_PAGE_DEEP; r <= ARGAND_PAGE_BRIGHT; ++r) CHECK(light(p.roles[r]) > light(p.roles[r - 1]));
    }
    ArgandPagePalette p;
    size_t index;
    CHECK(argand_page_palette_get(9, &p) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_page_palette_find("aurora", &index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_page_palette_find(NULL, &index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(!strcmp(argand_page_role_name(ARGAND_PAGE_INK), "ink") && !strcmp(argand_page_role_name(ARGAND_PAGE_BAD), "bad") &&
          argand_page_role_name(ARGAND_PAGE_ROLES) == NULL);
    printf("page palettes: 9 resolve by name, 16 distinct opaque roles each, type lighter weight by weight\n");
}

static void recolor(void)
{
    ArgandPagePalette velvet, ember;
    OK(argand_page_palette_get(0, &velvet));
    OK(argand_page_palette_get(4, &ember));
    const char *text = "{\"fill\":\"#0c0d16\",\"ink\":\"#AF88BB\",\"glass\":\"#11121dcc\",\"other\":\"#123456\",\"long\":\"#0c0d16ff00\","
                       "\"id\":\"#0c0d1\",\"end\":\"#e07a86\"}";
    char out[512];
    size_t written = 0;
    OK(argand_page_palette_recolor(&velvet, &ember, (ArgandByteView){text, strlen(text)}, out, sizeof out, &written));
    const char *expected = "{\"fill\":\"#140b0c\",\"ink\":\"#e08a4f\",\"glass\":\"#1c1012cc\",\"other\":\"#123456\",\"long\":\"#0c0d16ff00\","
                           "\"id\":\"#0c0d1\",\"end\":\"#ea7a74\"}";
    CHECK(!strcmp(out, expected) && written == strlen(expected));
    if (strcmp(out, expected)) fprintf(stderr, "got %s\n", out);
    /* Back again gives the text in lower case. */
    char back[512];
    OK(argand_page_palette_recolor(&ember, &velvet, (ArgandByteView){out, written}, back, sizeof back, &written));
    CHECK(strstr(back, "\"fill\":\"#0c0d16\"") && strstr(back, "\"ink\":\"#af88bb\"") && strstr(back, "\"glass\":\"#11121dcc\""));
    /* Too small: the length it needs, a terminated prefix. */
    char small[8];
    CHECK(argand_page_palette_recolor(&velvet, &ember, (ArgandByteView){text, strlen(text)}, small, sizeof small, &written) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(written == strlen(expected) && small[7] == 0 && !strncmp(small, expected, 7));
    CHECK(argand_page_palette_recolor(&velvet, &ember, (ArgandByteView){text, strlen(text)}, NULL, 0, &written) == ARGAND_RESULT_OUT_OF_RANGE &&
          written == strlen(expected));
    CHECK(argand_page_palette_recolor(NULL, &ember, (ArgandByteView){text, 3}, out, sizeof out, &written) == ARGAND_RESULT_INVALID_ARGUMENT);
    printf("page palettes: recolor maps roles in text, keeps alpha, leaves other colours and longer runs\n");
}

static ArgandRgba hex(const char *text)
{
    ArgandRgba c = {0};
    OK(argand_color_parse_hex((ArgandByteView){text, strlen(text)}, &c));
    return c;
}

static bool same(ArgandRgba a, ArgandRgba b) { return !memcmp(&a, &b, sizeof a); }

/* What holds for every palette that is made: opaque, sixteen colours, and type that moves away from the ground. */
static void sound(const ArgandPagePalette *p, int line)
{
    const double side = light(p->roles[ARGAND_PAGE_BRIGHT]) > light(p->roles[ARGAND_PAGE_INK]) ? 1 : -1;
    bool good = fabs(light(p->roles[ARGAND_PAGE_TEXT]) - light(p->roles[ARGAND_PAGE_INK])) > 45;
    for (int r = 0; r < ARGAND_PAGE_ROLES; ++r) {
        good &= p->roles[r].alpha == 255;
        for (int q = 0; q < r; ++q) good &= !same(p->roles[r], p->roles[q]);
        if (r && r <= ARGAND_PAGE_BRIGHT) good &= (light(p->roles[r]) - light(p->roles[r - 1])) * side > 0;
        if (r >= ARGAND_PAGE_GOOD) good &= fabs(light(p->roles[r]) - light(p->roles[ARGAND_PAGE_INK])) > 40;
    }
    if (good) return;
    ++failures;
    fprintf(stderr, "line %d:", line);
    for (int r = 0; r < ARGAND_PAGE_ROLES; ++r) fprintf(stderr, " %s #%02x%02x%02x", argand_page_role_name((ArgandPageRole)r), p->roles[r].red, p->roles[r].green, p->roles[r].blue);
    fprintf(stderr, "\n");
}

static void made(void)
{
    const ArgandRgba none = {0};
    ArgandPagePalette p = {0};
    const ArgandRgba five[] = {hex("#647795"), hex("#af88bb"), hex("#69a9a5"), hex("#b89477"), hex("#7f73ad")};
    /* A ground, an ink and five accents stand where they are put. */
    OK(argand_page_palette_make((ArgandPaletteView){five, 5}, hex("#111018"), hex("#e2d9c9"), &p));
    sound(&p, __LINE__);
    CHECK(same(p.roles[ARGAND_PAGE_INK], hex("#111018")) && same(p.roles[ARGAND_PAGE_BRIGHT], hex("#e2d9c9")) && !p.name && !p.title && !p.subtitle);
    for (int i = 0; i < 5; ++i) CHECK(same(p.roles[ARGAND_PAGE_A + i], five[i]));
    /* Paper: the same rule with the light side below. */
    OK(argand_page_palette_make((ArgandPaletteView){five, 5}, hex("#f6f1e7"), hex("#1d1a16"), &p));
    sound(&p, __LINE__);
    CHECK(light(p.roles[ARGAND_PAGE_DEEP]) < light(p.roles[ARGAND_PAGE_INK]) && light(p.roles[ARGAND_PAGE_GOOD]) < 150);
    /* No ground and no ink: the darkest, and the one farthest from it, which are then no accents. */
    const ArgandRgba list[] = {hex("#af88bb"), hex("#f4f5f8"), hex("#0b100c"), hex("#69a9a5"), hex("#af88bb")};
    OK(argand_page_palette_make((ArgandPaletteView){list, 5}, none, none, &p));
    sound(&p, __LINE__);
    CHECK(same(p.roles[ARGAND_PAGE_INK], list[2]) && same(p.roles[ARGAND_PAGE_BRIGHT], list[1]) && same(p.roles[ARGAND_PAGE_A], list[0]) && same(p.roles[ARGAND_PAGE_B], list[3]));
    /* One colour, and colours that are all alike: still a page that reads. */
    OK(argand_page_palette_make((ArgandPaletteView){list, 1}, none, none, &p));
    sound(&p, __LINE__);
    const ArgandRgba alike[] = {hex("#808080"), hex("#818181"), hex("#828282")};
    OK(argand_page_palette_make((ArgandPaletteView){alike, 3}, none, none, &p));
    sound(&p, __LINE__);
    OK(argand_page_palette_make((ArgandPaletteView){alike, 3}, hex("#ffffff"), hex("#ffffff"), &p));
    sound(&p, __LINE__);
    OK(argand_page_palette_make((ArgandPaletteView){alike, 3}, hex("#000000"), hex("#000000"), &p));
    sound(&p, __LINE__);
    /* No accents at all, between a ground and an ink. */
    OK(argand_page_palette_make((ArgandPaletteView){NULL, 0}, hex("#000000"), hex("#ffffff"), &p));
    sound(&p, __LINE__);
    /* A ramp of 256: five that differ. */
    static ArgandRgba ramp[256];
    for (int i = 0; i < 256; ++i) ramp[i] = (ArgandRgba){(uint8_t)i, (uint8_t)(255 - i), (uint8_t)(i / 2), 255};
    OK(argand_page_palette_make((ArgandPaletteView){ramp, 256}, hex("#101010"), hex("#f0f0f0"), &p));
    sound(&p, __LINE__);
    for (int i = 1; i < 5; ++i) CHECK(p.roles[ARGAND_PAGE_A + i].red >= p.roles[ARGAND_PAGE_A + i - 1].red + 20);

    p = (ArgandPagePalette){.name = "kept"};
    CHECK(argand_page_palette_make((ArgandPaletteView){NULL, 0}, none, hex("#ffffff"), &p) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_page_palette_make((ArgandPaletteView){NULL, 0}, hex("#ffffff"), none, &p) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_page_palette_make((ArgandPaletteView){NULL, 2}, none, none, &p) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_page_palette_make((ArgandPaletteView){ramp, 257}, none, none, &p) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_page_palette_make((ArgandPaletteView){five, 5}, none, none, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(!strcmp(p.name, "kept"));
    printf("page palettes: one made of any list has sixteen colours and type that reads\n");
}

/* The palettes the SDK comes with, where the test was told where they are. */
static void shipped(const char *path)
{
    static char text[1 << 18];
    FILE *file = fopen(path, "rb");
    CHECK(file);
    if (!file) return;
    const size_t count = fread(text, 1, sizeof text, file);
    fclose(file);
    ArgandPaletteSet *set = NULL;
    OK(argand_palette_set_decode_json((ArgandByteView){text, count}, NULL, NULL, &set));
    CHECK(argand_palette_set_count(set) == 48);
    for (size_t i = 0; i < argand_palette_set_count(set); ++i) {
        ArgandNamedPalette named, built;
        ArgandPagePalette p;
        OK(argand_palette_set_entry(set, i, &named));
        /* The palettes in the library are the file's. */
        OK(argand_shipped_palette_get(i, &built));
        CHECK(built.id.count == named.id.count && !memcmp(built.id.data, named.id.data, named.id.count));
        CHECK(built.name.count == named.name.count && !memcmp(built.name.data, named.name.data, named.name.count));
        CHECK(built.colors.count == named.colors.count && !memcmp(built.colors.colors, named.colors.colors, named.colors.count * sizeof *named.colors.colors));
        CHECK(!memcmp(&built.background, &named.background, sizeof named.background) && !memcmp(&built.ink, &named.ink, sizeof named.ink));
        OK(argand_page_palette_make(named.colors, named.background, named.ink, &p));
        const int before = failures;
        sound(&p, __LINE__);
        if (failures != before) fprintf(stderr, "in %.*s\n", (int)named.id.count, named.id.data);
        OK(argand_page_palette_make(named.colors, (ArgandRgba){0}, (ArgandRgba){0}, &p));
        sound(&p, __LINE__);
    }
    argand_palette_set_destroy(set);
}

int main(int count, char **arguments)
{
    palettes();
    recolor();
    made();
    if (count > 1) shipped(arguments[1]);
    if (failures) fprintf(stderr, "%d failures\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
