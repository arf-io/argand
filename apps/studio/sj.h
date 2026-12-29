/* JSON text as Argand Stage edits it: values are kept as text and addressed
 * by dotted paths ("filled.foreground", "items.0.rows"). Built on the
 * SDK's strict reader. Every returned string is malloc'd; free it. */
#ifndef ARGAND_STUDIO_SJ_H
#define ARGAND_STUDIO_SJ_H

#include <argand/json.h>

#include <stdbool.h>
#include <stddef.h>

/* What one read of anything Argand Stage edits may hold: the limits of a project file, the largest of them (a project
 * the import accepts is a few MiB; the stock limits hold 65536 tokens, far fewer). */
extern const ArgandJsonLimits sj_limits;

typedef struct SjBuffer { char *text; size_t count, capacity; bool failed; } SjBuffer;
void sj_put(SjBuffer *buffer, const char *text, size_t count);
void sj_puts(SjBuffer *buffer, const char *text);
void sj_printf(SjBuffer *buffer, const char *format, ...);
/* Append text as a JSON string literal. */
void sj_put_string(SjBuffer *buffer, const char *utf8);
/* The finished text (never NULL unless allocation failed); the buffer is reset. */
char *sj_take(SjBuffer *buffer);

char *sj_dup(const char *text);
/* The value at a path inside a JSON value, as text, or NULL when absent. */
char *sj_get(const char *json, const char *path);
/* The member of an object with this name, dots and all; json may be NULL. */
char *sj_member(const char *json, const char *name);
/* A copy of an object with the member at path set (objects are created along
 * the way). A NULL value removes the member. NULL when json does not parse. */
char *sj_set(const char *json, const char *path, const char *value);
/* The member at a path as what it is: a text (false and "" where there is none), a number, yes, and how many entries a list
 * itself has. json may be NULL. */
bool sj_text_at(const char *json, const char *path, char *out, size_t capacity);
double sj_number_at(const char *json, const char *path, double otherwise);
bool sj_yes_at(const char *json, const char *path);
int sj_members(const char *list);
/* A member set in a text that is replaced (NULL: taken away); it stays as it was where that cannot be. */
void sj_change(char **json, const char *path, const char *value);
void sj_change_text(char **json, const char *path, const char *text);
void sj_change_number(char **json, const char *path, double number);
bool sj_number(const char *value, double *out);
bool sj_bool(const char *value, bool *out);
/* Decode a JSON string literal. */
bool sj_string(const char *value, char *out, size_t capacity);
char *sj_quote(const char *utf8);
/* Number text the way a document writes it: integers without a fraction. */
void sj_number_text(double value, char *out, size_t capacity);
/* Re-indent a JSON value for reading, two spaces per level, short arrays on one line. */
char *sj_pretty(const char *json, int indent);
bool sj_valid(const char *json);
/* Names with their numbers, as a person types them, to an object and back: "level 0.5, tint 1 0.3 0.2" is
 * {"level":0.5,"tint":[1,0.3,0.2]}. NULL where the text is something else or says a name twice; false where the object
 * holds something else, or more than fits. */
char *sj_named_numbers(const char *typed);
bool sj_named_numbers_text(const char *value, char *out, size_t capacity);

#endif
