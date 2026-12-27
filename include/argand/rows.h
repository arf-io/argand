#ifndef ARGAND_ROWS_H
#define ARGAND_ROWS_H

#include <argand/base.h>

#ifdef __cplusplus
extern "C" {
#endif

/* One source of rows for the components that show many: a count, which may grow while it is shown, a way to read the
 * rows from one index to another, and a revision. A component asks for what is on the screen, so a million rows cost
 * what is shown. The source knows who shows it: say what changed, and only those cells are drawn again. One source
 * can be shown by several components, also of different trees, on one thread. */
typedef struct ArgandRowSource ArgandRowSource;

typedef enum ArgandRowOrder {
    ARGAND_ROWS_AS_THEY_ARE, ARGAND_ROWS_ASCENDING, ARGAND_ROWS_DESCENDING
} ArgandRowOrder;

/* What a source gives for one column of one row. All zero is an empty cell that looks as its row does. */
typedef struct ArgandRowCell {
    ArgandByteView text;          /* Counted UTF-8, one line. */
    ArgandByteView link;          /* Where it leads, an address argand_frame_link takes, or empty. */
    ArgandRgba foreground;        /* Its ink, and what lies under it. Alpha zero: as its row. */
    ArgandRgba background;
} ArgandRowCell;

/* What a component asks for. */
typedef struct ArgandRowRead {
    uint64_t first;               /* A position in the order below. */
    uint32_t rows;
    uint32_t first_column, columns;
    ArgandRowOrder order;         /* Asked only of a source that sorts. */
    uint32_t sort_column;
    ArgandRowCell *cells;         /* rows x columns of them, one row after another, all zero. */
    uint64_t near_first, near_rows; /* What may be asked for next: these rows, the ones above among them. A source that
                                   * has to fetch can do so ahead. Zero rows: nothing to say. */
} ArgandRowRead;

/* Fill the cells. What they point at stays as it is until the next read of this source, or until the call that
 * asked returns. Change neither the source nor a tree from here. An error leaves on the screen what is there. */
typedef ArgandResult (*ArgandReadRows)(void *user, const ArgandRowRead *read);

typedef struct ArgandRowSourceOptions {
    uint32_t columns;             /* At least one. */
    uint64_t rows;                /* How many there are now. A source that holds them starts with this many empty ones. */
    ArgandReadRows read;          /* NULL: the source holds its rows, given with argand_row_source_write. */
    void *user;                   /* Borrowed, with whatever read reads, until the source is destroyed. */
    bool sorts;                   /* read minds the order it is given. Without it a component that sorts reads one
                                   * column of every row and puts the rows in order itself, a piece in every step. */
    size_t max_cell_bytes;        /* Of a text or address the source holds. Zero selects 1024. */
} ArgandRowSourceOptions;

typedef struct ArgandRowSourceView {
    uint64_t rows, revision;      /* The revision grows with every change. */
    uint32_t columns;
    bool holds, sorts;
} ArgandRowSourceView;

/* A NULL allocator uses the default. */
ArgandResult argand_row_source_create(const ArgandAllocator *allocator, const ArgandRowSourceOptions *options, ArgandRowSource **out);
/* Whoever shows the source shows no rows from then on. NULL is fine. Not from within a read. */
void argand_row_source_destroy(ArgandRowSource *source);
ArgandResult argand_row_source_view(const ArgandRowSource *source, ArgandRowSourceView *out);

/* The calls below change a source. They answer ARGAND_RESULT_WRONG_PHASE while it is read, and while a tree that shows it
 * is at work. */

/* There are more rows now, or fewer: the last ones go. A source that holds its rows gets empty ones. */
ArgandResult argand_row_source_resize(ArgandRowSource *source, uint64_t rows);
/* These cells of a source with a read callback are not what they were. Zero columns: every one from first_column on.
 * A source that sorts names every row whose place may have changed; the simplest is to name them all. */
ArgandResult argand_row_source_changed(ArgandRowSource *source, uint64_t first, uint64_t rows, uint32_t first_column, uint32_t columns);
/* Put rows into a source that holds them: `cells` of whole rows, from the row `first` on, which is at most the count
 * there is. Rows after the last are added. The bytes are copied. Only cells that differ count as changed. All or
 * nothing: a refused call leaves the source as it was. */
ArgandResult argand_row_source_write(ArgandRowSource *source, uint64_t first, const ArgandRowCell *cells, size_t count);
/* What a component does: read rows. An order is refused as ARGAND_RESULT_UNSUPPORTED_CAPABILITY by a source that does not sort. */
ArgandResult argand_row_source_read(ArgandRowSource *source, const ArgandRowRead *read);

#ifdef __cplusplus
}
#endif
#endif
