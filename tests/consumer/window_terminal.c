#define _POSIX_C_SOURCE 200809L

#include <argand/notification.h>
#include <argand/posix_host.h>
#include <argand/window.h>

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define BYTES(s) (ArgandByteView){s,sizeof(s)-1}
#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr,"window terminal line %d: %s\n",__LINE__,#test); exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

typedef struct App { ArgandTree *tree; ArgandNodeId floating, docked, notice; unsigned actions; } App;

static void mount(App *app)
{
    ArgandNodeId workspace;
    OK(argand_tree_create(NULL,&app->tree));
    OK(argand_window_workspace_mount(app->tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},
                                     (ArgandCellSize){42,12},&workspace));
    ArgandWindowOptions window = argand_window_options_default();
    window.placement.floating = (ArgandCellRect){{2,2},{18,7}};
    window.panel.title.text = BYTES("Dispatch");
    const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};
    OK(argand_window_mount(app->tree,workspace,interactive,&window,&app->floating));
    window.placement.dock = ARGAND_WINDOW_DOCK_RIGHT;
    window.placement.dock_extent = 8;
    window.panel.title.text = BYTES("Shelf");
    OK(argand_window_mount(app->tree,workspace,interactive,&window,&app->docked));

    const ArgandNotificationAction action = {.id=12,.label=BYTES("Reserve"),.disabled=false};
    ArgandNotificationOptions options = argand_notification_options_default();
    options.id = 800;
    options.title = BYTES("Café queue");
    options.message = BYTES("Ready");
    options.message_rows = 1;
    options.actions = &action;
    options.action_count = 1;
    options.expires_at = 120000;
    OK(argand_notification_mount(app->tree,app->floating,interactive,&options,&app->notice));
}

static ArgandResult reserved(void *value, const ArgandEvent *event, ArgandByteView text)
{
    (void)text;
    App *app = value;
    if (event->data.key.key == 'r') {
        return argand_window_animate(app->tree,app->floating,
                (ArgandWindowAnimation){.destination={{10,2},{18,7}},.start=event->at,.duration=40000,.easing=ARGAND_LINEAR});
    }
    const ArgandResult result = argand_tree_remove(app->tree,app->floating);
    return result == ARGAND_RESULT_OK ? argand_window_focus(app->tree,app->docked,(ArgandNodeId){0}) : result;
}

static ArgandResult collect(void *value, const ArgandDispatchResult *result)
{
    (void)result;
    App *app = value;
    ArgandEventIntentView intent;
    while (argand_tree_peek_event_intent(app->tree,&intent)) {
        ArgandNotificationEvent action;
        OK(argand_notification_event_decode(intent,&action));
        CHECK(action.kind == ARGAND_NOTIFICATION_PERFORMED && action.notification == 800 && action.action == 12);
        CHECK(intent.intent.source.tree == app->tree && intent.intent.source.slot == app->notice.slot);
        ++app->actions;
        argand_tree_pop_intent(app->tree);
    }
    return ARGAND_RESULT_OK;
}

static void report(const App *app, ArgandPosixStep step)
{
    ArgandWindowState window;
    const bool visible = argand_window_get(app->tree,app->floating,&window) == ARGAND_RESULT_OK && window.published.placed;
    ArgandWindowState dock;
    OK(argand_window_get(app->tree,app->docked,&dock));
    const ArgandOwnerToken focus = argand_node_owner(argand_tree_focus(app->tree));
    const int focused = focus == argand_node_owner(app->notice) ? 1 : focus == argand_node_owner(app->docked) ? 2 : 0;
    fprintf(stderr,"{\"result\":0,\"events\":%zu,\"left\":%d,\"dock\":%d,\"resized\":%d,"
                   "\"actions\":%u,\"focus\":%d,\"capture\":%d}\n",
            step.input_events,visible ? window.published.bounds.origin.x : -1,
            dock.published.bounds.origin.x,step.resized,app->actions,focused,argand_tree_capture(app->tree,0).tree != NULL);
}

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    FILE *commands = fdopen(atoi(argv[1]),"r");
    CHECK(commands);
    App app = {0};
    mount(&app);
    const ArgandPosixHostOptions options = {
        .input_fd=STDIN_FILENO,.output_fd=STDOUT_FILENO,
        .capabilities={.color=ARGAND_COLOR_TRUECOLOR,.interactive=true,.utf8=true,.pointer=true,
                       .bracketed_paste=true,.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO}},
        .motion=ARGAND_MOTION_FULL,.output_timeout_ms=100,.alternate_screen=true,.hide_cursor=true,
        .report_focus=true,.catch_signals=true,.reserved_key=reserved,.reserved_context=&app,
        .after_input=collect,.input_context=&app
    };
    const ArgandKeyChord chords[] = {{.key='r',.modifiers=ARGAND_MOD_CONTROL},{.key='x',.modifiers=ARGAND_MOD_CONTROL}};
    const ArgandDispatchPolicy policy = {.reserved=chords,.reserved_count=sizeof(chords)/sizeof(*chords),.traverse_focus=false};
    ArgandPosixHost *host;
    OK(argand_posix_host_open(app.tree,0,NULL,&options,&host));
    fputs("READY\n",stderr);
    char command[80];
    while (fgets(command,sizeof(command),commands) && command[0] != 'q') {
        ArgandTimeUs now;
        CHECK(sscanf(command,"s %" SCNu64,&now) == 1);
        ArgandPosixStep step;
        OK(argand_posix_host_step(host,now,&policy,&step));
        report(&app,step);
    }
    OK(argand_posix_host_close(host));
    argand_posix_host_destroy(host);
    argand_tree_destroy(app.tree);
    fclose(commands);
    fputs("DONE\n",stderr);
    return EXIT_SUCCESS;
}
