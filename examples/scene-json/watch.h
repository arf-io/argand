/* scene_json --watch: a document in the terminal, taken again each time its file is saved. */
#ifndef SCENE_WATCH_H
#define SCENE_WATCH_H

#include "document.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SceneWatch {
    const char *file;
    SceneSetup setup;           /* its packs are followed too */
    ArgandCellSize size;        /* zero: what the terminal has above the last row */
    double hold_us;             /* the moment to stand still at; negative: time goes on */
    const char *const *tests;   /* tests that run after each save (check.h) */
    int test_count;
    const char *dump;           /* where the last screen is written at the end; NULL: nowhere */
} SceneWatch;

/* Until Ctrl+Q. Returns the exit status: 0, 2 when there is no terminal or no such file, 1 when the terminal went away,
 * and 128 and its number for a signal. */
int scene_watch(const SceneWatch *watch);

#ifdef __cplusplus
}
#endif
#endif
