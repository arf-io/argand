#ifndef ARGAND_TERMINAL_H
#define ARGAND_TERMINAL_H

#include <argand/event.h>
#include <argand/frame.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The screen of a program that runs in a pseudoterminal, without the pseudoterminal: the program's bytes go in, cells
 * come out, and what the person types comes out as the bytes the program expects. The terminal owns no descriptor and
 * starts no program: read and write the pseudoterminal yourself, wherever it is. It needs no tree and no scene; a
 * terminal view (terminal_view.h) shows one.
 *
 * It is a terminal of the kind xterm-256color names: colours, letters, links, scrolling regions, the alternate
 * screen, mouse reports, bracketed paste, title and folder, the kitty keyboard flags 1, 2 and 8. It reads UTF-8.
 * What it does not know it leaves out whole, pictures among it: no part of a sequence ever shows as text, and a
 * broken sequence changes nothing but the screen. It keeps to one thread at a time. */
typedef struct ArgandTerminal ArgandTerminal;

/* What the program's colours are. Alpha zero is stock: ink of 220, 220, 220, no ground, a cursor in the ink. */
typedef struct ArgandTerminalColorScheme {
    ArgandRgba foreground;
    ArgandRgba background;        /* Of a cell the program gave no ground. No alpha: what lies under it shows. */
    ArgandRgba cursor;
    const ArgandRgba *palette;    /* The colours 0 to 255 by number. Copied. For the others see argand_palette_xterm. */
    size_t palette_count;
} ArgandTerminalColorScheme;

/* How many lines a terminal keeps above its screen: zero is ARGAND_TERMINAL_SCROLLBACK. */
enum { ARGAND_TERMINAL_SCROLLBACK = 10000, ARGAND_TERMINAL_MOST_SCROLLBACK = 10000000 };
#define ARGAND_TERMINAL_NO_SCROLLBACK UINT32_MAX

typedef struct ArgandTerminalOptions {
    ArgandCellSize size;          /* 1 to 4096 each way. Zero, both together, is 80 by 24. */
    uint32_t scrollback;
    ArgandWidthPolicy widths;     /* Zero, each: one column for ambiguous characters, two for emoji. */
    ArgandTerminalColorScheme colors;
    bool ignore_copies;           /* The program may not hand over text to copy (OSC 52). It is never told what the
                                   * clipboard holds, whatever this says. */
} ArgandTerminalOptions;

typedef enum ArgandTerminalCursor {
    ARGAND_TERMINAL_CURSOR_BLOCK, ARGAND_TERMINAL_CURSOR_UNDERLINE, ARGAND_TERMINAL_CURSOR_BAR
} ArgandTerminalCursor;

/* What of the mouse the program asked for. */
typedef enum ArgandTerminalMouse {
    ARGAND_TERMINAL_MOUSE_NONE, ARGAND_TERMINAL_MOUSE_PRESSES, ARGAND_TERMINAL_MOUSE_BUTTONS,
    ARGAND_TERMINAL_MOUSE_DRAGS, ARGAND_TERMINAL_MOUSE_MOVES
} ArgandTerminalMouse;

typedef struct ArgandTerminalInfo {
    ArgandCellSize size;
    /* Lines are counted from the first one the program ever wrote, so that a line keeps its number when the screen
     * scrolls. The screen begins at `top`; from `first` up to there is what was scrolled out and is still kept.
     * On the alternate screen the lines above `top` are those of the main one. A resize to other columns breaks the
     * lines anew and gives them new, higher numbers. */
    uint64_t first, top;
    ArgandCellPoint cursor;       /* On the screen. */
    bool cursor_visible, cursor_blinks;
    ArgandTerminalCursor cursor_shape;
    ArgandRgba cursor_color;
    bool alternate;               /* A program that uses the whole screen has the alternate one. */
    bool updating;                /* The program is in the middle of a picture and asks to wait with showing it. */
    bool bracketed_paste, focus_events;
    bool wheel_keys;              /* On the alternate screen the wheel is sent as arrow keys. */
    ArgandTerminalMouse mouse;
    ArgandByteView title;         /* This and the texts below: UTF-8, borrowed until the terminal changes. */
    ArgandByteView directory;     /* The folder the program is in as it says so: an address such as file://host/path. */
    uint64_t bells;               /* How often it rang. */
    ArgandByteView copied;        /* What the program last asked to copy, and how often it did. */
    uint64_t copies;
    uint64_t revision;            /* Grows when anything above or a line changes. */
} ArgandTerminalInfo;

/* A NULL allocator uses the default, NULL options are all zero. */
ArgandResult argand_terminal_create(const ArgandAllocator *allocator, const ArgandTerminalOptions *options, ArgandTerminal **out);
/* A view that shows it is empty from then on. NULL is fine. */
void argand_terminal_destroy(ArgandTerminal *terminal);

/* The calls that change the screen answer ARGAND_RESULT_WRONG_PHASE while a tree that shows the terminal is at work. */

/* What the program wrote, cut wherever it was cut. Without memory for all of it the call says how much it took; the
 * terminal is as whole as before, and the rest can be given again. consumed may be NULL. */
ArgandResult argand_terminal_write(ArgandTerminal *terminal, ArgandByteView bytes, size_t *consumed);
/* Give the screen another size and tell the program's pseudoterminal yourself. Lines of the main screen that were
 * wrapped are wrapped anew; the alternate screen is cut or gets empty cells. All or nothing. */
ArgandResult argand_terminal_resize(ArgandTerminal *terminal, ArgandCellSize size);
/* Other colours, also for what is on the screen. What the program set itself is forgotten. */
ArgandResult argand_terminal_set_colors(ArgandTerminal *terminal, const ArgandTerminalColorScheme *colors);
/* As after argand_terminal_create, in the size and the colours it has. The lines above the screen go too. */
ArgandResult argand_terminal_reset(ArgandTerminal *terminal);

ArgandResult argand_terminal_info(const ArgandTerminal *terminal, ArgandTerminalInfo *out);

typedef struct ArgandTerminalLine {
    uint64_t revision;            /* That of the terminal when the line last changed. */
    uint32_t columns;             /* How many cells are in use, from the first on. */
    bool wraps;                   /* The next line goes on with this one. */
} ArgandTerminalLine;
/* A line that is kept or on the screen; any other is OUT_OF_RANGE. */
ArgandResult argand_terminal_line(const ArgandTerminal *terminal, uint64_t line, ArgandTerminalLine *out);
/* A cell as it is to be drawn: colours, letters and address resolved, the owner zero, the lead's y zero. An empty cell
 * has no glyph. Hidden text has none either. The glyph and the address are borrowed until the next call with this
 * terminal. The cursor is not part of it. */
ArgandResult argand_terminal_cell(const ArgandTerminal *terminal, uint64_t line, uint32_t column, ArgandCellView *out);

/* From one cell up to and without another, in reading order, or the block between two corners. */
typedef struct ArgandTerminalRange {
    uint64_t first_line, last_line;      /* Both belong to it. */
    uint32_t first_column, last_column;  /* Of the first line, and of the last one: up to and without this. */
    bool block;                          /* Every line from first_column to last_column. */
} ArgandTerminalRange;
/* The text in a range, wrapped lines as one, other lines ended with a line feed, without the empty cells at their
 * ends. Lines that are gone are left out. A NULL text with no capacity asks for the count of bytes; too small a
 * buffer is INSUFFICIENT_BUFFER with the count, and nothing is written. */
ArgandResult argand_terminal_text(const ArgandTerminal *terminal, const ArgandTerminalRange *range, char *text, size_t capacity,
                                  size_t *count);

/* A key, text, a paste, a pointer on the screen's cells, the wheel, or focus gained or lost, as the bytes the program
 * expects now. They wait in argand_terminal_output. key_text is the text a key event came with; without it a key that
 * types a character is not used, and its text comes as ARGAND_EVENT_TEXT. `used` says whether the program has a use
 * for the event; what it has none for, such as the wheel when it did not ask for the mouse, is the caller's. It may be
 * NULL. A program that did not ask for bracketed paste gets a line of a paste after the other as if typed. */
ArgandResult argand_terminal_event(ArgandTerminal *terminal, const ArgandEvent *event, ArgandByteView key_text, bool *used);
/* What waits to be written to the program: what was typed, and the terminal's answers to the program's questions.
 * Borrowed until the next call that changes the terminal. After 65536 bytes that nobody takes, answers are left out. */
ArgandByteView argand_terminal_output(const ArgandTerminal *terminal);
/* The first `count` bytes of it were written and go. */
ArgandResult argand_terminal_sent(ArgandTerminal *terminal, size_t count);

#ifdef __cplusplus
}
#endif
#endif
