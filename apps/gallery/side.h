#ifndef ARGAND_GALLERY_SIDE_H
#define ARGAND_GALLERY_SIDE_H

#include "exhibit.h"

/* A second thread for the pieces beside the one in front. A large one (a
 * 3D model) takes longer to draw than a picture may last, and drawn in turn
 * with the rest it would hold every fourth picture up. One piece at a time
 * is away on that thread; until it is back its last picture is shown.
 *
 * All of these are called by the program's own thread. A piece that is away
 * belongs to the other one: only exhibit_shown may be asked about it. */

/* Whether there is a second thread, which the first question starts. */
bool side_there(void);
/* Send a piece away to be advanced, as exhibit_advance does it. False when
 * one is away already, or when there is no second thread: then nothing happened. */
bool side_give(Exhibit *exhibit, ArgandTimeUs now, ArgandCellSize size);
/* Whether a piece could be given. Takes back one that is finished. */
bool side_free(void);
/* Wait for this piece, if it is away; with NULL, for whichever is. */
void side_take(const Exhibit *exhibit);
/* Wait, and end the thread. */
void side_close(void);

#endif
