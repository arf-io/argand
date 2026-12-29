/* Pictures in scene documents: the image resource from files, frames and
 * pixels, and what it says about one it cannot use. */
#include <argand/picture_view.h>
#include <argand/scene.h>
#ifdef ARGAND_TEST_SPATIAL
#include <argand/scene_spatial.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "picture_files.inc"

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene picture line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static ArgandScene *scene;
static char line[1 << 16];

static const File *named(const char *name)
{
    for (size_t i = 0; i < sizeof files / sizeof *files; ++i) if (!strcmp(files[i].name, name)) return &files[i];
    abort();
}

/* The file as base64, in one of a few buffers that take turns. */
static const char *base64(const char *name)
{
    static char buffers[4][4096];
    static unsigned turn;
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const File *f = named(name);
    char *out = buffers[turn++ % 4], *at = out;
    CHECK((f->count + 2) / 3 * 4 < sizeof buffers[0]);
    for (size_t i = 0; i < f->count; i += 3) {
        const unsigned b1 = i + 1 < f->count ? f->bytes[i + 1] : 0, b2 = i + 2 < f->count ? f->bytes[i + 2] : 0;
        const unsigned v = (unsigned)f->bytes[i] << 16 | b1 << 8 | b2;
        *at++ = digits[v >> 18];
        *at++ = digits[v >> 12 & 63];
        *at++ = i + 1 < f->count ? digits[v >> 6 & 63] : '=';
        *at++ = i + 2 < f->count ? digits[v & 63] : '=';
    }
    *at = 0;
    return out;
}

static ArgandResult command(const char *text) { return argand_scene_command(scene, (ArgandByteView){text, strlen(text)}); }

static void check_images(void)
{
    static const char *const kinds[] = {"png_rgba", "jpeg_420", "gif_kept"};
    for (size_t i = 0; i < 3; ++i) {
        snprintf(line, sizeof line, "{\"op\":\"image\",\"id\":\"i%d\",\"base64\":\"%s\"}", (int)i, base64(kinds[i]));
        OK(command(line));
    }
    snprintf(line, sizeof line, "{\"op\":\"image\",\"id\":\"film\",\"loops\":2,\"frames\":[{\"base64\":\"%s\",\"durationUs\":40000},{\"base64\":\"%s\"}]}",
             base64("png_rgba"), base64("jpeg_420"));
    OK(command(line));
    OK(command("{\"op\":\"image\",\"id\":\"dots\",\"size\":{\"columns\":2,\"rows\":1},\"pixels\":[\"#ff0000\",\"#00ff0080\"]}"));
}

static void check_refusals(void)
{
    static const struct { const char *fields, *says; } refused[] = {
        {"\"base64\":\"not base64!\"", "base64: Not base64"},
        {"\"base64\":\"JVBERi0xLjc=\"", "base64: This is not a PNG, JPEG or GIF file."},
        {"\"base64\":\"\"", "base64: The file is empty."},
        {"\"size\":{\"columns\":2,\"rows\":2},\"pixels\":[\"#ffffff\"]", "pixels: Pixel count must be columns times rows"},
        {"\"size\":{\"columns\":2,\"rows\":2}", "Give one of base64, frames, or size with pixels"},
        {"\"size\":{\"columns\":1,\"rows\":1},\"pixels\":[\"#ffffff\"],\"base64\":\"JVBERi0xLjc=\"", "Give one of"},
        {"\"frames\":[{\"base64\":\"JVBERi0xLjc=\"}]", "frames: A frame is not a PNG or JPEG file."},
        {"\"frames\":[{\"durationUs\":5}]", "base64"},
    };
    for (size_t i = 0; i < sizeof refused / sizeof *refused; ++i) {
        snprintf(line, sizeof line, "{\"op\":\"image\",\"id\":\"bad\",%s}", refused[i].fields);
        CHECK(command(line) != ARGAND_RESULT_OK);
        if (!strstr(argand_scene_error(scene), refused[i].says)) fprintf(stderr, "%s\n", refused[i].fields);
        CHECK(strstr(argand_scene_error(scene), refused[i].says));
    }
    snprintf(line, sizeof line, "{\"op\":\"image\",\"id\":\"bad\",\"frames\":[{\"base64\":\"%s\"},{\"base64\":\"%s\"}]}", base64("png_rgba"), base64("jpeg_inks"));
    CHECK(command(line) != ARGAND_RESULT_OK && strstr(argand_scene_error(scene), "frames: The frames are not all of one size."));
    /* A refused command leaves no resource behind. */
    CHECK(command("{\"op\":\"remove-resource\",\"id\":\"bad\"}") != ARGAND_RESULT_OK);
}

static ArgandCellView at(int x, int y)
{
    ArgandCellView cell;
    OK(argand_frame_cell(argand_tree_frame(argand_scene_tree(scene)), (ArgandCellPoint){x, y}, &cell));
    return cell;
}

static void check_view(void)
{
    /* In a row, one that asks for its own shape and one with everything said. */
    OK(command("{\"op\":\"box\",\"id\":\"row\",\"kind\":\"row\"}"));
    OK(command("{\"op\":\"image-view\",\"id\":\"plain\",\"parent\":\"row\",\"image\":\"i0\",\"preferred\":{\"columns\":10}}"));
    OK(command("{\"op\":\"image-view\",\"id\":\"full\",\"parent\":\"row\",\"image\":\"i2\",\"fit\":\"cover\",\"alignX\":-1,\"alignY\":1,\"crop\":{\"x\":0.25,\"width\":0.5},"
               "\"transparency\":0.2,\"nearest\":true,\"sampling\":\"octant\",\"background\":\"#102030\",\"play\":\"forever\",\"speed\":2,\"startUs\":1000,"
               "\"preferred\":{\"columns\":8,\"rows\":4}}"));
    OK(argand_scene_advance(scene, 1000, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(argand_scene_tree(scene), (ArgandCellSize){40, 12}));
    /* The first is ten columns wide, the second begins there, and its picture is clear where its background shows. */
    CHECK(at(0, 0).glyph.count && at(9, 0).glyph.count && at(10, 0).glyph.count);
    CHECK(!at(17, 3).glyph.count && at(17, 3).style.background.blue == 0x30 && !at(18, 3).style.background.alpha);
    /* It plays: the next frame is due half of a tenth of a second after its start. */
    const ArgandDeadline next = argand_tree_next_update(argand_scene_tree(scene));
    CHECK(next.scheduled && next.at == 51000);
    /* The cells say which picture they show, unless only characters are asked for. */
    ArgandPicturePlace place;
    const ArgandFrame *frame = argand_tree_frame(argand_scene_tree(scene));
    CHECK(argand_frame_picture(frame, (ArgandCellPoint){9, 0}, &place) && place.tile.x == 9 && argand_frame_picture(frame, (ArgandCellPoint){10, 0}, &place));
    OK(command("{\"op\":\"image-view\",\"id\":\"plain\",\"image\":\"i0\",\"characters\":true}"));
    OK(argand_tree_publish(argand_scene_tree(scene), (ArgandCellSize){40, 12}));
    CHECK(at(0, 0).glyph.count && !argand_frame_picture(argand_tree_frame(argand_scene_tree(scene)), (ArgandCellPoint){0, 0}, &place));
    /* Another picture in its place, and a frame of a still one. */
    OK(command("{\"op\":\"image-view\",\"id\":\"plain\",\"image\":\"i2\",\"play\":\"still\",\"frame\":3}"));

    static const struct { const char *fields, *says; } refused[] = {
        {"", "image"},
        {",\"image\":\"nobody\"", "image: Unknown resource"},
        {",\"image\":\"i0\",\"frame\":1", "frame: The picture has 1 frame(s), counted from zero"},
        {",\"image\":\"i0\",\"crop\":{\"x\":0.6,\"width\":0.6}", "crop: The part shown must lie in the picture"},
        {",\"image\":\"i0\",\"crop\":{\"x\":1}", "crop: The part shown must lie in the picture"},
        {",\"image\":\"i0\",\"transparency\":2", "transparency"},
        {",\"image\":\"i0\",\"speed\":-1", "speed"},
        {",\"image\":\"i0\",\"fit\":\"squeeze\"", "fit"},
        {",\"image\":\"i0\",\"sampling\":\"dither\"", "sampling"},
    };
    for (size_t i = 0; i < sizeof refused / sizeof *refused; ++i) {
        snprintf(line, sizeof line, "{\"op\":\"image-view\",\"id\":\"bad\",\"parent\":\"row\"%s}", refused[i].fields);
        CHECK(command(line) != ARGAND_RESULT_OK);
        if (!strstr(argand_scene_error(scene), refused[i].says)) fprintf(stderr, "%s\n", refused[i].fields);
        CHECK(strstr(argand_scene_error(scene), refused[i].says));
    }
    OK(command("{\"op\":\"remove\",\"id\":\"row\"}"));
}

int main(void)
{
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
#ifdef ARGAND_TEST_SPATIAL
    OK(argand_scene_register_spatial(scene));
#endif
    check_images();
    check_refusals();
    check_view();
#ifdef ARGAND_TEST_SPATIAL
    /* Any of them is a texture, the moving one by its first frame. */
    OK(command("{\"op\":\"mesh\",\"id\":\"m\",\"obj\":\"v -1 -1 0\\nv 1 -1 0\\nv 0 1 0\\nvt 0 0\\nvt 1 0\\nvt 1 1\\nf 1/1 2/2 3/3\\n\"}"));
    OK(command("{\"op\":\"model-view\",\"id\":\"v\",\"mesh\":\"m\",\"texture\":\"i2\"}"));
    OK(argand_scene_advance(scene, 1000000, ARGAND_MOTION_FULL));
    CHECK(command("{\"op\":\"remove-resource\",\"id\":\"i2\"}") != ARGAND_RESULT_OK);
#endif
    /* What was made can be written down and made again. */
    ArgandJsonWriter *w;
    OK(argand_json_writer_create(NULL, 0, &w));
    OK(argand_scene_snapshot(scene, w));
    OK(argand_scene_restore(scene, argand_json_writer_view(w)));
    OK(command("{\"op\":\"remove-resource\",\"id\":\"film\"}"));
    argand_json_writer_destroy(w);
    argand_scene_destroy(scene);
    return 0;
}
