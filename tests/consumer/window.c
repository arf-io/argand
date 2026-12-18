#include <argand/window.h>

#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"window consumer line %d: %s\n",__LINE__,#condition); return 1; \
} } while (0)

typedef struct Provider { size_t paints, updates, disposals, focus; bool fail; } Provider;
static ArgandResult content_paint(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    Provider *provider = (Provider *)value;
    ++provider->paints;
    if (provider->fail) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!size.columns || !size.rows) return ARGAND_RESULT_OK;
    return argand_paint_glyph(paint,(ArgandCellPoint){0,0},(ArgandByteView){"A",1},1,
                              (ArgandCellStyle){.foreground={255,255,255,255}});
}
static ArgandResult content_update(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    Provider *provider = value;
    ++provider->updates;
    *reply = (ArgandUpdateReply){.invalidate=ARGAND_INVALIDATE_PAINT};
    return info.now >= 1 ? ARGAND_RESULT_OK : ARGAND_RESULT_INVALID_ARGUMENT;
}
static ArgandResult content_event(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Provider *provider = value;
    (void)reply;
    if (event->kind == ARGAND_EVENT_FOCUS_GAIN && argand_event_phase(context) == ARGAND_EVENT_TARGET)
        ++provider->focus;
    return ARGAND_RESULT_OK;
}
static void content_dispose(void *value) { ++((Provider *)value)->disposals; }

static bool bounds_are(const ArgandTree *tree, ArgandNodeId node, int x, int y, unsigned cols, unsigned rows)
{
    ArgandNodeGeometry g;
    return argand_tree_geometry(tree,node,&g) == ARGAND_RESULT_OK && g.placed &&
           g.bounds.origin.x == x && g.bounds.origin.y == y &&
           g.bounds.size.columns == cols && g.bounds.size.rows == rows;
}

static bool pointer(ArgandTree *tree, ArgandEventKind kind, ArgandTimeUs at, int x, int y)
{
    const ArgandEvent event = {.kind=kind,.at=at,.data.pointer={
        .id=7,.position={x,y},.button=kind==ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY,
        .pressed=kind==ARGAND_EVENT_POINTER_UP ? 0 : ARGAND_BUTTON_PRIMARY,.has_position=true}};
    ArgandDispatchResult result;
    return argand_tree_dispatch(tree,&event,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_OK && result.consumed;
}

static int step_endpoint(void)
{
    ArgandTree *tree;
    ArgandNodeId workspace, window;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_window_workspace_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},
                                        (ArgandCellSize){30,10},&workspace) == ARGAND_RESULT_OK);
    ArgandWindowOptions options = argand_window_options_default();
    options.placement.floating = (ArgandCellRect){{2,1},{8,4}};
    CHECK(argand_window_mount(tree,workspace,(ArgandMountOptions){.enabled=true,.focusable=true,.hit_testable=true},&options,&window) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,1,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_window_animate(tree,window,(ArgandWindowAnimation){.destination={{10,1},{8,4}},.start=2,.duration=UINT64_MAX-2,.easing=ARGAND_STEP_END}) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,UINT64_MAX-1,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){30,10}) == ARGAND_RESULT_OK);
    CHECK(bounds_are(tree,window,2,1,8,4));
    CHECK(argand_tree_next_update(tree).at == UINT64_MAX);
    CHECK(argand_tree_tick(tree,UINT64_MAX,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){30,10}) == ARGAND_RESULT_OK);
    CHECK(bounds_are(tree,window,10,1,8,4));
    argand_tree_destroy(tree);
    return 0;
}

static int rounding_and_chrome(void)
{
    ArgandTree *tree;
    ArgandNodeId workspace, first, upper, hit;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_window_workspace_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},
                                        (ArgandCellSize){30,10},&workspace) == ARGAND_RESULT_OK);
    ArgandWindowOptions options = argand_window_options_default();
    options.placement.floating = (ArgandCellRect){{0,0},{7,1}};
    options.draggable = false;
    CHECK(argand_window_mount(tree,workspace,(ArgandMountOptions){.enabled=true,.focusable=true,.hit_testable=true},&options,&first) == ARGAND_RESULT_OK);
    options.placement.floating.size.columns = 5;
    CHECK(argand_window_mount(tree,workspace,(ArgandMountOptions){.enabled=true,.focusable=true,.hit_testable=true},&options,&upper) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){30,10}) == ARGAND_RESULT_OK);
    CHECK(argand_tree_hit(tree,(ArgandCellPoint){1,0},&hit) == ARGAND_RESULT_OK && hit.slot == upper.slot);
    ArgandEvent secondary = {.kind=ARGAND_EVENT_POINTER_DOWN,.at=1,.data.pointer=
        {.id=2,.position={6,0},.button=ARGAND_BUTTON_SECONDARY,.pressed=ARGAND_BUTTON_SECONDARY,.has_position=true}};
    ArgandDispatchResult result;
    CHECK(argand_tree_dispatch(tree,&secondary,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_OK && !result.consumed);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){30,10}) == ARGAND_RESULT_OK);
    CHECK(argand_tree_hit(tree,(ArgandCellPoint){1,0},&hit) == ARGAND_RESULT_OK && hit.slot == first.slot);

    CHECK(pointer(tree,ARGAND_EVENT_POINTER_DOWN,2,6,0));
    CHECK(pointer(tree,ARGAND_EVENT_POINTER_MOVE,3,8,1));
    CHECK(pointer(tree,ARGAND_EVENT_POINTER_UP,4,8,1));
    CHECK(argand_tree_publish(tree,(ArgandCellSize){30,10}) == ARGAND_RESULT_OK);
    CHECK(bounds_are(tree,first,0,0,9,2));

    CHECK(argand_window_animate(tree,first,(ArgandWindowAnimation){.destination={{-11,11},{20,13}},.start=5,.duration=22,.easing=ARGAND_LINEAR}) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,20,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    ArgandWindowState window;
    CHECK(argand_window_get(tree,first,&window) == ARGAND_RESULT_OK);
    ArgandCellRect pending = window.requested.floating;
    CHECK(pending.origin.x == -8 && pending.origin.y == 8 && pending.size.columns == 17 && pending.size.rows == 10);
    ArgandWindowPlacement placement = window.requested;
    placement.floating = (ArgandCellRect){{0,0},{9,2}};
    CHECK(argand_window_set(tree,first,placement) == ARGAND_RESULT_OK);
    const ArgandTimeUs duration = UINT64_MAX-21;
    CHECK(argand_window_animate(tree,first,(ArgandWindowAnimation){.destination={{INT32_MIN,INT32_MAX},{9,2}},.start=21,.duration=duration,.easing=ARGAND_LINEAR}) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,21+duration/2,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_window_get(tree,first,&window) == ARGAND_RESULT_OK);
    CHECK(window.requested.floating.origin.x == -1073741824 && window.requested.floating.origin.y == 1073741824);
    argand_tree_destroy(tree);
    return 0;
}

static ArgandResult other_paint(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    ++((Provider *)value)->paints;
    (void)size;
    return argand_paint_glyph(paint,(ArgandCellPoint){0,0},(ArgandByteView){"B",1},1,
                              (ArgandCellStyle){.foreground={255,255,255,255}});
}

static bool shows(const ArgandTree *tree, char letter)
{
    ArgandCellView cell;
    return argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){0,0},&cell) == ARGAND_RESULT_OK &&
           cell.glyph.count == 1 && cell.glyph.data[0] == letter;
}

/* A panel's content is replaced in place: the node stays, the old provider is disposed once, and a refusal changes nothing. */
static int content_replaced(void)
{
    const ArgandMountOptions visible = {.enabled=true,.focusable=true,.hit_testable=true};
    ArgandTree *tree;
    ArgandNodeId workspace, node, unset = {0};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    Provider first = {0}, second = {0}, plain = {0};
    ArgandPanelContentProvider a = {.context=&first,.preferred={8,2},.paint=content_paint,.update=content_update,
                                    .event=content_event,.dispose=content_dispose}, b = a, bad = a;
    CHECK(argand_panel_content_mount(tree,unset,visible,NULL,&node) == ARGAND_RESULT_INVALID_ARGUMENT);
    bad.paint = NULL;
    CHECK(argand_panel_content_mount(tree,unset,visible,&bad,&node) == ARGAND_RESULT_INVALID_ARGUMENT && !first.disposals);
    CHECK(argand_panel_content_mount(tree,unset,visible,&a,&node) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,1,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK && first.updates == 1);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,2}) == ARGAND_RESULT_OK && shows(tree,'A'));

    b.context = &second;
    b.paint = other_paint;
    CHECK(argand_panel_content_set(NULL,node,&b) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_panel_content_set(tree,node,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_panel_content_set(tree,node,&bad) == ARGAND_RESULT_INVALID_ARGUMENT);
    bad = b, bad.update = NULL;
    CHECK(argand_panel_content_set(tree,node,&bad) == ARGAND_RESULT_INVALID_ARGUMENT);
    bad = b, bad.event = NULL;
    CHECK(argand_panel_content_set(tree,node,&bad) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_panel_content_set(tree,(ArgandNodeId){.slot=node.slot,.generation=node.generation+1},&b) != ARGAND_RESULT_OK);
    CHECK(!first.disposals && !second.disposals);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,2}) == ARGAND_RESULT_OK && shows(tree,'A'));

    CHECK(argand_panel_content_set(tree,node,&b) == ARGAND_RESULT_OK && first.disposals == 1 && !second.disposals);
    CHECK(argand_tree_tick(tree,2,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK && second.updates == 1 && first.updates == 1);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,2}) == ARGAND_RESULT_OK && shows(tree,'B'));
    /* The same context again is still owned, so it is not disposed. */
    b.paint = content_paint;
    CHECK(argand_panel_content_set(tree,node,&b) == ARGAND_RESULT_OK && !second.disposals);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,2}) == ARGAND_RESULT_OK && shows(tree,'A'));
    argand_tree_destroy(tree);
    CHECK(first.disposals == 1 && second.disposals == 1);

    /* Another component's node is not panel content. */
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_window_workspace_mount(tree,unset,visible,(ArgandCellSize){8,2},&workspace) == ARGAND_RESULT_OK);
    const ArgandPanelContentProvider still = {.context=&plain,.preferred={8,2},.paint=content_paint};
    CHECK(argand_panel_content_set(tree,workspace,&still) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
    return 0;
}

static bool same_node(ArgandNodeId a, ArgandNodeId b) { return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation; }

/* The workspace's windows: 64 at the stock limit, past it refused; raised to 100, every one is mounted and the one
 * raised last is on top (the order grows past its first room as they are raised); a limit below what the workspace
 * holds is refused. */
static int many_windows(void)
{
    const ArgandMountOptions visible = {.enabled=true,.focusable=true,.hit_testable=true};
    for (unsigned most = 0; most <= 100; most += 100) {
        ArgandTree *tree;
        CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
        ArgandNodeId workspace, windows[101];
        CHECK(argand_window_workspace_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true},(ArgandCellSize){40,12},&workspace) == ARGAND_RESULT_OK);
        if (most) CHECK(argand_window_workspace_set_max_windows(tree,workspace,most) == ARGAND_RESULT_OK);
        const unsigned limit = most ? most : ARGAND_WINDOW_MAX_WINDOWS;
        ArgandWindowOptions o = argand_window_options_default();
        o.placement.floating = (ArgandCellRect){{2,2},{10,5}};
        for (unsigned i = 0; i < limit; ++i) CHECK(argand_window_mount(tree,workspace,visible,&o,&windows[i]) == ARGAND_RESULT_OK);
        CHECK(argand_window_mount(tree,workspace,visible,&o,&windows[limit]) == ARGAND_RESULT_OUT_OF_RANGE);
        CHECK(argand_window_workspace_set_max_windows(tree,workspace,limit - 1) == ARGAND_RESULT_OUT_OF_RANGE);
        CHECK(argand_window_workspace_set_max_windows(tree,workspace,most) == ARGAND_RESULT_OK);
        /* The last mounted is on top; then one from the middle is raised, then every one, then the fourth. */
        ArgandNodeId hit;
        CHECK(argand_tree_publish(tree,(ArgandCellSize){40,12}) == ARGAND_RESULT_OK);
        CHECK(argand_tree_hit(tree,(ArgandCellPoint){5,4},&hit) == ARGAND_RESULT_OK && same_node(hit,windows[limit - 1]));
        CHECK(argand_window_focus(tree,windows[limit / 2],(ArgandNodeId){0}) == ARGAND_RESULT_OK);
        CHECK(argand_tree_publish(tree,(ArgandCellSize){40,12}) == ARGAND_RESULT_OK);
        CHECK(argand_tree_hit(tree,(ArgandCellPoint){5,4},&hit) == ARGAND_RESULT_OK && same_node(hit,windows[limit / 2]));
        for (unsigned i = 0; i < limit; ++i) CHECK(argand_window_focus(tree,windows[i],(ArgandNodeId){0}) == ARGAND_RESULT_OK);
        CHECK(argand_window_focus(tree,windows[3],(ArgandNodeId){0}) == ARGAND_RESULT_OK);
        CHECK(argand_tree_publish(tree,(ArgandCellSize){40,12}) == ARGAND_RESULT_OK);
        CHECK(argand_tree_hit(tree,(ArgandCellPoint){5,4},&hit) == ARGAND_RESULT_OK && same_node(hit,windows[3]));
        /* One removed leaves room for one more. */
        CHECK(argand_tree_remove(tree,windows[0]) == ARGAND_RESULT_OK);
        CHECK(argand_window_mount(tree,workspace,visible,&o,&windows[0]) == ARGAND_RESULT_OK);
        CHECK(argand_tree_publish(tree,(ArgandCellSize){40,12}) == ARGAND_RESULT_OK);
        argand_tree_destroy(tree);
    }
    return 0;
}

int main(void)
{
    CHECK(many_windows() == 0);
    CHECK(content_replaced() == 0);
    CHECK(step_endpoint() == 0);
    CHECK(rounding_and_chrome() == 0);
    const ArgandMountOptions visible = {.enabled=true,.focusable=true,.hit_testable=true};
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    ArgandNodeId workspace, window, dock, provider;
    CHECK(argand_window_workspace_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},
                                        (ArgandCellSize){40,16},&workspace) == ARGAND_RESULT_OK);
    ArgandWindowOptions main = argand_window_options_default();
    char title[] = "Gauge";
    main.panel.title.text = (ArgandByteView){title,strlen(title)};
    main.placement.floating = (ArgandCellRect){{10,2},{13,7}};
    CHECK(argand_window_mount(tree,workspace,visible,&main,&window) == ARGAND_RESULT_OK);
    title[0] = 'X';
    ArgandWindowOptions sidebar = argand_window_options_default();
    sidebar.placement.dock = ARGAND_WINDOW_DOCK_LEFT;
    sidebar.placement.dock_extent = 6;
    CHECK(argand_window_mount(tree,workspace,visible,&sidebar,&dock) == ARGAND_RESULT_OK);
    Provider state = {0};
    const ArgandPanelContentProvider feed = {
        .context=&state,.preferred={8,2},.paint=content_paint,.update=content_update,.event=content_event,.dispose=content_dispose
    };
    CHECK(argand_panel_content_mount(tree,window,visible,&feed,&provider) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,1,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK && state.updates == 1);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){40,16}) == ARGAND_RESULT_OK);
    CHECK(bounds_are(tree,dock,0,0,6,16));
    CHECK(bounds_are(tree,window,10,2,13,7));
    CHECK(bounds_are(tree,provider,11,3,11,5));
    ArgandCellView cell;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){11,2},&cell) == ARGAND_RESULT_OK);
    CHECK(cell.glyph.count == 1 && cell.glyph.data[0] == 'G');
    CHECK(argand_window_focus(tree,dock,(ArgandNodeId){0}) == ARGAND_RESULT_OK && argand_tree_focus(tree).slot == dock.slot);

    CHECK(pointer(tree,ARGAND_EVENT_POINTER_DOWN,2,12,2));
    CHECK(argand_tree_capture(tree,7).slot == window.slot && argand_tree_focus(tree).slot == window.slot);
    CHECK(pointer(tree,ARGAND_EVENT_POINTER_MOVE,3,15,4));
    CHECK(bounds_are(tree,window,10,2,13,7));
    CHECK(argand_tree_publish(tree,(ArgandCellSize){40,16}) == ARGAND_RESULT_OK);
    CHECK(bounds_are(tree,window,13,4,13,7));
    CHECK(pointer(tree,ARGAND_EVENT_POINTER_UP,4,15,4));
    CHECK(!argand_tree_capture(tree,7).tree);
    CHECK(pointer(tree,ARGAND_EVENT_POINTER_DOWN,5,25,10));
    CHECK(pointer(tree,ARGAND_EVENT_POINTER_MOVE,6,28,11));
    CHECK(pointer(tree,ARGAND_EVENT_POINTER_UP,7,28,11));
    CHECK(argand_tree_publish(tree,(ArgandCellSize){40,16}) == ARGAND_RESULT_OK);
    CHECK(bounds_are(tree,window,13,4,16,8));

    CHECK(argand_window_animate(tree,window,(ArgandWindowAnimation){.destination={{17,6},{18,10}},.start=8,.duration=40000,.easing=ARGAND_LINEAR}) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,20008,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    const ArgandFrame *pressed = argand_tree_frame(tree);
    state.fail = true;
    CHECK(argand_tree_publish(tree,(ArgandCellSize){40,16}) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    CHECK(argand_tree_frame(tree) == pressed && bounds_are(tree,window,13,4,16,8));
    state.fail = false;
    CHECK(argand_tree_publish(tree,(ArgandCellSize){40,16}) == ARGAND_RESULT_OK);
    CHECK(bounds_are(tree,window,15,5,17,9));
    CHECK(argand_window_focus(tree,window,provider) == ARGAND_RESULT_OK && argand_tree_focus(tree).slot == provider.slot);

    CHECK(state.focus == 1);

    ArgandWindowState mode;
    CHECK(argand_window_get(tree,window,&mode) == ARGAND_RESULT_OK && mode.animating);
    mode.requested.mode = ARGAND_WINDOW_MAXIMIZED;
    CHECK(argand_window_set(tree,window,mode.requested) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){34,12}) == ARGAND_RESULT_OK);
    CHECK(bounds_are(tree,window,6,0,28,12));
    mode.requested.mode = ARGAND_WINDOW_MINIMIZED;
    CHECK(argand_window_set(tree,window,mode.requested) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){34,12}) == ARGAND_RESULT_OK);
    CHECK(argand_window_get(tree,window,&mode) == ARGAND_RESULT_OK && !mode.published.placed);
    CHECK(!argand_tree_focus(tree).tree && state.disposals == 0);
    CHECK(argand_window_focus(tree,dock,(ArgandNodeId){0}) == ARGAND_RESULT_OK);
    mode.requested.mode = ARGAND_WINDOW_NORMAL;
    CHECK(argand_window_set(tree,window,mode.requested) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){34,12}) == ARGAND_RESULT_OK);
    CHECK(bounds_are(tree,window,15,5,17,9));
    ArgandWindowPlacement offscreen = mode.requested;
    offscreen.floating.origin.x = INT32_MAX;
    CHECK(argand_window_set(tree,window,offscreen) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){34,12}) == ARGAND_RESULT_OK);
    CHECK(argand_window_get(tree,window,&mode) == ARGAND_RESULT_OK && !mode.published.placed);
    CHECK(argand_tree_remove(tree,window) == ARGAND_RESULT_OK && state.disposals == 1);
    CHECK(argand_window_get(tree,window,&mode) == ARGAND_RESULT_STALE_REFERENCE);
    argand_tree_destroy(tree);
    CHECK(state.disposals == 1);
    return 0;
}
