#include <argand/component.h>
#include <argand/text_effect.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr,"text effect line %d: %s\n",__LINE__,#test); exit(EXIT_FAILURE); \
} } while (0)
#define BYTES(s) ((ArgandByteView){(s),sizeof(s)-1})

static const ArgandCellStyle red = {.foreground={255,0,0,255},.background={0,0,0,0}};
static const ArgandTextPaintOptions ink = {.base={.color={ .foreground={255,0,0,255},.background={0,0,0,0} },.owner=99,.foreground=NULL,.background=NULL}};
static const char combined[] = "e\xcc\x81";
static const char astronaut[] = "👩‍🚀";

static ArgandTextLayout *layout(const char *content, ArgandDirection direction)
{
    const ArgandTextLayoutOptions options = {.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO},.align=ARGAND_TEXT_ALIGN_START,
                                             .base_direction=direction,.tab_stop=4};
    ArgandTextLayout *out;
    CHECK(argand_text_layout_create_borrowed(NULL,(ArgandByteView){content,strlen(content)},&options,&out) == ARGAND_RESULT_OK);
    return out;
}

static ArgandFrame *frame(uint32_t columns, uint32_t rows, ArgandSurfaceView *view)
{
    ArgandFrame *out;
    CHECK(argand_frame_create(NULL,(ArgandCellSize){columns,rows},&out) == ARGAND_RESULT_OK);
    CHECK(argand_surface_root(out,view) == ARGAND_RESULT_OK);
    return out;
}

static ArgandCellView cell(const ArgandFrame *frame, int32_t x, int32_t y)
{
    ArgandCellView view;
    CHECK(argand_frame_cell(frame,(ArgandCellPoint){x,y},&view) == ARGAND_RESULT_OK);
    return view;
}

static void glyph(const ArgandFrame *frame, int32_t x, int32_t y, const char *text)
{
    const ArgandCellView view = cell(frame,x,y);
    const size_t bytes = strlen(text);
    CHECK(view.glyph.count == bytes && (!bytes || memcmp(view.glyph.data,text,bytes) == 0));
}

static void bidi_and_settle(void)
{
    ArgandTextLayout *text = layout("אב",ARGAND_DIRECTION_RTL);
    ArgandSurfaceView view;
    ArgandFrame *f = frame(4,1,&view);
    ArgandTextPaintOptions options = ink;
    ArgandTextEffect effect = {.schedule={.stagger_us=10}};
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
    glyph(f,0,0,"");
    glyph(f,1,0,"א");
    argand_frame_destroy(f);

    effect.order = ARGAND_TEXT_EFFECT_VISUAL;
    f = frame(4,1,&view);
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
    glyph(f,0,0,"ב");
    glyph(f,1,0,"");
    argand_frame_destroy(f);

    effect.order = ARGAND_TEXT_EFFECT_REVERSE_VISUAL;
    options.elapsed_us = 10;
    f = frame(4,1,&view);
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
    glyph(f,0,0,"ב");
    glyph(f,1,0,"א");
    argand_frame_destroy(f);

    effect.visibility = ARGAND_TEXT_HIDE;
    options.elapsed_us = 0;
    options.motion = ARGAND_MOTION_REDUCED;
    f = frame(4,1,&view);
    CHECK(argand_frame_set_glyph(f,(ArgandCellPoint){0,0},BYTES("."),1,red,88) == ARGAND_RESULT_OK);
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
    glyph(f,0,0,".");
    glyph(f,1,0,"");
    CHECK(cell(f,0,0).owner == 88);
    argand_frame_destroy(f);
    argand_text_layout_destroy(text);
    puts("logical and visual bidi reveal, boundary timing and reduced hide");
}

static void substitutions(void)
{
    ArgandTextLayout *text = layout("e\xcc\x81👩‍🚀",ARGAND_DIRECTION_LTR);
    ArgandSurfaceView view;
    ArgandFrame *f = frame(6,1,&view);
    const ArgandByteView alph[] = {BYTES("*"),BYTES("界")};
    ArgandTextEffect effect = {.delay_us=4,.duration_us=20,.visibility=ARGAND_TEXT_VISIBLE,
                               .glyphs={.kind=ARGAND_TEXT_SCRAMBLE,.alphabet=alph,.count=2,.interval_us=3,.rotations=0},.seed=61};
    ArgandTextPaintOptions options = ink;
    options.elapsed_us = 3;
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
    glyph(f,0,0,combined);
    glyph(f,1,0,astronaut);
    options.elapsed_us = 4;
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
    glyph(f,0,0,"*");
    glyph(f,1,0,"界");
    const ArgandCellView tail = cell(f,2,0);
    CHECK(tail.lead.x == 1 && tail.glyph_columns == 2 && tail.owner == 99);
    options.elapsed_us = 24;
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
    glyph(f,0,0,combined);
    glyph(f,1,0,astronaut);
    argand_frame_destroy(f);

    f = frame(2,1,&view);
    ArgandSurfaceView clipped;
    CHECK(argand_surface_child(&view,(ArgandCellRect){{0,0},{2,1}},NULL,&clipped) == ARGAND_RESULT_OK);
    options.elapsed_us = 4;
    CHECK(argand_text_effect_paint(&clipped,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
    glyph(f,0,0,"*");
    glyph(f,1,0,"");
    argand_frame_destroy(f);
    argand_text_layout_destroy(text);

    const ArgandByteView cycle[] = {BYTES("x"),BYTES("y"),BYTES("z")};
    text = layout("Q",ARGAND_DIRECTION_LTR);
    effect = (ArgandTextEffect){.duration_us=20,.visibility=ARGAND_TEXT_VISIBLE,
                                .glyphs={.kind=ARGAND_TEXT_FLIPBOARD,.alphabet=cycle,.count=3,.interval_us=2,.rotations=0},.seed=318};
    f = frame(1,1,&view);
    char observed[3];
    for (size_t i = 0; i < 3; ++i) {
        options.elapsed_us = 2*i;
        CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
        observed[i] = cell(f,0,0).glyph.data[0];
        CHECK(observed[i] >= 'x' && observed[i] <= 'z');
        if (i) CHECK(observed[i] == 'x' + (observed[i-1]-'x'+1)%3);
    }
    options.elapsed_us = 0;
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
    CHECK(cell(f,0,0).glyph.data[0] == observed[0]);
    effect.glyphs.rotations = 3;
    options.elapsed_us = 2;
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
    CHECK(cell(f,0,0).glyph.data[0] == observed[1]);
    const ArgandTimeUs durations[] = {120,UINT64_MAX-3};
    effect.glyphs.interval_us = 1;
    for (size_t i = 0; i < sizeof(durations)/sizeof(durations[0]); ++i) {
        effect.duration_us = durations[i];
        const ArgandTimeUs step = effect.duration_us/12;
        for (unsigned boundary = 1; boundary <= 12; ++boundary) {
            options.elapsed_us = step*boundary-1;
            CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
            CHECK(cell(f,0,0).glyph.data[0] == 'x' + (observed[0]-'x'+boundary-1)%3);
            ++options.elapsed_us;
            CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
            CHECK(cell(f,0,0).glyph.data[0] ==
                  (boundary == 12 ? 'Q' : 'x' + (observed[0]-'x'+boundary)%3));
        }
    }
    argand_frame_destroy(f);
    argand_text_layout_destroy(text);
    puts("clocked substitutions preserve width and hit exact small and full-width glyph steps");
}

typedef struct TransformState { bool fail, bad_width, bad_offset; size_t visits; } TransformState;

static ArgandResult transform(void *opaque, const ArgandTextEffectSample *sample, ArgandTextPose *pose)
{
    TransformState *state = opaque;
    ++state->visits;
    CHECK(sample->line_begin == 0 && sample->line_end > sample->cluster.position.x);
    if (state->fail && sample->logical_index == 1) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (state->bad_width) {
        pose->glyph = BYTES("界");
        return ARGAND_RESULT_OK;
    }
    if (state->bad_offset) {
        pose->offset.x = 2147483648.0;
        return ARGAND_RESULT_OK;
    }
    const ArgandTextMotion motion = {.travel={10,0},.easing=ARGAND_LINEAR};
    ArgandResult result = argand_text_pose_motion(sample,&motion,pose);
    if (result == ARGAND_RESULT_OK) result = argand_text_pose_noise(sample,(ArgandPoint){0,0},10,true,pose);
    pose->hue_degrees = 120;
    return result;
}

static void trails_and_atomic_errors(void)
{
    ArgandTextLayout *text = layout("A",ARGAND_DIRECTION_LTR);
    ArgandSurfaceView view;
    ArgandFrame *f = frame(12,1,&view);
    TransformState state = {0};
    ArgandTextEffect effect = {.duration_us=100,.trails={.count=2,.spacing_us=20,.decay=.5},.transform=transform,.context=&state};
    ArgandTextPaintOptions options = ink;
    options.elapsed_us = 60;
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
    CHECK(state.visits == 3);
    glyph(f,4,0,"A");
    glyph(f,6,0,"A");
    glyph(f,8,0,"A");
    const ArgandCellView current = cell(f,4,0);
    CHECK(current.style.foreground.green == 255 && current.style.foreground.red == 0);
    CHECK(current.style.foreground.alpha == 153 && cell(f,6,0).style.foreground.alpha == 51 &&
          cell(f,8,0).style.foreground.alpha == 13);
    argand_frame_destroy(f);

    f = frame(12,1,&view);
    options.motion = ARGAND_MOTION_REDUCED;
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
    CHECK(state.visits == 3 && cell(f,0,0).style.foreground.red == 255);
    glyph(f,4,0,"");
    argand_frame_destroy(f);
    argand_text_layout_destroy(text);

    f = frame(12,1,&view);
    text = layout("AB",ARGAND_DIRECTION_LTR);
    CHECK(argand_frame_set_glyph(f,(ArgandCellPoint){0,0},BYTES("."),1,red,88) == ARGAND_RESULT_OK);
    const ArgandCellView before = cell(f,0,0);
    options.motion = ARGAND_MOTION_FULL;
    state.fail = true;
    effect.trails = (ArgandTextTrails){0};
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) ==
          ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    CHECK(cell(f,0,0).glyph.data == before.glyph.data && cell(f,0,0).owner == 88);
    glyph(f,4,0,"");
    state.fail = false;
    state.bad_width = true;
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) ==
          ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(cell(f,0,0).glyph.data == before.glyph.data);
    state.bad_width = false;
    state.bad_offset = true;
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) ==
          ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(cell(f,0,0).glyph.data == before.glyph.data);
    state.bad_offset = false;
    CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
    glyph(f,4,0,"A");
    glyph(f,5,0,"B");
    argand_text_layout_destroy(text);
    argand_frame_destroy(f);
    puts("shared motion and hue, deterministic trail alpha, reduced settlement and callback rollback");
}

static void motion_sampling(void)
{
    ArgandTextEffectSample sample = {.progress=.25,.travel=.5,.seed=53,.identity=91,.local_us=17};
    const ArgandTextMotion motion = {.travel={2,2},.orbit={4,6},.cycles=1,.hue_degrees=180};
    ArgandTextPose pose = {.opacity=1};
    CHECK(argand_text_pose_motion(&sample,&motion,&pose) == ARGAND_RESULT_OK);
    CHECK(fabs(pose.offset.x-1) < 1e-12 && fabs(pose.offset.y-4) < 1e-12 && pose.hue_degrees == 90);

    ArgandTextPose first = {.opacity=1}, again = first, later = first;
    const ArgandPoint extent = {4,6};
    CHECK(argand_text_pose_noise(&sample,extent,8,true,&first) == ARGAND_RESULT_OK);
    CHECK(fabs(first.offset.x) <= 2 && fabs(first.offset.y) <= 3);
    sample.local_us = 68;
    CHECK(argand_text_pose_noise(&sample,extent,8,true,&later) == ARGAND_RESULT_OK);
    CHECK(first.offset.x != later.offset.x && first.offset.y != later.offset.y);
    sample.local_us = 17;
    CHECK(argand_text_pose_noise(&sample,extent,8,true,&again) == ARGAND_RESULT_OK);
    CHECK(first.offset.x == again.offset.x && first.offset.y == again.offset.y);
    puts("elliptical displacement and hue, bounded clock-independent seeded noise");
}

static ArgandResult step_travel(void *context, const ArgandTextEffectSample *sample, ArgandTextPose *pose)
{
    (void)context;
    const ArgandTextMotion motion = {.travel={4,0},.easing=ARGAND_STEP_END};
    return argand_text_pose_motion(sample,&motion,pose);
}

static void reverse_travel_endpoint(void)
{
    ArgandTextLayout *text = layout("A",ARGAND_DIRECTION_LTR);
    const ArgandTextEffect effect = {.delay_us=7,.duration_us=UINT64_MAX-7,.visibility=ARGAND_TEXT_VISIBLE,
                                     .transform=step_travel};
    const ArgandTimeUs times[] = {7,8,UINT64_MAX-1,UINT64_MAX};
    for (size_t i = 0; i < sizeof(times)/sizeof(times[0]); ++i) {
        ArgandSurfaceView view;
        ArgandFrame *f = frame(5,1,&view);
        ArgandTextPaintOptions options = ink;
        options.elapsed_us = times[i];
        CHECK(argand_text_effect_paint(&view,(ArgandCellPoint){0,0},text,&options,&effect) == ARGAND_RESULT_OK);
        glyph(f,i == 0 ? 4 : 0,0,"A");
        glyph(f,i == 0 ? 0 : 4,0,"");
        argand_frame_destroy(f);
    }
    argand_text_layout_destroy(text);
    puts("reveal travel preserves the first and last integer clock ticks for step easing");
}

typedef struct AllocationLog { size_t calls, live, refuse; } AllocationLog;

static void *allocate(void *context, size_t bytes, size_t alignment)
{
    AllocationLog *log = context;
    CHECK(bytes && alignment);
    if (++log->calls == log->refuse) return NULL;
    void *value = malloc(bytes);
    CHECK(value);
    ++log->live;
    return value;
}

static void release(void *context, void *address, size_t bytes, size_t alignment)
{
    AllocationLog *log = context;
    CHECK(log->live && address && bytes && alignment);
    --log->live;
    free(address);
}

static void allocation_refusal(void)
{
    ArgandTextLayout *text = layout("AB",ARGAND_DIRECTION_LTR);
    AllocationLog log = {0};
    const ArgandAllocator allocator = {.context=&log,.allocate=allocate,.release=release};
    ArgandFrame *f;
    ArgandSurfaceView surface;
    CHECK(argand_frame_create(&allocator,(ArgandCellSize){4,1},&f) == ARGAND_RESULT_OK);
    CHECK(argand_surface_root(f,&surface) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(f,(ArgandCellPoint){0,0},BYTES("."),1,red,88) == ARGAND_RESULT_OK);
    const ArgandCellView before = cell(f,0,0);
    const size_t live = log.live;
    const ArgandByteView alphabet[] = {BYTES("x")};
    const ArgandTextEffect effect = {.duration_us=20,.visibility=ARGAND_TEXT_VISIBLE,
        .glyphs={.kind=ARGAND_TEXT_SCRAMBLE,.alphabet=alphabet,.count=1,.interval_us=2,.rotations=0}};
    size_t refusal = 1;
    for (;; ++refusal) {
        log.refuse = log.calls+refusal;
        const ArgandResult result = argand_text_effect_paint(&surface,(ArgandCellPoint){0,0},text,&ink,&effect);
        if (result == ARGAND_RESULT_OK) break;
        CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED && refusal < 32 && log.live == live);
        CHECK(cell(f,0,0).glyph.data == before.glyph.data && cell(f,0,0).owner == 88);
        glyph(f,0,0,".");
        glyph(f,1,0,"");
    }
    CHECK(refusal > 3);
    glyph(f,0,0,"x");
    glyph(f,1,0,"x");
    argand_frame_destroy(f);
    argand_text_layout_destroy(text);
    CHECK(log.live == 0);
    puts("allocation refusal preserves published cells, owners and glyph borrows");
}

static ArgandResult measure(const void *state,ArgandMeasureContext *ctx,ArgandConstraints bounds,ArgandCellSize *out)
{
    (void)state;
    (void)ctx;
    *out = (ArgandCellSize){bounds.columns.min,bounds.rows.min};
    return ARGAND_RESULT_OK;
}

static ArgandResult place(const void *state,ArgandLayoutContext *ctx,ArgandCellSize assigned)
{
    (void)state;
    (void)ctx;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

typedef struct Leaf { const ArgandTextLayout *text; ArgandTextPaintOptions options; } Leaf;

static ArgandResult update(void *state,ArgandUpdateInfo info,ArgandUpdateReply *reply)
{
    Leaf *leaf = state;
    leaf->options.elapsed_us = info.now;
    leaf->options.motion = info.motion;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    if (info.now < 10) reply->next = (ArgandDeadline){.scheduled=true,.at=10};
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *state,ArgandPaintContext *ctx,ArgandCellSize assigned)
{
    (void)assigned;
    const Leaf *leaf = state;
    const ArgandTextEffect effect = {.duration_us=10,.opacity_easing=ARGAND_STEP_END};
    return argand_paint_text_effect(ctx,(ArgandCellPoint){0,0},leaf->text,&leaf->options,&effect);
}

static void component_effect(void)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    ArgandTextLayout *text = layout("B",ARGAND_DIRECTION_LTR);
    Leaf leaf = {text,ink};
    const ArgandComponentOps ops = {.measure=measure,.layout=place,.update=update,.paint=paint,.event=NULL,.dispose=NULL};
    ArgandNodeId node;
    CHECK(argand_tree_mount(tree,(ArgandNodeId){0},&ops,&leaf,(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&node) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){2,1}) == ARGAND_RESULT_OK);
    glyph(argand_tree_frame(tree),0,0,"");
    CHECK(argand_tree_tick(tree,10,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){2,1}) == ARGAND_RESULT_OK);
    const ArgandFrame *f = argand_tree_frame(tree);
    glyph(f,0,0,"B");
    CHECK(cell(f,0,0).owner == argand_node_owner(node));
    argand_tree_destroy(tree);
    argand_text_layout_destroy(text);
    puts("mounted update supplies effect clock and paint derives its semantic owner");
}

int main(void)
{
    bidi_and_settle();
    substitutions();
    trails_and_atomic_errors();
    motion_sampling();
    reverse_travel_endpoint();
    allocation_refusal();
    component_effect();
    return 0;
}
