/* scene_json --test: a screen that is pressed, typed at and looked at without a terminal. */
#ifndef SCENE_CHECK_H
#define SCENE_CHECK_H

#include "document.h"

#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SceneCheck {
    SceneSetup setup;           /* how the scene of each test is opened */
    bool keep;                  /* write the pictures a test names instead of comparing them */
    const char *now;            /* a folder for the pictures that differ, as they are now; NULL: none are written */
    FILE *out;                  /* for people; NULL: nothing is said */
} SceneCheck;

typedef struct SceneChecked {
    int held;                   /* expectations that held */
    char why[SCENE_WHY_BYTES];  /* "file:line:column: why" for the first that did not, or for what cannot be read */
} SceneChecked;

/* Play one test file. 0: everything held. 1: something did not. 2: it is no test, or its scene cannot be read. A test
 * ends at the first thing that does not hold. */
int scene_check(const SceneCheck *check, const char *path, SceneChecked *out);

#ifdef __cplusplus
}
#endif
#endif
