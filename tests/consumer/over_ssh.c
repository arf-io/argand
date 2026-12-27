/* A program with a moving picture, to be run in a terminal at the far end of a connection (over_ssh.py). Its first row says
 * what the program knows, in one run of one style so that it goes out whole in every picture: the clock of the machine, the
 * size, how many colours, and the last thing somebody did. */
#include <argand/posix_host.h>

#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct Far { ArgandTimeUs now; unsigned pictures; ArgandColorMode color; char did[48]; bool quit, small, keep_up, tune; } Far;

static ArgandTimeUs clock_us(clockid_t id)
{
    struct timespec t;
    clock_gettime(id, &t);
    return (ArgandTimeUs)t.tv_sec * 1000000 + (ArgandTimeUs)t.tv_nsec / 1000;
}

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

static ArgandResult update(void *state, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    Far *far = state;
    far->now = info.now;
    ++far->pictures;
    reply->next = (ArgandDeadline){.scheduled = true, .at = info.now + 16000};
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static ArgandResult event(void *state, ArgandEventContext *context, const ArgandEvent *e, ArgandEventReply *reply)
{
    Far *far = state;
    (void)context; (void)reply;
    if (e->kind == ARGAND_EVENT_KEY) {
        const uint32_t key = e->data.key.key;
        snprintf(far->did, sizeof far->did, "key %x", (unsigned)key);
        if (key == 'q') far->quit = true;
        if (key == 's') { far->keep_up = !far->keep_up; far->tune = true; }
    } else if (e->kind == ARGAND_EVENT_POINTER_DOWN) {
        snprintf(far->did, sizeof far->did, "down %d %d", (int)e->data.pointer.position.x, (int)e->data.pointer.position.y);
    } else if (e->kind == ARGAND_EVENT_WHEEL) {
        snprintf(far->did, sizeof far->did, "wheel");
    } else if (e->kind == ARGAND_EVENT_PASTE) {
        snprintf(far->did, sizeof far->did, "paste %d", (int)e->data.text.count);
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *state, ArgandPaintContext *context, ArgandCellSize size)
{
    const Far *far = state;
    char line[160];
    const int n = snprintf(line, sizeof line, "[n=%u t=%llu size=%dx%d color=%d did=%s]", far->pictures, (unsigned long long)(clock_us(CLOCK_REALTIME) / 1000),
                           (int)size.columns, (int)size.rows, (int)far->color, far->did);
    const uint8_t beat = (uint8_t)(20 + far->pictures * 29 % 101);
    for (int x = 0; x < n && x < (int)size.columns; ++x) {
        const ArgandResult result = argand_paint_glyph(context, (ArgandCellPoint){x, 0}, (ArgandByteView){line + x, 1}, 1,
                                                       (ArgandCellStyle){.foreground = {255, 255, 255, 255}, .background = {beat, 0, 0, 255}});
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (far->small) return ARGAND_RESULT_OK;
    /* Every cell has other colours in every picture: the most that a picture can cost. */
    for (int32_t y = 1; y < (int32_t)size.rows; ++y) for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
        const uint32_t v = ((uint32_t)x * 2654435761u ^ (uint32_t)y * 40503u) + far->pictures * 7919u;
        const ArgandResult result = argand_paint_glyph(context, (ArgandCellPoint){x, y}, (ArgandByteView){"\xe2\x96\x80", 3}, 1,
            (ArgandCellStyle){.foreground = {(uint8_t)(v >> 3), (uint8_t)(v >> 9), 200, 255}, .background = {(uint8_t)(v >> 13), 40, (uint8_t)(v >> 5), 255}});
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

int main(int argc, char **argv)
{
    ArgandPosixTerminalReport report;
    if (argand_posix_terminal_probe(STDIN_FILENO, STDOUT_FILENO, NULL, &report) != ARGAND_RESULT_OK || !report.host_available) {
        fprintf(stderr, "no terminal\n");
        return 2;
    }
    /* keep-up: leave out pictures while the terminal is behind (s changes it); small: the first row alone. */
    bool keep_up = false, small = false;
    for (int i = 1; i < argc; ++i) { keep_up = keep_up || !strcmp(argv[i], "keep-up"); small = small || !strcmp(argv[i], "small"); }
    Far far = {.color = report.capabilities.color, .did = "nothing", .small = small, .keep_up = keep_up};
    ArgandTree *tree;
    ArgandNodeId root;
    const ArgandComponentOps ops = {.measure = measure, .layout = layout, .update = update, .paint = paint, .event = event};
    if (argand_tree_create(NULL, &tree) != ARGAND_RESULT_OK ||
        argand_tree_mount(tree, (ArgandNodeId){0}, &ops, &far, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true}, &root) != ARGAND_RESULT_OK) return 3;
    const ArgandPosixHostOptions options = {.input_fd = STDIN_FILENO, .output_fd = STDOUT_FILENO, .capabilities = report.capabilities,
        .matte = {0, 0, 0, 255}, .motion = ARGAND_MOTION_FULL, .output_timeout_ms = 5000, .alternate_screen = true, .hide_cursor = true, .catch_signals = true,
        .color_reason = report.color_reason, .ask_color = report.ask_color};
    ArgandPosixHost *host;
    const ArgandTimeUs epoch = clock_us(CLOCK_MONOTONIC);
    ArgandResult result = argand_posix_host_open(tree, 0, NULL, &options, &host);
    if (result != ARGAND_RESULT_OK) { fprintf(stderr, "not opened: %d\n", (int)result); return 3; }
    const ArgandPosixHostTuning tuning = {.hover = true, .keep_up = keep_up};
    result = argand_posix_host_tune(host, &tuning);
    int stopped = 0;
    while (result == ARGAND_RESULT_OK && !far.quit && !stopped) {
        ArgandPosixStep step;
        result = argand_posix_host_step(host, clock_us(CLOCK_MONOTONIC) - epoch, NULL, &step);
        stopped = step.signal_number;
        if (far.tune && result == ARGAND_RESULT_OK && !stopped) {
            far.tune = false;
            result = argand_posix_host_tune(host, &(ArgandPosixHostTuning){.hover = true, .keep_up = far.keep_up});
        }
        if (!argand_tree_focus(tree).tree) (void)argand_tree_set_focus(tree, root);
        if (!far.quit) (void)poll(&(struct pollfd){.fd = STDIN_FILENO, .events = POLLIN}, 1, 8);
    }
    const ArgandResult closed = argand_posix_host_close(host);
    argand_posix_host_destroy(host);
    argand_tree_destroy(tree);
    printf("left %d %d\n", (int)result, (int)closed);
    return stopped ? 128 + stopped : result == ARGAND_RESULT_OK && closed == ARGAND_RESULT_OK ? 0 : 4;
}
