#include "source.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

/* Where releases are. ARGAND_RELEASES names another place, as a mirror has it, and the test. */
static const char *releases(void)
{
    const char *other = getenv("ARGAND_RELEASES");
    return other && *other ? other : "https://github.com/arf-io/argand/releases";
}

/* ---- SHA-256 --------------------------------------------------------- */

static uint32_t turned(uint32_t x, int by) { return x >> by | x << (32 - by); }

static void sha_block(Sha *sha, const unsigned char *block)
{
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
        0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
        0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
        0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
        0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
        0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t w[64], s[8];
    for (int i = 0; i < 16; ++i) w[i] = (uint32_t)block[i * 4] << 24 | (uint32_t)block[i * 4 + 1] << 16 | (uint32_t)block[i * 4 + 2] << 8 | block[i * 4 + 3];
    for (int i = 16; i < 64; ++i)
        w[i] = w[i - 16] + (turned(w[i - 15], 7) ^ turned(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (turned(w[i - 2], 17) ^ turned(w[i - 2], 19) ^ w[i - 2] >> 10);
    memcpy(s, sha->state, sizeof s);
    for (int i = 0; i < 64; ++i) {
        const uint32_t a = s[7] + (turned(s[4], 6) ^ turned(s[4], 11) ^ turned(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + k[i] + w[i];
        const uint32_t b = (turned(s[0], 2) ^ turned(s[0], 13) ^ turned(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
        memmove(s + 1, s, 7 * sizeof *s);
        s[4] += a;
        s[0] = a + b;
    }
    for (int i = 0; i < 8; ++i) sha->state[i] += s[i];
}

void sha_begin(Sha *sha)
{
    *sha = (Sha){.state = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19}};
}

void sha_add(Sha *sha, const void *bytes, size_t count)
{
    const unsigned char *from = bytes;
    while (count) {
        const size_t have = sha->count % 64;
        if (!have && count >= 64) { sha_block(sha, from); sha->count += 64; from += 64; count -= 64; continue; }
        const size_t take = count < 64 - have ? count : 64 - have;
        memcpy(sha->part + have, from, take);
        sha->count += take;
        from += take;
        count -= take;
        if (have + take == 64) sha_block(sha, sha->part);
    }
}

void sha_end(Sha *sha, char text[SHA_TEXT])
{
    const uint64_t bits = sha->count * 8;
    unsigned char length[8];
    for (int i = 0; i < 8; ++i) length[i] = (unsigned char)(bits >> (56 - i * 8));
    sha_add(sha, "\x80", 1);
    while (sha->count % 64 != 56) sha_add(sha, "", 1);
    sha_add(sha, length, 8);
    for (int i = 0; i < 8; ++i) snprintf(text + i * 8, 9, "%08x", (unsigned)sha->state[i]);
}

static bool sha_of_file(const char *path, char text[SHA_TEXT])
{
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    static unsigned char bytes[1 << 16];
    Sha sha;
    sha_begin(&sha);
    for (size_t n; (n = fread(bytes, 1, sizeof bytes, file));) sha_add(&sha, bytes, n);
    const bool good = !ferror(file);
    fclose(file);
    sha_end(&sha, text);
    return good;
}

/* ---- text in memory, files and other programs ------------------------ */

typedef struct Bytes { char *data; size_t count, room; bool failed; } Bytes;

static void add(Bytes *to, const void *bytes, size_t count)
{
    if (to->failed) return;
    if (to->count + count + 1 > to->room) {
        size_t room = to->room ? to->room : 4096;
        while (room < to->count + count + 1) room *= 2;
        char *more = realloc(to->data, room);
        if (!more) { to->failed = true; return; }
        to->data = more;
        to->room = room;
    }
    memcpy(to->data + to->count, bytes, count);
    to->count += count;
    to->data[to->count] = 0;
}

static bool read_file(const char *path, Bytes *to)
{
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    char bytes[1 << 14];
    add(to, "", 0);
    for (size_t n; (n = fread(bytes, 1, sizeof bytes, file));) add(to, bytes, n);
    const bool good = !ferror(file) && !to->failed;
    fclose(file);
    return good;
}

static bool write_file(const char *path, const char *bytes, size_t count)
{
    FILE *file = fopen(path, "wb");
    if (!file) return false;
    const bool good = fwrite(bytes, 1, count, file) == count;
    return !fclose(file) && good;
}

/* Runs a program and takes what it writes. Its complaints are dropped. */
static int take(const char *const words[], const char *in, Bytes *out)
{
    int ends[2];
    if (pipe(ends)) return -1;
    const pid_t child = fork();
    if (child < 0) { close(ends[0]); close(ends[1]); return -1; }
    if (!child) {
        const int nothing = open("/dev/null", O_RDWR);
        (void)dup2(nothing, STDIN_FILENO);
        (void)dup2(ends[1], STDOUT_FILENO);
        (void)dup2(nothing, STDERR_FILENO);
        close(ends[0]);
        close(ends[1]);
        if (in && chdir(in)) _exit(126);
        char *list[32];
        size_t n = 0;
        while (words[n] && n < 31) ++n;
        memcpy(list, words, n * sizeof *list);
        list[n] = NULL;
        (void)execvp(list[0], list);
        _exit(127);
    }
    close(ends[1]);
    char bytes[1 << 14];
    for (ssize_t n; (n = read(ends[0], bytes, sizeof bytes)) > 0 || (n < 0 && errno == EINTR);) if (n > 0) add(out, bytes, (size_t)n);
    close(ends[0]);
    int status = 0;
    while (waitpid(child, &status, 0) < 0) if (errno != EINTR) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/* Only https, unless the place that was named has another. */
static const char *protocols(void) { return strncmp(releases(), "http://", 7) ? "=https" : "=http,https"; }

static bool download(const char *from, const char *to)
{
    Bytes none = {0};
    const bool good = !take((const char *const[]){"curl", "--fail", "--silent", "--location", "--proto", protocols(), "--connect-timeout", "8", "--max-time", "300", "--output", to, from, NULL}, NULL, &none);
    free(none.data);
    return good;
}

/* ---- the list -------------------------------------------------------- */

typedef struct Entry { const char *path; char sha[SHA_TEXT]; } Entry;
typedef struct List { Entry *entry; int count, room; Bytes text; } List;     /* text has the names */

static int by_path(const void *a, const void *b) { return strcmp(((const Entry *)a)->path, ((const Entry *)b)->path); }

static bool list_add(List *list, const char *path, const char *sha)
{
    if (list->count == list->room) {
        const int room = list->room ? list->room * 2 : 1024;
        Entry *more = realloc(list->entry, (size_t)room * sizeof *more);
        if (!more) return false;
        list->entry = more;
        list->room = room;
    }
    Entry *entry = &list->entry[list->count++];
    entry->path = path;
    snprintf(entry->sha, sizeof entry->sha, "%s", sha);
    return true;
}
static void list_free(List *list) { free(list->entry); free(list->text.data); *list = (List){0}; }

/* A name that stays inside the folder it is put after. */
static bool stays_inside(const char *path)
{
    if (!*path || *path == '/') return false;
    for (const char *part = path; part; part = strchr(part, '/')) {
        if (*part == '/') ++part;
        if (!strncmp(part, "..", 2) && (!part[2] || part[2] == '/')) return false;
    }
    return true;
}

/* A list as sha256sum writes it. False when it is not one. */
static bool list_read(List *list, const char *path)
{
    *list = (List){0};
    if (!read_file(path, &list->text)) return false;
    for (char *at = list->text.data; *at;) {
        char *end = strchr(at, '\n');
        if (!end || end - at < 67 || strspn(at, "0123456789abcdef") != 64 || at[64] != ' ' || (at[65] != ' ' && at[65] != '*')) return false;
        *end = 0;
        at[64] = 0;
        if (!stays_inside(at + 66) || !list_add(list, at + 66, at)) return false;
        at = end + 1;
    }
    if (list->count) qsort(list->entry, (size_t)list->count, sizeof *list->entry, by_path);
    return list->count > 0;
}

/* What the build makes at the top, which is no part of the source. */
static bool made_here(const char *name)
{
    static const char *const names[] = {".git", "build", "build-apps", "install", "build-gallery", "dist-site", ".DS_Store", NULL};
    for (const char *const *known = names; *known; ++known) if (!strcmp(name, *known)) return true;
    return false;
}

/* Without git: every file there is. Names are collected with a zero after each, as git gives them. */
static bool walk(const char *root, const char *under, Bytes *names)
{
    char folder[SOURCE_PATH * 2];
    snprintf(folder, sizeof folder, "%s/%s", root, under);
    DIR *open = opendir(folder);
    if (!open) return false;
    bool good = true;
    for (struct dirent *each; good && (each = readdir(open));) {
        if (!strcmp(each->d_name, ".") || !strcmp(each->d_name, "..") || (!*under && made_here(each->d_name))) continue;
        char path[SOURCE_PATH], full[SOURCE_PATH * 2 + 2];
        struct stat is;
        const int n = snprintf(path, sizeof path, "%s%s%s", under, *under ? "/" : "", each->d_name);
        snprintf(full, sizeof full, "%s/%s", root, path);
        if (n >= (int)sizeof path || lstat(full, &is)) good = false;
        else if (S_ISDIR(is.st_mode)) good = walk(root, path, names);
        else add(names, path, (size_t)n + 1);
    }
    closedir(open);
    return good && !names->failed;
}

static bool list_here(List *list, const char *root)
{
    *list = (List){0};
    char path[SOURCE_PATH * 2];
    struct stat is;
    snprintf(path, sizeof path, "%s/.git", root);
    /* Git knows which files are the source: those it has, and new ones that it is not told to ignore. */
    const bool git = !stat(path, &is) && !take((const char *const[]){"git", "ls-files", "-z", "--cached", "--others", "--exclude-standard", NULL}, root, &list->text);
    if (!git) {
        list->text.count = 0;
        if (!walk(root, "", &list->text)) return false;
    }
    const char *last = NULL;
    for (size_t at = 0; at < list->text.count; at += strlen(list->text.data + at) + 1) {
        const char *name = list->text.data + at;
        char sha[SHA_TEXT];
        if (last && !strcmp(last, name)) continue;      /* git names a file of a merge more than once */
        last = name;
        snprintf(path, sizeof path, "%s/%s", root, name);
        if (stat(path, &is)) continue;                  /* deleted, or a link to nothing: it is missing */
        if (S_ISDIR(is.st_mode)) continue;
        if (!sha_of_file(path, sha)) { printf("%s cannot be read\n", name); return false; }
        if (!list_add(list, name, sha)) return false;
    }
    if (list->count) qsort(list->entry, (size_t)list->count, sizeof *list->entry, by_path);
    return list->count > 0;
}

/* The SHA-256 of the list, as it is when it is written down. */
static void sha_of_list(const List *list, char text[SHA_TEXT])
{
    Sha sha;
    sha_begin(&sha);
    for (int i = 0; i < list->count; ++i) {
        sha_add(&sha, list->entry[i].sha, 64);
        sha_add(&sha, "  ", 2);
        sha_add(&sha, list->entry[i].path, strlen(list->entry[i].path));
        sha_add(&sha, "\n", 1);
    }
    sha_end(&sha, text);
}

static bool list_write(const List *list, const char *path)
{
    FILE *file = fopen(path, "w");
    if (!file) return false;
    for (int i = 0; i < list->count; ++i) fprintf(file, "%s  %s\n", list->entry[i].sha, list->entry[i].path);
    return !fclose(file);
}

/* ---- the check ------------------------------------------------------- */

static void version_here(const char *root, char *to, size_t room)
{
    char path[SOURCE_PATH + 32];
    Bytes text = {0};
    *to = 0;
    snprintf(path, sizeof path, "%s/CMakeLists.txt", root);
    if (read_file(path, &text)) {
        const char *at = strstr(text.data, "\nproject(Argand VERSION ");
        if (at) {
            at += strlen("\nproject(Argand VERSION ");
            const size_t n = strspn(at, "0123456789.");
            if (n < room) { memcpy(to, at, n); to[n] = 0; }
        }
    }
    free(text.data);
}

/* releases/latest leads to releases/tag/NAME. */
static bool latest(char *tag, size_t room)
{
    char url[SOURCE_PATH];
    Bytes to = {0};
    snprintf(url, sizeof url, "%s/latest", releases());
    const int code = take((const char *const[]){"curl", "--silent", "--fail", "--proto", protocols(), "--connect-timeout", "8", "--max-time", "20", "--output", "/dev/null", "--write-out", "%{redirect_url}", url, NULL}, NULL, &to);
    const char *at = !code && to.data ? strstr(to.data, "/tag/") : NULL;
    bool good = false;
    if (at) {
        at += 5;
        const size_t n = strspn(at, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-");
        good = n && n < room && !at[n];
        if (good) { memcpy(tag, at, n); tag[n] = 0; }
    }
    if (!good) printf(code == 127 ? "There is no curl here to ask for the latest release with.\n" : code ? "The latest release could not be asked for: %s\n" : "There is no published release to compare with yet: %s\n", url);
    free(to.data);
    return good;
}

static bool release_list(const char *tag, const char *to)
{
    char url[SOURCE_PATH * 2];
    snprintf(url, sizeof url, "%s/download/%s/argand-source.sha256", releases(), tag);
    return download(url, to);
}

int source_check(const char *root)
{
    char folder[SOURCE_PATH], yours_file[SOURCE_PATH + 32], theirs_file[SOURCE_PATH + 32], path[SOURCE_PATH + 32], tools[SOURCE_PATH + 32];
    (void)setvbuf(stdout, NULL, _IOLBF, 0);
    if (snprintf(folder, sizeof folder, "%s/build/source", root) >= (int)sizeof folder) return 1;
    snprintf(path, sizeof path, "%s/build", root);
    (void)mkdir(path, 0777);
    (void)mkdir(folder, 0777);
    /* What the script found to build with. */
    Bytes with = {0};
    snprintf(tools, sizeof tools, "%s/build/build-argand-now.tools", root);
    if (read_file(tools, &with)) fputs(with.data, stdout);
    free(with.data);

    snprintf(yours_file, sizeof yours_file, "%s/yours.sha256", folder);
    snprintf(theirs_file, sizeof theirs_file, "%s/release.sha256", folder);
    (void)unlink(theirs_file);
    snprintf(path, sizeof path, "%s/changes", folder);
    (void)unlink(path);
    Source is = {0};
    List yours = {0}, theirs = {0};
    version_here(root, is.version, sizeof is.version);
    if (!list_here(&yours, root) || !list_write(&yours, yours_file)) { puts("The files of this source cannot be read."); list_free(&yours); return 1; }
    sha_of_list(&yours, is.yours);
    is.files = yours.count;
    printf("This source: version %s, %d files\n  sha256 %s\n", *is.version ? is.version : "unknown", is.files, is.yours);
    if (latest(is.tag, sizeof is.tag)) {
        const char *number = strrchr(is.tag, 'v');
        snprintf(is.release, sizeof is.release, "%.31s", number ? number + 1 : is.tag);
        if (!release_list(is.tag, theirs_file) || !list_read(&theirs, theirs_file)) {
            printf("Release %s has no list of its files that can be read.\n", is.release);
            *is.release = 0;
        }
    }
    if (*is.release) {
        sha_of_list(&theirs, is.theirs);
        printf("Release %s, from %s\n  sha256 %s\n", is.release, releases(), is.theirs);
        FILE *changes = fopen(path, "w");
        for (int a = 0, b = 0; a < theirs.count || b < yours.count;) {
            const int way = a == theirs.count ? 1 : b == yours.count ? -1 : strcmp(theirs.entry[a].path, yours.entry[b].path);
            char kind = 0;
            const char *name = way > 0 ? yours.entry[b].path : theirs.entry[a].path;
            if (way > 0) kind = CHANGE_ADDED, ++is.added;
            else if (way < 0) kind = CHANGE_MISSING, ++is.missing;
            else if (strcmp(theirs.entry[a].sha, yours.entry[b].sha)) kind = CHANGE_EDITED, ++is.changed;
            if (kind && changes) fprintf(changes, "%c %s\n", kind, name);
            a += way <= 0;
            b += way >= 0;
        }
        if (changes) fclose(changes);
        if (!source_differs(&is)) printf("They are the same: this source is release %s, unchanged.\n", is.release);
        else {
            /* It can still be, unchanged, what was released as its own version. */
            char tag[96], own[SOURCE_PATH + 32], sha[SHA_TEXT];
            List list = {0};
            snprintf(tag, sizeof tag, "%.*s%s", (int)(strlen(is.tag) - strlen(is.release)), is.tag, is.version);
            snprintf(own, sizeof own, "%s/own.sha256", folder);
            if (*is.version && strcmp(is.version, is.release) && release_list(tag, own) && list_read(&list, own)) { sha_of_list(&list, sha); is.published = !strcmp(sha, is.yours); }
            list_free(&list);
            if (is.published) printf("This source is release %s, unchanged. Release %s is newer.\n", is.version, is.release);
            else printf("They differ: %d changed, %d added, %d missing.\n", is.changed, is.added, is.missing);
        }
    }
    char text[1024];
    const int n = snprintf(text, sizeof text, "version %s\nyours %s\nrelease %s\ntag %s\ntheirs %s\npublished %d\nfiles %d\nchanged %d\nadded %d\nmissing %d\n",
                           is.version, is.yours, is.release, is.tag, is.theirs, is.published, is.files, is.changed, is.added, is.missing);
    snprintf(path, sizeof path, "%s/verdict", folder);
    const bool good = write_file(path, text, (size_t)n);
    list_free(&yours);
    list_free(&theirs);
    return good ? 0 : 1;
}

bool source_read(const char *root, Source *out)
{
    char path[SOURCE_PATH + 32];
    Bytes text = {0};
    *out = (Source){0};
    snprintf(path, sizeof path, "%s/build/source/verdict", root);
    const bool there = read_file(path, &text);
    for (char *at = there ? text.data : NULL; at && *at;) {
        char *end = strchr(at, '\n'), *value = strchr(at, ' ');
        if (!end || !value || value > end) break;
        *end = *value++ = 0;
        const struct { const char *name; char *to; size_t room; } words[] = {
            {"version", out->version, sizeof out->version}, {"yours", out->yours, sizeof out->yours}, {"release", out->release, sizeof out->release},
            {"tag", out->tag, sizeof out->tag}, {"theirs", out->theirs, sizeof out->theirs}};
        for (size_t i = 0; i < sizeof words / sizeof *words; ++i) if (!strcmp(at, words[i].name)) snprintf(words[i].to, words[i].room, "%s", value);
        if (!strcmp(at, "published")) out->published = atoi(value) != 0;
        if (!strcmp(at, "files")) out->files = atoi(value);
        if (!strcmp(at, "changed")) out->changed = atoi(value);
        if (!strcmp(at, "added")) out->added = atoi(value);
        if (!strcmp(at, "missing")) out->missing = atoi(value);
        at = end + 1;
    }
    free(text.data);
    return there && *out->yours;
}

bool source_differs(const Source *source) { return *source->release && source->changed + source->added + source->missing > 0; }

static void answered_path(char *to, size_t room, const char *root) { snprintf(to, room, "%s/build/source/answered", root); }

bool source_answered(const char *root, const Source *source)
{
    char path[SOURCE_PATH + 32], now[SHA_TEXT * 2 + 2];
    Bytes text = {0};
    answered_path(path, sizeof path, root);
    snprintf(now, sizeof now, "%s %s", source->yours, source->theirs);
    const bool same = read_file(path, &text) && !strcmp(text.data, now);
    free(text.data);
    return same;
}

void source_answer(const char *root, const Source *source)
{
    char path[SOURCE_PATH + 32], now[SHA_TEXT * 2 + 2];
    answered_path(path, sizeof path, root);
    const int n = snprintf(now, sizeof now, "%s %s", source->yours, source->theirs);
    (void)write_file(path, now, (size_t)n);
}

/* ---- the release itself ---------------------------------------------- */

static void release_folder(char *to, size_t room, const char *root, const Source *source)
{
    snprintf(to, room, "%s/build/source/release/argand-sdk-%s", root, source->release);
}

/* Every file that the release's list names has to be there with its SHA-256. */
static const char *not_whole(const List *list, const char *folder)
{
    for (int i = 0; i < list->count; ++i) {
        char path[SOURCE_PATH * 3], sha[SHA_TEXT];
        snprintf(path, sizeof path, "%s/%s", folder, list->entry[i].path);
        if (!sha_of_file(path, sha) || strcmp(sha, list->entry[i].sha)) return list->entry[i].path;
    }
    return NULL;
}

int source_fetch(const char *root)
{
    Source is;
    List list = {0};
    char folder[SOURCE_PATH * 2], above[SOURCE_PATH * 2], path[SOURCE_PATH * 2 + 64], url[SOURCE_PATH * 2];
    (void)setvbuf(stdout, NULL, _IOLBF, 0);
    if (!source_read(root, &is) || !*is.release) { puts("There is no release to fetch: it has not been compared with one."); return 1; }
    snprintf(path, sizeof path, "%s/build/source/release.sha256", root);
    if (!list_read(&list, path)) { puts("The list of the release's files is gone. Start again."); return 1; }
    release_folder(folder, sizeof folder, root, &is);
    if (!not_whole(&list, folder)) { printf("Release %s is here already.\n", is.release); list_free(&list); return 0; }
    snprintf(above, sizeof above, "%s/build/source/release", root);
    (void)mkdir(above, 0777);
    snprintf(url, sizeof url, "%s/download/%s/argand-sdk-%s-source.tar.gz", releases(), is.tag, is.release);
    snprintf(path, sizeof path, "%s/source.tar.gz", above);
    printf("Fetching %s\n", url);
    int code = 1;
    if (!download(url, path)) puts("It could not be downloaded.");
    else {
        Bytes none = {0};
        puts("Unpacking it");
        const bool unpacked = !take((const char *const[]){"tar", "-xzf", "source.tar.gz", NULL}, above, &none);
        free(none.data);
        (void)unlink(path);
        puts("Checking every file");
        const char *wrong = unpacked ? not_whole(&list, folder) : NULL;
        if (!unpacked) puts("It could not be unpacked.");
        else if (wrong) printf("%s is not as the release's list has it.\n", wrong);
        else { printf("All %d files of release %s are as its list has them.\n", list.count, is.release); code = 0; }
    }
    list_free(&list);
    return code;
}

/* ---- what differs ---------------------------------------------------- */

/* Those that were edited first, then those that are gone, then the new ones; by name each. */
static int by_kind(const void *a, const void *b)
{
    const Change *x = a, *y = b;
    static const char order[] = "MDA";
    return x->kind != y->kind ? (int)(strchr(order, (int)x->kind) - strchr(order, (int)y->kind)) : strcmp(x->path, y->path);
}

Change *source_changes(const char *root, int *count)
{
    char path[SOURCE_PATH + 32];
    Bytes text = {0};
    *count = 0;
    snprintf(path, sizeof path, "%s/build/source/changes", root);
    if (!read_file(path, &text)) { free(text.data); return NULL; }
    int lines = 0;
    for (size_t i = 0; i < text.count; ++i) lines += text.data[i] == '\n';
    Change *changes = calloc((size_t)lines + 1, sizeof *changes);
    char *at = text.data;
    for (int i = 0; changes && i < lines; ++i) {
        char *end = strchr(at, '\n');
        *end = 0;
        if (end - at > 2 && at[1] == ' ' && strchr("MAD", at[0]) && stays_inside(at + 2)) {
            char *name = malloc((size_t)(end - at) - 1);
            if (!name) break;
            memcpy(name, at + 2, (size_t)(end - at) - 1);
            changes[(*count)++] = (Change){(ChangeKind)at[0], name};
        }
        at = end + 1;
    }
    free(text.data);
    if (changes && *count) qsort(changes, (size_t)*count, sizeof *changes, by_kind);
    return changes;
}

void changes_free(Change *changes, int count)
{
    for (int i = 0; i < count; ++i) free(changes[i].path);
    free(changes);
}

bool source_files(const char *root, const Source *source, const Change *change, char **theirs, size_t *theirs_bytes, char **yours, size_t *yours_bytes)
{
    char folder[SOURCE_PATH * 2], path[SOURCE_PATH * 3 + 2];
    Bytes a = {0}, b = {0};
    release_folder(folder, sizeof folder, root, source);
    snprintf(path, sizeof path, "%s/%s", folder, change->path);
    bool good = change->kind == CHANGE_ADDED || read_file(path, &a);
    snprintf(path, sizeof path, "%s/%s", root, change->path);
    good = good && (change->kind == CHANGE_MISSING || read_file(path, &b));
    *theirs = a.data;
    *theirs_bytes = a.count;
    *yours = b.data;
    *yours_bytes = b.count;
    return good;
}
