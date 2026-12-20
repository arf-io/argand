#ifndef ARGAND_MENU_H
#define ARGAND_MENU_H

#include <argand/controls.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Emitted when an item is chosen; argand_menu_chosen_decode reads it. */
enum { ARGAND_INTENT_MENU = 0x4e550001 };

/* No item. */
#define ARGAND_MENU_NONE SIZE_MAX

typedef enum ArgandMenuItemFlags {
    ARGAND_MENU_SEPARATOR = 1u << 0,  /* a line between groups: no label, never highlighted */
    ARGAND_MENU_DISABLED = 1u << 1,   /* shown, never chosen and never opened */
    ARGAND_MENU_CHECKED = 1u << 2     /* drawn with the checkbox's mark */
} ArgandMenuItemFlags;

typedef struct ArgandMenuItem {
    ArgandByteView label;
    ArgandByteView shortcut;  /* shown at the right of the row; the program reads the keys itself */
    uint32_t depth;           /* 0: on the bar; 1: in a bar name's list; 2: in the list beside such an item; ... */
    uint64_t id;              /* the program's own number, given back when it is chosen */
    uint32_t flags;           /* ArgandMenuItemFlags */
} ArgandMenuItem;

typedef struct ArgandMenuOptions {
    const ArgandMenuItem *items;
    size_t count;
    bool hide_bar;                   /* no bar row: the menu opens only with argand_menu_open_at */
    bool ascii;                      /* frame the lists with ASCII rather than light lines */
    const ArgandControlStyle *style; /* NULL: the stock palette */
} ArgandMenuOptions;

typedef struct ArgandMenuState {
    size_t open;         /* lists open, 0 when closed */
    size_t highlighted;  /* the highlighted item, in the deepest open list or on the bar; ARGAND_MENU_NONE */
    bool active;         /* taking keys: a list is open, or the bar was entered with F10 */
} ArgandMenuState;

typedef struct ArgandMenuChosen { uint64_t id; size_t index; } ArgandMenuChosen;

/* A menu: a bar of names along its top row, and the program's own content,
 * mounted as the menu's children, below it. A bar name's list opens below the
 * name; any other item with a list opens it beside its row.
 * Lists are placed by argand_place (placement.h) inside the menu's whole area
 * and drawn over the content.
 *
 * While a list is open, or the bar is entered with F10, the menu takes keys
 * from any focused node inside it: Up, Down, Home and End move the highlight,
 * skipping separators and disabled items; Right opens the highlighted item's
 * list or moves to the next bar name; Left closes the deepest list or moves to
 * the previous bar name; Enter and Space choose or open; Escape closes one
 * list; a letter moves to the next item starting with it. A press on a bar
 * name opens or closes its list, a press on a row chooses it or opens its
 * list, a press anywhere else inside the menu closes every list, and the
 * pointer moving over a row highlights it. Choosing emits ARGAND_INTENT_MENU
 * and closes every list.
 *
 * The items are an outline: an item's list is the items after it one deeper,
 * up to the next item as shallow as it, so a zeroed item is on the bar. The
 * items and their texts are copied. The first item is on the bar, each item is
 * at most one deeper than the one before it, an item with a list is not a
 * separator, and a separator is not on the bar. Otherwise mount and configure
 * return ARGAND_RESULT_INVALID_ARGUMENT and change nothing. */
ArgandResult argand_menu_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                               const ArgandMenuOptions *options, ArgandNodeId *out);
/* Replace the items and look; closes every list. */
ArgandResult argand_menu_configure(ArgandTree *tree, ArgandNodeId node, const ArgandMenuOptions *options);
/* Open the bar's items as a list at a point in the menu's own cells, as at the
 * pointer. ARGAND_RESULT_OUT_OF_RANGE when there are no bar items. */
ArgandResult argand_menu_open_at(ArgandTree *tree, ArgandNodeId node, ArgandCellPoint point);
ArgandResult argand_menu_close(ArgandTree *tree, ArgandNodeId node);
ArgandResult argand_menu_get(const ArgandTree *tree, ArgandNodeId node, ArgandMenuState *out);
ArgandResult argand_menu_chosen_decode(ArgandIntentView intent, ArgandMenuChosen *out);

#ifdef __cplusplus
}
#endif

#endif
