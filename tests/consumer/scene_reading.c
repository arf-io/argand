/* What every stock component tells when the scene is read (reading.h), against a file for each: tests/fixtures/reading.
 * scenes.json has the scenes, NAME.txt what is read of them. An element that no scene has fails the test. To write the
 * files anew after a change that is meant, and to look at what changed:
 *     argand_scene_reading tests/fixtures/reading record */
#include <argand/reading.h>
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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(EXIT_FAILURE); } } while (0)

static char *slurp(const char *path, size_t *count)
{
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    CHECK(!fseek(file, 0, SEEK_END));
    const long size = ftell(file);
    CHECK(size >= 0 && !fseek(file, 0, SEEK_SET));
    char *bytes = malloc((size_t)size + 1);
    CHECK(bytes && fread(bytes, 1, (size_t)size, file) == (size_t)size);
    fclose(file);
    bytes[size] = 0;
    *count = (size_t)size;
    return bytes;
}

static ArgandScene *new_scene(void)
{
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
    return scene;
}

enum { MOST = 128, NAME = 64 };
static char shown[MOST][NAME];     /* The elements that a scene has. */
static size_t shown_count;

static bool has(const char *name)
{
    for (size_t i = 0; i < shown_count; ++i) if (!strcmp(shown[i], name)) return true;
    return false;
}

static uint32_t number(const ArgandJson *json, uint32_t object, const char *field)
{
    const uint32_t at = argand_json_field(json, object, field);
    return at == ARGAND_JSON_NONE ? 0 : (uint32_t)argand_json_token(json, at)->number;
}

/* The scene of a case, read. */
static char *read_case(const ArgandJson *json, uint32_t at, const char *name, size_t *count)
{
    ArgandScene *scene = new_scene();
    const uint32_t commands = argand_json_field(json, at, "scene");
    for (uint32_t c = argand_json_first(json, commands); c != ARGAND_JSON_NONE; c = argand_json_after(json, commands, c)) {
        char op[NAME];
        argand_json_string(json, argand_json_field(json, c, "op"), op, sizeof op, NULL);
        const ArgandSceneOp *known = argand_scene_find_op(scene, op);
        if (!known) {              /* Of a library that this build does not have. */
            argand_scene_destroy(scene);
            return NULL;
        }
        if (known->kind == ARGAND_SCENE_OP_ELEMENT && !has(op)) {
            CHECK(shown_count < MOST);
            strcpy(shown[shown_count++], op);
        }
        if (argand_scene_command(scene, argand_json_span(json, c)) != ARGAND_RESULT_OK) {
            fprintf(stderr, "%s: %s\n", name, argand_scene_error(scene));
            exit(EXIT_FAILURE);
        }
    }
    const ArgandCellSize size = {number(json, at, "columns"), number(json, at, "rows")};
    const ArgandFrame *frame;
    /* The first picture gives everything its place and the second what follows from that. */
    for (int i = 0; i < 2; ++i) {
        if (argand_scene_render(scene, size, &frame) != ARGAND_RESULT_OK) {
            fprintf(stderr, "%s: %s\n", name, argand_scene_error(scene));
            exit(EXIT_FAILURE);
        }
        const uint32_t ms = number(json, at, "ms");
        if (!i && ms) CHECK(argand_scene_advance(scene, (ArgandTimeUs)ms * 1000, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    }
    ArgandReading *reading;
    CHECK(argand_tree_read(argand_scene_tree(scene), NULL, &reading) == ARGAND_RESULT_OK);
    CHECK(argand_reading_text(reading, NULL, 0, count) == (*count ? ARGAND_RESULT_INSUFFICIENT_BUFFER : ARGAND_RESULT_OK));
    char *text = malloc(*count + 1);
    CHECK(text && argand_reading_text(reading, text, *count, count) == ARGAND_RESULT_OK);
    argand_reading_destroy(reading);
    argand_scene_destroy(scene);
    return text;
}

int main(int argc, char **argv)
{
    CHECK(argc == 2 || (argc == 3 && !strcmp(argv[2], "record")));
    const bool record = argc == 3;
    char path[4096];
    size_t length;
    snprintf(path, sizeof path, "%s/scenes.json", argv[1]);
    char *bytes = slurp(path, &length);
    CHECK(bytes != NULL);
    ArgandJson *json;
    const ArgandJsonLimits limits = {.bytes = 0, .tokens = 1u << 20, .depth = 0};
    CHECK(argand_json_parse(NULL, (ArgandByteView){bytes, length}, &limits, &json, NULL) == ARGAND_RESULT_OK);
    size_t cases = 0, failures = 0;
    for (uint32_t at = argand_json_first(json, 0); at != ARGAND_JSON_NONE; at = argand_json_after(json, 0, at)) {
        char name[NAME];
        argand_json_string(json, argand_json_field(json, at, "name"), name, sizeof name, NULL);
        size_t count = 0, expected_count = 0;
        char *text = read_case(json, at, name, &count);
        if (!text) continue;
        ++cases;
        snprintf(path, sizeof path, "%s/%s.txt", argv[1], name);
        if (record) {
            FILE *file = fopen(path, "wb");
            CHECK(file && fwrite(text, 1, count, file) == count && !fclose(file));
        } else {
            char *expected = slurp(path, &expected_count);
            if (!expected || expected_count != count || memcmp(expected, text, count)) {
                fprintf(stderr, "%s reads\n%.*s\nand not\n%s\n", name, (int)count, text, expected ? expected : "(there is no file)");
                ++failures;
            }
            free(expected);
        }
        free(text);
    }
    ArgandScene *scene = new_scene();
    ArgandJsonWriter *writer;
    ArgandJson *help;
    const ArgandJsonLimits wide = {.bytes = 0, .tokens = 1u << 22, .depth = 0};
    CHECK(argand_json_writer_create(NULL, 0, &writer) == ARGAND_RESULT_OK && argand_scene_help(scene, writer) == ARGAND_RESULT_OK);
    CHECK(argand_json_parse(NULL, argand_json_writer_view(writer), &wide, &help, NULL) == ARGAND_RESULT_OK);
    const uint32_t ops = argand_json_field(help, 0, "operations");
    size_t elements = 0;
    for (uint32_t op = argand_json_first(help, ops); op != ARGAND_JSON_NONE; op = argand_json_after(help, ops, op)) {
        char name[NAME];
        argand_json_string(help, argand_json_field(help, op, "op"), name, sizeof name, NULL);
        if (argand_scene_find_op(scene, name)->kind != ARGAND_SCENE_OP_ELEMENT) continue;
        ++elements;
        if (has(name)) continue;
        fprintf(stderr, "no scene in %s/scenes.json has the element %s\n", argv[1], name);
        ++failures;
    }
    CHECK(elements > 40);
    argand_json_destroy(help);
    argand_json_writer_destroy(writer);
    argand_scene_destroy(scene);
    argand_json_destroy(json);
    free(bytes);
    if (failures) return EXIT_FAILURE;
    printf("scene_reading: %zu scenes with all %zu elements\n", cases, elements);
    return 0;
}
