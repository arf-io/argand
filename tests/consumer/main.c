#include <argand/animation.h>
#include <argand/frame.h>
#include <argand/motion.h>
#include <argand/paint_sample.h>
#include <argand/surface.h>
#include <argand/canvas.h>
#include <argand/text_layout.h>
#include <stdio.h>

static int place_cluster(ArgandByteView input)
{
    ArgandText *text = NULL;
    ArgandFrame *frame = NULL;
    int status = 4;
    if (argand_text_create(NULL, input, &text) != ARGAND_RESULT_OK ||
        argand_frame_create(NULL, (ArgandCellSize){2, 1}, &frame) != ARGAND_RESULT_OK)
        goto cleanup;
    ArgandTextCluster cluster;
    if (argand_text_cluster(text, 1, &cluster) != ARGAND_RESULT_OK) goto cleanup;
    const ArgandByteView bytes = argand_text_bytes(text);
    const ArgandByteView glyph = {bytes.data + cluster.source.begin,
                             cluster.source.end - cluster.source.begin};
    ArgandGlyphMetrics metrics;
    const ArgandWidthPolicy policy = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO};
    const ArgandCellStyle style = {{250, 250, 250, 255}, {0, 0, 0, 255}};
    if (argand_glyph_measure(glyph, policy, &metrics) != ARGAND_RESULT_OK ||
        metrics.presentation != ARGAND_GLYPH_PRESENTATION_EMOJI || metrics.columns != 2 ||
        argand_frame_set_glyph(frame, (ArgandCellPoint){0, 0}, glyph, metrics.columns, style, 11) !=
            ARGAND_RESULT_OK)
        goto cleanup;

    argand_text_destroy(text);
    text = NULL;
    ArgandCellView cell;
    if (argand_frame_cell(frame, (ArgandCellPoint){1, 0}, &cell) == ARGAND_RESULT_OK &&
        cell.owner == 11 && cell.lead.x == 0 && cell.glyph_columns == 2 &&
        cell.glyph.count == 11 && (unsigned char)cell.glyph.data[0] == 0xf0)
        status = 0;
cleanup:
    argand_frame_destroy(frame);
    argand_text_destroy(text);
    return status;
}

static bool analyze_text(void)
{
    static const char mixed[] = "A \xd7\x90\xd7\x91";
    const ArgandByteView source = {mixed, sizeof(mixed) - 1};
    ArgandLineBreak breaks[2];
    ArgandScriptRun runs[2];
    size_t count;
    return argand_line_breaks(NULL, source, breaks, 2, &count) == ARGAND_RESULT_OK &&
        count == 2 && breaks[0].offset == 2 && !breaks[0].mandatory &&
        breaks[1].offset == source.count && breaks[1].mandatory &&
        argand_script_runs(NULL, source, runs, 2, &count) == ARGAND_RESULT_OK &&
        count == 2 && runs[0].source.end == 2 && runs[1].source.end == source.count &&
        runs[1].script[0] == 'H' && runs[1].script[3] == 'r';
}

static bool layout_unicode(void)
{
    const ArgandByteView mixed = {"e\xcc\x81\xe4\xb8\xad\n\xd7\x90\xd7\x91", 11};
    const ArgandTextLayoutOptions options = {
        .width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_WORD,
        .align = ARGAND_TEXT_ALIGN_START, .base_direction = ARGAND_DIRECTION_AUTO, .tab_stop = 4
    };
    ArgandTextLayout *layout;
    if (argand_text_layout_create_borrowed(NULL, mixed, &options, &layout) != ARGAND_RESULT_OK)
        return false;
    const ArgandCellSize size = argand_text_layout_size(layout);
    ArgandClusterView glyph;
    ArgandCaret caret;
    ArgandCellPoint edge;
    const bool ok = size.columns == 3 && size.rows == 2 &&
        argand_text_layout_cluster_count(layout) == 4 &&
        argand_text_layout_cluster(layout, 1, &glyph) == ARGAND_RESULT_OK &&
        glyph.source.begin == 3 && glyph.source.end == 6 && glyph.columns == 2 &&
        argand_text_layout_cluster(layout, 2, &glyph) == ARGAND_RESULT_OK &&
        glyph.source.begin == 9 && glyph.position.x == 1 && glyph.position.y == 1 &&
        argand_text_layout_hit(layout, (ArgandCellPoint){2, 0}, &caret) == ARGAND_RESULT_OK &&
        caret.offset == 6 && caret.affinity == ARGAND_CARET_TRAILING &&
        argand_text_layout_caret_position(layout, caret, &edge) == ARGAND_RESULT_OK &&
        edge.x == 3 && edge.y == 0;
    argand_text_layout_destroy(layout);
    return ok;
}

static bool sample_gradient(void)
{
    const ArgandGradientStop stops[] = {
        {0, argand_color_from_rgba((ArgandRgba){0, 0, 0, 255}), ARGAND_LINEAR},
        {1, argand_color_from_rgba((ArgandRgba){255, 255, 255, 255}), ARGAND_LINEAR}
    };
    const ArgandPaint paint = {
        .kind = ARGAND_PAINT_GRADIENT,
        .field = {.pattern = ARGAND_PAINT_LINEAR, .scale_x = 10, .scale_y = 1},
        .content.gradient = {stops, 2, ARGAND_PAINT_PAD,
                             {ARGAND_COLOR_LINEAR_SRGB, ARGAND_GAMUT_REJECT,
                              ARGAND_HUE_SHORTER, ARGAND_ALPHA_PREMULTIPLIED}},
        .opacity = .5
    };
    ArgandRgba rgba;
    return argand_paint_sample_rgba(&paint, (ArgandPaintSample){5, 0, 0, ARGAND_MOTION_FULL},
                                    ARGAND_GAMUT_REJECT, &rgba) == ARGAND_RESULT_OK &&
        rgba.red == 188 && rgba.green == 188 && rgba.blue == 188 && rgba.alpha == 128;
}

static bool place_offscreen_text(void)
{
    ArgandFrame *frame = NULL, *source = NULL;
    ArgandSurfaceView root, viewport;
    bool ok = false;
    const ArgandByteView glyph = {"\xe7\x95\x8c", 3};
    const ArgandCellStyle style = {{240, 250, 250, 255}, {0, 0, 255, 255}};
    if (argand_frame_create(NULL, (ArgandCellSize){4, 1}, &frame) != ARGAND_RESULT_OK ||
        argand_frame_create(NULL, (ArgandCellSize){2, 1}, &source) != ARGAND_RESULT_OK ||
        argand_frame_set_glyph(source, (ArgandCellPoint){0, 0}, glyph, 2, style, 7) != ARGAND_RESULT_OK ||
        argand_surface_root(frame, &root) != ARGAND_RESULT_OK ||
        argand_surface_child(&root, (ArgandCellRect){{1, 0}, {2, 1}}, NULL, &viewport) != ARGAND_RESULT_OK)
        goto cleanup;

    ArgandSurfaceLayer layer = {.source = source, .region = {{0, 0}, {2, 1}}, .position = {-1, 0},
                                .opacity = 1, .owners = ARGAND_SURFACE_OWNERS_SHARED};
    ArgandCellView visible;
    if (argand_surface_compose(&viewport, &layer, 1) != ARGAND_RESULT_OK ||
        argand_frame_cell(frame, (ArgandCellPoint){1, 0}, &visible) != ARGAND_RESULT_OK ||
        visible.glyph_columns != 0 || visible.style.background.blue != 255 || visible.owner != 7)
        goto cleanup;

    layer.position.x = 0;
    ok = argand_surface_compose(&viewport, &layer, 1) == ARGAND_RESULT_OK &&
        argand_frame_cell(frame, (ArgandCellPoint){2, 0}, &visible) == ARGAND_RESULT_OK &&
        visible.glyph_columns == 2 && visible.glyph.count == 3 &&
        visible.lead.x == 1 && visible.owner == 7;
cleanup:
    argand_frame_destroy(source);
    argand_frame_destroy(frame);
    return ok;
}

static bool draw_subcells(void)
{
    ArgandCanvas *canvas = NULL;
    ArgandFrame *frame = NULL;
    const ArgandCanvasInk ink = {{130, 170, 255, 255}, 42, NULL};
    ArgandCellView cell;
    const bool ok = argand_canvas_create(NULL, (ArgandCellSize){2, 4}, &canvas) == ARGAND_RESULT_OK &&
        argand_canvas_line(canvas, (ArgandCellPoint){0, 0}, (ArgandCellPoint){1, 3}, ink) == ARGAND_RESULT_OK &&
        argand_canvas_render(canvas, ARGAND_SAMPLE_BRAILLE, NULL, &frame) == ARGAND_RESULT_OK &&
        argand_frame_cell(frame, (ArgandCellPoint){0, 0}, &cell) == ARGAND_RESULT_OK &&
        cell.glyph.count == 3 && (unsigned char)cell.glyph.data[0] == 0xe2 &&
        (unsigned char)cell.glyph.data[1] == 0xa2 && (unsigned char)cell.glyph.data[2] == 0xa3 &&
        cell.style.foreground.blue == 255 && cell.owner == 42;
    argand_frame_destroy(frame);
    argand_canvas_destroy(canvas);
    return ok;
}

int main(void) {
    const ArgandPoint points[] = {{0, 0}, {30, 0}, {30, 10}};
    ArgandPath path = {points, 3, 0, ARGAND_ONCE};
    ArgandTween movement = {0, 40, 1000000, 0, ARGAND_LINEAR, ARGAND_ONCE};
    ArgandAnimationSample distance; ArgandPathSample position;
    if (argand_tween_sample(&movement, 875000, &distance) != ARGAND_OK ||
        argand_path_sample(&path, distance.value, &position) != ARGAND_OK) return 1;
    if (position.position.x != 30 || position.position.y != 5) return 2;

    static const char mixed[] = "e\xcc\x81" "\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x9a\x80";
    const ArgandByteView text = { mixed, sizeof(mixed) - 1 };
    ArgandGraphemeIterator iterator;
    ArgandByteSpan cluster;
    bool available;
    if (argand_grapheme_iterator_init(&iterator, text) != ARGAND_RESULT_OK ||
        argand_grapheme_iterator_next(&iterator, &cluster, &available) != ARGAND_RESULT_OK ||
        !available || cluster.begin != 0 || cluster.end != 3 ||
        argand_grapheme_iterator_next(&iterator, &cluster, &available) != ARGAND_RESULT_OK ||
        !available || cluster.begin != 3 || cluster.end != sizeof(mixed) - 1 ||
        argand_grapheme_iterator_next(&iterator, &cluster, &available) != ARGAND_RESULT_OK ||
        available) return 3;
    if (place_cluster(text)) return 4;
    if (!analyze_text()) return 5;
    if (!layout_unicode()) return 6;
    if (!sample_gradient()) return 7;
    if (!place_offscreen_text()) return 8;
    if (!draw_subcells()) return 9;
    puts("Installed C consumer: Unicode layout, paint, clipped text and subcell drawing");
    return 0;
}
