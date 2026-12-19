/* The deposit store: per-surface caps, merging into tiles by key, group,
 * kind and normal, lowest-free-slot reuse, retention and fade, the expiry
 * hook, mass-weighted tile colors, taking from tiles, and captures. */
#include <argand/deposit.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"deposits consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const ArgandDepositShape triangle = {.vertices={{0,0,0},{1,0,0},{0,0,1}},.vertex_count=3,.color={1,2,3,255}};

static void caps(void)
{
    ArgandDeposits *d = NULL;
    OK(argand_deposits_create(NULL,&(ArgandDepositsOptions){.capacity=4,.tile_capacity=2},&d));
    const ArgandDepositRules rules = {.max_individual=1,.max_tiles=1,.overflow=ARGAND_DEPOSIT_MERGE_TO_TILE,.retention_us=1000,.fade_us=400};
    OK(argand_deposits_set_rules(d,1,&rules));
    ArgandDeposit leaf = {.id=1,.surface=1,.group=7,.key={0},.kind=9,.normal={0,1,0}};
    ArgandDepositOutcome out;
    size_t slot = 99;
    OK(argand_deposits_add(d,&leaf,&triangle,10,&out,&slot));
    CHECK(out == ARGAND_DEPOSIT_STORED && slot == 0);
    leaf.id = 2;
    OK(argand_deposits_add(d,&leaf,&triangle,20,&out,&slot));
    CHECK(out == ARGAND_DEPOSIT_TILED && slot == 0);
    OK(argand_deposits_add(d,&leaf,&triangle,30,&out,&slot));
    CHECK(out == ARGAND_DEPOSIT_MERGED && slot == 0);
    leaf.kind = 3;                     /* Another kind needs another tile, over the cap. */
    OK(argand_deposits_add(d,&leaf,&triangle,40,&out,&slot));
    CHECK(out == ARGAND_DEPOSIT_REJECTED);
    leaf.kind = 9;
    leaf.normal = (ArgandVec3){0,0,1};  /* A normal that disagrees needs another tile too. */
    OK(argand_deposits_add(d,&leaf,&triangle,40,&out,&slot));
    CHECK(out == ARGAND_DEPOSIT_REJECTED);
    leaf.normal = (ArgandVec3){0,1,0};
    leaf.key[0] = 5;                   /* So does another key. */
    OK(argand_deposits_add(d,&leaf,&triangle,40,&out,&slot));
    CHECK(out == ARGAND_DEPOSIT_REJECTED);
    bool used;
    ArgandDepositTile tile;
    OK(argand_deposits_tile(d,0,&used,&tile));
    CHECK(used && tile.count == 2 && tile.mass == 2 && tile.at_us == 30 && tile.opened_us == 20 && tile.group == 7);
    CHECK(tile.shape.vertex_count == 3 && tile.shape.color.blue == 3 && tile.first.id == 2 && tile.first.at_us == 20);
    size_t held, tiles;
    OK(argand_deposits_count(d,1,&held,&tiles));
    CHECK(held == 1 && tiles == 1);
    double fade;
    OK(argand_deposits_fade(&rules,10,710,&fade));
    CHECK(fabs(fade-.75) < 1e-15);
    OK(argand_deposits_fade(&rules,10,1010,&fade));
    CHECK(fade == 0);
    OK(argand_deposits_fade(&(ArgandDepositRules){.retention_us=1000},10,1009,&fade));
    CHECK(fade == 1);
    /* Retention runs from each entry's own clock. */
    OK(argand_deposits_advance(d,1010));
    ArgandDeposit kept;
    OK(argand_deposits_get(d,0,&used,&kept));
    CHECK(!used);
    OK(argand_deposits_tile(d,0,&used,&tile));
    CHECK(used);
    OK(argand_deposits_advance(d,1030));
    OK(argand_deposits_tile(d,0,&used,&tile));
    CHECK(!used);
    /* Zero rules keep nothing. */
    leaf.surface = 2;
    OK(argand_deposits_add(d,&leaf,&triangle,40,&out,&slot));
    CHECK(out == ARGAND_DEPOSIT_REJECTED);
    /* Refusals. */
    CHECK(argand_deposits_set_rules(d,ARGAND_DEPOSIT_SURFACES,&rules) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_deposits_set_rules(d,1,&(ArgandDepositRules){.overflow=(ArgandDepositOverflow)7}) == ARGAND_RESULT_INVALID_ARGUMENT);
    leaf.position.x = NAN;
    CHECK(argand_deposits_add(d,&leaf,&triangle,40,&out,&slot) == ARGAND_RESULT_INVALID_ARGUMENT);
    leaf.position.x = 0;
    CHECK(argand_deposits_add(d,&leaf,&(ArgandDepositShape){.vertex_count=2},40,&out,&slot) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_deposits_get(d,4,&used,&kept) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_deposits_create(NULL,&(ArgandDepositsOptions){.capacity=ARGAND_DEPOSIT_MAX+1},&(ArgandDeposits *){NULL}) ==
          ARGAND_RESULT_OUT_OF_RANGE);
    argand_deposits_destroy(d);
    /* The limit is the store's setting: raised, more is held; lowered, less. */
    ArgandDeposits *raised = NULL;
    CHECK(argand_deposits_create(NULL,&(ArgandDepositsOptions){.capacity=ARGAND_DEPOSIT_MAX+1,.tile_capacity=ARGAND_DEPOSIT_MAX+2,
                                                              .max_capacity=ARGAND_DEPOSIT_MAX+2},&raised) == ARGAND_RESULT_OK);
    CHECK(argand_deposits_capacity(raised,&held,&tiles) == ARGAND_RESULT_OK && held == ARGAND_DEPOSIT_MAX+1 &&
          tiles == ARGAND_DEPOSIT_MAX+2);
    argand_deposits_destroy(raised);
    CHECK(argand_deposits_create(NULL,&(ArgandDepositsOptions){.capacity=3,.max_capacity=2},&(ArgandDeposits *){NULL}) ==
          ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_deposits_create(NULL,&(ArgandDepositsOptions){.max_capacity=2},&(ArgandDeposits *){NULL}) ==
          ARGAND_RESULT_OUT_OF_RANGE);   /* the stock 512 is past it */
}

/* The lowest free slot is reused, so slots (and the owners drawn from them)
 * follow removals; caps count per surface. */
static void slots(void)
{
    ArgandDeposits *d = NULL;
    OK(argand_deposits_create(NULL,&(ArgandDepositsOptions){.capacity=4,.tile_capacity=2},&d));
    OK(argand_deposits_set_rules(d,0,&(ArgandDepositRules){.max_individual=3}));
    OK(argand_deposits_set_rules(d,1,&(ArgandDepositRules){.max_individual=1}));
    ArgandDepositOutcome out;
    size_t slot;
    for (uint64_t i = 0; i < 3; ++i) {
        OK(argand_deposits_add(d,&(ArgandDeposit){.id=i,.surface=0},NULL,0,&out,&slot));
        CHECK(out == ARGAND_DEPOSIT_STORED && slot == i);
    }
    OK(argand_deposits_add(d,&(ArgandDeposit){.id=9,.surface=1},NULL,0,&out,&slot));
    CHECK(out == ARGAND_DEPOSIT_STORED && slot == 3);
    OK(argand_deposits_remove(d,1));
    CHECK(argand_deposits_remove(d,1) == ARGAND_RESULT_OUT_OF_RANGE);
    OK(argand_deposits_add(d,&(ArgandDeposit){.id=10,.surface=1},NULL,0,&out,&slot));
    CHECK(out == ARGAND_DEPOSIT_REJECTED);      /* Surface 1 is at its cap. */
    OK(argand_deposits_add(d,&(ArgandDeposit){.id=11,.surface=0},NULL,0,&out,&slot));
    CHECK(out == ARGAND_DEPOSIT_STORED && slot == 1);
    argand_deposits_destroy(d);
}

typedef struct Expired { int deposits, tiles; size_t last; ArgandResult fail; } Expired;

static ArgandResult expired(void *user, size_t slot, const ArgandDeposit *deposit, const ArgandDepositTile *tile)
{
    Expired *e = user;
    CHECK(!deposit != !tile);
    e->deposits += deposit != NULL;
    e->tiles += tile != NULL;
    e->last = slot;
    return e->fail;
}

/* Piles of cells: every contact merges by cell (no individual deposits),
 * the tile's color is the mass-weighted mean, a hold is the retention, and
 * the expiry hook sees each pile before it goes. */
static void piles(void)
{
    Expired e = {0};
    ArgandDeposits *d = NULL;
    OK(argand_deposits_create(NULL,&(ArgandDepositsOptions){.capacity=2,.tile_capacity=2,.expired=expired,.user=&e},&d));
    OK(argand_deposits_set_rules(d,0,&(ArgandDepositRules){.max_tiles=2,.overflow=ARGAND_DEPOSIT_MERGE_TO_TILE,.retention_us=100,
                                                           .normal_agreement=-2,.tile_color=ARGAND_DEPOSIT_TILE_MASS_MEAN}));
    ArgandDepositOutcome out;
    size_t slot;
    OK(argand_deposits_add(d,&(ArgandDeposit){.key={18,3},.mass=1,.color={10,0,100,255}},NULL,50,&out,&slot));
    CHECK(out == ARGAND_DEPOSIT_TILED && slot == 0);
    OK(argand_deposits_add(d,&(ArgandDeposit){.key={18,3},.mass=3,.color={20,255,0,255},.normal={0,0,1}},NULL,60,&out,&slot));
    CHECK(out == ARGAND_DEPOSIT_MERGED && slot == 0);
    bool used;
    ArgandDepositTile tile;
    OK(argand_deposits_tile(d,0,&used,&tile));
    /* (10 + 60) / 4 = 17.5 -> 18, 765 / 4 = 191.25 -> 191, 100 / 4 = 25. */
    CHECK(used && tile.mass == 4 && tile.count == 2 && tile.shape.color.red == 18 && tile.shape.color.green == 191 &&
          tile.shape.color.blue == 25 && tile.shape.color.alpha == 255);
    OK(argand_deposits_take(d,0,1));
    OK(argand_deposits_tile(d,0,&used,&tile));
    CHECK(used && tile.mass == 2 && tile.count == 1 && tile.released == 1);
    CHECK(argand_deposits_take(d,0,2) == ARGAND_RESULT_OUT_OF_RANGE);
    OK(argand_deposits_advance(d,159));
    CHECK(e.tiles == 0);
    e.fail = ARGAND_RESULT_CALLBACK_FAILED;
    CHECK(argand_deposits_advance(d,160) == ARGAND_RESULT_CALLBACK_FAILED);
    OK(argand_deposits_tile(d,0,&used,&tile));
    CHECK(used && e.tiles == 1);
    e.fail = ARGAND_RESULT_OK;
    OK(argand_deposits_advance(d,160));
    OK(argand_deposits_tile(d,0,&used,&tile));
    CHECK(!used && e.tiles == 2 && e.last == 0 && e.deposits == 0);
    OK(argand_deposits_add(d,&(ArgandDeposit){.key={1}},NULL,200,&out,&slot));
    OK(argand_deposits_take(d,0,1));
    OK(argand_deposits_tile(d,0,&used,&tile));
    CHECK(!used);
    argand_deposits_destroy(d);
}

static void captures(void)
{
    ArgandDeposits *a = NULL, *b = NULL, *c = NULL;
    OK(argand_deposits_create(NULL,&(ArgandDepositsOptions){.capacity=4,.tile_capacity=2},&a));
    OK(argand_deposits_create(NULL,&(ArgandDepositsOptions){.capacity=4,.tile_capacity=2},&b));
    OK(argand_deposits_create(NULL,NULL,&c));
    const ArgandDepositRules rules = {.max_individual=1,.max_tiles=2,.overflow=ARGAND_DEPOSIT_MERGE_TO_TILE,
                                      .tile_color=ARGAND_DEPOSIT_TILE_MASS_MEAN};
    OK(argand_deposits_set_rules(a,3,&rules));
    ArgandDepositOutcome out;
    OK(argand_deposits_add(a,&(ArgandDeposit){.id=1,.surface=3,.size=.5,.color={9,9,9,9}},NULL,5,&out,NULL));
    OK(argand_deposits_add(a,&(ArgandDeposit){.id=2,.surface=3,.normal={0,1,0},.color={100,0,0,255}},&triangle,6,&out,NULL));
    CHECK(argand_deposits_copy(a,c) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(argand_deposits_copy(a,b));
    ArgandDepositRules got;
    OK(argand_deposits_rules(b,3,&got));
    CHECK(!memcmp(&got,&rules,sizeof(got)));
    /* A tile restored slot by slot keeps averaging from its color and mass. */
    bool used;
    ArgandDeposit deposit;
    ArgandDepositTile tile;
    OK(argand_deposits_get(a,0,&used,&deposit));
    OK(argand_deposits_tile(a,0,&used,&tile));
    OK(argand_deposits_set_rules(c,3,&rules));
    OK(argand_deposits_put(c,0,true,&deposit));
    OK(argand_deposits_put_tile(c,1,true,&tile));
    for (ArgandDeposits *s = b; s; s = s == b ? c : NULL) {
        size_t slot;
        OK(argand_deposits_add(s,&(ArgandDeposit){.id=3,.surface=3,.normal={0,1,0},.color={0,0,0,255}},NULL,7,&out,&slot));
        CHECK(out == ARGAND_DEPOSIT_MERGED && slot == (s == b ? 0u : 1u));
        OK(argand_deposits_tile(s,slot,&used,&tile));
        CHECK(tile.count == 2 && tile.shape.color.red == 50 && tile.at_us == 7);
        OK(argand_deposits_get(s,0,&used,&deposit));
        CHECK(used && deposit.id == 1 && deposit.size == .5 && deposit.at_us == 5);
    }
    OK(argand_deposits_put(c,0,false,NULL));
    OK(argand_deposits_get(c,0,&used,&deposit));
    CHECK(!used);
    CHECK(argand_deposits_put_tile(c,1,true,&(ArgandDepositTile){.count=0}) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_deposits_destroy(a);
    argand_deposits_destroy(b);
    argand_deposits_destroy(c);
}

int main(void)
{
    caps();
    slots();
    piles();
    captures();
    puts("deposits consumer ok");
    return 0;
}
