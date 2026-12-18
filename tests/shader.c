/* A shader in cells, drawn by a painter made here: what is refused, the moments it is asked for, the picture the right way
 * up, that a cell whose points stood still is what it would be if it were drawn anew, the values of its uniforms, and the
 * fallback where a painter cannot draw. */
#include <argand/shader.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { fprintf(stderr, "line %d: %s\n", __LINE__, #condition); exit(EXIT_FAILURE); } } while (0)
#define OK(expression) CHECK((expression) == ARGAND_RESULT_OK)
#define REFUSED(expression) CHECK((expression) == ARGAND_RESULT_INVALID_ARGUMENT)
#define TEXT(words) ((ArgandByteView){words, sizeof words - 1})

/* ---- a painter, and an allocator that counts -------------------------- */

typedef enum Picture { HALVES, MOVING, OUTLINED, CREEPING } Picture;
typedef struct Painter {
    Picture picture;
    int programs, draws, fail_at;       /* fail_at counts draws from 1; zero never fails */
    ArgandShaderFrame last;
    float level;
} Painter;

static ArgandResult compile(void *context, ArgandByteView source, void **program, char *why, size_t capacity)
{
    Painter *p = context;
    if (source.count == 4 && !memcmp(source.data, "none", 4)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (source.count == 6 && !memcmp(source.data, "silent", 6)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (source.count == 7 && !memcmp(source.data, "nothing", 7)) return ARGAND_RESULT_OK;
    if (source.count == 3 && !memcmp(source.data, "bad", 3)) {
        (void)snprintf(why, capacity, "0:3: no such word");
        return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    ++p->programs;
    *program = p;
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(void *context, void *program, const ArgandShaderFrame *f, ArgandRgba *pixels)
{
    Painter *p = context;
    CHECK(program == p);
    p->last = *f;
    for (size_t i = 0; i < f->value_count; ++i)
        if (f->values[i].name.count == 5 && !memcmp(f->values[i].name.data, "level", 5)) p->level = f->values[i].values[0];
    if (++p->draws == p->fail_at) return ARGAND_RESULT_CALLBACK_FAILED;
    for (uint32_t y = 0; y < f->rows; ++y)
        for (uint32_t x = 0; x < f->columns; ++x) {
            ArgandRgba c = y < f->rows / 2 ? (ArgandRgba){255, 0, 0, 255} : (ArgandRgba){0, 0, 255, 255};
            if (p->picture == MOVING) {
                /* The left stands still, with an edge across it; on the right a disc goes by. */
                const double u = (double)x / f->scale, v = (double)y / f->scale, dx = u - 30 - f->time * 9, dy = v - 24;
                if (x < f->columns / 2) c = u * 2 > v ? (ArgandRgba){20, 90, 160, 255} : (ArgandRgba){230, 200, 90, 255};
                else c = dx * dx + dy * dy < 90 ? (ArgandRgba){250, 250, 250, 255} : (ArgandRgba){(uint8_t)(u * 2), 10, (uint8_t)(v * 3), 255};
            }
            /* A surface with a slanted edge, which says so when level is set, before a ground that comes close to its color
             * and leaves it again, with specks going through both. */
            if (p->picture == OUTLINED) {
                const double u = (double)x / f->scale, v = (double)y / f->scale;
                const int sway = (int)(90 + 80 * sin(f->time * 5 + u * .2)), speck = ((int)(u + f->time * 11) * 7 + (int)v * 13) % 17 == 0 ? 60 : 0;
                const bool on = u * 1.3 + v > 42;
                c = on ? (ArgandRgba){(uint8_t)(150 + speck), 120, 90, 255} : (ArgandRgba){(uint8_t)(sway + speck), (uint8_t)sway, 90, 255};
                if (on && p->level > 0) c.alpha = 0;
            }
            /* An edge that moves by less than a point in every picture. */
            if (p->picture == CREEPING) c = (double)x / f->scale > 20.2 + f->time * .4 ? (ArgandRgba){240, 240, 240, 255} : (ArgandRgba){30, 30, 60, 255};
            pixels[y * (size_t)f->columns + x] = c;
        }
    return ARGAND_RESULT_OK;
}

static void let_go(void *context, void *program) { Painter *p = context; CHECK(program == p); --p->programs; }

typedef struct Heap { size_t held; int left; } Heap;    /* left: how many more it gives; below zero, no end */
static void *heap_take(void *context, size_t bytes, size_t alignment)
{
    Heap *h = context;
    (void)alignment;
    if (!h->left) return NULL;
    if (h->left > 0) --h->left;
    h->held += bytes;
    return malloc(bytes);
}
static void heap_give(void *context, void *address, size_t bytes, size_t alignment)
{
    Heap *h = context;
    (void)alignment;
    if (address) h->held -= bytes;
    free(address);
}

static ArgandShader *make(Painter *painter, ArgandShaderOptions options)
{
    ArgandShader *shader = NULL;
    options.painter = (ArgandShaderPainter){painter, compile, paint, let_go};
    if (!options.source.data) options.source = TEXT("a picture");
    OK(argand_shader_create(&options, NULL, &shader));
    return shader;
}

enum { COLUMNS = 40, ROWS = 12 };
static const ArgandCellSize region = {COLUMNS, ROWS};

static ArgandResult cell(ArgandShader *shader, int x, int y, ArgandTimeUs now, ArgandGlyphStyle glyphs, ArgandMotionPolicy motion, ArgandShadeCell *out, bool *keep)
{
    const ArgandShadeSample sample = {.position = {x, y}, .size = region, .now = now, .motion = motion, .glyphs = glyphs};
    *out = (ArgandShadeCell){.glyph = {"b", 1}, .columns = 1};
    *keep = true;
    return argand_shader_shade(shader, &sample, out, keep);
}

static void page(ArgandShader *shader, ArgandTimeUs now, ArgandGlyphStyle glyphs, ArgandShadeCell cells[ROWS][COLUMNS])
{
    for (int y = 0; y < ROWS; ++y)
        for (int x = 0; x < COLUMNS; ++x) {
            bool keep;
            OK(cell(shader, x, y, now, glyphs, ARGAND_MOTION_FULL, &cells[y][x], &keep));
            CHECK(keep);
        }
}

static bool color_is(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }
static bool same(const ArgandShadeCell *a, const ArgandShadeCell *b)
{
    return a->columns == b->columns && a->glyph.count == b->glyph.count && !memcmp(a->glyph.data, b->glyph.data, a->glyph.count) &&
           color_is(a->style.foreground, b->style.foreground) && color_is(a->style.background, b->style.background);
}

/* ---- the cases -------------------------------------------------------- */

static void refusals(void)
{
    Painter painter = {0};
    const ArgandShaderPainter whole = {&painter, compile, paint, let_go};
    ArgandShader *shader;
    char why[ARGAND_SHADER_WHY_BYTES];
    const ArgandShaderOptions good = {.painter = whole, .source = TEXT("a picture")};
    REFUSED(argand_shader_create(NULL, why, &shader));
    REFUSED(argand_shader_create(&good, why, NULL));
#define WITH(change) do { ArgandShaderOptions o = good; change; shader = (ArgandShader *)&painter; REFUSED(argand_shader_create(&o, why, &shader)); CHECK(!shader); } while (0)
    WITH(o.source.count = 0);
    WITH(o.source.data = NULL);
    WITH(o.source = ((ArgandByteView){"a\0b", 3}));
    WITH(o.speed = -1);
    WITH(o.speed = 1001);
    WITH(o.speed = INFINITY);
    WITH(o.glyphs = (ArgandGlyphStyle)(ARGAND_GLYPHS_SHAPES_SEXTANTS + 1));
    WITH(o.painter.draw = NULL);
    WITH(o.painter.compile = NULL);
    WITH(o.source = TEXT("bad"));
    CHECK(!strcmp(why, "0:3: no such word"));
    WITH(o.source = TEXT("silent"));
    CHECK(*why);
#undef WITH
    CHECK(argand_shader_create(&(ArgandShaderOptions){.painter = whole, .source = TEXT("nothing")}, why, &shader) == ARGAND_RESULT_CALLBACK_FAILED && !shader);
    CHECK(!painter.programs && !painter.draws);
    OK(argand_shader_create(&good, why, &shader));
    CHECK(!*why && argand_shader_drawn(shader) && painter.programs == 1);
    ArgandShadeCell out;
    bool keep;
    const int beside[4][2] = {{-1, 0}, {0, -1}, {COLUMNS, 0}, {0, ROWS}};
    for (int i = 0; i < 4; ++i) REFUSED(cell(shader, beside[i][0], beside[i][1], 0, ARGAND_GLYPHS_AS_DRAWN, ARGAND_MOTION_FULL, &out, &keep));
    const ArgandShadeSample sample = {.size = region}, wide = {.size = {8192, 1}};
    REFUSED(argand_shader_shade(NULL, &sample, &out, &keep));
    REFUSED(argand_shader_shade(shader, NULL, &out, &keep));
    REFUSED(argand_shader_shade(shader, &sample, NULL, &keep));
    REFUSED(argand_shader_shade(shader, &sample, &out, NULL));
    CHECK(argand_shader_shade(shader, &wide, &out, &keep) == ARGAND_RESULT_OUT_OF_RANGE && argand_shader_drawn(shader));
    CHECK(!painter.draws);
    argand_shader_destroy(shader);
    argand_shader_destroy(NULL);
    CHECK(!painter.programs && !argand_shader_drawn(NULL));
}

static void moments(void)
{
    Painter painter = {0};
    ArgandShadeCell cells[ROWS][COLUMNS], one;
    bool keep;
    ArgandShader *shader = make(&painter, (ArgandShaderOptions){.speed = 2});
    page(shader, 1000000, ARGAND_GLYPHS_HALF_BLOCK, cells);
    CHECK(painter.draws == 1 && painter.last.columns == COLUMNS * 2 && painter.last.rows == ROWS * 4 && painter.last.scale == 1);
    CHECK(painter.last.time == 2 && !painter.last.frame && painter.last.delta == 1.0 / 60);
    /* The first row is the upper one. */
    CHECK(color_is(cells[0][0].style.foreground, (ArgandRgba){255, 0, 0, 255}) && color_is(cells[ROWS - 1][0].style.background, (ArgandRgba){0, 0, 255, 255}));
    page(shader, 1000000, ARGAND_GLYPHS_HALF_BLOCK, cells);
    CHECK(painter.draws == 1);
    page(shader, 1250000, ARGAND_GLYPHS_HALF_BLOCK, cells);
    CHECK(painter.draws == 2 && painter.last.frame == 1 && fabs(painter.last.delta - .5) < 1e-12);
    /* Finer characters ask for more points to a cell, and the shader's own size stays what it was. */
    page(shader, 1250000, ARGAND_GLYPHS_AS_DRAWN, cells);
    CHECK(painter.draws == 3 && painter.last.scale == 2 && painter.last.columns / painter.last.scale == COLUMNS * 2);
    page(shader, 1250000, ARGAND_GLYPHS_WEDGE, cells);
    CHECK(painter.last.scale == 2);
    page(shader, 1250000, ARGAND_GLYPHS_OCTANT, cells);
    CHECK(painter.last.scale == 1);
    /* Where motion is reduced, one moment, whatever the clock says. */
    const int before = painter.draws;
    for (int i = 0; i < 3; ++i) OK(cell(shader, 3, 3, i * 100000, ARGAND_GLYPHS_OCTANT, ARGAND_MOTION_REDUCED, &one, &keep));
    CHECK(painter.draws == before + 1 && painter.last.time == 16);
    argand_shader_destroy(shader);
    shader = make(&painter, (ArgandShaderOptions){.paused = true, .still = 3000000});
    for (int i = 0; i < 3; ++i) OK(cell(shader, 3, 3, i * 100000, ARGAND_GLYPHS_AS_DRAWN, ARGAND_MOTION_FULL, &one, &keep));
    CHECK(painter.draws == before + 2 && painter.last.time == 3);
    argand_shader_destroy(shader);
    CHECK(!painter.programs);
}

static bool same_glyph(const ArgandShadeCell *a, const ArgandShadeCell *b)
{
    return a->glyph.count == b->glyph.count && !memcmp(a->glyph.data, b->glyph.data, a->glyph.count);
}

static bool is_braille(const ArgandShadeCell *c) { return c->glyph.count == 3 && !memcmp(c->glyph.data, "\xe2", 1) && ((unsigned char)c->glyph.data[1] & 0xfc) == 0xa0; }

/* What is kept of the picture before is what would be drawn now, in every style, as they change, and after a gap. In the
 * style of shapes a cell may also have kept the character it had, in other colors, and what was dots is dots. */
static void kept(void)
{
    Painter painter = {.picture = MOVING}, other = {.picture = MOVING};
    static ArgandShadeCell shown[ROWS][COLUMNS], anew[ROWS][COLUMNS], first[ROWS][COLUMNS];
    ArgandShader *shader = make(&painter, (ArgandShaderOptions){0});
    int moved = 0, held = 0;
    for (int step = 0; step < 72; ++step) {
        const ArgandGlyphStyle glyphs = (ArgandGlyphStyle)(step / 4 % (ARGAND_GLYPHS_SHAPES + 1));
        const ArgandTimeUs now = step * (ArgandTimeUs)70000;
        /* Every third picture only a part of it is looked at, as where a window covers the rest. */
        if (step % 3 == 2) {
            bool keep;
            for (int x = 0; x < COLUMNS; x += 2) {
                OK(cell(shader, x, 5, now, glyphs, ARGAND_MOTION_FULL, &shown[5][x], &keep));
                first[5][x] = shown[5][x];
            }
            continue;
        }
        page(shader, now, glyphs, shown);
        ArgandShader *fresh = make(&other, (ArgandShaderOptions){0});
        page(fresh, now, glyphs, anew);
        argand_shader_destroy(fresh);
        for (int y = 0; y < ROWS; ++y)
            for (int x = 0; x < COLUMNS; ++x) {
                const bool is = same(&shown[y][x], &anew[y][x]);
                CHECK(is || ((glyphs == ARGAND_GLYPHS_AS_DRAWN || glyphs == ARGAND_GLYPHS_SHAPES) && (same_glyph(&shown[y][x], &first[y][x]) || (is_braille(&shown[y][x]) && is_braille(&first[y][x])))));
                held += !is;
                if (step % 4 && !same(&shown[y][x], &first[y][x])) ++moved;
            }
        memcpy(first, shown, sizeof first);
    }
    CHECK(moved > 200 && held < moved / 4);
    argand_shader_destroy(shader);
    printf("shader: 72 moments in %d styles, every cell as if drawn anew but for %d that kept their character, %d of them changed\n", ARGAND_GLYPHS_SHAPES + 1, held, moved);
}

/* A surface that is marked keeps its characters while the colors on both sides move, in every style that has shapes; and
 * one that is not marked does not, or there would be nothing to mark it for. */
static void outlines(void)
{
    static const ArgandGlyphStyle styles[] = {ARGAND_GLYPHS_AS_DRAWN, ARGAND_GLYPHS_SHAPES, ARGAND_GLYPHS_SHADES, ARGAND_GLYPHS_SHAPES_SEXTANTS, ARGAND_GLYPHS_FINEST, ARGAND_GLYPHS_WEDGE, ARGAND_GLYPHS_OCTANT, ARGAND_GLYPHS_SEXTANT, ARGAND_GLYPHS_QUADRANT};
    static ArgandShadeCell shown[ROWS][COLUMNS], first[ROWS][COLUMNS];
    for (size_t i = 0; i < sizeof styles / sizeof *styles; ++i) {
        int changed[2] = {0}, colors = 0;
        for (int marked = 0; marked < 2; ++marked) {
            Painter painter = {.picture = OUTLINED, .level = (float)marked};
            ArgandShader *shader = make(&painter, (ArgandShaderOptions){0});
            for (int step = 0; step < 30; ++step) {
                page(shader, step * (ArgandTimeUs)70000, styles[i], shown);
                if (!step) memcpy(first, shown, sizeof first);
                for (int y = 0; y < ROWS; ++y)
                    for (int x = 0; x < COLUMNS; ++x) {
                        /* The edge: where the points of the cell are on both sides of it. */
                        const double low = x * 2 * 1.3 + y * 4, high = (x * 2 + 1) * 1.3 + y * 4 + 3;
                        if (low > 42 || high <= 42) continue;
                        if (marked) CHECK(!is_braille(&shown[y][x]));
                        if (first[y][x].glyph.count == 1 || shown[y][x].glyph.count == 1) continue;      /* both colors are one for a moment */
                        changed[marked] += !same_glyph(&shown[y][x], &first[y][x]);
                        colors += marked && !color_is(shown[y][x].style.background, first[y][x].style.background);
                    }
            }
            argand_shader_destroy(shader);
        }
        if (changed[1] || changed[0] <= 20 || colors <= 100) fprintf(stderr, "style %d: %d changed with the mark, %d without, %d colors\n", styles[i], changed[1], changed[0], colors);
        CHECK(!changed[1] && changed[0] > 20 && colors > 100);
    }
}

/* An edge that creeps through a column of cells is solid all the way and goes from shape to shape, never back; and the
 * two colors blend in the cell it is in. */
static void creeping(void)
{
    Painter painter = {.picture = CREEPING};
    ArgandShader *shader = make(&painter, (ArgandShaderOptions){0});
    ArgandShadeCell was = {0};
    const char *seen[40];
    int count = 0;
    for (int step = 0; step < 100; ++step) {
        ArgandShadeCell now;
        bool keep;
        OK(cell(shader, 10, 4, step * (ArgandTimeUs)50000, ARGAND_GLYPHS_SHAPES, ARGAND_MOTION_FULL, &now, &keep));
        CHECK(!is_braille(&now));
        if (step && same_glyph(&now, &was)) continue;
        for (int i = 0; i < count; ++i) CHECK(strncmp(seen[i], now.glyph.data, now.glyph.count));
        CHECK(count < 40);
        seen[count++] = now.glyph.data;
        was = now;
    }
    CHECK(count >= 2 && count <= 5);
    argand_shader_destroy(shader);
}

static void values(void)
{
    Painter painter = {0};
    ArgandShadeCell out;
    bool keep;
    ArgandShader *shader = make(&painter, (ArgandShaderOptions){0});
    const float level = .25f, louder = .5f, pair[2] = {1, 2}, wrong = NAN;
    static const float many[ARGAND_SHADER_COMPONENT_LIMIT + 1];
    OK(argand_shader_set(shader, TEXT("level"), &level, 1));
    OK(cell(shader, 0, 0, 0, ARGAND_GLYPHS_AS_DRAWN, ARGAND_MOTION_FULL, &out, &keep));
    CHECK(painter.draws == 1 && painter.level == .25f && painter.last.value_count == 1);
    /* The same again is no reason to draw; another is, at the same moment. */
    OK(argand_shader_set(shader, TEXT("level"), &level, 1));
    OK(cell(shader, 0, 0, 0, ARGAND_GLYPHS_AS_DRAWN, ARGAND_MOTION_FULL, &out, &keep));
    CHECK(painter.draws == 1);
    OK(argand_shader_set(shader, TEXT("level"), &louder, 1));
    OK(cell(shader, 0, 0, 0, ARGAND_GLYPHS_AS_DRAWN, ARGAND_MOTION_FULL, &out, &keep));
    CHECK(painter.draws == 2 && painter.level == .5f);
    OK(argand_shader_set(shader, TEXT("level"), pair, 2));
    OK(argand_shader_set(shader, TEXT("music.bands"), many, ARGAND_SHADER_COMPONENT_LIMIT));
    OK(cell(shader, 0, 0, 0, ARGAND_GLYPHS_AS_DRAWN, ARGAND_MOTION_FULL, &out, &keep));
    CHECK(painter.last.value_count == 2 && painter.last.values[0].count == 2 && painter.last.values[1].count == ARGAND_SHADER_COMPONENT_LIMIT);
    REFUSED(argand_shader_set(NULL, TEXT("level"), &level, 1));
    REFUSED(argand_shader_set(shader, TEXT("level"), NULL, 1));
    REFUSED(argand_shader_set(shader, TEXT("level"), &level, 0));
    CHECK(argand_shader_set(shader, TEXT("level"), many, ARGAND_SHADER_COMPONENT_LIMIT + 1) == ARGAND_RESULT_OUT_OF_RANGE);
    REFUSED(argand_shader_set(shader, TEXT("level"), &wrong, 1));
    static const char *const names[] = {"", "2d", "a b", ".a", "a.", "a..b", "a.2", "a;", "caf\xc3\xa9"};
    for (size_t i = 0; i < sizeof names / sizeof *names; ++i) REFUSED(argand_shader_set(shader, (ArgandByteView){names[i], strlen(names[i])}, &level, 1));
    for (int i = 2; i < ARGAND_SHADER_VALUE_LIMIT; ++i) {
        char name[8];
        (void)snprintf(name, sizeof name, "v%d", i);
        OK(argand_shader_set(shader, (ArgandByteView){name, strlen(name)}, &level, 1));
    }
    CHECK(argand_shader_set(shader, TEXT("onemore"), &level, 1) == ARGAND_RESULT_OUT_OF_RANGE);
    OK(argand_shader_set(shader, TEXT("v5"), &louder, 1));
    OK(cell(shader, 0, 0, 0, ARGAND_GLYPHS_AS_DRAWN, ARGAND_MOTION_FULL, &out, &keep));
    CHECK(painter.last.value_count == ARGAND_SHADER_VALUE_LIMIT);
    argand_shader_destroy(shader);

    /* The limits are the options': more names, longer lists and a longer source when raised, fewer when lowered. */
    Painter raised_painter = {0};
    shader = make(&raised_painter, (ArgandShaderOptions){.max_values = 100, .max_components = ARGAND_SHADER_COMPONENT_LIMIT + 1});
    OK(argand_shader_set(shader, TEXT("level"), many, ARGAND_SHADER_COMPONENT_LIMIT + 1));
    for (int i = 1; i < 100; ++i) {
        char name[8];
        (void)snprintf(name, sizeof name, "v%d", i);
        OK(argand_shader_set(shader, (ArgandByteView){name, strlen(name)}, &level, 1));
    }
    CHECK(argand_shader_set(shader, TEXT("onemore"), &level, 1) == ARGAND_RESULT_OUT_OF_RANGE);
    OK(cell(shader, 0, 0, 0, ARGAND_GLYPHS_AS_DRAWN, ARGAND_MOTION_FULL, &out, &keep));
    CHECK(raised_painter.last.value_count == 100 && raised_painter.last.values[0].count == ARGAND_SHADER_COMPONENT_LIMIT + 1);
    argand_shader_destroy(shader);
    Painter lowered_painter = {0};
    shader = make(&lowered_painter, (ArgandShaderOptions){.max_values = 1, .max_components = 1});
    CHECK(argand_shader_set(shader, TEXT("level"), pair, 2) == ARGAND_RESULT_OUT_OF_RANGE);
    OK(argand_shader_set(shader, TEXT("level"), &level, 1));
    CHECK(argand_shader_set(shader, TEXT("other"), &level, 1) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_shader_destroy(shader);

    static char source[ARGAND_SHADER_SOURCE_LIMIT + 2];
    memset(source, 'a', sizeof source - 1);
    const ArgandShaderPainter whole = {&lowered_painter, compile, paint, let_go};
    ArgandShaderOptions longer = {.painter = whole, .source = {source, ARGAND_SHADER_SOURCE_LIMIT + 1}};
    char why[ARGAND_SHADER_WHY_BYTES];
    CHECK(argand_shader_create(&longer, why, &shader) == ARGAND_RESULT_OUT_OF_RANGE);
    longer.max_source_bytes = ARGAND_SHADER_SOURCE_LIMIT + 1;
    OK(argand_shader_create(&longer, why, &shader));
    argand_shader_destroy(shader);
}

static ArgandResult instead(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    (void)sample;
    (void)keep;
    *out = (ArgandShadeCell){.glyph = {context, 1}, .columns = 1};
    return ARGAND_RESULT_OK;
}

static void fallbacks(void)
{
    Painter painter = {.fail_at = 2};
    ArgandShadeCell out;
    bool keep;
    static char star[] = "*";
    ArgandShader *shader = make(&painter, (ArgandShaderOptions){.source = TEXT("none"), .fallback = instead, .fallback_context = star});
    OK(cell(shader, 0, 0, 0, ARGAND_GLYPHS_AS_DRAWN, ARGAND_MOTION_FULL, &out, &keep));
    CHECK(!argand_shader_drawn(shader) && keep && out.glyph.data[0] == '*' && !painter.draws);
    argand_shader_destroy(shader);
    /* No painter at all, and nothing to show instead: the cell beneath stays. */
    OK(argand_shader_create(&(ArgandShaderOptions){.source = TEXT("a picture")}, NULL, &shader));
    OK(cell(shader, 0, 0, 0, ARGAND_GLYPHS_AS_DRAWN, ARGAND_MOTION_FULL, &out, &keep));
    CHECK(!argand_shader_drawn(shader) && !keep);
    argand_shader_destroy(shader);
    /* One that stops: the fallback in the same picture, its program let go of, and it is not asked again. */
    shader = make(&painter, (ArgandShaderOptions){.fallback = instead, .fallback_context = star});
    OK(cell(shader, 0, 0, 0, ARGAND_GLYPHS_AS_DRAWN, ARGAND_MOTION_FULL, &out, &keep));
    CHECK(argand_shader_drawn(shader) && out.glyph.data[0] != '*');
    for (int i = 1; i < 4; ++i) {
        OK(cell(shader, 0, 0, i * 50000, ARGAND_GLYPHS_AS_DRAWN, ARGAND_MOTION_FULL, &out, &keep));
        CHECK(!argand_shader_drawn(shader) && out.glyph.data[0] == '*' && painter.draws == 2 && !painter.programs);
    }
    argand_shader_destroy(shader);
}

/* Memory that runs out at any place is said, is given back, and is no reason to stop for good. */
static void memory(void)
{
    Painter painter = {0};
    Heap heap = {.left = 0};
    const ArgandAllocator allocator = {&heap, heap_take, heap_give};
    const ArgandShaderOptions options = {.painter = {&painter, compile, paint, let_go}, .source = TEXT("a picture"), .allocator = &allocator};
    ArgandShader *shader;
    CHECK(argand_shader_create(&options, NULL, &shader) == ARGAND_RESULT_ALLOCATION_FAILED && !shader && !painter.programs);
    /* The shader, and the copy of its source that it keeps for another painter. */
    heap.left = 1;
    CHECK(argand_shader_create(&options, NULL, &shader) == ARGAND_RESULT_ALLOCATION_FAILED && !shader && !painter.programs && !heap.held);
    heap.left = 2;
    OK(argand_shader_create(&options, NULL, &shader));
    ArgandShadeCell out;
    bool keep;
    const float level = 1;
    for (int left = 0; left < 3; ++left) {
        heap.left = left;
        CHECK(cell(shader, 0, 0, 0, ARGAND_GLYPHS_AS_DRAWN, ARGAND_MOTION_FULL, &out, &keep) == ARGAND_RESULT_ALLOCATION_FAILED && argand_shader_drawn(shader));
        heap.left = left;
        if (left < 2) CHECK(argand_shader_set(shader, TEXT("level"), &level, 1) == ARGAND_RESULT_ALLOCATION_FAILED);
    }
    heap.left = -1;
    OK(argand_shader_set(shader, TEXT("level"), &level, 1));
    OK(cell(shader, 0, 0, 0, ARGAND_GLYPHS_AS_DRAWN, ARGAND_MOTION_FULL, &out, &keep));
    CHECK(painter.draws == 1 && painter.level == 1);
    argand_shader_destroy(shader);
    CHECK(!heap.held && !painter.programs);
}

int main(void)
{
    refusals();
    moments();
    kept();
    outlines();
    creeping();
    values();
    fallbacks();
    memory();
    return 0;
}
