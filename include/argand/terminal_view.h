#ifndef ARGAND_TERMINAL_VIEW_H
#define ARGAND_TERMINAL_VIEW_H

#include <argand/component.h>
#include <argand/event_rules.h>
#include <argand/terminal.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A terminal (terminal.h) as a component: it shows the screen and what was scrolled out above it, takes keys, text,
 * pastes and the pointer to the program, and lets a person scroll, select and copy. It starts no program: write what
 * the program says to the terminal, and take what waits in argand_terminal_output to the program. */

typedef struct ArgandTerminalViewOptions {
    ArgandTerminal *terminal;     /* Borrowed; destroyed, the view is empty. NULL: the view has one of its own, which
                                   * stays when the view is configured without one again. */
    const ArgandTerminalOptions *own;  /* For its own when it is made. NULL: stock. */
    ArgandCellSize preferred;     /* Preferred by layout. Zero: the size of a fixed terminal, else 80 by 24. */
    bool fixed;                   /* The terminal keeps its size, and what has no room is cut off. Otherwise it gets the
                                   * size of the view whenever that is published: compare the size in
                                   * argand_terminal_info afterwards and tell the pseudoterminal. Of several views of one
                                   * terminal all but one are to be fixed. */
    bool read_only;               /* Nothing a person does reaches the program. */
    bool tab_leaves;              /* Tab goes on to the next element in place of the program. */
    bool steady;                  /* The cursor never blinks. */
    ArgandCellStyle selected;     /* A colour with alpha zero is stock: a blue ground, and the ink that is there. */
} ArgandTerminalViewOptions;

typedef struct ArgandTerminalShown {
    ArgandCellSize size;          /* From the last publication. */
    uint64_t line;                /* The first line shown, counted as argand_terminal_info counts them. */
    bool follows;                 /* It shows the screen, and stays with it. */
    bool selected;
    ArgandTerminalRange selection;
} ArgandTerminalShown;

/* With the focus every key goes to the program, except these. Shift with Page Up, Page Down, Home and End scrolls, as
 * the wheel does, unless a program has the alternate screen. The copy keys of the clipboard policy with more than
 * Control, such as Control+Shift+C and Super+C, copy (clipboard.h); Control+C alone is the program's. Of a view that is
 * read only the keys scroll without Shift too, and Tab goes on.
 *
 * Dragging selects, a double press selects words and a triple one lines, Alt selects a block, Shift with a press goes on
 * from where the selection began. When the program asked for the mouse it gets it, and Shift selects. A selection goes
 * when something in it changes. What a person types brings the screen back into view.
 *
 * Only the lines that changed and the cursor are painted again. That holds for a terminal with a ground of its own
 * (ArgandTerminalColorScheme.background): without one, what lies under a cursor that leaves has to come back, and the whole
 * tree is painted for it.
 *
 * While the program asks to wait with showing its picture, the last whole one stays, at most 0.15 seconds. The cursor is a cell
 * filled with its colour with the focus, half as strong without it; a line or a bar where the program asked for one. */
ArgandResult argand_terminal_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                        const ArgandTerminalViewOptions *options, ArgandNodeId *out);
/* Replace the options. With the same terminal the place and the selection stay. */
ArgandResult argand_terminal_view_configure(ArgandTree *tree, ArgandNodeId node, const ArgandTerminalViewOptions *options);
/* The terminal it shows, to be written to: its own until the view is destroyed or given another. */
ArgandResult argand_terminal_view_terminal(const ArgandTree *tree, ArgandNodeId node, ArgandTerminal **out);
ArgandResult argand_terminal_view_shown(const ArgandTree *tree, ArgandNodeId node, ArgandTerminalShown *out);
/* Show from this line on, as near as there is, without an event. ARGAND_TERMINAL_END follows the screen. */
#define ARGAND_TERMINAL_END 0xffffffffffffffffu      /* UINT64_MAX in digits: what makes the Rust names cannot follow the macro on Linux */
ArgandResult argand_terminal_view_scroll(ArgandTree *tree, ArgandNodeId node, uint64_t line);
/* Select without an event, and without scrolling. NULL selects nothing. */
ArgandResult argand_terminal_view_select(ArgandTree *tree, ArgandNodeId node, const ArgandTerminalRange *range);

enum { ARGAND_INTENT_TERMINAL = 0x4e55000b };
typedef enum ArgandTerminalViewEventKind {
    ARGAND_TERMINAL_VIEW_OUTPUT,       /* Bytes wait for the program; count is how many. */
    ARGAND_TERMINAL_VIEW_SCROLLED,     /* line is the first one shown now, ARGAND_TERMINAL_END when it follows the screen. */
    ARGAND_TERMINAL_VIEW_SELECTED      /* count is the bytes of the text that is selected, zero for none. */
} ArgandTerminalViewEventKind;
typedef struct ArgandTerminalViewEvent {
    ArgandTerminalViewEventKind kind;
    uint64_t line, count;
} ArgandTerminalViewEvent;
ArgandResult argand_terminal_view_event_decode(ArgandEventIntentView intent, ArgandTerminalViewEvent *out);

#ifdef __cplusplus
}
#endif
#endif
