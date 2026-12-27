#ifndef ARGAND_CLIPBOARD_H
#define ARGAND_CLIPBOARD_H

#include <argand/component.h>
#include <argand/present.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Copy, cut, paste and select all, the same in every host.
 *
 * It is asked for: ArgandDispatchPolicy.clipboard, or a host's own setting that sets it. Without it no key is
 * read as one of these, and no component is sent one of their events.
 *
 * With it, a key that no component used becomes ARGAND_EVENT_COPY, ARGAND_EVENT_CUT or ARGAND_EVENT_SELECT_ALL
 * for the focus. A component that answers calls argand_event_copy with the text and consumes the event. With
 * nothing to copy it leaves the event alone, so that the key keeps its other meaning. The stock editor and
 * prompt answer all three. A copy key that the policy reserves (Ctrl+C often ends a program) first copies what
 * is selected; with nothing selected it stays reserved.
 *
 * ArgandDispatchResult.copied tells the host to put argand_tree_copied on the system's clipboard. A paste is
 * ARGAND_EVENT_PASTE from the host, and only when the person pastes. With the policy the stock editor and prompt
 * take pasted text as text: control characters are dropped, line ends become line feeds, and a document of one
 * line gets spaces for its breaks. A component that shows another tree passes the policy on, and calls
 * argand_event_copy with the inner tree's text when the inner dispatch copied. */

/* The event a key asks for, or false for any other key and for releases.
 *   copy         Ctrl+C, Ctrl+Shift+C, Ctrl+Insert, Super+C
 *   cut          Ctrl+X, Ctrl+Shift+X, Shift+Delete, Super+X
 *   paste        Ctrl+V, Ctrl+Shift+V, Shift+Insert, Super+V
 *   select all   Ctrl+A, Super+A
 * Super is the Command key of a Mac. Caps Lock and Num Lock do not matter. A dispatch never pastes by itself:
 * the host gives the key to the tree and pastes when nothing used it. */
bool argand_clipboard_key(const ArgandKeyInput *key, ArgandEventKind *out);

/* The text last copied or cut in this tree, empty before the first. It is the program's own clipboard, there
 * also when the system's cannot be reached. Borrowed until the next dispatch, argand_tree_copy or destroy. */
ArgandByteView argand_tree_copied(const ArgandTree *tree);
/* Copy text for the program itself: a Copy button's, or a whole document. The next dispatch, or the one it is
 * called in, reports it as copied, and so does a host that is stepped. */
ArgandResult argand_tree_copy(ArgandTree *tree, ArgandByteView text);
/* Whether a paste would go into something now, for a host that shows a menu or a keyboard on the screen. It
 * dispatches an empty ARGAND_EVENT_PASTE, which a component that takes text consumes without a change. */
bool argand_tree_takes_text(ArgandTree *tree);

/* What became of copied text. The library draws and says nothing; a program can. */
typedef enum ArgandCopyStatus {
    ARGAND_COPY_NONE,       /* nothing new */
    ARGAND_COPY_SENT,       /* written to the terminal, which has not yet said whether it takes it */
    ARGAND_COPY_TAKEN,      /* written, and the terminal says that programs may write its clipboard */
    ARGAND_COPY_UNSURE,     /* written, and the terminal does not say so, or says nothing: it may have dropped it */
    ARGAND_COPY_TOO_LONG    /* longer than the limit: not written */
} ArgandCopyStatus;

/* The stock limit for a terminal: an OSC 52 sequence of 100,000 bytes. */
enum { ARGAND_CLIPBOARD_TERMINAL_BYTES = 74994 };
/* Write text to a terminal's clipboard with OSC 52. argand_posix_host does this on its own when asked. Zero
 * for the limit is ARGAND_CLIPBOARD_TERMINAL_BYTES. The status is SENT, TOO_LONG, or NONE for no text. The
 * library never asks a terminal for what its clipboard holds. */
ArgandResult argand_clipboard_to_terminal(ArgandByteView text, size_t limit, ArgandOutputWrite write, void *context,
                                          ArgandCopyStatus *out);

#ifdef __cplusplus
}
#endif
#endif
