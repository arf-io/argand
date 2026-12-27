/* What Argand Stage knows about the SDK: read from the scene registry's own
 * help document (argand_scene_help), so a new op or field shows up without a
 * change here. */
#ifndef ARGAND_STUDIO_VOCAB_H
#define ARGAND_STUDIO_VOCAB_H

#include <argand/scene.h>

typedef enum FieldKind {
    FIELD_NUMBER, FIELD_INTEGER, FIELD_BOOLEAN, FIELD_STRING, FIELD_CHOICE, FIELD_COLOR, FIELD_GLYPH,
    FIELD_OBJECT, FIELD_TUPLE, FIELD_RESOURCE, FIELD_CALLBACK, FIELD_ELEMENT, FIELD_PATH,
    FIELD_JSON, FIELD_COMMAND, FIELD_MAP, FIELD_OTHER,
    FIELD_MEMBER,               /* Argand Stage's own: an option of another element, named by its path */
    FIELD_NAMED                 /* Argand Stage's own: one of a set the screen holds (a palette of a set, a font of a file, a mode) */
} FieldKind;

typedef struct Field {
    char name[40], help[200];
    const char *label;          /* what the desk calls it, where its name in words would not do */
    char type[16];              /* the help document's type name */
    FieldKind kind;
    bool list, bounded, required;
    bool hex_only;              /* a colour the format takes only as #rrggbb (palettes.json) */
    bool unlisted;              /* a choice whose names are in its list only, not in the help beside it */
    bool parts_only;            /* a colour the scene takes only as its space, channels and alpha (a paint's own colours) */
    double minimum, maximum;
    /* choice: its names; resource: the ops it may name; callback: its kind. */
    char **choices;
    int choice_count;
    bool flags;                /* choice: its names false and true are JSON's, the others text */
    char fallback[64];          /* the default the SDK applies when absent, as JSON; "" when none */
    int min_items, max_items;   /* lists */
    /* object: its members; tuple: its positions, in order. */
    struct Field *fields;
    int field_count;
} Field;

typedef struct Op {
    char name[32], help[200];
    bool element, resource;
    Field *fields;
    int field_count;
} Op;

typedef struct Callback { char name[48], kind[32], signature[48], help[240]; bool parameters; } Callback;

bool vocab_load(ArgandScene *scene);
void vocab_free(void);
const Op *vocab_op(const char *name);
int vocab_count(void);
const Op *vocab_at(int index);
/* The fields every element op accepts besides its own (role, enabled,
 * focusable, hitTestable, paintHook, material), without id and parent,
 * which Argand Stage manages. */
const Field *vocab_common(int *count);
int vocab_callback_count(void);
const Callback *vocab_callback_at(int index);
/* The field at a dotted path under an op, or NULL. List indexes and tuple
 * positions are digits; the common fields are found too. */
const Field *vocab_field(const Op *op, const char *path);
/* Argand Stage's own members of a piece's data (form.c): "feeds" and "rules", lists of objects whose members are
 * its fields, and "hidden", a list of element ids. NULL for another name. */
const Field *studio_data_field(const char *name);

/* What the shelf offers (starters.json): an op with a look worth starting
 * from. Colours in `fields` and `commands` are written as story tokens
 * ($ink, $deep, $raised, $line, $faint, $dim, $text, $bright, $a..$e,
 * $good, $warn, $bad; "$a/55" is one with that opacity) and resolved when
 * the piece is placed. `$id` is the new piece's id, for the parts a piece
 * brings with it, and "$control" is the look every control starts with. */
typedef struct Starter {
    const char *group, *label, *op, *mark, *hint;
    int w, h;
    const char *fields;     /* the element's fields */
    const char *commands;   /* its parts: a JSON array of commands, or NULL */
} Starter;

int starter_count(void);
const Starter *starter_at(int index);
/* Replace story tokens and $id; malloc'd. */
char *starter_resolve(const char *text, int story, const char *id);

#endif
