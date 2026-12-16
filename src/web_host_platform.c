/* Sockets and entropy for the web host, per platform. This file calls no
 * string functions: on Linux it needs _GNU_SOURCE for accept4 (glibc and
 * musl) and for getentropy in <unistd.h> (musl), and that macro must not
 * reach web_host.c (see web_host_platform.h). */
#if defined(__linux__)
#define _GNU_SOURCE
#else
#define _XOPEN_SOURCE 700
#endif

#include "web_host_platform.h"

#include <errno.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#if defined(ARGAND_WEB_HAVE_GETENTROPY) && !defined(__linux__)
#include <sys/random.h>
#endif

#if !defined(__linux__)
/* macOS has no SOCK_CLOEXEC or accept4: the flags are set just after, which
 * leaves a moment in which another thread's exec could inherit the socket. */
static bool set_flags(int fd)
{
    const int status = fcntl(fd, F_GETFL);
    const int descriptor = fcntl(fd, F_GETFD);
    return status >= 0 && descriptor >= 0 && fcntl(fd, F_SETFL, status | O_NONBLOCK) == 0 &&
           fcntl(fd, F_SETFD, descriptor | FD_CLOEXEC) == 0;
}
#endif

int argand_web_socket(int family)
{
#if defined(__linux__)
    return socket(family, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
#else
    const int fd = socket(family, SOCK_STREAM, 0);
    if (fd >= 0 && !set_flags(fd)) {
        const int error = errno;
        close(fd);
        errno = error;
        return -1;
    }
    return fd;
#endif
}

int argand_web_accept(int listener)
{
#if defined(__linux__)
    return accept4(listener, NULL, NULL, SOCK_CLOEXEC | SOCK_NONBLOCK);
#else
    const int fd = accept(listener, NULL, NULL);
    if (fd >= 0 && !set_flags(fd)) {
        close(fd);
        errno = ECONNABORTED;   /* the caller skips it and accepts the next */
        return -1;
    }
    return fd;
#endif
}

bool argand_web_entropy(void *out, size_t count)
{
#ifdef ARGAND_WEB_HAVE_GETENTROPY
    return getentropy(out, count) == 0;
#else
    unsigned char *bytes = out;
    const int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    size_t got = 0;
    while (got < count) {
        const ssize_t n = read(fd, bytes + got, count - got);
        if (n > 0) got += (size_t)n;
        else if (n < 0 && errno == EINTR) continue;
        else break;
    }
    close(fd);
    return got == count;
#endif
}
