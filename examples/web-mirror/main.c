/* One tree, shown in a terminal and in a browser at once.
 *
 *   web-mirror [--port P]          the terminal, mirrored to a browser
 *   web-mirror --web-only [--port P]  a browser only; no terminal needed
 *
 * The program shows an address such as http://127.0.0.1:P/#t=... on its
 * terminal (standard output if it is one, else the controlling terminal;
 * never a file or a pipe). Open it in a browser on the same machine. In the
 * terminal mode, press Enter to start once you have it. Typing, clicks and
 * the wheel from either side reach the same tree; q quits. */
#define _POSIX_C_SOURCE 200809L

#include <argand/posix_host.h>
#include <argand/text.h>
#include <argand/web_host.h>

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct Demo {
    char typed[48];
    size_t typed_count;
    ArgandCellPoint pointer;
    uint32_t pressed;
    int32_t scrolled;
    unsigned frame;
    bool quit;
} Demo;

static const ArgandCellStyle ink = {{220, 226, 240, 255}, {14, 16, 24, 255}};
static const ArgandCellStyle dim = {{120, 132, 160, 255}, {14, 16, 24, 255}};
static const ArgandCellStyle accent = {{120, 220, 170, 255}, {14, 16, 24, 255}};

static void text(ArgandPaintContext *paint, int32_t x, int32_t y, const char *utf8, ArgandCellStyle style, int32_t right)
{
    const ArgandByteView all = {utf8, strlen(utf8)};
    for (size_t at = 0; at < all.count && x < right;) {
        size_t next = at;
        uint32_t scalar;
        if (argand_utf8_decode(all, &next, &scalar) != ARGAND_RESULT_OK) return;
        (void)argand_paint_glyph(paint, (ArgandCellPoint){x++, y}, (ArgandByteView){utf8 + at, next - at}, 1, style);
        at = next;
    }
}

static ArgandResult measure(const void *state, ArgandMeasureContext *context, ArgandConstraints limits, ArgandCellSize *out)
{
    (void)state; (void)context;
    *out = (ArgandCellSize){limits.columns.max, limits.rows.max};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)state; (void)context; (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult update(void *state, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    Demo *demo = state;
    ++demo->frame;
    reply->invalidate = info.motion == ARGAND_MOTION_FULL ? ARGAND_INVALIDATE_PAINT : ARGAND_INVALIDATE_NONE;
    reply->next = (ArgandDeadline){true, info.now + 50000};
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *state, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Demo *demo = state;
    const int32_t w = (int32_t)size.columns, h = (int32_t)size.rows;
    (void)argand_paint_fill(paint, (ArgandCellRect){{0, 0}, size}, ink.background);
    if (w < 24 || h < 12) {
        text(paint, 0, 0, "web-mirror: too small", ink, w);
        return ARGAND_RESULT_OK;
    }
    /* A frame in box drawing, joined at the divider. */
    for (int32_t x = 1; x < w - 1; ++x) {
        text(paint, x, 0, "\xe2\x94\x80", dim, w);
        text(paint, x, 4, "\xe2\x94\x80", dim, w);
        text(paint, x, h - 1, "\xe2\x94\x80", dim, w);
    }
    for (int32_t y = 1; y < h - 1; ++y) {
        text(paint, 0, y, "\xe2\x94\x82", dim, w);
        text(paint, w - 1, y, "\xe2\x94\x82", dim, w);
    }
    text(paint, 0, 0, "\xe2\x94\x8c", dim, w);
    text(paint, w - 1, 0, "\xe2\x94\x90", dim, w);
    text(paint, 0, 4, "\xe2\x94\x9c", dim, w);
    text(paint, w - 1, 4, "\xe2\x94\xa4", dim, w);
    text(paint, 0, h - 1, "\xe2\x94\x94", dim, w);
    text(paint, w - 1, h - 1, "\xe2\x94\x98", dim, w);
    text(paint, 2, 0, " web-mirror ", accent, w - 1);

    char line[96];
    snprintf(line, sizeof line, "typed: %.*s_", (int)demo->typed_count, demo->typed);
    text(paint, 2, 1, line, ink, w - 1);
    snprintf(line, sizeof line, "pointer: %d,%d  buttons: %u  wheel: %d", demo->pointer.x, demo->pointer.y,
             demo->pressed, demo->scrolled);
    text(paint, 2, 2, line, ink, w - 1);
    text(paint, 2, 3, "q quits", dim, w - 1);

    /* A moving Braille wave: two dots per column, rising and falling. */
    static const char *const heights[] = {"\xe2\xa3\x80", "\xe2\xa3\xa4", "\xe2\xa3\xb6", "\xe2\xa3\xbf",
                                          "\xe2\xa0\xbf", "\xe2\xa0\x9b", "\xe2\xa0\x89", "\xe2\xa0\x80"};
    for (int32_t x = 2; x < w - 2; ++x) {
        const unsigned phase = (unsigned)(x + (int32_t)demo->frame) % 14u;
        text(paint, x, 6, heights[phase < 7 ? phase : 13 - phase], accent, w - 1);
    }
    /* Block elements as a ramp, then wide glyphs. */
    static const char *const blocks[] = {"\xe2\x96\x81", "\xe2\x96\x82", "\xe2\x96\x83", "\xe2\x96\x84",
                                         "\xe2\x96\x85", "\xe2\x96\x86", "\xe2\x96\x87", "\xe2\x96\x88"};
    for (int32_t x = 2; x < w - 2 && x < 34; ++x) text(paint, x, 8, blocks[(x - 2) / 4 % 8], ink, w - 1);
    static const char *const wide[] = {"\xe5\xa4\x9c", "\xe6\x83\xb3", "\xe6\x9b\xb2", "\xe3\x81\xae",
                                       "\xe7\xaa\x93", "\xf0\x9f\x8c\x99"};
    for (int32_t i = 0; i < 6 && 2 + i * 2 < w - 3; ++i)
        (void)argand_paint_glyph(paint, (ArgandCellPoint){2 + i * 2, 10}, (ArgandByteView){wide[i], strlen(wide[i])}, 2, ink);
    return ARGAND_RESULT_OK;
}

static ArgandResult on_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Demo *demo = state;
    (void)context;
    switch (event->kind) {
        case ARGAND_EVENT_RESIZE: reply->focus = true; break;
        case ARGAND_EVENT_KEY:
            if (event->data.key.key == 'q' && !event->data.key.modifiers) demo->quit = true;
            if (event->data.key.key == ARGAND_KEY_BACKSPACE && demo->typed_count) {
                do --demo->typed_count;
                while (demo->typed_count && ((unsigned char)demo->typed[demo->typed_count] & 0xc0) == 0x80);
                reply->consume = true;
            }
            break;
        case ARGAND_EVENT_TEXT:
            if (demo->typed_count + event->data.text.count < sizeof demo->typed) {
                memcpy(demo->typed + demo->typed_count, event->data.text.data, event->data.text.count);
                demo->typed_count += event->data.text.count;
            }
            break;
        case ARGAND_EVENT_POINTER_DOWN: case ARGAND_EVENT_POINTER_MOVE: case ARGAND_EVENT_POINTER_UP:
            demo->pointer = event->data.pointer.position;
            demo->pressed = event->data.pointer.pressed;
            if (event->kind == ARGAND_EVENT_POINTER_DOWN) reply->focus = true;
            break;
        case ARGAND_EVENT_WHEEL: demo->scrolled += event->data.wheel.dy; break;
        default: break;
    }
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static ArgandTimeUs monotonic(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (ArgandTimeUs)t.tv_sec * 1000000 + (ArgandTimeUs)t.tv_nsec / 1000;
}

int main(int argc, char **argv)
{
    bool web_only = false;
    unsigned long port = 0;
    for (int i = 1; i < argc; ++i) {
        char *end = NULL;
        if (!strcmp(argv[i], "--web-only")) web_only = true;
        else if (!strcmp(argv[i], "--port") && i + 1 < argc && (port = strtoul(argv[++i], &end, 10), *end == 0) &&
                 port >= 1 && port <= 65535) continue;
        else {
            fprintf(stderr, "usage: web-mirror [--web-only] [--port 1..65535]\n");
            return 2;
        }
    }

    static const ArgandComponentOps ops = {measure, layout, update, paint, on_event, NULL};
    Demo demo = {0};
    ArgandTree *tree = NULL;
    ArgandNodeId node;
    if (argand_tree_create(NULL, &tree) != ARGAND_RESULT_OK ||
        argand_tree_mount(tree, (ArgandNodeId){0}, &ops, &demo, (ArgandMountOptions){true, true, true}, &node) != ARGAND_RESULT_OK)
        return 1;

    /* The address is shown only on a terminal: in a captured output it would
     * stay usable for anyone who reads the file. */
    const int shown = isatty(STDOUT_FILENO) ? STDOUT_FILENO : open("/dev/tty", O_WRONLY | O_CLOEXEC);
    if (shown < 0) {
        fprintf(stderr, web_only ? "web-mirror: --web-only needs a terminal to show its address\n"
                                 : "web-mirror: needs a terminal (or --web-only with a terminal to show the address)\n");
        return 2;
    }

    /* The web host first: its address goes on the terminal before the
     * terminal host takes the screen. A mirrored terminal is opened without
     * focus reports, so switching to the browser does not cancel its input. */
    ArgandWebHost *web = NULL;
    const ArgandWebHostOptions web_options = {
        .port = (uint16_t)port, .title = "web-mirror", .mode = web_only ? ARGAND_HOST_MODE_DRIVE : ARGAND_HOST_MODE_MIRROR,
        .matte = ink.background, .motion = ARGAND_MOTION_FULL,
    };
    if (argand_web_host_open(tree, 0, NULL, &web_options, &web) != ARGAND_RESULT_OK) {
        fprintf(stderr, "web-mirror: cannot listen on that port\n");
        return 1;
    }
    dprintf(shown, "web-mirror: open %s in a browser on this machine (it works once, within 10 minutes)\n",
            argand_web_host_url(web));

    ArgandPosixHost *terminal = NULL;
    if (!web_only) {
        ArgandPosixTerminalReport report;
        if (argand_posix_terminal_probe(STDIN_FILENO, STDOUT_FILENO, NULL, &report) != ARGAND_RESULT_OK || !report.host_available) {
            fprintf(stderr, "web-mirror: needs a terminal (or --web-only)\n");
            argand_web_host_destroy(web);
            return 1;
        }
        printf("Press Enter to start.\n");
        fflush(stdout);
        char line[16];
        if (!fgets(line, sizeof line, stdin)) return 1;
        /* A terminal of 256 colours is written in the reference xterm palette, borrowed until the host closes. */
        static ArgandRgba indexed[ARGAND_XTERM256_COLORS];
        argand_xterm256_palette(indexed, ARGAND_XTERM256_COLORS);
        const ArgandPosixHostOptions options = {
            .input_fd = STDIN_FILENO, .output_fd = STDOUT_FILENO, .capabilities = report.capabilities,
            .color_reason = report.color_reason, .ask_color = report.ask_color,
            .palette = {indexed, ARGAND_XTERM256_COLORS}, .matte = ink.background, .motion = ARGAND_MOTION_FULL, .output_timeout_ms = 250,
            .alternate_screen = true, .hide_cursor = true, .report_focus = false, .catch_signals = true,
        };
        if (argand_posix_host_open(tree, 0, NULL, &options, &terminal) != ARGAND_RESULT_OK) {
            fprintf(stderr, "web-mirror: cannot open the terminal\n");
            argand_web_host_destroy(web);
            return 1;
        }
    }

    const ArgandTimeUs epoch = monotonic();
    ArgandTimeUs shown_at = 0;  /* when the last address was shown */
    int status = 0;
    while (!demo.quit) {
        const ArgandTimeUs now = monotonic() - epoch;
        if (terminal) {
            ArgandPosixStep step;
            if (argand_posix_host_step(terminal, now, NULL, &step) != ARGAND_RESULT_OK) { status = 1; break; }
            if (step.signal_number) break;
        }
        if (web) {
            ArgandWebStep step;
            const ArgandResult result = argand_web_host_step(web, now, NULL, &step);
            if (result != ARGAND_RESULT_OK && !terminal) { status = 1; break; }
            if (result != ARGAND_RESULT_OK) { argand_web_host_destroy(web); web = NULL; }  /* the terminal goes on */
            else if (step.admissions && !terminal) {
                dprintf(shown, "web-mirror: the address was used; the next browser can open %s (once, within 10 minutes)\n",
                        argand_web_host_url(web));
                shown_at = now;
            } else if (!terminal && !step.clients && now - shown_at >= (ArgandTimeUs)9 * 60 * 1000000) {
                /* An unused address expires after 10 minutes: show the next one before that. */
                dprintf(shown, "web-mirror: no browser came; the earlier address expires unused. Open %s instead "
                        "(once, within 10 minutes)\n", argand_web_host_url(web));
                shown_at = now;
            }
        }
        /* Wait for input, a browser, or the next frame. */
        struct pollfd fds[1 + ARGAND_WEB_HOST_MAX_POLL_FDS];
        nfds_t count = 0;
        if (terminal) fds[count++] = (struct pollfd){.fd = STDIN_FILENO, .events = POLLIN};
        if (web) {
            ArgandPollFd wanted[ARGAND_WEB_HOST_MAX_POLL_FDS];
            const size_t n = argand_web_host_poll_fds(web, wanted, ARGAND_WEB_HOST_MAX_POLL_FDS);
            for (size_t i = 0; i < n && i < ARGAND_WEB_HOST_MAX_POLL_FDS; ++i)
                fds[count++] = (struct pollfd){wanted[i].fd, (short)((wanted[i].want_read ? POLLIN : 0) |
                                                                     (wanted[i].want_write ? POLLOUT : 0)), 0};
        }
        (void)poll(fds, count, 16);
    }
    if (web) argand_web_host_destroy(web);
    if (terminal) argand_posix_host_destroy(terminal);
    if (shown != STDOUT_FILENO) close(shown);
    argand_tree_destroy(tree);
    return status;
}
