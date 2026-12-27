/* Letters that leave their place: the orders, paths, lights, sparks and
 * extras of <argand/text_path.h>, as functions of the seed and the time. */
#include "allocator.h"
#include "animation_internal.h"
#include "heap_internal.h"
#include "seed_internal.h"
#include "text_effect_internal.h"

#include <argand/mix.h>

#include <math.h>
#include <string.h>
#include "argand_math.h"

#define MOST_POINTS 16
#define MOST_LEGS 16
#define MOST_REPEATS 64
#define MOST_GLYPHS 256
#define MOST_COLORS 16
#define MOST_RINGS 64
#define MOST_LIGHTS 16
#define MOST_SPARKS 16
#define MOST_EXTRAS 16
#define MOST_COPIES 1024
#define LARGEST 1e6
#define TURN 6.28318530717958647692
#define LAST_US 18446744073709549568.0 /* The largest time a double holds. */

/* What a chance is for; legs, repeats and points are counted above it. */
enum { SALT_CYCLE = 1, SALT_ROWS, SALT_RANDOM, SALT_SPREAD, SALT_FLASH, SALT_LIGHT, SALT_SPARK, SALT_COPY, SALT_POINT = 64 };

static double smaller(double a, double b) { return a < b ? a : b; }
static double larger(double a, double b) { return a > b ? a : b; }
static double clamped(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static bool finite_in(double v, double low, double high) { return isfinite(v) && v >= low && v <= high; }
static bool number(double v) { return finite_in(v,-LARGEST,LARGEST); }
static bool size(double v) { return finite_in(v,0,LARGEST); }
static bool share(double v) { return finite_in(v,0,1); }
static bool point_ok(ArgandPoint p) { return number(p.x) && number(p.y); }

/* ---- what is refused ---- */

static bool views_ok(const ArgandByteView *views, size_t count)
{
    if (count > MOST_GLYPHS || (count && !views)) return false;
    for (size_t i = 0; i < count; ++i) if (views[i].count && !views[i].data) return false;
    return true;
}

static bool colors_ok(const ArgandRgba *colors, size_t count) { return count <= MOST_COLORS && (!count || colors); }

static bool waypoint_ok(const ArgandTextWaypoint *p)
{
    return p->across >= ARGAND_TEXT_PLACE_HOME && p->across <= ARGAND_TEXT_PLACE_OTHER_ROW &&
        p->down >= ARGAND_TEXT_PLACE_HOME && p->down <= ARGAND_TEXT_PLACE_OTHER_ROW &&
        point_ok(p->share) && point_ok(p->offset) && point_ok(p->scatter) && point_ok(p->stray) &&
        size(p->radius) && number(p->angle_degrees) && number(p->angle_scatter_degrees);
}

static bool leg_ok(const ArgandTextLeg *leg)
{
    if (leg->count > MOST_POINTS || (leg->count && !leg->points)) return false;
    for (size_t i = 0; i < leg->count; ++i) if (!waypoint_ok(&leg->points[i])) return false;
    return leg->way >= ARGAND_TEXT_WAY_STRAIGHT && leg->way <= ARGAND_TEXT_WAY_AROUND &&
        number(leg->turns) && number(leg->turns_step) && size(leg->speed) && argand_easing_valid(leg->easing) &&
        leg->repeat <= MOST_REPEATS && views_ok(leg->glyphs,leg->glyph_count) &&
        colors_ok(leg->colors,leg->color_count) && share(leg->dim);
}

static bool path_ok(const ArgandTextPath *path)
{
    if (!waypoint_ok(&path->start) || path->count > MOST_LEGS || (path->count && !path->legs) ||
        path->group < ARGAND_TEXT_GROUP_LETTER || path->group > ARGAND_TEXT_GROUP_ALL ||
        path->rings > MOST_RINGS || !share(path->fade)) return false;
    for (size_t i = 0; i < path->count; ++i) if (!leg_ok(&path->legs[i])) return false;
    return true;
}

static bool lit(const ArgandTextLight *light) { return light->count || light->flash_every_us; }

static ArgandTimeUs flash_length(const ArgandTextLight *light) { return light->flash_us ? light->flash_us : 120000; }

bool argand_text_path_valid_(const ArgandTextEffect *effect)
{
    const ArgandTextLight *light = &effect->light;
    const ArgandTextSparks *sparks = &effect->sparks;
    if (!point_ok(effect->order_from) || !path_ok(&effect->path) ||
        light->count > MOST_LIGHTS || !size(light->radius) || !share(light->soft) || !share(light->rest) ||
        (light->flash_every_us && flash_length(light) > light->flash_every_us) ||
        sparks->count > MOST_SPARKS || !size(sparks->speed) || !number(sparks->spread_degrees) || !number(sparks->gravity) ||
        !views_ok(sparks->glyphs,sparks->glyph_count) || !colors_ok(sparks->colors,sparks->color_count) ||
        effect->extra_count > MOST_EXTRAS || (effect->extra_count && !effect->extras)) return false;
    for (size_t i = 0; i < effect->extra_count; ++i) {
        const ArgandTextExtra *extra = &effect->extras[i];
        if (!extra->glyph_count || !views_ok(extra->glyphs,extra->glyph_count) || extra->count > MOST_COPIES ||
            !path_ok(&extra->path) || !point_ok(extra->offset) || !colors_ok(extra->colors,extra->color_count) ||
            !share(extra->dim)) return false;
    }
    return true;
}

/* An empty one is the letter itself, where that is possible. */
static ArgandResult glyphs_ok(const ArgandByteView *glyphs, size_t count, ArgandWidthPolicy width, bool narrow, bool empty)
{
    for (size_t i = 0; i < count; ++i) {
        if (!glyphs[i].count && empty) continue;
        uint8_t columns;
        const ArgandResult result = argand_text_effect_glyph_(glyphs[i],width,&columns);
        if (result != ARGAND_RESULT_OK) return result;
        if (narrow && columns != 1) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_text_path_glyphs_(const ArgandTextEffect *effect, ArgandWidthPolicy width)
{
    ArgandResult result = glyphs_ok(effect->sparks.glyphs,effect->sparks.glyph_count,width,true,false);
    for (size_t i = 0; result == ARGAND_RESULT_OK && i < effect->path.count; ++i)
        result = glyphs_ok(effect->path.legs[i].glyphs,effect->path.legs[i].glyph_count,width,false,true);
    for (size_t i = 0; result == ARGAND_RESULT_OK && i < effect->extra_count; ++i) {
        const ArgandTextExtra *extra = &effect->extras[i];
        result = glyphs_ok(extra->glyphs,extra->glyph_count,width,true,false);
        for (size_t k = 0; result == ARGAND_RESULT_OK && k < extra->path.count; ++k)
            result = glyphs_ok(extra->path.legs[k].glyphs,extra->path.legs[k].glyph_count,width,true,true);
    }
    return result;
}

/* ---- the text as a place ---- */

static void measure_box(EffectWork *work)
{
    double left = 0, right = 0, top = 0, bottom = 0;
    for (size_t i = 0; i < work->count; ++i) {
        const ArgandClusterView c = work->entries[i].cluster;
        const double x = c.position.x, y = c.position.y, end = x + (c.columns ? c.columns : 1) - 1;
        left = i ? smaller(left,x) : x;
        right = i ? larger(right,end) : end;
        top = i ? smaller(top,y) : y;
        bottom = i ? larger(bottom,y) : y;
    }
    work->middle = (ArgandPoint){(left+right)/2,(top+bottom)/2};
    work->half = (ArgandPoint){larger((right-left)/2,.5),larger((bottom-top)/2,.5)};
}

typedef struct Item { double key; size_t index; } Item;

static int by_key(const void *a, const void *b)
{
    const Item *x = a, *y = b;
    if (x->key != y->key) return x->key < y->key ? -1 : 1;
    return x->index < y->index ? -1 : x->index > y->index;
}

/* From the middle of a letter to a point, in columns. */
static ArgandPoint away(const EffectEntry *entry, ArgandPoint from)
{
    const double columns = entry->cluster.columns ? entry->cluster.columns : 1;
    return (ArgandPoint){entry->cluster.position.x + (columns-1)/2 - from.x,2*(entry->cluster.position.y - from.y)};
}

/* ---- orders ---- */

static void heap_put(Item *heap, size_t *count, Item item)
{
    size_t at = (*count)++;
    while (at && by_key(&item,&heap[(at-1)/2]) < 0) { heap[at] = heap[(at-1)/2]; at = (at-1)/2; }
    heap[at] = item;
}

static Item heap_take(Item *heap, size_t *count)
{
    const Item first = heap[0], last = heap[--*count];
    size_t at = 0;
    for (size_t child; (child = 2*at+1) < *count; at = child) {
        if (child+1 < *count && by_key(&heap[child+1],&heap[child]) < 0) ++child;
        if (by_key(&last,&heap[child]) <= 0) break;
        heap[at] = heap[child];
    }
    heap[at] = last;
    return first;
}

/* The entry of the row begin..end nearest to a column. */
static size_t nearest(const EffectWork *work, int32_t column, size_t begin, size_t end)
{
    const EffectEntry *e = work->entries;
    size_t low = begin, high = end;
    while (low < high) {
        const size_t middle = low+(high-low)/2;
        if (e[middle].cluster.position.x < column) low = middle+1;
        else high = middle;
    }
    if (low == end) return end-1;
    return low > begin && (double)column-e[low-1].cluster.position.x <= (double)e[low].cluster.position.x-column ? low-1 : low;
}

/* The shortest way from the letter nearest to a point to every other one,
 * from neighbor to neighbor, each step as long as chance makes it. */
static ArgandResult spread(const ArgandAllocator *allocator, const EffectWork *work, ArgandPoint from, Item *items)
{
    const size_t n = work->count;
    const EffectEntry *e = work->entries;
    if (n > SIZE_MAX / sizeof(Item) / 4 - 1) return ARGAND_RESULT_OUT_OF_RANGE;
    Item *heap = argand_heap_alloc(allocator,(4*n+1)*sizeof *heap);
    size_t *begins = argand_heap_alloc(allocator,2*n*sizeof *begins);
    if (!heap || !begins) {
        argand_heap_free(allocator,heap);
        argand_heap_free(allocator,begins);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    size_t *ends = begins+n;
    for (size_t i = 0; i < n; ++i) begins[i] = i && e[i].cluster.position.y == e[i-1].cluster.position.y ? begins[i-1] : i;
    for (size_t i = n; i-- > 0;) ends[i] = i+1 < n && e[i].cluster.position.y == e[i+1].cluster.position.y ? ends[i+1] : i+1;
    size_t first = 0, waiting = 0;
    double best = INFINITY;
    for (size_t i = 0; i < n; ++i) {
        const ArgandPoint d = away(&e[i],from);
        const double distance = argand_hypot(d.x,d.y);
        if (distance < best) { best = distance; first = i; }
        items[i] = (Item){INFINITY,i};
    }
    items[first].key = 0;
    heap_put(heap,&waiting,(Item){0,first});
    while (waiting) {
        const Item at = heap_take(heap,&waiting);
        if (at.key > items[at.index].key) continue;
        const EffectEntry *entry = &e[at.index];
        const size_t row_begin = begins[at.index], row_end = ends[at.index];
        const int32_t column = entry->cluster.position.x;
        size_t near[4], count = 0;
        if (at.index > row_begin) near[count++] = at.index-1;
        if (at.index+1 < row_end) near[count++] = at.index+1;
        if (row_begin) near[count++] = nearest(work,column,begins[row_begin-1],row_begin);
        if (row_end < n) near[count++] = nearest(work,column,row_end,ends[row_end]);
        for (size_t k = 0; k < count; ++k) {
            const size_t to = near[k];
            const ArgandPoint d = {(double)e[to].cluster.position.x - entry->cluster.position.x,
                                   2*((double)e[to].cluster.position.y - entry->cluster.position.y)};
            const uint64_t pair = argand_seed_bits(0,to < at.index ? to : at.index,to < at.index ? at.index : to);
            const double key = at.key + argand_hypot(d.x,d.y) * (.4 + 1.2*argand_seed_unit(work->effect->seed,SALT_SPREAD,pair));
            /* A way that is no shorter is not put down, so each of the 4n steps is put down once at most. */
            if (key < items[to].key) {
                items[to].key = key;
                heap_put(heap,&waiting,(Item){key,to});
            }
        }
    }
    argand_heap_free(allocator,heap);
    argand_heap_free(allocator,begins);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_text_path_ranks_(const ArgandAllocator *allocator, EffectWork *work)
{
    const ArgandTextEffect *effect = work->effect;
    const size_t n = work->count;
    EffectEntry *e = work->entries;
    measure_box(work);
    const ArgandPoint from = {work->middle.x + effect->order_from.x*work->half.x,
                              work->middle.y + effect->order_from.y*work->half.y};
    const double left = floor(work->middle.x-work->half.x+.5), top = floor(work->middle.y-work->half.y+.5);
    Item *items = NULL;
    if (effect->order >= ARGAND_TEXT_EFFECT_SPIRAL) {
        if (n > SIZE_MAX / sizeof *items) return ARGAND_RESULT_OUT_OF_RANGE;
        items = argand_heap_alloc(allocator,n*sizeof *items);
        if (!items) return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    size_t last = 0;
    for (size_t i = 0; i < n; ++i) {
        const ArgandClusterView c = e[i].cluster;
        const double x = larger(c.position.x-left,0), y = larger(c.position.y-top,0);
        const ArgandPoint d = away(&e[i],from);
        const double rows = argand_hypot(d.x,d.y)/2;
        switch (effect->order) {
            case ARGAND_TEXT_EFFECT_LOGICAL: e[i].rank = e[i].logical; break;
            case ARGAND_TEXT_EFFECT_REVERSE_LOGICAL: e[i].rank = n-1-e[i].logical; break;
            case ARGAND_TEXT_EFFECT_VISUAL: e[i].rank = i; break;
            case ARGAND_TEXT_EFFECT_REVERSE_VISUAL: e[i].rank = n-1-i; break;
            case ARGAND_TEXT_EFFECT_ROWS: e[i].rank = (size_t)y; break;
            case ARGAND_TEXT_EFFECT_COLUMNS: e[i].rank = (size_t)x; break;
            case ARGAND_TEXT_EFFECT_DIAGONALS: e[i].rank = (size_t)(x+2*y); break;
            case ARGAND_TEXT_EFFECT_RINGS: e[i].rank = (size_t)round(rows); break;
            case ARGAND_TEXT_EFFECT_SPIRAL: {
                double turn = argand_atan2(d.y,d.x)/TURN;
                if (turn < 0) turn += 1;
                items[i] = (Item){rows < .25 ? -1 : floor(rows-turn+.5)+turn,i};
                break;
            }
            case ARGAND_TEXT_EFFECT_RANDOM:
                items[i] = (Item){argand_seed_unit(effect->seed,SALT_RANDOM,e[i].identity),i};
                break;
            case ARGAND_TEXT_EFFECT_SPREAD: break;
        }
        if (e[i].rank > last) last = e[i].rank;
    }
    ArgandResult result = ARGAND_RESULT_OK;
    if (effect->order == ARGAND_TEXT_EFFECT_SPREAD) result = spread(allocator,work,from,items);
    if (items && result == ARGAND_RESULT_OK) {
        qsort(items,n,sizeof *items,by_key);
        for (size_t i = 0; i < n; ++i) e[items[i].index].rank = i;
        last = n-1;
    }
    argand_heap_free(allocator,items);
    if (effect->order_reverse) for (size_t i = 0; i < n; ++i) e[i].rank = last-e[i].rank;
    work->last_rank = last;
    return result;
}

/* ---- travellers ---- */

static ArgandPoint cell_of(const EffectEntry *entry)
{
    return (ArgandPoint){entry->cluster.position.x,entry->cluster.position.y};
}

/* The first of m on circle k when each circle holds one share more than the one inside it. */
static size_t ring_begin(size_t m, uint32_t rings, uint32_t k)
{
    return (size_t)floor((double)m * ((double)k*(k+1)) / ((double)rings*(rings+1.0)));
}

static void deal(Traveller *way, size_t i, size_t m, uint32_t rings)
{
    if (!rings) return;
    uint32_t k = 0;
    while (k+1 < rings && ring_begin(m,rings,k+1) <= i) ++k;
    const size_t begin = ring_begin(m,rings,k), end = k+1 < rings ? ring_begin(m,rings,k+1) : m;
    way->ring = k;
    way->turn = (double)(i-begin) / (double)(end-begin);
}

ArgandResult argand_text_path_travellers_(const ArgandAllocator *allocator, EffectWork *work)
{
    const ArgandTextPath *path = &work->effect->path;
    const uint64_t seed = work->effect->seed;
    const size_t n = work->count;
    EffectEntry *e = work->entries;
    if (n > SIZE_MAX / sizeof(Item)) return ARGAND_RESULT_OUT_OF_RANGE;
    Item *items = argand_heap_alloc(allocator,n*sizeof *items);
    if (!items) return ARGAND_RESULT_ALLOCATION_FAILED;
    /* In the order of the text: words, and places on the rings. */
    size_t letters = 0;
    for (size_t i = 0; i < n; ++i) {
        items[e[i].logical] = (Item){0,i};
        letters += !e[i].blank;
    }
    uint64_t word = 0;
    size_t dealt = 0;
    for (size_t k = 0; k < n; ++k) {
        EffectEntry *entry = &e[items[k].index];
        const EffectEntry *before = k ? &e[items[k-1].index] : NULL;
        if (!before || before->blank || before->cluster.position.y != entry->cluster.position.y ||
            before->cluster.source.end != entry->cluster.source.begin) word = entry->identity;
        const ArgandPoint home = cell_of(entry);
        entry->way = (Traveller){.home=home,.other=home,.other_row=home.y,.who=entry->identity};
        switch (path->group) {
            case ARGAND_TEXT_GROUP_LETTER: entry->way.group = entry->identity; break;
            case ARGAND_TEXT_GROUP_WORD: entry->way.group = word; break;
            case ARGAND_TEXT_GROUP_ROW: entry->way.group = (uint64_t)entry->cluster.position.y; break;
            case ARGAND_TEXT_GROUP_COLUMN: entry->way.group = (uint64_t)entry->cluster.position.x; break;
            case ARGAND_TEXT_GROUP_ALL: break;
        }
        if (!entry->blank) deal(&entry->way,dealt++,letters,path->rings);
    }
    /* One round through all letters in a chance order: nobody keeps his place. */
    size_t m = 0;
    for (size_t i = 0; i < n; ++i)
        if (!e[i].blank) items[m++] = (Item){argand_seed_unit(seed,SALT_CYCLE,e[i].identity),i};
    qsort(items,m,sizeof *items,by_key);
    for (size_t k = 0; k < m; ++k) e[items[k].index].way.other = cell_of(&e[items[(k+1)%m].index]);
    /* The same with the rows that hold letters. */
    m = 0;
    for (size_t i = 0; i < n; ++i) {
        if (e[i].blank || (m && e[items[m-1].index].cluster.position.y == e[i].cluster.position.y)) continue;
        items[m++] = (Item){argand_seed_unit(seed,SALT_ROWS,(uint64_t)e[i].cluster.position.y),i};
    }
    qsort(items,m,sizeof *items,by_key);
    for (size_t k = 0; k < m; ++k) {
        const int32_t row = e[items[k].index].cluster.position.y;
        for (size_t i = items[k].index; i < n && e[i].cluster.position.y == row; ++i)
            e[i].way.other_row = e[items[(k+1)%m].index].cluster.position.y;
    }
    argand_heap_free(allocator,items);
    return ARGAND_RESULT_OK;
}

/* ---- the way ---- */

/* -1..1 for an axis of a point of a leg. */
static double chance(const EffectWork *work, uint64_t point, unsigned axis, uint64_t who)
{
    return 2*argand_seed_unit(work->effect->seed,SALT_POINT + (point << 3) + axis,who) - 1;
}

static ArgandPoint place(const EffectWork *work, const ArgandTextPath *path, const Traveller *way,
                         const ArgandTextWaypoint *p, ArgandPoint here, uint64_t salt)
{
    const double limit = argand_hypot(work->half.x/2,work->half.y) + 1;
    const double radius = (p->radius > 0 ? p->radius : limit) * (path->rings ? (way->ring+1.0)/path->rings : 1);
    const double angle = (p->angle_degrees + p->angle_scatter_degrees*chance(work,salt,0,way->group))/360 + way->turn;
    ArgandPoint out = {0};
    switch (p->across) {
        case ARGAND_TEXT_PLACE_HOME: case ARGAND_TEXT_PLACE_OTHER_ROW: out.x = way->home.x; break;
        case ARGAND_TEXT_PLACE_BOX: out.x = work->middle.x + p->share.x*work->half.x; break;
        case ARGAND_TEXT_PLACE_RING: out.x = work->middle.x + 2*radius*argand_cos(angle*TURN); break;
        case ARGAND_TEXT_PLACE_HERE: out.x = here.x + p->share.x*(way->home.x-here.x); break;
        case ARGAND_TEXT_PLACE_OTHER: out.x = way->other.x; break;
    }
    switch (p->down) {
        case ARGAND_TEXT_PLACE_HOME: out.y = way->home.y; break;
        case ARGAND_TEXT_PLACE_BOX: out.y = work->middle.y + p->share.y*work->half.y; break;
        case ARGAND_TEXT_PLACE_RING: out.y = work->middle.y + radius*argand_sin(angle*TURN); break;
        case ARGAND_TEXT_PLACE_HERE: out.y = here.y + p->share.y*(way->home.y-here.y); break;
        case ARGAND_TEXT_PLACE_OTHER: out.y = way->other.y; break;
        case ARGAND_TEXT_PLACE_OTHER_ROW: out.y = way->other_row; break;
    }
    out.x += p->offset.x + p->scatter.x*chance(work,salt,1,way->group) + p->stray.x*chance(work,salt,3,way->who);
    out.y += p->offset.y + p->scatter.y*chance(work,salt,2,way->group) + p->stray.y*chance(work,salt,4,way->who);
    return out;
}

/* A leg laid out for one traveller. */
typedef struct Way {
    ArgandTextWay kind;
    ArgandPoint middle, at[MOST_POINTS+2];
    double angle[MOST_POINTS+2], radius[MOST_POINTS+2]; /* AROUND. */
    double along[MOST_POINTS+2]; /* Length up to each point as the crow flies. */
    double turns;
    size_t count;
} Way;

static void lay(const EffectWork *work, const ArgandTextPath *path, const Traveller *traveller, size_t index, uint32_t again,
                ArgandPoint here, Way *way)
{
    const ArgandTextLeg *leg = &path->legs[index];
    way->kind = leg->way;
    way->middle = work->middle;
    way->count = 0;
    way->at[way->count++] = here;
    for (size_t i = 0; i < leg->count; ++i)
        way->at[way->count++] = place(work,path,traveller,&leg->points[i],here,1 + index*MOST_REPEATS*MOST_POINTS + again*MOST_POINTS + i);
    if (index+1 == path->count) way->at[way->count++] = traveller->home;
    way->turns = (double)leg->turns + (double)leg->turns_step*traveller->ring;
    if (leg->counter && traveller->ring%2) way->turns = -way->turns;
    way->along[0] = 0;
    for (size_t i = 0; i < way->count; ++i) {
        const ArgandPoint p = way->at[i];
        if (i) way->along[i] = way->along[i-1] + argand_hypot(p.x-way->at[i-1].x,2*(p.y-way->at[i-1].y));
        if (way->kind != ARGAND_TEXT_WAY_AROUND) continue;
        const double x = p.x-way->middle.x, y = 2*(p.y-way->middle.y);
        way->radius[i] = argand_hypot(x,y);
        double angle = way->radius[i] > 1e-9 ? argand_atan2(y,x)/TURN : i ? way->angle[i-1] : 0;
        if (i) {
            if (way->radius[i-1] <= 1e-9 && i == 1) way->angle[0] = angle; /* From the very middle it is any angle. */
            angle += round(way->angle[i-1]-angle);
        }
        way->angle[i] = angle;
    }
}

/* Where the way is at a share of it; an easing may go past both ends. */
static ArgandPoint along(const Way *way, double e)
{
    const size_t last = way->count-1;
    const bool around = way->kind == ARGAND_TEXT_WAY_AROUND;
    size_t k = 0;
    double u = 0;
    if (last && way->along[last] > 0) {
        const double s = e*way->along[last];
        while (k+1 < last && s >= way->along[k+1]) ++k;
        /* Points that lie on one another are passed at once, but not at either end. */
        while (k && way->along[k+1] <= way->along[k]) --k;
        while (k+1 < last && way->along[k+1] <= way->along[k]) ++k;
        u = (s-way->along[k]) / (way->along[k+1]-way->along[k]);
    }
    const size_t to = last ? k+1 : k;
    if (around) {
        const double angle = way->angle[k] + u*(way->angle[to]-way->angle[k]) + way->turns*e;
        const double radius = larger(way->radius[k] + u*(way->radius[to]-way->radius[k]),0);
        return (ArgandPoint){way->middle.x + radius*argand_cos(angle*TURN),way->middle.y + radius*argand_sin(angle*TURN)/2};
    }
    const ArgandPoint a = way->at[k], b = way->at[to];
    if (way->kind == ARGAND_TEXT_WAY_CURVED && last > 1) {
        const ArgandPoint before = way->at[k ? k-1 : k], after = way->at[to < last ? to+1 : to];
        const double left = k ? .5 : 1, right = to < last ? .5 : 1;
        const ArgandPoint m = {(b.x-before.x)*left,(b.y-before.y)*left}, n = {(after.x-a.x)*right,(after.y-a.y)*right};
        if (u < 0) return (ArgandPoint){a.x+u*m.x,a.y+u*m.y};
        if (u > 1) return (ArgandPoint){b.x+(u-1)*n.x,b.y+(u-1)*n.y};
        const double v = u*u, w = v*u, h0 = 2*w-3*v+1, h1 = w-2*v+u, h2 = 3*v-2*w, h3 = w-v;
        return (ArgandPoint){h0*a.x+h1*m.x+h2*b.x+h3*n.x,h0*a.y+h1*m.y+h2*b.y+h3*n.y};
    }
    return (ArgandPoint){a.x+u*(b.x-a.x),a.y+u*(b.y-a.y)};
}

static double way_length(const Way *way)
{
    if (way->kind == ARGAND_TEXT_WAY_STRAIGHT || (way->kind == ARGAND_TEXT_WAY_CURVED && way->count < 3)) return way->along[way->count-1];
    const int steps = 32;
    const int parts = way->kind == ARGAND_TEXT_WAY_AROUND && fabs(way->turns) > 1 ? (int)smaller(ceil(fabs(way->turns)),64)*steps : steps;
    double sum = 0;
    ArgandPoint last = along(way,0);
    for (int i = 1; i <= parts; ++i) {
        const ArgandPoint next = along(way,(double)i/parts);
        sum += argand_hypot(next.x-last.x,2*(next.y-last.y));
        last = next;
    }
    return sum;
}

typedef struct Step {
    ArgandPoint at;
    const ArgandTextLeg *leg;    /* NULL where it is home. */
    double share, time, dim;     /* Of the leg's way, 0..1, and time since the leg began. */
    double whole;                /* Of all the time. */
} Step;

static uint32_t rounds(const ArgandTextLeg *leg) { return leg->repeat ? leg->repeat : 1; }

/* Walk a path: how long it takes by itself, and with out where it is `at`
 * after setting out when all of it takes `span`. Legs that take no time by
 * themselves share a span between them. */
static ArgandResult walk(const EffectWork *work, const ArgandTextPath *path, const Traveller *traveller, double natural,
                         double span, double at, double *length, Step *out)
{
    size_t parts = 0;
    for (size_t i = 0; i < path->count; ++i) parts += rounds(&path->legs[i]);
    ArgandPoint here = place(work,path,traveller,&path->start,traveller->home,0);
    double begun = 0, dim = 0;
    const double scale = natural > 0 ? span/natural : 0;
    for (size_t i = 0; i < path->count; ++i) {
        const ArgandTextLeg *leg = &path->legs[i];
        for (uint32_t again = 0; again < rounds(leg); ++again) {
            Way way;
            lay(work,path,traveller,i,again,here,&way);
            double wait = (double)leg->wait_us, runs = (double)leg->duration_us;
            if (!leg->duration_us && leg->speed > 0) runs = way_length(&way)/leg->speed*1e6;
            if (out) {
                wait *= scale;
                runs *= scale;
                if (!(natural > 0)) runs = span/(double)parts;
            }
            if (out && at < begun+wait+runs) {
                const double p = at <= begun+wait ? 0 : (at-begun-wait)/runs;
                double e;
                if (argand_ease(leg->easing,p,&e) != ARGAND_OK) return ARGAND_RESULT_INVALID_ARGUMENT;
                *out = (Step){.at=along(&way,e),.leg=leg,.share=clamped(e),.time=at-begun,
                    .dim=dim+(leg->dim-dim)*clamped(e),.whole=span > 0 ? clamped(at/span) : 1};
                return ARGAND_RESULT_OK;
            }
            begun += wait+runs;
            here = along(&way,1);
            if (way.count > 1 && way.kind != ARGAND_TEXT_WAY_AROUND) here = way.at[way.count-1];
            dim = leg->dim;
        }
    }
    if (length) *length = begun;
    if (out) *out = (Step){.at=traveller->home,.whole=1};
    return begun < LAST_US ? ARGAND_RESULT_OK : ARGAND_RESULT_OUT_OF_RANGE;
}

/* ---- characters and colors ---- */

/* One of a row of things, by the share of the way or in steps of time. */
static size_t one_of(size_t count, double part, double time, ArgandTimeUs step)
{
    if (step) return (size_t)fmod(floor(time/(double)step),(double)count);
    const double i = floor(part*(double)count);
    return i < (double)count ? (size_t)i : count-1;
}

static ArgandRgba mixed(ArgandRgba a, ArgandRgba b, double t)
{
    ArgandRgba from = a, to = b;
    from.alpha = to.alpha = 255;
    if (!a.alpha) from = to;
    if (!b.alpha) to = from;
    ArgandRgba out = argand_rgba_mix(from,to,t,NULL);
    out.alpha = (uint8_t)round(a.alpha + t*(b.alpha-a.alpha));
    return out;
}

static ArgandRgba color_of(const ArgandRgba *colors, size_t count, double part, double time, ArgandTimeUs step)
{
    if (!count) return (ArgandRgba){0};
    if (count == 1) return colors[0];
    if (step) {
        const double at = fmod(time/(double)step,(double)count), i = floor(at);
        const size_t k = (size_t)i;
        return mixed(colors[k],colors[(k+1)%count],at-i);
    }
    const double at = clamped(part)*(double)(count-1), i = smaller(floor(at),(double)(count-2));
    return mixed(colors[(size_t)i],colors[(size_t)i+1],at-i);
}

ArgandRgba argand_text_path_tint_(ArgandRgba color, ArgandRgba tint)
{
    if (!color.alpha || !tint.alpha) return color;
    const uint8_t alpha = color.alpha;
    color.alpha = 255;
    ArgandRgba over = tint;
    over.alpha = 255;
    ArgandRgba out = tint.alpha == 255 ? over : argand_rgba_mix(color,over,tint.alpha/255.0,NULL);
    out.alpha = alpha;
    return out;
}

/* A second tint over the first, as one. */
static ArgandRgba tint_over(ArgandRgba below, ArgandRgba above, double amount)
{
    const double b = below.alpha/255.0, a = above.alpha/255.0*amount, all = a+b*(1-a);
    if (all <= 0) return (ArgandRgba){0};
    ArgandRgba low = below, high = above;
    low.alpha = high.alpha = 255;
    ArgandRgba out = !below.alpha ? high : !above.alpha ? low : argand_rgba_mix(low,high,a/all,NULL);
    out.alpha = (uint8_t)round(255*all);
    return out;
}

/* ---- letters ---- */

ArgandResult argand_text_path_natural_(const EffectWork *work, EffectEntry *entry)
{
    return walk(work,&work->effect->path,&entry->way,0,0,0,&entry->natural,NULL);
}

ArgandResult argand_text_path_pose_(const EffectWork *work, const EffectEntry *entry, double age, double span, bool running,
                                    ArgandTextPose *pose)
{
    Step step;
    const ArgandResult result = walk(work,&work->effect->path,&entry->way,entry->natural,span,running ? age : 0,NULL,&step);
    if (result != ARGAND_RESULT_OK) return result;
    pose->offset = (ArgandPoint){step.at.x-entry->way.home.x,step.at.y-entry->way.home.y};
    if (!running || !step.leg) return ARGAND_RESULT_OK;
    const ArgandTextLeg *leg = step.leg;
    if (leg->glyph_count && !entry->tab) {
        const ArgandByteView glyph = leg->glyphs[one_of(leg->glyph_count,step.share,step.time,leg->glyph_us)];
        uint8_t columns;
        if (glyph.count && argand_text_effect_glyph_(glyph,work->width,&columns) == ARGAND_RESULT_OK && columns == entry->cluster.columns)
            pose->glyph = glyph;
    }
    pose->tint = color_of(leg->colors,leg->color_count,step.share,step.time,leg->color_us);
    pose->opacity *= 1-step.dim;
    return ARGAND_RESULT_OK;
}

/* ---- extras ---- */

static uint32_t copies(const ArgandTextExtra *extra) { return extra->count ? extra->count : 1; }

static ArgandResult flights(const ArgandAllocator *allocator, EffectWork *work, double *end)
{
    const ArgandTextEffect *effect = work->effect;
    const uint64_t seed = effect->seed;
    size_t count = 0;
    bool writes = false;
    for (size_t i = 0; i < effect->extra_count; ++i) {
        if (effect->extras[i].writes) writes = true;
        else count += copies(&effect->extras[i]);
    }
    if (writes) {
        Item *items = argand_heap_alloc(allocator,work->count*sizeof *items);
        work->begun = argand_heap_alloc(allocator,work->count*sizeof *work->begun);
        if (!items || !work->begun) { argand_heap_free(allocator,items); return ARGAND_RESULT_ALLOCATION_FAILED; }
        for (size_t i = 0; i < work->count; ++i)
            items[i] = (Item){work->entries[i].hooked ? work->entries[i].exact_start : (double)work->entries[i].start,i};
        qsort(items,work->count,sizeof *items,by_key);
        for (size_t i = 0; i < work->count; ++i) work->begun[i] = items[i].index;
        argand_heap_free(allocator,items);
    }
    if (!count) return ARGAND_RESULT_OK;
    work->flights = argand_heap_alloc(allocator,count*sizeof *work->flights);
    if (!work->flights) return ARGAND_RESULT_ALLOCATION_FAILED;
    const double left = work->middle.x-work->half.x, top = work->middle.y-work->half.y;
    for (size_t i = 0; i < effect->extra_count; ++i) {
        const ArgandTextExtra *extra = &effect->extras[i];
        if (extra->writes) continue;
        for (uint32_t n = 0; n < copies(extra); ++n) {
            const uint64_t who = argand_seed_bits(seed,SALT_COPY,i*MOST_COPIES+n);
            ArgandPoint cells[2];
            for (unsigned k = 0; k < 2; ++k) {
                /* Any letter's cell, so that it lands in the text wherever that has gaps. */
                const size_t at = (size_t)(argand_seed_unit(who,SALT_COPY,k)*(double)work->count);
                cells[k] = work->count ? cell_of(&work->entries[at < work->count ? at : work->count-1]) : (ArgandPoint){left,top};
            }
            EffectFlight *flight = &work->flights[work->flight_count++];
            flight->way = (Traveller){.home=cells[0],.other=cells[1],.other_row=cells[1].y,.who=who,.group=who};
            if (extra->path.group == ARGAND_TEXT_GROUP_ROW) flight->way.group = (uint64_t)cells[0].y;
            if (extra->path.group == ARGAND_TEXT_GROUP_COLUMN) flight->way.group = (uint64_t)cells[0].x;
            if (extra->path.group == ARGAND_TEXT_GROUP_ALL) flight->way.group = argand_seed_bits(0,SALT_COPY,i);
            deal(&flight->way,n,copies(extra),extra->path.rings);
            const ArgandResult result = walk(work,&extra->path,&flight->way,0,0,0,&flight->natural,NULL);
            if (result != ARGAND_RESULT_OK) return result;
            flight->start = (double)extra->start_us + (double)n*(double)extra->step_us +
                floor(argand_seed_unit(who,SALT_COPY,2)*((double)extra->jitter_us+1));
            *end = larger(*end,flight->start+flight->natural);
        }
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_text_path_finish_(const ArgandAllocator *allocator, EffectWork *work)
{
    const ArgandTextEffect *effect = work->effect;
    const ArgandTextTrails trails = effect->trails;
    for (size_t i = 0; i < work->count; ++i) {
        const ArgandTimeUs end = work->entries[i].start + work->entries[i].duration;
        if (end > work->arrived) work->arrived = end;
    }
    if (!work->playing) {
        /* As long as it always was, to the last microsecond; trails past the clock's end are cut there. */
        const ArgandTimeUs spacing = work->last_end && trails.mode == ARGAND_TEXT_TRAIL_HISTORY && trails.count && trails.decay > 0
            ? trails.spacing_us : 0;
        work->arrived = work->last_end;
        const ArgandTimeUs room = UINT64_MAX-work->last_end;
        work->length = work->last_end + (spacing && spacing > room/trails.count ? room : trails.count*spacing);
        return ARGAND_RESULT_OK;
    }
    double end = (double)work->arrived;
    const double letters = end;
    if (work->last_end && trails.mode == ARGAND_TEXT_TRAIL_HISTORY && trails.count && trails.decay > 0)
        end = larger(end,(double)work->last_end + (double)trails.count*(double)trails.spacing_us);
    if (work->count) {
        if (effect->sparks.count) end = larger(end,letters + (double)(effect->sparks.life_us ? effect->sparks.life_us : 400000));
        if (lit(&effect->light))
            end = larger(end,(effect->light.duration_us ? (double)effect->light.duration_us : letters) + (double)effect->light.open_us);
        const ArgandResult result = flights(allocator,work,&end);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (!(end < LAST_US)) return ARGAND_RESULT_OUT_OF_RANGE;
    work->length = (ArgandTimeUs)ceil(end);
    return ARGAND_RESULT_OK;
}

void argand_text_path_release_(const ArgandAllocator *allocator, EffectWork *work)
{
    argand_heap_free(allocator,work->flights);
    argand_heap_free(allocator,work->begun);
}

size_t argand_text_path_extras_(const EffectWork *work)
{
    size_t count = work->flight_count;
    for (size_t i = 0; work->count && i < work->effect->extra_count; ++i)
        if (work->effect->extras[i].writes) count += copies(&work->effect->extras[i]);
    return count;
}

/* A character of its own at a cell. Its place is in the cluster, where a gradient looks for it. */
static ArgandResult stand(ArgandPoint at, ArgandByteView glyph, ArgandClusterView *cluster, ArgandTextPose *pose)
{
    const double x = round(at.x), y = round(at.y);
    if (!(x >= INT32_MIN && x <= INT32_MAX && y >= INT32_MIN && y <= INT32_MAX)) return ARGAND_RESULT_OUT_OF_RANGE;
    *cluster = (ArgandClusterView){.glyph=glyph,.position={(int32_t)x,(int32_t)y},.columns=1};
    *pose = (ArgandTextPose){.glyph=glyph,.opacity=1};
    return ARGAND_RESULT_OK;
}

static ArgandResult writer(const EffectWork *work, const ArgandTextExtra *extra, uint32_t n, ArgandTimeUs elapsed,
                           ArgandClusterView *cluster, ArgandTextPose *pose)
{
    if (elapsed >= work->arrived) return ARGAND_RESULT_OK;
    size_t low = 0, high = work->count;
    while (low < high) {
        const size_t middle = low+(high-low)/2;
        const EffectEntry *entry = &work->entries[work->begun[middle]];
        const double start = entry->hooked ? entry->exact_start : (double)entry->start;
        if (start <= (double)elapsed) low = middle+1;
        else high = middle;
    }
    if (low <= n) return ARGAND_RESULT_OK;
    const ArgandPoint home = cell_of(&work->entries[work->begun[low-1-n]]);
    const uint32_t count = copies(extra);
    const double part = count > 1 ? (double)n/(count-1) : 0;
    const ArgandByteView glyph = extra->glyphs[extra->glyph_us ? one_of(extra->glyph_count,0,(double)elapsed,extra->glyph_us)
                                                               : one_of(extra->glyph_count,(double)n/count,0,0)];
    const ArgandResult result = stand((ArgandPoint){home.x+extra->offset.x,home.y+extra->offset.y},glyph,cluster,pose);
    if (result != ARGAND_RESULT_OK) return result;
    pose->tint = color_of(extra->colors,extra->color_count,part,0,0);
    pose->opacity = 1-extra->dim*part;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_text_path_extra_(const EffectWork *work, size_t n, ArgandTimeUs elapsed, ArgandClusterView *cluster, ArgandTextPose *pose)
{
    *pose = (ArgandTextPose){0};
    size_t flown = 0;
    for (size_t i = 0; i < work->effect->extra_count; ++i) {
        const ArgandTextExtra *extra = &work->effect->extras[i];
        if (n >= copies(extra)) {
            n -= copies(extra);
            if (!extra->writes) flown += copies(extra);
            continue;
        }
        if (extra->writes) return writer(work,extra,(uint32_t)n,elapsed,cluster,pose);
        const EffectFlight *flight = &work->flights[flown+n];
        const double age = (double)elapsed-flight->start;
        if (age >= flight->natural || (age < 0 && !extra->path.shown)) return ARGAND_RESULT_OK;
        Step step;
        ArgandResult result = walk(work,&extra->path,&flight->way,flight->natural,flight->natural,age < 0 ? 0 : age,NULL,&step);
        if (result != ARGAND_RESULT_OK || !step.leg) return result;
        const ArgandTextLeg *leg = step.leg;
        ArgandByteView glyph = extra->glyphs[one_of(extra->glyph_count,step.whole,age < 0 ? 0 : age,extra->glyph_us)];
        if (leg->glyph_count) {
            const ArgandByteView other = leg->glyphs[one_of(leg->glyph_count,step.share,step.time,leg->glyph_us)];
            if (other.count) glyph = other;
        }
        result = stand(step.at,glyph,cluster,pose);
        if (result != ARGAND_RESULT_OK) return result;
        pose->tint = leg->color_count ? color_of(leg->colors,leg->color_count,step.share,step.time,leg->color_us)
                                      : color_of(extra->colors,extra->color_count,step.whole,0,0);
        const double fade = extra->path.fade;
        pose->opacity = (1-step.dim)*(1-extra->dim*step.whole)*(fade > 0 && !extra->path.shown ? smaller(step.whole/fade,1) : 1);
        return ARGAND_RESULT_OK;
    }
    return ARGAND_RESULT_OK;
}

/* ---- sparks ---- */

ArgandResult argand_text_path_spark_(const EffectWork *work, const EffectEntry *entry, uint32_t n, ArgandTimeUs elapsed,
                                     ArgandClusterView *cluster, ArgandTextPose *pose)
{
    const ArgandTextSparks *sparks = &work->effect->sparks;
    const double life = sparks->life_us ? (double)sparks->life_us : 400000;
    const double age = (double)elapsed - (double)(entry->start+entry->duration);
    *pose = (ArgandTextPose){0};
    if (age < 0 || age >= life || entry->blank || (sparks->every > 1 && entry->rank % sparks->every)) return ARGAND_RESULT_OK;
    const uint64_t who = argand_seed_bits(work->effect->seed,SALT_SPARK,entry->identity);
    const double spread_degrees = sparks->spread_degrees != 0 ? sparks->spread_degrees : 160;
    const double angle = (270 + spread_degrees*(argand_seed_unit(who,SALT_SPARK,2*(uint64_t)n)-.5))/360*TURN;
    const double speed = (sparks->speed > 0 ? sparks->speed : 12)*(.5+.5*argand_seed_unit(who,SALT_SPARK,2*(uint64_t)n+1));
    const double t = age/1e6, part = age/life;
    static const char dot[] = "\xc2\xb7";
    const ArgandByteView glyph = sparks->glyph_count ? sparks->glyphs[one_of(sparks->glyph_count,part,0,0)] : (ArgandByteView){dot,2};
    *cluster = entry->cluster;
    cluster->glyph = glyph;
    cluster->columns = 1;
    *pose = (ArgandTextPose){.glyph=glyph,.opacity=1-part,.tint=color_of(sparks->colors,sparks->color_count,part,0,0),
        .offset={(entry->cluster.columns-1)/2.0 + speed*argand_cos(angle)*t,speed*argand_sin(angle)*t/2 + sparks->gravity*t*t/2}};
    return ARGAND_RESULT_OK;
}

/* ---- lights ---- */

ArgandResult argand_text_path_light_(const EffectWork *work, ArgandTimeUs elapsed, ArgandPoint at, ArgandTextPose *pose)
{
    const ArgandTextLight *light = &work->effect->light;
    if (!work->playing || !lit(light)) return ARGAND_RESULT_OK;
    const double ends = light->duration_us ? (double)light->duration_us : (double)work->arrived;
    const double opened = (double)elapsed < ends ? 0 : light->open_us ? ((double)elapsed-ends)/(double)light->open_us : 1;
    if (opened >= 1) return ARGAND_RESULT_OK;
    const double across = 2*argand_hypot(work->half.x,2*work->half.y) + 2;
    const double radius = (light->radius > 0 ? light->radius : 8) + opened*across;
    double bright = 0;
    for (uint32_t i = 0; i < light->count; ++i) {
        ArgandPoint c;
        ArgandRandomTrack track = {.from=-1,.to=1,.interval_us=light->wander_us ? light->wander_us : 900000,
            .seed=argand_seed_bits(work->effect->seed,SALT_LIGHT,i),.stream=0,.smooth=true};
        ArgandResult result = argand_random_track_sample(&track,elapsed,&c.x);
        track.stream = 1;
        if (result == ARGAND_RESULT_OK) result = argand_random_track_sample(&track,elapsed,&c.y);
        if (result != ARGAND_RESULT_OK) return result;
        const double d = argand_hypot(at.x-work->middle.x-c.x*work->half.x,2*(at.y-work->middle.y-c.y*work->half.y));
        const double full = radius*(1-light->soft);
        bright = larger(bright,d <= full ? 1 : d >= radius ? 0 : (radius-d)/(radius-full));
    }
    if (light->flash_every_us && opened <= 0) {
        const ArgandTimeUs lasts = flash_length(light), number = elapsed/light->flash_every_us, inside = elapsed%light->flash_every_us;
        const ArgandTimeUs room = light->flash_every_us-lasts;
        const ArgandTimeUs begin = (ArgandTimeUs)(argand_seed_unit(work->effect->seed,SALT_FLASH,number)*(double)room);
        if (inside >= begin && inside-begin < lasts) bright = larger(bright,1-(double)(inside-begin)/(double)lasts);
    }
    const double rest = light->rest + opened*(1-light->rest);
    pose->opacity *= clamped(rest + (1-rest)*bright);
    pose->tint = tint_over(pose->tint,light->color,bright*(1-opened));
    return ARGAND_RESULT_OK;
}

/* ---- a copy ---- */

typedef struct Block { char *at; size_t used; } Block; /* Without a place it only counts. */

static const void *take(Block *block, const void *from, size_t bytes)
{
    if (!bytes) return NULL;
    block->used = (block->used+15) & ~(size_t)15;
    char *to = block->at ? block->at+block->used : NULL;
    if (to) memcpy(to,from,bytes);
    block->used += bytes;
    return to ? to : from;
}

static const ArgandByteView *take_views(Block *block, const ArgandByteView *views, size_t count)
{
    const ArgandByteView *out = take(block,views,count*sizeof *views);
    for (size_t i = 0; i < count; ++i) {
        const void *data = take(block,views[i].data,views[i].count);
        if (block->at) ((ArgandByteView *)out)[i].data = data;
    }
    return out;
}

static void take_path(Block *block, ArgandTextPath *path)
{
    const ArgandTextLeg *legs = take(block,path->legs,path->count*sizeof *legs);
    for (size_t i = 0; i < path->count; ++i) {
        const ArgandTextLeg *leg = &path->legs[i];
        const ArgandTextWaypoint *points = take(block,leg->points,leg->count*sizeof *points);
        const ArgandByteView *glyphs = take_views(block,leg->glyphs,leg->glyph_count);
        const ArgandRgba *colors = take(block,leg->colors,leg->color_count*sizeof *colors);
        if (!block->at) continue;
        ArgandTextLeg *to = (ArgandTextLeg *)&legs[i];
        to->points = points;
        to->glyphs = glyphs;
        to->colors = colors;
    }
    path->legs = legs;
}

static void take_all(Block *block, ArgandTextEffect *effect)
{
    take_path(block,&effect->path);
    effect->sparks.glyphs = take_views(block,effect->sparks.glyphs,effect->sparks.glyph_count);
    effect->sparks.colors = take(block,effect->sparks.colors,effect->sparks.color_count*sizeof(ArgandRgba));
    const ArgandTextExtra *extras = take(block,effect->extras,effect->extra_count*sizeof *extras);
    for (size_t i = 0; i < effect->extra_count; ++i) {
        ArgandTextExtra extra = effect->extras[i];
        extra.glyphs = take_views(block,extra.glyphs,extra.glyph_count);
        extra.colors = take(block,extra.colors,extra.color_count*sizeof(ArgandRgba));
        take_path(block,&extra.path);
        if (block->at) ((ArgandTextExtra *)extras)[i] = extra;
    }
    effect->extras = extras;
}

ArgandResult argand_text_path_copy_(const ArgandAllocator *allocator, ArgandTextEffect *effect, void **block)
{
    *block = NULL;
    if (!argand_text_path_valid_(effect)) return ARGAND_RESULT_INVALID_ARGUMENT;
    Block count = {0};
    ArgandTextEffect unused = *effect;
    take_all(&count,&unused);
    if (!count.used) return ARGAND_RESULT_OK;
    Block copy = {.at=argand_heap_alloc(allocator,count.used)};
    if (!copy.at) return ARGAND_RESULT_ALLOCATION_FAILED;
    take_all(&copy,effect);
    *block = copy.at;
    return ARGAND_RESULT_OK;
}
