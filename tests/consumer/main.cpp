#include <argand/animation.h>
#include <argand/binding.h>
#include <argand/event_rules.h>
#include <argand/schedule.h>
#include <argand/state.h>
#include <argand/plot.h>
#include <argand/style.h>
#include <argand/frame.h>
#include <argand/field.h>
#include <argand/motion.h>
#include <argand/panel_transform.h>
#include <argand/panel_mesh.h>
#include <argand/shade.h>
#include <argand/modal.h>
#include <argand/window_chrome.h>
#include <argand/particle_effect.h>
#include <argand/deposit.h>
#include <argand/cell_layer.h>
#include <argand/numeric.h>
#include <argand/paint_sample.h>
#include <argand/surface.h>
#include <argand/blend.h>
#include <argand/text_layout.h>
#include <argand/text_effect.h>
#include <argand/controls.h>
#include <argand/timeline.h>
#include <argand/numeric.h>
#include <argand/cell_art.h>
#include <argand/tdf.h>
#include <argand/outline_font.h>
#include <argand/palette.h>
#include <argand/material.h>
#include <argand/json.h>
#include <argand/expression.h>
#include <argand/scene.h>

static bool layout_snapshot()
{
    ArgandText *text = nullptr;
    if (argand_text_create(nullptr, {"a\xe4\xb8\xad\tb", 6}, &text) != ARGAND_RESULT_OK)
        return false;
    ArgandTextLayoutOptions options{};
    options.width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO};
    options.wrap = ARGAND_WRAP_CLUSTER;
    options.bounds.columns = {0, 4, true};
    options.tab_stop = 4;
    ArgandTextLayout *layout = nullptr;
    const auto created = argand_text_layout_create(nullptr, text, &options, &layout);
    argand_text_destroy(text);
    if (created != ARGAND_RESULT_OK) return false;
    ArgandClusterView tab{}, final{};
    const auto size = argand_text_layout_size(layout);
    const bool ok = size.columns == 4 && size.rows == 2 &&
        argand_text_layout_cluster(layout, 2, &tab) == ARGAND_RESULT_OK &&
        tab.glyph.count == 1 && tab.glyph.data[0] == ' ' &&
        tab.source.begin == 4 && tab.position.x == 3 &&
        argand_text_layout_cluster(layout, 3, &final) == ARGAND_RESULT_OK &&
        final.source.begin == 5 && final.position.x == 0 &&
        final.position.y == 1 && final.glyph.data[0] == 'b';
    argand_text_layout_destroy(layout);
    return ok;
}

static bool sample_palette()
{
    const ArgandRgba colors[]{{255, 0, 0, 0}, {0, 0, 255, 255}};
    const ArgandPaletteRamp ramp{{colors, 2}, ARGAND_PALETTE_LINEAR, ARGAND_PAINT_REPEAT,
                             {ARGAND_COLOR_SRGB, ARGAND_GAMUT_REJECT,
                              ARGAND_HUE_SHORTER, ARGAND_ALPHA_PREMULTIPLIED}, ARGAND_LINEAR};
    ArgandColor color{};
    ArgandRgba rgba{};
    return argand_palette_sample(&ramp, -.25, &color) == ARGAND_RESULT_OK &&
        argand_color_to_rgba(color, ARGAND_GAMUT_REJECT, &rgba) == ARGAND_RESULT_OK &&
        rgba.red == 0 && rgba.green == 0 && rgba.blue == 255 && rgba.alpha == 128;
}

static bool masked_fill()
{
    ArgandFrame *frame = nullptr;
    if (argand_frame_create(nullptr, {2, 1}, &frame) != ARGAND_RESULT_OK) return false;
    const uint8_t alpha[] = {0, 128};
    const ArgandSurfaceMask mask{ARGAND_SHAPE_ALPHA, {{0, 0}, {2, 1}}, 0, alpha, 2, sizeof(alpha)};
    ArgandSurfaceView root{}, child{};
    ArgandCellBackground outside{}, covered{};
    const bool ok = argand_surface_root(frame, &root) == ARGAND_RESULT_OK &&
        argand_surface_child(&root, {{0, 0}, {2, 1}}, &mask, &child) == ARGAND_RESULT_OK &&
        argand_surface_fill(&child, {{0, 0}, {2, 1}}, {70, 100, 200, 255}, 8) == ARGAND_RESULT_OK &&
        argand_frame_background(frame, {0, 0}, &outside) == ARGAND_RESULT_OK &&
        argand_frame_background(frame, {1, 0}, &covered) == ARGAND_RESULT_OK &&
        outside.color.alpha == 0 && outside.owner == 0 &&
        covered.color.blue == 200 && covered.color.alpha == 128 && covered.owner == 8;
    argand_frame_destroy(frame);
    return ok;
}

static bool blend_colors()
{
    ArgandCompositeOptions options{};
    ArgandRgba result{};
    return argand_blend_mode_parse("screen", &options.blend) == ARGAND_RESULT_OK &&
        argand_composite_operator_parse("source-over", &options.operation) == ARGAND_RESULT_OK &&
        argand_rgba_composite({0, 128, 255, 255}, {128, 64, 0, 255}, &options, &result) ==
            ARGAND_RESULT_OK &&
        result.red == 128 && result.green == 160 && result.blue == 255 && result.alpha == 255;
}

int main() {
    ArgandTween tween = {0, 1, 100, 0, ARGAND_LINEAR, ARGAND_ONCE};
    ArgandAnimationSample sample = {};
    if (argand_tween_sample(&tween, 50, &sample) != ARGAND_OK || sample.value != .5) return 1;

    const ArgandByteView text{"\xf0\x9f\x8c\x99", 4};
    size_t offset = 0;
    uint32_t scalar = 0;
    if (argand_utf8_decode(text, &offset, &scalar) != ARGAND_RESULT_OK ||
        offset != 4 || scalar != 0x1f319) return 2;

    ArgandText *owned = nullptr;
    if (argand_text_create(nullptr, text, &owned) != ARGAND_RESULT_OK) return 3;
    ArgandTextCluster before{}, after{};
    const bool stable = argand_text_cluster(owned, 0, &before) == ARGAND_RESULT_OK &&
        argand_text_replace(owned, {0, 0}, {"!", 1}) == ARGAND_RESULT_OK &&
        argand_text_cluster(owned, 1, &after) == ARGAND_RESULT_OK &&
        before.id == after.id && after.source.begin == 1 && after.source.end == 5;
    argand_text_destroy(owned);
    if (!stable) return 4;

    ArgandFrame *frame = nullptr;
    if (argand_frame_create(nullptr, {2, 1}, &frame) != ARGAND_RESULT_OK) return 5;
    const ArgandCellStyle style{{1, 2, 3, 255}, {0, 0, 0, 255}};
    ArgandCellView cell{};
    const bool shrank = argand_frame_set_glyph(frame, {0, 0}, text, 2, style, 7) == ARGAND_RESULT_OK &&
        argand_frame_resize(frame, {1, 1}) == ARGAND_RESULT_OK &&
        argand_frame_cell(frame, {0, 0}, &cell) == ARGAND_RESULT_OK &&
        cell.owner == 0 && cell.glyph.data == nullptr && cell.glyph_columns == 0;
    argand_frame_destroy(frame);
    if (!shrank) return 6;

    const ArgandByteView rtl{"(" "\xd7\x90" ")", 4};
    ArgandBidi *bidi = nullptr;
    if (argand_bidi_create(nullptr, rtl, ARGAND_DIRECTION_AUTO, &bidi) != ARGAND_RESULT_OK) return 7;
    ArgandBidiVisual visual[3]{};
    size_t count = 0;
    const bool mirrored = argand_bidi_reorder_line(bidi, {0, rtl.count}, visual, 3, &count) ==
        ARGAND_RESULT_OK && count == 3 && visual[0].logical_index == 2 &&
        visual[0].level == 1 && visual[0].display_scalar == '(' &&
        visual[2].logical_index == 0 && visual[2].display_scalar == ')';
    argand_bidi_destroy(bidi);
    if (!mirrored) return 8;
    if (!layout_snapshot()) return 9;
    if (!sample_palette()) return 10;
    if (!masked_fill()) return 11;
    if (!blend_colors()) return 12;
    if (argand_control_style_default().width.emoji != ARGAND_WIDTH_TWO) return 13;
    ArgandValue typed{};
    typed.kind = ARGAND_VALUE_REAL;
    typed.as.real = .25;
    if (argand_value_validate(typed) != ARGAND_RESULT_OK) return 15;
    ArgandStyleRule rule{};
    rule.property = ARGAND_PROPERTY_VALUE;
    rule.value = typed;
    rule.override = true;
    ArgandStyleSheet *sheet = nullptr;
    if (argand_style_sheet_create(nullptr, &rule, 1, &sheet) != ARGAND_RESULT_OK) return 16;
    const ArgandStyleSheet *sheets[] = {sheet};
    ArgandStyleSubject subject{};
    bool matched = false;
    ArgandValue styled_value{};
    const bool resolved = argand_style_resolve({sheets, 1}, &subject, ARGAND_PROPERTY_VALUE, &matched, &styled_value) ==
        ARGAND_RESULT_OK && matched && styled_value.kind == ARGAND_VALUE_REAL && styled_value.as.real == .25;
    argand_style_sheet_destroy(sheet);
    if (!resolved) return 17;
    ArgandTree *empty_tree = nullptr;
    if (argand_tree_create(nullptr, &empty_tree) != ARGAND_RESULT_OK) return 18;
    ArgandEventIntentView event_intent{};
    const bool empty_queue = !argand_tree_peek_event_intent(empty_tree, &event_intent);
    ArgandStateSnapshot *snapshot = nullptr;
    const bool state_ready = argand_tree_schedule_configure(empty_tree, {1, 1}) == ARGAND_RESULT_OK &&
        argand_tree_state_capture(empty_tree, nullptr, 0, nullptr, &snapshot) == ARGAND_RESULT_OK &&
        argand_state_snapshot_bytes(snapshot).count == 16 &&
        argand_tree_state_restore(empty_tree, nullptr, 0, snapshot) == ARGAND_RESULT_OK;
    argand_state_snapshot_destroy(snapshot);
    argand_tree_destroy(empty_tree);
    if (!empty_queue) return 19;
    if (!state_ready) return 20;
    ArgandPlotViewport chart_view{};
    chart_view.domain = {{-1, 1}, {0, 2}};
    chart_view.cells = {{2, 3}, {8, 4}};
    ArgandPoint projected{};
    if (argand_plot_project(&chart_view, {0, 1}, &projected) != ARGAND_RESULT_OK ||
        projected.x != 6 || projected.y != 5) return 21;
    ArgandParticleEffectOptions particle_effect{};
    if (argand_particle_effect_recipe(ARGAND_PARTICLE_RECIPE_NOVA, &particle_effect) != ARGAND_RESULT_OK ||
        !particle_effect.motion.radial || particle_effect.view.emitter.period_us != 0) return 22;
    ArgandField wave_field{};
    wave_field.kind = ARGAND_FIELD_WAVE;
    wave_field.as.wave = argand_wave_field_default();
    ArgandFieldSample field_sample{};
    if (argand_field_sample(&wave_field, {{2, 0}, 0, ARGAND_MOTION_FULL}, &field_sample) != ARGAND_RESULT_OK ||
        field_sample.value != 1 || field_sample.coverage != 1) return 23;
    ArgandDeposits *deposition = nullptr;
    if (argand_deposits_create(nullptr, nullptr, &deposition) != ARGAND_RESULT_OK) return 24;
    size_t deposit_capacity = 0, tile_capacity = 0;
    const ArgandResult counted = argand_deposits_capacity(deposition, &deposit_capacity, &tile_capacity);
    argand_deposits_destroy(deposition);
    if (counted != ARGAND_RESULT_OK || deposit_capacity != 512 || tile_capacity != 256) return 24;
    ArgandTimeUs source_time = 0;
    return argand_track_time(nullptr, 31, &source_time) == ARGAND_RESULT_OK && source_time == 31 ? 0 : 14;
}
