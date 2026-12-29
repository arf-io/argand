#include <argand/abi.h>
#include <argand/component.h>
#include <argand/layout.h>
#include <argand/paint.h>
#include <argand/widgets.h>
#include <stdio.h>

#ifdef ARGAND_SIGNAL_POSIX
#include <argand/posix_host.h>
#include <errno.h>
#include <poll.h>
#include <time.h>
#include <unistd.h>
#endif

enum { WIDTH = 12 };
static const ArgandCellSize frame_size = {WIDTH, 2};
static const ArgandCellStyle ink = {.foreground = {100, 230, 190, 255}, .background = {24, 32, 46, 255}};

typedef struct Meter { uint32_t level; bool terminal, focused; } Meter;

static ArgandResult measure(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *size)
{
    (void)context;
    const Meter *meter = state;
    ArgandCellSize measured = {WIDTH + (uint32_t)meter->terminal, 1};
    if (measured.columns < constraints.columns.min) measured.columns = constraints.columns.min;
    if (measured.rows < constraints.rows.min) measured.rows = constraints.rows.min;
    if (constraints.columns.bounded && measured.columns > constraints.columns.max)
        measured.columns = constraints.columns.max;
    if (constraints.rows.bounded && measured.rows > constraints.rows.max)
        measured.rows = constraints.rows.max;
    *size = measured;
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)state;
    (void)context;
    (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *state, ArgandPaintContext *context, ArgandCellSize assigned)
{
    const Meter *meter = state;
    const uint32_t prefix = (uint32_t)meter->terminal;
    const uint32_t width = assigned.columns < WIDTH + prefix ? assigned.columns : WIDTH + prefix;
    for (uint32_t column = 0; column < width; ++column) {
        const char *mark = column < prefix ? (meter->focused ? ">" : " ") :
                          (column - prefix < meter->level ? "#" : ".");
        const ArgandByteView glyph = {mark, 1};
        const ArgandResult result = argand_paint_glyph(context, (ArgandCellPoint){(int32_t)column, 0}, glyph, 1, ink);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult on_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    (void)context;
    Meter *meter = state;
    if (meter->terminal && (event->kind == ARGAND_EVENT_FOCUS_GAIN || event->kind == ARGAND_EVENT_FOCUS_LOSS)) {
        meter->focused = event->kind == ARGAND_EVENT_FOCUS_GAIN;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
        return ARGAND_RESULT_OK;
    }
    if (event->kind != ARGAND_EVENT_KEY || event->data.key.state != ARGAND_KEY_PRESS) return ARGAND_RESULT_OK;
    switch (event->data.key.key) {
    case '+':
        if (meter->level < WIDTH) ++meter->level;
        break;
    case '-':
        if (meter->level > 0) --meter->level;
        break;
    default:
        return ARGAND_RESULT_OK;
    }
    reply->consume = true;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static ArgandResult render(ArgandTree *tree)
{
    ArgandResult result = argand_tree_publish(tree, frame_size);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandFrame *frame = argand_tree_frame(tree);
    for (uint32_t y = 0; y < frame_size.rows; ++y) {
        for (uint32_t x = 0; x < frame_size.columns;) {
            ArgandCellView cell;
            result = argand_frame_cell(frame, (ArgandCellPoint){(int32_t)x, (int32_t)y}, &cell);
            if (result != ARGAND_RESULT_OK) return result;
            if (cell.glyph_columns == 0) {
                if (fputc(' ', stdout) == EOF) return ARGAND_RESULT_TRANSPORT_FAILED;
                ++x;
            } else {
                if (fwrite(cell.glyph.data, 1, cell.glyph.count, stdout) != cell.glyph.count)
                    return ARGAND_RESULT_TRANSPORT_FAILED;
                x += cell.glyph_columns;
            }
        }
        if (fputc('\n', stdout) == EOF) return ARGAND_RESULT_TRANSPORT_FAILED;
    }
    return fflush(stdout) == 0 ? ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

static ArgandResult mount_signal(ArgandTree *tree, Meter *meter, ArgandNodeId *out)
{
    const ArgandMountOptions passive = {.enabled = true};
    const ArgandBoxLayout box = {.kind = ARGAND_BOX_LAYOUT_COLUMN};
    ArgandNodeId root;
    ArgandResult result = argand_box_layout_mount(tree, (ArgandNodeId){0}, passive, &box, &root);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandLabelOptions label = {.text = {"Signal level", 12}, .style = {
        .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE, .align = ARGAND_ALIGN_START,
        .direction = ARGAND_DIRECTION_AUTO, .tab_stop = 4, .color = ink
    }};
    ArgandNodeId title;
    result = argand_label_mount(tree, root, passive, &label, &title);
    if (result != ARGAND_RESULT_OK) return result;
    static const ArgandComponentOps ops = {.measure = measure, .layout = layout, .paint = paint, .event = on_event};
    const ArgandMountOptions interactive = {.enabled = true, .focusable = true};
    return argand_tree_mount(tree, root, &ops, meter, interactive, out);
}

static int read_command(void)
{
    const int command = getchar();
    if (command == EOF || command == '\n') return command;
    int character;
    do {
        character = getchar();
    } while (character != '\n' && character != EOF);
    return command;
}

static ArgandResult run_signal(ArgandTree *tree, Meter *meter)
{
    ArgandNodeId signal;
    ArgandResult result = mount_signal(tree, meter, &signal);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandTimeUs now = 0;
    result = argand_tree_tick(tree, now, ARGAND_MOTION_FULL);
    if (result == ARGAND_RESULT_OK) result = render(tree);
    if (result == ARGAND_RESULT_OK) result = argand_tree_set_focus(tree, signal);
    if (result != ARGAND_RESULT_OK) return result;

    for (int command = read_command(); command != EOF && command != 'q'; command = read_command()) {
        if (command != '+' && command != '-') continue;
        if (now <= UINT64_MAX - 50000) now += 50000;
        result = argand_tree_tick(tree, now, ARGAND_MOTION_FULL);
        if (result != ARGAND_RESULT_OK) return result;
        const ArgandEvent event = {.kind = ARGAND_EVENT_KEY, .at = now,
                                   .data.key = {.key = (uint32_t)command, .modifiers = 0, .state = ARGAND_KEY_PRESS}};
        ArgandDispatchResult delivery;
        result = argand_tree_dispatch(tree, &event, (ArgandByteView){0}, NULL, &delivery);
        if (result == ARGAND_RESULT_OK) result = render(tree);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ferror(stdin) ? ARGAND_RESULT_TRANSPORT_FAILED : ARGAND_RESULT_OK;
}

#ifdef ARGAND_SIGNAL_POSIX
typedef struct TerminalSignal {
    ArgandTree *tree;
    ArgandNodeId node;
    bool quit;
} TerminalSignal;

static ArgandResult focus_meter(void *context, ArgandCellSize size)
{
    (void)size;
    TerminalSignal *app = context;
    ArgandNodeGeometry geometry;
    const ArgandResult result = argand_tree_geometry(app->tree, app->node, &geometry);
    if (result != ARGAND_RESULT_OK || !geometry.placed || !geometry.clip.size.columns || !geometry.clip.size.rows)
        return result;
    return argand_tree_set_focus(app->tree, app->node);
}

static ArgandResult quit_signal(void *context, const ArgandEvent *event, ArgandByteView text)
{
    (void)text;
    TerminalSignal *app = context;
    if (event->data.key.state == ARGAND_KEY_PRESS) app->quit = true;
    return ARGAND_RESULT_OK;
}

static ArgandResult current_time(ArgandTimeUs *out)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return ARGAND_RESULT_TRANSPORT_FAILED;
    *out = (ArgandTimeUs)now.tv_sec * UINT64_C(1000000) + (ArgandTimeUs)now.tv_nsec / 1000;
    return ARGAND_RESULT_OK;
}

static ArgandResult run_terminal(ArgandTree *tree, Meter *meter, const ArgandPosixTerminalReport *terminal, int *signal_number)
{
    ArgandTerminalCapabilities caps = terminal->capabilities;
    ArgandPaletteView palette = {0};
    ArgandRgba entries[ARGAND_XTERM256_COLORS];
    if (caps.color == ARGAND_COLOR_INDEXED) {
        const ArgandResult result = argand_xterm256_palette(entries, ARGAND_XTERM256_COLORS);
        if (result != ARGAND_RESULT_OK) return result;
        palette = (ArgandPaletteView){.colors = entries, .count = ARGAND_XTERM256_COLORS};
    }
    meter->terminal = true;
    TerminalSignal app = {.tree = tree};
    ArgandResult result = mount_signal(tree, meter, &app.node);
    if (result != ARGAND_RESULT_OK) return result;
    caps.pointer = false;
    caps.bracketed_paste = false;
    const ArgandPosixHostOptions options = {
        .input_fd = STDIN_FILENO, .output_fd = STDOUT_FILENO, .capabilities = caps,
        .color_reason = terminal->color_reason, .ask_color = terminal->ask_color,
        .matte = {24, 32, 46, 255}, .palette = palette, .output_timeout_ms = 250,
        .motion = ARGAND_MOTION_FULL,
        .alternate_screen = true, .hide_cursor = true, .catch_signals = true,
        .reserved_key = quit_signal, .reserved_context = &app,
    };
    const ArgandKeyChord quit[] = {{.key = 'q', .modifiers = 0}, {.key = 'c', .modifiers = ARGAND_MOD_CONTROL}};
    const ArgandDispatchPolicy policy = {.reserved = quit, .reserved_count = sizeof(quit) / sizeof(quit[0]), .traverse_focus = false};
    ArgandTimeUs now;
    ArgandPosixHost *host = NULL;
    result = current_time(&now);
    if (result == ARGAND_RESULT_OK) result = argand_posix_host_open(tree, now, NULL, &options, &host);
    if (result == ARGAND_RESULT_OK) result = argand_posix_host_set_after_resize(host, focus_meter, &app);
    while (result == ARGAND_RESULT_OK && !app.quit && !*signal_number) {
        ArgandPosixStep step = {0};
        result = current_time(&now);
        if (result != ARGAND_RESULT_OK) break;
        result = argand_posix_host_step(host, now, &policy, &step);
        *signal_number = step.signal_number;
        if (result != ARGAND_RESULT_OK || app.quit || *signal_number) break;
        struct pollfd input = {STDIN_FILENO, POLLIN, 0};
        if (poll(&input, 1, 50) < 0 && errno != EINTR) result = ARGAND_RESULT_TRANSPORT_FAILED;
    }
    if (host) {
        const ArgandResult cleanup = argand_posix_host_close(host);
        argand_posix_host_destroy(host);
        if (result == ARGAND_RESULT_OK) result = cleanup;
    }
    return result;
}
#endif

int main(void)
{
    Meter meter = {.level = 4};
    ArgandResult result = ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    ArgandTree *tree = NULL;
    int signal_number = 0;
    if (argand_abi_version() == ARGAND_ABI_VERSION) {
        result = argand_tree_create(NULL, &tree);
#ifdef ARGAND_SIGNAL_POSIX
        if (result == ARGAND_RESULT_OK) {
            ArgandPosixTerminalReport terminal;
            result = argand_posix_terminal_probe(STDIN_FILENO, STDOUT_FILENO, NULL, &terminal);
            if (result == ARGAND_RESULT_OK && terminal.host_available)
                result = run_terminal(tree, &meter, &terminal, &signal_number);
            else if (result == ARGAND_RESULT_OK)
                result = run_signal(tree, &meter);
        }
#else
        if (result == ARGAND_RESULT_OK) result = run_signal(tree, &meter);
#endif
    }
    argand_tree_destroy(tree);
    if (result == ARGAND_RESULT_OK) return signal_number ? 128 + signal_number : 0;
    const char *name = argand_result_name((int32_t)result);
    fprintf(stderr, "Signal consumer failed with %s (%d)\n", name ? name : "unknown result", (int)result);
    return 1;
}
