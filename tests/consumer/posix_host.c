#define _XOPEN_SOURCE 700

#include <argand/posix_host.h>

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "PTY consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

typedef struct App {
    ArgandTree *tree;
    ArgandPosixHost *host;
    ArgandNodeId node;
    unsigned updates, resize_events, keys, texts, pastes, reserved, input_callbacks, reserved_callbacks;
    unsigned downs, moves, hovers, ups, wheels, cancels, focus_losses;
    int hover_x, hover_y;
    uint32_t last_key;
    char marker;
    bool fail_after_input, fades, links;
} App;

static ArgandResult after_resize(void *value, ArgandCellSize size)
{
    App *app = value;
    const ArgandCellSize published = argand_frame_size(argand_tree_frame(app->tree));
    CHECK(size.columns == published.columns && size.rows == published.rows);
    CHECK(argand_posix_host_set_after_resize(app->host, NULL, NULL) == ARGAND_RESULT_WRONG_PHASE);
    CHECK(!app->keys && !app->input_callbacks);
    if (app->resize_events == 1) return ARGAND_RESULT_OK;
    CHECK(app->resize_events == 2 && size.columns == 12 && size.rows == 6);
    return ARGAND_RESULT_OUT_OF_RANGE;
}

static ArgandResult measure(const void *value, ArgandMeasureContext *context, ArgandConstraints limits,
                            ArgandCellSize *out)
{
    (void)value;
    (void)context;
    *out = (ArgandCellSize){limits.columns.min, limits.rows.min};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)value;
    (void)context;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

static ArgandResult update(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    App *app = value;
    CHECK(info.motion == ARGAND_MOTION_REDUCED);
    ++app->updates;
    app->marker = app->updates == 1 || app->fades ? 'A' : 'B';
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    if (app->updates == 1) reply->next = (ArgandDeadline){.scheduled = true, .at = info.now + 100000};
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *value, ArgandPaintContext *context, ArgandCellSize assigned)
{
    const App *app = value;
    if (!assigned.columns || !assigned.rows) return ARGAND_RESULT_OK;
    const ArgandCellStyle style = {.foreground = {app->fades && app->updates > 1 ? 126 : 125, 220, 80, 255}, .background = {15, 10, 8, 255}};
    if (app->links) CHECK(argand_paint_link(context, (ArgandByteView){"https://example.org/", 20}) == ARGAND_RESULT_OK);
    return argand_paint_glyph(context, (ArgandCellPoint){0, 0}, (ArgandByteView){&app->marker, 1}, 1, style);
}

static ArgandResult event(void *value, ArgandEventContext *context, const ArgandEvent *input, ArgandEventReply *reply)
{
    App *app = value;
    CHECK(argand_event_phase(context) == ARGAND_EVENT_TARGET);
    switch (input->kind) {
        case ARGAND_EVENT_RESIZE: {
            ++app->resize_events;
            const ArgandCellSize size = argand_frame_size(argand_tree_frame(app->tree));
            CHECK(size.columns == input->data.resize.columns && size.rows == input->data.resize.rows);
            reply->focus = true;
            break;
        }
        case ARGAND_EVENT_KEY:
            ++app->keys;
            app->last_key = input->data.key.key;
            if (app->last_key == '!') return ARGAND_RESULT_OUT_OF_RANGE;
            CHECK(app->last_key == 0xe9 || app->last_key == ARGAND_KEY_ESCAPE);
            CHECK(input->data.key.state == ARGAND_KEY_PRESS && !input->data.key.modifiers);
            break;
        case ARGAND_EVENT_TEXT:
            CHECK(input->data.text.count == 2 && memcmp(input->data.text.data, "é", 2) == 0);
            ++app->texts;
            break;
        case ARGAND_EVENT_PASTE:
            CHECK(input->data.text.count == 5 && memcmp(input->data.text.data, "a\0é\n", 5) == 0);
            ++app->pastes;
            break;
        case ARGAND_EVENT_POINTER_DOWN: {
            ArgandCellPoint local;
            CHECK(argand_event_local_position(context, &local) && local.x == 1 && local.y == 1);
            CHECK(input->data.pointer.pressed == ARGAND_BUTTON_PRIMARY);
            ++app->downs;
            reply->capture = ARGAND_CAPTURE_TAKE;
            break;
        }
        case ARGAND_EVENT_POINTER_MOVE:
            if (!input->data.pointer.pressed) {
                /* Hover: motion with no button held, reported under any-motion tracking. */
                CHECK(!input->data.pointer.button && argand_tree_capture(app->tree, input->data.pointer.id).tree == NULL);
                CHECK(argand_tree_hover(app->tree).tree == app->tree);
                app->hover_x = input->data.pointer.position.x;
                app->hover_y = input->data.pointer.position.y;
                ++app->hovers;
                break;
            }
            CHECK(input->data.pointer.position.x == 99 && input->data.pointer.position.y == 49);
            CHECK(argand_tree_capture(app->tree, input->data.pointer.id).tree == app->tree);
            ++app->moves;
            break;
        case ARGAND_EVENT_POINTER_UP:
            CHECK(!input->data.pointer.pressed);
            ++app->ups;
            break;
        case ARGAND_EVENT_WHEEL:
            CHECK(input->data.wheel.dx == 0 && input->data.wheel.dy == 1);
            ++app->wheels;
            break;
        case ARGAND_EVENT_POINTER_CANCEL:
            CHECK(input->data.pointer_cancel.reason == ARGAND_CANCEL_HOST);
            CHECK(argand_tree_capture(app->tree, input->data.pointer_cancel.id).tree == NULL);
            ++app->cancels;
            break;
        case ARGAND_EVENT_FOCUS_LOSS:
            CHECK(argand_tree_focus(app->tree).tree == NULL);
            ++app->focus_losses;
            break;
        default:
            break;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult reserved_key(void *value, const ArgandEvent *input, ArgandByteView text)
{
    App *app = value;
    CHECK(input->kind == ARGAND_EVENT_KEY);
    if (input->data.key.key == 'x') {
        CHECK(!input->data.key.modifiers && text.count == 1 && *text.data == 'x');
    } else {
        CHECK(input->data.key.key == 'c' && input->data.key.modifiers == ARGAND_MOD_CONTROL && !text.count);
    }
    ++app->reserved;
    return ARGAND_RESULT_OK;
}

static ArgandResult after_input(void *value, const ArgandDispatchResult *dispatch)
{
    App *app = value;
    ++app->input_callbacks;
    if (dispatch->reserved) CHECK(++app->reserved_callbacks == app->reserved);
    if (dispatch->text_delivered) CHECK(app->texts == app->keys);
    CHECK(argand_tree_invalidate(app->tree, app->node, ARGAND_INVALIDATE_NONE) == ARGAND_RESULT_OK);
    if (app->fail_after_input && app->input_callbacks == 4) return ARGAND_RESULT_OUT_OF_RANGE;
    return ARGAND_RESULT_OK;
}

static volatile sig_atomic_t original_calls;

static void original_handler(int signal_number)
{
    if (signal_number == SIGTERM) ++original_calls;
}

static void report(App *app, ArgandPosixHost *host, ArgandResult result, ArgandPosixStep step)
{
    ArgandTimeUs deadline = 0;
    (void)argand_posix_host_input_deadline(host, &deadline);
    ArgandAnsiDiffStats stats;
    CHECK(argand_posix_host_present_stats(host, &stats) == ARGAND_RESULT_OK);
    const ArgandNodeId hover = argand_tree_hover(app->tree);
    fprintf(stderr, "{\"result\":%d,\"events\":%zu,\"resized\":%d,\"presented\":%d,"
            "\"signal\":%d,\"cleanup\":%d,\"columns\":%u,\"rows\":%u,\"deadline\":%" PRIu64 ","
            "\"keys\":%u,\"last_key\":%" PRIu32 ",\"texts\":%u,\"pastes\":%u,\"reserved\":%u,"
            "\"downs\":%u,\"moves\":%u,\"ups\":%u,\"wheels\":%u,\"cancels\":%u,\"focus_losses\":%u,"
            "\"updates\":%u,\"resize_events\":%u,\"capture\":%d,"
            "\"input_callbacks\":%u,\"reserved_callbacks\":%u,\"frames\":%" PRIu64 ","
            "\"last_bytes\":%zu,\"last_cells\":%zu,\"hovers\":%u,\"hover\":%d,\"hover_x\":%d,\"hover_y\":%d}\n",
            result, step.input_events, step.resized, step.presented, step.signal_number, step.cleanup_result,
            step.size.columns, step.size.rows, deadline, app->keys, app->last_key,
            app->texts, app->pastes, app->reserved, app->downs, app->moves, app->ups,
            app->wheels, app->cancels, app->focus_losses, app->updates, app->resize_events,
            argand_tree_capture(app->tree, 0).tree == app->tree, app->input_callbacks, app->reserved_callbacks,
            stats.frames, stats.last_bytes, stats.last_cells_changed, app->hovers,
            hover.tree == app->tree && hover.slot == app->node.slot && hover.generation == app->node.generation,
            app->hover_x, app->hover_y);
}

int main(int argc, char **argv)
{
    const bool alias_input = argc == 3 && strcmp(argv[2], "alias-input") == 0;
    const bool alias_output = argc == 3 && strcmp(argv[2], "alias-output") == 0;
    const bool fail_after_input = argc == 3 && strcmp(argv[2], "after-input-failure") == 0;
    const bool fail_after_resize = argc == 3 && strcmp(argv[2], "after-resize-failure") == 0;
    const bool fades = argc == 3 && strcmp(argv[2], "fades") == 0;   /* the second update moves one color by one level */
    const bool links = argc == 3 && strcmp(argv[2], "links") == 0;
    const bool unsaid = argc == 3 && strcmp(argv[2], "links-off") == 0;   /* the application links, the terminal has none */
    CHECK(argc == 2 || alias_input || alias_output || fail_after_input || fail_after_resize || fades || links || unsaid);
    FILE *commands = fdopen(atoi(argv[1]), "r");
    CHECK(commands);
    struct sigaction prior = {0};
    prior.sa_handler = original_handler;
    sigemptyset(&prior.sa_mask);
    CHECK(sigaction(SIGTERM, &prior, NULL) == 0);

    App app = {.fail_after_input = fail_after_input, .fades = fades, .links = links || unsaid};
    CHECK(argand_tree_create(NULL, &app.tree) == ARGAND_RESULT_OK);
    const ArgandComponentOps ops = {.measure = measure, .layout = layout, .update = update, .paint = paint, .event = event, .dispose = NULL};
    CHECK(argand_tree_mount(app.tree, (ArgandNodeId){0}, &ops, &app, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true},
                            &app.node) == ARGAND_RESULT_OK);
    const ArgandInputOptions input = {.escape_delay = 25, .paste_limit = 64};
    ArgandPosixHostOptions options = {
        .input_fd = STDIN_FILENO, .output_fd = STDOUT_FILENO,
        .capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .interactive = true, .utf8 = true,
                         .pointer = true, .bracketed_paste = true, .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}},
        .input = &input, .motion = ARGAND_MOTION_REDUCED, .output_timeout_ms = 100,
        .alternate_screen = true, .hide_cursor = true, .report_focus = true, .catch_signals = true,
        .reserved_key = reserved_key, .reserved_context = &app,
        .after_input = after_input, .input_context = &app,
    };
    options.capabilities.links = links;
    ArgandPosixHost *host = NULL;
    const int master = posix_openpt(O_RDWR | O_NOCTTY);
    CHECK(master >= 0 && grantpt(master) == 0 && unlockpt(master) == 0);
    const char *name = ptsname(master);
    CHECK(name);
    const int other_tty = open(name, O_RDWR | O_NOCTTY);
    CHECK(other_tty >= 0);
    ArgandPosixHostOptions unsupported = options;
    unsupported.input_fd = unsupported.output_fd = master;
    CHECK(argand_posix_host_open(app.tree, 1, NULL, &unsupported, &host) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    CHECK(!host);
    /* Indexed colour with no palette is the xterm palette, so the options are accepted and the same terminal check
     * refuses; a palette with a count and no entries is refused before it. */
    ArgandPosixHostOptions indexed = unsupported;
    indexed.capabilities.color = ARGAND_COLOR_INDEXED;
    CHECK(argand_posix_host_open(app.tree, 1, NULL, &indexed, &host) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY && !host);
    indexed.palette = (ArgandPaletteView){.colors = NULL, .count = 2};
    CHECK(argand_posix_host_open(app.tree, 1, NULL, &indexed, &host) == ARGAND_RESULT_INVALID_ARGUMENT && !host);
    unsupported.input_fd = STDIN_FILENO;
    unsupported.output_fd = other_tty;
    CHECK(argand_posix_host_open(app.tree, 1, NULL, &unsupported, &host) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    CHECK(!host);
    CHECK(close(other_tty) == 0 && close(master) == 0);
    int alias_fd = -1;
    if (alias_input || alias_output) {
        CHECK(ioctl(STDIN_FILENO, TIOCSCTTY, 0) == 0);
        alias_fd = open("/dev/tty", (alias_input ? O_RDONLY : O_WRONLY) | O_NOCTTY);
        CHECK(alias_fd >= 0);
        if (alias_input) options.input_fd = alias_fd;
        if (alias_output) options.output_fd = alias_fd;
    }
    const int output_flags = fcntl(options.output_fd, F_GETFL);
    CHECK(argand_posix_host_open(app.tree, 1, NULL, &options, &host) == ARGAND_RESULT_OK);
    app.host = host;
    /* The tree knows what the terminal shows: true color here, and dots and halves that the capabilities do not name. */
    ArgandTerminalColors shows;
    CHECK(argand_tree_terminal_colors(app.tree, &shows) == ARGAND_RESULT_OK && shows.depth == ARGAND_DEPTH_TRUECOLOR && !shows.ascii &&
          shows.width.ambiguous == ARGAND_WIDTH_ONE && shows.lacks == (ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE));
    if (fail_after_resize) {
        CHECK(argand_posix_host_set_after_resize(NULL, after_resize, &app) == ARGAND_RESULT_INVALID_ARGUMENT);
        CHECK(argand_posix_host_set_after_resize(host, after_resize, &app) == ARGAND_RESULT_OK);
    }
    ArgandPosixHost *second = NULL;
    CHECK(argand_posix_host_open(app.tree, 1, NULL, &options, &second) == ARGAND_RESULT_WRONG_PHASE && !second);
    ArgandPosixHostTuning tuning = {0};
    CHECK(argand_posix_host_tune(NULL, &tuning) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_posix_host_tune(host, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    tuning.present = (ArgandPosixPresentMode)7;
    CHECK(argand_posix_host_tune(host, &tuning) == ARGAND_RESULT_INVALID_ARGUMENT);
    tuning = (ArgandPosixHostTuning){.color_tolerance = ARGAND_ANSI_TOLERANCE_LIMIT + 1};
    CHECK(argand_posix_host_tune(host, &tuning) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandAnsiDiffStats stats;
    CHECK(argand_posix_host_present_stats(NULL, &stats) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_posix_host_present_stats(host, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_posix_host_present_stats(host, &stats) == ARGAND_RESULT_OK && stats.frames == 0);
    ArgandPosixStep sentinel = {.input_events = 17};
    CHECK(argand_posix_host_step(host, 0, NULL, &sentinel) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(sentinel.input_events == 17);
    fprintf(stderr, "READY\n");

    const ArgandKeyChord chords[] = {{.key = 'x', .modifiers = 0}, {.key = 'c', .modifiers = ARGAND_MOD_CONTROL}};
    const ArgandDispatchPolicy policy = {.reserved = chords, .reserved_count = sizeof(chords) / sizeof(chords[0]), .traverse_focus = true};
    for (;;) {
        char line[80];
        if (!fgets(line, sizeof(line), commands)) {
            if (errno == EINTR) {
                clearerr(commands);
                continue;
            }
            CHECK(false);
        }
        if (line[0] == 'q') {
            const ArgandResult result = argand_posix_host_close(host);
            report(&app, host, result, (ArgandPosixStep){0});
            break;
        }
        if (line[0] == 't') {
            /* t PRESENT UNSYNCHRONIZED HOVER TOLERANCE KEEP_UP */
            int present, unsynchronized, hover, tolerance, keep_up;
            CHECK(sscanf(line, "t %d %d %d %d %d", &present, &unsynchronized, &hover, &tolerance, &keep_up) == 5);
            const ArgandPosixHostTuning tune = {.present = (ArgandPosixPresentMode)present,
                                                .unsynchronized = unsynchronized != 0, .hover = hover != 0,
                                                .color_tolerance = (uint8_t)tolerance, .keep_up = keep_up != 0};
            report(&app, host, argand_posix_host_tune(host, &tune), (ArgandPosixStep){0});
            continue;
        }
        ArgandTimeUs now;
        CHECK(sscanf(line, "s %" SCNu64, &now) == 1);
        ArgandPosixStep step;
        const ArgandResult result = argand_posix_host_step(host, now, &policy, &step);
        report(&app, host, result, step);
        if (result != ARGAND_RESULT_OK || step.signal_number) break;
    }
    CHECK(argand_posix_host_step(host, 200000, &policy, &sentinel) == ARGAND_RESULT_WRONG_PHASE);
    CHECK(sentinel.input_events == 17);
    CHECK(argand_posix_host_close(host) == ARGAND_RESULT_OK);
    CHECK(argand_posix_host_set_after_resize(host, NULL, NULL) == ARGAND_RESULT_WRONG_PHASE);
    CHECK(argand_posix_host_tune(host, &(ArgandPosixHostTuning){0}) == ARGAND_RESULT_WRONG_PHASE);
    CHECK(argand_posix_host_present_stats(host, &stats) == ARGAND_RESULT_OK);
    CHECK((fcntl(options.output_fd, F_GETFL) & O_NONBLOCK) == (output_flags & O_NONBLOCK));
    CHECK(raise(SIGTERM) == 0 && original_calls == 1);
    /* Keep the controlling tty active while the driver checks restoration. */
    if (alias_fd >= 0) CHECK(fgetc(commands) == 'd');
    argand_posix_host_destroy(host);
    if (alias_fd >= 0) CHECK(close(alias_fd) == 0);
    argand_tree_destroy(app.tree);
    fclose(commands);
    return EXIT_SUCCESS;
}
