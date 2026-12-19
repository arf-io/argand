#include <argand/particle_effect.h>

#include <float.h>
#include <math.h>
#include <stdio.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr,"particle effect consumer line %d: %s\n",__LINE__,#test); return 1; \
} } while (0)

static bool same_cell(ArgandCellPoint a, ArgandCellPoint b)
{
    return a.x == b.x && a.y == b.y;
}

static ArgandParticleEffectOptions single_effect(void)
{
    ArgandParticleEffectOptions options = {.view=argand_particle_view_options_default()};
    options.view.emitter.period_us = 0;
    options.view.emitter.lifetime_min_us = options.view.emitter.lifetime_max_us = 3000000;
    options.view.emitter.end_color = options.view.emitter.birth_color;
    options.view.emitter.origin = (ArgandParticleRange){.min={3,2},.max={3,2}};
    return options;
}

static int radial_and_sway(void)
{
    ArgandParticleEffectOptions options = single_effect();
    options.motion = (ArgandParticleEffectMotion){.radial=true,.direction_turns=.25,.speed_min=4,.speed_max=4};
    options.view.emitter.acceleration = (ArgandPoint){0,-2};
    ArgandParticleEmitter *emitter;
    CHECK(argand_particle_effect_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    options.motion.direction_turns = .75;
    ArgandParticleSample sample;
    size_t count;
    CHECK(argand_particle_emitter_sample(emitter,1000000,&sample,1,&count) == ARGAND_RESULT_OK && count == 1);
    CHECK(sample.position.x == 3 && sample.position.y == 5 && sample.velocity.x == 0 && sample.velocity.y == 2);
    ArgandParticleSample trail[2];
    CHECK(argand_particle_emitter_trail(emitter,0,1000000,(ArgandParticleTrailOptions){.spacing_us=500000,.samples=2},trail,2,&count) == ARGAND_RESULT_OK);
    CHECK(count == 2 && trail[0].position.y == 2 && trail[1].position.y == 3.75);
    argand_particle_emitter_destroy(emitter);

    options.motion.direction_turns = .25;
    options.motion.sweep_turns = 0x1p-55;
    options.motion.speed_min = options.motion.speed_max = 0x1p60;
    CHECK(argand_particle_effect_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_sample(emitter,0,&sample,1,&count) == ARGAND_RESULT_OK && count == 1);
    CHECK(sample.velocity.x < 0 && sample.velocity.y == 0x1p60);
    argand_particle_emitter_destroy(emitter);

    options.view.emitter.seed = 1;
    options.motion.direction_turns = 0;
    options.motion.sweep_turns = 0x1p-1074;
    options.motion.speed_min = options.motion.speed_max = DBL_MAX;
    CHECK(argand_particle_effect_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_sample(emitter,0,&sample,1,&count) == ARGAND_RESULT_OK && count == 1);
    CHECK(sample.velocity.x == DBL_MAX && sample.velocity.y == 0x1p-1073*DBL_MAX);
    argand_particle_emitter_destroy(emitter);

    options = single_effect();
    options.motion.sway_amplitude = (ArgandPoint){2,-4};
    options.motion.sway_period_us = 1000000;
    CHECK(argand_particle_effect_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    ArgandParticleSample birth, quarter, half, cycle;
    bool alive;
    CHECK(argand_particle_emitter_particle(emitter,0,1000000,&alive,&cycle) == ARGAND_RESULT_OK && alive);
    CHECK(argand_particle_emitter_particle(emitter,0,500000,&alive,&half) == ARGAND_RESULT_OK && alive);
    CHECK(argand_particle_emitter_particle(emitter,0,0,&alive,&birth) == ARGAND_RESULT_OK && alive);
    CHECK(argand_particle_emitter_particle(emitter,0,250000,&alive,&quarter) == ARGAND_RESULT_OK && alive);
    CHECK(cycle.position.x == 3 && cycle.position.y == 2 && cycle.velocity.x == birth.velocity.x);
    CHECK(fabs(quarter.position.y-2 + 2*(quarter.position.x-3)) < 1e-13);
    CHECK(fabs((quarter.position.x-3) - (half.position.x-3)/2 - birth.velocity.x/0x1.921fb54442d18p+2) < 1e-13);
    argand_particle_emitter_destroy(emitter);

    const ArgandTimeUs period = UINT64_C(1)<<63;
    options.view.emitter.lifetime_min_us = options.view.emitter.lifetime_max_us = UINT64_MAX;
    options.motion.sway_amplitude = (ArgandPoint){(double)period,0};
    options.motion.sway_period_us = period;
    CHECK(argand_particle_effect_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_particle(emitter,0,period-1,&alive,&half) == ARGAND_RESULT_OK && alive);
    CHECK(argand_particle_emitter_particle(emitter,0,0,&alive,&birth) == ARGAND_RESULT_OK && alive);
    CHECK(argand_particle_emitter_particle(emitter,0,1,&alive,&quarter) == ARGAND_RESULT_OK && alive);
    CHECK(argand_particle_emitter_particle(emitter,0,period+1,&alive,&cycle) == ARGAND_RESULT_OK && alive);
    CHECK(fabs(quarter.position.x-3 - birth.velocity.x/1e6) < 1e-13);
    CHECK(fabs(half.position.x-3 + birth.velocity.x/1e6) < 1e-13);
    CHECK(cycle.position.x == quarter.position.x && cycle.velocity.x == quarter.velocity.x);
    argand_particle_emitter_destroy(emitter);

    options.view.emitter.seed = UINT64_C(12743223581622469569);
    options.motion.sway_amplitude = (ArgandPoint){0x1.767e07a77ff4ap+1010,-0x1.767e07a77ff4ap+1010};
    options.motion.sway_period_us = 561;
    CHECK(argand_particle_effect_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_particle(emitter,0,0,&alive,&birth) == ARGAND_RESULT_OK && alive);
    CHECK(birth.velocity.x == DBL_MAX && birth.velocity.y == -DBL_MAX);
    argand_particle_emitter_destroy(emitter);

    options.motion.sway_period_us = 5;
    options.motion.sway_amplitude = (ArgandPoint){0x1.ab3a71b007403p+1003,0};
    CHECK(argand_particle_effect_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_particle(emitter,0,0,&alive,&birth) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(alive && birth.velocity.x == DBL_MAX);
    argand_particle_emitter_destroy(emitter);

    options.motion.sway_amplitude.x = DBL_MAX;
    options.motion.sway_period_us = 1;
    CHECK(argand_particle_effect_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    sample.id = 123;
    count = 321;
    CHECK(argand_particle_emitter_sample(emitter,0,&sample,1,&count) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(sample.id == 123 && count == 321);
    argand_particle_emitter_destroy(emitter);
    return 0;
}

static int glitter_and_recipes(void)
{
    ArgandParticleEffectOptions options = single_effect();
    options.motion.glitter_period_us = 10;
    options.motion.glitter_min_alpha = 80;
    ArgandParticleEmitter *emitter;
    CHECK(argand_particle_effect_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    unsigned variation = 0, previous = 0;
    for (ArgandTimeUs epoch = 0; epoch < 100; ++epoch) {
        ArgandParticleSample first, last;
        bool alive;
        CHECK(argand_particle_emitter_particle(emitter,0,epoch*10+9,&alive,&last) == ARGAND_RESULT_OK && alive);
        CHECK(argand_particle_emitter_particle(emitter,0,epoch*10,&alive,&first) == ARGAND_RESULT_OK && alive);
        CHECK(first.color.alpha >= 80 && first.color.alpha == last.color.alpha);
        if (epoch && previous != first.color.alpha) ++variation;
        previous = first.color.alpha;
    }
    CHECK(variation > 70);
    ArgandDeadline deadline;
    CHECK(argand_particle_emitter_deadline(emitter,19,ARGAND_MOTION_FULL,100,&deadline) == ARGAND_RESULT_OK && deadline.at == 20);
    CHECK(argand_particle_emitter_deadline(emitter,19,ARGAND_MOTION_REDUCED,100,&deadline) == ARGAND_RESULT_OK && deadline.at == 3000000);
    argand_particle_emitter_destroy(emitter);

    for (ArgandParticleRecipe recipe = ARGAND_PARTICLE_RECIPE_BURST; recipe <= ARGAND_PARTICLE_RECIPE_FIREWORK; ++recipe) {
        CHECK(argand_particle_effect_recipe(recipe,&options) == ARGAND_RESULT_OK);
        options.view.emitter.seed = 671;
        options.view.emitter.start_us = 1000;
        CHECK(argand_particle_effect_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
        ArgandParticleSample samples[64];
        size_t count;
        CHECK(argand_particle_emitter_sample(emitter,999,samples,64,&count) == ARGAND_RESULT_OK && !count);
        CHECK(argand_particle_emitter_sample(emitter,1000,samples,64,&count) == ARGAND_RESULT_OK);
        CHECK(count == options.view.emitter.births_per_tick);
        if (options.motion.radial && count > 2) {
            CHECK(samples[0].velocity.x != samples[1].velocity.x);
            for (size_t i = 0; i < count; ++i) {
                const double speed = hypot(samples[i].velocity.x,samples[i].velocity.y);
                CHECK(speed >= options.motion.speed_min-1e-12 && speed <= options.motion.speed_max+1e-12);
            }
        }
        argand_particle_emitter_destroy(emitter);
        ArgandTree *tree;
        ArgandNodeId id;
        CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
        CHECK(argand_particle_effect_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&options,&id) == ARGAND_RESULT_OK);
        CHECK(argand_tree_tick(tree,1000,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
        CHECK(argand_tree_publish(tree,(ArgandCellSize){32,9}) == ARGAND_RESULT_OK);
        argand_tree_destroy(tree);
    }
    options.view.emitter.seed = 673;
    CHECK(argand_particle_effect_recipe((ArgandParticleRecipe)-1,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(options.view.emitter.seed == 673);
    return 0;
}

static int effect_mount(void)
{
    ArgandParticleEffectOptions options = single_effect();
    options.view.frame_interval_us = 1000;
    options.motion = (ArgandParticleEffectMotion){.radial=true,.speed_min=4,.speed_max=4};
    char glyph = 'o';
    options.view.paint.glyph = (ArgandByteView){&glyph,1};
    ArgandTree *tree;
    ArgandNodeId id;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_particle_effect_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&options,&id) == ARGAND_RESULT_OK);
    glyph = 'x';
    ArgandCellView cell;
    CHECK(argand_tree_tick(tree,500000,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){10,4}) == ARGAND_RESULT_OK);
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){5,2},&cell) == ARGAND_RESULT_OK && cell.owner == argand_node_owner(id));
    CHECK(cell.glyph.count == 1 && *cell.glyph.data == 'o');
    options.motion.speed_min = -1;
    CHECK(argand_particle_effect_set(tree,id,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_tick(tree,750000,ARGAND_MOTION_REDUCED) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){10,4}) == ARGAND_RESULT_OK);
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){3,2},&cell) == ARGAND_RESULT_OK && cell.owner == argand_node_owner(id));
    CHECK(cell.glyph.count == 1 && *cell.glyph.data == 'o');
    CHECK(argand_particle_view_set(tree,id,&options.view) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,800000,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){10,4}) == ARGAND_RESULT_OK);
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){3,2},&cell) == ARGAND_RESULT_OK && cell.owner == argand_node_owner(id));
    CHECK(cell.glyph.count == 1 && *cell.glyph.data == 'x');
    CHECK(argand_tree_remove(tree,id) == ARGAND_RESULT_OK && !argand_tree_next_update(tree).scheduled);
    argand_tree_destroy(tree);
    return 0;
}

static int branch_timing(void)
{
    ArgandVisualBranchOptions options = argand_visual_branch_options_default();
    options.start_us = 100;
    options.lifetime_us = 120;
    options.reveal_us = 5;
    options.flicker_us = 0;
    ArgandVisualBranchSegment segments[ARGAND_VISUAL_BRANCH_MAX_SEGMENTS];
    ArgandVisualBranchSegment head = {.id=999};
    size_t count = 123;
    CHECK(argand_visual_branch_sample(&options,99,ARGAND_MOTION_FULL,&head,1,&count) == ARGAND_RESULT_OK && !count && head.id == 999);
    CHECK(argand_visual_branch_sample(&options,105,ARGAND_MOTION_FULL,&head,1,&count) == ARGAND_RESULT_INSUFFICIENT_BUFFER);
    CHECK(count == 2 && head.id == 999);
    CHECK(argand_visual_branch_sample(&options,160,ARGAND_MOTION_FULL,segments,ARGAND_VISUAL_BRANCH_MAX_SEGMENTS,&count) == ARGAND_RESULT_OK);
    CHECK(count == 13 && segments[0].color.alpha == 128 && segments[0].parent_id == UINT32_MAX);
    for (size_t i = 1; i < count; ++i) {
        CHECK(segments[i].id == i && segments[i].parent_id < i);
        CHECK(same_cell(segments[i].start,segments[segments[i].parent_id].end));
    }
    CHECK(argand_visual_branch_sample(&options,100,ARGAND_MOTION_REDUCED,segments,ARGAND_VISUAL_BRANCH_MAX_SEGMENTS,&count) == ARGAND_RESULT_OK);
    CHECK(count == 19 && segments[0].color.alpha == 255 && same_cell(segments[6].end,options.end));
    ArgandDeadline deadline;
    CHECK(argand_visual_branch_deadline(&options,99,ARGAND_MOTION_FULL,60,&deadline) == ARGAND_RESULT_OK && deadline.at == 100);
    CHECK(argand_visual_branch_deadline(&options,103,ARGAND_MOTION_FULL,60,&deadline) == ARGAND_RESULT_OK && deadline.at == 105);
    CHECK(argand_visual_branch_deadline(&options,103,ARGAND_MOTION_REDUCED,60,&deadline) == ARGAND_RESULT_OK && deadline.at == 220);
    CHECK(argand_visual_branch_sample(&options,220,ARGAND_MOTION_FULL,NULL,0,&count) == ARGAND_RESULT_OK && !count);
    CHECK(argand_visual_branch_deadline(&options,220,ARGAND_MOTION_FULL,60,&deadline) == ARGAND_RESULT_OK && !deadline.scheduled);

    options.start_us = UINT64_MAX-1;
    options.reveal_us = UINT64_MAX;
    CHECK(argand_visual_branch_sample(&options,UINT64_MAX,ARGAND_MOTION_FULL,NULL,0,&count) == ARGAND_RESULT_OK && count == 1);
    CHECK(argand_visual_branch_deadline(&options,UINT64_MAX,ARGAND_MOTION_FULL,0,&deadline) == ARGAND_RESULT_OK && !deadline.scheduled);
    options.trunk_segments = 256;
    options.branch_count = 0;
    CHECK(argand_visual_branch_sample(&options,UINT64_MAX,ARGAND_MOTION_REDUCED,NULL,0,&count) == ARGAND_RESULT_OK && count == 256);
    options.branch_count = 1;
    CHECK(argand_visual_branch_sample(&options,UINT64_MAX,ARGAND_MOTION_REDUCED,&head,1,&count) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(head.id == 999 && count == 256);

    options.trunk_segments = 2;
    options.branch_count = 1;
    options.start = (ArgandCellPoint){1,1};
    options.end = (ArgandCellPoint){21,1};
    options.jitter_cells = 0;
    options.branch_reach_cells = UINT32_MAX;
    CHECK(argand_visual_branch_sample(&options,UINT64_MAX,ARGAND_MOTION_REDUCED,&head,1,&count) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(head.id == 999 && count == 256);

    /* The limit is a setting, and asks for no storage: a branch of 600 segments samples whole. */
    static ArgandVisualBranchSegment many[600];
    ArgandVisualBranchOptions tall = argand_visual_branch_options_default();
    tall.trunk_segments = 400;
    tall.branch_count = 4;
    tall.branch_segments = 50;
    tall.end = (ArgandCellPoint){400,40};
    CHECK(argand_visual_branch_sample(&tall,tall.start_us,ARGAND_MOTION_REDUCED,NULL,0,&count) == ARGAND_RESULT_OUT_OF_RANGE);
    tall.max_segments = 600;
    CHECK(argand_visual_branch_sample(&tall,tall.start_us,ARGAND_MOTION_REDUCED,many,600,&count) == ARGAND_RESULT_OK && count == 600);
    for (size_t i = 1; i < count; ++i) CHECK(many[i].id == i && many[i].parent_id < i && same_cell(many[i].start,many[many[i].parent_id].end));
    tall.max_segments = 599;
    CHECK(argand_visual_branch_sample(&tall,tall.start_us,ARGAND_MOTION_REDUCED,NULL,0,&count) == ARGAND_RESULT_OUT_OF_RANGE);
    return 0;
}

typedef struct BranchFixture {
    ArgandVisualBranchOptions options;
    ArgandByteView glyph;
} BranchFixture;

static ArgandResult branch_paint(const void *state, ArgandPaintContext *context, ArgandCellSize assigned)
{
    (void)assigned;
    const BranchFixture *fixture = state;
    return argand_visual_branch_draw(&fixture->options,context,0,ARGAND_MOTION_REDUCED,fixture->glyph,
                                     (ArgandWidthPolicy){.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO});
}

static ArgandResult branch_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *out)
{
    (void)state;
    (void)context;
    (void)constraints;
    *out = (ArgandCellSize){6,3};
    return ARGAND_RESULT_OK;
}

static ArgandResult branch_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state;
    (void)context;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

static int branch_draw(void)
{
    BranchFixture fixture = {argand_visual_branch_options_default(),{"*",1}};
    fixture.options.start = (ArgandCellPoint){INT32_MIN,1};
    fixture.options.end = (ArgandCellPoint){INT32_MAX,1};
    fixture.options.trunk_segments = 2;
    fixture.options.branch_count = fixture.options.jitter_cells = 0;
    fixture.options.color.alpha = 127;
    const ArgandComponentOps ops = {.measure=branch_measure,.layout=branch_layout,.paint=branch_paint};
    ArgandTree *tree;
    ArgandNodeId id;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree,(ArgandNodeId){0},&ops,&fixture,(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&id) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){6,3}) == ARGAND_RESULT_OK);
    for (int x = 0; x < 6; ++x) {
        ArgandCellView cell;
        CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,1},&cell) == ARGAND_RESULT_OK);
        CHECK(cell.owner == argand_node_owner(id) && cell.style.foreground.alpha == 127);
        CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,0},&cell) == ARGAND_RESULT_OK && !cell.owner);
    }
    char glyph[129] = {'a'};
    for (size_t i = 1; i < sizeof glyph; i += 2) {
        glyph[i] = (char)0xcc;
        glyph[i+1] = (char)0x81;
    }
    fixture.glyph = (ArgandByteView){glyph,sizeof glyph};
    CHECK(argand_tree_invalidate(tree,id,ARGAND_INVALIDATE_PAINT) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){6,3}) == ARGAND_RESULT_OK);
    ArgandCellView cell;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){0,1},&cell) == ARGAND_RESULT_OK);
    CHECK(cell.owner == argand_node_owner(id) && cell.glyph.count == sizeof glyph);
    argand_tree_destroy(tree);
    return 0;
}

int main(void)
{
    return radial_and_sway() || glitter_and_recipes() || effect_mount() || branch_timing() || branch_draw();
}
