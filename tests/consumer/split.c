#include <argand/split.h>
#include <argand/window.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"split consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

/* A part that fills itself with its own letter. */
typedef struct Part { const char *letter; } Part;

static ArgandResult part_paint(const void *context, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const Part *part = context;
    const ArgandCellStyle colors = {.foreground={200,200,200,255},.background={10,20,30,255}};
    ArgandResult result = ARGAND_RESULT_OK;
    for (uint32_t y = 0; y < assigned.rows && result == ARGAND_RESULT_OK; ++y)
        for (uint32_t x = 0; x < assigned.columns && result == ARGAND_RESULT_OK; ++x)
            result = argand_paint_glyph(paint,(ArgandCellPoint){(int32_t)x,(int32_t)y},(ArgandByteView){part->letter,1},1,colors);
    return result;
}

static const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};
static const ArgandMountOptions untouched = {.enabled=true,.focusable=false,.hit_testable=true};
static Part letters[40];
static ArgandCellSize area = {21,3};

static void publish(ArgandTree *tree)
{
    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,area) == ARGAND_RESULT_OK);
}

static void send(ArgandTree *tree, ArgandEvent event)
{
    const ArgandDispatchPolicy policy = {.traverse_focus=true};
    ArgandDispatchResult result;
    const ArgandResult r = argand_tree_dispatch(tree,&event,(ArgandByteView){0},&policy,&result);
    if (r != ARGAND_RESULT_OK) fprintf(stderr,"event %d at %d,%d: %d\n",(int)event.kind,event.data.pointer.position.x,event.data.pointer.position.y,(int)r);
    CHECK(r == ARGAND_RESULT_OK);
    publish(tree);
}

static ArgandEvent pointer_at(ArgandEventKind kind, int32_t x, int32_t y, ArgandTimeUs at)
{
    const uint32_t pressed = kind == ARGAND_EVENT_POINTER_UP ? 0 : ARGAND_BUTTON_PRIMARY;
    const uint32_t button = kind == ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY;
    return (ArgandEvent){.kind=kind,.at=at,.data.pointer={.id=1,.position={x,y},.button=button,.pressed=pressed,.has_position=true}};
}

static ArgandEvent pointer(ArgandEventKind kind, int32_t x, int32_t y) { return pointer_at(kind,x,y,0); }

static void key(ArgandTree *tree, uint32_t k)
{
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_KEY,.data.key={.key=k,.state=ARGAND_KEY_PRESS}});
}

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

/* The parts' sizes, as "a,b,c". */
static const char *sizes(const ArgandTree *tree, ArgandNodeId split)
{
    static char text[256];
    uint32_t out[40];
    size_t count;
    CHECK(argand_split_sizes(tree,split,out,40,&count) == ARGAND_RESULT_OK);
    size_t at = 0;
    for (size_t i = 0; i < count && i < 40; ++i) at += (size_t)snprintf(text + at,sizeof text - at,i ? ",%u" : "%u",out[i]);
    text[at] = 0;
    return text;
}

static bool sized(const ArgandTree *tree, ArgandNodeId split, const char *want)
{
    const char *have = sizes(tree,split);
    if (strcmp(have,want)) fprintf(stderr,"sizes are %s, not %s\n",have,want);
    return !strcmp(have,want);
}

/* The moves since the last call: how many, and the last of them. */
static size_t moves(ArgandTree *tree, ArgandSplitMove *last)
{
    ArgandIntentView intent;
    size_t count = 0;
    while (argand_tree_peek_intent(tree,&intent)) {
        if (intent.kind == ARGAND_INTENT_SPLIT) {
            CHECK(argand_split_move_decode(intent,last) == ARGAND_RESULT_OK);
            ++count;
        }
        argand_tree_pop_intent(tree);
    }
    return count;
}

static ArgandTree *with_parts(const ArgandAllocator *allocator, ArgandMountOptions mount, const ArgandSplitOptions *options,
                              size_t n, ArgandNodeId *split, ArgandNodeId *parts)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(allocator,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_split_mount(tree,(ArgandNodeId){0},mount,options,split) == ARGAND_RESULT_OK);
    for (size_t i = 0; i < n; ++i) {
        const ArgandPanelContentProvider provider = {.context=&letters[i],.preferred={1,1},.paint=part_paint};
        CHECK(argand_panel_content_mount(tree,*split,interactive,&provider,&parts[i]) == ARGAND_RESULT_OK);
    }
    publish(tree);
    return tree;
}

static void sharing(void)
{
    ArgandNodeId split, part[40];
    /* Equal shares of 31 columns: 29 for the parts, the two cells over going to the first two. */
    const ArgandSplitOptions equal = {0};
    area = (ArgandCellSize){31,3};
    ArgandTree *tree = with_parts(NULL,interactive,&equal,3,&split,part);
    CHECK(sized(tree,split,"10,10,9"));
    CHECK(glyph(tree,0,0,"a") && glyph(tree,10,0,"\xe2\x94\x82") && glyph(tree,11,2,"b") && glyph(tree,21,1,"\xe2\x94\x82"));
    CHECK(glyph(tree,30,0,"c"));

    /* Shares of 1, 2 and 1, and least sizes. */
    const double shares[] = {1,2,1};
    const ArgandSplitOptions weighted = {.shares=shares,.count=3};
    CHECK(argand_split_configure(tree,split,&weighted) == ARGAND_RESULT_OK);
    area = (ArgandCellSize){24,3};
    publish(tree);
    CHECK(sized(tree,split,"6,11,5"));
    const uint32_t least[] = {10,1,1};
    const ArgandSplitOptions floor = {.least=least,.count=3};
    CHECK(argand_split_configure(tree,split,&floor) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(sized(tree,split,"10,6,6"));

    /* Too little room: the first parts keep their least sizes and the last gives way, unplaced. */
    const uint32_t five[] = {5,5,5};
    const ArgandSplitOptions tight = {.least=five,.count=3,.ascii=true};
    CHECK(argand_split_configure(tree,split,&tight) == ARGAND_RESULT_OK);
    area = (ArgandCellSize){12,3};
    publish(tree);
    CHECK(sized(tree,split,"5,5,0") && glyph(tree,5,0,"|") && glyph(tree,11,0,"|") && glyph(tree,10,0,"b"));
    area = (ArgandCellSize){8,3};
    publish(tree);
    CHECK(sized(tree,split,"5,2,0") && glyph(tree,7,0,"b"));
    /* An edge with no room after it does not move. */
    CHECK(argand_tree_set_focus(tree,split) == ARGAND_RESULT_OK);
    publish(tree);
    key(tree,' ');
    key(tree,ARGAND_KEY_LEFT);
    ArgandSplitMove move;
    CHECK(moves(tree,&move) == 0 && sized(tree,split,"5,2,0"));
    argand_tree_destroy(tree);

    /* Stacked, with more parts than fit on the stack. */
    const ArgandSplitOptions stacked = {.stacked=true};
    area = (ArgandCellSize){4,79};
    tree = with_parts(NULL,interactive,&stacked,40,&split,part);
    CHECK(sized(tree,split,"1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1"));
    CHECK(glyph(tree,0,0,"a") && glyph(tree,3,1,"\xe2\x94\x80") && glyph(tree,0,2,"b"));
    uint32_t two[2];
    size_t count;
    CHECK(argand_split_sizes(tree,split,two,2,&count) == ARGAND_RESULT_OK && count == 40 && two[1] == 1);
    argand_tree_destroy(tree);
}

static void dragging(void)
{
    ArgandNodeId split, part[2];
    const ArgandSplitOptions options = {0};
    area = (ArgandCellSize){21,3};
    ArgandTree *tree = with_parts(NULL,interactive,&options,2,&split,part);
    CHECK(sized(tree,split,"10,10"));
    /* A part keeps the focus through a drag of the edge. */
    CHECK(argand_tree_set_focus(tree,part[0]) == ARGAND_RESULT_OK);
    publish(tree);
    ArgandSplitMove move;
    send(tree,pointer(ARGAND_EVENT_POINTER_DOWN,10,1));
    ArgandSplitState state;
    CHECK(argand_split_get(tree,split,&state) == ARGAND_RESULT_OK && state.dragged == 0 && state.parts == 2);
    CHECK(moves(tree,&move) == 0 && focused(tree,part[0]));
    send(tree,pointer(ARGAND_EVENT_POINTER_MOVE,14,1));
    CHECK(moves(tree,&move) == 1 && move.edge == 0 && move.at == 14 && !move.done && sized(tree,split,"14,6"));
    send(tree,pointer(ARGAND_EVENT_POINTER_MOVE,30,1));
    CHECK(moves(tree,&move) == 1 && move.at == 19 && sized(tree,split,"19,1"));
    send(tree,pointer(ARGAND_EVENT_POINTER_UP,15,1));
    CHECK(moves(tree,&move) == 1 && move.at == 15 && move.done && sized(tree,split,"15,5") && focused(tree,part[0]));
    CHECK(argand_split_get(tree,split,&state) == ARGAND_RESULT_OK && state.dragged == ARGAND_SPLIT_NONE);
    /* A press on a part is the part's. */
    send(tree,pointer(ARGAND_EVENT_POINTER_DOWN,3,1));
    send(tree,pointer(ARGAND_EVENT_POINTER_UP,3,1));
    CHECK(moves(tree,&move) == 0 && sized(tree,split,"15,5"));

    /* The proportions hold as the split is resized. */
    area = (ArgandCellSize){41,3};
    publish(tree);
    CHECK(sized(tree,split,"30,10") && glyph(tree,30,0,"\xe2\x94\x82"));

    /* A second press on the edge within the double press puts it back; a later one drags. */
    send(tree,pointer_at(ARGAND_EVENT_POINTER_DOWN,30,0,1000000));
    send(tree,pointer_at(ARGAND_EVENT_POINTER_UP,30,0,1000000));
    CHECK(moves(tree,&move) == 1 && move.at == 30 && move.done);
    send(tree,pointer_at(ARGAND_EVENT_POINTER_DOWN,30,0,1300000));
    CHECK(moves(tree,&move) == 1 && move.at == 20 && move.done && sized(tree,split,"20,20"));
    send(tree,pointer_at(ARGAND_EVENT_POINTER_UP,20,0,1300000));
    send(tree,pointer_at(ARGAND_EVENT_POINTER_DOWN,20,0,1400000));
    send(tree,pointer_at(ARGAND_EVENT_POINTER_UP,20,0,1400000));
    send(tree,pointer_at(ARGAND_EVENT_POINTER_DOWN,20,0,1900000));
    CHECK(argand_split_get(tree,split,&state) == ARGAND_RESULT_OK && state.dragged == 0);
    /* The system taking the pointer away ends the drag where it is. */
    send(tree,pointer(ARGAND_EVENT_POINTER_MOVE,25,0));
    moves(tree,&move);
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_POINTER_CANCEL,.data.pointer_cancel={.id=1,.reason=ARGAND_CANCEL_HOST}});
    CHECK(moves(tree,&move) == 1 && move.at == 25 && move.done && sized(tree,split,"25,15"));
    CHECK(argand_split_get(tree,split,&state) == ARGAND_RESULT_OK && state.dragged == ARGAND_SPLIT_NONE);
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_POINTER_CANCEL,.data.pointer_cancel={.id=1,.reason=ARGAND_CANCEL_HOST}});
    CHECK(moves(tree,&move) == 0);

    /* Saved shares from the program: no intent, and a double press still goes back to the configured ones. */
    const double saved[] = {3,1};
    CHECK(argand_split_set(tree,split,saved,2) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(moves(tree,&move) == 0 && sized(tree,split,"30,10"));
    send(tree,pointer_at(ARGAND_EVENT_POINTER_DOWN,30,0,5000000));
    send(tree,pointer_at(ARGAND_EVENT_POINTER_UP,30,0,5000000));
    send(tree,pointer_at(ARGAND_EVENT_POINTER_DOWN,30,0,5000001));
    CHECK(sized(tree,split,"20,20"));
    send(tree,pointer_at(ARGAND_EVENT_POINTER_UP,20,0,5000001));
    argand_tree_destroy(tree);

    /* A split that takes no focus still takes the pointer, with its least sizes. */
    const uint32_t least[] = {4,6};
    const ArgandSplitOptions bounded = {.least=least,.count=2,.double_press_us=1};
    area = (ArgandCellSize){21,3};
    tree = with_parts(NULL,untouched,&bounded,2,&split,part);
    send(tree,pointer(ARGAND_EVENT_POINTER_DOWN,10,0));
    send(tree,pointer(ARGAND_EVENT_POINTER_MOVE,0,0));
    CHECK(sized(tree,split,"4,16"));
    send(tree,pointer(ARGAND_EVENT_POINTER_UP,40,0));
    CHECK(sized(tree,split,"14,6") && !focused(tree,split));
    send(tree,pointer_at(ARGAND_EVENT_POINTER_DOWN,14,0,10));
    send(tree,pointer_at(ARGAND_EVENT_POINTER_UP,14,0,10));
    send(tree,pointer_at(ARGAND_EVENT_POINTER_DOWN,14,0,12));
    CHECK(argand_split_get(tree,split,&state) == ARGAND_RESULT_OK && state.dragged == 0);
    send(tree,pointer_at(ARGAND_EVENT_POINTER_UP,14,0,12));
    argand_tree_destroy(tree);
}

static void keys(void)
{
    ArgandNodeId split, part[3];
    const ArgandSplitOptions options = {0};
    area = (ArgandCellSize){32,3};
    ArgandTree *tree = with_parts(NULL,interactive,&options,3,&split,part);
    CHECK(sized(tree,split,"10,10,10"));
    ArgandSplitMove move;
    /* Keys to a part are the part's. */
    CHECK(argand_tree_set_focus(tree,part[0]) == ARGAND_RESULT_OK);
    publish(tree);
    key(tree,ARGAND_KEY_RIGHT);
    CHECK(moves(tree,&move) == 0);
    CHECK(argand_tree_set_focus(tree,split) == ARGAND_RESULT_OK);
    publish(tree);
    key(tree,ARGAND_KEY_RIGHT);
    CHECK(moves(tree,&move) == 1 && move.edge == 0 && move.at == 11 && move.done && sized(tree,split,"11,9,10"));
    key(tree,ARGAND_KEY_UP);
    key(tree,ARGAND_KEY_LEFT);
    key(tree,ARGAND_KEY_LEFT);
    CHECK(moves(tree,&move) == 2 && sized(tree,split,"9,11,10"));
    key(tree,ARGAND_KEY_HOME);
    CHECK(moves(tree,&move) == 1 && move.at == 1 && sized(tree,split,"1,19,10"));
    key(tree,ARGAND_KEY_HOME);
    CHECK(moves(tree,&move) == 0);
    key(tree,ARGAND_KEY_END);
    CHECK(moves(tree,&move) == 1 && sized(tree,split,"19,1,10"));
    key(tree,ARGAND_KEY_ENTER);
    CHECK(moves(tree,&move) == 1 && move.at == 10 && sized(tree,split,"10,10,10"));
    key(tree,' ');
    key(tree,ARGAND_KEY_RIGHT);
    CHECK(moves(tree,&move) == 1 && move.edge == 1 && sized(tree,split,"10,11,9"));
    key(tree,' ');
    ArgandSplitState state;
    CHECK(argand_split_get(tree,split,&state) == ARGAND_RESULT_OK && state.edge == 0);
    const ArgandEvent shifted = {.kind=ARGAND_EVENT_KEY,.data.key={.key=ARGAND_KEY_RIGHT,.modifiers=ARGAND_MOD_ALT,.state=ARGAND_KEY_PRESS}};
    send(tree,shifted);
    CHECK(moves(tree,&move) == 0);
    argand_tree_destroy(tree);

    /* Stacked, Up and Down move the edge; one part has no edge to move. */
    const ArgandSplitOptions stacked = {.stacked=true};
    area = (ArgandCellSize){6,9};
    tree = with_parts(NULL,interactive,&stacked,2,&split,part);
    CHECK(sized(tree,split,"4,4") && glyph(tree,5,4,"\xe2\x94\x80"));
    CHECK(argand_tree_set_focus(tree,split) == ARGAND_RESULT_OK);
    publish(tree);
    key(tree,ARGAND_KEY_DOWN);
    CHECK(moves(tree,&move) == 1 && sized(tree,split,"5,3") && glyph(tree,0,5,"\xe2\x94\x80"));
    key(tree,ARGAND_KEY_LEFT);
    CHECK(moves(tree,&move) == 0);
    argand_tree_destroy(tree);

    tree = with_parts(NULL,interactive,&options,1,&split,part);
    CHECK(argand_tree_set_focus(tree,split) == ARGAND_RESULT_OK);
    publish(tree);
    key(tree,ARGAND_KEY_RIGHT);
    key(tree,ARGAND_KEY_ENTER);
    CHECK(moves(tree,&move) == 0 && sized(tree,split,"6"));
    CHECK(argand_split_get(tree,split,&state) == ARGAND_RESULT_OK && state.parts == 1 && state.edge == 0);
    argand_tree_destroy(tree);
}

static void refusals(void)
{
    ArgandTree *tree;
    ArgandNodeId split, held;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const double zero[] = {1,0}, negative[] = {-1}, nan[] = {NAN}, inf[] = {INFINITY};
    const ArgandSplitOptions bad[] = {{.shares=zero,.count=2},{.shares=negative,.count=1},{.shares=nan,.count=1},
                                      {.shares=inf,.count=1}};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i)
        CHECK(argand_split_mount(tree,(ArgandNodeId){0},interactive,&bad[i],&split) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_split_mount(tree,(ArgandNodeId){0},interactive,NULL,&split) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandControlStyle invalid = argand_control_style_default();
    invalid.custom_marks = true;
    invalid.marks.button_open.length = ARGAND_MARK_BYTES + 1;
    const ArgandSplitOptions styled = {.style=&invalid};
    CHECK(argand_split_mount(tree,(ArgandNodeId){0},interactive,&styled,&split) == ARGAND_RESULT_INVALID_ARGUMENT);
    const double shares[] = {2,1};
    const ArgandSplitOptions good = {.shares=shares,.count=2};
    CHECK(argand_split_mount(tree,(ArgandNodeId){0},interactive,&good,&split) == ARGAND_RESULT_OK);
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        CHECK(argand_split_configure(tree,split,&bad[i]) == ARGAND_RESULT_INVALID_ARGUMENT);
        CHECK(argand_split_set(tree,split,bad[i].shares,bad[i].count) == ARGAND_RESULT_INVALID_ARGUMENT);
    }
    CHECK(argand_split_set(tree,split,NULL,2) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_split_set(tree,split,NULL,0) == ARGAND_RESULT_OK);
    CHECK(argand_split_set(NULL,split,shares,2) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_split_configure(NULL,split,&good) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandSplitState state;
    uint32_t out[2];
    size_t count;
    CHECK(argand_split_get(tree,split,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_split_get(NULL,split,&state) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_split_sizes(tree,split,NULL,2,&count) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_split_sizes(tree,split,out,2,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_split_sizes(NULL,split,out,2,&count) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_split_sizes(tree,split,NULL,0,&count) == ARGAND_RESULT_OK && count == 0);
    CHECK(argand_split_get(tree,(ArgandNodeId){0},&state) != ARGAND_RESULT_OK);
    CHECK(argand_split_sizes(tree,(ArgandNodeId){0},out,2,&count) != ARGAND_RESULT_OK);
    CHECK(argand_split_set(tree,(ArgandNodeId){0},shares,2) != ARGAND_RESULT_OK);
    CHECK(argand_split_configure(tree,(ArgandNodeId){0},&good) != ARGAND_RESULT_OK);
    CHECK(argand_split_mount(NULL,(ArgandNodeId){0},interactive,&good,&held) != ARGAND_RESULT_OK);
    argand_tree_destroy(tree);

    unsigned char payload[13] = {0};
    ArgandSplitMove move;
    const ArgandIntentView view = {.kind=ARGAND_INTENT_SPLIT,.payload={(const char *)payload,13}};
    CHECK(argand_split_move_decode(view,&move) == ARGAND_RESULT_OK && move.edge == 0 && move.at == 0 && !move.done);
    CHECK(argand_split_move_decode(view,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_split_move_decode((ArgandIntentView){.kind=ARGAND_INTENT_SPLIT + 1,.payload=view.payload},&move) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_split_move_decode((ArgandIntentView){.kind=ARGAND_INTENT_SPLIT,.payload={(const char *)payload,12}},&move) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_split_move_decode((ArgandIntentView){.kind=ARGAND_INTENT_SPLIT,.payload={NULL,13}},&move) == ARGAND_RESULT_INVALID_ARGUMENT);
    payload[12] = 2;
    CHECK(argand_split_move_decode(view,&move) == ARGAND_RESULT_INVALID_ARGUMENT);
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

/* A move whose intent, or whose room for the shares, cannot be had leaves the split as it was. */
static void refused_move(void)
{
    bool refuse = false;
    const ArgandAllocator allocator = {.context=&refuse,.allocate=maybe,.release=release};
    ArgandNodeId split, part[40];
    const ArgandSplitOptions options = {0};
    area = (ArgandCellSize){21,3};
    ArgandTree *tree = with_parts(&allocator,interactive,&options,2,&split,part);
    send(tree,pointer(ARGAND_EVENT_POINTER_DOWN,10,0));
    const ArgandEvent move = pointer(ARGAND_EVENT_POINTER_MOVE,14,0);
    ArgandDispatchResult result;
    refuse = true;
    CHECK(argand_tree_dispatch(tree,&move,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_ALLOCATION_FAILED);
    refuse = false;
    publish(tree);
    CHECK(sized(tree,split,"10,10"));
    send(tree,move);
    CHECK(sized(tree,split,"14,6"));
    /* The cancel cannot be refused: the drag ends untold. */
    const ArgandEvent cancel = {.kind=ARGAND_EVENT_POINTER_CANCEL,.data.pointer_cancel={.id=1,.reason=ARGAND_CANCEL_HOST}};
    refuse = true;
    CHECK(argand_tree_dispatch(tree,&cancel,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_OK);
    refuse = false;
    ArgandSplitState state;
    CHECK(argand_split_get(tree,split,&state) == ARGAND_RESULT_OK && state.dragged == ARGAND_SPLIT_NONE);
    /* Room for more shares than were configured. */
    const ArgandPanelContentProvider provider = {.context=&letters[2],.preferred={1,1},.paint=part_paint};
    CHECK(argand_panel_content_mount(tree,split,interactive,&provider,&part[2]) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(argand_tree_set_focus(tree,split) == ARGAND_RESULT_OK);
    publish(tree);
    const ArgandEvent right = {.kind=ARGAND_EVENT_KEY,.data.key={.key=ARGAND_KEY_RIGHT,.state=ARGAND_KEY_PRESS}};
    const char *before = sizes(tree,split);
    char kept[64];
    snprintf(kept,sizeof kept,"%s",before);
    refuse = true;
    CHECK(argand_tree_dispatch(tree,&right,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_ALLOCATION_FAILED);
    const double three[] = {1,1,1};
    CHECK(argand_split_set(tree,split,three,3) == ARGAND_RESULT_ALLOCATION_FAILED);
    const ArgandSplitOptions configured = {.shares=three,.count=3};
    CHECK(argand_split_configure(tree,split,&configured) == ARGAND_RESULT_ALLOCATION_FAILED);
    refuse = false;
    publish(tree);
    CHECK(sized(tree,split,kept));
    argand_tree_destroy(tree);

    /* Forty parts lay out with the allocator's room, and not without it. */
    tree = with_parts(&allocator,interactive,&options,40,&split,part);
    area = (ArgandCellSize){79,2};
    refuse = true;
    CHECK(argand_tree_publish(tree,area) == ARGAND_RESULT_ALLOCATION_FAILED);
    uint32_t out[1];
    size_t count;
    CHECK(argand_split_sizes(tree,split,out,1,&count) == ARGAND_RESULT_ALLOCATION_FAILED);
    refuse = false;
    publish(tree);
    CHECK(sizes(tree,split)[0] == '1');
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
    const double shares[] = {1,2};
    const ArgandSplitOptions options = {.shares=shares,.count=2};
    for (int configure = 0; configure < 2; ++configure)
        for (long fail = 0;; ++fail) {
            long left = -1;
            const ArgandAllocator allocator = {.context=&left,.allocate=allocate,.release=release};
            ArgandTree *tree;
            ArgandNodeId split;
            CHECK(argand_tree_create(&allocator,&tree) == ARGAND_RESULT_OK);
            if (configure) CHECK(argand_split_mount(tree,(ArgandNodeId){0},interactive,&(ArgandSplitOptions){0},&split) == ARGAND_RESULT_OK);
            left = fail;
            const ArgandResult r = configure ? argand_split_configure(tree,split,&options)
                                             : argand_split_mount(tree,(ArgandNodeId){0},interactive,&options,&split);
            left = -1;
            CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_ALLOCATION_FAILED);
            argand_tree_destroy(tree);
            if (r == ARGAND_RESULT_OK) break;
            CHECK(fail < 10000);
        }
}

int main(void)
{
    for (size_t i = 0; i < 40; ++i) letters[i].letter = &"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMN"[i];
    sharing();
    dragging();
    keys();
    refusals();
    refused_move();
    refused_allocations();
    puts("split: ok");
    return EXIT_SUCCESS;
}
