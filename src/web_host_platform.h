#ifndef ARGAND_WEB_HOST_PLATFORM_H
#define ARGAND_WEB_HOST_PLATFORM_H

#include <stdbool.h>
#include <stddef.h>

/* The web host's three calls that differ between platforms, kept in their
 * own translation unit (web_host_platform.c) so that only it needs Linux's
 * _GNU_SOURCE: under it, recent glibc turns strchr, strstr, memchr and
 * others into C23 _Generic macros, which a strict C99 build refuses. */

#if defined(__GNUC__) || defined(__clang__)
#define ARGAND_WEB_INTERNAL __attribute__((visibility("hidden")))
#else
#define ARGAND_WEB_INTERNAL
#endif

/* A non-blocking, close-on-exec stream socket, or -1 with errno set. */
ARGAND_WEB_INTERNAL int argand_web_socket(int family);
/* Accept one connection as a non-blocking, close-on-exec socket, or -1 with
 * errno set (EAGAIN when none is waiting). */
ARGAND_WEB_INTERNAL int argand_web_accept(int listener);
/* Fill out with count bytes from the system's entropy source. */
ARGAND_WEB_INTERNAL bool argand_web_entropy(void *out, size_t count);

#endif
