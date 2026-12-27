#ifndef ARGAND_INTERNAL_TERMINAL_H
#define ARGAND_INTERNAL_TERMINAL_H

#include <argand/terminal.h>

#include "heap_internal.h"
#include "links_internal.h"

/* What a cell shows: nothing, a scalar, the right half of the glyph before it, a last column left empty because a wide
 * glyph did not fit, or a cluster of several scalars by its number. */
enum { TERM_EMPTY = 0, TERM_TAIL = 0x40000000, TERM_SPACER = 0x40000001 };
#define TERM_CLUSTER UINT32_C(0x80000000)

typedef struct TermCell { uint32_t glyph, style; } TermCell;

/* A colour as it was asked for, so that another palette changes what is there: zero is the terminal's own, then a
 * number of the palette, then a colour. */
#define TERM_INDEXED UINT32_C(0x01000000)
#define TERM_DIRECT UINT32_C(0x02000000)

enum { TERM_BOLD = 1, TERM_FAINT = 2, TERM_ITALIC = 4, TERM_UNDERLINE = 8, TERM_BLINK = 16, TERM_INVERSE = 32,
       TERM_HIDDEN = 64, TERM_STRIKE = 128 };

typedef struct TermStyle { uint32_t foreground, background, marks, link; } TermStyle;

enum { TERM_CLUSTER_BYTES = 60 };
typedef struct TermCluster { uint32_t count; char bytes[TERM_CLUSTER_BYTES]; } TermCluster;

/* Values of one size, each held once and named by a number that stays. Number zero is not given out. */
typedef struct TermTable {
    size_t size;
    char *items;                   /* Number n is at n - 1. */
    uint32_t *next, *buckets;      /* Chains of numbers, zero ends one; twice as many buckets as room. */
    bool *used, *kept;
    uint32_t count, room, high, free, sweep_at;   /* High: the numbers ever used. Free: a chain through next. */
} TermTable;

typedef struct TermLine {
    TermCell *cells;
    uint32_t held;                 /* On the screen as many as the screen has columns. */
    bool wraps;
    uint64_t revision;
} TermLine;

enum { TERM_ASCII, TERM_DRAWING, TERM_POUNDS };

typedef struct TermCursor {
    uint32_t row, column;
    bool full;                     /* The last column is written; the next glyph goes to the next line. */
    bool origin;
    TermStyle pen;
    uint8_t sets[4], left, once;   /* The four character sets, the one in use, and one plus the one for a single glyph. */
} TermCursor;

enum { TERM_KEYBOARDS = 8 };

typedef struct TermScreen {
    TermLine *rows;
    TermCell *cells;               /* The block all its rows are in. */
    TermCursor cursor, saved;
    uint32_t top, bottom;          /* The scrolling region, both rows inside it. */
    uint8_t keyboard[TERM_KEYBOARDS], keyboards;   /* The kitty flags; those at `keyboards` count, the ones before wait. */
} TermScreen;

typedef struct TermModes {
    bool application_keys, application_pad, reverse, wrap, blinks, visible, insert, new_line, focus, sgr_mouse, wheel_keys,
        paste, updating, clusters;
    uint8_t mouse, other_keys;
} TermModes;

/* What the reader of sequences is in the middle of. */
typedef enum TermReading {
    TERM_TEXT, TERM_ESCAPE, TERM_ESCAPE_MORE, TERM_CONTROL, TERM_CONTROL_LOST, TERM_STRING, TERM_STRING_ESCAPE
} TermReading;

enum { TERM_PARAMETERS = 32, TERM_STRING_SHORT = 4096, TERM_STRING_LONG = 1 << 20 };

typedef struct TermReader {
    TermReading state;
    uint32_t scalar, least;        /* A character whose bytes are still coming. */
    uint8_t missing;
    uint32_t parameters[TERM_PARAMETERS];
    bool given[TERM_PARAMETERS], part[TERM_PARAMETERS];   /* Written at all; joined to the one before by a colon. */
    uint32_t count;
    char prefix, more;             /* One of < = > ?, and one of space to /. */
    bool many;                     /* More of those than one. */
    char kind;                     /* Of a string: ] or P, or zero for one that is left out. */
    bool lost;                     /* The string is too long. */
    char *string;
    size_t string_count;
} TermReader;

/* A component that shows a terminal, as a part of its state. */
typedef struct TermUser {
    struct TermUser *next, **link;
    const struct ArgandTree *tree;
    void (*change)(struct TermUser *user, bool gone);
    void (*begin)(struct TermUser *user);   /* The program begins with another picture: what there is now is whole. */
} TermUser;

struct ArgandTerminal {
    ArgandAllocator allocator;
    ArgandWidthPolicy widths;
    bool ignore_copies;
    ArgandCellSize size;
    ArgandRgba foreground, background, cursor_ink, palette[256];                 /* As they are now. */
    ArgandRgba given_foreground, given_background, given_cursor, given_palette[256];
    TermScreen main, other, *screen;
    TermLine *history;             /* A ring of `room` lines. */
    uint32_t history_limit, history_room, history_from, history_count;
    uint64_t top;
    TermModes modes;
    ArgandTerminalCursor shape;
    uint8_t *tabs;                 /* One for every column. */
    TermTable styles, clusters;
    ArgandLinkTable links;
    TermStyle pen_style, ground_style;   /* The last ones that got a number, and it. */
    uint32_t pen_number, ground_number;
    uint32_t last;                 /* The last scalar written, for repeating it; zero after anything else. */
    bool joins;                    /* The glyph before the cursor was written just now. */
    TermReader reader;
    char *title, *directory, *copied;
    size_t title_count, directory_count, copied_count;
    uint64_t bells, copies, revision;
    bool touched, recolored;       /* Recolored: every line looks different. */
    char *output;
    size_t output_from, output_count;
    ArgandCellPoint reported;      /* Where the pointer was reported last. */
    bool reported_any;
    char glyph[4];                 /* The bytes of the cell asked for last. */
    TermUser *users;
};

/* The bytes of a scalar, at most four, and how many. */
static inline uint32_t argand_term_encode(uint32_t scalar, char *out)
{
    if (scalar < 0x80) {
        out[0] = (char)scalar;
        return 1;
    }
    const uint32_t count = scalar < 0x800 ? 2 : scalar < 0x10000 ? 3 : 4;
    for (uint32_t i = count - 1; i; --i, scalar >>= 6) out[i] = (char)(0x80 | (scalar & 63));
    out[0] = (char)((count == 2 ? 0xc0 : count == 3 ? 0xe0 : 0xf0) | scalar);
    return count;
}

/* ------------------------------------------------------------ the store, terminal.c */

/* The number of a style, zero for the plain one. */
ArgandResult argand_term_style(ArgandTerminal *t, const TermStyle *style, uint32_t *out);
ArgandResult argand_term_cluster(ArgandTerminal *t, const TermCluster *cluster, uint32_t *out);
static inline const TermCluster *argand_term_cluster_at(const ArgandTerminal *t, uint32_t glyph)
{
    return (const TermCluster *)(const void *)(t->clusters.items + (size_t)((glyph & ~TERM_CLUSTER) - 1) * sizeof(TermCluster));
}
/* The line of a number, or NULL. */
const TermLine *argand_term_line(const ArgandTerminal *t, uint64_t line);
static inline void argand_term_touch(ArgandTerminal *t, TermLine *line)
{
    line->revision = t->revision + 1;
    t->touched = true;
}
void argand_term_touch_rows(ArgandTerminal *t, uint32_t first, uint32_t end);
/* Let go of styles, clusters and addresses no cell uses, when enough came together. */
void argand_term_tidy(ArgandTerminal *t);
/* The first line of the main screen goes above it. Nothing has changed when it fails. */
ArgandResult argand_term_keep(ArgandTerminal *t, const TermLine *line);
void argand_term_forget(ArgandTerminal *t);
/* Bytes for the program. Answers are left out when too many wait. */
ArgandResult argand_term_send(ArgandTerminal *t, ArgandByteView bytes, bool answer);
/* All modes, both screens and the cursor as at the start. */
void argand_term_begin(ArgandTerminal *t);
void argand_term_settle(ArgandTerminal *t);

/* ------------------------------------------------------------ what the bytes do, terminal_read.c */

ArgandResult argand_term_read(ArgandTerminal *t, ArgandByteView bytes, size_t *consumed);
void argand_term_reader_reset(ArgandTerminal *t);

/* ------------------------------------------------------------ for whoever shows it */

void argand_term_attach(ArgandTerminal *t, TermUser *user);
void argand_term_detach(TermUser *user);
/* As argand_terminal_resize, for a view that is at work. */
ArgandResult argand_term_fit(ArgandTerminal *t, ArgandCellSize size);
/* The word at a cell, or the whole line with those it is wrapped from and to. */
ArgandTerminalRange argand_term_word(const ArgandTerminal *t, uint64_t line, uint32_t column);
ArgandTerminalRange argand_term_whole(const ArgandTerminal *t, uint64_t line);

#endif
