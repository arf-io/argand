/* A program that says how many colors it sends, why, and what was typed, for a terminal that color_terminal.py plays. The keys
 * a, t, 2, 6 and n choose the colors while it runs, and q leaves. */
#include <argand/posix_host.h>

#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct Shown { ArgandColorMode color; ArgandColorReason why; char typed[24]; size_t count; ArgandColorChoice choice; bool chosen, quit; } Shown;

static ArgandResult measure(const void *state, ArgandMeasureContext *context, ArgandConstraints limits, ArgandCellSize *size)
{
    (void)state; (void)context;
    *size = (ArgandCellSize){limits.columns.max, limits.rows.max};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)state; (void)context; (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult event(void *state, ArgandEventContext *context, const ArgandEvent *e, ArgandEventReply *reply)
{
    static const struct { char key; ArgandColorChoice choice; } keys[] = {
        {'a', ARGAND_COLORS_AUTO}, {'t', ARGAND_COLORS_TRUECOLOR}, {'2', ARGAND_COLORS_256}, {'6', ARGAND_COLORS_16}, {'n', ARGAND_COLORS_NONE}};
    Shown *shown = state;
    (void)context;
    if (e->kind != ARGAND_EVENT_KEY) return ARGAND_RESULT_OK;
    const uint32_t key = e->data.key.key;
    if (key > ' ' && key < 127 && shown->count + 1 < sizeof shown->typed) shown->typed[shown->count++] = (char)key;
    for (size_t i = 0; i < sizeof keys / sizeof *keys; ++i)
        if (key == (uint32_t)keys[i].key) { shown->choice = keys[i].choice; shown->chosen = true; }
    shown->quit = shown->quit || key == 'q';
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *state, ArgandPaintContext *context, ArgandCellSize size)
{
    const Shown *shown = state;
    char line[96];
    const int n = snprintf(line, sizeof line, "[%d %s %s]", (int)shown->color, argand_color_reason_name(shown->why), shown->typed);
    for (int x = 0; x < (int)size.columns; ++x) {
        const ArgandResult result = argand_paint_glyph(context, (ArgandCellPoint){x, 0}, (ArgandByteView){x < n ? line + x : " ", 1}, 1,
                                                       (ArgandCellStyle){.foreground = {95, 175, 215, 255}, .background = {8, 8, 8, 255}});
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandTimeUs now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (ArgandTimeUs)t.tv_sec * 1000000 + (ArgandTimeUs)t.tv_nsec / 1000;
}

int main(int argc, char **argv)
{
    ArgandPosixTerminalReport report;
    if (argand_posix_terminal_probe(STDIN_FILENO, STDOUT_FILENO, NULL, &report) != ARGAND_RESULT_OK || !report.host_available) return 2;
    if (argc > 1 && !strcmp(argv[1], "pictures")) report.capabilities.pictures.way = ARGAND_PICTURES_ASK;
    Shown shown = {.color = report.capabilities.color, .why = report.color_reason};
    ArgandTree *tree;
    ArgandNodeId root;
    const ArgandComponentOps ops = {.measure = measure, .layout = layout, .paint = paint, .event = event};
    if (argand_tree_create(NULL, &tree) != ARGAND_RESULT_OK ||
        argand_tree_mount(tree, (ArgandNodeId){0}, &ops, &shown, (ArgandMountOptions){.enabled = true, .focusable = true}, &root) != ARGAND_RESULT_OK) return 3;
    const ArgandPosixHostOptions options = {.input_fd = STDIN_FILENO, .output_fd = STDOUT_FILENO, .capabilities = report.capabilities, .motion = ARGAND_MOTION_REDUCED,
        .output_timeout_ms = 5000, .alternate_screen = true, .catch_signals = true, .color_reason = report.color_reason, .ask_color = report.ask_color};
    ArgandPosixHost *host;
    ArgandResult result = argand_posix_host_open(tree, now_us(), NULL, &options, &host);
    if (result != ARGAND_RESULT_OK) return 3;
    const ArgandPosixHostTuning wrong = {.colors = (ArgandColorChoice)(ARGAND_COLORS_NONE + 1)};
    if (argand_posix_host_tune(host, &wrong) != ARGAND_RESULT_INVALID_ARGUMENT) return 5;
    bool stopped = false;
    while (result == ARGAND_RESULT_OK && !shown.quit && !stopped) {
        ArgandPosixStep step;
        if (!argand_tree_focus(tree).tree) (void)argand_tree_set_focus(tree, root);
        result = argand_posix_host_step(host, now_us(), NULL, &step);
        stopped = step.signal_number != 0;
        if (result == ARGAND_RESULT_OK && shown.chosen) {
            shown.chosen = false;
            result = argand_posix_host_tune(host, &(ArgandPosixHostTuning){.colors = shown.choice});
        }
        if (result == ARGAND_RESULT_OK && (step.color != shown.color || step.color_reason != shown.why)) {
            shown.color = step.color;
            shown.why = step.color_reason;
            result = argand_tree_invalidate(tree, root, ARGAND_INVALIDATE_PAINT);
        } else if (!shown.quit) (void)poll(&(struct pollfd){.fd = STDIN_FILENO, .events = POLLIN}, 1, 8);
    }
    const ArgandResult closed = argand_posix_host_close(host);
    argand_posix_host_destroy(host);
    argand_tree_destroy(tree);
    return result == ARGAND_RESULT_OK && closed == ARGAND_RESULT_OK ? 0 : 4;
}
