#include <argand/layout.h>
#include <argand/pages.h>
#include <argand/window.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"pages consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

#define NONE SIZE_MAX

static const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};
static ArgandCellSize area = {40,3};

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
    return (ArgandEvent){.kind=kind,.data.pointer={.id=1,.position={x,y},.button=ARGAND_BUTTON_PRIMARY,.pressed=pressed,.has_position=true}};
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

/* The row's glyphs from x, the blanks between them left out. */
static bool row_is(const ArgandTree *tree, const char *const *want, size_t count)
{
    size_t at = 0;
    for (int32_t x = 0; x < (int32_t)area.columns && at < count; ++x) {
        ArgandCellView view;
        CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,0},&view) == ARGAND_RESULT_OK);
        if (!view.glyph.count || (view.glyph.count == 1 && view.glyph.data[0] == ' ')) continue;
        if (view.glyph.count != strlen(want[at]) || memcmp(view.glyph.data,want[at],view.glyph.count)) {
            fprintf(stderr,"glyph %zu at %d is '%.*s', not '%s'\n",at,x,(int)view.glyph.count,view.glyph.data,want[at]);
            return false;
        }
        ++at;
    }
    return at == count;
}

static ArgandCellStyle colors(const ArgandTree *tree, int32_t x)
{
    ArgandCellView view;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,0},&view) == ARGAND_RESULT_OK);
    return (ArgandCellStyle){.foreground=view.style.foreground,.background=view.style.background};
}

static bool same_rgba(ArgandRgba a, ArgandRgba b)
{
    return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha;
}

static bool focused(const ArgandTree *tree, ArgandNodeId node)
{
    const ArgandNodeId focus = argand_tree_focus(tree);
    return focus.tree == node.tree && focus.slot == node.slot && focus.generation == node.generation;
}

static ArgandCellSize placed(const ArgandTree *tree, ArgandNodeId node)
{
    ArgandNodeGeometry geometry;
    CHECK(argand_tree_geometry(tree,node,&geometry) == ARGAND_RESULT_OK && geometry.placed);
    return geometry.bounds.size;
}

static ArgandPagesState state(const ArgandTree *tree, ArgandNodeId node)
{
    ArgandPagesState s;
    CHECK(argand_pages_get(tree,node,&s) == ARGAND_RESULT_OK);
    return s;
}

/* The page turned to last, and the intent queue emptied; NONE when none was. */
static size_t turned(ArgandTree *tree)
{
    ArgandIntentView intent;
    size_t out = NONE;
    while (argand_tree_peek_intent(tree,&intent)) {
        if (intent.kind == ARGAND_INTENT_PAGES) CHECK(argand_pages_chosen_decode(intent,&out) == ARGAND_RESULT_OK);
        argand_tree_pop_intent(tree);
    }
    return out;
}

static ArgandTree *with_pages(const ArgandAllocator *allocator, const ArgandPagesOptions *options, ArgandNodeId *node)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(allocator,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_pages_mount(tree,(ArgandNodeId){0},interactive,options,node) == ARGAND_RESULT_OK);
    publish(tree);
    return tree;
}

static void every_page(void)
{
    ArgandNodeId node;
    area = (ArgandCellSize){40,3};
    const ArgandPagesOptions options = {.count=5};
    ArgandTree *tree = with_pages(NULL,&options,&node);
    /* " ‹  1  2  3  4  5  › ": every slot a column either side. */
    const char *const all[] = {"\xe2\x80\xb9","1","2","3","4","5","\xe2\x80\xba"};
    CHECK(row_is(tree,all,7));
    CHECK(glyph(tree,1,0,"\xe2\x80\xb9") && glyph(tree,4,0,"1") && glyph(tree,16,0,"5") && glyph(tree,19,0,"\xe2\x80\xba"));
    CHECK(glyph(tree,0,1," "));
    CHECK(state(tree,node).current == 0 && state(tree,node).count == 5);
    /* The page shown is engaged, a guillemet with nowhere to go is dimmed. */
    const ArgandControlStyle stock = argand_control_style_default();
    CHECK(same_rgba(colors(tree,4).background,stock.engaged.background));
    CHECK(!same_rgba(colors(tree,1).foreground,stock.normal.foreground));
    CHECK(same_rgba(colors(tree,19).foreground,stock.normal.foreground));

    /* A press on a number turns to it, and takes the focus; the page shown is then focused. */
    click(tree,10,0);
    CHECK(turned(tree) == 2 && state(tree,node).current == 2 && focused(tree,node));
    CHECK(same_rgba(colors(tree,10).background,stock.focused.background));
    click(tree,10,0);
    CHECK(turned(tree) == NONE);
    /* The guillemets go back and on. */
    click(tree,1,0);
    CHECK(turned(tree) == 1);
    click(tree,19,0);
    CHECK(turned(tree) == 2);
    /* Below the row, and past its last slot, a press does nothing. */
    click(tree,30,0);
    click(tree,4,1);
    CHECK(turned(tree) == NONE && state(tree,node).current == 2);

    /* Keys. */
    key(tree,ARGAND_KEY_LEFT);
    CHECK(turned(tree) == 1);
    key(tree,ARGAND_KEY_PAGE_UP);
    CHECK(turned(tree) == 0);
    key(tree,ARGAND_KEY_LEFT);
    CHECK(turned(tree) == NONE && state(tree,node).current == 0);
    key(tree,ARGAND_KEY_RIGHT);
    CHECK(turned(tree) == 1);
    key(tree,ARGAND_KEY_PAGE_DOWN);
    CHECK(turned(tree) == 2);
    key(tree,ARGAND_KEY_END);
    CHECK(turned(tree) == 4);
    key(tree,ARGAND_KEY_RIGHT);
    CHECK(turned(tree) == NONE);
    key(tree,ARGAND_KEY_HOME);
    CHECK(turned(tree) == 0);
    key_with(tree,ARGAND_KEY_END,ARGAND_MOD_CONTROL);
    key(tree,'x');
    CHECK(turned(tree) == NONE && state(tree,node).current == 0);
    /* Losing the focus draws the page shown engaged again. */
    CHECK(argand_tree_set_focus(tree,(ArgandNodeId){0}) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(same_rgba(colors(tree,4).background,stock.engaged.background));
    argand_tree_destroy(tree);
}

static void folding(void)
{
    ArgandNodeId node;
    area = (ArgandCellSize){30,3};
    const ArgandPagesOptions options = {.count=20,.current=9};
    ArgandTree *tree = with_pages(NULL,&options,&node);
    /* " ‹  1  …  9  10  11  …  20  › ": the first and the last, and the run around page ten. */
    const char *const around[] = {"\xe2\x80\xb9","1","\xe2\x80\xa6","9","1","0","1","1","\xe2\x80\xa6","2","0","\xe2\x80\xba"};
    CHECK(row_is(tree,around,12));
    CHECK(glyph(tree,7,0,"\xe2\x80\xa6") && glyph(tree,13,0,"1") && glyph(tree,14,0,"0") && glyph(tree,21,0,"\xe2\x80\xa6"));
    CHECK(glyph(tree,28,0,"\xe2\x80\xba"));
    /* An ellipsis turns to the middle of the pages it stands for. */
    click(tree,7,0);
    CHECK(turned(tree) == 4);
    /* " ‹  1  …  4  5  6  …  20  › " */
    const char *const five[] = {"\xe2\x80\xb9","1","\xe2\x80\xa6","4","5","6","\xe2\x80\xa6","2","0","\xe2\x80\xba"};
    CHECK(row_is(tree,five,10));
    click(tree,19,0);
    CHECK(turned(tree) == 12);
    /* Near the start a gap of one page shows the page. */
    CHECK(argand_pages_set(tree,node,2) == ARGAND_RESULT_OK && turned(tree) == NONE);
    publish(tree);
    const char *const three[] = {"\xe2\x80\xb9","1","2","3","4","5","\xe2\x80\xa6","2","0","\xe2\x80\xba"};
    CHECK(row_is(tree,three,10));
    /* And near the end. */
    CHECK(argand_pages_set(tree,node,17) == ARGAND_RESULT_OK);
    publish(tree);
    const char *const end[] = {"\xe2\x80\xb9","1","\xe2\x80\xa6","1","7","1","8","1","9","2","0","\xe2\x80\xba"};
    CHECK(row_is(tree,end,12));
    CHECK(argand_pages_set(tree,node,20) == ARGAND_RESULT_OUT_OF_RANGE && state(tree,node).current == 17);

    /* Narrower: the page alone between the guillemets, then the page alone. */
    area = (ArgandCellSize){10,3};
    publish(tree);
    const char *const alone[] = {"\xe2\x80\xb9","1","8","\xe2\x80\xba"};
    CHECK(row_is(tree,alone,4));
    click(tree,0,0);
    CHECK(turned(tree) == 16);
    area = (ArgandCellSize){5,3};
    publish(tree);
    const char *const bare[] = {"1","7"};
    CHECK(row_is(tree,bare,2));
    area = (ArgandCellSize){3,3};
    publish(tree);
    CHECK(glyph(tree,1,0,"1") && glyph(tree,2,0,"7"));

    /* ASCII. */
    area = (ArgandCellSize){30,3};
    const ArgandPagesOptions ascii = {.count=20,.current=9,.ascii=true};
    CHECK(argand_pages_configure(tree,node,&ascii) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(glyph(tree,1,0,"<") && glyph(tree,7,0,".") && glyph(tree,9,0,"."));
    CHECK(state(tree,node).current == 9);
    argand_tree_destroy(tree);
}

static void sizes_and_refusals(void)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    ArgandNodeId box, node, other;
    const ArgandBoxLayout column = {.kind=ARGAND_BOX_LAYOUT_COLUMN};
    CHECK(argand_box_layout_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true},&column,&box) == ARGAND_RESULT_OK);
    /* One row, and every number with the guillemets: 6 + 9 * 3 + 3 * 4. */
    const ArgandPagesOptions twelve = {.count=12,.current=40};
    CHECK(argand_pages_mount(tree,box,interactive,&twelve,&node) == ARGAND_RESULT_OK);
    CHECK(state(tree,node).current == 11);
    area = (ArgandCellSize){200,4};
    publish(tree);
    CHECK(placed(tree,node).columns == 45 && placed(tree,node).rows == 1);
    /* None: an empty row that keys and presses leave alone. */
    const ArgandPagesOptions none = {0};
    CHECK(argand_pages_configure(tree,node,&none) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(state(tree,node).count == 0);
    CHECK(argand_pages_set(tree,node,0) == ARGAND_RESULT_OUT_OF_RANGE);
    /* A count far wider than any screen is measured without counting every page. */
    const ArgandPagesOptions many = {.count=SIZE_MAX,.current=SIZE_MAX - 1};
    CHECK(argand_pages_configure(tree,node,&many) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(placed(tree,node).columns == 200);
    CHECK(argand_tree_set_focus(tree,node) == ARGAND_RESULT_OK);
    publish(tree);
    key(tree,ARGAND_KEY_HOME);
    CHECK(turned(tree) == 0);
    key(tree,ARGAND_KEY_END);
    CHECK(turned(tree) == SIZE_MAX - 1);
    CHECK(glyph(tree,1,0,"\xe2\x80\xb9") && glyph(tree,4,0,"1"));

    /* Refusals change nothing. */
    ArgandControlStyle bad = argand_control_style_default();
    bad.width.ambiguous = (ArgandWidthChoice)99;
    const ArgandPagesOptions refused = {.count=3,.style=&bad};
    CHECK(argand_pages_mount(tree,box,interactive,&refused,&other) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pages_mount(tree,box,interactive,NULL,&other) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pages_configure(tree,node,&refused) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pages_configure(tree,node,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pages_configure(NULL,node,&none) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pages_configure(tree,box,&none) != ARGAND_RESULT_OK);
    CHECK(argand_pages_set(NULL,node,0) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pages_set(tree,box,0) != ARGAND_RESULT_OK);
    ArgandPagesState s;
    CHECK(argand_pages_get(tree,box,&s) != ARGAND_RESULT_OK);
    CHECK(argand_pages_get(tree,node,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pages_get(NULL,node,&s) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(state(tree,node).count == SIZE_MAX && state(tree,node).current == SIZE_MAX - 1);

    const unsigned char eight[8] = {3};
    size_t index;
    CHECK(argand_pages_chosen_decode((ArgandIntentView){.kind=ARGAND_INTENT_PAGES,.payload={(const char *)eight,8}},&index) == ARGAND_RESULT_OK && index == 3);
    CHECK(argand_pages_chosen_decode((ArgandIntentView){.kind=ARGAND_INTENT_PAGES,.payload={(const char *)eight,7}},&index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pages_chosen_decode((ArgandIntentView){.kind=1,.payload={(const char *)eight,8}},&index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pages_chosen_decode((ArgandIntentView){.kind=ARGAND_INTENT_PAGES,.payload={NULL,8}},&index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pages_chosen_decode((ArgandIntentView){.kind=ARGAND_INTENT_PAGES,.payload={(const char *)eight,8}},NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
}

static void release(void *context, void *address, size_t count, size_t alignment)
{
    (void)context; (void)count; (void)alignment;
    free(address);
}

static void *maybe(void *refuse, size_t count, size_t alignment)
{
    (void)alignment;
    return *(bool *)refuse ? NULL : malloc(count);
}

/* Fails the allocation numbered `left` and none after. */
static void *allocate(void *left, size_t count, size_t alignment)
{
    (void)alignment;
    long *n = left;
    return (*n)-- == 0 ? NULL : malloc(count);
}

/* A turn whose intent cannot be staged leaves the page as it was; a mount that cannot allocate mounts nothing. */
static void refused_allocations(void)
{
    bool refuse = false;
    const ArgandAllocator allocator = {.context=&refuse,.allocate=maybe,.release=release};
    ArgandNodeId node, other;
    area = (ArgandCellSize){40,3};
    const ArgandPagesOptions options = {.count=5};
    ArgandTree *tree = with_pages(&allocator,&options,&node);
    const ArgandEvent down = pointer(ARGAND_EVENT_POINTER_DOWN,10,0);
    ArgandDispatchResult result;
    refuse = true;
    CHECK(argand_tree_dispatch(tree,&down,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_ALLOCATION_FAILED);
    refuse = false;
    CHECK(state(tree,node).current == 0);
    argand_tree_destroy(tree);
    /* Each allocation of a mount refused in turn: nothing is mounted, nothing is lost. */
    for (long fail = 0;; ++fail) {
        long left = -1;
        const ArgandAllocator counting = {.context=&left,.allocate=allocate,.release=release};
        CHECK(argand_tree_create(&counting,&tree) == ARGAND_RESULT_OK);
        left = fail;
        const ArgandResult r = argand_pages_mount(tree,(ArgandNodeId){0},interactive,&options,&other);
        left = -1;
        CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_ALLOCATION_FAILED);
        publish(tree);
        CHECK(glyph(tree,4,0,r == ARGAND_RESULT_OK ? "1" : " "));
        argand_tree_destroy(tree);
        if (r == ARGAND_RESULT_OK) break;
        CHECK(fail < 10000);
    }
}

int main(void)
{
    every_page();
    folding();
    sizes_and_refusals();
    refused_allocations();
    printf("pages: ok\n");
    return 0;
}
