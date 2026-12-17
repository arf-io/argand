/* The stage scene background as the example's config names it: each
 * s.<field> sets one member of the SDK's stage background record, and the
 * quantize value picks the SDK's stock colour reduction. */
#include "stage_scene.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The config's value names, in its order. width and height are the
 * screen's and are ignored here; quantize is the colour reduction. */
enum { WIDTH, HEIGHT, PATTERN, FOCUS_MODE, FOCUS_X, FOCUS_Y, PERIOD_MS, SATURATION, BRIGHTNESS, SPEED_FALLOFF,
       SATURATION_FALLOFF, BRIGHTNESS_FALLOFF, CELL_ASPECT, SCALE, ANGLE, PIVOT_X, PIVOT_Y, ROTATION_PERIOD_MS,
       ROTATION_MODE, SWING, PHASE, PIXEL_MODE, SEED, BASE_COLOR, INK_COLOR, PALETTE_COUNT, GRADIENT_WRAP,
       INTERPOLATION, COLOR_MODE, HUE_OFFSET, STARS, STAR_DENSITY, STAR_MIN_MS, STAR_RANGE_MS, STAR_DUTY, STAR_PEAK,
       STAR_GLYPH_COUNT, STAR_COLOR_COUNT, NOVA_CHANCE, NOVA_CYCLE_MS, NOVA_DURATION_MS, NOVA_GLYPH_COUNT,
       RIPPLE_SPEED, RIPPLE_WIDTH, RIPPLE_LIFE_MS, RIPPLE_OPACITY, RIPPLE_RINGS, MOTION, QUANTIZE, ORIGIN_X,
       ORIGIN_Y, WAVE_AMPLITUDE, STAR_ATTACK, REVERSE, VALUE_COUNT };

static const char *const names[VALUE_COUNT] = {
    "width", "height", "pattern", "focusMode", "focusX", "focusY", "periodMs", "saturation", "brightness",
    "speedFalloff", "saturationFalloff", "brightnessFalloff", "cellAspect", "scale", "angle", "pivotX", "pivotY",
    "rotationPeriodMs", "rotationMode", "swing", "phase", "pixelMode", "seed", "baseColor", "inkColor",
    "paletteCount", "gradientWrap", "interpolation", "colorMode", "hueOffset", "stars", "starDensity", "starMinMs",
    "starRangeMs", "starDuty", "starPeak", "starGlyphCount", "starColorCount", "novaChance", "novaCycleMs",
    "novaDurationMs", "novaGlyphCount", "rippleSpeed", "rippleWidth", "rippleLifeMs", "rippleOpacity", "rippleRings",
    "motion", "quantize", "originX", "originY", "waveAmplitude", "starAttack", "reverse"};

static ArgandRgba rgba_of(uint32_t c) { return (ArgandRgba){(uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c, 255}; }

void stage_scene_defaults(StageScene *scene)
{
    memset(scene, 0, sizeof(*scene));
    argand_stage_background_stock("plasma", &scene->background);
    scene->background.impulses = scene->impulses;
    /* The stock lists in the scene's own storage, so a count given alone
     * reads what it always has: the stock palette repeated through the
     * store, and zero past the stock stars and novas. */
    ArgandStageBackground *b = &scene->background;
    for (size_t i = 0; i < 256; ++i) scene->palette[i] = b->pattern.palette[i % b->pattern.palette_count];
    memcpy(scene->star_colors, b->star_colors, b->star_color_count * sizeof *b->star_colors);
    memcpy(scene->star_glyphs, b->star_glyphs, b->star_glyph_count * sizeof *b->star_glyphs);
    memcpy(scene->nova_glyphs, b->nova_glyphs, b->nova_glyph_count * sizeof *b->nova_glyphs);
    b->pattern.palette = scene->palette;
    b->star_colors = scene->star_colors;
    b->star_glyphs = scene->star_glyphs;
    b->nova_glyphs = scene->nova_glyphs;
}

static void set_value(StageScene *scene, int index, int32_t v)
{
    ArgandStageBackground *b = &scene->background;
    ArgandPatternMaterial *p = &b->pattern;
    switch (index) {
    case PATTERN: p->kind = (ArgandPattern)v; break;
    case FOCUS_MODE: p->focus = (ArgandPatternFocus)v; break;
    case FOCUS_X: p->focus_x = v; break;
    case FOCUS_Y: p->focus_y = v; break;
    case PERIOD_MS: p->period_ms = (uint32_t)v; break;
    case SATURATION: p->saturation = v; break;
    case BRIGHTNESS: p->brightness = v; break;
    case SPEED_FALLOFF: p->speed_falloff = v; break;
    case SATURATION_FALLOFF: p->saturation_falloff = v; break;
    case BRIGHTNESS_FALLOFF: p->brightness_falloff = v; break;
    case CELL_ASPECT: p->aspect = v; break;
    case SCALE: p->scale = v; break;
    case ANGLE: p->angle = v; break;
    case PIVOT_X: p->pivot_x = v; break;
    case PIVOT_Y: p->pivot_y = v; break;
    case ROTATION_PERIOD_MS: p->rotation_period_ms = (uint32_t)v; break;
    case ROTATION_MODE: p->rotation = (ArgandPatternTurn)v; break;
    case SWING: p->swing = v; break;
    case PHASE: p->phase = v; break;
    case PIXEL_MODE: b->grid = (ArgandGlyphStyle)v; break;
    case SEED: b->seed = (uint32_t)v; break;
    case BASE_COLOR: p->base = rgba_of((uint32_t)v); break;
    case INK_COLOR: b->ink = rgba_of((uint32_t)v); break;
    case PALETTE_COUNT: p->palette_count = (uint32_t)v; break;
    case GRADIENT_WRAP: p->wrap = (ArgandPatternWrap)v; break;
    case INTERPOLATION: p->smooth = v != 0; break;
    case COLOR_MODE: p->color = (ArgandPatternColor)v; break;
    case HUE_OFFSET: p->hue_offset = v; break;
    case STARS: b->stars = v != 0; break;
    case STAR_DENSITY: b->star_density = v; break;
    case STAR_MIN_MS: b->star_min_ms = v; break;
    case STAR_RANGE_MS: b->star_range_ms = v; break;
    case STAR_DUTY: b->star_duty = v; break;
    case STAR_PEAK: b->star_peak = v; break;
    case STAR_GLYPH_COUNT: b->star_glyph_count = (uint32_t)v; break;
    case STAR_COLOR_COUNT: b->star_color_count = (uint32_t)v; break;
    case NOVA_CHANCE: b->nova_chance = v; break;
    case NOVA_CYCLE_MS: b->nova_cycle_ms = v; break;
    case NOVA_DURATION_MS: b->nova_duration_ms = v; break;
    case NOVA_GLYPH_COUNT: b->nova_glyph_count = (uint32_t)v; break;
    case RIPPLE_SPEED: b->ripple_speed = v; break;
    case RIPPLE_WIDTH: b->ripple_width = v; break;
    case RIPPLE_LIFE_MS: b->ripple_life_ms = v; break;
    case RIPPLE_OPACITY: b->ripple_opacity = v; break;
    case RIPPLE_RINGS: b->ripple_rings = v; break;
    case MOTION: p->motion = v != 0; break;
    case QUANTIZE: scene->quantize = v; break;
    case ORIGIN_X: p->origin_x = v; break;
    case ORIGIN_Y: p->origin_y = v; break;
    case WAVE_AMPLITUDE: p->wave_amplitude = v; break;
    case STAR_ATTACK: b->star_attack = v; break;
    case REVERSE: p->reverse = v != 0; break;
    default: break;   /* width and height */
    }
}

static size_t list(const char *value, uint32_t *out, size_t limit)
{
    size_t n = 0;
    for (const char *p = value; *p && n < limit;) {
        char *end;
        out[n++] = (uint32_t)strtoul(p, &end, 10);
        p = *end == ',' ? end + 1 : end;
        if (end == p && *p) break;
    }
    return n;
}

static size_t colors(const char *value, ArgandRgba *out, size_t limit)
{
    uint32_t packed[256];
    if (limit > 256) limit = 256;
    const size_t n = list(value, packed, limit);
    for (size_t i = 0; i < n; ++i) out[i] = rgba_of(packed[i]);
    return n;
}

int stage_scene_field(StageScene *scene, const char *name, size_t length, const char *value)
{
    ArgandStageBackground *b = &scene->background;
#define NAMED(word) (length == sizeof(word) - 1 && !strncmp(name, word, length))
#define OWN(member, store, parse) (b->member = scene->store, parse(value, scene->store, sizeof scene->store / sizeof *scene->store) > 0)
    if (NAMED("palette")) return OWN(pattern.palette, palette, colors);
    if (NAMED("starPalette")) return OWN(star_colors, star_colors, colors);
    if (NAMED("glyphs")) return OWN(star_glyphs, star_glyphs, list);
    if (NAMED("novaGlyphs")) return OWN(nova_glyphs, nova_glyphs, list);
#undef OWN
    if (NAMED("events")) {
        b->impulse_count = 0;
        for (const char *p = value; *p && b->impulse_count < ARGAND_STAGE_IMPULSES;) {
            double x, y;
            long long at, strength, kind, id;
            int used = 0;
            if (sscanf(p, "%lf:%lf:%lld:%lld:%lld:%lld%n", &x, &y, &at, &strength, &kind, &id, &used) != 6) return 0;
            scene->impulses[b->impulse_count++] = (ArgandStageImpulse){
                .x = (int32_t)floor(x * 256 + .5), .y = (int32_t)floor(y * 256 + .5), .at_ms = (uint64_t)at,
                .strength = (int32_t)strength, .kind = kind ? ARGAND_STAGE_NOVA : ARGAND_STAGE_RIPPLE, .id = (uint32_t)id};
            p += used;
            if (*p == ';') ++p;
        }
        return 1;
    }
#undef NAMED
    for (int i = 0; i < VALUE_COUNT; ++i)
        if (length == strlen(names[i]) && !strncmp(name, names[i], length)) {
            set_value(scene, i, (int32_t)strtol(value, NULL, 10));
            return 1;
        }
    return 0;
}

ArgandResult stage_scene_layers(StageScene *scene)
{
    /* A count reads no further than the scene's storage. */
    const ArgandStageBackground *b = &scene->background;
#define FITS(count, store) (b->count <= sizeof scene->store / sizeof *scene->store)
    if (!FITS(pattern.palette_count, palette) || !FITS(star_color_count, star_colors) || !FITS(star_glyph_count, star_glyphs) ||
        !FITS(nova_glyph_count, nova_glyphs))
        return ARGAND_RESULT_INVALID_ARGUMENT;
#undef FITS
    ArgandResult result = argand_stage_create(NULL, &scene->background, &scene->stage);
    return result == ARGAND_RESULT_OK ? argand_stage_layers(scene->stage, scene->layers) : result;
}

ArgandResult stage_scene_quantize(ArgandTree *tree, StageScene *scene)
{
    static const char *const reductions[] = {"ansi16", "xterm256"};
    if (!scene->quantize) return argand_tree_set_post_process(tree, NULL, NULL);
    if (scene->quantize != 1 && scene->quantize != 2) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = argand_color_reduction(reductions[scene->quantize - 1], &scene->reduction);
    return result == ARGAND_RESULT_OK ? argand_tree_set_post_process(tree, argand_color_reduction_frame, &scene->reduction) : result;
}
