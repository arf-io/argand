#include "kit.h"

#include <argand/blend.h>
#include <argand/page_palette.h>

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* ---- stories --------------------------------------------------------- */

/* The stories are the SDK's page palettes (<argand/page_palette.h>), role for role. */
static ArgandKitStory stories[ARGAND_KIT_STORY_COUNT];
/* The same, as the programs' own words are drawn in them: the two quiet weights of type are raised until they can be
 * read on a panel (argand_kit_now). A document is given the palette as it is (argand_kit_story). */
static ArgandKitStory shown[ARGAND_KIT_STORY_COUNT];
static bool stories_ready;

double argand_kit_contrast(ArgandRgba a, ArgandRgba b)
{
    double light[2];
    const ArgandRgba c[2] = {a, b};
    for (int i = 0; i < 2; ++i) {
        const uint8_t v[3] = {c[i].red, c[i].green, c[i].blue};
        double l[3];
        for (int k = 0; k < 3; ++k) l[k] = v[k] <= 10 ? v[k] / 255.0 / 12.92 : pow((v[k] / 255.0 + 0.055) / 1.055, 2.4);
        light[i] = 0.2126 * l[0] + 0.7152 * l[1] + 0.0722 * l[2] + 0.05;
    }
    return light[0] > light[1] ? light[0] / light[1] : light[1] / light[0];
}

/* ink, moved toward `toward` only as far as it takes to stand at `least` to 1 on the ground. */
static ArgandRgba legible(ArgandRgba ink, ArgandRgba toward, ArgandRgba ground, double least)
{
    for (int i = 0; i < 64; ++i) {
        const ArgandRgba c = argand_kit_mix(ink, toward, i / 64.0);
        if (argand_kit_contrast(c, ground) >= least) return c;
    }
    return toward;
}

static ArgandKitStory of_palette(const ArgandPagePalette *p)
{
    const ArgandRgba *r = p->roles;
    int lead = ARGAND_PAGE_A;
    for (int k = ARGAND_PAGE_A; k <= ARGAND_PAGE_E; ++k)
        if (argand_kit_contrast(r[k], r[ARGAND_PAGE_INK]) > argand_kit_contrast(r[lead], r[ARGAND_PAGE_INK])) lead = k;
    return (ArgandKitStory){p->title, p->subtitle, r[ARGAND_PAGE_INK], r[ARGAND_PAGE_DEEP], r[ARGAND_PAGE_RAISED], r[ARGAND_PAGE_LINE],
                            r[ARGAND_PAGE_FAINT], r[ARGAND_PAGE_DIM], r[ARGAND_PAGE_TEXT], r[ARGAND_PAGE_BRIGHT],
                            r[ARGAND_PAGE_A], r[ARGAND_PAGE_B], r[ARGAND_PAGE_C], r[ARGAND_PAGE_D], r[ARGAND_PAGE_E],
                            r[ARGAND_PAGE_GOOD], r[ARGAND_PAGE_WARN], r[ARGAND_PAGE_BAD], r[lead]};
}

static ArgandKitStory readable(ArgandKitStory story)
{
    /* In the SDK's palettes these four are as they were. In sixteen colours of anybody's own the text may be as dark as
     * its ground, or the grounds far from each other, and what is written there is how they are changed back. */
    const ArgandRgba black = {0, 0, 0, 255}, white = {255, 255, 255, 255};
    const ArgandRgba far = argand_kit_contrast(story.raised, white) > argand_kit_contrast(story.raised, black) ? white : black;
    story.bright = legible(story.bright, far, story.raised, ARGAND_KIT_DIM_CONTRAST);
    story.text = legible(story.text, story.bright, story.raised, ARGAND_KIT_DIM_CONTRAST);
    story.ink = legible(story.ink, story.raised, story.text, ARGAND_KIT_FAINT_CONTRAST);
    story.deep = legible(story.deep, story.raised, story.text, ARGAND_KIT_FAINT_CONTRAST);
    story.faint = legible(story.faint, story.text, story.raised, ARGAND_KIT_FAINT_CONTRAST);
    story.dim = legible(story.dim, story.text, story.raised, ARGAND_KIT_DIM_CONTRAST);
    return story;
}

static void load_stories(void)
{
    if (stories_ready) return;
    for (int i = 0; i < ARGAND_KIT_STORY_COUNT; ++i) {
        ArgandPagePalette p;
        if (argand_page_palette_get((size_t)i, &p) != ARGAND_RESULT_OK && argand_page_palette_get(0, &p) != ARGAND_RESULT_OK) continue;
        stories[i] = of_palette(&p);
        shown[i] = readable(stories[i]);
    }
    stories_ready = true;
}

static struct {
    int index;                  /* what argand_kit_story_index says */
    int others;                 /* how many palettes of other kinds have been shown (argand_kit_story_show) */
    ArgandKitStory from, to;
    ArgandTimeUs start;
    bool fading;
    ArgandKitStory blend;
    bool ready;
    char title[2][48], subtitle[2][80];     /* the names of the last two of them, which may be gone */
} live;

const ArgandKitStory *argand_kit_story(int index)
{
    load_stories();
    if (index < 0) index = 0;
    return &stories[index % ARGAND_KIT_STORY_COUNT];
}

static void blend_story(double t)
{
    const ArgandKitStory *a = &live.from, *b = &live.to;
    ArgandKitStory *o = &live.blend;
    o->name = t < 0.5 ? a->name : b->name;
    o->subtitle = t < 0.5 ? a->subtitle : b->subtitle;
#define MIX(field) o->field = argand_kit_mix(a->field, b->field, t)
    MIX(ink); MIX(deep); MIX(raised); MIX(line); MIX(faint); MIX(dim); MIX(text); MIX(bright);
    MIX(a); MIX(b); MIX(c); MIX(d); MIX(e); MIX(good); MIX(warn); MIX(bad); MIX(lead);
#undef MIX
}

const ArgandKitStory *argand_kit_now(void)
{
    load_stories();
    /* Until a program says another one: the colours of Argand. */
    if (!live.ready) { live.blend = live.from = live.to = shown[ARGAND_KIT_STORY_DESERT]; live.index = ARGAND_KIT_STORY_DESERT; live.ready = true; }
    return &live.blend;
}

ArgandPagePalette argand_kit_story_page(void)
{
    const ArgandKitStory *s = argand_kit_now();
    return (ArgandPagePalette){.name = "story", .roles = {
        [ARGAND_PAGE_INK] = s->ink, [ARGAND_PAGE_DEEP] = s->deep, [ARGAND_PAGE_RAISED] = s->raised, [ARGAND_PAGE_LINE] = s->line,
        [ARGAND_PAGE_FAINT] = s->faint, [ARGAND_PAGE_DIM] = s->dim, [ARGAND_PAGE_TEXT] = s->text, [ARGAND_PAGE_BRIGHT] = s->bright,
        [ARGAND_PAGE_A] = s->a, [ARGAND_PAGE_B] = s->b, [ARGAND_PAGE_C] = s->c, [ARGAND_PAGE_D] = s->d, [ARGAND_PAGE_E] = s->e,
        [ARGAND_PAGE_GOOD] = s->good, [ARGAND_PAGE_WARN] = s->warn, [ARGAND_PAGE_BAD] = s->bad}};
}

bool argand_kit_story_fading(void) { return live.fading; }
int argand_kit_story_index(void) { (void)argand_kit_now(); return live.index; }

static void turn_to(ArgandKitStory story, int index, ArgandTimeUs now)
{
    live.index = index;
    if (!live.ready) { live.blend = live.from = live.to = story; live.ready = true; return; }
    live.from = live.blend;
    live.to = story;
    live.start = now;
    live.fading = true;
}

void argand_kit_story_set(int index, ArgandTimeUs now)
{
    load_stories();
    index = ((index % ARGAND_KIT_STORY_COUNT) + ARGAND_KIT_STORY_COUNT) % ARGAND_KIT_STORY_COUNT;
    if (!live.ready || index != live.index) turn_to(shown[index], index, now);
}

void argand_kit_story_show(const ArgandPagePalette *palette, ArgandTimeUs now)
{
    load_stories();
    ArgandKitStory story = readable(of_palette(palette));
    const int k = live.others % 2;
    (void)snprintf(live.title[k], sizeof live.title[k], "%s", palette->title ? palette->title : "");
    (void)snprintf(live.subtitle[k], sizeof live.subtitle[k], "%s", palette->subtitle ? palette->subtitle : "");
    story.name = live.title[k];
    story.subtitle = live.subtitle[k];
    if (live.ready && live.index >= ARGAND_KIT_STORY_COUNT && !memcmp(&story.ink, &live.to.ink, sizeof story - offsetof(ArgandKitStory, ink))) { live.to.name = story.name; return; }
    ++live.others;
    turn_to(story, ARGAND_KIT_STORY_COUNT + live.others, now);
}

void argand_kit_story_tick(ArgandTimeUs now)
{
    if (!live.ready) (void)argand_kit_now();
    if (!live.fading) return;
    double t = (double)(now - live.start) / 900000.0;
    if (t >= 1.0) { t = 1.0; live.fading = false; }
    blend_story(argand_kit_smooth(t));
    if (!live.fading) live.from = live.to;
}

/* ---- OKLab ----------------------------------------------------------- */

static float decode_lut[256];
static bool lut_ready;

static void prepare(void)
{
    for (int i = 0; i < 256; ++i) {
        const float c = (float)i / 255.0f;
        decode_lut[i] = c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
    }
    lut_ready = true;
}

static uint8_t encode(float v)
{
    if (v <= 0.0f) return 0;
    if (v >= 1.0f) return 255;
    const float c = v <= 0.0031308f ? v * 12.92f : 1.055f * powf(v, 1.0f / 2.4f) - 0.055f;
    return (uint8_t)(c * 255.0f + 0.5f);
}

static void to_lab(ArgandRgba color, float lab[3])
{
    if (!lut_ready) prepare();
    const float r = decode_lut[color.red], g = decode_lut[color.green], b = decode_lut[color.blue];
    const float l = cbrtf(0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b);
    const float m = cbrtf(0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b);
    const float s = cbrtf(0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);
    lab[0] = 0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s;
    lab[1] = 1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s;
    lab[2] = 0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s;
}

static ArgandRgba from_lab(const float lab[3], uint8_t alpha)
{
    const float l_ = lab[0] + 0.3963377774f * lab[1] + 0.2158037573f * lab[2];
    const float m_ = lab[0] - 0.1055613458f * lab[1] - 0.0638541728f * lab[2];
    const float s_ = lab[0] - 0.0894841775f * lab[1] - 1.2914855480f * lab[2];
    const float l = l_ * l_ * l_, m = m_ * m_ * m_, s = s_ * s_ * s_;
    return (ArgandRgba){
        encode(4.0767416621f * l - 3.3077115913f * m + 0.2309699292f * s),
        encode(-1.2684380046f * l + 2.6097574011f * m - 0.3413193965f * s),
        encode(-0.0041960863f * l - 0.7034186147f * m + 1.7076147010f * s),
        alpha};
}

ArgandRgba argand_kit_mix(ArgandRgba from, ArgandRgba to, double t)
{
    if (t <= 0.0) return from;
    if (t >= 1.0) return to;
    float a[3], b[3], o[3];
    to_lab(from, a);
    to_lab(to, b);
    const float f = (float)t;
    for (int i = 0; i < 3; ++i) o[i] = a[i] + (b[i] - a[i]) * f;
    return from_lab(o, (uint8_t)((double)from.alpha + ((double)to.alpha - (double)from.alpha) * t + 0.5));
}

ArgandRgba argand_kit_oklch(double lightness, double chroma, double hue_degrees)
{
    const double h = hue_degrees * 3.14159265358979323846 / 180.0;
    const float lab[3] = {(float)lightness, (float)(chroma * cos(h)), (float)(chroma * sin(h))};
    return from_lab(lab, 255);
}

void argand_kit_hues(const ArgandKitStory *story, double *first, double *range)
{
    /* Each accent pulls the middle its way, the colourful the most. Accents all round the wheel cancel out, and what is
     * left of the pull says how far apart they are. */
    const ArgandRgba accents[] = {story->a, story->b, story->c, story->d, story->e};
    double x = 0.0, y = 0.0, all = 0.0;
    for (size_t i = 0; i < sizeof accents / sizeof *accents; ++i) {
        float lab[3];
        to_lab(accents[i], lab);
        x += (double)lab[1]; y += (double)lab[2];
        all += hypot((double)lab[1], (double)lab[2]);
    }
    const double together = all > 1e-6 ? hypot(x, y) / all : 0.0;
    *range = floor(60.0 + 220.0 * (1.0 - together) + 0.5);
    *first = floor(atan2(y, x) * 180.0 / 3.14159265358979323846 - *range / 2.0 + 0.5);
}

ArgandRgba argand_kit_shift(ArgandRgba color, double lightness_delta)
{
    float lab[3];
    to_lab(color, lab);
    lab[0] += (float)lightness_delta;
    if (lab[0] < 0.0f) lab[0] = 0.0f;
    if (lab[0] > 1.0f) lab[0] = 1.0f;
    return from_lab(lab, color.alpha);
}

ArgandRgba argand_kit_alpha(ArgandRgba color, double alpha)
{
    alpha = argand_kit_clamp(alpha, 0.0, 1.0);
    color.alpha = (uint8_t)((double)color.alpha * alpha + 0.5);
    return color;
}

ArgandRgba argand_kit_ramp(const ArgandKitStory *story, double t)
{
    const ArgandRgba stops[5] = {story->a, story->b, story->c, story->d, story->e};
    t -= floor(t);
    const double scaled = t * 5.0;
    const int i = (int)scaled % 5;
    return argand_kit_mix(stops[i], stops[(i + 1) % 5], scaled - floor(scaled));
}

ArgandRgba argand_kit_flatten(ArgandRgba below, ArgandRgba above)
{
    /* An opaque color covers what is below it and a transparent one leaves it as it is: the compositor's own
     * answer in both cases, given without its linear-light arithmetic. The page flattens two colors of every
     * cell in every frame, nearly all of them opaque. The GTK host's flatten takes the same two shortcuts. */
    if (above.alpha == 255) return above;
    if (above.alpha == 0) return below;
    ArgandRgba color = below;
    (void)argand_rgba_composite(below, above, NULL, &color);
    return color;
}

ArgandRgba argand_kit_over(ArgandRgba below, ArgandRgba above)
{
    if (above.alpha == 255) return above;
    if (above.alpha == 0) return below;
    const int a = above.alpha;
    return (ArgandRgba){
        (uint8_t)((below.red * (255 - a) + above.red * a + 127) / 255),
        (uint8_t)((below.green * (255 - a) + above.green * a + 127) / 255),
        (uint8_t)((below.blue * (255 - a) + above.blue * a + 127) / 255),
        (uint8_t)(below.alpha + (255 - below.alpha) * a / 255)};
}

/* ---- small math ------------------------------------------------------ */

double argand_kit_clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
double argand_kit_smooth(double t) { t = argand_kit_clamp(t, 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }

uint32_t argand_kit_hash(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}

static double lattice(int x, int y, int z)
{
    return (double)(argand_kit_hash((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u) & 0xffff) / 65535.0;
}

double argand_kit_noise(double x, double y, double t)
{
    const double fx = floor(x), fy = floor(y), ft = floor(t);
    const int ix = (int)fx, iy = (int)fy, it = (int)ft;
    const double ux = argand_kit_smooth(x - fx), uy = argand_kit_smooth(y - fy), ut = argand_kit_smooth(t - ft);
    double plane[2];
    for (int k = 0; k < 2; ++k) {
        const double a = lattice(ix, iy, it + k), b = lattice(ix + 1, iy, it + k);
        const double c = lattice(ix, iy + 1, it + k), d = lattice(ix + 1, iy + 1, it + k);
        plane[k] = a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy;
    }
    return plane[0] + (plane[1] - plane[0]) * ut;
}

/* ---- springs --------------------------------------------------------- */

void argand_kit_spring_set(ArgandKitSpring *spring, double value, double response_seconds, ArgandTimeUs now)
{
    spring->response = response_seconds > 0.0 ? response_seconds : 0.12;
    const ArgandSpringTuning tuning = {(uint64_t)(spring->response * 1e6), 0.0005, 0.005};
    spring->live = argand_spring_init(&spring->spring, tuning, value, 0.0, value, now) == ARGAND_OK;
}

void argand_kit_spring_to(ArgandKitSpring *spring, double target, ArgandTimeUs now)
{
    if (!spring->live) { argand_kit_spring_set(spring, target, spring->response, now); return; }
    if (spring->spring.target == target) return;
    if (now < spring->spring.start_us) now = spring->spring.start_us;
    if (argand_spring_retarget(&spring->spring, now, target, ARGAND_RETARGET_KEEP_VELOCITY) != ARGAND_OK)
        argand_kit_spring_set(spring, target, spring->response, now);
}

double argand_kit_spring_at(const ArgandKitSpring *spring, ArgandTimeUs now)
{
    if (!spring->live) return 0.0;
    ArgandSpringSample sample;
    if (argand_spring_sample(&spring->spring, now, argand_kit_app_reduced(), &sample) != ARGAND_OK) return spring->spring.target;
    return sample.value;
}

bool argand_kit_spring_moving(const ArgandKitSpring *spring, ArgandTimeUs now)
{
    if (!spring->live) return false;
    ArgandSpringSample sample;
    if (argand_spring_sample(&spring->spring, now, argand_kit_app_reduced(), &sample) != ARGAND_OK) return false;
    return sample.phase != ARGAND_FINISHED;
}
