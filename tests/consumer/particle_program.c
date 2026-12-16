#include <argand/deposit.h>
#include <argand/particle_effect.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"particle program consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static ArgandRgba rgb(uint32_t v) { return (ArgandRgba){(uint8_t)(v >> 16),(uint8_t)(v >> 8),(uint8_t)v,255}; }
static uint32_t packed(ArgandRgba c) { return ((uint32_t)c.red << 16)|((uint32_t)c.green << 8)|c.blue; }

typedef struct Calls { int shared, painted[4]; uint64_t last_salt; } Calls;

/* A visible random source: the draw is (id + salt) / 64. */
static double counter(void *context, uint64_t seed, uint64_t id, uint64_t salt)
{
    Calls *calls = context;
    calls->last_salt = salt;
    (void)seed;
    return (double)((id+salt)%64)/64;
}

static double broken(void *context, uint64_t seed, uint64_t id, uint64_t salt)
{
    (void)context; (void)seed; (void)id; (void)salt;
    return 1.5;
}

/* Odd particles are dead; even ones sit on a row at x = id. */
static ArgandResult evaluate(void *context, const ArgandParticleContext *at, ArgandParticleSample *sample, bool *alive)
{
    (void)context;
    double draw;
    const ArgandResult status = argand_particle_random(at,sample->id,5,&draw);
    if (status != ARGAND_RESULT_OK) return status;
    *alive = sample->id%2 == 0;
    sample->position = (ArgandPoint){(double)sample->id,draw*64-(double)sample->id-5};
    sample->opacity = 1;
    sample->tone = (double)sample->id;
    sample->scalar = 'o';
    return ARGAND_RESULT_OK;
}

static ArgandResult emit_shared(void *context, const ArgandParticleContext *at, ArgandParticleSink *sink)
{
    Calls *calls = context;
    ++calls->shared;
    (void)at;
    const ArgandParticlePrimitive line = {.kind=ARGAND_PARTICLE_PRIMITIVE_SEGMENT,.pass=0,.from={0,1,0},.to={7.5,1,0},.opacity=1,.tone=1,.scalar=0};
    return argand_particle_sink_add(sink,&line);
}

static ArgandResult paint(void *context, const ArgandParticleContext *at, uint32_t pass, ArgandCellLayer *layer,
                          const ArgandParticleLayerPaint *options)
{
    Calls *calls = context;
    (void)at;
    ++calls->painted[pass];
    ArgandRgba ink;
    const ArgandResult status = argand_particle_layer_ink(options,NULL,2,&ink);
    if (status != ARGAND_RESULT_OK || pass != 1) return status;
    return argand_cell_layer_tint(layer,(ArgandCellPoint){7,0},ink,1,false,options->rules);
}

/* Ordinal k is born at 10 ms * k, five in all. Each lives three steps and
 * falls a third of a unit per step; odd ordinals die on their first step. */
static bool birth(void *context, uint64_t ordinal, ArgandTimeUs *time_us)
{
    (void)context;
    if (ordinal >= 5) return false;
    *time_us = ordinal*10000;
    return true;
}

static ArgandResult spawn(void *context, const ArgandParticleContext *at, ArgandParticleState *state)
{
    (void)context;
    CHECK(at->step == state->born_step && state->life_steps == 1);
    state->position[0] = (double)state->ordinal-.3;
    state->velocity[1] = -100.0/3;
    state->life_steps = 3;
    return ARGAND_RESULT_OK;
}

static ArgandResult integrate(void *context, const ArgandParticleContext *at, ArgandParticleState *state, bool *alive)
{
    int *calls = context;
    ++*calls;
    state->position[1] += state->velocity[1]/100;
    *alive = state->ordinal%2 == 0;
    state->settled = state->ordinal == 1;
    if (state->settled) state->position[1] = .02;
    (void)at;
    return ARGAND_RESULT_OK;
}

/* A particle's born_step keeps the low 32 bits of a step, which an emitter at
 * 120 steps a second outgrows after 414 days: lives and ages are the same on
 * either side. And an emitter with nothing left to do passes over the steps. */
static bool two_births(void *context, uint64_t ordinal, ArgandTimeUs *time_us)
{
    const ArgandTimeUs *start = context;
    *time_us = *start+ordinal*20000;
    return ordinal < 2;
}

static ArgandResult five_steps(void *context, const ArgandParticleContext *at, ArgandParticleState *state)
{
    (void)context;
    (void)at;
    state->life_steps = 5;
    return ARGAND_RESULT_OK;
}

static ArgandTimeUs shown_age;
static ArgandResult show_age(void *context, const ArgandParticleContext *at, const ArgandParticleSample *sample, ArgandParticleSink *sink)
{
    (void)context;
    (void)at;
    (void)sink;
    shown_age = sample->age_us;
    return ARGAND_RESULT_OK;
}

static void long_run(void)
{
    const uint64_t edge = (uint64_t)1 << 32, starts[] = {10,edge-4,edge-1,edge*9-2};
    char lives[4][128] = {{0}};
    for (size_t k = 0; k < 4; ++k) {
        ArgandTimeUs start = (starts[k]+1)*10000;
        const ArgandParticleProgram program = {.context=&start,.birth=two_births,.spawn=five_steps,.emit=show_age};
        ArgandParticleEmitterOptions options = argand_particle_emitter_options_default();
        options.capacity = 4;
        options.program = &program;
        options.stepping.rate = 100;
        ArgandParticleEmitter *emitter;
        CHECK(argand_particle_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
        CHECK(argand_particle_emitter_restore(emitter,&(ArgandParticleClock){.step=starts[k]},NULL,0) == ARGAND_RESULT_OK);
        ArgandCellLayer *layer;
        CHECK(argand_cell_layer_create(NULL,(ArgandCellSize){4,2},&layer) == ARGAND_RESULT_OK);
        ArgandParticleLayerPaint paint_options = argand_particle_layer_paint_default();
        size_t n = 0, count;
        for (uint64_t step = 1; step <= 10; ++step) {
            const ArgandTimeUs now = (starts[k]+step)*10000;
            CHECK(argand_particle_emitter_advance(emitter,now) == ARGAND_RESULT_OK);
            CHECK(argand_particle_emitter_states(emitter,NULL,0,&count) == ARGAND_RESULT_OK);
            shown_age = 999999;
            CHECK(argand_particle_emitter_paint(emitter,now,layer,&paint_options) == ARGAND_RESULT_OK);
            n += (size_t)snprintf(lives[k]+n,sizeof lives[k]-n,"%d:%u ",(int)count,(unsigned)shown_age);
        }
        CHECK(!strcmp(lives[k],lives[0]) && strstr(lives[k],"2:20000 "));
        if (k < 3) {
            argand_cell_layer_destroy(layer);
            argand_particle_emitter_destroy(emitter);
            continue;
        }
        ArgandParticleClock clock;
        CHECK(argand_particle_emitter_advance(emitter,UINT64_C(3153600000000000)) == ARGAND_RESULT_OK);  /* A hundred years. */
        CHECK(argand_particle_emitter_clock(emitter,&clock) == ARGAND_RESULT_OK && clock.step == UINT64_C(315360000000));
        argand_cell_layer_destroy(layer);
        argand_particle_emitter_destroy(emitter);
    }
}

static void stepped(void)
{
    int calls = 0;
    const ArgandParticleProgram program = {.context=&calls,.birth=birth,.spawn=spawn,.integrate=integrate};
    ArgandParticleEmitterOptions options = argand_particle_emitter_options_default();
    options.capacity = 2;
    options.program = &program;
    ArgandDeposits *store;
    CHECK(argand_deposits_create(NULL,NULL,&store) == ARGAND_RESULT_OK);
    CHECK(argand_deposits_set_rules(store,0,&(ArgandDepositRules){.max_individual=1}) == ARGAND_RESULT_OK);
    options.stepping = (ArgandParticleStepping){.rate=100,.quantum=4,.limit=1000,.deposits=store};
    ArgandParticleEmitter *emitter;
    CHECK(argand_particle_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    ArgandParticleState states[4];
    size_t count;
    /* Step 1 (10 ms) bears ordinals 0 and 1; ordinal 1 dies when integrated. */
    CHECK(argand_particle_emitter_advance(emitter,10999) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_states(emitter,states,4,&count) == ARGAND_RESULT_OK && count == 1 && calls == 2);
    CHECK(states[0].ordinal == 0 && states[0].slot == 0 && states[0].born_step == 1);
    /* Quarter units, half away from zero: -0.3 -> -0.25, -100/3 -> -33.25, -0.3325 -> -0.25. */
    CHECK(states[0].position[0] == -.25 && states[0].velocity[1] == -33.25 && states[0].position[1] == -.25);
    /* Step 2 reuses the freed slot 1. */
    CHECK(argand_particle_emitter_advance(emitter,20000) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_states(emitter,states,1,&count) == ARGAND_RESULT_INSUFFICIENT_BUFFER && count == 2);
    CHECK(argand_particle_emitter_states(emitter,states,4,&count) == ARGAND_RESULT_OK && states[1].ordinal == 2 &&
          states[1].slot == 1);
    /* Steps 3 and 4 find both slots taken at birth time and reject ordinals
     * 3 and 4; ordinal 0 expires at age three, after step 4's births. */
    CHECK(argand_particle_emitter_advance(emitter,40000) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_states(emitter,states,4,&count) == ARGAND_RESULT_OK && count == 1 &&
          states[0].ordinal == 2 && states[0].born_step == 2);
    CHECK(argand_particle_emitter_advance(emitter,0) == ARGAND_RESULT_OK);
    /* The analytic queries have no answer for a simulation. */
    ArgandParticleSample sample;
    bool alive;
    ArgandDeadline deadline;
    CHECK(argand_particle_emitter_sample(emitter,40000,NULL,0,&count) == ARGAND_RESULT_WRONG_PHASE);
    CHECK(argand_particle_emitter_particle(emitter,2,40000,&alive,&sample) == ARGAND_RESULT_WRONG_PHASE);
    CHECK(argand_particle_emitter_trail(emitter,2,40000,(ArgandParticleTrailOptions){.spacing_us=1000,.samples=2},NULL,0,&count) ==
          ARGAND_RESULT_WRONG_PHASE);
    CHECK(argand_particle_emitter_deadline(emitter,40000,ARGAND_MOTION_FULL,0,&deadline) == ARGAND_RESULT_WRONG_PHASE);
    ArgandParticleEffectOptions effect = {.view=argand_particle_view_options_default()};
    effect.view.emitter = options;
    ArgandParticleEmitter *refused = NULL;
    CHECK(argand_particle_effect_emitter_create(NULL,&effect,&refused) == ARGAND_RESULT_INVALID_ARGUMENT && !refused);
    CHECK(argand_particle_emitter_advance(emitter,50000) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_states(emitter,NULL,0,&count) == ARGAND_RESULT_OK && count == 0);
    /* Ordinal 1 settled unquantized; ordinal 3 died without settling. */
    size_t held, tiles;
    bool used;
    ArgandDeposit deposit;
    CHECK(argand_deposits_count(store,0,&held,&tiles) == ARGAND_RESULT_OK && held == 1 && tiles == 0);
    CHECK(argand_deposits_get(store,0,&used,&deposit) == ARGAND_RESULT_OK && used);
    CHECK(deposit.particle.ordinal == 1 && deposit.particle.position[1] == .02 && deposit.particle.settled);
    CHECK(deposit.position.y == .02 && deposit.id == 2 && deposit.at_us == 10000);
    argand_particle_emitter_destroy(emitter);
    argand_deposits_destroy(store);
    options.stepping.rate = 0;
    CHECK(argand_particle_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_advance(emitter,10) == ARGAND_RESULT_WRONG_PHASE);
    argand_particle_emitter_destroy(emitter);
    options.stepping.rate = 120;
    options.program = NULL;
    CHECK(argand_particle_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_INVALID_ARGUMENT);
}

int main(void)
{
    stepped();
    long_run();
    Calls calls = {0};
    ArgandParticleProgram program = {.context=&calls,.evaluate=evaluate,.emit_shared=emit_shared,.paint=paint};
    ArgandParticleEmitterOptions options = argand_particle_emitter_options_default();
    options.period_us = 0;
    options.births_per_tick = 6;
    options.capacity = 6;
    options.lifetime_min_us = options.lifetime_max_us = 1000;
    options.random = (ArgandParticleRandom){.unit=counter,.context=&calls};
    options.program = &program;
    ArgandParticleEmitter *emitter;
    CHECK(argand_particle_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);

    size_t count;
    ArgandParticleSample samples[6];
    CHECK(argand_particle_emitter_sample(emitter,10,NULL,0,&count) == ARGAND_RESULT_OK && count == 3);
    CHECK(argand_particle_emitter_sample(emitter,10,samples,6,&count) == ARGAND_RESULT_OK);
    CHECK(samples[0].id == 0 && samples[1].id == 2 && samples[2].id == 4 && samples[2].scalar == 'o');
    CHECK(samples[1].position.y == 0 && calls.last_salt == 5);
    bool alive;
    ArgandParticleSample one;
    CHECK(argand_particle_emitter_particle(emitter,3,10,&alive,&one) == ARGAND_RESULT_OK && !alive);
    CHECK(argand_particle_emitter_sample(emitter,1000,NULL,0,&count) == ARGAND_RESULT_OK && count == 0);

    ArgandCellLayer *layer;
    CHECK(argand_cell_layer_create(NULL,(ArgandCellSize){8,3},&layer) == ARGAND_RESULT_OK);
    const ArgandRgba palette[3] = {rgb(0xff0000),rgb(0x00ff00),rgb(0x0000ff)};
    ArgandParticleLayerPaint paint_options = argand_particle_layer_paint_default();
    paint_options.palette = (ArgandPaletteView){.colors=palette,.count=3};
    paint_options.origin_y = 1;
    paint_options.passes = 2;
    CHECK(argand_particle_emitter_paint(emitter,10,layer,&paint_options) == ARGAND_RESULT_OK);
    CHECK(calls.shared == 1 && calls.painted[0] == 1 && calls.painted[1] == 1);
    ArgandLayerCell cell;
    for (int32_t x = 0; x < 8; ++x) {
        CHECK(argand_cell_layer_get(layer,(ArgandCellPoint){x,1},&cell) == ARGAND_RESULT_OK);
        const bool live = x%2 == 0 && x < 6;
        CHECK(cell.scalar == (live ? 'o' : 32));
        if (live) CHECK(packed(cell.foreground) == packed(palette[x%3]));
        CHECK(argand_cell_layer_get(layer,(ArgandCellPoint){x,2},&cell) == ARGAND_RESULT_OK);
        CHECK(cell.scalar == 0x2809 && packed(cell.foreground) == 0x00ff00);
    }
    CHECK(argand_cell_layer_get(layer,(ArgandCellPoint){7,0},&cell) == ARGAND_RESULT_OK && packed(cell.background) == 0x0000ff);

    /* A projector culls; a limit refuses before painting. */
    paint_options.primitive_limit = 2;
    CHECK(argand_particle_emitter_paint(emitter,10,layer,&paint_options) == ARGAND_RESULT_OUT_OF_RANGE);
    paint_options.primitive_limit = 0;
    paint_options.passes = 0;
    CHECK(argand_particle_emitter_paint(emitter,10,layer,&paint_options) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_particle_emitter_destroy(emitter);

    options.random = (ArgandParticleRandom){.unit=broken,.context=NULL};
    CHECK(argand_particle_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_sample(emitter,10,NULL,0,&count) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_particle_emitter_destroy(emitter);
    argand_cell_layer_destroy(layer);
    puts("particle program consumer ok");
    return 0;
}
