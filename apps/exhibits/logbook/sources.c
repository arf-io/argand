#include "sources.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(ARGAND_KIT_WEB_PAGE) || defined(__wasm__)
/* A page has the one log, its console. */
int log_places(const char *folder, LogPlace *out, int capacity, bool *folder_there)
{
    (void)folder; (void)out; (void)capacity;
    return *folder_there = false;
}
int log_program_named(const char *name) { (void)name; return -1; }
const char *log_program_about(int program) { (void)program; return ""; }
bool log_start(LogStream *stream, int program) { (void)program; *stream = (LogStream){0}; return false; }
long log_take(LogStream *stream, char *out, size_t capacity) { (void)stream; (void)out; (void)capacity; return -1; }
void log_stop(LogStream *stream) { (void)stream; }
bool log_wants_root(const LogStream *stream) { (void)stream; return false; }
#else
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

#ifdef __APPLE__
enum { APPLE = 1 };
#else
enum { APPLE = 0 };
#endif

/* Each writes one JSON object a line and goes on until it is ended; feed.c reads the three forms. */
#define JOURNAL "journalctl", "--follow", "--lines=2000", "--output=json", "--output-fields=MESSAGE,PRIORITY,SYSLOG_IDENTIFIER,_COMM", "--no-pager"
static const struct { const char *name, *about, *arguments[10]; bool apple, root; } programs[] = {
    {"journal", "the system's journal", {JOURNAL}, false, false},
    {"kernel", "the kernel's messages", {JOURNAL, "--dmesg"}, false, false},
    {"log", "the system's log, from now on", {"/usr/bin/log", "stream", "--style", "ndjson", "--level", "info"}, true, false},
    {"eslogger", "programs started and ended (eslogger)", {"/usr/bin/eslogger", "exec", "exit"}, true, true},
};
enum { PROGRAMS = (int)(sizeof programs / sizeof *programs) };

static bool runs(const char *program)
{
    if (strchr(program, '/')) return !access(program, X_OK);
    const char *path = getenv("PATH");
    for (const char *p = path ? path : "/usr/bin:/bin"; *p;) {
        const size_t n = strcspn(p, ":");
        char file[1024];
        if (n && (size_t)snprintf(file, sizeof file, "%.*s/%s", (int)n, p, program) < sizeof file && !access(file, X_OK)) return true;
        p += n + (p[n] == ':');
    }
    return false;
}

static bool there(int program) { return programs[program].apple == (APPLE != 0) && runs(programs[program].arguments[0]); }

int log_program_named(const char *name)
{
    for (int i = 0; i < PROGRAMS; ++i) if (!strcmp(programs[i].name, name) && there(i)) return i;
    return -1;
}

const char *log_program_about(int program) { return program >= 0 && program < PROGRAMS ? programs[program].about : ""; }

static int order(const void *a, const void *b)
{
    const LogPlace *x = a, *y = b;
    if (x->kind != y->kind) return x->kind < y->kind ? -1 : 1;
    if (x->kind == LOG_FILE && x->changed != y->changed) return x->changed < y->changed ? 1 : -1;
    return strcmp(x->name, y->name);
}

int log_places(const char *folder, LogPlace *out, int capacity, bool *folder_there)
{
    int count = 0;
    for (int i = 0; i < PROGRAMS && count < capacity; ++i) {
        if (!there(i)) continue;
        LogPlace *place = &out[count++];
        *place = (LogPlace){.kind = LOG_PROGRAM, .program = i, .closed = programs[i].root && geteuid() != 0};
        snprintf(place->name, sizeof place->name, "%s", programs[i].about);
        snprintf(place->about, sizeof place->about, "%s", place->closed ? "needs sudo" : "");
    }
    if (strcmp(folder, "/") && count < capacity) {
        out[count] = (LogPlace){.kind = LOG_FOLDER};
        snprintf(out[count++].name, sizeof out->name, "..");
    }
    const int first = count;
    DIR *directory = opendir(folder);
    *folder_there = directory != NULL;
    for (struct dirent *entry; directory && count < capacity && (entry = readdir(directory));) {
        LogPlace place = {.kind = LOG_FILE};
        char path[2048];
        struct stat about;
        if (entry->d_name[0] == '.' || strlen(entry->d_name) >= sizeof place.name) continue;
        snprintf(place.name, sizeof place.name, "%s", entry->d_name);
        if ((size_t)snprintf(path, sizeof path, "%s/%s", folder, entry->d_name) >= sizeof path || stat(path, &about)) continue;
        if (S_ISDIR(about.st_mode)) place.kind = LOG_FOLDER;
        else if (!S_ISREG(about.st_mode)) continue;
        place.closed = access(path, place.kind == LOG_FOLDER ? R_OK | X_OK : R_OK) != 0;
        place.size = (long long)about.st_size;
        place.changed = (long long)about.st_mtime;
        const double size = (double)place.size;
        if (place.closed) snprintf(place.about, sizeof place.about, "needs sudo");
        else if (place.kind == LOG_FILE) {
            if (size < 1024) snprintf(place.about, sizeof place.about, "%d B", (int)size);
            else if (size < 1024 * 1024) snprintf(place.about, sizeof place.about, "%.0f KB", size / 1024);
            else if (size < 1024.0 * 1024 * 1024) snprintf(place.about, sizeof place.about, "%.1f MB", size / 1024 / 1024);
            else snprintf(place.about, sizeof place.about, "%.1f GB", size / 1024 / 1024 / 1024);
        }
        out[count++] = place;
    }
    if (directory) closedir(directory);
    qsort(out + first, (size_t)(count - first), sizeof *out, order);
    return count;
}

/* An end of a pipe that is ours alone, and that a read never waits on. */
static void own(int end)
{
    (void)fcntl(end, F_SETFD, FD_CLOEXEC);
    (void)fcntl(end, F_SETFL, O_NONBLOCK);
}

bool log_start(LogStream *stream, int program)
{
    *stream = (LogStream){.program = program, .out = -1, .err = -1};
    if (program < 0 || program >= PROGRAMS) return false;
    int out[2], err[2];
    if (pipe(out)) { snprintf(stream->said, sizeof stream->said, "%s", strerror(errno)); return false; }
    if (pipe(err)) {
        snprintf(stream->said, sizeof stream->said, "%s", strerror(errno));
        close(out[0]); close(out[1]);
        return false;
    }
    own(out[0]);
    own(err[0]);
    /* Numbers of its own for its three channels, and none of ours. */
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&actions, out[1], STDOUT_FILENO);
    posix_spawn_file_actions_adddup2(&actions, err[1], STDERR_FILENO);
    if (out[1] > STDERR_FILENO) posix_spawn_file_actions_addclose(&actions, out[1]);
    if (err[1] > STDERR_FILENO) posix_spawn_file_actions_addclose(&actions, err[1]);
    char *arguments[sizeof programs->arguments / sizeof *programs->arguments + 1] = {0};
    for (size_t i = 0; i + 1 < sizeof arguments / sizeof *arguments && programs[program].arguments[i]; ++i) arguments[i] = (char *)(size_t)programs[program].arguments[i];
    pid_t pid = 0;
    const int failed = posix_spawnp(&pid, arguments[0], &actions, NULL, arguments, environ);
    posix_spawn_file_actions_destroy(&actions);
    close(out[1]);
    close(err[1]);
    if (failed) {
        snprintf(stream->said, sizeof stream->said, "%s: %s", arguments[0], strerror(failed));
        close(out[0]); close(err[0]);
        return false;
    }
    stream->open = true;
    stream->pid = pid;
    stream->out = out[0];
    stream->err = err[0];
    return true;
}

long log_take(LogStream *stream, char *out, size_t capacity)
{
    if (!stream->open) return -1;
    char block[512];
    for (ssize_t n; (n = read(stream->err, block, sizeof block)) > 0;) {
        const size_t had = strlen(stream->said), room = sizeof stream->said - 1 - had, took = (size_t)n < room ? (size_t)n : room;
        for (size_t i = 0; i < took; ++i) stream->said[had + i] = block[i] ? block[i] : ' ';
        stream->said[had + took] = 0;
    }
    const ssize_t n = read(stream->out, out, capacity);
    if (n > 0) return (long)n;
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return 0;
    return -1;
}

void log_stop(LogStream *stream)
{
    if (!stream->open) return;
    close(stream->out);
    close(stream->err);
    stream->open = false;
    int status;
    if (waitpid((pid_t)stream->pid, &status, WNOHANG) == 0) {
        (void)kill((pid_t)stream->pid, SIGTERM);
        /* It has half a second to go by itself. */
        for (int i = 0; i < 50 && waitpid((pid_t)stream->pid, &status, WNOHANG) == 0; ++i) {
            const struct timespec while_it_ends = {0, 10000000};
            if (i == 40) (void)kill((pid_t)stream->pid, SIGKILL);
            nanosleep(&while_it_ends, NULL);
        }
    }
}

bool log_wants_root(const LogStream *stream)
{
    static const char *const words[] = {"insufficient permissions", "not seeing messages", "ermission denied", "must be run as root", "NOT_PRIVILEGED", "not permitted"};
    for (size_t i = 0; i < sizeof words / sizeof *words; ++i) if (strstr(stream->said, words[i])) return true;
    return false;
}
#endif
