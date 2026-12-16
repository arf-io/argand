package argand

/*
#include <argand/canvas.h>

extern ArgandResult argandGoFragmentBlend(uintptr_t handle, ArgandFragmentBlend *fragment, ArgandRgba *out);

static ArgandResult go_fragment_blend(void *user, const ArgandFragmentBlend *fragment, ArgandRgba *out)
{
    return argandGoFragmentBlend((uintptr_t)user, (ArgandFragmentBlend *)fragment, out);
}

static void go_depth_rule_blend(ArgandDepthRule *rule, uintptr_t handle)
{
    rule->blend = go_fragment_blend;
    rule->user = (void *)handle;
}
*/
import "C"

import "runtime/cgo"

// SampleAverage is how the samples behind one cell color combine.
type SampleAverage uint32

const (
	AverageLinear    SampleAverage = C.ARGAND_AVERAGE_LINEAR
	AverageSRGB      SampleAverage = C.ARGAND_AVERAGE_SRGB
	AverageSRGBFloor SampleAverage = C.ARGAND_AVERAGE_SRGB_FLOOR
	AverageOKLab     SampleAverage = C.ARGAND_AVERAGE_OKLAB
	AverageOKLCH     SampleAverage = C.ARGAND_AVERAGE_OKLCH
	AverageHSL       SampleAverage = C.ARGAND_AVERAGE_HSL
	AverageLast      SampleAverage = C.ARGAND_AVERAGE_LAST
	AverageNewest    SampleAverage = C.ARGAND_AVERAGE_NEWEST
)

// SampleOptions select the sampling mode and averaging rule.
type SampleOptions struct {
	Mode    SamplingMode
	Average SampleAverage
}

func (options SampleOptions) native() C.ArgandSampleOptions {
	return C.ArgandSampleOptions{mode: C.ArgandSamplingMode(options.Mode), average: C.ArgandSampleAverage(options.Average)}
}

// CellRule is what cell sampling writes for a tile with geometric coverage.
type CellRule uint32

const (
	CellRuleMean  CellRule = C.ARGAND_CELL_RULE_MEAN
	CellRuleBlock CellRule = C.ARGAND_CELL_RULE_BLOCK
)

// LineRule is how a line chooses its samples.
type LineRule uint32

const (
	LineRounded      LineRule = C.ARGAND_LINE_ROUNDED
	LineBresenham    LineRule = C.ARGAND_LINE_BRESENHAM
	LineCutBresenham LineRule = C.ARGAND_LINE_CUT_BRESENHAM
)

// ReduceCellSamplesWith reduces a tile by an explicit averaging rule.
func ReduceCellSamplesWith(tile CellSamples, options SampleOptions) (SampledCell, error) {
	return ReduceCellSamplesRule(tile, options, CellRuleMean)
}

// ReduceCellSamplesRule also selects the rule for covered tiles in cell mode.
func ReduceCellSamplesRule(tile CellSamples, options SampleOptions, rule CellRule) (SampledCell, error) {
	input := tile.native()
	var out C.ArgandSampledCell
	var status C.ArgandResult
	if rule == CellRuleMean {
		status = C.argand_cell_sample_with(&input, options.native(), &out)
	} else {
		status = C.argand_cell_sample_rule(&input, options.native(), C.ArgandCellRule(rule), &out)
	}
	if err := check(status); err != nil {
		return SampledCell{}, err
	}
	return sampledCellFromNative(out), nil
}

// LineWith draws a line by an explicit sample rule.
func (canvas *Canvas) LineWith(from, to Point, ink CanvasInk, rule LineRule) error {
	return canvas.draw(ink, func(value *C.ArgandCanvas, ink C.ArgandCanvasInk) C.ArgandResult {
		return C.argand_canvas_line_with(value, from.native(), to.native(), ink, C.ArgandLineRule(rule))
	})
}

// DepthCompare decides which fragments pass the depth test.
type DepthCompare uint32

const (
	DepthLess         DepthCompare = C.ARGAND_DEPTH_LESS
	DepthLessEqual    DepthCompare = C.ARGAND_DEPTH_LESS_EQUAL
	DepthGreater      DepthCompare = C.ARGAND_DEPTH_GREATER
	DepthGreaterEqual DepthCompare = C.ARGAND_DEPTH_GREATER_EQUAL
	DepthAlways       DepthCompare = C.ARGAND_DEPTH_ALWAYS
)

// FragmentBlend is a passing fragment over the sample beneath it.
type FragmentBlend struct {
	Sample                Point
	Backdrop, Source      Color
	Depth, StoredDepth    float64
	Opacity, OpacityScale uint32
}

// DepthRule passes nearer-is-smaller fragments, composites by ink alpha and
// writes depth when zero. Mix other than stock mixes encoded channels by
// Opacity over OpacityScale. A fragment stores its depth only at or above
// WriteThreshold. Blend, when set, replaces the mix.
type DepthRule struct {
	Compare                      DepthCompare
	Mix                          MixRounding
	OpacityScale, WriteThreshold uint32
	Blend                        func(FragmentBlend) (Color, error)
}

// CanvasFragment is one depth-tested sample.
type CanvasFragment struct {
	Sample  Point
	Depth   float64
	Ink     CanvasInk
	Opacity uint32
}

// ClearDepth gives the canvas a depth plane and sets every sample to depth.
func (canvas *Canvas) ClearDepth(depth float64) error {
	return canvas.call(func(value *C.ArgandCanvas) C.ArgandResult { return C.argand_canvas_depth_clear(value, C.double(depth)) })
}

// Depth reads one sample's depth; WrongPhase until the canvas has a plane.
func (canvas *Canvas) Depth(sample Point) (float64, error) {
	var out C.double
	err := canvas.call(func(value *C.ArgandCanvas) C.ArgandResult { return C.argand_canvas_depth(value, sample.native(), &out) })
	return float64(out), err
}

// Fragment draws one sample through the depth test, mix and conditional depth
// write, and reports whether it passed. A nil rule is the zero rule.
func (canvas *Canvas) Fragment(rule *DepthRule, fragment CanvasFragment) (bool, error) {
	var drawn C.bool
	owner := &callOwner{}
	err := canvas.draw(fragment.Ink, func(value *C.ArgandCanvas, ink C.ArgandCanvasInk) C.ArgandResult {
		var native *C.ArgandDepthRule
		if rule != nil {
			record := C.ArgandDepthRule{compare: C.ArgandDepthCompare(rule.Compare), mix: C.ArgandMixRounding(rule.Mix),
				opacity_scale: C.uint32_t(rule.OpacityScale), write_threshold: C.uint32_t(rule.WriteThreshold)}
			if rule.Blend != nil {
				handle := cgo.NewHandle(&callbackTarget{owner: owner, phase: "fragment blend", call: rule.Blend})
				defer handle.Delete()
				C.go_depth_rule_blend(&record, C.uintptr_t(handle))
			}
			native = &record
		}
		return C.argand_canvas_fragment(value, native, C.ArgandCanvasFragment{sample: fragment.Sample.native(),
			depth: C.double(fragment.Depth), ink: ink, opacity: C.uint32_t(fragment.Opacity)}, &drawn)
	})
	return bool(drawn), owner.result(err)
}

//export argandGoFragmentBlend
func argandGoFragmentBlend(handle C.uintptr_t, fragment *C.ArgandFragmentBlend, out *C.ArgandRgba) C.ArgandResult {
	target := callbackFrom(handle)
	blend := target.call.(func(FragmentBlend) (Color, error))
	return target.run(func() error {
		color, err := blend(FragmentBlend{Sample: pointFromNative(fragment.sample),
			Backdrop: colorFromNative(fragment.backdrop), Source: colorFromNative(fragment.source),
			Depth: float64(fragment.depth), StoredDepth: float64(fragment.stored_depth),
			Opacity: uint32(fragment.opacity), OpacityScale: uint32(fragment.opacity_scale)})
		if err == nil {
			*out = color.native()
		}
		return err
	})
}

// CanvasCoverage selects which samples count as lit when a tile becomes a cell.
type CanvasCoverage uint32

const (
	CoverageGeometric CanvasCoverage = C.ARGAND_COVERAGE_GEOMETRIC
	CoverageContrast  CanvasCoverage = C.ARGAND_COVERAGE_CONTRAST
)

// CanvasRender selects sampling, averaging and coverage.
type CanvasRender struct {
	Sample   SampleOptions
	Coverage CanvasCoverage
}

func (options CanvasRender) native() C.ArgandCanvasRender {
	return C.ArgandCanvasRender{sample: options.Sample.native(), coverage: C.ArgandCanvasCoverage(options.Coverage)}
}

// RenderWith returns a frame sampled by explicit render options.
func (canvas *Canvas) RenderWith(options CanvasRender) (*OffscreenFrame, error) {
	state := &offscreenState{}
	if err := canvas.call(func(value *C.ArgandCanvas) C.ArgandResult {
		return C.argand_canvas_render_with(value, options.native(), nil, &state.native)
	}); err != nil {
		return nil, err
	}
	return &OffscreenFrame{state}, nil
}

// Cell reduces the tile of one cell without building a frame.
func (canvas *Canvas) Cell(cell Point, options CanvasRender) (SampledCell, error) {
	var out C.ArgandSampledCell
	err := canvas.call(func(value *C.ArgandCanvas) C.ArgandResult {
		return C.argand_canvas_cell(value, cell.native(), options.native(), &out)
	})
	return sampledCellFromNative(out), err
}
