/* Component packs (docs/PACKS.md): a pack registers, help lists it, place
 * makes a component with its tokens replaced in the colours of the palette
 * named and its parameters, a failed place changes nothing, expand writes
 * what place runs, rules make each placement answer its own input, a target
 * component merges into an element that is there, packs survive reset and
 * restore and stay out of snapshots, and every malformed pack and request
 * is refused with a located reason. */
#include <argand/json.h>
#include <argand/page_palette.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static ArgandByteView text(const char *s) { return (ArgandByteView){s, strlen(s)}; }

static const char pack[] =
    "{\"format\": \"argand.pack.v1\", \"name\": \"test-pack\", \"title\": \"Test pack\", \"version\": \"1.0.0\","
    " \"description\": \"Components for the pack test.\", \"components\": ["
    /* A labelled bar: tokens, parameters, a resource part. */
    "  {\"name\": \"meter\", \"title\": \"Meter\", \"description\": \"A labelled bar.\", \"size\": [20, 2],"
    "   \"params\": {\"label\": {\"default\": \"LOAD\", \"help\": \"The word.\"}, \"value\": {\"default\": 40}},"
    "   \"commands\": ["
    "    {\"op\": \"box\", \"id\": \"$id\", \"kind\": \"column\", \"items\": [{\"growColumns\": true}, {\"growColumns\": true}]},"
    "    {\"op\": \"label\", \"id\": \"$id-label\", \"parent\": \"$id\", \"text\": \"$(label)\", \"foreground\": \"$bright\"},"
    "    {\"op\": \"progress\", \"id\": \"$id-bar\", \"parent\": \"$id\", \"value\": \"$(value)\", \"maximum\": 100,"
    "     \"filled\": {\"foreground\": \"$a\", \"background\": \"$deep/c0\"}, \"remaining\": {\"foreground\": \"$line\", \"background\": \"$deep\"}}]},"
    /* A button that sets a label, shows a hidden note and writes its event's time. */
    "  {\"name\": \"switch\", \"title\": \"Switch\", \"description\": \"A button and what it changes.\", \"size\": [12, 4],"
    "   \"commands\": ["
    "    {\"op\": \"box\", \"id\": \"$id\", \"kind\": \"column\", \"item\": {\"growColumns\": true}},"
    "    {\"op\": \"button\", \"id\": \"$id-go\", \"parent\": \"$id\", \"label\": \"Go\","
    "     \"style\": {\"normal\": {\"foreground\": \"$text\", \"background\": \"$raised\"}}},"
    "    {\"op\": \"label\", \"id\": \"$id-state\", \"parent\": \"$id\", \"text\": \"off\", \"foreground\": \"$dim\", \"background\": \"$ink\"},"
    "    {\"op\": \"progress\", \"id\": \"$id-bar\", \"parent\": \"$id\", \"value\": 1, \"maximum\": 1,"
    "     \"filled\": {\"foreground\": \"$line\", \"background\": \"$deep\"}},"
    "    {\"op\": \"label\", \"id\": \"$id-note\", \"parent\": \"$id\", \"text\": \"$$identity\", \"foreground\": \"$good\"}],"
    "   \"hidden\": [\"$id-note\"],"
    "   \"rules\": ["
    "    {\"when\": \"activated\", \"source\": \"$id-go\", \"do\": \"set\", \"target\": \"$id-state\", \"field\": \"text\", \"value\": \"on\"},"
    "    {\"when\": \"activated\", \"source\": \"$id-go\", \"do\": \"set\", \"target\": \"$id-state\", \"field\": \"background\", \"value\": \"$warn\"},"
    "    {\"when\": \"activated\", \"source\": \"$id-go\", \"do\": \"set\", \"target\": \"$id-bar\", \"field\": \"filled.foreground\", \"value\": \"$good\"},"
    "    {\"when\": \"activated\", \"source\": \"$id-go\", \"do\": \"show\", \"target\": \"$id-note\"}]},"
    /* Fields to merge into a panel that is there, and a panel of its own. */
    "  {\"name\": \"alarm\", \"title\": \"Alarm\", \"description\": \"Turns a panel's title red.\", \"size\": [16, 4],"
    "   \"targets\": {\"panel\": {\"title\": {\"style\": {\"foreground\": \"$bad\"}}, \"framed\": true}},"
    "   \"commands\": [{\"op\": \"panel\", \"id\": \"$id\", \"framed\": true, \"fill\": \"$deep\","
    "                 \"title\": {\"text\": \" ALARM \", \"style\": {\"foreground\": \"$bad\"}}}],"
    "   \"preview\": {\"size\": [18, 5], \"atUs\": 0}},"
    /* A checkbox whose event value fills a bar, whose event time is kept, and which hides a part and takes focus. */
    "  {\"name\": \"toggle\", \"title\": \"Toggle\", \"description\": \"A checkbox driving a bar.\", \"size\": [12, 3],"
    "   \"commands\": ["
    "    {\"op\": \"box\", \"id\": \"$id\", \"kind\": \"column\", \"item\": {\"growColumns\": true}},"
    "    {\"op\": \"checkbox\", \"id\": \"$id-box\", \"parent\": \"$id\", \"label\": \"Arm\"},"
    "    {\"op\": \"progress\", \"id\": \"$id-bar\", \"parent\": \"$id\", \"value\": 0, \"maximum\": 1,"
    "     \"filled\": {\"foreground\": \"$a\", \"background\": \"$deep\"}, \"remaining\": {\"foreground\": \"$line\", \"background\": \"$deep\"}},"
    "    {\"op\": \"digits\", \"id\": \"$id-at\", \"parent\": \"$id\", \"value\": 0, \"face\": \"segments\", \"foreground\": \"$text\"},"
    "    {\"op\": \"label\", \"id\": \"$id-hint\", \"parent\": \"$id\", \"text\": \"press\", \"foreground\": \"$dim\"}],"
    "   \"rules\": ["
    "    {\"when\": \"checkbox-changed\", \"source\": \"$id-box\", \"do\": \"set\", \"target\": \"$id-bar\", \"field\": \"value\", \"from\": \"event-value\"},"
    "    {\"when\": \"checkbox-changed\", \"source\": \"$id-box\", \"do\": \"set\", \"target\": \"$id-at\", \"field\": \"value\", \"from\": \"event-time\"},"
    "    {\"when\": \"checkbox-changed\", \"source\": \"$id-box\", \"do\": \"hide\", \"target\": \"$id-hint\"},"
    "    {\"when\": \"checkbox-changed\", \"source\": \"$id-box\", \"do\": \"focus\", \"target\": \"$id-box\"}]},"
    /* Only fields to merge. */
    "  {\"name\": \"dim\", \"title\": \"Dim\", \"description\": \"Dims a label.\", \"size\": [4, 1],"
    "   \"targets\": {\"label\": {\"foreground\": \"$faint\"}}}"
    "]}";

static ArgandScene *new_scene(void)
{
    ArgandScene *scene = NULL;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    return scene;
}

static char *written(ArgandScene *scene, ArgandResult (*write)(ArgandScene *, ArgandJsonWriter *))
{
    ArgandJsonWriter *w;
    if (argand_json_writer_create(NULL, 0, &w)) return NULL;
    char *out = NULL;
    if (write(scene, w) == ARGAND_RESULT_OK) {
        const ArgandByteView v = argand_json_writer_view(w);
        out = malloc(v.count + 1);
        if (out) { memcpy(out, v.data, v.count); out[v.count] = 0; }
    }
    argand_json_writer_destroy(w);
    return out;
}
static ArgandResult help_of(ArgandScene *s, ArgandJsonWriter *w) { return argand_scene_help(s, w); }
static ArgandResult info_of(ArgandScene *s, ArgandJsonWriter *w) { return argand_scene_info(s, w); }
static ArgandResult snapshot_of(ArgandScene *s, ArgandJsonWriter *w) { return argand_scene_snapshot(s, w); }

static bool cell_at(ArgandScene *scene, ArgandCellSize size, int x, int y, char *glyph, ArgandRgba *ink, ArgandRgba *paper)
{
    const ArgandFrame *frame;
    ArgandCellView cell;
    if (argand_scene_render(scene, size, &frame) || argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell)) return false;
    snprintf(glyph, 8, "%.*s", (int)cell.glyph.count, cell.glyph.data);
    if (ink) *ink = cell.style.foreground;
    if (paper) *paper = cell.style.background;
    return true;
}

static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue; }

static ArgandRgba role(const char *palette, ArgandPageRole r)
{
    size_t index = 0;
    ArgandPagePalette p = {0};
    argand_page_palette_find(palette, &index);
    argand_page_palette_get(index, &p);
    return p.roles[r];
}

/* The row of text a frame shows, without trailing spaces. */
static void row_text(ArgandScene *scene, ArgandCellSize size, int y, char *out, size_t capacity)
{
    size_t n = 0;
    for (int x = 0; x < (int)size.columns && n + 8 < capacity; x++) {
        char glyph[8] = "";
        if (!cell_at(scene, size, x, y, glyph, NULL, NULL)) break;
        n += (size_t)snprintf(out + n, capacity - n, "%s", glyph[0] ? glyph : " ");
    }
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
}

static void refused(const char *document, const char *where)
{
    ArgandScene *scene = new_scene();
    CHECK(argand_scene_register_pack(scene, text(document)) == ARGAND_RESULT_INVALID_ARGUMENT);
    if (!strstr(argand_scene_error(scene), where)) { ++failures; fprintf(stderr, "expected %s in: %s\n", where, argand_scene_error(scene)); }
    char *help = written(scene, help_of);
    CHECK(help && !strstr(help, "\"packs\""));
    free(help);
    argand_scene_destroy(scene);
}

static void test_refusals(void)
{
    refused("{", "$");
    refused("[]", "$");
    refused("{\"format\": \"argand.pack.v9\", \"name\": \"p\", \"title\": \"P\", \"version\": \"1\", \"description\": \"d\", \"components\": []}", "$.format");
    refused("{\"format\": \"argand.pack.v1\", \"name\": \"Bad Name\", \"title\": \"P\", \"version\": \"1\", \"description\": \"d\", \"components\": []}", "$.name");
    refused("{\"format\": \"argand.pack.v1\", \"name\": \"p\", \"title\": \"P\", \"version\": \"1\", \"description\": \"d\", \"components\": []}", "$.components");
    refused("{\"format\": \"argand.pack.v1\", \"name\": \"p\", \"title\": \"\", \"version\": \"1\", \"description\": \"d\", \"components\": []}", "$.title");
    refused("{\"format\": \"argand.pack.v1\", \"name\": \"p\", \"title\": \"P\", \"version\": \"1\", \"description\": \"d\", \"extra\": 1, \"components\": []}", "$.extra");
#define PACK_OF(components) "{\"format\": \"argand.pack.v1\", \"name\": \"p\", \"title\": \"P\", \"version\": \"1\", \"description\": \"d\", \"components\": [" components "]}"
#define LABEL(id, extra) "{\"op\": \"label\", \"id\": \"" id "\"" extra "}"
#define COMPONENT(name, extra) "{\"name\": \"" name "\", \"title\": \"T\", \"description\": \"D\", \"size\": [4, 1]" extra "}"
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", "") "]") "," COMPONENT("a", ", \"commands\": [" LABEL("$id", "") "]")), "$.components[1].name");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("label", "") "]")), "$.components[0].commands[0].id");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", "") "," LABEL("$id", "") "]")), "$.components[0].commands[1].id");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id-x", "") "]")), "$.components[0].commands");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", ", \"parent\": \"page\"") "]")), "$.components[0].commands[0].parent");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", "") "," LABEL("$id-x", ", \"parent\": \"$id-y\"") "]")), "$.components[0].commands[1].parent");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", ", \"text\": \"$(word)\"") "]")), "$.components[0].commands[0].text");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", ", \"text\": \"$identity\"") "]")), "$.components[0].commands[0].text");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", ", \"foreground\": \"$text/zz\"") "]")), "$.components[0].commands[0].foreground");
    refused(PACK_OF(COMPONENT("a", ", \"params\": {\"word\": {\"help\": \"no default\"}}, \"commands\": [" LABEL("$id", "") "]")), "$.components[0].params.word.default");
    refused(PACK_OF(COMPONENT("a", ", \"params\": {\"a b\": {\"default\": 1}}, \"commands\": [" LABEL("$id", "") "]")), "$.components[0].params.a b");
    refused(PACK_OF(COMPONENT("a", "")), "$.components[0]");
    refused(PACK_OF("{\"name\": \"a\", \"title\": \"T\", \"description\": \"D\", \"size\": [0, 1], \"commands\": [" LABEL("$id", "") "]}"), "$.components[0].size");
    refused(PACK_OF(COMPONENT("a", ", \"targets\": {\"label\": 3}")), "$.components[0].targets.label");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", "") "], \"hidden\": [\"$id-x\"]")), "$.components[0].hidden[0]");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", "") "], \"rules\": [{\"when\": \"activated\", \"do\": \"jump\"}]")), "$.components[0].rules[0].do");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", "") "], \"rules\": [{\"when\": \"activated\", \"do\": \"set\"}]")), "$.components[0].rules[0].field");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", "") "], \"rules\": [{\"when\": \"activated\", \"do\": \"set\", \"field\": \"text\"}]")), "$.components[0].rules[0].value");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", "") "], \"rules\": [{\"when\": \"activated\", \"do\": \"set\", \"field\": \"text\", \"value\": [1]}]")), "$.components[0].rules[0].value");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", "") "], \"rules\": [{\"when\": \"activated\", \"do\": \"set\", \"field\": \"text\", \"from\": \"now\"}]")), "$.components[0].rules[0].from");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", "") "], \"rules\": [{\"when\": \"activated\", \"do\": \"hide\", \"value\": 1}]")), "$.components[0].rules[0]");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", "") "], \"rules\": [{\"when\": \"activated\", \"do\": \"show\"}]")), "$.components[0].rules[0].target");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", "") "], \"rules\": [{\"when\": \"activated\", \"do\": \"focus\", \"target\": \"$id-gone\"}]")), "$.components[0].rules[0].target");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", "") "], \"rules\": [{\"do\": \"focus\"}]")), "$.components[0].rules[0].when");
    refused(PACK_OF(COMPONENT("a", ", \"targets\": {\"label\": {}}, \"rules\": [{\"when\": \"x\", \"do\": \"focus\"}]")), "$.components[0].rules");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", "") "], \"preview\": {\"atUs\": -1}")), "$.components[0].preview.atUs");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", "") "], \"preview\": {\"size\": [2]}")), "$.components[0].preview.size");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [" LABEL("$id", "") "], \"preview\": {\"zoom\": 2}")), "$.components[0].preview.zoom");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [3]")), "$.components[0].commands[0]");
    refused(PACK_OF(COMPONENT("a", ", \"commands\": [{\"id\": \"$id\"}]")), "$.components[0].commands[0]");
    CHECK(argand_scene_register_pack(NULL, text(pack)) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_scene_unregister_pack(NULL, "x") == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandScene *scene = new_scene();
    CHECK(argand_scene_unregister_pack(scene, "test-pack") == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_scene_register_pack(scene, (ArgandByteView){NULL, 3}) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_scene_destroy(scene);
}

/* Place the meter in a palette and read its cells. */
static void test_place(void)
{
    ArgandScene *scene = new_scene();
    char *before = written(scene, help_of);
    OK(argand_scene_register_pack(scene, text(pack)));
    char *help = written(scene, help_of);
    CHECK(before && !strstr(before, "\"packs\""));
    CHECK(help && strstr(help, "\"packs\":[{\"name\":\"test-pack\"") && strstr(help, "\"standalone\":false") && strstr(help, "\"targets\":[\"panel\"]"));
    free(before);
    free(help);
    const ArgandCellSize size = {20, 2};
    OK(argand_scene_command(scene, text("[{\"op\": \"panel\", \"id\": \"screen\", \"fill\": \"#000000\"},"
                                     " {\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"meter\", \"id\": \"m\", \"parent\": \"screen\","
                                     "  \"palette\": \"ember\", \"params\": {\"value\": 50}}]")));
    char glyph[8], line[200];
    ArgandRgba ink, paper;
    row_text(scene, size, 0, line, sizeof line);
    CHECK(!strcmp(line, "LOAD"));
    CHECK(cell_at(scene, size, 0, 0, glyph, &ink, NULL) && same(ink, role("ember", ARGAND_PAGE_BRIGHT)));
    CHECK(cell_at(scene, size, 19, 1, glyph, NULL, &paper) && same(paper, role("ember", ARGAND_PAGE_DEEP)));
    /* Half the bar filled (value 50), in the ember accent. */
    CHECK(cell_at(scene, size, 4, 1, glyph, &ink, NULL) && same(ink, role("ember", ARGAND_PAGE_A)));
    CHECK(cell_at(scene, size, 15, 1, glyph, &ink, NULL) && same(ink, role("ember", ARGAND_PAGE_LINE)));
    /* The same component in another palette and with another word. */
    OK(argand_scene_command(scene, text("[{\"op\": \"remove\", \"id\": \"m\"}, {\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"meter\","
                                     " \"id\": \"m\", \"parent\": \"screen\", \"palette\": \"frost\", \"params\": {\"label\": \"DISK\"}}]")));
    row_text(scene, size, 0, line, sizeof line);
    CHECK(!strcmp(line, "DISK"));
    CHECK(cell_at(scene, size, 0, 0, glyph, &ink, NULL) && same(ink, role("frost", ARGAND_PAGE_BRIGHT)) && !same(ink, role("ember", ARGAND_PAGE_BRIGHT)));
    /* The parts are ordinary elements; the id is taken. */
    char *info = written(scene, info_of);
    CHECK(info && strstr(info, "\"m-label\"") && strstr(info, "\"m-bar\""));
    free(info);
    char *snapshot = written(scene, snapshot_of);
    CHECK(argand_scene_command(scene, text("{\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"meter\", \"id\": \"m\", \"parent\": \"screen\"}")) != ARGAND_RESULT_OK);
    CHECK(strstr(argand_scene_error(scene), "$.id: An element has this id") != NULL);
    /* Refusals leave the scene as it was. */
    static const struct { const char *command, *where; } bad[] = {
        {"{\"op\": \"place\", \"pack\": \"nope\", \"component\": \"meter\", \"id\": \"n\"}", "$.pack"},
        {"{\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"nope\", \"id\": \"n\"}", "$.component"},
        {"{\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"meter\"}", "$.id"},
        {"{\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"meter\", \"id\": \"n\", \"palette\": \"plaid\"}", "$.palette"},
        {"{\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"meter\", \"id\": \"n\", \"params\": {\"colour\": 1}}", "$.params.colour"},
        {"{\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"meter\", \"id\": \"n\", \"params\": 3}", "$.params"},
        {"{\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"dim\", \"id\": \"n\"}", "$.component"},
        {"{\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"alarm\", \"target\": \"m-label\"}", "$.target"},
        /* A parameter of the wrong type fails inside: the whole place rolls back. */
        {"[{\"op\": \"label\", \"id\": \"extra\", \"parent\": \"screen\", \"text\": \"x\"},"
         " {\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"meter\", \"id\": \"n\", \"parent\": \"screen\", \"params\": {\"value\": \"lots\"}}]",
         "meter commands[2]"},
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        CHECK(argand_scene_command(scene, text(bad[i].command)) == ARGAND_RESULT_INVALID_ARGUMENT);
        if (!strstr(argand_scene_error(scene), bad[i].where)) { ++failures; fprintf(stderr, "case %zu: expected %s in: %s\n", i, bad[i].where, argand_scene_error(scene)); }
        char *now = written(scene, snapshot_of);
        CHECK(now && snapshot && !strcmp(now, snapshot));
        free(now);
    }
    /* Packs stay out of snapshots. */
    CHECK(snapshot && !strstr(snapshot, "A labelled bar") && !strstr(snapshot, "$(label)"));
    free(snapshot);
    argand_scene_destroy(scene);
}

static ArgandResult press(ArgandScene *scene, int x, int y)
{
    char command[200];
    snprintf(command, sizeof command, "[{\"op\": \"pointer\", \"kind\": \"down\", \"x\": %d, \"y\": %d}, {\"op\": \"pointer\", \"kind\": \"up\", \"x\": %d, \"y\": %d}]", x, y, x, y);
    return argand_scene_command(scene, text(command));
}

/* One press sets the text of a note inside a group that is hidden, focuses a
 * button there, shows the note and counts itself on a label; the other shows
 * the group. */
static void test_hidden_targets(void)
{
#define GO(id, words) "{\"op\": \"button\", \"id\": \"$id-" id "\", \"parent\": \"$id\", \"label\": \"" words "\"},"
#define ON(source, action, target, more) "{\"when\": \"activated\", \"source\": \"$id-" source "\", \"do\": \"" action "\", \"target\": \"$id-" target "\"" more "}"
    static const char hidden[] = PACK_OF(COMPONENT("a", ", \"commands\": ["
        "{\"op\": \"box\", \"id\": \"$id\", \"kind\": \"column\"}," GO("go", "go") GO("open", "open")
        "{\"op\": \"label\", \"id\": \"$id-state\", \"parent\": \"$id\", \"text\": \"off\", \"foreground\": \"$text\"},"
        "{\"op\": \"box\", \"id\": \"$id-group\", \"parent\": \"$id\", \"kind\": \"column\"},"
        "{\"op\": \"label\", \"id\": \"$id-note\", \"parent\": \"$id-group\", \"text\": \"written\", \"foreground\": \"$text\"},"
        "{\"op\": \"button\", \"id\": \"$id-late\", \"parent\": \"$id-group\", \"label\": \"late\"}],"
        "\"hidden\": [\"$id-group\", \"$id-note\"], \"rules\": ["
        ON("go", "set", "note", ", \"field\": \"text\", \"value\": \"changed\"") "," ON("go", "focus", "late", "") ","
        ON("go", "show", "note", "") "," ON("go", "set", "state", ", \"field\": \"text\", \"value\": \"on\"") ","
        ON("open", "show", "group", "") "]"));
    ArgandScene *scene = new_scene();
    const ArgandCellSize size = {20, 8};
    const ArgandFrame *frame;
    char line[200];
    OK(argand_scene_register_pack(scene, text(hidden)));
    OK(argand_scene_command(scene, text("{\"op\": \"place\", \"pack\": \"p\", \"component\": \"a\", \"id\": \"x\"}")));
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    OK(press(scene, 1, 0));
    row_text(scene, size, 2, line, sizeof line);
    CHECK(!strcmp(line, "on"));
    row_text(scene, size, 3, line, sizeof line);
    CHECK(!strcmp(line, ""));
    OK(press(scene, 1, 1));
    row_text(scene, size, 3, line, sizeof line);
    CHECK(!strcmp(line, "changed"));
    row_text(scene, size, 4, line, sizeof line);
    CHECK(strstr(line, "late") != NULL);
    argand_scene_destroy(scene);
}

/* Two switches answer their own presses; the hidden note arrives on the first. */
static void test_rules(void)
{
    ArgandScene *scene = new_scene();
    OK(argand_scene_register_pack(scene, text(pack)));
    /* A rule of the host's own at id 65535 is kept: placed rules take other ids. */
    OK(argand_scene_command(scene, text("[{\"op\": \"panel\", \"id\": \"screen\", \"fill\": \"#000000\"},"
                                     " {\"op\": \"box\", \"id\": \"row\", \"parent\": \"screen\", \"kind\": \"row\", \"gap\": 2, \"item\": {\"growRows\": true, \"columns\": {\"min\": 12, \"max\": 12, \"bounded\": true}}},"
                                     " {\"op\": \"define\", \"path\": \"/host\", \"value\": 0},"
                                     " {\"op\": \"trigger\", \"id\": 65535, \"source\": \"/host\", \"threshold\": 5, \"target\": \"/host\", \"value\": 0},"
                                     " {\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"switch\", \"id\": \"one\", \"parent\": \"row\"},"
                                     " {\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"switch\", \"id\": \"two\", \"parent\": \"row\", \"palette\": \"moss\"}]")));
    const ArgandCellSize size = {30, 5};
    char line[200];
    row_text(scene, size, 1, line, sizeof line);
    CHECK(!strcmp(line, "off           off"));
    row_text(scene, size, 3, line, sizeof line);
    CHECK(!strcmp(line, ""));
    char glyph[8];
    ArgandRgba ink, paper;
    CHECK(cell_at(scene, size, 0, 2, glyph, &ink, NULL) && same(ink, role("velvet", ARGAND_PAGE_LINE)));
    char *info = written(scene, info_of);
    CHECK(info && strstr(info, "\"id\":65535") && strstr(info, "\"id\":65534") && strstr(info, "/element/one-go/activated") && strstr(info, "/element/two-go/activated"));
    free(info);
    OK(press(scene, 1, 0));
    row_text(scene, size, 1, line, sizeof line);
    CHECK(!strcmp(line, "on            off"));
    row_text(scene, size, 3, line, sizeof line);
    CHECK(!strcmp(line, "$identity"));
    CHECK(cell_at(scene, size, 0, 2, glyph, &ink, NULL) && same(ink, role("velvet", ARGAND_PAGE_GOOD)));
    CHECK(cell_at(scene, size, 14, 2, glyph, &ink, NULL) && same(ink, role("moss", ARGAND_PAGE_LINE)));
    CHECK(cell_at(scene, size, 0, 1, glyph, NULL, &paper) && same(paper, role("velvet", ARGAND_PAGE_WARN)));
    CHECK(cell_at(scene, size, 14, 1, glyph, NULL, &paper) && same(paper, role("moss", ARGAND_PAGE_INK)));
    /* Pressed again, the note that is shown stays as it is now. */
    OK(argand_scene_command(scene, text("{\"op\": \"label\", \"id\": \"one-note\", \"text\": \"changed\"}")));
    OK(press(scene, 1, 0));
    row_text(scene, size, 3, line, sizeof line);
    CHECK(!strcmp(line, "changed"));
    OK(press(scene, 15, 0));
    row_text(scene, size, 1, line, sizeof line);
    CHECK(!strcmp(line, "on            on"));
    CHECK(cell_at(scene, size, 14, 1, glyph, NULL, &paper) && same(paper, role("moss", ARGAND_PAGE_WARN)));
    /* Rules are scene triggers and a scene made with stock options holds 32: the host's rule and two switches (four
     * rules each) hold nine, five more switches fit, and the next is refused, naming the limit. */
    int placed = 2;
    for (; placed < 12; placed++) {
        char command[200];
        snprintf(command, sizeof command, "{\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"switch\", \"id\": \"s%d\", \"parent\": \"row\"}", placed);
        if (argand_scene_command(scene, text(command)) != ARGAND_RESULT_OK) break;
    }
    if (placed != 7) fprintf(stderr, "placed %d: %s\n", placed, argand_scene_error(scene));
    CHECK(placed == 7);
    CHECK(strstr(argand_scene_error(scene), "Rule capacity reached") != NULL);
    /* Reset keeps the pack: it places again in a new scene state. */
    OK(argand_scene_command(scene, text("{\"op\": \"reset\"}")));
    OK(argand_scene_command(scene, text("{\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"meter\", \"id\": \"m\"}")));
    char *snapshot = written(scene, snapshot_of);
    OK(argand_scene_restore(scene, text(snapshot)));
    OK(argand_scene_command(scene, text("{\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"meter\", \"id\": \"m2\", \"parent\": \"m\"}")));
    free(snapshot);
    /* Unregistered: placed elements stay, place is refused. */
    OK(argand_scene_unregister_pack(scene, "test-pack"));
    CHECK(argand_scene_command(scene, text("{\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"meter\", \"id\": \"m3\"}")) == ARGAND_RESULT_INVALID_ARGUMENT);
    info = written(scene, info_of);
    CHECK(info && strstr(info, "\"m2-bar\""));
    free(info);
    argand_scene_destroy(scene);
}

/* Event values and times reach the target; hide removes a part. */
static void test_event_values(void)
{
    ArgandScene *scene = new_scene();
    OK(argand_scene_register_pack(scene, text(pack)));
    OK(argand_scene_command(scene, text("[{\"op\": \"panel\", \"id\": \"screen\", \"fill\": \"#000000\"},"
                                     " {\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"toggle\", \"id\": \"t\", \"parent\": \"screen\"},"
                                     " {\"op\": \"time\", \"us\": 2000000}]")));
    const ArgandCellSize size = {20, 8};
    char line[200], glyph[8];
    ArgandRgba ink;
    CHECK(cell_at(scene, size, 0, 1, glyph, &ink, NULL) && same(ink, role("velvet", ARGAND_PAGE_LINE)));
    char *info = written(scene, info_of);
    CHECK(info && strstr(info, "\"t-hint\""));
    free(info);
    OK(press(scene, 1, 0));
    CHECK(cell_at(scene, size, 0, 1, glyph, &ink, NULL) && same(ink, role("velvet", ARGAND_PAGE_A)));
    info = written(scene, info_of);
    CHECK(info && !strstr(info, "\"t-hint\"") && strstr(info, "/pack/t/rule/1") && strstr(info, "/pack/t/rule/2"));
    free(info);
    row_text(scene, size, 0, line, sizeof line);
    CHECK(strstr(line, "Arm") != NULL);
    /* Pressed again, with the part hidden already, the other rules still run. */
    OK(press(scene, 1, 0));
    CHECK(cell_at(scene, size, 0, 1, glyph, &ink, NULL) && same(ink, role("velvet", ARGAND_PAGE_LINE)));
    argand_scene_destroy(scene);
}

/* A component applied to an element that is there: objects merge member by member. */
static void test_target(void)
{
    ArgandScene *scene = new_scene();
    OK(argand_scene_register_pack(scene, text(pack)));
    OK(argand_scene_command(scene, text("[{\"op\": \"panel\", \"id\": \"p\", \"fill\": \"#101010\", \"title\": {\"text\": \" KEEP \", \"style\": {\"foreground\": \"#ffffff\"}}},"
                                     " {\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"alarm\", \"target\": \"p\", \"palette\": \"dusk\"}]")));
    const ArgandCellSize size = {16, 3};
    char line[200], glyph[8];
    ArgandRgba ink;
    row_text(scene, size, 0, line, sizeof line);
    CHECK(strstr(line, "KEEP") != NULL);
    CHECK(cell_at(scene, size, 2, 0, glyph, &ink, NULL) && !strcmp(glyph, "K") && same(ink, role("dusk", ARGAND_PAGE_BAD)));
    /* Placed on its own it is a panel of its own; as a target it needs the right kind. */
    OK(argand_scene_command(scene, text("{\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"alarm\", \"id\": \"own\", \"parent\": \"p\"}")));
    CHECK(argand_scene_command(scene, text("{\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"dim\", \"target\": \"own\"}")) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_scene_command(scene, text("{\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"dim\", \"target\": \"gone\"}")) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_scene_destroy(scene);
}

/* expand writes what place runs, and reads nothing of the model. */
static void test_expand(void)
{
    ArgandScene *scene = new_scene();
    OK(argand_scene_register_pack(scene, text(pack)));
    ArgandJsonWriter *w;
    OK(argand_json_writer_create(NULL, 0, &w));
    OK(argand_scene_expand(scene, text("{\"pack\": \"test-pack\", \"component\": \"switch\", \"id\": \"s\", \"parent\": \"page\", \"palette\": \"pearl\"}"), w));
    ArgandByteView v = argand_json_writer_view(w);
    char *out = malloc(v.count + 1);
    memcpy(out, v.data, v.count);
    out[v.count] = 0;
    CHECK(strstr(out, "\"root\":\"s\""));
    CHECK(strstr(out, "\"size\":[12, 4]"));
    CHECK(strstr(out, "{\"op\":\"box\",\"id\":\"s\","));
    CHECK(strstr(out, "\"parent\":\"page\""));
    CHECK(strstr(out, "\"hidden\":[\"s-note\"]"));
    CHECK(strstr(out, "\"source\":\"s-go\"") && strstr(out, "\"target\":\"s-state\""));
    CHECK(strstr(out, "\"text\":\"$identity\""));
    char hex[16];
    const ArgandRgba warn = role("pearl", ARGAND_PAGE_WARN);
    snprintf(hex, sizeof hex, "\"#%02x%02x%02x\"", warn.red, warn.green, warn.blue);
    CHECK(strstr(out, hex) != NULL);
    CHECK(!strstr(out, "\"fields\""));
    free(out);
    OK(argand_scene_expand(scene, text("{\"op\": \"place\", \"pack\": \"test-pack\", \"component\": \"alarm\", \"targetOp\": \"panel\"}"), w));
    v = argand_json_writer_view(w);
    out = malloc(v.count + 1);
    memcpy(out, v.data, v.count);
    out[v.count] = 0;
    CHECK(strstr(out, "\"root\":null") && strstr(out, "\"fields\":{\"title\"") && strstr(out, "\"commands\":[]"));
    free(out);
    static const struct { const char *request, *where; } bad[] = {
        {"{\"pack\": \"test-pack\", \"component\": \"switch\"}", "$.id"},
        {"{\"pack\": \"test-pack\", \"component\": \"switch\", \"id\": \"bad id\"}", "$.id"},
        {"{\"pack\": \"test-pack\", \"component\": \"switch\", \"id\": \"s\", \"parent\": 3}", "$.parent"},
        {"{\"pack\": \"test-pack\", \"component\": \"alarm\", \"targetOp\": \"label\"}", "$.targetOp"},
        {"{\"pack\": \"test-pack\", \"component\": \"alarm\", \"targetOp\": 1}", "$.targetOp"},
        {"{\"op\": \"label\", \"pack\": \"test-pack\", \"component\": \"alarm\", \"id\": \"a\"}", "$.op"},
        {"{\"component\": \"alarm\", \"id\": \"a\"}", "$.pack"},
        {"{\"pack\": \"test-pack\", \"id\": \"a\"}", "$.component"},
        {"{\"pack\": \"test-pack\", \"component\": \"alarm\", \"id\": \"a\", \"palette\": 4}", "$.palette"},
        {"{\"pack\": \"test-pack\", \"component\": \"alarm\", \"id\": \"a\", \"colour\": 4}", "$.colour"},
        {"[1]", "$"},
        {"{", "$"},
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        CHECK(argand_scene_expand(scene, text(bad[i].request), w) == ARGAND_RESULT_INVALID_ARGUMENT);
        if (!strstr(argand_scene_error(scene), bad[i].where)) { ++failures; fprintf(stderr, "expand %zu: expected %s in: %s\n", i, bad[i].where, argand_scene_error(scene)); }
    }
    CHECK(argand_scene_expand(NULL, text("{}"), w) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_scene_expand(scene, text("{}"), NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_json_writer_destroy(w);
    argand_scene_destroy(scene);
}

/* Inside a transaction a pack can be neither registered, forgotten nor expanded. */
static ArgandResult op_probe(ArgandSceneContext *context, const ArgandSceneArgs *args, void *user)
{
    (void)args;
    (void)user;
    ArgandScene *scene = argand_scene_context_scene(context);
    ArgandJsonWriter *w;
    if (argand_json_writer_create(NULL, 0, &w)) return ARGAND_RESULT_ALLOCATION_FAILED;
    const bool refused = argand_scene_register_pack(scene, text(pack)) == ARGAND_RESULT_WRONG_PHASE &&
                         argand_scene_unregister_pack(scene, "test-pack") == ARGAND_RESULT_WRONG_PHASE &&
                         argand_scene_expand(scene, text("{\"pack\": \"test-pack\", \"component\": \"meter\", \"id\": \"x\"}"), w) == ARGAND_RESULT_WRONG_PHASE;
    argand_json_writer_destroy(w);
    return refused ? ARGAND_RESULT_OK : argand_scene_context_fail(context, NULL, "a pack call inside a transaction was not refused");
}

static void test_phase(void)
{
    ArgandScene *scene = new_scene();
    OK(argand_scene_register_pack(scene, text(pack)));
    const ArgandSceneOp probe = {.name = "probe", .help = "Tries pack calls mid-transaction.", .kind = ARGAND_SCENE_OP_COMMAND, .fields = NULL, .field_count = 0,
                                 .check = NULL, .apply = op_probe, .user = NULL, .flags = 0, .realizes = NULL, .save = NULL, .load = NULL, .collect = NULL};
    OK(argand_scene_register(scene, &probe));
    OK(argand_scene_command(scene, text("{\"op\": \"probe\"}")));
    /* Registered again under its name: replaced, not added. */
    OK(argand_scene_register_pack(scene, text(pack)));
    char *help = written(scene, help_of);
    const char *first = help ? strstr(help, "\"name\":\"test-pack\"") : NULL;
    CHECK(first && !strstr(first + 1, "\"name\":\"test-pack\""));
    free(help);
    argand_scene_destroy(scene);
}

int main(void)
{
    test_refusals();
    test_place();
    test_hidden_targets();
    test_rules();
    test_event_values();
    test_target();
    test_expand();
    test_phase();
    if (failures) fprintf(stderr, "%d failures\n", failures);
    else printf("scene packs: ok\n");
    return failures ? 1 : 0;
}
