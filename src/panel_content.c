#include <argand/window.h>

#include "controls_internal.h"

typedef struct ContentState {
    ArgandAllocator allocator;
    ArgandPanelContentProvider provider;
} ContentState;
ARGAND_DECLARE_ALIGNMENT(ContentState);

static ArgandResult measure_content(const void *value, ArgandMeasureContext *context,
                                    ArgandConstraints bounds, ArgandCellSize *out)
{
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ContentState *state = value;
    *out = argand_control_fit(state->provider.preferred,bounds);
    return ARGAND_RESULT_OK;
}

static ArgandResult update_content(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    ContentState *state = value;
    return state->provider.update(state->provider.context,info,reply);
}

static ArgandResult paint_content(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const ContentState *state = value;
    return state->provider.paint(state->provider.context,paint,size);
}

static ArgandResult event_content(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    ContentState *state = value;
    return state->provider.event(state->provider.context,context,event,reply);
}

static void dispose_content(void *value)
{
    ContentState *state = value;
    if (state->provider.dispose) state->provider.dispose(state->provider.context);
    const ArgandAllocator allocator = state->allocator;
    argand_release(&allocator,state,sizeof(*state),ARGAND_ALIGNMENT(ContentState));
}

ArgandResult argand_panel_content_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                 const ArgandPanelContentProvider *provider, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree,parent,out);
    if (result != ARGAND_RESULT_OK) return result;
    if (!provider || !provider->paint) return ARGAND_RESULT_INVALID_ARGUMENT;
    tree->busy = true;
    ContentState *state = argand_allocate(&tree->allocator,sizeof(*state),ARGAND_ALIGNMENT(ContentState));
    tree->busy = false;
    if (!state) return ARGAND_RESULT_ALLOCATION_FAILED;
    *state = (ContentState){tree->allocator,*provider};
    const ArgandComponentOps ops = {
        .measure=measure_content,.layout=argand_control_leaf,.update=provider->update ? update_content : NULL,.paint=paint_content,
        .event=provider->event ? event_content : NULL,.dispose=dispose_content
    };
    result = argand_tree_mount(tree,parent,&ops,state,mount,out);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        argand_release(&tree->allocator,state,sizeof(*state),ARGAND_ALIGNMENT(ContentState));
        tree->busy = false;
    }
    return result;
}

/* The provider's shape (update and event present or not) fixes the node's
 * component ops, so a replacement must keep it. A replacement with the same
 * context keeps that context. */
ArgandResult argand_panel_content_set(ArgandTree *tree, ArgandNodeId node, const ArgandPanelContentProvider *provider)
{
    if (!tree || !provider || !provider->paint) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ArgandResult result = argand_node_validate(tree,node);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandNode *n = &tree->nodes[node.slot];
    if (n->ops.measure != measure_content) return ARGAND_RESULT_INVALID_ARGUMENT;
    ContentState *state = n->state;
    if (!state->provider.update != !provider->update || !state->provider.event != !provider->event)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandPanelContentProvider old = state->provider;
    state->provider = *provider;
    if (old.dispose && old.context != provider->context) {
        tree->busy = true;
        old.dispose(old.context);
        tree->busy = false;
    }
    /* The new provider is updated at the next tick, whatever the old one had asked for: from the start if its context is new. */
    if (old.context != provider->context) n->updated = false;
    n->deadline = (ArgandDeadline){.scheduled = true, .at = tree->watermark};
    argand_tree_dirty(tree,ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}
