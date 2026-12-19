#ifndef ARGAND_WEB_HOST_INTERNAL_H
#define ARGAND_WEB_HOST_INTERNAL_H

#include <argand/web_host.h>

#ifdef ARGAND_WEB_HOST_TESTING
/* SHA-1 (FIPS 180-4), used for the WebSocket accept value and, as
 * HMAC-SHA-1 (RFC 2104), to derive the host's secrets from its key.
 * Defined in web_host_crypto.c, which web_host.c includes; static (not
 * exported) outside the test build. */
void argand_web_sha1(const void *data, size_t count, unsigned char digest[20]);
void argand_web_hmac_sha1(const unsigned char *key, size_t key_count, const void *data, size_t count,
                          unsigned char digest[20]);
/* Standard base64 with padding; out holds 4 * ((count + 2) / 3) + 1 bytes. */
size_t argand_web_base64(const unsigned char *data, size_t count, char *out);
#endif

/* The page, generated at build time by tools/web_host_page.py. */
extern const unsigned char argand_web_host_page[];
extern const size_t argand_web_host_page_size;
extern const char argand_web_host_script_hash[];
extern const char argand_web_host_style_hash[];

#ifdef ARGAND_WEB_HOST_TESTING
/* Hooks of the test build (argand_web_host_test), never installed. */
typedef struct ArgandWebHostTestHooks {
    int entropy;               /* 0 normal, 1 fail, 2 short read */
    size_t client_cap, host_cap;   /* zero: 8 MiB and 32 MiB */
    int fail_encode;           /* fail the next N encodes with ALLOCATION_FAILED */
    size_t header_limit;       /* zero: the page response header buffer's own size */
    size_t pending_sndbuf;     /* nonzero: SO_SNDBUF of each accepted connection, in bytes */
    size_t pending_send_limit; /* nonzero: bytes a pending response may send per step */
} ArgandWebHostTestHooks;
extern ArgandWebHostTestHooks argand_web_host_test_hooks;

typedef struct ArgandWebHostTestCounters {
    size_t host_cap_drops, client_cap_drops, blocked_drops, pong_drops;
    size_t recv_calls, recv_while_complete;
    size_t max_unstarted_frame_bytes, max_unstarted_hellos, max_control_bytes;
    size_t host_total, max_queued_sum, host_total_at_max;
    size_t pending, pending_bytes, evictions;
    size_t emfile_stops;
    size_t grids_copied, rows_kept;   /* from the tree's damage: a frame sent already, and rows it left alone */
} ArgandWebHostTestCounters;
bool argand_web_host_test_pool_order(void);
/* Transfers one nonblocking socketpair endpoint to the regular admission path. */
void argand_web_host_test_accept_pair(ArgandWebHost *host, int fd);
void argand_web_host_test_counters(const ArgandWebHost *host, ArgandWebHostTestCounters *out);
#endif

#endif
