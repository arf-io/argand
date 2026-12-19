#ifndef ARGAND_DEPOSIT_H
#define ARGAND_DEPOSIT_H

#include <argand/particle.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Matter that settled: one store for particles at rest on a floor, on
 * surface triangles or in cells. Each deposit belongs to a surface (0 to
 * ARGAND_DEPOSIT_SURFACES - 1, the caller's receiver: a floor, a mesh surface,
 * a cell grid) whose rules decide what is kept:
 *   - a deposit is kept individually, in the lowest free slot, while its
 *     surface holds fewer than max_individual of them;
 *   - past that, MERGE_TO_TILE gathers it into a tile: the first held tile
 *     in slot order of the same surface, group, kind and key whose normal
 *     agrees (dot above normal_agreement, zero selecting 0.999999; below -1
 *     any normal) counts one more, adds its mass and restarts its clock;
 *     else a new tile opens in the lowest free slot while the surface holds
 *     fewer than max_tiles, with the shape the caller gives;
 *   - anything else is rejected, as is a tile already counting UINT32_MAX.
 * A nonzero retention_us removes an entry retention_us after its clock; a
 * nonzero fade_us also fades it over the last fade_us (argand_deposits_fade).
 * Zero rules keep nothing. */
enum { ARGAND_DEPOSIT_SURFACES = 256, ARGAND_DEPOSIT_MAX = 4096 };

typedef enum ArgandDepositOverflow { ARGAND_DEPOSIT_REJECT_NEW, ARGAND_DEPOSIT_MERGE_TO_TILE } ArgandDepositOverflow;
/* A tile's color: the opening shape's (stock), or the mass-weighted mean
 * of its deposits' straight RGBA, each channel rounded half up. */
typedef enum ArgandDepositTileColor { ARGAND_DEPOSIT_TILE_FIRST, ARGAND_DEPOSIT_TILE_MASS_MEAN } ArgandDepositTileColor;

typedef struct ArgandDepositRules {
    uint32_t max_individual, max_tiles;
    ArgandDepositOverflow overflow;
    ArgandTimeUs retention_us, fade_us;
    double normal_agreement;
    ArgandDepositTileColor tile_color;
} ArgandDepositRules;

/* One deposit. id, group, key, kind, user and particle are the caller's:
 * the particle is the settled state that re-emission copies. Zero mass
 * counts one. */
typedef struct ArgandDeposit {
    uint64_t id;
    uint32_t surface, group;
    int64_t key[4];                /* Tiles merge equal keys: a triangle, a floor cell. */
    uint64_t kind;                 /* Tiles merge only equal kinds. */
    ArgandVec3 position, normal;
    double size, angle, mass;
    ArgandRgba color;
    uint64_t user;
    ArgandParticleState particle;
    ArgandTimeUs at_us;            /* Set by the store. */
} ArgandDeposit;

/* What a newly opened tile looks like: three vertices are a triangle, four
 * a quad drawn as (0, 1, 2) and (0, 2, 3). */
typedef struct ArgandDepositShape {
    ArgandVec3 vertices[4];
    uint32_t vertex_count;
    ArgandRgba color;
    uint64_t user;
} ArgandDepositShape;

typedef struct ArgandDepositTile {
    uint32_t surface, group;
    int64_t key[4];
    uint64_t kind;
    ArgandVec3 normal;
    ArgandDepositShape shape;      /* color follows the surface's tile_color. */
    uint32_t count;                /* Deposits held. */
    double mass;
    uint64_t released;              /* Deposits taken out so far: the next release's index. */
    ArgandTimeUs opened_us, at_us;  /* at_us: opened or last merged. */
    ArgandDeposit first;            /* The deposit that opened it. */
} ArgandDepositTile;

typedef enum ArgandDepositOutcome {
    ARGAND_DEPOSIT_STORED, ARGAND_DEPOSIT_MERGED, ARGAND_DEPOSIT_TILED, ARGAND_DEPOSIT_REJECTED
} ArgandDepositOutcome;

/* Zero capacities select 512 deposits and 256 tiles, at most max_capacity
 * each (zero: ARGAND_DEPOSIT_MAX); past it is OUT_OF_RANGE. Both are held
 * from creation. expired, when set, sees each entry that retention
 * removes, before it is removed: deposit or tile is NULL. An error from it
 * stops argand_deposits_advance with the entries checked so far removed. */
typedef struct ArgandDepositsOptions {
    uint32_t capacity, tile_capacity;
    ArgandResult (*expired)(void *user, size_t slot, const ArgandDeposit *deposit, const ArgandDepositTile *tile);
    void *user;
    uint32_t max_capacity;
} ArgandDepositsOptions;

ArgandResult argand_deposits_create(const ArgandAllocator *allocator, const ArgandDepositsOptions *options, ArgandDeposits **out);
void argand_deposits_destroy(ArgandDeposits *deposits);
ArgandResult argand_deposits_set_rules(ArgandDeposits *deposits, uint32_t surface, const ArgandDepositRules *rules);
ArgandResult argand_deposits_rules(const ArgandDeposits *deposits, uint32_t surface, ArgandDepositRules *out);
/* Deposit at now. shape describes a tile that this deposit opens; NULL is
 * a zero shape. slot receives the deposit's or tile's slot; it may be NULL. */
ArgandResult argand_deposits_add(ArgandDeposits *deposits, const ArgandDeposit *deposit, const ArgandDepositShape *shape, ArgandTimeUs now,
                                 ArgandDepositOutcome *outcome, size_t *slot);
/* Remove the entries whose retention has run out by now, deposits then
 * tiles, each in slot order. */
ArgandResult argand_deposits_advance(ArgandDeposits *deposits, ArgandTimeUs now);
ArgandResult argand_deposits_capacity(const ArgandDeposits *deposits, size_t *capacity, size_t *tile_capacity);
/* Held deposits and tiles of one surface. */
ArgandResult argand_deposits_count(const ArgandDeposits *deposits, uint32_t surface, size_t *held, size_t *tiles);
/* Slots in order; an empty slot writes only used=false. */
ArgandResult argand_deposits_get(const ArgandDeposits *deposits, size_t slot, bool *used, ArgandDeposit *out);
ArgandResult argand_deposits_tile(const ArgandDeposits *deposits, size_t slot, bool *used, ArgandDepositTile *out);
/* Free a deposit's slot (a deposit lifted back into the air). */
ArgandResult argand_deposits_remove(ArgandDeposits *deposits, size_t slot);
/* Take count deposits out of a tile: its count and mass shrink by count
 * shares, released grows by count, and the slot is freed at zero.
 * OUT_OF_RANGE for an empty slot or more than it holds. */
ArgandResult argand_deposits_take(ArgandDeposits *deposits, size_t tile_slot, uint32_t count);
/* Replace a slot wholesale, for restoring a capture; used=false empties it.
 * A tile's mean color restarts from its color and mass. */
ArgandResult argand_deposits_put(ArgandDeposits *deposits, size_t slot, bool used, const ArgandDeposit *deposit);
ArgandResult argand_deposits_put_tile(ArgandDeposits *deposits, size_t slot, bool used, const ArgandDepositTile *tile);
/* Copy every slot and rule; the capacities must be equal. */
ArgandResult argand_deposits_copy(const ArgandDeposits *from, ArgandDeposits *to);
/* Opacity of an entry whose clock reads at_us: 1 without retention or
 * fade, else (retention - age) / fade clamped to 0..1, and 0 once retained
 * time is over. */
ArgandResult argand_deposits_fade(const ArgandDepositRules *rules, ArgandTimeUs at_us, ArgandTimeUs now, double *out);

#ifdef __cplusplus
}
#endif
#endif
