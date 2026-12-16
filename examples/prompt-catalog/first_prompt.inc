/* The first-prompt surfaces: a stock prompt material
 * (<argand/prompt_material.h>) drawn by a prompt surface over the whole
 * screen, or composited as a layer over the scene beneath it. The scene
 * name picks the material; the cursor scenes replace the material's cursor
 * through the surface's row hook. Included by main.c. */
#include <argand/prompt_material.h>

static uint32_t rgb_of(ArgandRgba c) { return ((uint32_t)c.red << 16) | ((uint32_t)c.green << 8) | c.blue; }
static uint32_t scalar_of(ArgandByteView g)
{
    if (!g.count) return ' ';
    const unsigned char *b = (const unsigned char *)g.data;
    if (b[0] < 0x80) return b[0];
    if ((b[0] & 0xe0) == 0xc0) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    if ((b[0] & 0xf0) == 0xe0) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    return ((b[0] & 7u) << 18) | ((b[1] & 63u) << 12) | ((b[2] & 63u) << 6) | (b[3] & 63u);
}
/* Every formula writes one opaque single-column cell, a space for no glyph. */
static ArgandResult fp_put(ArgandShadeCell *out, ArgandGlyph glyph, ArgandRgba foreground, ArgandRgba background)
{
    static ArgandGlyph written;
    char space[1] = {' '};
    written = glyph.length ? glyph : argand_glyph_utf8((ArgandByteView){space, 1});
    foreground.alpha = background.alpha = 255;
    *out = (ArgandShadeCell){.glyph = {written.utf8, written.length}, .columns = 1,
                             .style = {.foreground = foreground, .background = background}};
    return ARGAND_RESULT_OK;
}
/* The glyph beneath when it is a single-column one. */
static ArgandGlyph fp_below(const ArgandShadeSample *sample)
{
    return sample->below.glyph.count ? argand_glyph_utf8(sample->below.glyph) : (ArgandGlyph){.utf8 = {0}, .length = 0};
}

/* A layer: the surface's rectangle composited over the scene beneath it. */
typedef struct FpLayer { bool on; int32_t x, y, w, h; double fg, bg; bool frame; } FpLayer;
static FpLayer fp_layer;
static bool fp_layer_stars;       /* The layer scene turns stars on over the material. */
static ArgandCellStyle fp_scene_cells[MAX_W * MAX_H];
static ArgandGlyph fp_scene_glyphs[MAX_W * MAX_H];

/* Record the scene beneath the rectangle before the surface paints. */
static ArgandResult fp_record(void *user, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    (void)user;
    (void)out;
    const size_t i = (size_t)sample->position.y * MAX_W + (size_t)sample->position.x;
    fp_scene_cells[i] = sample->below.style;
    fp_scene_glyphs[i] = fp_below(sample);
    *keep = false;
    return ARGAND_RESULT_OK;
}
/* The layer rule: the surface's paper mixes over the scene's background
 * (and its ink) at the background alpha; a surface glyph is drawn over that
 * at the foreground alpha, folding the scene glyph's coverage first. */
static ArgandResult fp_composite(void *user, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    (void)user;
    (void)keep;
    const size_t i = (size_t)sample->position.y * MAX_W + (size_t)sample->position.x;
    const ArgandCellStyle *scene = &fp_scene_cells[i];
    const ArgandGlyph *scene_glyph = &fp_scene_glyphs[i];
    const ArgandRgba paper = sample->below.style.background, ink = sample->below.style.foreground;
    const uint32_t k = scalar_of(sample->below.glyph);
    ArgandRgba bg = argand_rgba_mix(scene->background, paper, fp_layer.bg, NULL);
    ArgandRgba fg = scene_glyph->length ? argand_rgba_mix(scene->foreground, paper, fp_layer.bg, NULL) : scene->foreground;
    if (k == ' ' || !sample->below.glyph.count || !(fp_layer.fg > 0)) return fp_put(out, *scene_glyph, fg, bg);
    const double cover = scene_glyph->length ? argand_glyph_ink((ArgandByteView){scene_glyph->utf8, scene_glyph->length}).coverage : 0;
    bg = argand_rgba_mix(bg, fg, cover, NULL);
    return fp_put(out, fp_below(sample), argand_rgba_mix(bg, ink, fp_layer.fg, NULL), bg);
}

/* The cursor scenes: a bar replaces the material's cursor; blinked off,
 * its cell is cleared. */
static bool fp_appearance;
static ArgandResult fp_row(void *user, ArgandPromptOptions *o)
{
    (void)user;
    if (fp_appearance)
        o->caret = (ArgandCaretOptions){.shape = ARGAND_CARET_GLYPH, .glyph = argand_glyph_text("\xe2\x94\x82"),
                                        .color = RGB(0xa3cabeu), .alpha = 1, .blink_us = 600000, .duty = .5,
                                        .erase_hidden = true};
    return ARGAND_RESULT_OK;
}

/* Mount a material over the whole screen, or over the layer rectangle.
 * Its text is drafted; typed keys follow on the scene clock. */
static ArgandResult first_prompt(Catalog *c, const char *id, const Step *typed, size_t typed_count, ArgandTimeUs until)
{
    ArgandPromptMaterial m;
    if (argand_prompt_material_stock(id, &m) != ARGAND_RESULT_OK) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (fp_layer_stars) { m.stars = true; m.star_density = 200; }
    const int32_t x = fp_layer.on ? fp_layer.x : 0, y = fp_layer.on ? fp_layer.y : 0;
    const uint32_t w = fp_layer.on ? (uint32_t)fp_layer.w : W, h = fp_layer.on ? (uint32_t)fp_layer.h : H;
    ArgandNodeId slot, node, surface;
    ArgandResult r = ARGAND_RESULT_OK;
    if (fp_layer.on) {
        const ArgandShadeViewOptions record = {.shade = fp_record, .context = NULL, .repaint_us = 16000};
        r = place(c, x, y, w, h, &slot);
        if (r == ARGAND_RESULT_OK) r = argand_shade_view_mount(c->tree, slot, plain, &record, &node);
    }
    const ArgandPromptSurfaceOptions options = {.material = m, .editor = c->editor, .keys = &keymap, .row = fp_row};
    if (r == ARGAND_RESULT_OK) r = place(c, x, y, w, h, &slot);
    if (r == ARGAND_RESULT_OK) r = argand_prompt_surface_mount(c->tree, slot, plain, &options, &surface);
    if (r == ARGAND_RESULT_OK) r = argand_prompt_surface_row(c->tree, surface, &c->prompt);
    if (r == ARGAND_RESULT_OK && c->prompt.tree) {
        r = publish(c);
        if (r == ARGAND_RESULT_OK) r = argand_tree_set_focus(c->tree, c->prompt);
    }
    if (r == ARGAND_RESULT_OK && fp_layer.on) {
        const ArgandShadeViewOptions composite = {.shade = fp_composite, .context = NULL, .repaint_us = 16000};
        r = place(c, x, y, w, h, &slot);
        if (r == ARGAND_RESULT_OK) r = argand_shade_view_mount(c->tree, slot, plain, &composite, &node);
        if (r == ARGAND_RESULT_OK && fp_layer.frame && fp_layer.w >= 3 && fp_layer.h >= 3) {
            /* The layer's frame: a rounded box in the foreground at 0.9. */
            const ArgandMixFrameOptions frame = {.glyphs = argand_border_glyphs(ARGAND_BORDER_ROUNDED),
                                                 .ink = {.color = RGB(rgb_of(m.foreground)), .alpha = .9}};
            r = place(c, x, y, w, h, &slot);
            if (r == ARGAND_RESULT_OK) r = argand_mix_frame_mount(c->tree, slot, plain, &frame, &node);
        }
    }
    if (r == ARGAND_RESULT_OK && c->prompt.tree) {
        r = argand_prompt_draft(c->tree, c->prompt, m.text, m.text.count);
        /* The draft emits no weather: drop its records. */
        ArgandInputEffect ignored[64];
        size_t count = 0;
        while (r == ARGAND_RESULT_OK && (r = argand_prompt_input_effects(c->tree, c->prompt, ignored, 64, &count)) == ARGAND_RESULT_OK &&
               count) {}
    }
    else if (r == ARGAND_RESULT_OK) {
        /* Layouts without an input row still hold the document. */
        r = argand_editor_replace_selection(c->editor, m.text);
    }
    return r == ARGAND_RESULT_OK && c->prompt.tree && typed ? type(c, typed, typed_count, until) : r;
}
