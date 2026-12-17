#include <argand/cell_layer.h>
#include <argand/field.h>
#include <argand/shade.h>
#include <argand/numeric.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"cell layer consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static ArgandRgba rgb(uint32_t v) { return (ArgandRgba){(uint8_t)(v >> 16),(uint8_t)(v >> 8),(uint8_t)v,255}; }
static uint32_t packed(ArgandRgba c) { return ((uint32_t)c.red << 16)|((uint32_t)c.green << 8)|c.blue; }

static ArgandDrawnCell get(const ArgandCellLayer *layer, int32_t x, int32_t y)
{
    ArgandDrawnCell cell;
    CHECK(argand_cell_layer_get(layer,(ArgandCellPoint){x,y},&cell) == ARGAND_RESULT_OK);
    return cell;
}

static void numerics(void)
{
    CHECK(argand_hash32(0) == 0 && argand_hash32(1) == 1753845952u && argand_hash32(2030) == 4243534956u);
    CHECK(argand_table_sin(0) == 0 && argand_table_sin(90) == 1 && argand_table_cos(0) == 1);
    CHECK(fabs(argand_table_sin(30)-.5) < 1e-6 && fabs(argand_table_sin(-30)+.5) < 1e-6);
    CHECK(fabs(argand_series_sin(3.14159265358979323846/6)-.5) < 1e-15);
    CHECK(fabs(argand_series_cos(2.5)-cos(2.5)) < 1e-14 && fabs(argand_series_sin(-7.25)-sin(-7.25)) < 1e-14);
    CHECK(fabs(argand_series_exp_negative(1)-exp(-1)) < 1e-15 && argand_series_exp_negative(746) == 0);
    CHECK(isnan(argand_series_exp_negative(-1)));
    CHECK(fabs(argand_series_pow(.5,.65)-pow(.5,.65)) < 1e-13 && argand_series_pow(0,0) == 1 && argand_series_pow(0,2) == 0);
    CHECK(fabs(argand_series_pow(37.5,1.5)-pow(37.5,1.5)) < 1e-9);
    CHECK(fabs(argand_series_pow_unit(.3,1.8)-pow(.3,1.8)) < 1e-13 && argand_series_pow_unit(2,3) == 1);
    CHECK(fabs(argand_newton_sqrt(2)-sqrt(2)) < 1e-15 && argand_newton_sqrt(-4) == 0);
}

static void mixing(void)
{
    /* The two rounding rules part on a half-way channel. */
    const ArgandMixRules weighted = {.rounding=ARGAND_MIX_ROUND_WEIGHTED}, nearest = {.rounding=ARGAND_MIX_ROUND_NEAREST};
    CHECK(argand_rgba_mix(rgb(0x000000),rgb(0x030303),.5,&weighted).red == 2);
    CHECK(argand_rgba_mix(rgb(0x000000),rgb(0xffffff),2,&nearest).red == 255);
    /* The layer's stock rules, explicitly: weighted, half blocks. */
    const ArgandCellStyle half = {.foreground=rgb(0x204060),.background=rgb(0x000000)};
    const ArgandByteView upper = {"\xe2\x96\x80",3}, dots = {"\xe2\xa3\xbf",3};
    CHECK(packed(argand_glyph_flatten(upper,half,&(ArgandMixRules){.rounding=ARGAND_MIX_ROUND_WEIGHTED,.flatten=ARGAND_FLATTEN_HALF_BLOCKS})) == 0x102030);
    CHECK(packed(argand_glyph_flatten(upper,half,&(ArgandMixRules){.flatten=ARGAND_FLATTEN_BACKGROUND})) == 0);
    const ArgandCellStyle lit = {.foreground=rgb(0x808080),.background=rgb(0x000000)};
    CHECK(packed(argand_glyph_flatten(dots,lit,&(ArgandMixRules){.rounding=ARGAND_MIX_ROUND_NEAREST,.flatten=ARGAND_FLATTEN_COVERAGE})) == 0x808080);
    CHECK(packed(argand_glyph_flatten(dots,lit,&(ArgandMixRules){.rounding=ARGAND_MIX_ROUND_WEIGHTED,.flatten=ARGAND_FLATTEN_HALF_BLOCKS})) == 0);
}

static void painting(void)
{
    ArgandCellLayer *layer;
    CHECK(argand_cell_layer_create(NULL,(ArgandCellSize){6,3},&layer) == ARGAND_RESULT_OK);
    const ArgandMixRules rules = {0};
    CHECK(argand_cell_layer_fill(layer,(ArgandDrawnCell){.scalar=32,.foreground=rgb(0x111111),.background=rgb(0x101010)}) == ARGAND_RESULT_OK);
    /* A glyph over a half block keeps the flattened color as background. */
    CHECK(argand_cell_layer_set(layer,(ArgandCellPoint){1,1},(ArgandDrawnCell){.scalar=0x2580,.foreground=rgb(0x204060),.background=rgb(0x000000)}) == ARGAND_RESULT_OK);
    CHECK(argand_cell_layer_glyph(layer,(ArgandCellPoint){1,1},'*',rgb(0xffffff),.5,rules) == ARGAND_RESULT_OK);
    ArgandDrawnCell c = get(layer,1,1);
    CHECK(c.scalar == '*' && packed(c.background) == 0x102030 && packed(c.foreground) == 0x889098);
    CHECK(argand_cell_layer_glyph(layer,(ArgandCellPoint){-1,9},'*',rgb(0xffffff),1,rules) == ARGAND_RESULT_OK);
    /* Dots accumulate bits; the last dot sets the ink. */
    CHECK(argand_cell_layer_dot(layer,(ArgandCellPoint){0,0},rgb(0xff0000),1,rules) == ARGAND_RESULT_OK);
    CHECK(argand_cell_layer_dot(layer,(ArgandCellPoint){1,3},rgb(0x0000ff),1,rules) == ARGAND_RESULT_OK);
    c = get(layer,0,0);
    CHECK(c.scalar == 0x2881 && packed(c.foreground) == 0x0000ff && packed(c.background) == 0x101010);
    /* A horizontal line along sample row 4 lights every sample of row 1's top. */
    CHECK(argand_cell_layer_line(layer,0,1,5.5,1,rgb(0x00ff00),1,rules) == ARGAND_RESULT_OK);
    for (int32_t x = 2; x < 6; ++x) CHECK(get(layer,x,1).scalar == 0x2809);
    /* Fully clipped lines and lines with clipped ends touch only the grid. */
    CHECK(argand_cell_layer_line(layer,-9,-9,-5,-1,rgb(0x00ff00),1,rules) == ARGAND_RESULT_OK);
    CHECK(argand_cell_layer_line(layer,-2,2.25,20,2.25,rgb(0x00ff00),1,rules) == ARGAND_RESULT_OK);
    CHECK(get(layer,0,2).scalar == 0x2812 && get(layer,5,2).scalar == 0x2812);
    CHECK(argand_cell_layer_tint(layer,(ArgandCellPoint){4,0},rgb(0xffffff),1,false,rules) == ARGAND_RESULT_OK);
    CHECK(packed(get(layer,4,0).background) == 0xffffff);
    CHECK(argand_cell_layer_line(layer,0,0,NAN,1,rgb(0),1,rules) == ARGAND_RESULT_INVALID_ARGUMENT);

    /* Composite: black is empty; weights apply per channel role. */
    ArgandCellLayer *tile;
    CHECK(argand_cell_layer_create(NULL,(ArgandCellSize){3,1},&tile) == ARGAND_RESULT_OK);
    CHECK(argand_cell_layer_tint(tile,(ArgandCellPoint){0,0},rgb(0x646464),1,false,rules) == ARGAND_RESULT_OK);
    CHECK(argand_cell_layer_glyph(tile,(ArgandCellPoint){2,0},'+',rgb(0xc8c8c8),1,rules) == ARGAND_RESULT_OK);
    CHECK(argand_cell_layer_fill(layer,(ArgandDrawnCell){.scalar=32,.foreground=rgb(0),.background=rgb(0)}) == ARGAND_RESULT_OK);
    ArgandCellCompositeOptions options = argand_cell_composite_options_default();
    options.origin_x = 2.6;
    options.origin_y = .2;
    options.pivot = (ArgandCellPoint){1,0};
    options.background_weight = .5;
    CHECK(argand_cell_layer_composite(layer,tile,&options) == ARGAND_RESULT_OK);
    CHECK(packed(get(layer,2,0).background) == 0x323232 && get(layer,3,0).scalar == 32);
    c = get(layer,4,0);
    CHECK(c.scalar == '+' && packed(c.foreground) == 0xc8c8c8 && packed(c.background) == 0);

    /* Frames round-trip scalars and colors. */
    ArgandFrame *frame;
    CHECK(argand_frame_create(NULL,(ArgandCellSize){6,3},&frame) == ARGAND_RESULT_OK);
    CHECK(argand_cell_layer_write_frame(layer,frame) == ARGAND_RESULT_OK);
    ArgandCellLayer *copy;
    CHECK(argand_cell_layer_create(NULL,(ArgandCellSize){6,3},&copy) == ARGAND_RESULT_OK);
    CHECK(argand_cell_layer_read_frame(copy,frame) == ARGAND_RESULT_OK);
    for (int32_t y = 0; y < 3; ++y)
        for (int32_t x = 0; x < 6; ++x) {
            const ArgandDrawnCell a = get(layer,x,y), b = get(copy,x,y);
            CHECK(a.scalar == b.scalar && packed(a.foreground) == packed(b.foreground) &&
                  packed(a.background) == packed(b.background));
        }
    argand_frame_destroy(frame);
    argand_cell_layer_destroy(copy);
    argand_cell_layer_destroy(tile);
    argand_cell_layer_destroy(layer);
}

typedef struct Seen { int calls; double distance[16]; ArgandCellPoint position[16]; ArgandFieldCenter center; } Seen;

/* Replace, tint and stamp, each over the result of the one before. */
static ArgandResult shade(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    Seen *seen = context;
    const ArgandFieldOffset at = argand_field_offset(&seen->center,sample->cell);
    seen->position[seen->calls] = sample->position;
    seen->distance[seen->calls++] = at.distance;
    CHECK(sample->below.columns == 1 && sample->below.glyph.count == 1 && sample->rules &&
          sample->rules->rounding == ARGAND_MIX_ROUND_WEIGHTED && sample->rules->flatten == ARGAND_FLATTEN_HALF_BLOCKS);
    if (sample->cell.x == 0)
        *out = (ArgandShadeCell){.glyph={"#",1},.columns=1,.style={.foreground=rgb(0x010203),.background=rgb(0x040506)}};
    if (at.distance < 2.5) *out = argand_shade_tint(*out,rgb(0xffffff),1,false,sample->rules);
    if (at.dx == 0 && at.dy == 0) *out = argand_shade_glyph(*out,(ArgandByteView){"+",1},rgb(0x808080),1,sample->rules);
    *keep = sample->cell.y != 2 || sample->cell.x != 1;
    return ARGAND_RESULT_OK;
}

static ArgandResult wide(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    (void)context; (void)sample; (void)keep;
    out->glyph = (ArgandByteView){"ab",2};
    return ARGAND_RESULT_OK;
}

static void fields(void)
{
    ArgandCellLayer *layer;
    CHECK(argand_cell_layer_create(NULL,(ArgandCellSize){4,3},&layer) == ARGAND_RESULT_OK);
    CHECK(argand_cell_layer_set(layer,(ArgandCellPoint){1,2},(ArgandDrawnCell){.scalar='k',.foreground=rgb(0x111111),.background=rgb(0x222222)}) == ARGAND_RESULT_OK);
    /* Bounds hang off the left and bottom; offsets put the centre on (2, 1). */
    Seen seen = {.calls=0,.center={.x=2.5,.y=1,.offset_x=.5,.aspect_y=2,.root=ARGAND_FIELD_ROOT_NEWTON}};
    const ArgandCellRect bounds = {{-1,1},{4,5}};
    CHECK(argand_cell_layer_shade(layer,bounds,0,ARGAND_MOTION_FULL,(ArgandMixRules){0},shade,&seen) == ARGAND_RESULT_OK);
    CHECK(seen.calls == 6);
    CHECK(seen.position[0].x == 1 && seen.position[0].y == 0 && seen.position[5].x == 3 && seen.position[5].y == 1);
    CHECK(seen.distance[0] == 2 && seen.distance[1] == 1 && seen.distance[2] == 0 && seen.distance[5] == 2);
    CHECK(fabs(seen.distance[3]-sqrt(8)) < 1e-15 && fabs(seen.distance[4]-sqrt(5)) < 1e-15);
    ArgandDrawnCell c = get(layer,0,1);
    CHECK(c.scalar == '#' && packed(c.foreground) == 0x010203 && packed(c.background) == 0xffffff);
    c = get(layer,2,1);
    CHECK(c.scalar == '+' && packed(c.background) == 0xffffff && packed(c.foreground) == 0x808080);
    CHECK(packed(get(layer,0,2).background) == 0x040506 && packed(get(layer,2,0).background) == 0);
    /* A cleared keep leaves the cell as it was. */
    CHECK(get(layer,1,2).scalar == 'k' && packed(get(layer,1,2).background) == 0x222222);
    /* The libm root agrees with Newton's on these exact squares. */
    seen.calls = 0;
    seen.center.root = ARGAND_FIELD_ROOT_LIBM;
    CHECK(argand_cell_layer_shade(layer,bounds,0,ARGAND_MOTION_FULL,(ArgandMixRules){0},shade,&seen) == ARGAND_RESULT_OK);
    CHECK(seen.distance[3] == sqrt(8) && seen.distance[1] == 1);
    CHECK(argand_cell_layer_shade(layer,bounds,0,ARGAND_MOTION_FULL,(ArgandMixRules){0},wide,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_layer_shade(layer,bounds,0,ARGAND_MOTION_FULL,(ArgandMixRules){0},NULL,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_layer_shade(layer,bounds,0,ARGAND_MOTION_FULL,(ArgandMixRules){.flatten=(ArgandFlatten)9},shade,&seen) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_cell_layer_destroy(layer);
}

int main(void)
{
    numerics();
    mixing();
    painting();
    fields();
    puts("cell layer consumer ok");
    return 0;
}
