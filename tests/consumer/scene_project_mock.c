/* Mock data (docs/PROJECTS.md, "Mock data"): the same seed, field and time give the same value at any frame rate, after a
 * jump and in every language; the awkward cases; and what is shut while it is on. The values for the seed 2030 stand in the
 * tests of the four other languages too. Documents are written with ' for ". */
#include <argand/component.h>
#include <argand/frame.h>
#include <argand/json.h>
#include <argand/scene_project.h>

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static ArgandSceneProject *project;
static char why[512], noted[256];
static ArgandTimeUs now;

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene project mock consumer line %d: %s (%s) (%s) (%s)\n", __LINE__, #condition, project ? argand_scene_project_error(project) : "", noted, why); \
    exit(EXIT_FAILURE); \
} } while (0)

static ArgandByteView quoted(const char *text)
{
    static char out[2][65536];
    static int turn;
    char *to = out[turn = !turn];
    const size_t n = strlen(text);
    if (n >= sizeof out[0]) exit(EXIT_FAILURE);
    for (size_t i = 0; i <= n; i++) to[i] = text[i] == '\'' ? '"' : text[i];
    return (ArgandByteView){to, n};
}
static ArgandResult create(const char *document)
{
    argand_scene_project_destroy(project);
    project = NULL;
    now = 0;
    why[0] = noted[0] = 0;
    return argand_scene_project_create(NULL, quoted(document), NULL, &project, why, sizeof why);
}
static bool to(double seconds)
{
    now = (ArgandTimeUs)(seconds * 1e6 + 0.5);
    const bool done = argand_scene_project_advance(project, now, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK;
    (void)snprintf(noted, sizeof noted, "%s", argand_scene_project_error(project));
    return done;
}
static bool mock(const char *name, uint32_t seed) { return argand_scene_project_mock(project, name, seed) == ARGAND_RESULT_OK; }
static bool said(const char *text) { return strstr(argand_scene_project_error(project), text) != NULL; }
static bool deliver(const char *connection, const char *bytes) { return argand_scene_project_deliver(project, connection, (ArgandByteView){bytes, strlen(bytes)}) == ARGAND_RESULT_OK; }

/* A value of the shared data, as JSON. */
static const char *value(const char *path)
{
    static char out[8192];
    ArgandJsonWriter *w;
    ArgandJson *j;
    ArgandScene *scene = argand_scene_project_scene(project, NULL);
    CHECK(scene && argand_json_writer_create(NULL, 0, &w) == ARGAND_RESULT_OK && argand_scene_info(scene, w) == ARGAND_RESULT_OK);
    CHECK(argand_json_parse(NULL, argand_json_writer_view(w), NULL, &j, NULL) == ARGAND_RESULT_OK);
    const uint32_t found = argand_json_field(j, argand_json_field(j, 0, "values"), path);
    CHECK(found != ARGAND_JSON_NONE);
    const ArgandByteView span = argand_json_span(j, found);
    CHECK(span.count < sizeof out);
    memcpy(out, span.data, span.count);
    out[span.count] = 0;
    argand_json_destroy(j);
    argand_json_writer_destroy(w);
    return out;
}
static bool has(const char *path, const char *json)
{
    const char *found = value(path);
    const ArgandByteView wanted = quoted(json);
    const bool same = strlen(found) == wanted.count && !memcmp(found, wanted.data, wanted.count);
    if (!same) fprintf(stderr, "%s has %s\n", path, found);
    return same;
}
static bool equal(const char *path, const char *json)
{
    const ArgandByteView view = argand_scene_project_value(project, path), want = quoted(json);
    if (view.count == want.count && !memcmp(view.data, want.data, want.count)) return true;
    fprintf(stderr, "%s is %.*s\n", path, (int)view.count, view.count ? (const char *)view.data : "");
    return false;
}
static double number(const char *path) { return strtod(value(path), NULL); }

static const char *row(int32_t y)
{
    static char text[1024];
    const ArgandFrame *frame;
    CHECK(argand_scene_project_render(project, &frame, NULL) == ARGAND_RESULT_OK);
    size_t n = 0;
    for (int32_t x = 0; x < (int32_t)argand_frame_size(frame).columns; ++x) {
        ArgandCellView view;
        CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &view) == ARGAND_RESULT_OK);
        if (view.lead.x != x) continue;
        if (!view.glyph.count) { text[n++] = ' '; continue; }
        memcpy(text + n, view.glyph.data, view.glyph.count);
        n += view.glyph.count;
    }
    while (n && text[n - 1] == ' ') n--;
    text[n] = 0;
    return text;
}
/* The words of a row, however far apart its columns stand. */
static const char *words_of(int at)
{
    static char out[2][256];
    char *to = out[at & 1];
    const char *text = row(at);
    size_t n = 0;
    for (; *text && n + 1 < sizeof out[0]; ++text) if (*text != ' ' || (n && to[n - 1] != ' ')) to[n++] = *text;
    to[n] = 0;
    return to;
}
static bool rows(const char *first, const char *second)
{
    if (!strcmp(words_of(1), first) && !strcmp(words_of(2), second)) return true;
    for (int i = 0; i < 14; ++i) fprintf(stderr, "%2d|%s\n", i, row(i));
    return false;
}
static bool next(ArgandSceneProjectEvent *event)
{
    bool present;
    CHECK(argand_scene_project_next_event(project, event, &present) == ARGAND_RESULT_OK);
    return present;
}
static int heard(const char *name)
{
    int n = 0;
    for (ArgandSceneProjectEvent event; next(&event);) n += event.name.count == strlen(name) && !memcmp(event.name.data, name, event.name.count);
    return n;
}

#define HEAD "{'schema':'argand.screens.v1','size':{'columns':60,'rows':14},"
#define FIELDS "'shared':[{'id':'wind','kind':'number','low':0,'high':60,'first':12,'by':'connection'}," \
    "{'id':'depth','kind':'number','first':-4.5,'decimals':2,'by':'connection'}," \
    "{'id':'name','kind':'text','longest':40,'first':'Harbour','by':'connection'},{'id':'note','kind':'text','by':'connection'}," \
    "{'id':'rain','kind':'yes-no','by':'connection'},{'id':'state','kind':'one-of','choices':['in','out','under way'],'by':'connection'}," \
    "{'id':'tides','kind':'numbers','low':0,'high':5,'longest':6,'by':'connection'}," \
    "{'id':'boats','kind':'table','by':'connection','first':[['Tern',4,true],['Gull',9,false]],'columns':[{'id':'name'},{'id':'knots','kind':'number'},{'id':'home','kind':'yes-no'}]}," \
    "{'id':'capped','kind':'number','low':0,'high':60,'beyond':'limit','by':'connection'}," \
    "{'id':'crew','kind':'number','low':0,'high':9,'first':3,'by':'program'},{'id':'plain','kind':'number','first':7,'by':'program'}," \
    "{'id':'picked','kind':'number','by':'screens'},{'id':'twice','kind':'number','by':'worked-out','is':{'multiply':[{'path':'/shared/wind'},2]}}],"
#define SOURCES "'connections':[{'id':'w','everyMs':1000,'take':[{'from':'/wind','to':'wind'},{'from':'/name','to':'name'}]},{'id':'bell'}],"
#define SCREENS "'screens':[{'id':'a','commands':[{'op':'box','id':'col','kind':'column'}," \
    "{'op':'table','id':'t','parent':'col','columns':[{'title':'Name','width':44},{'title':'Kn'},{'title':'In'}]}," \
    "{'op':'trigger','id':1,'event':'/data/w/arrived','whenExpression':true,'commands':[{'op':'emit-intent','event':'/out/new'}]}," \
    "{'op':'trigger','id':2,'event':'/data/w/failed','whenExpression':true,'commands':[{'op':'emit-intent','event':'/out/bad'}]}]," \
    "'tables':[{'table':'boats','part':'t','field':'rows'}]}]"
#define CREW "'mock':{'fields':{'crew':{'how':'steps'}}}"
static const char desk[] = HEAD FIELDS SOURCES SCREENS "}";
static const char crewed[] = HEAD FIELDS SOURCES SCREENS "," CREW "}";
static const char *const paths[] = {"/shared/wind", "/shared/depth", "/shared/name", "/shared/note", "/shared/rain", "/shared/state", "/shared/tides", "/shared/capped", "/shared/crew", "/shared/twice", "/known/wind", "/known/crew"};
enum { PATHS = sizeof paths / sizeof *paths };

/* The same document and the same values stand in the tests of the four bindings. */
static const char sea[] = "{'schema': 'argand.screens.v1', 'size': {'columns': 30, 'rows': 2},"
    "'shared': [{'id': 'wind', 'kind': 'number', 'low': 0, 'high': 60, 'first': 12, 'by': 'connection'},"
    "{'id': 'note', 'kind': 'text', 'by': 'connection'},"
    "{'id': 'state', 'kind': 'one-of', 'choices': ['in', 'out', 'under way'], 'by': 'connection'},"
    "{'id': 'tides', 'kind': 'numbers', 'low': 0, 'high': 5, 'longest': 6, 'by': 'connection'},"
    "{'id': 'swell', 'kind': 'number', 'low': 0, 'high': 100, 'decimals': 2, 'by': 'connection'}],"
    "'connections': [{'id': 'weather'}],"
    "'screens': [{'id': 'sea', 'commands': ["
    "{'op': 'label', 'id': 'wind', 'text': {'expression': {'concat': ['Wind ', {'text': {'path': '/shared/wind'}}]}}}]}],"
    "'mock': {'fields': {'swell': {'how': 'waves', 'wild': 1}}}}";

/* All there is at a time, in one text. */
static const char *everything(void)
{
    static char out[2][32768];
    static int turn;
    char *text = out[turn = !turn];
    size_t n = 0;
    for (int i = 0; i < PATHS; ++i) n += (size_t)snprintf(text + n, sizeof out[0] - n, "%s ", value(paths[i]));
    for (int32_t y = 0; y < 4; ++y) n += (size_t)snprintf(text + n, sizeof out[0] - n, "%s\n", row(y));
    CHECK(n < sizeof out[0]);
    return text;
}

static void nothing_changes(void)
{
    /* Without a word of mock data everything is as it was. */
    CHECK(create(desk) == ARGAND_RESULT_OK && to(0) && to(5) && !argand_scene_project_mocking(project));
    CHECK(has("/shared/wind", "12") && has("/known/wind", "false") && has("/source/w/state", "'waiting'") && mock(NULL, 0) && to(6) && has("/known/wind", "false"));
    CHECK(deliver("w", "{\"wind\":14,\"name\":\"Pier\"}") && to(7) && has("/shared/wind", "14"));
    /* What a source sends may lie beyond the limits, for it does not know them, unless the field says otherwise. */
    CHECK(deliver("w", "{\"wind\":900}") && to(8) && has("/shared/wind", "900") && has("/shared/twice", "1800"));
    CHECK(deliver("w", "{\"wind\":4e15}") && to(9) && has("/shared/wind", "1000000000000"));
}

static void same_values(void)
{
    static char at[8][4096];
    /* In one jump, at 30 frames a second, at 60, and at a rate that fits nothing. */
    static const double rates[] = {0, 30, 60, 7.3};
    for (int k = 0; k < 4; ++k) {
        CHECK(create(crewed) == ARGAND_RESULT_OK && mock("", 0) && !strcmp(argand_scene_project_mocking(project), "everyday"));
        int frame = 0;
        for (int i = 0; i < 8; ++i) {
            const double when = 0.4 + i * 9.3;
            for (; rates[k] > 0 && frame / rates[k] < when; ++frame) CHECK(to(frame / rates[k]));
            CHECK(to(when));
            const char *all = everything();
            if (!k) { CHECK(strlen(all) < sizeof at[i]); memcpy(at[i], all, strlen(all) + 1); }
            if (strcmp(at[i], all)) { fprintf(stderr, "at %g with %g frames a second\n%s\n%s\n", when, rates[k], at[i], all); CHECK(false); }
        }
    }
    for (int i = 1; i < 8; ++i) CHECK(strcmp(at[0], at[i]));
    /* Another seed has other values. */
    CHECK(create(crewed) == ARGAND_RESULT_OK && mock("", 7) && to(0.4) && strcmp(everything(), at[0]));

    /* These stand in the tests of every language. */
    CHECK(create(desk) == ARGAND_RESULT_OK && mock("everyday", 2030));
    CHECK(to(10) && equal("/shared/wind", "6") && equal("/shared/depth", "-5.2") && equal("/shared/name", "'Harbour'") && equal("/shared/note", "'Two came in and one went out'"));
    CHECK(has("/shared/rain", "false") && equal("/shared/state", "'under way'") && equal("/shared/tides", "[0.4,0.2,0,0.2,0.4,0.6]") && equal("/shared/twice", "12"));
    CHECK(rows("Tern 1.5 yes", "Gull 7.3 no"));
    CHECK(to(3600) && equal("/shared/wind", "8") && equal("/shared/depth", "-4.05") && equal("/shared/note", "'One more is on its way'") && equal("/shared/rain", "true"));
    CHECK(has("/shared/state", "'out'") && equal("/shared/tides", "[0.2,0.2,0.2,0.2,0.2,0.2]") && equal("/shared/capped", "5") && rows("Tern 2.7 yes", "Gull 12.8 yes"));
}

static void in_their_range(void)
{
    CHECK(create(crewed) == ARGAND_RESULT_OK && mock("", 0));
    int moved = 0, rains = 0, states = 0;
    double low = 1e9, high = -1e9;
    char before[64] = "";
    for (int i = 0; i < 600; ++i) {
        CHECK(to(i));
        const double wind = number("/shared/wind"), crew = number("/shared/crew");
        CHECK(wind >= 0 && wind <= 60 && wind == (int)wind && crew >= 0 && crew <= 9 && number("/shared/twice") == 2 * wind);
        CHECK(has("/shared/name", "'Harbour'") && has("/known/wind", "true") && has("/known/crew", "true") && has("/known/plain", "false") && has("/shared/plain", "7") && has("/shared/picked", "0"));
        low = wind < low ? wind : low;
        high = wind > high ? wind : high;
        moved += strcmp(before, value("/shared/wind")) != 0;
        (void)snprintf(before, sizeof before, "%s", value("/shared/wind"));
        rains += !strcmp(value("/shared/rain"), "true");
        states |= !strcmp(value("/shared/state"), "\"in\"") ? 1 : !strcmp(value("/shared/state"), "\"out\"") ? 2 : 4;
        if (strncmp(words_of(1), "Tern ", 5) || strncmp(words_of(2), "Gull ", 5) || *words_of(3)) { fprintf(stderr, "at %d\n%s\n", i, everything()); CHECK(false); }
    }
    CHECK(moved > 150 && high - low > 15 && rains > 100 && rains < 500 && states == 7);
    /* It comes each second, and its age and its state say so. */
    CHECK(create(crewed) == ARGAND_RESULT_OK && mock("", 0));
    for (int i = 0; i <= 600; ++i) CHECK(to(i / 60.0));
    CHECK(heard("/out/new") == 11 && has("/source/w/state", "'mock'") && has("/source/bell/state", "'mock'") && has("/source/w/why", "''") && has("/source/w/age", "0"));
}

static void in_every_language(void)
{
    CHECK(create(sea) == ARGAND_RESULT_OK && mock("", 0));
    CHECK(to(10) && equal("/shared/wind", "6") && equal("/shared/note", "'Two came in and one went out'") && equal("/shared/state", "'under way'") && equal("/shared/tides", "[0.4,0.2,0,0.2,0.4,0.6]") && equal("/shared/swell", "41.79"));
    CHECK(to(3600) && equal("/shared/wind", "8") && equal("/shared/note", "'One more is on its way'") && equal("/shared/state", "'out'") && equal("/shared/tides", "[0.2,0.2,0.2,0.2,0.2,0.2]") && equal("/shared/swell", "2.88"));
    CHECK(!strcmp(row(0), "Wind 8"));
}

/* What the program may read, of all that is shared, and that it is what the screens have. */
static void read_back(void)
{
    CHECK(create(crewed) == ARGAND_RESULT_OK && to(0) && deliver("w", "{\"wind\":14,\"name\":\"Harbour\"}"));
    CHECK(equal("/shared/wind", "12") && equal("/known/wind", "false") && equal("/source/w/state", "'waiting'"));
    CHECK(to(1.5) && equal("/shared/wind", "14") && equal("/known/wind", "true") && equal("/shared/twice", "28") && equal("/source/w/state", "'live'") && equal("/source/w/age", "1") && equal("/source/w/why", "''"));
    /* It is asked every second: after two without an answer it is late. */
    CHECK(to(5.5) && equal("/source/w/state", "'late'") && equal("/source/w/age", "5") && equal("/source/w/why", "'nothing new came for twice the time it should take'") && equal("/shared/boats", "[['Tern',4,true],['Gull',9,false]]"));
    CHECK(argand_scene_project_fault(project, "w", "no answer in 10 s") == ARGAND_RESULT_OK && to(6) && equal("/source/w/why", "'no answer in 10 s'"));
    static const char *const none[] = {"", "/", "wind", "/shared/", "/shared/none", "/shared/wind/", "/known/none", "/source/w", "/source/w/", "/source/w/when", "/source/none/state", "/sources/w/state"};
    for (size_t i = 0; i < sizeof none / sizeof *none; ++i) CHECK(!argand_scene_project_value(project, none[i]).count);
    CHECK(!argand_scene_project_value(project, NULL).count && !argand_scene_project_value(NULL, "/shared/wind").count);
    CHECK(mock("", 0) && to(7));
    for (int i = 0; i < PATHS; ++i) {
        const ArgandByteView view = argand_scene_project_value(project, paths[i]);
        const char *screen = value(paths[i]);
        /* A scene writes every digit a number has. */
        char *end;
        const double is = strtod(screen, &end);
        CHECK(end != screen ? strtod((const char *)view.data, NULL) == is : view.count == strlen(screen) && !memcmp(view.data, screen, view.count));
    }
}

static void ways_to_move(void)
{
#define MOVING(how) HEAD "'shared':[{'id':'n','kind':'number','low':0,'high':100,'first':50,'by':'connection'},{'id':'c','kind':'one-of','choices':['a','b','c'],'first':'b','by':'connection'}," \
    "{'id':'t','kind':'text','by':'connection'},{'id':'l','kind':'numbers','longest':4,'first':[1,2,3],'by':'connection'}]," \
    "'screens':[{'id':'a','commands':[]}],'mock':{'on':true,'everyUs':500000,'fields':{'n':" how ",'c':" how ",'t':" how ",'l':" how "}}}"
    CHECK(create(MOVING("{'how':'steady'}")) == ARGAND_RESULT_OK && !strcmp(argand_scene_project_mocking(project), "everyday"));
    for (int i = 0; i < 50; ++i) CHECK(to(i) && has("/shared/n", "50") && has("/shared/c", "'b'") && has("/shared/t", "''") && has("/shared/l", "[1,2,3]") && has("/known/n", "true"));
    /* A wave comes back, over and over, about as far on both sides. */
    CHECK(create(MOVING("{'how':'waves','wild':1}")) == ARGAND_RESULT_OK);
    double low = 1e9, high = -1e9, first = 0;
    for (int i = 0; i < 40; ++i) {
        CHECK(to(i * 0.5));
        const double n = number("/shared/n");
        low = n < low ? n : low;
        high = n > high ? n : high;
        if (!i) first = n;
        if (i == 15 || i == 30) CHECK(n - first < 1.01 && first - n < 1.01);
    }
    CHECK(low < 5 && high > 95);
    /* In steps it stays and then goes, between other ends than the field's when the document says so. */
    CHECK(create(MOVING("{'how':'steps','wild':0}")) == ARGAND_RESULT_OK && to(0));
    int changes = 0;
    for (int i = 1; i <= 200; ++i) { first = number("/shared/n"); CHECK(to(i * 0.5)); changes += number("/shared/n") != first; }
    CHECK(changes > 5 && changes <= 10);
    CHECK(create(HEAD "'shared':[{'id':'n','kind':'number','low':0,'high':100,'by':'connection'}],'screens':[{'id':'a','commands':[]}],'mock':{'on':true,'fields':{'n':{'low':40,'high':42,'wild':1}}}}") == ARGAND_RESULT_OK);
    for (int i = 0; i < 100; ++i) CHECK(to(i) && number("/shared/n") >= 40 && number("/shared/n") <= 42);
    /* A list goes on at its end. */
    CHECK(create(MOVING("{'how':'wanders'}")) == ARGAND_RESULT_OK && to(20));
    double was[3], is[3];
    CHECK(sscanf(value("/shared/l"), "[%lf,%lf,%lf]", &was[0], &was[1], &was[2]) == 3 && to(20.5));
    CHECK(sscanf(value("/shared/l"), "[%lf,%lf,%lf]", &is[0], &is[1], &is[2]) == 3 && is[0] == was[1] && is[1] == was[2]);
}

static void awkward(void)
{
#define CASE(name) (create(crewed) == ARGAND_RESULT_OK && mock(name, 0) && !strcmp(argand_scene_project_mocking(project), name))
    CHECK(CASE("empty") && to(1) && has("/shared/name", "''") && has("/shared/tides", "[]") && has("/known/name", "true") && !*row(1));
    CHECK(CASE("one") && to(1) && *row(1) && !*row(2) && !strchr(value("/shared/tides"), ','));
    CHECK(CASE("long") && to(1) && strlen(value("/shared/name")) == 42 && !strchr(value("/shared/name"), ' ') && strlen(value("/shared/note")) == 4095 && has("/shared/state", "'under way'") && !strncmp(words_of(1), "Donaudampf", 10) && strlen(row(1)) >= 44);
    CHECK(CASE("wide") && to(1));
    bool cells = false, marks = false;
    for (int i = 1; i < 15; ++i) { CHECK(to(i)); cells |= strstr(value("/shared/note"), "\xe6\xb8\xaf") != NULL; marks |= strstr(value("/shared/note"), "e\xcc\x81") != NULL; }
    CHECK(cells && marks);

    /* Each field in turn is not there, for three seconds, and then the first again. */
    CHECK(CASE("missing"));
    int gone_wind = 0, gone_crew = 0;
    for (int i = 0; i < 90; ++i) {
        CHECK(to(i));
        const bool wind = has("/known/wind", "true"), crew = has("/known/crew", "true");
        CHECK(wind || crew);
        gone_wind += !wind;
        gone_crew += !crew;
        CHECK(!wind == (i % 30 < 3));
    }
    CHECK(gone_wind == 9 && gone_crew == 9);

    /* Nothing new for a minute, and the source says that it is late. */
    CHECK(CASE("late") && to(1) && has("/source/w/state", "'mock'"));
    char kept[64];
    (void)snprintf(kept, sizeof kept, "%s", value("/shared/wind"));
    CHECK(to(3) && has("/source/w/state", "'late'") && has("/source/w/age", "3") && strcmp(value("/source/w/why"), "\"\"") && to(59.9) && !strcmp(kept, value("/shared/wind")) && has("/source/w/age", "59"));
    CHECK(to(60) && has("/source/w/state", "'mock'") && has("/source/w/age", "0"));

    /* A server does not know the limits; a field that is brought to them stays in them, and one of the program does. */
    CHECK(CASE("huge") && to(0) && has("/shared/wind", "60") && to(1) && has("/shared/wind", "600") && has("/shared/capped", "60") && has("/shared/crew", "9") && to(2) && has("/shared/wind", "1000000000000"));
    CHECK(CASE("below-zero") && to(0));
    for (int i = 0; i < 10; ++i) CHECK(to(i) && number("/shared/wind") <= -1 && number("/shared/depth") <= -1 && has("/shared/capped", "0") && strstr(row(1), " -"));

    CHECK(CASE("error") && to(0) && to(0.5) && has("/source/w/state", "'failed'") && has("/source/bell/state", "'failed'") && has("/source/w/why", "'the server answered 503'") && has("/known/wind", "false") && has("/shared/wind", "12"));
    CHECK(heard("/out/bad") == 1 && to(1) && heard("/out/bad") == 1);

    /* Everything in each frame. */
    CHECK(CASE("burst"));
    for (int i = 0; i < 60; ++i) CHECK(to(i / 60.0) && has("/source/w/state", "'mock'"));
    CHECK(heard("/out/new") == 60 && !mock("sunny", 0) && said("below-zero") && !strcmp(argand_scene_project_mocking(project), "burst"));
}

static void recorded(void)
{
#define TAPE(how) HEAD "'shared':[{'id':'n','kind':'number','low':0,'high':100,'by':'connection'},{'id':'t','kind':'text','by':'connection'}]," \
    "'connections':[{'id':'w','everyMs':1000,'take':[{'from':'/n','to':'n'},{'from':'/t','to':'t'}]}],'screens':[{'id':'a','commands':[]}]," \
    "'mock':{'on':true,'fields':{'n':{'how':" how "},'t':{'how':" how "}},'recordings':[{'connection':'w','lengthUs':4000000,'takes':[[0,{'n':20,'t':'a'}],[1500000,{'n':24,'t':'b'}],[3000000,{'n':22,'t':'c'}]]}]}}"
    CHECK(create(TAPE("'recorded'")) == ARGAND_RESULT_OK && to(0) && has("/shared/n", "20") && has("/shared/t", "'a'") && to(1.4) && has("/shared/n", "20") && to(1.5) && has("/shared/n", "24") && has("/shared/t", "'b'"));
    CHECK(to(2.9) && has("/source/w/age", "1") && to(3) && has("/shared/n", "22") && to(4) && has("/shared/n", "20") && to(4001.5) && has("/shared/n", "24"));
    /* Or new ones with its range and pace. */
    CHECK(create(TAPE("'like-recorded'")) == ARGAND_RESULT_OK);
    int texts = 0;
    for (int i = 0; i < 300; ++i) {
        CHECK(to(i) && number("/shared/n") >= 20 && number("/shared/n") <= 24);
        texts |= !strcmp(value("/shared/t"), "\"a\"") ? 1 : !strcmp(value("/shared/t"), "\"b\"") ? 2 : !strcmp(value("/shared/t"), "\"c\"") ? 4 : 8;
    }
    CHECK(texts == 7);
}

static void on_and_off(void)
{
    CHECK(create(crewed) == ARGAND_RESULT_OK && to(1) && deliver("w", "{\"wind\":14,\"name\":\"Pier\"}") && argand_scene_project_set(project, "crew", quoted("5")) == ARGAND_RESULT_OK && to(2) && has("/shared/wind", "14") && has("/shared/crew", "5"));
    CHECK(mock("huge", 0) && to(3) && has("/source/w/state", "'mock'") && has("/shared/crew", "9"));
    /* Nothing from outside is taken now, and what the program sets waits. */
    CHECK(!deliver("w", "{\"wind\":15}") && said("Mock data is on") && argand_scene_project_fault(project, "w", "gone") == ARGAND_RESULT_WRONG_PHASE && argand_scene_project_deliver(project, "none", quoted("1")) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_scene_project_set(project, "crew", quoted("6")) == ARGAND_RESULT_OK && argand_scene_project_set(project, "crew", quoted("10")) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_scene_project_set(project, "plain", quoted("8")) == ARGAND_RESULT_OK && to(4) && has("/shared/crew", "9") && has("/shared/plain", "8"));
    /* From one case to another while it runs. */
    CHECK(mock("empty", 0) && to(4.1) && has("/shared/name", "''") && mock("error", 0) && to(4.2) && has("/source/w/state", "'failed'") && has("/shared/name", "'Harbour'") && mock("everyday", 0) && to(4.3) && has("/source/w/state", "'mock'") && has("/known/wind", "true"));
    CHECK(mock(NULL, 0) && !argand_scene_project_mocking(project) && to(5) && has("/shared/crew", "6") && has("/known/crew", "true") && has("/shared/wind", "12") && has("/known/wind", "false") && has("/source/w/state", "'waiting'") && has("/source/w/age", "0") && has("/shared/plain", "8"));
    CHECK(deliver("w", "{\"wind\":16,\"name\":\"Pier\"}") && to(6) && has("/shared/wind", "16") && has("/source/w/state", "'live'"));
}

static void refused(void)
{
    static const struct { const char *mock, *why; } bad[] = {
        {"1", "$.mock: An object"}, {"{'speed':1}", "no member speed"}, {"{'on':1}", "$.mock.on"}, {"{'case':'sunny'}", "$.mock.case"}, {"{'seed':0}", "$.mock.seed"}, {"{'seed':4294967296}", "$.mock.seed"}, {"{'seed':1.5}", "$.mock.seed"},
        {"{'everyUs':1}", "$.mock.everyUs"}, {"{'fields':[]}", "$.mock.fields"}, {"{'fields':{'none':{}}}", "No shared field"}, {"{'fields':{'picked':{}}}", "not for the screens"}, {"{'fields':{'twice':{}}}", "not for the screens"},
        {"{'fields':{'wind':{'how':'jumps'}}}", "like-recorded"}, {"{'fields':{'wind':{'wild':2}}}", "wild"}, {"{'fields':{'wind':{'everyUs':0}}}", "everyUs"}, {"{'fields':{'wind':{'low':-1}}}", "low"}, {"{'fields':{'wind':{'high':61}}}", "high"},
        {"{'fields':{'wind':{'low':10,'high':9}}}", "high"}, {"{'fields':{'name':{'low':1}}}", "Only numbers"}, {"{'fields':{'wind':{'how':'recorded'}}}", "No recording"}, {"{'recordings':1}", "A list"},
        {"{'recordings':[{'connection':'x','lengthUs':1000000,'takes':[[0,{}]]}]}", "No connection"}, {"{'recordings':[{'connection':'w','takes':[[0,{}]]}]}", "lengthUs"}, {"{'recordings':[{'connection':'w','lengthUs':1000000}]}", "At least one"},
        {"{'recordings':[{'connection':'w','lengthUs':1000000,'takes':[[0]]}]}", "A time and"}, {"{'recordings':[{'connection':'w','lengthUs':1000000,'takes':[[1000000,{}]]}]}", "takes[0]"}, {"{'recordings':[{'connection':'w','lengthUs':1000000,'takes':[[5,{}],[5,{}]]}]}", "not after"},
        {"{'recordings':[{'connection':'w','lengthUs':1000000,'takes':[[0,{'none':1}]]}]}", "not there"}, {"{'recordings':[{'connection':'w','lengthUs':1000000,'takes':[[0,{'plain':1}]]}]}", "no connection sets"}, {"{'recordings':[{'connection':'w','lengthUs':1000000,'takes':[[0,{'wind':'x'}]]}]}", "no number"},
        {"{'recordings':[{'connection':'w','lengthUs':1000000,'takes':[[0,{'wind':1}]]},{'connection':'w','lengthUs':1000000,'takes':[[0,{'wind':1}]]}]}", "Two recordings"},
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        char document[16384];
        CHECK((size_t)snprintf(document, sizeof document, "%s%s%s%s,'mock':%s}", HEAD, FIELDS, SOURCES, SCREENS, bad[i].mock) < sizeof document);
        if (create(document) == ARGAND_RESULT_INVALID_ARGUMENT && !project && strstr(why, bad[i].why)) continue;
        fprintf(stderr, "for %s\n", bad[i].mock);
        CHECK(false);
    }
    static const char *const fields[] = {"{'id':'n','kind':'text','beyond':'show','by':'connection'}", "{'id':'n','kind':'number','beyond':'show','by':'program'}", "{'id':'n','kind':'number','beyond':'maybe','by':'connection'}"};
    for (int i = 0; i < 3; ++i) {
        char document[1024];
        (void)snprintf(document, sizeof document, "%s'shared':[%s],'screens':[{'id':'a','commands':[]}]}", HEAD, fields[i]);
        CHECK(create(document) == ARGAND_RESULT_INVALID_ARGUMENT && strstr(why, "beyond"));
    }
    /* A recording has at most 256 KiB. */
    static char long_one[400000];
    size_t n = (size_t)snprintf(long_one, sizeof long_one, "%s%s%s%s,\"mock\":{\"recordings\":[{\"connection\":\"w\",\"lengthUs\":60000000,\"takes\":[", HEAD, FIELDS, SOURCES, SCREENS);
    for (int i = 0; i < 9000; ++i) n += (size_t)snprintf(long_one + n, sizeof long_one - n, "%s[%d,{\"wind\":%d,\"name\":\"abc\"}]", i ? "," : "", i * 1000, i % 60);
    n += (size_t)snprintf(long_one + n, sizeof long_one - n, "]}]}}");
    for (size_t i = 0; i < n; ++i) if (long_one[i] == '\'') long_one[i] = '"';
    project = NULL;
    CHECK(argand_scene_project_create(NULL, (ArgandByteView){long_one, n}, NULL, &project, why, sizeof why) == ARGAND_RESULT_INVALID_ARGUMENT && strstr(why, "256 KiB"));
    CHECK(argand_scene_project_mock(NULL, "", 0) == ARGAND_RESULT_INVALID_ARGUMENT && !argand_scene_project_mocking(NULL));
    /* Where no source sets a field and none of the program's says how it moves, there is nothing to make up, and nothing says it was. */
    static const char *const alone[] = {
        HEAD "'screens':[{'id':'a','commands':[]}]}", HEAD "'screens':[{'id':'a','commands':[]}],'mock':{'on':true}}",
        HEAD "'shared':[{'id':'crew','kind':'number','first':3,'by':'program'}],'screens':[{'id':'a','commands':[]}],'mock':{'on':true,'case':'huge'}}"};
    for (size_t i = 0; i < sizeof alone / sizeof *alone; ++i) {
        CHECK(create(alone[i]) == ARGAND_RESULT_OK && !argand_scene_project_mocking(project) && to(1));
        CHECK(argand_scene_project_mock(project, "", 0) == ARGAND_RESULT_INVALID_ARGUMENT && said("nothing to make up") && !argand_scene_project_mocking(project));
        CHECK(mock(NULL, 0) && to(2));
    }
    CHECK(create(HEAD "'shared':[{'id':'crew','kind':'number','first':3,'by':'program'}],'screens':[{'id':'a','commands':[]}],'mock':{'on':true,'fields':{'crew':{'how':'steps'}}}}") == ARGAND_RESULT_OK && argand_scene_project_mocking(project) && to(1));
}

int main(void)
{
    nothing_changes();
    same_values();
    in_their_range();
    in_every_language();
    read_back();
    ways_to_move();
    awkward();
    recorded();
    on_and_off();
    refused();
    argand_scene_project_destroy(project);
    puts("mock data is the same at any rate, in its range, awkward when asked, and off unless asked");
    return 0;
}
