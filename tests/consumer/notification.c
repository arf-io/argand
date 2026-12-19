#include <argand/notification.h>
#include <argand/window.h>

#include <stdio.h>

#define VIEW(s) ((ArgandByteView){s,sizeof(s)-1})
#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"notification consumer line %d: %s\n",__LINE__,#condition); return 1; \
} } while (0)

static bool click(ArgandTree *tree, ArgandTimeUs time, ArgandPointerId id, ArgandCellPoint cell, bool down)
{
    const ArgandEvent event = {.kind=down ? ARGAND_EVENT_POINTER_DOWN : ARGAND_EVENT_POINTER_UP,.at=time,
        .data.pointer={.id=id,.position=cell,.button=ARGAND_BUTTON_PRIMARY,
                       .pressed=down ? ARGAND_BUTTON_PRIMARY : 0,.has_position=true}};
    ArgandDispatchResult result;
    return argand_tree_dispatch(tree,&event,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_OK && result.consumed;
}

static bool key(ArgandTree *tree, ArgandTimeUs time, uint32_t key)
{
    const ArgandEvent event = {.kind=ARGAND_EVENT_KEY,.at=time,.data.key={.key=key,.modifiers=0,.state=ARGAND_KEY_PRESS}};
    ArgandDispatchResult result;
    return argand_tree_dispatch(tree,&event,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_OK && result.consumed;
}

static bool take(ArgandTree *tree, ArgandNodeId source, ArgandNotificationEventKind kind, uint64_t id, uint64_t action)
{
    ArgandEventIntentView intent;
    ArgandNotificationEvent decoded;
    const bool matches = argand_tree_peek_event_intent(tree,&intent) && intent.intent.source.slot == source.slot &&
        argand_notification_event_decode(intent,&decoded) == ARGAND_RESULT_OK && decoded.kind == kind &&
        decoded.notification == id && decoded.action == action;
    if (matches) argand_tree_pop_intent(tree);
    return matches;
}

static int replacement_and_expiry(void)
{
    ArgandTree *tree;
    ArgandNodeId notice;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    ArgandNotificationOptions options = argand_notification_options_default();
    const ArgandNotificationAction first = {.id=20,.label=VIEW("First"),.disabled=false};
    const ArgandNotificationAction next = {.id=21,.label=VIEW("Next"),.disabled=false};
    options.id = 200;
    options.actions = &first;
    options.action_count = 1;
    CHECK(argand_notification_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=true,.hit_testable=true},&options,&notice) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){18,3}) == ARGAND_RESULT_OK);
    CHECK(click(tree,1,8,(ArgandCellPoint){3,0},true));

    const ArgandNotificationAction duplicate[] = {first,first};
    ArgandNotificationOptions invalid = options;
    invalid.id = 999;
    invalid.actions = duplicate;
    invalid.action_count = 2;
    CHECK(argand_notification_set(tree,notice,&invalid) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(click(tree,2,8,(ArgandCellPoint){3,0},false));
    CHECK(take(tree,notice,ARGAND_NOTIFICATION_PERFORMED,200,20));

    CHECK(click(tree,3,8,(ArgandCellPoint){3,0},true));
    options.id = 201;
    options.actions = &next;
    options.expires_at = 7;
    CHECK(argand_notification_set(tree,notice,&options) == ARGAND_RESULT_OK);
    CHECK(!click(tree,4,8,(ArgandCellPoint){3,0},false));
    ArgandIntentView intent;
    CHECK(!argand_tree_peek_intent(tree,&intent));
    CHECK(argand_tree_publish(tree,(ArgandCellSize){18,3}) == ARGAND_RESULT_OK);
    CHECK(click(tree,5,8,(ArgandCellPoint){3,0},true));
    CHECK(!click(tree,7,8,(ArgandCellPoint){3,0},false));
    CHECK(!argand_tree_peek_intent(tree,&intent));
    ArgandNotificationState status;
    CHECK(argand_notification_get(tree,notice,&status) == ARGAND_RESULT_OK && status.status == ARGAND_NOTIFICATION_EXPIRED);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){18,3}) == ARGAND_RESULT_OK);
    ArgandNodeId hit;
    CHECK(argand_tree_hit(tree,(ArgandCellPoint){3,0},&hit) == ARGAND_RESULT_OK && !hit.tree);
    CHECK(!argand_tree_focus(tree).tree && !argand_tree_capture(tree,8).tree);
    argand_tree_destroy(tree);
    return 0;
}

/* The actions' limit is the options': 8 when they say nothing, fewer or more when set, and the message takes any
 * number of rows. Keys reach the twelfth action of twelve. */
static int limits(void)
{
    enum { MANY = 12 };
    ArgandNotificationAction actions[MANY];
    static const char *const labels[MANY] = {"a","b","c","d","e","f","g","h","i","j","k","l"};
    for (int i = 0; i < MANY; ++i) actions[i] = (ArgandNotificationAction){.id = (uint64_t)i + 1, .label = {labels[i], 1}};
    ArgandTree *tree;
    ArgandNodeId notice;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    ArgandNotificationOptions options = argand_notification_options_default();
    options.id = 7;
    options.message = VIEW("one\ntwo\nthree\nfour\nfive\nsix\nseven\neight\nnine\nten");
    options.message_rows = 10;
    options.actions = actions;
    options.action_count = ARGAND_NOTIFICATION_MAX_ACTIONS + 1;
    const ArgandMountOptions mount = {.enabled=true,.focusable=true,.hit_testable=true};
    CHECK(argand_notification_mount(tree,(ArgandNodeId){0},mount,&options,&notice) == ARGAND_RESULT_OUT_OF_RANGE);
    options.action_count = ARGAND_NOTIFICATION_MAX_ACTIONS;
    CHECK(argand_notification_mount(tree,(ArgandNodeId){0},mount,&options,&notice) == ARGAND_RESULT_OK);
    options.max_actions = 3;
    options.action_count = 4;
    CHECK(argand_notification_set(tree,notice,&options) == ARGAND_RESULT_OUT_OF_RANGE);
    options.max_actions = MANY;
    options.action_count = MANY;
    CHECK(argand_notification_set(tree,notice,&options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){40,30}) == ARGAND_RESULT_OK);
    CHECK(argand_tree_set_focus(tree,notice) == ARGAND_RESULT_OK);
    /* Up from nothing selected takes the last action shown. */
    CHECK(key(tree,1,ARGAND_KEY_UP));
    CHECK(key(tree,2,ARGAND_KEY_ENTER));
    CHECK(take(tree,notice,ARGAND_NOTIFICATION_PERFORMED,7,MANY));
    argand_tree_destroy(tree);
    return 0;
}

int main(void)
{
    CHECK(replacement_and_expiry() == 0);
    CHECK(limits() == 0);
    ArgandTree *tree;
    ArgandNodeId workspace, card, notice, other;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_window_workspace_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},
                                        (ArgandCellSize){45,14},&workspace) == ARGAND_RESULT_OK);
    ArgandWindowOptions window = argand_window_options_default();
    window.placement.floating = (ArgandCellRect){{2,2},{20,8}};
    CHECK(argand_window_mount(tree,workspace,(ArgandMountOptions){.enabled=true,.focusable=true,.hit_testable=true},&window,&card) == ARGAND_RESULT_OK);
    window.placement.dock = ARGAND_WINDOW_DOCK_RIGHT;
    window.placement.dock_extent = 7;
    CHECK(argand_window_mount(tree,workspace,(ArgandMountOptions){.enabled=true,.focusable=true,.hit_testable=true},&window,&other) == ARGAND_RESULT_OK);
    char title[] = "café";
    ArgandNotificationAction buttons[] = {{.id=14,.label=VIEW("Save draft"),.disabled=false},{.id=18,.label=VIEW("Send"),.disabled=true}};
    ArgandNotificationOptions options = argand_notification_options_default();
    options.id = 100;
    options.title = (ArgandByteView){title,sizeof(title)-1};
    options.message = VIEW("Changes ready");
    options.message_rows = 1;
    options.actions = buttons;
    options.action_count = 2;
    options.expires_at = 90000;
    CHECK(argand_notification_mount(tree,card,(ArgandMountOptions){.enabled=true,.focusable=true,.hit_testable=true},&options,&notice) == ARGAND_RESULT_OK);
    title[0] = 'Z';
    buttons[0].id = 89;
    CHECK(argand_tree_tick(tree,1,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){45,14}) == ARGAND_RESULT_OK);
    CHECK(argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == 90000);
    ArgandCellView caption;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){4,3},&caption) == ARGAND_RESULT_OK);
    CHECK(caption.glyph.count == 1 && caption.glyph.data[0] == 'c');

    CHECK(argand_window_focus(tree,other,(ArgandNodeId){0}) == ARGAND_RESULT_OK);
    CHECK(click(tree,2,6,(ArgandCellPoint){6,5},true));
    CHECK(argand_tree_focus(tree).slot == notice.slot && argand_tree_capture(tree,6).slot == notice.slot);
    CHECK(argand_window_animate(tree,card,(ArgandWindowAnimation){.destination={{10,2},{20,8}},.start=2,.duration=40000,.easing=ARGAND_LINEAR}) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,20002,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){45,14}) == ARGAND_RESULT_OK);
    CHECK(click(tree,20003,6,(ArgandCellPoint){10,5},false));
    CHECK(take(tree,notice,ARGAND_NOTIFICATION_PERFORMED,100,14));
    CHECK(!argand_tree_capture(tree,6).tree);
    ArgandNotificationState state;
    CHECK(argand_notification_get(tree,notice,&state) == ARGAND_RESULT_OK && state.status == ARGAND_NOTIFICATION_ACTIVE);

    CHECK(key(tree,20004,ARGAND_KEY_DOWN));
    CHECK(key(tree,20005,ARGAND_KEY_ENTER));
    CHECK(take(tree,notice,ARGAND_NOTIFICATION_PERFORMED,100,14));
    CHECK(key(tree,20006,ARGAND_KEY_ESCAPE));
    CHECK(take(tree,notice,ARGAND_NOTIFICATION_DISMISSED_EVENT,100,0));
    CHECK(argand_notification_get(tree,notice,&state) == ARGAND_RESULT_OK && state.status == ARGAND_NOTIFICATION_DISMISSED);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){45,14}) == ARGAND_RESULT_OK && !argand_tree_focus(tree).tree);

    options.id = 101;
    options.action_count = 0;
    options.title = VIEW("Synchronizing");
    CHECK(argand_notification_set(tree,notice,&options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,90000,ARGAND_MOTION_REDUCED) == ARGAND_RESULT_OK);
    CHECK(argand_notification_get(tree,notice,&state) == ARGAND_RESULT_OK && state.status == ARGAND_NOTIFICATION_EXPIRED);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){40,12}) == ARGAND_RESULT_OK);
    ArgandNodeId hit;
    CHECK(argand_tree_hit(tree,(ArgandCellPoint){12,3},&hit) == ARGAND_RESULT_OK && hit.slot == card.slot);
    ArgandIntentView unused;
    CHECK(!argand_tree_peek_intent(tree,&unused));
    CHECK(argand_tree_remove(tree,card) == ARGAND_RESULT_OK);
    CHECK(argand_notification_get(tree,notice,&state) == ARGAND_RESULT_STALE_REFERENCE);
    argand_tree_destroy(tree);
    return 0;
}
