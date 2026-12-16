/* The look command: what a whole scene is drawn with and the colors it is
 * shown in, said by the scene itself. */
#include <argand/color_map.h>
#include <argand/palette.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const ArgandCellSize SIZE = {24, 4};

static void fail(int line, ArgandScene *scene)
{
    fprintf(stderr, "scene_look.c:%d: failed (%s)\n", line, argand_scene_error(scene));
    exit(1);
}
#define CHECK(test) do { if (!(test)) fail(__LINE__, scene); } while (0)

static ArgandByteView view(const char *text) { return (ArgandByteView){text, strlen(text)}; }
static ArgandResult say(ArgandScene *scene, const char *command) { return argand_scene_command(scene, view(command)); }

static ArgandCellView cell(ArgandScene *scene, int32_t x, int32_t y)
{
    ArgandCellView out;
    const ArgandFrame *frame;
    CHECK(argand_scene_render(scene, SIZE, &frame) == ARGAND_RESULT_OK);
    CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &out) == ARGAND_RESULT_OK);
    return out;
}
static uint32_t ground(ArgandScene *scene)
{
    const ArgandRgba c = cell(scene, 23, 3).style.background;
    return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue;
}

static const char panel[] = "{\"op\":\"panel\",\"id\":\"page\",\"fill\":\"#120a13\"}";
static const char tidal[] = "{\"op\":\"look\",\"glyphs\":\"braille\",\"made\":\"desert\",\"colors\":\"tidal\"}";
enum { DESERT = 0x120a13, TIDAL = 0x061118 };

int main(void)
{
    ArgandScene *scene;
    if (argand_scene_create(NULL, NULL, &scene) != ARGAND_RESULT_OK) return 1;
    CHECK(argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    CHECK(say(scene, panel) == ARGAND_RESULT_OK);
    CHECK(ground(scene) == DESERT && argand_tree_glyph_style(argand_scene_tree(scene)) == ARGAND_GLYPHS_AS_DRAWN);

    /* Said by the scene; a look replaces the one before. */
    CHECK(say(scene, tidal) == ARGAND_RESULT_OK);
    CHECK(ground(scene) == TIDAL && argand_tree_glyph_style(argand_scene_tree(scene)) == ARGAND_GLYPHS_BRAILLE);
    CHECK(say(scene, "{\"op\":\"look\",\"glyphs\":\"sextant\"}") == ARGAND_RESULT_OK);
    CHECK(ground(scene) == DESERT && argand_tree_glyph_style(argand_scene_tree(scene)) == ARGAND_GLYPHS_SEXTANT);
    CHECK(say(scene, "{\"op\":\"look\"}") == ARGAND_RESULT_OK);
    CHECK(ground(scene) == DESERT && argand_tree_glyph_style(argand_scene_tree(scene)) == ARGAND_GLYPHS_AS_DRAWN);

    /* A shipped palette by its id. */
    ArgandNamedPalette named;
    ArgandPagePalette page;
    size_t index;
    CHECK(argand_shipped_palette_get(0, &named) == ARGAND_RESULT_OK && argand_page_palette_find("velvet", &index) == ARGAND_RESULT_OK);
    CHECK(argand_page_palette_make(named.colors, named.background, named.ink, &page) == ARGAND_RESULT_OK);
    char command[200];
    snprintf(command, sizeof command, "{\"op\":\"look\",\"made\":\"desert\",\"colors\":\"%.*s\"}", (int)named.id.count, named.id.data);
    CHECK(say(scene, command) == ARGAND_RESULT_OK);
    const ArgandRgba ink = page.roles[ARGAND_PAGE_INK];
    CHECK(ground(scene) == ((uint32_t)ink.red << 16 | (uint32_t)ink.green << 8 | ink.blue));

    /* What is refused changes nothing, and neither does a transaction that fails after a look. */
    CHECK(say(scene, tidal) == ARGAND_RESULT_OK);
    static const char *const refused[] = {
        "{\"op\":\"look\",\"glyphs\":\"crayon\"}", "{\"op\":\"look\",\"colors\":\"desert\"}", "{\"op\":\"look\",\"made\":\"desert\"}",
        "{\"op\":\"look\",\"made\":\"desert\",\"colors\":\"nowhere\"}", "{\"op\":\"look\",\"made\":\"nowhere\",\"colors\":\"desert\"}",
        "{\"op\":\"look\",\"made\":\"desert\",\"colors\":7}", "{\"op\":\"look\",\"colour\":\"desert\"}",
        "{\"op\":\"batch\",\"commands\":[{\"op\":\"look\"},{\"op\":\"remove\",\"id\":\"nobody\"}]}"};
    for (size_t i = 0; i < sizeof refused / sizeof *refused; ++i) {
        CHECK(say(scene, refused[i]) != ARGAND_RESULT_OK && argand_scene_error(scene)[0]);
        CHECK(ground(scene) == TIDAL && argand_tree_glyph_style(argand_scene_tree(scene)) == ARGAND_GLYPHS_BRAILLE);
    }

    /* A snapshot holds it, and gives it back over another look. */
    ArgandJsonWriter *writer;
    CHECK(argand_json_writer_create(NULL, 0, &writer) == ARGAND_RESULT_OK && argand_scene_snapshot(scene, writer) == ARGAND_RESULT_OK);
    const ArgandByteView text = argand_json_writer_view(writer);
    char *kept = malloc(text.count + 1);
    CHECK(kept != NULL);
    memcpy(kept, text.data, text.count);
    kept[text.count] = 0;
    CHECK(strstr(kept, "\"look\":{\"glyphs\":\"braille\",\"colors\":\"tidal\",\"made\":\"desert\"}") != NULL);
    CHECK(say(scene, "{\"op\":\"look\",\"glyphs\":\"cell\",\"made\":\"desert\",\"colors\":\"moss\"}") == ARGAND_RESULT_OK && ground(scene) != TIDAL);
    CHECK(argand_scene_restore(scene, view(kept)) == ARGAND_RESULT_OK);
    CHECK(ground(scene) == TIDAL && argand_tree_glyph_style(argand_scene_tree(scene)) == ARGAND_GLYPHS_BRAILLE);
    memcpy(strstr(kept, "\"tidal\""), "\"titan\"", 7);
    CHECK(argand_scene_restore(scene, view(kept)) != ARGAND_RESULT_OK && ground(scene) == TIDAL);

    /* Other changes leave what the host set after it; a reset ends it. */
    CHECK(argand_tree_set_glyph_style(argand_scene_tree(scene), ARGAND_GLYPHS_OCTANT) == ARGAND_RESULT_OK);
    CHECK(say(scene, "{\"op\":\"panel\",\"id\":\"page\",\"fill\":\"#1c0f1e\"}") == ARGAND_RESULT_OK);
    CHECK(argand_tree_glyph_style(argand_scene_tree(scene)) == ARGAND_GLYPHS_OCTANT);
    CHECK(say(scene, "{\"op\":\"reset\"}") == ARGAND_RESULT_OK && say(scene, panel) == ARGAND_RESULT_OK);
    CHECK(ground(scene) == DESERT && argand_tree_glyph_style(argand_scene_tree(scene)) == ARGAND_GLYPHS_AS_DRAWN);

    /* A scene that says nothing of it leaves both to the host, through a reset too. */
    CHECK(argand_tree_set_glyph_style(argand_scene_tree(scene), ARGAND_GLYPHS_GLOW) == ARGAND_RESULT_OK);
    CHECK(say(scene, "{\"op\":\"reset\"}") == ARGAND_RESULT_OK && say(scene, panel) == ARGAND_RESULT_OK);
    CHECK(ground(scene) == DESERT && argand_tree_glyph_style(argand_scene_tree(scene)) == ARGAND_GLYPHS_GLOW);

    /* A rule can change it: a scene with day and night. */
    CHECK(say(scene, "{\"op\":\"define\",\"path\":\"/night\",\"type\":\"number\",\"value\":0}") == ARGAND_RESULT_OK);
    CHECK(say(scene, "{\"op\":\"trigger\",\"id\":1,\"source\":\"/night\",\"threshold\":0.5,\"commands\":[{\"op\":\"look\",\"made\":\"desert\",\"colors\":\"tidal\"}]}") == ARGAND_RESULT_OK);
    CHECK(ground(scene) == DESERT);
    CHECK(say(scene, "{\"op\":\"set\",\"path\":\"/night\",\"value\":1}") == ARGAND_RESULT_OK);
    CHECK(ground(scene) == TIDAL);

    argand_json_writer_destroy(writer);
    free(kept);
    argand_scene_destroy(scene);
    puts("scene look: ok");
    return 0;
}
