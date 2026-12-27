/* The shelf by what things are: packs/components.json, the components that ship in groups, each with its looks (a
 * starter of the shelf or a component of a pack, and the settings of each), and the whole screens of the exhibit packs.
 * The person's own components stand under the component their chain of bases ends at: nobody has to know which pack
 * one is from, and one with a base needs no entry in the list to be found under it. */
#include "studio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const char embedded_components_list[];

enum { GROUPS_MOST = 24, SCREEN_PACKS_MOST = 32 };

/* Where a look comes from: a starter by its label, or a pack's component. */
typedef struct From { char starter[64], pack[64], entry[64]; } From;
typedef struct Look { char name[120], words[128]; From from; } Look;
typedef struct Component { char name[64], what[300], words[256]; int group, first, count; } Component;
/* Every name the list gives a thing under a component, its looks' "same" included: where a chain may end. */
typedef struct Alias { From from; int component; } Alias;

static struct {
    bool read, failed;
    char groups[GROUPS_MOST][32];
    int group_count;
    Component *components;
    int count;
    Look *looks;
    int look_count;
    Alias *aliases;
    int alias_count;
    char screens[SCREEN_PACKS_MOST][64];
    int screen_count;
    /* Resolved against the shelf and the packs as they are now: again when the packs change. */
    int generation;
    int *starter, *pack;        /* per look: the starter's index or the pack item's, -1 where it is not there */
    int *under;                 /* per pack item: the component it stands under, -1 for none */
    int under_count;
} list = {.generation = -1};

static void text_of(const ArgandJson *j, uint32_t object, const char *key, char *out, size_t capacity)
{
    out[0] = 0;
    const uint32_t at = object == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(j, object, key);
    if (at != ARGAND_JSON_NONE && argand_json_token(j, at)->type == ARGAND_JSON_STRING && argand_json_string(j, at, out, capacity, NULL) != ARGAND_RESULT_OK)
        out[0] = 0;
}

/* A list of words as one text, a space between them; one that does not fit is left out. */
static void words_of(const ArgandJson *j, uint32_t object, char *out, size_t capacity)
{
    size_t used = 0;
    out[0] = 0;
    const uint32_t words = argand_json_field(j, object, "words");
    for (uint32_t w = words == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(j, words); w != ARGAND_JSON_NONE; w = argand_json_after(j, words, w)) {
        char word[64];
        if (argand_json_token(j, w)->type != ARGAND_JSON_STRING || argand_json_string(j, w, word, sizeof word, NULL) != ARGAND_RESULT_OK) continue;
        const size_t length = strlen(word), gap = used ? 1 : 0;
        if (used + gap + length >= capacity) continue;
        if (gap) out[used++] = ' ';
        memcpy(out + used, word, length + 1);
        used += length;
    }
}

static void from_of(const ArgandJson *j, uint32_t object, From *from)
{
    memset(from, 0, sizeof *from);
    text_of(j, object, "starter", from->starter, sizeof from->starter);
    text_of(j, object, "pack", from->pack, sizeof from->pack);
    text_of(j, object, "entry", from->entry, sizeof from->entry);
}

static bool grow(void **array, int count, int *capacity, size_t size)
{
    if (count < *capacity) return true;
    const int more = *capacity ? *capacity * 2 : 64;
    void *grown = realloc(*array, (size_t)more * size);
    if (!grown) return false;
    *array = grown;
    *capacity = more;
    return true;
}

static bool alias_add(const From *from, int component, int *capacity)
{
    if (!grow((void **)&list.aliases, list.alias_count, capacity, sizeof *list.aliases)) return false;
    list.aliases[list.alias_count++] = (Alias){*from, component};
    return true;
}

static bool look_add(const char *name, const char *words, const From *from, int *capacity)
{
    if (!grow((void **)&list.looks, list.look_count, capacity, sizeof *list.looks)) return false;
    Look *look = &list.looks[list.look_count++];
    snprintf(look->name, sizeof look->name, "%s", name);
    snprintf(look->words, sizeof look->words, "%s", words);
    look->from = *from;
    return true;
}

static void read_list(void)
{
    if (list.read) return;
    list.read = true;
    ArgandJson *j = NULL;
    if (argand_json_parse(NULL, (ArgandByteView){embedded_components_list, strlen(embedded_components_list)}, &sj_limits, &j, NULL) != ARGAND_RESULT_OK) {
        list.failed = true;
        return;
    }
    int component_capacity = 0, look_capacity = 0, alias_capacity = 0;
    bool ok = true;
    const uint32_t components = argand_json_field(j, 0, "components");
    for (uint32_t c = components == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(j, components); ok && c != ARGAND_JSON_NONE;
         c = argand_json_after(j, components, c)) {
        char group[32];
        text_of(j, c, "group", group, sizeof group);
        int g = 0;
        while (g < list.group_count && strcmp(list.groups[g], group)) ++g;
        if (g == list.group_count) {
            if (g == GROUPS_MOST) continue;
            snprintf(list.groups[list.group_count++], sizeof list.groups[0], "%s", group);
        }
        if (!(ok = grow((void **)&list.components, list.count, &component_capacity, sizeof *list.components))) break;
        const int index = list.count;
        Component *component = &list.components[list.count++];
        memset(component, 0, sizeof *component);
        text_of(j, c, "name", component->name, sizeof component->name);
        text_of(j, c, "what", component->what, sizeof component->what);
        words_of(j, c, component->words, sizeof component->words);
        component->group = g;
        component->first = list.look_count;
        const uint32_t looks = argand_json_field(j, c, "looks");
        for (uint32_t l = looks == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(j, looks); ok && l != ARGAND_JSON_NONE; l = argand_json_after(j, looks, l)) {
            char name[96], words[128];
            From from;
            text_of(j, l, "name", name, sizeof name);
            words_of(j, l, words, sizeof words);
            from_of(j, argand_json_field(j, l, "from"), &from);
            ok = look_add(name, words, &from, &look_capacity) && alias_add(&from, index, &alias_capacity);
            /* The same thing under another name is one look; a setting of it is a look of its own. */
            const uint32_t same = argand_json_field(j, l, "same");
            for (uint32_t s = same == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(j, same); ok && s != ARGAND_JSON_NONE; s = argand_json_after(j, same, s)) {
                From also;
                from_of(j, s, &also);
                ok = alias_add(&also, index, &alias_capacity);
            }
            const uint32_t settings = argand_json_field(j, l, "settings");
            for (uint32_t s = settings == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(j, settings); ok && s != ARGAND_JSON_NONE;
                 s = argand_json_after(j, settings, s)) {
                char setting[64], both[120];
                From also;
                text_of(j, s, "name", setting, sizeof setting);
                from_of(j, argand_json_field(j, s, "from"), &also);
                snprintf(both, sizeof both, "%s, %s", name, setting);
                ok = look_add(both, words, &also, &look_capacity) && alias_add(&also, index, &alias_capacity);
            }
        }
        component->count = list.look_count - component->first;
    }
    /* The whole screens: the packs they are in, in the list's order. */
    const uint32_t screens = argand_json_field(j, 0, "screens");
    for (uint32_t s = screens == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(j, screens); ok && s != ARGAND_JSON_NONE; s = argand_json_after(j, screens, s)) {
        char pack[64];
        text_of(j, s, "pack", pack, sizeof pack);
        int k = 0;
        while (k < list.screen_count && strcmp(list.screens[k], pack)) ++k;
        if (k == list.screen_count && k < SCREEN_PACKS_MOST && pack[0]) snprintf(list.screens[list.screen_count++], sizeof list.screens[0], "%s", pack);
    }
    argand_json_destroy(j);
    if (!ok) list.failed = true;
}

static int starter_named(const char *label)
{
    for (int i = 0; label[0] && i < starter_count(); ++i)
        if (!strcmp(starter_at(i)->label, label)) return i;
    return -1;
}

static int alias_component(const char *pack, const char *entry)
{
    for (int k = 0; k < list.alias_count; ++k)
        if (!strcmp(list.aliases[k].from.pack, pack) && !strcmp(list.aliases[k].from.entry, entry)) return list.aliases[k].component;
    return -1;
}

/* The looks found among the shelf's starters and the packs, and where each pack item stands, once for each change of
 * the packs. */
static void resolve(void)
{
    read_list();
    if (list.failed) return;
    const int generation = pack_generation(), items = pack_item_count();
    if (generation == list.generation && list.starter) return;
    free(list.starter);
    free(list.pack);
    free(list.under);
    list.starter = malloc((size_t)(list.look_count ? list.look_count : 1) * sizeof *list.starter);
    list.pack = malloc((size_t)(list.look_count ? list.look_count : 1) * sizeof *list.pack);
    list.under = malloc((size_t)(items ? items : 1) * sizeof *list.under);
    if (!list.starter || !list.pack || !list.under) {
        free(list.starter); free(list.pack); free(list.under);
        list.starter = list.pack = list.under = NULL;
        list.under_count = 0;
        return;
    }
    for (int k = 0; k < list.look_count; ++k) {
        const From *from = &list.looks[k].from;
        list.starter[k] = from->starter[0] ? starter_named(from->starter) : -1;
        list.pack[k] = from->starter[0] ? -1 : pack_find(from->pack, from->entry);
    }
    for (int i = 0; i < items; ++i) {
        const PackItem *item = pack_item(i);
        char pack[64], entry[64];
        if (!item->own) list.under[i] = alias_component(item->pack, item->name);
        else list.under[i] = pack_chain_end(i, pack, sizeof pack, entry, sizeof entry) ? alias_component(pack, entry) : -1;
    }
    list.under_count = items;
    list.generation = generation;
}

int catalog_group_count(void) { read_list(); return list.group_count; }
const char *catalog_group(int group) { read_list(); return group >= 0 && group < list.group_count ? list.groups[group] : ""; }
int catalog_count(void) { read_list(); return list.count; }
int catalog_group_of(int component) { read_list(); return component >= 0 && component < list.count ? list.components[component].group : -1; }
const char *catalog_name(int component) { read_list(); return component >= 0 && component < list.count ? list.components[component].name : ""; }
const char *catalog_what(int component) { read_list(); return component >= 0 && component < list.count ? list.components[component].what : ""; }

bool catalog_answers(const char *starter, const char *wanted)
{
    read_list();
    if (list.failed || !starter[0]) return false;
    for (int k = 0; k < list.alias_count; ++k) {
        if (strcmp(list.aliases[k].from.starter, starter)) continue;
        const Component *c = &list.components[list.aliases[k].component];
        if (studio_text_has(list.groups[c->group], wanted) || studio_text_has(c->name, wanted) || studio_text_has(c->words, wanted)) return true;
    }
    for (int k = 0; k < list.look_count; ++k)
        if (!strcmp(list.looks[k].from.starter, starter) && (studio_text_has(list.looks[k].name, wanted) || studio_text_has(list.looks[k].words, wanted))) return true;
    return false;
}

int catalog_of_item(int item)
{
    resolve();
    return list.under && item >= 0 && item < list.under_count ? list.under[item] : -1;
}

int catalog_looks(int component, CatalogLook *out, int capacity)
{
    resolve();
    if (!list.under || component < 0 || component >= list.count) return 0;
    const Component *c = &list.components[component];
    int n = 0;
    for (int k = c->first; k < c->first + c->count; ++k) {
        if (list.starter[k] < 0 && list.pack[k] < 0) continue;
        if (n < capacity) out[n] = (CatalogLook){.starter = list.starter[k], .pack = list.pack[k], .own = false};
        if (n < capacity) snprintf(out[n].name, sizeof out[n].name, "%s", list.looks[k].name);
        ++n;
    }
    /* The person's own, made from one of these: after the ones that ship. */
    for (int i = 0; i < list.under_count; ++i) {
        const PackItem *item = pack_item(i);
        if (!item || !item->own || list.under[i] != component) continue;
        if (n < capacity) { out[n] = (CatalogLook){.starter = -1, .pack = i, .own = true}; snprintf(out[n].name, sizeof out[n].name, "%s", item->title); }
        ++n;
    }
    return n;
}

bool catalog_screens(const char *pack)
{
    read_list();
    for (int k = 0; k < list.screen_count; ++k)
        if (!strcmp(list.screens[k], pack)) return true;
    return false;
}

bool catalog_lists(const char *pack)
{
    read_list();
    if (catalog_screens(pack)) return true;
    for (int k = 0; k < list.look_count; ++k)
        if (!strcmp(list.looks[k].from.pack, pack)) return true;
    for (int k = 0; k < list.alias_count; ++k)
        if (!strcmp(list.aliases[k].from.pack, pack)) return true;
    return false;
}
