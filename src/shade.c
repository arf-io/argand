#include "glyphs_internal.h"
#include "shade_internal.h"

#include "cell_fit_internal.h"

#include "component_internal.h"

ArgandShadeCell argand_shade_cell_at(const ArgandFrame *frame, size_t index)
{
    const FrameCell *cell = &frame->cells[index];
    ArgandShadeCell out = {.style={.background=cell->background.color}};
    if (cell->continuation || !cell->columns) return out;
    out.glyph = argand_frame_glyph_view(cell);
    out.columns = cell->columns;
    out.style.foreground = cell->foreground;
    return out;
}

ArgandResult argand_shade_write(ArgandFrame *stage, ArgandCellPoint at, int64_t limit, const ArgandShadeCell *cell,
                                FrameCarry carried, ArgandOwnerToken owner)
{
    if (cell->glyph.count && cell->columns != 1 && cell->columns != 2) return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t index = argand_frame_index(stage,at);
    const bool glyph = cell->glyph.count && (cell->columns == 1 || (int64_t)at.x+1 < limit);
    /* Background is per physical cell, so a background-only write keeps the
     * glyph a continuation belongs to. */
    if ((glyph && stage->cells[index].continuation) || (!glyph && stage->cells[index].columns))
        argand_frame_remove_glyph(stage,index,true);
    if (!glyph) {
        stage->cells[index].background = (ArgandCellBackground){.color=cell->style.background,
                                                                .owner=cell->style.background.alpha ? owner : 0};
        stage->cells[index].attached_background = false;
        return ARGAND_RESULT_OK;
    }
    if (cell->columns == 2 && !stage->cells[index+1].continuation && stage->cells[index+1].columns)
        argand_frame_remove_glyph(stage,index+1,true);
    const FrameCarry current = argand_frame_pen(stage);
    stage->link = carried.link;
    stage->letters = carried.letters;
    const ArgandResult result = argand_frame_set_glyph(stage,at,cell->glyph,cell->columns,cell->style,owner);
    stage->link = current.link;
    stage->letters = current.letters;
    return result;
}

static const ArgandMixRules stock_rules = {0};

static ArgandRgba opaque(ArgandRgba color)
{
    color.alpha = 255;
    return color;
}

ArgandShadeCell argand_shade_tint(ArgandShadeCell cell, ArgandRgba color, double alpha, bool flatten, const ArgandMixRules *rules)
{
    const ArgandRgba from = flatten ? argand_glyph_flatten(cell.glyph,cell.style,rules) : cell.style.background;
    cell.style.background = opaque(argand_rgba_mix(from,color,alpha,rules));
    return cell;
}

ArgandShadeCell argand_shade_glyph(ArgandShadeCell cell, ArgandByteView glyph, ArgandRgba color, double alpha, const ArgandMixRules *rules)
{
    const ArgandRgba under = argand_glyph_flatten(cell.glyph,cell.style,rules);
    return (ArgandShadeCell){.glyph=glyph,.columns=1,.style={.foreground=opaque(argand_rgba_mix(under,color,alpha,rules)),.background=under}};
}

static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }

static ArgandResult shade_region(const ArgandSurfaceView *view, ArgandCellRect local, ArgandTimeUs now, ArgandMotionPolicy motion,
                                 ArgandCellShade shade, void *context, ArgandOwnerToken owner)
{
    if (!view || !view->frame || !shade || (motion != ARGAND_MOTION_FULL && motion != ARGAND_MOTION_REDUCED))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandCellRect frame_clip;
    ArgandResult result = argand_surface_clip(view,&frame_clip);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandCellRect placed = {{(int32_t)((int64_t)view->bounds.origin.x+local.origin.x),
                                    (int32_t)((int64_t)view->bounds.origin.y+local.origin.y)},local.size};
    const ArgandCellRect clip = argand_shade_intersect(frame_clip,placed);
    if (!clip.size.columns || !clip.size.rows) return ARGAND_RESULT_OK;
    ArgandMixRules storage;
    const ArgandMixRules *rules = argand_styled_rules(view->frame->glyphs,&stock_rules,&storage);
    ArgandFrame stage;
    FrameCell was = {0};
    result = argand_frame_stage(view->frame,&stage);
    if (result != ARGAND_RESULT_OK) return result;
    for (int64_t y = clip.origin.y; y < argand_shade_bottom(clip) && result == ARGAND_RESULT_OK; ++y) {
        for (int64_t x = clip.origin.x; x < argand_shade_right(clip) && result == ARGAND_RESULT_OK; ++x) {
            const ArgandCellPoint view_local = {(int32_t)(x-view->bounds.origin.x),(int32_t)(y-view->bounds.origin.y)};
            double weight;
            result = argand_surface_coverage(view,view_local,&weight);
            if (result != ARGAND_RESULT_OK || !(weight > 0)) continue;
            const ArgandCellPoint at = {(int32_t)x,(int32_t)y};
            /* The first column of a wide glyph has written both grounds. What the second one had is still in the frame. */
            const size_t index = argand_frame_index(&stage,at);
            const bool second = stage.cells[index].continuation && view->frame->cells[index].continuation;
            ArgandShadeCell below = argand_shade_cell_at(&stage,index);
            const ArgandRgba given = below.style.background;
            if (second) below.style.background = view->frame->cells[index].background.color;
            const ArgandShadeSample sample = {
                .position={(int32_t)(x-placed.origin.x),(int32_t)(y-placed.origin.y)},.size=local.size,.now=now,.motion=motion,
                .below=below,.cell=view_local,.rules=rules,.glyphs=view->frame->glyphs
            };
            ArgandShadeCell out = sample.below;
            const FrameCarry carried = argand_frame_carried(&stage.cells[index]);
            /* Copied only where there is a picture: this is the loop over every cell. */
            const bool pictured = stage.cells[index].picture != 0;
            if (pictured) was = stage.cells[index];
            bool keep = true;
            result = shade(context,&sample,&out,&keep);
            if (second && same(out.style.background,below.style.background)) out.style.background = given;  /* Left alone: the first one's stays. */
            if (result == ARGAND_RESULT_OK && keep)
                result = argand_shade_write(&stage,at,argand_shade_right(clip),&out,argand_shade_same_glyph(&out,&sample.below) ? carried : argand_frame_pen(&stage),owner);
            if (result == ARGAND_RESULT_OK && keep && pictured) result = argand_frame_carry_picture(&stage,argand_frame_index(&stage,at),&stage,&was);
        }
    }
    if (result == ARGAND_RESULT_OK) argand_frame_publish(view->frame,&stage);
    else argand_frame_discard(&stage);
    return result;
}

ArgandResult argand_surface_shade(const ArgandSurfaceView *view, ArgandCellRect local, ArgandTimeUs now, ArgandMotionPolicy motion,
                                  ArgandCellShade shade, void *context, ArgandOwnerToken owner)
{
    return shade_region(view,local,now,motion,shade,context,owner);
}

ArgandResult argand_paint_shade(ArgandPaintContext *paint, ArgandCellRect local, ArgandCellShade shade, void *context)
{
    if (paint && paint->read_time) *paint->read_time = true;
    return paint ? shade_region(paint->surface,local,paint->now,paint->motion,shade,context,paint->owner)
                 : ARGAND_RESULT_INVALID_ARGUMENT;
}

const char argand_braille_glyphs[256][4] = {
    "\xe2\xa0\x80",
    "\xe2\xa0\x81",
    "\xe2\xa0\x82",
    "\xe2\xa0\x83",
    "\xe2\xa0\x84",
    "\xe2\xa0\x85",
    "\xe2\xa0\x86",
    "\xe2\xa0\x87",
    "\xe2\xa0\x88",
    "\xe2\xa0\x89",
    "\xe2\xa0\x8a",
    "\xe2\xa0\x8b",
    "\xe2\xa0\x8c",
    "\xe2\xa0\x8d",
    "\xe2\xa0\x8e",
    "\xe2\xa0\x8f",
    "\xe2\xa0\x90",
    "\xe2\xa0\x91",
    "\xe2\xa0\x92",
    "\xe2\xa0\x93",
    "\xe2\xa0\x94",
    "\xe2\xa0\x95",
    "\xe2\xa0\x96",
    "\xe2\xa0\x97",
    "\xe2\xa0\x98",
    "\xe2\xa0\x99",
    "\xe2\xa0\x9a",
    "\xe2\xa0\x9b",
    "\xe2\xa0\x9c",
    "\xe2\xa0\x9d",
    "\xe2\xa0\x9e",
    "\xe2\xa0\x9f",
    "\xe2\xa0\xa0",
    "\xe2\xa0\xa1",
    "\xe2\xa0\xa2",
    "\xe2\xa0\xa3",
    "\xe2\xa0\xa4",
    "\xe2\xa0\xa5",
    "\xe2\xa0\xa6",
    "\xe2\xa0\xa7",
    "\xe2\xa0\xa8",
    "\xe2\xa0\xa9",
    "\xe2\xa0\xaa",
    "\xe2\xa0\xab",
    "\xe2\xa0\xac",
    "\xe2\xa0\xad",
    "\xe2\xa0\xae",
    "\xe2\xa0\xaf",
    "\xe2\xa0\xb0",
    "\xe2\xa0\xb1",
    "\xe2\xa0\xb2",
    "\xe2\xa0\xb3",
    "\xe2\xa0\xb4",
    "\xe2\xa0\xb5",
    "\xe2\xa0\xb6",
    "\xe2\xa0\xb7",
    "\xe2\xa0\xb8",
    "\xe2\xa0\xb9",
    "\xe2\xa0\xba",
    "\xe2\xa0\xbb",
    "\xe2\xa0\xbc",
    "\xe2\xa0\xbd",
    "\xe2\xa0\xbe",
    "\xe2\xa0\xbf",
    "\xe2\xa1\x80",
    "\xe2\xa1\x81",
    "\xe2\xa1\x82",
    "\xe2\xa1\x83",
    "\xe2\xa1\x84",
    "\xe2\xa1\x85",
    "\xe2\xa1\x86",
    "\xe2\xa1\x87",
    "\xe2\xa1\x88",
    "\xe2\xa1\x89",
    "\xe2\xa1\x8a",
    "\xe2\xa1\x8b",
    "\xe2\xa1\x8c",
    "\xe2\xa1\x8d",
    "\xe2\xa1\x8e",
    "\xe2\xa1\x8f",
    "\xe2\xa1\x90",
    "\xe2\xa1\x91",
    "\xe2\xa1\x92",
    "\xe2\xa1\x93",
    "\xe2\xa1\x94",
    "\xe2\xa1\x95",
    "\xe2\xa1\x96",
    "\xe2\xa1\x97",
    "\xe2\xa1\x98",
    "\xe2\xa1\x99",
    "\xe2\xa1\x9a",
    "\xe2\xa1\x9b",
    "\xe2\xa1\x9c",
    "\xe2\xa1\x9d",
    "\xe2\xa1\x9e",
    "\xe2\xa1\x9f",
    "\xe2\xa1\xa0",
    "\xe2\xa1\xa1",
    "\xe2\xa1\xa2",
    "\xe2\xa1\xa3",
    "\xe2\xa1\xa4",
    "\xe2\xa1\xa5",
    "\xe2\xa1\xa6",
    "\xe2\xa1\xa7",
    "\xe2\xa1\xa8",
    "\xe2\xa1\xa9",
    "\xe2\xa1\xaa",
    "\xe2\xa1\xab",
    "\xe2\xa1\xac",
    "\xe2\xa1\xad",
    "\xe2\xa1\xae",
    "\xe2\xa1\xaf",
    "\xe2\xa1\xb0",
    "\xe2\xa1\xb1",
    "\xe2\xa1\xb2",
    "\xe2\xa1\xb3",
    "\xe2\xa1\xb4",
    "\xe2\xa1\xb5",
    "\xe2\xa1\xb6",
    "\xe2\xa1\xb7",
    "\xe2\xa1\xb8",
    "\xe2\xa1\xb9",
    "\xe2\xa1\xba",
    "\xe2\xa1\xbb",
    "\xe2\xa1\xbc",
    "\xe2\xa1\xbd",
    "\xe2\xa1\xbe",
    "\xe2\xa1\xbf",
    "\xe2\xa2\x80",
    "\xe2\xa2\x81",
    "\xe2\xa2\x82",
    "\xe2\xa2\x83",
    "\xe2\xa2\x84",
    "\xe2\xa2\x85",
    "\xe2\xa2\x86",
    "\xe2\xa2\x87",
    "\xe2\xa2\x88",
    "\xe2\xa2\x89",
    "\xe2\xa2\x8a",
    "\xe2\xa2\x8b",
    "\xe2\xa2\x8c",
    "\xe2\xa2\x8d",
    "\xe2\xa2\x8e",
    "\xe2\xa2\x8f",
    "\xe2\xa2\x90",
    "\xe2\xa2\x91",
    "\xe2\xa2\x92",
    "\xe2\xa2\x93",
    "\xe2\xa2\x94",
    "\xe2\xa2\x95",
    "\xe2\xa2\x96",
    "\xe2\xa2\x97",
    "\xe2\xa2\x98",
    "\xe2\xa2\x99",
    "\xe2\xa2\x9a",
    "\xe2\xa2\x9b",
    "\xe2\xa2\x9c",
    "\xe2\xa2\x9d",
    "\xe2\xa2\x9e",
    "\xe2\xa2\x9f",
    "\xe2\xa2\xa0",
    "\xe2\xa2\xa1",
    "\xe2\xa2\xa2",
    "\xe2\xa2\xa3",
    "\xe2\xa2\xa4",
    "\xe2\xa2\xa5",
    "\xe2\xa2\xa6",
    "\xe2\xa2\xa7",
    "\xe2\xa2\xa8",
    "\xe2\xa2\xa9",
    "\xe2\xa2\xaa",
    "\xe2\xa2\xab",
    "\xe2\xa2\xac",
    "\xe2\xa2\xad",
    "\xe2\xa2\xae",
    "\xe2\xa2\xaf",
    "\xe2\xa2\xb0",
    "\xe2\xa2\xb1",
    "\xe2\xa2\xb2",
    "\xe2\xa2\xb3",
    "\xe2\xa2\xb4",
    "\xe2\xa2\xb5",
    "\xe2\xa2\xb6",
    "\xe2\xa2\xb7",
    "\xe2\xa2\xb8",
    "\xe2\xa2\xb9",
    "\xe2\xa2\xba",
    "\xe2\xa2\xbb",
    "\xe2\xa2\xbc",
    "\xe2\xa2\xbd",
    "\xe2\xa2\xbe",
    "\xe2\xa2\xbf",
    "\xe2\xa3\x80",
    "\xe2\xa3\x81",
    "\xe2\xa3\x82",
    "\xe2\xa3\x83",
    "\xe2\xa3\x84",
    "\xe2\xa3\x85",
    "\xe2\xa3\x86",
    "\xe2\xa3\x87",
    "\xe2\xa3\x88",
    "\xe2\xa3\x89",
    "\xe2\xa3\x8a",
    "\xe2\xa3\x8b",
    "\xe2\xa3\x8c",
    "\xe2\xa3\x8d",
    "\xe2\xa3\x8e",
    "\xe2\xa3\x8f",
    "\xe2\xa3\x90",
    "\xe2\xa3\x91",
    "\xe2\xa3\x92",
    "\xe2\xa3\x93",
    "\xe2\xa3\x94",
    "\xe2\xa3\x95",
    "\xe2\xa3\x96",
    "\xe2\xa3\x97",
    "\xe2\xa3\x98",
    "\xe2\xa3\x99",
    "\xe2\xa3\x9a",
    "\xe2\xa3\x9b",
    "\xe2\xa3\x9c",
    "\xe2\xa3\x9d",
    "\xe2\xa3\x9e",
    "\xe2\xa3\x9f",
    "\xe2\xa3\xa0",
    "\xe2\xa3\xa1",
    "\xe2\xa3\xa2",
    "\xe2\xa3\xa3",
    "\xe2\xa3\xa4",
    "\xe2\xa3\xa5",
    "\xe2\xa3\xa6",
    "\xe2\xa3\xa7",
    "\xe2\xa3\xa8",
    "\xe2\xa3\xa9",
    "\xe2\xa3\xaa",
    "\xe2\xa3\xab",
    "\xe2\xa3\xac",
    "\xe2\xa3\xad",
    "\xe2\xa3\xae",
    "\xe2\xa3\xaf",
    "\xe2\xa3\xb0",
    "\xe2\xa3\xb1",
    "\xe2\xa3\xb2",
    "\xe2\xa3\xb3",
    "\xe2\xa3\xb4",
    "\xe2\xa3\xb5",
    "\xe2\xa3\xb6",
    "\xe2\xa3\xb7",
    "\xe2\xa3\xb8",
    "\xe2\xa3\xb9",
    "\xe2\xa3\xba",
    "\xe2\xa3\xbb",
    "\xe2\xa3\xbc",
    "\xe2\xa3\xbd",
    "\xe2\xa3\xbe",
    "\xe2\xa3\xbf"
};


/* Braille for a field that gives colors and no level to dot by: the brighter samples of a cell are its dots. */
static ArgandResult contrast_dots(const ArgandSubcellPaint *paint, ArgandSubcellQuery query, ArgandPoint corner, ArgandShadeCell *out)
{
    ArgandCellSamples samples = {0};
    for (unsigned k = 0; k < 8; ++k) {
        double level;
        query.position = (ArgandPoint){corner.x+(k%2+.5)/2,corner.y+(k/2+.5)/4};
        const ArgandResult result = paint->sample(paint->sample_context,&query,&samples.pixels[k].color,&level);
        if (result != ARGAND_RESULT_OK) return result;
    }
    ArgandSampledCell cell;
    const ArgandResult result = argand_cell_sample_with(&samples,(ArgandSampleOptions){.mode=ARGAND_GLYPHS_BRAILLE,.average=ARGAND_AVERAGE_LINEAR},&cell);
    if (result != ARGAND_RESULT_OK) return result;
    const unsigned mask = cell.glyph_size == 3 ? ((unsigned char)cell.glyph[1]&3u)<<6|((unsigned char)cell.glyph[2]&63u) : 0;
    *out = (ArgandShadeCell){.glyph={mask ? argand_braille_glyphs[mask] : " ",mask ? 3 : 1},.columns=1,.style=cell.style};
    return ARGAND_RESULT_OK;
}

/* Whether the samples differ by more than a smooth field does within a cell. */
static bool edged(const ArgandRgba *samples, size_t count)
{
    uint8_t low[4] = {255,255,255,255}, high[4] = {0,0,0,0};
    for (size_t k = 0; k < count; ++k) {
        const uint8_t c[4] = {samples[k].red,samples[k].green,samples[k].blue,samples[k].alpha};
        for (int i = 0; i < 4; ++i) {
            if (c[i] < low[i]) low[i] = c[i];
            if (c[i] > high[i]) high[i] = c[i];
        }
    }
    for (int i = 0; i < 4; ++i) if (high[i] - low[i] > 40) return true;
    return false;
}

ArgandResult argand_shade_subcells(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    const ArgandSubcellPaint *paint = context;
    if (!paint || !sample || !out || !keep || !paint->sample || !argand_glyphs_subcell(paint->layout)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const double x = sample->position.x, y = sample->position.y;
    ArgandSubcellQuery query = {.position={x+.5,y+.5},.size=sample->size,.now=sample->now,.motion=sample->motion};
    ArgandRgba first, second;
    double level;
    ArgandResult result;
    const ArgandGlyphStyle layout = argand_glyph_style_or(argand_glyph_style_or(sample->glyphs,paint->layout),ARGAND_GLYPHS_CELL);
    if (layout == ARGAND_GLYPHS_BRAILLE && paint->layout != ARGAND_GLYPHS_BRAILLE && !paint->threshold)
        return contrast_dots(paint,query,(ArgandPoint){x,y},out);
    switch (layout) {
    case ARGAND_GLYPHS_CELL:
        result = paint->sample(paint->sample_context,&query,&first,&level);
        if (result == ARGAND_RESULT_OK) *out = (ArgandShadeCell){.glyph={" ",1},.columns=1,.style={.foreground=paint->ink,.background=first}};
        return result;
    case ARGAND_GLYPHS_HALF_BLOCK:
    case ARGAND_GLYPHS_HALF_COLUMNS: {
        const bool upper = layout == ARGAND_GLYPHS_HALF_BLOCK;
        query.position = upper ? (ArgandPoint){x+.5,y+.25} : (ArgandPoint){x+.25,y+.5};
        result = paint->sample(paint->sample_context,&query,&first,&level);
        if (result != ARGAND_RESULT_OK) return result;
        query.position = upper ? (ArgandPoint){x+.5,y+.75} : (ArgandPoint){x+.75,y+.5};
        result = paint->sample(paint->sample_context,&query,&second,&level);
        if (result == ARGAND_RESULT_OK)
            *out = (ArgandShadeCell){.glyph={upper ? "\xe2\x96\x80" : "\xe2\x96\x8c",3},.columns=1,.style={.foreground=first,.background=second}};
        return result;
    }
    case ARGAND_GLYPHS_QUADRANT:
    case ARGAND_GLYPHS_SEXTANT:
    case ARGAND_GLYPHS_OCTANT:
    case ARGAND_GLYPHS_WEDGE:
    case ARGAND_GLYPHS_FINEST:
    case ARGAND_GLYPHS_SHAPES:
    case ARGAND_GLYPHS_GLOW:
    case ARGAND_GLYPHS_SHADES:
    case ARGAND_GLYPHS_SHAPES_SEXTANTS: {
        const uint32_t rows = layout == ARGAND_GLYPHS_QUADRANT ? 2 : layout == ARGAND_GLYPHS_SEXTANT ? 3 : 4;
        ArgandRgba samples[8];
        for (uint32_t k = 0; k < rows * 2; ++k) {
            query.position = (ArgandPoint){x+(k%2+.5)/2,y+(k/2+.5)/rows};
            result = paint->sample(paint->sample_context,&query,&samples[k],&level);
            if (result != ARGAND_RESULT_OK) return result;
        }
        *out = (ArgandShadeCell){.columns=1};
        const uint32_t set = argand_glyphs_fit_set(layout);
        if (!(set & (ARGAND_GLYPH_SET_WEDGES | ARGAND_GLYPH_SET_SHAPES | ARGAND_GLYPH_SET_GLOW | ARGAND_GLYPH_SET_SHADES | ARGAND_GLYPH_SET_SHAPES_SEXTANTS)) || !edged(samples,8))
            return argand_cell_fit_glyph(samples,(ArgandCellSize){2,rows},set,&out->glyph,&out->style);
        /* An edge goes through the cell: where it goes is seen at four times the points. */
        ArgandRgba fine[32];
        for (uint32_t k = 0; k < 32; ++k) {
            query.position = (ArgandPoint){x+(k%4+.5)/4,y+(k/4+.5)/8};
            result = paint->sample(paint->sample_context,&query,&fine[k],&level);
            if (result != ARGAND_RESULT_OK) return result;
        }
        return argand_cell_fit_glyph(fine,(ArgandCellSize){4,8},set,&out->glyph,&out->style);
    }
    default: {
        static const unsigned bits[8] = {1,8,2,16,4,32,64,128};
        unsigned mask = 0;
        for (unsigned k = 0; k < 8; ++k) {
            query.position = (ArgandPoint){x+(k%2+.5)/2,y+(k/2+.5)/4};
            result = paint->sample(paint->sample_context,&query,&first,&level);
            if (result != ARGAND_RESULT_OK) return result;
            double threshold = .5;
            if (paint->threshold) {
                result = paint->threshold(paint->threshold_context,sample->position,k,&threshold);
                if (result != ARGAND_RESULT_OK) return result;
            }
            if (level > threshold) mask |= bits[k];
        }
        query.position = (ArgandPoint){x+.5,y+.5};
        result = paint->sample(paint->sample_context,&query,&first,&level);
        if (result == ARGAND_RESULT_OK) *out = (ArgandShadeCell){.glyph={argand_braille_glyphs[mask],3},.columns=1,.style={.foreground=first,.background=paint->paper}};
        return result;
    }
    }
}
