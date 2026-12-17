/* The damage of a publish, read through <argand/damage.h>: what each kind of publish says it changed, and that the
 * frame agrees: with partial damage every cell outside the rectangles is the cell the generation before showed. */
#include <argand/damage.h>
#include <argand/layout.h>
#include <argand/paint.h>

#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "damage line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

enum { LEAVES = 3, WIDE = 4, COLUMNS = LEAVES * WIDE, ROWS = 2, CELLS = COLUMNS * ROWS };

typedef struct Leaf {
    ArgandTree *tree;
    char letter;
    bool fail;
    ArgandResult during;        /* What a damage read answers while the tree paints. */
} Leaf;

static ArgandResult measure(const void *state, ArgandMeasureContext *context, ArgandConstraints limits, ArgandCellSize *out)
{
    (void)state;
    (void)context;
    (void)limits;
    *out = (ArgandCellSize){WIDE, 1};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)state;
    (void)context;
    (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *state, ArgandPaintContext *context, ArgandCellSize size)
{
    Leaf *leaf = (Leaf *)state;
    ArgandDamageView ignored;
    leaf->during = argand_tree_damage(leaf->tree, &ignored);
    if (leaf->fail) return ARGAND_RESULT_CALLBACK_FAILED;
    const ArgandRgba ground = {(uint8_t)(leaf->letter * 3), 40, 60, 255};
    const ArgandResult filled = argand_paint_fill(context, (ArgandCellRect){{0, 0}, size}, ground);
    if (filled != ARGAND_RESULT_OK) return filled;
    const ArgandCellStyle ink = {.foreground = {250, 250, 250, 255}, .background = ground};
    return argand_paint_glyph(context, (ArgandCellPoint){0, 0}, (ArgandByteView){&leaf->letter, 1}, 1, ink);
}

/* The frame's cells, to compare with the next generation's. */
static int copy(const ArgandTree *tree, ArgandCellView *out, char glyphs[CELLS][8])
{
    const ArgandFrame *frame = argand_tree_frame(tree);
    for (int i = 0; i < CELLS; ++i) {
        if (argand_frame_cell(frame, (ArgandCellPoint){i % COLUMNS, i / COLUMNS}, &out[i]) != ARGAND_RESULT_OK) return 0;
        memset(glyphs[i], 0, 8);
        /* A cell without a glyph may have no bytes to point at: nothing is copied from it. */
        if (out[i].glyph.count) memcpy(glyphs[i], out[i].glyph.data, out[i].glyph.count < 8 ? out[i].glyph.count : 7);
        out[i].glyph.data = glyphs[i];
    }
    return 1;
}

static bool same(const ArgandCellView *a, const ArgandCellView *b)
{
    return a->glyph.count == b->glyph.count && (!a->glyph.count || !memcmp(a->glyph.data, b->glyph.data, a->glyph.count)) &&
           !memcmp(&a->style, &b->style, sizeof a->style) && a->owner == b->owner && a->glyph_columns == b->glyph_columns &&
           a->lead.x == b->lead.x && a->lead.y == b->lead.y;
}

static bool inside(ArgandCellRect r, int x, int y)
{
    return x >= r.origin.x && y >= r.origin.y && x < r.origin.x + (int)r.size.columns && y < r.origin.y + (int)r.size.rows;
}

/* Every cell outside the rectangles is the one before; returns how many changed inside them. */
static int changed_inside(const ArgandTree *tree, const ArgandCellView *before, const ArgandDamageView *damage, int *outside)
{
    ArgandCellView now[CELLS];
    char glyphs[CELLS][8];
    if (!copy(tree, now, glyphs)) return -1;
    int changed = 0;
    *outside = 0;
    for (int i = 0; i < CELLS; ++i) {
        bool in = false;
        for (size_t r = 0; r < damage->count; ++r) in = in || inside(damage->rects[r], i % COLUMNS, i / COLUMNS);
        if (same(&before[i], &now[i])) continue;
        if (in) ++changed;
        else ++*outside;
    }
    return changed;
}

int main(void)
{
    ArgandTree *tree;
    OK(argand_tree_create(NULL, &tree));
    ArgandDamageView damage;

    /* Before the first publish: nothing shown, so everything is to be drawn. */
    OK(argand_tree_damage(tree, &damage));
    CHECK(damage.generation == 0 && damage.reason == ARGAND_DAMAGE_FIRST && !damage.count && !damage.rects);
    CHECK(argand_tree_damage(NULL, &damage) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_damage(tree, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);

    ArgandNodeId row;
    const ArgandBoxLayout across = {.kind = ARGAND_BOX_LAYOUT_ROW};
    OK(argand_box_layout_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &across, &row));
    Leaf leaves[LEAVES] = {{tree, 'a', false, 0}, {tree, 'b', false, 0}, {tree, 'c', false, 0}};
    ArgandNodeId nodes[LEAVES];
    const ArgandComponentOps ops = {.measure = measure, .layout = layout, .paint = paint};
    for (int i = 0; i < LEAVES; ++i) OK(argand_tree_mount(tree, row, &ops, &leaves[i], (ArgandMountOptions){.enabled = true}, &nodes[i]));

    const ArgandCellSize size = {COLUMNS, ROWS};
    OK(argand_tree_publish(tree, size));
    OK(argand_tree_damage(tree, &damage));
    CHECK(damage.generation == 1 && damage.reason == ARGAND_DAMAGE_FIRST && !damage.count);
    CHECK(leaves[0].during == ARGAND_RESULT_WRONG_PHASE);   /* a read while the tree paints is refused */

    /* One leaf repainted: partial damage, its cells alone. */
    ArgandCellView before[CELLS];
    char glyphs[CELLS][8];
    CHECK(copy(tree, before, glyphs));
    leaves[1].letter = 'B';
    OK(argand_tree_invalidate(tree, nodes[1], ARGAND_INVALIDATE_PAINT));
    OK(argand_tree_publish(tree, size));
    OK(argand_tree_damage(tree, &damage));
    CHECK(damage.generation == 2 && damage.reason == ARGAND_DAMAGE_PARTIAL && damage.count == 1 && damage.rects);
    CHECK(damage.rects[0].origin.x == WIDE && damage.rects[0].origin.y == 0 && damage.rects[0].size.columns == WIDE &&
          damage.rects[0].size.rows == 1);
    int outside = 0;
    CHECK(changed_inside(tree, before, &damage, &outside) > 0 && outside == 0);

    /* Two leaves: two rectangles that do not overlap, and nothing changed outside them. */
    CHECK(copy(tree, before, glyphs));
    leaves[0].letter = 'A';
    leaves[2].letter = 'C';
    OK(argand_tree_invalidate(tree, nodes[0], ARGAND_INVALIDATE_PAINT));
    OK(argand_tree_invalidate(tree, nodes[2], ARGAND_INVALIDATE_PAINT));
    OK(argand_tree_publish(tree, size));
    OK(argand_tree_damage(tree, &damage));
    CHECK(damage.generation == 3 && damage.reason == ARGAND_DAMAGE_PARTIAL && damage.count == 2);
    for (int x = 0; x < COLUMNS; ++x)
        CHECK(!(inside(damage.rects[0], x, 0) && inside(damage.rects[1], x, 0)));
    CHECK(changed_inside(tree, before, &damage, &outside) > 0 && outside == 0);

    /* A failed publish leaves the damage of the last one that succeeded. */
    leaves[1].fail = true;
    OK(argand_tree_invalidate(tree, nodes[1], ARGAND_INVALIDATE_PAINT));
    CHECK(argand_tree_publish(tree, size) == ARGAND_RESULT_CALLBACK_FAILED);
    OK(argand_tree_damage(tree, &damage));
    CHECK(damage.generation == 3 && damage.reason == ARGAND_DAMAGE_PARTIAL && damage.count == 2);
    leaves[1].fail = false;
    OK(argand_tree_publish(tree, size));
    OK(argand_tree_damage(tree, &damage));
    CHECK(damage.generation == 4);

    /* Nothing invalidated, a publish asked for all the same: the whole frame, and why. */
    OK(argand_tree_publish(tree, size));
    OK(argand_tree_damage(tree, &damage));
    CHECK(damage.generation == 5 && damage.reason == ARGAND_DAMAGE_EXPLICIT && !damage.count && !damage.rects);

    /* Another size; a layout invalidation. */
    OK(argand_tree_publish(tree, (ArgandCellSize){COLUMNS + 2, ROWS}));
    OK(argand_tree_damage(tree, &damage));
    CHECK(damage.generation == 6 && damage.reason == ARGAND_DAMAGE_RESIZE);
    OK(argand_tree_invalidate(tree, row, ARGAND_INVALIDATE_LAYOUT));
    OK(argand_tree_publish(tree, (ArgandCellSize){COLUMNS + 2, ROWS}));
    OK(argand_tree_damage(tree, &damage));
    CHECK(damage.generation == 7 && damage.reason == ARGAND_DAMAGE_LAYOUT && !damage.count);

    /* The names. */
    CHECK(!strcmp(argand_damage_reason_name(ARGAND_DAMAGE_PARTIAL), "partial"));
    CHECK(!strcmp(argand_damage_reason_name(ARGAND_DAMAGE_POST_PROCESS), "post-process"));
    CHECK(!strcmp(argand_damage_reason_name(ARGAND_DAMAGE_GAP), "gap"));
    CHECK(!argand_damage_reason_name((ArgandDamageReason)(ARGAND_DAMAGE_GAP + 1)));
    CHECK(!argand_damage_reason_name((ArgandDamageReason)-1));

    argand_tree_destroy(tree);
    printf("damage: first, partial with one and two rectangles that the frame agrees with, kept after a failed "
           "publish, explicit, resize and layout; names for every reason\n");
    return 0;
}
