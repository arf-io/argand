/* Shaders on a graphics processor: the picture point for point and the right way up, what a shader is told, its own
 * uniforms, variables that nobody gave a value, a source that is wrong, and two programs in turn. Models, against the
 * processor's own painter. Where no processor opens it checks what is refused and is skipped. */
#include <argand/gpu.h>
#include <argand/model_view.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { fprintf(stderr, "line %d: %s\n", __LINE__, #condition); exit(EXIT_FAILURE); } } while (0)
#define OK(expression) CHECK((expression) == ARGAND_RESULT_OK)
#define REFUSED(expression) CHECK((expression) == ARGAND_RESULT_INVALID_ARGUMENT)

enum { COLUMNS = 8, ROWS = 6 };
static ArgandRgba pixels[COLUMNS * ROWS];
static char why[ARGAND_SHADER_WHY_BYTES];

static void *made(const ArgandShaderPainter *painter, const char *source)
{
    void *program = NULL;
    const ArgandResult result = painter->compile(painter->context, (ArgandByteView){source, strlen(source)}, &program, why, sizeof why);
    if (result != ARGAND_RESULT_OK) fprintf(stderr, "%s\n", why);
    CHECK(result == ARGAND_RESULT_OK && program);
    return program;
}

static void drawn(const ArgandShaderPainter *painter, void *program, ArgandShaderFrame frame)
{
    frame.columns = COLUMNS;
    frame.rows = ROWS;
    if (!frame.scale) frame.scale = 1;
    memset(pixels, 7, sizeof pixels);
    OK(painter->draw(painter->context, program, &frame, pixels));
}

static void is(int x, int y, int red, int green, int blue)
{
    const ArgandRgba c = pixels[y * COLUMNS + x];
    if (abs(c.red - red) > 1 || abs(c.green - green) > 1 || abs(c.blue - blue) > 1) {
        fprintf(stderr, "point %d %d is %d %d %d, not %d %d %d\n", x, y, c.red, c.green, c.blue, red, green, blue);
        exit(EXIT_FAILURE);
    }
}

/* ---- models ------------------------------------------------------------ */

enum { WIDE = 48, HIGH = 32 };

static ArgandPaintedVertex corner(float x, float y, float z, float nx, float nz, ArgandRgba color)
{
    return (ArgandPaintedVertex){.position = {x, y, z}, .normal = {nx, 0, nz}, .color = color};
}

/* How many points of two pictures are further apart than rounding takes them. */
static int apart(const ArgandRgba *a, const ArgandRgba *b)
{
    int count = 0;
    for (int i = 0; i < WIDE * HIGH; ++i)
        count += abs(a[i].red - b[i].red) > 3 || abs(a[i].green - b[i].green) > 3 || abs(a[i].blue - b[i].blue) > 3 || a[i].alpha != b[i].alpha;
    return count;
}

/* How many drawn points of a have none of their color in b, there or next to it. Which of two points a line takes that
 * runs between them is the graphics processor's to say. */
static int astray(const ArgandRgba *a, const ArgandRgba *b)
{
    int count = 0;
    for (int k = 0; k < WIDE * HIGH; ++k) {
        bool found = !a[k].alpha;
        for (int y = k / WIDE - 1; y <= k / WIDE + 1 && !found; ++y)
            for (int x = k % WIDE - 1; x <= k % WIDE + 1 && !found; ++x) {
                if (x < 0 || y < 0 || x >= WIDE || y >= HIGH) continue;
                const ArgandRgba c = b[y * WIDE + x];
                found = c.alpha && abs(c.red - a[k].red) <= 8 && abs(c.green - a[k].green) <= 8 && abs(c.blue - a[k].blue) <= 8;
            }
        count += !found;
    }
    return count;
}

static void models(const ArgandShaderPainter *gpu)
{
    const ArgandShaderPainter cpu = argand_model_painter(NULL);
    const ArgandRgba amber = {230, 150, 60, 255}, teal = {40, 140, 140, 255};
    /* Two triangles that go through each other, the second seen from behind, and one that is further than the furthest plane. */
    const ArgandPaintedVertex faces[] = {corner(-2, -1, -5, -.6f, .8f, amber), corner(2, -1, -3, .6f, .8f, amber), corner(0, 1.6f, -4, 0, 1, teal),
                                         corner(-1.5f, 1, -3.4f, 0, -1, teal), corner(1.5f, 1, -4.4f, 0, -1, teal), corner(0, -1.5f, -4, 0, -1, amber),
                                         corner(-9, -9, -90, 0, 1, amber), corner(9, -9, -90, 0, 1, amber), corner(0, 9, -90, 0, 1, amber)};
    const ArgandPaintedVertex lines[] = {corner(-2, -1, -4, 0, 0, amber), corner(2, 1, -4, 0, 0, teal)}, dots[] = {corner(1, .5f, -4, 0, 0, amber)};
    ArgandPaintedView view = {.columns = WIDE, .rows = HIGH, .view = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, .light = {0, .6f, .8f}, .ambient = .2f,
                              .tint = {255, 240, 230, 255}, .background = {9, 8, 7, 0}, .point = 4};
    const float near = 1, far = 20;
    view.project[0] = 2;
    view.project[5] = 3;
    view.project[10] = -(far + near) / (far - near);
    view.project[11] = -1;
    view.project[14] = -2 * far * near / (far - near);
    const struct { ArgandPaintedKind kind; const ArgandPaintedVertex *vertices; size_t count; int apart, least; } cases[] = {
        {ARGAND_PAINTED_TRIANGLES, faces, sizeof faces / sizeof *faces, 24, 300}, {ARGAND_PAINTED_LINES, lines, 2, 0, 30}, {ARGAND_PAINTED_POINTS, dots, 1, 0, 16}};
    static ArgandRgba ours[WIDE * HIGH], theirs[WIDE * HIGH];
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        void *a = NULL, *b = NULL;
        OK(gpu->load_model(gpu->context, cases[i].kind, cases[i].vertices, cases[i].count, &a));
        OK(cpu.load_model(cpu.context, cases[i].kind, cases[i].vertices, cases[i].count, &b));
        OK(gpu->draw_model(gpu->context, a, &view, theirs));
        OK(cpu.draw_model(cpu.context, b, &view, ours));
        int drawn_points = 0;
        for (int k = 0; k < WIDE * HIGH; ++k) drawn_points += theirs[k].alpha == 255;
        const int other = cases[i].kind == ARGAND_PAINTED_LINES ? astray(ours, theirs) + astray(theirs, ours) : apart(ours, theirs);
        printf("model %zu: %d points drawn, %d apart from the processor's\n", i, drawn_points, other);
        CHECK(drawn_points >= cases[i].least && other <= cases[i].apart);
        CHECK(theirs[0].red == 9 && theirs[0].green == 8 && theirs[0].blue == 7 && !theirs[0].alpha);
        gpu->release_model(gpu->context, a);
        cpu.release_model(cpu.context, b);
    }
    void *none = NULL, *nothing = NULL;
    REFUSED(gpu->load_model(gpu->context, (ArgandPaintedKind)7, faces, 3, &none));
    REFUSED(gpu->load_model(gpu->context, ARGAND_PAINTED_TRIANGLES, NULL, 3, &none));
    OK(gpu->load_model(gpu->context, ARGAND_PAINTED_TRIANGLES, NULL, 0, &nothing));
    OK(gpu->draw_model(gpu->context, nothing, &view, theirs));
    CHECK(theirs[WIDE * HIGH / 2].red == 9);
    view.columns = 0;
    REFUSED(gpu->draw_model(gpu->context, nothing, &view, theirs));
    gpu->release_model(gpu->context, nothing);
    gpu->release_model(gpu->context, NULL);
}

int main(void)
{
    ArgandGpu *gpu = NULL;
    ArgandGpuInfo info;
    REFUSED(argand_gpu_open(NULL, NULL));
    REFUSED(argand_gpu_info(NULL, &info));
    argand_gpu_close(NULL);
    CHECK(!argand_gpu_shader_painter(NULL).draw && !argand_gpu_shader_painter(NULL).compile);
    const ArgandResult opened = argand_gpu_open(NULL, &gpu);
    if (opened == ARGAND_RESULT_UNSUPPORTED_CAPABILITY) {
        CHECK(!gpu);
        printf("no graphics processor opens here: nothing was drawn\n");
        return 77;
    }
    OK(opened);
    REFUSED(argand_gpu_info(gpu, NULL));
    OK(argand_gpu_info(gpu, &info));
    CHECK(*info.renderer && *info.version);
    printf("%s, %s%s\n", info.renderer, info.version, info.software ? ", drawn with the processor" : "");
    const ArgandShaderPainter painter = argand_gpu_shader_painter(gpu);

    /* Shadertoy counts from the lower left; the first row that comes back is the upper one. */
    void *place = made(&painter, "void mainImage(out vec4 c, in vec2 at) { c = vec4(floor(at) / 255.0 * 10.0, iResolution.x / 255.0, 1.0); }");
    drawn(&painter, place, (ArgandShaderFrame){0});
    for (int y = 0; y < ROWS; ++y) for (int x = 0; x < COLUMNS; ++x) is(x, y, x * 10, (ROWS - 1 - y) * 10, COLUMNS);
    /* With two points to one of its own, the same size of picture is half as many across. */
    drawn(&painter, place, (ArgandShaderFrame){.scale = 2});
    is(7, 0, 30, 20, COLUMNS / 2);

    void *clock = made(&painter, "void mainImage(out vec4 c, in vec2 at) { c = vec4(iTime / 10.0, iTimeDelta, float(iFrame) / 255.0, 1.0); }");
    drawn(&painter, clock, (ArgandShaderFrame){.time = 5, .delta = .2, .frame = 9});
    is(3, 3, 128, 51, 9);

    /* Its own uniforms, by name; one it does not have is no failure. */
    static const float gain = .5f, bands[3] = {.2f, .4f, .6f}, tint[3] = {1, .2f, .4f};
    const ArgandShaderValue values[] = {{{"gain", 4}, &gain, 1}, {{"bands", 5}, bands, 3}, {{"tint", 4}, tint, 3}, {{"other", 5}, &gain, 1}};
    void *own = made(&painter, "uniform float gain; uniform float bands[3]; uniform vec3 tint;\nvoid mainImage(out vec4 c, in vec2 at) { c = vec4(tint * gain, 1.0); if (at.x > 4.0) c.rgb = vec3(bands[0], bands[1], bands[2]); }");
    drawn(&painter, own, (ArgandShaderFrame){.values = values, .value_count = 4});
    is(0, 0, 128, 26, 51);
    is(7, 0, 51, 102, 153);

    /* Whole numbers are rounded, and past the stock limit of numbers to a name (1024) they still arrive. */
    static float wholes[260 * 4];
    wholes[259 * 4 + 3] = 50.7f;
    static const float rounded = 127.6f;
    const ArgandShaderValue counted[] = {{{"whole", 5}, &rounded, 1}, {{"many", 4}, wholes, 260 * 4}};
    void *ints = made(&painter, "uniform int whole; uniform ivec4 many[260];\nvoid mainImage(out vec4 c, in vec2 at) { c = vec4(float(whole) / 255.0, float(many[259].w) / 255.0, 0.0, 1.0); }");
    drawn(&painter, ints, (ArgandShaderFrame){.values = counted, .value_count = 2});
    is(3, 3, 128, 51, 0);

    /* Many shaders add to variables they never set, which is zero where they were written and anything elsewhere. */
    void *zero = made(&painter, "void mainImage(out vec4 c, in vec2 at) { vec3 sum; float n; for (int i = 0; i < 4; i++) { float part; part += 0.05; sum += part; n += 0.1; } c = vec4(sum.x, n, sum.z, 1.0); }");
    drawn(&painter, zero, (ArgandShaderFrame){0});
    is(4, 4, 51, 102, 51);

    /* A fault is said with its line in the source as it was given. */
    static const char wrong[] = "void mainImage(out vec4 c, in vec2 at)\n{\n    c = nothing;\n}\n";
    void *none = &gpu;
    REFUSED(painter.compile(painter.context, (ArgandByteView){wrong, sizeof wrong - 1}, &none, why, sizeof why));
    CHECK(strstr(why, "nothing") && strchr(why, '3'));
    static const char empty[] = "float nobody_calls_it() { return 1.0; }";
    REFUSED(painter.compile(painter.context, (ArgandByteView){empty, sizeof empty - 1}, &none, why, sizeof why));
    CHECK(*why);

    /* One after another, each is what it was. */
    drawn(&painter, place, (ArgandShaderFrame){0});
    is(7, 0, 70, 50, COLUMNS);
    drawn(&painter, own, (ArgandShaderFrame){.values = values, .value_count = 4});
    is(0, 0, 128, 26, 51);

    /* And as cells. */
    ArgandShader *shader;
    static const char halves[] = "void mainImage(out vec4 c, in vec2 at) { c = at.y > iResolution.y / 2.0 ? vec4(1, 0, 0, 1) : vec4(0, 0, 1, 1); }";
    OK(argand_shader_create(&(ArgandShaderOptions){.painter = painter, .source = {halves, sizeof halves - 1}, .glyphs = ARGAND_GLYPHS_HALF_BLOCK}, why, &shader));
    ArgandShadeCell cell = {0};
    bool keep = true;
    OK(argand_shader_shade(shader, &(ArgandShadeSample){.size = {4, 2}}, &cell, &keep));
    CHECK(argand_shader_drawn(shader) && cell.style.foreground.red == 255 && !cell.style.foreground.blue);
    argand_shader_destroy(shader);

    models(&painter);
    drawn(&painter, place, (ArgandShaderFrame){0});    /* A shader after a model. */
    is(7, 0, 70, 50, COLUMNS);

    void *const programs[] = {place, clock, own, ints, zero};
    for (size_t i = 0; i < sizeof programs / sizeof *programs; ++i) painter.release(painter.context, programs[i]);
    argand_gpu_close(gpu);
    return 0;
}
