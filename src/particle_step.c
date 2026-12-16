#include "particle_internal.h"

#include <argand/deposit.h>

#include <math.h>
#include <string.h>

ARGAND_DECLARE_ALIGNMENT(ArgandParticleState);
ARGAND_DECLARE_ALIGNMENT(bool);

ArgandResult argand_particle_stepping_create(ArgandParticleEmitter *emitter)
{
    const size_t capacity = emitter->options.capacity;
    emitter->states = argand_allocate(&emitter->allocator,capacity*sizeof(ArgandParticleState),ARGAND_ALIGNMENT(ArgandParticleState));
    emitter->used = argand_allocate(&emitter->allocator,capacity*sizeof(bool),ARGAND_ALIGNMENT(bool));
    if (!emitter->states || !emitter->used) {
        argand_particle_stepping_destroy(emitter);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    memset(emitter->used,0,capacity*sizeof(bool));
    return ARGAND_RESULT_OK;
}

void argand_particle_stepping_destroy(ArgandParticleEmitter *emitter)
{
    const size_t capacity = emitter->options.capacity;
    argand_release(&emitter->allocator,emitter->states,capacity*sizeof(ArgandParticleState),ARGAND_ALIGNMENT(ArgandParticleState));
    argand_release(&emitter->allocator,emitter->used,capacity*sizeof(bool),ARGAND_ALIGNMENT(bool));
    emitter->states = NULL;
    emitter->used = NULL;
}

static double quantized(double v, const ArgandParticleStepping *stepping)
{
    if (!stepping->quantum) return v;
    if (stepping->limit) v = v < -stepping->limit ? -stepping->limit : v > stepping->limit ? stepping->limit : v;
    v *= stepping->quantum;
    return (double)(int64_t)(v+(v < 0 ? -.5 : .5))/stepping->quantum;
}

static void quantize(ArgandParticleState *state, const ArgandParticleStepping *stepping)
{
    for (int k = 0; k < 3; ++k) {
        state->position[k] = quantized(state->position[k],stepping);
        state->velocity[k] = quantized(state->velocity[k],stepping);
    }
}

static ArgandTimeUs step_time(uint64_t step, uint32_t rate)
{
    return step/rate*1000000+step%rate*1000000/rate;
}

/* A settled particle becomes the deposit program->settle describes. */
static ArgandResult settle(ArgandParticleEmitter *emitter, const ArgandParticleContext *context, const ArgandParticleState *state)
{
    const ArgandParticleProgram *program = emitter->options.program;
    ArgandDeposit deposit = {.id=state->serial+1,.surface=0,.position={state->position[0],state->position[1],state->position[2]},
                             .normal={0,1,0},.size=state->size,.angle=state->angle,.mass=1,.user=state->user,.particle=*state};
    ArgandDepositShape shape = {.vertex_count=0};
    bool accept = true;
    if (program->settle) {
        const ArgandResult result = program->settle(program->context,context,state,&deposit,&shape,&accept);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (!accept) return ARGAND_RESULT_OK;
    ArgandDepositOutcome outcome;
    return argand_deposits_add(emitter->options.stepping.deposits,&deposit,&shape,context->now,&outcome,NULL);
}

/* live: whether a particle is left. */
static ArgandResult run_step(ArgandParticleEmitter *emitter, bool *live)
{
    const ArgandParticleEmitterOptions *options = &emitter->options;
    const ArgandParticleProgram *program = options->program;
    const uint64_t step = ++emitter->step;
    const ArgandTimeUs now = step_time(step,options->stepping.rate);
    ArgandParticleContext context = {.options=options,.now=now,.step=step,.state=NULL};
    uint32_t cursor = 0;
    while (!emitter->exhausted) {
        ArgandTimeUs birth;
        if (!program->birth(program->context,emitter->next_ordinal,&birth)) {
            emitter->exhausted = true;
            break;
        }
        if (birth > now) break;
        while (cursor < options->capacity && emitter->used[cursor]) ++cursor;
        if (cursor == options->capacity) {
            ++emitter->next_ordinal;           /* No slot: the birth is rejected. */
            continue;
        }
        ArgandParticleState *state = &emitter->states[cursor];
        *state = (ArgandParticleState){.ordinal=emitter->next_ordinal,.slot=cursor,.born_step=(uint32_t)step,
                                       .life_steps=1};
        const ArgandResult result = program->spawn(program->context,&context,state);
        if (result != ARGAND_RESULT_OK) return result;
        state->ordinal = emitter->next_ordinal++;
        state->serial = emitter->next_serial++;
        state->slot = cursor;
        quantize(state,&options->stepping);
        emitter->used[cursor++] = true;
    }
    for (uint32_t slot = 0; slot < options->capacity; ++slot) {
        if (!emitter->used[slot]) continue;
        ArgandParticleState *state = &emitter->states[slot];
        if (argand_particle_steps(step,state->born_step) >= state->life_steps) {
            emitter->used[slot] = false;
            continue;
        }
        if (!program->integrate) { *live = true; continue; }
        bool alive = true;
        state->settled = false;
        const ArgandResult result = program->integrate(program->context,&context,state,&alive);
        if (result != ARGAND_RESULT_OK) return result;
        if (!alive && state->settled && options->stepping.deposits) {
            const ArgandResult settled = settle(emitter,&context,state);
            if (settled != ARGAND_RESULT_OK) return settled;
        }
        if (!alive) {
            emitter->used[slot] = false;
            continue;
        }
        quantize(state,&options->stepping);
        *live = true;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_particle_emitter_advance(ArgandParticleEmitter *emitter, ArgandTimeUs now)
{
    if (!emitter) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t rate = emitter->options.stepping.rate;
    if (!rate || !emitter->states) return ARGAND_RESULT_WRONG_PHASE;
    if (now > (UINT64_MAX-1)/rate) return ARGAND_RESULT_OUT_OF_RANGE;
    const uint64_t desired = ((now+1)*rate-1)/1000000;
    while (emitter->step < desired) {
        bool live = false;
        const ArgandResult result = run_step(emitter,&live);
        if (result != ARGAND_RESULT_OK) return result;
        /* Nothing lives and nothing more is born: the steps left do nothing. */
        if (!live && emitter->exhausted) emitter->step = desired;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_particle_emitter_states(const ArgandParticleEmitter *emitter, ArgandParticleState *states,
                                            size_t capacity, size_t *count)
{
    if (!emitter || !count || (!states && capacity)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!emitter->states) return ARGAND_RESULT_WRONG_PHASE;
    size_t live = 0;
    for (uint32_t slot = 0; slot < emitter->options.capacity; ++slot) live += emitter->used[slot];
    *count = live;
    if (!states) return ARGAND_RESULT_OK;
    if (capacity < live) return ARGAND_RESULT_INSUFFICIENT_BUFFER;
    size_t k = 0;
    for (uint32_t slot = 0; slot < emitter->options.capacity; ++slot)
        if (emitter->used[slot]) states[k++] = emitter->states[slot];
    return ARGAND_RESULT_OK;
}

ArgandResult argand_particle_emitter_reemit(ArgandParticleEmitter *emitter, uint32_t slot, uint32_t count,
                                            const double velocity[3])
{
    if (!emitter || !count || !velocity || !isfinite(velocity[0]) || !isfinite(velocity[1]) ||
        !isfinite(velocity[2]))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!emitter->states || !emitter->options.stepping.deposits) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandParticleEmitterOptions *options = &emitter->options;
    bool held = false;
    ArgandDepositTile tile;
    const ArgandResult read = argand_deposits_tile(options->stepping.deposits,slot,&held,&tile);
    if (read != ARGAND_RESULT_OK && read != ARGAND_RESULT_OUT_OF_RANGE) return read;
    if (read == ARGAND_RESULT_OUT_OF_RANGE || !held || count > tile.count) return ARGAND_RESULT_OUT_OF_RANGE;
    uint32_t available = 0;
    for (uint32_t i = 0; i < options->capacity && available < count; ++i) available += !emitter->used[i];
    if (available < count) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandParticleProgram *program = options->program;
    const uint64_t serial = emitter->next_serial;
    ArgandParticleContext context = {.options=options,.now=step_time(emitter->step,options->stepping.rate),.step=emitter->step,.state=NULL};
    uint32_t cursor = 0, made = 0;
    ArgandResult result = ARGAND_RESULT_OK;
    while (made < count) {
        while (emitter->used[cursor]) ++cursor;
        ArgandParticleState *state = &emitter->states[cursor];
        *state = tile.first.particle;
        state->slot = cursor;
        state->serial = emitter->next_serial++;
        state->born_step = (uint32_t)emitter->step;
        state->settled = false;
        for (int k = 0; k < 3; ++k) state->velocity[k] = velocity[k];
        context.state = state;
        if (program->reemit) result = program->reemit(program->context,&context,&tile,tile.released+made,state);
        if (result != ARGAND_RESULT_OK) break;
        quantize(state,&options->stepping);
        emitter->used[cursor++] = true;
        ++made;
    }
    if (result == ARGAND_RESULT_OK) result = argand_deposits_take(options->stepping.deposits,slot,count);
    if (result != ARGAND_RESULT_OK) {
        for (uint32_t i = 0; i < options->capacity && made; ++i)
            if (emitter->used[i] && emitter->states[i].serial >= serial) {
                emitter->used[i] = false;
                --made;
            }
        emitter->next_serial = serial;
        return result;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_particle_emitter_insert(ArgandParticleEmitter *emitter, const ArgandParticleState *state, uint32_t *slot)
{
    if (!emitter || !state) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!emitter->states) return ARGAND_RESULT_WRONG_PHASE;
    uint32_t cursor = 0;
    while (cursor < emitter->options.capacity && emitter->used[cursor]) ++cursor;
    if (cursor == emitter->options.capacity) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandParticleState *p = &emitter->states[cursor];
    *p = *state;
    p->slot = cursor;
    p->serial = emitter->next_serial++;
    p->born_step = (uint32_t)emitter->step;
    p->settled = false;
    quantize(p,&emitter->options.stepping);
    emitter->used[cursor] = true;
    if (slot) *slot = cursor;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_particle_emitter_remove(ArgandParticleEmitter *emitter, uint32_t slot)
{
    if (!emitter) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!emitter->states) return ARGAND_RESULT_WRONG_PHASE;
    if (slot >= emitter->options.capacity || !emitter->used[slot]) return ARGAND_RESULT_OUT_OF_RANGE;
    emitter->used[slot] = false;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_particle_emitter_clock(const ArgandParticleEmitter *emitter, ArgandParticleClock *out)
{
    if (!emitter || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!emitter->states) return ARGAND_RESULT_WRONG_PHASE;
    *out = (ArgandParticleClock){.step=emitter->step,.next_ordinal=emitter->next_ordinal,.next_serial=emitter->next_serial,
                                 .exhausted=emitter->exhausted};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_particle_emitter_restore(ArgandParticleEmitter *emitter, const ArgandParticleClock *clock,
                                             const ArgandParticleState *states, size_t count)
{
    if (!emitter || !clock || (!states && count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!emitter->states) return ARGAND_RESULT_WRONG_PHASE;
    const uint32_t capacity = emitter->options.capacity;
    for (size_t i = 0; i < count; ++i) {
        if (states[i].slot >= capacity || (i && states[i].slot <= states[i-1].slot)) return ARGAND_RESULT_INVALID_ARGUMENT;
        for (int k = 0; k < 3; ++k)
            if (!isfinite(states[i].position[k]) || !isfinite(states[i].velocity[k])) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    memset(emitter->used,0,capacity*sizeof(bool));
    for (size_t i = 0; i < count; ++i) {
        emitter->states[states[i].slot] = states[i];
        emitter->used[states[i].slot] = true;
    }
    emitter->step = clock->step;
    emitter->next_ordinal = clock->next_ordinal;
    emitter->next_serial = clock->next_serial;
    emitter->exhausted = clock->exhausted;
    return ARGAND_RESULT_OK;
}
