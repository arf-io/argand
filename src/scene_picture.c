/* The image resource: a picture from a file's bytes, from the files of a
 * moving picture's frames, or from pixels written out; and the element that
 * shows it. */
#include <argand/picture_view.h>

#include "canvas_internal.h"
#include "scene_fields.h"
#include "scene_image.h"

#include <stdio.h>
#include <stdlib.h>

/* ---- image ---- */

static const ArgandSceneField image_frame_fields[] = {
    FLD("base64", ARGAND_SCENE_STRING, R, 0, 0, NULL, NULL, "A PNG or JPEG file."),
    FLD("durationUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, "How long it shows; zero is a tenth of a second."),
};
static const ArgandSceneField image_fields[] = {
    FLD("base64", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "A PNG, JPEG or GIF file. A GIF may move."),
    LST("frames", image_frame_fields, 1, 10000, "A moving picture: files of one size, shown one after the other."),
    FLD("loops", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "How many times the frames play; zero plays them for ever. A GIF says it itself."),
    OBJ("size", size_fields, "With pixels: pixels across and down."),
    {.name = "pixels", .type = ARGAND_SCENE_COLOR, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "The picture written out: row-major, columns times rows.", .fields = NULL, .field_count = 0, .min_items = 1, .max_items = 16777216, .property = 0},
};

static void image_destroy(void *object)
{
    SceneImage *image = object;
    argand_picture_release(image->picture);
    free(image);
}

/* Takes the picture over, also when it fails. */
static ArgandResult image_provide(ArgandSceneContext *c, ArgandPicture *picture)
{
    SceneImage *image = malloc(sizeof *image);
    if (!image) {
        argand_picture_release(picture);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    image->picture = picture;
    const ArgandResult r = argand_picture_pixels(picture, 0, &image->view);
    if (r) {
        image_destroy(image);
        return r;
    }
    return argand_scene_context_provide(c, image, image_destroy);
}

/* The bytes of a base64 field, or NULL with the failure recorded. */
static char *file_of(ArgandSceneContext *c, const char *at, ArgandSceneArg arg, size_t *count)
{
    const ArgandByteView text = argand_scene_text(arg);
    char *bytes = NULL;
    if (argand_base64_decode(text, NULL, 0, count) || !(bytes = malloc(*count ? *count : 1)) || argand_base64_decode(text, bytes, *count, count)) {
        free(bytes);
        argand_scene_context_fail(c, at, "Not base64");
        return NULL;
    }
    return bytes;
}

static ArgandResult image_from_file(ArgandSceneContext *c, ArgandSceneArg arg)
{
    size_t count;
    char *bytes = file_of(c, "base64", arg, &count);
    if (!bytes) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandPicture *picture;
    ArgandPictureReport report;
    const ArgandResult r = argand_picture_decode((ArgandByteView){bytes, count}, NULL, NULL, &picture, &report);
    free(bytes);
    return r ? argand_scene_context_fail(c, "base64", report.reason) : image_provide(c, picture);
}

static ArgandResult image_from_frames(ArgandSceneContext *c, ArgandSceneArg list, uint32_t loops)
{
    const size_t count = argand_scene_items(list);
    ArgandPictureFrame *frames = calloc(count, sizeof *frames);
    if (!frames) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandResult r = ARGAND_RESULT_OK;
    size_t read = 0;
    for (; !r && read < count; ++read) {
        const ArgandSceneArg item = argand_scene_item(list, read);
        size_t size;
        char *bytes = file_of(c, "frames", argand_scene_member(item, "base64"), &size);
        if (!bytes) r = ARGAND_RESULT_INVALID_ARGUMENT;
        frames[read] = (ArgandPictureFrame){{bytes, bytes ? size : 0}, (ArgandTimeUs)argand_scene_integer(argand_scene_member(item, "durationUs"))};
    }
    ArgandPicture *picture = NULL;
    ArgandPictureReport report = {0};
    if (!r && (r = argand_picture_decode_frames(frames, count, loops, NULL, NULL, &picture, &report)))
        r = argand_scene_context_fail(c, "frames", report.reason);
    for (size_t i = 0; i < read; ++i) free((void *)frames[i].bytes.data);
    free(frames);
    return r ? r : image_provide(c, picture);
}

static ArgandResult image_from_pixels(ArgandSceneContext *c, ArgandSceneArg size_arg, ArgandSceneArg px)
{
    const ArgandCellSize size = {(uint32_t)argand_scene_integer(argand_scene_member(size_arg, "columns")), (uint32_t)argand_scene_integer(argand_scene_member(size_arg, "rows"))};
    const size_t n = argand_scene_items(px);
    if ((uint64_t)size.columns * size.rows != n) return argand_scene_context_fail(c, "pixels", "Pixel count must be columns times rows");
    ArgandRgba *pixels = malloc(n * sizeof *pixels);
    if (!pixels) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < n; i++) pixels[i] = argand_scene_color(argand_scene_item(px, i));
    const ArgandImageView view = {.pixels = pixels, .size = size, .stride = size.columns, .count = n};
    ArgandPicture *picture;
    const ArgandResult r = argand_picture_from_pixels(&view, NULL, &picture);
    free(pixels);
    return r ? r : image_provide(c, picture);
}

static ArgandResult op_image(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg file = argand_scene_get(a, "base64"), frames = argand_scene_get(a, "frames"), pixels = argand_scene_get(a, "pixels");
    const int given = argand_scene_present(file) + argand_scene_present(frames) + argand_scene_present(pixels);
    if (given != 1) return argand_scene_context_fail(c, NULL, "Give one of base64, frames, or size with pixels");
    if (argand_scene_present(file)) return image_from_file(c, file);
    if (argand_scene_present(frames)) return image_from_frames(c, frames, (uint32_t)argand_scene_integer(argand_scene_get(a, "loops")));
    return image_from_pixels(c, argand_scene_get(a, "size"), pixels);
}

/* ---- image-view ---- */

#define SHARE(n, help) FLD(n, ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, help)
static const ArgandSceneField crop_fields[] = {
    SHARE("x", "Where the part begins, in shares of the width."), SHARE("y", "The same down."),
    SHARE("width", "How much of the width; zero reaches the far edge."), SHARE("height", "The same down."),
};
static const ArgandSceneField image_view_fields[] = {
    RES("image", "image", R, "The picture."),
    FLD("fit", ARGAND_SCENE_CHOICE, 0, 0, 0, "contain cover stretch none", NULL, "Whole, filling the space and cut, filling it out of shape, or at its own size."),
    FLD("alignX", ARGAND_SCENE_NUMBER, B, -1, 1, NULL, NULL, "Where it sits in the space it does not fill: -1 left, 0 middle, 1 right."),
    FLD("alignY", ARGAND_SCENE_NUMBER, B, -1, 1, NULL, NULL, "-1 top, 0 middle, 1 bottom."),
    OBJ("crop", crop_fields, "The part of the picture that is shown."),
    SHARE("transparency", "0 opaque to 1 clear."),
    FLD("nearest", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Whole pixels when enlarged, for pixel art."),
    FLD("sampling", ARGAND_SCENE_CHOICE, 0, 0, 0, ARGAND_SAMPLING_NAMES, "\"quadrant\"", "The characters it is drawn with."),
    FLD("characters", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Always characters, also where the terminal could show the picture itself."),
    FLD("background", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Filled first; absent leaves what is beneath."),
    FLD("play", ARGAND_SCENE_CHOICE, 0, 0, 0, "as-file forever once still", NULL, "How often a moving picture plays: as its file says, forever, once, or not at all."),
    FLD("frame", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The frame a still one shows, from zero."),
    FLD("speed", ARGAND_SCENE_NUMBER, B, 0, 1000000, NULL, "1", "Times as fast."),
    FLD("startUs", ARGAND_SCENE_INTEGER, B, 0, (double)SCENE_LAST_US, NULL, NULL, "When it starts, in the scene's time."),
    OBJ("preferred", size_fields, "Cells across and down; with one of them zero, what keeps its shape, and with both, its own size as far as there is room."),
};
#undef SHARE

static ArgandResult op_image_view(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    void *object;
    const ArgandResult r = argand_scene_context_resource(c, argand_scene_get(a, "image"), &object, NULL);
    if (r) return r;
    ArgandPicture *picture = ((const SceneImage *)object)->picture;
    const ArgandSceneArg crop = argand_scene_get(a, "crop"), preferred = argand_scene_get(a, "preferred");
    const ArgandPictureViewOptions o = {
        .picture = picture,
        .paint = {.frame = (uint32_t)argand_scene_integer(argand_scene_get(a, "frame")), .sampling = argand_scene_glyph_style(argand_scene_get(a, "sampling")),
                  .characters = argand_scene_bool(argand_scene_get(a, "characters")),
                  .look = {.fit = (ArgandPictureFit)argand_scene_choice(argand_scene_get(a, "fit")), .align_x = argand_scene_number(argand_scene_get(a, "alignX")),
                           .align_y = argand_scene_number(argand_scene_get(a, "alignY")), .transparency = argand_scene_number(argand_scene_get(a, "transparency")),
                           .nearest = argand_scene_bool(argand_scene_get(a, "nearest")),
                           .crop = {argand_scene_number(argand_scene_member(crop, "x")), argand_scene_number(argand_scene_member(crop, "y")),
                                    argand_scene_number(argand_scene_member(crop, "width")), argand_scene_number(argand_scene_member(crop, "height"))}}},
        .background = argand_scene_color(argand_scene_get(a, "background")), .play = (ArgandPicturePlay)argand_scene_choice(argand_scene_get(a, "play")),
        .speed = argand_scene_number(argand_scene_get(a, "speed")), .start_us = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "startUs")),
        .preferred = {(uint32_t)argand_scene_integer(argand_scene_member(preferred, "columns")), (uint32_t)argand_scene_integer(argand_scene_member(preferred, "rows"))}};
    if (argand_picture_look_validate(&o.paint.look)) return argand_scene_context_fail(c, "crop", "The part shown must lie in the picture");
    if (o.paint.frame >= argand_picture_info(picture).frames) {
        char why[80];
        snprintf(why, sizeof why, "The picture has %lu frame(s), counted from zero", (unsigned long)argand_picture_info(picture).frames);
        return argand_scene_context_fail(c, "frame", why);
    }
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_picture_view_set(argand_scene_context_tree(c), node, &o);
    ArgandNodeId out;
    return scene_place(c, argand_picture_view_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &o, &out), &out);
}

ArgandResult scene_register_image_view(ArgandScene *scene)
{
    const ArgandSceneOp op = {.name = "image-view", .help = "A picture on the screen, still or moving, with the terminal's own pixels where the host asks for them, else with characters.", .kind = ARGAND_SCENE_OP_ELEMENT,
                          .fields = image_view_fields, .field_count = COUNT(image_view_fields), .check = NULL, .apply = op_image_view, .user = NULL, .flags = 0,
                          .realizes = "argand_picture_view_mount argand_picture_view_set", .save = NULL, .load = NULL, .collect = NULL};
    return argand_scene_register(scene, &op);
}

ArgandResult scene_register_image(ArgandScene *scene)
{
    const ArgandSceneOp op = {.name = "image", .help = "A still or moving picture: a PNG, JPEG or GIF file, frames, or pixels. For image-view and textures.",
                          .kind = ARGAND_SCENE_OP_RESOURCE, .fields = image_fields, .field_count = COUNT(image_fields), .check = NULL, .apply = op_image,
                          .user = NULL, .flags = 0, .realizes = "argand_picture_decode argand_picture_decode_frames argand_picture_from_pixels", .save = NULL, .load = NULL, .collect = NULL};
    return argand_scene_register(scene, &op);
}
