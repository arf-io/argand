#include <argand/controls.h>
#include <argand/layout.h>
#include <argand/popover.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"popover consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};
static ArgandCellSize area = {30,8};

static void publish(ArgandTree *tree)
{
    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,area) == ARGAND_RESULT_OK);
}

static void send(ArgandTree *tree, ArgandEvent event)
{
    const ArgandDispatchPolicy policy = {.traverse_focus=true};
    ArgandDispatchResult result;
    CHECK(argand_tree_dispatch(tree,&event,(ArgandByteView){0},&policy,&result) == ARGAND_RESULT_OK);
}

static void press(ArgandTree *tree, int32_t x, int32_t y)
{
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_POINTER_DOWN,.data.pointer={.id=1,.position={x,y},
        .button=ARGAND_BUTTON_PRIMARY,.pressed=ARGAND_BUTTON_PRIMARY,.has_position=true}});
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_POINTER_UP,.data.pointer={.id=1,.position={x,y},
        .button=ARGAND_BUTTON_PRIMARY,.has_position=true}});
}

static void key(ArgandTree *tree, uint32_t code)
{
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_KEY,.data.key={.key=code,.state=ARGAND_KEY_PRESS}});
}

/* How many intents of `kind` are queued; every intent is dropped. */
static int drain(ArgandTree *tree, uint32_t kind, int *others)
{
    int seen = 0;
    ArgandIntentView intent;
    while (argand_tree_peek_intent(tree,&intent)) {
        if (intent.kind == kind) ++seen;
        else if (others) ++*others;
        argand_tree_pop_intent(tree);
    }
    return seen;
}

static char glyph(const ArgandTree *tree, int32_t x, int32_t y)
{
    ArgandCellView view;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,y},&view) == ARGAND_RESULT_OK);
    return view.glyph.count == 1 ? view.glyph.data[0] : view.glyph.count ? '?' : ' ';
}

static bool same(ArgandNodeId a, ArgandNodeId b) { return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation; }

static ArgandByteView text(const char *s) { return (ArgandByteView){s,strlen(s)}; }

static ArgandPlaced placed(const ArgandTree *tree, ArgandNodeId popover)
{
    ArgandPlaced out;
    CHECK(argand_popover_placed(tree,popover,&out) == ARGAND_RESULT_OK);
    return out;
}

/* A stack over a column of two buttons 10 wide, a on the column's first row and b on its second. */
static ArgandTree *screen(ArgandAlign vertical, ArgandNodeId *stack, ArgandNodeId *a, ArgandNodeId *b)
{
    ArgandTree *tree;
    ArgandNodeId column;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_modal_stack_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true},stack) == ARGAND_RESULT_OK);
    const ArgandBoxLayout rows = {.kind=ARGAND_BOX_LAYOUT_COLUMN,.vertical=vertical,
                                  .fallback={.columns={.min=10,.max=10,.bounded=true},.rows={.min=1,.max=1,.bounded=true}}};
    CHECK(argand_box_layout_mount(tree,*stack,(ArgandMountOptions){.enabled=true},&rows,&column) == ARGAND_RESULT_OK);
    CHECK(argand_button_mount(tree,column,interactive,text("Save"),NULL,a) == ARGAND_RESULT_OK);
    CHECK(argand_button_mount(tree,column,interactive,text("Open"),NULL,b) == ARGAND_RESULT_OK);
    area = (ArgandCellSize){30,8};
    publish(tree);
    return tree;
}

static void placing(void)
{
    ArgandNodeId stack, a, b, pop, yes;
    ArgandTree *tree = screen(ARGAND_ALIGN_START,&stack,&a,&b);
    ArgandPopoverOptions options = {.anchor=a};
    CHECK(argand_popover_push(tree,stack,&options,&pop) == ARGAND_RESULT_OK);
    CHECK(argand_button_mount(tree,pop,interactive,text("Yes"),NULL,&yes) == ARGAND_RESULT_OK);
    publish(tree);
    /* Below a, lined up with its start, at the size the content measures. */
    ArgandPlaced at = placed(tree,pop);
    CHECK(at.side == ARGAND_PLACE_BELOW && at.rect.origin.x == 0 && at.rect.origin.y == 1 && at.rect.size.rows == 1);
    CHECK(!at.moved && !at.smaller && at.rect.size.columns >= 5);
    CHECK(glyph(tree,1,1) == 'Y');
    const uint32_t own = at.rect.size.columns;
    /* Focus moves into it at the publish. */
    CHECK(same(argand_tree_focus(tree),yes));

    /* Above a there is no room: below it is. */
    options.side = ARGAND_PLACE_ABOVE;
    CHECK(argand_popover_set(tree,pop,&options) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(placed(tree,pop).side == ARGAND_PLACE_BELOW);
    /* To the right of b, and as wide as asked, as tall as the content. */
    options = (ArgandPopoverOptions){.anchor=b,.side=ARGAND_PLACE_RIGHT,.size={12,0}};
    CHECK(argand_popover_set(tree,pop,&options) == ARGAND_RESULT_OK);
    publish(tree);
    at = placed(tree,pop);
    CHECK(at.side == ARGAND_PLACE_RIGHT && at.rect.origin.x == 10 && at.rect.origin.y == 1);
    CHECK(at.rect.size.columns == 12 && at.rect.size.rows == 1);
    /* Lined up with b's end: one row, so the same row. */
    options.align = ARGAND_ALIGN_END;
    CHECK(argand_popover_set(tree,pop,&options) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(placed(tree,pop).rect.origin.y == 1);
    /* Beside a point, with no anchor. */
    options = (ArgandPopoverOptions){.at={{20,3},{0,0}}};
    CHECK(argand_popover_set(tree,pop,&options) == ARGAND_RESULT_OK);
    publish(tree);
    at = placed(tree,pop);
    CHECK(at.rect.origin.x == 20 && at.rect.origin.y == 3 && at.rect.size.columns == own);
    /* Too wide for the stack: moved and made smaller to stay inside it. */
    options.size = (ArgandCellSize){40,0};
    CHECK(argand_popover_set(tree,pop,&options) == ARGAND_RESULT_OK);
    publish(tree);
    at = placed(tree,pop);
    CHECK(at.moved && at.smaller && at.rect.origin.x == 0 && at.rect.size.columns == 30);
    argand_tree_destroy(tree);
}

static void following(void)
{
    ArgandNodeId stack, a, b, pop, yes;
    ArgandTree *tree = screen(ARGAND_ALIGN_END,&stack,&a,&b);
    const ArgandPopoverOptions options = {.anchor=a};
    CHECK(argand_popover_push(tree,stack,&options,&pop) == ARGAND_RESULT_OK);
    CHECK(argand_button_mount(tree,pop,interactive,text("Yes"),NULL,&yes) == ARGAND_RESULT_OK);
    publish(tree);
    /* At 8 rows a is on row 6 and the popover below it on row 7. */
    CHECK(placed(tree,pop).rect.origin.y == 7 && glyph(tree,1,7) == 'Y');
    /* At 12 rows a is on row 10: the popover is on row 11 in the publication that moves a. */
    area = (ArgandCellSize){30,12};
    CHECK(argand_tree_publish(tree,area) == ARGAND_RESULT_OK);
    CHECK(placed(tree,pop).rect.origin.y == 11 && glyph(tree,1,11) == 'Y' && glyph(tree,1,7) != 'Y');
    /* An anchor placed nowhere leaves the content nowhere. */
    CHECK(argand_tree_remove(tree,a) == ARGAND_RESULT_OK);
    publish(tree);
    ArgandPlaced out;
    CHECK(argand_popover_placed(tree,pop,&out) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_tree_destroy(tree);
}

static void closing(void)
{
    ArgandNodeId stack, a, b, pop, yes;
    ArgandTree *tree = screen(ARGAND_ALIGN_START,&stack,&a,&b);
    CHECK(argand_tree_set_focus(tree,a) == ARGAND_RESULT_OK);
    publish(tree);
    ArgandPopoverOptions options = {.anchor=a};
    CHECK(argand_popover_push(tree,stack,&options,&pop) == ARGAND_RESULT_OK);
    CHECK(argand_button_mount(tree,pop,interactive,text("Yes"),NULL,&yes) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(same(argand_tree_focus(tree),yes));
    /* Escape asks for it to close. */
    key(tree,ARGAND_KEY_ESCAPE);
    CHECK(drain(tree,ARGAND_INTENT_MODAL_DISMISS,NULL) == 1);
    /* So does a press outside it, which goes no further. */
    int others = 0;
    press(tree,25,6);
    CHECK(drain(tree,ARGAND_INTENT_MODAL_DISMISS,&others) == 1 && others == 0);
    /* A press on the anchor closes it rather than pressing the anchor. */
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_POINTER_DOWN,.data.pointer={.id=1,.position={1,0},
        .button=ARGAND_BUTTON_PRIMARY,.pressed=ARGAND_BUTTON_PRIMARY,.has_position=true}});
    bool down = true;
    CHECK(argand_button_pressed(tree,a,&down) == ARGAND_RESULT_OK && !down);
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_POINTER_UP,.data.pointer={.id=1,.position={1,0},
        .button=ARGAND_BUTTON_PRIMARY,.has_position=true}});
    CHECK(drain(tree,ARGAND_INTENT_MODAL_DISMISS,&others) == 1 && others == 0);
    /* A press inside it is its content's. */
    press(tree,1,1);
    CHECK(drain(tree,ARGAND_INTENT_MODAL_DISMISS,&others) == 0 && others == 1);
    /* With stay, a press outside leaves it open, and Escape still asks. */
    options.stay = true;
    CHECK(argand_popover_set(tree,pop,&options) == ARGAND_RESULT_OK);
    press(tree,25,6);
    CHECK(drain(tree,ARGAND_INTENT_MODAL_DISMISS,NULL) == 0);
    key(tree,ARGAND_KEY_ESCAPE);
    CHECK(drain(tree,ARGAND_INTENT_MODAL_DISMISS,NULL) == 1);
    /* Not dismissible: neither asks. */
    const ArgandModalLayerOptions held = {.dismissible=false};
    options.stay = false;
    CHECK(argand_popover_set(tree,pop,&options) == ARGAND_RESULT_OK);
    CHECK(argand_modal_layer_set(tree,pop,&held) == ARGAND_RESULT_OK);
    press(tree,25,6);
    key(tree,ARGAND_KEY_ESCAPE);
    CHECK(drain(tree,ARGAND_INTENT_MODAL_DISMISS,NULL) == 0);
    /* Its bounds give way to the anchor. */
    publish(tree);
    CHECK(placed(tree,pop).rect.origin.y == 1);
    /* Dismissed, the focus goes back to the anchor. */
    bool removed = false;
    CHECK(argand_modal_dismiss(tree,stack,true,&removed) == ARGAND_RESULT_OK && removed);
    publish(tree);
    CHECK(same(argand_tree_focus(tree),a));
    argand_tree_destroy(tree);
}

static void refusals(void)
{
    ArgandNodeId stack, a, b, pop, plain, inner, late, later;
    ArgandTree *tree = screen(ARGAND_ALIGN_START,&stack,&a,&b);
    ArgandPopoverOptions options = {.anchor=a};
    CHECK(argand_popover_push(NULL,stack,&options,&pop) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_popover_push(tree,stack,NULL,&pop) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_popover_push(tree,stack,&options,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_popover_push(tree,a,&options,&pop) != ARGAND_RESULT_OK);
    options.side = (ArgandPlaceSide)4;
    CHECK(argand_popover_push(tree,stack,&options,&pop) == ARGAND_RESULT_INVALID_ARGUMENT);
    options = (ArgandPopoverOptions){.anchor=a,.align=(ArgandAlign)3};
    CHECK(argand_popover_push(tree,stack,&options,&pop) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* An anchor outside the stack. */
    ArgandTree *other;
    ArgandNodeId elsewhere, x, y;
    other = screen(ARGAND_ALIGN_START,&elsewhere,&x,&y);
    options = (ArgandPopoverOptions){.anchor=x};
    CHECK(argand_popover_push(tree,stack,&options,&pop) != ARGAND_RESULT_OK);
    argand_tree_destroy(other);
    options = (ArgandPopoverOptions){.anchor=stack};
    CHECK(argand_popover_push(tree,stack,&options,&pop) == ARGAND_RESULT_OK);
    CHECK(argand_button_mount(tree,pop,interactive,text("In"),NULL,&inner) == ARGAND_RESULT_OK);
    /* Inside itself, or in a layer above it. */
    options.anchor = inner;
    CHECK(argand_popover_set(tree,pop,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    const ArgandModalLayerOptions layer = {0};
    CHECK(argand_modal_push(tree,stack,&layer,&plain) == ARGAND_RESULT_OK);
    options.anchor = plain;
    CHECK(argand_popover_set(tree,pop,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* Content mounted after it is laid out after it; a direct child of the stack is placed before. */
    const ArgandBoxLayout box = {.kind=ARGAND_BOX_LAYOUT_STACK};
    CHECK(argand_box_layout_mount(tree,stack,(ArgandMountOptions){.enabled=true},&box,&late) == ARGAND_RESULT_OK);
    CHECK(argand_button_mount(tree,late,interactive,text("Late"),NULL,&later) == ARGAND_RESULT_OK);
    options.anchor = later;
    CHECK(argand_popover_set(tree,pop,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.anchor = late;
    CHECK(argand_popover_set(tree,pop,&options) == ARGAND_RESULT_OK);
    /* A pushed popover anchors to anything beneath it. */
    ArgandNodeId top;
    options.anchor = later;
    CHECK(argand_popover_push(tree,stack,&options,&top) == ARGAND_RESULT_OK);
    /* A plain layer is not a popover. */
    ArgandPlaced out;
    CHECK(argand_popover_set(tree,plain,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_popover_placed(tree,plain,&out) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_popover_set(NULL,pop,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_popover_set(tree,pop,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_popover_placed(NULL,pop,&out) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_popover_placed(tree,pop,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* Not yet published: placed nowhere. */
    CHECK(argand_popover_placed(tree,top,&out) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_tree_destroy(tree);
}

static void release(void *context, void *address, size_t count, size_t alignment)
{
    (void)context; (void)count; (void)alignment;
    free(address);
}

static void *allocate(void *left, size_t count, size_t alignment)
{
    (void)alignment;
    long *n = left;
    return (*n)-- == 0 ? NULL : malloc(count);
}

static void refused_allocations(void)
{
    for (long fail = 0;; ++fail) {
        long left = -1;
        const ArgandAllocator allocator = {.context=&left,.allocate=allocate,.release=release};
        ArgandTree *tree;
        ArgandNodeId stack, a, pop;
        CHECK(argand_tree_create(&allocator,&tree) == ARGAND_RESULT_OK);
        CHECK(argand_modal_stack_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true},&stack) == ARGAND_RESULT_OK);
        CHECK(argand_button_mount(tree,stack,interactive,text("Save"),NULL,&a) == ARGAND_RESULT_OK);
        const ArgandPopoverOptions options = {.anchor=a};
        left = fail;
        const ArgandResult r = argand_popover_push(tree,stack,&options,&pop);
        left = -1;
        CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_ALLOCATION_FAILED);
        size_t depth = 9;
        CHECK(argand_modal_depth(tree,stack,&depth) == ARGAND_RESULT_OK && depth == (r == ARGAND_RESULT_OK));
        argand_tree_destroy(tree);
        if (r == ARGAND_RESULT_OK) break;
        CHECK(fail < 1000);
    }
}

int main(void)
{
    placing();
    following();
    closing();
    refusals();
    refused_allocations();
    puts("popover: ok");
    return EXIT_SUCCESS;
}
