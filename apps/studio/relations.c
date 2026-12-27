/* What a component accepts together: the scene refuses some options in
 * the company of others (a prompt's look draws its own border; a text
 * effect takes a transition or an effect; options of a mode need the mode).
 * The forms offer an option only where the component takes it, and setting
 * one clears what it cannot stand beside, saying so. The rules mirror the
 * checks in the SDK's ops (src/scene_views.c, scene_assets.c, scene_stock.c,
 * scene_spatial.c); the choices test sets every value the forms offer and
 * requires the scene to accept it, so a rule that drifts fails there. */
#include "studio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum Kind {
    ONE_OF,     /* at most one of members: setting one clears the rest */
    NEEDS,      /* member is offered only while other is present; clearing other clears it */
    HIDES,      /* while member is present, others are not offered; setting it clears them */
    WHEN,       /* member is offered only when the condition holds (op-relative path, * the row's indexes) */
} Kind;

typedef struct Rule { const char *op, *at; Kind kind; const char *member, *other; } Rule;

/* The options a prompt's look draws itself (LOOK_DRAWS in scene_views.c). */
#define LOOK_DRAWS "flow unit bareMarks fillPaint selectionPaint inkPaint fillIndexRows inkIndex inkIndexStep stars paintOrigin " \
                   "minRows maxRows extraRows sizeByTextRows overhangRows insets fill fillMix framed border borderInk labels gutter " \
                   "prefix prefixInk textInk textScrim textMix show center newline ink selection selectionAbove repaintUs"
#define PAINT_CONTENT "kind field solid gradient palette channels sampler"
#define PATTERN_MEMBERS "kind focus focusX focusY saturation brightness speedFalloff saturationFalloff brightnessFalloff aspect scale " \
                        "angle pivotX pivotY rotationPeriodMs rotation swing phase wrap smooth color hueOffset motion origin waveAmplitude reverse"

static const Rule rules[] = {
    /* Every element: a paint hook or a material. */
    {"*", "", ONE_OF, "paintHook material", NULL},
    {"text-effect", "", ONE_OF, "transition effect", NULL},
    {"text-effect", "", NEEDS, "transitionOptions", "transition"},
    {"panel-mesh", "meshes.*", ONE_OF, "transition formula", NULL},
    {"panel-mesh", "meshes.*", NEEDS, "transitionOptions", "transition"},
    {"prompt", "", HIDES, "look", LOOK_DRAWS},
    {"prompt", "", NEEDS, "lookOptions", "look"},
    {"paint", "", HIDES, "stageInk", PAINT_CONTENT " stock stockOptions"},
    {"paint", "", HIDES, "stock", PAINT_CONTENT},
    {"paint", "", NEEDS, "stockOptions", "stock"},
    {"paint", "", NEEDS, "stageInkOptions", "stageInk"},
    {"material", "", NEEDS, "stockOptions", "stock"},
    {"material", "", HIDES, "mix", "inkComposite fillComposite"},
    {"material", "", HIDES, "inkComposite", "mix"},
    {"material", "", HIDES, "fillComposite", "mix"},
    {"color-reduction", "", ONE_OF, "reduction colors", NULL},
    {"image", "", HIDES, "base64", "size pixels frames loops"},
    {"image", "", HIDES, "frames", "size pixels base64"},
    {"image", "", HIDES, "pixels", "frames base64"},
    {"image", "", NEEDS, "loops", "frames"},
    {"shade", "", ONE_OF, "shade subcells background glass", NULL},
    {"shade", "", NEEDS, "backgroundOptions", "background"},
    {"backdrop", "", ONE_OF, "stage windowBackground", NULL},
    {"backdrop", "", NEEDS, "stageOptions", "stage"},
    {"backdrop", "", NEEDS, "windowBackgroundOptions", "windowBackground"},
    {"backdrop", "layers.*.field", NEEDS, "skyOptions", "sky"},
    {"backdrop", "layers.*.stars", NEEDS, "skyOptions", "sky"},
    {"backdrop", "layers.*.field", WHEN, "sky", "layers.*.kind=field"},
    {"backdrop", "layers.*.stars", WHEN, "sky", "layers.*.kind=stars"},
    /* A layer with a stock sky takes nothing beside sky and skyOptions. */
    {"backdrop", "layers.*.field", HIDES, "sky", "*"},
    {"backdrop", "layers.*.stars", HIDES, "sky", "*"},
    {"layer-view", "backdrop.*.field", NEEDS, "skyOptions", "sky"},
    {"layer-view", "backdrop.*.stars", NEEDS, "skyOptions", "sky"},
    {"layer-view", "backdrop.*.field", WHEN, "sky", "backdrop.*.kind=field"},
    {"layer-view", "backdrop.*.stars", WHEN, "sky", "backdrop.*.kind=stars"},
    {"layer-view", "backdrop.*.field", HIDES, "sky", "*"},
    {"layer-view", "backdrop.*.stars", HIDES, "sky", "*"},
    {"simulation-view", "environment.*.field", NEEDS, "skyOptions", "sky"},
    {"simulation-view", "environment.*.stars", NEEDS, "skyOptions", "sky"},
    {"simulation-view", "environment.*.field", WHEN, "sky", "environment.*.kind=field"},
    {"simulation-view", "environment.*.stars", WHEN, "sky", "environment.*.kind=stars"},
    {"simulation-view", "environment.*.field", HIDES, "sky", "*"},
    {"simulation-view", "environment.*.stars", HIDES, "sky", "*"},
    {"layer-view", "draws.*", ONE_OF, "formula weather surfaceField", NULL},
    {"layer-view", "draws.*", NEEDS, "weatherOptions", "weather"},
    {"layer-view", "draws.*", NEEDS, "surfaceFieldOptions", "surfaceField"},
    {"layer-view", "paints.*", ONE_OF, "formula weather surfaceField", NULL},
    {"layer-view", "paints.*", NEEDS, "weatherOptions", "weather"},
    {"layer-view", "paints.*", NEEDS, "surfaceFieldOptions", "surfaceField"},
};

/* The stock options of a paint or material: some belong to the pattern materials only. */
static const struct { const char *members, *condition; } stock_members[] = {
    {PATTERN_MEMBERS, "stock~pattern-"},
    {"base periodMs", "stock~pattern-"},
    {"palette", "stock~pattern-|stock=indexed"},
};

static bool word_in(const char *words, const char *word)
{
    const size_t n = strlen(word);
    for (const char *p = words; p && *p;) {
        const char *q = p;
        while (*q && *q != ' ') ++q;
        if ((size_t)(q - p) == n && !strncmp(p, word, n)) return true;
        p = *q ? q + 1 : q;
    }
    return false;
}

/* path "meshes.0.transition": object "meshes.*" (indexes as *), member "transition", indexes "0". */
static void split(const char *path, char *object, size_t object_size, char *member, size_t member_size, int indexes[8], int *count)
{
    *count = 0;
    object[0] = 0;
    const char *last = strrchr(path, '.');
    snprintf(member, member_size, "%s", last ? last + 1 : path);
    size_t used = 0;
    for (const char *p = path; last && p < last;) {
        const char *dot = strchr(p, '.');
        const size_t n = (size_t)((dot && dot < last ? dot : last) - p);
        bool digits = n > 0;
        for (size_t i = 0; i < n; ++i) digits = digits && p[i] >= '0' && p[i] <= '9';
        if (digits && *count < 8) indexes[(*count)++] = atoi(p);
        used += (size_t)snprintf(object + used, object_size > used ? object_size - used : 0, "%s%.*s", used ? "." : "", digits ? 1 : (int)n, digits ? "*" : p);
        p += n + 1;
    }
}

/* An op-relative path with its * replaced by the row's indexes, in order. */
static void bind(const char *pattern, const int indexes[8], int count, char *out, size_t capacity)
{
    size_t used = 0;
    int k = 0;
    for (const char *p = pattern; *p && used + 12 < capacity; ++p) {
        if (*p == '*' && k < count) used += (size_t)snprintf(out + used, capacity - used, "%d", indexes[k++]);
        else out[used++] = *p;
    }
    out[used] = 0;
}

static bool present(const char *target, const char *path)
{
    char *value = sj_get(target, path);
    const bool here = value && strcmp(value, "null");
    free(value);
    return here;
}

static void join(char *out, size_t capacity, const char *object, const char *member)
{
    snprintf(out, capacity, "%s%s%s", object, object[0] ? "." : "", member);
}

/* "stock~pattern-|stock=indexed", its paths relative to the object above at (or op-relative when they hold a *). */
static bool holds(const char *target, const char *condition, const char *parent, const int indexes[8], int count)
{
    char alternatives[160];
    snprintf(alternatives, sizeof alternatives, "%s", condition);
    char *save = NULL;
    for (char *one = strtok_r(alternatives, "|", &save); one; one = strtok_r(NULL, "|", &save)) {
        char *op = strpbrk(one, "=~");
        if (!op) continue;
        const char kind = *op;
        *op = 0;
        char path[160], bound[160];
        if (strchr(one, '*')) bind(one, indexes, count, bound, sizeof bound);
        else join(bound, sizeof bound, parent, one);
        snprintf(path, sizeof path, "%s", bound);
        char *value = sj_get(target, path), text[64] = "";
        if (value) sj_string(value, text, sizeof text);
        free(value);
        if (kind == '=' ? !strcmp(text, op + 1) : !strncmp(text, op + 1, strlen(op + 1)) && text[0]) return true;
    }
    return false;
}

static bool rule_for(const Rule *rule, const char *op, const char *object)
{
    return (!strcmp(rule->op, op) || (!strcmp(rule->op, "*") && vocab_op(op) && vocab_op(op)->element)) && !strcmp(rule->at, object);
}

static bool rule_for(const Rule *rule, const char *op, const char *object);

/* Whether member needs other (a NEEDS rule) in this object. */
static bool needs(const char *op, const char *object, const char *member, const char *other)
{
    for (size_t i = 0; i < sizeof rules / sizeof rules[0]; ++i)
        if (rule_for(&rules[i], op, object) && rules[i].kind == NEEDS && !strcmp(rules[i].member, member) && !strcmp(rules[i].other, other)) return true;
    return false;
}

bool relation_offered(const char *op, const char *target, const char *path)
{
    char object[112], member[48];
    int indexes[8], count;
    split(path, object, sizeof object, member, sizeof member, indexes, &count);
    char actual_object[112];
    const char *dot = strrchr(path, '.');
    snprintf(actual_object, sizeof actual_object, "%.*s", dot ? (int)(dot - path) : 0, path);
    for (size_t i = 0; i < sizeof rules / sizeof rules[0]; ++i) {
        const Rule *rule = &rules[i];
        if (!rule_for(rule, op, object)) continue;
        char other[160];
        if (rule->kind == NEEDS && !strcmp(rule->member, member)) {
            join(other, sizeof other, actual_object, rule->other);
            if (!present(target, other)) return false;
        } else if (rule->kind == HIDES && (word_in(rule->other, member) || (!strcmp(rule->other, "*") && strcmp(member, rule->member) && !needs(op, object, member, rule->member)))) {
            join(other, sizeof other, actual_object, rule->member);
            if (present(target, other)) return false;
        } else if (rule->kind == WHEN && !strcmp(rule->member, member) && !holds(target, rule->other, actual_object, indexes, count))
            return false;
    }
    /* The stock options of a paint or a material. */
    if ((!strcmp(op, "paint") || !strcmp(op, "material")) && !strcmp(object, "stockOptions"))
        for (size_t i = 0; i < sizeof stock_members / sizeof stock_members[0]; ++i)
            if (word_in(stock_members[i].members, member) && !holds(target, stock_members[i].condition, "", indexes, count)) return false;
    return true;
}

/* Clear a member and what needs it, noting it. */
static void clear(char **target, const char *op, const char *object, const char *member, char *note, size_t capacity)
{
    char path[160];
    join(path, sizeof path, object, member);
    if (!present(*target, path)) return;
    char *next = sj_set(*target, path, NULL);
    if (next) { free(*target); *target = next; }
    const size_t used = strlen(note);
    char words[80];
    path_words(member, words, sizeof words);
    snprintf(note + used, capacity - used, "%s%s", used ? ", " : "", words);
    char pattern[112], name[48];
    int indexes[8], count;
    split(path, pattern, sizeof pattern, name, sizeof name, indexes, &count);
    for (size_t i = 0; i < sizeof rules / sizeof rules[0]; ++i)
        if (rule_for(&rules[i], op, pattern) && rules[i].kind == NEEDS && !strcmp(rules[i].other, member)) clear(target, op, object, rules[i].member, note, capacity);
}

/* The rules of one member set at one level: what it cannot stand beside goes. */
static void apply_level(const char *op, char **target, const char *path, char *note, size_t capacity)
{
    char object[112], member[48];
    int indexes[8], count;
    split(path, object, sizeof object, member, sizeof member, indexes, &count);
    char actual_object[112];
    const char *dot = strrchr(path, '.');
    snprintf(actual_object, sizeof actual_object, "%.*s", dot ? (int)(dot - path) : 0, path);
    for (size_t i = 0; i < sizeof rules / sizeof rules[0]; ++i) {
        const Rule *rule = &rules[i];
        if (!rule_for(rule, op, object)) continue;
        char words[400];
        if (rule->kind == ONE_OF && word_in(rule->member, member)) {
            snprintf(words, sizeof words, "%s", rule->member);
            char *save = NULL;
            for (char *one = strtok_r(words, " ", &save); one; one = strtok_r(NULL, " ", &save))
                if (strcmp(one, member)) clear(target, op, actual_object, one, note, capacity);
        } else if (rule->kind == HIDES && !strcmp(rule->member, member) && strcmp(rule->other, "*")) {
            snprintf(words, sizeof words, "%s", rule->other);
            char *save = NULL;
            for (char *one = strtok_r(words, " ", &save); one; one = strtok_r(NULL, " ", &save)) clear(target, op, actual_object, one, note, capacity);
        }
    }
}

/* Members of target the component no longer takes, removed: walked by the op's fields. */
static void prune(const char *op, char **target, const Field *fields, int count, const char *prefix, char *note, size_t capacity, int depth)
{
    if (depth > 8) return;
    for (int i = 0; i < count; ++i) {
        const Field *field = &fields[i];
        char path[160];
        snprintf(path, sizeof path, "%s%s%s", prefix, *prefix ? "." : "", field->name);
        char *value = sj_get(*target, path);
        if (!value) continue;
        if (!relation_offered(op, *target, path)) {
            free(value);
            char object[160], member[48];
            const char *dot = strrchr(path, '.');
            snprintf(object, sizeof object, "%.*s", dot ? (int)(dot - path) : 0, path);
            snprintf(member, sizeof member, "%s", dot ? dot + 1 : path);
            clear(target, op, object, member, note, capacity);
            continue;
        }
        if (field->kind == FIELD_OBJECT && !field->list && value[0] == '{') prune(op, target, field->fields, field->field_count, path, note, capacity, depth + 1);
        else if (field->kind == FIELD_OBJECT && field->list && value[0] == '[')
            for (int k = 0; k < 256; ++k) {
                char item[160], at[16];
                snprintf(at, sizeof at, "%d", k);
                char *entry = sj_get(value, at);
                if (!entry) break;
                free(entry);
                snprintf(item, sizeof item, "%s.%d", path, k);
                prune(op, target, field->fields, field->field_count, item, note, capacity, depth + 1);
            }
        free(value);
    }
}

/* Set a number at path when it is absent or out of [low, high]; to value. */
static void ensure(char **target, const char *path, double low, double high, double value)
{
    char *current = sj_get(*target, path);
    double number = 0.0;
    const bool fine = current && sj_number(current, &number) && number >= low && number <= high;
    free(current);
    if (fine) return;
    char text[32];
    sj_number_text(value, text, sizeof text);
    char *next = sj_set(*target, path, text);
    if (next) { free(*target); *target = next; }
}

void relation_apply(const char *op, char **target, const char *path, bool setting, char *note, size_t capacity)
{
    note[0] = 0;
    char object[112], member[48];
    int indexes[8], count;
    split(path, object, sizeof object, member, sizeof member, indexes, &count);
    char actual_object[112];
    const char *dot = strrchr(path, '.');
    snprintf(actual_object, sizeof actual_object, "%.*s", dot ? (int)(dot - path) : 0, path);
    if (setting) {
        /* At every level of the path: setting glass.color sets glass, which takes the place of shade. */
        char prefix[160];
        for (const char *p = path; (p = strchr(p, '.')) != NULL; ++p) {
            snprintf(prefix, sizeof prefix, "%.*s", (int)(p - path), path);
            apply_level(op, target, prefix, note, capacity);
        }
        apply_level(op, target, path, note, capacity);
        /* A colour effect's amount within what its kind takes (src/color_effect.c). */
        if ((!strcmp(object, "inkEffects.*") || !strcmp(object, "fillEffects.*")) && !strcmp(member, "kind")) {
            char kind_path[160], amount[160], kind[24] = "";
            join(kind_path, sizeof kind_path, actual_object, "kind");
            join(amount, sizeof amount, actual_object, "amount");
            char *value = sj_get(*target, kind_path);
            if (value) sj_string(value, kind, sizeof kind);
            free(value);
            if (!strcmp(kind, "gamma")) ensure(target, amount, 1e-9, 1e300, 1.0);
            else if (!strcmp(kind, "posterize")) ensure(target, amount, 2, 256, 4.0);
            else if (!strcmp(kind, "exposure")) ensure(target, amount, -64, 64, 0.0);
            else if (word_in("contrast saturate brightness", kind)) ensure(target, amount, 0, 1e300, 1.0);
            else if (word_in("invert opacity grayscale threshold", kind)) ensure(target, amount, 0, 1, 1.0);
        }
        /* A docked window needs room to dock in. */
        if (!strcmp(op, "window") && !object[0] && !strcmp(member, "dock")) {
            char *value = sj_get(*target, "dock"), dock[16] = "";
            if (value) sj_string(value, dock, sizeof dock);
            free(value);
            if (strcmp(dock, "float")) ensure(target, "dockExtent", 1, 65535, 16);
        }
        /* A weather or a surface field has options of its own: another one starts from its defaults. */
        if (!strcmp(member, "weather") || !strcmp(member, "surfaceField")) {
            char options[48];
            snprintf(options, sizeof options, "%sOptions", member);
            clear(target, op, actual_object, options, note, capacity);
        }
        /* A hull is its corners and its faces together, with an inertia on
         * every axis: the first row of either list makes the whole of a unit
         * cube, which the person then reshapes. */
        if (!strcmp(op, "simulation-view") && !strcmp(object, "bodies.*.hull") && (!strcmp(member, "vertices") || !strcmp(member, "triangles"))) {
            char other[160];
            join(other, sizeof other, actual_object, !strcmp(member, "vertices") ? "triangles" : "vertices");
            char *had = sj_get(*target, other);
            if (!had || !strcmp(had, "[]")) {
                static const char cube[] = "{\"vertices\":[[-0.5,-0.5,-0.5],[0.5,-0.5,-0.5],[0.5,0.5,-0.5],[-0.5,0.5,-0.5],"
                                           "[-0.5,-0.5,0.5],[0.5,-0.5,0.5],[0.5,0.5,0.5],[-0.5,0.5,0.5]],"
                                           "\"triangles\":[[0,2,1],[0,3,2],[4,5,6],[4,6,7],[0,1,5],[0,5,4],[3,7,6],[3,6,2],[0,4,7],[0,7,3],[1,2,6],[1,6,5]],"
                                           "\"inertia\":[1,1,1]}";
                char *next = sj_set(*target, actual_object, cube);
                if (next) {
                    free(*target);
                    *target = next;
                    if (!note[0]) snprintf(note, capacity, "a hull starts as a unit cube");
                }
            }
            free(had);
        }
    } else
        for (size_t i = 0; i < sizeof rules / sizeof rules[0]; ++i)
            if (rule_for(&rules[i], op, object) && rules[i].kind == NEEDS && !strcmp(rules[i].other, member)) clear(target, op, actual_object, rules[i].member, note, capacity);
    /* Whatever the component no longer takes, anywhere, goes. */
    const Op *found = vocab_op(op);
    if (found) prune(op, target, found->fields, found->field_count, "", note, capacity, 0);
    if (found && found->element) {
        int common_count = 0;
        const Field *common = vocab_common(&common_count);
        prune(op, target, common, common_count, "", note, capacity, 0);
    }
}

void relation_seed(const char *op, const char *item_path, char **item)
{
    char object[112], member[48];
    int indexes[8], count;
    char probe[160];
    snprintf(probe, sizeof probe, "%s.x", item_path);
    split(probe, object, sizeof object, member, sizeof member, indexes, &count);
    for (size_t i = 0; i < sizeof rules / sizeof rules[0]; ++i) {
        const Rule *rule = &rules[i];
        if (!rule_for(rule, op, object) || rule->kind != ONE_OF) continue;
        /* A group the item must hold one of (a layer item's formula, weather or surface field): the first named choice. */
        if (strcmp(rule->member, "formula weather surfaceField")) continue;
        char words[160];
        snprintf(words, sizeof words, "%s", rule->member);
        bool held = false;
        char *save = NULL;
        for (char *one = strtok_r(words, " ", &save); one && !held; one = strtok_r(NULL, " ", &save)) held = present(*item, one);
        if (held) continue;
        char path[160];
        snprintf(path, sizeof path, "%s.weather", item_path);
        const Field *field = vocab_op(op) ? vocab_field(vocab_op(op), path) : NULL;
        if (!field || field->kind != FIELD_CHOICE || !field->choice_count) continue;
        char *quoted = sj_quote(field->choices[0]), *next = quoted ? sj_set(*item, "weather", quoted) : NULL;
        if (next) { free(*item); *item = next; }
        free(quoted);
    }
    /* A backdrop's new layer draws on cells, so it can lie over a stage or a
     * window background as well as alone: a field on the half grid. */
    if (!strcmp(op, "backdrop") && !strcmp(object, "layers.*") && !present(*item, "field.grid")) {
        char *kind = sj_get(*item, "kind");
        if (!kind || !strcmp(kind, "\"field\"")) {
            char *a = sj_set(*item, "kind", "\"field\""), *b = a ? sj_set(a, "field.grid", "\"half\"") : NULL;
            if (b) { free(*item); *item = b; }
            free(a);
        }
        free(kind);
    }
    /* A status message's action needs a label to be one. */
    if (!strcmp(op, "status-area") && !strcmp(object, "messages.*.actions.*") && !present(*item, "label")) {
        char *next = sj_set(*item, "label", "\"OK\"");
        if (next) { free(*item); *item = next; }
    }
    /* A sink takes a share of a flow and holds some of it: a new one takes
     * half and holds one unit, on the surface and flow numbered 1. */
    if (!strcmp(op, "simulation-view") && !strcmp(object, "sinks.*")) {
        static const struct { const char *member, *value; } seed[] = {{"fraction", "0.5"}, {"capacity", "1"}};
        for (size_t k = 0; k < sizeof seed / sizeof seed[0]; ++k) {
            char *had = sj_get(*item, seed[k].member);
            double value = 0;
            if (!had || !sj_number(had, &value) || !(value > 0)) {
                char *next = sj_set(*item, seed[k].member, seed[k].value);
                if (next) { free(*item); *item = next; }
            }
            free(had);
        }
    }
    /* A camera flight's step runs for a time, and the scene refuses a step of
     * none: a new step is a four-second cruise, which the person then edits. */
    const size_t n = strlen(object);
    if (n >= 14 && !strcmp(object + n - 14, "flight.steps.*")) {
        static const struct { const char *member, *value; } seed[] = {{"kind", "\"cruise\""}, {"durationUs", "4000000"}, {"speed", "4"}};
        for (size_t k = 0; k < sizeof seed / sizeof seed[0]; ++k) {
            if (present(*item, seed[k].member)) continue;
            char *next = sj_set(*item, seed[k].member, seed[k].value);
            if (next) { free(*item); *item = next; }
        }
    }
}
