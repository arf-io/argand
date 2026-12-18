#include <argand/modal.h>
#include <argand/widgets.h>
#include <argand/layout.h>
#include <argand/window.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"modal consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

#define RGB(v) ((ArgandRgba){(uint8_t)((v) >> 16), (uint8_t)((v) >> 8), (uint8_t)(v), 255})

typedef struct Probe { int pointer, keys, gains, losses; ArgandRgba fill; } Probe;

static ArgandResult probe_paint(const void *context, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const Probe *p = context;
    return argand_paint_fill(paint,(ArgandCellRect){{0,0},assigned},p->fill);
}

static ArgandResult probe_event(void *context, ArgandEventContext *event_context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Probe *p = context;
    if (event->kind == ARGAND_EVENT_FOCUS_GAIN) p->gains++;
    if (event->kind == ARGAND_EVENT_FOCUS_LOSS) p->losses++;
    if (argand_event_phase(event_context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) p->pointer++;
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.key == 'x') { p->keys++; reply->consume = true; }
    return ARGAND_RESULT_OK;
}

static ArgandNodeId mount_probe(ArgandTree *tree, ArgandNodeId parent, Probe *probe)
{
    const ArgandPanelContentProvider provider = {.context=probe,.preferred={1,1},.paint=probe_paint,.event=probe_event};
    ArgandNodeId out;
    CHECK(argand_panel_content_mount(tree,parent,(ArgandMountOptions){.enabled=true,.focusable=true,.hit_testable=true},&provider,&out) == ARGAND_RESULT_OK);
    return out;
}

static ArgandResult dim(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    (void)context; (void)keep;
    const ArgandRgba b = sample->below.style.background;
    out->style.background = (ArgandRgba){(uint8_t)(b.red/2),(uint8_t)(b.green/2),(uint8_t)(b.blue/2),255};
    return ARGAND_RESULT_OK;
}

static void publish(ArgandTree *tree)
{
    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){10,6}) == ARGAND_RESULT_OK);
}

static ArgandDispatchResult send(ArgandTree *tree, ArgandEvent event)
{
    const ArgandDispatchPolicy policy = {.traverse_focus=true};
    ArgandDispatchResult result;
    const ArgandResult r = argand_tree_dispatch(tree,&event,(ArgandByteView){0},&policy,&result);
    if (r != ARGAND_RESULT_OK) fprintf(stderr,"dispatch %d kind %d\n",(int)r,(int)event.kind);
    CHECK(r == ARGAND_RESULT_OK);
    return result;
}

static ArgandEvent pointer(int32_t x, int32_t y)
{
    return (ArgandEvent){.kind=ARGAND_EVENT_POINTER_DOWN,.data.pointer={.id=1,.position={x,y},.button=ARGAND_BUTTON_PRIMARY,
                                                                 .pressed=ARGAND_BUTTON_PRIMARY,.has_position=true}};
}

/* Press and release; report the press. */
static ArgandDispatchResult click(ArgandTree *tree, int32_t x, int32_t y)
{
    const ArgandDispatchResult down = send(tree,pointer(x,y));
    ArgandEvent up = pointer(x,y);
    up.kind = ARGAND_EVENT_POINTER_UP;
    up.data.pointer.pressed = 0;
    send(tree,up);
    return down;
}

static ArgandEvent key(uint32_t k)
{
    return (ArgandEvent){.kind=ARGAND_EVENT_KEY,.data.key={.key=k,.modifiers=0,.state=ARGAND_KEY_PRESS}};
}

static ArgandCellView at(const ArgandTree *tree, int32_t x, int32_t y)
{
    ArgandCellView view;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,y},&view) == ARGAND_RESULT_OK);
    return view;
}

int main(void)
{
    ArgandTree *tree;
    ArgandNodeId stack, base, layer, content;
    Probe under = {.fill=RGB(0x806040u)}, over = {.fill=RGB(0x203040u)};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_modal_stack_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=true},&stack) == ARGAND_RESULT_OK);
    base = mount_probe(tree,stack,&under);
    publish(tree);
    CHECK(argand_tree_set_focus(tree,base) == ARGAND_RESULT_OK);
    CHECK(click(tree,0,0).target.slot == base.slot && under.pointer == 1);

    const ArgandModalLayerOptions options = {.bounds={{2,1},{6,3}},.dismissible=true,.backdrop=dim};
    CHECK(argand_modal_push(tree,stack,&options,&layer) == ARGAND_RESULT_OK);
    content = mount_probe(tree,layer,&over);
    const int base_losses = under.losses;
    publish(tree);
    /* Publishing moves focus into the layer, to its first focusable content,
     * and says so: the base loses focus and the content gains it. */
    CHECK(under.losses == base_losses + 1 && over.gains == 1);
    ArgandNodeId focus = argand_tree_focus(tree);
    CHECK(focus.slot == content.slot && focus.generation == content.generation);
    CHECK(argand_modal_settle(tree,stack) == ARGAND_RESULT_OK && argand_tree_focus(tree).slot == content.slot);

    /* The backdrop dims what is beneath; the content draws at the bounds. */
    CHECK(at(tree,0,0).style.background.red == 0x40 && at(tree,0,0).style.background.green == 0x30);
    CHECK(at(tree,2,1).style.background.red == 0x20 && at(tree,7,3).style.background.red == 0x20);
    CHECK(at(tree,8,3).style.background.red == 0x40);

    /* Pointer input beneath the layer is captured; its content still receives. */
    const ArgandDispatchResult outside = click(tree,0,0);
    CHECK(outside.consumed && under.pointer == 1);
    CHECK(click(tree,3,2).target.slot == content.slot && over.pointer == 1);

    /* Tab cycles inside the layer and never reaches the base. */
    for (int i = 0; i < 4; ++i) {
        send(tree,key(ARGAND_KEY_TAB));
        focus = argand_tree_focus(tree);
        CHECK(focus.slot == layer.slot || focus.slot == content.slot);
    }
    ArgandEvent back = key(ARGAND_KEY_TAB);
    back.data.key.modifiers = ARGAND_MOD_SHIFT;
    send(tree,back);
    CHECK(argand_tree_focus(tree).slot != base.slot);
    /* Focus set outside the layer returns to it at the next publish. */
    CHECK(argand_tree_set_focus(tree,base) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(argand_tree_focus(tree).slot == content.slot);
    CHECK(send(tree,key(ARGAND_KEY_ESCAPE)).consumed);
    ArgandIntentView intent;
    CHECK(argand_tree_peek_intent(tree,&intent) && intent.kind == ARGAND_INTENT_MODAL_DISMISS);
    argand_tree_pop_intent(tree);

    /* A nondismissible layer stays unless forced. */
    ArgandNodeId sticky;
    const ArgandModalLayerOptions fixed = {.dismissible=false};
    CHECK(argand_modal_push(tree,stack,&fixed,&sticky) == ARGAND_RESULT_OK);
    size_t depth;
    CHECK(argand_modal_depth(tree,stack,&depth) == ARGAND_RESULT_OK && depth == 2);
    bool removed;
    CHECK(argand_modal_dismiss(tree,stack,false,&removed) == ARGAND_RESULT_OK && !removed);
    publish(tree);
    CHECK(send(tree,key(ARGAND_KEY_ESCAPE)).consumed == false || !argand_tree_peek_intent(tree,&intent));
    CHECK(argand_modal_dismiss(tree,stack,true,&removed) == ARGAND_RESULT_OK && removed);
    ArgandNodeId top;
    CHECK(argand_modal_top(tree,stack,&top) == ARGAND_RESULT_OK && top.slot == layer.slot);

    /* Dismissing the last layer restores the focus held at its push. */
    CHECK(argand_modal_dismiss(tree,stack,false,&removed) == ARGAND_RESULT_OK && removed);
    focus = argand_tree_focus(tree);
    CHECK(focus.slot == base.slot && focus.generation == base.generation);
    publish(tree);
    CHECK(at(tree,0,0).style.background.red == 0x80);
    CHECK(click(tree,0,0).target.slot == base.slot && under.pointer == 2);

    /* Nested layers, removed with argand_tree_remove: each restores its own focus. */
    ArgandNodeId outer, inner, outer_content, inner_content;
    Probe a = {.fill=RGB(0x101010u)}, b = {.fill=RGB(0x202020u)};
    const ArgandModalLayerOptions boxed = {.bounds={{1,1},{4,2}},.dismissible=true};
    CHECK(argand_modal_push(tree,stack,&boxed,&outer) == ARGAND_RESULT_OK);
    outer_content = mount_probe(tree,outer,&a);
    publish(tree);
    CHECK(argand_tree_focus(tree).slot == outer_content.slot);
    CHECK(argand_modal_push(tree,stack,&boxed,&inner) == ARGAND_RESULT_OK);
    inner_content = mount_probe(tree,inner,&b);
    publish(tree);
    CHECK(argand_tree_focus(tree).slot == inner_content.slot);
    send(tree,key(ARGAND_KEY_TAB));
    CHECK(argand_tree_focus(tree).slot == inner.slot || argand_tree_focus(tree).slot == inner_content.slot);
    CHECK(argand_tree_remove(tree,inner) == ARGAND_RESULT_OK);
    CHECK(argand_tree_focus(tree).slot == outer_content.slot);
    publish(tree);
    CHECK(argand_modal_depth(tree,stack,&depth) == ARGAND_RESULT_OK && depth == 1);
    CHECK(argand_tree_remove(tree,outer) == ARGAND_RESULT_OK);
    CHECK(argand_tree_focus(tree).slot == base.slot);
    publish(tree);
    CHECK(argand_tree_focus(tree).slot == base.slot);

    /* An outer layer with two focusables, focus on the second; removing an
     * inner layer outright returns focus to it, with notification. */
    ArgandNodeId shelf, first, second, top_layer, top_content;
    Probe f1 = {.fill=RGB(0x111111u)}, f2 = {.fill=RGB(0x222222u)}, f3 = {.fill=RGB(0x333333u)};
    const ArgandModalLayerOptions wide = {.bounds={{0,0},{10,6}},.dismissible=true};
    CHECK(argand_modal_push(tree,stack,&wide,&shelf) == ARGAND_RESULT_OK);
    ArgandBoxLayout row = {.kind=ARGAND_BOX_LAYOUT_ROW};
    ArgandNodeId box;
    CHECK(argand_box_layout_mount(tree,shelf,(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&row,&box) == ARGAND_RESULT_OK);
    first = mount_probe(tree,box,&f1);
    second = mount_probe(tree,box,&f2);
    publish(tree);
    CHECK(argand_tree_focus(tree).slot == first.slot);
    CHECK(argand_tree_set_focus(tree,second) == ARGAND_RESULT_OK);
    CHECK(argand_modal_push(tree,stack,&boxed,&top_layer) == ARGAND_RESULT_OK);
    top_content = mount_probe(tree,top_layer,&f3);
    publish(tree);
    CHECK(argand_tree_focus(tree).slot == top_content.slot && f2.losses == 1 && f3.gains == 1);
    CHECK(argand_tree_remove(tree,top_layer) == ARGAND_RESULT_OK);
    focus = argand_tree_focus(tree);
    CHECK(focus.slot == second.slot && focus.generation == second.generation);
    CHECK(f2.gains == 2);
    publish(tree);
    CHECK(argand_tree_focus(tree).slot == second.slot);
    CHECK(argand_tree_remove(tree,shelf) == ARGAND_RESULT_OK);
    CHECK(argand_tree_focus(tree).slot == base.slot);
    publish(tree);

    /* Eight layers at most; clear removes them all. */
    for (int i = 0; i < ARGAND_MODAL_MAX_LAYERS; ++i) CHECK(argand_modal_push(tree,stack,&fixed,&top) == ARGAND_RESULT_OK);
    CHECK(argand_modal_push(tree,stack,&fixed,&top) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_modal_clear(tree,stack) == ARGAND_RESULT_OK);
    CHECK(argand_modal_depth(tree,stack,&depth) == ARGAND_RESULT_OK && depth == 0);
    /* The limit is the stack's setting: three, then twenty with the first three kept, then back to eight. */
    CHECK(argand_modal_stack_set_max_layers(tree,stack,3) == ARGAND_RESULT_OK);
    for (int i = 0; i < 3; ++i) CHECK(argand_modal_push(tree,stack,&fixed,&top) == ARGAND_RESULT_OK);
    CHECK(argand_modal_push(tree,stack,&fixed,&top) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_modal_stack_set_max_layers(tree,stack,20) == ARGAND_RESULT_OK);
    ArgandNodeId third = top;
    for (int i = 3; i < 20; ++i) CHECK(argand_modal_push(tree,stack,&fixed,&top) == ARGAND_RESULT_OK);
    CHECK(argand_modal_push(tree,stack,&fixed,&top) == ARGAND_RESULT_OUT_OF_RANGE);
    bool gone = false;
    for (int i = 20; i > 3; --i) CHECK(argand_modal_dismiss(tree,stack,true,&gone) == ARGAND_RESULT_OK && gone);
    ArgandNodeId now;
    CHECK(argand_modal_top(tree,stack,&now) == ARGAND_RESULT_OK && now.slot == third.slot && now.generation == third.generation);
    CHECK(argand_modal_stack_set_max_layers(tree,stack,0) == ARGAND_RESULT_OK);
    for (int i = 3; i < ARGAND_MODAL_MAX_LAYERS; ++i) CHECK(argand_modal_push(tree,stack,&fixed,&top) == ARGAND_RESULT_OK);
    CHECK(argand_modal_push(tree,stack,&fixed,&top) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_modal_stack_set_max_layers(tree,base,4) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_modal_clear(tree,stack) == ARGAND_RESULT_OK);
    const ArgandModalLayerOptions bad = {.bounds={{0,0},{4,0}}};
    CHECK(argand_modal_push(tree,stack,&bad,&top) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_modal_push(tree,base,&fixed,&top) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
    puts("modal consumer ok");
    return 0;
}
