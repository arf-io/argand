#ifndef ARGAND_MODAL_H
#define ARGAND_MODAL_H

#include <argand/component.h>
#include <argand/shade.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The stock limit of a stack's layers, which a zero max_layers selects. */
enum { ARGAND_MODAL_MAX_LAYERS = 8 };
/* Emitted by the top layer when Escape asks a dismissible layer to close.
 * The host answers with argand_modal_dismiss. */
enum { ARGAND_INTENT_MODAL_DISMISS = 0x4e4d0001 };

typedef struct ArgandModalLayerOptions {
    ArgandCellRect bounds;         /* Stack-local content rectangle; zero size fills the stack. */
    bool dismissible;
    ArgandCellShade backdrop;      /* Drawn over everything beneath the layer, e.g. a dim; NULL leaves it. */
    void *backdrop_context;        /* Borrowed while the layer is mounted. */
} ArgandModalLayerOptions;

/* A modal stack. Children mounted directly on it are the base content and
 * fill it. Each pushed layer covers the whole stack above everything
 * beneath it: it paints its backdrop there, captures every pointer event
 * outside its content, and turns Escape into ARGAND_INTENT_MODAL_DISMISS when
 * dismissible. Content is mounted as children of the returned layer and
 * placed at the layer's bounds. The top layer is a focus scope: Tab
 * traversal stays inside it, focus moves into it when the tree publishes,
 * and removing it, by dismissal or argand_tree_remove, restores the focus held
 * when it was pushed. */
ArgandResult argand_modal_stack_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, ArgandNodeId *out);
/* The most layers the stack takes; zero restores ARGAND_MODAL_MAX_LAYERS. A
 * limit below the layers there now refuses only the next push. */
ArgandResult argand_modal_stack_set_max_layers(ArgandTree *tree, ArgandNodeId stack, uint32_t max_layers);
/* Push a layer, remembering the focus held now. Past the stack's limit it is
 * OUT_OF_RANGE. */
ArgandResult argand_modal_push(ArgandTree *tree, ArgandNodeId stack, const ArgandModalLayerOptions *layer, ArgandNodeId *out);
/* Replace a pushed layer's bounds, dismissibility and backdrop in place. */
ArgandResult argand_modal_layer_set(ArgandTree *tree, ArgandNodeId layer, const ArgandModalLayerOptions *options);
/* Remove the top layer if it is dismissible, or regardless when forced,
 * and restore the focus remembered at its push when that node is still
 * mounted. *removed reports whether a layer was removed. */
ArgandResult argand_modal_dismiss(ArgandTree *tree, ArgandNodeId stack, bool force, bool *removed);
ArgandResult argand_modal_clear(ArgandTree *tree, ArgandNodeId stack);
ArgandResult argand_modal_depth(const ArgandTree *tree, ArgandNodeId stack, size_t *out);
/* The top layer, or a zero id when the stack is empty. */
ArgandResult argand_modal_top(const ArgandTree *tree, ArgandNodeId stack, ArgandNodeId *out);
/* Move focus into the top layer now, when it is outside it. The tree does
 * this itself on every publish; this is for a host that cannot wait. */
ArgandResult argand_modal_settle(ArgandTree *tree, ArgandNodeId stack);

#ifdef __cplusplus
}
#endif
#endif
