#include <argand/controls.h>
#include <argand/posix_host.h>

#include "pulse.h"

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum { NOTE_COUNT = 8, NOTE_BYTES = 1024, HELP_LINES = 10 };
static const char help_text[] =
    "Field notebook\n"
    "Tab moves focus.\n"
    "Type a field note.\n"
    "Enter saves the draft.\n"
    "Save now also saves.\n"
    "Arrows select notes.\n"
    "Up recalls a draft.\n"
    "Ctrl+Z undoes an edit.\n"
    "Page Down reads on.\n"
    "Ctrl+Q closes the log.";

static const ArgandNodeId root = {0};
static const ArgandMountOptions passive = {.enabled=true,.focusable=false,.hit_testable=false};
static const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};
static const char key_help[] = "Tab changes focus  |  Ctrl+Q quits";

typedef struct Note { char text[NOTE_BYTES]; size_t length; } Note;

typedef struct FieldLog {
    ArgandTree *tree;
    ArgandEditor *draft, *help;
    ArgandNodeId entry, save, list, reader, scrollbar, progress, status;
    ArgandControlStyle style;
    Pulse pulse;
    Note notes[NOTE_COUNT];
    size_t count;
    char notice[64], shown_status[128];
    bool monochrome, quit;
} FieldLog;

static ArgandByteView bytes(const char *text)
{
    return (ArgandByteView){text, strlen(text)};
}

static ArgandLabelOptions label_style(const FieldLog *app, ArgandByteView text)
{
    return (ArgandLabelOptions){.text=text,.style={.width=app->style.width,.tab_stop=4,
        .direction=ARGAND_DIRECTION_LTR,.ellipsis=true,.color=app->style.normal}};
}

static ArgandResult mount_label(FieldLog *app, ArgandNodeId parent, const char *text, ArgandNodeId *out)
{
    const ArgandLabelOptions options = label_style(app, bytes(text));
    return argand_label_mount(app->tree, parent, passive, &options, out);
}

static bool same_node(ArgandNodeId a, ArgandNodeId b)
{
    return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation;
}

static size_t draft_cursor(const FieldLog *app)
{
    const ArgandText *text = argand_editor_text(app->draft);
    const size_t offset = argand_editor_selection(app->draft).active.offset;
    size_t first = 0, end = argand_text_cluster_count(text);
    /* Show the logical insertion position in graphemes, including after the last one. */
    while (first < end) {
        const size_t middle = first + (end - first)/2;
        ArgandTextCluster cluster;
        (void)argand_text_cluster(text,middle,&cluster);
        if (cluster.source.end <= offset) first = middle + 1;
        else end = middle;
    }
    return first + 1;
}

static ArgandResult sync_status(FieldLog *app)
{
    const char *notice = app->notice[0] ? app->notice : key_help;
    char display[sizeof(app->shown_status)];
    if (app->monochrome) {
        const ArgandNodeId focus = argand_tree_focus(app->tree);
        if (same_node(focus,app->entry)) {
            snprintf(display,sizeof(display),"Focus Draft  |  Cursor %zu  |  %s",draft_cursor(app),notice);
        } else {
            const char *name = "none";
            if (same_node(focus,app->save)) name = "Save now";
            else if (same_node(focus,app->list)) name = "Saved notes";
            else if (same_node(focus,app->reader)) name = "Field guide";
            else if (same_node(focus,app->scrollbar)) name = "Guide scrollbar";
            snprintf(display,sizeof(display),"Focus %s  |  %s",name,notice);
        }
    } else {
        snprintf(display,sizeof(display),"%s",notice);
    }
    if (!strcmp(display,app->shown_status)) return ARGAND_RESULT_OK;
    const ArgandLabelOptions options = label_style(app,bytes(display));
    const ArgandResult result = argand_label_set(app->tree,app->status,&options);
    if (result == ARGAND_RESULT_OK) memcpy(app->shown_status,display,strlen(display)+1);
    return result;
}

static ArgandResult status(FieldLog *app, const char *text)
{
    snprintf(app->notice,sizeof(app->notice),"%s",text);
    return sync_status(app);
}

static ArgandResult mount_panel(FieldLog *app, ArgandNodeId parent, const char *title, ArgandNodeId *out)
{
    const ArgandPanelOptions options = {.framed=true,.ascii=true,.border=app->style.focused,
                                        .title=label_style(app,bytes(title))};
    return argand_panel_mount(app->tree, parent, passive, &options, out);
}

static ArgandChoiceOptions choices(const FieldLog *app, ArgandChoiceEntry *entries, size_t selected)
{
    for (size_t i = 0; i < app->count; ++i)
        entries[i] = (ArgandChoiceEntry){.label={app->notes[i].text,app->notes[i].length},.disabled=false};
    return (ArgandChoiceOptions){.kind=ARGAND_CHOICE_LIST,.entries=entries,.count=app->count,.selected=selected,.visible_rows=0,.style=&app->style};
}

static ArgandProgressOptions capacity(const FieldLog *app)
{
    /* This example keeps to ASCII so it reads the same on any terminal. */
    return (ArgandProgressOptions){.value=(uint32_t)app->count,.maximum=NOTE_COUNT,
                                   .filled=app->style.engaged,.remaining=app->style.normal,.ascii=true};
}

static ArgandResult mount_header(FieldLog *app, ArgandNodeId layout)
{
    const ArgandBoxItem columns[] = {{.grow_columns=true},{.columns={.min=7,.max=7,.bounded=true}}};
    const ArgandBoxLayout row = {.kind=ARGAND_BOX_LAYOUT_ROW,.items=columns,.item_count=2};
    ArgandNodeId header, title, pulse;
    ArgandResult result = argand_box_layout_mount(app->tree, layout, passive, &row, &header);
    if (result == ARGAND_RESULT_OK) result = mount_label(app,header,"Field log",&title);
    if (result == ARGAND_RESULT_OK)
        result = argand_tree_mount(app->tree,header,&pulse_ops,&app->pulse,passive,&pulse);
    return result;
}

static ArgandResult mount_entry(FieldLog *app, ArgandNodeId layout)
{
    const ArgandEditorBinding bindings[] = {
        {.chord = {.key=ARGAND_KEY_LEFT,.modifiers=0}, .action = ARGAND_EDITOR_ACTION_MOVE, .move = ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER, .slot = 0,.extend = false,.repeat = true},
        {.chord = {.key=ARGAND_KEY_RIGHT,.modifiers=0}, .action = ARGAND_EDITOR_ACTION_MOVE, .move = ARGAND_TEXT_MOVE_NEXT_CLUSTER, .slot = 0,.extend = false,.repeat = true},
        {.chord = {.key=ARGAND_KEY_LEFT,.modifiers=ARGAND_MOD_SHIFT}, .action = ARGAND_EDITOR_ACTION_MOVE, .move = ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER, .slot = 0,.extend = true,.repeat = true},
        {.chord = {.key=ARGAND_KEY_RIGHT,.modifiers=ARGAND_MOD_SHIFT}, .action = ARGAND_EDITOR_ACTION_MOVE, .move = ARGAND_TEXT_MOVE_NEXT_CLUSTER, .slot = 0,.extend = true,.repeat = true},
        {.chord = {.key=ARGAND_KEY_HOME,.modifiers=0}, .action = ARGAND_EDITOR_ACTION_MOVE, .move = ARGAND_TEXT_MOVE_DOCUMENT_START, .slot = 0,.extend = false,.repeat = false},
        {.chord = {.key=ARGAND_KEY_END,.modifiers=0}, .action = ARGAND_EDITOR_ACTION_MOVE, .move = ARGAND_TEXT_MOVE_DOCUMENT_END, .slot = 0,.extend = false,.repeat = false},
        {.chord = {.key=ARGAND_KEY_BACKSPACE,.modifiers=0}, .action = ARGAND_EDITOR_ACTION_DELETE_PREVIOUS, .move = 0, .slot = 0,.extend = false,.repeat = true},
        {.chord = {.key=ARGAND_KEY_DELETE,.modifiers=0}, .action = ARGAND_EDITOR_ACTION_DELETE_NEXT, .move = 0, .slot = 0,.extend = false,.repeat = true},
        {.chord = {.key='z',.modifiers=ARGAND_MOD_CONTROL}, .action = ARGAND_EDITOR_ACTION_UNDO, .move = 0, .slot = 0,.extend = false,.repeat = false},
        {.chord = {.key='y',.modifiers=ARGAND_MOD_CONTROL}, .action = ARGAND_EDITOR_ACTION_REDO, .move = 0, .slot = 0,.extend = false,.repeat = false},
        {.chord = {.key=ARGAND_KEY_UP,.modifiers=0}, .action = ARGAND_EDITOR_ACTION_HISTORY_OLDER, .move = 0, .slot = 0,.extend = false,.repeat = false},
        {.chord = {.key=ARGAND_KEY_DOWN,.modifiers=0}, .action = ARGAND_EDITOR_ACTION_HISTORY_NEWER, .move = 0, .slot = 0,.extend = false,.repeat = false},
    };
    const ArgandEditorKeyMap keys = {.bindings=bindings,.count=sizeof(bindings)/sizeof(*bindings),.registers=NULL};
    const ArgandEditorViewOptions view = {
        .editor=app->draft,.keys=&keys,.style=&app->style,.wrap=ARGAND_WRAP_NONE,
        .follow_caret=true,.show_caret=true,.submit_on_enter=true,
    };
    ArgandNodeId panel;
    ArgandResult result = mount_panel(app, layout, "New note", &panel);
    if (result == ARGAND_RESULT_OK)
        result = argand_editor_view_mount(app->tree,panel,interactive,&view,&app->entry);
    if (result == ARGAND_RESULT_OK)
        result = argand_button_mount(app->tree,layout,interactive,bytes("Save now"),&app->style,&app->save);
    return result;
}

static ArgandResult mount_body(FieldLog *app, ArgandNodeId layout)
{
    const ArgandBoxItem pane_columns[] = {
        {.columns={.min=15},.grow_columns=true,.grow_rows=true},
        {.columns={.min=25,.max=25,.bounded=true},.grow_rows=true},
    };
    const ArgandBoxLayout body_options = {.kind=ARGAND_BOX_LAYOUT_ROW,.gap=1,.items=pane_columns,.item_count=2};
    const ArgandBoxItem reader_columns[] = {{.grow_columns=true,.grow_rows=true},
                                       {.columns={.min=1,.max=1,.bounded=true},.grow_rows=true}};
    const ArgandBoxLayout reader_options = {.kind=ARGAND_BOX_LAYOUT_ROW,.items=reader_columns,.item_count=2};
    ArgandNodeId body, list_panel, help_panel, reader_row;
    ArgandChoiceEntry entries[NOTE_COUNT];
    const ArgandChoiceOptions initial = choices(app,entries,0);
    const ArgandScrollBarOptions scrollbar = {.content=HELP_LINES,.viewport=1,.thumb=app->style.engaged,
                                              .track=app->style.normal,.vertical=true,.ascii=true};
    const ArgandEditorViewOptions reader = {
        .editor=app->help,.style=&app->style,.wrap=ARGAND_WRAP_NONE,.scroll_keys=true,
    };
    ArgandResult result = argand_box_layout_mount(app->tree,layout,passive,&body_options,&body);
    if (result == ARGAND_RESULT_OK) result = mount_panel(app,body,"Saved notes",&list_panel);
    if (result == ARGAND_RESULT_OK)
        result = argand_choice_mount(app->tree,list_panel,interactive,&initial,&app->list);
    if (result == ARGAND_RESULT_OK) result = mount_panel(app,body,"Field guide",&help_panel);
    if (result == ARGAND_RESULT_OK)
        result = argand_box_layout_mount(app->tree,help_panel,passive,&reader_options,&reader_row);
    if (result == ARGAND_RESULT_OK)
        result = argand_editor_view_mount(app->tree,reader_row,interactive,&reader,&app->reader);
    if (result == ARGAND_RESULT_OK)
        result = argand_scrollbar_mount(app->tree,reader_row,interactive,scrollbar,&app->scrollbar);
    return result;
}

static ArgandResult build_log(FieldLog *app)
{
    const ArgandEditorOptions entry = {.lines=ARGAND_EDITOR_SINGLE_LINE,.read_only=false};
    const ArgandEditorOptions reader = {.lines=ARGAND_EDITOR_MULTILINE,.read_only=true};
    const ArgandBoxItem rows[] = {
        {.rows={.min=1,.max=1,.bounded=true},.grow_columns=true}, {.rows={.min=1,.max=1,.bounded=true},.grow_columns=true},
        {.rows={.min=3,.max=3,.bounded=true},.grow_columns=true}, {.rows={.min=1,.max=1,.bounded=true}},
        {.rows={.min=3},.grow_columns=true,.grow_rows=true},
        {.rows={.min=1,.max=1,.bounded=true},.grow_columns=true}, {.rows={.min=1,.max=1,.bounded=true},.grow_columns=true},
    };
    const ArgandBoxLayout column = {.kind=ARGAND_BOX_LAYOUT_COLUMN,.items=rows,.item_count=sizeof(rows)/sizeof(*rows)};
    const ArgandRuleOptions rule = {.ascii=true,.color=app->style.normal};
    ArgandNodeId layout, separator;
    ArgandResult result = argand_tree_create(NULL,&app->tree);
    if (result == ARGAND_RESULT_OK) result = argand_editor_create(NULL,(ArgandByteView){0},&entry,&app->draft);
    if (result == ARGAND_RESULT_OK) result = argand_editor_create(NULL,bytes(help_text),&reader,&app->help);
    if (result == ARGAND_RESULT_OK) result = argand_editor_set_undo_limit(app->draft,32);
    if (result == ARGAND_RESULT_OK) result = argand_editor_set_history_limit(app->draft,NOTE_COUNT);
    if (result == ARGAND_RESULT_OK) result = argand_box_layout_mount(app->tree,root,passive,&column,&layout);
    if (result == ARGAND_RESULT_OK) result = mount_header(app,layout);
    if (result == ARGAND_RESULT_OK) result = argand_rule_mount(app->tree,layout,passive,rule,&separator);
    if (result == ARGAND_RESULT_OK) result = mount_entry(app,layout);
    if (result == ARGAND_RESULT_OK) result = mount_body(app,layout);
    if (result == ARGAND_RESULT_OK)
        result = argand_progress_mount(app->tree,layout,passive,capacity(app),&app->progress);
    if (result == ARGAND_RESULT_OK)
        result = mount_label(app,layout,key_help,&app->status);
    if (result == ARGAND_RESULT_OK) memcpy(app->shown_status,key_help,sizeof(key_help));
    return result;
}

static ArgandResult save_note(FieldLog *app)
{
    const ArgandByteView draft = argand_text_bytes(argand_editor_text(app->draft));
    if (!draft.count) return status(app,"Type a note before saving.");
    if (app->count == NOTE_COUNT) return status(app,"This field log is full.");
    if (draft.count > NOTE_BYTES) return status(app,"Use at most 1024 UTF-8 bytes per note.");

    Note *slot = &app->notes[app->count];
    memcpy(slot->text,draft.data,draft.count);
    slot->length = draft.count;
    ++app->count;
    ArgandChoiceEntry entries[NOTE_COUNT];
    const ArgandChoiceOptions next = choices(app,entries,app->count-1);
    ArgandResult result = argand_choice_configure(app->tree,app->list,&next);
    if (result == ARGAND_RESULT_OK) result = argand_progress_set(app->tree,app->progress,capacity(app));
    if (result == ARGAND_RESULT_OK) result = argand_editor_history_add(app->draft,draft);
    if (result == ARGAND_RESULT_OK) result = argand_editor_move(app->draft,ARGAND_TEXT_MOVE_DOCUMENT_START,false);
    if (result == ARGAND_RESULT_OK) result = argand_editor_move(app->draft,ARGAND_TEXT_MOVE_DOCUMENT_END,true);
    if (result == ARGAND_RESULT_OK) result = argand_editor_replace_selection(app->draft,(ArgandByteView){0});
    if (result == ARGAND_RESULT_OK) result = argand_tree_invalidate(app->tree,app->entry,ARGAND_INVALIDATE_LAYOUT);
    if (result == ARGAND_RESULT_OK) result = status(app,"Note saved.");
    return result;
}

static ArgandResult apply_intents(void *context, const ArgandDispatchResult *dispatch)
{
    (void)dispatch;
    FieldLog *app = context;
    ArgandIntentView intent;
    while (argand_tree_peek_intent(app->tree,&intent)) {
        ArgandControlEvent event;
        const ArgandResult decoded = argand_control_event_decode(intent,&event);
        const ArgandNodeId source = intent.source;
        argand_tree_pop_intent(app->tree);
        if (decoded != ARGAND_RESULT_OK) continue;
        ArgandResult result = ARGAND_RESULT_OK;
        if ((same_node(source,app->entry) && event.kind == ARGAND_CONTROL_EDITOR_SUBMITTED) ||
            (same_node(source,app->save) && event.kind == ARGAND_CONTROL_ACTIVATED)) {
            result = save_note(app);
        } else if (same_node(source,app->list) && event.kind == ARGAND_CONTROL_CHOICE_CHANGED) {
            char message[48];
            snprintf(message,sizeof(message),"Selected note %zu.",(size_t)event.value+1);
            result = status(app,message);
        } else if (same_node(source,app->scrollbar) && event.kind == ARGAND_CONTROL_SCROLL_CHANGED) {
            result = argand_editor_view_scroll(app->tree,app->reader,(ArgandCellSize){0,(uint32_t)event.value});
        }
        if (result != ARGAND_RESULT_OK) return result;
    }
    return sync_status(app);
}

static ArgandResult sync_scrollbar(FieldLog *app)
{
    ArgandNodeGeometry geometry;
    ArgandResult result = argand_tree_geometry(app->tree,app->reader,&geometry);
    if (result != ARGAND_RESULT_OK || !geometry.placed || !geometry.bounds.size.columns ||
        !geometry.bounds.size.rows) return result;
    ArgandCellSize offset;
    result = argand_editor_view_offset(app->tree,app->reader,&offset);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandScrollBarOptions state;
    result = argand_scrollbar_get(app->tree,app->scrollbar,&state);
    if (result != ARGAND_RESULT_OK) return result;
    if (state.viewport == geometry.bounds.size.rows && state.offset == offset.rows) return ARGAND_RESULT_OK;
    state.viewport = geometry.bounds.size.rows;
    state.offset = offset.rows;
    return argand_scrollbar_set(app->tree,app->scrollbar,state);
}

static ArgandResult quit_key(void *context, const ArgandEvent *event, ArgandByteView text)
{
    (void)text;
    FieldLog *app = context;
    if (event->data.key.state == ARGAND_KEY_PRESS) app->quit = true;
    return ARGAND_RESULT_OK;
}

static ArgandResult current_time(ArgandTimeUs *out)
{
    struct timespec time;
    if (clock_gettime(CLOCK_MONOTONIC,&time) != 0) return ARGAND_RESULT_TRANSPORT_FAILED;
    *out = (ArgandTimeUs)time.tv_sec * 1000000 + (ArgandTimeUs)time.tv_nsec / 1000;
    return ARGAND_RESULT_OK;
}

static ArgandResult wait_input(ArgandPosixHost *host, ArgandTree *tree)
{
    if (argand_tree_pending(tree) != ARGAND_INVALIDATE_NONE) return ARGAND_RESULT_OK;
    ArgandTimeUs now, input_deadline;
    ArgandResult result = current_time(&now);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandDeadline tick = argand_tree_next_update(tree);
    ArgandTimeUs wait = 50000; /* Observe resize even if no input wakes poll. */
    if (tick.scheduled) {
        if (tick.at <= now) return ARGAND_RESULT_OK;
        if (tick.at - now < wait) wait = tick.at - now;
    }
    if (argand_posix_host_input_deadline(host,&input_deadline)) {
        if (input_deadline <= now) return ARGAND_RESULT_OK;
        if (input_deadline - now < wait) wait = input_deadline - now;
    }
    struct pollfd input = {STDIN_FILENO,POLLIN,0};
    return poll(&input,1,(int)((wait+999)/1000)) < 0 && errno != EINTR ?
        ARGAND_RESULT_TRANSPORT_FAILED : ARGAND_RESULT_OK;
}

static ArgandResult run(FieldLog *app, ArgandPosixTerminalReport terminal, ArgandMotionPolicy motion, int *signal)
{
    ArgandRgba indexed_colors[ARGAND_XTERM256_COLORS];
    ArgandPaletteView palette = {0};
    if (terminal.capabilities.color == ARGAND_COLOR_INDEXED) {
        const ArgandResult result = argand_xterm256_palette(indexed_colors,ARGAND_XTERM256_COLORS);
        if (result != ARGAND_RESULT_OK) return result;
        palette = (ArgandPaletteView){.colors=indexed_colors,.count=ARGAND_XTERM256_COLORS};
    }
    ArgandPosixHost *host = NULL;
    const ArgandPosixHostOptions options = {
        .input_fd=STDIN_FILENO,.output_fd=STDOUT_FILENO,.capabilities=terminal.capabilities,
        .color_reason=terminal.color_reason,.ask_color=terminal.ask_color,
        .matte={14,21,29,255},.palette=palette,.motion=motion,.output_timeout_ms=250,.alternate_screen=true,
        .hide_cursor=true,.catch_signals=true,.reserved_key=quit_key,.reserved_context=app,
        .after_input=apply_intents,.input_context=app,
    };
    const ArgandKeyChord quit = {.key='q',.modifiers=ARGAND_MOD_CONTROL};
    const ArgandDispatchPolicy policy = {.reserved=&quit,.reserved_count=1,.traverse_focus=true};
    ArgandTimeUs now;
    ArgandResult result = current_time(&now);
    if (result == ARGAND_RESULT_OK) result = argand_posix_host_open(app->tree,now,NULL,&options,&host);
    bool initial_focus = false;
    while (result == ARGAND_RESULT_OK && !app->quit && !*signal) {
        result = current_time(&now);
        if (result != ARGAND_RESULT_OK) break;
        ArgandPosixStep step;
        result = argand_posix_host_step(host,now,&policy,&step);
        if (result != ARGAND_RESULT_OK) break;
        *signal = step.signal_number;
        if (*signal || app->quit) break;
        if (!initial_focus) {
            ArgandNodeGeometry geometry;
            result = argand_tree_geometry(app->tree,app->entry,&geometry);
            if (result == ARGAND_RESULT_OK && geometry.clip.size.columns && geometry.clip.size.rows) {
                result = argand_tree_set_focus(app->tree,app->entry);
                initial_focus = result == ARGAND_RESULT_OK;
                if (initial_focus) result = sync_status(app);
            }
        } else if (step.resized) {
            result = sync_status(app);
        }
        if (result == ARGAND_RESULT_OK && step.presented) result = sync_scrollbar(app);
        if (result == ARGAND_RESULT_OK) result = wait_input(host,app->tree);
    }
    if (host) {
        const ArgandResult cleanup = argand_posix_host_close(host);
        argand_posix_host_destroy(host);
        if (result == ARGAND_RESULT_OK) result = cleanup;
    }
    return result;
}

int main(int argc, char **argv)
{
    if (argc > 2 || (argc == 2 && strcmp(argv[1],"--reduced-motion"))) {
        fprintf(stderr,"usage: field_log [--reduced-motion]\n");
        return EXIT_FAILURE;
    }
    ArgandPosixTerminalReport terminal;
    ArgandResult result = argand_posix_terminal_probe(STDIN_FILENO,STDOUT_FILENO,NULL,&terminal);
    if (result != ARGAND_RESULT_OK || !terminal.host_available) {
        fprintf(stderr,"field_log requires a terminal on stdin and stdout\n");
        return EXIT_FAILURE;
    }
    FieldLog app = {.notes={{"Survey marker", 13},{"North ridge",11},{"Shelter check",13}},.count=3};
    app.monochrome = terminal.capabilities.color == ARGAND_COLOR_MONO;
    app.style = argand_control_style_default();
    app.style.width = terminal.capabilities.width;
    app.pulse.colors = app.style.focused;
    result = build_log(&app);
    int signal = 0;
    if (result == ARGAND_RESULT_OK)
        result = run(&app,terminal,argc == 2 ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL,&signal);
    argand_tree_destroy(app.tree);
    argand_editor_destroy(app.help);
    argand_editor_destroy(app.draft);
    if (result != ARGAND_RESULT_OK) {
        fprintf(stderr,"field_log stopped with Argand status %d\n",(int)result);
        return EXIT_FAILURE;
    }
    return signal ? 128+signal : EXIT_SUCCESS;
}
