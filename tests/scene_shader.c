/* A shader in a scene's document, drawn by a painter made here: what is refused and leaves everything as it was, that a
 * number given to a uniform compiles nothing, what is shown where there is no painter or it fails, and that every program
 * is released with the element, the painter or the scene it belongs to. */
#include <argand/frame.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { fprintf(stderr, "line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); exit(EXIT_FAILURE); } } while (0)
#define OK(expression) CHECK((expression) == ARGAND_RESULT_OK)
#define RUN(json) OK(command(json))
#define REFUSED(json, words) do { CHECK(command(json) == ARGAND_RESULT_INVALID_ARGUMENT); CHECK(strstr(argand_scene_error(scene), words)); } while (0)

static ArgandScene *scene;

/* A painter that fills with a color a source names, its green the uniform `level`. */
typedef struct Painter { int programs, compiled, draws; bool fails; double time; size_t values; } Painter;
typedef struct Program { uint8_t red; } Program;

static ArgandResult compile(void *context, ArgandByteView source, void **program, char *why, size_t capacity)
{
    Painter *p = context;
    if (source.count >= 3 && !memcmp(source.data, "bad", 3)) {
        (void)snprintf(why, capacity, "0:3: no such word");
        return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    Program *made = malloc(sizeof *made);
    if (!made) return ARGAND_RESULT_ALLOCATION_FAILED;
    made->red = (uint8_t)source.data[0];
    ++p->programs;
    ++p->compiled;
    *program = made;
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(void *context, void *program, const ArgandShaderFrame *f, ArgandRgba *pixels)
{
    Painter *p = context;
    uint8_t green = 0;
    ++p->draws;
    p->time = f->time;
    p->values = f->value_count;
    if (p->fails) return ARGAND_RESULT_CALLBACK_FAILED;
    for (size_t i = 0; i < f->value_count; ++i)
        if (f->values[i].name.count == 5 && !memcmp(f->values[i].name.data, "level", 5)) green = (uint8_t)f->values[i].values[0];
    for (size_t i = 0; i < (size_t)f->columns * f->rows; ++i) pixels[i] = (ArgandRgba){((Program *)program)->red, green, 7, 255};
    return ARGAND_RESULT_OK;
}

static void let_go(void *context, void *program) { --((Painter *)context)->programs; free(program); }

static ArgandResult command(const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

static ArgandRgba at(int x, int y)
{
    const ArgandFrame *frame;
    ArgandCellView cell;
    OK(argand_scene_render(scene, (ArgandCellSize){12, 4}, &frame));
    OK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell));
    return cell.style.background;
}

static bool is(int red, int green, int blue)
{
    const ArgandRgba a = at(0, 0), b = at(11, 3);
    return a.red == red && a.green == green && a.blue == blue && !memcmp(&a, &b, sizeof a);
}

static void begin(void)
{
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
}

static void end(void) { argand_scene_destroy(scene); scene = NULL; }

#define GROUND "\"recolor\":{\"pairs\":[{\"from\":\"#010203\",\"to\":\"#405060\"}]}"
#define SHADE(id, shader) "{\"op\":\"shade\",\"id\":\"" id "\",\"parent\":\"page\",\"shader\":" shader "," GROUND "}"
#define PAGE "{\"op\":\"panel\",\"id\":\"base\",\"fill\":\"#010203\"}," \
    "{\"op\":\"box\",\"id\":\"page\",\"parent\":\"base\",\"kind\":\"stack\",\"item\":{\"growColumns\":true,\"growRows\":true}}"

static ArgandShaderPainter painter_of(Painter *p) { return (ArgandShaderPainter){p, compile, paint, let_go}; }

static void shown_and_changed(void)
{
    Painter p = {0}, other = {0};
    const ArgandShaderPainter first = painter_of(&p), second = painter_of(&other);
    begin();
    RUN("[" PAGE ",{\"op\":\"define\",\"path\":\"/n\",\"value\":40}," SHADE("s", "{\"source\":\"d\",\"values\":{\"level\":{\"expression\":{\"path\":\"/n\"}}}}") "]");
    CHECK(is(0x40, 0x50, 0x60));        /* Nothing draws shaders yet: what is named beside it. */
    OK(argand_scene_set_shader_painter(scene, &first));
    CHECK(p.compiled == 0);             /* Not before it is wanted. */
    CHECK(is('d', 40, 7));
    CHECK(p.compiled == 1 && p.programs == 1 && p.draws == 1);

    /* A number is no new program. */
    RUN("{\"op\":\"set\",\"path\":\"/n\",\"value\":90}");
    CHECK(is('d', 90, 7));
    CHECK(p.compiled == 1 && p.draws == 2);
    /* Nor is a picture of a scene that stands still another one. */
    (void)at(3, 3);
    CHECK(p.draws == 2);

    /* Another source is, and the one before is let go. */
    RUN(SHADE("s", "{\"source\":\"h\",\"values\":{\"level\":[3],\"more\":[1,2,3]}}"));
    CHECK(is('h', 3, 7) && p.values == 2);
    CHECK(p.compiled == 2 && p.programs == 1);
    /* A uniform that is no longer given has the shader's own value again, which only a new program has. */
    RUN(SHADE("s", "{\"source\":\"h\",\"values\":{\"more\":[1,2,3]}}"));
    CHECK(is('h', 0, 7) && p.values == 1);
    CHECK(p.compiled == 3 && p.programs == 1);

    /* Refused, with the compiler's words, and what was there stays: the picture, its program, and a second change made with it. */
    REFUSED("[{\"op\":\"shade\",\"id\":\"s\",\"shader\":{\"source\":\"k\",\"values\":{\"level\":[9]}}}," SHADE("t", "{\"source\":\"bad\"}") "]", "no such word");
    CHECK(strstr(argand_scene_error(scene), "element t.shader.source"));
    CHECK(is('h', 0, 7) && p.programs == 1 && p.values == 1);

    /* The painter is the host's choice: it outlasts a restore and a reset, and another takes its place. */
    ArgandJsonWriter *w;
    OK(argand_json_writer_create(NULL, 0, &w));
    OK(argand_scene_snapshot(scene, w));
    const ArgandByteView text = argand_json_writer_view(w);
    OK(argand_scene_restore(scene, text));
    CHECK(is('h', 0, 7) && p.programs == 1);
    RUN("{\"op\":\"reset\"}");
    CHECK(p.programs == 0);
    OK(argand_scene_restore(scene, text));
    CHECK(is('h', 0, 7) && p.programs == 1);
    argand_json_writer_destroy(w);
    OK(argand_scene_set_shader_painter(scene, &second));
    CHECK(p.programs == 0 && is('h', 0, 7) && other.programs == 1);
    OK(argand_scene_set_shader_painter(scene, NULL));
    CHECK(other.programs == 0 && is(0x40, 0x50, 0x60));
    OK(argand_scene_set_shader_painter(scene, &first));

    /* One that fails while it draws is not asked again. */
    CHECK(is('h', 0, 7));
    p.fails = true;
    RUN("{\"op\":\"shade\",\"id\":\"s\",\"shader\":{\"source\":\"h\",\"values\":{\"more\":[4]}}}");
    CHECK(is(0x40, 0x50, 0x60) && p.programs == 0);
    const int asked = p.draws;
    RUN("{\"op\":\"shade\",\"id\":\"s\",\"repaintUs\":1}");
    CHECK(is(0x40, 0x50, 0x60) && p.draws == asked);
    p.fails = false;

    /* The other ways take its place and give it up again, and an element takes its program with it. */
    RUN("[{\"op\":\"remove\",\"id\":\"s\"}," SHADE("u", "{\"source\":\"z\"}") "]");
    CHECK(is('z', 0, 7) && p.programs == 1);
    RUN("{\"op\":\"remove\",\"id\":\"u\"}");
    CHECK(p.programs == 0 && is(1, 2, 3));
    RUN("[{\"op\":\"shade\",\"id\":\"v\",\"parent\":\"page\",\"shader\":{\"source\":\"a\"}},{\"op\":\"shade\",\"id\":\"x\",\"parent\":\"page\",\"shader\":{\"source\":\"b\"}}]");
    CHECK(is('b', 0, 7) && p.programs == 2);
    end();
    CHECK(p.programs == 0 && other.programs == 0);
}

/* A source that was taken in when nothing could refuse it: shown as its fallback, and no hindrance to a change that is
 * refused for a reason of its own and has to be undone. */
static void taken_unseen(void)
{
    Painter p = {0};
    const ArgandShaderPainter painter = painter_of(&p);
    begin();
    RUN("[" PAGE "," SHADE("s", "{\"source\":\"bad\"}") "]");
    OK(argand_scene_set_shader_painter(scene, &painter));
    CHECK(is(0x40, 0x50, 0x60) && p.programs == 0);
    REFUSED("[{\"op\":\"shade\",\"id\":\"s\",\"shader\":{\"source\":\"k\"}}," SHADE("t", "{\"source\":\"bad\"}") "]", "no such word");
    CHECK(is(0x40, 0x50, 0x60) && p.programs == 0);
    RUN("{\"op\":\"shade\",\"id\":\"s\",\"repaintUs\":5}");
    CHECK(is(0x40, 0x50, 0x60));
    RUN("{\"op\":\"shade\",\"id\":\"s\",\"shader\":{\"source\":\"k\"}}");
    CHECK(is('k', 0, 7) && p.programs == 1);
    end();
    CHECK(p.programs == 0);
}

static void clock_and_still(void)
{
    Painter p = {0};
    const ArgandShaderPainter painter = painter_of(&p);
    begin();
    OK(argand_scene_set_shader_painter(scene, &painter));
    RUN("[" PAGE "," SHADE("s", "{\"source\":\"c\",\"speed\":2}") ",{\"op\":\"shade\",\"id\":\"s\",\"repaintUs\":100000}]");
    OK(argand_scene_advance(scene, 3000000, ARGAND_MOTION_FULL));
    CHECK(is('c', 0, 7) && p.time > 5.999 && p.time < 6.001);
    RUN("{\"op\":\"shade\",\"id\":\"s\",\"shader\":{\"source\":\"c\",\"paused\":true,\"stillUs\":500000}}");
    CHECK(is('c', 0, 7) && p.time > .499 && p.time < .501);
    const int drawn = p.draws;
    OK(argand_scene_advance(scene, 4000000, ARGAND_MOTION_FULL));
    CHECK(is('c', 0, 7) && p.draws == drawn);
    end();
}

static void refusals(void)
{
    static const char *const wrong[][2] = {
        {SHADE("s", "{}"), "source"},
        {SHADE("s", "{\"source\":\"\"}"), "shader.source"},
        {SHADE("s", "{\"source\":\"a\",\"speed\":-1}"), "speed"},
        {SHADE("s", "{\"source\":\"a\",\"glyphs\":\"triangles\"}"), "glyphs"},
        {SHADE("s", "{\"source\":\"a\",\"values\":{\"level\":true}}"), "level"},
        {SHADE("s", "{\"source\":\"a\",\"values\":{\"level\":[]}}"), "level"},
        {SHADE("s", "{\"source\":\"a\",\"values\":{\"level\":[\"4\"]}}"), "level"},
        {SHADE("s", "{\"source\":\"a\",\"values\":{\"level\":[1e39]}}"), "shader.values.level"},
        {SHADE("s", "{\"source\":\"a\",\"values\":{\"1st\":[4]}}"), "shader.values.1st"},
        {"{\"op\":\"shade\",\"id\":\"s\",\"parent\":\"page\",\"shader\":{\"source\":\"a\"},\"background\":\"aurora\"," GROUND "}", "one of"},
        {"{\"op\":\"shade\",\"id\":\"s\",\"parent\":\"page\"}", "required"},
        {SHADE("s", "{\"source\":\"abc\",\"maxSourceBytes\":2}"), "3 bytes of source: at most 2 (maxSourceBytes)"},
        {SHADE("s", "{\"source\":\"a\",\"maxValues\":1,\"values\":{\"a\":1,\"b\":2}}"), "2 values: at most 1 (maxValues)"},
        {SHADE("s", "{\"source\":\"a\",\"maxComponents\":2,\"values\":{\"a\":[1,2,3]}}"), "3 numbers: at most 2 (maxComponents)"},
    };
    Painter p = {0};
    ArgandShaderPainter half = painter_of(&p);
    half.draw = NULL;
    begin();
    CHECK(argand_scene_set_shader_painter(NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_scene_set_shader_painter(scene, &half) == ARGAND_RESULT_INVALID_ARGUMENT);
    half = painter_of(&p);
    OK(argand_scene_set_shader_painter(scene, &half));
    RUN("[" PAGE "]");
    for (size_t i = 0; i < sizeof wrong / sizeof *wrong; ++i) {
        REFUSED(wrong[i][0], wrong[i][1]);
        CHECK(is(1, 2, 3) && p.programs == 0);
    }
    /* Raised, a list longer than the stock 1024 is taken. */
    static char longer[16384];
    size_t at = (size_t)snprintf(longer, sizeof longer, "{\"op\":\"shade\",\"id\":\"s\",\"parent\":\"page\",\"shader\":{\"source\":\"a\",\"maxComponents\":1100,\"values\":{\"a\":[");
    for (int i = 0; i < 1100; ++i) at += (size_t)snprintf(longer + at, sizeof longer - at, i ? ",%d" : "%d", i % 10);
    snprintf(longer + at, sizeof longer - at, "]}}," GROUND "}");
    RUN(longer);
    end();
}

int main(void)
{
    shown_and_changed();
    taken_unseen();
    clock_and_still();
    refusals();
    puts("scene shader: drawn, changed, refused and released");
    return 0;
}
