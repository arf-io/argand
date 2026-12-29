/* The spring: what moves by it passes its end and comes back; what is a share of something is held there. */
#include <argand/animation.h>
#include <argand/paint_sample.h>
#include <argand/panel_transform.h>
#include <argand/scene.h>
#include <argand/text_effect.h>
#include <argand/window.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static void curve(void)
{
    double v, most = 0, last = 0, turns = 0, way = 1;
    CHECK(argand_ease(ARGAND_SPRING, 0, &v) == ARGAND_OK && v == 0);
    CHECK(argand_ease(ARGAND_SPRING, 1, &v) == ARGAND_OK && v == 1);
    CHECK(argand_ease(ARGAND_SPRING, .001, &v) == ARGAND_OK && v > 0 && v < .0001);
    for (int i = 0; i <= 1000; ++i) {
        CHECK(argand_ease(ARGAND_SPRING, i / 1000., &v) == ARGAND_OK && v >= 0);
        if ((v - last) * way < 0) { ++turns; way = -way; }
        most = fmax(most, v);
        last = v;
    }
    CHECK(most > 1.09 && most < 1.11 && turns == 2);
    v = 7;
    CHECK(argand_ease((ArgandEasing)(ARGAND_SPRING + 1), .5, &v) == ARGAND_INVALID_ARGUMENT && v == 7);
    CHECK(argand_ease(ARGAND_SPRING, 1.5, &v) == ARGAND_INVALID_ARGUMENT && argand_ease(ARGAND_SPRING, NAN, &v) == ARGAND_INVALID_ARGUMENT);
    /* A tween and a track carry it. */
    ArgandAnimationSample sample;
    const ArgandTween tween = {.from = 10, .to = 20, .duration_us = 1000, .easing = ARGAND_SPRING};
    CHECK(argand_tween_sample(&tween, 370, &sample) == ARGAND_OK && sample.value > 20.9 && sample.value < 21.1);
    CHECK(argand_tween_sample(&tween, 1000, &sample) == ARGAND_OK && sample.value == 20);
}

/* From one color to the next there is nothing past the next one. */
static void colors(void)
{
    const ArgandColorInterpolation spec = {.space = ARGAND_COLOR_LINEAR_SRGB, .gamut = ARGAND_GAMUT_REJECT};
    const ArgandColor low = {.space = ARGAND_COLOR_LINEAR_SRGB, .channel = {.2, .2, .2}, .alpha = .2};
    const ArgandColor high = {.space = ARGAND_COLOR_LINEAR_SRGB, .channel = {.6, .6, .6}, .alpha = 1};
    const ArgandGradientStop stops[] = {{.position = 0, .color = low, .from_here = ARGAND_SPRING}, {.position = 1, .color = high}};
    const ArgandGradient gradient = {.stops = stops, .count = 2, .interpolation = spec};
    ArgandColor c = {0};
    for (int i = 0; i <= 100; ++i) {
        OK(argand_gradient_sample(&gradient, i / 100., &c));
        CHECK(c.channel[0] >= .2 - 1e-12 && c.channel[0] <= .6 + 1e-12 && c.alpha <= 1);
    }
    OK(argand_gradient_sample(&gradient, .37, &c));
    CHECK(fabs(c.channel[0] - .6) < 1e-12 && c.alpha == 1);
    const ArgandRgba two[] = {{0, 0, 0, 255}, {200, 200, 200, 255}};
    const ArgandPaletteRamp ramp = {.palette = {two, 2}, .address = ARGAND_PAINT_PAD, .interpolation = spec, .easing = ARGAND_SPRING,
                                    .filter = ARGAND_PALETTE_LINEAR};
    ArgandColor end, over;
    OK(argand_palette_sample(&ramp, 1, &end));
    OK(argand_palette_sample(&ramp, .37, &over));
    CHECK(fabs(end.channel[0] - over.channel[0]) < 1e-12);
}

static void panels(void)
{
    const ArgandPanelPose still = {.scale = {1, 1}, .opacity = 1};
    ArgandPanelTransition t = {.from = still, .to = still, .duration_us = 100, .easing = ARGAND_SPRING};
    t.from.opacity = 0;
    t.to.offset = (ArgandPoint){10, 0};
    double most = 0;
    for (ArgandTimeUs at = 0; at <= 100; ++at) {
        ArgandPanelPose pose = {0};
        OK(argand_panel_pose_at(&t, at, ARGAND_MOTION_FULL, &pose));
        CHECK(pose.opacity >= 0 && pose.opacity <= 1);
        most = fmax(most, pose.offset.x);
        if (at == 37) CHECK(pose.opacity == 1 && pose.offset.x > 10.9);
        if (at == 100) CHECK(pose.offset.x == 10);
    }
    CHECK(most < 11.1);
}

static void windows(void)
{
    ArgandTree *tree;
    ArgandNodeId workspace, window;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_window_workspace_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, (ArgandCellSize){60, 30}, &workspace));
    ArgandWindowOptions options = argand_window_options_default();
    options.placement.floating = (ArgandCellRect){{0, 0}, {40, 20}};
    OK(argand_window_mount(tree, workspace, (ArgandMountOptions){.enabled = true}, &options, &window));
    OK(argand_tree_tick(tree, 1, ARGAND_MOTION_FULL));
    OK(argand_window_animate(tree, window, (ArgandWindowAnimation){.destination = {{20, 0}, {1, 1}}, .start = 100000, .duration = 1000000, .easing = ARGAND_SPRING}));
    int32_t farthest = 0;
    for (ArgandTimeUs at = 100000; at <= 1100000; at += 16000) {
        ArgandNodeGeometry g = {0};
        OK(argand_tree_tick(tree, at, ARGAND_MOTION_FULL));
        OK(argand_tree_publish(tree, (ArgandCellSize){60, 30}));
        OK(argand_tree_geometry(tree, window, &g));
        CHECK(g.bounds.size.columns >= 1 && g.bounds.size.columns <= 40 && g.bounds.size.rows >= 1 && g.bounds.size.rows <= 20);
        if (g.bounds.origin.x > farthest) farthest = g.bounds.origin.x;
        if (at >= 1100000 - 16000) CHECK(g.bounds.origin.x == 20 && g.bounds.size.columns == 1 && g.bounds.size.rows == 1);
    }
    CHECK(farthest == 22);
    /* From the last cell a window can stand on, there is no way past it. */
    OK(argand_window_animate(tree, window, (ArgandWindowAnimation){.destination = {{INT32_MAX, 0}, {(uint32_t)INT32_MAX + 1, 1}}, .start = 2000000, .duration = 1000000, .easing = ARGAND_SPRING}));
    for (ArgandTimeUs at = 2000000; at <= 3000000; at += 20000) OK(argand_tree_tick(tree, at, ARGAND_MOTION_FULL));
    CHECK(argand_window_animate(tree, window, (ArgandWindowAnimation){.destination = {{0, 0}, {1, 1}}, .start = 5000000, .duration = 1,
                                                                      .easing = (ArgandEasing)(ARGAND_SPRING + 1)}) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
}

/* ---- in a scene ---- */

static ArgandResult command(ArgandScene *scene, const char *json)
{
    const ArgandResult r = argand_scene_command(scene, (ArgandByteView){json, strlen(json)});
    if (r) fprintf(stderr, "  (%s)\n", argand_scene_error(scene));
    return r;
}

/* The number in an element's resolved field, whose path has at most one point; NAN when it is not there. */
static double resolved(ArgandScene *scene, const char *id, const char *name, const char *member, size_t item)
{
    ArgandJsonWriter *w;
    ArgandJson *json = NULL;
    double value = NAN;
    if (argand_json_writer_create(NULL, 0, &w)) return value;
    if (!argand_scene_info(scene, w) && !argand_json_parse(NULL, argand_json_writer_view(w), NULL, &json, NULL)) {
        const uint32_t list = argand_json_field(json, 0, "elements");
        for (uint32_t e = argand_json_first(json, list); e != ARGAND_JSON_NONE; e = argand_json_after(json, list, e)) {
            if (!argand_json_string_equal(json, argand_json_field(json, e, "id"), id)) continue;
            uint32_t at = argand_json_field(json, argand_json_field(json, e, "resolved"), name);
            if (member && at != ARGAND_JSON_NONE) at = argand_json_field(json, at, member);
            if (at != ARGAND_JSON_NONE && argand_json_token(json, at)->type == ARGAND_JSON_ARRAY) {
                at = argand_json_first(json, at);
                for (size_t k = 0; k < item && at != ARGAND_JSON_NONE; ++k) ++at;
            }
            if (at != ARGAND_JSON_NONE) value = argand_json_token(json, at)->number;
        }
        argand_json_destroy(json);
    }
    argand_json_writer_destroy(w);
    return value;
}

#define TRACK(a, b) "{\"track\":{\"keys\":[{\"value\":" #a ",\"easing\":\"spring\"},{\"atUs\":1000000,\"value\":" #b "}]}}"

static void scenes(void)
{
    ArgandScene *scene;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(command(scene, "{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\"}"));
    OK(command(scene, "{\"op\":\"progress\",\"id\":\"bar\",\"parent\":\"root\",\"maximum\":100,\"value\":{\"expression\":{\"round\":" TRACK(0, 100) "}}}"));
    OK(command(scene, "{\"op\":\"box\",\"id\":\"pad\",\"parent\":\"root\",\"kind\":\"row\",\"padding\":{\"left\":{\"expression\":{\"round\":" TRACK(30, 0) "}},"
                      "\"right\":{\"expression\":{\"round\":" TRACK(0, 30) "}}}}"));
    OK(command(scene, "{\"op\":\"label\",\"id\":\"name\",\"parent\":\"pad\",\"text\":\"A\",\"foreground\":{\"space\":\"linear-srgb\","
                      "\"channels\":[{\"expression\":" TRACK(0, 1) "},0,0],\"alpha\":{\"expression\":" TRACK(0.5, 1) "}}}"));
    OK(command(scene, "{\"op\":\"text-effect\",\"id\":\"way\",\"parent\":\"root\",\"text\":\"HELLO\",\"transition\":\"rising-ink\",\"transitionOptions\":{\"easing\":\"spring\"}}"));
    double past = 0;
    for (ArgandTimeUs at = 0; at <= 1000000; at += 10000) {
        if (argand_scene_advance(scene, at, ARGAND_MOTION_FULL)) { ++failures; fprintf(stderr, "at %u: %s\n", (unsigned)at, argand_scene_error(scene)); }
        const double bar = resolved(scene, "bar", "value", NULL, 0), left = resolved(scene, "pad", "padding", "left", 0),
                     right = resolved(scene, "pad", "padding", "right", 0), red = resolved(scene, "name", "foreground", "channels", 0),
                     alpha = resolved(scene, "name", "foreground", "alpha", 0);
        CHECK(bar >= 0 && bar <= 100 && left >= 0 && left <= 30 && red >= 0 && red <= 1 && alpha >= .5 && alpha <= 1);
        past = fmax(past, right);
        if (at == 370000) CHECK(bar == 100 && left == 0 && red == 1 && alpha == 1);
        if (at == 1000000) CHECK(bar == 100 && left == 0 && right == 30);
    }
    CHECK(past == 33);
    CHECK(command(scene, "{\"op\":\"progress\",\"id\":\"bad\",\"parent\":\"root\",\"maximum\":100,\"value\":{\"expression\":" TRACK(101, 101) "}}") != ARGAND_RESULT_OK);
    /* A key that lies outside the field itself is refused as ever, and so is a name nobody knows. */
    CHECK(command(scene, "{\"op\":\"box\",\"id\":\"bad\",\"parent\":\"root\",\"padding\":{\"left\":{\"expression\":" TRACK(-4, -4) "}}}") != ARGAND_RESULT_OK);
    CHECK(command(scene, "{\"op\":\"progress\",\"id\":\"bad\",\"parent\":\"root\",\"value\":{\"expression\":{\"track\":{\"keys\":["
                         "{\"value\":0,\"easing\":\"springy\"},{\"atUs\":1,\"value\":1}]}}}}") != ARGAND_RESULT_OK);
    argand_scene_destroy(scene);
}

int main(void)
{
    curve();
    colors();
    panels();
    windows();
    scenes();
    if (failures) return 1;
    puts("spring easing: ok");
    return 0;
}
