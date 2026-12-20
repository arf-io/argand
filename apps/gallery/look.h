#ifndef ARGAND_GALLERY_LOOK_H
#define ARGAND_GALLERY_LOOK_H

#include "exhibit.h"

/* How a piece is shown: what its pictures are drawn with, and the colours it is in. A piece is made in one way and says
 * nothing of others; the SDK shows it in them (argand_tree_set_glyph_style, argand_tree_set_color_map). Each piece has a look of
 * its own, which is kept from one day to the next, and one sheet to change it stands over any of them. */

/* ---- the colours there are ------------------------------------------- */

/* In the order of the sheet: as the piece was made, the SDK's page palettes, a person's own, and the named palettes the
 * SDK ships. A key says which of them it is and lasts ("page:tidal", "own:2", "palette:gold"). */
typedef struct LookColors {
    char key[LOOK_KEY], name[48];
    bool as_made;                   /* page is not set: it is another one for every piece */
    int own;                        /* the number of one of a person's own, or 0 */
    ArgandPagePalette page;
} LookColors;
size_t look_count(void);
bool look_colors(size_t index, LookColors *out);
/* By its key. An empty one, and one there is no longer, is as made: false. index may be NULL. */
bool look_find(const char *key, LookColors *out, size_t *index);

/* ---- what is kept ---------------------------------------------------- */

/* Reads what was kept, which is in the folder argand_kit_data_folder("gallery"), in looks.json. A run for a script or a picture
 * has neither read nor written it, except under ARGAND_KIT_ANONYMOUS, which has a folder of its own. Call it once the program
 * runs: only then is it known which of them this is. */
void looks_open(void);
/* There is a file and it cannot be read: it stays as it is, and nothing is kept this time. */
bool looks_unread(void);
Look looks_of(const char *exhibit);
/* Keeps a look from now on, and writes it down. */
void looks_keep(const char *exhibit, const Look *look);

/* ---- the sheet -------------------------------------------------------- */

typedef struct LookSheet LookSheet;
typedef struct LookHost {
    /* Show the piece so: after every change in the sheet, also where only a colour of one's own changed. */
    void (*show)(void *user, const Look *look);
    /* The sheet is closed and what it was left on is kept. */
    void (*closed)(void *user);
    void *user;
} LookHost;
/* Mounted above everything else in a shell (argand_kit_shell_mount), where it takes no room and no input until it is opened. */
LookSheet *look_sheet_mount(ArgandTree *tree, ArgandNodeId shell, const LookHost *host);
void look_sheet_free(LookSheet *sheet);
/* For the piece in front, with the look it has. */
void look_sheet_open(LookSheet *sheet, const ExhibitSpec *spec, const Look *look, ArgandTimeUs now);
bool look_sheet_is_open(const LookSheet *sheet);
/* Before the tree is ticked and published. */
void look_sheet_update(LookSheet *sheet, ArgandTimeUs now, ArgandCellSize size);
/* Every event that reaches the program while the sheet is open is for it. at is NULL without a place. */
void look_sheet_event(LookSheet *sheet, const ArgandEvent *event, const ArgandCellPoint *at, ArgandEventReply *reply);
/* The key that opens and closes it, in the hall and in every piece: F4, which none of them uses and no page or terminal
 * keeps for itself. */
bool look_key(const ArgandEvent *event);

#endif
