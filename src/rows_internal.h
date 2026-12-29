#ifndef ARGAND_INTERNAL_ROWS_H
#define ARGAND_INTERNAL_ROWS_H

#include <argand/rows.h>

#include "allocator.h"
#include "row_rank.h"

struct ArgandTree;

/* What happened to a source, as whoever shows it is told. */
typedef struct ArgandRowChange {
    uint64_t rows_before;              /* What the count was; the source has the new one. */
    uint64_t first, rows;              /* Cells that are not what they were, in rows there were before. */
    uint32_t first_column, columns;
    bool gone;                         /* The source is being destroyed, and has let go of the user. */
} ArgandRowChange;

/* A component that shows a source, as a part of the component's own state. */
typedef struct ArgandRowUser {
    struct ArgandRowUser *next, **link; /* No link: attached to nothing. */
    const struct ArgandTree *tree;     /* Where it stands. While that is at work its sources do not change. */
    void (*change)(struct ArgandRowUser *user, const ArgandRowChange *change);
} ArgandRowUser;

void argand_row_source_attach(ArgandRowSource *source, ArgandRowUser *user);
void argand_row_source_detach(ArgandRowUser *user);

/* The rows of a source that does not sort, put in order by one of its columns: a piece at a time, over the order that is
 * shown until the new one is there. All zero is one that shows the rows as they are. */
typedef struct ArgandRowSorter {
    uint32_t *shown, shown_rows;       /* The order in use; rows after it stand where they are. */
    bool building;
    uint32_t rows, read, column;       /* Of the order being made: how many there are, and how many have been read. */
    ArgandRankBy by;                   /* Its names are borrowed until the order is made. */
    ArgandRankOrder order;
    ArgandRank *ranks;
    ArgandRowCell *cells;
    struct ArgandRowKeys *keys;        /* The bytes the ranks point at. */
    uint32_t *from, *to;               /* Runs of `width` rows in order, and where pairs of them are merged to. */
    uint64_t width, left, a, b, at;
} ArgandRowSorter;

enum { ARGAND_ROWS_AT_ONCE = 65536,    /* So many are put in order within the call that asks for it. */
       ARGAND_ROWS_A_STEP = 1 << 17,   /* Cells read and places merged in one step of a tree. */
       ARGAND_ROWS_A_READ = 4096 };

/* Begin a new order of the first `rows` rows, and drop one that is being made. Nothing is allocated or read yet. */
void argand_row_sorter_start(ArgandRowSorter *sorter, const ArgandAllocator *allocator, uint32_t rows, uint32_t column,
                             ArgandRankBy by, bool descending);
/* Go on for up to `steps` cells and places. `building` is false once the new order is the one shown. After an error the
 * next call goes on where this one stopped. */
ArgandResult argand_row_sorter_step(ArgandRowSorter *sorter, const ArgandAllocator *allocator, ArgandRowSource *source, uint64_t steps);
/* The source has this many rows now: those behind them leave the order, and one being made is dropped. */
void argand_row_sorter_cut(ArgandRowSorter *sorter, const ArgandAllocator *allocator, uint32_t rows);
void argand_row_sorter_drop(ArgandRowSorter *sorter, const ArgandAllocator *allocator);
/* Which row of the source is shown at a place, and the other way round, which looks through all of them. */
uint32_t argand_row_sorter_row(const ArgandRowSorter *sorter, uint32_t place);
uint32_t argand_row_sorter_place(const ArgandRowSorter *sorter, uint32_t row);

#endif
