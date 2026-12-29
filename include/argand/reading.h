#ifndef ARGAND_READING_H
#define ARGAND_READING_H

#include <argand/component.h>

#ifdef __cplusplus
extern "C" {
#endif

/* What the screen says, in the order a person reads it: a list of what is on it, each with what it is, what it is called
 * and what state it is in. For a screen reader, for a test that asks for a button by its name, for a search, and for a
 * program that has to describe what it shows.
 *
 * The order is that of the tree, the one the Tab key takes: a component comes before what is in it, and what is in it
 * stands in the order it was added. Only what is on the screen is told: a part that is scrolled out, not placed, or
 * wholly under something else is left out. */

/* What something is. New roles are added at the end. */
typedef enum ArgandRole {
    ARGAND_ROLE_TEXT,          /* words, and nothing to do with them */
    ARGAND_ROLE_GROUP,         /* a panel, a split, whatever holds other things and has a name */
    ARGAND_ROLE_IMAGE,         /* a drawing: a picture, a model, a plot */
    ARGAND_ROLE_LINK,          /* value is the address */
    ARGAND_ROLE_BUTTON,
    ARGAND_ROLE_CHECKBOX,
    ARGAND_ROLE_LIST, ARGAND_ROLE_LIST_ITEM,
    ARGAND_ROLE_RADIO_GROUP, ARGAND_ROLE_RADIO,
    ARGAND_ROLE_SELECT,        /* a list that opens; value is what is chosen */
    ARGAND_ROLE_TAB_LIST, ARGAND_ROLE_TAB,
    ARGAND_ROLE_MENU_BAR, ARGAND_ROLE_MENU, ARGAND_ROLE_MENU_ITEM,
    ARGAND_ROLE_SLIDER,        /* value is the number, or both of a range */
    ARGAND_ROLE_PROGRESS,      /* value is how far, as a percentage; none when nobody knows */
    ARGAND_ROLE_SCROLLBAR,     /* value is how far down, as a percentage */
    ARGAND_ROLE_TEXT_FIELD,    /* value is what stands in it */
    ARGAND_ROLE_TABLE, ARGAND_ROLE_COLUMN_HEADER, ARGAND_ROLE_ROW, ARGAND_ROLE_CELL,
    ARGAND_ROLE_FORM,
    ARGAND_ROLE_DIALOG,        /* it stands in front of the rest and has the keys */
    ARGAND_ROLE_WINDOW,
    ARGAND_ROLE_ALERT,         /* a notification */
    ARGAND_ROLE_STATUS,        /* what goes on, in few words */
    ARGAND_ROLE_TOOLTIP,
    ARGAND_ROLE_SECTION,       /* a heading that opens and closes what is under it */
    ARGAND_ROLE_TERMINAL,      /* the screen of another program */
    ARGAND_ROLE_HEADING        /* of a part of a page; value is its rank, "1" for the highest */
} ArgandRole;

/* What state it is in: any of these together. New ones are added at the end. */
typedef enum ArgandReadingState {
    ARGAND_READING_FOCUSED = 1,      /* it has the keys */
    ARGAND_READING_DISABLED = 2,
    ARGAND_READING_SELECTED = 4,     /* chosen among others */
    ARGAND_READING_CHECKED = 8,
    ARGAND_READING_EXPANDED = 16,    /* open */
    ARGAND_READING_COLLAPSED = 32,   /* it can be opened */
    ARGAND_READING_HIGHLIGHTED = 64, /* the one that Enter would take */
    ARGAND_READING_SECRET = 128,     /* a password: its value is never told */
    ARGAND_READING_INVALID = 256,    /* what stands in it is refused */
    ARGAND_READING_BUSY = 512,
    ARGAND_READING_BEHIND = 1024,    /* on the screen, but a dialog in front of it has the keys */
    ARGAND_READING_ASCENDING = 2048, /* a column the rows are in the order of */
    ARGAND_READING_DESCENDING = 4096
} ArgandReadingState;

typedef struct ArgandReading ArgandReading;

/* One thing on the screen. The strings belong to the reading. */
typedef struct ArgandReadingItem {
    ArgandNodeId node;         /* the component it is a part of */
    ArgandRole role;
    uint32_t state;            /* ARGAND_READING_ bits */
    uint32_t level;            /* how many items it is in: 0 for one that is in none */
    ArgandCellRect bounds;     /* what can be seen of it, in cells of the screen */
    ArgandByteView name;       /* what it is called, or what it says; may be empty, and may hold line breaks */
    ArgandByteView value;      /* what it holds, for the roles that hold something */
    size_t place, places;      /* the third (3) of seven, counting those that are scrolled out; 0 of 0 when not counted */
} ArgandReadingItem;

/* Zero tells everything that can be seen. */
typedef struct ArgandReadingOptions {
    bool front_only;           /* leave out what a dialog keeps the keys from (ARGAND_READING_BEHIND) */
} ArgandReadingOptions;

/* Read what the tree published last. The answer is a copy: it stays as it is when the tree changes or goes. Names and
 * states are the present ones, places are those of the last publish, so read after a publish. NULL options are zero.
 * WRONG_PHASE before the first publish and from inside a callback. A failed call leaves *out as it was.
 *
 * A stock component tells its own parts. Any other gives the text it painted, without lines and blocks, as
 * ARGAND_ROLE_TEXT. */
ArgandResult argand_tree_read(const ArgandTree *tree, const ArgandReadingOptions *options, ArgandReading **out);
size_t argand_reading_count(const ArgandReading *reading);
/* OUT_OF_RANGE from the count on. */
ArgandResult argand_reading_item(const ArgandReading *reading, size_t index, ArgandReadingItem *out);
void argand_reading_destroy(ArgandReading *reading);

/* The whole reading as text, a line for each item: two spaces for each level, the role, the name in quotation marks, the
 * value after "=", the states, and "3 of 7". Control characters, quotation marks and backslashes are written as in JSON.
 * Two readings that say the same are the same bytes, so it can be kept in a file and compared. required, when given,
 * receives the bytes needed, without a final zero; with too little room INSUFFICIENT_BUFFER, and nothing is written. */
ArgandResult argand_reading_text(const ArgandReading *reading, char *out, size_t capacity, size_t *required);

/* "list item" for ARGAND_ROLE_LIST_ITEM; NULL for a number that is no role. */
const char *argand_role_name(ArgandRole role);

/* What a component is called, for one that has no words of its own, such as a slider or a drawing, or in place of those it
 * has. The bytes are copied, and an empty name takes it away. Nothing is drawn differently. INVALID_ARGUMENT for bytes
 * that are not UTF-8 text. */
ArgandResult argand_tree_set_name(ArgandTree *tree, ArgandNodeId node, ArgandByteView name);
/* The name given with argand_tree_set_name, empty for none. It is borrowed until it is set again or the node goes. */
ArgandResult argand_tree_name(const ArgandTree *tree, ArgandNodeId node, ArgandByteView *out);

#ifdef __cplusplus
}
#endif

#endif
