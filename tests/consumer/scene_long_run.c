/* A scene left running: past a day, 400 days and ten years it draws what it
 * drew on its first day at the same phase, its feeds and rules go on, its
 * snapshots restore, and a jump over a long time does not walk every step. */
#include <argand/json.h>
#include <argand/scene.h>
#include <argand/scene_feed.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (0)

#define SECOND UINT64_C(1000000)
#define DAY (UINT64_C(86400) * SECOND)
#define YEAR (365 * DAY)
#define LAST UINT64_C(9007199254740991)      /* 2^53 - 1: the latest scene time. */

static const ArgandCellSize size = {72, 18};

static ArgandByteView view(const char *text) { return (ArgandByteView){text, strlen(text)}; }

static bool command(ArgandScene *scene, const char *json)
{
    if (argand_scene_command(scene, view(json)) == ARGAND_RESULT_OK) return true;
    fprintf(stderr, "%.120s: %s\n", json, argand_scene_error(scene));
    return false;
}

static bool advance(ArgandScene *scene, ArgandTimeUs now)
{
    if (argand_scene_advance(scene, now, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK) return true;
    fprintf(stderr, "advance to %llu us: %s\n", (unsigned long long)now, argand_scene_error(scene));
    return false;
}

static ArgandScene *scene_with(const char *steps, const ArgandSceneOptions *options)
{
    ArgandScene *scene = NULL;
    if (argand_scene_create(NULL, options, &scene) || argand_scene_register_stock(scene) || !command(scene, steps)) exit(1);
    return scene;
}

static char *text_of(ArgandScene *scene, ArgandResult (*write)(ArgandScene *, ArgandJsonWriter *))
{
    ArgandJsonWriter *writer = NULL;
    if (argand_json_writer_create(NULL, 0, &writer) || write(scene, writer)) exit(1);
    const ArgandByteView text = argand_json_writer_view(writer);
    char *copy = malloc(text.count + 1);
    memcpy(copy, text.data, text.count);
    copy[text.count] = 0;
    argand_json_writer_destroy(writer);
    return copy;
}

static char *snapshot_of(ArgandScene *scene) { return text_of(scene, argand_scene_snapshot); }

/* A number of the scene's info: the one after the last occurrence of key that follows after. */
static double number_after(ArgandScene *scene, const char *after, const char *key)
{
    char *text = text_of(scene, argand_scene_info);
    const char *at = strstr(text, after);
    if (at) at = strstr(at, key);
    const double value = at ? strtod(at + strlen(key), NULL) : -1;
    free(text);
    return value;
}

static double value_of(ArgandScene *scene, const char *path)
{
    char key[64];
    snprintf(key, sizeof key, "\"%s\":", path);
    return number_after(scene, "\"values\":{", key);
}

/* The first cell two frames differ in, printed, or true when none does. */
static bool same_frame(ArgandScene *first, ArgandScene *second, const char *what)
{
    const ArgandFrame *a = NULL, *b = NULL;
    if (argand_scene_render(first, size, &a) || argand_scene_render(second, size, &b)) {
        fprintf(stderr, "%s: render failed: %s %s\n", what, argand_scene_error(first), argand_scene_error(second));
        return false;
    }
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView p, q;
            if (argand_frame_cell(a, (ArgandCellPoint){x, y}, &p) || argand_frame_cell(b, (ArgandCellPoint){x, y}, &q)) return false;
            if (p.glyph.count == q.glyph.count && (!p.glyph.count || !memcmp(p.glyph.data, q.glyph.data, p.glyph.count)) &&
                !memcmp(&p.style.foreground, &q.style.foreground, sizeof p.style.foreground) &&
                !memcmp(&p.style.background, &q.style.background, sizeof p.style.background)) continue;
            fprintf(stderr, "%s: cell %d,%d is '%.*s' #%02x%02x%02x on the first day and '%.*s' #%02x%02x%02x later\n", what, (int)x, (int)y,
                    (int)p.glyph.count, p.glyph.data, p.style.foreground.red, p.style.foreground.green, p.style.foreground.blue,
                    (int)q.glyph.count, q.glyph.data, q.style.foreground.red, q.style.foreground.green, q.style.foreground.blue);
            return false;
        }
    return true;
}

/* How many rows of the last frame show anything, and a number that differs
 * when its cells do: two blank screens are the same without proving a thing. */
static int shown_rows(ArgandScene *scene, uint64_t *sum)
{
    const ArgandFrame *frame = NULL;
    int rows = 0;
    *sum = UINT64_C(14695981039346656037);
    if (argand_scene_render(scene, size, &frame)) return 0;
    for (int32_t y = 0; y < (int32_t)size.rows; ++y) {
        bool shown = false;
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView cell;
            if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell)) return 0;
            shown |= cell.glyph.count && cell.glyph.data[0] != ' ';
            for (size_t i = 0; i < cell.glyph.count; ++i) *sum = (*sum ^ (unsigned char)cell.glyph.data[i]) * UINT64_C(1099511628211);
            *sum = (*sum ^ cell.style.foreground.red ^ (uint64_t)cell.style.foreground.green << 8 ^ (uint64_t)cell.style.foreground.blue << 16) *
                   UINT64_C(1099511628211);
        }
        rows += shown;
    }
    return rows;
}

/* Everything here repeats: every period divides a day. The rule holds a lamp
 * on while the number the waves move is high. */
#define INK "\"foreground\":\"#d0d8e8\","
#define BAR "\"filled\":{\"foreground\":\"#60c090\",\"background\":\"#202830\"},\"remaining\":{\"foreground\":\"#405060\",\"background\":\"#202830\"},\"ramp\":{\"kind\":\"eighths-right\"},"
static const char *const dashboard =
    "[{\"op\":\"define\",\"path\":\"/armed\",\"value\":0},{\"op\":\"define\",\"path\":\"/lamp\",\"value\":0},"
    " {\"op\":\"define\",\"path\":\"/count\",\"value\":0},"
    " {\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\"},"
    " {\"op\":\"progress\"," BAR "\"id\":\"sine\",\"parent\":\"root\",\"maximum\":100,\"value\":{\"expression\":{\"round\":{\"wave\":{\"shape\":\"sine\",\"periodUs\":1600000,\"min\":0,\"max\":100}}}}},"
    " {\"op\":\"progress\"," BAR "\"id\":\"saw\",\"parent\":\"root\",\"maximum\":100,\"value\":{\"expression\":{\"round\":{\"wave\":{\"shape\":\"saw\",\"periodUs\":7200000,\"min\":0,\"max\":100,\"phase\":0.3}}}}},"
    " {\"op\":\"progress\"," BAR "\"id\":\"track\",\"parent\":\"root\",\"maximum\":100,\"value\":{\"expression\":{\"round\":{\"track\":{\"keys\":["
    "   {\"value\":4,\"easing\":\"ease-out\"},{\"atUs\":900000,\"value\":80,\"easing\":\"bounce-out\"},{\"atUs\":2400000,\"value\":4}],\"repeat\":\"loop\"}}}}},"
    " {\"op\":\"progress\"," BAR "\"id\":\"lamp\",\"parent\":\"root\",\"maximum\":1,\"value\":{\"expression\":{\"path\":\"/lamp\"}}},"
    " {\"op\":\"label\"," INK "\"id\":\"clock\",\"parent\":\"root\",\"text\":\"-\"},{\"op\":\"label\"," INK "\"id\":\"turn\",\"parent\":\"root\",\"text\":\"-\"},"
    " {\"op\":\"progress\"," BAR "\"id\":\"load\",\"parent\":\"root\",\"maximum\":100,\"value\":0},"
    " {\"op\":\"wait\"," INK "\"id\":\"spinner\",\"parent\":\"root\",\"phaseUs\":80000},"
    " {\"op\":\"rule\"," INK "\"id\":\"line\",\"parent\":\"root\",\"pattern\":{\"glyphs\":[\"-\",\"=\",\"~\",\"=\"],\"stepUs\":120000}},"
    " {\"op\":\"paint\",\"id\":\"hue\",\"kind\":\"channels\",\"channels\":{\"space\":\"oklch\",\"perIndex\":true,\"channels\":["
    "  {\"initial\":0.76,\"maximum\":1},{\"initial\":0.12,\"maximum\":0.5},"
    "  {\"initial\":190,\"rate\":90,\"step\":9,\"maximum\":360,\"periodUs\":1000000,\"boundary\":\"loop\"}]}},"
    " {\"op\":\"material\",\"id\":\"moving\",\"ink\":\"hue\",\"indexStep\":1,\"repaintUs\":20000},"
    " {\"op\":\"label\"," INK "\"id\":\"tinted\",\"parent\":\"root\",\"text\":\"every letter walks the hue circle\",\"material\":\"moving\"},"
    " {\"op\":\"prompt\",\"id\":\"prompt\",\"parent\":\"root\",\"text\":\"type here\",\"caret\":{\"blinkUs\":900000,\"inkPeriodUs\":2400000}},"
    " {\"op\":\"focus\",\"id\":\"prompt\"},"
    " {\"op\":\"trigger\",\"id\":1,\"target\":\"/lamp\",\"source\":\"/armed\",\"comparison\":\"above\",\"threshold\":0.5,\"edge\":\"rising\",\"debounceMs\":250,\"value\":1},"
    " {\"op\":\"trigger\",\"id\":2,\"target\":\"/count\",\"source\":\"/armed\",\"comparison\":\"above\",\"threshold\":0.5,\"edge\":\"level\",\"cooldownMs\":500,\"action\":\"increment\",\"value\":1}]";

static const char *const live =
    "[{\"op\":\"label\",\"id\":\"clock\",\"field\":\"text\",\"source\":\"clock\",\"intervalUs\":1000000},"
    " {\"op\":\"label\",\"id\":\"turn\",\"field\":\"text\",\"source\":\"cycle\",\"lines\":[\"one\",\"two\",\"three\"],\"intervalUs\":300000},"
    " {\"op\":\"progress\",\"id\":\"load\",\"field\":\"value\",\"source\":\"walk\",\"min\":10,\"max\":90,\"step\":9,\"round\":true,\"intervalUs\":200000}]";

/* Frames of a scene from the first day beside one that jumped over days, a
 * feed and two rules running in both. */
static void same_phase(uint64_t days)
{
    char what[64];
    const ArgandTimeUs later = days * DAY, start = 3 * SECOND;
    ArgandScene *first = scene_with(dashboard, NULL), *second = scene_with(dashboard, NULL);
    ArgandSceneFeeds *feed_first = NULL, *feed_second = NULL;
    CHECK(argand_scene_feeds_create(NULL, view(live), NULL, &feed_first) == ARGAND_RESULT_OK);
    CHECK(argand_scene_feeds_create(NULL, view(live), NULL, &feed_second) == ARGAND_RESULT_OK);
    const clock_t before = clock();
    CHECK(advance(first, start) && advance(second, later + start));
    CHECK((double)(clock() - before) / CLOCKS_PER_SEC < 5.0);
    const char *const arm = "{\"op\":\"set\",\"path\":\"/armed\",\"value\":1}";
    CHECK(command(first, arm) && command(second, arm));
    bool same = true;
    int rows = 0, changes = 0;
    uint64_t sum = 0, last = 0;
    for (ArgandTimeUs at = start; at <= start + 4 * SECOND && same; at += 16667) {
        snprintf(what, sizeof what, "day %llu, %llu us", (unsigned long long)days, (unsigned long long)at);
        same = argand_scene_feeds_run(feed_first, first, at) == ARGAND_RESULT_OK && argand_scene_feeds_run(feed_second, second, later + at) == ARGAND_RESULT_OK &&
               advance(first, at) && advance(second, later + at) && same_frame(first, second, what);
        if (!same) fprintf(stderr, "%s: %s %s\n", what, argand_scene_feeds_error(feed_first), argand_scene_feeds_error(feed_second));
        rows = shown_rows(second, &sum);
        changes += sum != last;
        last = sum;
    }
    CHECK(same);
    CHECK(rows == 11 && changes > 200);
    CHECK(value_of(first, "/lamp") == 1 && value_of(second, "/lamp") == 1);
    CHECK(value_of(first, "/count") == 8 && value_of(second, "/count") == 8);
    argand_scene_feeds_destroy(feed_first);
    argand_scene_feeds_destroy(feed_second);
    argand_scene_destroy(first);
    argand_scene_destroy(second);
}

/* A scene saved past a day comes back the same and goes on the same. */
static void saved(ArgandTimeUs at)
{
    ArgandScene *scene = scene_with(dashboard, NULL), *copy = NULL;
    char text[128];
    CHECK(command(scene, "{\"op\":\"set\",\"path\":\"/armed\",\"value\":1}"));
    CHECK(advance(scene, at - 2 * SECOND));
    snprintf(text, sizeof text, "{\"op\":\"schedule\",\"id\":7,\"atUs\":%llu,\"command\":{\"op\":\"set\",\"path\":\"/lamp\",\"value\":0}}",
             (unsigned long long)(at + SECOND / 2));
    CHECK(command(scene, text) && advance(scene, at));
    char *snapshot = snapshot_of(scene);
    CHECK(argand_scene_create(NULL, NULL, &copy) == ARGAND_RESULT_OK && argand_scene_register_stock(copy) == ARGAND_RESULT_OK);
    if (argand_scene_restore(copy, view(snapshot))) { fprintf(stderr, "restore at %llu: %s\n", (unsigned long long)at, argand_scene_error(copy)); ++failures; }
    else {
        CHECK(argand_scene_time(copy) == at);
        char *again = snapshot_of(copy);
        CHECK(!strcmp(snapshot, again));
        free(again);
        for (ArgandTimeUs t = at; t <= at + SECOND; t += 50000) CHECK(advance(scene, t) && advance(copy, t) && same_frame(scene, copy, "restored"));
        CHECK(value_of(scene, "/lamp") == 0 && value_of(copy, "/lamp") == 0);
        CHECK(value_of(scene, "/count") == value_of(copy, "/count"));
    }
    free(snapshot);
    argand_scene_destroy(scene);
    argand_scene_destroy(copy);
}

/* The clock ends at 2^53 - 1 us, at any step rate, and refuses what is later. */
static void ends(uint32_t rate)
{
    char text[160];
    ArgandScene *scene = scene_with(dashboard, &(ArgandSceneOptions){.steps_per_second = rate}), *copy = NULL;
    CHECK(advance(scene, 10 * YEAR));
    char *snapshot = snapshot_of(scene);
    CHECK(argand_scene_create(NULL, &(ArgandSceneOptions){.steps_per_second = rate}, &copy) == ARGAND_RESULT_OK && argand_scene_register_stock(copy) == ARGAND_RESULT_OK);
    CHECK(argand_scene_restore(copy, view(snapshot)) == ARGAND_RESULT_OK && argand_scene_time(copy) == 10 * YEAR);
    CHECK(advance(copy, 10 * YEAR + 1) && advance(copy, 10 * YEAR + SECOND) && advance(scene, 10 * YEAR + SECOND));
    CHECK(same_frame(scene, copy, "restored at ten years"));
    snprintf(text, sizeof text, "{\"op\":\"schedule\",\"id\":7,\"atUs\":%llu,\"command\":{\"op\":\"set\",\"path\":\"/lamp\",\"value\":1}}", (unsigned long long)LAST);
    CHECK(command(scene, text));
    CHECK(argand_scene_command(scene, view("{\"op\":\"schedule\",\"id\":8,\"atUs\":9007199254740992,\"command\":{\"op\":\"set\",\"path\":\"/lamp\",\"value\":1}}")) != ARGAND_RESULT_OK);
    CHECK(advance(scene, LAST - SECOND) && value_of(scene, "/lamp") == 0);
    CHECK(advance(scene, LAST) && argand_scene_time(scene) == LAST);
    CHECK(argand_scene_advance(scene, LAST + 1, ARGAND_MOTION_FULL) == ARGAND_RESULT_OUT_OF_RANGE && argand_scene_time(scene) == LAST);
    CHECK(argand_scene_advance(scene, UINT64_MAX, ARGAND_MOTION_FULL) == ARGAND_RESULT_OUT_OF_RANGE);
    /* A snapshot from beyond the end is refused and changes nothing. */
    char *at = strstr(snapshot, "\"timeUs\":315360000000000");
    CHECK(at != NULL);
    if (at) {
        memcpy(at, "\"timeUs\":9e99           ", strlen("\"timeUs\":315360000000000"));
        CHECK(argand_scene_restore(copy, view(snapshot)) != ARGAND_RESULT_OK && argand_scene_time(copy) == 10 * YEAR + SECOND);
    }
    free(snapshot);
    argand_scene_destroy(scene);
    argand_scene_destroy(copy);
}

/* A formula may read the clock in microseconds, which passes the 1e12 of
 * other numbers after 11 days: in a field, a rule's guard and a stored value. */
static void reads_the_clock(void)
{
    const ArgandTimeUs at = 400 * DAY;
    const char *const seconds = "{\"op\":\"progress\",\"id\":\"second\",\"parent\":\"root\",\"maximum\":60,\"value\":{\"expression\":"
                                "{\"floor\":{\"divide\":[{\"subtract\":[{\"time\":\"us\"},{\"multiply\":[%u,1000000]}]},1000000]}}}}";
    char text[256];
    ArgandScene *scene = scene_with("[{\"op\":\"define\",\"path\":\"/stamp\",\"value\":0},{\"op\":\"define\",\"path\":\"/fired\",\"value\":0},"
        "{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\"},"
        "{\"op\":\"trigger\",\"id\":1,\"target\":\"/stamp\",\"expression\":{\"time\":\"us\"},\"whenExpression\":{\"greaterThan\":[{\"time\":\"s\"},1000]}},"
        "{\"op\":\"trigger\",\"id\":2,\"target\":\"/fired\",\"value\":1,\"whenExpression\":{\"greaterThan\":[{\"time\":\"us\"},{\"multiply\":[34560000.5,1000000]}]}}]", NULL);
    ArgandScene *day = scene_with("{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\"}", NULL), *copy = NULL;
    /* Such guards are read at every step, so the way to day 400 is a snapshot moved there. */
    CHECK(advance(scene, 999 * SECOND) && value_of(scene, "/stamp") == 0);
    CHECK(advance(scene, 1001 * SECOND) && value_of(scene, "/stamp") == 1000008333);
    char *snapshot = snapshot_of(scene);
    const size_t room = strlen(snapshot) + 64;
    char *later = malloc(room);
    const char *const time_key = "\"timeUs\":1001000000", *const step_key = "\"step\":120120", *const stamp = "1000008333";
    const char *a = strstr(snapshot, time_key), *b = a ? strstr(a, step_key) : NULL, *c = b ? strstr(b, stamp) : NULL;
    CHECK(a && b && c);
    if (a && b && c) {
        snprintf(later, room, "%.*s\"timeUs\":%llu%.*s\"step\":%llu%.*s34560000000000%s", (int)(a - snapshot), snapshot, (unsigned long long)at,
                (int)(b - a - (long)strlen(time_key)), a + strlen(time_key), (unsigned long long)(400 * 86400 * 120ull),
                (int)(c - b - (long)strlen(step_key)), b + strlen(step_key), c + strlen(stamp));
        CHECK(argand_scene_create(NULL, NULL, &copy) == ARGAND_RESULT_OK && argand_scene_register_stock(copy) == ARGAND_RESULT_OK);
        if (argand_scene_restore(copy, view(later))) { fprintf(stderr, "restore: %s\n", argand_scene_error(copy)); ++failures; }
        else {
            CHECK(value_of(copy, "/stamp") == 34560000000000.0);
            char *again = snapshot_of(copy);
            CHECK(strstr(again, "34560000000000") != NULL);
            free(again);
            snprintf(text, sizeof text, seconds, 34560000u);
            CHECK(command(copy, text));
            snprintf(text, sizeof text, seconds, 0u);
            CHECK(command(day, text));
            CHECK(advance(copy, at + SECOND / 2) && value_of(copy, "/fired") == 0);
            CHECK(advance(copy, at + 7 * SECOND) && value_of(copy, "/fired") == 1);
            CHECK(advance(day, 7 * SECOND) && same_frame(day, copy, "seconds"));
            CHECK(advance(copy, at + 38 * SECOND) && advance(day, 38 * SECOND) && same_frame(day, copy, "seconds"));
        }
    }
    /* Numbers no clock wrote keep their limit. */
    CHECK(argand_scene_command(scene, view("{\"op\":\"set\",\"path\":\"/fired\",\"value\":2000000000000}")) != ARGAND_RESULT_OK);
    CHECK(argand_scene_command(scene, view("{\"op\":\"define\",\"path\":\"/more\",\"value\":2000000000000}")) != ARGAND_RESULT_OK);
    CHECK(argand_scene_command(scene, view("{\"op\":\"set\",\"path\":\"/fired\",\"expression\":{\"multiply\":[1000000,2000000]}}")) != ARGAND_RESULT_OK);
    CHECK(value_of(scene, "/fired") == 0);
    free(snapshot);
    free(later);
    argand_scene_destroy(scene);
    argand_scene_destroy(copy);
    argand_scene_destroy(day);
}

/* A jump made of commits every so many steps ends where one of a single commit does. */
static void in_chunks(void)
{
    ArgandScene *whole = scene_with(dashboard, NULL), *chunks = scene_with(dashboard, &(ArgandSceneOptions){.advance_chunk_steps = 240});
    const char *const arm = "{\"op\":\"set\",\"path\":\"/armed\",\"value\":1}";
    static const ArgandTimeUs stops[] = {SECOND, 90 * SECOND, 600 * SECOND, 1800 * SECOND};
    for (size_t i = 0; i < sizeof stops / sizeof *stops; ++i) {
        CHECK(advance(whole, stops[i]) && advance(chunks, stops[i]) && same_frame(whole, chunks, "in chunks"));
        if (!i) CHECK(command(whole, arm) && command(chunks, arm));
    }
    CHECK(value_of(whole, "/count") > 3000 && value_of(whole, "/count") == value_of(chunks, "/count"));
    argand_scene_destroy(whole);
    argand_scene_destroy(chunks);
}

/* Late frames do not move a feed off its interval, and a scene that slept a
 * day gets one write, not a day of them. */
static void feed_after_a_sleep(void)
{
    ArgandScene *scene = scene_with("[{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\"},{\"op\":\"label\",\"id\":\"turn\",\"parent\":\"root\",\"text\":\"-\"}]", NULL);
    ArgandSceneFeeds *feed = NULL;
    CHECK(argand_scene_feeds_create(NULL, view("[{\"op\":\"label\",\"id\":\"turn\",\"field\":\"text\",\"source\":\"cycle\","
        "\"lines\":[\"a\",\"b\",\"c\",\"d\",\"e\",\"f\",\"g\"],\"intervalUs\":1000000}]"), NULL, &feed) == ARGAND_RESULT_OK);
    static const struct { ArgandTimeUs at; char shown; } frames[] = {
        {0, 'a'}, {999999, 'a'}, {1016000, 'b'}, {2000000, 'c'}, {2999999, 'c'}, {3400000, 'd'}, {4000000, 'e'},
        {DAY + 4500000, 'f'}, {DAY + 4999999, 'f'}, {DAY + 5000000, 'g'}};
    for (size_t i = 0; i < sizeof frames / sizeof *frames; ++i) {
        CHECK(argand_scene_feeds_run(feed, scene, frames[i].at) == ARGAND_RESULT_OK && advance(scene, frames[i].at));
        char key[32];
        snprintf(key, sizeof key, "\"text\":\"%c\"", frames[i].shown);
        char *snapshot = snapshot_of(scene);
        if (!strstr(snapshot, key)) { fprintf(stderr, "feed at %llu us: not %s in %s\n", (unsigned long long)frames[i].at, key, snapshot); ++failures; }
        free(snapshot);
    }
    argand_scene_feeds_destroy(feed);
    argand_scene_destroy(scene);
}

int main(void)
{
    same_phase(0);
    same_phase(1);
    same_phase(400);
    same_phase(3650);
    saved(DAY + 5 * SECOND);
    ends(0);
    ends(1000000);
    reads_the_clock();
    in_chunks();
    feed_after_a_sleep();
    if (failures) fprintf(stderr, "%d failures\n", failures);
    return failures != 0;
}
