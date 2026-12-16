/* The color picker in a scene document: the five elements, pieces that show one color, the color chosen as the element's
 * own field, the events with their payloads, rules that use them, and what is refused. */
#include <argand/color_picker.h>
#include <argand/scene.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene color picker line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static ArgandCellSize size = {60, 12};
static ArgandScene *scene;

static ArgandResult send(const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }
#define OK(json) CHECK(send(json) == ARGAND_RESULT_OK)

static const ArgandFrame *drawn(void)
{
    const ArgandFrame *frame;
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    return frame;
}

static uint32_t ground(int x, int y)
{
    ArgandCellView c;
    CHECK(argand_frame_cell(drawn(), (ArgandCellPoint){x, y}, &c) == ARGAND_RESULT_OK);
    return (uint32_t)c.style.background.red << 16 | (uint32_t)c.style.background.green << 8 | c.style.background.blue;
}

static bool shows(const char *needle)
{
    const ArgandFrame *frame = drawn();
    for (int y = 0; y < (int)size.rows; ++y) {
        char line[256] = "";
        for (int x = 0; x < (int)size.columns; ++x) {
            ArgandCellView c;
            CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &c) == ARGAND_RESULT_OK);
            line[x] = c.glyph.count == 1 ? c.glyph.data[0] : ' ';
        }
        if (strstr(line, needle)) return true;
    }
    return false;
}

/* A command of the test's own, which looks an element up and reads a value. */
static struct { ArgandNodeId node; bool there; double number; char text[ARGAND_COLOR_TEXT_BYTES]; } got;
static ArgandResult probe(ArgandSceneContext *context, const ArgandSceneArgs *args, void *user)
{
    (void)user;
    const ArgandSceneArg id = argand_scene_get(args, "element"), path = argand_scene_get(args, "path");
    char name[128] = "";
    const ArgandByteView text = argand_scene_text(argand_scene_present(id) ? id : path);
    memset(&got, 0, sizeof got);
    if (text.count >= sizeof name) return ARGAND_RESULT_INVALID_ARGUMENT;
    memcpy(name, text.data, text.count);
    if (argand_scene_present(id)) {
        got.there = argand_scene_context_lookup(context, name, &got.node) == ARGAND_RESULT_OK;
        return ARGAND_RESULT_OK;
    }
    const ArgandStore *store = argand_scene_context_store(context);
    const uint32_t slot = argand_store_find(store, name);
    if (slot == ARGAND_JSON_NONE) return ARGAND_RESULT_INVALID_ARGUMENT;
    got.there = true;
    if (argand_store_kind(store, slot) == ARGAND_DATA_NUMBER) got.number = argand_store_number(store, slot);
    else return argand_json_string(argand_store_json(store, slot), 0, got.text, sizeof got.text, NULL);
    return ARGAND_RESULT_OK;
}
static void ask(const char *what, const char *name)
{
    char json[200];
    snprintf(json, sizeof json, "{\"op\":\"probe\",\"%s\":\"%s\"}", what, name);
    CHECK(send(json) == ARGAND_RESULT_OK);
}

static bool has_ink(ArgandRgba color)
{
    const ArgandFrame *frame = drawn();
    for (int y = 0; y < (int)size.rows; ++y)
        for (int x = 0; x < (int)size.columns; ++x) {
            ArgandCellView c;
            CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &c) == ARGAND_RESULT_OK);
            if (c.glyph.count && !memcmp(&c.style.foreground, &color, sizeof color)) return true;
        }
    return false;
}

static ArgandColor color_of(const char *id)
{
    ArgandColor color = {0};
    ask("element", id);
    CHECK(got.there && argand_color_picker_view_get(argand_scene_tree(scene), got.node, &color) == ARGAND_RESULT_OK);
    return color;
}
static bool near(double a, double b) { return fabs(a - b) < 1e-9; }
static double value_of(const char *path) { ask("path", path); return got.number; }
static bool text_is(const char *path, const char *words) { ask("path", path); return !strcmp(got.text, words); }

static void fresh(void)
{
    argand_scene_destroy(scene);
    scene = NULL;
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    static const ArgandSceneField fields[] = {{.name = "element", .type = ARGAND_SCENE_STRING, .help = "An element."}, {.name = "path", .type = ARGAND_SCENE_STRING, .help = "A value."}};
    const ArgandSceneOp op = {.name = "probe", .help = "Reads.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = fields, .field_count = 2, .apply = probe};
    CHECK(argand_scene_register(scene, &op) == ARGAND_RESULT_OK);
}

static const char pieces[] =
    "[{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\",\"items\":[{\"growColumns\":true,\"growRows\":true},{\"growColumns\":true,\"rows\":{\"min\":1,\"max\":1,\"bounded\":true}},"
    "{\"growColumns\":true,\"rows\":{\"min\":1,\"max\":1,\"bounded\":true}},{\"growColumns\":true,\"rows\":{\"min\":2,\"max\":2,\"bounded\":true}}]},"
    "{\"op\":\"color-field\",\"id\":\"field\",\"parent\":\"root\",\"color\":{\"space\":\"oklch\",\"channels\":[0.6,0.1,250]}},"
    "{\"op\":\"color-track\",\"id\":\"hue\",\"parent\":\"root\",\"with\":\"field\",\"channel\":\"hue\"},"
    "{\"op\":\"color-track\",\"id\":\"alpha\",\"parent\":\"root\",\"with\":\"field\",\"channel\":\"alpha\"},"
    "{\"op\":\"panel\",\"id\":\"shown\",\"parent\":\"root\",\"fill\":\"#000000\"},"
    "{\"op\":\"define\",\"path\":\"/on\",\"value\":1},{\"op\":\"define\",\"path\":\"/count\",\"value\":0},{\"op\":\"define\",\"path\":\"/color\",\"value\":0},{\"op\":\"define\",\"path\":\"/words\",\"value\":\"\"},"
    "{\"op\":\"trigger\",\"id\":1,\"source\":\"/on\",\"threshold\":0,\"event\":\"/element/field/color-changed\",\"target\":\"/color\",\"valueFrom\":\"intentValue\","
    "\"commands\":[{\"op\":\"panel\",\"id\":\"shown\",\"fill\":{\"expression\":{\"path\":\"/color\"}}}]},"
    "{\"op\":\"trigger\",\"id\":2,\"source\":\"/on\",\"threshold\":0,\"event\":\"/element/field/color-changed\",\"target\":\"/count\",\"action\":\"increment\",\"value\":1},"
    "{\"op\":\"trigger\",\"id\":3,\"source\":\"/on\",\"threshold\":0,\"event\":\"/element/field/color-changed\",\"target\":\"/words\",\"expression\":{\"intentPath\":\"/words\"},\"commands\":["
    "{\"op\":\"label\",\"id\":\"said\",\"parent\":\"shown\",\"text\":{\"expression\":{\"path\":\"/words\"}},\"foreground\":\"#ffffff\"}]}]";

static void together(void)
{
    fresh();
    OK(pieces);
    (void)drawn();
    CHECK(near(color_of("hue").channel[2], 250) && near(color_of("alpha").channel[0], 0.6));
    /* A step on the hue's track: the field has it, and the event is the field's. */
    OK("{\"op\":\"focus\",\"id\":\"hue\"}");
    (void)drawn();
    OK("{\"op\":\"key\",\"key\":\"right\"}");
    CHECK(near(color_of("field").channel[2], 255) && near(color_of("alpha").channel[2], 255) && value_of("/count") == 1);
    const uint32_t hue = ground(0, 10);
    CHECK(hue == (uint32_t)value_of("/color") && hue != 0 && shows("oklch 0.6 0.1 255"));
    /* A press on the field, at the left edge, where there is no chroma: the hue stays, on every piece. */
    OK("[{\"op\":\"pointer\",\"kind\":\"down\",\"x\":0,\"y\":4},{\"op\":\"pointer\",\"kind\":\"up\",\"x\":0,\"y\":4}]");
    CHECK(near(color_of("field").channel[1], 0) && near(color_of("hue").channel[1], 0) && near(color_of("hue").channel[2], 255) && value_of("/count") == 2);
    /* A grey shows the same at every hue, and the pieces follow the hue all the same. */
    OK("{\"op\":\"focus\",\"id\":\"hue\"}");
    (void)drawn();
    OK("{\"op\":\"key\",\"key\":\"right\"}");
    CHECK(near(color_of("field").channel[2], 260) && near(color_of("alpha").channel[2], 260));
    OK("{\"op\":\"focus\",\"id\":\"alpha\"}");
    (void)drawn();
    OK("{\"op\":\"key\",\"key\":\"left\"}");
    CHECK(color_of("field").alpha < 1 && near(color_of("field").alpha, color_of("hue").alpha));
    /* A program's color goes to every piece and is no event. */
    const double before = value_of("/count");
    OK("{\"op\":\"color-field\",\"id\":\"field\",\"color\":{\"space\":\"oklch\",\"channels\":[0.7,0.05,30],\"alpha\":1}}");
    CHECK(near(color_of("hue").channel[2], 30) && near(color_of("alpha").channel[0], 0.7) && value_of("/count") == before);

    /* The color chosen is the element's: an option set after it, a snapshot and a scene made of that keep it. */
    OK("{\"op\":\"focus\",\"id\":\"hue\"}");
    (void)drawn();
    OK("{\"op\":\"key\",\"key\":\"right\"}");
    OK("{\"op\":\"color-field\",\"id\":\"field\",\"page\":\"ember\"}");
    CHECK(near(color_of("field").channel[2], 35));
    ArgandJsonWriter *writer;
    CHECK(argand_json_writer_create(NULL, 0, &writer) == ARGAND_RESULT_OK && argand_scene_snapshot(scene, writer) == ARGAND_RESULT_OK);
    OK("{\"op\":\"key\",\"key\":\"right\"}");
    CHECK(near(color_of("field").channel[2], 40));
    CHECK(argand_scene_restore(scene, argand_json_writer_view(writer)) == ARGAND_RESULT_OK);
    (void)drawn();
    CHECK(near(color_of("field").channel[2], 35) && near(color_of("hue").channel[2], 35));
    argand_json_writer_destroy(writer);
    /* The program's first color, written again, is taken again. */
    OK("{\"op\":\"color-field\",\"id\":\"field\",\"color\":{\"space\":\"oklch\",\"channels\":[0.7,0.05,30],\"alpha\":1}}");
    CHECK(near(color_of("hue").channel[2], 30));
}

/* A color that comes from a value: a person's choice stays until the value changes, and a value that comes back as the
 * digits of that choice moves nothing. */
static void bound(void)
{
    fresh();
    OK("[{\"op\":\"define\",\"path\":\"/on\",\"value\":1},{\"op\":\"define\",\"path\":\"/ink\",\"value\":\"#60aaf3\"},"
       "{\"op\":\"color-picker\",\"id\":\"ink\",\"form\":\"strip\",\"color\":{\"expression\":{\"path\":\"/ink\"}}},"
       "{\"op\":\"trigger\",\"id\":1,\"source\":\"/on\",\"threshold\":0,\"event\":\"/element/ink/color-changed\",\"target\":\"/ink\",\"expression\":{\"intentPath\":\"/text\"}},{\"op\":\"focus\",\"id\":\"ink\"}]");
    (void)drawn();
    CHECK(color_of("ink").space == ARGAND_COLOR_OKLCH && shows("#60aaf3"));
    double hue = color_of("ink").channel[2];
    for (int i = 0; i < 5; ++i) {
        OK("{\"op\":\"key\",\"key\":\"right\",\"modifiers\":[\"alt\"]}");
        (void)drawn();
        CHECK(color_of("ink").channel[2] > hue + 0.4);
        hue = color_of("ink").channel[2];
    }
    OK("{\"op\":\"set\",\"path\":\"/ink\",\"value\":\"#ff8800\"}");
    CHECK(shows("#ff8800") && color_of("ink").space == ARGAND_COLOR_OKLCH);
}

static void whole(void)
{
    size = (ArgandCellSize){96, 33};
    fresh();
    OK("[{\"op\":\"define\",\"path\":\"/on\",\"value\":1},{\"op\":\"define\",\"path\":\"/value\",\"value\":0},{\"op\":\"define\",\"path\":\"/name\",\"value\":\"\"},{\"op\":\"define\",\"path\":\"/kept\",\"value\":0},"
       "{\"op\":\"define\",\"path\":\"/left\",\"value\":0},{\"op\":\"define\",\"path\":\"/copied\",\"value\":\"\"},"
       "{\"op\":\"color-picker\",\"id\":\"pick\",\"color\":\"#60aaf3\",\"dialog\":true,\"title\":\"the sea\",\"page\":\"tidal\",\"give\":true,\"given\":\"mine\",\"giveSets\":[\"own\",\"pages\",\"shipped\"],"
       "\"palettes\":[{\"name\":\"mine\",\"colors\":[\"#112233\",\"#445566\"],\"ground\":\"#000000\",\"ink\":\"#ffffff\"}],\"words\":{\"title\":\"FARBE\",\"keep\":\"enter: behalten\",\"complement\":\"gegen\\u00fcber\\ngegen\"}},"
       "{\"op\":\"focus\",\"id\":\"pick\"},"
       "{\"op\":\"trigger\",\"id\":1,\"source\":\"/on\",\"threshold\":0,\"event\":\"/element/pick/palette-given\",\"target\":\"/name\",\"expression\":{\"intentPath\":\"/text\"}},"
       "{\"op\":\"trigger\",\"id\":2,\"source\":\"/on\",\"threshold\":0,\"event\":\"/element/pick/color-kept\",\"target\":\"/kept\",\"valueFrom\":\"intentValue\"},"
       "{\"op\":\"trigger\",\"id\":3,\"source\":\"/on\",\"threshold\":0,\"event\":\"/element/pick/color-left\",\"target\":\"/left\",\"action\":\"increment\",\"value\":1},"
       "{\"op\":\"trigger\",\"id\":4,\"source\":\"/on\",\"threshold\":0,\"event\":\"/element/pick/color-copied\",\"target\":\"/copied\",\"expression\":{\"intentPath\":\"/text\"}}]");
    CHECK(shows("F A R B E") && shows("the sea") && shows("enter: behalten") && shows("esc: put back") && shows("split complement"));
    OK("{\"op\":\"key\",\"key\":\"c\",\"modifiers\":[\"control\"]}");
    char now[ARGAND_COLOR_TEXT_BYTES];
    CHECK(argand_color_format(color_of("pick"), now, sizeof now, NULL) == ARGAND_RESULT_OK && text_is("/copied", now));
    /* A palette given is told by the name it is asked for by: the page palette, the shipped one, one's own. */
    OK("{\"op\":\"key\",\"key\":\"p\",\"text\":\"p\"}");
    (void)drawn();      /* What lies left of a color is known once it is drawn. */
    OK("[{\"op\":\"key\",\"key\":\"left\"},{\"op\":\"key\",\"key\":\"down\"},{\"op\":\"key\",\"key\":\"down\"},{\"op\":\"key\",\"key\":\"u\",\"text\":\"u\"}]");
    CHECK(text_is("/name", "tidal"));
    OK("[{\"op\":\"key\",\"key\":\"end\"},{\"op\":\"key\",\"key\":\"u\",\"text\":\"u\"}]");
    ArgandNamedPalette last;
    char id[64] = "";
    CHECK(argand_shipped_palette_get(argand_shipped_palette_count() - 1, &last) == ARGAND_RESULT_OK && last.id.count < sizeof id);
    memcpy(id, last.id.data, last.id.count);
    CHECK(text_is("/name", id));
    OK("{\"op\":\"color-picker\",\"id\":\"pick\",\"given\":\"tidal\"}");
    OK("[{\"op\":\"key\",\"key\":\"home\"},{\"op\":\"key\",\"key\":\"u\",\"text\":\"u\"}]");
    CHECK(text_is("/name", "mine"));
    /* Enter keeps, and Escape puts the first color back and leaves. */
    OK("{\"op\":\"key\",\"key\":\"o\",\"text\":\"o\"}");
    OK("[{\"op\":\"key\",\"key\":\"up\"},{\"op\":\"key\",\"key\":\"enter\"}]");
    CHECK(value_of("/kept") != 0 && value_of("/kept") != 0x60aaf3 && value_of("/left") == 0);
    OK("{\"op\":\"key\",\"key\":\"escape\"}");
    CHECK(value_of("/left") == 1 && shows("#60aaf3"));
    size = (ArgandCellSize){60, 12};
}

static void swatches(void)
{
    fresh();
    OK("{\"op\":\"color-swatches\",\"id\":\"s\",\"palette\":\"tidal\"}");
    (void)drawn();
    ArgandPagePalette tidal;
    size_t index;
    CHECK(argand_page_palette_find("tidal", &index) == ARGAND_RESULT_OK && argand_page_palette_get(index, &tidal) == ARGAND_RESULT_OK);
    OK("[{\"op\":\"pointer\",\"kind\":\"down\",\"x\":59,\"y\":11},{\"op\":\"pointer\",\"kind\":\"up\",\"x\":59,\"y\":11}]");
    ArgandRgba taken;
    CHECK(argand_color_to_rgba(color_of("s"), ARGAND_GAMUT_CLIP, &taken) == ARGAND_RESULT_OK && !memcmp(&taken, &tidal.roles[ARGAND_PAGE_ROLES - 1], sizeof taken));
    OK("{\"op\":\"color-swatches\",\"id\":\"s\",\"palettes\":[{\"name\":\"two\",\"colors\":[\"#102030\",\"#405060\"]}],\"palette\":\"two\"}");
    CHECK(ground(0, 0) == 0x102030 && ground(59, 0) == 0x405060);
}

/* Rules of a component: the event's number as a color and its text as words. */
static void rules(void)
{
    fresh();
    static const char pack[] =
        "{\"format\":\"argand.pack.v1\",\"name\":\"picks\",\"version\":\"1.0.0\",\"title\":\"Picks\",\"description\":\"A test.\",\"components\":[{\"name\":\"one\",\"title\":\"One\",\"description\":\"A track and what it says.\",\"size\":[30,3],"
        "\"commands\":[{\"op\":\"box\",\"id\":\"$id\",\"kind\":\"column\",\"items\":[{\"growColumns\":true,\"rows\":{\"min\":1,\"max\":1,\"bounded\":true}},{\"growColumns\":true},{\"growColumns\":true,\"growRows\":true}]},"
        "{\"op\":\"color-track\",\"id\":\"$id-hue\",\"parent\":\"$id\",\"channel\":\"hue\",\"color\":\"#60aaf3\"},{\"op\":\"label\",\"id\":\"$id-said\",\"parent\":\"$id\",\"text\":\"-\",\"foreground\":\"#ffffff\"},"
        "{\"op\":\"panel\",\"id\":\"$id-fill\",\"parent\":\"$id\",\"fill\":\"#000000\"}],"
        "\"rules\":[{\"when\":\"color-changed\",\"source\":\"$id-hue\",\"do\":\"set\",\"target\":\"$id-said\",\"field\":\"text\",\"from\":\"event-text\"},"
        "{\"when\":\"color-changed\",\"source\":\"$id-hue\",\"do\":\"set\",\"target\":\"$id-fill\",\"field\":\"fill\",\"from\":\"event-value\"}]}]}";
    CHECK(argand_scene_register_pack(scene, (ArgandByteView){pack, strlen(pack)}) == ARGAND_RESULT_OK);
    OK("[{\"op\":\"place\",\"pack\":\"picks\",\"component\":\"one\",\"id\":\"p\"},{\"op\":\"focus\",\"id\":\"p-hue\"}]");
    (void)drawn();
    OK("{\"op\":\"key\",\"key\":\"right\"}");
    char digits[16];
    snprintf(digits, sizeof digits, "#%06x", (unsigned)ground(0, 5));
    CHECK(strcmp(digits, "#000000") && shows(digits));
}

/* The picker's own colors: a palette by name, page palette or shipped, and single roles over it. */
static void own_colors(void)
{
    fresh();
    OK("{\"op\":\"color-picker\",\"id\":\"p\",\"form\":\"strip\",\"color\":\"#60aaf3\",\"page\":\"ember\"}");
    ArgandPagePalette ember;
    size_t index;
    CHECK(argand_page_palette_find("ember", &index) == ARGAND_RESULT_OK && argand_page_palette_get(index, &ember) == ARGAND_RESULT_OK);
    CHECK(has_ink(ember.roles[ARGAND_PAGE_TEXT]));
    OK("{\"op\":\"color-picker\",\"id\":\"p\",\"colors\":{\"text\":\"#123456\"}}");
    CHECK(!has_ink(ember.roles[ARGAND_PAGE_TEXT]) && has_ink(((ArgandRgba){0x12, 0x34, 0x56, 255})));
    ArgandNamedPalette last;
    CHECK(argand_shipped_palette_get(argand_shipped_palette_count() - 1, &last) == ARGAND_RESULT_OK);
    char json[200];
    snprintf(json, sizeof json, "{\"op\":\"color-picker\",\"id\":\"p\",\"page\":\"%.*s\",\"colors\":{}}", (int)last.id.count, last.id.data);
    OK(json);
    CHECK(!has_ink(ember.roles[ARGAND_PAGE_TEXT]));
}

/* How its field and bars are drawn: cells of one color, or the sharpest shapes there are. */
static void drawn_with(void)
{
    static const char *const styles[] = {"cell", "braille", "shapes"};
    size_t different = 0;
    char before[4096] = "";
    for (size_t i = 0; i < 3; ++i) {
        char json[160], now[4096];
        size_t n = 0;
        snprintf(json, sizeof json, "{\"op\":\"color-picker\",\"id\":\"p\",\"color\":\"#60aaf3\",\"glyphs\":\"%s\"}", styles[i]);
        fresh();
        OK(json);
        const ArgandFrame *frame = drawn();
        for (int y = 0; y < (int)size.rows; ++y)
            for (int x = 0; x < (int)size.columns; ++x) {
                ArgandCellView c;
                CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &c) == ARGAND_RESULT_OK);
                if (c.glyph.count && n + c.glyph.count < sizeof now) { memcpy(now + n, c.glyph.data, c.glyph.count); n += c.glyph.count; }
            }
        now[n] = 0;
        if (strcmp(before, now)) ++different;
        memcpy(before, now, n + 1);
    }
    CHECK(different == 3);
}

/* A color no screen shows: clipped, or with less chroma, in the picture and in the event alike. */
static void gamut(void)
{
    ArgandRgba shown;
    const ArgandColor vivid = {.space = ARGAND_COLOR_OKLCH, .channel = {0.5, 0.3, 185}, .alpha = 1};
    CHECK(argand_color_to_rgba(vivid, ARGAND_GAMUT_REDUCE_CHROMA, &shown) == ARGAND_RESULT_OK);
    fresh();
    OK("{\"op\":\"color-picker\",\"id\":\"p\",\"form\":\"strip\",\"gamut\":\"reduce-chroma\",\"color\":{\"space\":\"oklch\",\"channels\":[0.5,0.3,185]}}");
    const ArgandFrame *frame = drawn();
    bool there = false;
    for (int y = 0; y < (int)size.rows && !there; ++y)
        for (int x = 0; x < (int)size.columns && !there; ++x) {
            ArgandCellView c;
            CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &c) == ARGAND_RESULT_OK);
            there = !memcmp(&c.style.background, &shown, sizeof shown);
        }
    CHECK(there);
}

static void refusals(void)
{
    fresh();
    OK("[{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\"},{\"op\":\"color-field\",\"id\":\"f\",\"parent\":\"root\"},{\"op\":\"color-track\",\"id\":\"t\",\"parent\":\"root\",\"with\":\"f\",\"channel\":\"hue\"}]");
    static const char *const refused[][2] = {
        {"{\"op\":\"color-track\",\"id\":\"x\",\"parent\":\"root\"}", "channel"},
        {"{\"op\":\"color-track\",\"id\":\"x\",\"parent\":\"root\",\"channel\":\"red\"}", "no such channel"},
        {"{\"op\":\"color-track\",\"id\":\"x\",\"parent\":\"root\",\"channel\":\"depth\"}", "channel"},
        {"{\"op\":\"color-track\",\"id\":\"x\",\"parent\":\"root\",\"channel\":\"hue\",\"with\":\"root\"}", "A color picker, or a piece of one"},
        {"{\"op\":\"color-track\",\"id\":\"x\",\"parent\":\"root\",\"channel\":\"hue\",\"with\":\"t\"}", "that keeps its own color"},
        {"{\"op\":\"color-track\",\"id\":\"x\",\"parent\":\"root\",\"channel\":\"hue\",\"with\":\"nobody\"}", "with"},
        {"{\"op\":\"color-track\",\"id\":\"t\",\"color\":\"#ffffff\"}", "kept by the element named in with"},
        {"{\"op\":\"color-field\",\"id\":\"f\",\"with\":\"f\"}", "with"},
        {"{\"op\":\"color-field\",\"id\":\"f\",\"color\":\"blue\"}", "color"},
        {"{\"op\":\"color-field\",\"id\":\"f\",\"page\":\"nowhere\"}", "No palette has that name"},
        {"{\"op\":\"color-field\",\"id\":\"f\",\"colors\":{\"good\":\"#ffffff\"}}", "good"},
        {"{\"op\":\"color-picker\",\"id\":\"x\",\"parent\":\"root\",\"form\":\"cube\"}", "form"},
        {"{\"op\":\"color-picker\",\"id\":\"x\",\"parent\":\"root\",\"parts\":[\"field\",\"nothing\"]}", "parts"},
        {"{\"op\":\"color-picker\",\"id\":\"x\",\"parent\":\"root\",\"space\":\"hsl\",\"spaces\":[\"srgb\"]}", "Not one of the spaces offered"},
        {"{\"op\":\"color-picker\",\"id\":\"x\",\"parent\":\"root\",\"given\":\"nowhere\"}", "None of the palettes offered"},
        {"{\"op\":\"color-swatches\",\"id\":\"x\",\"parent\":\"root\",\"palette\":\"velvet\",\"paletteSets\":[\"shipped\"]}", "None of the palettes offered"},
        {"{\"op\":\"color-swatches\",\"id\":\"x\",\"parent\":\"root\",\"palettes\":[{\"name\":\"a\",\"colors\":[]}]}", "colors"},
        {"{\"op\":\"color-swatches\",\"id\":\"x\",\"parent\":\"root\",\"palettes\":[{\"name\":\"a\",\"colors\":[\"#ffffff\"]},{\"name\":\"a\",\"colors\":[\"#ffffff\"]}]}", "Two palettes have one name"},
        {"{\"op\":\"color-picker\",\"id\":\"x\",\"parent\":\"root\",\"words\":{\"hello\":\"x\"}}", "hello"}};
    for (size_t i = 0; i < sizeof refused / sizeof *refused; ++i) {
        CHECK(send(refused[i][0]) != ARGAND_RESULT_OK);
        if (!strstr(argand_scene_error(scene), refused[i][1])) fprintf(stderr, "%s\n", refused[i][0]);
        CHECK(strstr(argand_scene_error(scene), refused[i][1]));
    }
    /* What was refused changed nothing. */
    (void)drawn();
    ask("element", "x");
    CHECK(!got.there && near(color_of("t").channel[2], color_of("f").channel[2]));
    /* Pieces go on after the one that kept the color is gone. */
    OK("{\"op\":\"remove\",\"id\":\"t\"}");
    OK("{\"op\":\"remove\",\"id\":\"f\"}");
}

/* Nothing done, nothing painted. */
static void still(void)
{
    fresh();
    OK(pieces);
    const ArgandFrame *first = drawn();
    for (int i = 1; i < 6; ++i) {
        CHECK(argand_scene_advance(scene, (ArgandTimeUs)i * 100000, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
        CHECK(drawn() == first);
    }
}

int main(void)
{
    together();
    bound();
    whole();
    swatches();
    rules();
    own_colors();
    drawn_with();
    gamut();
    refusals();
    still();
    argand_scene_destroy(scene);
    printf("scene color picker: five elements, one color for the pieces, events, rules and refusals\n");
    return 0;
}
