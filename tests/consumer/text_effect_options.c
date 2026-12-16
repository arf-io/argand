/* Text effect options for reproducing cell-exact looks: schedule hook,
 * all-phase transforms, echo trails, rounding, flattened ink, OKLab hue
 * with linear-light quantization, and the public 32-bit hash. Each check
 * also shows that the stock path behaves differently. */
#include <argand/text_effect.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr,"text effect options line %d: %s\n",__LINE__,#test); exit(EXIT_FAILURE); \
} } while (0)

static const ArgandRgba backdrop_color = {16,19,25,255}, ink_color = {113,194,188,255};

static ArgandTextLayout *layout(const char *content)
{
    const ArgandTextLayoutOptions options = {.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO},.tab_stop=4};
    ArgandTextLayout *out;
    CHECK(argand_text_layout_create_borrowed(NULL,(ArgandByteView){content,strlen(content)},&options,&out) == ARGAND_RESULT_OK);
    return out;
}

static ArgandFrame *frame(uint32_t columns, ArgandSurfaceView *view)
{
    ArgandFrame *out;
    CHECK(argand_frame_create(NULL,(ArgandCellSize){columns,1},&out) == ARGAND_RESULT_OK);
    CHECK(argand_surface_root(out,view) == ARGAND_RESULT_OK);
    CHECK(argand_surface_fill(view,(ArgandCellRect){{0,0},{columns,1}},backdrop_color,0) == ARGAND_RESULT_OK);
    return out;
}

static ArgandCellView cell(const ArgandFrame *f, int32_t x)
{
    ArgandCellView view;
    CHECK(argand_frame_cell(f,(ArgandCellPoint){x,0},&view) == ARGAND_RESULT_OK);
    return view;
}

static bool has(const ArgandFrame *f, int32_t x, const char *text)
{
    const ArgandCellView v = cell(f,x);
    return v.glyph.count == strlen(text) && !memcmp(v.glyph.data,text,v.glyph.count);
}

static bool rgb(ArgandRgba c, uint8_t r, uint8_t g, uint8_t b) { return c.red == r && c.green == g && c.blue == b; }

typedef struct Script {
    ArgandPoint offset;
    double opacity, echo_shift, hue;
    bool recolor;
    ArgandCellStyle color;
    ArgandPhase phases[8];
    double age[8], progress[8];
    size_t calls;
} Script;

static ArgandResult scripted(void *context, const ArgandTextEffectSample *sample, ArgandTextPose *pose)
{
    Script *s = context;
    if (sample->trail) {
        pose->offset.x += s->echo_shift;
        return ARGAND_RESULT_OK;
    }
    if (s->calls < 8) {
        s->phases[s->calls] = sample->phase;
        s->age[s->calls] = sample->age_us;
        s->progress[s->calls] = sample->progress;
    }
    ++s->calls;
    pose->offset = s->offset;
    pose->opacity = s->opacity;
    pose->hue_degrees = s->hue;
    pose->recolor = s->recolor;
    pose->color = s->color;
    return ARGAND_RESULT_OK;
}

static ArgandResult half_slot(void *context, const ArgandTextEffectSample *sample, ArgandTextSlot *slot)
{
    (void)context;
    *slot = (ArgandTextSlot){.start_us = 1000.5 + 3000.0 * (double)sample->logical_index, .duration_us = 2000};
    return ARGAND_RESULT_OK;
}

static ArgandResult negative_slot(void *context, const ArgandTextEffectSample *sample, ArgandTextSlot *slot)
{
    (void)context; (void)sample;
    *slot = (ArgandTextSlot){.start_us = -1, .duration_us = 10};
    return ARGAND_RESULT_OK;
}

static ArgandTextPaintOptions paint(ArgandTimeUs elapsed, ArgandMotionPolicy motion)
{
    return (ArgandTextPaintOptions){.base={.color={.foreground=ink_color,.background={0}}},.elapsed_us=elapsed,.motion=motion};
}

static void flatten_ink(void)
{
    ArgandTextLayout *text = layout("A");
    for (int flatten = 0; flatten < 2; ++flatten) {
        ArgandSurfaceView view;
        ArgandFrame *f = frame(2,&view);
        Script s = {.opacity=0.001};
        const ArgandTextEffect effect = {.visibility=ARGAND_TEXT_VISIBLE,.transform=scripted,.context=&s,
            .transform_all=true,.ink=flatten ? ARGAND_TEXT_INK_FLATTEN : ARGAND_TEXT_INK_OVER};
        const ArgandTextPaintOptions options = paint(0,ARGAND_MOTION_FULL);
        CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
        /* A barely visible flattened glyph still replaces the cell, inked as the backdrop. */
        CHECK(has(f,0,"A") == (bool)flatten);
        if (flatten) CHECK(rgb(cell(f,0).style.foreground,16,19,25));
        s.opacity = .37;
        CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
        /* floor(16 + 97 * .37 + .5) = 52, floor(19 + 175 * .37 + .5) = 84, floor(25 + 163 * .37 + .5) = 85. */
        if (flatten) CHECK(rgb(cell(f,0).style.foreground,52,84,85) && cell(f,0).style.foreground.alpha == 255);
        else CHECK(!rgb(cell(f,0).style.foreground,52,84,85));
        argand_frame_destroy(f);
    }
    /* The apparent color of block and braille cells is the backdrop. */
    static const struct { const char *glyph; uint8_t expect; } cases[] = {
        {"\xe2\xa0\x83", 50}, {"\xe2\x96\x80", 100}, {"\xe2\x96\x88", 200}, {"x", 0}};
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        ArgandFrame *f;
        ArgandSurfaceView view;
        CHECK(argand_frame_create(NULL,(ArgandCellSize){1,1},&f) == ARGAND_RESULT_OK);
        CHECK(argand_surface_root(f,&view) == ARGAND_RESULT_OK);
        CHECK(argand_frame_set_glyph(f,(ArgandCellPoint){0,0},(ArgandByteView){cases[i].glyph,strlen(cases[i].glyph)},1,
                                     (ArgandCellStyle){.foreground={200,200,200,255},.background={0,0,0,255}},0) == ARGAND_RESULT_OK);
        Script s = {.opacity=.5};
        const ArgandTextEffect effect = {.visibility=ARGAND_TEXT_VISIBLE,.transform=scripted,.context=&s,
            .transform_all=true,.ink=ARGAND_TEXT_INK_FLATTEN};
        const ArgandTextPaintOptions options = paint(0,ARGAND_MOTION_FULL);
        CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
        const uint8_t b = cases[i].expect;
        CHECK(has(f,0,"A") && rgb(cell(f,0).style.background,b,b,b));
        CHECK(rgb(cell(f,0).style.foreground,(uint8_t)floor(b + (113.0 - b) * .5 + .5),
                  (uint8_t)floor(b + (194.0 - b) * .5 + .5),(uint8_t)floor(b + (188.0 - b) * .5 + .5)));
        argand_frame_destroy(f);
    }
    argand_text_layout_destroy(text);
}

static void rounding(void)
{
    ArgandTextLayout *text = layout("A");
    static const struct { double offset; ArgandTextRounding mode; int32_t x; } cases[] = {
        {-.5,ARGAND_TEXT_ROUND_NEAREST,1}, {-.5,ARGAND_TEXT_ROUND_HALF_UP,2}, {-.5,ARGAND_TEXT_ROUND_FLOOR,1},
        {.5,ARGAND_TEXT_ROUND_NEAREST,3}, {.5,ARGAND_TEXT_ROUND_HALF_UP,3}, {.5,ARGAND_TEXT_ROUND_FLOOR,2},
        {-1.5,ARGAND_TEXT_ROUND_HALF_UP,1}, {.49,ARGAND_TEXT_ROUND_HALF_UP,2}};
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        ArgandSurfaceView view;
        ArgandFrame *f = frame(5,&view);
        Script s = {.offset={cases[i].offset,0},.opacity=1};
        const ArgandTextEffect effect = {.visibility=ARGAND_TEXT_VISIBLE,.transform=scripted,.context=&s,
            .transform_all=true,.rounding=cases[i].mode};
        const ArgandTextPaintOptions options = paint(0,ARGAND_MOTION_FULL);
        CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){2,0},text,&options,&effect) == ARGAND_RESULT_OK);
        for (int32_t x = 0; x < 5; ++x) CHECK(has(f,x,"A") == (x == cases[i].x));
        argand_frame_destroy(f);
    }
    argand_text_layout_destroy(text);
}

static void echo_trails(void)
{
    ArgandTextLayout *text = layout("ab");
    for (int echo = 0; echo < 2; ++echo) {
        ArgandSurfaceView view;
        ArgandFrame *f = frame(4,&view);
        /* Each cluster's echo sits one cell to its left, so b's echo covers a. */
        Script s = {.opacity=1,.echo_shift=-1};
        const ArgandTextEffect effect = {.duration_us=100,.visibility=ARGAND_TEXT_VISIBLE,.transform=scripted,.context=&s,
            .trails={.count=1,.spacing_us=echo ? 0 : 10,.decay=1,.mode=echo ? ARGAND_TEXT_TRAIL_ECHO : ARGAND_TEXT_TRAIL_HISTORY}};
        const ArgandTextPaintOptions options = paint(50,ARGAND_MOTION_FULL);
        CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){1,0},text,&options,&effect) == ARGAND_RESULT_OK);
        /* Echoes draw just before their own cluster; history layers draw before every current glyph. */
        CHECK(has(f,0,"a") && has(f,1,echo ? "b" : "a") && has(f,2,"b"));
        argand_frame_destroy(f);
    }
    {
        ArgandSurfaceView view;
        ArgandFrame *f = frame(4,&view);
        Script s = {.opacity=0,.echo_shift=-1};
        const ArgandTextEffect effect = {.duration_us=100,.visibility=ARGAND_TEXT_VISIBLE,.transform=scripted,.context=&s,
            .trails={.count=1,.spacing_us=0,.decay=1,.mode=ARGAND_TEXT_TRAIL_ECHO}};
        const ArgandTextPaintOptions options = paint(50,ARGAND_MOTION_FULL);
        CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){1,0},text,&options,&effect) == ARGAND_RESULT_OK);
        for (int32_t x = 0; x < 4; ++x) CHECK(!cell(f,x).glyph.count); /* No echo of an invisible pose. */
        argand_frame_destroy(f);
    }
    argand_text_layout_destroy(text);
}

/* Rising echoes: layer 1 then layer 2 before the cluster, drawn while the
 * current pose is invisible; a stamped zero-opacity echo replaces the cell
 * with its glyph inked as the backdrop; a placed pose lands on the view's
 * own cell; the sample carries the motion policy. */
typedef struct Rising { ArgandMotionPolicy motion; size_t order[4], count; bool stamp; } Rising;

static ArgandResult rising(void *context, const ArgandTextEffectSample *sample, ArgandTextPose *pose)
{
    Rising *r = context;
    r->motion = sample->motion;
    if (!sample->trail) {
        pose->opacity = 0;
        return ARGAND_RESULT_OK;
    }
    if (r->count < 4) r->order[r->count++] = sample->trail;
    static const char dot[] = "\xc2\xb7";
    pose->glyph = (ArgandByteView){dot, 2};
    pose->placed = true;
    pose->offset = (ArgandPoint){3.75, 0};  /* every layer on cell 3 of the view; floor */
    pose->opacity = sample->trail == 1 ? .5 : 0;
    pose->stamp = r->stamp;
    pose->recolor = true;
    pose->color = (ArgandCellStyle){.foreground = {255,255,255,255}};
    return ARGAND_RESULT_OK;
}

static void rising_echoes(void)
{
    ArgandTextLayout *text = layout("a");
    for (int mode = 0; mode < 3; ++mode) {
        ArgandSurfaceView view;
        ArgandFrame *f = frame(6,&view);
        Rising r = {.stamp = mode == 2};
        const ArgandTextEffect effect = {.duration_us=100,.visibility=ARGAND_TEXT_VISIBLE,.transform=rising,.context=&r,.transform_all=true,
            .trails={.count=2,.decay=1,.mode=mode ? ARGAND_TEXT_TRAIL_ECHO_RISING : ARGAND_TEXT_TRAIL_ECHO},.ink=ARGAND_TEXT_INK_FLATTEN,
            .rounding=ARGAND_TEXT_ROUND_FLOOR,.mix={.rounding=ARGAND_MIX_ROUND_WEIGHTED,.flatten=ARGAND_FLATTEN_HALF_BLOCKS}};
        const ArgandTextPaintOptions options = paint(50,ARGAND_MOTION_FULL);
        CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){1,0},text,&options,&effect) == ARGAND_RESULT_OK);
        CHECK(r.motion == ARGAND_MOTION_FULL);
        if (!mode) {
            /* The stock echo skips an invisible current pose. */
            CHECK(r.count == 0);
            for (int32_t x = 0; x < 6; ++x) CHECK(!cell(f,x).glyph.count);
        } else {
            CHECK(r.count == 2 && r.order[0] == 1 && r.order[1] == 2);
            /* Placed at the view's cell 3, not 1 + 3; layer 1 mixed at .5 by the weighted rule:
             * floor(16 * .5 + 255 * .5 + .5) = 136, floor(19 * .5 + 255 * .5 + .5) = 137, 140. */
            CHECK(has(f,3,"\xc2\xb7") && !cell(f,4).glyph.count);
            if (mode == 1) CHECK(rgb(cell(f,3).style.foreground,136,137,140));
            /* Layer 2 at zero opacity stamps its glyph over layer 1 inked as the backdrop. */
            else CHECK(rgb(cell(f,3).style.foreground,136,137,140) == false && rgb(cell(f,3).style.foreground,16,19,25));
        }
        argand_frame_destroy(f);
    }
    argand_text_layout_destroy(text);
}

static void schedule_and_phases(void)
{
    ArgandTextLayout *text = layout("A");
    ArgandSurfaceView view;
    ArgandFrame *f = frame(2,&view);
    static const ArgandTimeUs times[] = {1000, 2000, 4000};
    static const ArgandPhase phases[] = {ARGAND_DELAYED, ARGAND_RUNNING, ARGAND_FINISHED};
    for (int all = 0; all < 2; ++all) {
        for (size_t i = 0; i < 3; ++i) {
            Script s = {.opacity=1};
            const ArgandTextEffect effect = {.transform=scripted,.context=&s,.schedule_hook=half_slot,.transform_all=all};
            const ArgandTextPaintOptions options = paint(times[i],ARGAND_MOTION_FULL);
            CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
            CHECK(s.calls == (all || i == 1 ? 1u : 0u));
            if (!s.calls) continue;
            CHECK(s.phases[0] == phases[i]);
            CHECK(s.age[0] == (double)times[i] - 1000.5);
            if (i == 1) CHECK(s.progress[0] == 999.5 / 2000.0);
        }
    }
    Script s = {.opacity=1};
    const ArgandTextEffect effect = {.transform=scripted,.context=&s,.schedule_hook=half_slot,.transform_all=true};
    const ArgandTextPaintOptions reduced = paint(0,ARGAND_MOTION_REDUCED);
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&reduced,&effect) == ARGAND_RESULT_OK);
    CHECK(s.calls == 1 && s.phases[0] == ARGAND_FINISHED && s.progress[0] == 1);
    const ArgandTextEffect refused = {.schedule_hook=negative_slot};
    const ArgandTextPaintOptions options = paint(0,ARGAND_MOTION_FULL);
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&refused) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_frame_destroy(f);
    argand_text_layout_destroy(text);
}

static void hue_and_hash(void)
{
    /* OKLab rotation of 0x71c2bc by 291.1 degrees lies next to a byte midpoint:
     * linear-light quantization selects 0xaab97f and encoded rounding 0xaab980. */
    ArgandRgba linear, encoded, hsl;
    CHECK(argand_rgba_rotate_hue(ink_color,41 * 7.1,ARGAND_COLOR_OKLCH,ARGAND_GAMUT_REDUCE_CHROMA,ARGAND_QUANTIZE_LINEAR,&linear) == ARGAND_RESULT_OK);
    CHECK(argand_rgba_rotate_hue(ink_color,41 * 7.1,ARGAND_COLOR_OKLCH,ARGAND_GAMUT_REDUCE_CHROMA,ARGAND_QUANTIZE_ENCODED,&encoded) == ARGAND_RESULT_OK);
    CHECK(rgb(linear,0xaa,0xb9,0x7f) && rgb(encoded,0xaa,0xb9,0x80) && linear.alpha == 255);
    CHECK(argand_rgba_rotate_hue(ink_color,41 * 7.1,ARGAND_COLOR_HSL,ARGAND_GAMUT_CLIP,ARGAND_QUANTIZE_ENCODED,&hsl) == ARGAND_RESULT_OK);
    CHECK(!rgb(hsl,0xaa,0xb9,0x7f));
    CHECK(argand_rgba_rotate_hue(ink_color,10,ARGAND_COLOR_OKLAB,ARGAND_GAMUT_CLIP,ARGAND_QUANTIZE_LINEAR,&hsl) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_rgba_rotate_hue(ink_color,NAN,ARGAND_COLOR_OKLCH,ARGAND_GAMUT_CLIP,ARGAND_QUANTIZE_LINEAR,&hsl) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandRgba gray;
    CHECK(argand_color_to_rgba_quantized((ArgandColor){.space=ARGAND_COLOR_LINEAR_SRGB,.channel={.5,.5,.5,0},.alpha=1},ARGAND_GAMUT_CLIP,
                                         ARGAND_QUANTIZE_LINEAR,&gray) == ARGAND_RESULT_OK && rgb(gray,188,188,188));

    /* The effect applies the same rotation and quantizer to the painted ink. */
    ArgandTextLayout *text = layout("A");
    ArgandSurfaceView view;
    ArgandFrame *f = frame(1,&view);
    Script s = {.opacity=1,.hue=41 * 7.1};
    const ArgandTextEffect effect = {.visibility=ARGAND_TEXT_VISIBLE,.transform=scripted,.context=&s,.transform_all=true,
        .hue=ARGAND_TEXT_HUE_OKLAB,.quantize=ARGAND_QUANTIZE_LINEAR,.ink=ARGAND_TEXT_INK_FLATTEN};
    const ArgandTextPaintOptions options = paint(0,ARGAND_MOTION_FULL);
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
    CHECK(rgb(cell(f,0).style.foreground,0xaa,0xb9,0x7f));
    argand_frame_destroy(f);
    argand_text_layout_destroy(text);

    CHECK(argand_hash32(0) == 0 && argand_hash32(1) == 0x688990c0u && argand_hash32(2030) == 0xfcef346cu &&
          argand_hash32(0xdeadbeefu) == 0xe628c683u);
}

static void easings(void)
{
    double v;
    CHECK(argand_ease(ARGAND_CUBIC_IN_OUT,.25,&v) == ARGAND_OK && v == .0625);
    CHECK(argand_ease(ARGAND_CUBIC_IN_OUT,.75,&v) == ARGAND_OK && v == .9375);
    CHECK(argand_ease(ARGAND_CUBIC_IN_OUT,1,&v) == ARGAND_OK && v == 1);
    CHECK(argand_ease(ARGAND_BOUNCE_OUT,.2,&v) == ARGAND_OK && v == 7.5625 * .2 * .2);
    const double t = .5 - 1.5 / 2.75;
    CHECK(argand_ease(ARGAND_BOUNCE_OUT,.5,&v) == ARGAND_OK && v == 7.5625 * t * t + .75);
    CHECK(argand_ease(ARGAND_BOUNCE_OUT,1,&v) == ARGAND_OK && fabs(v - 1) < 1e-12);
    CHECK(argand_ease((ArgandEasing)(ARGAND_BOUNCE_OUT + 1),.5,&v) == ARGAND_INVALID_ARGUMENT);
    CHECK(argand_ease_back_out(1.2,.5,&v) == ARGAND_OK && v == 1 + 2.2 * -.125 + 1.2 * .25 && v > 1);
    CHECK(argand_ease_back_out(0,.5,&v) == ARGAND_OK && v == 1 - .125);
    CHECK(argand_ease_back_out(-1,.5,&v) == ARGAND_INVALID_ARGUMENT && argand_ease_back_out(1,1.5,&v) == ARGAND_INVALID_ARGUMENT);
    /* The new choices are accepted wherever an ArgandEasing is. */
    ArgandTextLayout *text = layout("A");
    ArgandSurfaceView view;
    ArgandFrame *f = frame(1,&view);
    const ArgandTextEffect effect = {.duration_us=100,.opacity_easing=ARGAND_BOUNCE_OUT};
    const ArgandTextPaintOptions options = paint(50,ARGAND_MOTION_FULL);
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
    argand_frame_destroy(f);
    argand_text_layout_destroy(text);
}

static void recolor(void)
{
    ArgandTextLayout *text = layout("AB");
    ArgandSurfaceView view;
    ArgandFrame *f = frame(2,&view);
    /* A per-glyph color replaces the sampled style; opacity and ink still apply. */
    Script s = {.opacity=1,.recolor=true,.color={.foreground={200,10,20,255},.background={1,2,3,255}}};
    const ArgandTextEffect effect = {.visibility=ARGAND_TEXT_VISIBLE,.transform=scripted,.context=&s,.transform_all=true,
        .ink=ARGAND_TEXT_INK_FLATTEN};
    const ArgandTextPaintOptions options = paint(0,ARGAND_MOTION_FULL);
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
    CHECK(rgb(cell(f,0).style.foreground,200,10,20) && rgb(cell(f,1).style.background,1,2,3));
    s.recolor = false;
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
    CHECK(rgb(cell(f,0).style.foreground,113,194,188));
    argand_frame_destroy(f);
    argand_text_layout_destroy(text);
}

static void validation(void)
{
    ArgandTextLayout *text = layout("A");
    ArgandSurfaceView view;
    ArgandFrame *f = frame(1,&view);
    const ArgandTextPaintOptions options = paint(0,ARGAND_MOTION_FULL);
    const ArgandTextEffect bad[] = {
        {.trails={.count=1,.spacing_us=5,.decay=1,.mode=ARGAND_TEXT_TRAIL_ECHO}}, {.trails={.count=1,.spacing_us=0,.decay=1,.mode=(ArgandTextTrailMode)3}},
        {.hue=(ArgandTextHue)2}, {.quantize=(ArgandQuantize)2}, {.ink=(ArgandTextInk)2}, {.rounding=(ArgandTextRounding)3}};
    for (size_t i = 0; i < sizeof(bad) / sizeof(*bad); ++i)
        CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&bad[i]) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_frame_destroy(f);
    argand_text_layout_destroy(text);
}

int main(void)
{
    flatten_ink();
    rounding();
    echo_trails();
    rising_echoes();
    schedule_and_phases();
    hue_and_hash();
    easings();
    recolor();
    validation();
    puts("text effect options ok");
    return 0;
}
