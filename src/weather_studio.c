/* Studio ripples: pearl-bloom, an integer ripple train around a core glyph
 * that swells and fades through a glyph ramp; the same train is
 * pressure-shell's plane and silk-tide's field. */
#include "weather_internal.h"

WeatherStudio argand_weather_studio_defaults_(void)
{
    return (WeatherStudio){.seed=2030,.duration_ms=3600,.speed=2560,.width=384,.opacity=280,.rings=2,.aspect=2000,
                           .strength=850,.wave_scale=6144,.palette_count=5,
                           .palette={0x28304f,0x785c89,0x367876,0xae7357,0x504565}};
}

static uint32_t smooth(uint32_t p)
{
    if (p > 1000) p = 1000;
    return (uint32_t)((uint64_t)p*p*(3000-2*p)/1000000);
}

static uint64_t distance_q8(int64_t x, int64_t y)
{
    uint64_t v = (uint64_t)(x*x+y*y), root = 0, bit = (uint64_t)1 << 62;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= root+bit) {
            v -= root+bit;
            root = (root >> 1)+bit;
        } else root >>= 1;
        bit >>= 2;
    }
    return root;
}

/* Integer channel mix by thousandths, truncating toward zero. */
static uint32_t mix(uint32_t a, uint32_t b, uint32_t p)
{
    uint32_t out = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        const int aa = (a >> shift) & 255, bb = (b >> shift) & 255;
        out |= (uint32_t)(aa+(bb-aa)*(int)p/1000) << shift;
    }
    return out;
}

static uint32_t ring(const WeatherStudio *b, uint64_t age, int64_t x, int64_t y)
{
    if (age >= b->duration_ms) return 0;
    y = y*b->aspect/1000;
    const uint64_t distance = distance_q8(x,y), radius = age*b->speed/1000;
    const uint32_t fade = smooth(1000-(uint32_t)(age*1000/b->duration_ms));
    uint32_t peak = 0;
    for (uint32_t k = 0; k < b->rings; ++k) {
        const uint64_t offset = (uint64_t)k*b->width*4;
        if (radius < offset) continue;
        const uint64_t r = radius-offset, delta = distance > r ? distance-r : r-distance;
        if (delta >= b->width) continue;
        uint32_t a = smooth(1000-(uint32_t)(delta*1000/b->width));
        a = a*fade/1000;
        a = a*b->strength/1000;
        a = a*b->opacity/1000;
        a = a*1000/(1000+k*420);
        if (a > peak) peak = a;
    }
    return peak;
}

static uint32_t ring_color(const WeatherStudio *b, int64_t x, int64_t y)
{
    const uint64_t distance = distance_q8(x,y*b->aspect/1000);
    const uint32_t phase = (uint32_t)((b->seed%1024+distance*1024/b->wave_scale)%1024), p = phase*b->palette_count;
    const uint32_t index = p/1024, f = smooth((p%1024)*1000/1024);
    return mix(b->palette[index],b->palette[(index+1)%b->palette_count],f);
}

static uint32_t sample(const WeatherStudio *b, uint64_t age, int64_t x, int64_t y)
{
    const uint32_t opacity = ring(b,age,x,y);
    return opacity ? mix(0,ring_color(b,x,y),opacity) : 0;
}

/* One tile cell: an upper half block over the two half-cell samples. */
static ArgandDrawnCell tile_cell(const WeatherStudio *b, uint64_t age, int x, int y)
{
    const int64_t dx = (int64_t)(x-WEATHER_TILE_COLUMNS/2)*256, dy = (int64_t)(y-WEATHER_TILE_ROWS/2)*256;
    return (ArgandDrawnCell){.scalar=0x2580,.foreground=weather_rgb(sample(b,age,dx,dy-64)),.background=weather_rgb(sample(b,age,dx,dy+64))};
}

static uint32_t packed(ArgandRgba c) { return ((uint32_t)c.red << 16)|((uint32_t)c.green << 8)|c.blue; }

typedef struct Bloom {
    const WeatherStudio *studio;
    uint64_t age;
    uint32_t core_glyph, core_color, envelope;
} Bloom;

/* Every tile cell is replaced, so it is set directly in row order. */
static ArgandResult bloom_tile(const Bloom *b, ArgandCellLayer *tile)
{
    const ArgandCellSize size = argand_cell_layer_size(tile);
    for (int y = 0; y < WEATHER_TILE_ROWS && y < (int)size.rows; ++y)
        for (int x = 0; x < WEATHER_TILE_COLUMNS && x < (int)size.columns; ++x) {
            ArgandDrawnCell cell = tile_cell(b->studio,b->age,x,y);
            if (b->core_glyph && x == WEATHER_TILE_COLUMNS/2 && y == WEATHER_TILE_ROWS/2) {
                const uint32_t bg = mix(packed(cell.background),packed(cell.foreground),500);
                cell = (ArgandDrawnCell){.scalar=b->core_glyph,.foreground=weather_rgb(mix(bg,b->core_color,b->envelope)),.background=weather_rgb(bg)};
            }
            const ArgandResult status = argand_cell_layer_set(tile,(ArgandCellPoint){x,y},cell);
            if (status != ARGAND_RESULT_OK) return status;
        }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_weather_studio_tile_(const WeatherStudio *studio, uint64_t age_ms, ArgandCellLayer *tile)
{
    Bloom bloom = {studio,age_ms,0,0,0};
    return bloom_tile(&bloom,tile);
}

ArgandResult argand_weather_studio_paint_(const WeatherScene *scene, int profile, ArgandCellLayer *screen)
{
    (void)profile;
    double anchor[2];
    if (!argand_weather_anchor_(scene,anchor)) return ARGAND_RESULT_OK;
    WeatherStudio b = argand_weather_studio_defaults_();
    b.seed = scene->seeded ? scene->seed : 1;
    b.duration_ms = 3600;
    b.speed = 2304;
    b.opacity = 700;
    b.rings = 3;
    b.strength = 1000;
    const ArgandWeatherOptions *o = scene->options;
    if (o->set & ARGAND_WEATHER_SET_DURATION) b.duration_ms = (uint32_t)o->duration_ms;
    if (o->set & ARGAND_WEATHER_SET_SPEED) b.speed = (uint32_t)floor(o->speed*256+.5);
    if (o->set & ARGAND_WEATHER_SET_OPACITY) b.opacity = (uint32_t)floor(o->opacity*1000+.5);
    if (o->set & ARGAND_WEATHER_SET_RINGS) b.rings = o->rings;
    if (o->set & ARGAND_WEATHER_SET_STRENGTH) b.strength = (uint32_t)floor(o->strength*1000+.5);
    static const uint32_t glyphs[5] = {0xb7,0x2219,'*',0x2726,0x2727};
    static const uint32_t stars[6] = {0xb6a4c4,0x9fb9b0,0xc7bca7,0x9cacca,0xc6a0aa,0xadbdbb};
    const uint64_t age = scene->now/1000;
    if (age >= b.duration_ms) return ARGAND_RESULT_OK;
    const uint32_t phase = (uint32_t)(age*1000/b.duration_ms);
    const uint32_t envelope = smooth(phase < 240 ? phase*1000/240 : (1000-phase)*1000/760);
    Bloom bloom = {&b,age,glyphs[envelope*(5-1)/1000],stars[b.seed%6],envelope};
    ArgandCellLayer *tile = NULL;
    ArgandResult r = argand_weather_tile_create_(&tile);
    if (r == ARGAND_RESULT_OK) r = bloom_tile(&bloom,tile);
    if (r == ARGAND_RESULT_OK) r = argand_weather_tile_composite_(screen,tile,anchor[0],anchor[1],1);
    argand_cell_layer_destroy(tile);
    return r;
}
