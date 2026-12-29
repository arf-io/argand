/* How a part comes and goes: by each of the window transitions, or at once
 * (docs/SCENE.md, "Coming and going"). */
#include <argand/component.h>
#include <argand/damage.h>
#include <argand/frame.h>
#include <argand/json.h>
#include <argand/scene.h>
#include <argand/window_transition.h>

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The first cells that the last comparison found to differ: said when a check fails, for many are there to differ. */
static char cells_told[1024];

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene moves consumer line %d: %s (%s)\n%s", __LINE__, #condition, scene ? argand_scene_error(scene) : "", cells_told); \
    exit(EXIT_FAILURE); \
} } while (0)

static ArgandScene *scene;
static const ArgandFrame *frame;
static ArgandCellSize screen = {40, 14};

static ArgandResult send(const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }
static bool ok(const char *json) { return send(json) == ARGAND_RESULT_OK; }
static bool advance_as(double seconds, ArgandMotionPolicy motion) { return argand_scene_advance(scene, (ArgandTimeUs)(seconds * 1e6 + 0.5), motion) == ARGAND_RESULT_OK; }
static bool advance(double seconds) { return advance_as(seconds, ARGAND_MOTION_FULL); }
static bool refused(const char *json, const char *why) { return send(json) != ARGAND_RESULT_OK && strstr(argand_scene_error(scene), why); }
static bool drawn(void) { return argand_scene_render(scene, screen, &frame) == ARGAND_RESULT_OK; }
static void fresh(void)
{
    argand_scene_destroy(scene);
    scene = NULL;
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
}

static char *text_of(ArgandResult (*write)(ArgandScene *, ArgandJsonWriter *))
{
    ArgandJsonWriter *w;
    CHECK(argand_json_writer_create(NULL, 0, &w) == ARGAND_RESULT_OK && write(scene, w) == ARGAND_RESULT_OK);
    const ArgandByteView view = argand_json_writer_view(w);
    char *text = malloc(view.count + 1);
    CHECK(text);
    memcpy(text, view.data, view.count);
    text[view.count] = 0;
    argand_json_writer_destroy(w);
    return text;
}
/* A picture of the frame: every cell's glyph and colours, and nothing of who drew it. */
typedef struct Cell { char glyph[24]; ArgandRgba foreground, background; uint32_t columns; int32_t lead; } Cell;
typedef struct Picture { Cell cells[40 * 14]; } Picture;
static void take(Picture *p)
{
    CHECK(drawn());
    memset(p, 0, sizeof *p);
    for (int32_t y = 0; y < (int32_t)screen.rows; ++y)
        for (int32_t x = 0; x < (int32_t)screen.columns; ++x) {
            ArgandCellView v;
            Cell *c = &p->cells[y * 40 + x];
            CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &v) == ARGAND_RESULT_OK && v.glyph.count < sizeof c->glyph);
            if (v.glyph.count) memcpy(c->glyph, v.glyph.data, v.glyph.count);
            c->foreground = v.style.foreground;
            c->background = v.style.background;
            c->columns = v.glyph_columns;
            c->lead = v.lead.x;
        }
}
static void told(const Picture *a, const Picture *b, int i)
{
    const Cell *c[2] = {&a->cells[i], &b->cells[i]};
    for (int k = 0; k < 2; ++k)
        (void)snprintf(cells_told + strlen(cells_told), sizeof cells_told - strlen(cells_told), "%s cell %d,%d: \"%s\" %u of %d, %02x%02x%02x%02x on %02x%02x%02x%02x\n", k ? "wanted" : "is", i % 40, i / 40, c[k]->glyph,
                c[k]->columns, c[k]->lead, c[k]->foreground.red, c[k]->foreground.green, c[k]->foreground.blue, c[k]->foreground.alpha,
                c[k]->background.red, c[k]->background.green, c[k]->background.blue, c[k]->background.alpha);
}
static bool same(const Picture *a, const Picture *b)
{
    int n = 0;
    cells_told[0] = 0;
    for (int i = 0; i < 40 * 14; ++i) if (memcmp(&a->cells[i], &b->cells[i], sizeof(Cell)) && n++ < 3) told(a, b, i);
    return !n;
}
static size_t differ(const Picture *a, const Picture *b, ArgandCellRect in, bool inside)
{
    size_t n = 0;
    cells_told[0] = 0;
    for (int32_t y = 0; y < 14; ++y)
        for (int32_t x = 0; x < 40; ++x) {
            const bool within = x >= in.origin.x && x < in.origin.x + (int32_t)in.size.columns && y >= in.origin.y && y < in.origin.y + (int32_t)in.size.rows;
            if (within == inside && memcmp(&a->cells[y * 40 + x], &b->cells[y * 40 + x], sizeof(Cell)) && n++ < 3 && !inside) told(a, b, y * 40 + x);
        }
    return n;
}
static bool says(const Picture *p, const char *text)
{
    for (int y = 0; y < 14; ++y) {
        char row[40 * 24 + 1] = "";
        for (int x = 0; x < 40; ++x) if (p->cells[y * 40 + x].lead == x) strcat(row, p->cells[y * 40 + x].glyph[0] ? p->cells[y * 40 + x].glyph : " ");
        if (strstr(row, text)) return true;
    }
    return false;
}


/* Lines over the whole screen, a room of 34 by 12 cells on them, and in the room a part of a size at a place. It stands while
 * /on says so. */
static const ArgandCellRect room = {{3, 1}, {34, 12}};
static void stage(const char *part, const char *comes, int x, int y, int columns, int rows, bool on)
{
    char json[2048];
    fresh();
    CHECK(ok("[{\"op\":\"define\",\"path\":\"/on\",\"value\":false},{\"op\":\"box\",\"id\":\"all\",\"kind\":\"stack\"},"
             "{\"op\":\"panel\",\"id\":\"ground\",\"parent\":\"all\",\"fill\":\"#102030\"},"
             "{\"op\":\"label\",\"id\":\"under\",\"parent\":\"ground\",\"text\":\"what lies under it, line after line\\nwhat lies under it, line after line\\n"
             "what lies under it, line after line\\nwhat lies under it, line after line\\nwhat lies under it, line after line\\nwhat lies under it, line after line\"},"
             "{\"op\":\"box\",\"id\":\"edge\",\"parent\":\"all\",\"kind\":\"stack\",\"padding\":{\"left\":3,\"top\":1},"
             "\"item\":{\"columns\":{\"min\":34,\"max\":34,\"bounded\":true},\"rows\":{\"min\":12,\"max\":12,\"bounded\":true}}}]"));
    if (on) CHECK(ok("{\"op\":\"set\",\"path\":\"/on\",\"value\":true}"));
    (void)snprintf(json, sizeof json, "[{\"op\":\"box\",\"id\":\"room\",\"parent\":\"edge\",\"kind\":\"stack\",\"padding\":{\"left\":%d,\"top\":%d},"
                   "\"item\":{\"columns\":{\"min\":%d,\"max\":%d,\"bounded\":true},\"rows\":{\"min\":%d,\"max\":%d,\"bounded\":true}}},"
                   "{%s,\"id\":\"part\",\"parent\":\"room\",\"shownWhen\":{\"expression\":{\"path\":\"/on\"}}%s}]",
                   x, y, columns, columns, rows, rows, part, comes);
    CHECK(ok(json));
}
#define PANEL "\"op\":\"panel\",\"fill\":\"#804020\",\"framed\":true,\"title\":{\"text\":\"News\"}"
#define LABEL "\"op\":\"label\",\"text\":\"a line\\nand one more\""
#define SOON ",\"enter\":{\"transition\":\"scroll-down\",\"durationUs\":400000},\"leave\":\"reversed\""
static bool turn(bool on) { return ok(on ? "{\"op\":\"set\",\"path\":\"/on\",\"value\":true}" : "{\"op\":\"set\",\"path\":\"/on\",\"value\":false}"); }

static Picture out, in, now, other;

/* Every one of them, of either family: it begins with nothing of the part, ends on its very cells, and draws nothing outside
 * the room the part is in; and the way back is the same. */
static void every(void)
{
    static const struct { int x, y, columns, rows; } at[] = {{2, 2, 30, 8}, {9, 5, 17, 3}, {3, 0, 29, 11}, {20, 6, 1, 1}};
    size_t moved = 0, seen = 0, short_of = 0;
    for (size_t k = 0; k < argand_window_transition_count(); ++k)
        for (size_t p = 0; p < sizeof at / sizeof *at; ++p)
            for (int source = 0; source < 2; ++source) {
                ArgandWindowTransitionInfo info;
                char comes[256];
                CHECK(argand_window_transition_info(k, &info) == ARGAND_RESULT_OK);
                (void)snprintf(comes, sizeof comes, ",\"enter\":{\"transition\":\"%s\",\"geometry\":\"%s\"},\"leave\":\"reversed\"", info.name, source ? "source" : "native");
                stage(PANEL, comes, at[p].x, at[p].y, at[p].columns, at[p].rows, true);
                take(&in);
                stage(PANEL, comes, at[p].x, at[p].y, at[p].columns, at[p].rows, false);
                take(&out);
                CHECK(!same(&in, &out));
                CHECK(advance(1) && turn(true));
                take(&now);
                CHECK(same(&now, &out));
                int between = 0;
                for (int step = 1; step < 4; ++step) {
                    CHECK(advance(1 + step * .1));
                    take(&now);
                    CHECK(differ(&now, &out, room, false) == 0);
                    between += !same(&now, &out) && !same(&now, &in);
                }
                /* On the way it is neither there nor away. A single cell can be only that, one of a few rows jumps from row to
                 * row and is seen between at least once, and a larger one is nearly always. */
                if (at[p].columns * at[p].rows > 1 && !between) { fprintf(stderr, "%s %s %zu is never seen on its way\n", info.name, source ? "source" : "native", p); CHECK(false); }
                if (at[p].rows >= 8) { seen += 3; moved += (size_t)between; }
                CHECK(advance(1.399999));
                take(&now);
                /* A microsecond before its end it is all there. */
                if (!same(&now, &in)) { fprintf(stderr, "%s%s %s %zu: %zu", short_of ? ", " : "short of its end: ", info.name, source ? "source" : "native", p, differ(&now, &in, room, true)); ++short_of; }
                CHECK(advance(1.42));
                take(&now);
                CHECK(same(&now, &in) && !argand_tree_next_update(argand_scene_tree(scene)).scheduled);
                CHECK(advance(2) && turn(false));
                take(&now);
                CHECK(same(&now, &in));
                /* And a microsecond after it began to go it still is. */
                CHECK(advance(2.000001));
                take(&now);
                if (!same(&now, &in)) { fprintf(stderr, "%s%s %s %zu: %zu", short_of ? ", " : "jumps as it begins to go: ", info.name, source ? "source" : "native", p, differ(&now, &in, room, true)); ++short_of; }
                CHECK(advance(2.2));
                take(&now);
                CHECK(differ(&now, &out, room, false) == 0);
                CHECK(advance(2.42));
                take(&now);
                CHECK(same(&now, &out) && !argand_tree_next_update(argand_scene_tree(scene)).scheduled);
            }
    if (short_of) fprintf(stderr, "\n");
    CHECK(!short_of);
    CHECK(seen == 4 * 3 * argand_window_transition_count() && moved * 100 > seen * 95);
}

/* Those that cut the part at an edge or by a circle cut whole patches of it. The patches at the cut fill little by little
 * before the end. Laid in the screen's own cells no cell takes a leap there; from the source the part comes by whole columns
 * and rows, and only when it is all there is asked. */
static void fills(void)
{
    static const char *const names[] = {"pocket-left", "pocket-right", "pocket-top", "pocket-bottom", "circle-bloom"};
    static const ArgandCellRect part = {{5, 3}, {30, 8}};
    int wrong = 0;
    for (size_t k = 0; k < sizeof names / sizeof *names; ++k)
        for (int source = 0; source < 2; ++source) {
            char comes[128];
            (void)snprintf(comes, sizeof comes, ",\"enter\":{\"transition\":\"%s\",\"geometry\":\"%s\",\"durationUs\":1000000}", names[k], source ? "source" : "native");
            stage("\"op\":\"panel\",\"fill\":\"#f04020\"", comes, 2, 2, 30, 8, true);
            take(&in);
            stage("\"op\":\"panel\",\"fill\":\"#f04020\"", comes, 2, 2, 30, 8, false);
            CHECK(advance(1) && turn(true) && advance(1.86));
            take(&other);
            for (int step = 1; step <= 14; ++step) {
                CHECK(advance(1.86 + step * .01));
                take(&now);
                int leap = 0;
                /* The half at the cut: at the other side of a pocket the part itself still arrives, column by column. */
                for (int y = k == 3 ? 7 : 3; y < (k == 2 ? 7 : 11); ++y)
                    for (int x = k == 1 ? 20 : 5; x < (k == 0 ? 20 : 35); ++x) {
                        const int by = now.cells[y * 40 + x].background.red - other.cells[y * 40 + x].background.red;
                        leap = by > leap ? by : by < -leap ? -by : leap;
                    }
                const size_t left = differ(&now, &in, part, true), out = differ(&now, &in, part, false);
                if ((!source && leap > 50) || (step >= (source ? 12 : 10) && (left || out))) {
                    ++wrong;
                    fprintf(stderr, "%s %s, step %d: a cell's red leaps by %d, %zu cells are not there yet, %zu beside it\n", names[k], source ? "source" : "native", step, leap, left, out);
                }
                other = now;
            }
        }
    CHECK(!wrong);
}

static void ways(void)
{
    /* Turned round, it goes back from where it is: at 0.3 s it is where it was at 0.1. */
    stage(PANEL, SOON, 2, 2, 30, 8, false);
    CHECK(advance(1) && turn(true) && advance(1.1));
    take(&now);
    CHECK(advance(1.2) && turn(false) && advance(1.3));
    take(&other);
    CHECK(same(&now, &other) && advance(1.42) && drawn());
    CHECK(!argand_tree_next_update(argand_scene_tree(scene)).scheduled);

    /* Going has a look and a time of its own, and one that is not said is at once. */
    stage(PANEL, ",\"leave\":{\"transition\":\"rail-left\",\"durationUs\":1000000}", 2, 2, 30, 8, false);
    take(&out);
    CHECK(advance(1) && turn(true));
    take(&in);
    CHECK(says(&in, "News") && !argand_tree_next_update(argand_scene_tree(scene)).scheduled);
    CHECK(advance(2) && turn(false) && advance(2.9));
    take(&now);
    CHECK(!same(&now, &out) && advance(3.02));
    take(&now);
    CHECK(same(&now, &out));
    stage(PANEL, ",\"enter\":{\"transition\":\"rail-left\"}", 2, 2, 30, 8, true);
    CHECK(advance(1) && turn(false));
    take(&now);
    CHECK(!says(&now, "News"));

    /* The commands move it as the condition does, and from the start it comes again, though it was there. */
    stage(PANEL, SOON, 2, 2, 30, 8, true);
    take(&in);
    CHECK(advance(1) && ok("{\"op\":\"hide\",\"id\":\"part\"}") && advance(1.2));
    take(&now);
    CHECK(!same(&now, &in) && advance(2) && ok("{\"op\":\"show\",\"id\":\"part\"}") && advance(2.2));
    take(&other);
    CHECK(same(&now, &other) && advance(3));
    take(&now);
    CHECK(same(&now, &in) && ok("{\"op\":\"show\",\"id\":\"part\",\"fromStart\":true}") && advance(3.2));
    take(&now);
    CHECK(same(&now, &other) && advance(4));
    take(&now);
    CHECK(same(&now, &in));

    /* With reduced motion it is at once, also in the middle of the way. */
    CHECK(turn(false) && advance(4.1));
    take(&now);
    CHECK(!same(&now, &out) && advance_as(4.15, ARGAND_MOTION_REDUCED));
    take(&now);
    CHECK(same(&now, &out) && turn(true));
    take(&now);
    CHECK(same(&now, &in) && advance_as(5, ARGAND_MOTION_REDUCED));
    /* Hidden in the middle, by a parent that goes at once. */
    CHECK(advance(5.1) && turn(false) && advance(5.2) && ok("{\"op\":\"hide\",\"id\":\"edge\"}"));
    take(&now);
    CHECK(same(&now, &out) && !argand_tree_next_update(argand_scene_tree(scene)).scheduled);
    /* And taken away in the middle. */
    CHECK(ok("{\"op\":\"show\",\"id\":\"edge\"}") && turn(true) && advance(5.3) && drawn() && ok("{\"op\":\"remove\",\"id\":\"part\"}"));
    take(&now);
    CHECK(same(&now, &out) && !argand_tree_next_update(argand_scene_tree(scene)).scheduled);
}

/* What the part does not draw is what lies beneath, all the way. */
static void holes(void)
{
    static const char *const names[] = {"rail-left", "scroll-down", "glass-dissolve", "circular-iris", "elastic-pop"};
    for (size_t k = 0; k < sizeof names / sizeof *names; ++k) {
        char comes[128];
        (void)snprintf(comes, sizeof comes, ",\"enter\":{\"transition\":\"%s\"}", names[k]);
        stage(LABEL, comes, 2, 2, 30, 8, true);
        take(&in);
        stage(LABEL, comes, 2, 2, 30, 8, false);
        take(&out);
        CHECK(advance(1) && turn(true));
        for (int step = 1; step < 20; ++step) {
            CHECK(advance(1 + step * .02));
            take(&now);
            for (size_t i = 0; i < sizeof now.cells / sizeof *now.cells; ++i)
                CHECK(!memcmp(&now.cells[i].background, &out.cells[i].background, sizeof(ArgandRgba)));
        }
        CHECK(advance(1.399999));
        take(&now);
        CHECK(same(&now, &in));
    }
    /* A fill that is half seen through ends on the cells it ends on without a move. */
    stage("\"op\":\"panel\",\"fill\":\"#80402080\"", ",\"enter\":{\"transition\":\"rail-left\"}", 2, 2, 30, 8, true);
    take(&in);
    stage("\"op\":\"panel\",\"fill\":\"#80402080\"", ",\"enter\":{\"transition\":\"rail-left\"}", 2, 2, 30, 8, false);
    CHECK(advance(1) && turn(true) && advance(1.399999));
    take(&now);
    CHECK(same(&now, &in));
}

/* One coat of paint: where two patches of the mesh meet, a part that is half seen through is no more solid than beside it. */
static void coats(void)
{
    static const struct { int y, columns, rows; } at[] = {{0, 30, 12}, {1, 29, 11}, {2, 17, 7}};
    for (size_t p = 0; p < sizeof at / sizeof *at; ++p) {
        size_t half = 0;
        stage("\"op\":\"panel\",\"fill\":\"#f04020\"", ",\"enter\":{\"transition\":\"circular-iris\"}", 2, at[p].y, at[p].columns, at[p].rows, false);
        take(&out);
        CHECK(advance(1) && turn(true));
        for (int step = 1; step < 20; ++step) {
            int least[2] = {255, 255}, most[2] = {0, 0};   /* Over the ground, and where the ground does not reach. */
            CHECK(advance(1 + step * .02));
            take(&now);
            for (size_t i = 0; i < sizeof now.cells / sizeof *now.cells; ++i) {
                const int red = now.cells[i].background.red;
                if (!memcmp(&now.cells[i].background, &out.cells[i].background, sizeof(ArgandRgba))) continue;
                const size_t on = out.cells[i].background.alpha == 0;
                least[on] = red < least[on] ? red : least[on];
                most[on] = red > most[on] ? red : most[on];
            }
            for (int on = 0; on < 2; ++on) {
                if (most[on] > least[on] + 2) (void)snprintf(cells_told, sizeof cells_told, "size %zu, step %d: red is from %d to %d\n", p, step, least[on], most[on]);
                CHECK(most[on] <= least[on] + 2);
                half += most[on] > 40 && most[on] < 220;
            }
        }
        CHECK(half);
    }
}

/* A character of two cells is there whole or not at all, and one that lies beneath is not halved either. */
static void wide(void)
{
    static const char *const names[] = {"rail-left", "scroll-down", "center-aperture", "venetian", "circular-iris"};
    for (size_t k = 0; k < sizeof names / sizeof *names; ++k) {
        char comes[128];
        (void)snprintf(comes, sizeof comes, ",\"enter\":{\"transition\":\"%s\"}", names[k]);
        stage("\"op\":\"label\",\"text\":\"\xe6\xbc\xa2\xe5\xad\x97\xe6\xbc\xa2\xe5\xad\x97\xe6\xbc\xa2\xe5\xad\x97\"", comes, 3, 0, 12, 1, false);
        CHECK(ok("{\"op\":\"label\",\"id\":\"under\",\"text\":\"\\n\xe5\xad\x97\xe6\xbc\xa2\xe5\xad\x97\xe6\xbc\xa2\xe5\xad\x97\xe6\xbc\xa2\xe5\xad\x97\xe6\xbc\xa2\xe5\xad\x97\xe6\xbc\xa2\"}"));
        CHECK(advance(1) && turn(true));
        for (int step = 0; step < 21; ++step) {
            CHECK(advance(1 + step * .02));
            take(&now);
            for (int32_t y = 0; y < 14; ++y)
                for (int32_t x = 0; x < 40; ++x) {
                    const Cell *c = &now.cells[y * 40 + x];
                    if (c->columns != 2) continue;
                    CHECK(c->lead == x ? x < 39 && now.cells[y * 40 + x + 1].lead == x && now.cells[y * 40 + x + 1].columns == 2 : c->lead == x - 1);
                }
        }
        CHECK(says(&now, "\xe6\xbc\xa2\xe5\xad\x97\xe6\xbc\xa2\xe5\xad\x97\xe6\xbc\xa2\xe5\xad\x97"));
    }
}

/* One that comes takes input at its place at once; one that goes takes none, and hands the focus on. */
static const char desk[] =
    "[{\"op\":\"box\",\"id\":\"col\",\"kind\":\"column\"},{\"op\":\"button\",\"id\":\"one\",\"parent\":\"col\",\"label\":\"One\"" SOON "},"
    "{\"op\":\"button\",\"id\":\"two\",\"parent\":\"col\",\"label\":\"Two\"},{\"op\":\"label\",\"id\":\"l\",\"parent\":\"col\",\"text\":\"line\"}]";
static bool press(int x, int y)
{
    char json[128];
    (void)snprintf(json, sizeof json, "[{\"op\":\"pointer\",\"kind\":\"down\",\"x\":%d,\"y\":%d},{\"op\":\"pointer\",\"kind\":\"up\",\"x\":%d,\"y\":%d}]", x, y, x, y);
    return ok(json);
}
static bool reports(const char *part)
{
    char *text = text_of(argand_scene_info);
    const bool found = strstr(text, part) != NULL;
    free(text);
    return found;
}
static bool focus_on(const char *id)
{
    char want[64], *text = text_of(argand_scene_snapshot);
    (void)snprintf(want, sizeof want, "\"focus\":\"%s\"", id);
    const bool found = strstr(text, want) != NULL;
    free(text);
    return found;
}
static void input(void)
{
    fresh();
    CHECK(ok(desk) && drawn() && ok("{\"op\":\"focus\",\"id\":\"one\"}") && drawn() && focus_on("one"));
    CHECK(advance(1) && ok("{\"op\":\"pointer\",\"kind\":\"down\",\"x\":2,\"y\":0}") && argand_tree_capture(argand_scene_tree(scene), 1).tree);
    CHECK(ok("{\"op\":\"hide\",\"id\":\"one\"}") && advance(1.1) && drawn() && focus_on("two"));
    CHECK(!argand_tree_capture(argand_scene_tree(scene), 1).tree && ok("{\"op\":\"pointer\",\"kind\":\"up\",\"x\":2,\"y\":0}"));
    CHECK(press(2, 0) && !reports("/element/one/activated"));
    CHECK(ok("{\"op\":\"focus\",\"id\":\"one\"}") && drawn() && !focus_on("one"));
    CHECK(ok("{\"op\":\"show\",\"id\":\"one\"}") && drawn() && press(2, 0) && reports("/element/one/activated"));
}

/* The room in the row opens before it comes and closes after it is gone. */
static void space(void)
{
    fresh();
    CHECK(ok(desk) && ok("{\"op\":\"button\",\"id\":\"one\",\"hiddenSpace\":\"close\"}"));
    take(&in);
    CHECK(says(&in, "One") && in.cells[80].glyph[0] == 'l');
    CHECK(advance(1) && ok("{\"op\":\"hide\",\"id\":\"one\"}") && advance(1.3));
    take(&now);
    CHECK(now.cells[80].glyph[0] == 'l' && advance(1.42));
    take(&now);
    CHECK(now.cells[40].glyph[0] == 'l' && !now.cells[80].glyph[0]);
    CHECK(advance(2) && ok("{\"op\":\"show\",\"id\":\"one\"}"));
    take(&now);
    CHECK(now.cells[80].glyph[0] == 'l' && !says(&now, "One"));
}

/* The same pictures however the time is cut, and out of a snapshot. */
static void times(void)
{
    static const char *const rules = "{\"op\":\"schedule\",\"id\":1,\"atUs\":310000,\"command\":{\"op\":\"set\",\"path\":\"/on\",\"value\":true}}";
    for (int back = 0; back < 2; ++back) {
        stage(PANEL, ",\"enter\":{\"transition\":\"shard-burst\",\"seed\":7},\"leave\":{\"transition\":\"origami\"}", 2, 2, 30, 8, back);
        if (back) CHECK(ok("{\"op\":\"schedule\",\"id\":1,\"atUs\":310000,\"command\":{\"op\":\"set\",\"path\":\"/on\",\"value\":false}}"));
        else CHECK(ok(rules));
        char *start = text_of(argand_scene_snapshot);
        CHECK(advance(.5));
        take(&in);
        CHECK(argand_scene_restore(scene, (ArgandByteView){start, strlen(start)}) == ARGAND_RESULT_OK);
        for (int k = 1; k <= 50; ++k) CHECK(advance(k * .01));
        take(&now);
        CHECK(same(&now, &in));
        free(start);
        char *half = text_of(argand_scene_snapshot);
        CHECK(argand_scene_restore(scene, (ArgandByteView){half, strlen(half)}) == ARGAND_RESULT_OK);
        char *again = text_of(argand_scene_snapshot);
        CHECK(!strcmp(half, again));
        take(&now);
        CHECK(same(&now, &in) && advance(.6));
        take(&now);
        /* A record that cannot be is refused, and the scene stays. */
        char *spot = strstr(half, "\"moveFrom\":");
        CHECK(spot);
        spot[11] = '7';
        CHECK(argand_scene_restore(scene, (ArgandByteView){half, strlen(half)}) != ARGAND_RESULT_OK);
        take(&other);
        CHECK(same(&now, &other));
        free(half);
        free(again);
    }
}

/* One in another, over the edge of the screen, and as the root. */
static void places(void)
{
    stage(PANEL, SOON, 2, 2, 30, 8, false);
    CHECK(ok("{\"op\":\"label\",\"id\":\"inner\",\"parent\":\"part\",\"text\":\"inner\",\"shownWhen\":false,\"enter\":{\"transition\":\"rail-right\"}}"));
    take(&out);
    CHECK(advance(1) && turn(true) && advance(1.2) && ok("{\"op\":\"label\",\"id\":\"inner\",\"shownWhen\":true}") && advance(1.3));
    take(&now);
    CHECK(differ(&now, &out, room, false) == 0 && advance(2));
    take(&now);
    CHECK(says(&now, "inner") && says(&now, "News"));

    stage(PANEL, SOON, 2, 2, 60, 8, true);
    take(&in);
    CHECK(advance(1) && turn(false) && advance(1.2));
    take(&now);
    CHECK(differ(&now, &in, room, false) == 0 && turn(true) && advance(2));
    take(&now);
    CHECK(same(&now, &in));
    CHECK(ok("{\"op\":\"box\",\"id\":\"room\",\"offset\":[-20,-3]}") && turn(false) && advance(2.2) && drawn() && advance(3));
    take(&now);
    CHECK(!says(&now, "News"));

    stage(PANEL, SOON, 2, 2, 30, 8, true);
    take(&in);
    CHECK(ok("{\"op\":\"box\",\"id\":\"all\",\"enter\":{\"transition\":\"rail-left\"},\"leave\":\"reversed\"}") && advance(1) && ok("{\"op\":\"hide\",\"id\":\"all\"}") && advance(1.2));
    take(&now);
    CHECK(!same(&now, &in) && advance(2));
    take(&now);
    for (size_t i = 0; i < 560; ++i) CHECK(!now.cells[i].glyph[0] && !now.cells[i].background.alpha);
    CHECK(ok("{\"op\":\"show\",\"id\":\"all\",\"fromStart\":true}") && advance(2.2) && drawn() && advance(3));
    take(&now);
    CHECK(same(&now, &in));
}

static void refusals(void)
{
    fresh();
    CHECK(ok("{\"op\":\"label\",\"id\":\"l\",\"text\":\"a\"}"));
#define L "{\"op\":\"label\",\"id\":\"l\","
    CHECK(refused(L "\"enter\":{}}", "enter.transition: Required field missing"));
    CHECK(refused(L "\"enter\":{\"transition\":\"fade\"}}", "enter.transition: Unknown choice"));
    CHECK(refused(L "\"enter\":\"rail-left\"}", "enter: Object required"));
    CHECK(refused(L "\"enter\":{\"transition\":\"rail-left\",\"durationUs\":49999}}", "enter.durationUs: Number out of range"));
    CHECK(refused(L "\"enter\":{\"transition\":\"rail-left\",\"durationUs\":5000001}}", "enter.durationUs: Number out of range"));
    CHECK(refused(L "\"enter\":{\"transition\":\"rail-left\",\"speed\":2}}", "enter.speed: Unknown field"));
    CHECK(refused(L "\"enter\":{\"transition\":\"rail-left\",\"bend\":{\"expression\":3}}}", "enter: This is said once, not by an expression"));
    CHECK(refused(L "\"enter\":{\"expression\":3}}", "enter: This is said once, not by an expression"));
    CHECK(refused(L "\"leave\":\"reversed\"}", "leave: Reversed needs an enter to go back on"));
    CHECK(refused(L "\"leave\":\"backwards\"}", "leave: Object or reversed required"));
    CHECK(refused(L "\"leave\":{\"transition\":\"rail-left\",\"folds\":65}}", "leave.folds: Number out of range"));
    CHECK(ok(L "\"enter\":{\"transition\":\"rail-left\",\"durationUs\":50000},\"leave\":\"reversed\"}") && ok(L "\"enter\":{\"transition\":\"rail-left\",\"durationUs\":5000000}}"));
    /* What is taken off again is at once again. */
    CHECK(ok(L "\"leave\":null}") && ok(L "\"enter\":null}") && ok("{\"op\":\"hide\",\"id\":\"l\"}") && !argand_tree_next_update(argand_scene_tree(scene)).scheduled);
}

int main(void)
{
    refusals();
    ways();
    holes();
    coats();
    wide();
    input();
    space();
    times();
    places();
    every();
    fills();
    argand_scene_destroy(scene);
    return EXIT_SUCCESS;
}
