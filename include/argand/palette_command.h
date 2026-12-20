#ifndef ARGAND_PALETTE_COMMAND_H
#define ARGAND_PALETTE_COMMAND_H

#include <argand/controls.h>
#include <argand/menu.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Everything a program can do, found by typing.
 *
 * The commands are a menu's items (menu.h), the outline a menu takes, so a
 * program declares them once: each item that has no list and is not a
 * separator is a command, named by its path, the labels of the items above it
 * and its own joined by " › " (U+203A; " > " in ASCII), as "File › Save". A
 * command under a disabled item is disabled too: it is shown faded and is never
 * highlighted or chosen. A checked item carries the checkbox's mark and a
 * shortcut is shown at the right, as in a menu. The items and their texts are
 * copied and checked as argand_menu_mount checks them.
 *
 * The top row is the query, edited on one line with the stock editor keys
 * (editor.h): typing, pasting, Left, Right, Home, End, Backspace and Delete,
 * Shift with a move to select. Below it, under a divider when there are three
 * rows or more, are the commands that match, best first, as many as the node's
 * rows hold. A command matches when the query's characters appear in its path
 * in order, ASCII letters in either case. Runs of adjacent characters and
 * characters at the start of a word rank a match higher, and equal matches keep
 * the given order; the characters matched are drawn in the engaged colour. An
 * empty query matches every command, in the given order.
 *
 * While focused, Up and Down move the highlight, Page Up and Page Down by the
 * rows shown, and the list scrolls to keep it in view; Enter chooses the
 * highlighted command. A press on a command chooses it and the pointer moving
 * over one highlights it; a press on the query places the caret there.
 * Choosing emits ARGAND_INTENT_MENU with the item's id and index, as a menu
 * does, and argand_menu_chosen_decode reads it. Showing and hiding the palette
 * are the program's: shown in a popover or a modal layer (modal.h), Escape asks
 * the layer to close. */
typedef struct ArgandPaletteCommandOptions {
    const ArgandMenuItem *items;
    size_t count;
    ArgandByteView placeholder;       /* drawn faded while the query is empty */
    bool ascii;                       /* ASCII rather than the stock glyphs */
    const ArgandControlStyle *style;  /* NULL: the stock palette */
} ArgandPaletteCommandOptions;

typedef struct ArgandPaletteCommandState {
    size_t commands;     /* the items that are commands */
    size_t matches;      /* the commands that match the query */
    size_t highlighted;  /* the highlighted command's item index; ARGAND_MENU_NONE when none */
} ArgandPaletteCommandState;

ArgandResult argand_palette_command_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                          const ArgandPaletteCommandOptions *options, ArgandNodeId *out);
/* Replace the commands and the look, keeping the query; the highlight goes to the best match. */
ArgandResult argand_palette_command_configure(ArgandTree *tree, ArgandNodeId node,
                                              const ArgandPaletteCommandOptions *options);
/* Replace the query with one line of strict UTF-8, the caret at its end; the highlight goes to the best match. */
ArgandResult argand_palette_command_set_query(ArgandTree *tree, ArgandNodeId node, ArgandByteView query);
/* The query, borrowed until it next changes. */
ArgandResult argand_palette_command_query(const ArgandTree *tree, ArgandNodeId node, ArgandByteView *out);
ArgandResult argand_palette_command_get(const ArgandTree *tree, ArgandNodeId node, ArgandPaletteCommandState *out);
/* The item index of the match at a rank, best first; ARGAND_RESULT_OUT_OF_RANGE past the last. */
ArgandResult argand_palette_command_match(const ArgandTree *tree, ArgandNodeId node, size_t rank, size_t *item);

#ifdef __cplusplus
}
#endif
#endif
