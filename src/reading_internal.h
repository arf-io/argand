#ifndef ARGAND_READING_INTERNAL_H
#define ARGAND_READING_INTERNAL_H

#include <argand/editor.h>
#include <argand/reading.h>
#include <argand/text.h>

#include "component_internal.h"

/* How a stock component tells what it shows (ArgandNode.describe). It is asked outside of a frame, about its last one.
 * The first part it tells is the component itself: that one has the focus and the name of argand_tree_set_name. */
typedef struct ReadingContext ReadingContext;

typedef struct ReadingPart {
    ArgandRole role;
    uint32_t state;
    ArgandByteView name, value;
    ArgandCellRect bounds;     /* In the node's cells; without columns the whole node. */
    size_t place, places;
} ReadingPart;

typedef ArgandResult (*ReadingDescribe)(const void *state, ReadingContext *context, ArgandCellSize assigned);

ArgandResult argand_reading_say(ReadingContext *context, const ReadingPart *part);
/* From here on what is told, and what the children tell, is in the part before; out ends it. */
void argand_reading_in(ReadingContext *context);
void argand_reading_out(ReadingContext *context);
/* Tell a child here; the children that are not told by the end follow in their order. */
ArgandResult argand_reading_child(ReadingContext *context, ArgandNodeId child);
/* The next child after previous (a zero one for the first), a zero one after the last. */
ArgandNodeId argand_reading_next(const ReadingContext *context, ArgandNodeId previous);
/* The children tell nothing: they are parts of the component that it has told itself. */
void argand_reading_whole(ReadingContext *context);
/* What the node's paint attached (argand_component_attach_paint_data), or NULL. */
const void *argand_reading_paint_data(const ReadingContext *context);
/* The words the node painted in bounds, one line for each row, without lines and blocks. Borrowed until the next call. */
ArgandResult argand_reading_shown(ReadingContext *context, ArgandCellRect bounds, ArgandByteView *out);
/* Words of the component: all of them when all its rows can be seen, else those that can. */
ArgandResult argand_reading_words(ReadingContext *context, ArgandRole role, uint32_t state, const ArgandText *text);
static inline ArgandByteView argand_reading_of(const ArgandText *text)
{
    return text ? argand_text_bytes(text) : (ArgandByteView){0};
}
/* The part for a document that is edited: its text, or that it is a secret when the document is private. */
ReadingPart argand_reading_document(const ArgandEditor *editor);
/* number in decimal digits, written into out. */
ArgandByteView argand_reading_number(uint64_t number, char out[20]);
/* "40 %" of value in total, written into out. */
ArgandByteView argand_reading_percent(uint64_t value, uint64_t total, char out[8]);

/* A drawing: nothing to tell but that it is one, and its name. */
ArgandResult argand_reading_drawing(const void *state, ReadingContext *context, ArgandCellSize assigned);
/* Something that only holds or adorns others: told when it has a name, and what is in it is told in it then. */
ArgandResult argand_reading_holder(const void *state, ReadingContext *context, ArgandCellSize assigned);

/* The scope that keeps the focus, or a zero node. */
ArgandNodeId argand_tree_front(const ArgandTree *tree);

static inline void argand_tree_describes(ArgandTree *tree, ArgandNodeId node, ReadingDescribe describe)
{
    tree->nodes[node.slot].describe = describe;
}

#endif
