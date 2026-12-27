/* What a tree shows through a color map: a second frame that holds the painted one's cells in the map's colors. It
 * borrows the long glyphs of the painted frame, so bringing cells up to date allocates nothing and cannot fail. */
#include <argand/color_map.h>

#include "component_internal.h"
#include "frame_internal.h"

ARGAND_DECLARE_ALIGNMENT(ArgandFrame);
ARGAND_DECLARE_ALIGNMENT(FrameCell);

ArgandResult argand_tree_set_color_map(ArgandTree *tree, const ArgandColorMap *map)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    tree->map = map;
    tree->map_identity = argand_color_map_identity(map);
    /* One that draws a part of itself in the map's colors (the color picker) has to draw it again. */
    if (tree->own_colors && tree->map_identity != tree->published_map) argand_tree_dirty(tree, ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_tree_set_own_colors(ArgandTree *tree, ArgandNodeId id, bool own)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandResult result = argand_node_validate(tree, id);
    if (result != ARGAND_RESULT_OK || tree->nodes[id.slot].own_colors == own) return result;
    tree->nodes[id.slot].own_colors = own;
    if (own) ++tree->own_colors; else --tree->own_colors;
    if (tree->map) argand_tree_dirty(tree, ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

/* Whether a cell's owner keeps its colors. Cells beside each other mostly have one owner, so the last answer is kept. */
typedef struct Owner { ArgandOwnerToken token; bool own; } Owner;
static bool keeps(const ArgandTree *tree, ArgandOwnerToken token, Owner *last)
{
    if (token == last->token) return last->own;
    *last = (Owner){.token = token};
    const uint32_t slot = (uint32_t)token;
    if (!argand_node_live(tree, (ArgandNodeId){.tree = tree, .slot = slot, .generation = (uint32_t)(token >> 32)})) return false;
    for (uint32_t at = slot; at != ARGAND_NO_SLOT && !last->own; at = tree->nodes[at].parent) last->own = tree->nodes[at].own_colors;
    return last->own;
}

static size_t cells_of(const ArgandFrame *frame)
{
    return (size_t)frame->size.columns * frame->size.rows;
}

void argand_tree_view_release(ArgandTree *tree, ArgandFrame *view)
{
    if (!view) return;
    if (view->cells) argand_release(&tree->allocator, view->cells, cells_of(view) * sizeof *view->cells, ARGAND_ALIGNMENT(FrameCell));
    argand_release(&tree->allocator, view, sizeof *view, ARGAND_ALIGNMENT(ArgandFrame));
}

ArgandResult argand_tree_view_ready(ArgandTree *tree, ArgandCellSize size, ArgandFrame **out)
{
    *out = tree->view;
    if (!tree->map || (tree->view && tree->view->size.columns == size.columns && tree->view->size.rows == size.rows)) return ARGAND_RESULT_OK;
    return argand_frame_create(tree->allocator.allocate ? &tree->allocator : NULL, size, out);
}

void argand_tree_view_refresh(ArgandTree *tree, ArgandCellRect rect)
{
    ArgandFrame *view = tree->view;
    const ArgandFrame *painted = tree->committed.frame;
    if (!view || !painted) return;
    Owner glyph = {0}, ground = {0};
    for (uint32_t y = 0; y < rect.size.rows; ++y)
        for (uint32_t x = 0; x < rect.size.columns; ++x) {
            const size_t index = argand_frame_index(painted, (ArgandCellPoint){rect.origin.x + (int32_t)x, rect.origin.y + (int32_t)y});
            FrameCell cell = painted->cells[index];
            if (cell.bytes && !(tree->own_colors && keeps(tree, cell.glyph_owner, &glyph))) {
                cell.foreground = argand_color_map_apply(tree->map, cell.foreground);
                cell.picture = 0; /* All of it, also where a color happens to stay. */
            }
            if (!(tree->own_colors && keeps(tree, cell.background.owner, &ground))) cell.background.color = argand_color_map_apply(tree->map, cell.background.color);
            view->cells[index] = cell;
        }
}

void argand_tree_view_commit(ArgandTree *tree, ArgandFrame *view)
{
    if (!tree->map) {
        argand_tree_view_release(tree, tree->view);
        tree->view = NULL;
    } else {
        if (view != tree->view) argand_tree_view_release(tree, tree->view);
        tree->view = view;
        view->render = &tree->render;
        view->glyphs = tree->committed.frame->glyphs;
        view->links = &tree->links;
        view->pictures = &tree->pictures;
        argand_tree_view_refresh(tree, (ArgandCellRect){{0, 0}, view->size});
    }
    tree->published_map = tree->map_identity;
}
