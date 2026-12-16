/* The name, cut from the face the website has it in: blocks that stand in the desert at night, and fill with light from
 * the left as the build goes on. It is a shader painter of its own (argand/shader.h): the SDK asks for a picture,
 * 4 points across and 8 down in each cell, and finds the characters for it. The face and the side of the letters are
 * surfaces, so their outline stands still while the light goes through them. */
#include "show.h"

#include <argand/canvas.h>
#include <argand/outline_font.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>

static const char NAME[] = "ARGAND";
/* The height of the face's capitals, as a share of its em, and the depth of a block as a share of its height. */
#define CAPITALS 0.778
#define DEPTH 0.085
enum { FACE = 0, SIDE = 128, GROUND = 255, WAY = 256 };

struct Word {
    ArgandOutlineFont *font;
    uint8_t *face, *side;       /* how much of a point is face, and how far into the side it is */
    int across, down, depth;
    double left, right, foot, capital;
};

Word *word_decode(const void *font, size_t bytes)
{
    Word *word = calloc(1, sizeof *word);
    if (word && argand_outline_font_decode((ArgandByteView){font, bytes}, NULL, &word->font) == ARGAND_RESULT_OK) return word;
    free(word);
    return NULL;
}

Word *word_open(const char *font_file)
{
    enum { MOST = 1 << 20 };
    char *bytes = malloc(MOST);
    FILE *file = fopen(font_file, "rb");
    const size_t count = file && bytes ? fread(bytes, 1, MOST, file) : 0;
    if (file) fclose(file);
    Word *word = count && count < MOST ? word_decode(bytes, count) : NULL;
    free(bytes);
    return word;
}

void word_close(Word *word)
{
    if (!word) return;
    argand_outline_font_destroy(word->font);
    free(word->face);
    free(word->side);
    free(word);
}

static bool cut(Word *word, int across, int down)
{
    if (word->across == across && word->down == down) return true;
    const size_t count = (size_t)across * (size_t)down;
    uint8_t *face = malloc(count), *side = calloc(count, 1);
    ArgandCanvas *canvas = NULL;
    const ArgandByteView name = {NAME, sizeof NAME - 1};
    double span = 0.0;
    bool good = face && side && argand_canvas_create(NULL, (ArgandCellSize){(uint32_t)across, (uint32_t)down}, &canvas) == ARGAND_RESULT_OK &&
                argand_outline_text_measure(word->font, name, &(ArgandOutlineTextOptions){.size = 1.0, .kerning = true}, &span) == ARGAND_RESULT_OK && span > 0.0;
    if (good) {
        /* As large as the place has room for, on a whole row: what is level at the top and the foot is level in cells. */
        double capital = fmin(down * 0.70, across * 0.90 / span * CAPITALS);
        capital = fmax(floor(capital / 8.0) * 8.0, 8.0);
        const double size = capital / CAPITALS, wide = span * size, foot = floor((down + capital) * 0.5 / 8.0) * 8.0;
        word->left = floor((across - wide) * 0.5);
        word->right = word->left + wide;
        word->foot = foot;
        word->capital = capital;
        good = argand_outline_text_draw(word->font, canvas, name, &(ArgandOutlineTextOptions){
            .size = size, .x = word->left, .y = foot, .ink = {.color = {255, 255, 255, 255}}, .coverage_alpha = true, .oversample = 8, .kerning = true}, NULL) == ARGAND_RESULT_OK;
    }
    for (int i = 0; good && i < across * down; ++i) {
        ArgandCanvasPixel pixel;
        face[i] = argand_canvas_pixel(canvas, (ArgandCellPoint){i % across, i / across}, &pixel) == ARGAND_RESULT_OK && pixel.covered ? pixel.color.alpha : 0;
    }
    argand_canvas_destroy(canvas);
    if (!good) { free(face); free(side); return false; }
    /* The side goes down and to the right. */
    word->depth = (int)fmax(word->capital * DEPTH + 0.5, 1.0);
    for (int y = 1; y < down; ++y)
        for (int x = 1; x < across; ++x) {
            const size_t at = (size_t)y * (size_t)across + (size_t)x, before = at - (size_t)across - 1;
            if (face[before] >= 128) side[at] = 1;
            else if (side[before] && side[before] < word->depth) side[at] = (uint8_t)(side[before] + 1);
        }
    free(word->face);
    free(word->side);
    word->face = face;
    word->side = side;
    word->across = across;
    word->down = down;
    return true;
}

/* ---- colours --------------------------------------------------------- */

static double part(double value) { return value < 0.0 ? 0.0 : value > 1.0 ? 1.0 : value; }
static double smooth(double value) { value = part(value); return value * value * (3.0 - 2.0 * value); }

static ArgandRgba mix(ArgandRgba a, ArgandRgba b, double t)
{
    const int k = (int)(part(t) * 256.0);
    return (ArgandRgba){(uint8_t)(a.red + (b.red - a.red) * k / 256), (uint8_t)(a.green + (b.green - a.green) * k / 256), (uint8_t)(a.blue + (b.blue - a.blue) * k / 256), 255};
}

/* The lights of the festival, there and back. */
static ArgandRgba light(double t)
{
    static const ArgandRgba way[] = {{255, 139, 61, 255}, {240, 67, 79, 255}, {255, 92, 158, 255}, {196, 101, 245, 255},
                                     {138, 91, 232, 255}, {196, 101, 245, 255}, {255, 92, 158, 255}, {240, 67, 79, 255}};
    t = (t - floor(t)) * 8.0;
    const int i = (int)t % 8;
    return mix(way[i], way[(i + 1) % 8], t - floor(t));
}

static uint32_t scatter(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU;
    return x ^ x >> 16;
}

/* ---- the picture ----------------------------------------------------- */

static double value(const ArgandShaderFrame *frame, const char *name)
{
    for (size_t i = 0; i < frame->value_count; ++i)
        if (frame->values[i].name.count == strlen(name) && !memcmp(frame->values[i].name.data, name, strlen(name)) && frame->values[i].count) return frame->values[i].values[0];
    return 0.0;
}

static ArgandResult compile(void *context, ArgandByteView source, void **program, char *why, size_t capacity)
{
    (void)source; (void)why; (void)capacity;
    *program = context;
    return ARGAND_RESULT_OK;
}
static void release(void *context, void *program) { (void)context; (void)program; }

static ArgandResult draw(void *context, void *program, const ArgandShaderFrame *frame, ArgandRgba *pixels)
{
    (void)program;
    Word *word = context;
    const int across = (int)frame->columns, down = (int)frame->rows;
    if (!cut(word, across, down)) return ARGAND_RESULT_ALLOCATION_FAILED;
    const ArgandRgba ink = {18, 10, 19, 255}, deep = {46, 22, 48, 255}, glow = {133, 47, 70, 255}, sand = {40, 19, 34, 255}, bright = {255, 241, 234, 255}, dim = {70, 41, 67, 255};
    const double time = frame->time, filled = value(frame, "iFilled"), failed = value(frame, "iFailed");
    const double front = word->left + (word->right - word->left + word->depth * 2.0) * filled, far = fmax(across * 0.5, 1.0);
    const double level = word->foot - word->capital * 0.10;

    /* Each colour goes with a place across; only what it is mixed with differs down a letter. */
    ArgandRgba plain[WAY], lit[WAY], dark[WAY], warm[WAY];
    double lit_here[WAY];
    for (int i = 0; i < WAY; ++i) {
        const double x = (double)i / (WAY - 1) * across, done = smooth((front - x) / (across * 0.02) + 0.5);
        const double crest = filled < 1.0 ? exp(-fabs(front - x) / (across * 0.018)) * done : smooth(1.0 - fabs(x / across - (fmod(time * 0.22, 1.8) - 0.3)) / 0.10);
        ArgandRgba c = light(x / across * 0.62 - time * 0.035);
        c = mix(c, (ArgandRgba){112, 58, 84, 255}, failed * 0.8);
        plain[i] = mix(dim, mix(c, bright, 0.10 + 0.6 * crest), done);
        lit[i] = mix(mix(dim, bright, 0.14), mix(c, bright, 0.40 + 0.55 * crest), done);
        dark[i] = mix(ink, mix(dim, c, done), 0.42);
        warm[i] = mix(glow, c, 0.45 * done);
        lit_here[i] = done;
    }
    for (int y = 0; y < down; ++y)
        for (int x = 0; x < across; ++x) {
            const size_t at = (size_t)y * (size_t)across + (size_t)x;
            const int i = x * (WAY - 1) / (across > 1 ? across - 1 : 1);
            const unsigned face = word->face[at], side = word->side[at];
            /* The night, the light over the edge of the desert, and the sand before it. */
            const double aside = (x - far) / far, dune = level + sin(x * 0.011 + 0.6) * 5.0 + sin(x * 0.027) * 2.5, over = dune - y;
            ArgandRgba c;
            if (over >= 0.0) {
                const double height = over / fmax(level, 1.0);
                c = mix(deep, ink, height * 1.5);
                c = mix(c, warm[i], exp(-height * 5.5) * (1.0 - aside * aside * 0.8) * (0.35 + 0.4 * lit_here[i]));
                const uint32_t star = scatter((uint32_t)(x / 2) * 7919u + (uint32_t)(y / 2) * 104729u);
                if (star % 331 == 0 && height > 0.25) {
                    const double twinkle = 0.55 + 0.45 * sin(time * (0.6 + star / 331 % 7 * 0.2) + star % 6283 / 1000.0);
                    c = mix(c, bright, (0.25 + 0.5 * (star / 2317 % 100) / 100.0) * twinkle);
                }
            } else c = mix(mix(sand, warm[i], 0.45 * exp(over / 10.0)), ink, -over / (down - level + 1.0) * 0.9);
            uint8_t surface = GROUND;
            if (side) { c = mix(dark[i], ink, 0.5 * side / (word->depth + 1)); surface = SIDE; }
            if (face) {
                ArgandRgba upper = mix(plain[i], lit[i], (word->foot - y) / word->capital);
                if (x && y && word->face[at - (size_t)across - 1] < 100) upper = mix(upper, bright, 0.35 * (0.3 + 0.7 * lit_here[i]));
                c = mix(c, upper, face / 255.0);
                if (face >= 128) surface = FACE;
            }
            c.alpha = surface;
            pixels[at] = c;
        }
    return ARGAND_RESULT_OK;
}

ArgandShaderPainter word_painter(Word *word)
{
    return (ArgandShaderPainter){.context = word, .compile = compile, .draw = draw, .release = release};
}
