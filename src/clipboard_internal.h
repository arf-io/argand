#ifndef ARGAND_CLIPBOARD_INTERNAL_H
#define ARGAND_CLIPBOARD_INTERNAL_H

#include <argand/clipboard.h>
#include <argand/modal_edit.h>

typedef struct ArgandClipboardEdit {
    bool handled;    /* The event was used: nothing else looks at it. */
    bool changed;    /* The document changed. */
} ArgandClipboardEdit;

/* The three clipboard events on a document. A modal editor's edit goes into its history. Without a selection
 * nothing is handled. */
ArgandResult argand_clipboard_edit(ArgandEventContext *context, ArgandEditor *editor, ArgandModalEditor *modal,
                                   const ArgandEvent *event, ArgandEventReply *reply, ArgandClipboardEdit *out);
/* Delete the selection as one undo step. */
ArgandResult argand_modal_editor_delete_selected(ArgandModalEditor *modal);
/* Pasted text as a document takes it: no control characters but tabs and line feeds, and one line for a
 * document of one line. *owned is NULL when the text can be used as it is, else text.count bytes to release. */
ArgandResult argand_clipboard_clean(const ArgandAllocator *allocator, bool single_line, ArgandByteView text,
                                    ArgandByteView *out, char **owned);
/* Whether the dispatch under way reads keys and pastes as the clipboard's. */
bool argand_event_clipboard(const ArgandEventContext *context);

#endif
