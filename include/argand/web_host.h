#ifndef ARGAND_WEB_HOST_H
#define ARGAND_WEB_HOST_H

#include <argand/clipboard.h>
#include <argand/component.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Serve a tree's frames to browsers on a loopback address over HTTP and
 * WebSocket, and take keyboard, text, paste, pointer and wheel input back.
 * Available from Argand::web_host on POSIX platforms. See
 * docs/areas/web-host.md and the "Web host" section of docs/CONTRACTS.md. */

typedef struct ArgandWebHost ArgandWebHost;

/* DRIVE: the web host ticks and publishes the tree and sizes it from the
 * first browser (or from options.size). MIRROR: another host (a POSIX
 * terminal host) ticks and publishes; the web host only shows the frame
 * and delivers input. Zero is DRIVE; a caller that also runs a terminal
 * host must choose MIRROR. */
/* The mode is an ArgandHostMode (base.h). */

/* TOKEN (zero): a browser needs the address argand_web_host_url returns. OPEN:
 * any local user or process on this machine can watch the screen and type
 * into the application; do not use it on a multi-user machine. */
typedef enum ArgandWebHostAccess { ARGAND_WEB_ACCESS_TOKEN, ARGAND_WEB_ACCESS_OPEN } ArgandWebHostAccess;

typedef ArgandResult (*ArgandWebReservedKey)(void *context, const ArgandEvent *key, ArgandByteView key_text);
typedef ArgandResult (*ArgandWebAfterInput)(void *context, const ArgandDispatchResult *dispatch);

typedef struct ArgandWebHostOptions {
    const char *bind_address;   /* NULL: "127.0.0.1"; an IPv4 127.0.0.0/8 or IPv6 "::1" literal */
    uint16_t port;              /* 0: a free port; 80 is refused */
    const char *title;          /* the page title; NULL: empty */
    ArgandHostMode mode;
    ArgandWebHostAccess access;
    bool view_only;             /* discard every browser's input except the lead's resize */
    /* DRIVE sizing. A zero size follows the first browser's window; zero
     * min_size and max_size are 20x6 and 400x120. At most 1024x512, and a
     * frame never exceeds 50,000 cells on the wire. */
    ArgandCellSize size, min_size, max_size;
    ArgandRgba matte;           /* RGB beneath transparent frame colours */
    ArgandMotionPolicy motion;  /* DRIVE ticks with this policy */
    uint32_t max_clients;       /* browsers at once; zero: 8 */
    /* Optional, as the POSIX host's: called for a reserved chord, and after
     * each delivered browser event. A failure drops that event only. */
    ArgandWebReservedKey reserved_key;
    void *reserved_context;
    ArgandWebAfterInput after_input;
    void *input_context;
    /* HTTP connections not yet a browser's, kept while they arrive; zero:
     * ARGAND_WEB_HOST_PENDING_LIMIT. A full pool closes its oldest. */
    uint32_t max_pending;
    /* What the program links (paint.h) is a link on the page too: the pointer shows the address, and a click opens
     * it in a new tab. The page opens http, https and mailto addresses and no others. The program gets the click
     * as well. */
    bool links;
    /* The browser's copy, cut, select all and menu reach the tree, with ArgandDispatchPolicy.clipboard for every
     * dispatch, and what a browser's input copied goes to the clipboard of that browser alone (clipboard.h). */
    bool clipboard;
    uint32_t link_bytes;        /* the longest address a browser gets; zero: ARGAND_LINK_TERMINAL_BYTES; at most 65535 */
    uint32_t page_link_bytes;   /* the links of one screen together; what does not fit is plain text; zero: ARGAND_WEB_HOST_LINK_BYTES */
    uint32_t clipboard_bytes;   /* the longest text a browser gets to copy; zero: ARGAND_WEB_HOST_COPY_BYTES */
    /* Browsers tell when keys are let go, and the tree knows which keys are down (argand_tree_keys_down). The keys a
     * browser holds are let go when its window loses the keyboard and when it goes away. */
    bool key_release;
    /* Each finger on a browser's screen is a pointer of its own (fingers.h says what they mean together), and every
     * pointer says what it is, how hard it is pressed and how far it went in parts of a cell. Otherwise a browser is one
     * pointer, wherever its first finger or its mouse is. */
    bool fingers;
    uint32_t finger_pixels;     /* for a finger a hint of a key (focus.h) is at least this large; zero: 44, 1: as it is drawn */
} ArgandWebHostOptions;

typedef struct ArgandWebStep {
    ArgandCellSize size;        /* the size browsers are shown */
    size_t input_events;        /* browser events delivered to the tree */
    size_t dropped_events;      /* browser events refused or failed */
    size_t clients;             /* connected browsers after the step */
    size_t dropped_clients;     /* browsers dropped for not reading or for queue limits */
    size_t admissions;          /* browsers admitted with an address from argand_web_host_url */
    bool resized, broadcast;
    uint64_t bytes_sent;
    ArgandCopyStatus copied;    /* with options.clipboard: SENT to the browser that copied, or TOO_LONG */
} ArgandWebStep;

/* The stock page_link_bytes and clipboard_bytes. More than 2 MiB of either is OUT_OF_RANGE: a browser that far
 * behind is dropped. */
#define ARGAND_WEB_HOST_LINK_BYTES 262144
#define ARGAND_WEB_HOST_COPY_BYTES 1048576

/* The stock max_pending; 16 browsers, which max_clients was held to before
 * it was a setting alone; and the descriptors of a host with no more of
 * either: one listener plus its pending HTTP connections and browsers. A
 * host given more has more: argand_web_host_poll_fds returns the total.
 * Past INT_MAX - 1 either setting is OUT_OF_RANGE. */
#define ARGAND_WEB_HOST_PENDING_LIMIT 64
#define ARGAND_WEB_HOST_CLIENT_LIMIT 16
#define ARGAND_WEB_HOST_MAX_POLL_FDS (1 + ARGAND_WEB_HOST_PENDING_LIMIT + ARGAND_WEB_HOST_CLIENT_LIMIT)


/* Validate and copy the options, draw the key material and listen. The
 * caller lends the tree until close and serializes every call on it. */
ArgandResult argand_web_host_open(ArgandTree *tree, ArgandTimeUs now, const ArgandAllocator *allocator,
                                  const ArgandWebHostOptions *options, ArgandWebHost **out);
uint16_t argand_web_host_port(const ArgandWebHost *host);

/* Under TOKEN, each call makes a new single-use address
 * "http://127.0.0.1:PORT/#t=..." and returns it; the string is valid until
 * the next call, close or destroy. The first browser that connects with it
 * spends it; that browser's tab can reload and reconnect without it. Show
 * it to the user on the terminal or inside the application, never in a log.
 * At most four unspent addresses are kept; a fifth retires the oldest. An
 * unspent address expires 10 minutes after it was made, by the times
 * passed to step.
 * Under OPEN the address has no secret. NULL on a closed host. */
const char *argand_web_host_url(ArgandWebHost *host);

/* Accept, read, deliver input and send frames using nondecreasing caller
 * time. Never waits for a browser. DRIVE also ticks and publishes. A
 * browser's misbehaviour drops that browser or that event; step fails
 * only for the host's own failures (allocation while encoding, or a DRIVE
 * tick or publish failure), and the host stays open. */
ArgandResult argand_web_host_step(ArgandWebHost *host, ArgandTimeUs now, const ArgandDispatchPolicy *policy, ArgandWebStep *out);

/* Descriptors to wait on: fills at most capacity records, returns the total. */
size_t argand_web_host_poll_fds(const ArgandWebHost *host, ArgandPollFd *fds, size_t capacity);
/* The time by which step should run next; false when nothing is due. */
bool argand_web_host_deadline(const ArgandWebHost *host, ArgandTimeUs *out);

/* Cancel each browser's held pointer, send each browser a 1001 close (not
 * one that is mid-message or still waiting for its 101: those are simply
 * disconnected), and stop listening. In DRIVE also dispatch a host cancel. Close
 * is idempotent. Destroy also closes and releases storage. */
ArgandResult argand_web_host_close(ArgandWebHost *host);
void argand_web_host_destroy(ArgandWebHost *host);

#ifdef __cplusplus
}
#endif
#endif
