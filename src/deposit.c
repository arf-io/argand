#include <argand/deposit.h>

#include "allocator.h"
#include "argand_math.h"

#include <string.h>

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

typedef struct DepositSlot { bool used; ArgandDeposit deposit; } DepositSlot;
/* sums: mass-weighted channel sums for the mean color. */
typedef struct TileSlot { bool used; ArgandDepositTile tile; double sums[4]; } TileSlot;

struct ArgandDeposits {
    ArgandAllocator allocator;
    ArgandDepositsOptions options;
    ArgandDepositRules rules[ARGAND_DEPOSIT_SURFACES];
    DepositSlot *deposits;
    TileSlot *tiles;
};

ARGAND_DECLARE_ALIGNMENT(ArgandDeposits);
ARGAND_DECLARE_ALIGNMENT(DepositSlot);
ARGAND_DECLARE_ALIGNMENT(TileSlot);

void argand_deposits_destroy(ArgandDeposits *d)
{
    if (!d) return;
    const ArgandAllocator allocator = d->allocator;
    argand_release(&allocator,d->deposits,d->options.capacity*sizeof(DepositSlot),ARGAND_ALIGNMENT(DepositSlot));
    argand_release(&allocator,d->tiles,d->options.tile_capacity*sizeof(TileSlot),ARGAND_ALIGNMENT(TileSlot));
    argand_release(&allocator,d,sizeof(*d),ARGAND_ALIGNMENT(ArgandDeposits));
}

ArgandResult argand_deposits_create(const ArgandAllocator *allocator, const ArgandDepositsOptions *options, ArgandDeposits **out)
{
    ArgandAllocator resolved;
    if (!out || !argand_allocator_get(allocator,&resolved)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandDepositsOptions o = options ? *options : (ArgandDepositsOptions){0};
    o.capacity = o.capacity ? o.capacity : 512;
    o.tile_capacity = o.tile_capacity ? o.tile_capacity : 256;
    const uint32_t most = o.max_capacity ? o.max_capacity : ARGAND_DEPOSIT_MAX;
    if (o.capacity > most || o.tile_capacity > most) return ARGAND_RESULT_OUT_OF_RANGE;
    /* Raised, a capacity may be more than a 32-bit size holds. */
    const size_t deposit_bytes = (size_t)o.capacity*sizeof(DepositSlot), tile_bytes = (size_t)o.tile_capacity*sizeof(TileSlot);
    if (deposit_bytes/sizeof(DepositSlot) != o.capacity || tile_bytes/sizeof(TileSlot) != o.tile_capacity)
        return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandDeposits *d = argand_allocate(&resolved,sizeof(*d),ARGAND_ALIGNMENT(ArgandDeposits));
    if (!d) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(d,0,sizeof(*d));
    d->allocator = resolved;
    d->options = o;
    d->deposits = argand_allocate(&resolved,deposit_bytes,ARGAND_ALIGNMENT(DepositSlot));
    d->tiles = argand_allocate(&resolved,tile_bytes,ARGAND_ALIGNMENT(TileSlot));
    if (!d->deposits || !d->tiles) {
        if (!d->deposits) d->options.capacity = 0;
        if (!d->tiles) d->options.tile_capacity = 0;
        argand_deposits_destroy(d);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    memset(d->deposits,0,deposit_bytes);
    memset(d->tiles,0,tile_bytes);
    *out = d;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_deposits_set_rules(ArgandDeposits *d, uint32_t surface, const ArgandDepositRules *rules)
{
    if (!d || !rules || surface >= ARGAND_DEPOSIT_SURFACES ||
        (rules->overflow != ARGAND_DEPOSIT_REJECT_NEW && rules->overflow != ARGAND_DEPOSIT_MERGE_TO_TILE) ||
        (rules->tile_color != ARGAND_DEPOSIT_TILE_FIRST && rules->tile_color != ARGAND_DEPOSIT_TILE_MASS_MEAN) ||
        !isfinite(rules->normal_agreement) || rules->normal_agreement > 1)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    d->rules[surface] = *rules;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_deposits_rules(const ArgandDeposits *d, uint32_t surface, ArgandDepositRules *out)
{
    if (!d || !out || surface >= ARGAND_DEPOSIT_SURFACES) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = d->rules[surface];
    return ARGAND_RESULT_OK;
}

static bool finite3(ArgandVec3 v) { return isfinite(v.x) && isfinite(v.y) && isfinite(v.z); }

static double mass_of(const ArgandDeposit *deposit) { return deposit->mass ? deposit->mass : 1; }

static ArgandRgba mean_color(const TileSlot *t)
{
    const double m = t->tile.mass;
    uint8_t c[4];
    for (int k = 0; k < 4; ++k) {
        const double v = m > 0 ? floor(t->sums[k]/m+.5) : 0;
        c[k] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
    }
    return (ArgandRgba){c[0],c[1],c[2],c[3]};
}

static void accumulate(TileSlot *t, ArgandRgba color, double mass)
{
    t->sums[0] += mass*color.red;
    t->sums[1] += mass*color.green;
    t->sums[2] += mass*color.blue;
    t->sums[3] += mass*color.alpha;
}

ArgandResult argand_deposits_add(ArgandDeposits *d, const ArgandDeposit *deposit, const ArgandDepositShape *shape, ArgandTimeUs now,
                                 ArgandDepositOutcome *outcome, size_t *slot)
{
    const ArgandDepositShape none = {.vertex_count=0};
    if (!shape) shape = &none;
    if (!d || !deposit || !outcome || deposit->surface >= ARGAND_DEPOSIT_SURFACES || !finite3(deposit->position) ||
        !finite3(deposit->normal) || !isfinite(deposit->mass) || deposit->mass < 0 || shape->vertex_count > 4 ||
        (shape->vertex_count && shape->vertex_count < 3)) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (uint32_t k = 0; k < shape->vertex_count; ++k)
        if (!finite3(shape->vertices[k])) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandDepositRules *rules = &d->rules[deposit->surface];
    const uint32_t capacity = d->options.capacity, tile_capacity = d->options.tile_capacity;
    uint32_t count = 0;
    size_t free_slot = capacity;
    for (size_t i = 0; i < capacity; ++i) {
        if (d->deposits[i].used && d->deposits[i].deposit.surface == deposit->surface) ++count;
        if (!d->deposits[i].used && free_slot == capacity) free_slot = i;
    }
    if (count < rules->max_individual && free_slot < capacity) {
        d->deposits[free_slot].used = true;
        d->deposits[free_slot].deposit = *deposit;
        d->deposits[free_slot].deposit.at_us = now;
        *outcome = ARGAND_DEPOSIT_STORED;
        if (slot) *slot = free_slot;
        return ARGAND_RESULT_OK;
    }
    *outcome = ARGAND_DEPOSIT_REJECTED;
    if (rules->overflow != ARGAND_DEPOSIT_MERGE_TO_TILE) return ARGAND_RESULT_OK;
    const ArgandVec3 n = deposit->normal;
    const double agreement = rules->normal_agreement ? rules->normal_agreement : .999999;
    const double mass = mass_of(deposit);
    uint32_t tiles = 0;
    size_t free_tile = tile_capacity;
    for (size_t i = 0; i < tile_capacity; ++i) {
        TileSlot *t = &d->tiles[i];
        if (!t->used) {
            if (free_tile == tile_capacity) free_tile = i;
            continue;
        }
        if (t->tile.surface != deposit->surface) continue;
        ++tiles;
        const ArgandVec3 m = t->tile.normal;
        const bool agrees = agreement < -1 || m.x*n.x+m.y*n.y+m.z*n.z > agreement;
        if (agrees && !memcmp(t->tile.key,deposit->key,sizeof(deposit->key)) && t->tile.group == deposit->group &&
            t->tile.kind == deposit->kind) {
            if (t->tile.count == UINT32_MAX) return ARGAND_RESULT_OK;
            ++t->tile.count;
            t->tile.mass += mass;
            t->tile.at_us = now;
            accumulate(t,deposit->color,mass);
            if (rules->tile_color == ARGAND_DEPOSIT_TILE_MASS_MEAN) t->tile.shape.color = mean_color(t);
            *outcome = ARGAND_DEPOSIT_MERGED;
            if (slot) *slot = i;
            return ARGAND_RESULT_OK;
        }
    }
    if (tiles >= rules->max_tiles || free_tile == tile_capacity) return ARGAND_RESULT_OK;
    TileSlot *t = &d->tiles[free_tile];
    t->used = true;
    t->tile = (ArgandDepositTile){.surface=deposit->surface,.group=deposit->group,.kind=deposit->kind,.normal=n,.shape=*shape,
                                  .count=1,.mass=mass,.released=0,.opened_us=now,.at_us=now,.first=*deposit};
    memcpy(t->tile.key,deposit->key,sizeof(deposit->key));
    t->tile.first.at_us = now;
    memset(t->sums,0,sizeof(t->sums));
    accumulate(t,deposit->color,mass);
    if (rules->tile_color == ARGAND_DEPOSIT_TILE_MASS_MEAN) t->tile.shape.color = mean_color(t);
    *outcome = ARGAND_DEPOSIT_TILED;
    if (slot) *slot = free_tile;
    return ARGAND_RESULT_OK;
}

static bool retired(ArgandTimeUs retention, ArgandTimeUs at, ArgandTimeUs now)
{
    return retention && now >= at && now-at >= retention;
}

ArgandResult argand_deposits_advance(ArgandDeposits *d, ArgandTimeUs now)
{
    if (!d) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < d->options.capacity; ++i) {
        DepositSlot *s = &d->deposits[i];
        if (!s->used || !retired(d->rules[s->deposit.surface].retention_us,s->deposit.at_us,now)) continue;
        if (d->options.expired) {
            const ArgandResult r = d->options.expired(d->options.user,i,&s->deposit,NULL);
            if (r != ARGAND_RESULT_OK) return r;
        }
        s->used = false;
    }
    for (size_t i = 0; i < d->options.tile_capacity; ++i) {
        TileSlot *s = &d->tiles[i];
        if (!s->used || !retired(d->rules[s->tile.surface].retention_us,s->tile.at_us,now)) continue;
        if (d->options.expired) {
            const ArgandResult r = d->options.expired(d->options.user,i,NULL,&s->tile);
            if (r != ARGAND_RESULT_OK) return r;
        }
        s->used = false;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_deposits_capacity(const ArgandDeposits *d, size_t *capacity, size_t *tile_capacity)
{
    if (!d || !capacity || !tile_capacity) return ARGAND_RESULT_INVALID_ARGUMENT;
    *capacity = d->options.capacity;
    *tile_capacity = d->options.tile_capacity;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_deposits_count(const ArgandDeposits *d, uint32_t surface, size_t *held, size_t *tiles)
{
    if (!d || !held || !tiles || surface >= ARGAND_DEPOSIT_SURFACES) return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t a = 0, b = 0;
    for (size_t i = 0; i < d->options.capacity; ++i) a += d->deposits[i].used && d->deposits[i].deposit.surface == surface;
    for (size_t i = 0; i < d->options.tile_capacity; ++i) b += d->tiles[i].used && d->tiles[i].tile.surface == surface;
    *held = a;
    *tiles = b;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_deposits_get(const ArgandDeposits *d, size_t slot, bool *used, ArgandDeposit *out)
{
    if (!d || !used || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (slot >= d->options.capacity) return ARGAND_RESULT_OUT_OF_RANGE;
    *used = d->deposits[slot].used;
    if (*used) *out = d->deposits[slot].deposit;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_deposits_tile(const ArgandDeposits *d, size_t slot, bool *used, ArgandDepositTile *out)
{
    if (!d || !used || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (slot >= d->options.tile_capacity) return ARGAND_RESULT_OUT_OF_RANGE;
    *used = d->tiles[slot].used;
    if (*used) *out = d->tiles[slot].tile;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_deposits_remove(ArgandDeposits *d, size_t slot)
{
    if (!d) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (slot >= d->options.capacity || !d->deposits[slot].used) return ARGAND_RESULT_OUT_OF_RANGE;
    d->deposits[slot].used = false;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_deposits_take(ArgandDeposits *d, size_t slot, uint32_t count)
{
    if (!d || !count) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (slot >= d->options.tile_capacity || !d->tiles[slot].used || count > d->tiles[slot].tile.count)
        return ARGAND_RESULT_OUT_OF_RANGE;
    TileSlot *t = &d->tiles[slot];
    const double share = (double)(t->tile.count-count)/t->tile.count;
    t->tile.count -= count;
    t->tile.released += count;
    t->tile.mass *= share;
    for (int k = 0; k < 4; ++k) t->sums[k] *= share;
    if (!t->tile.count) memset(t,0,sizeof(*t));
    return ARGAND_RESULT_OK;
}

ArgandResult argand_deposits_put(ArgandDeposits *d, size_t slot, bool used, const ArgandDeposit *deposit)
{
    if (!d || (used && (!deposit || deposit->surface >= ARGAND_DEPOSIT_SURFACES || !finite3(deposit->position) ||
                        !finite3(deposit->normal)))) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (slot >= d->options.capacity) return ARGAND_RESULT_OUT_OF_RANGE;
    d->deposits[slot].used = used;
    if (used) d->deposits[slot].deposit = *deposit;
    else memset(&d->deposits[slot].deposit,0,sizeof(ArgandDeposit));
    return ARGAND_RESULT_OK;
}

ArgandResult argand_deposits_put_tile(ArgandDeposits *d, size_t slot, bool used, const ArgandDepositTile *tile)
{
    if (!d || (used && (!tile || tile->surface >= ARGAND_DEPOSIT_SURFACES || !tile->count || !isfinite(tile->mass) ||
                        tile->mass < 0 || tile->shape.vertex_count > 4))) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (slot >= d->options.tile_capacity) return ARGAND_RESULT_OUT_OF_RANGE;
    TileSlot *t = &d->tiles[slot];
    memset(t,0,sizeof(*t));
    if (!used) return ARGAND_RESULT_OK;
    t->used = true;
    t->tile = *tile;
    accumulate(t,tile->shape.color,tile->mass);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_deposits_copy(const ArgandDeposits *from, ArgandDeposits *to)
{
    if (!from || !to) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (from->options.capacity != to->options.capacity || from->options.tile_capacity != to->options.tile_capacity)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (from == to) return ARGAND_RESULT_OK;
    memcpy(to->rules,from->rules,sizeof(from->rules));
    memcpy(to->deposits,from->deposits,from->options.capacity*sizeof(DepositSlot));
    memcpy(to->tiles,from->tiles,from->options.tile_capacity*sizeof(TileSlot));
    return ARGAND_RESULT_OK;
}

ArgandResult argand_deposits_fade(const ArgandDepositRules *rules, ArgandTimeUs at_us, ArgandTimeUs now, double *out)
{
    if (!rules || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!rules->retention_us || !rules->fade_us) { *out = 1; return ARGAND_RESULT_OK; }
    const ArgandTimeUs age = now >= at_us ? now-at_us : 0;
    if (age >= rules->retention_us) { *out = 0; return ARGAND_RESULT_OK; }
    const double f = (double)(rules->retention_us-age)/(double)rules->fade_us;
    *out = f < 0 ? 0 : f > 1 ? 1 : f;
    return ARGAND_RESULT_OK;
}
