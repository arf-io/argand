/* The Gallery's screens as Argand Stage examples (apps/exhibits/ORDER): each opens
 * as an editable project, and its feed (apps/exhibits/<id>/feed.c) runs on
 * the stage so it moves as it does in the Gallery. Kept apart from studio.h,
 * whose language list is not the Gallery's. */
#ifndef ARGAND_STUDIO_EXAMPLES_H
#define ARGAND_STUDIO_EXAMPLES_H

#include "project.h"

#include <argand/scene.h>

int example_count(void);
/* An exhibit's id, title and one-line description. */
bool example_info(int index, char *id, size_t id_size, char *title, size_t title_size, char *line, size_t line_size);
int example_find(const char *id);
/* The project an exhibit is: one piece, the screen's root element, holding
 * every other element and resource of the document as its parts, in the
 * document's order; a focus command becomes the piece's focus; the project
 * runs the exhibit's feed. False with why when the document has a command
 * the project cannot hold. */
bool example_project(int index, Project *out, char *why, size_t capacity);
/* The same for any scene document of the Gallery's (a catalogue entry): its
 * size and steps, under the id, title and line given, in the colour story
 * given, with no feed. */
bool document_project(const char *id, const char *title, const char *line, const char *document, int story, Project *out,
                      char *why, size_t capacity);

/* A Gallery screen's feed source in each language it is written in: the
 * file names ("feed.c", "feed.rs", ...) and texts; how many. */
int example_feed_sources(const char *id, const char **names, const char **texts, int capacity);
/* Whether the document names formulas only its feed registers, so that a
 * program without the feed cannot load it. */
bool example_needs_feed(const char *id);

/* The feed of an exhibit, on a scene: open registers its formulas in the
 * scene (call it before the document's commands), run sends what is due at
 * the scene time now, close frees it (the scene is the caller's). */
typedef struct ExampleFeed ExampleFeed;
ExampleFeed *example_feed_open(const char *id, ArgandScene *scene, int columns, int rows);
void example_feed_run(ExampleFeed *feed, ArgandTimeUs now);
/* Why the last command the feed sent was refused, or "". */
const char *example_feed_error(const ExampleFeed *feed);
void example_feed_close(ExampleFeed *feed);

#endif
