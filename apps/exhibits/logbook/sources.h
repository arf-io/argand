/* Logbook: where a log comes from. A file, a folder of files, or a program of the system that writes one: the journal
 * of Linux, the log and the security events of macOS. The program is started when somebody opens it, is asked to go on
 * as the log grows, and is ended with the room. Nothing is ever run as another user: what only root can read is said. */
#ifndef ARGAND_LOGBOOK_SOURCES_H
#define ARGAND_LOGBOOK_SOURCES_H

#include <stdbool.h>
#include <stddef.h>

typedef enum LogKind { LOG_PROGRAM, LOG_FOLDER, LOG_FILE } LogKind;
typedef struct LogPlace {
    LogKind kind;
    int program;                /* of LOG_PROGRAM */
    bool closed;                /* only root, or its owner, can read it */
    char name[96], about[24];
    long long changed, size;
} LogPlace;

/* What can be opened from a folder: the programs of this system, the folder above, the folders in it by name, and its
 * files, the newest first. Hidden ones are left out. folder_there is whether the folder itself could be read. */
int log_places(const char *folder, LogPlace *out, int capacity, bool *folder_there);

/* A program by the name it is asked for with ("journal", "kernel", "log", "eslogger"), or -1 where there is none. */
int log_program_named(const char *name);
const char *log_program_about(int program);

typedef struct LogStream {
    bool open;
    int program, out, err;
    long pid;
    char said[512];             /* the beginning of what it wrote to its error channel */
} LogStream;

/* Starts one. False when it could not be started, and said is why. */
bool log_start(LogStream *stream, int program);
/* What has come since the last look: its length, 0 when nothing has, -1 when the program has ended. Never waits. */
long log_take(LogStream *stream, char *out, size_t capacity);
void log_stop(LogStream *stream);
/* Whether what it said is that this user may not see all of it. */
bool log_wants_root(const LogStream *stream);

#endif
