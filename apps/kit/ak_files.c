/* What a program takes from the machine it runs on: where a person's files are, and what is set in the environment. */
#include "ak.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#if !defined(AK_WEB_PAGE) && !defined(__wasm__)
#include <fcntl.h>
#include <unistd.h>
#endif

const char *ak_setting(const char *name)
{
    static const char *const before[] = {"ARGAND_", "NOCTURNE_"};  /* earlier */
    char variable[64];
    for (int i = 0; name && name[0] && i < 2; ++i) {
        const int length = snprintf(variable, sizeof variable, "%s%s", before[i], name);
        const char *value = length > 0 && (size_t)length < sizeof variable ? getenv(variable) : NULL;
        if (value && value[0]) return value;
    }
    return NULL;
}

bool ak_data_folder(const char *inside, char *out, size_t capacity)
{
    const char *data = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
    const bool own = data && data[0] == '/';
    if (!inside || !inside[0] || !out || (!own && (!home || home[0] != '/'))) return false;
    static const char *const names[] = {"argand", "nocturne"};  /* earlier */
    for (int i = 0; i < 3; ++i) {
        const int length = snprintf(out, capacity, "%s%s/%s/%s", own ? data : home, own ? "" : "/.local/share", names[i % 2], inside);
        if (length < 0 || (size_t)length >= capacity) return false;
        struct stat found;
        if (i < 2 && !stat(out, &found) && S_ISDIR(found.st_mode)) return true;
    }
    return true;
}

char *ak_file_read(const char *path, size_t limit, size_t *bytes, bool *there)
{
    struct stat info;
    *bytes = 0;
    *there = !stat(path, &info);
    if (!*there || !S_ISREG(info.st_mode) || info.st_size < 0 || (unsigned long long)info.st_size > limit) return NULL;
    FILE *file = fopen(path, "rb");
    char *text = file ? malloc(limit + 2) : NULL;
    /* One byte more than there may be: a file that grows meanwhile is over the limit too. */
    const size_t count = text ? fread(text, 1, limit + 1, file) : 0;
    const bool whole = text && !ferror(file) && count <= limit;
    if (file) fclose(file);
    if (!whole) { free(text); return NULL; }
    text[count] = 0;
    *bytes = count;
    return text;
}

static bool folders_of(const char *path)
{
    char part[1024];
    if ((size_t)snprintf(part, sizeof part, "%s", path) >= sizeof part) return false;
    for (char *p = part + 1; *p; ++p)
        if (*p == '/') {
            *p = 0;
            if (mkdir(part, 0700) && errno != EEXIST) return false;
            *p = '/';
        }
    return true;
}

bool ak_file_write(const char *path, const char *text, size_t bytes)
{
    if (!folders_of(path)) return false;
#if defined(AK_WEB_PAGE) || defined(__wasm__)
    FILE *file = fopen(path, "wb");
    if (!file) return false;
    const bool ok = fwrite(text, 1, bytes, file) == bytes;
    return fclose(file) == 0 && ok;
#else
    char beside[1100];
    (void)snprintf(beside, sizeof beside, "%s.saving-XXXXXX", path);
    const int fd = mkstemp(beside);
    if (fd < 0) return false;
    bool ok = fchmod(fd, 0600) == 0;
    for (size_t done = 0; ok && done < bytes;) {
        const ssize_t n = write(fd, text + done, bytes - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) ok = false; else done += (size_t)n;
    }
    ok = ok && fsync(fd) == 0;
    ok = close(fd) == 0 && ok;
    ok = ok && rename(beside, path) == 0;
    if (!ok) (void)unlink(beside);
    return ok;
#endif
}
