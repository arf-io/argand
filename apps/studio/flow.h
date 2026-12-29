/* The project's data as it moves on the stage (docs/PROJECTS.md): made up while mock
 * data is on, else what the connections brought. A player without anything on its screens keeps it, so that the stage has
 * the values that the player and an exported program have. */
#ifndef ARGAND_STUDIO_FLOW_H
#define ARGAND_STUDIO_FLOW_H

#include <argand/scene.h>
#include <argand/scene_project.h>

struct Studio;
struct Project;

/* Whether what is shown is made up: the project says so, or it was opened with its connections off (mock_safe). */
bool flow_mocking(const struct Studio *studio);
/* The same, turned on or off for the project: an edit. */
void flow_mock(struct Studio *studio, bool on);
/* Which case, and the next one ("Case 2 of 11"). */
const char *flow_case(const struct Studio *studio);
void flow_case_put(struct Studio *studio, const char *name);
int flow_case_at(const char *name, int *count);
const char *flow_case_name(int at);
const char *flow_case_words(int at);

/* The commands that a scene of the stage begins with, with the values as they are now. */
char *flow_defines(struct Studio *studio);
/* Every frame, before the scene goes on: what has changed goes into it. tables: of its parts, tables_split. */
void flow_step(struct Studio *studio, ArgandTimeUs now);
/* The scene is a new one: it has the values, and its parts none of the tables. */
void flow_scene(struct Studio *studio);
/* What the project's data is now, or NULL: argand_scene_project_value reads it. */
ArgandSceneProject *flow_store(struct Studio *studio);
/* Another player of the same project shows made up data where the stage does. */
ArgandSceneProject *flow_dress(const struct Studio *studio, ArgandSceneProject *player);
void flow_close(struct Studio *studio);

#endif
