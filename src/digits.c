#include <argand/plot.h>

#include "canvas_internal.h"
#include "plot_internal.h"
#include "property_internal.h"
#include "skin_internal.h"
#include "reading_internal.h"

#include <string.h>

enum { TEXT_LIMIT = 40 };
typedef struct Digits { ArgandAllocator allocator; ArgandDigitsOptions options; char text[TEXT_LIMIT]; } Digits;
typedef struct DigitsText { char characters[TEXT_LIMIT]; size_t count; uint32_t columns; } DigitsText;

ARGAND_DECLARE_ALIGNMENT(Digits);

enum { TOP=1, UPPER_RIGHT=2, LOWER_RIGHT=4, BOTTOM=8, LOWER_LEFT=16, UPPER_LEFT=32, MIDDLE=64 };
static const uint8_t segments[] = {
    TOP|UPPER_RIGHT|LOWER_RIGHT|BOTTOM|LOWER_LEFT|UPPER_LEFT,
    UPPER_RIGHT|LOWER_RIGHT,
    TOP|UPPER_RIGHT|MIDDLE|LOWER_LEFT|BOTTOM,
    TOP|UPPER_RIGHT|MIDDLE|LOWER_RIGHT|BOTTOM,
    UPPER_LEFT|MIDDLE|UPPER_RIGHT|LOWER_RIGHT,
    TOP|UPPER_LEFT|MIDDLE|LOWER_RIGHT|BOTTOM,
    TOP|UPPER_LEFT|MIDDLE|LOWER_LEFT|LOWER_RIGHT|BOTTOM,
    TOP|UPPER_RIGHT|LOWER_RIGHT,
    TOP|UPPER_RIGHT|LOWER_RIGHT|BOTTOM|LOWER_LEFT|UPPER_LEFT|MIDDLE,
    TOP|UPPER_RIGHT|LOWER_RIGHT|BOTTOM|UPPER_LEFT|MIDDLE
};

static uint32_t face_scale(const ArgandDigitsOptions *options)
{
    return options->scale ? options->scale : 1;
}

/* Characters are kept from the right, so slot zero is the leftmost. */
static DigitsText format(ArgandDigitsOptions options)
{
    DigitsText format = {0};
    if (options.text.count) {
        for (size_t i = 0; i < options.text.count; ++i)
            format.characters[format.count++] = options.text.data[options.text.count - 1 - i];
    }
    const bool negative = options.value < 0;
    uint64_t magnitude = negative ? 0 - (uint64_t)options.value : (uint64_t)options.value;
    unsigned index = 0;
    if (!options.text.count) do {
        if (index && index == options.fractional_digits)
            format.characters[format.count++] = '.';
        format.characters[format.count++] = (char)('0' + magnitude % 10);
        magnitude /= 10;
        ++index;
    } while (magnitude || index <= options.fractional_digits ||
             index < (unsigned)options.fractional_digits + options.minimum_digits);
    if (negative && !options.text.count) format.characters[format.count++] = '-';
    /* Cell faces advance by their slot and gap; the last gap is not kept. */
    const bool cells = options.face == ARGAND_DIGITS_BLOCKS || options.face == ARGAND_DIGITS_CELLS;
    const uint64_t slot = options.face == ARGAND_DIGITS_CELLS ? options.cells.columns : 4;
    const uint64_t gap = options.face == ARGAND_DIGITS_CELLS ? options.cells.gap : 1;
    uint64_t columns = 0;
    for (size_t i = 0; i < format.count; ++i) {
        /* The segments face gives every character a whole slot; strokes keep points one column wide. */
        const char character = format.characters[i];
        const bool narrow = character == '.' || (character == ':' && options.face == ARGAND_DIGITS_STROKES);
        columns += cells ? slot + gap : narrow ? 2u : 4u;
    }
    columns = cells ? (columns >= gap ? columns - gap : 0) : columns - 1;
    format.columns = columns > UINT32_MAX ? UINT32_MAX : (uint32_t)columns;
    if (options.face != ARGAND_DIGITS_SEGMENTS) {
        const uint64_t scaled = (uint64_t)format.columns * face_scale(&options);
        format.columns = scaled > UINT32_MAX ? UINT32_MAX : (uint32_t)scaled;
    }
    return format;
}

static uint32_t fit_extent(uint32_t value, ArgandExtentRange range)
{
    if (value < range.min) return range.min;
    return range.bounded && value > range.max ? range.max : value;
}

static ArgandResult measure(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const Digits *state = value;
    const DigitsText text = format(state->options);
    const uint64_t face_rows = state->options.face == ARGAND_DIGITS_CELLS ? state->options.cells.rows : 5;
    const uint64_t rows = state->options.face == ARGAND_DIGITS_SEGMENTS ? 5 : face_rows * face_scale(&state->options);
    *out = (ArgandCellSize){fit_extent(text.columns,bounds.columns),
                            fit_extent(rows > UINT32_MAX ? UINT32_MAX : (uint32_t)rows,bounds.rows)};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)value;
    (void)assigned;
    return argand_layout_child_count(context) ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OK;
}

static uint8_t segment_mask(char digit)
{
    return digit == '-' ? MIDDLE : digit >= '0' && digit <= '9' ? segments[digit-'0'] : 0;
}

static bool covered(char digit, int32_t x, int32_t y)
{
    if (digit == '.') return x == 0 && y == 4;
    if (digit == ':') return x == 0 && (y == 1 || y == 3);
    const uint8_t mask = segment_mask(digit);
    static const uint8_t row[5][3] = {
        {TOP,TOP,TOP}, {UPPER_LEFT,0,UPPER_RIGHT}, {MIDDLE,MIDDLE,MIDDLE},
        {LOWER_LEFT,0,LOWER_RIGHT}, {BOTTOM,BOTTOM,BOTTOM}
    };
    return (row[y][x] & mask) != 0;
}

static ArgandResult segment_ink(const Digits *state, ArgandPaintContext *paint, uint32_t slot, uint32_t segment,
                                ArgandRgba *color)
{
    *color = state->options.foreground;
    const ArgandDigitsInk ink = state->options.ink;
    if (!ink.color) return ARGAND_RESULT_OK;
    return ink.color(ink.user,(ArgandDigitsSegment){.slot=slot,.segment=segment,.now=argand_paint_time(paint),.motion=argand_paint_motion(paint)},color);
}

/* The stock blocks face: half-block strokes and full-cell verticals in a
 * four by five slot. Per segment: column, row, length and glyph. */
static const uint8_t block_strokes[7][4] = {{1,0,2,0},{3,1,1,2},{3,3,1,2},{1,4,2,1},{0,3,1,2},{0,1,1,2},{1,2,2,0}};

static ArgandGlyph block_glyph(const ArgandDigitsOptions *options, uint8_t kind)
{
    const ArgandGlyph *glyph = kind == 0 ? &options->low_glyph : kind == 1 ? &options->high_glyph : &options->glyph;
    return glyph->length ? *glyph : argand_glyph_text(kind == 0 ? "\xe2\x96\x84" : kind == 1 ? "\xe2\x96\x80" : "\xe2\x96\x88");
}

static ArgandResult block_cell(void *user, char character, uint32_t x, uint32_t y, ArgandDigitsCell *out)
{
    const ArgandDigitsOptions *options = user;
    const uint8_t mask = segment_mask(character);
    *out = (ArgandDigitsCell){.glyph={.utf8={0},.length=0},.segment=0};
    /* A point is an upper half on the baseline. A colon is an upper half over
     * a lower half, in the rows of the two verticals. */
    if (character == '.' || character == ':') {
        if (x != 1) return ARGAND_RESULT_OK;
        const bool upper = character == '.' ? y == 4 : y == 1, lower = character == ':' && y == 3;
        if (upper || lower) *out = (ArgandDigitsCell){.glyph=block_glyph(options,upper ? 1 : 0),.segment=7};
        return ARGAND_RESULT_OK;
    }
    for (uint32_t segment = 0; segment < 7; ++segment) {
        const uint8_t *stroke = block_strokes[segment];
        if (!(mask & (1u << segment)) || y != stroke[1] || x < stroke[0] || x >= (uint32_t)stroke[0] + stroke[2])
            continue;
        out->glyph = block_glyph(options,stroke[3]);
        out->segment = segment;
    }
    return ARGAND_RESULT_OK;
}

static ArgandDigitsCellFace cell_face(const ArgandDigitsOptions *options)
{
    if (options->face == ARGAND_DIGITS_CELLS) return options->cells;
    return (ArgandDigitsCellFace){.columns=4,.rows=5,.gap=1,.cell=block_cell,.user=(void *)options};
}

/* Each character's slot of face cells, every face cell repeated scale by
 * scale; one ink per slot and segment. */
static ArgandResult paint_cells(const Digits *state, const DigitsText *text, ArgandPaintContext *paint, ArgandCellSize size)
{
    const ArgandDigitsOptions *options = &state->options;
    const ArgandDigitsCellFace face = cell_face(options);
    const int64_t scale = face_scale(options);
    const int64_t advance = ((int64_t)face.columns + face.gap) * scale;
    for (size_t i = text->count; i; --i) {
        const uint32_t slot = (uint32_t)(text->count - i);
        const int64_t left = (int64_t)slot * advance;
        if (left >= size.columns) break;
        ArgandRgba inks[8];
        uint8_t known = 0;
        for (uint32_t fy = 0; fy < face.rows && (int64_t)fy * scale < size.rows; ++fy)
            for (uint32_t fx = 0; fx < face.columns && left + (int64_t)fx * scale < size.columns; ++fx) {
                ArgandDigitsCell cell;
                ArgandResult result = face.cell(face.user,text->characters[i-1],fx,fy,&cell);
                if (result != ARGAND_RESULT_OK || (cell.glyph.length && cell.segment > 7) || !argand_glyph_valid(cell.glyph))
                    return ARGAND_RESULT_CALLBACK_FAILED;
                if (!cell.glyph.length) continue;
                if (!(known & (1u << cell.segment))) {
                    result = segment_ink(state,paint,slot,cell.segment,&inks[cell.segment]);
                    if (result != ARGAND_RESULT_OK) return result;
                    known |= (uint8_t)(1u << cell.segment);
                }
                const ArgandRgba color = inks[cell.segment];
                if (!color.alpha) continue;
                for (int64_t y = fy * scale; y < (fy + 1) * scale && y < size.rows; ++y)
                    for (int64_t x = left + fx * scale; x < left + (fx + 1) * scale && x < size.columns; ++x) {
                        result = argand_paint_glyph(paint,(ArgandCellPoint){(int32_t)x,(int32_t)y},
                                                    (ArgandByteView){cell.glyph.utf8,cell.glyph.length},1,(ArgandCellStyle){.foreground=color,.background={0}});
                        if (result != ARGAND_RESULT_OK) return result;
                    }
            }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult segment_fill(const Digits *state, ArgandCanvas *canvas, ArgandPaintContext *paint, uint32_t slot,
                                 uint32_t segment, int64_t x, int64_t y, int64_t width, int64_t height)
{
    if (width <= 0 || height <= 0) return ARGAND_RESULT_OK;
    ArgandRgba color;
    const ArgandResult result = segment_ink(state,paint,slot,segment,&color);
    if (result != ARGAND_RESULT_OK || !color.alpha) return result;
    return argand_canvas_fill(canvas,(ArgandCellRect){{(int32_t)x,(int32_t)y},{(uint32_t)width,(uint32_t)height}},
                              (ArgandCanvasInk){.color=color});
}

/* Seven segments per character slot, in samples. Horizontal strokes keep
 * the top, the middle and the bottom. Vertical strokes fill between them
 * on the left and right edges of the digit. Neighbouring digits are one
 * whole cell apart, so their strokes never meet under any sampling; the
 * last digit keeps no gap, and a single digit fills the box. */
static ArgandResult paint_segments(const Digits *state, const DigitsText *text, ArgandPaintContext *paint, ArgandCellSize size)
{
    const ArgandDigitsOptions *options = &state->options;
    const uint64_t gap = text->count > 1 ? 1 : 0;
    const uint64_t slot_cells = (size.columns + gap) / text->count, digit_cells = slot_cells > gap ? slot_cells - gap : 0;
    if (digit_cells < 2 || size.columns > INT32_MAX/2 || size.rows > INT32_MAX/4) return ARGAND_RESULT_OK;
    const ArgandAllocator *allocator = state->allocator.allocate ? &state->allocator : NULL;
    ArgandCanvas *canvas;
    ArgandResult result = argand_canvas_create(allocator,(ArgandCellSize){2*size.columns,4*size.rows},&canvas);
    if (result != ARGAND_RESULT_OK) return result;
    const int64_t stroke = options->stroke ? options->stroke : 2;
    const int64_t height = 4 * (int64_t)size.rows, middle = height / 2;
    for (size_t i = text->count; i && result == ARGAND_RESULT_OK; --i) {
        const char digit = text->characters[i-1];
        const uint32_t slot = (uint32_t)(text->count - i);
        const int64_t left = (int64_t)slot * (int64_t)slot_cells * 2, right = left + (int64_t)digit_cells * 2 - stroke;
        if (digit == '.') {
            result = segment_fill(state,canvas,paint,slot,7,left,height - stroke,stroke,stroke);
            continue;
        }
        if (digit == ':') {
            /* Centered in its slot, on a cell boundary unless the samples are single dots. */
            int64_t x = left + ((int64_t)digit_cells * 2 - stroke) / 2;
            if (options->sampling != ARGAND_GLYPHS_BRAILLE) x -= x % 2;
            result = segment_fill(state,canvas,paint,slot,7,x,height / 4 - stroke / 2,stroke,stroke);
            if (result == ARGAND_RESULT_OK)
                result = segment_fill(state,canvas,paint,slot,7,x,3 * height / 4 - stroke / 2,stroke,stroke);
            continue;
        }
        const uint8_t mask = segment_mask(digit);
        for (uint32_t segment = 0; segment < 7 && result == ARGAND_RESULT_OK; ++segment) {
            if (!(mask & (1u << segment))) continue;
            if (segment == 0 || segment == 3 || segment == 6) {
                const int64_t y = segment == 0 ? 0 : segment == 3 ? height - stroke : middle;
                result = segment_fill(state,canvas,paint,slot,segment,left + stroke,y,right - left - stroke,stroke);
            } else {
                const bool upper = segment == 1 || segment == 5;
                const int64_t x = segment == 1 || segment == 2 ? right : left;
                const int64_t top = upper ? stroke : middle + stroke, bottom = upper ? middle : height - stroke;
                result = segment_fill(state,canvas,paint,slot,segment,x,top,stroke,bottom - top);
            }
        }
    }
    const ArgandCellRect clip = argand_paint_clip(paint);
    /* The wipe keeps samples whose center lies within the revealed width. */
    const double progress = argand_plot_reveal_at(options->reveal,argand_paint_time(paint),argand_paint_motion(paint));
    const ArgandChartCellRule rule = {.sample = {.mode=options->sampling,.average=options->average},.cell = options->cell_rule,
                                      .ground = options->ground,.background = options->background,
                                      .paint = options->sample_paint,.now = argand_paint_time(paint),
                                      .motion = argand_paint_motion(paint)};
    for (uint32_t y = 0; y < clip.size.rows && result == ARGAND_RESULT_OK; ++y) {
        for (uint32_t x = 0; x < clip.size.columns && result == ARGAND_RESULT_OK; ++x) {
            const ArgandCellPoint cell = {clip.origin.x + (int32_t)x,clip.origin.y + (int32_t)y};
            ArgandCellSamples samples = {0};
            for (unsigned i = 0; i < 8 && result == ARGAND_RESULT_OK; ++i) {
                if (progress < 1 && cell.x + (i%2 + .5) / 2 > progress * size.columns) continue;
                result = argand_canvas_pixel(canvas,(ArgandCellPoint){2*cell.x + (int32_t)(i%2),4*cell.y + (int32_t)(i/2)},
                                             &samples.pixels[i]);
            }
            if (result == ARGAND_RESULT_OK) result = argand_chart_cell(paint,cell,&samples,&rule);
        }
    }
    argand_canvas_destroy(canvas);
    return result;
}

static ArgandResult paint_digits(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Digits *state = value;
    const ArgandDigitsOptions options = state->options;
    const ArgandCellRect clip = argand_paint_clip(paint);
    if (!clip.size.columns || !clip.size.rows) return ARGAND_RESULT_OK;
    const bool beneath = options.face == ARGAND_DIGITS_SEGMENTS && options.ground.kind == ARGAND_PLOT_GROUND_BENEATH;
    ArgandResult result = beneath ? ARGAND_RESULT_OK : argand_paint_fill(paint,clip,options.background);
    if (result != ARGAND_RESULT_OK || (!options.foreground.alpha && !options.ink.color)) return result;
    if (options.face == ARGAND_DIGITS_SEGMENTS &&
        argand_plot_reveal_at(options.reveal,argand_paint_time(paint),argand_paint_motion(paint)) <= 0) return ARGAND_RESULT_OK;
    const ArgandCellStyle style = {.foreground=options.foreground,.background={0}};
    const ArgandByteView ink = argand_glyph_view(&options.glyph,options.ascii ? "#" : "\xe2\x96\x88");
    const DigitsText text = format(options);
    if (options.face == ARGAND_DIGITS_SEGMENTS) return paint_segments(state,&text,paint,size);
    if (options.face == ARGAND_DIGITS_BLOCKS || options.face == ARGAND_DIGITS_CELLS) return paint_cells(state,&text,paint,size);
    if (!options.foreground.alpha) return ARGAND_RESULT_OK;
    const int64_t scale = face_scale(&options);
    int64_t origin = 0;
    for (size_t i = text.count; i; --i) {
        const char digit = text.characters[i-1];
        const int32_t width = digit == '.' || digit == ':' ? 1 : 3;
        for (int64_t y = 0; y < 5 * scale && y < size.rows; ++y) {
            for (int64_t x = 0; x < width * scale && origin + x < size.columns; ++x) {
                if (!covered(digit,(int32_t)(x / scale),(int32_t)(y / scale))) continue;
                result = argand_paint_glyph(paint,(ArgandCellPoint){(int32_t)(origin + x),(int32_t)y},ink,1,style);
                if (result != ARGAND_RESULT_OK) return result;
            }
        }
        origin += (width + 1) * scale;
        if (origin >= size.columns) break;
    }
    return ARGAND_RESULT_OK;
}

static void dispose(void *value)
{
    Digits *state = value;
    const ArgandAllocator allocator = state->allocator;
    argand_release(&allocator,state,sizeof(*state),ARGAND_ALIGNMENT(Digits));
}

static ArgandResult read_number(const void *state, ArgandValue *out)
{
    *out = (ArgandValue){.kind=ARGAND_VALUE_I64,.as.i64=((const Digits *)state)->options.value};
    return ARGAND_RESULT_OK;
}

static void write_number(void *state, ArgandValue value, void *prepared, bool commit)
{
    (void)prepared;
    if (commit) ((Digits *)state)->options.value = value.as.i64;
}

static ArgandResult read_foreground(const void *state, ArgandValue *out)
{
    *out = (ArgandValue){.kind=ARGAND_VALUE_RGBA,.as.rgba=((const Digits *)state)->options.foreground};
    return ARGAND_RESULT_OK;
}

static ArgandResult read_background(const void *state, ArgandValue *out)
{
    *out = (ArgandValue){.kind=ARGAND_VALUE_RGBA,.as.rgba=((const Digits *)state)->options.background};
    return ARGAND_RESULT_OK;
}

static void write_foreground(void *state, ArgandValue value, void *prepared, bool commit)
{
    (void)prepared;
    if (commit) ((Digits *)state)->options.foreground = value.as.rgba;
}

static void write_background(void *state, ArgandValue value, void *prepared, bool commit)
{
    (void)prepared;
    if (commit) ((Digits *)state)->options.background = value.as.rgba;
}

static const ArgandPropertyDescriptor properties[] = {
    {.id=ARGAND_PROPERTY_VALUE,.kind=ARGAND_VALUE_I64,.invalidation=ARGAND_INVALIDATE_LAYOUT,.read=read_number,.prepare=NULL,.finish=write_number},
    {.id=ARGAND_PROPERTY_FOREGROUND,.kind=ARGAND_VALUE_RGBA,.invalidation=ARGAND_INVALIDATE_PAINT,.read=read_foreground,.prepare=NULL,.finish=write_foreground},
    {.id=ARGAND_PROPERTY_BACKGROUND,.kind=ARGAND_VALUE_RGBA,.invalidation=ARGAND_INVALIDATE_PAINT,.read=read_background,.prepare=NULL,.finish=write_background}
};

/* A segment ink with a cadence repaints on it. Plain digits never wake. */
static ArgandResult update(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    const ArgandDigitsOptions *options = &((const Digits *)value)->options;
    if (options->face == ARGAND_DIGITS_STROKES) return ARGAND_RESULT_OK;
    const ArgandTimeUs step = argand_plot_cadence(options->ink.color ? options->ink.repaint_us : 0,
                                                  options->face == ARGAND_DIGITS_SEGMENTS ? options->sample_paint :
                                                                                (ArgandPlotPaint){0});
    if (options->face == ARGAND_DIGITS_SEGMENTS) {
        const ArgandPlotReveal reveal = options->reveal;
        if (reveal.duration_us && info.now <= reveal.start_us + reveal.duration_us)
            reply->invalidate = ARGAND_INVALIDATE_PAINT;
        argand_plot_reveal_schedule(reveal,step,info,reply);
        return ARGAND_RESULT_OK;
    }
    if (!step || info.motion != ARGAND_MOTION_FULL) return ARGAND_RESULT_OK;
    if (step <= UINT64_MAX - info.now) reply->next = (ArgandDeadline){.scheduled=true,.at=info.now + step};
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static bool valid_options(const ArgandDigitsOptions *options)
{
    return options->face >= ARGAND_DIGITS_STROKES && options->face <= ARGAND_DIGITS_CELLS &&
           (options->face != ARGAND_DIGITS_CELLS ||
            (options->cells.cell && options->cells.columns && options->cells.rows)) &&
           (options->text.data || !options->text.count) &&
           argand_glyph_valid(options->low_glyph) && argand_glyph_valid(options->high_glyph) &&
           argand_sampling_valid(options->sampling) &&
           options->average >= ARGAND_AVERAGE_LINEAR && options->average <= ARGAND_AVERAGE_NEWEST &&
           options->minimum_digits <= 19 && options->stroke <= INT32_MAX && argand_glyph_valid(options->glyph) &&
           argand_plot_reveal_valid(options->reveal) && argand_plot_ground_valid(&options->ground) &&
           options->cell_rule >= ARGAND_CELL_RULE_MEAN && options->cell_rule <= ARGAND_CELL_RULE_BLOCK;
}

static void keep_text(Digits *state)
{
    const ArgandByteView text = state->options.text;
    if (text.count) memmove(state->text,text.data,text.count);
    state->options.text.data = text.count ? state->text : NULL;
}

static ArgandResult describe_digits(const void *value, ReadingContext *context, ArgandCellSize assigned)
{
    (void)assigned;
    const DigitsText shown = format(((const Digits *)value)->options);
    char text[TEXT_LIMIT];
    for (size_t i = 0; i < shown.count; ++i) text[i] = shown.characters[shown.count - 1 - i];
    return argand_reading_say(context, &(ReadingPart){.role = ARGAND_ROLE_TEXT, .name = {text, shown.count}});
}

static const ArgandComponentOps digits_ops = {.measure=measure,.layout=layout,.update=update,.paint=paint_digits,.event=NULL,.dispose=dispose};

ArgandResult argand_digits_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                 const ArgandDigitsOptions *options, ArgandNodeId *out)
{
    if (!tree || !out || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (!valid_options(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->fractional_digits > 18 || options->text.count > TEXT_LIMIT) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!argand_node_null(parent)) {
        const ArgandResult result = argand_node_validate(tree,parent);
        if (result != ARGAND_RESULT_OK) return result;
    }
    tree->busy = true;
    Digits *state = argand_allocate(&tree->allocator,sizeof(*state),ARGAND_ALIGNMENT(Digits));
    tree->busy = false;
    if (!state) return ARGAND_RESULT_ALLOCATION_FAILED;
    *state = (Digits){tree->allocator,*options,{0}};
    keep_text(state);
    ArgandNodeId node;
    const ArgandResult result = argand_tree_mount(tree,parent,&digits_ops,state,mount,&node);
    if (result == ARGAND_RESULT_OK) {
        argand_tree_describes(tree,node,describe_digits);
        argand_property_stock_table(tree,node,properties,sizeof(properties)/sizeof(*properties));
        *out = node;
    } else {
        tree->busy = true;
        dispose(state);
        tree->busy = false;
    }
    return result;
}

ArgandResult argand_digits_set(ArgandTree *tree, ArgandNodeId node, const ArgandDigitsOptions *options)
{
    if (!tree || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandResult result = argand_node_validate(tree,node);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandNode *mount = &tree->nodes[node.slot];
    if (mount->ops.paint != paint_digits || !valid_options(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->fractional_digits > 18 || options->text.count > TEXT_LIMIT) return ARGAND_RESULT_OUT_OF_RANGE;
    Digits *state = mount->state;
    state->options = *options;
    keep_text(state);
    mount->updated = false; /* A new ink cadence reschedules on the next tick. */
    argand_tree_dirty(tree,ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}
