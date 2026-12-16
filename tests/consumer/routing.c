#include <argand/component.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"Routing consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

typedef struct Seen {
    char node;
    ArgandEventKind kind;
    ArgandEventPhase phase;
    ArgandPointerId pointer;
    ArgandCancelReason reason;
    ArgandCellPoint local;
    bool positioned;
} Seen;

typedef struct App {
    ArgandTree *tree;
    Seen seen[64];
    size_t count, text_count;
    char text[16];
    bool verify_cleared;
} App;

typedef struct Part {
    App *app;
    char name;
    ArgandNodeId id;
    size_t disposals;
    bool capture, release, mask, hide, fail_paint, consume_preview, fail_bubble, fail_target;
    bool consume_key, focus_on_press, fail_down_bubble, release_on_up;
} Part;

typedef struct Rig {
    App app;
    Part root, left, right, child, peer;
} Rig;

static const ArgandNodeId none = {0};

static bool same(ArgandNodeId a, ArgandNodeId b)
{
    return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation;
}

static ArgandResult measure(const void *value, ArgandMeasureContext *context, ArgandConstraints limits,
                            ArgandCellSize *out)
{
    (void)value;
    ArgandNodeId child = {0};
    for (size_t i = 0; i < argand_measure_child_count(context); ++i) {
        ArgandResult result = argand_measure_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        ArgandCellSize preferred;
        result = argand_measure_child(context,child,limits,&preferred);
        if (result != ARGAND_RESULT_OK) return result;
    }
    *out = (ArgandCellSize){limits.columns.min,limits.rows.min};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)assigned;
    const Part *part = value;
    if (part->hide) return ARGAND_RESULT_OK;
    const ArgandRowSpan spans[] = {{.first={0,0},.columns=2},{.first={1,1},.columns=1}};
    const ArgandClipMask mask = {.spans=spans,.count=2};
    ArgandNodeId child = {0};
    for (size_t i = 0; i < argand_layout_child_count(context); ++i) {
        ArgandResult result = argand_layout_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        const ArgandCellRect bounds = part->name == 'R' ?
            (ArgandCellRect){{(int32_t)(6*i),0},{5,4}} : (ArgandCellRect){{1,1},{3,2}};
        result = argand_layout_place(context,child,bounds,(int32_t)(3 - i),part->mask ? &mask : NULL);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *value, ArgandPaintContext *context, ArgandCellSize assigned)
{
    (void)assigned;
    const Part *part = value;
    if (part->fail_paint) {
        const ArgandResult result = argand_paint_fill(context,(ArgandCellRect){{0,0},{1,1}},(ArgandRgba){255,0,0,255});
        return result == ARGAND_RESULT_OK ? ARGAND_RESULT_UNSUPPORTED_CAPABILITY : result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult event(void *value, ArgandEventContext *context, const ArgandEvent *input, ArgandEventReply *reply)
{
    Part *part = value;
    App *app = part->app;
    CHECK(app->count < sizeof(app->seen)/sizeof(app->seen[0]));
    Seen *seen = &app->seen[app->count++];
    *seen = (Seen){.node=part->name,.kind=input->kind,.phase=argand_event_phase(context)};
    seen->positioned = argand_event_local_position(context,&seen->local);
    if (input->kind == ARGAND_EVENT_POINTER_CANCEL) {
        seen->pointer = input->data.pointer_cancel.id;
        seen->reason = input->data.pointer_cancel.reason;
        CHECK(same(argand_tree_capture(app->tree,seen->pointer),none));
        if (app->verify_cleared) {
            CHECK(same(argand_tree_capture(app->tree,5),none) && same(argand_tree_capture(app->tree,7),none));
            CHECK(same(argand_tree_focus(app->tree),none));
        }
        CHECK(argand_tree_set_focus(app->tree,part->id) == ARGAND_RESULT_WRONG_PHASE);
        reply->capture = ARGAND_CAPTURE_TAKE;
    }
    if (input->kind == ARGAND_EVENT_POINTER_UP) {
        if (seen->phase == ARGAND_EVENT_PREVIEW && part->consume_preview) reply->consume = true;
        if (seen->phase == ARGAND_EVENT_BUBBLE && part->fail_bubble) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        if (seen->phase == ARGAND_EVENT_TARGET && part->fail_target) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        if (seen->phase == ARGAND_EVENT_TARGET && part->release_on_up) reply->capture = ARGAND_CAPTURE_RELEASE;
    }
    if (input->kind == ARGAND_EVENT_POINTER_DOWN && seen->phase == ARGAND_EVENT_TARGET) {
        if (part->capture) reply->capture = ARGAND_CAPTURE_TAKE;
        if (part->focus_on_press) {
            reply->focus = true;
            reply->invalidate = ARGAND_INVALIDATE_PAINT;
            return argand_event_emit(context,42,(ArgandByteView){"down",4});
        }
    }
    if (input->kind == ARGAND_EVENT_POINTER_DOWN && seen->phase == ARGAND_EVENT_BUBBLE &&
        part->fail_down_bubble) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (input->kind == ARGAND_EVENT_POINTER_MOVE && seen->phase == ARGAND_EVENT_TARGET && part->release)
        reply->capture = ARGAND_CAPTURE_RELEASE;
    if (input->kind == ARGAND_EVENT_KEY && seen->phase == ARGAND_EVENT_TARGET && part->consume_key)
        reply->consume = true;
    if ((input->kind == ARGAND_EVENT_TEXT || input->kind == ARGAND_EVENT_PASTE) &&
        seen->phase == ARGAND_EVENT_TARGET) {
        CHECK(input->data.text.count < sizeof(app->text));
        memcpy(app->text,input->data.text.data,input->data.text.count);
        app->text_count = input->data.text.count;
    }
    return ARGAND_RESULT_OK;
}

static void dispose(void *value)
{
    Part *part = value;
    ++part->disposals;
}

static void mount(App *app, Part *part, ArgandNodeId parent, char name, bool interactive)
{
    *part = (Part){.app=app,.name=name};
    const ArgandComponentOps ops = {.measure=measure,.layout=layout,.update=NULL,.paint=paint,.event=event,.dispose=dispose};
    const ArgandMountOptions options = {.enabled=true,.focusable=interactive,.hit_testable=interactive};
    CHECK(argand_tree_mount(app->tree,parent,&ops,part,options,&part->id) == ARGAND_RESULT_OK);
}

static void prepare(Rig *rig, bool peer)
{
    *rig = (Rig){0};
    CHECK(argand_tree_create(NULL,&rig->app.tree) == ARGAND_RESULT_OK);
    mount(&rig->app,&rig->root,none,'R',false);
    mount(&rig->app,&rig->left,rig->root.id,'A',false);
    mount(&rig->app,&rig->right,rig->root.id,'B',false);
    mount(&rig->app,&rig->child,rig->left.id,'C',true);
    if (peer) mount(&rig->app,&rig->peer,rig->right.id,'D',true);
    rig->child.capture = true;
    CHECK(argand_tree_publish(rig->app.tree,(ArgandCellSize){12,4}) == ARGAND_RESULT_OK);
}

static ArgandDispatchResult pointer(App *app, ArgandEventKind kind, ArgandPointerId id, int32_t x, int32_t y,
                                    uint32_t button, uint32_t pressed, ArgandResult expected)
{
    const ArgandEvent input = {.kind=kind,.at=25,.data.pointer={.id=id,.position={x,y},.button=button,.pressed=pressed,.has_position=true,.modifiers=0}};
    ArgandDispatchResult result = {0};
    CHECK(argand_tree_dispatch(app->tree,&input,(ArgandByteView){0},NULL,&result) == expected);
    return result;
}

static void press(Rig *rig, ArgandPointerId id)
{
    CHECK(same(pointer(&rig->app,ARGAND_EVENT_POINTER_DOWN,id,1,1,ARGAND_BUTTON_PRIMARY,
                       ARGAND_BUTTON_PRIMARY,ARGAND_RESULT_OK).target,rig->child.id));
    CHECK(same(argand_tree_capture(rig->app.tree,id),rig->child.id));
}

static void path(const App *app, const char *nodes)
{
    CHECK(app->count == strlen(nodes));
    for (size_t i = 0; i < app->count; ++i) CHECK(app->seen[i].node == nodes[i]);
    if (app->count == 5) {
        CHECK(app->seen[0].phase == ARGAND_EVENT_PREVIEW && app->seen[1].phase == ARGAND_EVENT_PREVIEW);
        CHECK(app->seen[2].phase == ARGAND_EVENT_TARGET);
        CHECK(app->seen[3].phase == ARGAND_EVENT_BUBBLE && app->seen[4].phase == ARGAND_EVENT_BUBBLE);
    }
}

static void final_pointer_release_retires_capture_after_route_error(void)
{
    Rig rig;
    prepare(&rig,false);
    App *app = &rig.app;
    press(&rig,7);
    app->count = 0;
    pointer(app,ARGAND_EVENT_POINTER_MOVE,7,-4,9,0,ARGAND_BUTTON_PRIMARY,ARGAND_RESULT_OK);
    path(app,"RACAR");
    CHECK(app->seen[2].positioned && app->seen[2].local.x == -5 && app->seen[2].local.y == 8);
    app->count = 0;
    pointer(app,ARGAND_EVENT_POINTER_MOVE,7,INT32_MIN,9,0,ARGAND_BUTTON_PRIMARY,ARGAND_RESULT_OK);
    path(app,"RACAR");
    CHECK(!app->seen[2].positioned);

    app->count = 0;
    rig.root.consume_preview = true;
    CHECK(pointer(app,ARGAND_EVENT_POINTER_UP,7,-4,9,ARGAND_BUTTON_PRIMARY,0,ARGAND_RESULT_OK).consumed);
    path(app,"RC");
    CHECK(app->seen[1].kind == ARGAND_EVENT_POINTER_CANCEL && app->seen[1].pointer == 7);
    CHECK(app->seen[1].reason == ARGAND_CANCEL_ROUTE_INTERRUPTED);

    rig.root.consume_preview = false;
    press(&rig,7);
    rig.left.fail_bubble = true;
    app->count = 0;
    pointer(app,ARGAND_EVENT_POINTER_UP,7,1,1,ARGAND_BUTTON_PRIMARY,0,ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    path(app,"RACA");
    CHECK(same(argand_tree_capture(app->tree,7),none));

    rig.left.fail_bubble = false;
    press(&rig,7);
    rig.child.fail_target = true;
    app->count = 0;
    pointer(app,ARGAND_EVENT_POINTER_UP,7,1,1,ARGAND_BUTTON_PRIMARY,0,ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    path(app,"RACC");
    CHECK(app->seen[3].kind == ARGAND_EVENT_POINTER_CANCEL);

    rig.child.fail_target = false;
    press(&rig,7);
    pointer(app,ARGAND_EVENT_POINTER_DOWN,7,1,1,ARGAND_BUTTON_SECONDARY,
            ARGAND_BUTTON_PRIMARY | ARGAND_BUTTON_SECONDARY,ARGAND_RESULT_OK);
    app->count = 0;
    rig.root.consume_preview = true;
    CHECK(pointer(app,ARGAND_EVENT_POINTER_UP,7,1,1,ARGAND_BUTTON_PRIMARY,
                  ARGAND_BUTTON_SECONDARY,ARGAND_RESULT_OK).consumed);
    path(app,"RC");
    CHECK(app->seen[1].kind == ARGAND_EVENT_POINTER_CANCEL);
    CHECK(app->seen[1].reason == ARGAND_CANCEL_ROUTE_INTERRUPTED);
    CHECK(same(argand_tree_capture(app->tree,7),none));
    app->count = 0;
    CHECK(pointer(app,ARGAND_EVENT_POINTER_UP,7,1,1,ARGAND_BUTTON_SECONDARY,0,ARGAND_RESULT_OK).consumed);
    CHECK(app->count == 0);
    argand_tree_destroy(app->tree);
}

static void capture_outside_clip_then_cancel_before_focus_loss(void)
{
    for (unsigned remove = 0; remove < 2; ++remove) {
        Rig rig;
        prepare(&rig,false);
        App *app = &rig.app;
        CHECK(argand_tree_set_focus(app->tree,rig.child.id) == ARGAND_RESULT_OK);
        press(&rig,7);
        press(&rig,5);
        app->count = 0;
        app->verify_cleared = true;
        if (remove) CHECK(argand_tree_remove(app->tree,rig.child.id) == ARGAND_RESULT_OK);
        else {
            rig.left.hide = true;
            CHECK(argand_tree_publish(app->tree,(ArgandCellSize){12,4}) == ARGAND_RESULT_OK);
        }
        path(app,"CCC");
        CHECK(app->seen[0].kind == ARGAND_EVENT_POINTER_CANCEL && app->seen[0].pointer == 5);
        CHECK(app->seen[1].kind == ARGAND_EVENT_POINTER_CANCEL && app->seen[1].pointer == 7);
        CHECK(app->seen[0].reason == (remove ? ARGAND_CANCEL_REMOVED : ARGAND_CANCEL_INELIGIBLE));
        CHECK(app->seen[2].kind == ARGAND_EVENT_FOCUS_LOSS);
        CHECK(rig.child.disposals == remove);
        if (!remove) {
            app->verify_cleared = false;
            rig.left.hide = false;
            CHECK(argand_tree_publish(app->tree,(ArgandCellSize){12,4}) == ARGAND_RESULT_OK);
            app->count = 0;
            CHECK(pointer(app,ARGAND_EVENT_POINTER_MOVE,7,1,1,0,ARGAND_BUTTON_PRIMARY,ARGAND_RESULT_OK).consumed);
            CHECK(pointer(app,ARGAND_EVENT_POINTER_UP,7,1,1,ARGAND_BUTTON_PRIMARY,0,ARGAND_RESULT_OK).consumed);
            CHECK(!app->count);
            press(&rig,7);
        }
        argand_tree_destroy(app->tree);
    }
}

static void reparent_switches_committed_path_and_geometry_together(void)
{
    Rig rig;
    prepare(&rig,false);
    App *app = &rig.app;
    CHECK(argand_tree_set_focus(app->tree,rig.child.id) == ARGAND_RESULT_OK);
    press(&rig,5);
    CHECK(argand_tree_move(app->tree,rig.child.id,rig.right.id) == ARGAND_RESULT_OK);
    rig.child.fail_paint = true;
    CHECK(argand_tree_publish(app->tree,(ArgandCellSize){12,4}) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    app->count = 0;
    pointer(app,ARGAND_EVENT_POINTER_MOVE,5,7,1,0,ARGAND_BUTTON_PRIMARY,ARGAND_RESULT_OK);
    path(app,"RACAR");
    CHECK(app->seen[2].local.x == 6);
    rig.child.fail_paint = false;
    CHECK(argand_tree_publish(app->tree,(ArgandCellSize){12,4}) == ARGAND_RESULT_OK);
    app->count = 0;
    pointer(app,ARGAND_EVENT_POINTER_MOVE,5,7,1,0,ARGAND_BUTTON_PRIMARY,ARGAND_RESULT_OK);
    path(app,"RBCBR");
    CHECK(app->seen[2].local.x == 0 && same(argand_tree_capture(app->tree,5),rig.child.id));
    CHECK(same(argand_tree_focus(app->tree),rig.child.id));

    CHECK(argand_tree_move(app->tree,rig.child.id,rig.left.id) == ARGAND_RESULT_OK);
    rig.child.fail_paint = true;
    CHECK(argand_tree_publish(app->tree,(ArgandCellSize){12,4}) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    app->count = 0;
    CHECK(argand_tree_remove(app->tree,rig.right.id) == ARGAND_RESULT_OK);
    path(app,"CC");
    CHECK(app->seen[0].kind == ARGAND_EVENT_POINTER_CANCEL && app->seen[1].kind == ARGAND_EVENT_FOCUS_LOSS);
    CHECK(same(argand_tree_focus(app->tree),none) && same(argand_tree_capture(app->tree,5),none));
    CHECK(!rig.child.disposals);
    rig.child.fail_paint = false;
    CHECK(argand_tree_publish(app->tree,(ArgandCellSize){12,4}) == ARGAND_RESULT_OK);
    argand_tree_destroy(app->tree);
}

static ArgandDispatchResult dispatch(App *app, ArgandEvent input, ArgandByteView associated, const ArgandDispatchPolicy *policy)
{
    ArgandDispatchResult out;
    CHECK(argand_tree_dispatch(app->tree,&input,associated,policy,&out) == ARGAND_RESULT_OK);
    return out;
}

static void focus_and_shortcuts(void)
{
    Rig rig;
    prepare(&rig,true);
    App *app = &rig.app;
    const ArgandKeyChord reserved = {.key=ARGAND_KEY_TAB,.modifiers=ARGAND_MOD_SHIFT};
    const ArgandDispatchPolicy policy = {.reserved=&reserved,.reserved_count=1,.traverse_focus=true};
    const ArgandByteView no_text = {0};
    CHECK(argand_tree_set_focus(app->tree,rig.child.id) == ARGAND_RESULT_OK);
    press(&rig,5);
    press(&rig,7);
    app->count = 0;
    dispatch(app,(ArgandEvent){.kind=ARGAND_EVENT_POINTER_CANCEL,.data.pointer_cancel={.id=5,.reason=ARGAND_CANCEL_HOST}},
             no_text,NULL);
    path(app,"C");
    CHECK(same(argand_tree_capture(app->tree,7),rig.child.id) && same(argand_tree_focus(app->tree),rig.child.id));
    app->count = 0;
    dispatch(app,(ArgandEvent){.kind=ARGAND_EVENT_HOST_CANCEL,.data.reason=ARGAND_CANCEL_HOST},no_text,NULL);
    path(app,"CC");
    CHECK(app->seen[0].pointer == 7 && app->seen[1].kind == ARGAND_EVENT_FOCUS_LOSS);

    app->count = 0;
    ArgandEvent tab = {.kind=ARGAND_EVENT_KEY,.data.key={.key=ARGAND_KEY_TAB,.modifiers=ARGAND_MOD_SHIFT,.state=ARGAND_KEY_PRESS}};
    CHECK(dispatch(app,tab,(ArgandByteView){"x",1},&policy).reserved);
    CHECK(!app->count && same(argand_tree_focus(app->tree),none));
    const ArgandEvent text = {.kind=ARGAND_EVENT_TEXT,.data.text={"é",2}};
    const ArgandEvent paste = {.kind=ARGAND_EVENT_PASTE,.data.text={"a\0b",3}};
    CHECK(same(dispatch(app,text,no_text,NULL).target,none));
    CHECK(same(dispatch(app,paste,no_text,NULL).target,none));
    CHECK(!app->count);
    tab.data.key.modifiers = 0;
    CHECK(dispatch(app,tab,no_text,&policy).consumed);
    CHECK(same(argand_tree_focus(app->tree),rig.child.id));
    CHECK(same(dispatch(app,text,no_text,NULL).target,rig.child.id));
    CHECK(app->text_count == 2 && !memcmp(app->text,"é",2));
    CHECK(same(dispatch(app,paste,no_text,NULL).target,rig.child.id));
    CHECK(app->text_count == 3 && !memcmp(app->text,"a\0b",3));
    const ArgandEvent letter = {.kind=ARGAND_EVENT_KEY,.data.key={.key='a',.modifiers=0,.state=ARGAND_KEY_PRESS}};
    CHECK(dispatch(app,letter,(ArgandByteView){"a",1},NULL).text_delivered);
    rig.child.consume_key = true;
    ArgandDispatchResult consumed = dispatch(app,letter,(ArgandByteView){"b",1},NULL);
    CHECK(consumed.consumed && !consumed.text_delivered && app->text[0] == 'a');
    rig.child.consume_key = false;
    dispatch(app,tab,no_text,&policy);
    CHECK(same(argand_tree_focus(app->tree),rig.peer.id));
    CHECK(argand_tree_focus_advance(app->tree,true) == ARGAND_RESULT_OK);
    CHECK(same(argand_tree_focus(app->tree),rig.child.id));
    CHECK(argand_tree_focus_advance(app->tree,true) == ARGAND_RESULT_OK);
    CHECK(same(argand_tree_focus(app->tree),rig.peer.id));

    const size_t before = app->count;
    const ArgandEvent malformed = {.kind=ARGAND_EVENT_TEXT,.data.text={"\xff",1}};
    ArgandDispatchResult out = {.reserved=true};
    CHECK(argand_tree_dispatch(app->tree,&malformed,no_text,NULL,&out) == ARGAND_RESULT_INVALID_ARGUMENT);
    pointer(app,ARGAND_EVENT_POINTER_MOVE,2,1,1,0,ARGAND_BUTTON_PRIMARY,ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(out.reserved && app->count == before && same(argand_tree_focus(app->tree),rig.peer.id));
    argand_tree_destroy(app->tree);
}

static void masked_hit_and_early_release(void)
{
    Rig rig;
    prepare(&rig,false);
    App *app = &rig.app;
    rig.left.mask = true;
    CHECK(argand_tree_publish(app->tree,(ArgandCellSize){12,4}) == ARGAND_RESULT_OK);
    CHECK(same(pointer(app,ARGAND_EVENT_POINTER_MOVE,8,3,1,0,0,ARGAND_RESULT_OK).target,none));
    CHECK(same(pointer(app,ARGAND_EVENT_POINTER_MOVE,8,1,1,0,0,ARGAND_RESULT_OK).target,rig.child.id));
    press(&rig,8);
    rig.child.release = true;
    app->count = 0;
    pointer(app,ARGAND_EVENT_POINTER_MOVE,8,2,1,0,ARGAND_BUTTON_PRIMARY,ARGAND_RESULT_OK);
    path(app,"RACARC");
    CHECK(app->seen[5].kind == ARGAND_EVENT_POINTER_CANCEL && app->seen[5].reason == ARGAND_CANCEL_RELEASE);
    app->count = 0;
    CHECK(pointer(app,ARGAND_EVENT_POINTER_UP,8,1,1,ARGAND_BUTTON_PRIMARY,0,ARGAND_RESULT_OK).consumed);
    CHECK(!app->count);
    argand_tree_destroy(app->tree);
}

/* A press that opened something, or went to a component that has closed since, leaves its release to one that holds nothing. */
static void release_without_capture_does_nothing(void)
{
    Rig rig;
    prepare(&rig,false);
    App *app = &rig.app;
    rig.child.capture = false;
    rig.child.release = rig.child.release_on_up = true;
    pointer(app,ARGAND_EVENT_POINTER_MOVE,3,1,1,0,0,ARGAND_RESULT_OK);
    pointer(app,ARGAND_EVENT_POINTER_DOWN,3,1,1,ARGAND_BUTTON_PRIMARY,ARGAND_BUTTON_PRIMARY,ARGAND_RESULT_OK);
    CHECK(same(argand_tree_capture(app->tree,3),none));
    pointer(app,ARGAND_EVENT_POINTER_MOVE,3,2,1,0,ARGAND_BUTTON_PRIMARY,ARGAND_RESULT_OK);
    app->count = 0;
    CHECK(same(pointer(app,ARGAND_EVENT_POINTER_UP,3,2,1,ARGAND_BUTTON_PRIMARY,0,ARGAND_RESULT_OK).target,rig.child.id));
    path(app,"RACAR");
    rig.child.capture = true;
    rig.child.release = false;
    press(&rig,3);
    pointer(app,ARGAND_EVENT_POINTER_UP,3,1,1,ARGAND_BUTTON_PRIMARY,0,ARGAND_RESULT_OK);
    CHECK(same(argand_tree_capture(app->tree,3),none));
    argand_tree_destroy(app->tree);
}

static void failed_bubble_discards_requests_only(void)
{
    Rig rig;
    prepare(&rig,false);
    App *app = &rig.app;
    rig.child.focus_on_press = true;
    rig.left.fail_down_bubble = true;
    pointer(app,ARGAND_EVENT_POINTER_DOWN,9,1,1,ARGAND_BUTTON_PRIMARY,ARGAND_BUTTON_PRIMARY,
            ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    path(app,"RACA");
    CHECK(same(argand_tree_focus(app->tree),none) && same(argand_tree_capture(app->tree,9),none));
    CHECK(argand_tree_pending(app->tree) == ARGAND_INVALIDATE_PAINT);
    ArgandIntentView intent;
    CHECK(argand_tree_peek_intent(app->tree,&intent) && same(intent.source,rig.child.id));
    CHECK(intent.kind == 42 && intent.payload.count == 4 && !memcmp(intent.payload.data,"down",4));
    argand_tree_pop_intent(app->tree);
    CHECK(!argand_tree_peek_intent(app->tree,&intent));
    pointer(app,ARGAND_EVENT_POINTER_UP,9,1,1,ARGAND_BUTTON_PRIMARY,0,ARGAND_RESULT_OK);
    argand_tree_destroy(app->tree);
}

static void absent_event_callback_has_no_text_delivery(void)
{
    App app = {0};
    CHECK(argand_tree_create(NULL,&app.tree) == ARGAND_RESULT_OK);
    Part root = {.name='R',.app=&app};
    const ArgandComponentOps ops = {.measure=measure,.layout=layout,.update=NULL,.paint=paint,.event=NULL,.dispose=dispose};
    CHECK(argand_tree_mount(app.tree,none,&ops,&root,(ArgandMountOptions){.enabled=true,.focusable=true,.hit_testable=false},&root.id)
          == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(app.tree,(ArgandCellSize){4,2}) == ARGAND_RESULT_OK);
    CHECK(argand_tree_set_focus(app.tree,root.id) == ARGAND_RESULT_OK);
    const ArgandEvent key = {.kind=ARGAND_EVENT_KEY,.data.key={.key='a',.modifiers=0,.state=ARGAND_KEY_PRESS}};
    const ArgandDispatchResult result = dispatch(&app,key,(ArgandByteView){"a",1},NULL);
    CHECK(same(result.target,root.id) && !result.text_delivered);
    argand_tree_destroy(app.tree);
}

int main(void)
{
    final_pointer_release_retires_capture_after_route_error();
    capture_outside_clip_then_cancel_before_focus_loss();
    reparent_switches_committed_path_and_geometry_together();
    focus_and_shortcuts();
    masked_hit_and_early_release();
    release_without_capture_does_nothing();
    failed_bubble_discards_requests_only();
    absent_event_callback_has_no_text_delivery();
    puts("Committed routes, capture cleanup, focus and shortcuts passed.");
    return EXIT_SUCCESS;
}
