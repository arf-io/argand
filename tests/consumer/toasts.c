#include <argand/toasts.h>
#include <argand/window.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"toasts consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

/* Content that fills itself with dots and counts the presses that reach it. */
typedef struct Page { int presses; } Page;

static ArgandResult page_paint(const void *context, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)context;
    const ArgandCellStyle colors = {.foreground={200,200,200,255},.background={10,20,30,255}};
    ArgandResult result = ARGAND_RESULT_OK;
    for (uint32_t y = 0; y < assigned.rows && result == ARGAND_RESULT_OK; ++y)
        for (uint32_t x = 0; x < assigned.columns && result == ARGAND_RESULT_OK; ++x)
            result = argand_paint_glyph(paint,(ArgandCellPoint){(int32_t)x,(int32_t)y},(ArgandByteView){".",1},1,colors);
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
static const ArgandCellSize area = {60,24};
static ArgandTimeUs now;

static void publish(ArgandTree *tree)
{
    CHECK(argand_tree_tick(tree,now,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,area) == ARGAND_RESULT_OK);
}

static void click(ArgandTree *tree, int32_t x, int32_t y)
{
    for (int up = 0; up < 2; ++up) {
        const ArgandEvent e = {.kind=up ? ARGAND_EVENT_POINTER_UP : ARGAND_EVENT_POINTER_DOWN,
                               .data.pointer={.id=1,.position={x,y},.button=ARGAND_BUTTON_PRIMARY,
                                              .pressed=up ? 0 : ARGAND_BUTTON_PRIMARY,.has_position=true}};
        ArgandDispatchResult result;
        CHECK(argand_tree_dispatch(tree,&e,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_OK);
    }
    publish(tree);
}

static bool glyph(const ArgandTree *tree, int32_t x, int32_t y, const char *want)
{
    ArgandCellView view;
    if (argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,y},&view) != ARGAND_RESULT_OK) return false;
    const bool same = view.glyph.count == strlen(want) && !memcmp(view.glyph.data,want,view.glyph.count);
    if (!same) fprintf(stderr,"cell %d,%d is '%.*s', not '%s'\n",x,y,(int)view.glyph.count,view.glyph.data,want);
    return same;
}

/* Where a card was placed; a card that is not drawn has no rows. */
static ArgandCellRect where(const ArgandTree *tree, ArgandNodeId card)
{
    ArgandNodeGeometry geometry;
    CHECK(argand_tree_geometry(tree,card,&geometry) == ARGAND_RESULT_OK);
    return geometry.placed ? geometry.bounds : (ArgandCellRect){{0,0},{0,0}};
}

static ArgandToastsState state(const ArgandTree *tree, ArgandNodeId node)
{
    ArgandToastsState s;
    CHECK(argand_toasts_get(tree,node,&s) == ARGAND_RESULT_OK);
    return s;
}

static ArgandNodeId post(ArgandTree *tree, ArgandNodeId node, const char *title, ArgandTimeUs lasts)
{
    ArgandNotificationOptions card = argand_notification_options_default();
    card.id = (uint64_t)title[0];
    card.title = (ArgandByteView){title,strlen(title)};
    card.columns = 20;
    ArgandNodeId out;
    CHECK(argand_toasts_post(tree,node,&card,lasts,&out) == ARGAND_RESULT_OK);
    publish(tree);
    return out;
}

static ArgandTree *with_content(const ArgandAllocator *allocator, Page *page, const ArgandToastsOptions *options, ArgandNodeId *node)
{
    ArgandTree *tree;
    ArgandNodeId content;
    CHECK(argand_tree_create(allocator,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_toasts_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.hit_testable=true},options,node) == ARGAND_RESULT_OK);
    const ArgandPanelContentProvider provider = {.context=page,.preferred={1,1},.paint=page_paint,.event=page_event};
    CHECK(argand_panel_content_mount(tree,*node,interactive,&provider,&content) == ARGAND_RESULT_OK);
    publish(tree);
    return tree;
}

static void stacking(void)
{
    Page page = {0};
    ArgandNodeId node;
    now = 0;
    const ArgandToastsOptions options = {.gap=1,.margin=1};
    ArgandTree *tree = with_content(NULL,&page,&options,&node);
    CHECK(glyph(tree,0,0,".") && glyph(tree,59,23,"."));
    CHECK(state(tree,node).shown == 0 && state(tree,node).waiting == 0);

    /* One card in the bottom end corner, over the content. */
    const ArgandNodeId one = post(tree,node,"One",0);
    const ArgandCellRect a = where(tree,one);
    const int32_t h = (int32_t)a.size.rows;
    CHECK(h > 0 && a.size.columns == 20 && a.origin.x == 39 && a.origin.y == 23 - h);
    CHECK(glyph(tree,0,0,"."));

    /* Newer cards nearer the corner, a row apart; three at most, the oldest waits. */
    const ArgandNodeId two = post(tree,node,"Two",0), three = post(tree,node,"Three",0), four = post(tree,node,"Four",0);
    CHECK(where(tree,four).origin.y == 23 - h && where(tree,three).origin.y == 23 - 2*h - 1);
    CHECK(where(tree,two).origin.y == 23 - 3*h - 2 && where(tree,one).size.rows == 0);
    CHECK(state(tree,node).shown == 3 && state(tree,node).waiting == 1);

    /* A press on a card is the card's; a press beside it is the content's. */
    click(tree,where(tree,four).origin.x,where(tree,four).origin.y);
    CHECK(page.presses == 0);
    click(tree,2,2);
    CHECK(page.presses == 1);

    /* A dismissed card leaves the stack and the waiting one comes back in; the next post removes it. */
    CHECK(argand_notification_dismiss(tree,four) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(where(tree,three).origin.y == 23 - h && where(tree,one).origin.y == 23 - 3*h - 2);
    CHECK(state(tree,node).shown == 3 && state(tree,node).waiting == 0);
    const ArgandNodeId five = post(tree,node,"Five",1000);
    ArgandNotificationState gone;
    CHECK(argand_notification_get(tree,four,&gone) != ARGAND_RESULT_OK);
    CHECK(where(tree,five).origin.y == 23 - h && state(tree,node).waiting == 1);
    /* A card that lasts expires on the tree's time. */
    now = 999;
    publish(tree);
    CHECK(where(tree,five).size.rows > 0);
    now = 1000;
    publish(tree);
    CHECK(where(tree,five).size.rows == 0 && where(tree,one).size.rows > 0 && state(tree,node).waiting == 0);

    /* Other corners. */
    const ArgandToastsOptions top = {.corner=ARGAND_TOASTS_TOP_START,.gap=0,.margin=2};
    CHECK(argand_toasts_configure(tree,node,&top) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(where(tree,three).origin.x == 2 && where(tree,three).origin.y == 2);
    CHECK(where(tree,two).origin.y == 2 + h && where(tree,one).origin.y == 2 + 2*h);
    const ArgandToastsOptions middle = {.corner=ARGAND_TOASTS_BOTTOM_CENTER,.shown=1};
    CHECK(argand_toasts_configure(tree,node,&middle) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(where(tree,three).origin.x == 20 && where(tree,three).origin.y == 24 - h && where(tree,two).size.rows == 0);
    CHECK(state(tree,node).shown == 1 && state(tree,node).waiting == 2);
    const ArgandToastsOptions centre_top = {.corner=ARGAND_TOASTS_TOP_CENTER,.shown=2,.gap=1};
    CHECK(argand_toasts_configure(tree,node,&centre_top) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(where(tree,three).origin.y == 0 && where(tree,two).origin.y == h + 1);
    const ArgandToastsOptions end_top = {.corner=ARGAND_TOASTS_TOP_END,.shown=1};
    CHECK(argand_toasts_configure(tree,node,&end_top) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(where(tree,three).origin.x == 40 && where(tree,three).origin.y == 0);
    const ArgandToastsOptions start = {.corner=ARGAND_TOASTS_BOTTOM_START,.shown=1};
    CHECK(argand_toasts_configure(tree,node,&start) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(where(tree,three).origin.x == 0 && where(tree,three).origin.y == 24 - h);
    /* Margins wider than the node, and a stack taller than it: the cards that do not fit are not drawn. */
    const ArgandToastsOptions wide = {.margin=40};
    CHECK(argand_toasts_configure(tree,node,&wide) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(where(tree,three).size.rows == 0);
    const ArgandToastsOptions tall = {.shown=50,.gap=30};
    CHECK(argand_toasts_configure(tree,node,&tall) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(where(tree,three).origin.y == 24 - h && where(tree,two).size.rows == 0);
    argand_tree_destroy(tree);
}

static void refusals(void)
{
    Page page = {0};
    ArgandNodeId node, other;
    now = 0;
    ArgandTree *tree = with_content(NULL,&page,NULL,&node);
    const ArgandToastsOptions bad = {.corner=(ArgandToastsCorner)6};
    CHECK(argand_toasts_mount(tree,node,interactive,&bad,&other) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_toasts_configure(tree,node,&bad) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_toasts_configure(NULL,node,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_toasts_configure(tree,node,NULL) == ARGAND_RESULT_OK);
    ArgandNotificationOptions card = argand_notification_options_default();
    card.id = 1;
    CHECK(argand_toasts_post(tree,node,NULL,0,&other) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_toasts_post(tree,node,&card,0,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_toasts_post(NULL,node,&card,0,&other) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* A card the notification refuses leaves the cards as they were. */
    card.id = 0;
    CHECK(argand_toasts_post(tree,node,&card,0,&other) != ARGAND_RESULT_OK);
    CHECK(state(tree,node).shown == 0);
    /* The latest time and a long life: the card expires at the end of time, not before the start. */
    card.id = 2;
    now = 5;
    publish(tree);
    ArgandNodeId card_node;
    CHECK(argand_toasts_post(tree,node,&card,UINT64_MAX,&card_node) == ARGAND_RESULT_OK);
    ArgandNotificationState s;
    CHECK(argand_notification_get(tree,card_node,&s) == ARGAND_RESULT_OK && s.expires_at == UINT64_MAX);
    /* Calls on a node that is not toasts. */
    CHECK(argand_toasts_post(tree,card_node,&card,0,&other) != ARGAND_RESULT_OK);
    CHECK(argand_toasts_configure(tree,card_node,NULL) != ARGAND_RESULT_OK);
    ArgandToastsState ts;
    CHECK(argand_toasts_get(tree,card_node,&ts) != ARGAND_RESULT_OK);
    CHECK(argand_toasts_get(tree,node,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_toasts_get(NULL,node,&ts) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);

    /* Toasts with no content take the room they are given. */
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_toasts_mount(tree,(ArgandNodeId){0},interactive,NULL,&node) == ARGAND_RESULT_OK);
    publish(tree);
    ArgandNodeGeometry geometry;
    CHECK(argand_tree_geometry(tree,node,&geometry) == ARGAND_RESULT_OK && geometry.bounds.size.columns == 60);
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

/* Each allocation of a mount refused in turn: nothing is mounted, nothing is lost. */
static void refused_allocations(void)
{
    for (long fail = 0;; ++fail) {
        long left = -1;
        const ArgandAllocator counting = {.context=&left,.allocate=allocate,.release=release};
        ArgandTree *tree;
        ArgandNodeId node;
        CHECK(argand_tree_create(&counting,&tree) == ARGAND_RESULT_OK);
        left = fail;
        const ArgandResult r = argand_toasts_mount(tree,(ArgandNodeId){0},interactive,NULL,&node);
        left = -1;
        CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(argand_tree_publish(tree,area) == ARGAND_RESULT_OK);
        argand_tree_destroy(tree);
        if (r == ARGAND_RESULT_OK) break;
        CHECK(fail < 10000);
    }
}

int main(void)
{
    stacking();
    refusals();
    refused_allocations();
    printf("toasts: ok\n");
    return 0;
}
