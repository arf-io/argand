/* POSIX 2008 only, on every platform: the calls that need more (accept4,
 * getentropy) are in web_host_platform.c, because Linux's _GNU_SOURCE makes
 * recent glibc define strchr and others as C23 macros a C99 build refuses. */
#define _XOPEN_SOURCE 700

#include <argand/damage.h>
#include <argand/fingers.h>
#include <argand/web_host.h>

#include <argand/json.h>
#include <argand/text.h>

#include "allocator.h"
#include "input_internal.h"
#include "present_internal.h"
#include "component_internal.h"
#include "web_host_internal.h"
#include "web_host_platform.h"
#include "web_host_crypto.c"   /* static outside the test build: nothing exported */

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#error "the web host needs MSG_NOSIGNAL to keep SIGPIPE from the process without changing its disposition"
#endif

enum {
    PENDING_LIMIT = ARGAND_WEB_HOST_PENDING_LIMIT, HEAD_LIMIT = 8192, RAW_LIMIT = 65536,
    MESSAGE_LIMIT = 1 << 20, TEXT_LIMIT = 4096, READ_BUDGET = 256 * 1024,
    CLIENT_EVENTS = 64, STEP_EVENTS = 512, ACCEPT_LIMIT = 16, CELL_LIMIT = 50000,
    URL_LIMIT = 4, SESSION_LIMIT = 64, QUEUE_LIMIT = 256, GLYPH_LIMIT = 32, TITLE_LIMIT = 65535,
    SECRET_BYTES = 16, KEY_BYTES = 32, RESPONSE_HEADER = 1024, DRAIN_BUDGET = 65536
};
#define SECOND ((ArgandTimeUs)1000000)
#define TIMEOUT (5 * SECOND)
#define IDLE_PING (15 * SECOND)
#define DRAIN_TIME SECOND
#define PAGE_TIME (15 * SECOND)          /* the longest a page response may take, from accept */
#define URL_LIFETIME (600 * SECOND)      /* an unspent address expires 10 minutes after it was made */
#define FRAME_BACKLOG ((size_t)1 << 20)
#define CLIENT_CAP ((size_t)8 << 20)
#define LARGE_MESSAGE ((size_t)2 << 20)   /* the most that a setting may let one message hold */
#define HOST_CAP ((size_t)32 << 20)
#define CONTROL_MODIFIERS (ARGAND_MOD_CONTROL | ARGAND_MOD_ALT | ARGAND_MOD_SUPER | ARGAND_MOD_HYPER | ARGAND_MOD_META)

#ifdef ARGAND_WEB_HOST_TESTING
ArgandWebHostTestHooks argand_web_host_test_hooks;
#endif

/* ---- shared, reference-counted output -------------------------------- */

typedef struct Buffer { size_t refs, size; } Buffer;
ARGAND_DECLARE_ALIGNMENT(Buffer);

typedef enum Kind { KIND_HTTP, KIND_SESSION, KIND_HELLO, KIND_FRAME, KIND_LINKS, KIND_COPY, KIND_PING, KIND_PONG, KIND_CLOSE } Kind;
typedef struct Message { Buffer *buffer; Kind kind; } Message;

/* One cell as browsers were last shown it. Zeroed before filling, so equal
 * cells compare equal byte for byte. */
typedef struct Cell {
    uint8_t length, columns, continuation, plain, letters;
    unsigned char fg[3], bg[3];
    unsigned char glyph[GLYPH_LIMIT];
} Cell;
/* Cells and styles are compared with memcmp, so neither may have padding. */
typedef char cell_has_no_padding[sizeof(Cell) == 11 + GLYPH_LIMIT ? 1 : -1];
typedef char style_has_no_padding[sizeof(ArgandCellStyle) == 2 * sizeof(ArgandRgba) && sizeof(ArgandRgba) == 4 ? 1 : -1];

/* The links of one screen as browsers get them: an L message, of a count and that many runs. */
enum { LINKS_HEADER = 3 };
typedef struct Links { unsigned char *data; size_t count, capacity; } Links;

typedef enum PendingPhase { PENDING_READING, PENDING_RESPONDING, PENDING_DRAINING } PendingPhase;

typedef struct Pending {
    bool used;
    int fd;
    uint64_t order;
    PendingPhase phase;
    ArgandTimeUs accepted_at, progress_at, drain_at;
    unsigned idle_steps;
    size_t count;
    unsigned char *head;
    char header[RESPONSE_HEADER];
    size_t header_count, sent;
    const unsigned char *body;
    size_t body_count;
} Pending;

/* The first point of a browser is its mouse, or all it has; with options.fingers each finger is another while it is down. */
typedef struct Point { bool used, had_capture; int64_t finger; ArgandPointerId id; uint32_t buttons; } Point;
enum { POINTS = 1 + ARGAND_FINGERS_LIMIT };

typedef struct Client {
    bool used, closing, stop_reading;
    int fd;
    int session;               /* the session slot this connection holds, plus one; 0 for none */
    uint64_t order;
    Point points[POINTS];
    ArgandKeyInput held[ARGAND_KEYS_DOWN_LIMIT];     /* with options.key_release: the keys this browser holds */
    size_t held_count;
    /* receiving */
    unsigned char *raw;
    size_t raw_count;
    unsigned char *message;
    size_t message_count, message_capacity;
    bool message_open, message_ready;
    bool frame_active, frame_fin;
    uint8_t frame_opcode;
    uint64_t frame_left;
    unsigned char mask[4];
    unsigned mask_at;
    unsigned char control[125];
    size_t control_count;
    /* sending */
    Message queue[QUEUE_LIMIT];
    size_t count, sent, queued_bytes, unstarted_frame_bytes;
    bool needs_full, needs_hello, hello_follow;
    bool copied;               /* the message being read copied something */
    uint64_t links_version;    /* the links this browser has; 0 for none */
    uint64_t heard;            /* when its last input came, in the order of all input */
    ArgandCellSize hello_size;
    /* timers */
    ArgandTimeUs progress_at, ping_at, closing_at;
    unsigned idle_steps;
    bool ping_queued, ping_waiting;
    unsigned char ping_payload[8];   /* the latest ping's; only a pong with it counts */
} Client;

struct ArgandWebHost {
    ArgandAllocator allocator;
    ArgandTree *tree;
    ArgandWebHostOptions options;
    char *title;
    size_t title_count;
    int listener;
    uint16_t port;
    char literal[INET6_ADDRSTRLEN + 2];
    char host_value[INET6_ADDRSTRLEN + 10];
    size_t host_value_count;
    char url[INET6_ADDRSTRLEN + 64];
    unsigned char key[KEY_BYTES];
    uint64_t minted, pings;
    unsigned char urls[URL_LIMIT][SECRET_BYTES];
    uint64_t url_order[URL_LIMIT];
    ArgandTimeUs url_at[URL_LIMIT];
    bool url_live[URL_LIMIT];
    /* One session token per admission through an address: SESSION_LIMIT of
     * them, or one for each browser the host admits at once where that is
     * more. A token admits one connection at a time; a full table retires
     * the oldest unheld one. */
    unsigned char (*sessions)[SECRET_BYTES];
    uint64_t *session_order, sessions_minted;
    bool *session_live;
    int *session_holder;   /* client index plus one; 0 while no connection holds it */
    size_t session_count;
    unsigned char verifier[SECRET_BYTES];
    uint32_t max_clients;
    uint64_t next_order;
    ArgandPointerId next_pointer;
    ArgandTimeUs time;
    bool open, busy, accept_paused;
    size_t rotate;
    ArgandCellSize size, min_size, max_size, requested;
    bool sized, resize_requested;
    ArgandAnsiPresenter presenter;
    Cell *grid, *previous;
    size_t grid_capacity;
    ArgandCellSize grid_size;
    bool previous_valid;
    uint64_t previous_generation, built_generation;   /* the tree generations of the previous and the new grid; 0 unknown */
    unsigned char *scratch;
    size_t scratch_capacity;
    Links links, new_links;    /* what browsers have or are to get, and room for the next */
    uint64_t links_version;    /* goes up when they change */
    uint64_t heard;            /* inputs so far */
    char *text;
    uint32_t sequence;
    size_t host_total;
    ArgandWebStep *step;
    Pending *pending;       /* max_pending of them */
    Client *clients;        /* max_clients of them */
    size_t pending_count, client_count;
};
ARGAND_DECLARE_ALIGNMENT(ArgandWebHost);

#ifdef ARGAND_WEB_HOST_TESTING
static ArgandWebHostTestCounters test_counters;
#define COUNT(field) (++test_counters.field)
#define HIGH(field, value) do { if ((value) > test_counters.field) test_counters.field = (value); } while (0)
#else
#define COUNT(field) ((void)0)
#define HIGH(field, value) ((void)0)
#endif

static size_t client_cap(void)
{
#ifdef ARGAND_WEB_HOST_TESTING
    if (argand_web_host_test_hooks.client_cap) return argand_web_host_test_hooks.client_cap;
#endif
    return CLIENT_CAP;
}

static size_t host_cap(void)
{
#ifdef ARGAND_WEB_HOST_TESTING
    if (argand_web_host_test_hooks.host_cap) return argand_web_host_test_hooks.host_cap;
#endif
    return HOST_CAP;
}

static unsigned char *buffer_bytes(Buffer *buffer) { return (unsigned char *)(buffer + 1); }

static Buffer *buffer_create(ArgandWebHost *host, size_t size)
{
    Buffer *buffer = argand_allocate(&host->allocator, sizeof(Buffer) + size, ARGAND_ALIGNMENT(Buffer));
    if (!buffer) return NULL;
    buffer->refs = 0;
    buffer->size = size;
    host->host_total += size;
    return buffer;
}

static void buffer_release(ArgandWebHost *host, Buffer *buffer)
{
    if (!buffer || --buffer->refs) return;
    host->host_total -= buffer->size;
    argand_release(&host->allocator, buffer, sizeof(Buffer) + buffer->size, ARGAND_ALIGNMENT(Buffer));
}

static void buffer_drop_unused(ArgandWebHost *host, Buffer *buffer)
{
    if (buffer && !buffer->refs) {
        buffer->refs = 1;
        buffer_release(host, buffer);
    }
}

/* A WebSocket frame header from the server (unmasked); returns its length. */
static size_t frame_header(unsigned char *out, uint8_t opcode, size_t length)
{
    out[0] = (unsigned char)(0x80u | opcode);
    if (length < 126) { out[1] = (unsigned char)length; return 2; }
    if (length <= 0xffff) {
        out[1] = 126;
        out[2] = (unsigned char)(length >> 8);
        out[3] = (unsigned char)length;
        return 4;
    }
    out[1] = 127;
    for (unsigned i = 0; i < 8; ++i) out[2 + i] = (unsigned char)((uint64_t)length >> (56 - 8 * i));
    return 10;
}

static Buffer *frame_buffer(ArgandWebHost *host, uint8_t opcode, const void *payload, size_t length)
{
    unsigned char header[10];
    const size_t header_length = frame_header(header, opcode, length);
    Buffer *buffer = buffer_create(host, header_length + length);
    if (!buffer) return NULL;
    memcpy(buffer_bytes(buffer), header, header_length);
    if (length) memcpy(buffer_bytes(buffer) + header_length, payload, length);
    return buffer;
}

/* ---- secrets --------------------------------------------------------- */

static bool draw_key(unsigned char *key)
{
#ifdef ARGAND_WEB_HOST_TESTING
    if (argand_web_host_test_hooks.entropy) return false;
#endif
    return argand_web_entropy(key, KEY_BYTES);
}

static void derive(const ArgandWebHost *host, const char *label, uint64_t counter, unsigned char out[SECRET_BYTES])
{
    unsigned char data[24] = {0}, digest[20];
    const size_t length = strlen(label);
    memcpy(data, label, length);
    for (unsigned i = 0; i < 8; ++i) data[16 + i] = (unsigned char)(counter >> (56 - 8 * i));
    argand_web_hmac_sha1(host->key, KEY_BYTES, data, sizeof data, digest);
    memcpy(out, digest, SECRET_BYTES);
    memset(digest, 0, sizeof digest);
}

static void hex(const unsigned char *bytes, size_t count, char *out)
{
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < count; ++i) {
        out[i * 2] = digits[bytes[i] >> 4];
        out[i * 2 + 1] = digits[bytes[i] & 15];
    }
    out[count * 2] = 0;
}

/* Strict lowercase hex of exactly 2 * SECRET_BYTES characters. */
static bool unhex(const char *text, size_t length, unsigned char out[SECRET_BYTES])
{
    if (length != 2 * SECRET_BYTES) return false;
    for (size_t i = 0; i < length; ++i) {
        const char c = text[i];
        const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (v < 0) return false;
        if (i % 2) out[i / 2] = (unsigned char)(out[i / 2] | v);
        else out[i / 2] = (unsigned char)(v << 4);
    }
    return true;
}

static bool same_secret(const unsigned char *a, const unsigned char *b)
{
    unsigned char difference = 0;
    for (size_t i = 0; i < SECRET_BYTES; ++i) difference |= (unsigned char)(a[i] ^ b[i]);
    return difference == 0;
}

/* The live URL secret equal to candidate, compared against every slot. */
static int find_url(const ArgandWebHost *host, const unsigned char *candidate)
{
    int found = -1;
    for (int i = 0; i < URL_LIMIT; ++i) {
        const bool match = same_secret(host->urls[i], candidate) & host->url_live[i] &
                           (host->time - host->url_at[i] < URL_LIFETIME);
        found = match ? i : found;
    }
    return found;
}

/* The live session token equal to candidate, compared against every slot. */
static int find_session(const ArgandWebHost *host, const unsigned char *candidate)
{
    int found = -1;
    for (int i = 0; i < (int)host->session_count; ++i) {
        const bool match = same_secret(host->sessions[i], candidate) && host->session_live[i];
        found = match ? i : found;
    }
    return found;
}

/* Where a new session token would go: a free slot, or the oldest token no
 * connection holds. Nothing changes until the admission succeeds. */
static int session_slot(const ArgandWebHost *host)
{
    int slot = -1;
    for (int i = 0; i < (int)host->session_count; ++i) {
        if (!host->session_live[i]) return i;
        if (!host->session_holder[i] && (slot < 0 || host->session_order[i] < host->session_order[slot])) slot = i;
    }
    return slot;
}

/* ---- open ------------------------------------------------------------ */

ARGAND_DECLARE_ALIGNMENT(Pending);
ARGAND_DECLARE_ALIGNMENT(Client);
ARGAND_DECLARE_ALIGNMENT(uint64_t);
ARGAND_DECLARE_ALIGNMENT(int);

/* The pending pool, the browsers and the sessions, sized by the host's limits and zeroed; false when one cannot be had. */
static bool make_tables(ArgandWebHost *host, size_t pending)
{
    const size_t clients = host->max_clients, sessions = clients > SESSION_LIMIT ? clients : SESSION_LIMIT;
    if (pending > SIZE_MAX / sizeof *host->pending || clients > SIZE_MAX / sizeof *host->clients || sessions > SIZE_MAX / SECRET_BYTES) return false;
    host->pending = argand_allocate(&host->allocator, pending * sizeof *host->pending, ARGAND_ALIGNMENT(Pending));
    if (host->pending) host->pending_count = pending;
    host->clients = argand_allocate(&host->allocator, clients * sizeof *host->clients, ARGAND_ALIGNMENT(Client));
    if (host->clients) host->client_count = clients;
    host->sessions = argand_allocate(&host->allocator, sessions * SECRET_BYTES, 1);
    host->session_order = argand_allocate(&host->allocator, sessions * sizeof *host->session_order, ARGAND_ALIGNMENT(uint64_t));
    host->session_live = argand_allocate(&host->allocator, sessions * sizeof *host->session_live, 1);
    host->session_holder = argand_allocate(&host->allocator, sessions * sizeof *host->session_holder, ARGAND_ALIGNMENT(int));
    if (host->sessions && host->session_order && host->session_live && host->session_holder) host->session_count = sessions;
    if (!host->pending_count || !host->client_count || !host->session_count) return false;
    memset(host->pending, 0, pending * sizeof *host->pending);
    memset(host->clients, 0, clients * sizeof *host->clients);
    memset(host->sessions, 0, sessions * SECRET_BYTES);
    memset(host->session_order, 0, sessions * sizeof *host->session_order);
    memset(host->session_live, 0, sessions * sizeof *host->session_live);
    memset(host->session_holder, 0, sessions * sizeof *host->session_holder);
    return true;
}

/* What make_tables made, the session secrets wiped first; a table it could not make is NULL and released as nothing. */
static void release_tables(ArgandWebHost *host)
{
    const size_t sessions = host->max_clients > SESSION_LIMIT ? host->max_clients : SESSION_LIMIT;
    if (host->sessions) memset(host->sessions, 0, sessions * SECRET_BYTES);
    argand_release(&host->allocator, host->pending, host->pending_count * sizeof *host->pending, ARGAND_ALIGNMENT(Pending));
    argand_release(&host->allocator, host->clients, host->client_count * sizeof *host->clients, ARGAND_ALIGNMENT(Client));
    argand_release(&host->allocator, host->sessions, sessions * SECRET_BYTES, 1);
    argand_release(&host->allocator, host->session_order, sessions * sizeof *host->session_order, ARGAND_ALIGNMENT(uint64_t));
    argand_release(&host->allocator, host->session_live, sessions * sizeof *host->session_live, 1);
    argand_release(&host->allocator, host->session_holder, sessions * sizeof *host->session_holder, ARGAND_ALIGNMENT(int));
}

static bool loopback(const char *text, int *family, struct sockaddr_storage *address, socklen_t *length)
{
    if (strchr(text, '%')) return false;
    memset(address, 0, sizeof *address);
    struct sockaddr_in *v4 = (struct sockaddr_in *)address;
    if (inet_pton(AF_INET, text, &v4->sin_addr) == 1) {
        const unsigned char *octets = (const unsigned char *)&v4->sin_addr;
        if (octets[0] != 127) return false;
        v4->sin_family = AF_INET;
        *family = AF_INET;
        *length = sizeof *v4;
        return true;
    }
    struct sockaddr_in6 *v6 = (struct sockaddr_in6 *)address;
    if (inet_pton(AF_INET6, text, &v6->sin6_addr) == 1) {
        static const unsigned char one[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
        if (memcmp(&v6->sin6_addr, one, 16) != 0) return false;
        v6->sin6_family = AF_INET6;
        *family = AF_INET6;
        *length = sizeof *v6;
        return true;
    }
    return false;
}


static bool valid_size_limits(const ArgandWebHostOptions *o, ArgandCellSize *min, ArgandCellSize *max)
{
    *max = o->max_size.columns || o->max_size.rows ? o->max_size : (ArgandCellSize){400, 120};
    *min = o->min_size.columns || o->min_size.rows ? o->min_size : (ArgandCellSize){20, 6};
    if (!max->columns || !max->rows || max->columns > 1024 || max->rows > 512) return false;
    if (!min->columns || !min->rows || min->columns > max->columns || min->rows > max->rows) return false;
    return (uint64_t)min->columns * min->rows <= CELL_LIMIT;
}

ArgandResult argand_web_host_open(ArgandTree *tree, ArgandTimeUs now, const ArgandAllocator *provided,
                                  const ArgandWebHostOptions *options, ArgandWebHost **out)
{
    ArgandAllocator allocator;
    if (!tree || !options || !out || !argand_allocator_get(provided, &allocator)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandWebHostOptions *o = options;
    ArgandCellSize min_size, max_size;
    if ((o->mode != ARGAND_HOST_MODE_DRIVE && o->mode != ARGAND_HOST_MODE_MIRROR) ||
        (o->access != ARGAND_WEB_ACCESS_TOKEN && o->access != ARGAND_WEB_ACCESS_OPEN) ||
        (o->motion != ARGAND_MOTION_FULL && o->motion != ARGAND_MOTION_REDUCED) ||
        o->port == 80 || !valid_size_limits(o, &min_size, &max_size) ||
        (o->size.columns && !o->size.rows) || (!o->size.columns && o->size.rows))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    /* A browser's place among them is kept as an int. */
    if (o->max_clients >= INT_MAX || o->max_pending >= INT_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    if (o->link_bytes > UINT16_MAX || o->page_link_bytes > LARGE_MESSAGE || o->clipboard_bytes > LARGE_MESSAGE)
        return ARGAND_RESULT_OUT_OF_RANGE;
    const char *title = o->title ? o->title : "";
    const size_t title_count = strlen(title);
    if (title_count > TITLE_LIMIT || argand_utf8_validate((ArgandByteView){title, title_count}, NULL) != ARGAND_RESULT_OK)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    int family;
    struct sockaddr_storage address;
    socklen_t address_length;
    if (!loopback(o->bind_address ? o->bind_address : "127.0.0.1", &family, &address, &address_length))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (family == AF_INET) ((struct sockaddr_in *)&address)->sin_port = htons(o->port);
    else ((struct sockaddr_in6 *)&address)->sin6_port = htons(o->port);

    unsigned char key[KEY_BYTES];
    /* Drawn under OPEN too: ping payloads come from it. */
    if (!draw_key(key)) return ARGAND_RESULT_TRANSPORT_FAILED;

    /* Non-blocking and close-on-exec: at creation on Linux, just after on macOS. */
    const int fd = argand_web_socket(family);
    bool ok = fd >= 0;
    if (fd < 0) return ARGAND_RESULT_TRANSPORT_FAILED;
    const int one = 1;
    if (ok && family == AF_INET6) ok = setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &one, sizeof one) == 0;
    ok = ok && bind(fd, (struct sockaddr *)&address, address_length) == 0 && listen(fd, SOMAXCONN) == 0;
    struct sockaddr_storage bound;
    socklen_t bound_length = sizeof bound;
    ok = ok && getsockname(fd, (struct sockaddr *)&bound, &bound_length) == 0;
    if (!ok) {
        close(fd);
        return ARGAND_RESULT_TRANSPORT_FAILED;
    }
    ArgandWebHost *host = argand_allocate(&allocator, sizeof *host, ARGAND_ALIGNMENT(ArgandWebHost));
    char *title_copy = argand_allocate(&allocator, title_count + 1, 1);
    if (!host || !title_copy) {
        argand_release(&allocator, host, sizeof *host, ARGAND_ALIGNMENT(ArgandWebHost));
        argand_release(&allocator, title_copy, title_count + 1, 1);
        close(fd);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    memset(host, 0, sizeof *host);
    memcpy(title_copy, title, title_count + 1);
    host->allocator = allocator;
    host->tree = tree;
    host->options = *o;
    host->options.title = title_copy;
    host->options.bind_address = NULL;
    host->title = title_copy;
    host->title_count = title_count;
    host->listener = fd;
    host->time = now;
    host->open = true;
    host->min_size = min_size;
    host->max_size = max_size;
    host->max_clients = o->max_clients ? o->max_clients : 8;
    if (!o->link_bytes) host->options.link_bytes = ARGAND_LINK_TERMINAL_BYTES;
    if (!o->page_link_bytes) host->options.page_link_bytes = ARGAND_WEB_HOST_LINK_BYTES;
    if (!o->clipboard_bytes) host->options.clipboard_bytes = ARGAND_WEB_HOST_COPY_BYTES;
    if (!make_tables(host, o->max_pending ? o->max_pending : PENDING_LIMIT)) {
        release_tables(host);
        argand_release(&allocator, title_copy, title_count + 1, 1);
        argand_release(&allocator, host, sizeof *host, ARGAND_ALIGNMENT(ArgandWebHost));
        close(fd);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    host->next_pointer = 1;
    host->presenter = (ArgandAnsiPresenter){
        .capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .interactive = true, .utf8 = true,
                         .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}},
        .matte = o->matte,
    };
    char literal[INET6_ADDRSTRLEN];
    if (family == AF_INET) {
        const struct sockaddr_in *v4 = (const struct sockaddr_in *)&bound;
        host->port = ntohs(v4->sin_port);
        inet_ntop(AF_INET, &v4->sin_addr, literal, sizeof literal);
        snprintf(host->literal, sizeof host->literal, "%s", literal);
    } else {
        const struct sockaddr_in6 *v6 = (const struct sockaddr_in6 *)&bound;
        host->port = ntohs(v6->sin6_port);
        inet_ntop(AF_INET6, &v6->sin6_addr, literal, sizeof literal);
        snprintf(host->literal, sizeof host->literal, "[%s]", literal);
    }
    host->host_value_count = (size_t)snprintf(host->host_value, sizeof host->host_value, "%s:%u", host->literal,
                                              (unsigned)host->port);
    memcpy(host->key, key, KEY_BYTES);
    if (o->access == ARGAND_WEB_ACCESS_TOKEN) derive(host, "verify", 0, host->verifier);
    memset(key, 0, sizeof key);
    *out = host;
    return ARGAND_RESULT_OK;
}

uint16_t argand_web_host_port(const ArgandWebHost *host) { return host ? host->port : 0; }

const char *argand_web_host_url(ArgandWebHost *host)
{
    if (!host || !host->open) return NULL;
    if (host->options.access == ARGAND_WEB_ACCESS_OPEN) {
        snprintf(host->url, sizeof host->url, "http://%s/", host->host_value);
        return host->url;
    }
    int slot = 0;
    for (int i = 0; i < URL_LIMIT; ++i) {
        if (!host->url_live[i]) { slot = i; break; }
        if (host->url_order[i] < host->url_order[slot]) slot = i;
    }
    ++host->minted;
    derive(host, "url", host->minted, host->urls[slot]);
    host->url_live[slot] = true;
    host->url_order[slot] = host->minted;
    host->url_at[slot] = host->time;
    char secret[2 * SECRET_BYTES + 1];
    hex(host->urls[slot], SECRET_BYTES, secret);
    snprintf(host->url, sizeof host->url, "http://%s/#t=%s", host->host_value, secret);
    memset(secret, 0, sizeof secret);
    return host->url;
}

/* ---- sizes ----------------------------------------------------------- */

static ArgandCellSize fit(ArgandCellSize size)
{
    if ((uint64_t)size.columns * size.rows > CELL_LIMIT) {
        size.columns = CELL_LIMIT / size.rows ? CELL_LIMIT / size.rows : 1;
        if (size.rows > CELL_LIMIT / size.columns) size.rows = CELL_LIMIT / size.columns;
    }
    return size;
}

static uint32_t clamp(uint32_t value, uint32_t low, uint32_t high)
{
    return value < low ? low : value > high ? high : value;
}

static ArgandCellSize drive_size(const ArgandWebHost *host)
{
    ArgandCellSize wanted = host->options.size.columns ? host->options.size
                      : host->resize_requested ? host->requested : (ArgandCellSize){80, 24};
    wanted.columns = clamp(wanted.columns, host->min_size.columns, host->max_size.columns);
    wanted.rows = clamp(wanted.rows, host->min_size.rows, host->max_size.rows);
    return fit(wanted);
}

static bool follows(const ArgandWebHost *host)
{
    return host->options.mode == ARGAND_HOST_MODE_DRIVE && !host->options.size.columns;
}

static Client *lead(ArgandWebHost *host)
{
    Client *best = NULL;
    for (size_t i = 0; i < host->client_count; ++i) {
        Client *c = &host->clients[i];
        if (c->used && !c->closing && (!best || c->order < best->order)) best = c;
    }
    return best;
}

/* ---- queues ---------------------------------------------------------- */

static size_t client_count(const ArgandWebHost *host)
{
    size_t count = 0;
    for (size_t i = 0; i < host->client_count; ++i) count += host->clients[i].used;
    return count;
}

static void queue_remove(ArgandWebHost *host, Client *c, size_t index)
{
    Message m = c->queue[index];
    const size_t unsent = index == 0 ? m.buffer->size - c->sent : m.buffer->size;
    c->queued_bytes -= unsent;
    if (m.kind == KIND_FRAME && !(index == 0 && c->sent)) c->unstarted_frame_bytes -= m.buffer->size;
    if (index == 0) c->sent = 0;
    memmove(&c->queue[index], &c->queue[index + 1], (c->count - index - 1) * sizeof(Message));
    --c->count;
    buffer_release(host, m.buffer);
}

static bool started(const Client *c, size_t index) { return index == 0 && c->sent; }

/* Discard every unstarted message of the given kinds (a bit set of Kind). */
static void discard(ArgandWebHost *host, Client *c, unsigned kinds)
{
    for (size_t i = c->count; i-- > 0;)
        if ((kinds & (1u << c->queue[i].kind)) && !started(c, i)) {
            if (c->queue[i].kind == KIND_PING) c->ping_queued = false;
            queue_remove(host, c, i);
        }
}

static bool has_frame(const Client *c)
{
    for (size_t i = 0; i < c->count; ++i)
        if (c->queue[i].kind == KIND_FRAME) return true;
    return false;
}

static void track(Client *c)
{
    size_t hellos = 0, control = 0;
    for (size_t i = 0; i < c->count; ++i) {
        if (c->queue[i].kind == KIND_HELLO && !started(c, i)) ++hellos;
        if (c->queue[i].kind == KIND_PONG || c->queue[i].kind == KIND_PING) control += c->queue[i].buffer->size;
    }
    HIGH(max_unstarted_hellos, hellos);
    HIGH(max_control_bytes, control);
    HIGH(max_unstarted_frame_bytes, c->unstarted_frame_bytes);
    (void)hellos;
    (void)control;
}

/* Add a message at the end, or for control frames just after the message
 * in flight. The queue holds a reference. */
static bool push(Client *c, Buffer *buffer, Kind kind)
{
    if (c->count == QUEUE_LIMIT) return false;
    size_t at = c->count;
    /* Never ahead of a message in flight or of the unsent 101. */
    if (kind == KIND_PONG || kind == KIND_PING || kind == KIND_CLOSE)
        at = c->sent || (c->count && c->queue[0].kind == KIND_HTTP) ? 1 : 0;
    if (at > c->count) at = c->count;
    memmove(&c->queue[at + 1], &c->queue[at], (c->count - at) * sizeof(Message));
    if (at == 0) c->sent = 0;
    c->queue[at] = (Message){buffer, kind};
    ++c->count;
    ++buffer->refs;
    c->queued_bytes += buffer->size;
    if (kind == KIND_FRAME) c->unstarted_frame_bytes += buffer->size;
    track(c);
    return true;
}

static void cancel_point(ArgandWebHost *host, Point *point, ArgandCancelReason reason)
{
    const bool pressed = point->buttons || point->had_capture;
    const ArgandEvent cancel = {.kind = ARGAND_EVENT_POINTER_CANCEL, .at = host->time,
                                .data.pointer_cancel = {point->id, reason}};
    point->buttons = 0;
    point->had_capture = false;
    if (point->finger) point->used = false;
    ArgandDispatchResult ignored;
    if (pressed) (void)argand_tree_dispatch(host->tree, &cancel, (ArgandByteView){0}, NULL, &ignored);
}

static void cancel_pointers(ArgandWebHost *host, Client *c, ArgandCancelReason reason)
{
    for (size_t i = 0; i < POINTS; ++i) if (c->points[i].used) cancel_point(host, &c->points[i], reason);
}

/* The point a finger is, from its press to its release; 0 is the first. */
static Point *point_of(ArgandWebHost *host, Client *c, int64_t finger, bool down)
{
    Point *room = NULL;
    for (size_t i = 0; i < POINTS; ++i) {
        Point *point = &c->points[i];
        if (point->used && point->finger == finger) return point;
        if (!point->used && !room) room = point;
    }
    if (!down || !room) return NULL;
    *room = (Point){.used = true, .finger = finger, .id = host->next_pointer++};
    return room;
}

/* Tell the tree that the keys this browser holds are let go. */
static void let_go_keys(ArgandWebHost *host, Client *c)
{
    for (size_t i = 0; i < c->held_count; ++i) {
        ArgandEvent up = {.kind = ARGAND_EVENT_KEY, .at = host->time, .data.key = c->held[i]};
        up.data.key.state = ARGAND_KEY_RELEASE;
        ArgandDispatchResult ignored;
        (void)argand_tree_dispatch(host->tree, &up, (ArgandByteView){0}, NULL, &ignored);
    }
    c->held_count = 0;
}

static void note_key(Client *c, const ArgandKeyInput *key)
{
    size_t i = 0;
    while (i < c->held_count && (key->place && c->held[i].place ? c->held[i].place != key->place : c->held[i].key != key->key)) ++i;
    if (key->state == ARGAND_KEY_RELEASE) {
        if (i < c->held_count) c->held[i] = c->held[--c->held_count];
    } else if (i < ARGAND_KEYS_DOWN_LIMIT) {
        c->held[i] = *key;
        if (i == c->held_count) ++c->held_count;
    }
}

static void release_client(ArgandWebHost *host, Client *c)
{
    if (c->session) host->session_holder[c->session - 1] = 0;
    while (c->count) queue_remove(host, c, c->count - 1);
    argand_release(&host->allocator, c->raw, RAW_LIMIT, 1);
    argand_release(&host->allocator, c->message, c->message_capacity, 1);
    if (c->fd >= 0) close(c->fd);
    memset(c, 0, sizeof *c);
    c->fd = -1;
}

/* Remove a browser: cancel its pointer, free its queue, close its socket. */
static void drop_client(ArgandWebHost *host, Client *c, bool counted)
{
    if (!c->used) return;
    let_go_keys(host, c);
    cancel_pointers(host, c, ARGAND_CANCEL_HOST);
    release_client(host, c);
    if (counted && host->step) ++host->step->dropped_clients;
}

/* Make room under the host-wide cap for a new buffer of the given size by
 * dropping the most backlogged browsers. */
static void make_room(ArgandWebHost *host, size_t size)
{
    while (host->host_total + size > host_cap()) {
        Client *worst = NULL;
        for (size_t i = 0; i < host->client_count; ++i) {
            Client *c = &host->clients[i];
            if (c->used && c->queued_bytes && (!worst || c->queued_bytes > worst->queued_bytes)) worst = c;
        }
        if (!worst) return;
        COUNT(host_cap_drops);
        drop_client(host, worst, true);
    }
}

/* Queue a message, dropping the browser if that would pass its own cap. */
static bool enqueue(ArgandWebHost *host, Client *c, Buffer *buffer, Kind kind)
{
    if (c->queued_bytes + buffer->size > client_cap() || !push(c, buffer, kind)) {
        COUNT(client_cap_drops);
        drop_client(host, c, true);
        return false;
    }
    return true;
}

static void protocol_close(ArgandWebHost *host, Client *c, uint16_t code, bool echo_empty)
{
    if (c->closing) return;
    discard(host, c, 1u << KIND_HELLO | 1u << KIND_FRAME | 1u << KIND_LINKS | 1u << KIND_COPY | 1u << KIND_PING | 1u << KIND_PONG);
    const unsigned char payload[2] = {(unsigned char)(code >> 8), (unsigned char)code};
    make_room(host, 4);
    if (!c->used) return;
    Buffer *buffer = frame_buffer(host, 8, payload, echo_empty ? 0 : 2);
    c->closing = true;
    c->stop_reading = true;
    c->closing_at = host->time;
    if (!buffer) {
        drop_client(host, c, false);
        return;
    }
    if (!enqueue(host, c, buffer, KIND_CLOSE)) buffer_drop_unused(host, buffer);
}

/* ---- HTTP ------------------------------------------------------------ */

#define POLICY_HEADERS "X-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\n" \
                       "Cache-Control: no-store\r\nConnection: close\r\n"
#define REFUSAL(code, reason, body) \
    "HTTP/1.1 " code " " reason "\r\nContent-Type: text/plain; charset=utf-8\r\n" \
    "Content-Length: " #body "\r\nContent-Security-Policy: default-src 'none'; frame-ancestors 'none'\r\n" \
    POLICY_HEADERS "\r\n"

typedef struct Refusal { const char *header, *body; } Refusal;
static const Refusal refusals[] = {
    {REFUSAL("400", "Bad Request", 12), "bad request\n"},
    {REFUSAL("403", "Forbidden", 10), "forbidden\n"},
    {REFUSAL("404", "Not Found", 10), "not found\n"},
    {REFUSAL("405", "Method Not Allowed", 19), "method not allowed\n"},
    {REFUSAL("431", "Request Header Fields Too Large", 32), "request header fields too large\n"},
    {REFUSAL("503", "Service Unavailable", 20), "service unavailable\n"},
};
enum { R400, R403, R404, R405, R431, R503, ADMIT_PAGE, ADMIT_UPGRADE };

static void respond(Pending *p, const char *header, size_t header_count, const void *body, size_t body_count)
{
    memcpy(p->header, header, header_count);
    p->header_count = header_count;
    p->body = body;
    p->body_count = body_count;
    p->sent = 0;
    p->phase = PENDING_RESPONDING;
}

static void refuse(Pending *p, int status)
{
    const Refusal *r = &refusals[status];
    respond(p, r->header, strlen(r->header), r->body, strlen(r->body));
}

static bool tchar(unsigned char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || strchr("!#$%&'*+-.^_`|~", c);
}

static bool names(const char *name, size_t length, const char *lower)
{
    if (!name || length != strlen(lower)) return false;
    for (size_t i = 0; i < length; ++i) {
        const char c = name[i];
        if ((c >= 'A' && c <= 'Z' ? (char)(c + 32) : c) != lower[i]) return false;
    }
    return true;
}

typedef struct Field { const char *value; size_t length; unsigned seen; } Field;
typedef struct Head {
    const char *target;
    size_t target_length;
    Field host, origin, key, version, upgrade, connection;
} Head;

/* Does a comma list contain the token, case-insensitively? */
static bool list_has(Field field, const char *token)
{
    if (!field.value) return false;
    size_t i = 0;
    while (i <= field.length) {
        size_t end = i;
        while (end < field.length && field.value[end] != ',') ++end;
        size_t a = i, b = end;
        while (a < b && (field.value[a] == ' ' || field.value[a] == '\t')) ++a;
        while (b > a && (field.value[b - 1] == ' ' || field.value[b - 1] == '\t')) --b;
        if (names(field.value + a, b - a, token)) return true;
        i = end + 1;
    }
    return false;
}

/* Step 1: the request line and header fields. Returns -1 when valid. */
static int parse_head(const char *text, size_t length, Head *head)
{
    memset(head, 0, sizeof *head);
    const char *end = text + length;
    const char *line_end = strstr(text, "\r\n");
    if (!line_end || line_end >= end) return R400;
    const char *space = memchr(text, ' ', (size_t)(line_end - text));
    if (!space || space == text) return R400;
    for (const char *p = text; p < space; ++p)
        if (!tchar((unsigned char)*p)) return R400;
    const char *target = space + 1;
    const char *space2 = memchr(target, ' ', (size_t)(line_end - target));
    if (!space2 || space2 == target) return R400;
    if ((size_t)(line_end - space2 - 1) != 8 || memcmp(space2 + 1, "HTTP/1.1", 8) != 0) return R400;
    for (const char *p = target; p < space2; ++p)
        if ((unsigned char)*p <= 0x20 || (unsigned char)*p >= 0x7f) return R400;
    if (*target != '/') return R400;
    const bool get = space - text == 3 && memcmp(text, "GET", 3) == 0;
    head->target = target;
    head->target_length = (size_t)(space2 - target);

    for (const char *line = line_end + 2; line < end;) {
        const char *next = strstr(line, "\r\n");
        if (!next || next >= end) return R400;
        if (next == line) break;
        if (*line == ' ' || *line == '\t') return R400;
        const char *colon = memchr(line, ':', (size_t)(next - line));
        if (!colon || colon == line) return R400;
        for (const char *p = line; p < colon; ++p)
            if (!tchar((unsigned char)*p)) return R400;
        const size_t name_length = (size_t)(colon - line);
        const char *value = colon + 1, *value_end = next;
        while (value < value_end && (*value == ' ' || *value == '\t')) ++value;
        while (value_end > value && (value_end[-1] == ' ' || value_end[-1] == '\t')) --value_end;
        if (names(line, name_length, "cookie")) { line = next + 2; continue; }
        for (const char *p = value; p < value_end; ++p) {
            const unsigned char c = (unsigned char)*p;
            if ((c < 0x20 && c != '\t') || c == 0x7f) return R400;
        }
        if (names(line, name_length, "content-length") || names(line, name_length, "transfer-encoding")) return R400;
        Field *field = names(line, name_length, "host") ? &head->host
                     : names(line, name_length, "origin") ? &head->origin
                     : names(line, name_length, "sec-websocket-key") ? &head->key
                     : names(line, name_length, "sec-websocket-version") ? &head->version
                     : names(line, name_length, "upgrade") ? &head->upgrade
                     : names(line, name_length, "connection") ? &head->connection : NULL;
        if (field) {
            if (field->seen++) return R400;
            field->value = value;
            field->length = (size_t)(value_end - value);
        }
        line = next + 2;
    }
    if (!get) return R405;
    if (!head->host.seen) return R400;
    return -1;
}

static bool is(const char *text, size_t length, const char *literal)
{
    return text && length == strlen(literal) && memcmp(text, literal, length) == 0;
}

/* Steps 2 to 6 of the check order. Returns a refusal, ADMIT_PAGE or
 * ADMIT_UPGRADE; *url is the URL secret slot an upgrade would spend. */
static int check_head(ArgandWebHost *host, const Head *head, int *url, int *session)
{
    *url = -1;
    *session = -1;
    if (!is(head->host.value, head->host.length, host->host_value)) return R403;
    const char *target = head->target;
    const size_t length = head->target_length;
    if (is(target, length, "/") || is(target, length, "/?stats=1")) return ADMIT_PAGE;
    const char *question = memchr(target, '?', length);
    const size_t path_length = question ? (size_t)(question - target) : length;
    if (host->options.access == ARGAND_WEB_ACCESS_TOKEN) {
        if (!question) return R403;
        const char *query = question + 1;
        const size_t query_length = length - path_length - 1;
        unsigned char candidate[SECRET_BYTES];
        if (query_length < 2 || query[1] != '=' || !unhex(query + 2, query_length - 2, candidate)) return R403;
        if (query[0] == 't') {
            *url = find_url(host, candidate);
            if (*url < 0) return R403;
        } else if (query[0] == 's') {
            /* A token admits one connection at a time: the tab that holds
             * it can reconnect after a drop, nobody can open a second. */
            *session = find_session(host, candidate);
            if (*session < 0 || host->session_holder[*session]) return R403;
        } else {
            return R403;
        }
    } else if (question) {
        return R404;
    }
    if (!is(target, path_length, "/ws")) return R404;
    if (!names(head->upgrade.value, head->upgrade.length, "websocket") || !list_has(head->connection, "upgrade") ||
        !is(head->version.value, head->version.length, "13") || head->key.length != 24)
        return R400;
    unsigned char decoded[18];
    size_t decoded_count = 0;
    if (argand_base64_decode((ArgandByteView){head->key.value, 24}, decoded, sizeof decoded, &decoded_count) != ARGAND_RESULT_OK ||
        decoded_count != 16)
        return R400;
    if (head->origin.seen) {
        if (head->origin.length != 7 + host->host_value_count || memcmp(head->origin.value, "http://", 7) != 0 ||
            memcmp(head->origin.value + 7, host->host_value, host->host_value_count) != 0)
            return R403;
    }
    size_t authenticated = 0;
    for (size_t i = 0; i < host->client_count; ++i) authenticated += host->clients[i].used;
    if (authenticated >= host->max_clients) return R503;
    return ADMIT_UPGRADE;
}

static void close_pending(ArgandWebHost *host, Pending *p)
{
    if (p->fd >= 0) close(p->fd);
    if (p->head) {
        memset(p->head, 0, p->count);
        argand_release(&host->allocator, p->head, HEAD_LIMIT, 1);
    }
    memset(p, 0, sizeof *p);
    p->fd = -1;
}

static bool admit(ArgandWebHost *host, Pending *p, const Head *head, size_t head_length, int url, int session)
{
    Client *c = NULL;
    for (size_t i = 0; i < host->client_count && !c; ++i)
        if (!host->clients[i].used) c = &host->clients[i];
    /* A new token is made here but enters the table only once nothing can fail. */
    unsigned char token[SECRET_BYTES] = {0};
    if (url >= 0) {
        session = session_slot(host);
        derive(host, "client", host->sessions_minted + 1, token);
    } else if (session >= 0) {
        memcpy(token, host->sessions[session], SECRET_BYTES);
    }
    if (host->options.access == ARGAND_WEB_ACCESS_TOKEN && session < 0) {
        memset(token, 0, sizeof token);
        return false;
    }
    unsigned char *raw = argand_allocate(&host->allocator, RAW_LIMIT, 1);
    char accept_source[24 + 36];
    memcpy(accept_source, head->key.value, 24);
    memcpy(accept_source + 24, "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", 36);
    unsigned char digest[20];
    argand_web_sha1(accept_source, sizeof accept_source, digest);
    char accept[29];
    argand_web_base64(digest, 20, accept);
    char response[160];
    const int response_length = snprintf(response, sizeof response,
        "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
        "Sec-WebSocket-Accept: %s\r\n\r\n", accept);
    if (response_length <= 0 || (size_t)response_length >= sizeof response) {
        memset(token, 0, sizeof token);
        argand_release(&host->allocator, raw, RAW_LIMIT, 1);
        return false;
    }
    make_room(host, (size_t)response_length + 40);
    Buffer *buffer = raw && c ? buffer_create(host, (size_t)response_length) : NULL;
    /* The session goes to this connection only: 'S', version, token, verifier. */
    Buffer *own = NULL;
    if (buffer && session >= 0) {
        unsigned char payload[2 + 2 * SECRET_BYTES] = {'S', 1};
        memcpy(payload + 2, token, SECRET_BYTES);
        memcpy(payload + 2 + SECRET_BYTES, host->verifier, SECRET_BYTES);
        own = frame_buffer(host, 2, payload, sizeof payload);
        memset(payload, 0, sizeof payload);
    }
    if (!buffer || (session >= 0 && !own)) {
        memset(token, 0, sizeof token);
        buffer_drop_unused(host, buffer);
        argand_release(&host->allocator, raw, RAW_LIMIT, 1);
        return false;
    }
    memcpy(buffer_bytes(buffer), response, (size_t)response_length);
    memset(c, 0, sizeof *c);
    c->used = true;
    c->fd = p->fd;
    c->raw = raw;
    c->raw_count = p->count - head_length;
    memcpy(c->raw, p->head + head_length, c->raw_count);
    c->order = ++host->next_order;
    c->points[0] = (Point){.used = true, .id = host->next_pointer++};
    c->needs_full = c->needs_hello = true;
    c->progress_at = c->ping_at = host->time;
    /* A small send buffer, so a client that stops reading is seen to stop. */
    const int send_buffer = 256 * 1024;
    (void)setsockopt(p->fd, SOL_SOCKET, SO_SNDBUF, &send_buffer, sizeof send_buffer);
    push(c, buffer, KIND_HTTP);
    if (own) {
        if (url >= 0) {
            ++host->sessions_minted;
            memcpy(host->sessions[session], token, SECRET_BYTES);
            host->session_live[session] = true;
            host->session_order[session] = host->sessions_minted;
        }
        push(c, own, KIND_SESSION);
        host->session_holder[session] = (int)(c - host->clients) + 1;
        c->session = session + 1;
    }
    const int nodelay = 1;
    (void)setsockopt(c->fd, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof nodelay);
    if (url >= 0) {
        host->url_live[url] = false;
        memset(host->urls[url], 0, SECRET_BYTES);
        if (host->step) ++host->step->admissions;
    }
    memset(token, 0, sizeof token);   /* cleared on every return path */
    p->fd = -1;
    close_pending(host, p);
    return true;
}

static void handle_head(ArgandWebHost *host, Pending *p, size_t head_length)
{
    Head head;
    char text[HEAD_LIMIT + 1];
    memcpy(text, p->head, head_length);
    text[head_length] = 0;
    if (strlen(text) != head_length) { refuse(p, R400); return; }
    int status = parse_head(text, head_length, &head);
    int url = -1, session = -1;
    if (status < 0) status = check_head(host, &head, &url, &session);
    if (status == ADMIT_UPGRADE) {
        /* Point the parsed fields into the connection's own buffer before the copy goes away. */
        head.key.value = (const char *)p->head + (head.key.value - text);
        if (!admit(host, p, &head, head_length, url, session)) refuse(p, R503);
        return;
    }
    if (status == ADMIT_PAGE) {
        char header[RESPONSE_HEADER];
        size_t limit = sizeof header;
#ifdef ARGAND_WEB_HOST_TESTING
        if (argand_web_host_test_hooks.header_limit) limit = argand_web_host_test_hooks.header_limit;
#endif
        const int count = snprintf(header, limit,
            "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %lu\r\n"
            "Content-Security-Policy: default-src 'none'; script-src 'sha256-%s'; style-src 'sha256-%s'; "
            "connect-src 'self' ws://%s; base-uri 'none'; form-action 'none'; frame-ancestors 'none'\r\n" POLICY_HEADERS "\r\n",
            (unsigned long)argand_web_host_page_size, argand_web_host_script_hash, argand_web_host_style_hash, host->host_value);
        if (count < 0 || (size_t)count >= limit) {
            refuse(p, R503);
            return;
        }
        respond(p, header, (size_t)count, argand_web_host_page, argand_web_host_page_size);
        return;
    }
    refuse(p, status);
}

/* ---- accepting and pending connections ------------------------------- */

static void read_pending(ArgandWebHost *host, Pending *p);

/* A free place, or the earliest acceptance in any pending phase. */
static Pending *pending_slot(Pending *pool, size_t count)
{
    Pending *slot = pool;
    for (size_t i = 0; i < count; ++i) {
        Pending *p = &pool[i];
        if (!p->used) return p;
        if (p->order < slot->order) slot = p;
    }
    return slot;
}

static void accept_pending(ArgandWebHost *host, int fd)
{
    Pending *slot = pending_slot(host->pending, host->pending_count);
    unsigned char *head = slot->head;
    if (slot->used) {
        /* Keep the allocation for the replacement. */
        memset(head, 0, slot->count);
        slot->head = NULL;
        close_pending(host, slot);
        COUNT(evictions);
    } else {
        head = argand_allocate(&host->allocator, HEAD_LIMIT, 1);
        if (!head) { close(fd); return; }
    }
    *slot = (Pending){.used = true, .fd = fd, .head = head, .order = ++host->next_order,
                      .accepted_at = host->time, .progress_at = host->time};
#ifdef ARGAND_WEB_HOST_TESTING
    if (argand_web_host_test_hooks.pending_sndbuf) {
        const int size = (int)argand_web_host_test_hooks.pending_sndbuf;
        (void)setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &size, sizeof size);
    }
#endif
    read_pending(host, slot);
}

#ifdef ARGAND_WEB_HOST_TESTING
/* A full pool with the oldest slot away from either end of the array. */
bool argand_web_host_test_pool_order(void)
{
    Pending pool[PENDING_LIMIT] = {{0}};
    for (size_t i = 0; i < PENDING_LIMIT; ++i)
        pool[i] = (Pending){.used = true, .order = i + 2, .count = i};
    for (int phase = PENDING_READING; phase <= PENDING_DRAINING; ++phase) {
        pool[7].order = 1;
        pool[7].phase = (PendingPhase)phase;
        if (pending_slot(pool, PENDING_LIMIT) != &pool[7]) return false;
    }
    pool[23].used = false;
    return pending_slot(pool, PENDING_LIMIT) == &pool[23];
}

void argand_web_host_test_accept_pair(ArgandWebHost *host, int fd)
{
    accept_pending(host, fd);
}
#endif

static void accept_connections(ArgandWebHost *host)
{
    for (int n = 0; n < ACCEPT_LIMIT; ++n) {
        const int fd = argand_web_accept(host->listener);
        if (fd < 0) {
            if (errno == EINTR) continue;
            if (errno == ECONNABORTED) continue;
            /* Out of descriptors or kernel memory: the listener stays readable,
             * so stop wanting it until the next step instead of spinning. */
            if (errno == EMFILE || errno == ENFILE || errno == ENOBUFS || errno == ENOMEM) {
                host->accept_paused = true;
                COUNT(emfile_stops);
            }
            return;
        }
        accept_pending(host, fd);
    }
}

static void read_pending(ArgandWebHost *host, Pending *p)
{
    if (p->phase == PENDING_DRAINING) {
        char sink[4096];
        size_t drained = 0;
        while (drained < DRAIN_BUDGET) {
            const ssize_t n = recv(p->fd, sink, sizeof sink, 0);
            if (n > 0) { drained += (size_t)n; continue; }
            if (n < 0 && errno == EINTR) continue;
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;
            close_pending(host, p);
            return;
        }
        return;
    }
    if (p->phase != PENDING_READING) return;
    while (p->count < HEAD_LIMIT) {
        const ssize_t n = recv(p->fd, p->head + p->count, HEAD_LIMIT - p->count, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
        if (n <= 0) {
            close_pending(host, p);
            return;
        }
        const size_t from = p->count;
        p->count += (size_t)n;
        for (size_t i = from; i < p->count; ++i) {
            const bool cr_before = i > 0 && p->head[i - 1] == '\r';
            if (p->head[i] == '\n' && !cr_before) { refuse(p, R400); return; }
            if (i > 0 && p->head[i - 1] == '\r' && p->head[i] != '\n') { refuse(p, R400); return; }
            if (i >= 3 && memcmp(p->head + i - 3, "\r\n\r\n", 4) == 0) {
                handle_head(host, p, i + 1);
                return;
            }
        }
    }
    if (p->count == HEAD_LIMIT) refuse(p, R431);
}

static uint64_t send_bytes(int fd, const void *data, size_t count, bool *failed)
{
    for (;;) {
        const ssize_t n = send(fd, data, count, MSG_NOSIGNAL);
        if (n >= 0) return (uint64_t)n;
        if (errno == EINTR) continue;
        if (errno != EAGAIN && errno != EWOULDBLOCK) *failed = true;
        return 0;
    }
}

static void flush_pending(ArgandWebHost *host, Pending *p)
{
    if (p->phase != PENDING_RESPONDING) return;
    bool failed = false, progress = false;
    size_t budget = (size_t)-1;
#ifdef ARGAND_WEB_HOST_TESTING
    if (argand_web_host_test_hooks.pending_send_limit) budget = argand_web_host_test_hooks.pending_send_limit;  /* a slow link */
#endif
    while (!failed && budget) {
        const size_t total = p->header_count + p->body_count;
        if (p->sent == total) break;
        const bool in_header = p->sent < p->header_count;
        const unsigned char *data = in_header ? (const unsigned char *)p->header + p->sent : p->body + (p->sent - p->header_count);
        size_t left = in_header ? p->header_count - p->sent : total - p->sent;
        if (left > budget) left = budget;
        budget -= left;
        const uint64_t n = send_bytes(p->fd, data, left, &failed);
        if (!n) break;
        p->sent += (size_t)n;
        progress = true;
        if (host->step) host->step->bytes_sent += n;
    }
    if (failed) {
        close_pending(host, p);
        return;
    }
    if (p->sent == p->header_count + p->body_count) {
        (void)shutdown(p->fd, SHUT_WR);
        p->phase = PENDING_DRAINING;
        p->drain_at = host->time;
        return;
    }
    if (progress) {
        p->progress_at = host->time;
        p->idle_steps = 0;
    } else {
        ++p->idle_steps;
    }
}

/* ---- WebSocket input ------------------------------------------------- */

static bool valid_close_code(unsigned code)
{
    return (code >= 1000 && code <= 1003) || (code >= 1007 && code <= 1011) || (code >= 3000 && code <= 4999);
}

static void control_frame(ArgandWebHost *host, Client *c, uint8_t opcode)
{
    if (opcode == 9) {
        discard(host, c, 1u << KIND_PONG);
        make_room(host, c->control_count + 2);
        if (!c->used) return;
        Buffer *pong = frame_buffer(host, 10, c->control, c->control_count);
        if (!pong) { drop_client(host, c, false); return; }
        if (!enqueue(host, c, pong, KIND_PONG)) buffer_drop_unused(host, pong);
        return;
    }
    if (opcode == 10) {
        /* Only the answer to our latest ping counts: a client that cannot
         * read cannot know its payload. */
        if (c->ping_waiting && c->control_count == sizeof c->ping_payload &&
            memcmp(c->control, c->ping_payload, sizeof c->ping_payload) == 0)
            c->ping_waiting = false;
        return;
    }
    /* close */
    if (c->control_count == 1) { protocol_close(host, c, 1002, false); return; }
    if (c->control_count == 0) { protocol_close(host, c, 1000, true); return; }
    const unsigned code = (unsigned)c->control[0] << 8 | c->control[1];
    if (!valid_close_code(code)) { protocol_close(host, c, 1002, false); return; }
    if (argand_utf8_validate((ArgandByteView){(const char *)c->control + 2, c->control_count - 2}, NULL) != ARGAND_RESULT_OK) {
        protocol_close(host, c, 1007, false);
        return;
    }
    protocol_close(host, c, (uint16_t)code, false);
}

static bool grow_message(ArgandWebHost *host, Client *c, size_t need)
{
    if (need <= c->message_capacity) return true;
    size_t capacity = c->message_capacity ? c->message_capacity : 4096;
    while (capacity < need) capacity *= 2;
    if (capacity > MESSAGE_LIMIT) capacity = MESSAGE_LIMIT;
    unsigned char *grown = argand_allocate(&host->allocator, capacity, 1);
    if (!grown) return false;
    if (c->message_count) memcpy(grown, c->message, c->message_count);
    argand_release(&host->allocator, c->message, c->message_capacity, 1);
    c->message = grown;
    c->message_capacity = capacity;
    return true;
}

/* Parse frames from the raw buffer until a message is complete or the
 * bytes run out. Headers are dropped as soon as they are read. */
static void parse_frames(ArgandWebHost *host, Client *c)
{
    size_t at = 0;
    while (c->used && !c->closing && !c->message_ready) {
        if (!c->frame_active) {
            const unsigned char *b = c->raw + at;
            const size_t available = c->raw_count - at;
            if (available < 2) break;
            const uint8_t opcode = b[0] & 15u;
            const bool fin = b[0] & 0x80u, control = opcode & 8u;
            const unsigned length7 = b[1] & 127u;
            const size_t need = 2 + (length7 == 126 ? 2 : length7 == 127 ? 8 : 0) + 4;
            if (b[0] & 0x70u) { protocol_close(host, c, 1002, false); break; }
            if (!(b[1] & 0x80u)) { protocol_close(host, c, 1002, false); break; }
            if (available < need) break;
            uint64_t length = length7;
            if (length7 == 126) length = (uint64_t)b[2] << 8 | b[3];
            if (length7 == 127) {
                length = 0;
                for (unsigned i = 0; i < 8; ++i) length = length << 8 | b[2 + i];
                if (length >> 63) { protocol_close(host, c, 1002, false); break; }
            }
            if (control) {
                if (opcode != 8 && opcode != 9 && opcode != 10) { protocol_close(host, c, 1002, false); break; }
                if (!fin || length > 125) { protocol_close(host, c, 1002, false); break; }
                c->control_count = 0;
            } else if (opcode == 2) {
                protocol_close(host, c, 1003, false);
                break;
            } else if (opcode == 0) {
                if (!c->message_open) { protocol_close(host, c, 1002, false); break; }
            } else if (opcode == 1) {
                if (c->message_open) { protocol_close(host, c, 1002, false); break; }
                c->message_open = true;
                c->message_count = 0;
            } else {
                protocol_close(host, c, 1002, false);
                break;
            }
            if (!control && (uint64_t)c->message_count + length > MESSAGE_LIMIT) {
                protocol_close(host, c, 1009, false);
                break;
            }
            memcpy(c->mask, b + need - 4, 4);
            c->mask_at = 0;
            c->frame_active = true;
            c->frame_fin = fin;
            c->frame_opcode = opcode;
            c->frame_left = length;
            at += need;
            if (!control && !grow_message(host, c, c->message_count + (size_t)length)) {
                drop_client(host, c, false);
                return;
            }
        }
        const size_t available = c->raw_count - at;
        const size_t take = c->frame_left < available ? (size_t)c->frame_left : available;
        if (take) {
            unsigned char *to = c->frame_opcode & 8u ? c->control + c->control_count : c->message + c->message_count;
            for (size_t i = 0; i < take; ++i) to[i] = c->raw[at + i] ^ c->mask[(c->mask_at + i) & 3u];
        }
        c->mask_at = (unsigned)((c->mask_at + take) & 3u);
        if (c->frame_opcode & 8u) c->control_count += take;
        else c->message_count += take;
        at += take;
        c->frame_left -= take;
        if (c->frame_left) break;
        c->frame_active = false;
        if (c->frame_opcode & 8u) {
            control_frame(host, c, c->frame_opcode);
        } else if (c->frame_fin) {
            c->message_open = false;
            if (argand_utf8_validate((ArgandByteView){(const char *)c->message, c->message_count}, NULL) != ARGAND_RESULT_OK)
                protocol_close(host, c, 1007, false);
            else
                c->message_ready = true;
        }
    }
    if (!c->used) return;
    if (at) {
        memmove(c->raw, c->raw + at, c->raw_count - at);
        c->raw_count -= at;
    }
}

/* ---- events ---------------------------------------------------------- */

typedef enum Outcome { EVENT_DONE, EVENT_DROP, EVENT_CLOSE, EVENT_ANSWER } Outcome;

/* An integer member: 1 when present and valid, 0 when absent, -1 when invalid. */
static int integer(const ArgandJson *json, const char *name, int64_t low, int64_t high, int64_t *out)
{
    const uint32_t index = argand_json_field(json, 0, name);
    if (index == ARGAND_JSON_NONE) return 0;
    const ArgandJsonToken *token = argand_json_token(json, index);
    if (token->type != ARGAND_JSON_NUMBER) return -1;
    const double value = token->number;
    if (!(value >= (double)low && value <= (double)high)) return -1;
    const int64_t whole = (int64_t)value;
    if ((double)whole != value) return -1;
    *out = whole;
    return 1;
}

static bool printable_text(const char *text, size_t length)
{
    size_t offset = 0;
    while (offset < length) {
        uint32_t scalar;
        if (argand_utf8_decode((ArgandByteView){text, length}, &offset, &scalar) != ARGAND_RESULT_OK || !argand_input_printable(scalar))
            return false;
    }
    return true;
}

static bool string_member(ArgandWebHost *host, const ArgandJson *json, const char *name, size_t limit, size_t *length,
                          bool *present)
{
    const uint32_t index = argand_json_field(json, 0, name);
    *present = index != ARGAND_JSON_NONE;
    if (!*present) return true;
    if (argand_json_token(json, index)->type != ARGAND_JSON_STRING) return false;
    if (!host->text) {
        host->text = argand_allocate(&host->allocator, MESSAGE_LIMIT + 1, 1);
        if (!host->text) return false;
    }
    return argand_json_string(json, index, host->text, MESSAGE_LIMIT + 1, length) == ARGAND_RESULT_OK && *length <= limit;
}

static size_t encode_utf8(uint32_t scalar, char *out)
{
    if (scalar < 0x80) { out[0] = (char)scalar; return 1; }
    if (scalar < 0x800) { out[0] = (char)(0xc0 | scalar >> 6); out[1] = (char)(0x80 | (scalar & 63)); return 2; }
    if (scalar < 0x10000) {
        out[0] = (char)(0xe0 | scalar >> 12); out[1] = (char)(0x80 | (scalar >> 6 & 63)); out[2] = (char)(0x80 | (scalar & 63));
        return 3;
    }
    out[0] = (char)(0xf0 | scalar >> 18); out[1] = (char)(0x80 | (scalar >> 12 & 63));
    out[2] = (char)(0x80 | (scalar >> 6 & 63)); out[3] = (char)(0x80 | (scalar & 63));
    return 4;
}

static void reconcile(ArgandWebHost *host, Point *point)
{
    if (point->had_capture && point->buttons && argand_tree_capture(host->tree, point->id).tree == NULL) {
        point->buttons = 0;
        point->had_capture = false;
    }
}

static void deliver_one(ArgandWebHost *host, Client *c, const ArgandEvent *event, ArgandByteView text, const ArgandDispatchPolicy *policy)
{
    ArgandWebStep *step = host->step;
    if (argand_event_validate(event) != ARGAND_RESULT_OK) { ++step->dropped_events; return; }
    Point *point = NULL;
    if (event->kind >= ARGAND_EVENT_POINTER_DOWN && event->kind <= ARGAND_EVENT_POINTER_UP)
        for (size_t i = 0; i < POINTS; ++i) if (c->points[i].used && c->points[i].id == event->data.pointer.id) point = &c->points[i];
    ArgandDispatchResult dispatch = {0};
    ArgandResult result = argand_tree_dispatch(host->tree, event, text, policy, &dispatch);
    if (result != ARGAND_RESULT_OK) {
        ++step->dropped_events;
        if (point) {
            point->had_capture = true;
            cancel_point(host, point, ARGAND_CANCEL_HOST);
        }
        return;
    }
    ++step->input_events;
    c->heard = ++host->heard;
    if (dispatch.copied) c->copied = true;
    if (point) {
        point->buttons = event->data.pointer.pressed;
        if (event->kind == ARGAND_EVENT_POINTER_DOWN) point->had_capture = argand_tree_capture(host->tree, point->id).tree != NULL;
        if (!point->buttons) point->had_capture = false;
        if (!point->buttons && point->finger) point->used = false;
    }
    if (dispatch.reserved && host->options.reserved_key) {
        result = host->options.reserved_key(host->options.reserved_context, event, text);
        if (result != ARGAND_RESULT_OK) { ++step->dropped_events; return; }
    }
    if (host->options.after_input) {
        result = host->options.after_input(host->options.input_context, &dispatch);
        if (result != ARGAND_RESULT_OK) ++step->dropped_events;
    }
    /* Copied by one of these two. */
    if (host->options.clipboard && argand_tree_take_copied(host->tree)) c->copied = true;
}

/* An event, and the key it pressed on the screen, as if it had been typed. */
static void deliver(ArgandWebHost *host, Client *c, const ArgandEvent *event, ArgandByteView text, const ArgandDispatchPolicy *policy)
{
    deliver_one(host, c, event, text, policy);
    ArgandEvent key = {.kind = ARGAND_EVENT_KEY, .at = event->at};
    while (argand_tree_take_pressed_key(host->tree, &key.data.key, &text)) deliver_one(host, c, &key, text, policy);
}

static bool is_key(int64_t key)
{
    return key >= ARGAND_KEY_ESCAPE || (key <= 0x10ffff && argand_input_printable((uint32_t)key));
}

static Outcome key_message(ArgandWebHost *host, Client *c, const ArgandJson *json, const ArgandDispatchPolicy *policy)
{
    int64_t key = 0, mods = 0, state = 0, place = 0;
    if (integer(json, "key", 0, ARGAND_KEY_F12, &key) != 1 || integer(json, "mods", 0, 255, &mods) < 0 ||
        integer(json, "state", 0, 2, &state) < 0 || integer(json, "place", 0, ARGAND_KEY_F12, &place) < 0 || (place && !is_key(place)))
        return EVENT_DROP;
    size_t length;
    bool present;
    if (!string_member(host, json, "text", TEXT_LIMIT, &length, &present)) return EVENT_DROP;
    if (present && !printable_text(host->text, length)) return EVENT_DROP;
    const bool named = key >= ARGAND_KEY_ESCAPE;
    if (!is_key(key)) return EVENT_DROP;
    uint32_t scalar = (uint32_t)key, modifiers = (uint32_t)mods;
    char text[4];
    size_t text_count = 0;
    if (!named) {
        const uint32_t original = scalar;
        if (scalar >= 'A' && scalar <= 'Z') {
            scalar += 'a' - 'A';
            modifiers |= ARGAND_MOD_SHIFT;
        } else if (!(scalar >= 'a' && scalar <= 'z')) {
            modifiers &= ~(uint32_t)ARGAND_MOD_SHIFT;
        }
        if (!(modifiers & CONTROL_MODIFIERS) && state != ARGAND_KEY_RELEASE) text_count = encode_utf8(original, text);
    }
    if (host->options.view_only) return EVENT_DONE;
    const ArgandEvent event = {.kind = ARGAND_EVENT_KEY, .at = host->time,
                               .data.key = {.key = scalar, .modifiers = modifiers, .state = (ArgandKeyState)state, .place = (uint32_t)place}};
    if (host->options.key_release) note_key(c, &event.data.key);
    deliver(host, c, &event, (ArgandByteView){text, text_count}, policy);
    return EVENT_DONE;
}

static Outcome text_message(ArgandWebHost *host, Client *c, const ArgandJson *json, bool paste, const ArgandDispatchPolicy *policy)
{
    size_t length;
    bool present;
    if (!string_member(host, json, "text", paste ? MESSAGE_LIMIT : TEXT_LIMIT, &length, &present) || !present)
        return EVENT_DROP;
    if (!paste && !printable_text(host->text, length)) return EVENT_DROP;
    if (host->options.view_only) return EVENT_DONE;
    const ArgandEvent event = {.kind = paste ? ARGAND_EVENT_PASTE : ARGAND_EVENT_TEXT, .at = host->time,
                               .data.text = {host->text, length}};
    deliver(host, c, &event, (ArgandByteView){0}, policy);
    return EVENT_DONE;
}

static Outcome pointer_message(ArgandWebHost *host, Client *c, const ArgandJson *json, ArgandEventKind kind,
                               const ArgandDispatchPolicy *policy)
{
    /* What only options.fingers takes, in thousandths where it is a part of one. */
    int64_t finger = 0, device = 0, pressure = 0, dx = 0, dy = 0;
    int64_t x = 0, y = 0, mods = 0, button = 0, wide = 0, high = 0;
    if (integer(json, "x", -65536, 65535, &x) != 1 || integer(json, "y", -65536, 65535, &y) != 1 ||
        integer(json, "mods", 0, 255, &mods) < 0 || integer(json, "wide", 1, 65535, &wide) < 0 || integer(json, "high", 1, 65535, &high) < 0)
        return EVENT_DROP;
    if (host->options.fingers &&
        (integer(json, "finger", 0, INT32_MAX, &finger) < 0 || integer(json, "device", 0, ARGAND_POINTER_PEN, &device) < 0 ||
         integer(json, "pressure", 0, 1000, &pressure) < 0 || integer(json, "dx", -65536000, 65536000, &dx) < 0 ||
         integer(json, "dy", -65536000, 65536000, &dy) < 0))
        return EVENT_DROP;
    if (kind != ARGAND_EVENT_POINTER_MOVE) {
        if (integer(json, "button", 1, ARGAND_BUTTON_11, &button) != 1 || (button & (button - 1))) return EVENT_DROP;
    }
    if (host->options.view_only) return EVENT_DONE;
    Point *point = point_of(host, c, finger, kind == ARGAND_EVENT_POINTER_DOWN);
    if (!point) return EVENT_DROP;
    reconcile(host, point);
    uint32_t pressed = point->buttons;
    if (kind == ARGAND_EVENT_POINTER_DOWN) pressed |= (uint32_t)button;
    if (kind == ARGAND_EVENT_POINTER_UP) pressed &= ~(uint32_t)button;
    ArgandEvent event = {.kind = kind, .at = host->time};
    event.data.pointer = (ArgandPointerInput){.id = point->id, .position = {(int32_t)x, (int32_t)y},
                                              .button = (uint32_t)button, .pressed = pressed, .has_position = true,
                                              .modifiers = (uint32_t)mods, .kind = (ArgandPointerKind)device,
                                              .pressure = (float)pressure / 1000, .dx = (float)dx / 1000, .dy = (float)dy / 1000};
    /* A finger says how large the page's cells are, in hundredths of a pixel; a mouse does not. */
    const double pixels = host->options.finger_pixels ? host->options.finger_pixels : ARGAND_FINGER_PIXELS;
    (void)argand_tree_set_finger_size(host->tree, argand_finger_cells(pixels, (double)wide / 100, (double)high / 100));
    deliver(host, c, &event, (ArgandByteView){0}, policy);
    return EVENT_DONE;
}

/* The browser took a finger away, for a gesture of its own or because its screen lost it. */
static Outcome gone_message(ArgandWebHost *host, Client *c, const ArgandJson *json)
{
    int64_t finger = 0;
    if (integer(json, "finger", 0, INT32_MAX, &finger) != 1) return EVENT_DROP;
    Point *point = host->options.fingers && !host->options.view_only ? point_of(host, c, finger, false) : NULL;
    if (point) cancel_point(host, point, ARGAND_CANCEL_HOST);
    return EVENT_DONE;
}

static Outcome wheel_message(ArgandWebHost *host, Client *c, const ArgandJson *json, const ArgandDispatchPolicy *policy)
{
    int64_t x = 0, y = 0, dx = 0, dy = 0, mods = 0;
    if (integer(json, "x", -65536, 65535, &x) != 1 || integer(json, "y", -65536, 65535, &y) != 1 ||
        integer(json, "dx", -1024, 1024, &dx) < 0 || integer(json, "dy", -1024, 1024, &dy) < 0 ||
        integer(json, "mods", 0, 255, &mods) < 0 || (!dx && !dy))
        return EVENT_DROP;
    if (host->options.view_only) return EVENT_DONE;
    ArgandEvent event = {.kind = ARGAND_EVENT_WHEEL, .at = host->time};
    event.data.wheel = (ArgandWheelInput){.position = {(int32_t)x, (int32_t)y}, .dx = (int32_t)dx, .dy = (int32_t)dy, .modifiers = (uint32_t)mods};
    deliver(host, c, &event, (ArgandByteView){0}, policy);
    return EVENT_DONE;
}

/* A browser's own copy, cut or select all. From a key it is that key, as a terminal would send it, so that the
 * program can use it for something else; from a menu it is the event. */
static Outcome clipboard_message(ArgandWebHost *host, Client *c, const ArgandJson *json, const ArgandDispatchPolicy *policy)
{
    static const struct { const char *name; ArgandEventKind kind; uint32_t key; } acts[] = {
        {"copy", ARGAND_EVENT_COPY, 'c'}, {"cut", ARGAND_EVENT_CUT, 'x'}, {"all", ARGAND_EVENT_SELECT_ALL, 'a'}};
    const uint32_t act = argand_json_field(json, 0, "act"), keyed = argand_json_field(json, 0, "keyed");
    if (!host->options.clipboard || act == ARGAND_JSON_NONE || argand_json_token(json, act)->type != ARGAND_JSON_STRING) return EVENT_DROP;
    size_t k = 0;
    while (k < 3 && !argand_json_string_equal(json, act, acts[k].name)) ++k;
    if (k == 3) return EVENT_DROP;
    if (host->options.view_only) return EVENT_DONE;
    ArgandEvent event = {.kind = acts[k].kind, .at = host->time};
    if (keyed != ARGAND_JSON_NONE && argand_json_token(json, keyed)->type == ARGAND_JSON_TRUE) {
        event.kind = ARGAND_EVENT_KEY;
        event.data.key = (ArgandKeyInput){.key = acts[k].key, .modifiers = ARGAND_MOD_CONTROL};
    }
    deliver(host, c, &event, (ArgandByteView){0}, policy);
    return EVENT_ANSWER;
}

/* What was copied, for the clipboard of the browser that did it: a C message. Empty where a copy found nothing. */
static void send_copy(ArgandWebHost *host, Client *c)
{
    ArgandByteView text = c->copied ? argand_tree_copied(host->tree) : (ArgandByteView){0};
    if (text.count > host->options.clipboard_bytes) {
        host->step->copied = ARGAND_COPY_TOO_LONG;
        text.count = 0;
    } else if (text.count) host->step->copied = ARGAND_COPY_SENT;
    make_room(host, text.count + 11);
    if (!c->used) return;
    unsigned char header[11];
    const size_t start = frame_header(header, 2, text.count + 1);
    Buffer *buffer = buffer_create(host, start + 1 + text.count);
    if (!buffer) { ++host->step->dropped_events; return; }
    memcpy(buffer_bytes(buffer), header, start);
    buffer_bytes(buffer)[start] = 'C';
    if (text.count) memcpy(buffer_bytes(buffer) + start + 1, text.data, text.count);
    if (!enqueue(host, c, buffer, KIND_COPY)) buffer_drop_unused(host, buffer);
}

static Outcome client_message(ArgandWebHost *host, Client *c, const ArgandDispatchPolicy *policy)
{
    ArgandJson *json = NULL;
    const ArgandJsonLimits limits = {MESSAGE_LIMIT, 64, 3};
    /* A zero allocator means the C library's; public calls take that as NULL. */
    const ArgandAllocator *allocator = host->allocator.allocate ? &host->allocator : NULL;
    const ArgandResult parsed = argand_json_parse(allocator, (ArgandByteView){(const char *)c->message, c->message_count},
                                                  &limits, &json, NULL);
    if (parsed == ARGAND_RESULT_ALLOCATION_FAILED) return EVENT_DROP;
    if (parsed != ARGAND_RESULT_OK) return EVENT_CLOSE;
    Outcome outcome = EVENT_CLOSE;
    const uint32_t type = argand_json_field(json, 0, "type");
    if (argand_json_token(json, 0)->type == ARGAND_JSON_OBJECT && type != ARGAND_JSON_NONE &&
        argand_json_token(json, type)->type == ARGAND_JSON_STRING) {
        if (argand_json_string_equal(json, type, "key")) outcome = key_message(host, c, json, policy);
        else if (argand_json_string_equal(json, type, "text")) outcome = text_message(host, c, json, false, policy);
        else if (argand_json_string_equal(json, type, "paste")) outcome = text_message(host, c, json, true, policy);
        else if (argand_json_string_equal(json, type, "down")) outcome = pointer_message(host, c, json, ARGAND_EVENT_POINTER_DOWN, policy);
        else if (argand_json_string_equal(json, type, "move")) outcome = pointer_message(host, c, json, ARGAND_EVENT_POINTER_MOVE, policy);
        else if (argand_json_string_equal(json, type, "up")) outcome = pointer_message(host, c, json, ARGAND_EVENT_POINTER_UP, policy);
        else if (argand_json_string_equal(json, type, "gone")) outcome = gone_message(host, c, json);
        else if (argand_json_string_equal(json, type, "wheel")) outcome = wheel_message(host, c, json, policy);
        else if (argand_json_string_equal(json, type, "clipboard")) outcome = clipboard_message(host, c, json, policy);
        else if (argand_json_string_equal(json, type, "resize")) {
            int64_t columns = 0, rows = 0;
            outcome = EVENT_DONE;
            if (integer(json, "columns", 1, 65535, &columns) != 1 || integer(json, "rows", 1, 65535, &rows) != 1)
                outcome = EVENT_DROP;
            else if (host->options.mode == ARGAND_HOST_MODE_DRIVE && lead(host) == c) {
                host->requested = (ArgandCellSize){(uint32_t)columns, (uint32_t)rows};
                host->resize_requested = true;
            }
        } else if (argand_json_string_equal(json, type, "focus")) {
            const uint32_t gained = argand_json_field(json, 0, "gained");
            const ArgandJsonType kind = gained == ARGAND_JSON_NONE ? ARGAND_JSON_NULL : argand_json_token(json, gained)->type;
            outcome = kind == ARGAND_JSON_TRUE || kind == ARGAND_JSON_FALSE ? EVENT_DONE : EVENT_DROP;
            if (kind == ARGAND_JSON_FALSE) {
                let_go_keys(host, c);
                cancel_pointers(host, c, ARGAND_CANCEL_FOCUS_LOSS);
            }
        }
    }
    argand_json_destroy(json);
    return outcome;
}

static void read_client(ArgandWebHost *host, Client *c, const ArgandDispatchPolicy *policy, size_t *step_events)
{
    size_t budget = READ_BUDGET, events = 0;
    while (c->used && !c->stop_reading) {
        if (c->message_ready) {
            if (events >= CLIENT_EVENTS || !*step_events) break;
            ++events;
            --*step_events;
            c->copied = false;
            const Outcome outcome = client_message(host, c, policy);
            if (!c->used) return;
            if (outcome == EVENT_ANSWER || (host->options.clipboard && c->copied)) send_copy(host, c);
            if (!c->used) return;
            c->message_ready = false;
            c->message_count = 0;
            if (outcome == EVENT_DROP) ++host->step->dropped_events;
            if (outcome == EVENT_CLOSE) protocol_close(host, c, 1008, false);
            continue;
        }
        const size_t before = c->raw_count;
        parse_frames(host, c);
        if (!c->used || c->stop_reading) return;
        if (c->message_ready || c->raw_count < before) continue;
        if (!budget || c->raw_count == RAW_LIMIT) break;
        const size_t room = RAW_LIMIT - c->raw_count;
        COUNT(recv_calls);
        const ssize_t n = recv(c->fd, c->raw + c->raw_count, room < budget ? room : budget, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
        if (n <= 0) {
            drop_client(host, c, false);
            return;
        }
        c->raw_count += (size_t)n;
        budget -= (size_t)n;
    }
}

/* ---- frames ---------------------------------------------------------- */

static bool has_control(ArgandByteView glyph)
{
    if (glyph.count == 1) return (unsigned char)glyph.data[0] < 0x20 || (unsigned char)glyph.data[0] == 0x7f;
    size_t offset = 0;
    while (offset < glyph.count) {
        uint32_t scalar;
        if (argand_utf8_decode(glyph, &offset, &scalar) != ARGAND_RESULT_OK) return true;
        if (scalar < 0x20 || (scalar >= 0x7f && scalar <= 0x9f)) return true;
    }
    return false;
}

static void resolve_glyph(const ArgandWebHost *host, const ArgandCellView *view, Cell *cell, const Cell *before)
{
    const ArgandByteView glyph = view->glyph;
    if (!glyph.count || !view->style.foreground.alpha) return;
    if (before && before->plain && before->length == glyph.count && before->columns == cell->columns &&
        memcmp(before->glyph, glyph.data, glyph.count) == 0) {
        cell->length = (uint8_t)glyph.count;
        cell->plain = 1;
        memcpy(cell->glyph, glyph.data, glyph.count);
        return;
    }
    if (has_control(glyph)) {
        cell->length = 1;
        cell->glyph[0] = ' ';
        return;
    }
    const bool ascii = glyph.count == 1;
    const uint8_t glyph_class = ascii ? 0 : argand_ansi_glyph_class(host->presenter.capabilities, glyph, cell->columns);
    char based[3 + ARGAND_ANSI_BASED_LIMIT];
    const ArgandByteView candidate = argand_ansi_glyph_candidate(glyph_class, glyph, based);
    if (candidate.count > GLYPH_LIMIT) {
        memcpy(cell->glyph, "\xef\xbf\xbd", 3);
        cell->length = 3;
        return;
    }
    memcpy(cell->glyph, candidate.data, candidate.count);
    cell->length = (uint8_t)candidate.count;
    cell->plain = !(glyph_class & ARGAND_ANSI_GLYPH_BASED);
}

static void put16(unsigned char *at, uint32_t value)
{
    at[0] = (unsigned char)value;
    at[1] = (unsigned char)(value >> 8);
}

/* Room for `more` bytes of links; false for want of memory. */
static bool link_room(ArgandWebHost *host, Links *links, size_t more)
{
    if (links->count + more <= links->capacity) return true;
    size_t wanted = links->capacity ? links->capacity : 256;
    while (wanted < links->count + more) wanted *= 2;
    unsigned char *grown = argand_allocate(&host->allocator, wanted, 1);
    if (!grown) return false;
    if (links->count) memcpy(grown, links->data, links->count);
    argand_release(&host->allocator, links->data, links->capacity, 1);
    links->data = grown;
    links->capacity = wanted;
    return true;
}

/* The links of a frame: for each run its column, row, columns and the address, after its length. A new list is a new
 * version. What is longer than allowed, or does not fit, is left out. */
static bool list_links(ArgandWebHost *host, const ArgandFrame *frame, ArgandCellSize size)
{
    Links *links = &host->new_links;
    uint32_t runs = 0;
    links->count = 0;
    if (!link_room(host, links, LINKS_HEADER)) return false;
    links->count = LINKS_HEADER;
    for (ArgandLinkRun run = {0}; argand_frame_next_link(frame, &run);) {
        const size_t bytes = 8 + run.address.count;
        if ((uint32_t)run.at.y >= size.rows) break;
        if ((uint32_t)run.at.x >= size.columns || run.address.count > host->options.link_bytes ||
            links->count + bytes > host->options.page_link_bytes) continue;
        if (!link_room(host, links, bytes)) return false;
        unsigned char *at = links->data + links->count;
        const uint32_t room = size.columns - (uint32_t)run.at.x;
        put16(at, (uint32_t)run.at.x);
        put16(at + 2, (uint32_t)run.at.y);
        put16(at + 4, run.columns < room ? run.columns : room);
        put16(at + 6, (uint32_t)run.address.count);
        memcpy(at + 8, run.address.data, run.address.count);
        links->count += bytes;
        ++runs;
    }
    links->data[0] = 'L';
    put16(links->data + 1, runs);
    if (host->links.count ? links->count != host->links.count || memcmp(links->data, host->links.data, links->count) != 0 : runs) {
        ++host->links_version;
        const Links swap = host->links;
        host->links = *links;
        *links = swap;
    }
    return true;
}

static ArgandResult build_grid(ArgandWebHost *host, const ArgandFrame *frame, ArgandCellSize size, const ArgandDamageView *damage)
{
    const size_t cells = (size_t)size.columns * size.rows;
    if (cells > host->grid_capacity) {
        Cell *grid = argand_allocate(&host->allocator, cells * sizeof(Cell), 1);
        Cell *previous = argand_allocate(&host->allocator, cells * sizeof(Cell), 1);
        if (!grid || !previous) {
            argand_release(&host->allocator, grid, cells * sizeof(Cell), 1);
            argand_release(&host->allocator, previous, cells * sizeof(Cell), 1);
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        argand_release(&host->allocator, host->grid, host->grid_capacity * sizeof(Cell), 1);
        argand_release(&host->allocator, host->previous, host->grid_capacity * sizeof(Cell), 1);
        host->grid = grid;
        host->previous = previous;
        host->grid_capacity = cells;
        host->previous_valid = false;
    }
    const bool reuse = host->previous_valid && host->grid_size.columns == size.columns && host->grid_size.rows == size.rows;
    /* The tree's damage: a generation sent already is the previous grid, and the next one differs only in its rows. */
    host->built_generation = damage ? damage->generation : 0;
    if (damage && reuse && host->previous_generation && damage->generation == host->previous_generation) {
        memcpy(host->grid, host->previous, cells * sizeof(Cell));
#ifdef ARGAND_WEB_HOST_TESTING
        COUNT(grids_copied);
#endif
        return ARGAND_RESULT_OK;
    }
    const bool keep = damage && reuse && host->previous_generation && damage->reason == ARGAND_DAMAGE_PARTIAL &&
                      damage->generation == host->previous_generation + 1;
    if (host->options.links && !list_links(host, frame, size)) return ARGAND_RESULT_ALLOCATION_FAILED;
    /* Neighbouring cells mostly share a style; remember the last one's colours. */
    ArgandCellStyle cached_style;
    uint32_t cached_fg = 0, cached_bg = 0;
    bool cached = false;
    for (uint32_t y = 0; y < size.rows; ++y) {
        bool untouched = keep;
        for (size_t r = 0; untouched && r < damage->count; ++r)
            untouched = !((int64_t)y >= damage->rects[r].origin.y && damage->rects[r].size.columns &&
                          (int64_t)y < (int64_t)damage->rects[r].origin.y + damage->rects[r].size.rows);
        if (untouched) {
            memcpy(&host->grid[(size_t)y * size.columns], &host->previous[(size_t)y * size.columns], size.columns * sizeof(Cell));
#ifdef ARGAND_WEB_HOST_TESTING
            COUNT(rows_kept);
#endif
            continue;
        }
        for (uint32_t x = 0; x < size.columns; ++x) {
            const size_t i = (size_t)y * size.columns + x;
            Cell *cell = &host->grid[i];
            memset(cell, 0, sizeof *cell);
            ArgandCellView view;
            if (argand_frame_cell(frame, (ArgandCellPoint){(int32_t)x, (int32_t)y}, &view) != ARGAND_RESULT_OK) {
                memset(&view, 0, sizeof view);
                view.lead = (ArgandCellPoint){(int32_t)x, (int32_t)y};
            }
            if (view.lead.x != (int32_t)x || view.lead.y != (int32_t)y) {
                cell->continuation = 1;
                continue;
            }
            uint32_t fg = cached_fg, bg = cached_bg;
            if (!cached || memcmp(&cached_style, &view.style, sizeof view.style) != 0) {
                (void)argand_ansi_cell_colors(&host->presenter, view.style, &fg, &bg);
                cached_style = view.style;
                cached_fg = fg;
                cached_bg = bg;
                cached = true;
            }
            cell->fg[0] = (unsigned char)(fg >> 16); cell->fg[1] = (unsigned char)(fg >> 8); cell->fg[2] = (unsigned char)fg;
            cell->bg[0] = (unsigned char)(bg >> 16); cell->bg[1] = (unsigned char)(bg >> 8); cell->bg[2] = (unsigned char)bg;
            cell->columns = view.glyph_columns == 2 ? 2 : 1;
            cell->letters = (uint8_t)view.letters;
            if (cell->columns == 2 && x + 1 >= size.columns) {
                /* A wide glyph cut by the cropped right edge. */
                cell->columns = 1;
                cell->letters = 0;
                cell->length = 1;
                cell->glyph[0] = ' ';
                continue;
            }
            resolve_glyph(host, &view, cell, reuse ? &host->previous[i] : NULL);
        }
    }
    return ARGAND_RESULT_OK;
}

static bool cell_changed(const ArgandWebHost *host, size_t i)
{
    return memcmp(&host->grid[i], &host->previous[i], sizeof(Cell)) != 0;
}

/* Encode an F message (full or against the previous grid) into scratch;
 * returns its length, or 0 when no cell changed. */
static size_t encode_frame(ArgandWebHost *host, ArgandCellSize size, bool full)
{
    unsigned char *out = host->scratch;
    size_t o = 8, runs = 0;
    out[0] = 'F';
    const uint32_t sequence = host->sequence + 1;
    for (unsigned i = 0; i < 4; ++i) out[1 + i] = (unsigned char)(sequence >> (8 * i));
    out[5] = 0;
    for (uint32_t y = 0; y < size.rows; ++y) {
        uint32_t x = 0;
        while (x < size.columns) {
            const size_t row = (size_t)y * size.columns;
            const Cell *cell = &host->grid[row + x];
            if (cell->continuation) { ++x; continue; }
            bool dirty = full || cell_changed(host, row + x) ||
                         (cell->columns == 2 && x + 1 < size.columns && cell_changed(host, row + x + 1));
            if (!dirty) { x += cell->columns; continue; }
            const size_t run = o;
            put16(out + o, x);
            put16(out + o + 2, y);
            o += 6;
            uint32_t count = 0;
            while (x < size.columns && dirty) {
                cell = &host->grid[row + x];
                if (cell->continuation) break;
                out[o++] = cell->length;
                memcpy(out + o, cell->glyph, cell->length);
                o += cell->length;
                out[o++] = (unsigned char)(cell->columns | cell->letters << 4);
                memcpy(out + o, cell->fg, 3);
                memcpy(out + o + 3, cell->bg, 3);
                o += 6;
                ++count;
                x += cell->columns;
                if (x < size.columns) {
                    const Cell *next = &host->grid[row + x];
                    dirty = full || (!next->continuation &&
                                     (cell_changed(host, row + x) ||
                                      (next->columns == 2 && x + 1 < size.columns && cell_changed(host, row + x + 1))));
                }
            }
            put16(out + run + 4, count);
            ++runs;
        }
    }
    if (!runs) return 0;
    put16(out + 6, (uint32_t)runs);
    return o;
}

static ArgandResult ensure_scratch(ArgandWebHost *host, ArgandCellSize size)
{
    const size_t cells = (size_t)size.columns * size.rows;
    size_t need = 8 + cells * 6 + cells * (2 + GLYPH_LIMIT + 6);
    if (need < 12 + 2 * SECRET_BYTES + 2 + TITLE_LIMIT) need = 12 + 2 * SECRET_BYTES + 2 + TITLE_LIMIT;
    if (need <= host->scratch_capacity) return ARGAND_RESULT_OK;
    unsigned char *scratch = argand_allocate(&host->allocator, need, 1);
    if (!scratch) return ARGAND_RESULT_ALLOCATION_FAILED;
    argand_release(&host->allocator, host->scratch, host->scratch_capacity, 1);
    host->scratch = scratch;
    host->scratch_capacity = need;
    return ARGAND_RESULT_OK;
}

static Buffer *encode_buffer(ArgandWebHost *host, size_t length)
{
#ifdef ARGAND_WEB_HOST_TESTING
    if (argand_web_host_test_hooks.fail_encode > 0) {
        --argand_web_host_test_hooks.fail_encode;
        return NULL;
    }
#endif
    make_room(host, length + 10);
    return frame_buffer(host, 2, host->scratch, length);
}

/* The hello is built in scratch, which ensure_scratch sizes for the longest title. */
static Buffer *hello(ArgandWebHost *host, ArgandCellSize size, bool follow)
{
    unsigned char *payload = host->scratch;
    size_t o = 0;
    payload[o++] = 'H';
    payload[o++] = 1;
    put16(payload + o, size.columns);
    put16(payload + o + 2, size.rows);
    o += 4;
    payload[o++] = host->options.matte.red;
    payload[o++] = host->options.matte.green;
    payload[o++] = host->options.matte.blue;
    payload[o++] = (unsigned char)((follow ? 1 : 0) | (host->options.view_only ? 2 : 0) |
                                   (host->options.clipboard && !host->options.view_only ? 4 : 0) |
                                   (host->options.key_release && !host->options.view_only ? 8 : 0) |
                                   (host->options.fingers && !host->options.view_only ? 16 : 0));
    put16(payload + o, (uint32_t)host->title_count);
    o += 2;
    memcpy(payload + o, host->title, host->title_count);
    o += host->title_count;
    make_room(host, o + 10);
    return frame_buffer(host, 2, payload, o);
}

static void mark_all_full(ArgandWebHost *host)
{
    for (size_t i = 0; i < host->client_count; ++i)
        if (host->clients[i].used) host->clients[i].needs_full = true;
}

/* All links of the screen, to each browser that has others. A list still waiting is replaced. */
static bool send_links(ArgandWebHost *host, bool *sent)
{
    Buffer *list = NULL;
    for (size_t i = 0; i < host->client_count; ++i) {
        Client *c = &host->clients[i];
        if (!c->used || c->closing || c->links_version == host->links_version) continue;
        discard(host, c, 1u << KIND_LINKS);
        /* After a hello the page has none. */
        if (c->links_version || host->links.count > LINKS_HEADER) {
            if (!list) {
                make_room(host, host->links.count + 10);
                if (!c->used) continue;
                list = frame_buffer(host, 2, host->links.data, host->links.count);
                if (!list) return false;
            }
            if (!enqueue(host, c, list, KIND_LINKS)) continue;
            *sent = true;
        }
        c->links_version = host->links_version;
    }
    buffer_drop_unused(host, list);
    return true;
}

static ArgandResult broadcast(ArgandWebHost *host)
{
    for (size_t i = 0; i < host->client_count; ++i)
        if (host->clients[i].used)
            for (size_t k = 0; k < POINTS; ++k) reconcile(host, &host->clients[i].points[k]);
    if (!client_count(host)) {
        host->previous_valid = false;
        return ARGAND_RESULT_OK;
    }
    const ArgandFrame *frame = argand_tree_frame(host->tree);
    if (!frame) return ARGAND_RESULT_OK;
    const ArgandCellSize size = fit(argand_frame_size(frame));
    if (!size.columns || !size.rows) return ARGAND_RESULT_OK;
    ArgandDamageView damage;
    const bool known = argand_tree_damage(host->tree, &damage) == ARGAND_RESULT_OK && damage.generation;
    ArgandResult result = build_grid(host, frame, size, known ? &damage : NULL);
    if (result == ARGAND_RESULT_OK) result = ensure_scratch(host, size);
    if (result != ARGAND_RESULT_OK) {
        mark_all_full(host);
        return result;
    }

    /* Hellos first: a new size or a new lead discards unstarted output. */
    const Client *leader = lead(host);
    Buffer *hellos[2] = {NULL, NULL};
    for (size_t i = 0; i < host->client_count; ++i) {
        Client *c = &host->clients[i];
        if (!c->used || c->closing) continue;
        const bool follow = follows(host) && c == leader;
        if (!c->needs_hello && c->hello_size.columns == size.columns && c->hello_size.rows == size.rows &&
            c->hello_follow == follow)
            continue;
        discard(host, c, 1u << KIND_HELLO | 1u << KIND_FRAME | 1u << KIND_LINKS);
        c->links_version = 0;
        if (!c->used) continue;
        if (!hellos[follow]) {
            /* Making the second hello can drop clients, and with them the
             * last queue reference to the first: hold one of our own. */
            hellos[follow] = hello(host, size, follow);
            if (hellos[follow]) ++hellos[follow]->refs;
        }
        if (!c->used) continue;
        if (!hellos[follow]) {
            mark_all_full(host);
            buffer_release(host, hellos[!follow]);
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        if (!enqueue(host, c, hellos[follow], KIND_HELLO)) continue;
        c->needs_hello = false;
        c->needs_full = true;
        c->hello_size = size;
        c->hello_follow = follow;
    }
    buffer_release(host, hellos[0]);
    buffer_release(host, hellos[1]);

    const bool comparable = host->previous_valid && host->grid_size.columns == size.columns &&
                            host->grid_size.rows == size.rows;
    bool sent = false;
    if (comparable) {
        const size_t length = encode_frame(host, size, false);
        if (length) {
            /* Per-browser discard first, then the host-wide cap. */
            for (size_t i = 0; i < host->client_count; ++i) {
                Client *c = &host->clients[i];
                if (!c->used || c->closing || c->needs_full) continue;
                if (c->unstarted_frame_bytes + length + 10 > FRAME_BACKLOG || c->count + 4 >= QUEUE_LIMIT) {
                    discard(host, c, 1u << KIND_FRAME);
                    c->needs_full = true;
                }
            }
            Buffer *delta = encode_buffer(host, length);
            if (!delta) {
                mark_all_full(host);
                return ARGAND_RESULT_ALLOCATION_FAILED;
            }
            for (size_t i = 0; i < host->client_count; ++i) {
                Client *c = &host->clients[i];
                if (!c->used || c->closing || c->needs_full) continue;
                sent = enqueue(host, c, delta, KIND_FRAME) || sent;
            }
            buffer_drop_unused(host, delta);
            ++host->sequence;
        }
    }
    Buffer *whole = NULL;
    for (size_t i = 0; i < host->client_count; ++i) {
        Client *c = &host->clients[i];
        if (!c->used || c->closing || !c->needs_full || has_frame(c)) continue;
        if (!whole) {
            const size_t length = encode_frame(host, size, true);
            whole = encode_buffer(host, length);
            if (!whole) {
                mark_all_full(host);
                return ARGAND_RESULT_ALLOCATION_FAILED;
            }
            ++host->sequence;
        }
        if (!c->used) continue;
        if (enqueue(host, c, whole, KIND_FRAME)) {
            c->needs_full = false;
            sent = true;
        }
    }
    buffer_drop_unused(host, whole);
    if (host->options.links && !send_links(host, &sent)) {
        mark_all_full(host);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    Cell *swap = host->previous;
    host->previous = host->grid;
    host->grid = swap;
    host->grid_size = size;
    host->previous_valid = true;
    host->previous_generation = host->built_generation;
    if (sent) host->step->broadcast = true;
#ifdef ARGAND_WEB_HOST_TESTING
    size_t queued = 0;
    for (size_t i = 0; i < host->client_count; ++i) queued += host->clients[i].used ? host->clients[i].queued_bytes : 0;
    if (queued > test_counters.max_queued_sum) {
        test_counters.max_queued_sum = queued;
        test_counters.host_total_at_max = host->host_total;
    }
#endif
    return ARGAND_RESULT_OK;
}

/* ---- sending and timers ---------------------------------------------- */

static void flush_client(ArgandWebHost *host, Client *c)
{
    bool failed = false, progress = false;
    while (c->count && !failed) {
        Message *m = &c->queue[0];
        const size_t left = m->buffer->size - c->sent;
        const uint64_t n = send_bytes(c->fd, buffer_bytes(m->buffer) + c->sent, left, &failed);
        if (!n) break;
        if (!c->sent && m->kind == KIND_FRAME) c->unstarted_frame_bytes -= m->buffer->size;
        c->sent += (size_t)n;
        c->queued_bytes -= (size_t)n;
        host->step->bytes_sent += n;
        progress = true;
        if (c->sent < m->buffer->size) break;
        const Kind kind = m->kind;
        Buffer *buffer = m->buffer;
        memmove(&c->queue[0], &c->queue[1], (c->count - 1) * sizeof(Message));
        --c->count;
        c->sent = 0;
        buffer_release(host, buffer);
        if (kind == KIND_PING) {
            c->ping_queued = false;
            c->ping_waiting = true;
            c->ping_at = host->time;
        }
        if (kind == KIND_CLOSE) {
            drop_client(host, c, false);
            return;
        }
    }
    if (failed) {
        drop_client(host, c, false);
        return;
    }
    if (!c->count || progress) {
        c->progress_at = host->time;
        c->idle_steps = 0;
    } else {
        ++c->idle_steps;
    }
}

static void rearm(ArgandWebHost *host, ArgandTimeUs now)
{
    for (size_t i = 0; i < host->pending_count; ++i) {
        Pending *p = &host->pending[i];
        if (!p->used) continue;
        p->accepted_at = p->progress_at = p->drain_at = now;
        p->idle_steps = 0;
    }
    for (size_t i = 0; i < host->client_count; ++i) {
        Client *c = &host->clients[i];
        if (!c->used) continue;
        c->progress_at = c->ping_at = c->closing_at = now;
        c->idle_steps = 0;
    }
}

static void timers(ArgandWebHost *host)
{
    const ArgandTimeUs now = host->time;
    for (size_t i = 0; i < host->pending_count; ++i) {
        Pending *p = &host->pending[i];
        if (!p->used) continue;
        if ((p->phase == PENDING_READING && now - p->accepted_at >= TIMEOUT) ||
            (p->phase == PENDING_RESPONDING && p->idle_steps >= 2 && now - p->progress_at >= TIMEOUT) ||
            /* A reader that trickles keeps making progress: the page still has an end. */
            (p->phase == PENDING_RESPONDING && now - p->accepted_at >= PAGE_TIME) ||
            (p->phase == PENDING_DRAINING && now - p->drain_at >= DRAIN_TIME))
            close_pending(host, p);
    }
    for (size_t i = 0; i < host->client_count; ++i) {
        Client *c = &host->clients[i];
        if (!c->used) continue;
        if (c->closing && now - c->closing_at >= TIMEOUT) {
            drop_client(host, c, false);
        } else if (c->count && c->idle_steps >= 2 && now - c->progress_at >= TIMEOUT) {
            COUNT(blocked_drops);
            drop_client(host, c, true);
        } else if (c->ping_waiting && now - c->ping_at >= TIMEOUT) {
            COUNT(pong_drops);
            drop_client(host, c, true);
        } else if (!c->closing && !c->ping_queued && !c->ping_waiting && now - c->ping_at >= IDLE_PING) {
            /* Every client is pinged 15 s after its last ping, whatever it sends. */
            make_room(host, 10);
            if (!c->used) continue;
            unsigned char digest[SECRET_BYTES];
            derive(host, "ping", ++host->pings, digest);
            memcpy(c->ping_payload, digest, sizeof c->ping_payload);
            Buffer *ping = frame_buffer(host, 9, c->ping_payload, sizeof c->ping_payload);
            if (ping && enqueue(host, c, ping, KIND_PING)) {
                c->ping_queued = true;
            } else {
                buffer_drop_unused(host, ping);
            }
        }
    }
}

/* ---- step ------------------------------------------------------------ */

static ArgandResult drive_resize(ArgandWebHost *host)
{
    const ArgandCellSize size = drive_size(host);
    if (host->sized && size.columns == host->size.columns && size.rows == host->size.rows) return ARGAND_RESULT_OK;
    ArgandResult result = argand_tree_publish(host->tree, size);
    if (result != ARGAND_RESULT_OK) return result;
    host->sized = true;
    host->size = size;
    host->step->resized = true;
    const ArgandEvent event = {.kind = ARGAND_EVENT_RESIZE, .at = host->time, .data.resize = size};
    ArgandDispatchResult ignored;
    return argand_tree_dispatch(host->tree, &event, (ArgandByteView){0}, NULL, &ignored);
}

ArgandResult argand_web_host_step(ArgandWebHost *host, ArgandTimeUs now, const ArgandDispatchPolicy *policy, ArgandWebStep *out)
{
    if (!host || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!host->open || host->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (now < host->time) return ARGAND_RESULT_OUT_OF_RANGE;
    host->busy = true;
    if (now - host->time > TIMEOUT) rearm(host, now);
    host->time = now;
    ArgandWebStep step = {0};
    host->step = &step;
    host->accept_paused = false;

    accept_connections(host);
    for (size_t i = 0; i < host->pending_count; ++i)
        if (host->pending[i].used) read_pending(host, &host->pending[i]);

    if (host->options.key_release && !host->options.view_only) (void)argand_tree_set_key_releases(host->tree, true);
    const bool drive = host->options.mode == ARGAND_HOST_MODE_DRIVE;
    ArgandResult result = ARGAND_RESULT_OK;
    if (drive) result = argand_tree_tick(host->tree, now, host->options.motion);
    if (drive && result == ARGAND_RESULT_OK) result = drive_resize(host);

    ArgandDispatchPolicy own = policy ? *policy : (ArgandDispatchPolicy){0};
    if (host->options.clipboard) {
        own.clipboard = true;
        policy = &own;
    }
    size_t step_events = STEP_EVENTS;
    const size_t start = host->rotate;
    host->rotate = (host->rotate + 1) % host->client_count;
    for (size_t k = 0; k < host->client_count; ++k) {
        Client *c = &host->clients[(start + k) % host->client_count];
        if (c->used) read_client(host, c, policy, &step_events);
    }

    /* Copied by the program, outside an input: for the browser somebody last used. */
    if (drive && host->options.clipboard && argand_tree_take_copied(host->tree)) {
        Client *last = NULL;
        for (size_t i = 0; i < host->client_count; ++i) {
            Client *c = &host->clients[i];
            if (c->used && !c->closing && c->heard && (!last || c->heard > last->heard)) last = c;
        }
        if (last) {
            last->copied = true;
            send_copy(host, last);
        }
    }

    if (drive && result == ARGAND_RESULT_OK && (argand_tree_pending(host->tree) != ARGAND_INVALIDATE_NONE || step.resized))
        result = argand_tree_publish(host->tree, host->size);
    if (result == ARGAND_RESULT_OK) result = broadcast(host);

    for (size_t i = 0; i < host->pending_count; ++i)
        if (host->pending[i].used) flush_pending(host, &host->pending[i]);
    for (size_t i = 0; i < host->client_count; ++i)
        if (host->clients[i].used) flush_client(host, &host->clients[i]);
    timers(host);

    const ArgandFrame *frame = argand_tree_frame(host->tree);
    step.size = drive ? host->size : frame ? fit(argand_frame_size(frame)) : (ArgandCellSize){0, 0};
    step.clients = client_count(host);
    host->step = NULL;
    host->busy = false;
    *out = step;
    return result;
}

size_t argand_web_host_poll_fds(const ArgandWebHost *host, ArgandPollFd *fds, size_t capacity)
{
    if (!host || !host->open) return 0;
    size_t n = 0;
#define ADD(record) do { if (n < capacity && fds) fds[n] = (record); ++n; } while (0)
    ADD(((ArgandPollFd){host->listener, !host->accept_paused, false}));
    for (size_t i = 0; i < host->pending_count; ++i) {
        const Pending *p = &host->pending[i];
        if (p->used)
            ADD(((ArgandPollFd){p->fd, p->phase != PENDING_RESPONDING, p->phase == PENDING_RESPONDING}));
    }
    for (size_t i = 0; i < host->client_count; ++i) {
        const Client *c = &host->clients[i];
        if (c->used) ADD(((ArgandPollFd){c->fd, !c->stop_reading && !c->message_ready, c->count > 0}));
    }
#undef ADD
    return n;
}

bool argand_web_host_deadline(const ArgandWebHost *host, ArgandTimeUs *out)
{
    if (!host || !host->open || !out) return false;
    bool any = false;
    ArgandTimeUs best = 0;
#define CONSIDER(at) do { const ArgandTimeUs t_ = (at); if (!any || t_ < best) { best = t_; any = true; } } while (0)
    /* A hello or full frame is due only once there is a frame to send: in
     * MIRROR before anything is published, "now" would make a caller spin. */
    const ArgandFrame *frame = argand_tree_frame(host->tree);
    const ArgandCellSize shown = frame ? argand_frame_size(frame) : (ArgandCellSize){0, 0};
    const bool sendable = shown.columns && shown.rows;
    for (size_t i = 0; i < host->client_count; ++i) {
        const Client *c = &host->clients[i];
        if (!c->used) continue;
        if (c->message_ready ||
            (sendable && !c->closing && (c->needs_hello || (c->needs_full && !has_frame(c)))))
            CONSIDER(host->time);
        if (c->closing) CONSIDER(c->closing_at + TIMEOUT);
        if (c->count) CONSIDER(c->progress_at + TIMEOUT);
        if (c->ping_waiting) CONSIDER(c->ping_at + TIMEOUT);
        else if (!c->ping_queued) CONSIDER(c->ping_at + IDLE_PING);
    }
    for (size_t i = 0; i < host->pending_count; ++i) {
        const Pending *p = &host->pending[i];
        if (!p->used) continue;
        if (p->phase == PENDING_READING) CONSIDER(p->accepted_at + TIMEOUT);
        else if (p->phase == PENDING_RESPONDING) {
            CONSIDER(p->progress_at + TIMEOUT);
            CONSIDER(p->accepted_at + PAGE_TIME);
        }
        else CONSIDER(p->drain_at + DRAIN_TIME);
    }
    if (host->accept_paused) CONSIDER(host->time + SECOND / 10);
    if (host->options.mode == ARGAND_HOST_MODE_DRIVE) {
        if (argand_tree_pending(host->tree) != ARGAND_INVALIDATE_NONE || !host->sized) CONSIDER(host->time);
        const ArgandDeadline next = argand_tree_next_update(host->tree);
        if (next.scheduled) CONSIDER(next.at);
    }
#undef CONSIDER
    if (any) *out = best;
    return any;
}

/* ---- close ----------------------------------------------------------- */

static ArgandResult close_host(ArgandWebHost *host)
{
    host->open = false;
    static const unsigned char going_away[] = {0x88, 2, 0x03, 0xe9};
    for (size_t i = 0; i < host->client_count; ++i) {
        Client *c = &host->clients[i];
        if (!c->used) continue;
        let_go_keys(host, c);
        cancel_pointers(host, c, ARGAND_CANCEL_HOST);
        /* No close frame in the middle of a message or before an unsent 101. */
        if (!c->sent && !(c->count && c->queue[0].kind == KIND_HTTP)) {
            bool failed = false;
            (void)send_bytes(c->fd, going_away, sizeof going_away, &failed);
        }
        release_client(host, c);
    }
    for (size_t i = 0; i < host->pending_count; ++i)
        if (host->pending[i].used) close_pending(host, &host->pending[i]);
    if (host->listener >= 0) close(host->listener);
    host->listener = -1;
    memset(host->key, 0, sizeof host->key);
    memset(host->urls, 0, sizeof host->urls);
    memset(host->url_live, 0, sizeof host->url_live);
    memset(host->sessions, 0, host->session_count * sizeof *host->sessions);
    memset(host->session_live, 0, host->session_count * sizeof *host->session_live);
    memset(host->url, 0, sizeof host->url);
    if (host->options.mode != ARGAND_HOST_MODE_DRIVE) return ARGAND_RESULT_OK;
    const ArgandEvent cancel = {.kind = ARGAND_EVENT_HOST_CANCEL, .at = host->time, .data.reason = ARGAND_CANCEL_HOST};
    ArgandDispatchResult ignored;
    return argand_tree_dispatch(host->tree, &cancel, (ArgandByteView){0}, NULL, &ignored);
}

ArgandResult argand_web_host_close(ArgandWebHost *host)
{
    if (!host) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (host->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (!host->open) return ARGAND_RESULT_OK;
    host->busy = true;
    const ArgandResult result = close_host(host);
    host->busy = false;
    return result;
}

void argand_web_host_destroy(ArgandWebHost *host)
{
    if (!host || host->busy) return;
    (void)argand_web_host_close(host);
    const ArgandAllocator allocator = host->allocator;
    argand_release(&allocator, host->grid, host->grid_capacity * sizeof(Cell), 1);
    argand_release(&allocator, host->previous, host->grid_capacity * sizeof(Cell), 1);
    argand_release(&allocator, host->scratch, host->scratch_capacity, 1);
    argand_release(&allocator, host->links.data, host->links.capacity, 1);
    argand_release(&allocator, host->new_links.data, host->new_links.capacity, 1);
    argand_release(&allocator, host->text, MESSAGE_LIMIT + 1, 1);
    argand_release(&allocator, host->title, host->title_count + 1, 1);
    memset(host->verifier, 0, sizeof host->verifier);
    release_tables(host);
    argand_release(&allocator, host, sizeof *host, ARGAND_ALIGNMENT(ArgandWebHost));
}

#ifdef ARGAND_WEB_HOST_TESTING
void argand_web_host_test_counters(const ArgandWebHost *host, ArgandWebHostTestCounters *out)
{
    *out = test_counters;
    if (!host) return;
    out->host_total = host->host_total;
    out->pending = out->pending_bytes = 0;
    for (size_t i = 0; i < host->pending_count; ++i) {
        out->pending += host->pending[i].used;
        out->pending_bytes += host->pending[i].used ? host->pending[i].count : 0;
    }
}
#endif
