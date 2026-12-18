#include <argand/field.h>

#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdio.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr,"field consumer line %d: %s\n",__LINE__,#test); return 1; \
} } while (0)

static int optical(void)
{
    double weight = -1;
    CHECK(argand_optical_falloff(ARGAND_OPTICAL_LINEAR,.25,&weight) == ARGAND_RESULT_OK && weight == .75);
    CHECK(argand_optical_falloff(ARGAND_OPTICAL_LINEAR,1,&weight) == ARGAND_RESULT_OK && weight == 0);
    CHECK(argand_optical_falloff(ARGAND_OPTICAL_GAUSSIAN,2,&weight) == ARGAND_RESULT_OK && fabs(weight-exp(-2)) < 1e-15);
    CHECK(argand_optical_falloff(ARGAND_OPTICAL_GAUSSIAN,DBL_MAX,&weight) == ARGAND_RESULT_OK && weight == 0);
    CHECK(argand_optical_falloff(ARGAND_OPTICAL_INVERSE_QUADRATIC,2,&weight) == ARGAND_RESULT_OK && weight == .2);
    CHECK(argand_optical_falloff(ARGAND_OPTICAL_INVERSE_QUADRATIC,0x1p530,&weight) == ARGAND_RESULT_OK && weight == 0x1p-1060);
    weight = -1;
    CHECK(argand_optical_falloff(ARGAND_OPTICAL_LINEAR,-0x1p-1074,&weight) == ARGAND_RESULT_INVALID_ARGUMENT && weight == -1);
    CHECK(argand_optical_falloff(ARGAND_OPTICAL_LINEAR,INFINITY,&weight) == ARGAND_RESULT_INVALID_ARGUMENT && weight == -1);
    return 0;
}

static int ripple_clock(void)
{
    ArgandField field = {.kind=ARGAND_FIELD_RIPPLE,.as.ripple=argand_ripple_field_default()};
    ArgandRippleField *ripple = &field.as.ripple;
    ripple->origin = (ArgandPoint){10,10};
    ripple->aspect = (ArgandPoint){2,1};
    ripple->start_us = 100;
    ripple->lifetime_us = 100;
    ripple->spacing_us = 25;
    ripple->rings = 3;
    ripple->last_radius = 8;
    ripple->falloff = ARGAND_OPTICAL_LINEAR;
    ripple->fade = ARGAND_LINEAR;
    ArgandFieldQuery query = {.position={12,10},.now=150,.motion=ARGAND_MOTION_FULL};
    ArgandFieldSample sample;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.value == .5 && sample.coverage == .5);
    query.position.x = 11;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.value == .75);
    query.position.x = 10;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.value == 1);
    query.now = 99;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage == 0);
    query.now = 249;
    query.motion = ARGAND_MOTION_REDUCED;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage == 1);
    query.now = 250;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage == 0);
    ArgandDeadline next;
    CHECK(argand_field_deadline(&field,99,ARGAND_MOTION_FULL,19,&next) == ARGAND_RESULT_OK && next.scheduled && next.at == 100);
    CHECK(argand_field_deadline(&field,110,ARGAND_MOTION_FULL,19,&next) == ARGAND_RESULT_OK && next.scheduled && next.at == 125);
    CHECK(argand_field_deadline(&field,150,ARGAND_MOTION_FULL,19,&next) == ARGAND_RESULT_OK && next.scheduled && next.at == 169);
    CHECK(argand_field_deadline(&field,150,ARGAND_MOTION_REDUCED,19,&next) == ARGAND_RESULT_OK && next.scheduled && next.at == 200);
    CHECK(argand_field_deadline(&field,250,ARGAND_MOTION_FULL,19,&next) == ARGAND_RESULT_OK && !next.scheduled);

    ripple->start_us = UINT64_MAX-10;
    ripple->spacing_us = 10;
    CHECK(argand_field_deadline(&field,UINT64_MAX-1,ARGAND_MOTION_REDUCED,1,&next) == ARGAND_RESULT_OK &&
          next.scheduled && next.at == UINT64_MAX);
    query.now = UINT64_MAX;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage == 1);
    CHECK(argand_field_deadline(&field,UINT64_MAX,ARGAND_MOTION_FULL,1,&next) == ARGAND_RESULT_OK && !next.scheduled);
    ripple->rings = ARGAND_FIELD_MAX_RINGS+1;
    sample.value = -41;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OUT_OF_RANGE && sample.value == -41);
    /* The limit is the field's setting. */
    ripple->max_rings = ARGAND_FIELD_MAX_RINGS+1;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK);
    ripple->rings = 3;
    ripple->max_rings = 2;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OUT_OF_RANGE);
    return 0;
}

static int ripple_precision(void)
{
    ArgandField field = {.kind=ARGAND_FIELD_RIPPLE,.as.ripple=argand_ripple_field_default()};
    ArgandRippleField *ripple = &field.as.ripple;
    ripple->first_radius = ripple->last_radius = 5;
    ripple->falloff = ARGAND_OPTICAL_LINEAR;
    ArgandFieldQuery query = {.position={3,4},.now=0,.motion=ARGAND_MOTION_FULL};
    ArgandFieldSample sample;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage == 1);
    query.position = (ArgandPoint){6,0};
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage == 0);
    query.position.x = 4;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage == 0);
    query.position.x = 4.25;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage == .25);

    ripple->origin.x = -0x1p-54;
    ripple->width = 0x1p-54;
    ripple->first_radius = ripple->last_radius = 1;
    query.position.x = 1;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage == 0);
    ripple->origin.x = -nextafter(0x1p-54,0);
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage == 0x1p-53);

    ripple->origin.x = 0;
    ripple->width = ripple->first_radius = ripple->last_radius = .5;
    query.position = (ArgandPoint){nextafter(1,0),0x1p-26};
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage == 0);
    query.position.y = nextafter(0x1p-26,0);
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage > 0 && sample.coverage < 1e-30);

    ripple->first_radius = 1;
    ripple->last_radius = nextafter(1,2);
    ripple->lifetime_us = UINT64_MAX;
    ripple->width = 0x1p-115;
    query.position = (ArgandPoint){1,0};
    query.now = 1;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && fabs(sample.coverage-.5) < 1e-15);

    ripple->origin = (ArgandPoint){-DBL_MAX,-DBL_MAX};
    ripple->aspect = (ArgandPoint){DBL_MAX,DBL_MAX};
    ripple->falloff = ARGAND_OPTICAL_GAUSSIAN;
    ripple->width = DBL_MAX;
    query.position = (ArgandPoint){DBL_MAX,DBL_MAX};
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage == 0);
    return 0;
}

static int wave_precision(void)
{
    ArgandField field = {.kind=ARGAND_FIELD_WAVE,.as.wave=argand_wave_field_default()};
    ArgandWaveField *wave = &field.as.wave;
    wave->start_us = 25;
    wave->period_us = 100;
    ArgandFieldQuery query = {.position={2,0},.now=25,.motion=ARGAND_MOTION_FULL};
    ArgandFieldSample sample;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.value == 1 && sample.coverage == 1);
    query.now = 50;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.value == 0);
    query.now = 100;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.value == 0);
    query.now = 75;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.value == -1);
    query.motion = ARGAND_MOTION_REDUCED;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.value == 1);
    ArgandDeadline next;
    CHECK(argand_field_deadline(&field,24,ARGAND_MOTION_REDUCED,0,&next) == ARGAND_RESULT_OK && next.scheduled && next.at == 25);
    CHECK(argand_field_deadline(&field,25,ARGAND_MOTION_REDUCED,0,&next) == ARGAND_RESULT_OK && !next.scheduled);
    CHECK(argand_field_deadline(&field,25,ARGAND_MOTION_FULL,0,&next) == ARGAND_RESULT_OK && next.scheduled && next.at == 16025);

    wave->start_us = 0;
    wave->period_us = 0;
    wave->origin.x = -DBL_MAX;
    wave->cycles_per_unit = (ArgandPoint){DBL_MAX,1};
    query = (ArgandFieldQuery){.position={DBL_MAX,.25},.now=0,.motion=ARGAND_MOTION_FULL};
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.value == 1);
    wave->origin.x = 0;
    wave->cycles_per_unit.x = 0x1.0000000000001p-52;
    wave->phase_turns = -0x1p-51;
    query.position = (ArgandPoint){0x1.0000000000001p52,0};
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.value == 0x1.921fb54442d18p-102);

    wave->cycles_per_unit = (ArgandPoint){0,0};
    wave->phase_turns = .5;
    wave->period_us = UINT64_MAX;
    query.now = UINT64_MAX/2;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.value > 0 && sample.value < 2e-19);
    const double positive = sample.value;
    ++query.now;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.value == -positive);
#if !defined(__wasm__)
    fenv_t saved;
    CHECK(!fegetenv(&saved));
    CHECK(!fesetround(FE_DOWNWARD));
    CHECK(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
    const ArgandResult result = argand_field_sample(&field,query,&sample);
    const bool preserved = fegetround() == FE_DOWNWARD && fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO;
    CHECK(!fesetenv(&saved));
    CHECK(result == ARGAND_RESULT_OK && preserved && sample.value == -positive);
#endif
    return 0;
}

static int optical_tails(void)
{
    ArgandField field = {.kind=ARGAND_FIELD_RIPPLE,.as.ripple=argand_ripple_field_default()};
    ArgandRippleField *ripple = &field.as.ripple;
    ripple->last_radius = 0;
    ripple->falloff = ARGAND_OPTICAL_INVERSE_QUADRATIC;
    ripple->fade = ARGAND_LINEAR;
    ripple->origin.x = 0x1.ep483;
    ArgandFieldQuery query = {.position={0x1.6a09e667f3bcdp+537,0},.now=0,.motion=ARGAND_MOTION_FULL};
    ArgandFieldSample sample;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage == 0x1p-1074);
    query.position.y = 1;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage == 0x1p-1074);
    ripple->origin.x = 0;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage == 0);
    ripple->first_radius = ripple->last_radius = 0x1.ep483;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage == 0x1p-1074);
    ripple->first_radius = ripple->last_radius = 0;
    ripple->lifetime_us = 2;
    ripple->peak = .75;
    query = (ArgandFieldQuery){.position={0x1.bp536,0},.now=1,.motion=ARGAND_MOTION_FULL};
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage == 0x1p-1074);

    ripple->falloff = ARGAND_OPTICAL_LINEAR;
    ripple->lifetime_us = UINT64_MAX;
    ripple->peak = 1;
    ripple->fade = ARGAND_SINE;
    query = (ArgandFieldQuery){.position={0,0},.now=UINT64_MAX-1,.motion=ARGAND_MOTION_FULL};
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK &&
          fabs(sample.coverage/0x1.3bd3cc9be45dep-127-1) < 2e-15);
    ripple->fade = ARGAND_EASE_OUT;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage == 0x1p-63);
    ++query.now;
    CHECK(argand_field_sample(&field,query,&sample) == ARGAND_RESULT_OK && sample.coverage == 0);
    return 0;
}

typedef struct FieldFixture { ArgandField field; ArgandFieldInk ink; } FieldFixture;

static ArgandResult field_measure(const void *data, ArgandMeasureContext *context, ArgandConstraints limits, ArgandCellSize *out)
{
    (void)data;
    (void)context;
    (void)limits;
    *out = (ArgandCellSize){7,3};
    return ARGAND_RESULT_OK;
}

static ArgandResult field_layout(const void *data, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)data;
    (void)context;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

static ArgandResult field_paint(const void *data, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)assigned;
    const FieldFixture *fixture = data;
    const ArgandResult result = argand_paint_glyph(paint,(ArgandCellPoint){1,1},(ArgandByteView){"x",1},1,
                                                   (ArgandCellStyle){.foreground={255,255,255,255}});
    if (result != ARGAND_RESULT_OK) return result;
    return argand_field_draw(&fixture->field,&fixture->ink,paint,(ArgandCellRect){{INT32_MIN,1},{UINT32_MAX,1}},0,
                             ARGAND_MOTION_FULL);
}

static int palette_and_paint(void)
{
    const ArgandRgba levels[] = {{50,0,0,255},{0,180,0,255},{0,0,250,255}};
    const ArgandPaletteRamp ramp = {.palette={.colors=levels,.count=3},.filter=ARGAND_PALETTE_STEP,.address=ARGAND_PAINT_PAD,
        .interpolation={.space=ARGAND_COLOR_SRGB,.gamut=ARGAND_GAMUT_CLIP,.hue=ARGAND_HUE_SHORTER,.alpha=ARGAND_ALPHA_STRAIGHT},.easing=ARGAND_LINEAR};
    FieldFixture fixture = {
        .field={.kind=ARGAND_FIELD_WAVE,.as.wave={.origin={.5,.5},.cycles_per_unit={.25,0}}},
        .ink={.palette=&ramp,.opacity=.5}
    };
    ArgandRgba color;
    CHECK(argand_field_color(&fixture.field,&fixture.ink,(ArgandFieldQuery){.position={3.5,1.5},.now=0,.motion=ARGAND_MOTION_FULL},&color) == ARGAND_RESULT_OK);
    CHECK(color.red == 50 && color.green == 0 && color.alpha == 128);

    const ArgandComponentOps ops = {.measure=field_measure,.layout=field_layout,.paint=field_paint};
    ArgandTree *tree;
    ArgandNodeId node;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree,(ArgandNodeId){0},&ops,&fixture,(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&node) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){7,3}) == ARGAND_RESULT_OK);
    ArgandCellBackground background;
    CHECK(argand_frame_background(argand_tree_frame(tree),(ArgandCellPoint){1,1},&background) == ARGAND_RESULT_OK);
    CHECK(background.color.blue == 250 && background.color.alpha == 128 && background.owner == argand_node_owner(node));
    CHECK(argand_frame_background(argand_tree_frame(tree),(ArgandCellPoint){1,0},&background) == ARGAND_RESULT_OK && !background.owner);
    ArgandCellView glyph;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){1,1},&glyph) == ARGAND_RESULT_OK && glyph.glyph.count == 1);
    CHECK(glyph.glyph.data[0] == 'x');
    fixture.ink.opacity = NAN;
    CHECK(argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_PAINT) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){7,3}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_frame_background(argand_tree_frame(tree),(ArgandCellPoint){1,1},&background) == ARGAND_RESULT_OK && background.color.blue == 250);

    const ArgandRgba saturated[] = {{255,0,0,255},{0,0,255,255}};
    const ArgandPaletteRamp reject = {.palette={.colors=saturated,.count=2},.filter=ARGAND_PALETTE_LINEAR,.address=ARGAND_PAINT_PAD,
        .interpolation={.space=ARGAND_COLOR_OKLCH,.gamut=ARGAND_GAMUT_REJECT,.hue=ARGAND_HUE_SHORTER,.alpha=ARGAND_ALPHA_STRAIGHT},.easing=ARGAND_LINEAR};
    fixture.ink = (ArgandFieldInk){.palette=&reject,.opacity=1};
    fixture.field.as.wave.start_us = 1;
    CHECK(argand_field_color(&fixture.field,&fixture.ink,(ArgandFieldQuery){.position={.5,.5},.now=0,.motion=ARGAND_MOTION_FULL},&color) == ARGAND_RESULT_OK);
    CHECK(color.red == 0 && color.green == 0 && color.blue == 0 && color.alpha == 0);
    CHECK(argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_PAINT) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){7,3}) == ARGAND_RESULT_OK);
    CHECK(argand_frame_background(argand_tree_frame(tree),(ArgandCellPoint){1,1},&background) == ARGAND_RESULT_OK && !background.owner);
    fixture.field.as.wave.start_us = 0;
    CHECK(argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_PAINT) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){7,3}) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_frame_background(argand_tree_frame(tree),(ArgandCellPoint){1,1},&background) == ARGAND_RESULT_OK && !background.owner);
    argand_tree_destroy(tree);
    return 0;
}

int main(void)
{
    return optical() || ripple_clock() || ripple_precision() || wave_precision() || optical_tails() || palette_and_paint();
}
