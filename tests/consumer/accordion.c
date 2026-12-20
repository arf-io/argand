#include <argand/accordion.h>
#include <argand/window.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"accordion consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

/* A body that fills itself with its own letter and asks for `rows` rows. */
typedef struct Page { const char *letter; int presses; uint32_t rows; } Page;

static ArgandResult page_paint(const void *context, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const Page *page = context;
    const ArgandCellStyle colors = {.foreground={200,200,200,255},.background={10,20,30,255}};
    ArgandResult result = ARGAND_RESULT_OK;
    for (uint32_t y = 0; y < assigned.rows && result == ARGAND_RESULT_OK; ++y)
        for (uint32_t x = 0; x < assigned.columns && result == ARGAND_RESULT_OK; ++x)
            result = argand_paint_glyph(paint,(ArgandCellPoint){(int32_t)x,(int32_t)y},(ArgandByteView){page->letter,1},1,colors);
    return result;
}

static ArgandResult page_event(void *context, ArgandEventContext *event_context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Page *page = context;
    (void)reply;
    if (argand_event_phase(event_context) == ARGAND_EVENT_TARGET && event->kind == ARGAND_EVENT_POINTER_DOWN) page->presses++;
    return ARGAND_RESULT_OK;
}

static const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};
static const ArgandByteView titles[] = {{"One",3},{"Two",3},{"Three",5}};
#define COUNT (sizeof titles / sizeof titles[0])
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
    publish(tree);
}

static ArgandEvent pointer(ArgandEventKind kind, int32_t x, int32_t y)
{
    const uint32_t pressed = kind == ARGAND_EVENT_POINTER_DOWN ? ARGAND_BUTTON_PRIMARY : 0;
    return (ArgandEvent){.kind=kind,.data.pointer={.id=1,.position={x,y},.button=kind == ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY,
                                                   .pressed=pressed,.has_position=true}};
}

static void click(ArgandTree *tree, int32_t x, int32_t y)
{
    send(tree,pointer(ARGAND_EVENT_POINTER_DOWN,x,y));
    send(tree,pointer(ARGAND_EVENT_POINTER_UP,x,y));
}

static void key_with(ArgandTree *tree, uint32_t k, uint32_t modifiers)
{
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_KEY,.data.key={.key=k,.modifiers=modifiers,.state=ARGAND_KEY_PRESS}});
}

static void key(ArgandTree *tree, uint32_t k) { key_with(tree,k,0); }

static bool glyph(const ArgandTree *tree, int32_t x, int32_t y, const char *want)
{
    ArgandCellView view;
    if (argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,y},&view) != ARGAND_RESULT_OK) return false;
    const bool blank = !strcmp(want," ") && (!view.glyph.count || (view.glyph.count == 1 && view.glyph.data[0] == ' '));
    const bool same = blank || (view.glyph.count == strlen(want) && !memcmp(view.glyph.data,want,view.glyph.count));
    if (!same) fprintf(stderr,"cell %d,%d is '%.*s', not '%s'\n",x,y,(int)view.glyph.count,view.glyph.data,want);
    return same;
}

static bool focused(const ArgandTree *tree, ArgandNodeId node)
{
    const ArgandNodeId focus = argand_tree_focus(tree);
    return focus.tree == node.tree && focus.slot == node.slot && focus.generation == node.generation;
}

static ArgandAccordionState state(const ArgandTree *tree, ArgandNodeId node)
{
    ArgandAccordionState s;
    CHECK(argand_accordion_get(tree,node,&s) == ARGAND_RESULT_OK);
    return s;
}

static bool is_open(const ArgandTree *tree, ArgandNodeId node, size_t index)
{
    bool open;
    CHECK(argand_accordion_is_open(tree,node,index,&open) == ARGAND_RESULT_OK);
    return open;
}

/* The intents waiting, the queue emptied: how many, and the last one. */
static size_t toggled(ArgandTree *tree, ArgandAccordionToggled *last)
{
    ArgandIntentView intent;
    size_t count = 0;
    while (argand_tree_peek_intent(tree,&intent)) {
        if (intent.kind == ARGAND_INTENT_ACCORDION) {
            CHECK(argand_accordion_toggled_decode(intent,last) == ARGAND_RESULT_OK);
            ++count;
        }
        argand_tree_pop_intent(tree);
    }
    return count;
}

static ArgandTree *with_bodies(const ArgandAllocator *allocator, Page *pages, const ArgandAccordionOptions *options,
                               ArgandNodeId *node, ArgandNodeId *bodies)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(allocator,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_accordion_mount(tree,(ArgandNodeId){0},interactive,options,node) == ARGAND_RESULT_OK);
    for (size_t i = 0; i < COUNT; ++i) {
        const ArgandPanelContentProvider provider = {.context=&pages[i],.preferred={4,pages[i].rows},.paint=page_paint,.event=page_event};
        CHECK(argand_panel_content_mount(tree,*node,interactive,&provider,&bodies[i]) == ARGAND_RESULT_OK);
    }
    publish(tree);
    return tree;
}

static void drawing_keys_and_presses(void)
{
    Page pages[COUNT] = {{"a",0,2},{"b",0,1},{"c",0,3}};
    ArgandNodeId node, body[COUNT];
    area = (ArgandCellSize){30,8};
    const ArgandAccordionOptions options = {.titles=titles,.count=COUNT};
    ArgandTree *tree = with_bodies(NULL,pages,&options,&node,body);
    /* Every section closed: a title on each of the first three rows. */
    CHECK(glyph(tree,1,0,"\xe2\x96\xb8") && glyph(tree,3,0,"O") && glyph(tree,3,1,"T") && glyph(tree,3,2,"T") && glyph(tree,7,2,"e"));
    CHECK(glyph(tree,0,3," ") && state(tree,node).opened == 0 && state(tree,node).current == 0);

    /* Opened from the program: its body below its title, the titles after it moved down, and no intent. */
    CHECK(argand_accordion_set(tree,node,0,true) == ARGAND_RESULT_OK);
    publish(tree);
    ArgandAccordionToggled last = {0};
    CHECK(toggled(tree,&last) == 0 && is_open(tree,node,0));
    CHECK(glyph(tree,1,0,"\xe2\x96\xbe") && glyph(tree,0,1,"a") && glyph(tree,29,2,"a") && glyph(tree,3,3,"T") && glyph(tree,3,4,"T"));

    /* Keys: Down to Two, Enter opens it. */
    CHECK(argand_tree_set_focus(tree,node) == ARGAND_RESULT_OK);
    publish(tree);
    key(tree,ARGAND_KEY_DOWN);
    CHECK(state(tree,node).current == 1 && toggled(tree,&last) == 0);
    key(tree,ARGAND_KEY_ENTER);
    CHECK(toggled(tree,&last) == 1 && last.index == 1 && last.open && is_open(tree,node,1));
    CHECK(glyph(tree,0,4,"b") && glyph(tree,3,5,"T") && glyph(tree,7,5,"e"));
    /* Right on an open section does nothing; Left closes it. */
    key(tree,ARGAND_KEY_RIGHT);
    CHECK(toggled(tree,&last) == 0 && is_open(tree,node,1));
    key(tree,ARGAND_KEY_LEFT);
    CHECK(toggled(tree,&last) == 1 && last.index == 1 && !last.open && glyph(tree,3,4,"T") && glyph(tree,7,4,"e"));
    key(tree,ARGAND_KEY_LEFT);
    CHECK(toggled(tree,&last) == 0);
    key(tree,ARGAND_KEY_RIGHT);
    CHECK(toggled(tree,&last) == 1 && last.open && glyph(tree,0,4,"b"));
    key(tree,ARGAND_KEY_UP);
    key(tree,ARGAND_KEY_UP);
    CHECK(state(tree,node).current == 0);
    key(tree,ARGAND_KEY_END);
    CHECK(state(tree,node).current == 2);
    key(tree,ARGAND_KEY_DOWN);
    CHECK(state(tree,node).current == 2);
    key(tree,ARGAND_KEY_HOME);
    CHECK(state(tree,node).current == 0);
    key_with(tree,ARGAND_KEY_DOWN,ARGAND_MOD_CONTROL);
    CHECK(state(tree,node).current == 0);

    /* A press on Three's title, on row 5, opens it: two rows are left of the eight, not the three it asks for. */
    click(tree,10,5);
    CHECK(toggled(tree,&last) == 1 && last.index == 2 && last.open && state(tree,node).current == 2);
    CHECK(glyph(tree,0,6,"c") && glyph(tree,0,7,"c") && state(tree,node).opened == 3);
    /* A press in a body is the body's; one below the last title is nothing. */
    click(tree,5,1);
    CHECK(toggled(tree,&last) == 0 && pages[0].presses == 1);
    /* Keys to a body are the body's too. */
    CHECK(argand_tree_set_focus(tree,body[0]) == ARGAND_RESULT_OK);
    publish(tree);
    key(tree,ARGAND_KEY_ENTER);
    CHECK(toggled(tree,&last) == 0 && is_open(tree,node,2));
    argand_tree_destroy(tree);
}

static void single_and_fill(void)
{
    Page pages[COUNT] = {{"a",0,2},{"b",0,1},{"c",0,3}};
    ArgandNodeId node, body[COUNT];
    area = (ArgandCellSize){30,8};
    const bool first[COUNT] = {true,false,false};
    const ArgandAccordionOptions options = {.titles=titles,.count=COUNT,.open=first,.single=true,.fill=true,.ascii=true};
    ArgandTree *tree = with_bodies(NULL,pages,&options,&node,body);
    /* Filled: One's body takes the five rows the titles leave. */
    CHECK(glyph(tree,1,0,"v") && glyph(tree,1,6,">") && glyph(tree,0,1,"a") && glyph(tree,0,5,"a") && glyph(tree,3,6,"T") && glyph(tree,3,7,"T"));
    /* Single: opening Two closes One. */
    click(tree,3,6);
    ArgandAccordionToggled last = {0};
    CHECK(toggled(tree,&last) == 1 && last.index == 1 && last.open && !is_open(tree,node,0) && is_open(tree,node,1));
    CHECK(glyph(tree,1,0,">") && glyph(tree,3,1,"T") && glyph(tree,0,2,"b") && glyph(tree,0,6,"b") && glyph(tree,3,7,"T"));
    CHECK(argand_accordion_set(tree,node,2,true) == ARGAND_RESULT_OK && !is_open(tree,node,1));
    /* Unfilled, two open sections share nothing: each takes its own rows. */
    const bool two[COUNT] = {true,false,true};
    const ArgandAccordionOptions both = {.titles=titles,.count=COUNT,.open=two};
    CHECK(argand_accordion_configure(tree,node,&both) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(glyph(tree,0,1,"a") && glyph(tree,0,2,"a") && glyph(tree,3,3,"T") && glyph(tree,3,4,"T") && glyph(tree,0,5,"c") && glyph(tree,0,7,"c"));
    /* Filled, the five rows are shared: three for the first, two for the second. */
    const ArgandAccordionOptions shared = {.titles=titles,.count=COUNT,.open=two,.fill=true};
    CHECK(argand_accordion_configure(tree,node,&shared) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(glyph(tree,0,1,"a") && glyph(tree,0,3,"a") && glyph(tree,3,4,"T") && glyph(tree,3,5,"T") && glyph(tree,0,6,"c") && glyph(tree,0,7,"c"));
    /* Too few rows for every title: those that fit are shown, and no body. */
    area = (ArgandCellSize){30,2};
    publish(tree);
    CHECK(glyph(tree,3,0,"O") && glyph(tree,3,1,"T") && glyph(tree,7,1," "));
    argand_tree_destroy(tree);
}

static void configure_and_refusals(void)
{
    Page pages[COUNT] = {{"a",0,2},{"b",0,1},{"c",0,3}};
    ArgandNodeId node, body[COUNT];
    area = (ArgandCellSize){30,8};
    const ArgandAccordionOptions options = {.titles=titles,.count=COUNT};
    ArgandTree *tree = with_bodies(NULL,pages,&options,&node,body);
    const ArgandByteView hollow[] = {{NULL,2}};
    const bool two[COUNT] = {true,true,false};
    const ArgandAccordionOptions bad_title = {.titles=hollow,.count=1};
    const ArgandAccordionOptions no_titles = {.count=2};
    const ArgandAccordionOptions two_single = {.titles=titles,.count=COUNT,.open=two,.single=true};
    ArgandNodeId other;
    CHECK(argand_accordion_mount(tree,(ArgandNodeId){0},interactive,&bad_title,&other) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_accordion_mount(tree,(ArgandNodeId){0},interactive,&no_titles,&other) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_accordion_mount(tree,(ArgandNodeId){0},interactive,NULL,&other) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_accordion_configure(tree,node,&two_single) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_accordion_configure(tree,node,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_accordion_configure(NULL,node,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_accordion_configure(tree,body[0],&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_accordion_set(tree,node,COUNT,true) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_accordion_set(NULL,node,0,true) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_accordion_set(tree,body[0],0,true) == ARGAND_RESULT_INVALID_ARGUMENT);
    bool open;
    CHECK(argand_accordion_is_open(tree,node,COUNT,&open) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_accordion_is_open(tree,node,0,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_accordion_is_open(tree,body[0],0,&open) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandAccordionState s;
    CHECK(argand_accordion_get(tree,node,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_accordion_get(tree,body[0],&s) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(state(tree,node).opened == 0);
    /* The current title stays where there is one, and comes back to the last one when it is gone. */
    CHECK(argand_tree_set_focus(tree,node) == ARGAND_RESULT_OK);
    publish(tree);
    key(tree,ARGAND_KEY_END);
    const ArgandAccordionOptions one = {.titles=titles,.count=1};
    CHECK(argand_accordion_configure(tree,node,&one) == ARGAND_RESULT_OK);
    CHECK(state(tree,node).current == 0);
    const ArgandAccordionOptions none = {0};
    CHECK(argand_accordion_configure(tree,node,&none) == ARGAND_RESULT_OK);
    publish(tree);
    key(tree,ARGAND_KEY_ENTER);
    CHECK(state(tree,node).current == 0 && state(tree,node).opened == 0 && glyph(tree,0,0," "));
    const unsigned char nine[9] = {1,0,0,0,0,0,0,0,1}, wrong[9] = {1,0,0,0,0,0,0,0,2};
    ArgandAccordionToggled out;
    CHECK(argand_accordion_toggled_decode((ArgandIntentView){.kind=ARGAND_INTENT_ACCORDION,.payload={(const char *)nine,9}},&out) == ARGAND_RESULT_OK);
    CHECK(out.index == 1 && out.open);
    CHECK(argand_accordion_toggled_decode((ArgandIntentView){.kind=ARGAND_INTENT_ACCORDION,.payload={(const char *)nine,8}},&out) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_accordion_toggled_decode((ArgandIntentView){.kind=ARGAND_INTENT_ACCORDION,.payload={(const char *)wrong,9}},&out) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_accordion_toggled_decode((ArgandIntentView){.kind=1,.payload={(const char *)nine,9}},&out) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_accordion_toggled_decode((ArgandIntentView){.kind=ARGAND_INTENT_ACCORDION,.payload={(const char *)nine,9}},NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
}

static void release(void *left, void *address, size_t count, size_t alignment)
{
    (void)left; (void)count; (void)alignment;
    free(address);
}

static void *maybe(void *refuse, size_t count, size_t alignment)
{
    (void)alignment;
    return *(bool *)refuse ? NULL : malloc(count);
}

/* A change whose intent cannot be staged leaves the accordion as it was. */
static void refused_toggle(void)
{
    bool refuse = false;
    const ArgandAllocator allocator = {.context=&refuse,.allocate=maybe,.release=release};
    Page pages[COUNT] = {{"a",0,2},{"b",0,1},{"c",0,3}};
    ArgandNodeId node, body[COUNT];
    area = (ArgandCellSize){30,8};
    const ArgandAccordionOptions options = {.titles=titles,.count=COUNT};
    ArgandTree *tree = with_bodies(&allocator,pages,&options,&node,body);
    const ArgandEvent down = pointer(ARGAND_EVENT_POINTER_DOWN,3,1);
    ArgandDispatchResult result;
    refuse = true;
    CHECK(argand_tree_dispatch(tree,&down,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_ALLOCATION_FAILED);
    refuse = false;
    CHECK(!is_open(tree,node,1) && state(tree,node).current == 0);
    argand_tree_destroy(tree);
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
    const ArgandByteView one[] = {{"Go",2}};
    const bool open[COUNT] = {false,true,false};
    const ArgandAccordionOptions small = {.titles=one,.count=1};
    const ArgandAccordionOptions options = {.titles=titles,.count=COUNT,.open=open};
    for (int configure = 0; configure < 2; ++configure)
        for (long fail = 0;; ++fail) {
            long left = -1;
            const ArgandAllocator allocator = {.context=&left,.allocate=allocate,.release=release};
            ArgandTree *tree;
            ArgandNodeId node;
            CHECK(argand_tree_create(&allocator,&tree) == ARGAND_RESULT_OK);
            if (configure) CHECK(argand_accordion_mount(tree,(ArgandNodeId){0},interactive,&small,&node) == ARGAND_RESULT_OK);
            CHECK(argand_tree_publish(tree,(ArgandCellSize){30,6}) == ARGAND_RESULT_OK);
            left = fail;
            const ArgandResult r = configure ? argand_accordion_configure(tree,node,&options)
                                             : argand_accordion_mount(tree,(ArgandNodeId){0},interactive,&options,&node);
            left = -1;
            CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_ALLOCATION_FAILED);
            CHECK(argand_tree_publish(tree,(ArgandCellSize){30,6}) == ARGAND_RESULT_OK);
            if (configure || r == ARGAND_RESULT_OK) {
                CHECK(glyph(tree,3,0,r == ARGAND_RESULT_OK ? "O" : "G"));
                CHECK(state(tree,node).opened == (r == ARGAND_RESULT_OK ? 1u : 0u));
            } else {
                CHECK(glyph(tree,3,0," "));
            }
            argand_tree_destroy(tree);
            if (r == ARGAND_RESULT_OK) break;
            CHECK(fail < 10000);
        }
}

int main(void)
{
    drawing_keys_and_presses();
    single_and_fill();
    configure_and_refusals();
    refused_toggle();
    refused_allocations();
    printf("accordion: ok\n");
    return 0;
}
