#ifndef ARGAND_ACCORDION_H
#define ARGAND_ACCORDION_H

#include <argand/controls.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Emitted when a person opens or closes a section; argand_accordion_toggled_decode reads it. */
enum { ARGAND_INTENT_ACCORDION = 0x4e550005 };

typedef struct ArgandAccordionOptions {
    const ArgandByteView *titles;    /* one per section; the bodies are the node's children, in the same order */
    size_t count;
    const bool *open;                /* count flags: the sections open; NULL: every section closed */
    bool single;                     /* at most one section open: opening one closes the one that was */
    bool fill;                       /* the open bodies share the rows below the titles; otherwise each takes its own */
    bool ascii;                      /* "v" and ">" in place of the triangles */
    const ArgandControlStyle *style; /* NULL: the stock control style */
} ArgandAccordionOptions;

typedef struct ArgandAccordionState {
    size_t current;  /* the title the keys act on; 0 when there are none */
    size_t opened;   /* how many sections are open */
} ArgandAccordionState;

/* What a person did: the section, and whether it is now open. */
typedef struct ArgandAccordionToggled {
    size_t index;
    bool open;
} ArgandAccordionToggled;

/* An accordion: a title on a row of its own for each section, and below an
 * open section's title its body, the node's child in the order of the titles.
 * A closed section's body is not placed, so it is neither drawn nor reached by
 * the pointer or by focus; a child beyond the titles is not placed either.
 *
 * Every title keeps its row while there are rows for it. Without fill, each
 * open body takes the rows it measures, earlier sections first, from the rows
 * left below the titles; with fill, the open bodies share those rows, the
 * earlier ones taking a row more when they do not divide evenly. A section
 * whose title has no row left is not shown.
 *
 * With the node focused, Up and Down move between the titles, Home and End go
 * to the first and last, Enter and Space open or close the current section,
 * Right opens it and Left closes it; keys to a body stay the body's. A press on
 * a title makes it current and opens or closes its section.
 *
 * A person's change emits ARGAND_INTENT_ACCORDION before anything changes; with
 * single, opening a section also closes the one that was open, and the intent
 * names only the one opened. The titles and their texts are copied. Mount and
 * configure refuse titles without data, and with single more than one section
 * open, with ARGAND_RESULT_INVALID_ARGUMENT, and change nothing. */
ArgandResult argand_accordion_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                    const ArgandAccordionOptions *options, ArgandNodeId *out);
/* Replace the titles, the open sections and the look; the current title stays when it is still there. */
ArgandResult argand_accordion_configure(ArgandTree *tree, ArgandNodeId node, const ArgandAccordionOptions *options);
/* Open or close a section from the program: no intent is emitted. With single, opening one closes the others. A
 * focused node in a body it closes loses focus at the next publication; the program moves focus where it wants
 * it. ARGAND_RESULT_OUT_OF_RANGE at or past the count. */
ArgandResult argand_accordion_set(ArgandTree *tree, ArgandNodeId node, size_t index, bool open);
/* Whether a section is open. ARGAND_RESULT_OUT_OF_RANGE at or past the count. */
ArgandResult argand_accordion_is_open(const ArgandTree *tree, ArgandNodeId node, size_t index, bool *out);
ArgandResult argand_accordion_get(const ArgandTree *tree, ArgandNodeId node, ArgandAccordionState *out);
/* The section an ARGAND_INTENT_ACCORDION opened or closed. */
ArgandResult argand_accordion_toggled_decode(ArgandIntentView intent, ArgandAccordionToggled *out);

#ifdef __cplusplus
}
#endif

#endif
