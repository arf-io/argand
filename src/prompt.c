#include <argand/modal_edit.h>
#include <argand/prompt.h>

#include "skin_internal.h"
#include "clipboard_internal.h"
#include "controls_internal.h"
#include "editor_internal.h"

#include <math.h>
#include <string.h>
#include "argand_math.h"
#include "reading_internal.h"

enum { EFFECT_DEFAULT_LIMIT = 64 };

typedef struct Prompt {
    ArgandAllocator allocator;
    ArgandNodeId node;
    ArgandPromptOptions options;
    ArgandEditorKeyMap keys;
    ArgandEditorBinding *bindings;
    void *strings;             /* Owned copies of the labels, then their text. */
    size_t strings_bytes;
    ArgandInputEffect *queue;  /* Ring of undrained records. */
    size_t queue_capacity, queue_first, queue_count;
    uint64_t serial;
    ArgandControlPress press;
} Prompt;

ARGAND_DECLARE_ALIGNMENT(Prompt);
ARGAND_DECLARE_ALIGNMENT(ArgandInputEffect);
ARGAND_DECLARE_ALIGNMENT(ArgandEditorBinding);
ARGAND_DECLARE_ALIGNMENT(ArgandPromptLabel);

static const ArgandWidthPolicy width_policy = {.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO};

/* One document cluster placed on the prompt's text grid. */
typedef struct Placed {
    ArgandByteSpan source;
    int64_t x, y;              /* Grid column and row before scrolling. */
    uint8_t columns;
    bool hard_break, control;
} Placed;
ARGAND_DECLARE_ALIGNMENT(Placed);

typedef struct Layout {
    Placed *clusters;
    size_t count, capacity, caret_cluster;
    int64_t caret_x, caret_y, offset, top, shift, end_x, end_y;
    uint32_t columns, visible, wrapped, gutter, prefix;
    int64_t text_x, text_y;    /* Node-local origin of the text grid. */
} Layout;

static uint32_t mark_width(const ArgandMark *mark) { return argand_mark_columns(mark); }

static uint32_t digits(size_t value)
{
    uint32_t n = 1;
    while (value >= 10) { value /= 10; ++n; }
    return n;
}

static uint32_t gutter_columns(const ArgandPromptOptions *o, const ArgandText *text)
{
    if (!o->gutter.enabled) return 0;
    const ArgandByteView bytes = argand_text_bytes(text);
    size_t lines = 1;
    for (size_t i = 0; i < bytes.count; ++i) lines += bytes.data[i] == '\n';
    const uint32_t width = digits(lines) + 1;
    return width < o->gutter.min_columns ? o->gutter.min_columns : width;
}

static void release_layout(const Prompt *p, Layout *layout)
{
    if (layout->clusters)
        argand_release(&p->allocator,layout->clusters,layout->capacity*sizeof(Placed),
                       ARGAND_ALIGNMENT(Placed));
    layout->clusters = NULL;
}

/* Place every cluster for an assigned size. Marquee clusters advance one
 * row; growing clusters wrap before any cluster that would pass the text
 * width and after every hard break. The caret keeps the last column of a
 * marquee and the visible rows of a growing prompt. */
static ArgandResult lay_out(const Prompt *p, ArgandCellSize size, Layout *out)
{
    const ArgandPromptOptions *o = &p->options;
    const ArgandText *text = argand_editor_text(o->editor);
    const ArgandByteView bytes = argand_text_bytes(text);
    const size_t count = argand_text_cluster_count(text);
    *out = (Layout){0};
    out->clusters = argand_allocate(&p->allocator,(count ? count : 1)*sizeof(Placed),ARGAND_ALIGNMENT(Placed));
    if (!out->clusters) return ARGAND_RESULT_ALLOCATION_FAILED;
    out->capacity = count ? count : 1;
    out->gutter = gutter_columns(o,text);
    out->prefix = mark_width(&o->prefix);
    const int64_t used = (int64_t)o->insets.left + o->insets.right + out->gutter + out->prefix;
    out->columns = (int64_t)size.columns > used + 1 ? (uint32_t)(size.columns - used) : 1;
    out->text_x = (int64_t)o->insets.left + out->gutter + out->prefix;
    out->text_y = o->insets.top;
    const size_t caret = argand_editor_selection(o->editor).active.offset;
    out->caret_cluster = count;
    const bool grow = o->flow != ARGAND_PROMPT_MARQUEE, words = o->flow == ARGAND_PROMPT_GROW_WORDS;
    int64_t x = 0, y = 0;
    size_t units = 0;
    /* Word wrapping: the first cluster of the row, the first cluster of the word being placed, and whether the
     * last cluster was a space. A row that must break moves the word to the next row if a space precedes it. */
    size_t row_first = 0, word_first = 0;
    bool after_space = true;
    for (size_t i = 0; i < count; ++i) {
        ArgandTextCluster cluster;
        ArgandResult result = argand_text_cluster(text,i,&cluster);
        if (result != ARGAND_RESULT_OK) return result;
        const ArgandByteView glyph = {bytes.data + cluster.source.begin,cluster.source.end - cluster.source.begin};
        ArgandGlyphMetrics metrics;
        result = argand_glyph_measure(glyph,width_policy,&metrics);
        if (result != ARGAND_RESULT_OK) return result;
        /* Scalar units split the cluster: one column per scalar. */
        size_t at = cluster.source.begin;
        do {
            size_t next = cluster.source.end;
            if (o->unit == ARGAND_PROMPT_SCALAR) {
                uint32_t scalar;
                next = at;
                result = argand_utf8_decode(bytes,&next,&scalar);
                if (result != ARGAND_RESULT_OK) return result;
            }
            if (units == out->capacity) {
                Placed *grown = argand_allocate(&p->allocator,2*out->capacity*sizeof(Placed),ARGAND_ALIGNMENT(Placed));
                if (!grown) return ARGAND_RESULT_ALLOCATION_FAILED;
                memcpy(grown,out->clusters,out->capacity*sizeof(Placed));
                argand_release(&p->allocator,out->clusters,out->capacity*sizeof(Placed),ARGAND_ALIGNMENT(Placed));
                out->clusters = grown;
                out->capacity *= 2;
            }
            Placed *c = &out->clusters[units];
            c->source = (ArgandByteSpan){at,next};
            c->hard_break = metrics.presentation == ARGAND_GLYPH_LINE_BREAK;
            c->control = metrics.presentation == ARGAND_GLYPH_TAB || metrics.presentation == ARGAND_GLYPH_INVISIBLE ||
                (o->unit == ARGAND_PROMPT_SCALAR && (unsigned char)bytes.data[at] < 0x20 && !c->hard_break);
            c->columns = o->unit == ARGAND_PROMPT_SCALAR ? 1 : metrics.columns ? metrics.columns : 1;
            const bool space = next - at == 1 && bytes.data[at] == ' ';
            if (words) {
                if (!space && !c->hard_break && after_space) word_first = units;
                if (x && x + c->columns > out->columns && !space && !c->hard_break) {
                    if (word_first > row_first) {
                        /* Break after the spaces before this word: the word moves down with what it holds so far. */
                        const int64_t shift = word_first < units ? out->clusters[word_first].x : x;
                        for (size_t k = word_first; k < units; ++k) { out->clusters[k].x -= shift; out->clusters[k].y = y + 1; }
                        x -= shift;
                        ++y;
                        row_first = word_first;
                    }
                    if (x && x + c->columns > out->columns) { ++y; x = 0; row_first = word_first = units; }
                }
            } else if (grow && x && x + c->columns > out->columns) { ++y; x = 0; }
            if (out->caret_cluster == count && at >= caret) out->caret_cluster = units;
            c->x = x;
            c->y = y;
            if (grow && c->hard_break) { ++y; x = 0; row_first = word_first = units + 1; after_space = true; }
            else { x += c->columns; after_space = space; }
            ++units;
            at = next;
        } while (at < cluster.source.end);
    }
    const size_t total = units;
    if (out->caret_cluster == count) out->caret_cluster = total;
    bool wrapped_end = false;
    if (grow && x >= out->columns) { ++y; x = 0; wrapped_end = true; }
    out->count = total;
    out->end_x = x;
    out->end_y = y;
    out->caret_x = out->caret_cluster < total ? out->clusters[out->caret_cluster].x : x;
    out->caret_y = out->caret_cluster < total ? out->clusters[out->caret_cluster].y : y;
    if (grow && out->caret_cluster < total && out->caret_x &&
        out->caret_x + out->clusters[out->caret_cluster].columns > out->columns) {
        out->caret_x = 0;
        ++out->caret_y;
    }
    out->wrapped = (uint32_t)(y + 1);
    if (o->flow == ARGAND_PROMPT_MARQUEE) {
        out->visible = 1;
        if (o->show == ARGAND_PROMPT_SHOW_ALL)
            out->offset = out->caret_x - (int64_t)out->columns + 1 > 0 ? out->caret_x - out->columns + 1 : 0;
        else if (o->show == ARGAND_PROMPT_SHOW_BEFORE_CARET_TAIL)
            out->offset = out->caret_x - (int64_t)out->columns > 0 ? out->caret_x - out->columns : 0;
        else if (out->caret_x > out->columns)
            out->caret_x = out->columns;
        if (o->center) {
            const int64_t shown = o->show == ARGAND_PROMPT_SHOW_ALL ?
                (x < out->columns ? x : out->columns) : out->caret_x - out->offset;
            out->shift = ((int64_t)out->columns - shown) / 2;
        }
    } else {
        uint64_t rows = (uint64_t)out->wrapped - (o->size_by_text_rows && wrapped_end) + o->extra_rows;
        const uint32_t low = o->min_rows ? o->min_rows : 1, high = o->max_rows ? o->max_rows : UINT32_MAX;
        rows = rows < low ? low : rows > high ? high : rows;
        out->visible = (uint32_t)(rows ? rows : 1);
        const int64_t window = (int64_t)out->visible + o->overhang_rows;
        out->top = out->caret_y - window + 1 > 0 ? out->caret_y - window + 1 : 0;
    }
    return ARGAND_RESULT_OK;
}

/* Node-local cell of a placed grid position. */
static void grid_cell(const Layout *l, int64_t x, int64_t y, int64_t *cx, int64_t *cy)
{
    *cx = l->text_x + l->shift + x - l->offset;
    *cy = l->text_y + y - l->top;
}

static bool in_window(const Layout *l, int64_t x, int64_t y, uint8_t columns)
{
    return y >= l->top && y < l->top + (int64_t)l->visible && x >= l->offset &&
           x + columns <= l->offset + (int64_t)l->columns;
}

static ArgandResult measure_prompt(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds,
                                   ArgandCellSize *out)
{
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const Prompt *p = value;
    const uint32_t columns = bounds.columns.bounded ? bounds.columns.max : 80;
    Layout layout;
    const ArgandResult result = lay_out(p,(ArgandCellSize){columns,1},&layout);
    const uint32_t rows = p->options.insets.top + layout.visible + p->options.insets.bottom;
    release_layout(p,&layout);
    if (result != ARGAND_RESULT_OK) return result;
    *out = argand_control_fit((ArgandCellSize){columns,rows},bounds);
    return ARGAND_RESULT_OK;
}

static ArgandByteView glyph_view(const ArgandGlyph *glyph, const char *fallback)
{
    return glyph->length ? (ArgandByteView){glyph->utf8,glyph->length} : (ArgandByteView){fallback,strlen(fallback)};
}

static ArgandResult paint_run(ArgandPaintContext *paint, ArgandByteView text, int64_t x, int64_t y, uint32_t limit,
                              ArgandTint ink, const ArgandMixOptions *mix)
{
    if (ink.alpha <= 0 || y < 0 || y > INT32_MAX) return ARGAND_RESULT_OK;
    ArgandGraphemeIterator it;
    ArgandResult result = argand_grapheme_iterator_init(&it,text);
    uint32_t drawn = 0;
    for (; result == ARGAND_RESULT_OK && (!limit || drawn < limit); ++drawn, ++x) {
        ArgandByteSpan span;
        bool more;
        result = argand_grapheme_iterator_next(&it,&span,&more);
        if (result != ARGAND_RESULT_OK || !more) break;
        if (x < 0 || x > INT32_MAX) continue;
        result = argand_paint_mix_glyph(paint,(ArgandCellPoint){(int32_t)x,(int32_t)y},
                                        (ArgandByteView){text.data + span.begin,span.end - span.begin},ink.color,ink.alpha,mix);
    }
    return result;
}

static ArgandResult paint_labels(const Prompt *p, ArgandPaintContext *paint, ArgandCellSize size, bool above)
{
    for (size_t i = 0; i < p->options.label_count; ++i) {
        const ArgandPromptLabel *label = &p->options.labels[i];
        if (label->above != above) continue;
        const bool right = label->anchor == ARGAND_PROMPT_TOP_RIGHT || label->anchor == ARGAND_PROMPT_BOTTOM_RIGHT;
        const bool bottom = label->anchor == ARGAND_PROMPT_BOTTOM_LEFT || label->anchor == ARGAND_PROMPT_BOTTOM_RIGHT;
        const int64_t x = right ? (int64_t)size.columns - label->offset.x : label->offset.x;
        const int64_t y = bottom ? (int64_t)size.rows - label->offset.y : label->offset.y;
        const uint32_t room = x < (int64_t)size.columns ? (uint32_t)((int64_t)size.columns - (x > 0 ? x : 0)) : 0;
        const uint32_t limit = label->max_columns && label->max_columns < room ? label->max_columns : room;
        if (!limit) continue;
        ArgandByteView text = label->text;
        const ArgandModalEditor *modal = p->options.modal;
        if (modal && label->source == ARGAND_PROMPT_LABEL_MODE) {
            text = argand_modal_editor_mode_record(modal,argand_modal_editor_mode(modal))->label;
        } else if (modal && label->source == ARGAND_PROMPT_LABEL_STATUS) {
            if (argand_modal_editor_mode_record(modal,argand_modal_editor_mode(modal))->command_line) text = argand_modal_editor_command_line(modal);
            else if (argand_modal_editor_message(modal).count) text = argand_modal_editor_message(modal);
        }
        const ArgandResult result = paint_run(paint,text,x,y,limit,label->ink,&p->options.text_mix);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_border(const Prompt *p, ArgandPaintContext *paint, ArgandCellSize size)
{
    const ArgandPromptOptions *o = &p->options;
    if (!o->framed || size.columns < 1 || size.rows < 1 || o->border_ink.alpha <= 0) return ARGAND_RESULT_OK;
    const ArgandBorderGlyphs stock = argand_border_glyphs(ARGAND_BORDER_SQUARE);
    const ArgandByteView h = glyph_view(o->border.horizontal.length ? &o->border.horizontal : &stock.horizontal,"-");
    const ArgandByteView v = glyph_view(o->border.vertical.length ? &o->border.vertical : &stock.vertical,"|");
    const ArgandByteView corners[4] = {
        glyph_view(o->border.top_left.length ? &o->border.top_left : &stock.top_left,"+"),
        glyph_view(o->border.top_right.length ? &o->border.top_right : &stock.top_right,"+"),
        glyph_view(o->border.bottom_left.length ? &o->border.bottom_left : &stock.bottom_left,"+"),
        glyph_view(o->border.bottom_right.length ? &o->border.bottom_right : &stock.bottom_right,"+")};
    const int32_t right = (int32_t)size.columns - 1, bottom = (int32_t)size.rows - 1;
    const ArgandRgba c = o->border_ink.color;
    const double a = o->border_ink.alpha;
    ArgandResult r = ARGAND_RESULT_OK;
    for (int32_t x = 1; x < right && r == ARGAND_RESULT_OK; ++x) {
        r = argand_paint_mix_glyph(paint,(ArgandCellPoint){x,0},h,c,a,NULL);
        if (r == ARGAND_RESULT_OK && bottom > 0) r = argand_paint_mix_glyph(paint,(ArgandCellPoint){x,bottom},h,c,a,NULL);
    }
    for (int32_t y = 1; y < bottom && r == ARGAND_RESULT_OK; ++y) {
        r = argand_paint_mix_glyph(paint,(ArgandCellPoint){0,y},v,c,a,NULL);
        if (r == ARGAND_RESULT_OK && right > 0) r = argand_paint_mix_glyph(paint,(ArgandCellPoint){right,y},v,c,a,NULL);
    }
    if (r == ARGAND_RESULT_OK) r = argand_paint_mix_glyph(paint,(ArgandCellPoint){0,0},corners[0],c,a,NULL);
    if (r == ARGAND_RESULT_OK && right > 0) r = argand_paint_mix_glyph(paint,(ArgandCellPoint){right,0},corners[1],c,a,NULL);
    if (r == ARGAND_RESULT_OK && bottom > 0) {
        r = argand_paint_mix_glyph(paint,(ArgandCellPoint){0,bottom},corners[2],c,a,NULL);
        if (r == ARGAND_RESULT_OK && right > 0) r = argand_paint_mix_glyph(paint,(ArgandCellPoint){right,bottom},corners[3],c,a,NULL);
    }
    return r;
}

/* One sample of a prompt paint at a cell. */
static ArgandResult paint_at(const Prompt *p, const ArgandPaint *paint, int64_t x, int64_t y, double index, ArgandTimeUs now,
                             ArgandMotionPolicy motion, ArgandRgba *out)
{
    const ArgandPaintSample sample = {.x = (double)p->options.paint_origin.x + (double)x, .y = (double)p->options.paint_origin.y + (double)y,
                                      .elapsed_us = now, .motion = motion};
    return argand_paint_sample_index_rgba(paint,sample,index,(ArgandRgbaConversion){0},out);
}

static ArgandRgba ink_at(const Prompt *p, size_t cluster, int64_t x, int64_t y, ArgandTimeUs now, ArgandMotionPolicy motion, ArgandResult *result)
{
    ArgandRgba color = p->options.text.color;
    if (p->options.ink) *result = p->options.ink(p->options.ink_user,cluster,now,&color);
    else if (p->options.ink_paint)
        *result = paint_at(p,p->options.ink_paint,x,y,p->options.ink_index + p->options.ink_index_step * (double)cluster,now,motion,&color);
    return color;
}

static ArgandRgba solid(ArgandRgba color)
{
    color.alpha = 255;
    return color;
}

/* The fill paint and the stars, cell by cell, beneath everything else. */
static ArgandResult paint_material(const Prompt *p, ArgandPaintContext *paint, ArgandCellSize size, int64_t caret_row)
{
    const ArgandPromptOptions *o = &p->options;
    const ArgandTimeUs now = argand_paint_time(paint);
    const ArgandMotionPolicy motion = argand_paint_motion(paint);
    const ArgandTimeUs shown = motion == ARGAND_MOTION_FULL ? now : 0;
    for (uint32_t y = 0; y < size.rows; ++y)
        for (uint32_t x = 0; x < size.columns; ++x) {
            const ArgandCellRect cell = {{(int32_t)x,(int32_t)y},{1,1}};
            ArgandResult result = ARGAND_RESULT_OK;
            if (o->fill_paint) {
                ArgandRgba color;
                /* With bands, the caret's row is y = 0 of the paint, so a
                 * paint's focus on row 0 follows the caret. */
                const double index = o->fill_index_rows ? fabs((double)y - (double)caret_row) : 0;
                result = paint_at(p,o->fill_paint,x,o->fill_index_rows ? (int64_t)y - caret_row : (int64_t)y,index,now,motion,&color);
                const double alpha = (o->fill.alpha > 0 ? o->fill.alpha : 1) * color.alpha / 255.0;
                if (result == ARGAND_RESULT_OK && alpha > 0) result = argand_paint_mix_fill(paint,cell,solid(color),alpha,&o->fill_mix);
            }
            if (result == ARGAND_RESULT_OK && o->stars) {
                bool visible;
                uint32_t scalar;
                ArgandRgba color;
                double alpha;
                result = argand_cell_stars_sample(o->stars,shown,o->paint_origin.x + (int32_t)x,o->paint_origin.y + (int32_t)y,
                                                  &visible,&scalar,&color,&alpha);
                if (result == ARGAND_RESULT_OK && visible) {
                    char utf8[4];
                    size_t n = 0;
                    if (scalar < 0x80) utf8[n++] = (char)scalar;
                    else if (scalar < 0x800) { utf8[n++] = (char)(0xc0 | scalar >> 6); utf8[n++] = (char)(0x80 | (scalar & 63)); }
                    else if (scalar < 0x10000) { utf8[n++] = (char)(0xe0 | scalar >> 12); utf8[n++] = (char)(0x80 | (scalar >> 6 & 63)); utf8[n++] = (char)(0x80 | (scalar & 63)); }
                    else { utf8[n++] = (char)(0xf0 | scalar >> 18); utf8[n++] = (char)(0x80 | (scalar >> 12 & 63)); utf8[n++] = (char)(0x80 | (scalar >> 6 & 63)); utf8[n++] = (char)(0x80 | (scalar & 63)); }
                    result = argand_paint_mix_glyph(paint,cell.origin,(ArgandByteView){utf8,n},solid(color),alpha * color.alpha / 255.0,&o->text_mix);
                }
            }
            if (result != ARGAND_RESULT_OK) return result;
        }
    return ARGAND_RESULT_OK;
}

static ArgandResult hue_turn(ArgandRgba color, double turns, ArgandRgba *out)
{
    ArgandColor lab;
    ArgandResult r = argand_color_convert(argand_color_from_rgba(color),ARGAND_COLOR_OKLAB,ARGAND_GAMUT_CLIP,&lab);
    if (r != ARGAND_RESULT_OK) return r;
    const double angle = turns * 2 * 3.14159265358979323846, a = lab.channel[1], b = lab.channel[2];
    lab.channel[1] = a * argand_cos(angle) - b * argand_sin(angle);
    lab.channel[2] = a * argand_sin(angle) + b * argand_cos(angle);
    r = argand_color_to_rgba(lab,ARGAND_GAMUT_REDUCE_CHROMA,out);
    out->alpha = color.alpha;
    return r;
}

static ArgandResult paint_caret(const Prompt *p, ArgandPaintContext *paint, const Layout *l, ArgandCellSize size)
{
    const ArgandCaretOptions *c = &p->options.caret;
    if (p->options.modal) {
        const ArgandModalMode *mode = argand_modal_editor_mode_record(p->options.modal,argand_modal_editor_mode(p->options.modal));
        if (mode->own_caret) c = &mode->caret;
    }
    int64_t x, y;
    grid_cell(l,l->caret_x,l->caret_y,&x,&y);
    if (x < 0 || y < 0 || x >= size.columns || y >= size.rows || l->caret_y >= l->top + (int64_t)l->visible)
        return ARGAND_RESULT_OK;
    const ArgandTimeUs now = argand_paint_time(paint);
    const ArgandMotionPolicy motion = argand_paint_motion(paint);
    const bool full = motion == ARGAND_MOTION_FULL;
    ArgandCaretState state = {.now=now,.motion=motion,.cell={(int32_t)x,(int32_t)y},.under={0},.visible=true,.shape=c->shape,.glyph=c->glyph,.color=c->color,
                              .alpha=c->alpha ? c->alpha : 1,.tint_alpha=c->tint_alpha ? c->tint_alpha : .25};
    if (l->caret_cluster < l->count && !l->clusters[l->caret_cluster].hard_break &&
        !l->clusters[l->caret_cluster].control) {
        const Placed *under = &l->clusters[l->caret_cluster];
        state.under = (ArgandByteView){argand_text_bytes(argand_editor_text(p->options.editor)).data + under->source.begin,
                                       under->source.end - under->source.begin};
    }
    if (!state.glyph.length) state.glyph = argand_glyph_text("\xe2\x96\x8f");
    if (c->frames.count) {
        const uint64_t step = c->frames.step_us ? c->frames.step_us : 1;
        state.glyph = c->frames.glyphs[full ? (now / step) % c->frames.count : 0];
    }
    if (!state.color.alpha) state.color = argand_control_style_default().engaged.background;
    if (full && c->ink == ARGAND_CARET_INK_PULSE && c->ink_period_us) {
        const double phase = (double)(now % c->ink_period_us) / c->ink_period_us;
        state.color = argand_rgba_mix(c->color,c->secondary,.5 - .5 * argand_cos(phase * 2 * 3.14159265358979323846),NULL);
    } else if (full && c->ink == ARGAND_CARET_INK_CYCLE && c->ink_period_us) {
        const ArgandResult r = hue_turn(c->color,(double)(now % c->ink_period_us) / c->ink_period_us,&state.color);
        if (r != ARGAND_RESULT_OK) return r;
    }
    if (full && c->blink_us && (double)(now % c->blink_us) >= c->blink_us * c->duty) state.visible = false;
    if (c->style) {
        const ArgandResult r = c->style(c->user,&state);
        if (r != ARGAND_RESULT_OK) return r;
    }
    if (!state.visible && c->erase_hidden)
        return argand_paint_mix_glyph(paint,state.cell,(ArgandByteView){" ",1},state.color,1,&p->options.text_mix);
    if (!state.visible || state.shape == ARGAND_CARET_HIDDEN) return ARGAND_RESULT_OK;
    ArgandCaretShape shape = state.shape;
    if (shape == ARGAND_CARET_GLYPH_ON_SPACE)
        shape = !state.under.count || argand_glyph_ink(state.under).decorative ? ARGAND_CARET_GLYPH : ARGAND_CARET_TINT;
    if (shape == ARGAND_CARET_TINT) {
        ArgandMixOptions mix = p->options.fill_mix;
        mix.ink = ARGAND_MIX_INK_TINTED;
        mix.erase = ARGAND_MIX_ERASE_NONE;
        return argand_paint_mix_fill(paint,(ArgandCellRect){state.cell,{1,1}},state.color,state.tint_alpha,&mix);
    }
    return argand_paint_mix_glyph(paint,state.cell,glyph_view(&state.glyph," "),state.color,state.alpha,&p->options.text_mix);
}

static ArgandResult paint_prompt(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Prompt *p = value;
    const ArgandPromptOptions *o = &p->options;
    if (!size.columns || !size.rows) return ARGAND_RESULT_OK;
    ArgandResult result = ARGAND_RESULT_OK;
    Layout l;
    if (o->fill_paint || o->stars) {
        /* The caret's row is the focus row of a banded fill. */
        int64_t caret_row = 0;
        if (o->fill_index_rows) {
            result = lay_out(p,size,&l);
            if (result != ARGAND_RESULT_OK) return result;
            int64_t caret_column;
            grid_cell(&l,l.caret_x,l.caret_y,&caret_column,&caret_row);
            release_layout(p,&l);
        }
        result = paint_material(p,paint,size,caret_row);
    } else if (o->fill.alpha > 0)
        result = argand_paint_mix_fill(paint,(ArgandCellRect){{0,0},size},o->fill.color,o->fill.alpha,&o->fill_mix);
    if (result == ARGAND_RESULT_OK) result = paint_border(p,paint,size);
    if (result == ARGAND_RESULT_OK) result = paint_labels(p,paint,size,false);
    if (result != ARGAND_RESULT_OK) return result;
    result = lay_out(p,size,&l);
    const ArgandByteView bytes = argand_text_bytes(argand_editor_text(o->editor));
    const bool own_selection = o->selection.alpha > 0 || o->selection_paint;
    const ArgandEditorSelection selection = argand_editor_selection(o->editor);
    const size_t first = selection.anchor.offset < selection.active.offset ? selection.anchor.offset :
        selection.active.offset;
    const size_t last = selection.anchor.offset < selection.active.offset ? selection.active.offset :
        selection.anchor.offset;
    const ArgandTimeUs now = argand_paint_time(paint);
    for (size_t i = 0; result == ARGAND_RESULT_OK && i < l.count; ++i) {
        const Placed *c = &l.clusters[i];
        if (!in_window(&l,c->x,c->y,c->columns)) continue;
        if (o->show != ARGAND_PROMPT_SHOW_ALL && i >= l.caret_cluster) continue;
        if (c->hard_break && (o->flow != ARGAND_PROMPT_MARQUEE || !o->newline.length)) continue;
        int64_t x, y;
        grid_cell(&l,c->x,c->y,&x,&y);
        const ArgandCellPoint cell = {(int32_t)x,(int32_t)y};
        const bool chosen = c->source.begin >= first && c->source.begin < last;
        const ArgandRgba ink = ink_at(p,i,x,y,now,argand_paint_motion(paint),&result);
        if (result != ARGAND_RESULT_OK) break;
        /* A prompt that names no selection color shows what is selected in a third of its ink. */
        ArgandRgba selected = own_selection ? o->selection.color : ink;
        double selected_alpha = own_selection ? o->selection.alpha : .35;
        if (chosen && o->selection_paint) {
            result = paint_at(p,o->selection_paint,x,y,0,now,argand_paint_motion(paint),&selected);
            if (result != ARGAND_RESULT_OK) break;
            selected_alpha = (o->selection.alpha > 0 ? o->selection.alpha : 1) * selected.alpha / 255.0;
            selected = solid(selected);
        }
        if (chosen && !o->selection_above) {
            result = argand_paint_mix_fill(paint,(ArgandCellRect){cell,{c->columns,1}},selected,
                                           selected_alpha,&(ArgandMixOptions){.ink=ARGAND_MIX_INK_TINTED});
            if (result != ARGAND_RESULT_OK) break;
        }
        ArgandByteView glyph = {bytes.data + c->source.begin,c->source.end - c->source.begin};
        if (c->hard_break) glyph = (ArgandByteView){o->newline.utf8,o->newline.length};
        else if (c->control) glyph = (ArgandByteView){" ",1};
        /* A scalar that is a lone mark gets the dotted-circle base every
         * frame glyph needs (CONTRACTS.md). */
        char based[3 + 16];
        ArgandGlyphMetrics metrics;
        if (o->unit == ARGAND_PROMPT_SCALAR && !o->bare_marks && glyph.count <= 16 &&
            argand_glyph_measure(glyph,width_policy,&metrics) == ARGAND_RESULT_OK &&
            metrics.presentation == ARGAND_GLYPH_PRESENTATION_ISOLATED_MARK) {
            memcpy(based,"\xe2\x97\x8c",3);
            memcpy(based + 3,glyph.data,glyph.count);
            glyph = (ArgandByteView){based,glyph.count + 3};
        }
        result = argand_paint_mix_cell(paint,cell,glyph,(ArgandTint){.color=ink,.alpha=o->text.alpha},o->text_scrim,&o->text_mix);
        if (result == ARGAND_RESULT_OK && chosen && o->selection_above)
            result = argand_paint_mix_fill(paint,(ArgandCellRect){cell,{c->columns,1}},selected,
                                           selected_alpha,&(ArgandMixOptions){.ink=ARGAND_MIX_INK_TINTED});
    }
    const uint32_t drawn = o->flow == ARGAND_PROMPT_MARQUEE ? 1 :
        l.wrapped > l.top ? (l.visible < l.wrapped - (uint32_t)l.top ? l.visible : l.wrapped - (uint32_t)l.top) : 0;
    for (uint32_t row = 0; result == ARGAND_RESULT_OK && row < drawn; ++row) {
        const int64_t y = l.text_y + row;
        if (l.gutter) {
            char number[24];
            uint64_t value = (uint64_t)l.top + row + 1;
            size_t n = 0;
            char reversed[24];
            do { reversed[n++] = (char)('0' + value % 10); value /= 10; } while (value && n < 20);
            size_t k = 0;
            const size_t width = l.gutter - 1 < 20 ? l.gutter - 1 : 20;
            if (n < width) {
                k = width - n;
                memset(number,' ',k);
            }
            while (n) number[k++] = reversed[--n];
            number[k++] = ' ';
            result = paint_run(paint,(ArgandByteView){number,k},l.text_x - l.prefix - l.gutter,y,0,o->gutter.ink,&o->text_mix);
        }
        if (result == ARGAND_RESULT_OK && l.prefix && row == 0)
            result = paint_run(paint,(ArgandByteView){o->prefix.utf8,o->prefix.length},l.text_x - l.prefix,y,0,
                               o->prefix_ink,&o->text_mix);
    }
    if (result == ARGAND_RESULT_OK) result = paint_caret(p,paint,&l,size);
    release_layout(p,&l);
    if (result == ARGAND_RESULT_OK) result = paint_labels(p,paint,size,true);
    return result;
}

static ArgandResult update_prompt(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    const Prompt *p = value;
    const ArgandPromptOptions *given = &p->options;
    const ArgandTimeUs step = given->repaint_us ? given->repaint_us :
        given->fill_paint || given->selection_paint || given->ink_paint || given->stars ? ARGAND_FRAME_US : 0;
    if (!step || info.motion != ARGAND_MOTION_FULL) return ARGAND_RESULT_OK;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    const ArgandTimeUs wait = step - info.now % step;
    if (wait <= UINT64_MAX - info.now) reply->next = (ArgandDeadline){.scheduled=true,.at=info.now + wait};
    return ARGAND_RESULT_OK;
}

static void push_effect(Prompt *p, ArgandInputEffect effect)
{
    if (!p->queue_capacity) return;
    effect.serial = ++p->serial;
    if (p->queue_count == p->queue_capacity) {
        p->queue_first = (p->queue_first + 1) % p->queue_capacity;
        --p->queue_count;
    }
    p->queue[(p->queue_first + p->queue_count++) % p->queue_capacity] = effect;
}

/* Report the clusters inside the inserted byte range [begin, end). */
static ArgandResult report(Prompt *p, ArgandInputEffectKind kind, size_t begin, size_t end)
{
    const ArgandInputEffectOptions *e = &p->options.effects;
    if (!e->enabled || (kind == ARGAND_INPUT_PASTED && e->paste == ARGAND_PASTE_OFF)) return ARGAND_RESULT_OK;
    const ArgandTree *tree = p->node.tree;
    ArgandNodeGeometry geometry;
    ArgandResult result = argand_tree_geometry(tree,p->node,&geometry);
    if (result != ARGAND_RESULT_OK || !geometry.placed) return ARGAND_RESULT_OK;
    const ArgandCellSize frame = argand_frame_size(argand_tree_frame(tree));
    Layout l;
    result = lay_out(p,geometry.bounds.size,&l);
    if (result != ARGAND_RESULT_OK) {
        release_layout(p,&l);
        return result;
    }
    const ArgandByteView bytes = argand_text_bytes(argand_editor_text(p->options.editor));
    int64_t cx, cy;
    grid_cell(&l,l.caret_x,l.caret_y,&cx,&cy);
    cx += geometry.bounds.origin.x;
    cy += geometry.bounds.origin.y;
    size_t selected[2] = {SIZE_MAX,0}, total = 0;
    for (size_t i = 0; i < l.count; ++i) {
        const Placed *c = &l.clusters[i];
        if (c->source.begin < begin || c->source.begin >= end) continue;
        if (selected[0] == SIZE_MAX) selected[0] = i;
        selected[1] = i + 1;
        ++total;
    }
    const uint32_t limit = e->limit ? e->limit : EFFECT_DEFAULT_LIMIT;
    size_t skip = total > limit ? total - limit : 0;
    if (kind == ARGAND_INPUT_PASTED && e->paste == ARGAND_PASTE_BURST && total) skip = total - 1;
    const ArgandTimeUs at = tree->watermark;
    for (size_t i = selected[0]; selected[0] != SIZE_MAX && i < selected[1]; ++i) {
        const Placed *c = &l.clusters[i];
        if (c->source.begin < begin || c->source.begin >= end) continue;
        if (skip) { --skip; continue; }
        if (c->hard_break) continue;
        int64_t x, y;
        grid_cell(&l,c->x,c->y,&x,&y);
        x += geometry.bounds.origin.x;
        y += geometry.bounds.origin.y;
        if (x < 0 || y < 0 || x >= frame.columns || y >= frame.rows) { x = cx; y = cy; }
        x = x < 0 ? 0 : x >= frame.columns ? (int64_t)frame.columns - 1 : x;
        y = y < 0 ? 0 : y >= frame.rows ? (int64_t)frame.rows - 1 : y;
        const ArgandGlyph text = argand_glyph_utf8((ArgandByteView){bytes.data + c->source.begin,c->source.end - c->source.begin});
        push_effect(p,(ArgandInputEffect){.serial=0,.kind=kind,.at=at,.cell={(int32_t)x,(int32_t)y},.offset=c->source.begin,.text=text,.intensity=e->intensity});
    }
    if ((kind == ARGAND_INPUT_DELETED || kind == ARGAND_INPUT_SUBMITTED) && begin == end) {
        cx = cx < 0 ? 0 : cx >= frame.columns ? (int64_t)frame.columns - 1 : cx;
        cy = cy < 0 ? 0 : cy >= frame.rows ? (int64_t)frame.rows - 1 : cy;
        push_effect(p,(ArgandInputEffect){.serial=0,.kind=kind,.at=at,.cell={(int32_t)cx,(int32_t)cy},.offset=begin,.text={.utf8={0},.length=0},.intensity=e->intensity});
    }
    release_layout(p,&l);
    return ARGAND_RESULT_OK;
}

/* The boundary one visual row up or down: nearest row first, then nearest
 * column, then the leftmost and latest of equals. */
static ArgandResult prompt_row(void *user, size_t caret, int direction, size_t *out)
{
    const Prompt *p = user;
    ArgandNodeGeometry geometry;
    ArgandResult r = argand_tree_geometry(p->node.tree,p->node,&geometry);
    if (r != ARGAND_RESULT_OK) return r;
    Layout l;
    r = lay_out(p,geometry.bounds.size,&l);
    if (r != ARGAND_RESULT_OK) { release_layout(p,&l); return r; }
    const size_t end = argand_text_bytes(argand_editor_text(p->options.editor)).count;
    int64_t x = l.end_x, y = l.end_y;
    if (p->options.flow == ARGAND_PROMPT_MARQUEE) {
        /* One row: a row step moves by the text width in units. */
        size_t index = 0;
        while (index < l.count && l.clusters[index].source.begin < caret) ++index;
        const int64_t target = (int64_t)index + direction * (int64_t)l.columns;
        const size_t chosen = target <= 0 ? 0 : (size_t)target >= l.count ? l.count : (size_t)target;
        *out = chosen < l.count ? l.clusters[chosen].source.begin : end;
        release_layout(p,&l);
        return ARGAND_RESULT_OK;
    }
    for (size_t i = 0; i < l.count; ++i)
        if (l.clusters[i].source.begin >= caret) {
            x = l.clusters[i].x;
            y = l.clusters[i].y;
            break;
        }
    const int64_t want = y + direction;
    size_t best = caret;
    int64_t best_row = INT64_MAX, best_column = INT64_MAX, best_x = x;
    for (size_t i = 0; i <= l.count; ++i) {
        const int64_t cx = i < l.count ? l.clusters[i].x : l.end_x, cy = i < l.count ? l.clusters[i].y : l.end_y;
        if (direction < 0 ? cy >= y : cy <= y) continue;
        const int64_t dy = cy > want ? cy - want : want - cy, dx = cx > x ? cx - x : x - cx;
        if (dy < best_row || (dy == best_row && (dx < best_column || (dx == best_column && cx <= best_x)))) {
            best = i < l.count ? l.clusters[i].source.begin : end;
            best_row = dy;
            best_column = dx;
            best_x = cx;
        }
    }
    *out = best;
    release_layout(p,&l);
    return ARGAND_RESULT_OK;
}

static ArgandResult modal_event(Prompt *p, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    ArgandModalEditor *modal = p->options.modal;
    const ArgandEditorSelection before = argand_editor_selection(p->options.editor);
    const size_t start = before.anchor.offset < before.active.offset ? before.anchor.offset : before.active.offset;
    const uint64_t serial = argand_editor_change_serial(p->options.editor);
    const uint32_t mode = argand_modal_editor_mode(modal);
    const bool inserts = argand_modal_editor_mode_record(modal,mode)->inserts;
    const ArgandModalView view = {.row=prompt_row,.user=p};
    bool handled;
    const ArgandResult result = argand_modal_editor_input(modal,event,&view,&handled);
    if (result == ARGAND_RESULT_UNSUPPORTED_CAPABILITY || result == ARGAND_RESULT_OUT_OF_RANGE) {
        reply->consume = true;
        return ARGAND_RESULT_OK;
    }
    if (result != ARGAND_RESULT_OK) return result;
    if (!handled) return ARGAND_RESULT_OK;
    reply->consume = true;
    const bool changed = serial != argand_editor_change_serial(p->options.editor);
    reply->invalidate = changed ? ARGAND_INVALIDATE_LAYOUT : ARGAND_INVALIDATE_PAINT;
    if (changed) {
        const ArgandResult emitted = argand_control_emit(context,ARGAND_CONTROL_EDITOR_CHANGED,0);
        if (emitted != ARGAND_RESULT_OK) return emitted;
    }
    const size_t caret = argand_editor_selection(p->options.editor).active.offset;
    if (changed && inserts && caret > start)
        return report(p,event->kind == ARGAND_EVENT_PASTE ? ARGAND_INPUT_PASTED : ARGAND_INPUT_TYPED,start,caret);
    return ARGAND_RESULT_OK;
}

/* The document offset under a node-local cell: the cluster there, the end
 * of its row past the last cluster, or the document's ends outside it. */
static size_t offset_at(const Layout *l, size_t bytes, int64_t x, int64_t y)
{
    const int64_t gx = x - l->text_x - l->shift + l->offset, gy = y - l->text_y + l->top;
    if (gy < 0 || !l->count) return gy < 0 ? 0 : bytes;
    size_t row_end = bytes;
    bool on_row = false;
    for (size_t i = 0; i < l->count; ++i) {
        const Placed *c = &l->clusters[i];
        if (c->y > gy) return on_row ? row_end : c->source.begin;
        if (c->y < gy) continue;
        if (gx < c->x + (int64_t)c->columns) return c->source.begin;
        on_row = true;
        row_end = c->hard_break ? c->source.begin : c->source.end;
    }
    return on_row ? row_end : bytes;
}

/* Press places the caret, Shift+press and drag extend the selection. */
static ArgandResult prompt_pointer(Prompt *p, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    (void)argand_control_press(p->node,&p->press,event,reply);
    const bool down = event->kind == ARGAND_EVENT_POINTER_DOWN && reply->capture == ARGAND_CAPTURE_TAKE;
    const bool drag = event->kind == ARGAND_EVENT_POINTER_MOVE && reply->consume;
    const bool up = event->kind == ARGAND_EVENT_POINTER_UP && reply->capture == ARGAND_CAPTURE_RELEASE;
    if (!down && !drag && !up) return ARGAND_RESULT_OK;
    ArgandLocalPosition point;
    ArgandNodeGeometry geometry;
    if (!argand_component_local_position(context,&point) ||
        argand_tree_geometry(p->node.tree,p->node,&geometry) != ARGAND_RESULT_OK || !geometry.placed) return ARGAND_RESULT_OK;
    Layout l;
    ArgandResult result = lay_out(p,geometry.bounds.size,&l);
    if (result != ARGAND_RESULT_OK) {
        release_layout(p,&l);
        return result;
    }
    const size_t bytes = argand_text_bytes(argand_editor_text(p->options.editor)).count;
    const size_t offset = offset_at(&l,bytes,point.x,point.y);
    release_layout(p,&l);
    const ArgandEditorSelection before = argand_editor_selection(p->options.editor);
    const bool extend = !down || (event->data.pointer.modifiers & ARGAND_MOD_SHIFT);
    ArgandEditorSelection next = {.anchor = extend ? before.anchor : (ArgandCaret){.offset = offset}, .active = {.offset = offset}};
    if (!extend) next.anchor = next.active;
    result = argand_editor_set_selection(p->options.editor,next);
    if (result == ARGAND_RESULT_OUT_OF_RANGE || result == ARGAND_RESULT_INVALID_ARGUMENT) return ARGAND_RESULT_OK;
    if (result == ARGAND_RESULT_OK) reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
    return result;
}

/* Keys, text and paste. */
static ArgandResult prompt_input(Prompt *p, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    if (p->options.modal) return modal_event(p,context,event,reply);
    if (p->options.submit_on_enter && argand_control_key(event,true) == ARGAND_KEY_ENTER) {
        reply->consume = true;
        if (event->data.key.state != ARGAND_KEY_PRESS) return ARGAND_RESULT_OK;
        if (p->options.effects.submissions) {
            const size_t caret = argand_editor_selection(p->options.editor).active.offset;
            const ArgandResult r = report(p,ARGAND_INPUT_SUBMITTED,caret,caret);
            if (r != ARGAND_RESULT_OK) return r;
        }
        return argand_control_emit(context,ARGAND_CONTROL_EDITOR_SUBMITTED,0);
    }
    const ArgandEditorBinding *binding = event->kind == ARGAND_EVENT_KEY ? argand_editor_match_key(&p->keys,event->data.key) : NULL;
    const bool edit = event->kind != ARGAND_EVENT_KEY || (binding && binding->action != ARGAND_EDITOR_ACTION_MOVE &&
                      binding->action != ARGAND_EDITOR_ACTION_REGISTER_COPY);
    if (edit && argand_editor_is_read_only(p->options.editor)) return ARGAND_RESULT_OK;
    if (edit) {
        const ArgandResult r = argand_control_emit(context,ARGAND_CONTROL_EDITOR_CHANGED,0);
        if (r != ARGAND_RESULT_OK) return r;
    }
    const ArgandEditorSelection before = argand_editor_selection(p->options.editor);
    const size_t start = before.anchor.offset < before.active.offset ? before.anchor.offset : before.active.offset;
    const uint64_t serial = argand_editor_change_serial(p->options.editor);
    bool handled;
    ArgandResult result = argand_editor_input(p->options.editor,event,&p->keys,&handled);
    if (result == ARGAND_RESULT_UNSUPPORTED_CAPABILITY || result == ARGAND_RESULT_INVALID_ARGUMENT) {
        if (edit) argand_component_discard_pending_intents(context);
        return ARGAND_RESULT_OK;
    }
    if (result != ARGAND_RESULT_OK) return result;
    const bool changed = serial != argand_editor_change_serial(p->options.editor);
    if (edit && !changed) argand_component_discard_pending_intents(context);
    if (!handled) return ARGAND_RESULT_OK;
    reply->consume = true;
    reply->invalidate = changed ? ARGAND_INVALIDATE_LAYOUT : ARGAND_INVALIDATE_PAINT;
    if (!changed) return ARGAND_RESULT_OK;
    const size_t caret = argand_editor_selection(p->options.editor).active.offset;
    if (event->kind == ARGAND_EVENT_TEXT || event->kind == ARGAND_EVENT_PASTE)
        return report(p,event->kind == ARGAND_EVENT_PASTE ? ARGAND_INPUT_PASTED : ARGAND_INPUT_TYPED,start,caret);
    if (binding && (binding->action == ARGAND_EDITOR_ACTION_DELETE_PREVIOUS || binding->action == ARGAND_EDITOR_ACTION_DELETE_NEXT ||
                    binding->action == ARGAND_EDITOR_ACTION_DELETE_WORD_PREVIOUS ||
                    binding->action == ARGAND_EDITOR_ACTION_DELETE_WORD_NEXT) && p->options.effects.deletions)
        return report(p,ARGAND_INPUT_DELETED,caret,caret);
    if (binding && (binding->action == ARGAND_EDITOR_ACTION_NEWLINE || binding->action == ARGAND_EDITOR_ACTION_REGISTER_PASTE))
        return report(p,binding->action == ARGAND_EDITOR_ACTION_NEWLINE ? ARGAND_INPUT_TYPED : ARGAND_INPUT_PASTED,start,caret);
    return ARGAND_RESULT_OK;
}

/* A mode answers every key. With the clipboard a key it has no binding for, and that asks for the clipboard,
 * is left alone: the tree and the host answer it. */
static bool leaves_key(const Prompt *p, const ArgandKeyInput *key)
{
    ArgandEventKind wanted;
    if (!p->options.modal || !argand_clipboard_key(key,&wanted)) return false;
    const ArgandModalMode *mode = argand_modal_editor_mode_record(p->options.modal,argand_modal_editor_mode(p->options.modal));
    const uint32_t held = key->modifiers & ~(uint32_t)(ARGAND_MOD_CAPS_LOCK | ARGAND_MOD_NUM_LOCK);
    for (size_t i = 0; i < mode->count; ++i)
        if (mode->bindings[i].chord.key == key->key && mode->bindings[i].chord.modifiers == held) return false;
    return true;
}

static bool takes_text(const Prompt *p)
{
    ArgandModalEditor *modal = p->options.modal;
    return !argand_editor_is_read_only(p->options.editor) &&
           (!modal || argand_modal_editor_mode_record(modal,argand_modal_editor_mode(modal))->inserts);
}

/* A paste as the clipboard's: text, whatever it holds. A paste of nothing leaves what is selected, and is used. */
static ArgandResult prompt_paste(Prompt *p, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    ArgandEvent paste = *event;
    char *owned;
    ArgandResult result = argand_clipboard_clean(&p->allocator,argand_editor_is_single_line(p->options.editor),
                                                 event->data.text,&paste.data.text,&owned);
    if (result != ARGAND_RESULT_OK) return result;
    if (!paste.data.text.count) reply->consume = takes_text(p);
    else result = prompt_input(p,context,&paste,reply);
    argand_release(&p->allocator,owned,event->data.text.count,1);
    return result;
}

static ArgandResult event_prompt(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    Prompt *p = value;
    switch (event->kind) {
    case ARGAND_EVENT_POINTER_DOWN: case ARGAND_EVENT_POINTER_MOVE: case ARGAND_EVENT_POINTER_UP: case ARGAND_EVENT_POINTER_CANCEL:
        return prompt_pointer(p,context,event,reply);
    case ARGAND_EVENT_COPY: case ARGAND_EVENT_CUT: case ARGAND_EVENT_SELECT_ALL: {
        ArgandClipboardEdit edit;
        const ArgandResult result = argand_clipboard_edit(context,p->options.editor,p->options.modal,event,reply,&edit);
        if (result != ARGAND_RESULT_OK || !edit.changed || !p->options.effects.deletions) return result;
        const size_t caret = argand_editor_selection(p->options.editor).active.offset;
        return report(p,ARGAND_INPUT_DELETED,caret,caret);
    }
    case ARGAND_EVENT_KEY:
        return argand_event_clipboard(context) && leaves_key(p,&event->data.key) ? ARGAND_RESULT_OK : prompt_input(p,context,event,reply);
    case ARGAND_EVENT_TEXT: return prompt_input(p,context,event,reply);
    case ARGAND_EVENT_PASTE: return argand_event_clipboard(context) ? prompt_paste(p,context,event,reply) : prompt_input(p,context,event,reply);
    default: return ARGAND_RESULT_OK;
    }
}

static void release_owned(Prompt *p)
{
    if (p->bindings) argand_release(&p->allocator,p->bindings,p->keys.count*sizeof(*p->bindings),ARGAND_ALIGNMENT(ArgandEditorBinding));
    if (p->strings) argand_release(&p->allocator,p->strings,p->strings_bytes,ARGAND_ALIGNMENT(ArgandPromptLabel));
    p->bindings = NULL;
    p->strings = NULL;
}

static void dispose_prompt(void *value)
{
    Prompt *p = value;
    const ArgandAllocator allocator = p->allocator;
    release_owned(p);
    if (p->queue) argand_release(&allocator,p->queue,p->queue_capacity*sizeof(ArgandInputEffect),ARGAND_ALIGNMENT(ArgandInputEffect));
    argand_release(&allocator,p,sizeof(*p),ARGAND_ALIGNMENT(Prompt));
}

static ArgandResult describe_prompt(const void *value, ReadingContext *context, ArgandCellSize size)
{
    (void)size;
    const Prompt *p = value;
    const ReadingPart part = argand_reading_document(p->options.editor);
    return argand_reading_say(context,&part);
}

static const ArgandComponentOps prompt_ops = {.measure=measure_prompt,.layout=argand_control_leaf,.update=update_prompt,.paint=paint_prompt,.event=event_prompt,
                                              .dispose=dispose_prompt};

static bool tint_valid(ArgandTint t) { return isfinite(t.alpha) && t.alpha >= 0 && t.alpha <= 1; }

static ArgandResult validate(const ArgandPromptOptions *o)
{
    if (!o || !o->editor || o->flow > ARGAND_PROMPT_GROW_WORDS || o->unit > ARGAND_PROMPT_SCALAR || (o->label_count && !o->labels) ||
        (o->min_rows && o->max_rows && o->min_rows > o->max_rows) ||
        !tint_valid(o->fill) || !tint_valid(o->border_ink) || !tint_valid(o->prefix_ink) ||
        !tint_valid(o->text) || !tint_valid(o->text_scrim) || o->show > ARGAND_PROMPT_SHOW_BEFORE_CARET_HEAD ||
        !argand_mix_rules_valid(&o->text_mix.rules) || !tint_valid(o->selection) || !tint_valid(o->gutter.ink) ||
        o->fill_mix.ink > ARGAND_MIX_INK_ALL || o->fill_mix.erase > ARGAND_MIX_ERASE_ALL ||
        o->caret.shape > ARGAND_CARET_HIDDEN || o->caret.ink > ARGAND_CARET_INK_CYCLE ||
        !isfinite(o->caret.alpha) || o->caret.alpha < 0 || o->caret.alpha > 1 ||
        !isfinite(o->caret.tint_alpha) || o->caret.tint_alpha < 0 || o->caret.tint_alpha > 1 ||
        !isfinite(o->caret.duty) || o->caret.duty < 0 || o->caret.duty > 1 ||
        !argand_glyph_valid(o->caret.glyph) || !argand_glyph_valid(o->newline) ||
        !argand_glyph_pattern_valid(&o->caret.frames) || o->effects.paste > ARGAND_PASTE_OFF ||
        !isfinite(o->effects.intensity) || o->effects.intensity < 0 || o->effects.intensity > 1)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < o->label_count; ++i) {
        const ArgandPromptLabel *l = &o->labels[i];
        if (l->anchor > ARGAND_PROMPT_BOTTOM_RIGHT || !tint_valid(l->ink) || (l->text.count && !l->text.data) ||
            argand_utf8_validate(l->text,NULL) != ARGAND_RESULT_OK)
            return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    if (o->keys && o->keys->count && !o->keys->bindings) return ARGAND_RESULT_INVALID_ARGUMENT;
    if ((o->stars && !argand_cell_stars_valid(o->stars)) || !isfinite(o->ink_index) || !isfinite(o->ink_index_step))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    return ARGAND_RESULT_OK;
}

/* Copy options with owned labels, the caret's frames, the labels' text and
 * key bindings into p: one block holds the labels, then the frames, then
 * the text. */
static ArgandResult adopt(Prompt *p, const ArgandPromptOptions *options)
{
    if (options->label_count > SIZE_MAX / sizeof(ArgandPromptLabel)) return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t frames = options->caret.frames.count;
    size_t bytes = options->label_count * sizeof(ArgandPromptLabel);
    if (frames > (SIZE_MAX - bytes) / sizeof(ArgandGlyph)) return ARGAND_RESULT_OUT_OF_RANGE;
    bytes += frames * sizeof(ArgandGlyph);
    for (size_t i = 0; i < options->label_count; ++i) {
        if (options->labels[i].text.count > SIZE_MAX - bytes) return ARGAND_RESULT_OUT_OF_RANGE;
        bytes += options->labels[i].text.count;
    }
    void *strings = bytes ? argand_allocate(&p->allocator,bytes,ARGAND_ALIGNMENT(ArgandPromptLabel)) : NULL;
    if (bytes && !strings) return ARGAND_RESULT_ALLOCATION_FAILED;
    const size_t keys = options->keys ? options->keys->count : 0;
    ArgandEditorBinding *bindings = keys ? argand_allocate(&p->allocator,keys*sizeof(*bindings),ARGAND_ALIGNMENT(ArgandEditorBinding)) : NULL;
    if (keys && !bindings) {
        if (strings) argand_release(&p->allocator,strings,bytes,ARGAND_ALIGNMENT(ArgandPromptLabel));
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    const uint32_t capacity = options->effects.capacity ? options->effects.capacity : EFFECT_DEFAULT_LIMIT;
    if (capacity != p->queue_capacity) {
        ArgandInputEffect *queue = argand_allocate(&p->allocator,capacity*sizeof(ArgandInputEffect),ARGAND_ALIGNMENT(ArgandInputEffect));
        if (!queue) {
            if (strings) argand_release(&p->allocator,strings,bytes,ARGAND_ALIGNMENT(ArgandPromptLabel));
            if (bindings) argand_release(&p->allocator,bindings,keys*sizeof(*bindings),ARGAND_ALIGNMENT(ArgandEditorBinding));
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        size_t kept = 0;
        for (size_t i = 0; i < p->queue_count; ++i) {
            const size_t from = p->queue_count > capacity ? p->queue_count - capacity + i : i;
            if (from >= p->queue_count || kept == capacity) break;
            queue[kept++] = p->queue[(p->queue_first + from) % p->queue_capacity];
        }
        if (p->queue) argand_release(&p->allocator,p->queue,p->queue_capacity*sizeof(ArgandInputEffect),ARGAND_ALIGNMENT(ArgandInputEffect));
        p->queue = queue;
        p->queue_capacity = capacity;
        p->queue_first = 0;
        p->queue_count = kept;
    }
    release_owned(p);
    p->options = *options;
    /* Nothing to copy leaves strings NULL, and no offset is applied to it (undefined, even an offset of zero). */
    ArgandPromptLabel *labels = strings;
    ArgandGlyph *glyphs = strings ? (ArgandGlyph *)(void *)((char *)strings + options->label_count * sizeof(ArgandPromptLabel)) : NULL;
    if (frames) memcpy(glyphs,options->caret.frames.glyphs,frames * sizeof(*glyphs));
    p->options.caret.frames.glyphs = frames ? glyphs : NULL;
    char *text = glyphs ? (char *)glyphs + frames * sizeof(ArgandGlyph) : NULL;
    size_t at = 0;
    for (size_t i = 0; i < options->label_count; ++i) {
        const ArgandByteView t = options->labels[i].text;
        labels[i] = options->labels[i];
        if (t.count) memcpy(text + at,t.data,t.count);
        labels[i].text = (ArgandByteView){t.count ? text + at : NULL,t.count};
        at += t.count;
    }
    p->options.labels = options->label_count ? labels : NULL;
    p->strings = strings;
    p->strings_bytes = bytes;
    if (keys) memcpy(bindings,options->keys->bindings,keys*sizeof(*bindings));
    p->bindings = bindings;
    p->keys = (ArgandEditorKeyMap){.bindings=bindings,.count=keys,.registers=options->keys ? options->keys->registers : NULL};
    p->options.keys = NULL;
    return ARGAND_RESULT_OK;
}

ArgandPromptOptions argand_prompt_options_default(void)
{
    const ArgandControlStyle style = argand_control_style_default();
    ArgandPromptOptions o = {0};
    o.flow = ARGAND_PROMPT_MARQUEE;
    o.min_rows = o.max_rows = 1;
    o.text = (ArgandTint){.color=style.normal.foreground,.alpha=1};
    o.caret = (ArgandCaretOptions){.shape=ARGAND_CARET_TINT,.color=style.engaged.background,.alpha=1,.tint_alpha=1};
    return o;
}

ArgandResult argand_prompt_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                 const ArgandPromptOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree,parent,out);
    if (result != ARGAND_RESULT_OK) return result;
    result = validate(options);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    Prompt *p = argand_allocate(&tree->allocator,sizeof(*p),ARGAND_ALIGNMENT(Prompt));
    if (!p) {
        tree->busy = false;
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    *p = (Prompt){.allocator=tree->allocator};
    result = adopt(p,options);
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) {
        dispose_prompt(p);
        return result;
    }
    result = argand_tree_mount(tree,parent,&prompt_ops,p,mount,&p->node);
    if (result == ARGAND_RESULT_OK) {
        argand_tree_describes(tree,p->node,describe_prompt);
        *out = p->node;
    }
    else dispose_prompt(p);
    return result;
}

static ArgandResult lookup(ArgandTree *tree, ArgandNodeId node, Prompt **out)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&prompt_ops,&state);
    if (result == ARGAND_RESULT_OK) *out = state;
    return result;
}

ArgandResult argand_prompt_set(ArgandTree *tree, ArgandNodeId node, const ArgandPromptOptions *options)
{
    Prompt *p;
    ArgandResult result = lookup(tree,node,&p);
    if (result == ARGAND_RESULT_OK) result = validate(options);
    if (result == ARGAND_RESULT_OK) result = adopt(p,options);
    if (result == ARGAND_RESULT_OK) argand_tree_dirty(tree,ARGAND_INVALIDATE_LAYOUT);
    return result;
}

ArgandResult argand_prompt_draft(ArgandTree *tree, ArgandNodeId node, ArgandByteView text, size_t caret)
{
    Prompt *p;
    ArgandResult result = lookup(tree,node,&p);
    if (result != ARGAND_RESULT_OK) return result;
    if ((text.count && !text.data) || argand_utf8_validate(text,NULL) != ARGAND_RESULT_OK || caret > text.count)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandEditor *editor = p->options.editor;
    const ArgandByteView old = argand_text_bytes(argand_editor_text(editor));
    size_t prefix = 0, suffix = 0;
    while (prefix < text.count && prefix < old.count && text.data[prefix] == old.data[prefix]) ++prefix;
    while (suffix < text.count - prefix && suffix < old.count - prefix &&
           text.data[text.count - 1 - suffix] == old.data[old.count - 1 - suffix]) ++suffix;
    ArgandEditorSelection whole = argand_editor_selection(editor);
    whole.anchor.offset = 0;
    whole.active.offset = old.count;
    result = argand_editor_set_selection(editor,whole);
    if (result == ARGAND_RESULT_OK) result = argand_editor_replace_selection(editor,text);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandEditorSelection place = argand_editor_selection(editor);
    place.anchor.offset = place.active.offset = caret;
    result = argand_editor_set_selection(editor,place);
    if (result != ARGAND_RESULT_OK) return result;
    argand_tree_dirty(tree,ARGAND_INVALIDATE_LAYOUT);
    return report(p,ARGAND_INPUT_DRAFTED,prefix,text.count - suffix);
}

ArgandResult argand_prompt_input_effects(ArgandTree *tree, ArgandNodeId node, ArgandInputEffect *out, size_t capacity, size_t *count)
{
    Prompt *p;
    const ArgandResult result = lookup(tree,node,&p);
    if (result != ARGAND_RESULT_OK) return result;
    if (!count || (capacity && !out)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!out) {
        *count = p->queue_count;
        return ARGAND_RESULT_OK;
    }
    const size_t n = capacity < p->queue_count ? capacity : p->queue_count;
    for (size_t i = 0; i < n; ++i) out[i] = p->queue[(p->queue_first + i) % p->queue_capacity];
    p->queue_first = (p->queue_first + n) % (p->queue_capacity ? p->queue_capacity : 1);
    p->queue_count -= n;
    *count = n;
    return ARGAND_RESULT_OK;
}
