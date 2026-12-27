#ifndef ARGAND_DIFF_H
#define ARGAND_DIFF_H

#include <argand/text.h>

#ifdef __cplusplus
extern "C" {
#endif

/* What became of a text: its lines and those of the text after it, which of them are new, which are gone, and what in a
 * line is another word now. Made of the two texts or read out of a patch. It draws nothing; diff_view.h does. */

typedef struct ArgandDiff ArgandDiff;

typedef enum ArgandDiffKind { ARGAND_DIFF_SAME, ARGAND_DIFF_REMOVED, ARGAND_DIFF_ADDED } ArgandDiffKind;

#define ARGAND_DIFF_NONE UINT32_MAX

typedef struct ArgandDiffLine {
    ArgandDiffKind kind;
    uint32_t before, after;       /* Its number in each text, from 1. Zero where it is not. */
    ArgandByteView text;          /* Without its end. A carriage return is still there. */
    bool unended;                 /* It is the last of its text and no line end follows it. */
    uint32_t other;               /* The line it was, or that it became, by index: one removed and one added that have
                                   * much in common. ARGAND_DIFF_NONE for all others. */
    uint32_t marks;               /* How many parts of it are not in the other one. */
} ArgandDiffLine;

typedef enum ArgandDiffSectionKind {
    ARGAND_DIFF_CHANGED,          /* Lines that changed with a few around them. */
    ARGAND_DIFF_UNCHANGED,        /* Many lines in a row that did not. */
    ARGAND_DIFF_FILE              /* The name of a file, without lines. The sections up to the next one are its own. */
} ArgandDiffSectionKind;

typedef struct ArgandDiffSection {
    ArgandDiffSectionKind kind;
    uint32_t first, count;        /* Its lines. */
    uint32_t before, after;       /* The numbers of its first line in each text. */
    uint32_t removed, added;      /* How many lines. Of a file: in all its sections. */
    ArgandByteView title;         /* Of a file its name now, or the one it had if it is gone. Of a part of a patch what the
                                   * patch says of it, often the function it is in. Empty otherwise. */
    ArgandByteView old_title;     /* The name a file had, if that was another one. */
} ArgandDiffSection;

typedef struct ArgandDiffInfo {
    uint32_t lines, sections, files;    /* Files: zero for two texts, and for a patch that names none. */
    uint32_t removed, added;
} ArgandDiffInfo;

typedef struct ArgandDiffOptions {
    uint32_t context;             /* How many unchanged lines stay with a change. Zero is 3. */
    bool whole;                   /* The unchanged lines get no sections of their own. */
    size_t max_bytes;             /* A longer text is OUT_OF_RANGE. Zero allows 16 MiB each, with 1,048,576 lines at most. */
} ArgandDiffOptions;

/* Compare two texts line by line. It finds a smallest set of lines to take out and put in, and where the texts have very
 * little in common a small one, so that the time stays in proportion to their length. Bytes are compared as they are, also
 * the ends of the lines. Options may be NULL. */
ArgandResult argand_diff_create(const ArgandAllocator *allocator, ArgandByteView before, ArgandByteView after,
                                const ArgandDiffOptions *options, ArgandDiff **out);
/* Read a patch as diff -u and git write them, with one file or many. INVALID_ARGUMENT for what is no patch, for one that
 * says there are more or fewer lines than there are, and for a combined one with two texts before. Of the options only
 * max_bytes counts. */
ArgandResult argand_diff_create_patch(const ArgandAllocator *allocator, ArgandByteView patch, const ArgandDiffOptions *options,
                                      ArgandDiff **out);
void argand_diff_destroy(ArgandDiff *diff);

ArgandResult argand_diff_info(const ArgandDiff *diff, ArgandDiffInfo *out);
/* The views last as long as the difference. */
ArgandResult argand_diff_line(const ArgandDiff *diff, uint32_t index, ArgandDiffLine *out);
ArgandResult argand_diff_section(const ArgandDiff *diff, uint32_t index, ArgandDiffSection *out);
/* A part of a line that is not in the other one, in bytes of its text. They come in order and do not touch. */
ArgandResult argand_diff_mark(const ArgandDiff *diff, uint32_t line, uint32_t index, ArgandByteSpan *out);
/* The text after, out of the text before. `file` is one of a patch, zero for the first or only one. INVALID_ARGUMENT if the
 * lines it takes out or leaves are not where it says. count is what it takes also if capacity was too small. */
ArgandResult argand_diff_apply(const ArgandDiff *diff, uint32_t file, ArgandByteView before, char *out, size_t capacity, size_t *count);

#ifdef __cplusplus
}
#endif
#endif
