/* Color maps: pairs are exact, what stands between them stays in order, a map that changes nothing changes nothing, and a
 * tree shown through one shows the mapped picture of the same tree without one, however it was brought up to date. */
#include <argand/color_map.h>
#include <argand/component.h>
#include <argand/frame.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { fprintf(stderr, "color map line %d: %s\n", __LINE__, #condition); exit(EXIT_FAILURE); } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static ArgandRgba rgb(uint32_t v) { return (ArgandRgba){(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255}; }
static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }
static int distance(ArgandRgba a, ArgandRgba b)
{
    const int r = abs(a.red - b.red), g = abs(a.green - b.green), c = abs(a.blue - b.blue);
    return r > g ? (r > c ? r : c) : g > c ? g : c;
}
static double light(ArgandRgba c)
{
    ArgandColor lab;
    OK(argand_color_convert(argand_color_from_rgba(c), ARGAND_COLOR_OKLAB, ARGAND_GAMUT_CLIP, &lab));
    return lab.channel[0];
}
static ArgandRgba between(ArgandRgba a, ArgandRgba b, int step, int steps)
{
    return (ArgandRgba){(uint8_t)((a.red * (steps - step) + b.red * step) / steps), (uint8_t)((a.green * (steps - step) + b.green * step) / steps),
                        (uint8_t)((a.blue * (steps - step) + b.blue * step) / steps), 255};
}

typedef struct Budget { long remaining, live; } Budget;
static void *budget_allocate(void *context, size_t bytes, size_t alignment)
{
    Budget *b = context;
    (void)alignment;
    if (!b->remaining) return NULL;
    if (b->remaining > 0) --b->remaining;
    ++b->live;
    return malloc(bytes);
}
static void budget_release(void *context, void *address, size_t bytes, size_t alignment)
{
    (void)bytes;
    (void)alignment;
    --((Budget *)context)->live;
    free(address);
}

static void pairs(void)
{
    const ArgandColorPair two[] = {{rgb(0x102030), rgb(0xf0e0d0)}, {rgb(0xd04020), {32, 64, 208, 3}}};
    ArgandColorMap *map = NULL;
    OK(argand_color_map_create(NULL, two, 2, &map));
    CHECK(same(argand_color_map_apply(map, rgb(0x102030)), rgb(0xf0e0d0)));
    /* A pair keeps the alpha of the color it is given, not its partner's; a color that is not there stays so. */
    CHECK(same(argand_color_map_apply(map, (ArgandRgba){0xd0, 0x40, 0x20, 128}), (ArgandRgba){32, 64, 208, 128}));
    CHECK(same(argand_color_map_apply(map, (ArgandRgba){0x10, 0x20, 0x30, 0}), (ArgandRgba){0x10, 0x20, 0x30, 0}));
    CHECK(same(argand_color_map_apply(NULL, rgb(0x123456)), rgb(0x123456)));
    argand_color_map_destroy(map);

    map = (ArgandColorMap *)&map;
    ArgandColorMap *const before = map;
    const ArgandColorPair twice[] = {{rgb(1), rgb(2)}, {rgb(3), rgb(4)}, {{0, 0, 1, 9}, rgb(5)}};
    CHECK(argand_color_map_create(NULL, twice, 3, &map) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_color_map_create(NULL, two, 0, &map) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_color_map_create(NULL, NULL, 1, &map) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_color_map_create(NULL, two, 2, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    static ArgandColorPair many[ARGAND_COLOR_MAP_PAIRS + 1];
    for (uint32_t i = 0; i <= ARGAND_COLOR_MAP_PAIRS; ++i) many[i] = (ArgandColorPair){rgb(i * 40503u & 0xffffff), rgb(i * 977)};
    CHECK(argand_color_map_create(NULL, many, ARGAND_COLOR_MAP_PAIRS + 1, &map) == ARGAND_RESULT_INVALID_ARGUMENT);
    Budget none = {0, 0};
    CHECK(argand_color_map_create(&(ArgandAllocator){&none, budget_allocate, budget_release}, two, 2, &map) == ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(map == before);
    OK(argand_color_map_create(NULL, many, ARGAND_COLOR_MAP_PAIRS, &map));
    for (uint32_t i = 0; i < ARGAND_COLOR_MAP_PAIRS; ++i) CHECK(same(argand_color_map_apply(map, many[i].from), many[i].to));
    argand_color_map_destroy(map);
    argand_color_map_destroy(NULL);
}

static void nothing_changes(void)
{
    ArgandPagePalette velvet;
    OK(argand_page_palette_get(0, &velvet));
    ArgandColorMap *map = NULL;
    OK(argand_color_map_story(NULL, &velvet, &velvet, &map));
    for (uint32_t r = 0; r < 256; r += 5)
        for (uint32_t g = 0; g < 256; g += 3)
            for (uint32_t b = 0; b < 256; b += 5) {
                const ArgandRgba c = rgb(r << 16 | g << 8 | b);
                CHECK(same(argand_color_map_apply(map, c), c));
            }
    argand_color_map_destroy(map);
}

/* A story told in every other one. */
static void stories(size_t from)
{
    ArgandPagePalette story, to;
    OK(argand_page_palette_get(from, &story));
    /* The third accent of frost is one of its greys: where it lies between two of them, it goes where an accent goes. */
    const bool apart = strcmp(story.name, "frost") != 0;
    for (size_t i = 0; i <= argand_page_palette_count(); ++i) {
        if (i < argand_page_palette_count()) OK(argand_page_palette_get(i, &to));
        else {
            /* A page of paper: dark to light is turned around. */
            static const ArgandRgba accents[] = {{0x2f, 0x5d, 0x8a, 255}, {0x8a, 0x3f, 0x6b, 255}, {0x2d, 0x7a, 0x6b, 255}, {0x9a, 0x5a, 0x1e, 255}, {0x5a, 0x4a, 0x9a, 255}};
            OK(argand_page_palette_make((ArgandPaletteView){accents, 5}, rgb(0xf6f1e7), rgb(0x1d1a16), &to));
        }
        ArgandColorMap *map = NULL;
        OK(argand_color_map_story(NULL, &story, &to, &map));
        for (int r = 0; r < ARGAND_PAGE_ROLES; ++r) CHECK(same(argand_color_map_apply(map, story.roles[r]), to.roles[r]));
        /* The eight grounds and weights of type, and what is blended between them, stay in order. */
        const double side = light(to.roles[ARGAND_PAGE_BRIGHT]) > light(to.roles[ARGAND_PAGE_INK]) ? 1 : -1;
        double before = light(to.roles[ARGAND_PAGE_INK]);
        ArgandRgba last = to.roles[ARGAND_PAGE_INK];
        for (int r = 0; r < ARGAND_PAGE_BRIGHT; ++r)
            for (int s = 1; s <= 64; ++s) {
                const ArgandRgba c = argand_color_map_apply(map, between(story.roles[r], story.roles[r + 1], s, 64));
                const double now = light(c);
                if ((now - before) * side < -.01 && apart) fprintf(stderr, "%s: %d.%d goes back by %f\n", to.name ? to.name : "paper", r, s, (before - now) * side);
                CHECK(!apart || (now - before) * side >= -.01);
                if ((now - before) * side > 0) before = now;
                CHECK(distance(c, last) <= (apart ? 12 : 14));
                last = c;
            }
        /* From the ground to an accent and back: no step in it stands out, and it ends where the two pairs end. The way to a
         * vivid accent is longer, and so are its steps. */
        for (int a = ARGAND_PAGE_A; a <= ARGAND_PAGE_E; ++a) {
            const int way = distance(to.roles[ARGAND_PAGE_INK], to.roles[a]) / (apart ? 16 : 14), most = way > 12 ? way : 12;
            last = to.roles[ARGAND_PAGE_INK];
            for (int s = 1; s <= 128; ++s) {
                const ArgandRgba c = argand_color_map_apply(map, between(story.roles[ARGAND_PAGE_INK], story.roles[a], s, 128));
                if (distance(c, last) > most) fprintf(stderr, "%s: accent %d at %d jumps by %d\n", to.name ? to.name : "paper", a - ARGAND_PAGE_A, s, distance(c, last));
                CHECK(distance(c, last) <= most);
                last = c;
            }
            CHECK(same(last, to.roles[a]));
        }
        argand_color_map_destroy(map);
    }
    /* Two roles in one color: the earlier one decides. */
    ArgandPagePalette doubled = story;
    doubled.roles[ARGAND_PAGE_RAISED] = doubled.roles[ARGAND_PAGE_INK];
    OK(argand_page_palette_get(from ? 0 : 1, &to));
    ArgandColorMap *map = NULL;
    OK(argand_color_map_story(NULL, &doubled, &to, &map));
    CHECK(same(argand_color_map_apply(map, doubled.roles[ARGAND_PAGE_RAISED]), to.roles[ARGAND_PAGE_INK]));
    argand_color_map_destroy(map);
    CHECK(argand_color_map_story(NULL, NULL, &to, &map) == ARGAND_RESULT_INVALID_ARGUMENT && argand_color_map_story(NULL, &to, NULL, &map) == ARGAND_RESULT_INVALID_ARGUMENT);
}

/* What is darker than a story's ground is, on a light page, lighter than the page, and soon past what a screen can show.
 * It keeps its lightness and its hue and loses color: on amber it goes to white. Cut off channel by channel it went to a
 * strong yellow, with more color than the page has. */
static void past_white(void)
{
    static const ArgandRgba accents[] = {{0x2f, 0x5d, 0x8a, 255}, {0x8a, 0x3f, 0x6b, 255}, {0x2d, 0x7a, 0x6b, 255}, {0x9a, 0x5a, 0x1e, 255}, {0x5a, 0x4a, 0x9a, 255}};
    const ArgandRgba ground = rgb(0xffca71);
    ArgandPagePalette amber, story;
    ArgandColor page, c;
    OK(argand_page_palette_make((ArgandPaletteView){accents, 5}, ground, rgb(0x1d1a16), &amber));
    OK(argand_color_convert(argand_color_from_rgba(ground), ARGAND_COLOR_OKLCH, ARGAND_GAMUT_CLIP, &page));
    for (size_t i = 0; i < argand_page_palette_count(); ++i) {
        OK(argand_page_palette_get(i, &story));
        ArgandColorMap *map = NULL;
        OK(argand_color_map_story(NULL, &story, &amber, &map));
        for (int s = 0; s < 16; ++s) {
            OK(argand_color_convert(argand_color_from_rgba(argand_color_map_apply(map, between(rgb(0), story.roles[ARGAND_PAGE_INK], s, 16))), ARGAND_COLOR_OKLCH, ARGAND_GAMUT_CLIP, &c));
            const double by = c.channel[2] > page.channel[2] ? c.channel[2] - page.channel[2] : page.channel[2] - c.channel[2];
            CHECK(c.channel[0] >= page.channel[0] - .01);
            CHECK(c.channel[1] <= .03 || by <= 12);
            CHECK(s || c.channel[1] <= .04);
        }
        argand_color_map_destroy(map);
    }
}

static void shade(void)
{
    const ArgandColorPair one = {rgb(0x102030), rgb(0xf0e0d0)};
    ArgandColorMap *map = NULL;
    OK(argand_color_map_create(NULL, &one, 1, &map));
    const ArgandShadeSample sample = {.size = {1, 1}, .below = {.glyph = {"x", 1}, .columns = 1, .style = {.foreground = rgb(0x102030), .background = {0x10, 0x20, 0x30, 40}}}};
    ArgandShadeCell cell = sample.below;
    bool keep = false;
    OK(argand_color_map_shade(map, &sample, &cell, &keep));
    CHECK(keep && cell.glyph.count == 1 && cell.glyph.data[0] == 'x' && cell.columns == 1);
    CHECK(same(cell.style.foreground, rgb(0xf0e0d0)) && same(cell.style.background, (ArgandRgba){0xf0, 0xe0, 0xd0, 40}));
    CHECK(argand_color_map_shade(NULL, &sample, &cell, &keep) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_color_map_destroy(map);
}

/* ---- a tree through a map ---- */

static const ArgandCellSize size = {24, 6};

static void command(ArgandScene *scene, const char *json)
{
    if (argand_scene_command(scene, (ArgandByteView){json, strlen(json)}) != ARGAND_RESULT_OK) {
        fprintf(stderr, "%s\n%s\n", argand_scene_error(scene), json);
        exit(EXIT_FAILURE);
    }
}

static ArgandScene *page(const ArgandAllocator *allocator)
{
    ArgandScene *scene = NULL;
    OK(argand_scene_create(allocator, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    command(scene, "[{\"op\":\"box\",\"id\":\"page\",\"kind\":\"column\",\"items\":[{\"growColumns\":true},{\"growColumns\":true},{\"growColumns\":true}]},"
                   "{\"op\":\"label\",\"id\":\"one\",\"parent\":\"page\",\"text\":\"first\",\"foreground\":\"#b7b8d2\",\"background\":\"#0c0d16\"},"
                   "{\"op\":\"label\",\"id\":\"two\",\"parent\":\"page\",\"text\":\"\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x91\xa7 family\",\"foreground\":\"#af88bb\",\"background\":\"#11121d\"},"
                   "{\"op\":\"label\",\"id\":\"three\",\"parent\":\"page\",\"text\":\"third\",\"foreground\":\"#69a9a5\",\"background\":\"#191a2a\"}]");
    return scene;
}

static void agree_at(int line, const ArgandFrame *shown, const ArgandFrame *plain, const ArgandColorMap *map)
{
    for (int y = 0; y < (int)size.rows; ++y)
        for (int x = 0; x < (int)size.columns; ++x) {
            ArgandCellView a, b;
            OK(argand_frame_cell(shown, (ArgandCellPoint){x, y}, &a));
            OK(argand_frame_cell(plain, (ArgandCellPoint){x, y}, &b));
            const bool glyph = a.glyph.count == b.glyph.count && a.glyph_columns == b.glyph_columns && (!a.glyph.count || !memcmp(a.glyph.data, b.glyph.data, a.glyph.count));
            if (glyph && (!b.glyph.count || same(a.style.foreground, argand_color_map_apply(map, b.style.foreground))) &&
                same(a.style.background, argand_color_map_apply(map, b.style.background))) continue;
            fprintf(stderr, "color map line %d: the cell at %d,%d is '%.*s', not '%.*s' in the map's colors\n", line, x, y, (int)a.glyph.count,
                    a.glyph.count ? a.glyph.data : "", (int)b.glyph.count, b.glyph.count ? b.glyph.data : "");
            exit(EXIT_FAILURE);
        }
}
#define agree(shown, plain, map) agree_at(__LINE__, shown, plain, map)

static void tree(void)
{
    ArgandPagePalette velvet, tidal, ember;
    OK(argand_page_palette_get(0, &velvet));
    OK(argand_page_palette_get(1, &tidal));
    OK(argand_page_palette_get(4, &ember));
    ArgandColorMap *sea = NULL, *fire = NULL;
    OK(argand_color_map_story(NULL, &velvet, &tidal, &sea));
    OK(argand_color_map_story(NULL, &velvet, &ember, &fire));
    ArgandScene *plain = page(NULL), *shown = page(NULL);
    ArgandTree *t = argand_scene_tree(shown);
    const ArgandFrame *a, *b;
    OK(argand_scene_render(plain, size, &a));
    OK(argand_scene_render(shown, size, &b));
    agree(b, a, NULL);
    /* Set: shown at the next publish, and not before. */
    OK(argand_tree_set_color_map(t, sea));
    agree(argand_tree_frame(t), a, NULL);
    OK(argand_scene_render(shown, size, &b));
    agree(b, a, sea);
    ArgandCellView ground;
    OK(argand_frame_cell(b, (ArgandCellPoint){0, 0}, &ground));
    CHECK(same(ground.style.background, tidal.roles[ARGAND_PAGE_INK]) && same(ground.style.foreground, tidal.roles[ARGAND_PAGE_TEXT]));
    /* A part of the page at a time, with a long character that comes, stays and goes. */
    static const char *const changes[] = {
        "{\"op\":\"label\",\"id\":\"one\",\"parent\":\"page\",\"text\":\"fir\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x91\xa7\",\"foreground\":\"#e07a86\",\"background\":\"#0c0d16\"}",
        "{\"op\":\"label\",\"id\":\"two\",\"parent\":\"page\",\"text\":\"a family\",\"foreground\":\"#af88bb\",\"background\":\"#11121d\"}",
        "{\"op\":\"label\",\"id\":\"three\",\"parent\":\"page\",\"text\":\"thire\",\"foreground\":\"#7f9f30\",\"background\":\"#191a2a\"}",
        "{\"op\":\"label\",\"id\":\"one\",\"parent\":\"page\",\"text\":\"first\",\"foreground\":\"#b7b8d2\",\"background\":\"#0c0d16\"}"};
    for (size_t i = 0; i < sizeof changes / sizeof *changes; ++i) {
        command(plain, changes[i]);
        command(shown, changes[i]);
        OK(argand_scene_render(plain, size, &a));
        OK(argand_scene_render(shown, size, &b));
        agree(b, a, sea);
    }
    /* Another map; and one made anew, which may well stand where the last one stood. */
    OK(argand_tree_set_color_map(t, fire));
    OK(argand_scene_render(shown, size, &b));
    agree(b, a, fire);
    argand_color_map_destroy(fire);
    const ArgandColorPair one = {rgb(0xb7b8d2), rgb(0x00ff00)};
    OK(argand_color_map_create(NULL, &one, 1, &fire));
    OK(argand_tree_set_color_map(t, fire));
    OK(argand_scene_render(shown, size, &b));
    agree(b, a, fire);
    /* A restore makes a new tree; the map is the host's and stays. */
    ArgandJsonWriter *writer = NULL;
    OK(argand_json_writer_create(NULL, 1 << 20, &writer));
    OK(argand_scene_snapshot(shown, writer));
    OK(argand_scene_restore(shown, argand_json_writer_view(writer)));
    argand_json_writer_destroy(writer);
    OK(argand_scene_render(shown, size, &b));
    agree(b, a, fire);
    /* Another size, and none. */
    t = argand_scene_tree(shown);
    OK(argand_tree_publish(t, (ArgandCellSize){size.columns + 3, size.rows + 1}));
    OK(argand_tree_publish(t, size));
    agree(argand_tree_frame(t), a, fire);
    OK(argand_tree_set_color_map(t, NULL));
    OK(argand_scene_render(shown, size, &b));
    agree(b, a, NULL);
    CHECK(argand_tree_set_color_map(NULL, sea) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_scene_destroy(shown);

    /* No memory for the second frame: the publish fails, and the tree shows what it showed. */
    Budget budget = {-1, 0};
    const ArgandAllocator limited = {&budget, budget_allocate, budget_release};
    argand_scene_destroy(plain);
    plain = page(NULL);
    OK(argand_scene_render(plain, size, &a));
    shown = page(&limited);
    t = argand_scene_tree(shown);
    OK(argand_scene_render(shown, size, &b));
    OK(argand_tree_set_color_map(t, sea));
    long steps = 0;
    for (ArgandResult result = ARGAND_RESULT_ALLOCATION_FAILED; result != ARGAND_RESULT_OK; ++steps) {
        CHECK(steps < 64);
        agree(argand_tree_frame(t), a, NULL);
        budget.remaining = steps;
        result = argand_tree_publish(t, size);
        CHECK(result == ARGAND_RESULT_OK || result == ARGAND_RESULT_ALLOCATION_FAILED);
    }
    CHECK(steps > 1);
    budget.remaining = -1;
    agree(argand_tree_frame(t), a, sea);
    argand_scene_destroy(shown);
    CHECK(!budget.live);
    argand_scene_destroy(plain);
    argand_color_map_destroy(sea);
    argand_color_map_destroy(fire);
}

/* A part of a page in other colors, as a command: the shade over it gives what the map gives. */
static void recolor(void)
{
    ArgandPagePalette velvet, to;
    OK(argand_page_palette_get(0, &velvet));
    const ArgandRgba accents[] = {rgb(0x2f5d8a), rgb(0x8a3f6b), rgb(0x2d7a6b)};
    const ArgandColorPair pair = {rgb(0xb7b8d2), rgb(0x00ff00)};
    static const char *const how[] = {
        "{\"from\":\"velvet\",\"to\":\"tidal\"}",
        "{\"from\":\"velvet\",\"story\":{\"ground\":\"#f6f1e7\",\"ink\":\"#1d1a16\",\"colors\":[\"#2f5d8a\",\"#8a3f6b\",\"#2d7a6b\"]}}",
        "{\"pairs\":[{\"from\":\"#b7b8d2\",\"to\":\"#00ff00\"}]}"};
    for (int i = 0; i < 3; ++i) {
        ArgandColorMap *map = NULL;
        if (i == 0) OK(argand_page_palette_get(1, &to));
        if (i == 1) OK(argand_page_palette_make((ArgandPaletteView){accents, 3}, rgb(0xf6f1e7), rgb(0x1d1a16), &to));
        OK(i == 2 ? argand_color_map_create(NULL, &pair, 1, &map) : argand_color_map_story(NULL, &velvet, &to, &map));
        ArgandScene *scenes[2];
        const ArgandFrame *frames[2];
        for (int k = 0; k < 2; ++k) {
            OK(argand_scene_create(NULL, NULL, &scenes[k]));
            OK(argand_scene_register_stock(scenes[k]));
            command(scenes[k], "[{\"op\":\"box\",\"id\":\"layers\",\"kind\":\"stack\",\"item\":{\"growColumns\":true,\"growRows\":true}},{\"op\":\"label\",\"id\":\"one\",\"parent\":\"layers\",\"text\":\"under\",\"foreground\":\"#b7b8d2\",\"background\":\"#0c0d16\"}]");
            if (k) {
                char json[400];
                snprintf(json, sizeof json, "{\"op\":\"shade\",\"id\":\"over\",\"parent\":\"layers\",\"hitTestable\":false,\"recolor\":%s}", how[i]);
                command(scenes[k], json);
            }
            OK(argand_scene_render(scenes[k], size, &frames[k]));
        }
        agree(frames[1], frames[0], map);
        static const char *const refused[][2] = {
            {"{\"from\":\"velvet\"}", "Give to, story or pairs"},
            {"{\"to\":\"tidal\",\"story\":{\"colors\":[\"#ffffff\"]}}", "one of to and story"},
            {"{\"to\":\"nowhere\"}", "No palette has that name"},
            {"{\"story\":{\"ground\":\"#ffffff\"}}", "A story needs colors"},
            {"{\"pairs\":[{\"from\":\"#010101\",\"to\":\"#020202\"},{\"from\":\"#010101\",\"to\":\"#030303\"}]}", "start with the same color"},
            {"{\"to\":\"tidal\"},\"glass\":{\"alpha\":1}", "Give one of"}};
        for (size_t r = 0; r < sizeof refused / sizeof *refused; ++r) {
            char json[400];
            snprintf(json, sizeof json, "{\"op\":\"shade\",\"id\":\"bad\",\"parent\":\"layers\",\"recolor\":%s}", refused[r][0]);
            CHECK(argand_scene_command(scenes[0], (ArgandByteView){json, strlen(json)}) != ARGAND_RESULT_OK);
            if (!strstr(argand_scene_error(scenes[0]), refused[r][1])) fprintf(stderr, "%s\n", argand_scene_error(scenes[0]));
            CHECK(strstr(argand_scene_error(scenes[0]), refused[r][1]));
        }
        argand_scene_destroy(scenes[0]);
        argand_scene_destroy(scenes[1]);
        argand_color_map_destroy(map);
    }
}

/* What a cell of a scene shows, at the start of the row that holds `row`. */
static ArgandCellStyle at(ArgandScene *scene, ArgandCellSize area, int x, int y)
{
    const ArgandFrame *frame;
    ArgandCellView cell;
    OK(argand_scene_render(scene, area, &frame));
    OK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell));
    return cell.style;
}

/* An element that keeps its colors, with what is in it, while the page around it is shown through a map. */
static void own_colors(void)
{
    ArgandPagePalette velvet, tidal;
    OK(argand_page_palette_get(0, &velvet));
    OK(argand_page_palette_get(1, &tidal));
    ArgandColorMap *map = NULL;
    OK(argand_color_map_story(NULL, &velvet, &tidal, &map));
    ArgandScene *scene = NULL;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_tree_set_color_map(argand_scene_tree(scene), map));
    const ArgandCellSize area = {20, 4};
    command(scene, "[{\"op\":\"panel\",\"id\":\"page\",\"fill\":\"#0c0d16\"},"
                   "{\"op\":\"box\",\"id\":\"rows\",\"parent\":\"page\",\"kind\":\"column\",\"item\":{\"growColumns\":true}},"
                   "{\"op\":\"label\",\"id\":\"word\",\"parent\":\"rows\",\"text\":\"a\",\"foreground\":\"#b7b8d2\"},"
                   "{\"op\":\"box\",\"id\":\"swatches\",\"parent\":\"rows\",\"kind\":\"column\",\"ownColors\":true,\"item\":{\"growColumns\":true}},"
                   "{\"op\":\"label\",\"id\":\"swatch\",\"parent\":\"swatches\",\"text\":\"b\",\"foreground\":\"#0c0d16\",\"background\":\"#af88bb\"},"
                   "{\"op\":\"label\",\"id\":\"clear\",\"parent\":\"swatches\",\"text\":\"c\",\"foreground\":\"#af88bb\"}]");
    const ArgandRgba ground = tidal.roles[ARGAND_PAGE_INK], text = tidal.roles[ARGAND_PAGE_TEXT];
    ArgandCellStyle cell = at(scene, area, 0, 0);
    CHECK(same(cell.foreground, text) && same(cell.background, ground));
    cell = at(scene, area, 0, 1);
    CHECK(same(cell.foreground, rgb(0x0c0d16)) && same(cell.background, rgb(0xaf88bb)));
    /* What it leaves clear is the page's, in the page's colors now. */
    cell = at(scene, area, 0, 2);
    CHECK(same(cell.foreground, rgb(0xaf88bb)) && same(cell.background, ground));
    /* One part painted again by itself. */
    command(scene, "{\"op\":\"label\",\"id\":\"swatch\",\"background\":\"#69a9a5\"}");
    CHECK(same(at(scene, area, 0, 1).background, rgb(0x69a9a5)) && same(at(scene, area, 0, 0).foreground, text));
    command(scene, "{\"op\":\"label\",\"id\":\"word\",\"foreground\":\"#af88bb\"}");
    CHECK(same(at(scene, area, 0, 0).foreground, tidal.roles[ARGAND_PAGE_B]) && same(at(scene, area, 0, 1).background, rgb(0x69a9a5)));
    /* Off and on again, as an update; and kept by a scene that is written down and read again. */
    command(scene, "{\"op\":\"box\",\"id\":\"swatches\",\"ownColors\":false}");
    CHECK(same(at(scene, area, 0, 1).background, tidal.roles[ARGAND_PAGE_C]));
    command(scene, "{\"op\":\"box\",\"id\":\"swatches\",\"ownColors\":true}");
    ArgandJsonWriter *writer = NULL;
    OK(argand_json_writer_create(NULL, 1 << 20, &writer));
    OK(argand_scene_snapshot(scene, writer));
    OK(argand_scene_restore(scene, argand_json_writer_view(writer)));
    argand_json_writer_destroy(writer);
    CHECK(same(at(scene, area, 0, 1).background, rgb(0x69a9a5)) && same(at(scene, area, 0, 0).background, ground));
    /* Gone, and something else where it was. */
    command(scene, "[{\"op\":\"remove\",\"id\":\"swatches\"},{\"op\":\"label\",\"id\":\"after\",\"parent\":\"rows\",\"text\":\"d\",\"foreground\":\"#af88bb\"}]");
    CHECK(same(at(scene, area, 0, 1).foreground, tidal.roles[ARGAND_PAGE_B]));
    ArgandTree *t = argand_scene_tree(scene);
    const ArgandFrame *frame = argand_tree_frame(t);
    ArgandCellView last;
    OK(argand_frame_cell(frame, (ArgandCellPoint){(int32_t)area.columns - 1, (int32_t)area.rows - 1}, &last));
    const ArgandNodeId root = {.tree = t, .slot = (uint32_t)last.owner, .generation = (uint32_t)(last.owner >> 32)};
    CHECK(argand_tree_set_own_colors(NULL, root, true) == ARGAND_RESULT_INVALID_ARGUMENT && argand_tree_set_own_colors(t, (ArgandNodeId){0}, true) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(argand_tree_set_own_colors(t, root, true));
    CHECK(same(at(scene, area, 0, 1).foreground, rgb(0xaf88bb)) && same(at(scene, area, 0, 1).background, rgb(0x0c0d16)));
    argand_scene_destroy(scene);

    /* The color picker: its page in the map's colors, the palette it offers in that palette's. */
    const ArgandCellSize sheet = {78, 24};
    const ArgandFrame *plain;
    ArgandScene *as_made = NULL;
    for (int k = 0; k < 2; ++k) {
        ArgandScene **const one = k ? &scene : &as_made;
        OK(argand_scene_create(NULL, NULL, one));
        OK(argand_scene_register_stock(*one));
        command(*one, "{\"op\":\"color-picker\",\"id\":\"pick\",\"color\":\"#af88bb\"}");
        OK(argand_scene_render(*one, sheet, k ? &frame : &plain));
    }
    OK(argand_tree_set_color_map(argand_scene_tree(scene), map));
    OK(argand_scene_render(scene, sheet, &frame));
    int kept = 0, paged = 0;
    for (int y = 0; y < (int)sheet.rows; ++y)
        for (int x = 0; x < (int)sheet.columns; ++x) {
            ArgandCellView a, b;
            OK(argand_frame_cell(plain, (ArgandCellPoint){x, y}, &a));
            OK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &b));
            if (!a.style.background.alpha) continue;
            if (same(a.style.background, b.style.background)) ++kept;
            else ++paged;
        }
    CHECK(kept > 400 && paged > 300);
    argand_scene_destroy(as_made);
    argand_scene_destroy(scene);
    argand_color_map_destroy(map);
}

int main(void)
{
    pairs();
    nothing_changes();
    for (size_t i = 0; i < argand_page_palette_count(); ++i) stories(i);
    past_white();
    shade();
    tree();
    own_colors();
    recolor();
    return EXIT_SUCCESS;
}
