/* Components made from components (docs/PACKS.md, format 2): a component with a base draws what the same component
 * written out by hand draws, for chains of one, two and sixteen; null gives back the stock value and a list or an
 * expression replaces; a component placed with parts is the last step of its chain; expand says who set each field;
 * a base that comes later, changes, loses a part or goes does to its components what the design says, and what is on
 * a screen stays; every limit is the scene's to set; and every wrong document or request is refused by name, with the
 * registry as it was. */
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

#define HEAD(format, name) "{\"format\": \"argand.pack." format "\", \"name\": \"" name "\", \"title\": \"T\", \"version\": \"1\", \"description\": \"D\", \"components\": ["
#define END "]}"

/* The base: a labelled bar. */
#define METER_COMMANDS \
    "[{\"op\": \"box\", \"id\": \"$id\", \"kind\": \"column\", \"items\": [{\"growColumns\": true}, {\"growColumns\": true}]}," \
    " {\"op\": \"label\", \"id\": \"$id-label\", \"parent\": \"$id\", \"text\": \"$(label)\", \"foreground\": \"$bright\"}," \
    " {\"op\": \"progress\", \"id\": \"$id-bar\", \"parent\": \"$id\", \"value\": \"$(value)\", \"maximum\": 100," \
    "  \"filled\": {\"foreground\": \"$a\", \"background\": \"$deep\"}, \"remaining\": {\"foreground\": \"$line\", \"background\": \"$deep\"}}]"
static const char gauges[] = HEAD("v1", "gauges")
    "{\"name\": \"meter\", \"title\": \"Meter\", \"description\": \"A labelled bar.\", \"size\": [20, 2],"
    " \"params\": {\"label\": {\"default\": \"LOAD\"}, \"value\": {\"default\": 40}}, \"commands\": " METER_COMMANDS "}" END;

/* Made from it, and from that. */
static const char more[] = HEAD("v2", "more")
    "{\"name\": \"memory\", \"title\": \"Memory\", \"description\": \"The meter in the third accent.\","
    " \"base\": {\"pack\": \"gauges\", \"component\": \"meter\"}, \"params\": {\"label\": {\"default\": \"MEMORY\"}},"
    " \"parts\": {\"$id-bar\": {\"filled\": {\"foreground\": \"$c\"}}, \"$id-label\": {\"foreground\": null}}},"
    "{\"name\": \"memory-note\", \"title\": \"Memory with a note\", \"description\": \"And a line under it.\", \"size\": [20, 3],"
    " \"base\": {\"component\": \"memory\"}, \"params\": {\"note\": {\"default\": \"free\"}},"
    " \"parts\": {\"$id\": {\"items\": [{\"growColumns\": true}]}},"
    " \"commands\": [{\"op\": \"label\", \"id\": \"$id-note\", \"parent\": \"$id\", \"text\": \"$(note)\", \"foreground\": \"$dim\"}]},"
    "{\"name\": \"bare\", \"title\": \"Bare\", \"description\": \"The bar alone.\", \"base\": {\"component\": \"memory\"}, \"without\": [\"$id-label\"]}" END;

/* The same two written out by hand. */
static const char hand[] = HEAD("v1", "hand")
    "{\"name\": \"memory\", \"title\": \"Memory\", \"description\": \"D\", \"size\": [20, 2],"
    " \"params\": {\"label\": {\"default\": \"MEMORY\"}, \"value\": {\"default\": 40}}, \"commands\": "
    "[{\"op\": \"box\", \"id\": \"$id\", \"kind\": \"column\", \"items\": [{\"growColumns\": true}, {\"growColumns\": true}]},"
    " {\"op\": \"label\", \"id\": \"$id-label\", \"parent\": \"$id\", \"text\": \"$(label)\"},"
    " {\"op\": \"progress\", \"id\": \"$id-bar\", \"parent\": \"$id\", \"value\": \"$(value)\", \"maximum\": 100,"
    "  \"filled\": {\"foreground\": \"$c\", \"background\": \"$deep\"}, \"remaining\": {\"foreground\": \"$line\", \"background\": \"$deep\"}}]},"
    "{\"name\": \"memory-note\", \"title\": \"M\", \"description\": \"D\", \"size\": [20, 3],"
    " \"params\": {\"label\": {\"default\": \"MEMORY\"}, \"value\": {\"default\": 40}, \"note\": {\"default\": \"free\"}}, \"commands\": "
    "[{\"op\": \"box\", \"id\": \"$id\", \"kind\": \"column\", \"items\": [{\"growColumns\": true}]},"
    " {\"op\": \"label\", \"id\": \"$id-label\", \"parent\": \"$id\", \"text\": \"$(label)\"},"
    " {\"op\": \"progress\", \"id\": \"$id-bar\", \"parent\": \"$id\", \"value\": \"$(value)\", \"maximum\": 100,"
    "  \"filled\": {\"foreground\": \"$c\", \"background\": \"$deep\"}, \"remaining\": {\"foreground\": \"$line\", \"background\": \"$deep\"}},"
    " {\"op\": \"label\", \"id\": \"$id-note\", \"parent\": \"$id\", \"text\": \"$(note)\", \"foreground\": \"$dim\"}]}" END;

static ArgandScene *scene_with(const ArgandSceneOptions *options)
{
    ArgandScene *scene = NULL;
    OK(argand_scene_create(NULL, options, &scene));
    OK(argand_scene_register_stock(scene));
    return scene;
}
static ArgandScene *new_scene(void) { return scene_with(NULL); }

static char *help_of(ArgandScene *scene)
{
    ArgandJsonWriter *w;
    if (argand_json_writer_create(NULL, 0, &w)) return NULL;
    char *out = NULL;
    if (!argand_scene_help(scene, w)) {
        const ArgandByteView v = argand_json_writer_view(w);
        out = (char *)malloc(v.count + 1);
        if (out) { memcpy(out, v.data, v.count); out[v.count] = 0; }
    }
    argand_json_writer_destroy(w);
    return out;
}

static char *expand(ArgandScene *scene, const char *request)
{
    ArgandJsonWriter *w;
    if (argand_json_writer_create(NULL, 0, &w)) return NULL;
    char *out = NULL;
    if (!argand_scene_expand(scene, text(request), w)) {
        const ArgandByteView v = argand_json_writer_view(w);
        out = (char *)malloc(v.count + 1);
        if (out) { memcpy(out, v.data, v.count); out[v.count] = 0; }
    }
    argand_json_writer_destroy(w);
    return out;
}

static ArgandRgba role(const char *palette, ArgandPageRole r)
{
    size_t index = 0;
    ArgandPagePalette p = {0};
    argand_page_palette_find(palette, &index);
    argand_page_palette_get(index, &p);
    return p.roles[r];
}

static int frames_differ(ArgandScene *a, ArgandScene *b, ArgandCellSize size)
{
    const ArgandFrame *fa, *fb;
    if (argand_scene_render(a, size, &fa) || argand_scene_render(b, size, &fb)) return -1;
    int differ = 0;
    for (int y = 0; y < (int)size.rows; y++)
        for (int x = 0; x < (int)size.columns; x++) {
            ArgandCellView p, q;
            if (argand_frame_cell(fa, (ArgandCellPoint){x, y}, &p) || argand_frame_cell(fb, (ArgandCellPoint){x, y}, &q)) return -1;
            /* An empty glyph has no bytes to compare, and may have no pointer either. */
            const bool same = p.glyph.count == q.glyph.count && (!p.glyph.count || !memcmp(p.glyph.data, q.glyph.data, p.glyph.count)) &&
                              !memcmp(&p.style, &q.style, sizeof p.style);
            differ += !same;
        }
    return differ;
}

/* A screen with one component placed: both scenes have both packs. */
static void same_as_by_hand(const char *component, const char *extra, int rows)
{
    ArgandScene *made = new_scene(), *by_hand = new_scene();
    ArgandScene *both[2] = {made, by_hand};
    for (int i = 0; i < 2; i++) {
        OK(argand_scene_register_pack(both[i], text(gauges)));
        OK(argand_scene_register_pack(both[i], text(more)));
        OK(argand_scene_register_pack(both[i], text(hand)));
        char command[512];
        snprintf(command, sizeof command, "{\"op\": \"place\", \"pack\": \"%s\", \"component\": \"%s\", \"id\": \"m\", \"palette\": \"ember\"%s}",
                 i ? "hand" : "more", component, extra);
        if (argand_scene_command(both[i], text(command))) { ++failures; fprintf(stderr, "%s: %s\n", command, argand_scene_error(both[i])); }
    }
    const int differ = frames_differ(made, by_hand, (ArgandCellSize){20, (uint32_t)rows});
    if (differ) { ++failures; fprintf(stderr, "%s%s: %d cells differ from the one written by hand\n", component, extra, differ); }
    argand_scene_destroy(made);
    argand_scene_destroy(by_hand);
}

static void test_same_as_by_hand(void)
{
    same_as_by_hand("memory", "", 2);
    same_as_by_hand("memory", ", \"params\": {\"value\": 77, \"label\": \"RAM\"}", 2);
    same_as_by_hand("memory-note", "", 3);
    same_as_by_hand("memory-note", ", \"params\": {\"note\": \"half\"}", 3);
}

/* A chain of n, each step changing the label's default, against the meter with that label. */
static char *chain_pack(int n)
{
    const size_t room = (size_t)n * 256 + 512;
    char *out = (char *)malloc(room);
    size_t used = (size_t)snprintf(out, room, HEAD("v2", "chain"));
    for (int i = 1; i <= n; i++) {
        char base[48];
        if (i == 1) snprintf(base, sizeof base, "{\"pack\": \"gauges\", \"component\": \"meter\"}");
        else snprintf(base, sizeof base, "{\"component\": \"c%d\"}", i - 1);
        used += (size_t)snprintf(out + used, room - used, "%s{\"name\": \"c%d\", \"title\": \"C\", \"description\": \"D\", \"base\": %s, \"params\": {\"label\": {\"default\": \"STEP%d\"}}}",
                                 i > 1 ? "," : "", i, base, i);
    }
    snprintf(out + used, room - used, END);
    return out;
}

static void test_chains(void)
{
    for (int n = 1; n <= 16; n *= 4) {
        char *doc = chain_pack(n), command[160], label[32];
        ArgandScene *chained = new_scene(), *plain = new_scene();
        OK(argand_scene_register_pack(chained, text(gauges)));
        OK(argand_scene_register_pack(plain, text(gauges)));
        OK(argand_scene_register_pack(chained, text(doc)));
        snprintf(command, sizeof command, "{\"op\": \"place\", \"pack\": \"chain\", \"component\": \"c%d\", \"id\": \"m\", \"palette\": \"moss\"}", n);
        OK(argand_scene_command(chained, text(command)));
        snprintf(label, sizeof label, "STEP%d", n);
        snprintf(command, sizeof command, "{\"op\": \"place\", \"pack\": \"gauges\", \"component\": \"meter\", \"id\": \"m\", \"palette\": \"moss\", \"params\": {\"label\": \"%s\"}}", label);
        OK(argand_scene_command(plain, text(command)));
        CHECK(frames_differ(chained, plain, (ArgandCellSize){20, 2}) == 0);
        argand_scene_destroy(chained);
        argand_scene_destroy(plain);
        free(doc);
    }
    /* The longest chain is the scene's to set: 64 when it says nothing. */
    char *long_chain = chain_pack(70);
    ArgandScene *stock = new_scene();
    OK(argand_scene_register_pack(stock, text(gauges)));
    CHECK(argand_scene_register_pack(stock, text(long_chain)) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(strstr(argand_scene_error(stock), "more than 64") && strstr(argand_scene_error(stock), "packs.chain"));
    argand_scene_destroy(stock);
    ArgandSceneOptions options = {0};
    options.packs.chain = 100;
    ArgandScene *longer = scene_with(&options);
    OK(argand_scene_register_pack(longer, text(gauges)));
    OK(argand_scene_register_pack(longer, text(long_chain)));
    OK(argand_scene_command(longer, text("{\"op\": \"place\", \"pack\": \"chain\", \"component\": \"c70\", \"id\": \"m\"}")));
    argand_scene_destroy(longer);
    options.packs.chain = 4;
    ArgandScene *short_chain = scene_with(&options);
    char *five = chain_pack(5);
    OK(argand_scene_register_pack(short_chain, text(gauges)));
    CHECK(argand_scene_register_pack(short_chain, text(five)) == ARGAND_RESULT_INVALID_ARGUMENT && strstr(argand_scene_error(short_chain), "more than 4"));
    argand_scene_destroy(short_chain);
    free(five);
    free(long_chain);
}

/* Each wrong document is refused where it is wrong, and the registry is as it was. */
static void refused(const char *document, const char *where, const char *says)
{
    ArgandScene *scene = new_scene();
    OK(argand_scene_register_pack(scene, text(gauges)));
    OK(argand_scene_register_pack(scene, text(more)));
    char *before = help_of(scene);
    CHECK(argand_scene_register_pack(scene, text(document)) == ARGAND_RESULT_INVALID_ARGUMENT);
    const char *error = argand_scene_error(scene);
    if (!strstr(error, where) || !strstr(error, says)) { ++failures; fprintf(stderr, "expected %s ... %s in: %s\n", where, says, error); }
    char *after = help_of(scene);
    CHECK(before && after && !strcmp(before, after));
    free(before);
    free(after);
    argand_scene_destroy(scene);
}

#define BASED(rest) "{\"name\": \"x\", \"title\": \"X\", \"description\": \"D\", \"base\": {\"pack\": \"gauges\", \"component\": \"meter\"}" rest "}"

static void test_refusals(void)
{
    refused(HEAD("v2", "w") BASED(", \"commands\": [{\"op\": \"label\", \"id\": \"$id\", \"text\": \"a\"}]") END, "$.components[0].commands[0].id", "The root is the base's: name it under parts");
    refused(HEAD("v2", "w") BASED(", \"parts\": {\"$id-gauge\": {\"value\": 3}}") END, "$.components[0].parts.$id-gauge", "The base has no part of that id");
    refused(HEAD("v2", "w") BASED(", \"parts\": {\"$id-bar\": {\"op\": \"label\"}}") END, "$.components[0].parts.$id-bar", "A part keeps its op, its id and its place");
    refused(HEAD("v2", "w") BASED(", \"parts\": {\"$id-bar\": {\"parent\": \"$id-label\"}}") END, "$.components[0].parts.$id-bar", "A part keeps its op, its id and its place");
    refused(HEAD("v2", "w") BASED(", \"without\": [\"$id\"]") END, "$.components[0].without[0]", "The root cannot be left out");
    refused(HEAD("v2", "w") BASED(", \"without\": [\"$id-gone\"]") END, "$.components[0].without[0]", "The base has no part of that id");
    refused(HEAD("v2", "w") BASED(", \"commands\": [{\"op\": \"label\", \"id\": \"$id-bar\", \"parent\": \"$id\", \"text\": \"a\"}]") END,
            "$.components[0].commands[0].id", "The base has a part of this id: name it under parts");
    refused(HEAD("v2", "w") BASED(", \"params\": {\"extra\": {\"help\": \"no default\"}}") END, "$.components[0].params.extra.default", "needs a default");
    refused(HEAD("v2", "w") "{\"name\": \"a\", \"title\": \"A\", \"description\": \"D\", \"base\": {\"component\": \"b\"}},"
            "{\"name\": \"b\", \"title\": \"B\", \"description\": \"D\", \"base\": {\"component\": \"a\"}}" END, "$.components[0]", "Made from itself: w/a -> w/b -> w/a");
    refused(HEAD("v2", "w") BASED("") "," "{\"name\": \"y\", \"title\": \"Y\", \"description\": \"D\", \"base\": {\"component\": \"nothing\"}}" END,
            "$.components[1].base", "The pack w has no component nothing");
    refused(HEAD("v1", "w") BASED("") END, "$.components[0].base", "Unknown member");
    refused(HEAD("v2", "w") "{\"name\": \"x\", \"title\": \"X\", \"description\": \"D\", \"base\": 3}" END, "$.components[0].base", "required");
    /* What it makes is checked as any component: a hidden part that was left out. */
    refused(HEAD("v2", "w") BASED(", \"without\": [\"$id-bar\"], \"hidden\": [\"$id-bar\"]") END, "$.components[0].hidden[0]", "The id of one of the component's parts required");
    /* A token for a parameter nobody declares. */
    refused(HEAD("v2", "w") BASED(", \"parts\": {\"$id-bar\": {\"maximum\": \"$(top)\"}}") END, "$.components[0].commands[2]", "declares no such parameter");
}

/* null takes a setting away, and a list or an expression is replaced whole. */
static void test_merging(void)
{
    ArgandScene *scene = new_scene();
    OK(argand_scene_register_pack(scene, text(gauges)));
    OK(argand_scene_register_pack(scene, text(HEAD("v2", "m")
        BASED(", \"parts\": {\"$id\": {\"items\": [{\"columns\": {\"min\": 3, \"max\": 3, \"bounded\": true}}]},"
              " \"$id-bar\": {\"value\": {\"expression\": {\"wave\": {\"shape\": \"sine\", \"periodUs\": 1000000, \"min\": 1, \"max\": 2}}}}}")
        "," "{\"name\": \"y\", \"title\": \"Y\", \"description\": \"D\", \"base\": {\"component\": \"x\"}, \"parts\": {\"$id-bar\": {\"value\": 70}}}" END)));
    char *x = expand(scene, "{\"pack\": \"m\", \"component\": \"x\", \"id\": \"q\"}"), *y = expand(scene, "{\"pack\": \"m\", \"component\": \"y\", \"id\": \"q\"}");
    CHECK(x && strstr(x, "\"items\":[{\"columns\":{\"min\":3,\"max\":3,\"bounded\":true}}]") && !strstr(x, "growColumns"));
    CHECK(x && strstr(x, "\"value\":{\"expression\":{\"wave\"") && !strstr(x, "$(value)"));
    CHECK(y && strstr(y, "\"value\":70") && !strstr(y, "wave"));
    free(x);
    free(y);
    /* A label whose colour is taken away has the label's own. */
    OK(argand_scene_register_pack(scene, text(more)));
    char *memory = expand(scene, "{\"pack\": \"more\", \"component\": \"memory\", \"id\": \"q\"}");
    CHECK(memory && strstr(memory, "{\"op\":\"label\",\"id\":\"q-label\",\"parent\":\"q\",\"text\":\"MEMORY\"}"));
    free(memory);
    /* A part left out takes its item in its box with it: the bar keeps the second. */
    OK(argand_scene_register_pack(scene, text(HEAD("v1", "sized")
        "{\"name\": \"two\", \"title\": \"T\", \"description\": \"D\", \"size\": [20, 2], \"commands\": ["
        " {\"op\": \"box\", \"id\": \"$id\", \"kind\": \"row\", \"items\": [{\"columns\": {\"min\": 4, \"max\": 4, \"bounded\": true}}, {\"columns\": {\"min\": 9, \"max\": 9, \"bounded\": true}}]},"
        " {\"op\": \"label\", \"id\": \"$id-a\", \"parent\": \"$id\", \"text\": \"a\"}, {\"op\": \"label\", \"id\": \"$id-b\", \"parent\": \"$id\", \"text\": \"b\"}]}" END)));
    OK(argand_scene_register_pack(scene, text(HEAD("v2", "fewer") "{\"name\": \"one\", \"title\": \"T\", \"description\": \"D\", \"base\": {\"pack\": \"sized\", \"component\": \"two\"}, \"without\": [\"$id-a\"]}" END)));
    char *one = expand(scene, "{\"pack\": \"fewer\", \"component\": \"one\", \"id\": \"q\"}");
    CHECK(one && strstr(one, "\"items\":[{\"columns\":{\"min\":9,\"max\":9,\"bounded\":true}}]") && !strstr(one, "q-a"));
    free(one);
    argand_scene_destroy(scene);
}

/* place and expand take parts: the last step of the chain. */
static void test_placing_with_parts(void)
{
    ArgandScene *scene = new_scene();
    OK(argand_scene_register_pack(scene, text(gauges)));
    OK(argand_scene_register_pack(scene, text(more)));
    OK(argand_scene_command(scene, text("{\"op\": \"place\", \"pack\": \"more\", \"component\": \"memory\", \"id\": \"m\", \"parts\": {\"$id-bar\": {\"value\": 90}, \"$id-label\": {\"text\": \"RAM\"}}}")));
    char *placed = expand(scene, "{\"pack\": \"more\", \"component\": \"memory\", \"id\": \"m\", \"parts\": {\"$id-bar\": {\"value\": 90}, \"$id-label\": {\"text\": \"RAM\"}}}");
    CHECK(placed && strstr(placed, "\"value\":90") && strstr(placed, "\"text\":\"RAM\"") && !strstr(placed, "MEMORY"));
    free(placed);
    ArgandScene *plain = new_scene();
    OK(argand_scene_register_pack(plain, text(gauges)));
    OK(argand_scene_command(plain, text("{\"op\": \"place\", \"pack\": \"gauges\", \"component\": \"meter\", \"id\": \"m\", \"params\": {\"value\": 90, \"label\": \"RAM\"},"
                                        " \"parts\": {\"$id-bar\": {\"filled\": {\"foreground\": \"$c\"}}, \"$id-label\": {\"foreground\": null}}}")));
    CHECK(frames_differ(scene, plain, (ArgandCellSize){20, 2}) == 0);
    argand_scene_destroy(plain);
    /* A part it does not have is refused by name, and nothing is placed. */
    char *before = help_of(scene);
    CHECK(argand_scene_command(scene, text("{\"op\": \"place\", \"pack\": \"more\", \"component\": \"memory\", \"id\": \"n\", \"parts\": {\"$id-gauge\": {\"value\": 1}}}")) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(strstr(argand_scene_error(scene), "parts.$id-gauge") && strstr(argand_scene_error(scene), "The component has no part of that id"));
    CHECK(argand_scene_command(scene, text("{\"op\": \"place\", \"pack\": \"more\", \"component\": \"memory\", \"id\": \"n\", \"parts\": {\"$id-bar\": {\"id\": \"z\"}}}")) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(strstr(argand_scene_error(scene), "A part keeps its op, its id and its place"));
    CHECK(argand_scene_command(scene, text("{\"op\": \"place\", \"pack\": \"more\", \"component\": \"memory\", \"id\": \"n\", \"parts\": [1]}")) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(!expand(scene, "{\"pack\": \"more\", \"component\": \"memory\", \"id\": \"n\", \"origins\": 1}") && strstr(argand_scene_error(scene), "$.origins"));
    char *after = help_of(scene);
    CHECK(before && after && !strcmp(before, after));
    CHECK(argand_scene_command(scene, text("{\"op\": \"remove\", \"id\": \"n\"}")) != ARGAND_RESULT_OK);
    free(before);
    free(after);
    argand_scene_destroy(scene);
}

static void test_origins(void)
{
    ArgandScene *scene = new_scene();
    OK(argand_scene_register_pack(scene, text(gauges)));
    OK(argand_scene_register_pack(scene, text(more)));
    char *out = expand(scene, "{\"pack\": \"more\", \"component\": \"memory-note\", \"id\": \"m\", \"origins\": true, \"parts\": {\"$id-bar\": {\"value\": 5}}}");
    CHECK(out && strstr(out, "\"origins\":{"));
    CHECK(out && strstr(out, "\"m-bar\":{") && strstr(out, "\"value\":\"here\""));
    CHECK(out && strstr(out, "\"filled.foreground\":\"more/memory\""));
    CHECK(out && strstr(out, "\"maximum\":\"gauges/meter\"") && strstr(out, "\"filled.background\":\"gauges/meter\""));
    CHECK(out && strstr(out, "\"m-note\":{\"text\":\"more/memory-note\",\"foreground\":\"more/memory-note\"}"));
    CHECK(out && strstr(out, "\"m\":{\"kind\":\"gauges/meter\",\"items\":\"more/memory-note\"}"));
    if (failures) fprintf(stderr, "%s\n", out ? out : argand_scene_error(scene));
    free(out);
    argand_scene_destroy(scene);
}

/* A base that comes later, changes, loses a part, or goes. */
static void test_bases_that_move(void)
{
    ArgandScene *scene = new_scene();
    OK(argand_scene_register_pack(scene, text(more)));
    char *help = help_of(scene);
    CHECK(help && strstr(help, "\"waits\":\"Waits for its base, gauges/meter") && strstr(help, "\"base\":\"gauges/meter\""));
    free(help);
    CHECK(argand_scene_command(scene, text("{\"op\": \"place\", \"pack\": \"more\", \"component\": \"memory\", \"id\": \"m\"}")) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(strstr(argand_scene_error(scene), "$.component") && strstr(argand_scene_error(scene), "Waits for its base, gauges/meter"));
    OK(argand_scene_register_pack(scene, text(gauges)));
    OK(argand_scene_command(scene, text("{\"op\": \"place\", \"pack\": \"more\", \"component\": \"memory\", \"id\": \"m\"}")));
    /* The base loses the part the component changes: the new base is taken, the component is broken, the screen stays. */
    OK(argand_scene_register_pack(scene, text(HEAD("v1", "gauges")
        "{\"name\": \"meter\", \"title\": \"Meter\", \"description\": \"Now only a word.\", \"size\": [20, 1], \"params\": {\"label\": {\"default\": \"LOAD\"}, \"value\": {\"default\": 1}},"
        " \"commands\": [{\"op\": \"label\", \"id\": \"$id\", \"text\": \"$(label)\"}]}" END)));
    help = help_of(scene);
    CHECK(help && strstr(help, "\"broken\":") && strstr(help, "The base has no part of that id"));
    free(help);
    CHECK(argand_scene_command(scene, text("{\"op\": \"place\", \"pack\": \"more\", \"component\": \"memory\", \"id\": \"n\"}")) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(strstr(argand_scene_error(scene), "The base has no part of that id"));
    CHECK(argand_scene_command(scene, text("{\"op\": \"label\", \"id\": \"m-label\", \"text\": \"still here\"}")) == ARGAND_RESULT_OK);
    /* Mended again, and gone. */
    OK(argand_scene_register_pack(scene, text(gauges)));
    OK(argand_scene_command(scene, text("{\"op\": \"remove\", \"id\": \"m\"}")));     /* the tree's root holds one element */
    if (argand_scene_command(scene, text("{\"op\": \"place\", \"pack\": \"more\", \"component\": \"bare\", \"id\": \"b\"}"))) { ++failures; fprintf(stderr, "bare: %s\n", argand_scene_error(scene)); }
    OK(argand_scene_unregister_pack(scene, "gauges"));
    help = help_of(scene);
    CHECK(help && strstr(help, "\"waits\":"));
    free(help);
    /* What was placed from it stays. */
    char glyph[8] = "";
    const ArgandFrame *frame;
    ArgandCellView cell;
    CHECK(!argand_scene_render(scene, (ArgandCellSize){20, 2}, &frame) && !argand_frame_cell(frame, (ArgandCellPoint){0, 0}, &cell));
    snprintf(glyph, sizeof glyph, "%.*s", (int)cell.glyph.count, cell.glyph.data);
    CHECK(strcmp(glyph, " ") && glyph[0]);
    argand_scene_destroy(scene);
}

/* Every limit is the scene's to set. */
static void test_limits(void)
{
    ArgandSceneOptions options = {0};
    options.packs.components = 1;
    ArgandScene *scene = scene_with(&options);
    CHECK(argand_scene_register_pack(scene, text(more)) == ARGAND_RESULT_INVALID_ARGUMENT && strstr(argand_scene_error(scene), "1 to 1 components required"));
    argand_scene_destroy(scene);
    options = (ArgandSceneOptions){0};
    options.packs.size = 10;
    scene = scene_with(&options);
    CHECK(argand_scene_register_pack(scene, text(gauges)) == ARGAND_RESULT_INVALID_ARGUMENT && strstr(argand_scene_error(scene), "from 1 to 10"));
    argand_scene_destroy(scene);
    options = (ArgandSceneOptions){0};
    options.packs.document.bytes = 200;
    scene = scene_with(&options);
    CHECK(argand_scene_register_pack(scene, text(gauges)) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_scene_destroy(scene);
    /* Names: 255 bytes when the scene says nothing, and as many as it says. */
    char long_name[401], doc[1400], command[600];
    memset(long_name, 'n', 400);
    long_name[400] = 0;
    long_name[200] = 0;
    snprintf(doc, sizeof doc, HEAD("v1", "%s") "{\"name\": \"%s\", \"title\": \"T\", \"description\": \"D\", \"size\": [8, 1], \"params\": {\"%sA\": {\"default\": \"x\"}},"
             " \"commands\": [{\"op\": \"label\", \"id\": \"$id\", \"text\": \"$(%sA)\"}]}" END, long_name, long_name, long_name, long_name);
    scene = new_scene();
    OK(argand_scene_register_pack(scene, text(doc)));
    snprintf(command, sizeof command, "{\"op\": \"place\", \"pack\": \"%s\", \"component\": \"%s\", \"id\": \"n\"}", long_name, long_name);
    OK(argand_scene_command(scene, text(command)));
    argand_scene_destroy(scene);
    long_name[200] = 'n';
    snprintf(doc, sizeof doc, HEAD("v1", "%s") "{\"name\": \"c\", \"title\": \"T\", \"description\": \"D\", \"size\": [8, 1],"
             " \"commands\": [{\"op\": \"label\", \"id\": \"$id\", \"text\": \"x\"}]}" END, long_name);
    scene = new_scene();
    CHECK(argand_scene_register_pack(scene, text(doc)) == ARGAND_RESULT_INVALID_ARGUMENT && strstr(argand_scene_error(scene), "1 to 255 bytes"));
    argand_scene_destroy(scene);
    options = (ArgandSceneOptions){0};
    options.packs.names = 400;
    scene = scene_with(&options);
    OK(argand_scene_register_pack(scene, text(doc)));
    argand_scene_destroy(scene);
    options.packs.names = 3;
    scene = scene_with(&options);
    CHECK(argand_scene_register_pack(scene, text(gauges)) == ARGAND_RESULT_INVALID_ARGUMENT && strstr(argand_scene_error(scene), "$.name") && strstr(argand_scene_error(scene), "1 to 3 bytes"));
    argand_scene_destroy(scene);
    /* Larger than the stock ones. */
    options = (ArgandSceneOptions){0};
    options.packs.size = 5000;
    scene = scene_with(&options);
    OK(argand_scene_register_pack(scene, text(HEAD("v1", "wide") "{\"name\": \"w\", \"title\": \"W\", \"description\": \"D\", \"size\": [4000, 2],"
                                                 " \"commands\": [{\"op\": \"label\", \"id\": \"$id\", \"text\": \"wide\"}]}" END)));
    argand_scene_destroy(scene);
}

static char *written_pack(ArgandScene *scene, const char *pack)
{
    ArgandJsonWriter *w;
    if (argand_json_writer_create(NULL, 0, &w)) return NULL;
    char *out = NULL;
    if (!argand_scene_pack_write(scene, pack, w)) {
        const ArgandByteView v = argand_json_writer_view(w);
        out = (char *)malloc(v.count + 1);
        if (out) { memcpy(out, v.data, v.count); out[v.count] = 0; }
    }
    argand_json_writer_destroy(w);
    return out;
}

/* A pack put together a component at a time, written, and registered again in another scene. */
static void test_put_remove_write(void)
{
    ArgandScene *scene = new_scene();
    OK(argand_scene_register_pack(scene, text(gauges)));
    /* A pack that is not there is made. */
    OK(argand_scene_pack_put(scene, "mine", text("{\"name\": \"night\", \"title\": \"Night\", \"description\": \"The meter at night.\","
                                                 " \"base\": {\"pack\": \"gauges\", \"component\": \"meter\"}, \"params\": {\"label\": {\"default\": \"NIGHT\"}}}")));
    OK(argand_scene_pack_put(scene, "mine", text("{\"name\": \"word\", \"title\": \"Word\", \"description\": \"A word.\", \"size\": [8, 1],"
                                                 " \"commands\": [{\"op\": \"label\", \"id\": \"$id\", \"text\": \"hello\"}]}")));
    OK(argand_scene_command(scene, text("{\"op\": \"place\", \"pack\": \"mine\", \"component\": \"night\", \"id\": \"n\"}")));
    /* In place of one of the same name, where it was. */
    OK(argand_scene_pack_put(scene, "mine", text("{\"name\": \"night\", \"title\": \"Night\", \"description\": \"Later.\","
                                                 " \"base\": {\"pack\": \"gauges\", \"component\": \"meter\"}, \"params\": {\"label\": {\"default\": \"LATE\"}}}")));
    char *doc = written_pack(scene, "mine");
    CHECK(doc && strstr(doc, "\"argand.pack.v2\"") && strstr(doc, "LATE") && !strstr(doc, "NIGHT\"") && strstr(doc, "LATE") < strstr(doc, "hello"));
    /* A refusal changes nothing. */
    char *before = help_of(scene);
    CHECK(argand_scene_pack_put(scene, "mine", text("{\"name\": \"bad\", \"title\": \"B\", \"description\": \"D\", \"base\": {\"pack\": \"gauges\", \"component\": \"meter\"},"
                                                    " \"parts\": {\"$id-nothing\": {\"text\": \"x\"}}}")) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(strstr(argand_scene_error(scene), "The base has no part of that id"));
    CHECK(argand_scene_pack_put(scene, "mine", text("[1]")) == ARGAND_RESULT_INVALID_ARGUMENT && strstr(argand_scene_error(scene), "$.name"));
    CHECK(argand_scene_pack_put(scene, "Bad Name", text("{\"name\": \"w\", \"title\": \"W\", \"description\": \"D\", \"size\": [8, 1],"
                                                        " \"commands\": [{\"op\": \"label\", \"id\": \"$id\", \"text\": \"x\"}]}")) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_scene_pack_put(scene, "mine", text("{")) == ARGAND_RESULT_INVALID_ARGUMENT);
    char *after = help_of(scene);
    CHECK(before && after && !strcmp(before, after));
    free(before);
    free(after);
    /* Written, it registers as it was in another scene. */
    ArgandScene *other = new_scene();
    OK(argand_scene_register_pack(other, text(gauges)));
    OK(argand_scene_register_pack(other, text(doc)));
    char *again = written_pack(other, "mine");
    CHECK(again && !strcmp(again, doc));
    free(again);
    argand_scene_destroy(other);
    free(doc);
    /* Taken out one at a time: the last takes the pack with it. */
    OK(argand_scene_pack_remove(scene, "mine", "night"));
    CHECK(argand_scene_command(scene, text("{\"op\": \"place\", \"pack\": \"mine\", \"component\": \"night\", \"id\": \"m\"}")) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_scene_pack_remove(scene, "mine", "night") == ARGAND_RESULT_INVALID_ARGUMENT && strstr(argand_scene_error(scene), "no component of that name"));
    CHECK(argand_scene_pack_remove(scene, "nobody", "night") == ARGAND_RESULT_INVALID_ARGUMENT && strstr(argand_scene_error(scene), "No pack"));
    OK(argand_scene_pack_remove(scene, "mine", "word"));
    CHECK(!written_pack(scene, "mine") && strstr(argand_scene_error(scene), "No pack"));
    CHECK(argand_scene_pack_put(NULL, "mine", text("{}")) == ARGAND_RESULT_INVALID_ARGUMENT && argand_scene_pack_write(scene, "gauges", NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* What was placed stays. */
    char glyph[8] = "";
    const ArgandFrame *frame;
    ArgandCellView cell;
    CHECK(!argand_scene_render(scene, (ArgandCellSize){20, 2}, &frame) && !argand_frame_cell(frame, (ArgandCellPoint){0, 0}, &cell));
    snprintf(glyph, sizeof glyph, "%.*s", (int)cell.glyph.count, cell.glyph.data);
    CHECK(!strcmp(glyph, "N"));
    /* Not inside a transaction. */
    OK(argand_scene_command(scene, text("{\"op\": \"label\", \"id\": \"n-label\", \"text\": \"still\"}")));
    argand_scene_destroy(scene);
}

static char *made_from(ArgandScene *scene, const char *request)
{
    ArgandJsonWriter *w;
    if (argand_json_writer_create(NULL, 0, &w)) return NULL;
    char *out = NULL;
    if (!argand_scene_make_component(scene, text(request), w)) {
        const ArgandByteView v = argand_json_writer_view(w);
        out = (char *)malloc(v.count + 1);
        if (out) { memcpy(out, v.data, v.count); out[v.count] = 0; }
    }
    argand_json_writer_destroy(w);
    return out;
}

/* What is on a screen, made into a component, put into a pack and placed in another scene, draws the same. */
static void test_made_from_the_screen(void)
{
    ArgandScene *scene = new_scene();
    OK(argand_scene_register_pack(scene, text(gauges)));
    OK(argand_scene_command(scene, text("{\"op\": \"place\", \"pack\": \"gauges\", \"component\": \"meter\", \"id\": \"m\", \"palette\": \"ember\", \"params\": {\"label\": \"RAM\", \"value\": 66}}")));
    const ArgandFrame *frame;
    CHECK(!argand_scene_render(scene, (ArgandCellSize){20, 2}, &frame));
    char *c = made_from(scene, "{\"element\": \"m\", \"name\": \"ram\", \"palette\": \"ember\", \"params\": {\"word\": {\"part\": \"$id-label\", \"field\": \"text\", \"help\": \"The word.\"}}}");
    if (!c) { ++failures; fprintf(stderr, "make: %s\n", argand_scene_error(scene)); }
    CHECK(c && strstr(c, "\"size\":[20,2]") && strstr(c, "\"$id-label\"") && strstr(c, "\"$(word)\"") && strstr(c, "\"word\":{\"default\":\"RAM\",\"help\":\"The word.\"}"));
    CHECK(c && strstr(c, "\"$bright\"") && strstr(c, "\"$a\"") && !strstr(c, "\"parent\":null"));
    ArgandScene *other = new_scene();
    if (c) OK(argand_scene_pack_put(other, "mine", text(c)));
    OK(argand_scene_command(other, text("{\"op\": \"place\", \"pack\": \"mine\", \"component\": \"ram\", \"id\": \"x\", \"palette\": \"ember\"}")));
    CHECK(frames_differ(scene, other, (ArgandCellSize){20, 2}) == 0);
    /* In another palette it takes that palette's roles. */
    OK(argand_scene_command(other, text("[{\"op\": \"reset\"}, {\"op\": \"place\", \"pack\": \"mine\", \"component\": \"ram\", \"id\": \"x\", \"palette\": \"frost\"}]")));
    CHECK(frames_differ(scene, other, (ArgandCellSize){20, 2}) > 0);
    argand_scene_destroy(other);
    free(c);
    /* Made against the base it came from: only what differs. */
    OK(argand_scene_command(scene, text("[{\"op\": \"reset\"}, {\"op\": \"place\", \"pack\": \"gauges\", \"component\": \"meter\", \"id\": \"m\", \"palette\": \"ember\"}]")));
    CHECK(!argand_scene_render(scene, (ArgandCellSize){20, 2}, &frame));
    char *same = made_from(scene, "{\"element\": \"m\", \"name\": \"same\", \"palette\": \"ember\", \"base\": {\"pack\": \"gauges\", \"component\": \"meter\"}}");
    CHECK(same && strstr(same, "\"base\":{\"pack\":\"gauges\",\"component\":\"meter\"}") && !strstr(same, "\"parts\"") && !strstr(same, "\"commands\"") && !strstr(same, "\"without\""));
    if (failures) fprintf(stderr, "%s\n", same ? same : argand_scene_error(scene));
    free(same);
    char hex[8], deep[8];
    const ArgandRgba e = role("ember", ARGAND_PAGE_E), d = role("ember", ARGAND_PAGE_DEEP);
    snprintf(hex, sizeof hex, "#%02x%02x%02x", e.red, e.green, e.blue);
    snprintf(deep, sizeof deep, "#%02x%02x%02x", d.red, d.green, d.blue);
    char command[400];
    /* A field set on the screen is set whole, as everywhere in a scene: the background is given again. */
    snprintf(command, sizeof command, "[{\"op\": \"progress\", \"id\": \"m-bar\", \"filled\": {\"foreground\": \"%s\", \"background\": \"%s\"}}, {\"op\": \"remove\", \"id\": \"m-label\"},"
             " {\"op\": \"label\", \"id\": \"m-note\", \"parent\": \"m\", \"text\": \"$note\"}]", hex, deep);
    OK(argand_scene_command(scene, text(command)));
    CHECK(!argand_scene_render(scene, (ArgandCellSize){20, 2}, &frame));
    char *diff = made_from(scene, "{\"element\": \"m\", \"name\": \"changed\", \"palette\": \"ember\", \"base\": {\"pack\": \"gauges\", \"component\": \"meter\"}}");
    CHECK(diff && strstr(diff, "\"parts\":{\"$id-bar\":{\"filled\":{\"foreground\":\"$e\"}}}"));
    CHECK(diff && strstr(diff, "\"without\":[\"$id-label\"]") && strstr(diff, "\"commands\":[{\"op\":\"label\",\"id\":\"$id-note\",\"parent\":\"$id\",\"text\":\"$$note\"}]"));
    if (failures) fprintf(stderr, "%s\n", diff ? diff : argand_scene_error(scene));
    /* Put beside its base, it draws what the screen draws. */
    other = new_scene();
    OK(argand_scene_register_pack(other, text(gauges)));
    if (diff) OK(argand_scene_pack_put(other, "mine", text(diff)));
    OK(argand_scene_command(other, text("{\"op\": \"place\", \"pack\": \"mine\", \"component\": \"changed\", \"id\": \"m\", \"palette\": \"ember\"}")));
    CHECK(frames_differ(scene, other, (ArgandCellSize){20, 2}) == 0);
    argand_scene_destroy(other);
    free(diff);
    /* Refusals, which change nothing. */
    CHECK(!made_from(scene, "{\"element\": \"nobody\", \"name\": \"x\"}") && strstr(argand_scene_error(scene), "$.element"));
    CHECK(!made_from(scene, "{\"element\": \"m\", \"name\": \"Not A Name\"}") && strstr(argand_scene_error(scene), "$.name"));
    CHECK(!made_from(scene, "{\"element\": \"m\", \"name\": \"x\", \"params\": {\"p\": {\"part\": \"$id-gone\", \"field\": \"text\"}}}") && strstr(argand_scene_error(scene), "part:"));
    CHECK(!made_from(scene, "{\"element\": \"m\", \"name\": \"x\", \"params\": {\"p\": {\"part\": \"$id-bar\", \"field\": \"nothing\"}}}") && strstr(argand_scene_error(scene), "field:"));
    CHECK(!made_from(scene, "{\"element\": \"m\", \"name\": \"x\", \"base\": {\"pack\": \"gauges\", \"component\": \"nothing\"}}") && strstr(argand_scene_error(scene), "$.base"));
    CHECK(!made_from(scene, "{\"element\": \"m\", \"name\": \"x\", \"palette\": \"plaid\"}") && strstr(argand_scene_error(scene), "$.palette"));
    CHECK(!made_from(scene, "{\"element\": \"m\", \"name\": \"x\", \"extra\": 1}") && strstr(argand_scene_error(scene), "$.extra"));
    argand_scene_destroy(scene);
}

int main(void)
{
    test_same_as_by_hand();
    test_chains();
    test_refusals();
    test_merging();
    test_placing_with_parts();
    test_origins();
    test_bases_that_move();
    test_limits();
    test_put_remove_write();
    test_made_from_the_screen();
    if (failures) fprintf(stderr, "%d failures\n", failures);
    else puts("scene_pack_base: ok");
    return failures != 0;
}
