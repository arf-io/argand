#include <argand/deposit.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"particle tiles consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

/* Ordinal k is born at birth_at[k] in cell keys[k] (a negative cell is
 * refused by settle) and settles at age one unless it is keep. */
typedef struct Tiles {
    uint64_t births, keep;
    ArgandTimeUs birth_at[8];
    double keys[8];
    int settle_calls;
    bool fail_reemit;
} Tiles;

static bool birth(void *context, uint64_t ordinal, ArgandTimeUs *time_us)
{
    const Tiles *t = context;
    if (ordinal >= t->births) return false;
    *time_us = t->birth_at[ordinal];
    return true;
}

static ArgandResult spawn(void *context, const ArgandParticleContext *at, ArgandParticleState *state)
{
    const Tiles *t = context;
    (void)at;
    state->position[0] = t->keys[state->ordinal];
    state->life_steps = 100;
    return ARGAND_RESULT_OK;
}

static ArgandResult integrate(void *context, const ArgandParticleContext *at, ArgandParticleState *state, bool *alive)
{
    const Tiles *t = context;
    if (at->step-state->born_step >= 1 && state->ordinal != t->keep) {
        state->settled = true;
        *alive = false;
    }
    return ARGAND_RESULT_OK;
}

/* The key is the cell; the tile's color is the opening particle's ordinal. */
static ArgandResult settle(void *context, const ArgandParticleContext *at, const ArgandParticleState *state, ArgandDeposit *deposit,
                           ArgandDepositShape *shape, bool *accept)
{
    Tiles *t = context;
    ++t->settle_calls;
    CHECK(*accept && state->settled && deposit->id == state->serial+1 && deposit->surface == 0 && deposit->mass == 1);
    CHECK(deposit->particle.serial == state->serial && deposit->normal.y == 1 && deposit->position.x == state->position[0]);
    CHECK(shape->vertex_count == 0 && at->state == NULL);
    deposit->key[0] = (int64_t)floor(state->position[0]);
    deposit->key[1] = 7;
    shape->color = (ArgandRgba){(uint8_t)state->ordinal,0,0,255};
    *accept = state->position[0] >= 0;
    return ARGAND_RESULT_OK;
}

static ArgandResult reemit(void *context, const ArgandParticleContext *at, const ArgandDepositTile *tile, uint64_t index,
                           ArgandParticleState *state)
{
    const Tiles *t = context;
    if (t->fail_reemit && index == 1) return ARGAND_RESULT_CALLBACK_FAILED;
    CHECK(at->state == state && at->step == state->born_step && index >= tile->released);
    state->position[1] = (double)index+.5;
    state->user = 100+index;
    return ARGAND_RESULT_OK;
}

static ArgandParticleEmitter *make(Tiles *t, ArgandParticleProgram *program, uint32_t capacity, uint32_t deposits,
                                   uint32_t tiles, ArgandDeposits **store)
{
    *program = (ArgandParticleProgram){.context=t,.birth=birth,.spawn=spawn,.integrate=integrate,.settle=settle,
                                       .reemit=reemit};
    CHECK(argand_deposits_create(NULL,&(ArgandDepositsOptions){.capacity=8,.tile_capacity=4},store) == ARGAND_RESULT_OK);
    const ArgandDepositRules rules = {.max_individual=deposits,.max_tiles=tiles,.overflow=ARGAND_DEPOSIT_MERGE_TO_TILE};
    CHECK(argand_deposits_set_rules(*store,0,&rules) == ARGAND_RESULT_OK);
    ArgandParticleEmitterOptions options = argand_particle_emitter_options_default();
    options.capacity = capacity;
    options.program = program;
    options.stepping = (ArgandParticleStepping){.rate=100,.quantum=4,.deposits=*store};
    ArgandParticleEmitter *emitter = NULL;
    CHECK(argand_particle_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    return emitter;
}

static size_t held_tiles(const ArgandDeposits *store, ArgandDepositTile out[4])
{
    size_t n = 0;
    for (size_t i = 0; i < 4; ++i) {
        bool used;
        CHECK(argand_deposits_tile(store,i,&used,&out[n]) == ARGAND_RESULT_OK);
        n += used;
    }
    return n;
}

static void merging(void)
{
    Tiles t = {.births=8,.keep=99,.birth_at={0,0,0,0,0,0,0,50000},.keys={10,11,1,2,1.5,3,-1,4}};
    ArgandParticleProgram program;
    ArgandDeposits *store;
    ArgandParticleEmitter *emitter = make(&t,&program,8,2,2,&store);
    ArgandParticleState states[8];
    ArgandDepositTile tiles[4];
    size_t count, held, tiled;
    bool used;
    ArgandDeposit d;
    /* Step 2: all seven settle in slot order. 0 and 1 are kept; 2 opens tile
     * 0 (cell 1), 3 tile 1 (cell 2), 4 counts in tile 0, 5 finds no free
     * tile and 6 is refused: both are dropped. */
    CHECK(argand_particle_emitter_advance(emitter,20000) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_states(emitter,NULL,0,&count) == ARGAND_RESULT_OK && count == 0);
    CHECK(t.settle_calls == 7);
    CHECK(argand_deposits_count(store,0,&held,&tiled) == ARGAND_RESULT_OK && held == 2 && tiled == 2);
    CHECK(argand_deposits_get(store,0,&used,&d) == ARGAND_RESULT_OK && used && d.particle.ordinal == 0 && d.at_us == 20000);
    CHECK(argand_deposits_get(store,1,&used,&d) == ARGAND_RESULT_OK && used && d.particle.ordinal == 1);
    CHECK(held_tiles(store,tiles) == 2);
    CHECK(tiles[0].key[0] == 1 && tiles[0].key[1] == 7 && tiles[0].count == 2 && tiles[0].mass == 2);
    CHECK(tiles[0].first.particle.ordinal == 2 && tiles[0].first.particle.settled && tiles[0].shape.color.red == 2);
    CHECK(tiles[0].opened_us == 20000 && tiles[0].at_us == 20000);
    CHECK(tiles[1].key[0] == 2 && tiles[1].count == 1 && tiles[1].first.particle.ordinal == 3);

    /* Refusals change nothing. */
    const double up[3] = {0,5.1,0}, bad[3] = {0,NAN,0};
    CHECK(argand_particle_emitter_reemit(NULL,0,1,up) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_particle_emitter_reemit(emitter,0,0,up) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_particle_emitter_reemit(emitter,0,1,bad) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_particle_emitter_reemit(emitter,0,1,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_particle_emitter_reemit(emitter,2,1,up) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_particle_emitter_reemit(emitter,9,1,up) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_particle_emitter_reemit(emitter,0,3,up) == ARGAND_RESULT_OUT_OF_RANGE);
    /* A callback error on the second particle undoes the first. */
    t.fail_reemit = true;
    CHECK(argand_particle_emitter_reemit(emitter,0,2,up) == ARGAND_RESULT_CALLBACK_FAILED);
    t.fail_reemit = false;
    CHECK(argand_particle_emitter_states(emitter,NULL,0,&count) == ARGAND_RESULT_OK && count == 0);
    CHECK(held_tiles(store,tiles) == 2 && tiles[0].count == 2 && tiles[0].released == 0);

    /* One leaves tile 0: a copy of its first particle with the next serial,
     * born at the current step, at the given velocity, quantized. */
    CHECK(argand_particle_emitter_reemit(emitter,0,1,up) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_states(emitter,states,8,&count) == ARGAND_RESULT_OK && count == 1);
    CHECK(states[0].slot == 0 && states[0].serial == 7 && states[0].ordinal == 2 && states[0].born_step == 2);
    CHECK(!states[0].settled && states[0].velocity[1] == 5 && states[0].position[1] == .5 && states[0].user == 100);
    CHECK(held_tiles(store,tiles) == 2 && tiles[0].count == 1 && tiles[0].released == 1 && tiles[0].mass == 1 &&
          tiles[0].shape.color.red == 2);
    /* Step 3: its first integrate is at age one; it settles back into tile 0. */
    CHECK(argand_particle_emitter_advance(emitter,30000) == ARGAND_RESULT_OK);
    CHECK(held_tiles(store,tiles) == 2 && tiles[0].count == 2 && tiles[0].at_us == 30000 && tiles[0].opened_us == 20000);

    /* Emptying tile 1 frees its slot; the released particle reopens it at
     * step 4 as the new first. */
    CHECK(argand_particle_emitter_reemit(emitter,1,1,up) == ARGAND_RESULT_OK);
    CHECK(held_tiles(store,tiles) == 1 && tiles[0].key[0] == 1);
    CHECK(argand_particle_emitter_reemit(emitter,1,1,up) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_particle_emitter_states(emitter,states,8,&count) == ARGAND_RESULT_OK && count == 1 &&
          states[0].serial == 8 && states[0].ordinal == 3 && states[0].user == 100);
    CHECK(argand_particle_emitter_advance(emitter,40000) == ARGAND_RESULT_OK);
    CHECK(argand_deposits_tile(store,1,&used,&tiles[1]) == ARGAND_RESULT_OK && used);
    CHECK(tiles[1].key[0] == 2 && tiles[1].count == 1 && tiles[1].first.particle.serial == 8 &&
          tiles[1].opened_us == 40000 && tiles[1].released == 0 && tiles[1].shape.color.red == 3);

    /* Births keep their schedule and ordinals; serials count every creation.
     * Ordinal 7 then finds both tiles held by other keys and is dropped. */
    CHECK(argand_particle_emitter_advance(emitter,50000) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_states(emitter,states,8,&count) == ARGAND_RESULT_OK && count == 1 &&
          states[0].ordinal == 7 && states[0].serial == 9 && states[0].born_step == 5);
    CHECK(argand_particle_emitter_advance(emitter,60000) == ARGAND_RESULT_OK);
    CHECK(held_tiles(store,tiles) == 2 && tiles[0].count == 2 && tiles[1].count == 1);
    CHECK(argand_deposits_count(store,0,&held,&tiled) == ARGAND_RESULT_OK && held == 2 && tiled == 2);
    argand_particle_emitter_destroy(emitter);
    argand_deposits_destroy(store);
}

static void limits(void)
{
    /* No free particle slot: re-emission is refused and the tile kept. */
    Tiles t = {.births=3,.keep=1,.birth_at={0,0,30000},.keys={5,5,5}};
    ArgandParticleProgram program;
    ArgandDeposits *store;
    ArgandParticleEmitter *emitter = make(&t,&program,2,0,1,&store);
    ArgandDepositTile tiles[4];
    size_t count;
    const double still[3] = {0,0,0};
    CHECK(argand_particle_emitter_advance(emitter,30000) == ARGAND_RESULT_OK);
    CHECK(held_tiles(store,tiles) == 1 && tiles[0].count == 1);
    CHECK(argand_particle_emitter_reemit(emitter,0,1,still) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(held_tiles(store,tiles) == 1 && tiles[0].count == 1);
    argand_particle_emitter_destroy(emitter);
    argand_deposits_destroy(store);

    /* No tiles: overflow is dropped. */
    emitter = make(&t,&program,2,0,0,&store);
    CHECK(argand_particle_emitter_advance(emitter,30000) == ARGAND_RESULT_OK);
    CHECK(held_tiles(store,tiles) == 0);
    CHECK(argand_particle_emitter_reemit(emitter,0,1,still) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_particle_emitter_destroy(emitter);
    argand_deposits_destroy(store);

    /* Without a store nothing is kept and re-emission is refused. */
    program = (ArgandParticleProgram){.context=&t,.birth=birth,.spawn=spawn,.integrate=integrate};
    ArgandParticleEmitterOptions options = argand_particle_emitter_options_default();
    options.capacity = 2;
    options.program = &program;
    options.stepping = (ArgandParticleStepping){.rate=100};
    CHECK(argand_particle_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_advance(emitter,30000) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_reemit(emitter,0,1,still) == ARGAND_RESULT_WRONG_PHASE);
    argand_particle_emitter_destroy(emitter);

    /* An analytic emitter has no steps. */
    options = argand_particle_emitter_options_default();
    CHECK(argand_particle_emitter_create(NULL,&options,&emitter) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_reemit(emitter,0,1,still) == ARGAND_RESULT_WRONG_PHASE);
    ArgandParticleClock clock;
    CHECK(argand_particle_emitter_clock(emitter,&clock) == ARGAND_RESULT_WRONG_PHASE);
    CHECK(argand_particle_emitter_insert(emitter,&(ArgandParticleState){0},NULL) == ARGAND_RESULT_WRONG_PHASE);
    CHECK(argand_particle_emitter_states(emitter,NULL,0,&count) == ARGAND_RESULT_WRONG_PHASE);
    argand_particle_emitter_destroy(emitter);
}

/* Insert, remove, and a capture restored into a second emitter that then
 * runs identically to the first. */
static void capture(void)
{
    Tiles t = {.births=4,.keep=0,.birth_at={0,10000,20000,60000},.keys={1,2,3,4}};
    ArgandParticleProgram program;
    ArgandDeposits *store, *other_store;
    ArgandParticleEmitter *emitter = make(&t,&program,4,8,4,&store), *other = make(&t,&program,4,8,4,&other_store);
    CHECK(argand_particle_emitter_advance(emitter,20000) == ARGAND_RESULT_OK);
    ArgandParticleState inserted = {.ordinal=42,.life_steps=9,.position={1.13,0,0}};
    uint32_t slot = 99;
    CHECK(argand_particle_emitter_insert(emitter,&inserted,&slot) == ARGAND_RESULT_OK && slot == 1);
    ArgandParticleState states[4];
    size_t count;
    CHECK(argand_particle_emitter_states(emitter,states,4,&count) == ARGAND_RESULT_OK && count == 3);
    CHECK(states[1].slot == 1 && states[1].ordinal == 42 && states[1].born_step == 2 && states[1].position[0] == 1.25);
    CHECK(argand_particle_emitter_remove(emitter,1) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_remove(emitter,1) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_particle_emitter_insert(emitter,&inserted,&slot) == ARGAND_RESULT_OK && slot == 1);
    ArgandParticleClock clock;
    CHECK(argand_particle_emitter_clock(emitter,&clock) == ARGAND_RESULT_OK && clock.step == 2 && clock.next_ordinal == 3 &&
          clock.next_serial == 5 && !clock.exhausted);
    CHECK(argand_particle_emitter_states(emitter,states,4,&count) == ARGAND_RESULT_OK && count == 3);
    CHECK(argand_particle_emitter_restore(other,&clock,states,count) == ARGAND_RESULT_OK);
    CHECK(argand_deposits_copy(store,other_store) == ARGAND_RESULT_OK);
    ArgandParticleState unordered[2] = {states[1],states[0]};
    CHECK(argand_particle_emitter_restore(other,&clock,unordered,2) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_particle_emitter_advance(emitter,80000) == ARGAND_RESULT_OK);
    CHECK(argand_particle_emitter_advance(other,80000) == ARGAND_RESULT_OK);
    ArgandParticleState a[4], b[4];
    size_t na, nb;
    CHECK(argand_particle_emitter_states(emitter,a,4,&na) == ARGAND_RESULT_OK && argand_particle_emitter_states(other,b,4,&nb) == ARGAND_RESULT_OK);
    CHECK(na == nb && na == 1 && !memcmp(&a[0],&b[0],sizeof(a[0])) && a[0].ordinal == 0);
    for (size_t i = 0; i < 8; ++i) {
        bool ua, ub;
        ArgandDeposit da, db;
        CHECK(argand_deposits_get(store,i,&ua,&da) == ARGAND_RESULT_OK && argand_deposits_get(other_store,i,&ub,&db) == ARGAND_RESULT_OK);
        CHECK(ua == ub && (!ua || (da.id == db.id && da.at_us == db.at_us && da.particle.serial == db.particle.serial)));
    }
    argand_particle_emitter_destroy(emitter);
    argand_particle_emitter_destroy(other);
    argand_deposits_destroy(store);
    argand_deposits_destroy(other_store);
}

int main(void)
{
    merging();
    limits();
    capture();
    puts("particle tiles consumer ok");
    return 0;
}
