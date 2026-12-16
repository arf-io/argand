#ifndef GALLERY_PLAYER_H
#define GALLERY_PLAYER_H

/* One catalogue entry's scene, played the way its runner plays it: the
 * scene-json runner's vocabulary and callbacks for a scene document, the
 * catalog vocabulary for a document of catalog commands ("vocabulary":
 * "catalog"). Steps run until an advance beyond the requested time; later
 * calls continue from there, so playback on a clock replays a scripted input
 * at its time. A step that fails is counted and playback goes on, as in the
 * web Gallery. */
#include <argand/json.h>
#include <argand/scene.h>

typedef struct Player {
    ArgandScene *scene;
    const ArgandJson *doc;       /* Borrowed from the caller. */
    uint32_t steps, next;        /* The steps array and the next step (ARGAND_JSON_NONE at the end). */
    bool catalog;
    ArgandCellSize size;         /* The document's frame size. */
    uint32_t held;               /* Buttons a scripted press holds. */
    size_t failures;
    char error[240];             /* The first failure. */
} Player;

/* A fresh scene for the document, played to time_us. Any previous scene of
 * the player must be closed first: example sources keep process state (the
 * float provider keeps one live scene), so one scene lives at a time. */
ArgandResult player_open(Player *player, const ArgandJson *doc, ArgandTimeUs time_us, ArgandMotionPolicy motion);
ArgandResult player_play(Player *player, ArgandTimeUs time_us, ArgandMotionPolicy motion);
void player_close(Player *player);
/* One command in the document's vocabulary (catalog commands go through
 * catalog_command, whose catalog time op advances the scene). */
ArgandResult player_command(Player *player, ArgandByteView json);
ArgandResult player_frame(Player *player, const ArgandFrame **out);
/* Input at the scene's time, routed through a frame rendered first. */
ArgandResult player_dispatch(Player *player, const ArgandEvent *event, bool *consumed);
bool player_catalog_document(const ArgandJson *doc);

#endif
