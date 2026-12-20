#include <argand/tabs.h>
#include <argand/window.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"tabs consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

/* A page that fills itself with its own letter. */
typedef struct Page { const char *letter; int presses; } Page;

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
static const ArgandByteView names[] = {{"One",3},{"Two",3},{"Three",5}};
#define COUNT (sizeof names / sizeof names[0])
static ArgandCellSize area = {30,6};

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

static ArgandTabsState state(const ArgandTree *tree, ArgandNodeId tabs)
{
    ArgandTabsState s;
    CHECK(argand_tabs_get(tree,tabs,&s) == ARGAND_RESULT_OK);
    return s;
}

/* The page selected last, and the intent queue emptied; ARGAND_TABS_NONE when none was. */
static size_t selected(ArgandTree *tree)
{
    ArgandIntentView intent;
    size_t out = ARGAND_TABS_NONE;
    while (argand_tree_peek_intent(tree,&intent)) {
        if (intent.kind == ARGAND_INTENT_TABS) CHECK(argand_tabs_selected_decode(intent,&out) == ARGAND_RESULT_OK);
        argand_tree_pop_intent(tree);
    }
    return out;
}

static ArgandTree *with_pages(const ArgandAllocator *allocator, Page *pages, ArgandNodeId *tabs, ArgandNodeId *page_nodes)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(allocator,&tree) == ARGAND_RESULT_OK);
    const ArgandTabsOptions options = {.names=names,.count=COUNT};
    CHECK(argand_tabs_mount(tree,(ArgandNodeId){0},interactive,&options,tabs) == ARGAND_RESULT_OK);
    for (size_t i = 0; i < COUNT; ++i) {
        const ArgandPanelContentProvider provider = {.context=&pages[i],.preferred={1,1},.paint=page_paint,.event=page_event};
        CHECK(argand_panel_content_mount(tree,*tabs,interactive,&provider,&page_nodes[i]) == ARGAND_RESULT_OK);
    }
    publish(tree);
    return tree;
}

static void drawing_and_keys(void)
{
    Page pages[COUNT] = {{"a",0},{"b",0},{"c",0}};
    ArgandNodeId tabs, page[COUNT];
    area = (ArgandCellSize){30,6};
    ArgandTree *tree = with_pages(NULL,pages,&tabs,page);
    /* " One  Two  Three ", then the first page below it. */
    CHECK(glyph(tree,1,0,"O") && glyph(tree,6,0,"T") && glyph(tree,11,0,"T") && glyph(tree,15,0,"e"));
    CHECK(glyph(tree,0,1,"a") && glyph(tree,29,5,"a"));
    CHECK(state(tree,tabs).selected == 0 && state(tree,tabs).hidden == COUNT && !state(tree,tabs).open);
    CHECK(state(tree,tabs).highlighted == ARGAND_TABS_NONE);

    CHECK(argand_tree_set_focus(tree,tabs) == ARGAND_RESULT_OK);
    publish(tree);
    key(tree,ARGAND_KEY_RIGHT);
    CHECK(selected(tree) == 1 && glyph(tree,0,1,"b"));
    key(tree,ARGAND_KEY_END);
    CHECK(selected(tree) == 2 && glyph(tree,0,1,"c"));
    key(tree,ARGAND_KEY_RIGHT);
    CHECK(selected(tree) == 0);
    key(tree,ARGAND_KEY_LEFT);
    CHECK(selected(tree) == 2);
    key(tree,ARGAND_KEY_HOME);
    CHECK(selected(tree) == 0);
    key(tree,ARGAND_KEY_HOME);
    CHECK(selected(tree) == ARGAND_TABS_NONE);       /* the same page: no intent */
    key(tree,ARGAND_KEY_DOWN);                       /* every name fits: no list */
    CHECK(!state(tree,tabs).open);
    key(tree,'x');
    CHECK(selected(tree) == ARGAND_TABS_NONE);

    /* A key to a page stays the page's, Ctrl+PageDown included: the pages turn only from the tabs. */
    CHECK(argand_tree_set_focus(tree,page[0]) == ARGAND_RESULT_OK);
    publish(tree);
    key_with(tree,ARGAND_KEY_PAGE_DOWN,ARGAND_MOD_CONTROL);
    key(tree,ARGAND_KEY_RIGHT);
    CHECK(selected(tree) == ARGAND_TABS_NONE && glyph(tree,0,1,"a") && focused(tree,page[0]));
    CHECK(argand_tree_set_focus(tree,tabs) == ARGAND_RESULT_OK);
    publish(tree);
    key_with(tree,ARGAND_KEY_PAGE_DOWN,ARGAND_MOD_CONTROL);
    CHECK(selected(tree) == ARGAND_TABS_NONE);
    key(tree,ARGAND_KEY_LEFT);
    CHECK(selected(tree) == 2);

    /* A press on a name selects it and focuses the tabs; a press on the page reaches the page. */
    click(tree,6,0);
    CHECK(selected(tree) == 1 && focused(tree,tabs));
    click(tree,4,4);
    CHECK(pages[1].presses == 1 && selected(tree) == ARGAND_TABS_NONE);

    /* The program selects without an intent. */
    CHECK(argand_tabs_select(tree,tabs,2) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(selected(tree) == ARGAND_TABS_NONE && glyph(tree,0,1,"c"));
    CHECK(argand_tabs_select(tree,tabs,3) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_tree_destroy(tree);
}

static void names_that_do_not_fit(void)
{
    Page pages[COUNT] = {{"a",0},{"b",0},{"c",0}};
    ArgandNodeId tabs, page[COUNT];
    area = (ArgandCellSize){12,6};
    ArgandTree *tree = with_pages(NULL,pages,&tabs,page);
    /* " One " and the guillemet: Two and Three do not fit. */
    CHECK(glyph(tree,1,0,"O") && glyph(tree,6,0,"\xc2\xbb") && glyph(tree,8,0," "));
    CHECK(state(tree,tabs).hidden == 1);

    click(tree,6,0);
    ArgandTabsState s = state(tree,tabs);
    CHECK(s.open && s.highlighted == 1 && focused(tree,tabs));
    /* The list hangs below the guillemet, framed, as wide as Three. */
    CHECK(glyph(tree,0,1,"\xe2\x94\x8c") && glyph(tree,2,2,"T") && glyph(tree,2,3,"T") && glyph(tree,3,3,"h"));
    CHECK(glyph(tree,8,4,"\xe2\x94\x98") && glyph(tree,9,2,"a"));
    key(tree,ARGAND_KEY_DOWN);
    CHECK(state(tree,tabs).highlighted == 2);
    key(tree,ARGAND_KEY_DOWN);
    CHECK(state(tree,tabs).highlighted == 1);
    key(tree,ARGAND_KEY_UP);
    CHECK(state(tree,tabs).highlighted == 2);
    key(tree,ARGAND_KEY_HOME);
    CHECK(state(tree,tabs).highlighted == 1);
    key(tree,ARGAND_KEY_END);
    CHECK(state(tree,tabs).highlighted == 2);
    key(tree,ARGAND_KEY_ENTER);
    CHECK(selected(tree) == 2 && !state(tree,tabs).open && glyph(tree,0,1,"c"));

    /* Down opens it from the keyboard with the selected name lit; Escape closes it. */
    key(tree,ARGAND_KEY_DOWN);
    CHECK(state(tree,tabs).open && state(tree,tabs).highlighted == 2);
    key(tree,'q');
    CHECK(state(tree,tabs).open);
    key(tree,ARGAND_KEY_ESCAPE);
    CHECK(!state(tree,tabs).open && state(tree,tabs).highlighted == ARGAND_TABS_NONE);
    /* Tab closes it too, and the focus moves on. */
    key(tree,ARGAND_KEY_DOWN);
    CHECK(state(tree,tabs).open);
    key(tree,ARGAND_KEY_TAB);
    CHECK(!state(tree,tabs).open && !focused(tree,tabs) && selected(tree) == ARGAND_TABS_NONE);
    CHECK(argand_tree_set_focus(tree,tabs) == ARGAND_RESULT_OK);
    publish(tree);

    /* The pointer lights a row, a press on it selects, a press elsewhere closes. */
    click(tree,6,0);
    send(tree,pointer(ARGAND_EVENT_POINTER_MOVE,3,2));
    CHECK(state(tree,tabs).highlighted == 1);
    click(tree,3,2);
    CHECK(selected(tree) == 1 && !state(tree,tabs).open && glyph(tree,0,1,"b"));
    click(tree,6,0);
    click(tree,11,5);
    CHECK(!state(tree,tabs).open && pages[1].presses == 0);
    click(tree,6,0);
    click(tree,6,0);
    CHECK(!state(tree,tabs).open);
    click(tree,1,0);
    CHECK(selected(tree) == 0);

    /* Wide enough again: every name shows. */
    area = (ArgandCellSize){30,6};
    publish(tree);
    CHECK(state(tree,tabs).hidden == COUNT && glyph(tree,11,0,"T"));
    argand_tree_destroy(tree);
}

static void configure_and_refusals(void)
{
    Page pages[COUNT] = {{"a",0},{"b",0},{"c",0}};
    ArgandNodeId tabs, page[COUNT], other;
    area = (ArgandCellSize){30,6};
    ArgandTree *tree = with_pages(NULL,pages,&tabs,page);
    const ArgandByteView broken[] = {{NULL,2}};
    const ArgandTabsOptions refused[] = {
        {.names=names,.count=COUNT,.selected=COUNT}, {.names=NULL,.count=1}, {.names=broken,.count=1},
        {.count=0,.selected=1}};
    for (size_t i = 0; i < sizeof refused / sizeof refused[0]; ++i) {
        CHECK(argand_tabs_mount(tree,(ArgandNodeId){0},interactive,&refused[i],&other) == ARGAND_RESULT_INVALID_ARGUMENT);
        CHECK(argand_tabs_configure(tree,tabs,&refused[i]) == ARGAND_RESULT_INVALID_ARGUMENT);
    }
    CHECK(argand_tabs_configure(tree,tabs,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tabs_get(tree,tabs,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tabs_get(tree,page[0],&(ArgandTabsState){0}) != ARGAND_RESULT_OK);
    publish(tree);
    CHECK(glyph(tree,1,0,"O") && glyph(tree,0,1,"a"));

    /* New names, the second selected, drawn in ASCII. */
    const ArgandByteView two[] = {{"Left",4},{"Right",5}};
    const ArgandTabsOptions options = {.names=two,.count=2,.selected=1,.ascii=true};
    CHECK(argand_tabs_configure(tree,tabs,&options) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(glyph(tree,1,0,"L") && glyph(tree,7,0,"R") && glyph(tree,0,1,"b") && state(tree,tabs).selected == 1);
    area = (ArgandCellSize){8,6};
    publish(tree);
    CHECK(state(tree,tabs).hidden == 0 && glyph(tree,1,0,">"));
    area = (ArgandCellSize){30,6};

    /* No names: no page is placed. */
    const ArgandTabsOptions none = {0};
    CHECK(argand_tabs_configure(tree,tabs,&none) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(glyph(tree,0,1," ") && state(tree,tabs).hidden == 0);
    key(tree,ARGAND_KEY_RIGHT);
    CHECK(argand_tabs_select(tree,tabs,0) == ARGAND_RESULT_OUT_OF_RANGE);

    /* Intents of another kind or size are not a selection. */
    size_t index;
    const unsigned char eight[8] = {2};
    CHECK(argand_tabs_selected_decode((ArgandIntentView){.kind=ARGAND_INTENT_TABS,.payload={(const char *)eight,8}},&index) == ARGAND_RESULT_OK && index == 2);
    CHECK(argand_tabs_selected_decode((ArgandIntentView){.kind=ARGAND_INTENT_TABS,.payload={(const char *)eight,7}},&index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tabs_selected_decode((ArgandIntentView){.kind=1,.payload={(const char *)eight,8}},&index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tabs_selected_decode((ArgandIntentView){.kind=ARGAND_INTENT_TABS,.payload={(const char *)eight,8}},NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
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

/* A selection whose intent cannot be staged leaves the tabs as they were. */
static void refused_selection(void)
{
    bool refuse = false;
    const ArgandAllocator allocator = {.context=&refuse,.allocate=maybe,.release=release};
    Page pages[COUNT] = {{"a",0},{"b",0},{"c",0}};
    ArgandNodeId tabs, page[COUNT];
    area = (ArgandCellSize){30,6};
    ArgandTree *tree = with_pages(&allocator,pages,&tabs,page);
    const ArgandEvent down = pointer(ARGAND_EVENT_POINTER_DOWN,6,0);
    ArgandDispatchResult result;
    refuse = true;
    CHECK(argand_tree_dispatch(tree,&down,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_ALLOCATION_FAILED);
    refuse = false;
    CHECK(state(tree,tabs).selected == 0);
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
    const ArgandTabsOptions small = {.names=one,.count=1};
    const ArgandTabsOptions options = {.names=names,.count=COUNT,.selected=1};
    for (int configure = 0; configure < 2; ++configure)
        for (long fail = 0;; ++fail) {
            long left = -1;
            const ArgandAllocator allocator = {.context=&left,.allocate=allocate,.release=release};
            ArgandTree *tree;
            ArgandNodeId tabs;
            CHECK(argand_tree_create(&allocator,&tree) == ARGAND_RESULT_OK);
            if (configure) CHECK(argand_tabs_mount(tree,(ArgandNodeId){0},interactive,&small,&tabs) == ARGAND_RESULT_OK);
            CHECK(argand_tree_publish(tree,(ArgandCellSize){30,6}) == ARGAND_RESULT_OK);
            left = fail;
            const ArgandResult r = configure ? argand_tabs_configure(tree,tabs,&options)
                                             : argand_tabs_mount(tree,(ArgandNodeId){0},interactive,&options,&tabs);
            left = -1;
            CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_ALLOCATION_FAILED);
            CHECK(argand_tree_publish(tree,(ArgandCellSize){30,6}) == ARGAND_RESULT_OK);
            if (configure || r == ARGAND_RESULT_OK) {
                CHECK(glyph(tree,1,0,r == ARGAND_RESULT_OK ? "O" : "G"));
                CHECK(state(tree,tabs).selected == (r == ARGAND_RESULT_OK ? 1u : 0u));
            } else {
                CHECK(glyph(tree,1,0," "));
            }
            argand_tree_destroy(tree);
            if (r == ARGAND_RESULT_OK) break;
            CHECK(fail < 10000);
        }
}

int main(void)
{
    drawing_and_keys();
    names_that_do_not_fit();
    configure_and_refusals();
    refused_selection();
    refused_allocations();
    printf("tabs: ok\n");
    return 0;
}
