/* What reads a project's lists (screens.c): its shared data, moves, connections and mock data, each a text of JSON. For the
 * files that check and write them, not for the panels. */
#ifndef ARGAND_STUDIO_LISTS_H
#define ARGAND_STUDIO_LISTS_H

#include "sj.h"

#include <argand/json.h>

/* The text read, or NULL; the second only where it is a list. */
ArgandJson *list_parsed_any(const char *text);
ArgandJson *list_parsed(const char *text);
bool list_number(const ArgandJson *j, uint32_t at, double *out);
/* A member that is text and fits; else "" and false. */
bool list_text(const ArgandJson *j, uint32_t at, const char *name, char *out, size_t capacity);
/* That an object has no member but these; where it is in the file goes before the reason. */
bool list_members_ok(const ArgandJson *j, uint32_t at, const char *names, const char *where, char *why, size_t capacity);
bool list_word_in(const char *word, const char *words);
/* Of an object these members as they stand, and of every object of a list. */
void list_members_put(SjBuffer *out, const ArgandJson *j, uint32_t at, const char *names);
void list_put(SjBuffer *out, const char *list, const char *names);
void list_member_put(SjBuffer *out, const ArgandJson *j, uint32_t at);

#endif
