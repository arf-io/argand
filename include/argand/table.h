#ifndef ARGAND_TABLE_H
#define ARGAND_TABLE_H

#include <argand/component.h>
#include <argand/event_rules.h>
#include <argand/rows.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ARGAND_TABLE_NONE UINT32_MAX

/* What the cells of a column hold, and so how they look and sort. A cell that holds anything else is shown as the text it
 * is, and follows the others in either order. */
typedef enum ArgandTableKind {
    ARGAND_TABLE_KIND_TEXT,
    ARGAND_TABLE_KIND_NUMBER,     /* Numeric, and at the end of the column. */
    ARGAND_TABLE_KIND_TIME,       /* A count of seconds, shown as 0:42, 3:07, 2:14:09 or 5d 02:14:09, and with fewer units
                                   * where there is no room. `decimals` keeps that many digits of a second. */
    ARGAND_TABLE_KIND_BAR,        /* A number, as a bar over the width of the column. */
    ARGAND_TABLE_KIND_SPARKLINE,  /* Numbers with spaces between: the last of them as small columns, one to a cell. It
                                   * sorts by the last one. */
    ARGAND_TABLE_KIND_STATE       /* The name of one of the table's states, with its mark and in its ink. It sorts in the
                                   * order of the states. */
} ArgandTableKind;

typedef struct ArgandTableColumn {
    ArgandByteView title;
    uint32_t columns;             /* Zero shares the width left by fixed columns. */
    bool unsortable;
    ArgandAlign align;            /* Where a cell and the title sit across the column. */
    uint32_t decimals;            /* Cells kept after the decimal point, so that the points of an ARGAND_ALIGN_END
                                   * column stand under one another. Zero puts every cell at the end. */
    bool numeric;                 /* Literal rows sort by the number in the cell. */
    ArgandTableKind kind;
    double minimum, maximum;      /* What an empty and a full bar stand for, and the lowest and highest small column. Both
                                   * zero: 0 and 1 for a bar, the least and greatest number of the cell for a sparkline. */
    ArgandRgba ink;               /* Of its cells, unless a cell has its own, outside the selection. Zero: as the row. */
    uint32_t least;               /* A column that shares the width left over gets at least so many cells. */
    uint32_t hide;                /* Zero: always there. When the columns do not fit, the one with the greatest number is
                                   * left out first, the last of equal ones before the others. */
} ArgandTableColumn;

/* A state that a cell of an ARGAND_TABLE_KIND_STATE column can name. */
typedef struct ArgandTableStateMark {
    ArgandByteView name;          /* What the cell says. */
    ArgandByteView mark;          /* Before the name, one glyph, or empty. It stands alone where there is no room for both. */
    ArgandRgba ink;               /* Zero: as the column. */
} ArgandTableStateMark;

typedef enum ArgandTableOrder {
    ARGAND_TABLE_UNSORTED, ARGAND_TABLE_ASCENDING, ARGAND_TABLE_DESCENDING
} ArgandTableOrder;

typedef struct ArgandTableSort {
    ArgandTableOrder order;
    uint32_t column;              /* Zero-based. Must be zero when unsorted. */
} ArgandTableSort;

/* Fill one view per column for a row's position in the requested order.
 * Views remain valid until the next read or until the current publish ends.
 * Only visible rows are requested. An error preserves the published frame.
 * Do not mutate the tree from this callback. */
typedef ArgandResult (*ArgandTableReadRow)(void *user, uint32_t row, ArgandTableSort sort,
                                          ArgandByteView *cells, size_t columns);

typedef struct ArgandTableStyle {
    ArgandCellStyle header, normal, selected;
    ArgandWidthPolicy width;
} ArgandTableStyle;

typedef struct ArgandTableState {
    uint32_t selected;            /* Display index or ARGAND_TABLE_NONE. */
    uint32_t first_row;           /* Requested first row, clamped to the available scroll distance. */
    ArgandTableSort sort;
    uint32_t column;              /* With select_cells: of the selected cell. */
    uint32_t first_column;        /* With sideways: how many columns after the pinned ones are scrolled off, at most as
                                   * many as it takes to see the last. */
} ArgandTableState;

typedef struct ArgandTableOptions {
    const ArgandTableColumn *columns;
    uint32_t column_count, row_count;
    const ArgandByteView *cells;   /* Flat row-major data. Each cell is counted UTF-8. */
    size_t cell_count;
    bool paged;                   /* Rows outside the supplied page are blank. */
    uint32_t page_start;          /* Display index of the page's first row. */
    ArgandTableReadRow read_row;   /* Optional row source, exclusive with cells and paged. */
    void *user;
    const ArgandTableStyle *style; /* NULL uses the stock control colors. */
    const ArgandTableState *state; /* NULL starts unselected or keeps the mounted table's state. */
    uint32_t preferred_rows;      /* Body rows preferred by layout. Zero selects 12. */
    uint32_t max_columns;         /* Zero selects 64. */
    uint32_t max_loaded_rows;     /* Zero selects 65536. Virtual rows do not count against this. */
    size_t max_cell_bytes;        /* Zero selects 1024 bytes per title or cell. */
    bool ascii;                   /* "^" and "v" by the sorted title and "|" for the position, for want of finer marks. */
    bool position;                /* Keep a column at the right edge for a mark that says which rows are in view. */
    const ArgandByteView *links;   /* Where each of the cells leads, laid out as they are and copied: an address that
                                   * argand_frame_link takes, or empty for nowhere. NULL: no cell leads anywhere. */
    ArgandTableReadRow read_links; /* With read_row, and called after it: the same for the row it read. Optional. */
    ArgandRgba link_foreground;    /* Text of a cell that leads somewhere, outside the selected row. Zero: as its row. */
    uint32_t header_letters;       /* How the titles' letters look: ARGAND_LETTERS_ bits (frame.h). Zero is plain. */
    ArgandRowSource *source;       /* The rows, exclusive with every other way to give them and with row_count, which it has.
                                   * Borrowed: destroyed, the table shows none. It has at least column_count columns,
                                   * and the table shows its first ones. */
    bool follow;                   /* With source: when the last row is in view and rows are added, so are they. */
    const ArgandTableStateMark *states; /* What the state columns name. Copied. */
    uint32_t state_count;          /* At most 256. */
    bool select_cells;             /* Select one cell of a row. Left and Right go to the next column. */
    bool sideways;                 /* Columns that do not fit keep their width, and Left, Right and a sideways wheel scroll
                                    * them. One that shares the width gets `least` cells, or as many as its title. */
    uint32_t pinned_columns;       /* So many of the first ones stay where they are meanwhile. */
    bool resizable;                /* A drag on the end of a heading changes the width of its column. With select_cells
                                    * Shift+Left and Shift+Right do. */
    bool bare;                     /* No headings, and no sorting by a person: one column and `follow` make a list or a log of
                                    * a source, however long. */
} ArgandTableOptions;

typedef struct ArgandTableView {
    ArgandTableState state;
    uint32_t first_row, visible_rows;   /* From the last successful publication. */
    uint32_t rows;                      /* How many there are now. */
    bool sorting;                       /* The rows of its source are still being put in order: they stand as before. */
} ArgandTableView;

/* The table has a pinned header and one row of text per record. It owns
 * copies of titles, styles, and resident cells. A row source and its user
 * context are borrowed until the table is reconfigured or removed. Literal
 * data is sorted stably, by UTF-8 bytes or, in a numeric column, by value. A
 * read_row callback or paged client supplies rows in the chosen order.
 *
 * With an ArgandRowSource (rows.h) the table reads the rows on the screen, and draws again only the cells that the
 * source says are not what they were. It shows no more rows than ARGAND_TABLE_NONE - 1. A source that does not sort is
 * sorted as literal data is: at once up to 65536 rows, and more in steps of the tree (argand_tree_tick), while the rows
 * stay as they stood. A person's sort, and what changes in the source, are put in order from the next step on, and the
 * selection stays with its row. One that was given together with a sort is an index of the new order from the start.
 *
 * A number is digits with a sign, a currency sign, commas between groups of
 * three, a fraction after a point, an exponent and a percent sign where it has
 * them: -$1,204.50, 7%, 1.5e-3. Every digit counts, however many there are.
 * Cells that hold anything else follow the numbers in either order. A cell of
 * a numeric column, or of one not aligned to the start, that is too wide ends
 * in an ellipsis: a number is never shown with digits missing and no sign of
 * it. */
ArgandResult argand_table_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                const ArgandTableOptions *options, ArgandNodeId *out);
/* Replace the data and column layout, keeping the node and focus. With no
 * explicit state, preserve selection and order if they still fit. A failed
 * replacement leaves the table intact. */
ArgandResult argand_table_configure(ArgandTree *tree, ArgandNodeId node, const ArgandTableOptions *options);
/* Write state without emitting a user intent. A selected row is brought
 * into view when its selection changes. Call with the current state to
 * invalidate and reread a row source. */
ArgandResult argand_table_set(ArgandTree *tree, ArgandNodeId node, ArgandTableState state);
ArgandResult argand_table_view(const ArgandTree *tree, ArgandNodeId node, ArgandTableView *out);
/* Which row of the literal data, or of the source, a display index is now: what an event's index stands for once the
 * table has sorted. A row that a read_row callback or a client of pages put in order is its display index. */
ArgandResult argand_table_row(const ArgandTree *tree, ArgandNodeId node, uint32_t index, uint32_t *out);
/* The width of a column, as a person's drag gives it, for tables that are not resizable too. It lasts until the column is
 * configured with another title or width. Zero goes back to what it was configured with. */
ArgandResult argand_table_resize(ArgandTree *tree, ArgandNodeId node, uint32_t column, uint32_t width);
/* How wide the first `count` columns are on the last published frame. Zero is one that is hidden, scrolled off or cut off. */
ArgandResult argand_table_widths(const ArgandTree *tree, ArgandNodeId node, uint32_t *out, uint32_t count);

enum { ARGAND_INTENT_TABLE = 0x4e540001 };
typedef enum ArgandTableEventKind {
    ARGAND_TABLE_SELECTED, ARGAND_TABLE_SCROLLED, ARGAND_TABLE_SORTED,
    ARGAND_TABLE_RESIZED,      /* A column has another width. */
    ARGAND_TABLE_MOVED_SIDEWAYS /* The columns are scrolled: index is how many of them are off. */
} ArgandTableEventKind;
typedef struct ArgandTableEvent {
    ArgandTableEventKind kind;
    uint32_t index;            /* A row for select or scroll, a column for sort and resize. */
    ArgandTableOrder order;    /* Only set by a sort event. */
    uint32_t column;           /* Of the cell that was selected, with select_cells. */
    uint32_t width;            /* Of a column that was resized. */
} ArgandTableEvent;
/* Decode the intent from a key, mouse, or wheel action. */
ArgandResult argand_table_event_decode(ArgandEventIntentView intent, ArgandTableEvent *out);

#ifdef __cplusplus
}
#endif
#endif
