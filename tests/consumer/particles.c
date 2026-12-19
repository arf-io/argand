#include <argand/particle.h>

#include <float.h>
#include <fenv.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr,"particle consumer line %d: %s\n",__LINE__,#test); return 1; \
} } while (0)

static ArgandParticleEmitterOptions fixed(void)
{
    ArgandParticleEmitterOptions options = argand_particle_emitter_options_default();
    options.start_us = 1000000;
    options.period_us = 250000;
    options.emission_limit = 5;
    options.capacity = 2;
    options.lifetime_min_us = options.lifetime_max_us = 1000000;
    options.origin = (ArgandParticleRange){.min={1,3},.max={1,3}};
    options.velocity = (ArgandParticleRange){.min={5,-2},.max={5,-2}};
    options.acceleration = (ArgandPoint){2,2};
    return options;
}

static int schedule_and_motion(void)
{
    ArgandParticleEmitterOptions options = fixed();
    ArgandParticleEmitter *emitter;
    CHECK(argand_particle_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    ArgandParticleSample particles[2];
    size_t count;
    CHECK(argand_particle_emitter_sample(emitter,999999,particles,2,&count) == ARGAND_RESULT_OK && count == 0);
    CHECK(argand_particle_emitter_sample(emitter,1000000,particles,2,&count) == ARGAND_RESULT_OK && count == 1);
    CHECK(particles[0].id == 0 && particles[0].age_us == 0 && particles[0].position.x == 1);
    CHECK(argand_particle_emitter_sample(emitter,1500000,particles,2,&count) == ARGAND_RESULT_OK && count == 2);
    CHECK(particles[0].id == 1 && particles[1].id == 2);
    CHECK(particles[0].position.x == 2.3125 && particles[0].position.y == 2.5625);
    CHECK(particles[0].velocity.x == 5.5 && particles[0].velocity.y == -1.5);
    CHECK(particles[0].born_us == 1250000 && particles[0].age_us == 250000 &&
          particles[0].lifetime_us == 1000000 && particles[0].progress == .25);
    ArgandParticleSample canary = {.id=77};
    count = 99;
    CHECK(argand_particle_emitter_sample(emitter,1500000,&canary,1,&count) == ARGAND_RESULT_INSUFFICIENT_BUFFER);
    CHECK(canary.id == 77 && count == 2);
    CHECK(argand_particle_emitter_sample(emitter,1500000,NULL,0,&count) == ARGAND_RESULT_OK && count == 2);
    bool alive;
    CHECK(argand_particle_emitter_particle(emitter,0,1999999,&alive,&particles[0]) == ARGAND_RESULT_OK && alive);
    CHECK(argand_particle_emitter_particle(emitter,0,2000000,&alive,&canary) == ARGAND_RESULT_OK && !alive);
    CHECK(canary.id == 77);

    ArgandParticleSample trail[4];
    CHECK(argand_particle_emitter_trail(emitter,1,1625000,(ArgandParticleTrailOptions){.spacing_us=100000,.samples=4},
                                   trail,4,&count) == ARGAND_RESULT_OK && count == 3);
    CHECK(trail[0].age_us == 75000 && trail[1].age_us == 175000 && trail[2].age_us == 275000);
    CHECK(trail[0].id == 1 && trail[2].position.x > trail[0].position.x);

    ArgandDeadline deadline;
    CHECK(argand_particle_emitter_deadline(emitter,999999,ARGAND_MOTION_REDUCED,16000,&deadline) == ARGAND_RESULT_OK &&
          deadline.scheduled && deadline.at == 1000000);
    CHECK(argand_particle_emitter_deadline(emitter,2000000,ARGAND_MOTION_FULL,16000,&deadline) == ARGAND_RESULT_OK &&
          deadline.scheduled && deadline.at == 2016000);
    CHECK(argand_particle_emitter_deadline(emitter,2999999,ARGAND_MOTION_FULL,16000,&deadline) == ARGAND_RESULT_OK &&
          deadline.scheduled && deadline.at == 3000000);
    CHECK(argand_particle_emitter_deadline(emitter,3000000,ARGAND_MOTION_FULL,16000,&deadline) == ARGAND_RESULT_OK &&
          !deadline.scheduled);
    argand_particle_emitter_destroy(emitter);
    return 0;
}

static int seeded(void)
{
    ArgandParticleEmitterOptions options = fixed();
    options.seed = 92;
    options.stream = 4;
    options.origin.max = (ArgandPoint){11,8};
    options.velocity.max = (ArgandPoint){9,1};
    options.lifetime_min_us = 750000;
    ArgandParticleEmitter *a, *b;
    CHECK(argand_particle_emitter_create(NULL,&options,&a) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_create(NULL,&options,&b) == ARGAND_RESULT_OK);
    options.stream = 7;
    ArgandParticleEmitter *separate;
    CHECK(argand_particle_emitter_create(NULL,&options,&separate) == ARGAND_RESULT_OK);
    ArgandParticleSample before[2], after[2];
    size_t count;
    CHECK(argand_particle_emitter_sample(a,1625000,before,2,&count) == ARGAND_RESULT_OK && count == 2);
    for (ArgandTimeUs at = 1000000; at <= 1625000; at += 31337)
        CHECK(argand_particle_emitter_sample(b,at,after,2,&count) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_sample(b,2400000,after,2,&count) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_sample(b,1625000,after,2,&count) == ARGAND_RESULT_OK && count == 2);
    for (size_t i = 0; i < count; ++i) {
        CHECK(before[i].id == after[i].id && before[i].lifetime_us == after[i].lifetime_us);
        CHECK(before[i].position.x == after[i].position.x && before[i].position.y == after[i].position.y);
        CHECK(before[i].velocity.x == after[i].velocity.x && before[i].velocity.y == after[i].velocity.y);
    }
    CHECK(argand_particle_emitter_sample(separate,1625000,after,2,&count) == ARGAND_RESULT_OK && count == 2);
    CHECK(before[0].position.x != after[0].position.x || before[0].lifetime_us != after[0].lifetime_us);
    argand_particle_emitter_destroy(separate);
    argand_particle_emitter_destroy(b);
    argand_particle_emitter_destroy(a);
    return 0;
}

static int limits(void)
{
    ArgandParticleEmitterOptions options = argand_particle_emitter_options_default();
    options.period_us = 1;
    options.capacity = 2;
    options.lifetime_min_us = options.lifetime_max_us = 2;
    ArgandParticleEmitter *emitter;
    CHECK(argand_particle_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    ArgandParticleSample samples[2];
    size_t count;
    CHECK(argand_particle_emitter_sample(emitter,UINT64_MAX,samples,2,&count) == ARGAND_RESULT_OK && count == 2);
    CHECK(samples[0].id == UINT64_MAX-1 && samples[0].age_us == 1);
    CHECK(samples[1].id == UINT64_MAX && samples[1].born_us == UINT64_MAX && samples[1].age_us == 0);
    ArgandDeadline deadline;
    CHECK(argand_particle_emitter_deadline(emitter,UINT64_MAX,ARGAND_MOTION_FULL,0,&deadline) == ARGAND_RESULT_OK &&
          !deadline.scheduled);
    argand_particle_emitter_destroy(emitter);

    options.period_us = 0;
    options.births_per_tick = 4;
    options.emission_limit = 3;
    CHECK(argand_particle_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_sample(emitter,1,samples,2,&count) == ARGAND_RESULT_OK && count == 2);
    CHECK(samples[0].id == 1 && samples[1].id == 2 && !samples[1].born_us);
    CHECK(argand_particle_emitter_sample(emitter,2,samples,2,&count) == ARGAND_RESULT_OK && count == 0);
    argand_particle_emitter_destroy(emitter);

    options.origin = (ArgandParticleRange){.min={DBL_MAX,0},.max={DBL_MAX,0}};
    options.velocity = (ArgandParticleRange){.min={DBL_MAX,0},.max={DBL_MAX,0}};
    options.lifetime_min_us = options.lifetime_max_us = 3000000;
    CHECK(argand_particle_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    samples[0].id = 999;
    count = 99;
    CHECK(argand_particle_emitter_sample(emitter,1000000,samples,2,&count) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(samples[0].id == 999 && count == 99);
    argand_particle_emitter_destroy(emitter);

    /* The caps on capacity, births and trail samples are settings: past the stock value only when raised. */
    ArgandParticleEmitterOptions big = fixed();
    big.capacity = ARGAND_PARTICLE_MAX_CAPACITY + 1;
    CHECK(argand_particle_emitter_create(NULL,&big,&emitter) == ARGAND_RESULT_OUT_OF_RANGE);
    big.max_capacity = ARGAND_PARTICLE_MAX_CAPACITY + 1;
    CHECK(argand_particle_emitter_create(NULL,&big,&emitter) == ARGAND_RESULT_OK);
    argand_particle_emitter_destroy(emitter);
    big.births_per_tick = ARGAND_PARTICLE_MAX_BATCH + 1;
    CHECK(argand_particle_emitter_create(NULL,&big,&emitter) == ARGAND_RESULT_OUT_OF_RANGE);
    big.max_births_per_tick = ARGAND_PARTICLE_MAX_BATCH + 1;
    CHECK(argand_particle_emitter_create(NULL,&big,&emitter) == ARGAND_RESULT_OK);
    argand_particle_emitter_destroy(emitter);
    big.max_capacity = 3;
    CHECK(argand_particle_emitter_create(NULL,&big,&emitter) == ARGAND_RESULT_OUT_OF_RANGE);

    const ArgandParticleEmitterOptions trailed = fixed();
    CHECK(argand_particle_emitter_create(NULL,&trailed,&emitter) == ARGAND_RESULT_OK);
    enum { LONG = ARGAND_PARTICLE_MAX_TRAIL_SAMPLES + 4 };
    ArgandParticleSample trail[LONG];
    ArgandParticleTrailOptions long_trail = {.spacing_us = 10000, .samples = LONG};
    CHECK(argand_particle_emitter_trail(emitter,0,1400000,long_trail,trail,LONG,&count) == ARGAND_RESULT_OUT_OF_RANGE);
    long_trail.max_samples = LONG;
    CHECK(argand_particle_emitter_trail(emitter,0,1400000,long_trail,trail,LONG,&count) == ARGAND_RESULT_OK && count == LONG);
    for (size_t i = 0; i < LONG; ++i) CHECK(trail[i].id == 0 && trail[i].age_us == 400000 - (LONG - i) * 10000);
    argand_particle_emitter_destroy(emitter);

    /* One cell of 129 bytes: an e under 64 combining acute accents. */
    char tall[130] = "e";
    for (int i = 0; i < 64; ++i) { tall[1 + 2*i] = (char)0xcc; tall[2 + 2*i] = (char)0x81; }
    ArgandParticleViewOptions view = argand_particle_view_options_default();
    view.paint.glyph = (ArgandByteView){tall,129};
    ArgandTree *tree;
    ArgandNodeId node;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const ArgandMountOptions shown = {.enabled=true};
    CHECK(argand_particle_view_mount(tree,(ArgandNodeId){0},shown,&view,&node) == ARGAND_RESULT_OUT_OF_RANGE);
    view.paint.max_glyph_bytes = 129;
    CHECK(argand_particle_view_mount(tree,(ArgandNodeId){0},shown,&view,&node) == ARGAND_RESULT_OK);
    view.paint.glyph = (ArgandByteView){"*",1};
    CHECK(argand_particle_view_set(tree,node,&view) == ARGAND_RESULT_OK);
    argand_tree_destroy(tree);
    return 0;
}

static int mounted(void)
{
    ArgandParticleViewOptions view = argand_particle_view_options_default();
    view.emitter.origin = (ArgandParticleRange){.min={1,1},.max={1,1}};
    view.emitter.velocity = (ArgandParticleRange){.min={4,0},.max={4,0}};
    view.emitter.period_us = 0;
    view.emitter.lifetime_min_us = view.emitter.lifetime_max_us = 1000000;
    view.paint.trail = (ArgandParticleTrailOptions){.spacing_us=250000,.samples=3};
    ArgandTree *tree;
    ArgandNodeId layer;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_particle_view_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&view,&layer) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,500000,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){10,3}) == ARGAND_RESULT_OK);
    ArgandCellView cell;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){3,1},&cell) == ARGAND_RESULT_OK &&
          cell.owner == argand_node_owner(layer));
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){2,1},&cell) == ARGAND_RESULT_OK &&
          cell.owner == argand_node_owner(layer));
    CHECK(argand_tree_tick(tree,600000,ARGAND_MOTION_REDUCED) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){10,3}) == ARGAND_RESULT_OK);
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){1,1},&cell) == ARGAND_RESULT_OK &&
          cell.owner == argand_node_owner(layer));
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){2,1},&cell) == ARGAND_RESULT_OK && !cell.owner);
    CHECK(argand_tree_tick(tree,1000000,ARGAND_MOTION_REDUCED) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){10,3}) == ARGAND_RESULT_OK);
    CHECK(!argand_tree_next_update(tree).scheduled);
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){1,1},&cell) == ARGAND_RESULT_OK && !cell.owner);
    CHECK(argand_tree_remove(tree,layer) == ARGAND_RESULT_OK);
    CHECK(argand_particle_view_set(tree,layer,&view) == ARGAND_RESULT_STALE_REFERENCE);
    argand_tree_destroy(tree);
    return 0;
}

static int dropped_births_stay_dropped(void)
{
    ArgandParticleEmitterOptions options = argand_particle_emitter_options_default();
    options.period_us = 1;
    options.capacity = 1;
    options.emission_limit = 2;
    options.lifetime_min_us = 1;
    options.lifetime_max_us = 10;
    for (uint64_t seed = 0; seed < 128; ++seed) {
        options.seed = seed;
        ArgandParticleEmitter *emitter;
        CHECK(argand_particle_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
        ArgandParticleSample first, second;
        bool alive;
        CHECK(argand_particle_emitter_particle(emitter,0,0,&alive,&first) == ARGAND_RESULT_OK && alive);
        CHECK(argand_particle_emitter_particle(emitter,1,1,&alive,&second) == ARGAND_RESULT_OK && alive);
        if (first.lifetime_us > 1+second.lifetime_us) {
            size_t count;
            const ArgandTimeUs newer_expired = 1+second.lifetime_us;
            CHECK(argand_particle_emitter_sample(emitter,newer_expired,NULL,0,&count) == ARGAND_RESULT_OK && count == 0);
            CHECK(argand_particle_emitter_particle(emitter,0,newer_expired,&alive,&first) == ARGAND_RESULT_OK && alive);
            argand_particle_emitter_destroy(emitter);
            return 0;
        }
        argand_particle_emitter_destroy(emitter);
    }
    CHECK(false);
}

typedef struct Heap { size_t calls, live, reject; } Heap;

static void *allocate(void *value, size_t bytes, size_t alignment)
{
    (void)alignment;
    Heap *heap = value;
    if (++heap->calls == heap->reject) return NULL;
    void *pointer = malloc(bytes);
    if (pointer) ++heap->live;
    return pointer;
}

static void release(void *value, void *pointer, size_t bytes, size_t alignment)
{
    (void)bytes;
    (void)alignment;
    Heap *heap = value;
    --heap->live;
    free(pointer);
}

static int allocation_lifecycle(void)
{
    Heap heap = {0};
    const ArgandAllocator allocator = {.context=&heap,.allocate=allocate,.release=release};
    ArgandParticleViewOptions options = argand_particle_view_options_default();
    ArgandTree *tree;
    CHECK(argand_tree_create(&allocator,&tree) == ARGAND_RESULT_OK);
    const size_t original = heap.live;
    const ArgandMountOptions display = {.enabled=true,.focusable=false,.hit_testable=false};
    ArgandNodeId mount = {0};
    for (size_t site = 1; site <= 2; ++site) {
        heap.reject = heap.calls+site;
        CHECK(argand_particle_view_mount(tree,(ArgandNodeId){0},display,&options,&mount) == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(heap.live == original && !mount.tree);
    }
    heap.reject = 0;
    CHECK(argand_particle_view_mount(tree,(ArgandNodeId){0},display,&options,&mount) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,100000,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK && argand_tree_next_update(tree).scheduled);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){12,8}) == ARGAND_RESULT_OK);
    const ArgandFrame *prior = argand_tree_frame(tree);
    const size_t live = heap.live;
    ArgandParticleViewOptions invalid = options;
    invalid.paint.glyph = (ArgandByteView){"界",3};
    CHECK(argand_particle_view_set(tree,mount,&invalid) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(heap.live == live && argand_tree_frame(tree) == prior);
    CHECK(argand_tree_remove(tree,mount) == ARGAND_RESULT_OK && !argand_tree_next_update(tree).scheduled);
    argand_tree_destroy(tree);
    CHECK(!heap.live);
    return 0;
}

static int motion_boundaries(void)
{
    ArgandParticleEmitterOptions options = argand_particle_emitter_options_default();
    options.period_us = 0;
    options.lifetime_min_us = options.lifetime_max_us = 2000000;
    const double unit = 0x1p1020;
    const double velocity = (DBL_MAX - 15 * unit) - 1.5 * unit;
    options.velocity.min = options.velocity.max = (ArgandPoint){velocity,-velocity};
    options.acceleration = (ArgandPoint){15*unit,-15*unit};
    ArgandParticleEmitter *emitter;
    CHECK(argand_particle_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    bool alive = false;
    ArgandParticleSample sample;
    CHECK(argand_particle_emitter_particle(emitter,0,1100000,&alive,&sample) == ARGAND_RESULT_OK && alive);
    CHECK(sample.velocity.x == DBL_MAX && sample.velocity.y == -DBL_MAX);
    CHECK(argand_particle_emitter_particle(emitter,0,1100001,&alive,&sample) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(alive && sample.age_us == 1100000);
    argand_particle_emitter_destroy(emitter);

    ArgandParticleViewOptions view = argand_particle_view_options_default();
    view.emitter.period_us = 0;
    view.emitter.origin.min.x = view.emitter.origin.max.x = 1;
    view.emitter.velocity.min.x = view.emitter.velocity.max.x = -10;
    ArgandTree *tree;
    ArgandNodeId mount;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_particle_view_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true},&view,&mount) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,100000,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){2,1}) == ARGAND_RESULT_OK);
    ArgandCellView cell;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){0,0},&cell) == ARGAND_RESULT_OK);
    CHECK(cell.owner == argand_node_owner(mount) && cell.glyph.count);
    argand_tree_destroy(tree);
    return 0;
}

static int exact_motion_boundary(void)
{
    ArgandParticleViewOptions options = argand_particle_view_options_default();
    options.emitter.period_us = 0;
    options.emitter.lifetime_min_us = options.emitter.lifetime_max_us = 2000000;
    options.emitter.origin = (ArgandParticleRange){.min={1,0},.max={1,0}};
    options.emitter.velocity = (ArgandParticleRange){.min={-10,0},.max={-10,0}};
    ArgandParticleEmitter *emitter;
    CHECK(argand_particle_emitter_create(NULL,&options.emitter,&emitter) == ARGAND_RESULT_OK);
    ArgandParticleSample sample;
    bool alive;
    CHECK(argand_particle_emitter_particle(emitter,0,100000,&alive,&sample) == ARGAND_RESULT_OK && alive);
    CHECK(sample.position.x == 0);
    argand_particle_emitter_destroy(emitter);
    ArgandTree *tree;
    ArgandNodeId node;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_particle_view_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&options,&node) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,100000,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){2,1}) == ARGAND_RESULT_OK);
    ArgandCellView cell;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){0,0},&cell) == ARGAND_RESULT_OK &&
          cell.owner == argand_node_owner(node));

    options.emitter.velocity = (ArgandParticleRange){.min={-0x1p-54,0},.max={-0x1p-54,0}};
    CHECK(argand_particle_view_set(tree,node,&options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,1000000,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){2,1}) == ARGAND_RESULT_OK);
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){0,0},&cell) == ARGAND_RESULT_OK &&
          cell.owner == argand_node_owner(node));
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){1,0},&cell) == ARGAND_RESULT_OK && !cell.owner);
    argand_tree_destroy(tree);

    const double unit = 0x1p1020, initial = (DBL_MAX-15*unit)-1.5*unit;
    options.emitter.origin = (ArgandParticleRange){0};
    options.emitter.velocity = (ArgandParticleRange){.min={initial,-initial},.max={initial,-initial}};
    options.emitter.acceleration = (ArgandPoint){15*unit,-15*unit};
    CHECK(argand_particle_emitter_create(NULL,&options.emitter,&emitter) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_particle(emitter,0,1100000,&alive,&sample) == ARGAND_RESULT_OK && alive);
    CHECK(sample.velocity.x == DBL_MAX && sample.velocity.y == -DBL_MAX);
    argand_particle_emitter_destroy(emitter);
    return 0;
}

static int subnormal_paint_environment(void)
{
#if defined(FE_DFL_DISABLE_DENORMS_ENV)
    fenv_t saved;
    CHECK(fegetenv(&saved) == 0);
    CHECK(fesetenv(FE_DFL_DISABLE_DENORMS_ENV) == 0);
    const double tiny = 0x0.0000000000001p-1022;
    ArgandParticleViewOptions options = argand_particle_view_options_default();
    options.emitter.period_us = 0;
    options.emitter.origin.min.x = options.emitter.origin.max.x = -tiny;
    ArgandParticleEmitter *emitter = NULL;
    ArgandParticleEmitterOptions reversed = options.emitter;
    reversed.origin.min.x = 0;
    CHECK(argand_particle_emitter_create(NULL,&reversed,&emitter) == ARGAND_RESULT_INVALID_ARGUMENT &&
          !emitter);
    ArgandTree *tree;
    ArgandNodeId layer = {0};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    ArgandParticleViewOptions invalid = options;
    invalid.paint.trail_opacity = -tiny;
    const ArgandMountOptions draw = {.enabled=true};
    CHECK(argand_particle_view_mount(tree,(ArgandNodeId){0},draw,&invalid,&layer) == ARGAND_RESULT_INVALID_ARGUMENT &&
          !layer.tree);
    CHECK(argand_particle_view_mount(tree,(ArgandNodeId){0},draw,&options,&layer) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){2,1}) == ARGAND_RESULT_OK);
    ArgandCellView cell;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){0,0},&cell) == ARGAND_RESULT_OK && !cell.owner);
    options.emitter.origin = (ArgandParticleRange){0};
    options.emitter.velocity.min.x = options.emitter.velocity.max.x = -tiny;
    CHECK(argand_particle_view_set(tree,layer,&options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,1,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){2,1}) == ARGAND_RESULT_OK);
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){0,0},&cell) == ARGAND_RESULT_OK && !cell.owner);
    argand_tree_destroy(tree);
    CHECK(fesetenv(&saved) == 0);
#endif
    return 0;
}

int main(void)
{
    CHECK(schedule_and_motion() == 0);
    CHECK(seeded() == 0);
    CHECK(limits() == 0);
    CHECK(mounted() == 0);
    CHECK(dropped_births_stay_dropped() == 0);
    CHECK(allocation_lifecycle() == 0);
    CHECK(exact_motion_boundary() == 0);
    CHECK(subnormal_paint_environment() == 0);
    CHECK(motion_boundaries() == 0);
    return 0;
}
