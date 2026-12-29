/* Tests of Argand::web_host. They use loopback TCP only (127.0.0.1 and
 * ::1, ports chosen by the system) and never reach another host.
 *
 *   argand_web_host_probe unit
 *       in-process checks: handshake vector, open refusals, defaults,
 *       secrets, key parity with the terminal decoder, SIGPIPE disposition,
 *       re-entrancy, an allocation failure while encoding
 *   argand_web_host_probe serve CMD_FD REPORT_FD [OPTION...]
 *   argand_web_host_probe mirror CMD_FD REPORT_FD web-first|posix-first
 *       a host that tests/consumer/web_host.py steps: one command per line
 *       on CMD_FD, one JSON line per command on REPORT_FD. Secrets travel
 *       only on that pipe; the probe writes nothing to stdout or stderr
 *       unless a check fails. */
#define _XOPEN_SOURCE 700

#include <argand/posix_host.h>
#include <argand/text.h>
#include <argand/web_host.h>

#include "present_internal.h"
#include "web_host_internal.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <unistd.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "web host probe line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

/* ---- the application ------------------------------------------------- */

typedef struct Logged {
    ArgandEventKind kind;
    uint32_t key, mods, state, place, button, pressed;
    size_t down;               /* how many keys the tree knew to be down after a key */
    ArgandPointerId id;
    int32_t x, y, dx, dy;      /* a pointer's way is in thousandths of a cell, and so is its pressure */
    int reason, device, pressure;
    char text[48];
    size_t text_count, full_count;
} Logged;

enum { LOG_LIMIT = 8192 };
typedef struct App {
    ArgandTree *tree;
    ArgandNodeId node;
    ArgandWebHost *web;
    ArgandPosixHost *posix;
    unsigned updates;
    int content;               /* 0 demo, 1 animated row, 2 every cell changes, 3 links, 4 letters */
    int target;                /* where the last link of content 3 leads: 0 nowhere; how the last word of content 4 looks */
    bool copies_after;         /* the callback after an input copies "after" */
    size_t copies;             /* how many letters a copy has to give; 0 has nothing selected */
    bool capture, fail_update, consume_keys;
    unsigned reserved_calls, after_calls;
    uint32_t reserved_last;
    bool fail_reserved, fail_after;
    uint32_t fail_key;
    int reenter;               /* on key 'q': 1 close, 2 step, 3 destroy */
    ArgandResult reentered;
    char last[8];
    Logged log[LOG_LIMIT];
    size_t logged;
} App;

static App app;

static ArgandResult measure(const void *state, ArgandMeasureContext *context, ArgandConstraints limits, ArgandCellSize *out)
{
    (void)state; (void)context;
    *out = (ArgandCellSize){limits.columns.max, limits.rows.max};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state; (void)context; (void)assigned;
    return ARGAND_RESULT_OK;
}

static ArgandResult update(void *state, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    App *a = state;
    if (a->fail_update) return ARGAND_RESULT_CALLBACK_FAILED;
    ++a->updates;
    /* Always asked again on the next tick, so a test can switch content at
     * any time; only animated content repaints. */
    if (a->content) reply->invalidate = ARGAND_INVALIDATE_PAINT;
    reply->next = (ArgandDeadline){true, info.now + 1};
    return ARGAND_RESULT_OK;
}

static ArgandResult glyph(ArgandPaintContext *paint, int32_t x, int32_t y, const char *text, uint8_t columns, ArgandCellStyle style)
{
    return argand_paint_glyph(paint, (ArgandCellPoint){x, y}, (ArgandByteView){text, strlen(text)}, columns, style);
}

static void text_at(ArgandPaintContext *paint, int32_t x, int32_t y, const char *text, ArgandCellStyle style, uint32_t limit)
{
    for (size_t offset = 0; text[offset] && (uint32_t)x < limit;) {
        size_t next = offset;
        uint32_t scalar;
        if (argand_utf8_decode((ArgandByteView){text, strlen(text)}, &next, &scalar) != ARGAND_RESULT_OK) return;
        (void)argand_paint_glyph(paint, (ArgandCellPoint){x, y}, (ArgandByteView){text + offset, next - offset}, 1, style);
        offset = next;
        ++x;
    }
}

static ArgandResult paint(const void *state, ArgandPaintContext *paint, ArgandCellSize size)
{
    const App *a = state;
    const ArgandCellStyle ink = {.foreground = {230, 230, 230, 255}, .background = {20, 24, 32, 255}};
    (void)argand_paint_fill(paint, (ArgandCellRect){{0, 0}, size}, (ArgandRgba){20, 24, 32, 255});
    if (a->content == 2) {
        for (uint32_t y = 0; y < size.rows; ++y)
            for (uint32_t x = 0; x < size.columns; ++x) {
                const char c[2] = {(char)('A' + (a->updates + x + y) % 26), 0};
                const ArgandCellStyle s = {{255, 255, 255, 255}, {(uint8_t)(a->updates * 7 + x), (uint8_t)y, 40, 255}};
                (void)glyph(paint, (int32_t)x, (int32_t)y, c, 1, s);
            }
        return ARGAND_RESULT_OK;
    }
    if (a->content == 3) {
        /* A word, two links side by side, a wide glyph, and one whose address changes with `target`. */
        text_at(paint, 0, 0, "no ", ink, size.columns);
        CHECK(argand_paint_link(paint, (ArgandByteView){"https://example.org/a", 21}) == ARGAND_RESULT_OK);
        text_at(paint, 3, 0, "one", ink, size.columns);
        (void)glyph(paint, 0, 1, "\xe6\xbc\xa2", 2, ink);
        CHECK(argand_paint_link(paint, (ArgandByteView){"https://example.org/b", 21}) == ARGAND_RESULT_OK);
        text_at(paint, 6, 0, "two", ink, size.columns);
        char address[64] = "";
        if (a->target) snprintf(address, sizeof address, "https://example.org/%d", a->target);
        CHECK(argand_paint_link(paint, (ArgandByteView){address, strlen(address)}) == ARGAND_RESULT_OK);
        text_at(paint, 1, 3, "last", ink, size.columns);
        return ARGAND_RESULT_OK;
    }
    if (a->content == 4) {
        /* Bold, slanted, a wide glyph and a space with both lines, a word whose look changes with `target`, and plain. */
        static const struct { const char *text; uint8_t columns; uint32_t letters; } looks[] = {
            {"b", 1, ARGAND_LETTERS_BOLD}, {"i", 1, ARGAND_LETTERS_ITALIC}, {"\xe6\xbc\xa2", 2, ARGAND_LETTERS_UNDERLINE | ARGAND_LETTERS_STRIKE},
            {" ", 1, ARGAND_LETTERS_UNDERLINE | ARGAND_LETTERS_STRIKE}, {"p", 1, 0}};
        int32_t x = 0;
        for (size_t i = 0; i < sizeof looks / sizeof *looks; x += looks[i++].columns) {
            CHECK(argand_paint_letters(paint, looks[i].letters) == ARGAND_RESULT_OK);
            (void)glyph(paint, x, 0, looks[i].text, looks[i].columns, ink);
        }
        CHECK(argand_paint_letters(paint, (uint32_t)a->target) == ARGAND_RESULT_OK);
        text_at(paint, 0, 1, "last", ink, size.columns);
        return ARGAND_RESULT_OK;
    }
    if (a->content == 5) {
        /* Two bold wide glyphs side by side, the second one begins at the column that `target` names. */
        CHECK(argand_paint_letters(paint, ARGAND_LETTERS_BOLD) == ARGAND_RESULT_OK);
        (void)glyph(paint, a->target - 2, 0, "\xe6\xbc\xa2", 2, ink);
        (void)glyph(paint, a->target, 0, "\xe6\xbc\xa2", 2, ink);
        return ARGAND_RESULT_OK;
    }
    if (size.columns < 12 || size.rows < 9) return ARGAND_RESULT_OK;
    text_at(paint, 0, 0, "Argand web", ink, size.columns);
    text_at(paint, 0, 1, "\xe2\x94\x8c\xe2\x94\x80\xe2\x94\xac\xe2\x94\x80\xe2\x94\x90", ink, size.columns);
    text_at(paint, 0, 2, "\xe2\xa0\x81\xe2\xa0\x83\xe2\xa0\x87\xe2\xa1\x87\xe2\xa3\x87\xe2\xa3\xbf", ink, size.columns);
    (void)glyph(paint, 0, 3, "\xe6\xbc\xa2", 2, ink);               /* a wide glyph */
    (void)glyph(paint, 2, 3, "\xf0\x9f\x99\x82", 2, ink);           /* an emoji */
    (void)glyph(paint, 0, 4, "\xcc\x81", 1, ink);                   /* an isolated combining mark */
    char cluster[48] = "e";
    for (int i = 0; i < 20; ++i) strcat(cluster, "\xcc\x81");      /* 41 bytes, one grapheme */
    (void)glyph(paint, 2, 4, cluster, 1, ink);
    const ArgandCellStyle half = {.foreground = {255, 128, 0, 128}, .background = {0, 0, 255, 128}};
    const ArgandCellStyle clear = {.foreground = {255, 255, 255, 255}, .background = {0, 0, 0, 0}};
    const ArgandCellStyle hidden = {.foreground = {255, 255, 255, 0}, .background = {10, 200, 10, 255}};
    (void)glyph(paint, 0, 5, "x", 1, half);
    (void)glyph(paint, 1, 5, "y", 1, clear);
    (void)glyph(paint, 2, 5, "z", 1, hidden);
    text_at(paint, 0, 6, "\xf0\x9f\xac\x80\xf0\x9f\xac\x81\xf0\x9f\xac\xbb", ink, size.columns);  /* sextants */
    text_at(paint, 0, 7, a->last, ink, size.columns);
    if (a->content == 1) {
        char counter[16];
        snprintf(counter, sizeof counter, "%08u", a->updates);
        text_at(paint, 0, 8, counter, ink, size.columns);
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult on_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    App *a = state;
    if ((event->kind == ARGAND_EVENT_COPY || event->kind == ARGAND_EVENT_CUT) && a->copies) {
        static char letters[300000];
        CHECK(a->copies <= sizeof letters);
        memset(letters, event->kind == ARGAND_EVENT_CUT ? 'x' : 'c', a->copies);
        reply->consume = true;
        return argand_event_copy(context, (ArgandByteView){letters, a->copies});
    }
    if (a->logged < LOG_LIMIT) {
        Logged *l = &a->log[a->logged++];
        memset(l, 0, sizeof *l);
        l->kind = event->kind;
        switch (event->kind) {
            case ARGAND_EVENT_KEY:
                l->key = event->data.key.key; l->mods = event->data.key.modifiers; l->state = event->data.key.state;
                l->place = event->data.key.place; l->down = argand_tree_keys_down(a->tree).count;
                break;
            case ARGAND_EVENT_TEXT: case ARGAND_EVENT_PASTE:
                l->full_count = event->data.text.count;
                l->text_count = event->data.text.count < sizeof l->text ? event->data.text.count : sizeof l->text;
                memcpy(l->text, event->data.text.data, l->text_count);
                break;
            case ARGAND_EVENT_POINTER_DOWN: case ARGAND_EVENT_POINTER_MOVE: case ARGAND_EVENT_POINTER_UP:
                l->id = event->data.pointer.id; l->x = event->data.pointer.position.x; l->y = event->data.pointer.position.y;
                l->button = event->data.pointer.button; l->pressed = event->data.pointer.pressed;
                l->mods = event->data.pointer.modifiers;
                l->device = (int)event->data.pointer.kind;
                l->pressure = (int)(event->data.pointer.pressure * 1000 + .5f);
                l->dx = (int32_t)(event->data.pointer.dx * 1000); l->dy = (int32_t)(event->data.pointer.dy * 1000);
                break;
            case ARGAND_EVENT_WHEEL:
                l->x = event->data.wheel.position.x; l->y = event->data.wheel.position.y;
                l->dx = event->data.wheel.dx; l->dy = event->data.wheel.dy; l->mods = event->data.wheel.modifiers;
                break;
            case ARGAND_EVENT_POINTER_CANCEL:
                l->id = event->data.pointer_cancel.id; l->reason = (int)event->data.pointer_cancel.reason;
                break;
            case ARGAND_EVENT_FOCUS_LOSS: case ARGAND_EVENT_HOST_CANCEL:
                l->reason = (int)event->data.reason;
                break;
            default: break;
        }
    }
    if (event->kind == ARGAND_EVENT_RESIZE) reply->focus = true;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) {
        reply->focus = true;
        if (a->capture) reply->capture = ARGAND_CAPTURE_TAKE;
    }
    if (event->kind == ARGAND_EVENT_KEY) {
        if (a->fail_key && event->data.key.key == a->fail_key) return ARGAND_RESULT_CALLBACK_FAILED;
        if (event->data.key.key == 'q' && a->reenter && a->web) {
            if (a->reenter == 1) a->reentered = argand_web_host_close(a->web);
            if (a->reenter == 2) {
                ArgandWebStep ignored;
                a->reentered = argand_web_host_step(a->web, 0, NULL, &ignored);
            }
            if (a->reenter == 3) {
                argand_web_host_destroy(a->web);
                a->reentered = ARGAND_RESULT_OK;
            }
        }
        if (event->data.key.key < 0x80 && event->data.key.key >= 0x20) {
            a->last[0] = (char)event->data.key.key;
            a->last[1] = 0;
            reply->invalidate = ARGAND_INVALIDATE_PAINT;
        }
        if (a->consume_keys) reply->consume = true;
    }
    if (event->kind == ARGAND_EVENT_TEXT) reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps ops = {measure, layout, update, paint, on_event, NULL};

/* The application's callbacks, as an application would pass them. */
static ArgandResult reserved_key(void *context, const ArgandEvent *key, ArgandByteView key_text)
{
    App *a = context;
    (void)key_text;
    ++a->reserved_calls;
    a->reserved_last = key->data.key.key;
    return a->fail_reserved ? ARGAND_RESULT_CALLBACK_FAILED : ARGAND_RESULT_OK;
}

static ArgandResult after_input(void *context, const ArgandDispatchResult *dispatch)
{
    App *a = context;
    if (a->copies_after) CHECK(argand_tree_copy(a->tree, (ArgandByteView){"after", 5}) == ARGAND_RESULT_OK);
    (void)dispatch;
    ++a->after_calls;
    return a->fail_after ? ARGAND_RESULT_CALLBACK_FAILED : ARGAND_RESULT_OK;
}

/* Ctrl+R is reserved for the application in every served step. */
static const ArgandKeyChord reserved_chords[] = {{'r', ARGAND_MOD_CONTROL}};
static const ArgandDispatchPolicy served_policy = {reserved_chords, 1, false};

static void make_tree(void)
{
    CHECK(argand_tree_create(NULL, &app.tree) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(app.tree, (ArgandNodeId){0}, &ops, &app, (ArgandMountOptions){true, true, true}, &app.node) == ARGAND_RESULT_OK);
}

/* ---- in-process client for the unit checks ---------------------------- */

static int dial(uint16_t port)
{
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    CHECK(inet_pton(AF_INET, "127.0.0.1", &address.sin_addr) == 1);
    CHECK(connect(fd, (struct sockaddr *)&address, sizeof address) == 0);
    /* As a browser's WebSocket: no Nagle. With it, Linux holds a small write
     * behind an unacknowledged one until a delayed ACK (up to 40 ms). */
    const int one = 1;
    CHECK(setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one) == 0);
    return fd;
}

static ArgandTimeUs clock_now;

static void step_web(ArgandWebHost *web, ArgandWebStep *out)
{
    clock_now += 1000;
    ArgandWebStep ignored;
    CHECK(argand_web_host_step(web, clock_now, NULL, out ? out : &ignored) == ARGAND_RESULT_OK);
}

static size_t receive_some(int fd, char *buffer, size_t capacity, ArgandWebHost *web)
{
    for (int i = 0; i < 200; ++i) {
        if (web) step_web(web, NULL);
        struct pollfd p = {fd, POLLIN, 0};
        if (poll(&p, 1, 10) == 1) {
            const ssize_t n = recv(fd, buffer, capacity, 0);
            return n > 0 ? (size_t)n : 0;
        }
    }
    return 0;
}

/* Upgrade with the given query; returns the socket after the 101. */
static int upgrade(ArgandWebHost *web, const char *query)
{
    const int fd = dial(argand_web_host_port(web));
    char request[512];
    const int n = snprintf(request, sizeof request,
        "GET /ws%s HTTP/1.1\r\nHost: 127.0.0.1:%u\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
        "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n",
        query, (unsigned)argand_web_host_port(web));
    CHECK(send(fd, request, (size_t)n, 0) == n);
    char response[512] = {0};
    size_t got = 0;
    while (!strstr(response, "\r\n\r\n")) {
        const size_t more = receive_some(fd, response + got, 1, web);
        if (!more) break;
        got += more;
        response[got] = 0;
    }
    if (strncmp(response, "HTTP/1.1 101", 12) != 0) {
        close(fd);
        return -1;
    }
    CHECK(strstr(response, "Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=\r\n"));
    return fd;
}

static void send_text(int fd, const char *text)
{
    unsigned char frame[512];
    const size_t length = strlen(text);
    CHECK(length < 126);
    frame[0] = 0x81;
    frame[1] = (unsigned char)(0x80 | length);
    const unsigned char mask[4] = {0x11, 0x22, 0x33, 0x44};
    memcpy(frame + 2, mask, 4);
    for (size_t i = 0; i < length; ++i) frame[6 + i] = (unsigned char)(text[i] ^ mask[i & 3]);
    CHECK(send(fd, frame, length + 6, 0) == (ssize_t)(length + 6));
}

static const char *secret_query(ArgandWebHost *web, char *out, size_t capacity)
{
    const char *url = argand_web_host_url(web);
    const char *t = strstr(url, "#t=");
    CHECK(t);
    snprintf(out, capacity, "?t=%s", t + 3);
    return out;
}

/* ---- unit checks ----------------------------------------------------- */

static void digests(void)
{
    unsigned char d[20];
    char text[64];
    argand_web_sha1("abc", 3, d);
    static const unsigned char abc[20] = {0xa9, 0x99, 0x3e, 0x36, 0x47, 0x06, 0x81, 0x6a, 0xba, 0x3e,
                                          0x25, 0x71, 0x78, 0x50, 0xc2, 0x6c, 0x9c, 0xd0, 0xd8, 0x9d};
    CHECK(memcmp(d, abc, 20) == 0);
    /* RFC 6455 section 1.3. */
    const char *source = "dGhlIHNhbXBsZSBub25jZQ==258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    argand_web_sha1(source, strlen(source), d);
    argand_web_base64(d, 20, text);
    CHECK(strcmp(text, "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=") == 0);
    /* RFC 2202 test case 2. */
    argand_web_hmac_sha1((const unsigned char *)"Jefe", 4, "what do ya want for nothing?", 28, d);
    static const unsigned char jefe[20] = {0xef, 0xfc, 0xdf, 0x6a, 0xe5, 0xeb, 0x2f, 0xa2, 0xd2, 0x74,
                                           0x16, 0xd5, 0xf1, 0x84, 0xdf, 0x9c, 0x25, 0x9a, 0x7c, 0x79};
    CHECK(memcmp(d, jefe, 20) == 0);
    /* A key longer than a block is hashed first (RFC 2202 test case 6). */
    unsigned char long_key[80];
    memset(long_key, 0xaa, sizeof long_key);
    argand_web_hmac_sha1(long_key, 80, "Test Using Larger Than Block-Size Key - Hash Key First", 54, d);
    static const unsigned char six[20] = {0xaa, 0x4a, 0xe5, 0xe1, 0x52, 0x72, 0xd0, 0x0e, 0x95, 0x70,
                                          0x56, 0x37, 0xce, 0x8a, 0x3b, 0x55, 0xed, 0x40, 0x21, 0x12};
    CHECK(memcmp(d, six, 20) == 0);
    CHECK(argand_web_base64((const unsigned char *)"ab", 2, text) == 4 && strcmp(text, "YWI=") == 0);
    CHECK(argand_web_base64((const unsigned char *)"a", 1, text) == 4 && strcmp(text, "YQ==") == 0);
}

static void refusals(void)
{
    ArgandWebHost *const sentinel = (ArgandWebHost *)&app;
    ArgandWebHost *web = sentinel;
    const char *addresses[] = {"0.0.0.0", "203.0.113.5", "::", "localhost", "fe80::1%lo0", "::ffff:127.0.0.1",
                               "128.0.0.1", "", "127.0.0.1 "};
    for (size_t i = 0; i < sizeof addresses / sizeof *addresses; ++i) {
        const ArgandWebHostOptions o = {.bind_address = addresses[i]};
        CHECK(argand_web_host_open(app.tree, 0, NULL, &o, &web) == ARGAND_RESULT_INVALID_ARGUMENT && web == sentinel);
    }
    const ArgandWebHostOptions bad[] = {
        {.port = 80}, {.mode = (ArgandHostMode)2}, {.access = (ArgandWebHostAccess)2},
        {.motion = (ArgandMotionPolicy)7}, {.title = "\xff"}, {.max_size = {1025, 10}}, {.max_size = {10, 513}},
        {.min_size = {30, 6}, .max_size = {20, 10}}, {.min_size = {1000, 60}, .max_size = {1024, 512}},
        {.size = {10, 0}},
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i)
        CHECK(argand_web_host_open(app.tree, 0, NULL, &bad[i], &web) == ARGAND_RESULT_INVALID_ARGUMENT && web == sentinel);
    /* Browsers and pending connections are settings with no limit but their int type's. */
    const ArgandWebHostOptions past[] = {{.max_clients = UINT32_MAX}, {.max_pending = UINT32_MAX}, {.max_clients = 2147483647u},
                                         {.link_bytes = 65536}, {.page_link_bytes = 2097153}, {.clipboard_bytes = 2097153}};
    for (size_t i = 0; i < sizeof past / sizeof *past; ++i)
        CHECK(argand_web_host_open(app.tree, 0, NULL, &past[i], &web) == ARGAND_RESULT_OUT_OF_RANGE && web == sentinel);
    const ArgandWebHostOptions zero = {0};
    CHECK(argand_web_host_open(NULL, 0, NULL, &zero, &web) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_web_host_open(app.tree, 0, NULL, NULL, &web) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_web_host_open(app.tree, 0, NULL, &zero, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    const ArgandAllocator half = {NULL, NULL, NULL};
    CHECK(argand_web_host_open(app.tree, 0, &half, &zero, &web) == ARGAND_RESULT_INVALID_ARGUMENT && web == sentinel);
    argand_web_host_test_hooks.entropy = 1;
    CHECK(argand_web_host_open(app.tree, 0, NULL, &zero, &web) == ARGAND_RESULT_TRANSPORT_FAILED && web == sentinel);
    argand_web_host_test_hooks.entropy = 2;
    CHECK(argand_web_host_open(app.tree, 0, NULL, &zero, &web) == ARGAND_RESULT_TRANSPORT_FAILED && web == sentinel);
    argand_web_host_test_hooks.entropy = 0;
    /* OPEN draws a key too (ping payloads come from it). */
    argand_web_host_test_hooks.entropy = 1;
    const ArgandWebHostOptions open_access = {.access = ARGAND_WEB_ACCESS_OPEN};
    CHECK(argand_web_host_open(app.tree, 0, NULL, &open_access, &web) == ARGAND_RESULT_TRANSPORT_FAILED && web == sentinel);
    argand_web_host_test_hooks.entropy = 0;
    CHECK(argand_web_host_open(app.tree, 0, NULL, &open_access, &web) == ARGAND_RESULT_OK);
    CHECK(strncmp(argand_web_host_url(web), "http://127.0.0.1:", 17) == 0 && !strchr(argand_web_host_url(web), '#'));
    /* A busy fixed port fails the second open. */
    ArgandWebHost *second = sentinel;
    const ArgandWebHostOptions same = {.port = argand_web_host_port(web)};
    CHECK(argand_web_host_open(app.tree, 0, NULL, &same, &second) == ARGAND_RESULT_TRANSPORT_FAILED && second == sentinel);
    argand_web_host_destroy(web);
}

static void defaults_and_v6(void)
{
    /* I14: zeroed options listen on 127.0.0.1 with a secret. */
    ArgandWebHost *web = NULL;
    const ArgandWebHostOptions zero = {0};
    CHECK(argand_web_host_open(app.tree, 0, NULL, &zero, &web) == ARGAND_RESULT_OK);
    const char *url = argand_web_host_url(web);
    char expected[64];
    snprintf(expected, sizeof expected, "http://127.0.0.1:%u/#t=", (unsigned)argand_web_host_port(web));
    CHECK(strncmp(url, expected, strlen(expected)) == 0 && strlen(url) == strlen(expected) + 32);
    char first[128];
    snprintf(first, sizeof first, "%s", url);
    CHECK(strcmp(first, argand_web_host_url(web)) != 0);  /* a fresh secret per call */
    ArgandPollFd fds[4];
    CHECK(argand_web_host_poll_fds(web, fds, 4) == 1 && fds[0].want_read && !fds[0].want_write);
    ArgandTimeUs due;
    CHECK(argand_web_host_deadline(web, &due) && due == 0);  /* DRIVE has not sized its tree yet */
    CHECK(argand_web_host_close(web) == ARGAND_RESULT_OK && argand_web_host_close(web) == ARGAND_RESULT_OK);
    CHECK(argand_web_host_url(web) == NULL && argand_web_host_poll_fds(web, fds, 4) == 0);
    ArgandWebStep step;
    CHECK(argand_web_host_step(web, 1, NULL, &step) == ARGAND_RESULT_WRONG_PHASE);
    argand_web_host_destroy(web);

    const ArgandWebHostOptions v6 = {.bind_address = "::1", .mode = ARGAND_HOST_MODE_MIRROR};
    if (argand_web_host_open(app.tree, 0, NULL, &v6, &web) != ARGAND_RESULT_OK) {
        printf("::1 unavailable on this machine; the IPv6 check did not run\n");
        return;
    }
    snprintf(expected, sizeof expected, "http://[::1]:%u/#t=", (unsigned)argand_web_host_port(web));
    CHECK(strncmp(argand_web_host_url(web), expected, strlen(expected)) == 0);
    CHECK(argand_web_host_poll_fds(web, fds, 4) == 1);
    int only = 0;
    socklen_t length = sizeof only;
    CHECK(getsockopt(fds[0].fd, IPPROTO_IPV6, IPV6_V6ONLY, &only, &length) == 0 && only == 1);
    argand_web_host_destroy(web);
}

/* The same chord through the terminal decoder and through the page's JSON
 * reaches the tree as the same key event and the same text. */
static void key_parity(void)
{
    static const struct { const char *bytes; size_t count; const char *json; } chords[] = {
        {"a", 1, "{\"type\":\"key\",\"key\":97}"},
        {"A", 1, "{\"type\":\"key\",\"key\":65,\"mods\":1}"},
        {"!", 1, "{\"type\":\"key\",\"key\":33,\"mods\":1}"},
        {"\xc3\xa9", 2, "{\"type\":\"key\",\"key\":233}"},
        {"\x1b" "a", 2, "{\"type\":\"key\",\"key\":97,\"mods\":2}"},
        {"\x1b" "A", 2, "{\"type\":\"key\",\"key\":65,\"mods\":3}"},
        {"\x01", 1, "{\"type\":\"key\",\"key\":97,\"mods\":4}"},
        {"\x00", 1, "{\"type\":\"key\",\"key\":32,\"mods\":4}"},
        {"\r", 1, "{\"type\":\"key\",\"key\":1114113}"},
        {"\x1b", 1, "{\"type\":\"key\",\"key\":1114112}"},
        {"\x7f", 1, "{\"type\":\"key\",\"key\":1114115}"},
        {"\t", 1, "{\"type\":\"key\",\"key\":1114114}"},
        {"\x1b[Z", 3, "{\"type\":\"key\",\"key\":1114114,\"mods\":1}"},
        {"\x1b[A", 3, "{\"type\":\"key\",\"key\":1114122}"},
        {"\x1b[1;5C", 6, "{\"type\":\"key\",\"key\":1114125,\"mods\":4}"},
    };
    ArgandWebHost *web = NULL;
    const ArgandWebHostOptions o = {.mode = ARGAND_HOST_MODE_DRIVE, .size = {40, 12}};
    CHECK(argand_web_host_open(app.tree, 0, NULL, &o, &web) == ARGAND_RESULT_OK);
    app.web = web;
    char query[64];
    const int fd = upgrade(web, secret_query(web, query, sizeof query));
    CHECK(fd >= 0);
    for (size_t i = 0; i < sizeof chords / sizeof *chords; ++i) {
        ArgandInputDecoder *decoder = NULL;
        CHECK(argand_input_create(NULL, NULL, &decoder) == ARGAND_RESULT_OK);
        ArgandInputRead read = {0};
        size_t offset = 0;
        ArgandTimeUs t = 1;
        for (int guard = 0; guard < 8; ++guard) {
            CHECK(argand_input_read(decoder, (ArgandByteView){chords[i].bytes + offset, chords[i].count - offset}, t, &read) == ARGAND_RESULT_OK);
            offset += read.consumed;
            if (read.status == ARGAND_INPUT_READY) break;
            t += 1000000;   /* a lone Escape needs its timeout to pass */
        }
        CHECK(read.status == ARGAND_INPUT_READY && read.event.kind == ARGAND_EVENT_KEY);
        app.logged = 0;
        ArgandDispatchResult result;
        CHECK(argand_tree_dispatch(app.tree, &read.event, read.key_text, NULL, &result) == ARGAND_RESULT_OK);
        const size_t terminal = app.logged;
        Logged from_terminal[4];
        memcpy(from_terminal, app.log, terminal * sizeof(Logged));
        argand_input_destroy(decoder);

        app.logged = 0;
        send_text(fd, chords[i].json);
        ArgandWebStep seen = {0};
        for (int k = 0; k < 200 && app.logged < terminal; ++k) {
            if (k) (void)poll(NULL, 0, 1);   /* let the bytes arrive */
            ArgandWebStep one;
            step_web(web, &one);
            seen.input_events += one.input_events;
            seen.dropped_events += one.dropped_events;
            seen.clients = one.clients;
        }
        if (getenv("PROBE_DEBUG")) fprintf(stderr, "chord %zu: input %zu dropped %zu clients %zu\n", i, seen.input_events, seen.dropped_events, seen.clients);
        if (app.logged != terminal) {
            fprintf(stderr, "chord %zu: terminal %zu events, browser %zu\n", i, terminal, app.logged);
            CHECK(false);
        }
        for (size_t k = 0; k < terminal; ++k) {
            const Logged *a = &from_terminal[k], *b = &app.log[k];
            if (a->kind != b->kind || a->key != b->key || a->mods != b->mods || a->state != b->state ||
                a->text_count != b->text_count || memcmp(a->text, b->text, a->text_count) != 0) {
                fprintf(stderr, "chord %zu event %zu: terminal kind %d key %u mods %u text %zu; browser kind %d key %u mods %u text %zu\n",
                        i, k, a->kind, a->key, a->mods, a->text_count, b->kind, b->key, b->mods, b->text_count);
                CHECK(false);
            }
        }
    }
    close(fd);
    argand_web_host_destroy(web);
    app.web = NULL;
    printf("key parity: %zu chords equal\n", sizeof chords / sizeof *chords);
}

static void sigpipe(void)
{
    struct sigaction before, after;
    CHECK(sigaction(SIGPIPE, NULL, &before) == 0 && before.sa_handler == SIG_DFL);
    ArgandWebHost *web = NULL;
    const ArgandWebHostOptions o = {.mode = ARGAND_HOST_MODE_DRIVE, .size = {400, 120}};
    app.content = 2;
    CHECK(argand_web_host_open(app.tree, 0, NULL, &o, &web) == ARGAND_RESULT_OK);
    char query[64];
    const int fd = upgrade(web, secret_query(web, query, sizeof query));
    CHECK(fd >= 0);
    /* Reset the connection while frames are queued for it. */
    const struct linger reset = {1, 0};
    CHECK(setsockopt(fd, SOL_SOCKET, SO_LINGER, &reset, sizeof reset) == 0);
    close(fd);
    ArgandWebStep step;
    size_t clients = 1;
    for (int i = 0; i < 20 && clients; ++i) {
        step_web(web, &step);
        clients = step.clients;
    }
    CHECK(clients == 0);
    argand_web_host_destroy(web);
    app.content = 0;
    CHECK(sigaction(SIGPIPE, NULL, &after) == 0 && after.sa_handler == SIG_DFL && after.sa_flags == before.sa_flags);
    printf("SIGPIPE: still SIG_DFL, the process survived a reset peer\n");
}

static void encode_failure(void)
{
    ArgandWebHost *web = NULL;
    const ArgandWebHostOptions o = {.mode = ARGAND_HOST_MODE_DRIVE, .size = {40, 12}};
    CHECK(argand_web_host_open(app.tree, 0, NULL, &o, &web) == ARGAND_RESULT_OK);
    char query[64];
    const int fd = upgrade(web, secret_query(web, query, sizeof query));
    CHECK(fd >= 0);
    for (int i = 0; i < 3; ++i) step_web(web, NULL);
    /* A key changes the frame, so the next step encodes a delta, which fails. */
    argand_web_host_test_hooks.fail_encode = 1;
    send_text(fd, "{\"type\":\"key\",\"key\":122}");
    (void)poll(NULL, 0, 20);   /* let the bytes arrive; usleep is not in POSIX 2008 */
    ArgandWebStep step;
    clock_now += 1000;
    CHECK(argand_web_host_step(web, clock_now, NULL, &step) == ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(step.clients == 1);
    step_web(web, &step);   /* the next step recovers and sends a full frame */
    CHECK(step.broadcast && step.clients == 1);
    close(fd);
    argand_web_host_destroy(web);
}

static void time_rules(void)
{
    ArgandWebHost *web = NULL;
    const ArgandWebHostOptions o = {.mode = ARGAND_HOST_MODE_MIRROR};
    CHECK(argand_web_host_open(app.tree, 100, NULL, &o, &web) == ARGAND_RESULT_OK);
    ArgandWebStep step;
    CHECK(argand_web_host_step(web, 99, NULL, &step) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_web_host_step(NULL, 100, NULL, &step) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_web_host_step(web, 100, NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_web_host_step(web, 100, NULL, &step) == ARGAND_RESULT_OK && step.clients == 0 && !step.bytes_sent);
    ArgandTimeUs due = 0;
    CHECK(!argand_web_host_deadline(web, &due));  /* MIRROR with nothing pending */
    CHECK(argand_web_host_close(NULL) == ARGAND_RESULT_INVALID_ARGUMENT && argand_web_host_port(NULL) == 0);
    CHECK(argand_web_host_url(NULL) == NULL && !argand_web_host_deadline(NULL, &due));
    argand_web_host_destroy(web);
    argand_web_host_destroy(NULL);
}

/* Give each simulated reader a private socketpair. Fill its outgoing queue so
 * the host really encounters backpressure, independent of TCP buffer tuning. */
static void held_page(ArgandWebHost *web, const char *request, int pair[2])
{
    CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    CHECK(fcntl(pair[0], F_SETFL, O_NONBLOCK) == 0);
    const int small = 4096;
    CHECK(setsockopt(pair[0], SOL_SOCKET, SO_SNDBUF, &small, sizeof small) == 0);
    char filler[1024] = {0};
    while (send(pair[0], filler, sizeof filler, 0) > 0) { }
    CHECK(errno == EAGAIN || errno == EWOULDBLOCK);
    CHECK(send(pair[1], request, strlen(request), 0) == (ssize_t)strlen(request));
    argand_web_host_test_accept_pair(web, pair[0]);
}

typedef struct RequestMemory { size_t buffers; bool refuse; } RequestMemory;

static void *pool_allocate(void *context, size_t bytes, size_t alignment)
{
    RequestMemory *memory = context;
    bool request = bytes == 8192 && alignment == 1;
    if (request && memory->refuse) return NULL;
    void *p = malloc(bytes);
    if (request && p) ++memory->buffers;
    return p;
}

static void pool_release(void *context, void *p, size_t bytes, size_t alignment)
{
    RequestMemory *memory = context;
    if (bytes == 8192 && alignment == 1) {
        CHECK(memory->buffers > 0);
        --memory->buffers;
    }
    free(p);
}

/* A pool of pool pending connections (the stock 64, or max_pending) holding readers backpressured pages. */
static void page_at_occupancy(size_t readers, size_t pool)
{
    ArgandWebHost *web = NULL;
    ArgandWebHostOptions options = {.mode = ARGAND_HOST_MODE_MIRROR, .max_pending = pool == ARGAND_WEB_HOST_PENDING_LIMIT ? 0 : (uint32_t)pool};
    RequestMemory memory = {0};
    const ArgandAllocator allocator = {&memory, pool_allocate, pool_release};
    CHECK(argand_web_host_open(app.tree, clock_now, &allocator, &options, &web) == ARGAND_RESULT_OK);
    CHECK(memory.buffers == 0);
    char request[96];
    snprintf(request, sizeof request, "GET / HTTP/1.1\r\nHost: 127.0.0.1:%u\r\n\r\n", (unsigned)argand_web_host_port(web));
    int pairs[96][2];
    CHECK(readers <= 96);
    for (size_t i = 0; i < readers; ++i) held_page(web, request, pairs[i]);
    CHECK(memory.buffers == readers);
    memory.refuse = true;
    if (readers < pool) {
        int empty[2];
        CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, empty) == 0);
        CHECK(fcntl(empty[0], F_SETFL, O_NONBLOCK) == 0);
        CHECK(fcntl(empty[1], F_SETFL, O_NONBLOCK) == 0);
        argand_web_host_test_accept_pair(web, empty[0]);
        char byte;
        CHECK(recv(empty[1], &byte, 1, 0) == 0);
        close(empty[1]);
        memory.refuse = false;
    }
    /* At capacity replacement must also work without a fresh allocation. */
    step_web(web, NULL);
    ArgandPollFd fds[128];
    CHECK(argand_web_host_poll_fds(web, fds, 128) == 1 + readers);
    for (size_t i = 0; i < readers; ++i) CHECK(fds[1 + i].fd == pairs[i][0] && fds[1 + i].want_write);

    /* The ordinary client uses the public loopback listener and receives the
     * complete installed page while the socketpair readers are still pending. */
    const int normal = dial(argand_web_host_port(web));
    CHECK(send(normal, request, strlen(request), 0) == (ssize_t)strlen(request));
    size_t capacity = argand_web_host_page_size + 2048;
    char *response = calloc(capacity + 1, 1);
    CHECK(response);
    size_t used = 0;
    while (used < capacity) {
        size_t n = receive_some(normal, response + used, capacity - used, web);
        if (!n) break;
        used += n;
    }
    char *body = strstr(response, "\r\n\r\n");
    CHECK(body && !strncmp(response, "HTTP/1.1 200 OK\r\n", 17));
    body += 4;
    CHECK(used - (size_t)(body - response) == argand_web_host_page_size);
    CHECK(!memcmp(body, argand_web_host_page, argand_web_host_page_size));
    free(response);

    size_t total = argand_web_host_poll_fds(web, fds, 128);
    size_t displaced = readers == pool ? 1 : 0;
    CHECK(total == 2 + readers - displaced);
    for (size_t i = 0; i < readers; ++i) {
        bool still_sending = false;
        for (size_t j = 1; j < total; ++j)
            if (fds[j].fd == pairs[i][0] && fds[j].want_write) still_sending = true;
        CHECK(still_sending == (i >= displaced));
        close(pairs[i][1]);
    }
    close(normal);
    argand_web_host_destroy(web);
    CHECK(memory.buffers == 0);
    printf("pending pool of %zu: %zu backpressured socketpairs, complete %zu-byte loopback page, %zu oldest displaced\n",
           pool, readers, argand_web_host_page_size, displaced);
}

static int unit(void)
{
    make_tree();
    digests();
    refusals();
    defaults_and_v6();
    time_rules();
    CHECK(argand_web_host_test_pool_order());
    page_at_occupancy(9, 64);
    page_at_occupancy(24, 64);
    page_at_occupancy(64, 64);
    page_at_occupancy(4, 4);       /* max_pending lowered, and raised past the stock 64 */
    page_at_occupancy(80, 80);
    key_parity();
    sigpipe();
    encode_failure();
    argand_tree_destroy(app.tree);
    printf("web host unit checks passed\n");
    return 0;
}

/* ---- served host for the Python driver -------------------------------- */

static FILE *report;

static void hexdump(const char *bytes, size_t count)
{
    for (size_t i = 0; i < count; ++i) fprintf(report, "%02x", (unsigned char)bytes[i]);
}

static void report_events(void)
{
    fprintf(report, "{\"events\":[");
    for (size_t i = 0; i < app.logged; ++i) {
        const Logged *l = &app.log[i];
        fprintf(report, "%s{\"kind\":%d,\"key\":%u,\"mods\":%u,\"state\":%u,\"id\":%llu,\"x\":%d,\"y\":%d,"
                "\"button\":%u,\"pressed\":%u,\"dx\":%d,\"dy\":%d,\"reason\":%d,\"place\":%u,\"device\":%d,\"pressure\":%d,\"down\":%zu,\"count\":%zu,\"text\":\"",
                i ? "," : "", (int)l->kind, l->key, l->mods, l->state, (unsigned long long)l->id, l->x, l->y,
                l->button, l->pressed, l->dx, l->dy, l->reason, l->place, l->device, l->pressure, l->down, l->full_count);
        hexdump(l->text, l->text_count);
        fprintf(report, "\"}");
    }
    fprintf(report, "],\"reentered\":%d,\"updates\":%u,\"reserved_calls\":%u,\"reserved_last\":%u,\"after_calls\":%u}\n",
            (int)app.reentered, app.updates, app.reserved_calls, app.reserved_last, app.after_calls);
    app.logged = 0;
}

static void report_grid(void)
{
    const ArgandFrame *frame = argand_tree_frame(app.tree);
    const ArgandCellSize size = frame ? argand_frame_size(frame) : (ArgandCellSize){0, 0};
    const ArgandAnsiPresenter presenter = {.capabilities = {.color = ARGAND_COLOR_TRUECOLOR}, .matte = {20, 24, 32, 255}};
    fprintf(report, "{\"columns\":%u,\"rows\":%u,\"cells\":[", size.columns, size.rows);
    for (uint32_t y = 0; y < size.rows; ++y)
        for (uint32_t x = 0; x < size.columns; ++x) {
            ArgandCellView cell;
            CHECK(argand_frame_cell(frame, (ArgandCellPoint){(int32_t)x, (int32_t)y}, &cell) == ARGAND_RESULT_OK);
            uint32_t fg, bg;
            CHECK(argand_ansi_cell_colors(&presenter, cell.style, &fg, &bg) == ARGAND_RESULT_OK);
            fprintf(report, "%s[\"", x || y ? "," : "");
            hexdump(cell.glyph.data, cell.glyph.count);
            fprintf(report, "\",%u,%u,%u,%d,%u]", cell.glyph_columns, fg, bg,
                    cell.lead.x == (int32_t)x && cell.lead.y == (int32_t)y, cell.style.foreground.alpha);
        }
    fprintf(report, "]}\n");
}

static struct rlimit saved_limit;
static int hog[4096];
static size_t hogged;

static void serve_loop(FILE *commands, const char *order)
{
    char line[512];
    ArgandTimeUs now = 1000;
    while (fgets(line, sizeof line, commands)) {
        line[strcspn(line, "\n")] = 0;
        char word[32] = "";
        long a = 0, b = 0;
        sscanf(line, "%31s %ld %ld", word, &a, &b);
        if (!strcmp(word, "step") || !strcmp(word, "until")) {
            /* step N DT: N steps, now advancing by DT microseconds each. */
            ArgandWebStep total = {0}, last = {0};
            ArgandResult worst = ARGAND_RESULT_OK;
            unsigned posix_steps = 0;
            for (long i = 0; i < (a ? a : 1); ++i) {
                now += (ArgandTimeUs)b;
                ArgandWebStep step = {0};
                ArgandResult result = ARGAND_RESULT_OK;
                if (app.posix && order && !strcmp(order, "posix-first")) {
                    ArgandPosixStep ps;
                    CHECK(argand_posix_host_step(app.posix, now, NULL, &ps) == ARGAND_RESULT_OK);
                    ++posix_steps;
                }
                if (app.web) result = argand_web_host_step(app.web, now, &served_policy, &step);
                if (app.posix && order && !strcmp(order, "web-first")) {
                    ArgandPosixStep ps;
                    CHECK(argand_posix_host_step(app.posix, now, NULL, &ps) == ARGAND_RESULT_OK);
                    ++posix_steps;
                }
                if (result != ARGAND_RESULT_OK) worst = result;
                total.input_events += step.input_events;
                total.dropped_events += step.dropped_events;
                total.dropped_clients += step.dropped_clients;
                total.admissions += step.admissions;
                total.bytes_sent += step.bytes_sent;
                total.broadcast = total.broadcast || step.broadcast;
                if (step.copied) total.copied = step.copied;
                total.resized = total.resized || step.resized;
                last = step;
                if (!app.web) break;
            }
            fprintf(report, "{\"result\":%d,\"input\":%zu,\"dropped\":%zu,\"clients\":%zu,\"dropped_clients\":%zu,"
                    "\"admissions\":%zu,\"bytes\":%llu,\"broadcast\":%d,\"resized\":%d,\"size\":[%u,%u],\"now\":%lld,"
                    "\"posix_steps\":%u,\"copied\":%d}\n",
                    (int)worst, total.input_events, total.dropped_events, last.clients, total.dropped_clients,
                    total.admissions, (unsigned long long)total.bytes_sent, total.broadcast, total.resized,
                    last.size.columns, last.size.rows, (long long)now, posix_steps, (int)total.copied);
        } else if (!strcmp(word, "url")) {
            fprintf(report, "{\"url\":\"%s\",\"port\":%u}\n", argand_web_host_url(app.web), (unsigned)argand_web_host_port(app.web));
        } else if (!strcmp(word, "events")) {
            report_events();
        } else if (!strcmp(word, "grid")) {
            report_grid();
        } else if (!strcmp(word, "counters")) {
            ArgandWebHostTestCounters c;
            argand_web_host_test_counters(app.web, &c);
            fprintf(report, "{\"host_cap_drops\":%zu,\"client_cap_drops\":%zu,\"blocked_drops\":%zu,\"pong_drops\":%zu,"
                    "\"recv_calls\":%zu,\"max_unstarted_frame_bytes\":%zu,\"max_unstarted_hellos\":%zu,"
                    "\"max_control_bytes\":%zu,\"host_total\":%zu,\"pending\":%zu,\"pending_bytes\":%zu,\"evictions\":%zu,\"emfile_stops\":%zu,"
                    "\"max_queued_sum\":%zu,\"host_total_at_max\":%zu,\"grids_copied\":%zu,\"rows_kept\":%zu}\n",
                    c.host_cap_drops, c.client_cap_drops, c.blocked_drops, c.pong_drops, c.recv_calls,
                    c.max_unstarted_frame_bytes, c.max_unstarted_hellos, c.max_control_bytes, c.host_total, c.pending, c.pending_bytes,
                    c.evictions, c.emfile_stops, c.max_queued_sum, c.host_total_at_max, c.grids_copied, c.rows_kept);
        } else if (!strcmp(word, "fds")) {
            ArgandPollFd fds[ARGAND_WEB_HOST_MAX_POLL_FDS];
            const size_t n = argand_web_host_poll_fds(app.web, fds, ARGAND_WEB_HOST_MAX_POLL_FDS);
            fprintf(report, "{\"fds\":[");
            for (size_t i = 0; i < n && i < ARGAND_WEB_HOST_MAX_POLL_FDS; ++i)
                fprintf(report, "%s[%d,%d]", i ? "," : "", fds[i].want_read, fds[i].want_write);
            fprintf(report, "]}\n");
        } else if (!strcmp(word, "deadline")) {
            ArgandTimeUs due = 0;
            const bool any = argand_web_host_deadline(app.web, &due);
            fprintf(report, "{\"any\":%d,\"at\":%lld,\"now\":%lld}\n", any, (long long)due, (long long)now);
        } else if (!strcmp(word, "set")) {
            char name[32] = "";
            long value = 0;
            sscanf(line, "%*s %31s %ld", name, &value);
            if (!strcmp(name, "content")) app.content = (int)value;
            else if (!strcmp(name, "target")) app.target = (int)value;
            else if (!strcmp(name, "copies")) app.copies = (size_t)value;
            else if (!strcmp(name, "copies_after")) app.copies_after = value != 0;
            else if (!strcmp(name, "copy_now")) CHECK(argand_tree_copy(app.tree, (ArgandByteView){"now", 3}) == ARGAND_RESULT_OK);
            else if (!strcmp(name, "capture")) app.capture = value != 0;
            else if (!strcmp(name, "fail_update")) app.fail_update = value != 0;
            else if (!strcmp(name, "fail_key")) app.fail_key = (uint32_t)value;
            else if (!strcmp(name, "consume")) app.consume_keys = value != 0;
            else if (!strcmp(name, "reenter")) app.reenter = (int)value;
            else if (!strcmp(name, "client_cap")) argand_web_host_test_hooks.client_cap = (size_t)value;
            else if (!strcmp(name, "host_cap")) argand_web_host_test_hooks.host_cap = (size_t)value;
            else if (!strcmp(name, "fail_encode")) argand_web_host_test_hooks.fail_encode = (int)value;
            else if (!strcmp(name, "header_limit")) argand_web_host_test_hooks.header_limit = (size_t)value;
            else if (!strcmp(name, "pending_sndbuf")) argand_web_host_test_hooks.pending_sndbuf = (size_t)value;
            else if (!strcmp(name, "pending_send_limit")) argand_web_host_test_hooks.pending_send_limit = (size_t)value;
            else if (!strcmp(name, "fail_reserved")) app.fail_reserved = value != 0;
            else if (!strcmp(name, "fail_after")) app.fail_after = value != 0;
            else CHECK(!"unknown setting");
            ArgandResult invalidated = ARGAND_RESULT_OK;
            (void)invalidated;
            fprintf(report, "{\"ok\":1}\n");
        } else if (!strcmp(word, "publish")) {
            /* publish COLUMNS ROWS: what the terminal's host does for a mirror. */
            const ArgandResult result = argand_tree_publish(app.tree, (ArgandCellSize){(uint32_t)a, (uint32_t)b});
            fprintf(report, "{\"result\":%d}\n", (int)result);
        } else if (!strcmp(word, "cancel")) {
            /* What a terminal's focus loss does to the tree. */
            const ArgandEvent cancel = {.kind = ARGAND_EVENT_HOST_CANCEL, .at = now, .data.reason = ARGAND_CANCEL_FOCUS_LOSS};
            ArgandDispatchResult ignored;
            fprintf(report, "{\"result\":%d}\n", (int)argand_tree_dispatch(app.tree, &cancel, (ArgandByteView){0}, NULL, &ignored));
        } else if (!strcmp(word, "hog")) {
            /* Lower the descriptor limit, then use up what is left. */
            CHECK(getrlimit(RLIMIT_NOFILE, &saved_limit) == 0);
            struct rlimit lowered = saved_limit;
            lowered.rlim_cur = 128;
            CHECK(setrlimit(RLIMIT_NOFILE, &lowered) == 0);
            while (hogged < sizeof hog / sizeof *hog) {
                const int fd = dup(0);
                if (fd < 0) break;
                hog[hogged++] = fd;
            }
            fprintf(report, "{\"hogged\":%zu,\"errno_emfile\":%d}\n", hogged, errno == EMFILE);
        } else if (!strcmp(word, "unhog")) {
            while (hogged) close(hog[--hogged]);
            CHECK(setrlimit(RLIMIT_NOFILE, &saved_limit) == 0);
            fprintf(report, "{\"ok\":1}\n");
        } else if (!strcmp(word, "close")) {
            fprintf(report, "{\"result\":%d}\n", (int)(app.web ? argand_web_host_close(app.web) : ARGAND_RESULT_OK));
        } else if (!strcmp(word, "posix-close")) {
            fprintf(report, "{\"result\":%d}\n", (int)argand_posix_host_close(app.posix));
        } else if (!strcmp(word, "signals")) {
            struct sigaction action;
            CHECK(sigaction(SIGPIPE, NULL, &action) == 0);
            fprintf(report, "{\"sigpipe_default\":%d}\n", action.sa_handler == SIG_DFL);
        } else if (!strcmp(word, "quit")) {
            fprintf(report, "{\"ok\":1}\n");
            fflush(report);
            break;
        } else {
            CHECK(!"unknown command");
        }
        fflush(report);
    }
}

static ArgandResult open_web(int argc, char **argv, int first)
{
    ArgandWebHostOptions o = {.title = "Probe <b>&amp;</b>", .matte = {20, 24, 32, 255}};
    for (int i = first; i < argc; ++i) {
        unsigned c = 0, r = 0;
        if (!strcmp(argv[i], "mirror")) o.mode = ARGAND_HOST_MODE_MIRROR;
        else if (!strcmp(argv[i], "open")) o.access = ARGAND_WEB_ACCESS_OPEN;
        else if (!strcmp(argv[i], "view-only")) o.view_only = true;
        else if (!strcmp(argv[i], "v6")) o.bind_address = "::1";
        else if (sscanf(argv[i], "size=%ux%u", &c, &r) == 2) o.size = (ArgandCellSize){c, r};
        else if (sscanf(argv[i], "max=%ux%u", &c, &r) == 2) o.max_size = (ArgandCellSize){c, r};
        else if (sscanf(argv[i], "min=%ux%u", &c, &r) == 2) o.min_size = (ArgandCellSize){c, r};
        else if (sscanf(argv[i], "clients=%u", &c) == 1) o.max_clients = c;
        else if (sscanf(argv[i], "pending=%u", &c) == 1) o.max_pending = c;
        else if (sscanf(argv[i], "content=%u", &c) == 1) app.content = (int)c;
        else if (!strcmp(argv[i], "capture")) app.capture = true;
        else if (!strcmp(argv[i], "links")) o.links = true;
        else if (!strcmp(argv[i], "clipboard")) o.clipboard = true;
        else if (!strcmp(argv[i], "key-release")) o.key_release = true;
        else if (!strcmp(argv[i], "fingers")) o.fingers = true;
        else if (sscanf(argv[i], "link-bytes=%u", &c) == 1) o.link_bytes = c;
        else if (sscanf(argv[i], "page-link-bytes=%u", &c) == 1) o.page_link_bytes = c;
        else if (sscanf(argv[i], "copy-bytes=%u", &c) == 1) o.clipboard_bytes = c;
        else if (!strcmp(argv[i], "callbacks")) {
            o.reserved_key = reserved_key;
            o.reserved_context = &app;
            o.after_input = after_input;
            o.input_context = &app;
        } else CHECK(!"unknown option");
    }
    return argand_web_host_open(app.tree, 1000, NULL, &o, &app.web);
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "pool-order")) { CHECK(argand_web_host_test_pool_order()); return 0; }
    if (argc >= 2 && !strcmp(argv[1], "unit")) return unit();
    CHECK(argc >= 4);
    FILE *commands = fdopen(atoi(argv[2]), "r");
    report = fdopen(atoi(argv[3]), "w");
    CHECK(commands && report);
    make_tree();
    if (!strcmp(argv[1], "serve")) {
        CHECK(open_web(argc, argv, 4) == ARGAND_RESULT_OK);
        fprintf(report, "{\"port\":%u}\n", (unsigned)argand_web_host_port(app.web));
        fflush(report);
        serve_loop(commands, NULL);
    } else if (!strcmp(argv[1], "mirror")) {
        CHECK(argc >= 5);
        /* As the kit does: the web host first, then the terminal without focus reports. */
        char *options[] = {argv[0], argv[1], argv[2], argv[3], "mirror", "content=1", "capture"};
        CHECK(open_web(7, options, 4) == ARGAND_RESULT_OK);
        ArgandPosixTerminalReport terminal;
        CHECK(argand_posix_terminal_probe(STDIN_FILENO, STDOUT_FILENO, NULL, &terminal) == ARGAND_RESULT_OK);
        terminal.capabilities.pointer = true;
        terminal.capabilities.bracketed_paste = true;
        /* An indexed-colour terminal (TERM=xterm-256color without COLORTERM)
         * needs a palette, as the kit passes one. */
        static ArgandRgba indexed[ARGAND_XTERM256_COLORS];
        CHECK(argand_xterm256_palette(indexed, ARGAND_XTERM256_COLORS) == ARGAND_RESULT_OK);
        const ArgandPosixHostOptions host = {
            .input_fd = STDIN_FILENO, .output_fd = STDOUT_FILENO, .capabilities = terminal.capabilities,
            .palette = {indexed, ARGAND_XTERM256_COLORS},
            .matte = {20, 24, 32, 255}, .motion = ARGAND_MOTION_FULL, .output_timeout_ms = 250,
            .alternate_screen = true, .hide_cursor = true, .report_focus = false,
        };
        CHECK(argand_posix_host_open(app.tree, 1000, NULL, &host, &app.posix) == ARGAND_RESULT_OK);
        fprintf(report, "{\"port\":%u}\n", (unsigned)argand_web_host_port(app.web));
        fflush(report);
        serve_loop(commands, argv[4]);
        argand_posix_host_destroy(app.posix);
    } else {
        CHECK(!"unknown mode");
    }
    if (app.web) argand_web_host_destroy(app.web);
    argand_tree_destroy(app.tree);
    fclose(report);
    fclose(commands);
    return 0;
}
