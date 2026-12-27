/* Departures: the feed. It owns the timetable. Every few seconds the first
 * flight leaves: its status flips to DEPARTED, the row scrambles out, the list
 * moves up a row and a new flight inks in at the bottom. The scene only ever
 * sees text: every change to a cell is one text-effect command whose startUs is
 * "now", so the transition plays from the moment the text changes.
 *
 * The clock and the times on the board are the real local time. Build with
 * -DDEPARTURES_SIMULATED_CLOCK to run the board on the scene's clock instead,
 * which lets a headless render (that runs faster than real time) see it move. */
#include "exhibit_embed.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define ROWS 9
#define CELLS 4                 /* time, destination, platform, status */
#define FEED_US ARGAND_FRAME_US
#define HIDE_US 1100000         /* how long a departed row takes to scramble out */
#define FLIP_US 420000
#define FIRST_DEPARTURE 12      /* seconds from the start of the board to its first departure */

/* The Pearl story. */
#define BRIGHT "#f4f5f8"
#define TEXT "#c3c8d2"
#define DIM "#7b8290"
#define PEARL_A "#9aa7c7"
#define PEARL_C "#bfd8d2"
#define PEARL_D "#e3d3b0"

static const char *const destinations[] = {
    "Cassiopeia Reach", "Perseid Pier", "Orion Harbour", "Lyra Strand", "Nereid Station", "Halcyon Deep",
    "Antares Roads", "Selkie Sound", "Vela Lighthouse", "Corvus Shoals", "Draco Narrows", "Pleiad Bay",
    "Thalassa Gate", "Meridian Tide", "Aldebaran Quay", "Sargasso Lights", "Callisto Wharf", "Triton Anchorage",
    "Lacerta Cove", "Mira Breakwater", "Cygnus Skerry", "Andromeda Docks", "Auriga Landing", "Kelp Constellation",
};
#define DESTINATIONS ((int)(sizeof destinations / sizeof destinations[0]))

static const char *const whispers[] = {
    "The tide table is posted at gate three", "Mind the gap between the quay and the stars",
    "Lost property is kept on the lower pier", "Night services run to the last light",
};
#define WHISPERS ((int)(sizeof whispers / sizeof whispers[0]))

typedef enum Status { ON_TIME, DELAYED, BOARDING, FINAL_CALL, DEPARTED } Status;
static const char *const status_text[] = {"ON TIME", "DELAYED", "BOARDING", "FINAL CALL", "DEPARTED"};
static const char *const status_color[] = {PEARL_C, PEARL_D, BRIGHT, PEARL_D, DIM};

/* How a cell's text arrives: flipped in, scrambled out, or just there. */
typedef enum Mode { REVEAL, HIDE, STATIC } Mode;

typedef struct Flight {
    long at;                    /* when it leaves, in seconds of local time */
    int destination, platform;  /* platform 0..23 reads A1..D6 */
    bool delayed;
} Flight;

typedef struct Board {
    Flight flight[ROWS];
    char shown[ROWS][CELLS][32];    /* the text each cell was last sent */
    char clock[16], date[64], next[128];
    bool ready;
    int phase;                      /* 0 waiting for the first flight, 1 its row is scrambling out */
    ArgandTimeUs phase_us;
    int departed;
    unsigned long message;          /* id of the last announcement */
    unsigned seed;
    double origin;                  /* local time when the board started, for the simulated clock */
} Board;

/* ---- the clock ----------------------------------------------------------- */

static double local_seconds(const Board *board, ArgandTimeUs now)
{
#ifdef DEPARTURES_SIMULATED_CLOCK
    return board->origin + (double)now / 1e6;
#else
    (void)board; (void)now;
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
#endif
}

static unsigned roll(Board *board)
{
    board->seed = board->seed * 1664525u + 1013904223u;
    return board->seed >> 8;
}

/* ---- the timetable ------------------------------------------------------- */

static bool on_board(const Board *board, int destination, int count)
{
    for (int i = 0; i < count; ++i)
        if (board->flight[i].destination == destination) return true;
    return false;
}

/* Fill flight[row] to leave a few seconds after `after`. */
static void schedule(Board *board, int row, long after, long gap)
{
    Flight *flight = &board->flight[row];
    int destination = (int)(roll(board) % DESTINATIONS);
    while (on_board(board, destination, row)) destination = (destination + 1) % DESTINATIONS;
    flight->at = after + gap;
    flight->destination = destination;
    flight->platform = (int)(roll(board) % 24);
    flight->delayed = roll(board) % 5 == 0;
}

static void start_timetable(Board *board, long second)
{
    memset(board->shown, 0, sizeof board->shown);
    for (int i = 0; i < ROWS; ++i)
        schedule(board, i, i ? board->flight[i - 1].at : second, i ? 7 + (long)(roll(board) % 5) : FIRST_DEPARTURE);
    board->phase = 0;
    board->ready = true;
}

static Status status_of(const Flight *flight, long second)
{
    const long left = flight->at - second;
    if (left <= 0) return DEPARTED;
    if (left <= 5) return FINAL_CALL;
    if (left <= 14) return BOARDING;
    return flight->delayed ? DELAYED : ON_TIME;
}

/* ---- the scene commands -------------------------------------------------- */

typedef struct Batch {
    char text[40960];
    size_t length;
    bool full;
} Batch;

static void add(Batch *batch, const char *format, ...)
{
    if (batch->full) return;
    va_list args;
    va_start(args, format);
    const int count = vsnprintf(batch->text + batch->length, sizeof batch->text - batch->length, format, args);
    va_end(args);
    if (count < 0 || (size_t)count >= sizeof batch->text - batch->length) batch->full = true;
    else batch->length += (size_t)count;
}

#define ALPHABET_DIGITS "\"0\",\"1\",\"2\",\"3\",\"4\",\"5\",\"6\",\"7\",\"8\",\"9\""
#define ALPHABET_LETTERS "\"A\",\"B\",\"C\",\"D\",\"E\",\"F\",\"G\",\"H\",\"I\",\"J\",\"K\",\"L\",\"M\",\"N\",\"O\",\"P\",\"Q\",\"R\",\"S\",\"T\",\"U\",\"V\",\"W\",\"X\",\"Y\",\"Z\""

/* One cell of the board, with the effect its text arrives or leaves by. */
static void cell(Batch *batch, int row, int column, const char *text, const char *color, Mode mode, ArgandTimeUs now, ArgandTimeUs delay)
{
    static const char column_id[CELLS] = {'t', 'd', 'p', 's'};
    add(batch, "{\"op\":\"text-effect\",\"id\":\"r%d%c\",\"text\":\"%s\",\"foreground\":\"%s\",\"startUs\":%lld,", row, column_id[column], text, color, (long long)now);
    if (mode == STATIC)
        add(batch, "\"doneUs\":1000,\"effect\":{\"visibility\":\"visible\"}},");
    else if (mode == REVEAL)
        add(batch, "\"doneUs\":2400000,\"effect\":{\"visibility\":\"reveal\",\"delayUs\":%lld,\"durationUs\":%d,\"schedule\":{\"staggerUs\":32000},"
                   "\"opacityEasing\":\"smooth\",\"glyphs\":{\"kind\":\"flipboard\",\"alphabet\":[%s],\"intervalUs\":42000},\"seed\":%d}},",
            (long long)delay, FLIP_US, column == 0 ? ALPHABET_DIGITS : ALPHABET_LETTERS, row * 4 + column + 1);
    else
        add(batch, "\"doneUs\":2400000,\"effect\":{\"visibility\":\"hide\",\"durationUs\":%d,\"schedule\":{\"staggerUs\":45000},"
                   "\"opacityEasing\":\"ease-in\",\"glyphs\":{\"kind\":\"scramble\",\"alphabet\":[%s],\"intervalUs\":55000},"
                   "\"trails\":{\"count\":2,\"spacingUs\":70000,\"decay\":0.5,\"mode\":\"history\"},\"seed\":%d}},",
            HIDE_US - 400000, ALPHABET_LETTERS, row * 4 + column + 1);
}

static void upper(char *out, size_t size, const char *in)
{
    size_t i = 0;
    for (; in[i] && i + 1 < size; ++i) out[i] = (char)toupper((unsigned char)in[i]);
    out[i] = 0;
}

static void announce(Batch *batch, Board *board, const char *format, ...)
{
    char text[160];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    add(batch, "{\"op\":\"status-area\",\"id\":\"announce\",\"messages\":[{\"id\":%lu,\"text\":\"%s\",\"mode\":\"fade\",\"durationUs\":6500000}]},", ++board->message, text);
}

/* Bring one row up to date; only the cells whose text changed are sent, and each plays `mode`. */
static void sync_row(Batch *batch, Board *board, int row, long second, Mode mode, ArgandTimeUs now, ArgandTimeUs delay)
{
    const Flight *flight = &board->flight[row];
    const Status status = status_of(flight, second);
    char text[CELLS][32];
    time_t at = (time_t)flight->at;
    struct tm local;
    localtime_r(&at, &local);
    strftime(text[0], sizeof text[0], "%H:%M:%S", &local);
    upper(text[1], sizeof text[1], destinations[flight->destination]);
    snprintf(text[2], sizeof text[2], "%c%d", 'A' + flight->platform / 6, 1 + flight->platform % 6);
    snprintf(text[3], sizeof text[3], "%s", status_text[status]);
    const char *const color[CELLS] = {BRIGHT, TEXT, PEARL_A, status_color[status]};
    for (int k = 0; k < CELLS; ++k) {
        if (!strcmp(board->shown[row][k], text[k])) continue;
        const bool boarding = k == 3 && status == BOARDING && strcmp(board->shown[row][k], "BOARDING");
        snprintf(board->shown[row][k], sizeof board->shown[row][k], "%s", text[k]);
        cell(batch, row, k, text[k], color[k], mode, now, delay + (ArgandTimeUs)k * 40000);
        if (boarding && mode == REVEAL)
            announce(batch, board, "Now boarding  \\u00b7  %s  \\u00b7  platform %s", destinations[flight->destination], text[2]);
    }
}

static void feed(Exhibit *exhibit, ArgandTimeUs now)
{
    if (exhibit->last_feed && now - exhibit->last_feed < FEED_US) return;
    exhibit->last_feed = now;
    Board *board = exhibit->data;
    if (!board) return;
    const double wall = local_seconds(board, now);
    const long second = (long)wall;
    Batch batch = {.length = 0};
    add(&batch, "[");

    /* A board that was not looked after (or never started) is laid out afresh. */
    const bool arrival = !board->ready || board->flight[0].at < second - 30;
    if (arrival) {
        board->seed = (unsigned)second;
        start_timetable(board, second);
    }

    if (board->phase == 0 && board->flight[0].at <= second - 1) {
        /* The first flight has been gone a second: its row scrambles out. */
        board->phase = 1;
        board->phase_us = now;
        for (int k = 0; k < CELLS; ++k) cell(&batch, 0, k, board->shown[0][k], k == 3 ? DIM : k == 0 ? BRIGHT : k == 1 ? TEXT : PEARL_A, HIDE, now, (ArgandTimeUs)k * 60000);
    } else if (board->phase == 1 && now - board->phase_us >= HIDE_US) {
        /* It is gone: everything moves up a row and a new flight takes the last. */
        memmove(&board->flight[0], &board->flight[1], (ROWS - 1) * sizeof board->flight[0]);
        schedule(board, ROWS - 1, board->flight[ROWS - 2].at, 7 + (long)(roll(board) % 5));
        memset(board->shown[0], 0, sizeof board->shown[0]);
        for (int i = 0; i < ROWS - 1; ++i) sync_row(&batch, board, i, second, STATIC, now, 0);
        memset(board->shown[ROWS - 1], 0, sizeof board->shown[ROWS - 1]);
        sync_row(&batch, board, ROWS - 1, second, REVEAL, now, 250000);
        board->phase = 0;
        ++board->departed;
        if (board->departed % 3 == 0) announce(&batch, board, "%s", whispers[(board->departed / 3) % WHISPERS]);
    }

    /* Everything else: a row's status moves on as its time approaches. */
    for (int i = (board->phase == 1 ? 1 : 0); i < ROWS; ++i)
        sync_row(&batch, board, i, second, REVEAL, now, arrival ? (ArgandTimeUs)i * 90000 + 250000 : 0);

    /* The clock, the date and what leaves next. */
    const time_t wall_time = (time_t)second;
    struct tm local;
    localtime_r(&wall_time, &local);
    char text[128];
    strftime(text, sizeof text, "%H:%M:%S", &local);
    for (int k = 0, digit = 0; k < 8; ++k) {      /* HH:MM:SS is six digits, each its own element */
        if (k == 2 || k == 5) continue;
        if (text[k] != board->clock[k])
            add(&batch, "{\"op\":\"digits\",\"id\":\"clock%d\",\"text\":\"%c\",\"foreground\":\"%s\"},", digit, text[k], k < 5 ? BRIGHT : TEXT);
        ++digit;
    }
    snprintf(board->clock, sizeof board->clock, "%s", text);
    strftime(text, sizeof text, "%A %d %B", &local);
    if (strcmp(board->date, text)) {
        snprintf(board->date, sizeof board->date, "%s", text);
        add(&batch, "{\"op\":\"label\",\"id\":\"date\",\"text\":\"%s\"},", text);
        /* A host with no zone database (a web page) names the zone itself. */
        const char *zone = getenv("ARGAND_KIT_ZONE");
        if (zone && *zone && strlen(zone) < 16 && !strpbrk(zone, "\"\\")) snprintf(text, sizeof text, "LOCAL TIME  \\u00b7  %s", zone);
        else strftime(text, sizeof text, "LOCAL TIME  \\u00b7  %Z", &local);
        add(&batch, "{\"op\":\"label\",\"id\":\"zone\",\"text\":\"%s\"},", text);
    }
    const Flight *next = &board->flight[board->phase == 1 ? 1 : 0];
    snprintf(text, sizeof text, "next in %lds  \\u00b7  %s", next->at > second ? next->at - second : 0L, destinations[next->destination]);
    if (strcmp(board->next, text)) {
        snprintf(board->next, sizeof board->next, "%s", text);
        add(&batch, "{\"op\":\"label\",\"id\":\"next\",\"text\":\"%s\"},", text);
    }

    if (batch.length > 1 && !batch.full) {
        batch.text[batch.length - 1] = ']';     /* the last command's trailing comma */
        exhibit_command(exhibit, "%s", batch.text);
    }
}

static void departures_open(Exhibit *exhibit)
{
    Board *board = calloc(1, sizeof *board);
    exhibit->data = board;
    if (board) board->origin = (double)time(NULL);
}

static void departures_close(Exhibit *exhibit)
{
    free(exhibit->data);
    exhibit->data = NULL;
}

const ExhibitSpec exhibit_departures = {
    .id = "departures", .title = "DEPARTURES",
    .line = "A station board on your own clock. Each departure flips into place letter by letter, for towns that you will not find on a map.",
    .medium = "text-effect (flipboard, scramble, trails) \xc2\xb7 digits \xc2\xb7 status-area \xc2\xb7 rule \xc2\xb7 panel \xc2\xb7 paint",
    .story = ARGAND_KIT_STORY_PEARL, .document = doc_departures, .open = departures_open, .feed = feed, .close = departures_close,
    .code = EXHIBIT_SOURCES_departures,
};
