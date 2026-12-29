/* A scene document that can be played: its steps up to a moment, and on from there to a later one. This is what the
 * runner does with a document, apart from its flags and its files (main.c). It knows nothing of the examples' formulas:
 * SceneSetup.extend adds those. */
#ifndef SCENE_DOCUMENT_H
#define SCENE_DOCUMENT_H

#include <argand/json.h>
#include <argand/scene.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A whole file, to be freed with free; NULL when it cannot be read. */
char *scene_file_read(const char *path, size_t *length);

/* A component pack: its file, for what is said about it, and what is in it. */
typedef struct ScenePack { const char *path, *data; size_t length; } ScenePack;

typedef struct SceneSetup {
    ArgandResult (*extend)(ArgandScene *scene); /* the vocabulary beside the stock ops; NULL: spatial and graph */
    uint32_t chunk;                             /* ArgandSceneOptions.advance_chunk_steps */
    const ScenePack *packs;
    int pack_count;
    const char *restore;                        /* a file with the snapshot to begin from; NULL: an empty scene */
} SceneSetup;
/* A scene to play a document in. False with the reason in why. */
bool scene_open(const SceneSetup *setup, ArgandScene **out, char *why, size_t capacity);

typedef struct SceneDocument {
    ArgandJson *json;
    uint32_t steps;             /* the list of steps */
    ArgandCellSize size;        /* zero when the document names none */
    double time_us;             /* the moment it is to be looked at; negative when it names none */
} SceneDocument;
/* A screen of 1 to 4096 columns and rows. */
bool scene_size_valid(double columns, double rows);
/* Why a document cannot be played, and the byte of its text where that shows. */
enum { SCENE_WHY_BYTES = 512 };
typedef struct SceneFault { size_t offset; char text[SCENE_WHY_BYTES]; } SceneFault;
bool scene_document_parse(ArgandByteView text, SceneDocument *out, SceneFault *fault);
void scene_document_free(SceneDocument *document);

/* One step at the scene's time. A step is a command, a list of commands (one transaction), or an object with one of
 *   {"advance": microseconds}   {"render": true}   {"click": [column, row]}   {"move": [column, row]}
 *   {"press": [column, row]}    {"release": [column, row]}   {"text": "..."}   {"paste": "..."}
 *   {"key": "enter", "modifiers": ["shift"]}   {"key": code, "modifiers": bits}
 * and nothing else: a step that is none of these is refused. A key goes the way it does in the players: Tab moves the
 * focus where nothing uses it, and the keys that copy work. held keeps the pointer buttons between steps. why is what
 * was refused; after a success it is empty, or says which scheduled command the scene dropped on the way. */
ArgandResult scene_step(ArgandScene *scene, ArgandCellSize size, const ArgandJson *json, uint32_t step, uint32_t *held,
                        char *why, size_t capacity);

typedef struct ScenePlay {
    const SceneDocument *document;
    ArgandScene *scene;
    ArgandCellSize size;
    uint32_t step;              /* the next one, ARGAND_JSON_NONE after the last */
    uint32_t held;
} ScenePlay;
void scene_play_begin(ScenePlay *play, const SceneDocument *document, ArgandScene *scene, ArgandCellSize size);
/* What became of a step, and why (scene_step). */
typedef void (*SceneStepDone)(void *user, uint32_t step, ArgandResult result, const char *why);
/* Run the steps from the next one on, up to the first that advances past until_us; with a negative one, all of them. The
 * scene stands where its last step left it. */
void scene_play_until(ScenePlay *play, double until_us, SceneStepDone done, void *user);
/* The same, and then the scene itself up to until_us, or no further when a step ({"op": "time"}) has taken it past that.
 * A play without a document only goes on in time. why is as scene_step has it, for the last stretch. */
ArgandResult scene_play_to(ScenePlay *play, double until_us, SceneStepDone done, void *user, char *why, size_t capacity);

/* Parts the last picture does not show although the document says them (argand_scene_blank). told is called with a line
 * for each, such as "a" (label) draws nothing at [2, 1], 5x1. How many there are, or -1 when it cannot be known. */
typedef void (*SceneBlankTold)(void *user, const char *id, const char *line);
int scene_blank(ArgandScene *scene, SceneBlankTold told, void *user);

#ifdef __cplusplus
}
#endif
#endif
