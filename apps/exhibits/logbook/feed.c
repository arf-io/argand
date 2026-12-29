/* Logbook: the feed. A log, read as it grows: how many lines a moment and
 * how bad, what repeats, and the lines themselves, narrowed by level, by
 * what is typed, or to one thing that repeats.
 *
 * On a web page the log is the console of the page the visitor is on:
 * site/src/js/console.mjs listens to it and keeps the newest lines as the
 * file /console/page.log. In a terminal it is what ARGAND_LOG names, a
 * file, a folder or a log of the system, or the first of a few logs a machine
 * lets everybody read. Ctrl+o lists what can be opened (sources.h): the
 * system's own logs, and the folders and files from /var/log on. Nothing is
 * made up: with no log to read the room says so. Nothing read here is
 * written or sent anywhere. */
#include "exhibit_embed.h"
#include "sources.h"

#include <argand/json.h>

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#define PAGE_LOG "/console/page.log"

enum {
    ENTRIES = 2000, LINE = 240, TAIL = 512 << 10,       /* kept of a log: its newest lines, from its last half megabyte */
    GROUPS = 1024, SHOWN_GROUPS = 24, BUCKETS = 240, TEXT = 96 << 10, SPANS = 96 << 10, MAX_ACKS = 64,
    LOOK_US = ARGAND_FRAME_US, CARRY = 128 << 10, PLACES = 1024,
};

enum { DEBUG, LOG, INFO, WARN, ERROR, LEVELS };
static const char *const level_names[LEVELS] = {"debug", "log", "info", "warn", "error"};
static const char *const level_colors[LEVELS] = {"#6884a3", "#b9cde2", "#6fa8dc", "#e0c27c", "#e2808f"};

/* Frost Signal. */
#define DIM "#6884a3"
#define TEXT_INK "#b9cde2"
#define BRIGHT "#f0f6fc"

typedef struct Entry {
    double at;              /* seconds; negative when the line has no time */
    char clock[16], source[26], text[LINE];
    uint32_t group;         /* a hash of the text with its numbers taken out */
    uint8_t level;
} Entry;

typedef struct Group { uint32_t hash; int count, newest; uint8_t level; } Group;

typedef struct Room {
    Entry *entries;         /* a ring: entry n is entries[n % ENTRIES], first <= n < count */
    uint64_t first, count;
    char path[512], *carry;
    size_t carried;
    LogStream stream;       /* the program that writes the log, when it is one */
    bool program, ended;
    LogPlace *places;       /* what can be opened, while that is being chosen */
    int places_count, place, place_first;
    int place_first_row;
    bool choosing, asked, folder_there;
    char folder[512], name[96], why[200];
    bool page, cut;         /* the page's console; the rest of a cut line is being passed over */
    bool page_only;         /* a page shows this: there is nothing else to open */
    long long size;         /* bytes of the file read so far */
    unsigned long long sequence;
    double now;             /* the log's own clock, when it has one */
    int level;              /* 0 is every level, then error, warn, info, log, debug */
    char typed[64];
    uint32_t only;          /* the one group shown, or 0 */
    uint32_t listed[SHOWN_GROUPS];
    int listed_count, levels_shown;
    long back;              /* matching lines scrolled back from the newest */
    bool changed, looked, focused;
    ArgandCellSize laid;
    ArgandTimeUs last_look, last_scene;
    uint64_t last_intent;
    char *text, *spans;
    ArgandJsonWriter *writer;
} Room;

/* ---- reading a line ------------------------------------------------------ */

static bool word(const char *text, const char *name)
{
    const size_t n = strlen(name);
    for (const char *p = text; *p; ++p) {
        size_t i = 0;
        while (i < n && tolower((unsigned char)p[i]) == name[i]) ++i;
        if (i == n && (p == text || !isalpha((unsigned char)p[-1]))) return true;
    }
    return false;
}

static int level_of(const char *text)
{
    static const char *const bad[] = {"error", "fail", "fatal", "panic", "exception", "critical"};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) if (word(text, bad[i])) return ERROR;
    if (word(text, "warn")) return WARN;
    if (word(text, "debug") || word(text, "trace")) return DEBUG;
    return INFO;
}

/* The level a word of its own states, as in "[error]" or "warning:", or -1. */
static int level_named(const char *name)
{
    static const struct { const char *name; uint8_t level; } words[] = {
        {"error", ERROR}, {"err", ERROR}, {"fatal", ERROR}, {"critical", ERROR}, {"panic", ERROR}, {"warning", WARN}, {"warn", WARN},
        {"info", INFO}, {"notice", LOG}, {"log", LOG}, {"debug", DEBUG}, {"trace", DEBUG}};
    for (size_t i = 0; i < sizeof words / sizeof *words; ++i) {
        size_t n = 0;
        while (words[i].name[n] && tolower((unsigned char)name[n]) == words[i].name[n]) ++n;
        if (!words[i].name[n] && !name[n]) return words[i].level;
    }
    return -1;
}

/* Days from 1970-01-01 of a civil date. */
static long long days(int y, int m, int d)
{
    y -= m <= 2;
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const int yoe = (int)(y - era * 400), doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

/* "2026-12-11T21:39:01", with a space for the T, at most a bracket in front. Returns what follows it and its zone. */
static const char *time_of(const char *text, Entry *entry)
{
    int y, mo, d, h, mi, used = 0;
    unsigned s = 0;
    const char *p = text + (*text == '[');
    if (sscanf(p, "%4d-%2d-%2d%*1[T ]%2d:%2d%n", &y, &mo, &d, &h, &mi, &used) != 5 || !used ||
        y < 1970 || mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59) return text;
    p += used;
    if (*p == ':' && sscanf(p, ":%2u%n", &s, &used) == 1) p += used;
    entry->at = (double)(days(y, mo, d) * 86400 + h * 3600 + mi * 60 + s % 61);
    snprintf(entry->clock, sizeof entry->clock, "%02u:%02u:%02u", (unsigned)h % 24, (unsigned)mi % 60, s % 61);
    while (*p && (isdigit((unsigned char)*p) || strchr(".,:+-Z]", *p))) ++p;
    while (*p == ' ') ++p;
    return p;
}

/* A copy of one line as the screen takes it: printing characters, whole UTF-8 sequences and nothing else. */
static void clean(char *out, size_t capacity, const char *text, size_t length)
{
    size_t n = 0;
    for (size_t i = 0; i < length && n + 5 < capacity;) {
        const unsigned char c = (unsigned char)text[i];
        const int more = c < 0x80 ? 0 : c >= 0xc2 && c < 0xe0 ? 1 : c >= 0xe0 && c < 0xf0 ? 2 : c >= 0xf0 && c < 0xf5 ? 3 : -1;
        bool whole = more >= 0 && i + (size_t)(more > 0 ? more : 0) < length;
        for (int k = 1; whole && k <= more; ++k) whole = ((unsigned char)text[i + (size_t)k] & 0xc0) == 0x80;
        if (whole && more == 1 && c == 0xc2 && (unsigned char)text[i + 1] < 0xa0) whole = false;        /* C1 controls */
        if (whole && more == 2 && ((c == 0xe0 && (unsigned char)text[i + 1] < 0xa0) || (c == 0xed && (unsigned char)text[i + 1] >= 0xa0))) whole = false;
        if (whole && more == 3 && ((c == 0xf0 && (unsigned char)text[i + 1] < 0x90) || (c == 0xf4 && (unsigned char)text[i + 1] >= 0x90))) whole = false;
        if (!whole) { out[n++] = '?'; ++i; continue; }
        if (more == 0) out[n++] = c < 32 || c == 127 ? ' ' : (char)c;
        else { memcpy(out + n, text + i, (size_t)more + 1); n += (size_t)more + 1; }
        i += (size_t)more + 1;
    }
    out[n] = 0;
}

static uint32_t group_of(const char *text)
{
    uint32_t h = 2166136261u;
    for (const char *p = text; *p; ++p) {
        const bool digit = isdigit((unsigned char)*p) != 0;
        if (digit && p > text && isdigit((unsigned char)p[-1])) continue;
        h = (h ^ (digit ? '#' : (unsigned char)*p)) * 16777619u;
    }
    return h ? h : 1;
}

static void keep(Room *room, const Entry *entry)
{
    room->entries[room->count % ENTRIES] = *entry;
    ++room->count;
    if (room->count - room->first > ENTRIES) room->first = room->count - ENTRIES;
    if (entry->at > room->now) room->now = entry->at;
    if (room->back) ++room->back;       /* someone reading back stays where they are */
    room->changed = true;
}

/* The time on this machine's clock, counted as the times in a file are. */
static double here(time_t at)
{
    struct tm t;
    if (!localtime_r(&at, &t)) return (double)at;
    return (double)(days(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday) * 86400 + t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec % 61);
}

static bool field_text(const ArgandJson *json, uint32_t object, const char *key, char *out, size_t capacity)
{
    const uint32_t value = argand_json_field(json, object, key);
    const ArgandJsonToken *token = value == ARGAND_JSON_NONE ? NULL : argand_json_token(json, value);
    out[0] = 0;
    if (!token) return false;
    if (token->type == ARGAND_JSON_STRING) return argand_json_string(json, value, out, capacity, NULL) == ARGAND_RESULT_OK;
    if (token->type != ARGAND_JSON_ARRAY) return false;
    /* The journal writes a message that is not UTF-8 as a list of its bytes. */
    size_t n = 0;
    for (uint32_t i = argand_json_first(json, value); i != ARGAND_JSON_NONE && n + 1 < capacity; i = argand_json_after(json, value, i)) {
        const double byte = argand_json_token(json, i)->type == ARGAND_JSON_NUMBER ? argand_json_token(json, i)->number : '?';
        out[n++] = byte >= 1 && byte < 256 ? (char)(unsigned char)byte : ' ';
    }
    out[n] = 0;
    return n > 0;
}

static const char *last_part(const char *path) { const char *slash = strrchr(path, '/'); return slash ? slash + 1 : path; }

/* A line that is one JSON object, as the journal (--output=json) writes it, and the log (--style ndjson) and eslogger of
 * macOS. False when it is none of the three. */
static bool take_record(Room *room, const char *line, size_t length)
{
    static char text[CARRY], small[1024];
    if (!length || line[0] != '{') return false;
    ArgandJson *json = NULL;
    const ArgandJsonLimits limits = {.bytes = CARRY, .tokens = 8192, .depth = 32};
    if (argand_json_parse(NULL, (ArgandByteView){line, length}, &limits, &json, NULL) != ARGAND_RESULT_OK) return false;
    Entry entry = {.at = -1, .level = INFO};
    bool known = true;
    if (argand_json_field(json, 0, "__REALTIME_TIMESTAMP") != ARGAND_JSON_NONE) {
        if (field_text(json, 0, "__REALTIME_TIMESTAMP", small, sizeof small)) {
            const time_t at = (time_t)(strtoll(small, NULL, 10) / 1000000);
            struct tm t;
            entry.at = here(at);
            if (localtime_r(&at, &t)) snprintf(entry.clock, sizeof entry.clock, "%02d:%02d:%02d", t.tm_hour % 24, t.tm_min % 60, t.tm_sec % 61);
        }
        if (field_text(json, 0, "PRIORITY", small, sizeof small)) {
            const int priority = atoi(small);
            entry.level = priority <= 3 ? ERROR : priority == 4 ? WARN : priority <= 6 ? INFO : DEBUG;
        }
        if (field_text(json, 0, "SYSLOG_IDENTIFIER", small, sizeof small) || field_text(json, 0, "_COMM", small, sizeof small)) clean(entry.source, sizeof entry.source, small, strlen(small));
        if (!field_text(json, 0, "MESSAGE", text, sizeof text)) snprintf(text, sizeof text, "(a message too long for a line)");
    } else if (argand_json_field(json, 0, "eventMessage") != ARGAND_JSON_NONE) {
        static const struct { const char *name; uint8_t level; } types[] = {{"Default", LOG}, {"Info", INFO}, {"Debug", DEBUG}, {"Error", ERROR}, {"Fault", ERROR}};
        if (field_text(json, 0, "timestamp", small, sizeof small)) (void)time_of(small, &entry);
        if (field_text(json, 0, "messageType", small, sizeof small))
            for (size_t i = 0; i < sizeof types / sizeof *types; ++i) if (!strcmp(types[i].name, small)) entry.level = types[i].level;
        if (field_text(json, 0, "processImagePath", small, sizeof small)) clean(entry.source, sizeof entry.source, last_part(small), strlen(last_part(small)));
        (void)field_text(json, 0, "eventMessage", text, sizeof text);
    } else if (argand_json_field(json, 0, "event") != ARGAND_JSON_NONE && argand_json_field(json, 0, "process") != ARGAND_JSON_NONE) {
        const uint32_t event = argand_json_field(json, 0, "event"), process = argand_json_field(json, 0, "process");
        if (field_text(json, 0, "time", small, sizeof small)) {
            /* In universal time, so it is moved to this machine's. */
            (void)time_of(small, &entry);
            if (entry.at >= 0) {
                const time_t at = (time_t)entry.at;
                struct tm t;
                entry.at = here(at);
                if (localtime_r(&at, &t)) snprintf(entry.clock, sizeof entry.clock, "%02d:%02d:%02d", t.tm_hour % 24, t.tm_min % 60, t.tm_sec % 61);
            }
        }
        if (field_text(json, argand_json_field(json, process, "executable"), "path", small, sizeof small)) clean(entry.source, sizeof entry.source, last_part(small), strlen(last_part(small)));
        /* The name of what happened, and for a program that was started which one. */
        const uint32_t name = argand_json_first(json, event);
        if (name == ARGAND_JSON_NONE || argand_json_string(json, name, small, sizeof small, NULL) != ARGAND_RESULT_OK) small[0] = 0;
        const uint32_t target = argand_json_field(json, argand_json_field(json, event, "exec"), "target");
        char path[1024];
        snprintf(text, sizeof text, "%s%s%s", small, field_text(json, argand_json_field(json, target, "executable"), "path", path, sizeof path) ? " " : "", path);
        entry.level = LOG;
    } else known = false;
    argand_json_destroy(json);
    if (!known) return false;
    const char *p = text;
    while (*p == ' ' || *p == '\n' || *p == '\t') ++p;
    if (!*p) return true;
    clean(entry.text, sizeof entry.text, p, strlen(p));
    entry.group = group_of(entry.text);
    keep(room, &entry);
    return true;
}

/* A line of a file: perhaps a time, perhaps a source in brackets or before a colon, and what it says. */
static void take_line(Room *room, const char *line, size_t length)
{
    if (take_record(room, line, length)) return;
    /* What a program writes is whole records, so this is one longer than is kept of a line. */
    if (room->program && line[0] == '{') { line = "(an entry too long to read)"; length = strlen(line); }
    char text[1024];
    clean(text, sizeof text, line, length);
    Entry entry = {.at = -1};
    const char *p = time_of(text, &entry);
    while (*p == ' ') ++p;
    if (!*p) return;
    /* What stands in front is who says it, or how bad it is, or both. */
    int stated = -1;
    for (int front = 0; front < 2; ++front) {
        const char *rest = p;
        const char *end = *p == '[' ? strchr(p, ']') : NULL;
        if (end && end - p > 1 && end - p < (long)sizeof entry.source) {
            snprintf(entry.source, sizeof entry.source, "%.*s", (int)(end - p - 1), p + 1);
            rest = end + 1 + (end[1] == ':');
        } else {
            const size_t n = strcspn(p, " :");
            if (n && n < sizeof entry.source - 1 && p[n] == ':' && p[n + 1] == ' ') {
                snprintf(entry.source, sizeof entry.source, "%.*s", (int)n, p);
                rest = p + n + 2;
            }
        }
        while (*rest == ' ') ++rest;
        if (!*rest) entry.source[0] = 0;
        if (rest == p || !*rest) break;
        p = rest;
        const int level = stated < 0 ? level_named(entry.source) : -1;
        if (level < 0) break;
        stated = level;
        entry.source[0] = 0;
    }
    entry.level = (uint8_t)(stated < 0 ? level_of(p) : stated);
    clean(entry.text, sizeof entry.text, p, strlen(p));
    entry.group = group_of(entry.text);
    keep(room, &entry);
}

/* A line of the page's console: sequence, milliseconds, clock, level, source and text, with tabs between. */
static void take_page_line(Room *room, char *line)
{
    char *part[6];
    for (int i = 0; i < 6; ++i) {
        part[i] = line;
        char *tab = i < 5 ? strchr(line, '\t') : NULL;
        if (i < 5 && !tab) return;
        if (tab) { *tab = 0; line = tab + 1; }
    }
    const unsigned long long sequence = strtoull(part[0], NULL, 10);
    if (sequence <= room->sequence) return;
    room->sequence = sequence;
    Entry entry = {.at = strtod(part[1], NULL) / 1000, .level = LOG};
    for (int i = 0; i < LEVELS; ++i) if (!strcmp(part[3], level_names[i])) entry.level = (uint8_t)i;
    clean(entry.clock, sizeof entry.clock, part[2], strlen(part[2]));
    clean(entry.source, sizeof entry.source, part[4], strlen(part[4]));
    clean(entry.text, sizeof entry.text, part[5], strlen(part[5]));
    entry.group = group_of(entry.text);
    keep(room, &entry);
}

/* ---- the log ------------------------------------------------------------- */

static bool readable(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file) fclose(file);
    return file != NULL;
}

/* What a log that is opened starts from: nothing of the one before it. */
static void forget(Room *room)
{
    log_stop(&room->stream);
    room->first = room->count = 0;
    room->sequence = 0;
    room->size = 0;
    room->carried = 0;
    room->now = 0;
    room->back = 0;
    room->level = 0;
    room->only = 0;
    room->listed_count = 0;
    room->typed[0] = room->path[0] = room->why[0] = 0;
    room->program = room->ended = room->page = room->cut = false;
    room->looked = false;
    room->changed = true;
}

static void open_program(Room *room, int program)
{
    forget(room);
    snprintf(room->path, sizeof room->path, "%s", log_program_about(program));
    room->program = true;
    if (!log_start(&room->stream, program)) room->ended = true;
}

/* What can be opened from a folder, with the place of that name chosen; "" is the newest file of it, and NULL the first
 * line, where the system's own logs stand. */
static void list_folder(Room *room, const char *folder, const char *chosen)
{
    char at[sizeof room->folder], *whole = realpath(folder, NULL);
    snprintf(at, sizeof at, "%s", whole && strlen(whole) < sizeof at ? whole : folder);
    free(whole);
    memcpy(room->folder, at, sizeof at);
    room->places_count = log_places(room->folder, room->places, PLACES, &room->folder_there);
    room->place = room->place_first = 0;
    for (int i = room->places_count - 1; chosen && i >= 0; --i) {
        const LogPlace *place = &room->places[i];
        if (chosen[0] ? place->kind != LOG_PROGRAM && !strcmp(place->name, chosen) : place->kind == LOG_FILE) room->place = i;
    }
    room->name[0] = room->why[0] = 0;
    room->choosing = room->asked = room->changed = true;
}

static bool is_folder(const char *path)
{
    struct stat about;
    return !stat(path, &about) && S_ISDIR(about.st_mode);
}

/* Opens a file, unless it cannot be read or holds something other than text, which is said. */
static bool open_file(Room *room, const char *path)
{
    char head[512];
    FILE *file = fopen(path, "rb");
    if (!file) {
        snprintf(room->why, sizeof room->why, errno == EACCES || errno == EPERM ? "Only root can read %s. Start this program with sudo to open it." : "%s cannot be read.", last_part(path));
        return false;
    }
    const size_t n = fread(head, 1, sizeof head, file);
    fclose(file);
    for (size_t i = 0; i < n; ++i)
        if ((unsigned char)head[i] < 9 || (i == 0 && (unsigned char)head[0] == 0x1f)) {
            snprintf(room->why, sizeof room->why, "%s is not a text file.", last_part(path));
            return false;
        }
    forget(room);
    room->page = n >= 9 && !strncmp(head, "#console ", 9);
    snprintf(room->path, sizeof room->path, "%s", path);
    return true;
}

/* Lists the folder of the log that is open, or where logs are kept. */
static void choose_log(Room *room)
{
    char folder[sizeof room->path];
    snprintf(folder, sizeof folder, "%s", room->path);
    char *slash = strrchr(folder, '/');
    if (!room->program && slash) {
        const char *file = last_part(room->path);
        slash[slash == folder] = 0;
        list_folder(room, folder, file);
    } else if (room->folder[0]) list_folder(room, room->folder, NULL);
    else list_folder(room, is_folder("/var/log") ? "/var/log" : ".", NULL);
    if (!room->places_count && !room->folder_there) room->choosing = false;
}

static bool contains(const char *text, const char *part)
{
    const size_t n = strlen(part);
    for (const char *p = text; ; ++p) {
        size_t i = 0;
        while (i < n && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)part[i])) ++i;
        if (i == n) return true;
        if (!*p) return false;
    }
}

/* A path that is typed, whole: nothing in the folder is meant. */
static bool path_typed(const Room *room) { return room->name[0] == '/' || room->name[0] == '~'; }

/* The places that match what is typed: the nth of them, or NULL, and how many there are. */
static const LogPlace *place_at(const Room *room, int nth, int *count)
{
    const LogPlace *found = NULL;
    int n = 0;
    for (int i = 0; i < room->places_count && !path_typed(room); ++i) {
        if (!contains(room->places[i].name, room->name)) continue;
        if (n++ == nth) found = &room->places[i];
    }
    if (count) *count = n;
    return found;
}

static void open_place(Room *room, const LogPlace *place)
{
    char path[sizeof room->folder + sizeof room->name + 2];
    room->changed = true;
    room->why[0] = 0;
    if (path_typed(room)) {
        const char *home = getenv("HOME");
        if (room->name[0] == '~' && home) snprintf(path, sizeof path, "%s%s", home, room->name + 1);
        else snprintf(path, sizeof path, "%s", room->name);
        if (is_folder(path)) list_folder(room, path, "");
        else if (open_file(room, path)) room->choosing = false;
        return;
    }
    if (!place) return;
    if (place->kind == LOG_PROGRAM) {
        if (place->closed) { snprintf(room->why, sizeof room->why, "Only root can run %s. Start this program with sudo to open it.", place->name); return; }
        open_program(room, place->program);
        room->choosing = false;
        return;
    }
    char from[sizeof place->name] = "";
    if (place->kind == LOG_FOLDER && !strcmp(place->name, "..")) {
        snprintf(path, sizeof path, "%s", room->folder);
        snprintf(from, sizeof from, "%s", last_part(path));
        char *slash = strrchr(path, '/');
        if (slash) slash[slash == path] = 0;
    } else snprintf(path, sizeof path, "%s/%s", strcmp(room->folder, "/") ? room->folder : "", place->name);
    if (place->kind == LOG_FILE) { if (open_file(room, path)) room->choosing = false; }
    else if (place->closed) snprintf(room->why, sizeof room->why, "Only root can look into %s. Start this program with sudo to open it.", place->name);
    else list_folder(room, path, from);
}

static void find_log(Room *room)
{
    static const char *const everybody[] = {"/var/log/pacman.log", "/var/log/dpkg.log", "/var/log/dnf.log", "/var/log/install.log"};
    const char *named = argand_kit_setting("LOG");
    if (named) {
        /* A file, a page's console kept in one, a folder to choose from, or one of the system's logs. */
        const int program = log_program_named(named);
        room->asked = true;
        if (program >= 0) open_program(room, program);
        else if (is_folder(named)) list_folder(room, named, "");
        else if (!open_file(room, named)) snprintf(room->path, sizeof room->path, "%s", named);
        return;
    }
    if (readable(PAGE_LOG)) { room->page = room->page_only = true; snprintf(room->path, sizeof room->path, PAGE_LOG); return; }
    if (getenv("ARGAND_KIT_ANONYMOUS")) return;  /* pictures that are shared show nobody's machine */
    for (size_t i = 0; i < sizeof everybody / sizeof *everybody && !room->path[0]; ++i)
        if (readable(everybody[i])) snprintf(room->path, sizeof room->path, "%s", everybody[i]);
}

static void read_page(Room *room)
{
    FILE *file = fopen(room->path, "rb");
    if (!file) return;
    static char line[4096];
    unsigned long long newest = 0;
    double seconds = 0;
    if (fgets(line, sizeof line, file) && sscanf(line, "#console %llu %lf", &newest, &seconds) == 2) {
        if (seconds > room->now) room->now = seconds;
        if (newest != room->sequence)
            while (fgets(line, sizeof line, file)) {
                line[strcspn(line, "\n")] = 0;
                take_page_line(room, line);
            }
    }
    fclose(file);
}

/* Some more of a log: the lines that end in it, and the beginning of one that does not. */
static void take_block(Room *room, const char *block, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        if (block[i] == '\n') {
            if (!room->cut && room->carried) take_line(room, room->carry, room->carried);
            room->carried = 0;
            room->cut = false;
        } else if (room->carried < CARRY) room->carry[room->carried++] = block[i];
    }
}

/* What the program has written since the last look. */
static void read_program(Room *room, ArgandTimeUs now)
{
    static char block[32 << 10];
    long n = 0;
    size_t taken = 0;
    while (taken < TAIL && (n = log_take(&room->stream, block, sizeof block)) > 0) {
        take_block(room, block, (size_t)n);
        taken += (size_t)n;
    }
    if (n < 0 && !room->ended) room->ended = room->changed = true;
    if (taken >= sizeof block) room->last_look = now - LOOK_US;     /* there is more */
    /* The chart goes on when the log is quiet. */
    const double clock = here(time(NULL));
    if (!room->ended && clock > room->now) { room->now = clock; room->changed = true; }
}

/* What a file has gained since the last look; a file that shrank is a new one. */
static void read_file(Room *room)
{
    struct stat about;
    if (stat(room->path, &about) || (long long)about.st_size == room->size) return;
    FILE *file = fopen(room->path, "rb");
    if (!file) return;
    if ((long long)about.st_size < room->size) { room->size = 0; room->carried = 0; }
    if (about.st_size - room->size > TAIL) { room->size = about.st_size - TAIL; room->carried = 0; room->cut = true; }
    if (!fseek(file, (long)room->size, SEEK_SET)) {
        static char block[16 << 10];
        size_t n;
        while ((n = fread(block, 1, sizeof block, file)) > 0) {
            room->size += (long long)n;
            take_block(room, block, n);
        }
    }
    fclose(file);
}

/* ---- what is shown ------------------------------------------------------- */

static bool matches(const Room *room, const Entry *entry)
{
    static const int order[6] = {-1, ERROR, WARN, INFO, LOG, DEBUG};
    if (room->level && entry->level != order[room->level]) return false;
    if (room->only && entry->group != room->only) return false;
    return contains(entry->text, room->typed) || contains(entry->source, room->typed);
}

/* Text being made, with the spans that colour it: `at` counts the bytes the scene will see. */
typedef struct Line { Room *room; int t, s, at; } Line;

static void put(Line *line, const char *text, int columns, const char *color)
{
    Room *room = line->room;
    int wide = 0, bytes = 0;
    const int begin = line->at;
    for (const char *p = text; *p && wide < columns && line->t < TEXT - 16; ) {
        int n = 1;
        while (((unsigned char)p[n] & 0xc0) == 0x80) ++n;
        if (*p == '"' || *p == '\\') room->text[line->t++] = '\\';
        memcpy(room->text + line->t, p, (size_t)n);
        line->t += n; bytes += n; p += n; ++wide;
    }
    for (; wide < columns && line->t < TEXT - 16; ++wide, ++bytes) room->text[line->t++] = ' ';
    room->text[line->t] = 0;
    line->at += bytes;
    if (color && bytes && line->s < SPANS - 96)
        line->s += snprintf(room->spans + line->s, (size_t)(SPANS - line->s), "%s{\"begin\":%d,\"end\":%d,\"foreground\":\"%s\"}",
                            line->s ? "," : "", begin, line->at, color);
}

static void end_line(Line *line)
{
    line->t += snprintf(line->room->text + line->t, (size_t)(TEXT - line->t), "\\n");
    ++line->at;
}

static Line start_line(Room *room) { room->text[0] = room->spans[0] = 0; return (Line){room, 0, 0, 0}; }

typedef struct Layout { int left, lines_columns, lines_rows, chart_rows, body_rows, chart_columns; } Layout;

static Layout layout_of(ArgandCellSize size)
{
    Layout l;
    l.left = size.columns >= 100 ? 36 : 26;
    l.chart_rows = size.rows >= 30 ? 9 : 5;
    l.body_rows = (int)size.rows - 6 - l.chart_rows;
    if (l.body_rows < 3) l.body_rows = 3;
    l.lines_columns = (int)size.columns - 4 - l.left - 2 - 4;
    if (l.lines_columns < 20) l.lines_columns = 20;
    l.lines_rows = l.body_rows - 2;
    l.chart_columns = (int)size.columns - 8;
    if (l.chart_columns > BUCKETS) l.chart_columns = BUCKETS;
    if (l.chart_columns < 8) l.chart_columns = 8;
    return l;
}

/* Words over as many lines as they need. */
static int put_words(Line *line, const char *words, int columns, const char *color, int rows)
{
    int used = 0;
    while (*words && used < rows) {
        int n = (int)strlen(words);
        if (n > columns) { n = columns; while (n > 1 && words[n] != ' ') --n; if (n == 1) n = columns; }
        char part[256];
        snprintf(part, sizeof part, "%.*s", n, words);
        put(line, part, columns, color);
        end_line(line);
        words += n;
        while (*words == ' ') ++words;
        ++used;
    }
    return used;
}

/* A path in so many columns: of a long one its end, where the name is. */
static void put_path(Line *line, const char *path, int columns, const char *color)
{
    int wide = 0;
    for (const char *p = path; *p; ++p) wide += ((unsigned char)*p & 0xc0) != 0x80;
    if (wide > columns && columns > 1) {
        for (int over = wide - columns + 1; over > 0; --over) do ++path; while (((unsigned char)*path & 0xc0) == 0x80);
        put(line, "\xe2\x80\xa6", 1, color);
        wide = --columns;
    }
    put(line, path, wide < columns ? wide : columns, color);
}

/* Where the list of places begins, under what is said of one that could not be opened. */
static int places_rows(const Room *room, Layout l) { return l.lines_rows - room->place_first_row > 1 ? l.lines_rows - room->place_first_row : 1; }

static void show_places(Exhibit *exhibit, Room *room, Layout l)
{
    Line line = start_line(room);
    int count;
    room->place_first_row = room->why[0] ? put_words(&line, room->why, l.lines_columns, level_colors[WARN], 4) : 0;
    const int rows = places_rows(room, l);
    (void)place_at(room, 0, &count);
    if (room->place >= count) room->place = count - 1;
    if (room->place < 0) room->place = 0;
    if (room->place < room->place_first) room->place_first = room->place;
    if (room->place >= room->place_first + rows) room->place_first = room->place - rows + 1;
    if (room->place_first > count - rows) room->place_first = count > rows ? count - rows : 0;
    if (path_typed(room)) put(&line, "Enter opens this path.", l.lines_columns, DIM);
    else if (!count) put(&line, room->folder_there ? "Nothing here has that in its name." : "This folder cannot be read.", l.lines_columns, DIM);
    for (int i = room->place_first; i < count && i < room->place_first + rows; ++i) {
        const LogPlace *place = place_at(room, i, NULL);
        const bool on = i == room->place;
        char name[sizeof place->name + 2];
        snprintf(name, sizeof name, "%s%s", place->name, place->kind == LOG_FOLDER && strcmp(place->name, "..") ? "/" : "");
        char shown[sizeof name];
        clean(shown, sizeof shown, name, strlen(name));
        if (i != room->place_first) end_line(&line);
        put(&line, on ? "\xe2\x96\xb8" : "", 2, BRIGHT);
        put(&line, shown, l.lines_columns - 14, on ? BRIGHT : place->closed ? DIM : place->kind == LOG_PROGRAM ? level_colors[INFO] : TEXT_INK);
        put(&line, "", 1, NULL);
        put(&line, place->about, 11, place->closed ? level_colors[WARN] : DIM);
    }
    exhibit_command(exhibit, "{\"op\":\"text-effect\",\"id\":\"lines\",\"text\":\"%s\",\"spans\":[%s]}", room->text, room->spans);
    line = start_line(room);
    char folder[sizeof room->folder];
    clean(folder, sizeof folder, room->folder, strlen(room->folder));
    put_path(&line, folder, l.lines_columns - 16, NULL);
    exhibit_command(exhibit, "{\"op\":\"panel\",\"id\":\"lines-panel\",\"title\":{\"text\":\" OPEN A LOG  %s \",\"style\":{\"foreground\":\"%s\"}}}", room->text, DIM);
}

static void show_lines(Exhibit *exhibit, Room *room, Layout l)
{
    /* From the newest back: count what matches, and remember the page of it that is shown. */
    static uint64_t picked[256];
    const int rows = l.lines_rows < 256 ? l.lines_rows : 256;
    long matching = 0;
    for (uint64_t n = room->count; n > room->first; --n) if (matches(room, &room->entries[(n - 1) % ENTRIES])) ++matching;
    if (room->back > matching - rows) room->back = matching - rows;
    if (room->back < 0) room->back = 0;
    int taken = 0;
    long seen = 0;
    for (uint64_t n = room->count; n > room->first && taken < rows; --n) {
        if (!matches(room, &room->entries[(n - 1) % ENTRIES])) continue;
        if (seen++ >= room->back) picked[taken++] = n - 1;
    }
    Line line = start_line(room);
    const bool wide = l.lines_columns >= 60;
    if (!taken) {
        const char *say[4] = {"Nothing matches.", "Backspace widens the search, \xe2\x86\x90 \xe2\x86\x92 change the level.", "", ""};
        if (room->count == room->first) {
            say[0] = room->page ? "This page's console has said nothing yet." : room->path[0] ? "This log is empty, or cannot be read." : "There is no log to read here.";
            say[1] = room->page ? "Open your browser's console and type" : "Name one and open the room again:";
            say[2] = room->page ? "  console.log('hello')" : "  ARGAND_LOG=/path/to/a.log";
            if (room->program) {
                static char said[160];
                const char *from = room->stream.said;
                while (*from == ' ' || *from == '\n') ++from;
                clean(said, sizeof said, from, strcspn(from, "\n"));
                say[0] = room->ended ? "It ended without writing a line." : "It has written nothing yet.";
                say[1] = said;
                say[2] = log_wants_root(&room->stream) ? "Start this program with sudo to read it." : "";
            } else if (!room->page) {
                say[1] = "Ctrl+o opens another one.";
                say[2] = "";
            }
        }
        for (int i = 0; i < 4 && i < rows; ++i) { if (i) end_line(&line); put(&line, say[i], l.lines_columns, i == 2 ? BRIGHT : DIM); }
    }
    for (int i = taken - 1; i >= 0; --i) {
        const Entry *e = &room->entries[picked[i] % ENTRIES];
        int left = l.lines_columns;
        if (i != taken - 1) end_line(&line);
        put(&line, e->clock, 9, DIM); left -= 9;
        put(&line, level_names[e->level], 6, level_colors[e->level]); left -= 6;
        if (wide) { put(&line, e->source, 13, DIM); put(&line, "", 1, NULL); left -= 14; }
        put(&line, e->text, left, e->level >= WARN ? level_colors[e->level] : TEXT_INK);
    }
    exhibit_command(exhibit, "{\"op\":\"text-effect\",\"id\":\"lines\",\"text\":\"%s\",\"spans\":[%s]}", room->text, room->spans);
    char title[96];
    if (room->back) snprintf(title, sizeof title, " %ld LINES  %ld BACK ", matching, room->back);
    else snprintf(title, sizeof title, " %ld LINES ", matching);
    exhibit_command(exhibit, "{\"op\":\"panel\",\"id\":\"lines-panel\",\"title\":{\"text\":\"%s\",\"style\":{\"foreground\":\"%s\"}}}", title, DIM);
}

static int most(const void *a, const void *b)
{
    const Group *x = a, *y = b;
    return x->count != y->count ? (x->count < y->count ? 1 : -1) : (x->newest < y->newest) - (x->newest > y->newest);
}

/* The levels with their counts, and what is said more than once, most often first. */
static void show_counts(Exhibit *exhibit, Room *room, Layout l)
{
    static Group groups[GROUPS];
    int counts[LEVELS] = {0};
    memset(groups, 0, sizeof groups);
    for (uint64_t n = room->first; n < room->count; ++n) {
        const Entry *e = &room->entries[n % ENTRIES];
        ++counts[e->level];
        for (uint32_t probe = 0; probe < 64; ++probe) {
            Group *g = &groups[(e->group + probe) % GROUPS];
            if (g->hash && g->hash != e->group) continue;
            g->hash = e->group;
            ++g->count;
            g->newest = (int)(n - room->first);
            g->level = e->level;
            break;
        }
    }
    const int total = (int)(room->count - room->first);
    const int columns = l.left - 6;
    exhibit_command(exhibit,
        "{\"op\":\"choice\",\"id\":\"levels\",\"selected\":%d,\"entries\":[{\"label\":\"%-*s%6d\"},{\"label\":\"%-*s%6d\"},{\"label\":\"%-*s%6d\"},"
        "{\"label\":\"%-*s%6d\"},{\"label\":\"%-*s%6d\"},{\"label\":\"%-*s%6d\"}]}", room->level,
        columns - 6, "every line", total, columns - 6, "error", counts[ERROR], columns - 6, "warn", counts[WARN],
        columns - 6, "info", counts[INFO], columns - 6, "log", counts[LOG], columns - 6, "debug", counts[DEBUG]);
    room->levels_shown = room->level;
    qsort(groups, GROUPS, sizeof *groups, most);
    int n = snprintf(room->text, TEXT, "[");
    room->listed_count = 0;
    int selected = -1;
    for (int i = 0; i < GROUPS && groups[i].count > 1 && room->listed_count < SHOWN_GROUPS; ++i) {
        const Entry *e = &room->entries[(room->first + (uint64_t)groups[i].newest) % ENTRIES];
        if (groups[i].hash == room->only) selected = room->listed_count;
        room->listed[room->listed_count++] = groups[i].hash;
        n += snprintf(room->text + n, (size_t)(TEXT - n), "%s{\"label\":\"%4d  ", i ? "," : "", groups[i].count);
        int wide = 0;
        for (const char *p = e->text; *p && wide < columns - 6 && n < TEXT - 64; ++wide) {
            int k = 1;
            while (((unsigned char)p[k] & 0xc0) == 0x80) ++k;
            if (*p == '"' || *p == '\\') room->text[n++] = '\\';
            memcpy(room->text + n, p, (size_t)k);
            n += k; p += k;
        }
        n += snprintf(room->text + n, (size_t)(TEXT - n), "\"}");
    }
    snprintf(room->text + n, (size_t)(TEXT - n), "]");
    exhibit_command(exhibit, "{\"op\":\"choice\",\"id\":\"repeats\",\"selected\":%d,\"entries\":%s}", selected, room->text);
}

/* Lines over time, each bar the colour of the worst it holds. The span is the shortest of a few that holds every line. */
static void show_chart(Exhibit *exhibit, Room *room, Layout l)
{
    static const struct { double seconds; const char *name; } spans[] = {
        {60, "the last minute"}, {600, "the last 10 minutes"}, {3600, "the last hour"}, {6 * 3600, "the last 6 hours"}, {86400, "the last day"},
        {7 * 86400.0, "the last week"}, {31 * 86400.0, "the last month"}, {366 * 86400.0, "the last year"}, {3660 * 86400.0, "the last ten years"}};
    static int counts[BUCKETS];
    static uint8_t worst[BUCKETS];
    memset(counts, 0, sizeof counts);
    memset(worst, 0, sizeof worst);
    double oldest = room->now;
    for (uint64_t n = room->first; n < room->count; ++n) {
        const double at = room->entries[n % ENTRIES].at;
        if (at >= 0 && at < oldest) oldest = at;
    }
    size_t s = 0;
    while (s + 1 < sizeof spans / sizeof *spans && room->now - oldest > spans[s].seconds) ++s;
    const int buckets = l.chart_columns / 2;
    int highest = 0, timed = 0;
    for (uint64_t n = room->first; n < room->count; ++n) {
        const Entry *e = &room->entries[n % ENTRIES];
        if (e->at < 0 || !matches(room, e)) continue;
        int b = buckets - 1 - (int)((room->now - e->at) / spans[s].seconds * buckets);
        if (b < 0 || b >= buckets) continue;
        ++timed;
        if (++counts[b] > highest) highest = counts[b];
        if (e->level > worst[b]) worst[b] = e->level;
    }
    int n = 0;
    for (int b = 0; b < buckets; ++b)
        n += snprintf(room->text + n, (size_t)(TEXT - n), "%s{\"y\":%d,\"color\":\"%s\"}", b ? "," : "", counts[b], level_colors[worst[b]]);
    exhibit_command(exhibit, "{\"op\":\"plot\",\"id\":\"chart\",\"domain\":{\"y\":{\"min\":0,\"max\":%d}},\"data\":[%s]}", highest > 4 ? highest : 4, room->text);
    char title[128];
    if (timed) snprintf(title, sizeof title, " %d LINES OVER %s, AT MOST %d TOGETHER ", timed, spans[s].name, highest);
    else snprintf(title, sizeof title, room->count == room->first ? " NOTHING YET " : " NO LINE HERE HAS A TIME ");
    for (char *c = title; *c; ++c) *c = (char)toupper((unsigned char)*c);
    exhibit_command(exhibit, "{\"op\":\"panel\",\"id\":\"chart-panel\",\"title\":{\"text\":\"%s\",\"style\":{\"foreground\":\"%s\"}}}", title, DIM);
}

static void show(Exhibit *exhibit, Room *room, ArgandCellSize size)
{
    const Layout l = layout_of(size);
    if (size.columns != room->laid.columns || size.rows != room->laid.rows) {
        room->laid = size;
        exhibit_command(exhibit,
            "[{\"op\":\"box\",\"id\":\"page\",\"items\":[{\"rows\":{\"min\":1,\"max\":1,\"bounded\":true},\"growColumns\":true},"
            "{\"rows\":{\"min\":%d,\"max\":%d,\"bounded\":true},\"growColumns\":true},{\"growColumns\":true,\"growRows\":true},"
            "{\"rows\":{\"min\":1,\"max\":1,\"bounded\":true},\"growColumns\":true}]},"
            "{\"op\":\"box\",\"id\":\"body\",\"items\":[{\"columns\":{\"min\":%d,\"max\":%d,\"bounded\":true},\"growRows\":true},{\"growColumns\":true,\"growRows\":true}]}]",
            l.chart_rows, l.chart_rows, l.left, l.left);
    }
    show_counts(exhibit, room, l);
    show_chart(exhibit, room, l);
    if (room->choosing) show_places(exhibit, room, l);
    else show_lines(exhibit, room, l);
    Line line = start_line(room);
    char source[sizeof room->path + 80];
    const bool part = room->program && log_wants_root(&room->stream);
    snprintf(source, sizeof source, "%s%s", room->page ? "the console of this page: it stays in this browser" : room->path[0] ? room->path : "no log",
             part ? ": not all of it, sudo shows the rest" : room->program && room->ended ? ": it has ended" : "");
    char shown[sizeof source];
    clean(shown, sizeof shown, source, strlen(source));
    put_path(&line, shown, (int)size.columns - (room->program ? 24 : 52), DIM);
    exhibit_command(exhibit, "{\"op\":\"label\",\"id\":\"source\",\"text\":\"%s\",\"foreground\":\"%s\"}", room->text, part ? level_colors[WARN] : DIM);
    line = start_line(room);
    const char *typed = room->choosing ? room->name : room->typed;
    put(&line, typed[0] ? typed : room->choosing ? "type a name or a path" : "type to search", 40, NULL);
    exhibit_command(exhibit, "{\"op\":\"label\",\"id\":\"search\",\"text\":\"/ %s\",\"foreground\":\"%s\"}", room->text, typed[0] ? BRIGHT : DIM);
    if (!room->page)
        exhibit_command(exhibit, "{\"op\":\"label\",\"id\":\"hint\",\"text\":\"%s\"}",
                        room->choosing ? (size.columns >= 100 ? "\xe2\x86\x91 \xe2\x86\x93 choose   enter opens   \xe2\x86\x90 folder above   esc closes" : "enter opens   \xe2\x86\x90 folder above") :
                        size.columns >= 100 ? "\xe2\x86\x91 \xe2\x86\x93 read back   \xe2\x86\x90 \xe2\x86\x92 level   delete shows all   ctrl+o another log"
                                            : "\xe2\x86\x91 \xe2\x86\x93 back   \xe2\x86\x90 \xe2\x86\x92 level   ctrl+o another log");
}

/* ---- the visitor --------------------------------------------------------- */

static double number(const ArgandJson *json, uint32_t token, double fallback)
{
    const ArgandJsonToken *t = token == ARGAND_JSON_NONE ? NULL : argand_json_token(json, token);
    return t && t->type == ARGAND_JSON_NUMBER ? t->number : fallback;
}

/* What was chosen in the two lists since the last look. */
static void read_scene(Exhibit *exhibit, Room *room)
{
    if (argand_scene_snapshot(exhibit->scene, room->writer)) return;
    ArgandJson *json = NULL;
    const ArgandJsonLimits limits = {.bytes = (size_t)1 << 22, .tokens = (size_t)1 << 17, .depth = 64};
    if (argand_json_parse(NULL, argand_json_writer_view(room->writer), &limits, &json, NULL)) return;
    uint64_t acks[MAX_ACKS];
    int count = 0;
    const uint32_t intents = argand_json_field(json, 0, "intents");
    for (uint32_t i = intents == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(json, intents); i != ARGAND_JSON_NONE; i = argand_json_after(json, intents, i)) {
        const uint64_t id = (uint64_t)number(json, argand_json_field(json, i, "id"), 0);
        if (count < MAX_ACKS) acks[count++] = id;
        if (id <= room->last_intent) continue;
        room->last_intent = id;
        const uint32_t event = argand_json_field(json, i, "event");
        const int value = (int)number(json, argand_json_field(json, i, "value"), -1);
        if (event == ARGAND_JSON_NONE || value < 0) continue;
        if (argand_json_string_equal(json, event, "/element/levels/choice-changed") && value < 6 && value != room->level) {
            room->level = value;
            room->back = 0;
            room->changed = true;
        } else if (argand_json_string_equal(json, event, "/element/repeats/choice-changed") && value < room->listed_count && room->listed[value] != room->only) {
            room->only = room->listed[value];
            room->back = 0;
            room->changed = true;
        }
    }
    argand_json_destroy(json);
    if (!count) return;
    char batch[MAX_ACKS * 48 + 8];
    int n = snprintf(batch, sizeof batch, "[");
    for (int i = 0; i < count; ++i) n += snprintf(batch + n, sizeof batch - (size_t)n, "%s{\"op\":\"ack-intent\",\"id\":%llu}", i ? "," : "", (unsigned long long)acks[i]);
    snprintf(batch + n, sizeof batch - (size_t)n, "]");
    exhibit_command(exhibit, "%s", batch);
}

/* While a log is being chosen: typing narrows the list, or is a path; the arrows go over it, enter or a press opens. */
static bool choose_input(Exhibit *exhibit, Room *room, const ArgandEvent *event)
{
    const Layout l = layout_of(exhibit->size);
    const int rows = places_rows(room, l);
    int count;
    (void)place_at(room, 0, &count);
    if (event->kind == ARGAND_EVENT_TEXT || event->kind == ARGAND_EVENT_PASTE) {
        if (!event->data.text.count) return true;        /* only a question (argand_tree_takes_text) */
        size_t n = strlen(room->name);
        for (size_t i = 0; i < event->data.text.count && n + 1 < sizeof room->name; ++i)
            if ((unsigned char)event->data.text.data[i] >= 32 && event->data.text.data[i] != 127) room->name[n++] = event->data.text.data[i];
        room->name[n] = room->why[0] = 0;
        /* The folder above is seldom what is typed for. */
        room->place = room->place_first = 0;
        return room->changed = true;
    }
    if (event->kind == ARGAND_EVENT_WHEEL) {
        room->place += event->data.wheel.dy > 0 ? 3 : event->data.wheel.dy < 0 ? -3 : 0;
        return room->changed = true;
    }
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) {
        const int row = event->data.pointer.position.y - (5 + l.chart_rows) - room->place_first_row, left = 2 + l.left + 2;
        if (event->data.pointer.position.x < left || row < 0 || row >= rows || room->place_first + row >= count) return false;
        room->place = room->place_first + row;
        open_place(room, place_at(room, room->place, NULL));
        return true;
    }
    if (event->kind != ARGAND_EVENT_KEY || event->data.key.state == ARGAND_KEY_RELEASE) return false;
    switch (event->data.key.key) {
    case ARGAND_KEY_UP: --room->place; break;
    case ARGAND_KEY_DOWN: ++room->place; break;
    case ARGAND_KEY_PAGE_UP: room->place -= rows; break;
    case ARGAND_KEY_PAGE_DOWN: room->place += rows; break;
    case ARGAND_KEY_HOME: room->place = 0; break;
    case ARGAND_KEY_END: room->place = count - 1; break;
    case ARGAND_KEY_ENTER: open_place(room, place_at(room, room->place, NULL)); break;
    case ARGAND_KEY_RIGHT: {
        const LogPlace *place = place_at(room, room->place, NULL);
        if (place && place->kind == LOG_FOLDER && strcmp(place->name, "..")) open_place(room, place);
        break;
    }
    case ARGAND_KEY_BACKSPACE:
        if (room->name[0]) {
            size_t n = strlen(room->name);
            while (n > 0 && ((unsigned char)room->name[--n] & 0xc0) == 0x80) {}
            room->name[n] = 0;
            break;
        }
        /* fall through */
    case ARGAND_KEY_LEFT: {
        const LogPlace above = {.kind = LOG_FOLDER, .name = ".."};
        room->name[0] = 0;
        open_place(room, &above);
        break;
    }
    default: return false;
    }
    (void)place_at(room, 0, &count);        /* another folder has others */
    if (room->place >= count) room->place = count - 1;
    if (room->place < 0) room->place = 0;
    return room->changed = true;
}

/* Escape closes the list of logs; without one it leaves the room. */
static bool back(Exhibit *exhibit)
{
    Room *room = exhibit->data;
    if (!room || !room->choosing) return false;
    room->choosing = false;
    return room->changed = true;
}

/* Typing searches, the arrows and the wheel read back, left and right change the level, delete shows everything again. */
static bool input(Exhibit *exhibit, const ArgandEvent *event)
{
    Room *room = exhibit->data;
    if (!room) return false;
    /* Ctrl+o, or a press on the name of the log, lists what else can be opened. A page has its console alone. */
    const bool asks = event->kind == ARGAND_EVENT_KEY ? event->data.key.state != ARGAND_KEY_RELEASE && event->data.key.key == 'o' && (event->data.key.modifiers & ARGAND_MOD_CONTROL)
                                                  : event->kind == ARGAND_EVENT_POINTER_DOWN && event->data.pointer.position.y == 1 && event->data.pointer.position.x >= 18;
    if (asks && !room->page_only) {
        if (room->choosing) room->choosing = false;
        else choose_log(room);
        return room->changed = true;
    }
    if (room->choosing) return choose_input(exhibit, room, event);
    const int page = layout_of(exhibit->size).lines_rows;
    if (event->kind == ARGAND_EVENT_TEXT || event->kind == ARGAND_EVENT_PASTE) {
        if (!event->data.text.count) return true;        /* only a question (argand_tree_takes_text) */
        size_t n = strlen(room->typed);
        for (size_t i = 0; i < event->data.text.count && n + 1 < sizeof room->typed; ++i)
            if ((unsigned char)event->data.text.data[i] >= 32 && (unsigned char)event->data.text.data[i] < 127) room->typed[n++] = event->data.text.data[i];
        room->typed[n] = 0;
        room->back = 0;
        return room->changed = true;
    }
    if (event->kind == ARGAND_EVENT_WHEEL) {
        room->back -= event->data.wheel.dy > 0 ? 3 : event->data.wheel.dy < 0 ? -3 : 0;
        if (room->back < 0) room->back = 0;
        return room->changed = true;
    }
    if (event->kind == ARGAND_EVENT_POINTER_UP) { room->last_scene = 0; return false; }
    if (event->kind != ARGAND_EVENT_KEY || event->data.key.state == ARGAND_KEY_RELEASE) return false;
    switch (event->data.key.key) {
    case ARGAND_KEY_UP: ++room->back; break;
    case ARGAND_KEY_DOWN: --room->back; break;
    case ARGAND_KEY_PAGE_UP: room->back += page; break;
    case ARGAND_KEY_PAGE_DOWN: room->back -= page; break;
    case ARGAND_KEY_HOME: room->back = ENTRIES; break;
    case ARGAND_KEY_END: room->back = 0; break;
    case ARGAND_KEY_LEFT: room->level = (room->level + 5) % 6; room->back = 0; break;
    case ARGAND_KEY_RIGHT: room->level = (room->level + 1) % 6; room->back = 0; break;
    case ARGAND_KEY_BACKSPACE:
        if (room->typed[0]) room->typed[strlen(room->typed) - 1] = 0;
        else room->only = 0;
        break;
    case ARGAND_KEY_DELETE: room->typed[0] = 0; room->only = 0; room->level = 0; room->back = 0; break;
    default: return false;
    }
    if (room->back < 0) room->back = 0;
    return room->changed = true;
}

/* ---- the room ------------------------------------------------------------ */

static void close_room(Exhibit *exhibit)
{
    Room *room = exhibit->data;
    if (!room) return;
    log_stop(&room->stream);
    argand_json_writer_destroy(room->writer);
    free(room->carry);
    free(room->places);
    free(room->entries);
    free(room->text);
    free(room->spans);
    free(room);
    exhibit->data = NULL;
}

static void open(Exhibit *exhibit)
{
    Room *room = calloc(1, sizeof *room);
    exhibit->data = room;
    if (!room) return;
    room->entries = calloc(ENTRIES, sizeof *room->entries);
    room->text = malloc(TEXT);
    room->spans = malloc(SPANS);
    room->carry = malloc(CARRY);
    room->places = calloc(PLACES, sizeof *room->places);
    if (!room->carry || !room->places || !room->entries || !room->text || !room->spans || argand_json_writer_create(NULL, (size_t)1 << 22, &room->writer) != ARGAND_RESULT_OK) {
        close_room(exhibit);
        return;
    }
    find_log(room);
    room->changed = true;
}

static void feed(Exhibit *exhibit, ArgandTimeUs now)
{
    Room *room = exhibit->data;
    if (!room) return;
    /* Somebody who steps in and has named no log is asked for one, with what was found open behind the list. */
    if (exhibit->visited && !room->asked && !room->page_only && !getenv("ARGAND_KIT_ANONYMOUS")) choose_log(room);
    if (!room->looked || now - room->last_look >= LOOK_US) {
        const double before = room->now;
        room->looked = true;
        room->last_look = now;
        if (room->program) read_program(room, now);
        else if (room->page) read_page(room);
        else if (room->path[0]) read_file(room);
        /* The page's clock goes on when its console is quiet, and the chart with it. */
        if (room->page && room->now != before) room->changed = true;
    }
    if (!room->last_scene || now - room->last_scene >= 250000) { room->last_scene = now; read_scene(exhibit, room); }
    const ArgandCellSize size = exhibit->size;
    if (!room->changed && size.columns == room->laid.columns && size.rows == room->laid.rows) return;
    room->changed = false;
    show(exhibit, room, size);
}

const ExhibitSpec exhibit_logbook = {
    .id = "logbook", .title = "LOGBOOK",
    .line = "A log that you can search while it grows, with its newest 2000 entries at hand. In a browser it reads the console.",
    .medium = "plot \xc2\xb7 choice \xc2\xb7 text-effect (spans) \xc2\xb7 panel \xc2\xb7 label",
    .story = ARGAND_KIT_STORY_FROST, .document = doc_logbook, .open = open, .feed = feed, .close = close_room, .input = input, .back = back,
    .code = EXHIBIT_SOURCES_logbook,
};
