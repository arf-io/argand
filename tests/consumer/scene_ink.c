/* A part of a scene that names no color has one of its scene's palette, so that it is seen (docs/SCENE.md). */
#include <argand/component.h>
#include <argand/page_palette.h>
#include <argand/scene.h>
#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *about = "";
#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene ink line %d %s: %s\n", __LINE__, about, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandCellSize sizes[] = {{80, 24}, {120, 36}, {200, 56}};

static ArgandScene *made(const char *json)
{
    ArgandScene *scene;
    CHECK(!argand_scene_create(NULL, NULL, &scene) && !argand_scene_register_stock(scene));
    if (argand_scene_command(scene, (ArgandByteView){json, strlen(json)})) fprintf(stderr, "%s\n", argand_scene_error(scene));
    CHECK(!argand_scene_error(scene)[0]);
    return scene;
}

static void also(ArgandScene *scene, const char *json)
{
    if (argand_scene_command(scene, (ArgandByteView){json, strlen(json)})) fprintf(stderr, "%s\n", argand_scene_error(scene));
    CHECK(!argand_scene_error(scene)[0]);
}

static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }

/* How many cells of an area somebody sees something in, on a black terminal, and the color of the first. */
static int seen_in(const ArgandFrame *frame, ArgandCellRect area, ArgandRgba *ink)
{
    int seen = 0;
    for (uint32_t y = 0; y < area.size.rows; y++)
        for (uint32_t x = 0; x < area.size.columns; x++) {
            ArgandCellView cell;
            CHECK(!argand_frame_cell(frame, (ArgandCellPoint){area.origin.x + (int32_t)x, area.origin.y + (int32_t)y}, &cell));
            const bool glyph = cell.glyph.count && memcmp(cell.glyph.data, " ", 1) && cell.style.foreground.alpha && !same(cell.style.foreground, cell.style.background);
            const bool ground = cell.style.background.alpha && (cell.style.background.red || cell.style.background.green || cell.style.background.blue);
            if ((glyph || ground) && ink && !ink->alpha) *ink = glyph ? cell.style.foreground : cell.style.background;     /* a plot fills whole cells */
            seen += glyph || ground;
        }
    return seen;
}

static int seen(ArgandScene *scene, ArgandRgba *ink)
{
    const ArgandFrame *frame;
    if (ink) *ink = (ArgandRgba){0};
    CHECK(!argand_scene_advance(scene, 5000000, ARGAND_MOTION_FULL) && !argand_scene_render(scene, (ArgandCellSize){40, 10}, &frame));
    return seen_in(frame, (ArgandCellRect){{0, 0}, {40, 10}}, ink);
}

static ArgandRgba role_of(const char *palette, ArgandPageRole role)
{
    size_t index;
    ArgandPagePalette page;
    CHECK(!argand_page_palette_find(palette, &index) && !argand_page_palette_get(index, &page));
    return page.roles[role];
}

static char *told(ArgandScene *scene, ArgandResult (*tell)(ArgandScene *, ArgandJsonWriter *))
{
    ArgandJsonWriter *w;
    CHECK(!argand_json_writer_create(NULL, 0, &w) && !tell(scene, w));
    const ArgandByteView view = argand_json_writer_view(w);
    char *out = malloc(view.count + 1);
    CHECK(out);
    memcpy(out, view.data, view.count);
    out[view.count] = 0;
    argand_json_writer_destroy(w);
    return out;
}

static ArgandResult tell_help(ArgandScene *scene, ArgandJsonWriter *w) { return argand_scene_help(scene, w); }

/* Each part with what it shows and nothing else, the role it is drawn in, and the same part told to be transparent. */
static const struct { const char *part, *fields, *open; ArgandPageRole role; } parts[] = {
    {"label", "\"text\": \"words\"", "\"foreground\": \"#00000000\"", ARGAND_PAGE_TEXT},
    {"rule", "\"vertical\": false", "\"foreground\": \"#00000000\"", ARGAND_PAGE_FAINT},
    {"panel", "\"framed\": true", "\"border\": {\"foreground\": \"#00000000\"}", ARGAND_PAGE_LINE},
    {"cursor", "\"phaseUs\": 0", "\"foreground\": \"#00000000\"", ARGAND_PAGE_BRIGHT},
    {"wait", "\"phaseUs\": 0", "\"foreground\": \"#00000000\"", ARGAND_PAGE_DIM},
    {"progress", "\"value\": 42, \"maximum\": 100", "\"filled\": {\"foreground\": \"#00000000\"}", ARGAND_PAGE_C},
    {"scrollbar", "\"content\": 100, \"viewport\": 10", "\"thumb\": {\"foreground\": \"#00000000\"}", ARGAND_PAGE_DIM},
    {"plot", "\"kind\": \"bars\", \"autoY\": true, \"data\": [{\"y\": 1}]", "\"foreground\": \"#00000000\"", ARGAND_PAGE_B},
    {"digits", "\"text\": \"42\"", "\"foreground\": \"#00000000\"", ARGAND_PAGE_BRIGHT},
    {"text-effect", "\"text\": \"words\"", "\"foreground\": \"#00000000\"", ARGAND_PAGE_TEXT}};

static void every_part(void)
{
    for (size_t i = 0; i < sizeof parts / sizeof *parts; i++) {
        char json[1024];
        ArgandRgba ink;
        about = parts[i].part;
        for (int way = 0; way < 4; way++) {
            const char *const palette = way == 1 || way == 2 ? "desert" : "velvet";
            snprintf(json, sizeof json, "[%s{\"op\": \"%s\", \"id\": \"x\", %s%s%s}%s]", way == 1 ? "{\"op\": \"look\", \"made\": \"desert\", \"colors\": \"desert\"}, " : "",
                     parts[i].part, parts[i].fields, way == 3 ? ", " : "", way == 3 ? parts[i].open : "", way == 2 ? ", {\"op\": \"look\", \"made\": \"desert\", \"colors\": \"desert\"}" : "");
            ArgandScene *scene = made(json);
            const int count = seen(scene, &ink);
            if (way == 3) CHECK(!count);        /* said to be transparent, it is */
            else CHECK(count > 0 && same(ink, role_of(palette, parts[i].role)));
            argand_scene_destroy(scene);
        }
        /* A look that comes later, and one that ends: the part goes with it. */
        snprintf(json, sizeof json, "{\"op\": \"%s\", \"id\": \"x\", %s}", parts[i].part, parts[i].fields);
        ArgandScene *scene = made(json);
        CHECK(seen(scene, &ink) && same(ink, role_of("velvet", parts[i].role)));
        also(scene, "{\"op\": \"look\", \"made\": \"moss\", \"colors\": \"moss\"}");
        CHECK(seen(scene, &ink) && same(ink, role_of("moss", parts[i].role)));
        also(scene, "{\"op\": \"look\"}");
        CHECK(seen(scene, &ink) && same(ink, role_of("velvet", parts[i].role)));
        argand_scene_destroy(scene);
    }
    about = "";
}

/* The first screen somebody writes. All four parts are seen at each size. */
static void a_first_screen(void)
{
    static const char json[] =
        "[{\"op\":\"box\",\"id\":\"page\",\"kind\":\"column\",\"gap\":1},"
        " {\"op\":\"label\",\"id\":\"title\",\"parent\":\"page\",\"text\":\"Pump house 3\"},"
        " {\"op\":\"box\",\"id\":\"top\",\"parent\":\"page\",\"kind\":\"row\",\"gap\":2,\"items\":[{\"columns\":{\"min\":20,\"max\":20,\"bounded\":true}},{\"columns\":{\"min\":20,\"max\":20,\"bounded\":true}}]},"
        " {\"op\":\"progress\",\"id\":\"cpu\",\"parent\":\"top\",\"value\":42,\"maximum\":100},"
        " {\"op\":\"plot\",\"id\":\"flow\",\"parent\":\"top\",\"kind\":\"line\",\"autoY\":true,\"data\":[{\"y\":1},{\"y\":3},{\"y\":2},{\"y\":5},{\"y\":4}]},"
        " {\"op\":\"table\",\"id\":\"pumps\",\"parent\":\"page\",\"columns\":[{\"title\":\"Pump\"},{\"title\":\"State\"}],\"rows\":[{\"cells\":[\"A\",\"on\"]},{\"cells\":[\"B\",\"off\"]}]}]";
    for (size_t i = 0; i < sizeof sizes / sizeof *sizes; i++) {
        ArgandScene *scene = made(json);
        const ArgandFrame *frame;
        CHECK(!argand_scene_render(scene, sizes[i], &frame));
        CHECK(seen_in(frame, (ArgandCellRect){{0, 0}, {12, 1}}, NULL) == 10);       /* the letters, not the spaces */
        CHECK(seen_in(frame, (ArgandCellRect){{0, 2}, {20, 1}}, NULL) == 20);       /* what is left of the bar as well */
        CHECK(seen_in(frame, (ArgandCellRect){{22, 2}, {20, 1}}, NULL) > 0);
        argand_scene_destroy(scene);
    }
}

/* What a document says about colors is all that counts. */
static void what_is_named_stays(void)
{
    ArgandScene *scene = made("{\"op\": \"progress\", \"id\": \"x\", \"value\": 1, \"maximum\": 2, \"filled\": {\"foreground\": \"#ff0000\"}}");
    CHECK(seen(scene, NULL) == 200);        /* the bar's own half; the rest is as open as it was */
    char *info = told(scene, argand_scene_info);
    CHECK(!strstr(info, "remaining"));
    free(info);
    argand_scene_destroy(scene);
    scene = made("{\"op\": \"label\", \"id\": \"x\", \"text\": \"words\", \"background\": \"#102030\"}");
    ArgandRgba ink;
    CHECK(seen(scene, &ink) && same(ink, role_of("velvet", ARGAND_PAGE_TEXT)));
    also(scene, "{\"op\": \"label\", \"id\": \"x\", \"foreground\": \"#ff0000\"}");
    CHECK(seen(scene, &ink) && ink.red == 255 && !ink.green);
    also(scene, "{\"op\": \"style-rule\", \"id\": 1, \"selector\": {\"op\": \"label\", \"id\": \"x\"}, \"style\": {\"foreground\": \"#00ff00\"}}");
    CHECK(seen(scene, &ink) && ink.green == 255 && !ink.red);
    argand_scene_destroy(scene);
    /* A material draws the part: it gets no ink from here, and nobody is told that it has one. */
    scene = made("[{\"op\": \"material\", \"id\": \"m\"}, {\"op\": \"label\", \"id\": \"x\", \"text\": \"words\", \"material\": \"m\"}]");
    info = told(scene, argand_scene_info);
    CHECK(!strstr(info, "#b7b8d2"));
    free(info);
    argand_scene_destroy(scene);
}

/* The document holds what was written, everything that reads the scene sees the ink, and a snapshot comes back alike. */
static void what_is_told(void)
{
    ArgandScene *scene = made("{\"op\": \"label\", \"id\": \"x\", \"text\": \"words\"}"), *other = made("[]");
    char *info = told(scene, argand_scene_info), *snapshot = told(scene, argand_scene_snapshot), *help = told(scene, tell_help);
    CHECK(strstr(info, "\"args\":{\"id\":\"x\",\"text\":\"words\"}") && strstr(info, "\"foreground\":\"#b7b8d2\""));
    CHECK(strstr(snapshot, "\"args\":{\"id\":\"x\",\"text\":\"words\"}"));
    CHECK(strstr(help, "\"ink\":\"$text\"") && strstr(help, "\"ink\":{\"foreground\": \"$c\", \"background\": \"$raised\"}") && !strstr(help, "\"default\":\"$"));
    CHECK(!argand_scene_restore(other, (ArgandByteView){snapshot, strlen(snapshot)}));
    char *again = told(other, argand_scene_snapshot);
    CHECK(!strcmp(snapshot, again));
    ArgandRgba ink;
    CHECK(seen(other, &ink) && same(ink, role_of("velvet", ARGAND_PAGE_TEXT)));
    free(info);
    free(snapshot);
    free(help);
    free(again);
    argand_scene_destroy(scene);
    argand_scene_destroy(other);
}

/* In C zero is still transparent: there the palette is the caller's. */
static void not_in_c(void)
{
    ArgandTree *tree;
    ArgandNodeId node;
    CHECK(!argand_tree_create(NULL, &tree));
    CHECK(!argand_label_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &(ArgandLabelOptions){.text = {"words", 5}, .style = {.width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, .tab_stop = 4}}, &node));
    CHECK(!argand_tree_publish(tree, (ArgandCellSize){40, 10}));
    CHECK(!seen_in(argand_tree_frame(tree), (ArgandCellRect){{0, 0}, {40, 10}}, NULL));
    argand_tree_destroy(tree);
}

int main(void)
{
    every_part();
    a_first_screen();
    what_is_named_stays();
    what_is_told();
    not_in_c();
    return 0;
}
