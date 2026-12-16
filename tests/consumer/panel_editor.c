#define _POSIX_C_SOURCE 200809L

#include <argand/controls.h>
#include <argand/panel_transform.h>
#include <argand/posix_host.h>
#include <argand/text_effect.h>

#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "panel/editor line %d: %s\n", __LINE__, #test); exit(EXIT_FAILURE); \
} } while (0)
#define OK(expr) CHECK((expr) == ARGAND_RESULT_OK)
#define RECT(x, y, w, h) ((ArgandCellRect){{(x), (y)}, {(w), (h)}})
#define BYTES(s) ((ArgandByteView){(s), sizeof(s) - 1})

static const char accent[] = "e\xcc\x81", astronaut[] = "👩‍🚀", wide[] = "界";
static const ArgandCellSize source_size = {6, 2};
static const ArgandSpringTuning tuning = {.response_us = 50000, .position_tolerance = 1e-4, .velocity_tolerance = 1e-3};

typedef struct {
    ArgandTree *tree;
    ArgandEditor *editor;
    ArgandNodeId panel, entry;
    ArgandTextLayout *title;
    ArgandFrame *source;
    ArgandSpring offset, width;
    ArgandTimeUs now, text_start;
    int32_t left;
    uint32_t columns;
    unsigned updates, interruptions, cancels, disposals;
    bool opening, reduced, running;
} App;

static ArgandResult measure(const void *state, ArgandMeasureContext *context, ArgandConstraints limits,
                            ArgandCellSize *out)
{
    (void)state;
    (void)context;
    *out = (ArgandCellSize){limits.columns.min, limits.rows.min};
    return ARGAND_RESULT_OK;
}

static ArgandResult measure_root(const void *state, ArgandMeasureContext *context, ArgandConstraints limits,
                                 ArgandCellSize *out)
{
    const App *app = state;
    const uint32_t title_rows = limits.rows.max < 2 ? limits.rows.max : 2;
    ArgandCellSize child;
    if (!app->disposals)
        OK(argand_measure_child(context, app->panel,
                                (ArgandConstraints){.columns = limits.columns, .rows = {.min = title_rows, .max = title_rows, .bounded = true}}, &child));
    const ArgandConstraints entry = {.columns = limits.columns, .rows = {.min = 0, .max = limits.rows.max - title_rows, .bounded = true}};
    OK(argand_measure_child(context, app->entry, entry, &child));
    *out = (ArgandCellSize){limits.columns.max, limits.rows.max};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    const App *app = state;
    uint32_t title_rows = size.rows < 2 ? size.rows : 2;
    if (!app->disposals)
        OK(argand_layout_place(context, app->panel, RECT(0, 0, size.columns, title_rows), 0, NULL));
    return argand_layout_place(context, app->entry,
                               RECT(0, (int32_t)title_rows, size.columns, size.rows - title_rows), 0, NULL);
}

static ArgandResult empty_paint(const void *state, ArgandPaintContext *context, ArgandCellSize size)
{
    (void)state;
    (void)context;
    (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult leaf_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)state;
    (void)context;
    (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult animate_title(void *context, const ArgandTextEffectSample *sample, ArgandTextPose *pose)
{
    (void)context;
    if (pose->glyph.count == 1 && pose->glyph.data[0] == 'Z')
        pose->offset.y = sample->travel > .5 ? 1 : 0;
    return ARGAND_RESULT_OK;
}

static ArgandResult update(void *state, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    App *app = state;
    CHECK(info.motion == (app->reduced ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL));
    CHECK(info.now >= app->text_start);
    const ArgandTimeUs elapsed = info.now - app->text_start;
    ArgandSpringSample offset, width;
    CHECK(argand_spring_sample(&app->offset, info.now, app->reduced, &offset) == ARGAND_OK);
    CHECK(argand_spring_sample(&app->width, info.now, app->reduced, &width) == ARGAND_OK);
    const int32_t left = (int32_t)lround(offset.value);
    const uint32_t columns = (uint32_t)lround(fmin(source_size.columns, fmax(0, width.value)));
    for (int32_t y = 0; y < (int32_t)source_size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)source_size.columns; ++x)
            OK(argand_frame_clear_glyph(app->source, (ArgandCellPoint){x, y}));
    ArgandSurfaceView view;
    OK(argand_surface_root(app->source, &view));
    const ArgandTextPaintOptions options = {
        .base = {.color = {.foreground = {240, 230, 210, 255}, .background = {25, 90, 90, 255}}},
        .elapsed_us = elapsed, .motion = info.motion
    };
    const ArgandTextEffect effect = {
        .duration_us = 100000, .visibility = ARGAND_TEXT_VISIBLE, .transform = animate_title
    };
    OK(argand_text_effect_paint(&view, (ArgandCellPoint){0, 0}, app->title, &options, &effect));
    app->left = left;
    app->columns = columns;
    app->running = offset.phase == ARGAND_RUNNING || width.phase == ARGAND_RUNNING;
    ++app->updates;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    if (!app->reduced && (app->running || elapsed < effect.duration_us))
        reply->next = (ArgandDeadline){.scheduled = true, .at = info.now + 1000};
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *state, ArgandPaintContext *context, ArgandCellSize size)
{
    const App *app = state;
    const ArgandPanelLayer layer = {
        .source = app->source, .region = RECT(0, 0, source_size.columns, source_size.rows),
        .viewport = RECT(app->left, 0, app->columns, size.rows),
        .pose = {.scale = {1, 1}, .opacity = 1}
    };
    return argand_paint_project_panels(context, &layer, 1);
}

static ArgandResult panel_event(void *state, ArgandEventContext *context, const ArgandEvent *event,
                                ArgandEventReply *reply)
{
    App *app = state;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN && argand_event_phase(context) == ARGAND_EVENT_TARGET)
        reply->capture = ARGAND_CAPTURE_TAKE;
    if (event->kind == ARGAND_EVENT_POINTER_CANCEL) {
        CHECK(event->data.pointer_cancel.reason == ARGAND_CANCEL_REMOVED);
        CHECK(!argand_tree_capture(app->tree, event->data.pointer_cancel.id).tree);
        ++app->cancels;
    }
    return ARGAND_RESULT_OK;
}

static void dispose(void *state)
{
    App *app = state;
    CHECK(!app->disposals && app->source && app->title);
    argand_frame_destroy(app->source);
    argand_text_layout_destroy(app->title);
    app->source = NULL;
    app->title = NULL;
    ++app->disposals;
}

static void build(App *app)
{
    const ArgandComponentOps root_ops = {.measure = measure_root, .layout = layout, .paint = empty_paint};
    const ArgandComponentOps panel_ops = {
        .measure = measure, .layout = leaf_layout, .update = update, .paint = paint,
        .event = panel_event, .dispose = dispose
    };
    const ArgandMountOptions root = {.enabled = true};
    const ArgandMountOptions title = {.enabled = true, .hit_testable = true};
    const ArgandMountOptions entry = {.enabled = true, .focusable = true, .hit_testable = true};
    const ArgandTextLayoutOptions layout_options = {
        .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .bounds = {.columns = {.min = 0, .max = 6, .bounded = true}, .rows = {.min = 0, .max = 1, .bounded = true}}, .tab_stop = 4
    };
    ArgandNodeId root_node;
    CHECK(argand_spring_init(&app->offset, tuning, 0, 0, 4, 0) == ARGAND_OK);
    CHECK(argand_spring_init(&app->width, tuning, 6, 0, 2, 0) == ARGAND_OK);
    OK(argand_frame_create(NULL, source_size, &app->source));
    OK(argand_text_layout_create_borrowed(NULL, BYTES("e\xcc\x81👩‍🚀界Z"), &layout_options, &app->title));
    OK(argand_tree_create(NULL, &app->tree));
    OK(argand_tree_mount(app->tree, (ArgandNodeId){0}, &root_ops, app, root, &root_node));
    OK(argand_tree_mount(app->tree, root_node, &panel_ops, app, title, &app->panel));
    OK(argand_editor_create(NULL, (ArgandByteView){0}, NULL, &app->editor));
    OK(argand_editor_set_undo_limit(app->editor, 8));
    const ArgandEditorBinding keys[] = {
        {.chord = {.key = ARGAND_KEY_BACKSPACE, .modifiers = 0}, .action = ARGAND_EDITOR_ACTION_DELETE_PREVIOUS, .move = 0, .slot = 0, .extend = false, .repeat = true},
        {.chord = {.key = 'z', .modifiers = ARGAND_MOD_CONTROL}, .action = ARGAND_EDITOR_ACTION_UNDO, .move = 0, .slot = 0, .extend = false, .repeat = false}
    };
    const ArgandEditorKeyMap keymap = {.bindings = keys, .count = sizeof(keys) / sizeof(*keys), .registers = NULL};
    const ArgandEditorViewOptions options = {.editor = app->editor, .keys = &keymap, .follow_caret = true};
    OK(argand_editor_view_mount(app->tree, root_node, entry, &options, &app->entry));
}

static void interrupt(ArgandSpring *spring, ArgandTimeUs now, double target)
{
    ArgandSpringSample from, to;
    CHECK(argand_spring_sample(spring, now, false, &from) == ARGAND_OK);
    CHECK(argand_spring_retarget(spring, now, target, ARGAND_RETARGET_KEEP_VELOCITY) == ARGAND_OK);
    CHECK(argand_spring_sample(spring, now, false, &to) == ARGAND_OK);
    CHECK(from.value == to.value && from.velocity == to.velocity);
}

static ArgandResult reserved(void *state, const ArgandEvent *event, ArgandByteView text)
{
    (void)text;
    App *app = state;
    if (event->data.key.key == 'r') {
        CHECK(!app->disposals && !app->reduced);
        app->opening = !app->opening;
        interrupt(&app->offset, app->now, app->opening ? 0 : 4);
        interrupt(&app->width, app->now, app->opening ? 6 : 2);
        app->text_start = app->now;
        ++app->interruptions;
    } else {
        CHECK(event->data.key.key == 'd' && app->running && !app->disposals);
        OK(argand_tree_remove(app->tree, app->panel));
        CHECK(argand_tree_invalidate(app->tree, app->panel, ARGAND_INVALIDATE_PAINT) == ARGAND_RESULT_STALE_REFERENCE);
    }
    return ARGAND_RESULT_OK;
}

static bool same_glyph(ArgandCellView cell, const char *glyph)
{
    size_t count = strlen(glyph);
    return cell.glyph.count == count && memcmp(cell.glyph.data, glyph, count) == 0;
}

static void report(const App *app, ArgandPosixStep step)
{
    const ArgandFrame *frame = argand_tree_frame(app->tree);
    const ArgandCellSize size = argand_frame_size(frame);
    const ArgandOwnerToken owner = argand_node_owner(app->panel);
    int32_t a = -1, astronaut_column = -1, wide_column = -1, z_row = -1;
    for (int32_t y = 0; y < (int32_t)size.rows; ++y) {
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView cell;
            ArgandCellBackground background;
            OK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell));
            OK(argand_frame_background(frame, (ArgandCellPoint){x, y}, &background));
            if (background.owner == owner)
                CHECK(!app->disposals && y < 2 && x >= app->left &&
                      x < app->left + (int32_t)app->columns);
            if (cell.owner != owner || !cell.glyph.count) continue;
            CHECK(y < 2 && !app->disposals);
            CHECK(cell.lead.x >= app->left && cell.lead.y == y);
            CHECK(cell.lead.x + cell.glyph_columns <= (int32_t)size.columns);
            CHECK(cell.lead.x + cell.glyph_columns <= app->left + (int32_t)app->columns);
            if (cell.lead.x != x) continue;
            if (cell.glyph_columns == 2) {
                ArgandCellView trailing;
                OK(argand_frame_cell(frame, (ArgandCellPoint){x + 1, y}, &trailing));
                CHECK(trailing.lead.x == x && trailing.owner == owner);
            }
            if (same_glyph(cell, accent)) a = x;
            else if (same_glyph(cell, astronaut)) astronaut_column = x;
            else if (same_glyph(cell, wide)) wide_column = x;
            else if (same_glyph(cell, "Z")) z_row = y;
            else CHECK(false);
        }
    }
    CHECK(argand_node_owner(argand_tree_focus(app->tree)) == argand_node_owner(app->entry));
    ArgandByteView text = argand_text_bytes(argand_editor_text(app->editor));
    fprintf(stderr, "{\"result\":0,\"events\":%zu,\"resized\":%d,\"presented\":%d,"
            "\"columns\":%u,\"rows\":%u,\"left\":%d,\"width\":%u,\"accent\":%d,"
            "\"astronaut\":%d,\"wide\":%d,\"z_row\":%d,\"updates\":%u,\"interruptions\":%u,"
            "\"cancels\":%u,\"disposals\":%u,\"capture\":%d,\"running\":%d,\"document\":\"",
            step.input_events, step.resized, step.presented, size.columns, size.rows, app->left,
            app->columns, a, astronaut_column, wide_column, z_row, app->updates, app->interruptions,
            app->cancels, app->disposals, argand_tree_capture(app->tree, 0).tree != NULL, app->running);
    for (size_t i = 0; i < text.count; ++i) fprintf(stderr, "%02x", (unsigned char)text.data[i]);
    fputs("\"}\n", stderr);
}

int main(int argc, char **argv)
{
    CHECK(argc == 2 || (argc == 3 && strcmp(argv[2], "reduced") == 0));
    FILE *commands = fdopen(atoi(argv[1]), "r");
    CHECK(commands);
    App app = {.reduced = argc == 3};
    build(&app);
    const ArgandPosixHostOptions options = {
        .input_fd = STDIN_FILENO, .output_fd = STDOUT_FILENO,
        .capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .interactive = true, .utf8 = true,
                         .pointer = true, .bracketed_paste = true, .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}},
        .motion = app.reduced ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL, .output_timeout_ms = 100,
        .alternate_screen = true, .hide_cursor = true, .report_focus = true, .catch_signals = true,
        .reserved_key = reserved, .reserved_context = &app
    };
    const ArgandKeyChord chords[] = {{.key = 'r', .modifiers = ARGAND_MOD_CONTROL}, {.key = 'd', .modifiers = ARGAND_MOD_CONTROL}};
    const ArgandDispatchPolicy policy = {.reserved = chords, .reserved_count = sizeof(chords) / sizeof(*chords), .traverse_focus = false};
    ArgandPosixHost *host;
    OK(argand_posix_host_open(app.tree, 0, NULL, &options, &host));
    fputs("READY\n", stderr);
    char command[80];
    bool focused = false;
    while (fgets(command, sizeof(command), commands) && command[0] != 'q') {
        CHECK(sscanf(command, "s %" SCNu64, &app.now) == 1);
        ArgandPosixStep step;
        OK(argand_posix_host_step(host, app.now, &policy, &step));
        if (!focused) {
            OK(argand_tree_set_focus(app.tree, app.entry));
            focused = true;
        }
        report(&app, step);
    }
    OK(argand_posix_host_close(host));
    argand_posix_host_destroy(host);
    argand_tree_destroy(app.tree);
    CHECK(app.disposals == 1 && !app.source && !app.title);
    argand_editor_destroy(app.editor);
    fclose(commands);
    fputs("DONE\n", stderr);
    return EXIT_SUCCESS;
}
