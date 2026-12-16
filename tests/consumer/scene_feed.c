/* Live data described as data (<argand/scene_feed.h>): every source
 * writes what it should, a pinned clock reads the same everywhere, time
 * going back starts over, and malformed lists are refused. */
#include <argand/json.h>
#include <argand/scene_feed.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (0)

static ArgandByteView view(const char *text) { return (ArgandByteView){text, strlen(text)}; }

static ArgandScene *scene_with(const char *steps)
{
    ArgandScene *scene = NULL;
    if (argand_scene_create(NULL, NULL, &scene) || argand_scene_register_stock(scene) || argand_scene_command(scene, view(steps))) {
        fprintf(stderr, "scene: %s\n", scene ? argand_scene_error(scene) : "not created");
        exit(1);
    }
    return scene;
}

/* The scene's info as text, for looking up what a feed wrote. */
static char *info(ArgandScene *scene)
{
    ArgandJsonWriter *writer = NULL;
    if (argand_json_writer_create(NULL, 0, &writer) || argand_scene_info(scene, writer)) exit(1);
    const ArgandByteView text = argand_json_writer_view(writer);
    char *copy = malloc(text.count + 1);
    memcpy(copy, text.data, text.count);
    copy[text.count] = 0;
    argand_json_writer_destroy(writer);
    return copy;
}

static bool shows(ArgandScene *scene, const char *needle)
{
    char *text = info(scene);
    const bool found = strstr(text, needle) != NULL;
    if (!found) fprintf(stderr, "info lacks %s\n", needle);
    free(text);
    return found;
}

static bool refused(const char *json)
{
    ArgandSceneFeeds *feeds = (ArgandSceneFeeds *)1;
    const ArgandResult r = argand_scene_feeds_create(NULL, view(json), NULL, &feeds);
    if (r == ARGAND_RESULT_OK) argand_scene_feeds_destroy(feeds);
    if (r == ARGAND_RESULT_OK) fprintf(stderr, "accepted: %s\n", json);
    return r == ARGAND_RESULT_INVALID_ARGUMENT && feeds == NULL;
}

static void refusals(void)
{
    ArgandSceneFeeds *feeds = NULL;
    CHECK(argand_scene_feeds_create(NULL, view("[]"), NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_scene_feeds_create(NULL, (ArgandByteView){NULL, 3}, NULL, &feeds) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(refused(""));
    CHECK(refused("[{"));
    CHECK(refused("{}"));
    CHECK(refused("[3]"));
    CHECK(refused("[{\"op\":\"label\",\"id\":\"a\",\"field\":\"text\"}]"));                       /* no source */
    CHECK(refused("[{\"op\":\"label\",\"id\":\"a\",\"field\":\"text\",\"source\":\"weather\"}]"));  /* unknown */
    CHECK(refused("[{\"id\":\"a\",\"field\":\"text\",\"source\":\"walk\"}]"));                    /* no op */
    CHECK(refused("[{\"op\":\"label\",\"field\":\"text\",\"source\":\"walk\"}]"));                /* no id */
    CHECK(refused("[{\"op\":\"label\",\"id\":\"a\",\"source\":\"walk\"}]"));                      /* no field */
    CHECK(refused("[{\"op\":\"label\",\"id\":7,\"field\":\"text\",\"source\":\"walk\"}]"));
    CHECK(refused("[{\"op\":\"label\",\"id\":\"a\",\"field\":\"text\",\"source\":\"cycle\",\"lines\":[\"x\",4]}]"));
    CHECK(refused("[{\"op\":\"label\",\"id\":\"a\",\"field\":\"text\",\"source\":\"cycle\",\"lines\":\"x\"}]"));
    CHECK(refused("[{\"op\":\"label\",\"id\":\"a\",\"field\":\"text\",\"source\":\"walk\",\"min\":\"0\"}]"));
    CHECK(refused("[{\"op\":\"label\",\"id\":\"a\",\"field\":\"text\",\"source\":\"walk\",\"round\":1}]"));
    CHECK(refused("[{\"op\":\"label\",\"id\":\"a\",\"field\":\"text\",\"source\":\"walk\",\"seed\":-1}]"));
    CHECK(refused("[{\"op\":\"label\",\"id\":\"a\",\"field\":\"text\",\"source\":\"walk\",\"intervalUs\":-5}]"));
    CHECK(refused("[{\"op\":\"label\",\"id\":\"a\",\"field\":\"text\",\"source\":\"walk\",\"restart\":\"changed\"}]"));
    CHECK(refused("[{\"op\":\"label\",\"id\":\"a\",\"field\":\"text\",\"source\":\"walk\",\"restart\":1}]"));
    /* Thirty-three lines, and a line of 600 bytes. */
    char text[2048];
    int n = snprintf(text, sizeof text, "[{\"op\":\"label\",\"id\":\"a\",\"field\":\"text\",\"source\":\"cycle\",\"lines\":[");
    for (int k = 0; k < 33; ++k) n += snprintf(text + n, sizeof text - (size_t)n, "%s\"%d\"", k ? "," : "", k);
    snprintf(text + n, sizeof text - (size_t)n, "]}]");
    CHECK(refused(text));
    n = snprintf(text, sizeof text, "[{\"op\":\"label\",\"id\":\"a\",\"field\":\"text\",\"source\":\"cycle\",\"lines\":[\"");
    for (int k = 0; k < 600; ++k) text[n++] = 'x';
    snprintf(text + n, sizeof text - (size_t)n, "\"]}]");
    CHECK(refused(text));
    /* Thirty-two lines of 511 bytes are taken. */
    static char big[40000];
    n = snprintf(big, sizeof big, "[{\"op\":\"label\",\"id\":\"a\",\"field\":\"text\",\"source\":\"cycle\",\"lines\":[");
    for (int k = 0; k < 32; ++k) {
        n += snprintf(big + n, sizeof big - (size_t)n, "%s\"", k ? "," : "");
        for (int c = 0; c < 511; ++c) big[n++] = 'y';
        big[n++] = '"';
    }
    snprintf(big + n, sizeof big - (size_t)n, "]}]");
    CHECK(argand_scene_feeds_create(NULL, view(big), NULL, &feeds) == ARGAND_RESULT_OK && argand_scene_feeds_count(feeds) == 1);
    argand_scene_feeds_destroy(feeds);
    CHECK(argand_scene_feeds_run(NULL, NULL, 0) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_scene_feeds_count(NULL) == 0 && !strcmp(argand_scene_feeds_error(NULL), ""));
    argand_scene_feeds_destroy(NULL);
}

static void sources(void)
{
    ArgandScene *scene = scene_with("[{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\"},"
                                    "{\"op\":\"label\",\"id\":\"clock\",\"parent\":\"root\",\"text\":\"-\"},"
                                    "{\"op\":\"label\",\"id\":\"turn\",\"parent\":\"root\",\"text\":\"-\"},"
                                    "{\"op\":\"progress\",\"id\":\"cpu\",\"parent\":\"root\",\"value\":0,\"maximum\":100},"
                                    "{\"op\":\"progress\",\"id\":\"count\",\"parent\":\"root\",\"value\":0,\"maximum\":100}]");
    /* 2000-02-29 00:00:00 UTC, a Tuesday. */
    const ArgandSceneFeedOptions pinned = {.wall_seconds = 951782400};
    ArgandSceneFeeds *feeds = NULL;
    const char *list =
        "[{\"op\":\"label\",\"id\":\"clock\",\"field\":\"text\",\"source\":\"clock\",\"format\":\"%Y-%m-%d %H:%M:%S %a %j\",\"intervalUs\":1000000},"
        " {\"op\":\"label\",\"id\":\"turn\",\"field\":\"text\",\"source\":\"cycle\",\"lines\":[\"one\",\"two\",\"three\"],\"intervalUs\":250000},"
        " {\"op\":\"progress\",\"id\":\"cpu\",\"field\":\"value\",\"source\":\"walk\",\"min\":20,\"max\":80,\"step\":5,\"round\":true},"
        " {\"op\":\"progress\",\"id\":\"count\",\"field\":\"value\",\"source\":\"counter\",\"min\":0,\"max\":30,\"step\":10,\"intervalUs\":100000}]";
    CHECK(argand_scene_feeds_create(NULL, view(list), &pinned, &feeds) == ARGAND_RESULT_OK);
    CHECK(argand_scene_feeds_count(feeds) == 4);
    CHECK(argand_scene_feeds_run(feeds, scene, 0) == ARGAND_RESULT_OK && !strcmp(argand_scene_feeds_error(feeds), ""));
    CHECK(shows(scene, "\"text\":\"2000-02-29 00:00:00 Tue 060\""));
    CHECK(shows(scene, "\"text\":\"one\""));
    CHECK(shows(scene, "\"value\":50"));             /* a walk starts in the middle */
    CHECK(argand_scene_feeds_run(feeds, scene, 260000) == ARGAND_RESULT_OK);
    CHECK(shows(scene, "\"text\":\"two\""));
    CHECK(shows(scene, "\"text\":\"2000-02-29 00:00:00 Tue 060\""));  /* not due yet */
    /* An hour, two minutes and three seconds on. */
    CHECK(argand_scene_feeds_run(feeds, scene, 3723000000) == ARGAND_RESULT_OK);
    CHECK(shows(scene, "\"text\":\"2000-02-29 01:02:03 Tue 060\""));
    CHECK(shows(scene, "\"text\":\"three\""));
    /* A day and a half on: 1 March. */
    CHECK(argand_scene_feeds_run(feeds, scene, (ArgandTimeUs)129600 * 1000000) == ARGAND_RESULT_OK);
    CHECK(shows(scene, "\"text\":\"2000-03-01 12:00:00 Wed 061\""));
    /* A zone an hour behind UTC. */
    {
        const ArgandSceneFeedOptions west = {.wall_seconds = 951782400, .utc_offset_seconds = -3600};
        ArgandSceneFeeds *zoned = NULL;
        CHECK(argand_scene_feeds_create(NULL, view("[{\"op\":\"label\",\"id\":\"turn\",\"field\":\"text\",\"source\":\"clock\",\"format\":\"%Y-%m-%d %H:%M %a %j\"}]"),
                                        &west, &zoned) == ARGAND_RESULT_OK);
        CHECK(argand_scene_feeds_run(zoned, scene, 0) == ARGAND_RESULT_OK);
        CHECK(shows(scene, "\"text\":\"2000-02-28 23:00 Mon 059\""));
        argand_scene_feeds_destroy(zoned);
        /* No options: midnight, 1 January 1970, plus the scene's time. */
        CHECK(argand_scene_feeds_create(NULL, view("[{\"op\":\"label\",\"id\":\"turn\",\"field\":\"text\",\"source\":\"clock\",\"format\":\"%Y-%m-%d %H:%M:%S\"}]"),
                                        NULL, &zoned) == ARGAND_RESULT_OK);
        CHECK(argand_scene_feeds_run(zoned, scene, 61000000) == ARGAND_RESULT_OK);
        CHECK(shows(scene, "\"text\":\"1970-01-01 00:01:01\""));
        argand_scene_feeds_destroy(zoned);
    }
    /* Time going back starts every source over. */
    CHECK(argand_scene_feeds_run(feeds, scene, 0) == ARGAND_RESULT_OK);
    CHECK(shows(scene, "\"text\":\"one\""));
    CHECK(shows(scene, "\"value\":50"));
    CHECK(shows(scene, "\"text\":\"2000-02-29 00:00:00 Tue 060\""));
    argand_scene_feeds_destroy(feeds);

    /* The same list, seeded the same way, makes the same walk. */
    char first[64] = "", second[64] = "";
    for (int pass = 0; pass < 2; ++pass) {
        ArgandScene *again = scene_with("[{\"op\":\"progress\",\"id\":\"cpu\",\"value\":0,\"maximum\":100}]");
        CHECK(argand_scene_feeds_create(NULL, view("[{\"op\":\"progress\",\"id\":\"cpu\",\"field\":\"value\",\"source\":\"walk\",\"min\":0,\"max\":100,\"step\":20,\"round\":true,\"intervalUs\":100000}]"),
                                        NULL, &feeds) == ARGAND_RESULT_OK);
        for (ArgandTimeUs t = 0; t <= 1000000; t += 100000) CHECK(argand_scene_feeds_run(feeds, again, t) == ARGAND_RESULT_OK);
        char *text = info(again), *at = strstr(text, "\"value\":");
        CHECK(at != NULL);
        if (at) snprintf(pass ? second : first, sizeof first, "%.20s", at);
        free(text);
        argand_scene_feeds_destroy(feeds);
        argand_scene_destroy(again);
    }
    CHECK(first[0] && !strcmp(first, second) && strcmp(first, "\"value\":50"));

    /* A refused write names its element and field; the rest still run. */
    CHECK(argand_scene_feeds_create(NULL, view("[{\"op\":\"label\",\"id\":\"turn\",\"field\":\"text\",\"source\":\"counter\"},"
                                               " {\"op\":\"label\",\"id\":\"clock\",\"field\":\"text\",\"source\":\"cycle\",\"lines\":[\"after\"]}]"),
                                    NULL, &feeds) == ARGAND_RESULT_OK);
    CHECK(argand_scene_feeds_run(feeds, scene, 5000000) != ARGAND_RESULT_OK);
    CHECK(!strncmp(argand_scene_feeds_error(feeds), "turn.text: ", 11));
    CHECK(shows(scene, "\"text\":\"after\""));
    argand_scene_feeds_destroy(feeds);
    argand_scene_destroy(scene);
}

/* series, bars, log (filtered by typed text) and messages write what their elements take. */
static void lists(void)
{
    ArgandScene *scene = scene_with("[{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\"},"
                                    "{\"op\":\"editor\",\"id\":\"filter\",\"parent\":\"root\",\"text\":\"\"},"
                                    "{\"op\":\"plot\",\"id\":\"line\",\"parent\":\"root\",\"kind\":\"line\",\"autoX\":true,\"autoY\":true,\"data\":[{\"x\":0,\"y\":1},{\"x\":1,\"y\":2}]},"
                                    "{\"op\":\"plot\",\"id\":\"bars\",\"parent\":\"root\",\"kind\":\"bars\",\"autoY\":true,\"data\":[{\"y\":1}]},"
                                    "{\"op\":\"choice\",\"id\":\"log\",\"parent\":\"root\",\"kind\":\"list\",\"entries\":[{\"label\":\"-\"}],\"selected\":0},"
                                    "{\"op\":\"status-area\",\"id\":\"notes\",\"parent\":\"root\",\"messages\":[]},"
                                    "{\"op\":\"text-effect\",\"id\":\"title\",\"parent\":\"root\",\"text\":\"-\"}]");
    ArgandSceneFeeds *feeds = NULL;
    CHECK(argand_scene_feeds_create(NULL, view(
        "[{\"op\":\"plot\",\"id\":\"line\",\"field\":\"data\",\"source\":\"series\",\"min\":18,\"max\":90,\"step\":9.5,\"count\":5,\"intervalUs\":300000,\"seed\":5},"
        " {\"op\":\"plot\",\"id\":\"bars\",\"field\":\"data\",\"source\":\"bars\",\"min\":2,\"max\":10,\"step\":1.5,\"count\":3,\"intervalUs\":300000,\"colors\":[\"#3a7d9c\",\"#59b8b0\"]},"
        " {\"op\":\"choice\",\"id\":\"log\",\"field\":\"entries\",\"source\":\"log\",\"min\":3,\"max\":480,\"count\":4,\"intervalUs\":300000,\"seed\":21,\"from\":\"filter\","
        "  \"lines\":[\"GET /api/orders/# 200\",\"POST /api/cart 201\"]},"
        " {\"op\":\"status-area\",\"id\":\"notes\",\"field\":\"messages\",\"source\":\"messages\",\"min\":2,\"max\":48,\"intervalUs\":300000,\"mode\":\"pop\",\"lines\":[\"deploy # finished\"]},"
        " {\"op\":\"text-effect\",\"id\":\"title\",\"field\":\"text\",\"source\":\"cycle\",\"lines\":[\"one\",\"two\"],\"intervalUs\":300000,\"restart\":true}]"),
        NULL, &feeds) == ARGAND_RESULT_OK);
    for (ArgandTimeUs t = 0; t <= 900000; t += 300000)
        if (argand_scene_feeds_run(feeds, scene, t) != ARGAND_RESULT_OK) { fprintf(stderr, "%s\n", argand_scene_feeds_error(feeds)); ++failures; }
    char *text = info(scene);
    CHECK(strstr(text, "\"x\":3") && strstr(text, "\"x\":7"));      /* the series moved on three points */
    CHECK(strstr(text, "\"color\":\"#3a7d9c\"") && strstr(text, "\"color\":\"#59b8b0\""));
    CHECK(strstr(text, "\"label\":\"GET /api/orders/") || strstr(text, "\"label\":\"POST /api/cart 201\""));
    CHECK(strstr(text, "deploy ") && strstr(text, "\"mode\":\"pop\"") && strstr(text, "\"durationUs\":270000"));
    CHECK(strstr(text, "\"startUs\":900000"));
    free(text);
    /* Typed into the filter, only matching lines remain. */
    /* What a person typed into the filter: its saved state, put back through a snapshot. */
    {
        ArgandJsonWriter *writer = NULL;
        CHECK(argand_json_writer_create(NULL, 0, &writer) == ARGAND_RESULT_OK && argand_scene_snapshot(scene, writer) == ARGAND_RESULT_OK);
        const ArgandByteView snap = argand_json_writer_view(writer);
        static char typed[1 << 16];
        const char *empty = "\"filter\":{\"text\":\"\"";
        const char *at = snap.count < sizeof typed - 8 ? strstr(snap.data, empty) : NULL;
        CHECK(at != NULL);
        if (at) {
            const size_t head = (size_t)(at - snap.data) + strlen(empty) - 1;
            memcpy(typed, snap.data, head);
            memcpy(typed + head, "post", 4);
            memcpy(typed + head + 4, snap.data + head, snap.count - head);
            CHECK(argand_scene_restore(scene, (ArgandByteView){typed, snap.count + 4}) == ARGAND_RESULT_OK);
        }
        argand_json_writer_destroy(writer);
    }
    CHECK(argand_scene_feeds_run(feeds, scene, 1200000) == ARGAND_RESULT_OK);
    text = info(scene);
    const char *entries = strstr(text, "\"entries\":[");
    CHECK(entries && strstr(entries, "POST /api/cart 201") && !strstr(entries, "GET /api/orders/"));
    free(text);
    argand_scene_feeds_destroy(feeds);
    argand_scene_destroy(scene);
}

/* follow reads what the person chose: a checkbox's state picks a line, and a
 * line that reads as a boolean or a number is written as one. */
/* How many of the title's letters have arrived: they are drawn at full opacity. */
static int letters(ArgandScene *scene)
{
    const ArgandFrame *frame;
    int n = 0;
    if (argand_scene_render(scene, (ArgandCellSize){24, 3}, &frame) != ARGAND_RESULT_OK) exit(1);
    for (int32_t x = 0; x < 24; ++x) {
        ArgandCellView c;
        CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, 0}, &c) == ARGAND_RESULT_OK);
        n += c.glyph.count && c.glyph.data[0] != ' ' && c.style.foreground.alpha == 255;
    }
    return n;
}

/* A line read every 100 ms that changes at one second, in a title that takes
 * 400 ms to arrive: how many letters show at each tenth of a second. */
static void arrivals(const char *restart, int shown[21])
{
    ArgandScene *scene = scene_with("[{\"op\":\"panel\",\"id\":\"root\",\"fill\":\"#101319\"},"
                                    "{\"op\":\"text-effect\",\"id\":\"title\",\"parent\":\"root\",\"text\":\"\",\"foreground\":\"#ffffff\",\"frameUs\":16000,"
                                    "\"effect\":{\"durationUs\":400000,\"visibility\":\"reveal\"}}]");
    char list[400];
    snprintf(list, sizeof list, "[{\"op\":\"text-effect\",\"id\":\"title\",\"field\":\"text\",\"source\":\"clock\",\"format\":\"minute-%%M\","
             "\"intervalUs\":100000%s%s}]", restart ? ",\"restart\":" : "", restart ? restart : "");
    ArgandSceneFeeds *feeds = NULL;
    const ArgandSceneFeedOptions late = {.wall_seconds = 59};
    CHECK(argand_scene_feeds_create(NULL, view(list), &late, &feeds) == ARGAND_RESULT_OK);
    for (int k = 0; feeds && k <= 20; ++k) {
        CHECK(argand_scene_feeds_run(feeds, scene, (ArgandTimeUs)k * 100000) == ARGAND_RESULT_OK);
        CHECK(argand_scene_advance(scene, (ArgandTimeUs)k * 100000 + 99999, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
        shown[k] = letters(scene);
    }
    argand_scene_feeds_destroy(feeds);
    argand_scene_destroy(scene);
}

static void restarts(void)
{
    int every[21] = {0}, change[21] = {0}, never[21] = {0};
    arrivals("true", every);
    arrivals("\"change\"", change);
    arrivals(NULL, never);
    for (int k = 0; k <= 20; ++k) {
        CHECK(every[k] == 0);                                    /* true: begun again at every write, it never arrives */
        CHECK(never[k] == (k < 3 ? 0 : 9));                      /* absent: once, and the new minute is simply there */
        CHECK(change[k] == (k % 10 < 3 && k < 20 ? 0 : 9));      /* change: once for minute 00, and once for minute 01 */
    }

    /* An element that is not there yet: its effect starts when it has come. */
    ArgandScene *scene = scene_with("{\"op\":\"panel\",\"id\":\"root\",\"fill\":\"#101319\"}");
    ArgandSceneFeeds *feeds = NULL;
    CHECK(argand_scene_feeds_create(NULL, view("[{\"op\":\"text-effect\",\"id\":\"title\",\"field\":\"text\",\"source\":\"cycle\",\"lines\":[\"one\"],"
                                               "\"intervalUs\":100000,\"restart\":\"change\"}]"), NULL, &feeds) == ARGAND_RESULT_OK);
    CHECK(argand_scene_feeds_run(feeds, scene, 0) != ARGAND_RESULT_OK);
    CHECK(argand_scene_command(scene, view("{\"op\":\"text-effect\",\"id\":\"title\",\"parent\":\"root\",\"text\":\"-\"}")) == ARGAND_RESULT_OK);
    CHECK(argand_scene_feeds_run(feeds, scene, 100000) == ARGAND_RESULT_OK && shows(scene, "\"startUs\":100000"));
    CHECK(argand_scene_feeds_run(feeds, scene, 200000) == ARGAND_RESULT_OK && shows(scene, "\"startUs\":100000"));
    argand_scene_feeds_destroy(feeds);
    argand_scene_destroy(scene);
}

static void follow(void)
{
    ArgandScene *scene = scene_with("[{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\"},"
                                    "{\"op\":\"checkbox\",\"id\":\"terms\",\"parent\":\"root\",\"label\":\"I accept\",\"checked\":false},"
                                    "{\"op\":\"label\",\"id\":\"hint\",\"parent\":\"root\",\"text\":\"-\"},"
                                    "{\"op\":\"button\",\"id\":\"send\",\"parent\":\"root\",\"label\":\"Send\"}]");
    ArgandSceneFeeds *feeds = NULL;
    CHECK(argand_scene_feeds_create(NULL, view("[{\"op\":\"label\",\"id\":\"hint\",\"field\":\"text\",\"source\":\"follow\",\"from\":\"terms\",\"lines\":[\"Accept first.\",\"Ready.\"],\"intervalUs\":100000},"
                                               " {\"op\":\"button\",\"id\":\"send\",\"field\":\"enabled\",\"source\":\"follow\",\"from\":\"terms\",\"lines\":[\"false\",\"true\"],\"intervalUs\":100000}]"),
                                    NULL, &feeds) == ARGAND_RESULT_OK);
    CHECK(argand_scene_feeds_run(feeds, scene, 0) == ARGAND_RESULT_OK);
    CHECK(shows(scene, "\"text\":\"Accept first.\""));
    CHECK(shows(scene, "\"enabled\":false"));
    CHECK(argand_scene_command(scene, view("{\"op\":\"checkbox\",\"id\":\"terms\",\"checked\":true}")) == ARGAND_RESULT_OK);
    CHECK(argand_scene_feeds_run(feeds, scene, 100000) == ARGAND_RESULT_OK);
    CHECK(shows(scene, "\"text\":\"Ready.\""));
    CHECK(shows(scene, "\"enabled\":true"));
    argand_scene_feeds_destroy(feeds);
    argand_scene_destroy(scene);
}

/* The three stock formulas are registered with the stock vocabulary. */
static void formulas(void)
{
    ArgandScene *scene = scene_with("[]");
    ArgandJsonWriter *writer = NULL;
    CHECK(argand_json_writer_create(NULL, 0, &writer) == ARGAND_RESULT_OK && argand_scene_help(scene, writer) == ARGAND_RESULT_OK);
    const ArgandByteView help = argand_json_writer_view(writer);
    char *text = malloc(help.count + 1);
    memcpy(text, help.data, help.count);
    text[help.count] = 0;
    CHECK(strstr(text, "\"argand-weave\"") && strstr(text, "\"argand-sway\"") && strstr(text, "\"argand-tide\""));
    free(text);
    argand_json_writer_destroy(writer);
    CHECK(argand_scene_command(scene, view("[{\"op\":\"content\",\"id\":\"w\",\"provider\":\"argand-weave\"}]")) == ARGAND_RESULT_OK);
    CHECK(argand_scene_advance(scene, 1500000, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    const ArgandFrame *frame = NULL;
    CHECK(argand_scene_render(scene, (ArgandCellSize){20, 4}, &frame) == ARGAND_RESULT_OK);
    int braille = 0;
    for (int y = 0; frame && y < 4; ++y)
        for (int x = 0; x < 20; ++x) {
            ArgandCellView cell;
            if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) == ARGAND_RESULT_OK && cell.glyph.count == 3 &&
                (unsigned char)cell.glyph.data[0] == 0xe2 && ((unsigned char)cell.glyph.data[1] & 0xfc) == 0xa0)
                ++braille;
        }
    CHECK(braille > 10);
    argand_scene_destroy(scene);

    /* argand-tide shades a region between its ink and paper, and moves with time. */
    scene = scene_with("[{\"op\":\"panel\",\"id\":\"under\",\"fill\":\"#203040\"},"
                       "{\"op\":\"shade\",\"id\":\"tide\",\"parent\":\"under\",\"subcells\":{\"layout\":\"upper-lower\",\"sample\":\"argand-tide\","
                       "\"ink\":\"#e0c080\",\"paper\":\"#102030\"},\"repaintUs\":66000}]");
    uint32_t colors[2][80];
    for (int pass = 0; pass < 2; ++pass) {
        CHECK(argand_scene_advance(scene, pass ? 2500000 : 100000, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
        CHECK(argand_scene_render(scene, (ArgandCellSize){20, 4}, &frame) == ARGAND_RESULT_OK);
        for (int i = 0; frame && i < 80; ++i) {
            ArgandCellView cell;
            colors[pass][i] = 0;
            if (argand_frame_cell(frame, (ArgandCellPoint){i % 20, i / 20}, &cell) == ARGAND_RESULT_OK)
                colors[pass][i] = (uint32_t)cell.style.foreground.red << 16 | (uint32_t)cell.style.foreground.green << 8 | cell.style.foreground.blue;
        }
    }
    int distinct = 0, moved = 0;
    for (int i = 0; i < 80; ++i) {
        distinct += i && colors[0][i] != colors[0][0];
        moved += colors[0][i] != colors[1][i];
    }
    CHECK(distinct > 10 && moved > 10);
    argand_scene_destroy(scene);

    /* argand-sway hangs a frame from its top edge: the bottom row swings with the clock, the top stays. */
    scene = scene_with("[{\"op\":\"frame\",\"id\":\"cloth\",\"size\":{\"columns\":8,\"rows\":1},\"cells\":["
                       "[9608,\"#e0c080\",\"#102030\"],[9608,\"#e0c080\",\"#102030\"],[9608,\"#e0c080\",\"#102030\"],[9608,\"#e0c080\",\"#102030\"],"
                       "[9608,\"#e0c080\",\"#102030\"],[9608,\"#e0c080\",\"#102030\"],[9608,\"#e0c080\",\"#102030\"],[9608,\"#e0c080\",\"#102030\"]]},"
                       "{\"op\":\"panel-mesh\",\"id\":\"hung\",\"meshes\":[{\"source\":\"cloth\",\"region\":{\"x\":0,\"y\":0,\"columns\":8,\"rows\":1},"
                       "\"viewport\":{\"x\":2,\"y\":1,\"columns\":14,\"rows\":6},\"columns\":8,\"rows\":4,\"formula\":\"argand-sway\"}],"
                       "\"clock\":{\"expression\":{\"time\":\"s\"}}}]");
    char rows[2][64];
    for (int pass = 0; pass < 2; ++pass) {
        CHECK(argand_scene_advance(scene, pass ? 1700000 : 0, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
        CHECK(argand_scene_render(scene, (ArgandCellSize){20, 8}, &frame) == ARGAND_RESULT_OK);
        for (int i = 0; i < 2 * 20 && frame; ++i) {
            ArgandCellView cell;
            const int y = i < 20 ? 1 : 5;
            rows[pass][i] = argand_frame_cell(frame, (ArgandCellPoint){i % 20, y}, &cell) == ARGAND_RESULT_OK && cell.glyph.count ? '#' : '.';
        }
        rows[pass][40] = 0;
    }
    CHECK(strchr(rows[0], '#') != NULL);
    CHECK(strncmp(rows[0], rows[1], 20) == 0);        /* pinned along the top */
    CHECK(strcmp(rows[0] + 20, rows[1] + 20) != 0);   /* the free edge swings */
    argand_scene_destroy(scene);
}

int main(void)
{
    refusals();
    sources();
    lists();
    restarts();
    follow();
    formulas();
    if (failures) fprintf(stderr, "%d failures\n", failures);
    else printf("scene feeds: every source, follow, a pinned clock, restarts, refusals and the stock formulas\n");
    return failures ? 1 : 0;
}
