#include <argand/layout.h>
#include <argand/tooltip.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"tooltip consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};
static const ArgandMountOptions host_mount = {.enabled=true,.hit_testable=true};
static const ArgandCellSize area = {30,6};

static void at(ArgandTree *tree, ArgandTimeUs now)
{
    CHECK(argand_tree_tick(tree,now,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    const ArgandResult r = argand_tree_publish(tree,area);
    if (r != ARGAND_RESULT_OK) fprintf(stderr,"publish at %llu: %d\n",(unsigned long long)now,(int)r);
    CHECK(r == ARGAND_RESULT_OK);
}

static void send(ArgandTree *tree, ArgandEvent event)
{
    const ArgandDispatchPolicy policy = {.traverse_focus=true};
    ArgandDispatchResult result;
    const ArgandResult r = argand_tree_dispatch(tree,&event,(ArgandByteView){0},&policy,&result);
    if (r != ARGAND_RESULT_OK) fprintf(stderr,"event %d at %llu: %d\n",(int)event.kind,(unsigned long long)event.at,(int)r);
    CHECK(r == ARGAND_RESULT_OK);
}

static void move(ArgandTree *tree, int32_t x, int32_t y, ArgandTimeUs when)
{
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_POINTER_MOVE,.at=when,.data.pointer={.id=1,.position={x,y},.has_position=true}});
}

static void press(ArgandTree *tree, int32_t x, int32_t y, ArgandTimeUs when)
{
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_POINTER_DOWN,.at=when,.data.pointer={.id=1,.position={x,y},
        .button=ARGAND_BUTTON_PRIMARY,.pressed=ARGAND_BUTTON_PRIMARY,.has_position=true}});
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_POINTER_UP,.at=when,.data.pointer={.id=1,.position={x,y},
        .button=ARGAND_BUTTON_PRIMARY,.has_position=true}});
}

static void key(ArgandTree *tree, uint32_t code, ArgandTimeUs when)
{
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_KEY,.at=when,.data.key={.key=code,.state=ARGAND_KEY_PRESS}});
}

static char glyph(const ArgandTree *tree, int32_t x, int32_t y)
{
    ArgandCellView view;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,y},&view) == ARGAND_RESULT_OK);
    return view.glyph.count == 1 ? view.glyph.data[0] : view.glyph.count ? '?' : ' ';
}

static bool null(ArgandNodeId a) { return !a.tree; }
static bool same(ArgandNodeId a, ArgandNodeId b) { return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation; }

static ArgandTooltipState state(const ArgandTree *tree, ArgandNodeId host)
{
    ArgandTooltipState out;
    CHECK(argand_tooltips_get(tree,host,&out) == ARGAND_RESULT_OK);
    return out;
}

static ArgandByteView text(const char *s) { return (ArgandByteView){s,strlen(s)}; }

/* A host over a column of two buttons, a on row 0 and b on row 1, each 21 columns. */
static ArgandTree *screen(const ArgandAllocator *allocator, const ArgandTooltipOptions *options, ArgandNodeId *host,
                          ArgandNodeId *a, ArgandNodeId *b)
{
    ArgandTree *tree;
    ArgandNodeId column;
    CHECK(argand_tree_create(allocator,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_tooltips_mount(tree,(ArgandNodeId){0},host_mount,options,host) == ARGAND_RESULT_OK);
    const ArgandBoxLayout rows = {.kind=ARGAND_BOX_LAYOUT_COLUMN,
                                  .fallback={.columns={.min=21,.max=21,.bounded=true},.rows={.min=1,.max=1,.bounded=true}}};
    CHECK(argand_box_layout_mount(tree,*host,(ArgandMountOptions){.enabled=true},&rows,&column) == ARGAND_RESULT_OK);
    CHECK(argand_button_mount(tree,column,interactive,text("Save"),NULL,a) == ARGAND_RESULT_OK);
    CHECK(argand_button_mount(tree,column,interactive,text("Open"),NULL,b) == ARGAND_RESULT_OK);
    at(tree,0);
    return tree;
}

static void hovering(void)
{
    ArgandNodeId host, a, b;
    const ArgandTooltipOptions options = {0};
    ArgandTree *tree = screen(NULL,&options,&host,&a,&b);
    const char under = glyph(tree,1,1);
    CHECK(argand_tooltip_set(tree,host,a,text("Save the file")) == ARGAND_RESULT_OK);
    CHECK(argand_tooltip_set(tree,host,b,text("Open")) == ARGAND_RESULT_OK);
    CHECK(state(tree,host).tips == 2);

    /* Resting on a for the delay shows its tip; there is no room above row 0, so it goes below. */
    move(tree,3,0,1000000);
    at(tree,1000000);
    CHECK(same(state(tree,host).waiting,a) && argand_tree_next_update(tree).at == 1500000);
    at(tree,1499999);
    CHECK(glyph(tree,1,1) == under);
    at(tree,1500000);
    CHECK(same(state(tree,host).showing,a) && glyph(tree,1,1) == 'S' && glyph(tree,13,1) == 'e');
    /* Nothing ticks at rest. */
    CHECK(!argand_tree_next_update(tree).scheduled);

    /* Moving on to b while a tip shows shows b's at once, above it. */
    move(tree,3,1,1600000);
    at(tree,1600000);
    CHECK(same(state(tree,host).showing,b) && glyph(tree,1,0) == 'O' && glyph(tree,1,1) == under);
    /* Moving within b changes nothing; moving off the anchors hides it. */
    move(tree,4,1,1700000);
    at(tree,1700000);
    CHECK(same(state(tree,host).showing,b));
    move(tree,25,4,1800000);
    at(tree,1800000);
    ArgandTooltipState now = state(tree,host);
    CHECK(null(now.showing) && null(now.waiting) && glyph(tree,1,0) != 'O');

    /* Leaving before the delay is over shows nothing. */
    move(tree,3,0,2000000);
    move(tree,25,4,2100000);
    at(tree,2600000);
    CHECK(null(state(tree,host).showing));

    /* A press hides the tip, and the pressed anchor stays quiet until the pointer leaves it. */
    move(tree,3,0,3000000);
    at(tree,3500000);
    CHECK(same(state(tree,host).showing,a));
    press(tree,3,0,3600000);
    at(tree,3600000);
    move(tree,4,0,3700000);
    at(tree,4500000);
    CHECK(null(state(tree,host).showing) && null(state(tree,host).waiting));
    move(tree,25,4,4600000);
    move(tree,4,0,4700000);
    at(tree,5200000);
    CHECK(same(state(tree,host).showing,a));
    /* A drag with a button held over an anchor shows nothing. */
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_POINTER_DOWN,.at=5250000,.data.pointer={.id=1,.position={25,4},
        .button=ARGAND_BUTTON_PRIMARY,.pressed=ARGAND_BUTTON_PRIMARY,.has_position=true}});
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_POINTER_MOVE,.at=5260000,.data.pointer={.id=1,.position={4,0},
        .pressed=ARGAND_BUTTON_PRIMARY,.has_position=true}});
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_POINTER_UP,.at=5270000,.data.pointer={.id=1,.position={4,0},
        .button=ARGAND_BUTTON_PRIMARY,.has_position=true}});
    at(tree,5300000);
    CHECK(null(state(tree,host).showing) && null(state(tree,host).waiting));
    move(tree,25,4,5300000);
    move(tree,3,0,5310000);
    at(tree,5810000);
    CHECK(same(state(tree,host).showing,a));

    /* Escape hides it and is still the focused node's; a key release changes nothing. */
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_KEY,.at=5820000,.data.key={.key=ARGAND_KEY_ESCAPE,.state=ARGAND_KEY_RELEASE}});
    CHECK(same(state(tree,host).showing,a));
    CHECK(argand_tree_set_focus(tree,a) == ARGAND_RESULT_OK);
    at(tree,5850000);
    key(tree,ARGAND_KEY_ESCAPE,5900000);
    at(tree,5900000);
    CHECK(null(state(tree,host).showing));

    /* A key that leaves the focus on an anchor shows its tip after the delay. */
    key(tree,ARGAND_KEY_TAB,6000000);
    at(tree,6000000);
    CHECK(same(argand_tree_focus(tree),b) && same(state(tree,host).waiting,b));
    at(tree,6500000);
    CHECK(same(state(tree,host).showing,b));
    /* A key that moves the focus off it hides it, and starts the wait for the next. */
    key(tree,ARGAND_KEY_TAB,7000000);
    at(tree,7000000);
    CHECK(null(state(tree,host).showing) && same(state(tree,host).waiting,a));

    /* An anchor that is removed loses its tip; a tip taken away is gone. */
    CHECK(argand_tree_remove(tree,b) == ARGAND_RESULT_OK);
    at(tree,7100000);
    CHECK(state(tree,host).tips == 1);
    CHECK(argand_tooltip_set(tree,host,a,(ArgandByteView){0}) == ARGAND_RESULT_OK);
    at(tree,8000000);
    now = state(tree,host);
    CHECK(now.tips == 0 && null(now.waiting) && null(now.showing));
    CHECK(argand_tooltip_set(tree,host,a,(ArgandByteView){0}) == ARGAND_RESULT_OK);
    argand_tree_destroy(tree);
}

static void wrapping(void)
{
    ArgandNodeId host, a, b;
    const ArgandTooltipOptions options = {.width=8,.below=true,.delay_us=10};
    ArgandTree *tree = screen(NULL,&options,&host,&a,&b);
    CHECK(argand_tooltip_set(tree,host,b,text("Open a file from the disk")) == ARGAND_RESULT_OK);
    CHECK(argand_tooltip_set(tree,host,b,text("Open a file")) == ARGAND_RESULT_OK);
    CHECK(state(tree,host).tips == 1);
    move(tree,3,1,100);
    at(tree,100);
    at(tree,110);
    /* Below b, at width 8: "Open a" and "file" on two rows. */
    CHECK(same(state(tree,host).showing,b) && glyph(tree,1,2) == 'O' && glyph(tree,1,3) == 'f');
    const ArgandTooltipOptions wide = {.width=40,.below=true};
    CHECK(argand_tooltips_configure(tree,host,&wide) == ARGAND_RESULT_OK);
    at(tree,200);
    CHECK(glyph(tree,6,2) == 'a' && glyph(tree,8,2) == 'f' && glyph(tree,1,3) != 'f');
    argand_tree_destroy(tree);
}

/* A tip follows its anchor in the publication that moves it, and stays inside a host that shrinks. */
static void following(void)
{
    ArgandTree *tree;
    ArgandNodeId host, column, a, b;
    const ArgandTooltipOptions options = {.below=true,.delay_us=10};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_tooltips_mount(tree,(ArgandNodeId){0},host_mount,&options,&host) == ARGAND_RESULT_OK);
    const ArgandBoxLayout rows = {.kind=ARGAND_BOX_LAYOUT_COLUMN,.vertical=ARGAND_ALIGN_END,
                                  .fallback={.columns={.min=21,.max=21,.bounded=true},.rows={.min=1,.max=1,.bounded=true}}};
    CHECK(argand_box_layout_mount(tree,host,(ArgandMountOptions){.enabled=true},&rows,&column) == ARGAND_RESULT_OK);
    CHECK(argand_button_mount(tree,column,interactive,text("Save"),NULL,&a) == ARGAND_RESULT_OK);
    CHECK(argand_button_mount(tree,column,interactive,text("Open"),NULL,&b) == ARGAND_RESULT_OK);
    CHECK(argand_tooltip_set(tree,host,a,text("Tip")) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){30,6}) == ARGAND_RESULT_OK);
        move(tree,3,4,100);
    CHECK(argand_tree_tick(tree,200,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){30,6}) == ARGAND_RESULT_OK);
    /* At 6 rows Save is on row 4 and its tip below it, on row 5. */
    CHECK(same(state(tree,host).showing,a) && glyph(tree,1,5) == 'T');
    /* Open taken away, the host keeps its size and Save moves down to row 5: its tip is above it, on row 4, in the
     * publication that moves it. */
    CHECK(argand_tree_remove(tree,b) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){30,6}) == ARGAND_RESULT_OK);
    CHECK(glyph(tree,1,5) == 'S' && glyph(tree,1,4) == 'T');
    /* At 10 rows Save is on row 9: its tip is on row 8 in the publication that moves it, and gone from row 4. */
    CHECK(argand_tree_publish(tree,(ArgandCellSize){30,10}) == ARGAND_RESULT_OK);
    CHECK(glyph(tree,1,9) == 'S' && glyph(tree,1,8) == 'T' && glyph(tree,1,4) == ' ');
    /* At 2 rows Save is on row 1: the tip stays inside the host, on row 0, in that publication. */
    CHECK(argand_tree_publish(tree,(ArgandCellSize){30,2}) == ARGAND_RESULT_OK);
    CHECK(glyph(tree,1,1) == 'S' && glyph(tree,1,0) == 'T');
    argand_tree_destroy(tree);
}

static void refusals(void)
{
    ArgandNodeId host, a, b;
    const ArgandTooltipOptions options = {0};
    ArgandTree *tree = screen(NULL,&options,&host,&a,&b);
    ArgandControlStyle invalid = argand_control_style_default();
    invalid.custom_marks = true;
    invalid.marks.button_open.length = ARGAND_MARK_BYTES + 1;
    const ArgandTooltipOptions styled = {.style=&invalid};
    ArgandNodeId other;
    CHECK(argand_tooltips_mount(tree,a,host_mount,&styled,&other) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tooltips_mount(tree,a,host_mount,NULL,&other) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tooltips_mount(NULL,a,host_mount,&options,&other) != ARGAND_RESULT_OK);
    CHECK(argand_tooltips_configure(tree,host,&styled) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tooltips_configure(tree,host,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tooltips_configure(NULL,host,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tooltips_configure(tree,a,&options) != ARGAND_RESULT_OK);
    CHECK(argand_tooltip_set(tree,host,host,text("x")) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tooltip_set(tree,host,a,(ArgandByteView){NULL,1}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tooltip_set(NULL,host,a,text("x")) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tooltip_set(tree,a,a,text("x")) != ARGAND_RESULT_OK);
    CHECK(argand_tooltip_set(tree,host,(ArgandNodeId){0},text("x")) != ARGAND_RESULT_OK);
    ArgandTooltipState out;
    CHECK(argand_tooltips_get(tree,host,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tooltips_get(NULL,host,&out) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tooltips_get(tree,a,&out) != ARGAND_RESULT_OK);
    /* A tip for a node outside the host never shows. */
    ArgandTree *elsewhere = screen(NULL,&options,&other,&a,&b);
    CHECK(argand_tooltip_set(elsewhere,other,a,text("here")) == ARGAND_RESULT_OK);
    argand_tree_destroy(elsewhere);
    argand_tree_destroy(tree);
}

static void release(void *context, void *address, size_t count, size_t alignment)
{
    (void)context; (void)count; (void)alignment;
    free(address);
}

/* Fails the allocation numbered `left` and none after. */
static void *allocate(void *left, size_t count, size_t alignment)
{
    (void)alignment;
    long *n = left;
    return (*n)-- == 0 ? NULL : malloc(count);
}

static void refused_allocations(void)
{
    for (int step = 0; step < 3; ++step)
        for (long fail = 0;; ++fail) {
            long left = -1;
            const ArgandAllocator allocator = {.context=&left,.allocate=allocate,.release=release};
            ArgandNodeId host, a, b;
            const ArgandTooltipOptions options = {.width=4};
            ArgandTree *tree;
            ArgandResult r;
            if (step == 0) {
                CHECK(argand_tree_create(&allocator,&tree) == ARGAND_RESULT_OK);
                left = fail;
                r = argand_tooltips_mount(tree,(ArgandNodeId){0},host_mount,&options,&host);
            } else {
                tree = screen(&allocator,&options,&host,&a,&b);
                for (int i = 0; step == 2 && i < 20; ++i) CHECK(argand_tooltip_set(tree,host,i % 2 ? a : b,text("a tip")) == ARGAND_RESULT_OK);
                left = fail;
                r = step == 1 ? argand_tooltip_set(tree,host,a,text("a tip that wraps")) :
                                argand_tooltips_configure(tree,host,&(ArgandTooltipOptions){.width=2});
            }
            left = -1;
            CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_ALLOCATION_FAILED);
            if (step == 1 && r != ARGAND_RESULT_OK) CHECK(state(tree,host).tips == 0);
            argand_tree_destroy(tree);
            if (r == ARGAND_RESULT_OK) break;
            CHECK(fail < 10000);
        }
}

int main(void)
{
    hovering();
    wrapping();
    following();
    refusals();
    refused_allocations();
    puts("tooltip: ok");
    return EXIT_SUCCESS;
}
