#include "particle_internal.h"

#include "line_raster.h"
#include "seed_internal.h"
#include "wide_product_internal.h"

typedef struct BranchPoint { int64_t x, y; } BranchPoint;
typedef struct BranchLine { BranchPoint start, end; uint32_t steps; } BranchLine;

ArgandVisualBranchOptions argand_visual_branch_options_default(void)
{
    return (ArgandVisualBranchOptions){.start={2,4},.end={29,4},.trunk_segments=7,
        .branch_count=4,.branch_segments=3,.jitter_cells=1,.branch_reach_cells=4,
        .lifetime_us=380000,.reveal_us=8000,.flicker_us=45000,
        .color={178,224,255,255},.flicker_min_alpha=135};
}

static ArgandResult validate_options(const ArgandVisualBranchOptions *options, ArgandMotionPolicy motion, uint32_t *total)
{
    if (!options || !options->lifetime_us || !options->trunk_segments ||
        (options->branch_count &&
         (options->trunk_segments < 2 || !options->branch_segments || !options->branch_reach_cells)) ||
        (motion != ARGAND_MOTION_FULL && motion != ARGAND_MOTION_REDUCED)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint64_t count = options->trunk_segments + (uint64_t)options->branch_count * options->branch_segments;
    if (count > (options->max_segments ? options->max_segments : ARGAND_VISUAL_BRANCH_MAX_SEGMENTS)) return ARGAND_RESULT_OUT_OF_RANGE;
    *total = (uint32_t)count;
    return ARGAND_RESULT_OK;
}

static uint32_t revealed(const ArgandVisualBranchOptions *options, uint32_t total, ArgandTimeUs age, ArgandMotionPolicy motion)
{
    if (!options->reveal_us || motion == ARGAND_MOTION_REDUCED) return total;
    const uint64_t index = age/options->reveal_us;
    return index >= total-1 ? total : (uint32_t)index+1;
}

static bool vertical_line(BranchLine line)
{
    return argand_line_magnitude(line.end.y-line.start.y) > argand_line_magnitude(line.end.x-line.start.x);
}

static int64_t interpolate_cell(int64_t a, int64_t b, uint32_t index, uint32_t steps)
{
    const int64_t delta = (b-a)*index;
    return a + (delta < 0 ? (delta-(int64_t)steps/2)/steps : (delta+steps/2)/steps);
}

static uint64_t branch_stream(const ArgandVisualBranchOptions *options)
{
    return argand_seed_bits(options->seed,options->stream,0);
}

static BranchPoint vertex(const ArgandVisualBranchOptions *options, BranchLine line, uint32_t path, uint32_t index)
{
    if (!index) return line.start;
    if (index == line.steps) return line.end;
    const int64_t radius = options->jitter_cells;
    const uint64_t draw = argand_seed_bits(branch_stream(options),4+path,index);
    const int64_t jitter = (int64_t)(draw%(2*(uint64_t)radius+1))-radius;
    BranchPoint point = {interpolate_cell(line.start.x,line.end.x,index,line.steps),
                         interpolate_cell(line.start.y,line.end.y,index,line.steps)};
    if (vertical_line(line)) point.x += jitter;
    else point.y += jitter;
    return point;
}

static BranchLine split_line(const ArgandVisualBranchOptions *options, BranchLine trunk, uint32_t branch,
                             uint32_t *attachment)
{
    const uint64_t seed = branch_stream(options);
    *attachment = 1+(uint32_t)(argand_seed_bits(seed,1,branch)%(trunk.steps-1));
    const BranchPoint origin = vertex(options,trunk,0,*attachment);
    const int64_t reach = options->branch_reach_cells;
    const int64_t lateral = argand_seed_bits(seed,2,branch)%2 ? reach : -reach;
    BranchPoint end;
    if (vertical_line(trunk))
        end = (BranchPoint){origin.x+lateral,origin.y+(trunk.end.y < trunk.start.y ? -reach/2 : reach/2)};
    else
        end = (BranchPoint){origin.x+(trunk.end.x < trunk.start.x ? -reach/2 : reach/2),origin.y+lateral};
    return (BranchLine){origin,end,options->branch_segments};
}

static bool cell_point(BranchPoint point, ArgandCellPoint *out)
{
    if (point.x < INT32_MIN || point.x > INT32_MAX || point.y < INT32_MIN || point.y > INT32_MAX)
        return false;
    *out = (ArgandCellPoint){(int32_t)point.x,(int32_t)point.y};
    return true;
}

static unsigned fade_alpha(unsigned alpha, ArgandTimeUs age, ArgandTimeUs lifetime)
{
    const ArgandWideProduct value = argand_wide_product(2*alpha,lifetime-age);
    unsigned low = 0, high = alpha+1;
    while (high-low > 1) {
        const unsigned middle = (low+high)/2;
        const ArgandWideProduct threshold = argand_wide_product(2*middle-1,lifetime);
        if (value.high > threshold.high || (value.high == threshold.high && value.low >= threshold.low))
            low = middle;
        else high = middle;
    }
    return low;
}

/* A segment as walked, with its parent's alpha (zero for the first) so a painter needs no earlier segment. */
typedef ArgandResult (*SegmentVisit)(void *user, const ArgandVisualBranchSegment *segment, uint8_t parent_alpha);

static uint8_t segment_alpha(unsigned alpha, bool flicker, uint64_t flicker_key, unsigned minimum, uint32_t id)
{
    const unsigned multiplier = flicker ? minimum + argand_seed_bits(flicker_key,0,id)%(256-minimum) : 255;
    return (uint8_t)((alpha*multiplier+127)/255);
}

/* Every segment shown at now, in id order, to visit (NULL: only check and count). A segment off the cell plane
 * stops the walk with OUT_OF_RANGE. Nothing is kept: the limit asks for no storage. */
static ArgandResult walk(const ArgandVisualBranchOptions *options, ArgandTimeUs now, ArgandMotionPolicy motion,
                         SegmentVisit visit, void *user, size_t *count)
{
    uint32_t total;
    const ArgandResult valid = validate_options(options,motion,&total);
    if (valid != ARGAND_RESULT_OK) return valid;
    *count = 0;
    if (now < options->start_us || now-options->start_us >= options->lifetime_us) return ARGAND_RESULT_OK;
    const ArgandTimeUs age = now-options->start_us;
    const uint32_t length = revealed(options,total,age,motion);
    const bool full = motion == ARGAND_MOTION_FULL;
    const unsigned alpha = full ? fade_alpha(options->color.alpha,age,options->lifetime_us) : options->color.alpha;
    const bool flicker = full && options->flicker_us;
    const uint64_t flicker_key = flicker ? argand_seed_bits(branch_stream(options),3,age/options->flicker_us) : 0;
    const BranchLine trunk = {{options->start.x,options->start.y},{options->end.x,options->end.y},options->trunk_segments};
    BranchLine line = trunk;
    uint32_t path = 0, index = 0, parent = UINT32_MAX;
    const unsigned minimum = options->flicker_min_alpha;
    for (uint32_t id = 0; id < length; ++id) {
        if (index == line.steps) {
            uint32_t attachment;
            line = split_line(options,trunk,path,&attachment);
            ++path;
            index = 0;
            parent = attachment-1;
        }
        ArgandVisualBranchSegment segment = {.id=id,.parent_id=parent,.color=options->color};
        if (!cell_point(vertex(options,line,path,index),&segment.start) ||
            !cell_point(vertex(options,line,path,index+1),&segment.end)) return ARGAND_RESULT_OUT_OF_RANGE;
        segment.color.alpha = segment_alpha(alpha,flicker,flicker_key,minimum,id);
        if (visit) {
            const uint8_t parent_alpha = parent == UINT32_MAX ? 0 : segment_alpha(alpha,flicker,flicker_key,minimum,parent);
            const ArgandResult result = visit(user,&segment,parent_alpha);
            if (result != ARGAND_RESULT_OK) return result;
        }
        parent = id;
        ++index;
    }
    *count = length;
    return ARGAND_RESULT_OK;
}

static ArgandResult keep_segment(void *user, const ArgandVisualBranchSegment *segment, uint8_t parent_alpha)
{
    (void)parent_alpha;
    ((ArgandVisualBranchSegment *)user)[segment->id] = *segment;
    return ARGAND_RESULT_OK;
}

/* Checked whole first, so a failure leaves the caller's buffer as it was. */
ArgandResult argand_visual_branch_sample(const ArgandVisualBranchOptions *options, ArgandTimeUs now, ArgandMotionPolicy motion,
                                         ArgandVisualBranchSegment *segments, size_t capacity, size_t *count)
{
    if (!count || (!segments && capacity)) return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t length;
    ArgandResult result = walk(options,now,motion,NULL,NULL,&length);
    if (result != ARGAND_RESULT_OK) return result;
    *count = length;
    if (!segments) return ARGAND_RESULT_OK;
    if (capacity < length) return ARGAND_RESULT_INSUFFICIENT_BUFFER;
    return walk(options,now,motion,keep_segment,segments,&length);
}

static void schedule_after(ArgandDeadline *deadline, ArgandTimeUs now, ArgandTimeUs delay)
{
    if (delay <= UINT64_MAX-now && (!deadline->scheduled || now+delay < deadline->at))
        *deadline = (ArgandDeadline){.scheduled=true,.at=now+delay};
}

ArgandResult argand_visual_branch_deadline(const ArgandVisualBranchOptions *options, ArgandTimeUs now, ArgandMotionPolicy motion,
                                           ArgandTimeUs interval, ArgandDeadline *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    uint32_t total;
    const ArgandResult valid = validate_options(options,motion,&total);
    if (valid != ARGAND_RESULT_OK) return valid;
    ArgandDeadline next = {0};
    if (now < options->start_us) next = (ArgandDeadline){.scheduled=true,.at=options->start_us};
    else {
        const ArgandTimeUs age = now-options->start_us;
        if (age < options->lifetime_us) {
            schedule_after(&next,now,options->lifetime_us-age);
            if (motion == ARGAND_MOTION_FULL) {
                schedule_after(&next,now,interval ? interval : 16000);
                if (revealed(options,total,age,motion) < total)
                    schedule_after(&next,now,options->reveal_us-age%options->reveal_us);
                if (options->flicker_us)
                    schedule_after(&next,now,options->flicker_us-age%options->flicker_us);
            }
        }
    }
    *out = next;
    return ARGAND_RESULT_OK;
}

typedef struct BranchPaint {
    ArgandPaintContext *paint;
    ArgandCellRect clip;
    ArgandVisualBranchSegment segment;
    ArgandByteView glyph;
    bool shared_start;
} BranchPaint;
typedef struct BranchDraw { ArgandPaintContext *paint; ArgandCellRect clip; ArgandByteView glyph; } BranchDraw;

static ArgandResult paint_cell(const void *opaque, int64_t x, int64_t y)
{
    const BranchPaint *draw = opaque;
    const ArgandVisualBranchSegment segment = draw->segment;
    if (draw->shared_start && x == segment.start.x && y == segment.start.y) return ARGAND_RESULT_OK;
    if (x < draw->clip.origin.x || y < draw->clip.origin.y ||
        x >= (int64_t)draw->clip.origin.x+draw->clip.size.columns ||
        y >= (int64_t)draw->clip.origin.y+draw->clip.size.rows) return ARGAND_RESULT_OK;
    return argand_paint_glyph(draw->paint,(ArgandCellPoint){(int32_t)x,(int32_t)y},draw->glyph,1,
                         (ArgandCellStyle){.foreground=segment.color});
}

static ArgandResult draw_segment(void *user, const ArgandVisualBranchSegment *segment, uint8_t parent_alpha)
{
    const BranchDraw *to = user;
    if (!segment->color.alpha) return ARGAND_RESULT_OK;
    const BranchPaint draw = {to->paint,to->clip,*segment,to->glyph,segment->parent_id != UINT32_MAX && parent_alpha};
    return argand_line_raster(segment->start,segment->end,to->clip,paint_cell,&draw);
}

ArgandResult argand_visual_branch_draw(const ArgandVisualBranchOptions *options, ArgandPaintContext *paint, ArgandTimeUs now,
                                       ArgandMotionPolicy motion, ArgandByteView glyph, ArgandWidthPolicy width)
{
    if (!paint) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult result = argand_particle_glyph_validate(glyph,width);
    if (result != ARGAND_RESULT_OK) return result;
    size_t count;
    /* Checked whole before anything is painted, as when the segments were sampled into an array first. */
    result = walk(options,now,motion,NULL,NULL,&count);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandCellRect clip = argand_paint_clip(paint);
    if (!clip.size.columns || !clip.size.rows) return ARGAND_RESULT_OK;
    BranchDraw draw = {paint,clip,glyph};
    return walk(options,now,motion,draw_segment,&draw,&count);
}
