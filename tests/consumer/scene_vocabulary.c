/* Every public mount function in the installed headers has a scene op that
 * realizes it, every name an op claims to realize is a declared function,
 * and the help document lists every registered op with all of its fields.
 * The list of mount functions is read from the headers themselves, so a new
 * component without an op fails this test. Headers of libraries that were
 * not built are skipped. */
#include <argand/scene.h>
#ifdef ARGAND_TEST_GRAPH
#include <argand/scene_graph.h>
#endif
#ifdef ARGAND_TEST_SPATIAL
#include <argand/scene_spatial.h>
#endif
#ifdef ARGAND_TEST_SIMULATION
#include <argand/scene_simulation.h>
#endif

#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"scene_vocabulary line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = malloc((size_t)n + 1);
    if (text && fread(text, 1, (size_t)n, f) != (size_t)n) { free(text); text = NULL; }
    if (text) text[n] = 0;
    fclose(f);
    return text;
}

typedef struct Names { char items[2048][80]; size_t count; } Names;

static void add(Names *names, const char *name, size_t n)
{
    if (n >= 80 || names->count == 2048) return;
    for (size_t i = 0; i < names->count; i++) if (strlen(names->items[i]) == n && !strncmp(names->items[i], name, n)) return;
    memcpy(names->items[names->count], name, n);
    names->items[names->count++][n] = 0;
}

static bool has(const Names *names, const char *name)
{
    for (size_t i = 0; i < names->count; i++) if (!strcmp(names->items[i], name)) return true;
    return false;
}

/* Every "argand_xxx(" a header declares, and the mounts among the ArgandResult
 * functions ("ArgandResult argand_xxx_mount("), across line breaks. */
static void scan(const char *text, Names *declared, Names *mounts)
{
    for (const char *p = text; (p = strstr(p, "argand_")); p += 7) {
        if (p > text && (isalnum((unsigned char)p[-1]) || p[-1] == '_')) continue;
        const char *end = p;
        while (isalnum((unsigned char)*end) || *end == '_') end++;
        const char *paren = end;
        while (isspace((unsigned char)*paren)) paren++;
        if (*paren == '(') add(declared, p, (size_t)(end - p));
    }
    for (const char *p = text; (p = strstr(p, "ArgandResult")); p += 12) {
        const char *q = p + 12;
        while (isspace((unsigned char)*q)) q++;
        if (strncmp(q, "argand_", 7)) continue;
        const char *end = q;
        while (isalnum((unsigned char)*end) || *end == '_') end++;
        const char *paren = end;
        while (isspace((unsigned char)*paren)) paren++;
        if (*paren != '(') continue;
        const size_t n = (size_t)(end - q);
        if (n > 6 && !strncmp(end - 6, "_mount", 6) && strncmp(q, "argand_tree_mount", n)) add(mounts, q, n);
    }
}

/* Fields under list without help, named on stderr; their count. */
static int undescribed(const ArgandJson *help, uint32_t list, const char *where)
{
    int missing = 0;
    for (uint32_t f = list == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(help, list); f != ARGAND_JSON_NONE; f = argand_json_after(help, list, f)) {
        char name[96], path[512];
        argand_json_string(help, argand_json_field(help, f, "name"), name, sizeof name, NULL);
        snprintf(path, sizeof path, "%s.%s", where, name);
        const uint32_t text = argand_json_field(help, f, "help");
        if (text == ARGAND_JSON_NONE) { fprintf(stderr, "no help for %s\n", path); missing++; }
        const uint32_t inner = argand_json_field(help, f, "fields"), items = argand_json_field(help, f, "items");
        missing += undescribed(help, inner != ARGAND_JSON_NONE ? inner : items, path);
    }
    return missing;
}

int main(int argc, char **argv)
{
    static Names declared, mounts, realized;
    const int files = argc - 1;
    for (int i = 1; i < argc; ++i) {
        char *text = slurp(argv[i]);
        CHECK(text != NULL);
        scan(text, &declared, &mounts);
        free(text);
    }
    CHECK(files > 10 && mounts.count > 20);

    ArgandScene *scene;
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
#ifdef ARGAND_TEST_GRAPH
    CHECK(argand_scene_register_graph(scene) == ARGAND_RESULT_OK);
#endif
#ifdef ARGAND_TEST_SPATIAL
    CHECK(argand_scene_register_spatial(scene) == ARGAND_RESULT_OK);
#endif
#ifdef ARGAND_TEST_SIMULATION
    CHECK(argand_scene_register_simulation(scene) == ARGAND_RESULT_OK);
#endif
    ArgandJsonWriter *w;
    CHECK(argand_json_writer_create(NULL, 0, &w) == ARGAND_RESULT_OK && argand_scene_help(scene, w) == ARGAND_RESULT_OK);
    ArgandJson *help;
    const ArgandJsonLimits limits = {.bytes = 0, .tokens = 1u << 22, .depth = 0};
    CHECK(argand_json_parse(NULL, argand_json_writer_view(w), &limits, &help, NULL) == ARGAND_RESULT_OK);
    const uint32_t ops = argand_json_field(help, 0, "operations");
    size_t op_count = 0;
    int failures = 0;
    for (uint32_t op = argand_json_first(help, ops); op != ARGAND_JSON_NONE; op = argand_json_after(help, ops, op), op_count++) {
        char name[96];
        argand_json_string(help, argand_json_field(help, op, "op"), name, sizeof name, NULL);
        const ArgandSceneOp *registered = argand_scene_find_op(scene, name);
        CHECK(registered != NULL);
        /* Help lists the op's whole table, field for field. */
        const uint32_t fields = argand_json_field(help, op, "fields");
        CHECK(argand_json_token(help, fields)->count == registered->field_count);
        size_t k = 0;
        for (uint32_t f = argand_json_first(help, fields); f != ARGAND_JSON_NONE; f = argand_json_after(help, fields, f), k++)
            CHECK(argand_json_string_equal(help, argand_json_field(help, f, "name"), registered->fields[k].name));
        const uint32_t list = argand_json_field(help, op, "realizes");
        for (uint32_t r = argand_json_first(help, list); r != ARGAND_JSON_NONE; r = argand_json_after(help, list, r)) {
            char fn[96];
            argand_json_string(help, r, fn, sizeof fn, NULL);
            if (!has(&declared, fn)) { fprintf(stderr, "op %s claims %s, which no header declares\n", name, fn); failures++; }
            add(&realized, fn, strlen(fn));
        }
    }
    CHECK(op_count == 0 || op_count > 40);
    /* Every field of every op says what it does, and so does every field all elements and all resources share. */
    for (uint32_t op = argand_json_first(help, ops); op != ARGAND_JSON_NONE; op = argand_json_after(help, ops, op)) {
        char name[96];
        argand_json_string(help, argand_json_field(help, op, "op"), name, sizeof name, NULL);
        failures += undescribed(help, argand_json_field(help, op, "fields"), name);
    }
    failures += undescribed(help, argand_json_field(help, 0, "commonElementFields"), "element");
    failures += undescribed(help, argand_json_field(help, 0, "commonResourceFields"), "resource");
    for (size_t i = 0; i < mounts.count; i++)
        if (!has(&realized, mounts.items[i])) { fprintf(stderr, "no scene op realizes %s\n", mounts.items[i]); failures++; }
    argand_json_destroy(help);
    argand_json_writer_destroy(w);
    argand_scene_destroy(scene);
    if (failures) return EXIT_FAILURE;
    printf("scene_vocabulary: %zu ops cover all %zu mount functions of %d headers\n", op_count, mounts.count, files);
    return 0;
}
