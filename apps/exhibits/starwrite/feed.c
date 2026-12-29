/* Starwrite: a journal. One page for each day, kept as a plain text file, under the night sky.
 *
 * The page is a prompt (the SDK's text editor with its typing effects), made again for each day so that
 * its undo history never reaches into another day. The feed owns the files:
 *
 *   <data>/argand/journal/YYYY-MM-DD.txt   one file a day, mode 0600, in a directory of mode 0700
 *
 * where <data> is $XDG_DATA_HOME or ~/.local/share; a journal from before the SDK had this name stays where
 * it is, in <data>/argand/journal. A file is written beside itself and renamed over the
 * day, so a crash leaves the old page or the new one and never half of either. A day whose file is not
 * valid UTF-8 text, is over 1 MB, or is not a plain file is shown as unreadable and is never written.
 * With ARGAND_KIT_ANONYMOUS (shared pictures, the tests) the journal is ~/.local/share/argand/journal-anonymous,
 * whatever XDG_DATA_HOME says, so a picture never shows or touches the person's own pages. On a web page
 * the files are /journal in the browser's storage (the page keeps them; see site/src/js/site.mjs). That
 * file system has no directory listing and no rename: days are found by asking for each date, and a file
 * is written whole, which the page makes appear all at once. ARGAND_KIT_TODAY=YYYY-MM-DD fixes today's date, for
 * tests and pictures.
 *
 * Nothing that is written leaves through a command that can be traced: text goes to the scene by quiet(),
 * which never prints, and no entry is ever printed, logged or put in a message.
 *
 * Keys. The page takes typing. Page Up and Page Down move one day back and forward (Shift: one month),
 * Tab hands the arrow keys to the days (left and right a day, up and down a week, Home today), F3 or / in
 * the days starts a search: type, Up and Down walk the matches, Enter keeps them lit and returns to the
 * page, F3 clears. Ctrl+F still fades the furniture away. Escape belongs to the hall.
 *
 * The sky and the weather that follows each letter are the room's old character and stay. The weather is
 * placed from the prompt's input-effect records, as before. */
#include "exhibit_embed.h"

#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

#ifndef ARGAND_KIT_WEB_PAGE
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#endif

#include <argand/backdrop.h>
#include <argand/json.h>
#include <argand/particle.h>
#include <argand/text.h>

enum { RINGS = 16, EMBERS = 10, MAX_BATCH = 48, ENTRY_LIMIT = 1 << 20, RESULT_ROWS = 8, SEARCH_MAX = 80 };
#define TAU 6.283185307179586
#define FADE_US 700000
#define SAVE_AFTER_US 1200000
#define RETRY_US 6000000
#define MIN_DAY (-25567) /* 1900-01-01 */

/* ---- the sky --------------------------------------------------------- */

static uint32_t hash3(int32_t x, int32_t y, uint32_t salt)
{
    uint32_t h = (uint32_t)x * 0x9e3779b1u ^ (uint32_t)y * 0x85ebca6bu ^ salt * 0xc2b2ae35u;
    h ^= h >> 15; h *= 0x2c1b3c6du;
    h ^= h >> 12; h *= 0x297a2d39u;
    h ^= h >> 15;
    return h;
}

static double unit(uint32_t h) { return (double)(h >> 8) / 16777216.0; }

static ArgandRgba rgba(uint32_t hex, double alpha)
{
    return (ArgandRgba){(uint8_t)(hex >> 16), (uint8_t)(hex >> 8), (uint8_t)hex, (uint8_t)(255.0 * (alpha < 0 ? 0 : alpha > 1 ? 1 : alpha) + 0.5)};
}

/* One cell of the night: a quiet glyph star in about one cell in sixty,
 * each breathing on its own slow period, and, far rarer, a nova that swells
 * from a dot to a four-pointed star and back over a few seconds. */
static ArgandResult sky_cell(void *user, const ArgandBackdropView *view, int32_t x, int32_t y, bool *visible, uint32_t *scalar,
                             ArgandRgba *color, double *alpha)
{
    (void)user;
    *visible = false;
    const uint32_t h = hash3(x, y, 7);
    const double t = (double)view->time / 1e6;
    if (h % 5200u < 6u) {
        const double u = fmod(t / 26.0 + unit(hash3(x, y, 3)), 1.0), span = 0.13;
        if (u < span) {
            const double s = sin(3.141592653589793 * u / span);
            *visible = true;
            *scalar = s < 0.3 ? 0xb7u : s < 0.62 ? '+' : '*';
            *color = rgba(s < 0.62 ? 0x8a5be8 : 0xfff1ea, 1.0);
            *alpha = 0.25 + 0.6 * s;
        }
        return ARGAND_RESULT_OK;
    }
    if (h % 61u != 0) return ARGAND_RESULT_OK;
    static const uint32_t glyphs[] = {0xb7, 0x2219, 0xb7, 0x22c5, 0x2e}, tints[] = {0xf0434f, 0x9d6d90, 0x8a5be8, 0xf0434f, 0xff8b3d};
    const double period = 6.0 + 10.0 * unit(hash3(x, y, 1)), phase = TAU * unit(hash3(x, y, 2));
    const double b = 0.5 + 0.5 * sin(TAU * t / period + phase);
    *visible = true;
    *scalar = glyphs[(h >> 12) % 5u];
    *color = rgba(tints[(h >> 17) % 5u], 1.0);
    *alpha = 0.18 + 0.4 * b * b;
    return ARGAND_RESULT_OK;
}

static ArgandResult sky_provider(void *instance, void *record)
{
    (void)instance;
    ArgandBackdropCells *cells = record;
    cells->cell = sky_cell;
    return ARGAND_RESULT_OK;
}

/* ---- the ripple ------------------------------------------------------- */

typedef struct Ring { double radius, aspect; } Ring;

/* A ring of particles leaves the origin and slows as it spreads; a cell is
 * twice as tall as wide, so x runs at the aspect. */
static ArgandResult ring_evaluate(void *context, const ArgandParticleContext *at, ArgandParticleSample *sample, bool *alive)
{
    (void)alive;
    const Ring *ring = context;
    const ArgandParticleEmitterOptions *o = at->options;
    const uint64_t n = o->births_per_tick ? o->births_per_tick : 1u;
    const double turn = ((double)(sample->id % n) + unit(hash3((int32_t)o->seed, 1, 11))) / (double)n;
    const double p = sample->progress, reach = ring->radius * (1.0 - (1.0 - p) * (1.0 - p));
    sample->position.x = o->origin.min.x + reach * ring->aspect * cos(TAU * turn);
    sample->position.y = o->origin.min.y + reach * sin(TAU * turn);
    return ARGAND_RESULT_OK;
}

static ArgandResult ring_provider(void *instance, void *record)
{
    ArgandParticleProgram *program = record;
    program->context = instance;
    program->evaluate = ring_evaluate;
    return ARGAND_RESULT_OK;
}

static ArgandResult ring_make(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t token, void **instance)
{
    (void)user; (void)element;
    Ring *ring = calloc(1, sizeof *ring);
    if (!ring) return ARGAND_RESULT_ALLOCATION_FAILED;
    ring->radius = 4.0;
    ring->aspect = 2.0;
    if (params) {
        uint32_t at = argand_json_field(params, token, "radius");
        if (at != ARGAND_JSON_NONE) ring->radius = argand_json_token(params, at)->number;
        at = argand_json_field(params, token, "aspect");
        if (at != ARGAND_JSON_NONE) ring->aspect = argand_json_token(params, at)->number;
    }
    *instance = ring;
    return ARGAND_RESULT_OK;
}

static void ring_release(void *user, void *instance) { (void)user; free(instance); }



/* ---- days ----------------------------------------------------------------- */

/* A day is the number of days since 1970-01-01, civil and the same in every zone. */
static int days_from_civil(int y, unsigned m, unsigned d)
{
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400), doy = (153u * (m + (m > 2 ? -3u : 9u)) + 2u) / 5u + d - 1u;
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097 + (int)doe - 719468;
}

static void civil_from_days(int z, int *y, unsigned *m, unsigned *d)
{
    z += 719468;
    const int era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - era * 146097), yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    const unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u), mp = (5u * doy + 2u) / 153u;
    *d = doy - (153u * mp + 2u) / 5u + 1u;
    *m = mp < 10 ? mp + 3u : mp - 9u;
    *y = (int)yoe + era * 400 + (*m <= 2);
}

static int weekday(int day) { return ((day % 7) + 7 + 3) % 7; } /* Monday is 0 */

static const char *const month_names[12] = {"JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE", "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"};
static const char *const weekday_names[7] = {"MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY", "SUNDAY"};

/* "FRIDAY" as "F R I D A Y": the letter-spaced capitals of the other rooms. */
static void spaced(const char *in, char *out, size_t size)
{
    size_t n = 0;
    for (; *in && n + 4 < size; ++in) {
        if (*in == ' ') { out[n++] = ' '; out[n++] = ' '; if (n + 1 < size) out[n++] = ' '; continue; }
        out[n++] = *in;
        if (in[1] && in[1] != ' ') out[n++] = ' ';
    }
    out[n] = 0;
}

/* The date today: ARGAND_KIT_TODAY when it is set, else the clock. */
static int clock_today(void)
{
    int y, m, d;
    char tail;
    const char *fixed = getenv("ARGAND_KIT_TODAY");
    if (fixed && sscanf(fixed, "%d-%d-%d%c", &y, &m, &d, &tail) == 3 && y >= 1900 && y <= 9999 && m >= 1 && m <= 12 && d >= 1 && d <= 31) {
        const int day = days_from_civil(y, (unsigned)m, (unsigned)d);
        int ry; unsigned rm, rd;
        civil_from_days(day, &ry, &rm, &rd);
        if (ry == y && (int)rm == m && (int)rd == d) return day;
    }
    const time_t now = time(NULL);
    struct tm local;
    if (!localtime_r(&now, &local)) return 0;
    return days_from_civil(local.tm_year + 1900, (unsigned)local.tm_mon + 1u, (unsigned)local.tm_mday);
}

/* ---- text tools -------------------------------------------------------------- */

typedef struct Sb { char *p; size_t n, cap; bool bad; } Sb;

static void sb_add(Sb *s, const char *t, size_t n)
{
    if (s->bad) return;
    if (s->n + n + 1 > s->cap) {
        size_t cap = s->cap ? s->cap : 256;
        while (cap < s->n + n + 1) cap *= 2;
        char *p = realloc(s->p, cap);
        if (!p) { s->bad = true; return; }
        s->p = p;
        s->cap = cap;
    }
    memcpy(s->p + s->n, t, n);
    s->n += n;
    s->p[s->n] = 0;
}

static void sb_str(Sb *s, const char *t) { sb_add(s, t, strlen(t)); }

static void sb_fmt(Sb *s, const char *format, ...)
{
    char piece[1024];
    va_list args;
    va_start(args, format);
    const int n = vsnprintf(piece, sizeof piece, format, args);
    va_end(args);
    if (n > 0) sb_add(s, piece, (size_t)n < sizeof piece ? (size_t)n : sizeof piece - 1);
}

/* text as the inside of a JSON string. */
static void sb_quote(Sb *s, const char *text, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        const unsigned char c = (unsigned char)text[i];
        if (c == '"' || c == '\\') { char two[2] = {'\\', (char)c}; sb_add(s, two, 2); }
        else if (c == '\n') sb_add(s, "\\n", 2);
        else if (c == '\t') sb_add(s, "\\t", 2);
        else if (c < 0x20 || c == 0x7f) sb_fmt(s, "\\u%04x", c);
        else sb_add(s, text + i, 1);
    }
}

static uint64_t fnv(const char *text, size_t n)
{
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; ++i) h = (h ^ (unsigned char)text[i]) * 1099511628211ull;
    return h;
}

static int count_words(const char *text, size_t n)
{
    int words = 0;
    bool inside = false;
    for (size_t i = 0; i < n; ++i) {
        const bool space = text[i] == ' ' || text[i] == '\n' || text[i] == '\t' || text[i] == '\r';
        if (!space && !inside) ++words;
        inside = !space;
    }
    return words;
}

/* UTF-8 plain text a page may hold: valid, no controls but the line break and the tab. */
static bool plain_text(const char *text, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        const unsigned char c = (unsigned char)text[i];
        if ((c < 0x20 && c != '\n' && c != '\t') || c == 0x7f) return false;
    }
    return argand_utf8_validate((ArgandByteView){text, n}, NULL) == ARGAND_RESULT_OK;
}

/* ---- the files ------------------------------------------------------------------ */

typedef struct Day { int number; long bytes; time_t saved; bool unreadable; } Day;

enum { DAY_ABSENT, DAY_LOADED, DAY_UNREADABLE };
enum { MODE_WRITE, MODE_DAYS, MODE_SEARCH };
enum { LOOK_PAGE, LOOK_CARD };

typedef struct Page {
    ArgandJsonWriter *writer;
    ArgandTimeUs last_read;
    uint64_t last_intent;
    unsigned ring, ember;
    int caret_x, caret_y, left;                /* where the caret is on the screen, as far as the records tell */
    bool has_cell;
    int lines;                                 /* of the text last counted */
    int characters;

    /* the journal */
    char dir[640];
    bool have_dir, dir_made;
    Day *days;                                 /* the days that have a file, oldest first */
    size_t day_count, day_cap;
    int today, sel, loaded;                    /* the day the person chose; the day the page holds */
    time_t clock_checked;
    int state;                                 /* of the loaded day: DAY_ABSENT, DAY_LOADED, DAY_UNREADABLE */
    bool page_ready;                           /* the prompt exists and holds the loaded day: the only time a save is allowed */
    unsigned generation;
    char prompt_id[24];
    char *text;                                /* what the page holds now */
    size_t text_len;
    int words;
    uint64_t saved_hash, seen_hash;            /* of what is in the file; of the text when last read */
    size_t saved_len;
    ArgandTimeUs dirty_at, retry_at;
    bool save_failed, too_long;
    time_t saved_time;                         /* when the loaded day's file was last written */
    bool touched;                              /* an event arrived since the scene was read */
    ArgandTimeUs last_snapshot;

    /* what the person is doing */
    int mode;
    char query[SEARCH_MAX];
    size_t query_len;
    bool searching;                            /* the matches are lit (also after Enter) */
    bool search_changed;
    char **cache;                              /* the text of each day, while a search is on; parallel to days */
    size_t cache_count;
    int *matches;                              /* indexes into days, newest first */
    size_t match_count, cursor;
    int result_day[RESULT_ROWS];

    /* what the screen shows */
    bool view_dirty, counts_dirty;
    int look;                                  /* LOOK_PAGE or LOOK_CARD, as last sent */
    bool veiled;
    bool focus_mode;
    int mode_of_prompt;                        /* the prompt's modal mode last seen: ctrl+f and F2 flip it */
    ArgandTimeUs focus_at;
    double vis, sent_vis, invite_shown, invite_target;
    ArgandTimeUs invite_at;
    int invite_kind;
    bool started;
    bool opened, card_sent, started_view, invite_compact, open_match, skip_text;
    int invite_words;
    ArgandTimeUs invite_last;
    double invite_sent;
} Page;

static bool journal_place(Page *page)
{
#ifdef ARGAND_KIT_WEB_PAGE
    snprintf(page->dir, sizeof page->dir, "/journal");
    return true;
#else
    const char *home = getenv("HOME");
    if (!getenv("ARGAND_KIT_ANONYMOUS")) return argand_kit_data_folder("journal", page->dir, sizeof page->dir);
    if (!home || !home[0]) return false;
    snprintf(page->dir, sizeof page->dir, "%s/.local/share/argand/journal-anonymous", home);
    return true;
#endif
}

static void day_path(const Page *page, int day, char *out, size_t size)
{
    int y;
    unsigned m, d;
    civil_from_days(day, &y, &m, &d);
    snprintf(out, size, "%s/%04d-%02u-%02u.txt", page->dir, y, m, d);
}

#ifndef ARGAND_KIT_WEB_PAGE
/* "YYYY-MM-DD.txt" and nothing else, a real date. */
static bool day_of_name(const char *name, int *day)
{
    if (strlen(name) != 14 || strcmp(name + 10, ".txt")) return false;
    for (int i = 0; i < 10; ++i)
        if (i == 4 || i == 7 ? name[i] != '-' : name[i] < '0' || name[i] > '9') return false;
    const int y = atoi(name), m = atoi(name + 5), d = atoi(name + 8);
    if (y < 1900 || m < 1 || m > 12 || d < 1 || d > 31) return false;
    const int z = days_from_civil(y, (unsigned)m, (unsigned)d);
    int ry; unsigned rm, rd;
    civil_from_days(z, &ry, &rm, &rd);
    if (ry != y || (int)rm != m || (int)rd != d) return false;
    *day = z;
    return true;
}
#endif

static Day *day_find(const Page *page, int number)
{
    size_t lo = 0, hi = page->day_count;
    while (lo < hi) {
        const size_t mid = (lo + hi) / 2;
        if (page->days[mid].number < number) lo = mid + 1; else hi = mid;
    }
    return lo < page->day_count && page->days[lo].number == number ? &page->days[lo] : NULL;
}

static Day *day_add(Page *page, int number)
{
    Day *have = day_find(page, number);
    if (have) return have;
    if (page->day_count == page->day_cap) {
        const size_t cap = page->day_cap ? page->day_cap * 2 : 64;
        Day *grown = realloc(page->days, cap * sizeof *grown);
        if (!grown) return NULL;
        page->days = grown;
        page->day_cap = cap;
    }
    size_t at = page->day_count;
    while (at && page->days[at - 1].number > number) { page->days[at] = page->days[at - 1]; --at; }
    page->days[at] = (Day){.number = number};
    ++page->day_count;
    /* a search cache runs parallel to the days: drop it, the next search builds it again */
    if (page->cache) { for (size_t i = 0; i < page->cache_count; ++i) free(page->cache[i]); free(page->cache); page->cache = NULL; page->cache_count = 0; }
    return &page->days[at];
}

static int read_day(const Page *page, int day, char **out, size_t *length, time_t *saved);

/* A file found in the journal: what it is, and whether it can be read as a page (so that the count of days
 * written and the stars do not count a file that cannot be opened). */
static void note_file(Page *page, int number, const struct stat *info)
{
    Day *day = day_add(page, number);
    if (!day) return;
    day->bytes = (long)info->st_size;
    day->saved = info->st_mtime;
    day->unreadable = !S_ISREG(info->st_mode) || info->st_size > ENTRY_LIMIT;
    if (!day->unreadable && info->st_size > 0) {
        char *text;
        size_t length;
        time_t saved;
        day->unreadable = read_day(page, number, &text, &length, &saved) == DAY_UNREADABLE;
        free(text);
    }
}

/* Every day that has a file. Without a directory listing (the web page) each date of the last ten years is asked for. */
static void scan_days(Page *page)
{
    page->day_count = 0;
    if (!page->have_dir) return;
#ifdef ARGAND_KIT_WEB_PAGE
    for (int back = 0; back < 3660; ++back) {
        char path[700];
        struct stat info;
        day_path(page, page->today - back, path, sizeof path);
        if (!stat(path, &info)) note_file(page, page->today - back, &info);
    }
#else
    DIR *dir = opendir(page->dir);
    if (!dir) return;
    const struct dirent *entry;
    while ((entry = readdir(dir))) {
        int number;
        if (!day_of_name(entry->d_name, &number) || number > page->today) continue;
        char path[700];
        struct stat info;
        snprintf(path, sizeof path, "%s/%.14s", page->dir, entry->d_name);
        if (!lstat(path, &info)) note_file(page, number, &info);
    }
    closedir(dir);
#endif
}

/* One day's page from its file: DAY_ABSENT (no file), DAY_LOADED (text, which the caller frees) or DAY_UNREADABLE. */
static int read_day(const Page *page, int day, char **out, size_t *length, time_t *saved)
{
    char path[700];
    day_path(page, day, path, sizeof path);
    *out = NULL;
    *length = 0;
    *saved = 0;
    struct stat info;
#ifdef ARGAND_KIT_WEB_PAGE
    if (stat(path, &info)) return errno == ENOENT ? DAY_ABSENT : DAY_UNREADABLE;
    if (!S_ISREG(info.st_mode) || info.st_size > ENTRY_LIMIT) return DAY_UNREADABLE;
    FILE *file = fopen(path, "rb");
    if (!file) return DAY_UNREADABLE;
#else
    /* Not through a link, and never waiting on a pipe. */
    const int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return errno == ENOENT ? DAY_ABSENT : DAY_UNREADABLE;
    if (fstat(fd, &info) || !S_ISREG(info.st_mode) || info.st_size > ENTRY_LIMIT) { close(fd); return DAY_UNREADABLE; }
#endif
    char *text = malloc((size_t)info.st_size + 2);
    size_t have = 0;
    bool whole = text != NULL;
    while (whole && have <= (size_t)info.st_size) {
#ifdef ARGAND_KIT_WEB_PAGE
        const size_t got = fread(text + have, 1, (size_t)info.st_size + 1 - have, file);
        if (!got) break;
#else
        const ssize_t got = read(fd, text + have, (size_t)info.st_size + 1 - have);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) break;
#endif
        have += (size_t)got;
    }
#ifdef ARGAND_KIT_WEB_PAGE
    fclose(file);
#else
    close(fd);
#endif
    if (!whole || have > (size_t)info.st_size || !plain_text(text, have)) { free(text); return DAY_UNREADABLE; }
    text[have] = 0;
    *out = text;
    *length = have;
    *saved = info.st_mtime;
    return DAY_LOADED;
}

#ifndef ARGAND_KIT_WEB_PAGE
static bool make_directories(const char *path)
{
    char partial[700];
    snprintf(partial, sizeof partial, "%s", path);
    for (char *p = partial + 1; *p; ++p)
        if (*p == '/') {
            *p = 0;
            if (mkdir(partial, 0700) && errno != EEXIST) return false;
            *p = '/';
        }
    return !mkdir(partial, 0700) || errno == EEXIST;
}
#endif

/* Write one day: beside the file first (mode 0600, flushed), then renamed over it. A day that is not a plain
 * file of the size and kind we read is left alone. */
static bool save_day(Page *page, int day, const char *text, size_t length, time_t *when)
{
    if (!page->have_dir || length > ENTRY_LIMIT) return false;
    char path[700];
    day_path(page, day, path, sizeof path);
#ifdef ARGAND_KIT_WEB_PAGE
    if (!page->dir_made) { mkdir(page->dir, 0777); page->dir_made = true; }
    FILE *file = fopen(path, "wb");
    if (!file) return false;
    bool ok = fwrite(text, 1, length, file) == length;
    ok = fclose(file) == 0 && ok;
    if (ok) *when = time(NULL);
    return ok;
#else
    if (!page->dir_made && !make_directories(page->dir)) return false;
    page->dir_made = true;
    struct stat info;
    if (!lstat(path, &info) && (!S_ISREG(info.st_mode) || info.st_size > ENTRY_LIMIT)) return false;
    char temporary[760];
    snprintf(temporary, sizeof temporary, "%s/.saving-XXXXXX", page->dir);
    const int fd = mkstemp(temporary);
    if (fd < 0) return false;
    bool ok = fchmod(fd, 0600) == 0;
    for (size_t done = 0; ok && done < length;) {
        const ssize_t n = write(fd, text + done, length - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) ok = false; else done += (size_t)n;
    }
    ok = ok && fsync(fd) == 0;
    ok = close(fd) == 0 && ok;
    if (ok) ok = rename(temporary, path) == 0;
    if (!ok) { unlink(temporary); return false; }
    const int dir = open(page->dir, O_RDONLY | O_CLOEXEC);
    if (dir >= 0) { (void)fsync(dir); close(dir); }
    *when = time(NULL);
    return true;
#endif
}

/* ---- commands that carry what was written ----------------------------------------------- */

/* The scene's own command, without exhibit_command's trace: a refused command prints its first bytes there,
 * and these hold the person's words. */
static bool quiet(Exhibit *exhibit, const char *json, size_t length)
{
    return exhibit->scene && argand_scene_command(exhibit->scene, (ArgandByteView){json, length}) == ARGAND_RESULT_OK;
}

/* ---- the page ------------------------------------------------------------------------- */

static void open_room(Exhibit *exhibit)
{
    Page *page = calloc(1, sizeof *page);
    exhibit->data = page;
    if (!page) return;
    if (argand_json_writer_create(NULL, (size_t)1 << 23, &page->writer)) { free(page); exhibit->data = NULL; return; }
    page->lines = 1;
    page->vis = page->sent_vis = 1.0;
    page->invite_shown = 1.0;
    page->invite_target = 1.0;
    snprintf(page->prompt_id, sizeof page->prompt_id, "writing");
    page->have_dir = journal_place(page);
    page->today = clock_today();
    page->sel = page->loaded = page->today;
    page->view_dirty = page->counts_dirty = true;
    argand_scene_register_callback(exhibit->scene, &(ArgandSceneCallback){
        .name = "starwrite-sky", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))sky_provider,
        .signature = "backdrop-cells", .help = "Glyph stars in the cells, slow twinkle and rare novas."});
    argand_scene_register_callback(exhibit->scene, &(ArgandSceneCallback){
        .name = "starwrite-ring", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))ring_provider,
        .signature = "particle-program", .make = ring_make, .release = ring_release,
        .help = "A ring of particles spreading from the emitter origin: params {radius, aspect}."});
}

static double clamp01(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

/* Weather. A profile says how big, how long and in which colour. */
typedef struct Weather { int ring_count; double radius; int ring_us; uint32_t ring_color; double ring_alpha; int embers; uint32_t ember_color; double ember_alpha; } Weather;
static const Weather typed_weather = {14, 5.0, 1000000, 0x9ba3c8, 0.7, 3, 0xff5c9e, 0.7};
static const Weather deleted_weather = {8, 2.6, 700000, 0x9d6d90, 0.5, 0, 0, 0};
static const Weather pasted_weather = {26, 8.0, 1400000, 0xff8b3d, 0.75, 8, 0xff5c9e, 0.7};
static const Weather break_weather = {30, 7.5, 1500000, 0xc465f5, 0.75, 9, 0xff5c9e, 0.7};

static void weather(Exhibit *exhibit, Page *page, const Weather *w, int x, int y, ArgandTimeUs at, double intensity)
{
    const double gain = 0.45 + 0.55 * clamp01(intensity);
    const unsigned r = page->ring++ % RINGS;
    exhibit_command(exhibit,
        "{\"op\":\"particle-view\",\"id\":\"ring%u\",\"emitter\":{\"seed\":%u,\"startUs\":%llu,\"periodUs\":0,\"birthsPerTick\":%d,\"capacity\":32,"
        "\"lifetimeMinUs\":%d,\"lifetimeMaxUs\":%d,\"origin\":{\"min\":[%d,%d],\"max\":[%d,%d]},"
        "\"birthColor\":\"#%06x%02x\",\"endColor\":\"#%06x00\",\"colorEasing\":\"ease-in\","
        "\"program\":{\"callback\":\"starwrite-ring\",\"params\":{\"radius\":%.2f,\"aspect\":2}}}}",
        r, (unsigned)(page->ring * 2654435761u), (unsigned long long)at, w->ring_count, w->ring_us, w->ring_us, x, y, x, y,
        w->ring_color, (int)(255.0 * w->ring_alpha * gain), w->ring_color, w->radius);
    if (!w->embers) return;
    const unsigned e = page->ember++ % EMBERS;
    exhibit_command(exhibit,
        "{\"op\":\"particle-view\",\"id\":\"ember%u\",\"emitter\":{\"seed\":%u,\"startUs\":%llu,\"periodUs\":0,\"birthsPerTick\":%d,\"capacity\":12,"
        "\"lifetimeMinUs\":900000,\"lifetimeMaxUs\":1700000,\"origin\":{\"min\":[%d,%d],\"max\":[%d,%d]},"
        "\"velocity\":{\"min\":[-2.2,-3.6],\"max\":[2.2,-1.0]},\"acceleration\":[0,1.3],"
        "\"birthColor\":\"#%06x%02x\",\"endColor\":\"#%06x00\",\"colorEasing\":\"ease-in\"}}",
        e, (unsigned)(page->ember * 40503u + 17u), (unsigned long long)at, w->embers, x - 1, y, x + 1, y,
        w->ember_color, (int)(255.0 * w->ember_alpha * gain), w->ember_color);
}

/* ---- the prompt that holds a day ------------------------------------------------------------ */

/* The page: one prompt, made again for each day. These are the pieces of its command around the id, the text ink
 * alpha, the first mode, the read-only flag and the text, in that order (a piece is kept under the 4095 bytes C99 promises). */
static const char *const prompt_piece[] = {
    "{\"op\":\"prompt\",\"id\":\"",
    "\",\"parent\":\"sheet-layers\",\"focusable\":true,\"hitTestable\":true,\"lines\":\"multiline\",\"flow\":\"grow-w"
    "ords\",\"minRows\":1,\"maxRows\":400,\"textInk\":{\"color\":\"#e2c1d1\",\"alpha\":",
    "},\"selection\":{\"color\":\"#f0434f\",\"alpha\":0.55},\"caret\":{\"shape\":\"tint\",\"color\":\"#fff1ea\",\"tintAl"
    "pha\":0.6,\"ink\":\"pulse\",\"inkPeriodUs\":3600000,\"secondary\":\"#8a5be8\"},\"effects\":{\"enabled\":true,\"p"
    "aste\":\"burst\",\"intensity\":0.6},\"modal\":{\"modes\":[{\"label\":\"\",\"inserts\":true,\"bindings\":[{\"key\":\""
    "left\",\"action\":\"move\",\"value\":\"char-previous\",\"collapse\":true},{\"key\":\"right\",\"action\":\"move\",\"v"
    "alue\":\"char-next\",\"collapse\":true},{\"key\":\"up\",\"action\":\"move\",\"value\":\"row-up\",\"collapse\":true}"
    ",{\"key\":\"down\",\"action\":\"move\",\"value\":\"row-down\",\"collapse\":true},{\"key\":\"home\",\"action\":\"move\""
    ",\"value\":\"line-start\",\"collapse\":true},{\"key\":\"end\",\"action\":\"move\",\"value\":\"line-end\",\"collapse"
    "\":true},{\"key\":\"home\",\"action\":\"move\",\"value\":\"document-start\",\"modifiers\":[\"control\"],\"collapse"
    "\":true},{\"key\":\"end\",\"action\":\"move\",\"value\":\"document-end\",\"modifiers\":[\"control\"],\"collapse\":t"
    "rue},{\"key\":\"left\",\"action\":\"move\",\"value\":\"word-previous\",\"modifiers\":[\"control\"],\"collapse\":tr"
    "ue},{\"key\":\"right\",\"action\":\"move\",\"value\":\"word-next\",\"modifiers\":[\"control\"],\"collapse\":true},"
    "{\"key\":\"left\",\"action\":\"move\",\"value\":\"word-previous\",\"modifiers\":[\"alt\"],\"collapse\":true},{\"key"
    "\":\"right\",\"action\":\"move\",\"value\":\"word-next\",\"modifiers\":[\"alt\"],\"collapse\":true},{\"key\":\"left\""
    ",\"action\":\"move\",\"value\":\"char-previous\",\"modifiers\":[\"shift\"],\"extend\":true},{\"key\":\"right\",\"ac"
    "tion\":\"move\",\"value\":\"char-next\",\"modifiers\":[\"shift\"],\"extend\":true},{\"key\":\"up\",\"action\":\"move"
    "\",\"value\":\"row-up\",\"modifiers\":[\"shift\"],\"extend\":true},{\"key\":\"down\",\"action\":\"move\",\"value\":\"r"
    "ow-down\",\"modifiers\":[\"shift\"],\"extend\":true},{\"key\":\"home\",\"action\":\"move\",\"value\":\"line-start\""
    ",\"modifiers\":[\"shift\"],\"extend\":true},{\"key\":\"end\",\"action\":\"move\",\"value\":\"line-end\",\"modifiers"
    "\":[\"shift\"],\"extend\":true},{\"key\":\"left\",\"action\":\"move\",\"value\":\"word-previous\",\"modifiers\":[\"c"
    "ontrol\",\"shift\"],\"extend\":true},{\"key\":\"right\",\"action\":\"move\",\"value\":\"word-next\",\"modifiers\":["
    "\"control\",\"shift\"],\"extend\":true},{\"key\":\"backspace\",\"action\":\"command\",\"value\":\"delete-backward"
    "\"},{\"key\":\"delete\",\"action\":\"command\",\"value\":\"delete-forward\"},{\"key\":\"enter\",\"action\":\"command"
    "\",\"value\":\"insert-newline\"},{\"key\":\"enter\",\"action\":\"command\",\"value\":\"insert-newline\",\"modifier"
    "s\":[\"shift\"]},{\"key\":\"a\",\"action\":\"command\",\"value\":\"select-all\",\"modifiers\":[\"control\"]},{\"key\""
    ":\"z\",\"action\":\"command\",\"value\":\"undo\",\"modifiers\":[\"control\"]},{\"key\":\"y\",\"action\":\"command\",\"v"
    "alue\":\"redo\",\"modifiers\":[\"control\"]},{\"key\":\"z\",\"action\":\"command\",\"value\":\"redo\",\"modifiers\":["
    "\"control\",\"shift\"]},{\"key\":\"f\",\"modifiers\":[\"control\"],\"action\":\"enter\",\"nextMode\":2},{\"key\":\"f2"
    "\",\"action\":\"enter\",\"nextMode\":2}]},{\"label\":\"focus\",\"inserts\":true,\"bindings\":[{\"key\":\"left\",\"ac"
    "tion\":\"move\",\"value\":\"char-previous\",\"collapse\":true},{\"key\":\"right\",\"action\":\"move\",\"value\":\"ch"
    "ar-next\",\"collapse\":true},{\"key\":\"up\",\"action\":\"move\",\"value\":\"row-up\",\"collapse\":true},{\"key\":\""
    "down\",\"action\":\"move\",\"value\":\"row-down\",\"collapse\":true},",
    "{\"key\":\"home\",\"action\":\"move\",\"value\":\"line-start\",\"collapse\":true},{\"key\":\"end\",\"action\":\"move\""
    ",\"value\":\"line-end\",\"collapse\":true},{\"key\":\"home\",\"action\":\"move\",\"value\":\"document-start\",\"mod"
    "ifiers\":[\"control\"],\"collapse\":true},{\"key\":\"end\",\"action\":\"move\",\"value\":\"document-end\",\"modifi"
    "ers\":[\"control\"],\"collapse\":true},{\"key\":\"left\",\"action\":\"move\",\"value\":\"word-previous\",\"modifie"
    "rs\":[\"control\"],\"collapse\":true},{\"key\":\"right\",\"action\":\"move\",\"value\":\"word-next\",\"modifiers\":"
    "[\"control\"],\"collapse\":true},{\"key\":\"left\",\"action\":\"move\",\"value\":\"word-previous\",\"modifiers\":["
    "\"alt\"],\"collapse\":true},{\"key\":\"right\",\"action\":\"move\",\"value\":\"word-next\",\"modifiers\":[\"alt\"],\""
    "collapse\":true},{\"key\":\"left\",\"action\":\"move\",\"value\":\"char-previous\",\"modifiers\":[\"shift\"],\"ext"
    "end\":true},{\"key\":\"right\",\"action\":\"move\",\"value\":\"char-next\",\"modifiers\":[\"shift\"],\"extend\":tru"
    "e},{\"key\":\"up\",\"action\":\"move\",\"value\":\"row-up\",\"modifiers\":[\"shift\"],\"extend\":true},{\"key\":\"dow"
    "n\",\"action\":\"move\",\"value\":\"row-down\",\"modifiers\":[\"shift\"],\"extend\":true},{\"key\":\"home\",\"action"
    "\":\"move\",\"value\":\"line-start\",\"modifiers\":[\"shift\"],\"extend\":true},{\"key\":\"end\",\"action\":\"move\","
    "\"value\":\"line-end\",\"modifiers\":[\"shift\"],\"extend\":true},{\"key\":\"left\",\"action\":\"move\",\"value\":\"w"
    "ord-previous\",\"modifiers\":[\"control\",\"shift\"],\"extend\":true},{\"key\":\"right\",\"action\":\"move\",\"val"
    "ue\":\"word-next\",\"modifiers\":[\"control\",\"shift\"],\"extend\":true},{\"key\":\"backspace\",\"action\":\"comm"
    "and\",\"value\":\"delete-backward\"},{\"key\":\"delete\",\"action\":\"command\",\"value\":\"delete-forward\"},{\"k"
    "ey\":\"enter\",\"action\":\"command\",\"value\":\"insert-newline\"},{\"key\":\"enter\",\"action\":\"command\",\"valu"
    "e\":\"insert-newline\",\"modifiers\":[\"shift\"]},{\"key\":\"a\",\"action\":\"command\",\"value\":\"select-all\",\"m"
    "odifiers\":[\"control\"]},{\"key\":\"z\",\"action\":\"command\",\"value\":\"undo\",\"modifiers\":[\"control\"]},{\"k"
    "ey\":\"y\",\"action\":\"command\",\"value\":\"redo\",\"modifiers\":[\"control\"]},{\"key\":\"z\",\"action\":\"command\""
    ",\"value\":\"redo\",\"modifiers\":[\"control\",\"shift\"]},{\"key\":\"f\",\"modifiers\":[\"control\"],\"action\":\"en"
    "ter\",\"nextMode\":1},{\"key\":\"f2\",\"action\":\"enter\",\"nextMode\":1}]}],\"initialMode\":",
    "},\"repaintUs\":16666,\"readOnly\":",
    ",\"text\":\"",
    "\"}"};


/* The page for a day: the old prompt goes, a new one holds the day's text, with no history before it. */
static bool make_page(Exhibit *exhibit, Page *page, bool read_only, const char *text, size_t length)
{
    char old[sizeof page->prompt_id];
    snprintf(old, sizeof old, "%s", page->prompt_id);
    snprintf(page->prompt_id, sizeof page->prompt_id, "page%u", ++page->generation);
    exhibit_command(exhibit, "{\"op\":\"remove\",\"id\":\"%s\"}", old);
    page->card_sent = false;   /* a new page on a card is covered by the next feed */
    Sb c = {0};
    sb_str(&c, prompt_piece[0]);
    sb_str(&c, page->prompt_id);
    sb_str(&c, prompt_piece[1]);
    sb_str(&c, exhibit->card ? "0" : "1");
    sb_str(&c, prompt_piece[2]);
    sb_str(&c, prompt_piece[3]);
    sb_str(&c, page->focus_mode ? "1" : "0");
    sb_str(&c, prompt_piece[4]);
    sb_str(&c, read_only ? "true" : "false");
    sb_str(&c, prompt_piece[5]);
    sb_quote(&c, text, length);
    sb_str(&c, prompt_piece[6]);
    const bool ok = !c.bad && quiet(exhibit, c.p, c.n);
    free(c.p);
    if (ok) exhibit_command(exhibit, "{\"op\":\"focus\",\"id\":\"%s\"}", page->prompt_id);
    page->has_cell = false;
    return ok;
}

/* The loaded day's page from its file. */
static void install_day(Exhibit *exhibit, Page *page, int day)
{
    char *text = NULL;
    size_t length = 0;
    time_t saved = 0;
    const int state = read_day(page, day, &text, &length, &saved);
    free(page->text);
    page->text = text ? text : calloc(1, 1);
    page->text_len = length;
    page->state = state;
    page->loaded = day;
    page->saved_hash = page->seen_hash = fnv(page->text ? page->text : "", length);
    page->saved_len = length;
    page->saved_time = state == DAY_LOADED ? saved : 0;
    page->words = count_words(page->text ? page->text : "", length);
    page->too_long = page->save_failed = false;
    page->dirty_at = 0;
    if (state == DAY_UNREADABLE) {
        Day *d = day_add(page, day);
        if (d) d->unreadable = true;
    }
    page->page_ready = page->text && make_page(exhibit, page, state == DAY_UNREADABLE || !page->have_dir, page->text, length);
    page->started = false;
    page->view_dirty = page->counts_dirty = true;
}

/* ---- reading the scene --------------------------------------------------------------------- */

static double number(const ArgandJson *json, uint32_t token, double fallback)
{
    const ArgandJsonToken *t = token == ARGAND_JSON_NONE ? NULL : argand_json_token(json, token);
    return t && t->type == ARGAND_JSON_NUMBER ? t->number : fallback;
}

static uint32_t path3(const ArgandJson *json, const char *a, const char *b, const char *c)
{
    uint32_t at = argand_json_field(json, 0, a);
    if (at != ARGAND_JSON_NONE) at = argand_json_field(json, at, b);
    if (at != ARGAND_JSON_NONE && c) at = argand_json_field(json, at, c);
    return at;
}

/* The editor text and its lines, counted. */
static void take_text(Page *page, const char *text, size_t length, bool *line_added, int *removed)
{
    int lines = 1, characters = 0;
    for (size_t i = 0; i < length; ++i) {
        if (((unsigned char)text[i] & 0xc0u) != 0x80u) ++characters;
        if (text[i] == '\n') ++lines;
    }
    *removed = page->characters > characters ? page->characters - characters : 0;
    *line_added = lines > page->lines;
    page->lines = lines;
    page->characters = characters;
}

static bool is_edge(const char *s, const char *want) { return !strcmp(s, want); }

static void split_event(const char *event, char *id, size_t id_size, const char **kind)
{
    id[0] = 0;
    *kind = "";
    if (strncmp(event, "/element/", 9)) return;
    const char *slash = strchr(event + 9, '/');
    if (!slash) return;
    const size_t n = (size_t)(slash - (event + 9));
    if (n >= id_size) return;
    memcpy(id, event + 9, n);
    id[n] = 0;
    *kind = slash + 1;
}

static int cell_of(const char *id, char letter, int count)
{
    if (id[0] != letter || !id[1]) return -1;
    char *end;
    const long n = strtol(id + 1, &end, 10);
    return *end || n < 0 || n >= count ? -1 : (int)n;
}

static int grid_origin(const Page *page)
{
    int y;
    unsigned m, d;
    civil_from_days(page->sel, &y, &m, &d);
    const int first = days_from_civil(y, m, 1);
    return first - weekday(first);
}

/* What one frame owes the scene: handle the new events, acknowledge them, read the page's text. */
static void read_scene(Exhibit *exhibit, Page *page, ArgandTimeUs now)
{
    if (argand_scene_snapshot(exhibit->scene, page->writer)) return;
    ArgandJson *json = NULL;
    const ArgandJsonLimits limits = {.bytes = (size_t)1 << 23, .tokens = (size_t)1 << 20, .depth = 64};
    if (argand_json_parse(NULL, argand_json_writer_view(page->writer), &limits, &json, NULL)) return;
    page->last_snapshot = now;
    page->touched = false;

    uint64_t acks[MAX_BATCH];
    ArgandTimeUs edits[MAX_BATCH], effects[MAX_BATCH];
    int ack_count = 0, edit_count = 0, effect_count = 0;
    bool edited = false, toggled = false;
    int clicked_day = 0;
    bool clicked = false;
    /* A focus command is dropped while the page has no geometry (the card in the hall is small), and the page
     * stays the focus unless the focus button holds it: ask again whenever nothing is focused. */
    {
        const uint32_t live = argand_json_field(json, 0, "live"), focus = live == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, live, "focus");
        if (focus == ARGAND_JSON_NONE || argand_json_token(json, focus)->type == ARGAND_JSON_NULL)
            exhibit_command(exhibit, "{\"op\":\"focus\",\"id\":\"%s\"}", page->prompt_id);
    }
    const uint32_t intents = argand_json_field(json, 0, "intents");
    for (uint32_t i = intents == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(json, intents); i != ARGAND_JSON_NONE; i = argand_json_after(json, intents, i)) {
        const uint64_t id = (uint64_t)number(json, argand_json_field(json, i, "id"), 0);
        if (ack_count < MAX_BATCH) acks[ack_count++] = id;
        if (id <= page->last_intent) continue;
        page->last_intent = id;
        const uint32_t event_token = argand_json_field(json, i, "event");
        char event[160], element[40];
        size_t event_length = 0;
        const char *kind;
        if (event_token == ARGAND_JSON_NONE || argand_json_string(json, event_token, event, sizeof event, &event_length)) continue;
        split_event(event, element, sizeof element, &kind);
        const ArgandTimeUs at = (ArgandTimeUs)number(json, argand_json_field(json, i, "atUs"), (double)now);
        const bool mine = is_edge(element, page->prompt_id);
        if (mine && is_edge(kind, "editor-changed")) {
            edited = true;
            if (edit_count < MAX_BATCH) edits[edit_count++] = at;
        } else if (mine && is_edge(kind, "input-effect")) {
            const uint32_t payload = argand_json_field(json, i, "payload"), cell = payload == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, payload, "cell");
            if (cell == ARGAND_JSON_NONE) continue;
            const uint32_t effect_kind = argand_json_field(json, payload, "kind");
            const int x = (int)number(json, cell + 1, 0), y = (int)number(json, cell + 2, 0);
            const double intensity = number(json, argand_json_field(json, payload, "intensity"), 0.5);
            page->caret_x = x + 1;
            page->caret_y = y;
            page->left = page->has_cell && page->left < x ? page->left : x;
            page->has_cell = true;
            if (effect_count < MAX_BATCH) effects[effect_count++] = at;
            weather(exhibit, page, argand_json_string_equal(json, effect_kind, "pasted") ? &pasted_weather
                                   : argand_json_string_equal(json, effect_kind, "deleted") ? &deleted_weather : &typed_weather, x, y, at, intensity);
        } else if (is_edge(element, "focus-toggle") && is_edge(kind, "activated")) {
            toggled = true;
        } else if (is_edge(kind, "item-changed")) {
            int c = cell_of(element, 'c', 42), r = cell_of(element, 'r', RESULT_ROWS);
            if (c >= 0) { clicked = true; clicked_day = grid_origin(page) + c; }
            else if (r >= 0 && page->result_day[r]) { clicked = true; clicked_day = page->result_day[r]; }
        }
    }
    {
        const uint32_t saved = path3(json, "live", "saved", NULL);
        const uint32_t mine = saved == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, saved, page->prompt_id);
        const int mode = (int)number(json, mine == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, mine, "mode"), page->mode_of_prompt);
        if (mode != page->mode_of_prompt) {
            page->mode_of_prompt = mode;
            toggled = !toggled;
            /* both at once cancel, as two presses would */
        }
        /* The text of the page this day holds, and only of it. */
        const uint32_t text = mine == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, mine, "text");
        if (page->page_ready && text != ARGAND_JSON_NONE && argand_json_token(json, text)->type == ARGAND_JSON_STRING) {
            const ArgandJsonToken *t = argand_json_token(json, text);
            char *buffer = malloc((size_t)(t->end - t->start) + 1);
            size_t length = 0;
            if (buffer && !argand_json_string(json, text, buffer, (size_t)(t->end - t->start) + 1, &length)) {
                const uint64_t hash = fnv(buffer, length);
                if (hash != page->seen_hash || length != page->text_len) {
                    bool line_added = false;
                    int removed = 0;
                    take_text(page, buffer, length, &line_added, &removed);
                    free(page->text);
                    page->text = buffer;
                    page->text_len = length;
                    page->seen_hash = hash;
                    page->words = count_words(buffer, length);
                    page->too_long = length > ENTRY_LIMIT;
                    page->dirty_at = now;
                    page->counts_dirty = true;
                    page->view_dirty = true;
                    page->started = true;
                    buffer = NULL;
                    /* A line break and a deletion raise "editor-changed" but no input-effect: weather
                     * for them where the caret was, which the records before tell. */
                    bool silent = false;
                    for (int k = 0; k < edit_count; ++k) {
                        bool matched = false;
                        for (int e = 0; e < effect_count; ++e) matched |= effects[e] == edits[k];
                        silent |= !matched;
                    }
                    if (edited && silent && page->has_cell && edit_count) {
                        const ArgandTimeUs when = edits[edit_count - 1];
                        if (line_added) {
                            weather(exhibit, page, &break_weather, page->caret_x, page->caret_y, when, 0.8);
                            page->caret_x = page->left;
                            ++page->caret_y;
                        } else if (removed && page->caret_x > page->left) {
                            const int step = removed < page->caret_x - page->left ? removed : page->caret_x - page->left;
                            page->caret_x -= step;
                            weather(exhibit, page, &deleted_weather, page->caret_x, page->caret_y, when, 0.6);
                        }
                    }
                }
            }
            free(buffer);
        }
    }
    argand_json_destroy(json);

    if (ack_count) {
        char batch[MAX_BATCH * 40 + 8];
        int n = snprintf(batch, sizeof batch, "[");
        for (int i = 0; i < ack_count; ++i) n += snprintf(batch + n, sizeof batch - (size_t)n, "%s{\"op\":\"ack-intent\",\"id\":%llu}", i ? "," : "", (unsigned long long)acks[i]);
        snprintf(batch + n, sizeof batch - (size_t)n, "]");
        exhibit_command(exhibit, "%s", batch);
    }
    if (toggled) {
        page->focus_mode = !page->focus_mode;
        page->focus_at = now;
        exhibit_command(exhibit, "{\"op\":\"focus\",\"id\":\"%s\"}", page->prompt_id);
    }
    if (clicked && clicked_day <= page->today && clicked_day >= MIN_DAY && clicked_day != page->loaded) {
        page->sel = clicked_day;
        page->view_dirty = true;
    }
}

/* ---- saving ------------------------------------------------------------------------------- */

static bool is_dirty(const Page *page)
{
    return page->page_ready && page->state != DAY_UNREADABLE && page->have_dir &&
           (page->seen_hash != page->saved_hash || page->text_len != page->saved_len);
}

/* Write the page if it has changed. False only when it could not be written. */
static bool save_page(Page *page, ArgandTimeUs now)
{
    if (!is_dirty(page)) return true;
    time_t when = 0;
    if (page->too_long || !save_day(page, page->loaded, page->text ? page->text : "", page->text_len, &when)) {
        page->save_failed = true;
        page->retry_at = now + RETRY_US;
        page->counts_dirty = true;
        return false;
    }
    page->saved_hash = page->seen_hash;
    page->saved_len = page->text_len;
    page->saved_time = when;
    page->state = DAY_LOADED;
    page->save_failed = false;
    Day *day = day_add(page, page->loaded);
    if (day) { day->bytes = (long)page->text_len; day->saved = when; day->unreadable = false; }
    page->counts_dirty = page->view_dirty = true;
    return true;
}

static void close_page(Exhibit *exhibit)
{
    Page *page = exhibit->data;
    if (!page) return;
    if (exhibit->scene && !exhibit->failed) {
        read_scene(exhibit, page, page->last_snapshot);
        (void)save_page(page, page->last_snapshot);
    }
    argand_json_writer_destroy(page->writer);
    for (size_t i = 0; i < page->cache_count; ++i) free(page->cache[i]);
    free(page->cache);
    free(page->matches);
    free(page->days);
    free(page->text);
    free(page);
    exhibit->data = NULL;
}

/* ---- search ------------------------------------------------------------------------------------ */

static const char *find_nocase(const char *hay, size_t n, const char *needle, size_t m)
{
    if (!m || m > n) return NULL;
    for (size_t i = 0; i + m <= n; ++i) {
        size_t k = 0;
        while (k < m) {
            unsigned char a = (unsigned char)hay[i + k], b = (unsigned char)needle[k];
            if (a >= 'A' && a <= 'Z') a = (unsigned char)(a + 32);
            if (b >= 'A' && b <= 'Z') b = (unsigned char)(b + 32);
            if (a != b) break;
            ++k;
        }
        if (k == m) return hay + i;
    }
    return NULL;
}

static void search_reset(Page *page)
{
    for (size_t i = 0; i < page->cache_count; ++i) free(page->cache[i]);
    free(page->cache);
    page->cache = NULL;
    page->cache_count = 0;
    free(page->matches);
    page->matches = NULL;
    page->match_count = page->cursor = 0;
    page->query_len = 0;
    page->query[0] = 0;
    page->searching = false;
    memset(page->result_day, 0, sizeof page->result_day);
}

/* The days whose page holds the words. The day on screen is searched as it is now, the rest as the files have it. */
static void search_run(Page *page)
{
    page->search_changed = false;
    free(page->matches);
    page->matches = NULL;
    page->match_count = 0;
    if (!page->days) return;
    if (!page->cache) {
        page->cache = calloc(page->day_count ? page->day_count : 1, sizeof *page->cache);
        if (!page->cache) return;
        page->cache_count = page->day_count;
        size_t budget = (size_t)64 << 20;
        for (size_t i = 0; i < page->day_count; ++i) {
            size_t length;
            time_t saved;
            if (page->days[i].unreadable || !page->days[i].bytes || (size_t)page->days[i].bytes > budget) continue;
            if (read_day(page, page->days[i].number, &page->cache[i], &length, &saved) != DAY_LOADED) { free(page->cache[i]); page->cache[i] = NULL; continue; }
            budget -= length;
        }
    }
    page->matches = malloc((page->day_count + 1) * sizeof *page->matches);
    if (!page->matches || !page->query_len) return;
    for (size_t i = page->day_count; i-- > 0;) {
        const char *text = page->cache[i];
        size_t length = text ? strlen(text) : 0;
        if (page->days[i].number == page->loaded && page->text) { text = page->text; length = page->text_len; }
        if (text && find_nocase(text, length, page->query, page->query_len)) page->matches[page->match_count++] = (int)i;
    }
    if (page->cursor >= page->match_count) page->cursor = page->match_count ? page->match_count - 1 : 0;
}

static bool day_matches(const Page *page, int number)
{
    if (!page->searching || !page->matches) return false;
    for (size_t i = 0; i < page->match_count; ++i)
        if (page->days[page->matches[i]].number == number) return true;
    return false;
}

/* ---- keys ------------------------------------------------------------------------------------------ */

static void move_day(Page *page, int by)
{
    const int to = page->sel + by;
    if (to > page->today || to < MIN_DAY) return;
    page->sel = to;
    page->view_dirty = true;
}

static void move_month(Page *page, int by)
{
    int y;
    unsigned m, d;
    civil_from_days(page->sel, &y, &m, &d);
    int month = (int)m - 1 + by, year = y + (month >= 0 ? month / 12 : -((11 - month) / 12));
    month = ((month % 12) + 12) % 12;
    const int first = days_from_civil(year, (unsigned)month + 1u, 1);
    const int next = days_from_civil(month == 11 ? year + 1 : year, month == 11 ? 1u : (unsigned)month + 2u, 1);
    int to = first + (int)d - 1;
    if (to >= next) to = next - 1;
    if (to > page->today) to = page->today;
    if (to < MIN_DAY) return;
    page->sel = to;
    page->view_dirty = true;
}

static void go_mode(Page *page, int mode)
{
    if (mode == page->mode) return;
    page->mode = mode;
    if (mode == MODE_SEARCH) {
        page->searching = true;
        page->search_changed = true;
    }
    page->view_dirty = true;
}

static void walk_matches(Page *page, int by)
{
    if (!page->match_count) return;
    const long to = (long)page->cursor + by;
    if (to < 0 || to >= (long)page->match_count) return;
    page->cursor = (size_t)to;
    page->sel = page->days[page->matches[page->cursor]].number;
    page->view_dirty = true;
}

static bool printable_key(const ArgandKeyInput *key)
{
    return key->key >= 0x20 && key->key < 0x110000 && !(key->modifiers & (ARGAND_MOD_CONTROL | ARGAND_MOD_ALT | ARGAND_MOD_SUPER));
}

static void query_add(Page *page, const char *text, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        const unsigned char c = (unsigned char)text[i];
        if (c < 0x20 || c == 0x7f) continue;
        if (page->query_len + 1 >= sizeof page->query) break;
        page->query[page->query_len++] = (char)c;
    }
    page->query[page->query_len] = 0;
    page->search_changed = true;
    page->view_dirty = true;
}

static void query_back(Page *page)
{
    if (!page->query_len) return;
    do --page->query_len; while (page->query_len && ((unsigned char)page->query[page->query_len] & 0xc0u) == 0x80u);
    page->query[page->query_len] = 0;
    page->search_changed = true;
    page->view_dirty = true;
}

/* Sees every event before the scene does. Page Up and Down, Tab, F3 and the days' own keys are the room's;
 * the rest is the page's typing. It records what it wants and the feed acts on it. */
static bool input(Exhibit *exhibit, const ArgandEvent *event)
{
    Page *page = exhibit->data;
    if (!page) return false;
    if (event->kind == ARGAND_EVENT_PASTE && !event->data.text.count) return page->mode == MODE_SEARCH;     /* only a question (argand_tree_takes_text) */
    page->touched = true;
    if (event->kind == ARGAND_EVENT_TEXT || event->kind == ARGAND_EVENT_PASTE) {
        if (page->mode != MODE_SEARCH) return false;
        if (page->skip_text) { page->skip_text = false; return true; }
        query_add(page, event->data.text.data, event->data.text.count);
        return true;
    }
    if (event->kind != ARGAND_EVENT_KEY) return false;
    const ArgandKeyInput key = event->data.key;
    const uint32_t mods = key.modifiers & (ARGAND_MOD_SHIFT | ARGAND_MOD_ALT | ARGAND_MOD_CONTROL | ARGAND_MOD_SUPER);
    const bool press = key.state != ARGAND_KEY_RELEASE, plain = mods == 0, shifted = mods == ARGAND_MOD_SHIFT;
    page->skip_text = false;

    if (key.key == ARGAND_KEY_PAGE_UP || key.key == ARGAND_KEY_PAGE_DOWN) {
        if (press && (plain || shifted)) {
            if (shifted) move_month(page, key.key == ARGAND_KEY_PAGE_UP ? -1 : 1); else move_day(page, key.key == ARGAND_KEY_PAGE_UP ? -1 : 1);
        }
        return plain || shifted;
    }
    if (key.key == ARGAND_KEY_F3 && plain) {
        if (press) {
            if (page->mode == MODE_SEARCH || page->searching) { search_reset(page); go_mode(page, MODE_WRITE); page->view_dirty = true; }
            else go_mode(page, MODE_SEARCH);
        }
        return true;
    }
    if (page->mode == MODE_SEARCH) {
        if (!press) return true;
        if (key.key == ARGAND_KEY_ENTER) { page->open_match = true; go_mode(page, MODE_WRITE); }
        else if (key.key == ARGAND_KEY_TAB) go_mode(page, MODE_WRITE);
        else if (key.key == ARGAND_KEY_BACKSPACE) query_back(page);
        else if (key.key == ARGAND_KEY_DOWN) walk_matches(page, 1);
        else if (key.key == ARGAND_KEY_UP) walk_matches(page, -1);
        else if (key.key == 'u' && mods == ARGAND_MOD_CONTROL) { page->query_len = 0; page->query[0] = 0; page->search_changed = page->view_dirty = true; }
        else if (printable_key(&key) && (plain || shifted)) {
            /* A typing key the room uses is not followed by its text: the letter is the key's. */
            char bytes[4];
            const uint32_t c = key.key;
            size_t n = 0;
            if (c < 0x80) bytes[n++] = (char)c;
            else if (c < 0x800) { bytes[n++] = (char)(0xc0 | (c >> 6)); bytes[n++] = (char)(0x80 | (c & 0x3f)); }
            else if (c < 0x10000) { bytes[n++] = (char)(0xe0 | (c >> 12)); bytes[n++] = (char)(0x80 | ((c >> 6) & 0x3f)); bytes[n++] = (char)(0x80 | (c & 0x3f)); }
            else { bytes[n++] = (char)(0xf0 | (c >> 18)); bytes[n++] = (char)(0x80 | ((c >> 12) & 0x3f)); bytes[n++] = (char)(0x80 | ((c >> 6) & 0x3f)); bytes[n++] = (char)(0x80 | (c & 0x3f)); }
            if (c < 0xd800 || c > 0xdfff) query_add(page, bytes, n);
        }
        return true;
    }
    if (key.key == ARGAND_KEY_TAB && plain) {
        if (press) go_mode(page, page->mode == MODE_DAYS ? MODE_WRITE : MODE_DAYS);
        return true;
    }
    if (page->mode == MODE_DAYS) {
        if (key.key == ARGAND_KEY_LEFT || key.key == ARGAND_KEY_RIGHT || key.key == ARGAND_KEY_UP || key.key == ARGAND_KEY_DOWN ||
            key.key == ARGAND_KEY_HOME || key.key == ARGAND_KEY_END || key.key == ARGAND_KEY_ENTER || key.key == ARGAND_KEY_BACKSPACE || key.key == ARGAND_KEY_DELETE) {
            if (press && (plain || shifted)) {
                if (key.key == ARGAND_KEY_LEFT) move_day(page, -1);
                else if (key.key == ARGAND_KEY_RIGHT) move_day(page, 1);
                else if (key.key == ARGAND_KEY_UP) move_day(page, -7);
                else if (key.key == ARGAND_KEY_DOWN) move_day(page, 7);
                else if (key.key == ARGAND_KEY_HOME) { page->sel = page->today; page->view_dirty = true; }
                else if (key.key == ARGAND_KEY_ENTER) go_mode(page, MODE_WRITE);
            }
            return true;
        }
        if (key.key == '/' && press && plain) {
            go_mode(page, MODE_SEARCH);
            return true;
        }
        /* Anything else typed is for the page. */
        if (press && printable_key(&key)) go_mode(page, MODE_WRITE);
    }
    return false;
}

/* ---- the screen ------------------------------------------------------------------------------------ */

#define INK_FAINT 0x633b5d
#define INK_DIM 0x9d6d90
#define INK_TEXT 0xe2c1d1
#define INK_BRIGHT 0xfff1ea
#define INK_A 0xc465f5
#define INK_C 0xff8b3d
#define INK_WARN 0xf7c65f
#define INK_LINE 0x452742

enum { INVITE_NONE, INVITE_FIRST, INVITE_NEW, INVITE_EMPTY_DAY, INVITE_UNREADABLE, INVITE_NO_PLACE, INVITE_COVER_WORDS, INVITE_COVER_NEW };

static void put_color(Sb *s, uint32_t hex, double alpha)
{
    sb_fmt(s, "\"#%06x%02x\"", (unsigned)hex, (int)(255.0 * clamp01(alpha) + 0.5));
}

/* A control style with one colour for every state. */
static void flat(Sb *s, uint32_t fg, double fa, int bg, double ba)
{
    for (int i = 0; i < 3; ++i) {
        sb_fmt(s, "%s\"%s\":{\"foreground\":", i ? "," : "{", i == 0 ? "normal" : i == 1 ? "focused" : "engaged");
        put_color(s, fg, fa);
        if (bg >= 0) { sb_str(s, ",\"background\":"); put_color(s, (uint32_t)bg, ba); }
        sb_str(s, "}");
    }
    sb_str(s, ",\"marks\":{\"itemOff\":\"\",\"itemOn\":\"\"}}");
}

static double level_of(long bytes)
{
    return clamp01(log(1.0 + (double)bytes / 6.0) / log(1.0 + 800.0));
}

/* The glyph of a day: a dot for nothing, then stars that grow with what was written. */
static const char *star_of(long bytes, bool unreadable)
{
    if (unreadable) return "\xc3\x97";               /* x */
    if (bytes <= 0) return "\xc2\xb7";               /* middle dot */
    const double level = level_of(bytes);
    return level < 0.3 ? "\xe2\x8b\x86" : level < 0.55 ? "\xe2\x9c\xa7" : "\xe2\x9c\xa6";   /* star operator, white and black four-pointed stars */
}

static bool compact_of(const Exhibit *exhibit)
{
    return exhibit->size.columns && (exhibit->size.columns < 64 || exhibit->size.rows < 16);
}

static int days_written(const Page *page)
{
    int n = 0;
    for (size_t i = 0; i < page->day_count; ++i) n += page->days[i].bytes > 0 && !page->days[i].unreadable;
    return n;
}

static long bytes_of(const Page *page, int day)
{
    if (day == page->loaded && page->page_ready && page->state != DAY_UNREADABLE) return (long)page->text_len;
    const Day *d = day_find(page, day);
    return d ? d->bytes : 0;
}

static bool unreadable_day(const Page *page, int day)
{
    if (day == page->loaded && page->page_ready) return page->state == DAY_UNREADABLE;
    const Day *d = day_find(page, day);
    return d && d->unreadable;
}

static void day_cell(Sb *out, const Page *page, int cell, int origin, unsigned month, double vis)
{
    const int day = origin + cell;
    int y;
    unsigned m, d;
    civil_from_days(day, &y, &m, &d);
    sb_fmt(out, "{\"op\":\"item\",\"id\":\"c%d\",\"label\":", cell);
    if (m != month) {
        sb_str(out, "\"    \",\"style\":");
        flat(out, INK_FAINT, 0.0, -1, 0);
        sb_str(out, "}");
        return;
    }
    const bool future = day > page->today, today = day == page->today, selected = day == page->sel;
    const long bytes = future ? 0 : bytes_of(page, day);
    const bool bad = !future && unreadable_day(page, day);
    const bool lit = day_matches(page, day);
    uint32_t color = INK_DIM;
    double alpha = 0.55;
    if (future) { color = INK_FAINT; alpha = 0.8; }
    else if (bytes > 0) { color = INK_BRIGHT; alpha = 0.4 + 0.6 * level_of(bytes); }
    if (bad) { color = INK_WARN; alpha = 0.8; }
    if (today && !future) { color = INK_A; alpha = bytes > 0 ? 1.0 : 0.85; }
    if (page->searching) {
        if (lit) { color = INK_C; alpha = 1.0; } else alpha *= 0.35;
    }
    if (selected) { color = INK_BRIGHT; alpha = 1.0; }
    sb_fmt(out, "\"%2u %s\",\"style\":", d, future ? " " : star_of(bytes, bad));
    flat(out, color, alpha * vis, selected ? INK_LINE : -1, vis);
    sb_str(out, "}");
}

/* One line of the page around the first match, for the results. */
static void snippet(const char *text, size_t length, const char *query, size_t query_length, int width, char *out, size_t size)
{
    out[0] = 0;
    const char *at = find_nocase(text, length, query, query_length);
    if (!at) return;
    size_t start = (size_t)(at - text);
    const size_t before = 8;
    start = start > before ? start - before : 0;
    while (start < length && ((unsigned char)text[start] & 0xc0u) == 0x80u) ++start;
    size_t n = 0;
    int cells = 0;
    if (start) { n += (size_t)snprintf(out + n, size - n, "\xe2\x80\xa6"); ++cells; }
    for (size_t i = start; i < length && cells < width && n + 5 < size; ++i) {
        unsigned char c = (unsigned char)text[i];
        if (c == '\n' || c == '\t' || c == '\r') c = ' ';
        if ((c & 0xc0u) != 0x80u) {
            if (c == ' ' && n && out[n - 1] == ' ') continue;
            ++cells;
        }
        out[n++] = (char)c;
    }
    out[n] = 0;
}

static void saved_words(const Page *page, char *out, size_t size)
{
    char when[40] = "";
    if (page->saved_time) {
        struct tm local;
        const time_t t = page->saved_time;
        if (localtime_r(&t, &local)) {
            /* the day of the clock, not of ARGAND_KIT_TODAY: the file's time is the clock's */
            const time_t now = time(NULL);
            struct tm here;
            const bool same = localtime_r(&now, &here) && here.tm_year == local.tm_year && here.tm_yday == local.tm_yday;
            if (same) snprintf(when, sizeof when, "saved %02d:%02d", local.tm_hour, local.tm_min);
            else snprintf(when, sizeof when, "saved %d-%02d-%02d %02d:%02d", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min);
        }
    }
    snprintf(out, size, "%d word%s%s%s", page->words, page->words == 1 ? "" : "s", when[0] ? "   " : "", when);
}

/* The words and the time of the last save, under the page; or the strip of the last days on a card. */
static void send_counts(Exhibit *exhibit, Page *page)
{
    page->counts_dirty = false;
    char line[200];
    uint32_t color = INK_DIM;
    if (!page->have_dir) snprintf(line, sizeof line, "not kept: no place for the journal");
    else if (page->state == DAY_UNREADABLE) snprintf(line, sizeof line, "unreadable   left exactly as it is");
    else if (compact_of(exhibit)) {
        size_t n = 0;
        for (int back = 13; back >= 0 && n + 8 < sizeof line; --back)
            n += (size_t)snprintf(line + n, sizeof line - n, "%s", star_of(bytes_of(page, page->today - back), false));
        snprintf(line + n, sizeof line - n, "   %d days", days_written(page));
    } else {
        saved_words(page, line, sizeof line);
        if (page->save_failed) { color = INK_WARN; snprintf(line + strlen(line), sizeof line - strlen(line), "   could not save"); }
        else if (page->too_long) { color = INK_WARN; snprintf(line + strlen(line), sizeof line - strlen(line), "   over 1 MB: not kept"); }
    }
    Sb s = {0};
    sb_fmt(&s, "{\"op\":\"label\",\"id\":\"counts\",\"text\":\"%s\",\"foreground\":", line);
    put_color(&s, color, page->vis);
    sb_str(&s, "}");
    if (!s.bad) exhibit_command(exhibit, "%s", s.p);
    free(s.p);
}

static int invite_kind(const Exhibit *exhibit, const Page *page)
{
    if (!page->have_dir) return INVITE_NO_PLACE;
    if (exhibit->card) {
        if (page->state == DAY_UNREADABLE) return INVITE_UNREADABLE;
        if (page->words) return INVITE_COVER_WORDS;
        return days_written(page) ? INVITE_COVER_NEW : INVITE_FIRST;
    }
    if (page->state == DAY_UNREADABLE) return INVITE_UNREADABLE;
    if (page->text_len) return INVITE_NONE;
    if (days_written(page) == 0 && page->loaded == page->today) return INVITE_FIRST;
    return page->loaded == page->today ? INVITE_NEW : INVITE_EMPTY_DAY;
}

static void invite_text(int kind, int words, bool compact, char *out, size_t size)
{
    const char *lead = compact ? "" : "\\n\\n";
    switch (kind) {
    case INVITE_FIRST:
#ifdef ARGAND_KIT_WEB_PAGE
        snprintf(out, size, "%sA page for each day, kept as plain text in this browser. Begin anywhere.", lead); break;
#else
        snprintf(out, size, "%sA page for each day, kept as plain text on this machine. Begin anywhere.", lead); break;
#endif
    case INVITE_NEW: snprintf(out, size, "%sA new page. Begin anywhere.", lead); break;
    case INVITE_EMPTY_DAY: snprintf(out, size, "%sNothing was written on this day.", lead); break;
    case INVITE_UNREADABLE:
        snprintf(out, size, "%sThis day's file cannot be read here: it is not plain text, or it is over 1 MB. It is left exactly as it is.", lead); break;
    case INVITE_NO_PLACE: snprintf(out, size, "%sThere is no place to keep a journal, so nothing written here is saved.", lead); break;
    case INVITE_COVER_WORDS: snprintf(out, size, "%s%d word%s so far.", lead, words, words == 1 ? "" : "s"); break;
    case INVITE_COVER_NEW: snprintf(out, size, "%sA page for today.", lead); break;
    default: out[0] = 0; break;
    }
}

/* Everything the person sees that is not the page itself. Text that came from the journal goes by quiet(). */
static void send_view(Exhibit *exhibit, Page *page, ArgandTimeUs now)
{
    page->view_dirty = false;
    const double vis = page->vis;
    const bool compact = compact_of(exhibit);
    int y;
    unsigned m, d;
    civil_from_days(page->sel, &y, &m, &d);
    const int origin = grid_origin(page);

    /* layout class: the hall's small card keeps the date, the page and the strip of days */
    static const char *const wide_body =
        "{\"op\":\"box\",\"id\":\"body\",\"items\":[{\"growColumns\":true},{\"columns\":{\"min\":34,\"max\":100,\"bounded\":true},\"growColumns\":true,\"growRows\":true},"
        "{\"columns\":{\"min\":32,\"max\":36,\"bounded\":true},\"growRows\":true},{\"growColumns\":true}]}";
    static const char *const card_body =
        "{\"op\":\"box\",\"id\":\"body\",\"items\":[{\"columns\":{\"min\":0,\"max\":0,\"bounded\":true}},{\"growColumns\":true,\"growRows\":true},"
        "{\"columns\":{\"min\":0,\"max\":0,\"bounded\":true}},{\"columns\":{\"min\":0,\"max\":0,\"bounded\":true}}]}";
    if (page->look != (compact ? LOOK_CARD : LOOK_PAGE) || !page->started_view) {
        page->look = compact ? LOOK_CARD : LOOK_PAGE;
        page->started_view = true;
        exhibit_command(exhibit, "%s", compact ? card_body : wide_body);
        exhibit_command(exhibit,
            "[{\"op\":\"box\",\"id\":\"left\",\"items\":[{\"rows\":{\"min\":%d,\"max\":%d,\"bounded\":true},\"growColumns\":true},{\"growColumns\":true,\"growRows\":true}]},"
            "{\"op\":\"box\",\"id\":\"datebar\",\"items\":[{\"columns\":{\"min\":%d,\"max\":%d,\"bounded\":true},\"growRows\":true},{\"growColumns\":true,\"growRows\":true}]}]",
            compact ? 1 : 3, compact ? 1 : 8, compact ? 0 : 8, compact ? 0 : 22);
    }

    Sb s = {0};
    sb_str(&s, "[");
    /* the head */
    const char *hint = page->mode == MODE_SEARCH ? "type to search   \xe2\x86\x91\xe2\x86\x93 matches   enter keep   f3 clear"
                     : page->mode == MODE_DAYS ? "\xe2\x86\x90\xe2\x86\x92 day   \xe2\x86\x91\xe2\x86\x93 week   home today   / search   enter write"
                     : "pgup pgdn day   tab days   f3 search   ctrl+z undo";
    sb_fmt(&s, "{\"op\":\"label\",\"id\":\"title\",\"text\":\"%s\",\"foreground\":", compact ? "S T A R W R I T E" : "S T A R W R I T E   J O U R N A L"); put_color(&s, INK_DIM, vis);
    sb_fmt(&s, "},{\"op\":\"label\",\"id\":\"hint\",\"text\":\"%s\",\"foreground\":", compact || exhibit->size.columns < 100 ? "" : hint); put_color(&s, INK_FAINT, vis);
    /* the date */
    char big[96], month_line[80], since[48];
    if (compact) snprintf(big, sizeof big, "%s %u %s", weekday_names[weekday(page->sel)], d, month_names[m - 1]);
    else spaced(weekday_names[weekday(page->sel)], big, sizeof big);
    char month_spaced[64];
    spaced(month_names[m - 1], month_spaced, sizeof month_spaced);
    snprintf(month_line, sizeof month_line, "%s   %d", month_spaced, y);
    const int ago = page->today - page->sel;
    if (ago == 0) snprintf(since, sizeof since, "today");
    else if (ago == 1) snprintf(since, sizeof since, "yesterday");
    else snprintf(since, sizeof since, "%d days ago", ago);
    sb_fmt(&s, "},{\"op\":\"digits\",\"id\":\"daynum\",\"value\":%u,\"foreground\":", d); put_color(&s, INK_BRIGHT, vis);
    sb_fmt(&s, "},{\"op\":\"label\",\"id\":\"weekday\",\"text\":\"%s\",\"foreground\":", big); put_color(&s, compact ? INK_TEXT : INK_BRIGHT, vis);
    sb_fmt(&s, "},{\"op\":\"label\",\"id\":\"monthname\",\"text\":\"%s\",\"foreground\":", month_line); put_color(&s, INK_DIM, vis);
    sb_fmt(&s, "},{\"op\":\"label\",\"id\":\"since\",\"text\":\"%s\",\"foreground\":", since); put_color(&s, INK_FAINT, vis);
    /* the sheet and the furniture round it */
    sb_str(&s, "},{\"op\":\"panel\",\"id\":\"sheet\",\"fill\":"); put_color(&s, 0x281629, 0.5647 * (0.3 + 0.7 * vis));
    sb_str(&s, ",\"border\":{\"foreground\":"); put_color(&s, INK_LINE, vis);
    sb_fmt(&s, "}},{\"op\":\"button\",\"id\":\"focus-toggle\",\"label\":\"%s\",\"style\":{\"normal\":{\"foreground\":", compact ? "" : "ctrl+f  focus"); put_color(&s, INK_FAINT, vis);
    sb_str(&s, "},\"focused\":{\"foreground\":\"#e2c1d1\"},\"engaged\":{\"foreground\":\"#fff1ea\"},\"marks\":{\"buttonOpen\":\"\",\"buttonClose\":\"\"}}}");
    /* the month */
    char title[120], month_title[64];
    spaced(month_names[m - 1], month_title, sizeof month_title);
    snprintf(title, sizeof title, " %s  %d ", month_title, y);
    sb_fmt(&s, ",{\"op\":\"panel\",\"id\":\"month\",\"title\":{\"text\":\"%s\",\"style\":{\"foreground\":", title); put_color(&s, INK_DIM, vis);
    sb_str(&s, "}},\"fill\":"); put_color(&s, 0x1b0f1c, 0.8 * vis);
    sb_str(&s, ",\"border\":{\"foreground\":"); put_color(&s, page->mode == MODE_DAYS ? INK_DIM : INK_LINE, vis);
    sb_str(&s, "}},{\"op\":\"label\",\"id\":\"weekdays\",\"foreground\":"); put_color(&s, INK_FAINT, vis);
    sb_str(&s, "}");
    for (int cell = 0; cell < 42; ++cell) { sb_str(&s, ","); day_cell(&s, page, cell, origin, m, vis); }
    sb_str(&s, "]");
    if (!s.bad) exhibit_command(exhibit, "%s", s.p);
    free(s.p);

    /* the search, which carries the person's words: quiet() */
    Sb q = {0};
    sb_str(&q, "[{\"op\":\"panel\",\"id\":\"info\",\"title\":{\"text\":\" S E A R C H \",\"style\":{\"foreground\":"); put_color(&q, INK_DIM, vis);
    sb_str(&q, "}},\"fill\":"); put_color(&q, 0x1b0f1c, 0.8 * vis);
    sb_str(&q, ",\"border\":{\"foreground\":"); put_color(&q, page->mode == MODE_SEARCH ? INK_DIM : INK_LINE, vis);
    sb_str(&q, "}},{\"op\":\"label\",\"id\":\"query\",\"text\":\"");
    if (page->searching) { sb_str(&q, "/ "); sb_quote(&q, page->query, page->query_len); if (page->mode == MODE_SEARCH) sb_str(&q, "\xe2\x96\x8f"); }
    else sb_str(&q, page->mode == MODE_DAYS ? "/ or f3  search all days" : "f3  search all days");
    sb_str(&q, "\",\"foreground\":"); put_color(&q, page->searching ? INK_BRIGHT : INK_FAINT, vis);
    sb_str(&q, "},{\"op\":\"label\",\"id\":\"summary\",\"text\":\"");
    const int written = days_written(page);
    if (page->searching && !page->query_len) sb_str(&q, "type to light the days");
    else if (page->searching && page->match_count) sb_fmt(&q, "%zu day%s match", page->match_count, page->match_count == 1 ? "" : "s");
    else if (page->searching) sb_str(&q, "no day matches");
    else if (written) sb_fmt(&q, "%d day%s written", written, written == 1 ? "" : "s");
    else sb_str(&q, "nothing written yet");
    sb_str(&q, "\",\"foreground\":"); put_color(&q, page->searching && page->query_len && !page->match_count ? INK_WARN : INK_DIM, vis);
    sb_str(&q, "}");
    int rows = (int)exhibit->size.rows - 21;
    if (rows < 1) rows = 1;
    if (rows > RESULT_ROWS) rows = RESULT_ROWS;
    const int width = exhibit->size.columns >= 100 ? 28 : 24;
    const size_t first = page->cursor >= (size_t)rows ? page->cursor - (size_t)rows + 1 : 0;
    memset(page->result_day, 0, sizeof page->result_day);
    for (int r = 0; r < RESULT_ROWS; ++r) {
        const size_t at = first + (size_t)r;
        sb_fmt(&q, ",{\"op\":\"item\",\"id\":\"r%d\",\"label\":\"", r);
        double bright = 0;
        if (page->searching && page->query_len && r < rows && at < page->match_count && !compact) {
            const Day *day = &page->days[page->matches[at]];
            int dy; unsigned dm, dd;
            civil_from_days(day->number, &dy, &dm, &dd);
            char line[200], head[24], words[160];
            snprintf(head, sizeof head, "%2u %.3s  ", dd, month_names[dm - 1]);
            const char *text = page->cache && page->matches[at] < (int)page->cache_count ? page->cache[page->matches[at]] : NULL;
            size_t length = text ? strlen(text) : 0;
            if (day->number == page->loaded && page->text) { text = page->text; length = page->text_len; }
            snippet(text ? text : "", length, page->query, page->query_len, width - 8, words, sizeof words);
            snprintf(line, sizeof line, "%s%s", head, words);
            sb_quote(&q, line, strlen(line));
            page->result_day[r] = day->number;
            bright = at == page->cursor ? 1.0 : 0.6;
        }
        sb_str(&q, "\",\"style\":");
        flat(&q, at == page->cursor && bright > 0.9 ? INK_BRIGHT : INK_C, (bright ? bright : 0.0) * vis, -1, 0);
        sb_str(&q, "}");
    }
    sb_str(&q, "]");
    if (!q.bad) (void)quiet(exhibit, q.p, q.n);
    free(q.p);
    (void)now;
}

/* The invitation fades when there is something on the page; the furniture fades in the focus mode. */
static void show_fades(Exhibit *exhibit, Page *page, ArgandTimeUs now)
{
    double visible = 1.0;
    if (page->focus_at) {
        const double p = clamp01((double)(now - page->focus_at) / FADE_US);
        visible = page->focus_mode ? 1.0 - p : p;
    }
    if (fabs(visible - page->sent_vis) > 0.004) {
        page->sent_vis = page->vis = visible;
        page->view_dirty = page->counts_dirty = true;
    }
    const int kind = invite_kind(exhibit, page);
    const bool compact = compact_of(exhibit);
    if (kind != page->invite_kind || (kind == INVITE_COVER_WORDS && page->invite_words != page->words) || compact != page->invite_compact) {
        page->invite_kind = kind;
        page->invite_words = page->words;
        page->invite_compact = compact;
        page->invite_at = now;
        page->invite_target = kind == INVITE_NONE ? 0.0 : 1.0;
        if (kind != INVITE_NONE) {
            char text[320];
            invite_text(kind, page->words, compact, text, sizeof text);
            exhibit_command(exhibit, "{\"op\":\"text-effect\",\"id\":\"invite\",\"text\":\"%s\",\"startUs\":%lld}", text, (long long)now);
        }
    }
    const double step = (double)(now - page->invite_last) / 600000.0;
    page->invite_last = now;
    double shown = page->invite_shown;
    if (shown < page->invite_target) shown = fmin(page->invite_target, shown + step);
    else if (shown > page->invite_target) shown = fmax(page->invite_target, shown - step);
    if (fabs(shown - page->invite_sent) > 0.004 || (shown != page->invite_sent && (shown == 0.0 || shown == 1.0))) {
        page->invite_sent = shown;
        exhibit_command(exhibit, "{\"op\":\"text-effect\",\"id\":\"invite\",\"foreground\":\"#9d6d90%02x\"}", (int)(255.0 * shown * page->vis + 0.5));
    }
    page->invite_shown = shown;
}

static void change_day(Exhibit *exhibit, Page *page, ArgandTimeUs now)
{
    /* the latest of what was typed, then the old page is written before it goes */
    read_scene(exhibit, page, now);
    if (!save_page(page, now)) {
        /* stay: leaving would lose what could not be kept */
        page->sel = page->loaded;
        page->view_dirty = page->counts_dirty = true;
        return;
    }
    install_day(exhibit, page, page->sel);
    page->invite_kind = -1;
}

static void feed(Exhibit *exhibit, ArgandTimeUs now)
{
    Page *page = exhibit->data;
    if (!page) return;
    if (page->last_read && now - page->last_read < 16000) return;
    page->last_read = now;
    if (!page->opened) {
        page->opened = true;
        scan_days(page);
        install_day(exhibit, page, page->sel);
        page->invite_kind = -1;
        page->invite_last = now;
    }
    const time_t clock = time(NULL);
    if (clock != page->clock_checked) {
        page->clock_checked = clock;
        const int today = clock_today();
        if (today != page->today) { page->today = today; page->view_dirty = true; }
    }
    if (exhibit->card != page->card_sent) {
        page->card_sent = exhibit->card;
        /* The covered page shows no words and no caret. */
        exhibit_command(exhibit, "{\"op\":\"prompt\",\"id\":\"%s\",\"textInk\":{\"color\":\"#e2c1d1\",\"alpha\":%d},\"caret\":%s}", page->prompt_id, exhibit->card ? 0 : 1,
                        exhibit->card ? "{\"shape\":\"hidden\"}"
                                      : "{\"shape\":\"tint\",\"color\":\"#fff1ea\",\"tintAlpha\":0.6,\"ink\":\"pulse\",\"inkPeriodUs\":3600000,\"secondary\":\"#8a5be8\"}");
        page->counts_dirty = page->view_dirty = true;
    }
    if (page->touched || !page->last_snapshot || now - page->last_snapshot >= 250000) read_scene(exhibit, page, now);
    if (page->search_changed) { search_run(page); page->view_dirty = true; }
    if (page->open_match && !page->search_changed) {
        page->open_match = false;
        if (page->match_count) page->sel = page->days[page->matches[page->cursor]].number;
    }
    if (page->sel != page->loaded) change_day(exhibit, page, now);
    if (is_dirty(page) && page->dirty_at && now - page->dirty_at >= SAVE_AFTER_US && now >= page->retry_at) (void)save_page(page, now);
    show_fades(exhibit, page, now);
    if (compact_of(exhibit) != (page->look == LOOK_CARD) && exhibit->size.columns) page->view_dirty = page->counts_dirty = true;
    if (page->view_dirty) send_view(exhibit, page, now);
    if (page->counts_dirty) send_counts(exhibit, page);
}

const ExhibitSpec exhibit_starwrite = {
    .id = "starwrite", .title = "STARWRITE",
    .line = "A journal under a night sky. What you write is kept in one plain text file a day, which any editor can open.",
    .medium = "prompt \xc2\xb7 backdrop \xc2\xb7 particle-view \xc2\xb7 digits \xc2\xb7 item \xc2\xb7 text-effect \xc2\xb7 panel \xc2\xb7 button",
    .story = ARGAND_KIT_STORY_DESERT, .document = doc_starwrite, .open = open_room, .feed = feed, .close = close_page, .input = input, .code = EXHIBIT_SOURCES_starwrite,
};
