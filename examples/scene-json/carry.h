/* What stays when a document is taken again: a three-way merge of scene snapshots.
 *
 * old is the scene a person worked in, plain the same document played to the same moment without them, and now the
 * document as it is after the change, played to that moment too. What differs between old and plain is the person's. It
 * stays where the file says the same as before; where the file says something else, the file wins. */
#ifndef SCENE_CARRY_H
#define SCENE_CARRY_H

#include "document.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The snapshot of now with what is the person's laid over it. *any is false when nothing is, and out is then the
 * snapshot of now. The three texts are snapshots a scene wrote; anything else is INVALID_ARGUMENT. */
ArgandResult scene_merge(ArgandByteView old, ArgandByteView plain, ArgandByteView now, ArgandJsonWriter *out, bool *any);

typedef enum SceneCarried {
    SCENE_CARRIED_SAME,         /* the changed document comes to the same scene: go on with old */
    SCENE_CARRIED_NOTHING,      /* nothing is the person's: go on with now, as it is */
    SCENE_CARRIED_MERGED,       /* now has taken what is theirs */
    SCENE_CARRIED_REFUSED       /* now is as it was, without what is theirs; why says what it refused */
} SceneCarried;
/* Draws all three at the size first, for a snapshot tells what the last picture settled. With `anew` old is never gone
 * on with, although the document comes to the same: now knows something old does not, such as another component pack. */
SceneCarried scene_carry(ArgandScene *old, ArgandScene *plain, ArgandScene *now, ArgandCellSize size, bool anew, char *why, size_t capacity);

#ifdef __cplusplus
}
#endif
#endif
