/* This source beside the latest release of it. Every release has a list of its files with the SHA-256 of each
 * (argand-source.sha256); the SHA-256 of that list is the one that stands for the whole source. source.c makes the same
 * list here and compares, diff.c finds the lines that differ in a file, and review.c shows them. */
#ifndef BUILD_ARGAND_NOW_SOURCE_H
#define BUILD_ARGAND_NOW_SOURCE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { SHA_TEXT = 65, SOURCE_PATH = 1024 };

/* ---- SHA-256 (FIPS 180-4) -------------------------------------------- */

typedef struct Sha { uint32_t state[8]; uint64_t count; unsigned char part[64]; } Sha;
void sha_begin(Sha *sha);
void sha_add(Sha *sha, const void *bytes, size_t count);
void sha_end(Sha *sha, char text[SHA_TEXT]);

/* ---- the source ------------------------------------------------------ */

typedef struct Source {
    char version[32], yours[SHA_TEXT];                          /* what this source says it is, and its SHA-256 */
    char release[32], tag[64], theirs[SHA_TEXT];                /* the latest release; empty where none was found */
    bool published;                     /* it is, unchanged, the release of its own version, though a later one is out */
    int files, changed, added, missing;
} Source;

/* Compares, says what it finds in lines, and keeps it in build/source. The program runs itself for this, as a step:
 * 0, or 1 when the files cannot be read. No release or no network is not a fault: it says so. */
int source_check(const char *root);
/* Downloads the release that was compared with, and checks every file of it. Also a program of its own. */
int source_fetch(const char *root);
/* What source_check kept. False when it has not run. */
bool source_read(const char *root, Source *out);
bool source_differs(const Source *source);
/* Whether these two were asked about before, so that building again does not ask again; and that they are now. */
bool source_answered(const char *root, const Source *source);
void source_answer(const char *root, const Source *source);

typedef enum ChangeKind { CHANGE_EDITED = 'M', CHANGE_ADDED = 'A', CHANGE_MISSING = 'D' } ChangeKind;
typedef struct Change { ChangeKind kind; char *path; } Change;
/* The files that differ: edited, gone and new, by name each. changes_free gives them back. */
Change *source_changes(const char *root, int *count);
void changes_free(Change *changes, int count);
/* A changed file as it is in the release, and here; both end up in memory of the caller's. */
bool source_files(const char *root, const Source *source, const Change *change, char **theirs, size_t *theirs_bytes, char **yours, size_t *yours_bytes);

/* ---- what differs in a file ------------------------------------------ */

typedef struct Piece { const char *bytes; size_t count; } Piece;             /* a line, without its end */
typedef struct DiffRow {
    enum { ROW_SAME, ROW_REMOVED, ROW_ADDED, ROW_BOTH, ROW_GAP } kind;      /* ROW_BOTH is a pair, side by side */
    int from, to;                       /* line numbers from 1, 0 where there is none; of a gap, how many lines are left out */
} DiffRow;
typedef struct Diff {
    Piece *old_line, *new_line;
    int old_lines, new_lines, added, removed;
    DiffRow *inline_row, *beside_row;
    int inline_rows, beside_rows;
    bool binary;
} Diff;
/* The bytes must outlive it. False when there is no memory. */
bool diff_make(Diff *diff, const char *old_bytes, size_t old_count, const char *new_bytes, size_t new_count);
void diff_free(Diff *diff);
/* How many bytes two lines have in common at the start and at the end, whole characters only. */
void diff_common(Piece a, Piece b, size_t *start, size_t *end);

#endif
