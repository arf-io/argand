#include <argand/breadcrumb.h>
#include <argand/window.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"breadcrumb consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

/* Content that fills itself with its own letter. */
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
static const ArgandByteView path[] = {{"Home",4},{"Projects",8},{"Argand",6},{"docs",4},{"guide",5}};
#define COUNT (sizeof path / sizeof path[0])
static ArgandCellSize area = {50,8};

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

static ArgandBreadcrumbState state(const ArgandTree *tree, ArgandNodeId node)
{
    ArgandBreadcrumbState s;
    CHECK(argand_breadcrumb_get(tree,node,&s) == ARGAND_RESULT_OK);
    return s;
}

/* The part chosen last, and the intent queue emptied; ARGAND_BREADCRUMB_NONE when none was. */
static size_t chosen(ArgandTree *tree)
{
    ArgandIntentView intent;
    size_t out = ARGAND_BREADCRUMB_NONE;
    while (argand_tree_peek_intent(tree,&intent)) {
        if (intent.kind == ARGAND_INTENT_BREADCRUMB) CHECK(argand_breadcrumb_chosen_decode(intent,&out) == ARGAND_RESULT_OK);
        argand_tree_pop_intent(tree);
    }
    return out;
}

static ArgandTree *with_content(const ArgandAllocator *allocator, Page *page, const ArgandBreadcrumbOptions *options,
                                ArgandNodeId *node, ArgandNodeId *content)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(allocator,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_breadcrumb_mount(tree,(ArgandNodeId){0},interactive,options,node) == ARGAND_RESULT_OK);
    const ArgandPanelContentProvider provider = {.context=page,.preferred={1,1},.paint=page_paint,.event=page_event};
    CHECK(argand_panel_content_mount(tree,*node,interactive,&provider,content) == ARGAND_RESULT_OK);
    publish(tree);
    return tree;
}

static void drawing_and_choosing(void)
{
    Page page = {"c",0};
    ArgandNodeId node, content;
    area = (ArgandCellSize){50,8};
    const ArgandBreadcrumbOptions options = {.parts=path,.count=COUNT};
    ArgandTree *tree = with_content(NULL,&page,&options,&node,&content);
    /* " Home > Projects > Argand > docs > guide ", and the content below. */
    CHECK(glyph(tree,1,0,"H") && glyph(tree,6,0,"\xe2\x80\xba") && glyph(tree,8,0,"P") && glyph(tree,19,0,"A"));
    CHECK(glyph(tree,28,0,"d") && glyph(tree,35,0,"g") && glyph(tree,0,1,"c") && glyph(tree,49,7,"c"));
    ArgandBreadcrumbState s = state(tree,node);
    CHECK(s.current == 4 && s.hidden_from == COUNT && s.hidden_to == COUNT && !s.open && s.highlighted == ARGAND_BREADCRUMB_NONE);

    /* A press on a part chooses it; the program answers. */
    click(tree,20,0);
    CHECK(chosen(tree) == 2 && state(tree,node).current == 2 && focused(tree,node));
    /* Keys. */
    key(tree,ARGAND_KEY_LEFT);
    CHECK(state(tree,node).current == 1 && chosen(tree) == ARGAND_BREADCRUMB_NONE);
    key(tree,ARGAND_KEY_HOME);
    key(tree,ARGAND_KEY_LEFT);
    CHECK(state(tree,node).current == 0);
    key(tree,ARGAND_KEY_END);
    key(tree,ARGAND_KEY_RIGHT);
    key(tree,ARGAND_KEY_DOWN);
    CHECK(state(tree,node).current == 4 && !state(tree,node).open);
    key_with(tree,ARGAND_KEY_LEFT,ARGAND_MOD_CONTROL);
    CHECK(state(tree,node).current == 4);
    key(tree,ARGAND_KEY_ENTER);
    CHECK(chosen(tree) == 4);
    /* A press between two parts, or in the content, is nothing of the breadcrumb's. */
    click(tree,6,0);
    click(tree,3,4);
    CHECK(chosen(tree) == ARGAND_BREADCRUMB_NONE && page.presses == 1);
    /* Keys to the content stay the content's. */
    CHECK(argand_tree_set_focus(tree,content) == ARGAND_RESULT_OK);
    publish(tree);
    key(tree,ARGAND_KEY_ENTER);
    CHECK(chosen(tree) == ARGAND_BREADCRUMB_NONE);
    argand_tree_destroy(tree);
}

static void folding(void)
{
    Page page = {"c",0};
    ArgandNodeId node, content;
    area = (ArgandCellSize){30,8};
    const ArgandBreadcrumbOptions options = {.parts=path,.count=COUNT};
    ArgandTree *tree = with_content(NULL,&page,&options,&node,&content);
    /* " Home > ... > docs > guide ": Projects and Argand fold. */
    CHECK(glyph(tree,1,0,"H") && glyph(tree,8,0,"\xe2\x80\xa6") && glyph(tree,12,0,"d") && glyph(tree,19,0,"g"));
    ArgandBreadcrumbState s = state(tree,node);
    CHECK(s.hidden_from == 1 && s.hidden_to == 3);

    /* The ellipsis opens the list of the folded parts below it. */
    click(tree,8,0);
    s = state(tree,node);
    CHECK(s.open && s.highlighted == 1 && chosen(tree) == ARGAND_BREADCRUMB_NONE && focused(tree,node));
    CHECK(glyph(tree,9,2,"P") && glyph(tree,9,3,"A") && glyph(tree,7,1,"\xe2\x94\x8c"));
    send(tree,pointer(ARGAND_EVENT_POINTER_MOVE,10,3));
    CHECK(state(tree,node).highlighted == 2);
    key(tree,ARGAND_KEY_DOWN);
    CHECK(state(tree,node).highlighted == 1);
    key(tree,ARGAND_KEY_UP);
    CHECK(state(tree,node).highlighted == 2);
    key(tree,ARGAND_KEY_HOME);
    CHECK(state(tree,node).highlighted == 1);
    key(tree,ARGAND_KEY_END);
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_TEXT,.data.text={"x",1}});
    key(tree,ARGAND_KEY_LEFT);
    key(tree,ARGAND_KEY_ENTER);
    CHECK(chosen(tree) == 2 && !state(tree,node).open);

    /* Keys across the fold: from a part after it to the ellipsis, and on to the first part. */
    key(tree,ARGAND_KEY_END);
    key(tree,ARGAND_KEY_LEFT);
    CHECK(state(tree,node).current == 3);
    key(tree,ARGAND_KEY_LEFT);
    CHECK(state(tree,node).current == 1);
    key(tree,ARGAND_KEY_LEFT);
    CHECK(state(tree,node).current == 0);
    key(tree,ARGAND_KEY_RIGHT);
    CHECK(state(tree,node).current == 1);
    key(tree,ARGAND_KEY_RIGHT);
    CHECK(state(tree,node).current == 3);
    key(tree,ARGAND_KEY_LEFT);
    key(tree,ARGAND_KEY_DOWN);
    CHECK(state(tree,node).open && state(tree,node).highlighted == 1);
    key(tree,ARGAND_KEY_ESCAPE);
    CHECK(!state(tree,node).open);
    key(tree,ARGAND_KEY_ENTER);
    CHECK(state(tree,node).open);
    /* A press on a row chooses it; one elsewhere in the node closes the list; so does the ellipsis again. */
    click(tree,9,3);
    CHECK(chosen(tree) == 2 && !state(tree,node).open);
    click(tree,8,0);
    click(tree,25,6);
    CHECK(!state(tree,node).open && page.presses == 0);
    click(tree,8,0);
    click(tree,8,0);
    CHECK(!state(tree,node).open);
    /* Tab closes the list and moves on; losing the focus closes it too. */
    click(tree,8,0);
    key(tree,ARGAND_KEY_TAB);
    CHECK(!state(tree,node).open);
    CHECK(argand_tree_set_focus(tree,node) == ARGAND_RESULT_OK);
    publish(tree);
    click(tree,8,0);
    CHECK(argand_tree_set_focus(tree,content) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(!state(tree,node).open);
    /* Wider, nothing folds, and an open list closes. */
    click(tree,8,0);
    area = (ArgandCellSize){50,8};
    publish(tree);
    send(tree,pointer(ARGAND_EVENT_POINTER_MOVE,40,5));
    CHECK(!state(tree,node).open && state(tree,node).hidden_from == COUNT);
    /* Narrower than the first part, the ellipsis and the last: the last part shows, cut short. */
    area = (ArgandCellSize){16,8};
    publish(tree);
    CHECK(state(tree,node).hidden_to == 4 && glyph(tree,12,0,"g"));
    /* ASCII. */
    const ArgandBreadcrumbOptions ascii = {.parts=path,.count=COUNT,.ascii=true};
    CHECK(argand_breadcrumb_configure(tree,node,&ascii) == ARGAND_RESULT_OK);
    area = (ArgandCellSize){30,8};
    publish(tree);
    CHECK(glyph(tree,6,0,">") && glyph(tree,8,0,".") && glyph(tree,10,0,"."));
    argand_tree_destroy(tree);
}

static void configure_and_refusals(void)
{
    Page page = {"c",0};
    ArgandNodeId node, content;
    area = (ArgandCellSize){50,8};
    const ArgandBreadcrumbOptions options = {.parts=path,.count=COUNT};
    ArgandTree *tree = with_content(NULL,&page,&options,&node,&content);
    const ArgandByteView hollow[] = {{NULL,2}};
    const ArgandBreadcrumbOptions bad = {.parts=hollow,.count=1}, none_given = {.count=2};
    ArgandNodeId other;
    CHECK(argand_breadcrumb_mount(tree,(ArgandNodeId){0},interactive,&bad,&other) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_breadcrumb_mount(tree,(ArgandNodeId){0},interactive,&none_given,&other) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_breadcrumb_mount(tree,(ArgandNodeId){0},interactive,NULL,&other) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_breadcrumb_configure(tree,node,&bad) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_breadcrumb_configure(tree,node,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_breadcrumb_configure(NULL,node,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_breadcrumb_configure(tree,content,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandBreadcrumbState s;
    CHECK(argand_breadcrumb_get(tree,node,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_breadcrumb_get(tree,content,&s) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(glyph(tree,1,0,"H"));
    /* A shorter path: the keys go to its last part. */
    const ArgandBreadcrumbOptions two = {.parts=path,.count=2};
    CHECK(argand_breadcrumb_configure(tree,node,&two) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(state(tree,node).current == 1 && glyph(tree,8,0,"P") && glyph(tree,17,0," "));
    const ArgandBreadcrumbOptions empty = {0};
    CHECK(argand_breadcrumb_configure(tree,node,&empty) == ARGAND_RESULT_OK);
    CHECK(argand_tree_set_focus(tree,node) == ARGAND_RESULT_OK);
    publish(tree);
    key(tree,ARGAND_KEY_ENTER);
    click(tree,1,0);
    CHECK(chosen(tree) == ARGAND_BREADCRUMB_NONE && state(tree,node).current == 0 && glyph(tree,1,0," "));
    const unsigned char eight[8] = {2,0,0,0,0,0,0,0};
    size_t index;
    CHECK(argand_breadcrumb_chosen_decode((ArgandIntentView){.kind=ARGAND_INTENT_BREADCRUMB,.payload={(const char *)eight,8}},&index) == ARGAND_RESULT_OK && index == 2);
    CHECK(argand_breadcrumb_chosen_decode((ArgandIntentView){.kind=ARGAND_INTENT_BREADCRUMB,.payload={(const char *)eight,7}},&index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_breadcrumb_chosen_decode((ArgandIntentView){.kind=1,.payload={(const char *)eight,8}},&index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_breadcrumb_chosen_decode((ArgandIntentView){.kind=ARGAND_INTENT_BREADCRUMB,.payload={(const char *)eight,8}},NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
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

/* A choice whose intent cannot be staged leaves the breadcrumb as it was. */
static void refused_choice(void)
{
    bool refuse = false;
    const ArgandAllocator allocator = {.context=&refuse,.allocate=maybe,.release=release};
    Page page = {"c",0};
    ArgandNodeId node, content;
    area = (ArgandCellSize){50,8};
    const ArgandBreadcrumbOptions options = {.parts=path,.count=COUNT};
    ArgandTree *tree = with_content(&allocator,&page,&options,&node,&content);
    const ArgandEvent down = pointer(ARGAND_EVENT_POINTER_DOWN,8,0);
    ArgandDispatchResult result;
    refuse = true;
    CHECK(argand_tree_dispatch(tree,&down,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_ALLOCATION_FAILED);
    refuse = false;
    CHECK(state(tree,node).current == 4);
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
    const ArgandBreadcrumbOptions small = {.parts=one,.count=1};
    const ArgandBreadcrumbOptions options = {.parts=path,.count=COUNT};
    for (int configure = 0; configure < 2; ++configure)
        for (long fail = 0;; ++fail) {
            long left = -1;
            const ArgandAllocator allocator = {.context=&left,.allocate=allocate,.release=release};
            ArgandTree *tree;
            ArgandNodeId node;
            CHECK(argand_tree_create(&allocator,&tree) == ARGAND_RESULT_OK);
            if (configure) CHECK(argand_breadcrumb_mount(tree,(ArgandNodeId){0},interactive,&small,&node) == ARGAND_RESULT_OK);
            CHECK(argand_tree_publish(tree,(ArgandCellSize){50,6}) == ARGAND_RESULT_OK);
            left = fail;
            const ArgandResult r = configure ? argand_breadcrumb_configure(tree,node,&options)
                                             : argand_breadcrumb_mount(tree,(ArgandNodeId){0},interactive,&options,&node);
            left = -1;
            CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_ALLOCATION_FAILED);
            CHECK(argand_tree_publish(tree,(ArgandCellSize){50,6}) == ARGAND_RESULT_OK);
            if (configure || r == ARGAND_RESULT_OK) {
                CHECK(glyph(tree,1,0,r == ARGAND_RESULT_OK ? "H" : "G"));
                CHECK(state(tree,node).current == (r == ARGAND_RESULT_OK ? 4u : 0u));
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
    drawing_and_choosing();
    folding();
    configure_and_refusals();
    refused_choice();
    refused_allocations();
    printf("breadcrumb: ok\n");
    return 0;
}
