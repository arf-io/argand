package argand

/*
#include <argand/particle_effect.h>
#include <argand/plot.h>

static ArgandResult go_plot_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                              ArgandPlotOptions options, ArgandNodeId *out)
{
    return argand_plot_mount(tree, parent, mount, &options, out);
}

static ArgandResult go_plot_set(ArgandTree *tree, ArgandNodeId node, ArgandPlotOptions options)
{
    return argand_plot_set(tree, node, &options);
}

extern ArgandResult argandGoPlotInk(uintptr_t handle, ArgandPlotInkAt *at, ArgandRgba *color);
extern ArgandResult argandGoPlotTurn(uintptr_t handle, ArgandPoint offset, double *turn);
extern ArgandResult argandGoDigitsInk(uintptr_t handle, ArgandDigitsSegment segment, ArgandRgba *color);
extern ArgandResult argandGoDigitsCell(uintptr_t handle, char character, uint32_t x, uint32_t y, ArgandDigitsCell *out);

static ArgandResult go_plot_ink(void *user, const ArgandPlotInkAt *at, ArgandRgba *color)
{
    return argandGoPlotInk((uintptr_t)user, (ArgandPlotInkAt *)at, color);
}

static ArgandResult go_plot_turn(void *user, ArgandPoint offset, double *turn)
{
    return argandGoPlotTurn((uintptr_t)user, offset, turn);
}

static ArgandResult go_digits_ink(void *user, ArgandDigitsSegment segment, ArgandRgba *color)
{
    return argandGoDigitsInk((uintptr_t)user, segment, color);
}

static ArgandResult go_digits_cell(void *user, char character, uint32_t x, uint32_t y, ArgandDigitsCell *out)
{
    return argandGoDigitsCell((uintptr_t)user, character, x, y, out);
}

// By value: the record points at Go-owned data, which a pointer argument
// may not carry.
static ArgandPlotOptions go_plot_callbacks(ArgandPlotOptions options, uintptr_t ink, uintptr_t turn)
{
    if (ink) {
        options.ink.color = go_plot_ink;
        options.ink.user = (void *)ink;
    }
    if (turn) {
        options.turn = go_plot_turn;
        options.turn_user = (void *)turn;
    }
    return options;
}

static void go_digits_callbacks(ArgandDigitsOptions *options, uintptr_t ink, uintptr_t cell)
{
    if (ink) {
        options->ink.color = go_digits_ink;
        options->ink.user = (void *)ink;
    }
    if (cell) {
        options->cells.cell = go_digits_cell;
        options->cells.user = (void *)cell;
    }
}
*/
import "C"

import (
	"runtime"
	"runtime/cgo"
	"unsafe"
)

type PlotKind uint32

const (
	PlotBars    PlotKind = C.ARGAND_PLOT_BARS
	PlotPie     PlotKind = C.ARGAND_PLOT_PIE
	PlotDonut   PlotKind = C.ARGAND_PLOT_DONUT
	PlotScatter PlotKind = C.ARGAND_PLOT_SCATTER
	PlotLine    PlotKind = C.ARGAND_PLOT_LINE
	PlotEdges   PlotKind = C.ARGAND_PLOT_EDGES
)

type PlotDatum struct {
	X, Y  float64
	Color Color
}

type PlotDomain struct{ Min, Max float64 }
type PlotBounds struct{ X, Y PlotDomain }

func (bounds PlotBounds) native() C.ArgandPlotBounds {
	return C.ArgandPlotBounds{x: C.ArgandPlotDomain{min: C.double(bounds.X.Min), max: C.double(bounds.X.Max)},
		y: C.ArgandPlotDomain{min: C.double(bounds.Y.Min), max: C.double(bounds.Y.Max)}}
}

// PlotPoint uses continuous data or cell-edge coordinates.
type PlotPoint struct{ X, Y float64 }

func (point PlotPoint) native() C.ArgandPoint {
	return C.ArgandPoint{x: C.double(point.X), y: C.double(point.Y)}
}

func plotPointFromNative(point C.ArgandPoint) PlotPoint {
	return PlotPoint{X: float64(point.x), Y: float64(point.y)}
}

type PlotViewport struct {
	Domain     PlotBounds
	Cells      Rect
	CellAspect float64
	EqualUnits bool
}

// Project projects an inclusive data-domain point to continuous cell edges.
func (view PlotViewport) Project(point PlotPoint) (PlotPoint, error) {
	if err := ensureABI(); err != nil {
		return PlotPoint{}, err
	}
	native := C.ArgandPlotViewport{domain: view.Domain.native(), cells: view.Cells.native(),
		cell_aspect: C.double(view.CellAspect), equal_units: C.bool(view.EqualUnits)}
	var out C.ArgandPoint
	err := check(C.argand_plot_project(&native, point.native(), &out))
	return plotPointFromNative(out), err
}

type PlotSegment struct{ First, Last PlotPoint }

// ClipSegment clips a directed segment to the inclusive data domain.
// The returned segment is meaningful only when visible is true.
func (domain PlotBounds) ClipSegment(segment PlotSegment) (PlotSegment, bool, error) {
	if err := ensureABI(); err != nil {
		return PlotSegment{}, false, err
	}
	var visible C.bool
	var first, last C.ArgandPoint
	err := check(C.argand_plot_clip_segment(domain.native(), segment.First.native(), segment.Last.native(), &visible, &first, &last))
	return PlotSegment{First: plotPointFromNative(first), Last: plotPointFromNative(last)}, bool(visible), err
}

// PlotRevealStyle selects a wipe from the leading edge or bars growing from
// the baseline. Pies and donuts always sweep.
type PlotRevealStyle uint32

const (
	PlotRevealWipe PlotRevealStyle = C.ARGAND_PLOT_REVEAL_WIPE
	PlotRevealGrow PlotRevealStyle = C.ARGAND_PLOT_REVEAL_GROW
)

type PlotReveal struct {
	StartUs, DurationUs uint64
	Easing              Easing
	Style               PlotRevealStyle
}

func (reveal PlotReveal) native() C.ArgandPlotReveal {
	return C.ArgandPlotReveal{start_us: C.ArgandTimeUs(reveal.StartUs), duration_us: C.ArgandTimeUs(reveal.DurationUs),
		easing: C.ArgandEasing(reveal.Easing), style: C.ArgandPlotRevealStyle(reveal.Style)}
}

type PlotMarker uint32

const (
	PlotMarkPoint PlotMarker = C.ARGAND_PLOT_MARK_POINT
	PlotMarkPlus  PlotMarker = C.ARGAND_PLOT_MARK_PLUS
)

// PlotGroundKind selects what a chart's samples are drawn over: the filled
// background, or the cells already beneath.
type PlotGroundKind uint32

const (
	PlotGroundFill    PlotGroundKind = C.ARGAND_PLOT_GROUND_FILL
	PlotGroundBeneath PlotGroundKind = C.ARGAND_PLOT_GROUND_BENEATH
)

// PlotGround mixes covered ink over its ground at InkAlpha (zero is one).
type PlotGround struct {
	Kind     PlotGroundKind
	InkAlpha float64
	Mix      MixOptions
}

func (ground PlotGround) native() C.ArgandPlotGround {
	return C.ArgandPlotGround{kind: C.ArgandPlotGroundKind(ground.Kind), ink_alpha: C.double(ground.InkAlpha),
		mix: ground.Mix.native()}
}

// PlotPaint colors every lit sample from a paint sampled at the sample's
// center in cells, with the node's upper left at Origin. A nonzero RepaintUs
// repaints on that cadence under full motion.
type PlotPaint struct {
	Paint      PaintSource
	Origin     ContinuousPoint
	Index      float64
	Conversion RGBAConversion
	RepaintUs  uint64
}

func (paint *PlotPaint) native(arena *RawArena) (C.ArgandPlotPaint, error) {
	if paint == nil {
		return C.ArgandPlotPaint{}, nil
	}
	source, err := paint.Paint.native(arena)
	if err != nil {
		return C.ArgandPlotPaint{}, err
	}
	conversion, err := paint.Conversion.native(arena)
	return C.ArgandPlotPaint{paint: source, origin: paint.Origin.native(), index: C.double(paint.Index),
		conversion: conversion, repaint_us: C.ArgandTimeUs(paint.RepaintUs)}, err
}

// PlotInkAt is one datum as it is about to be drawn.
type PlotInkAt struct {
	Index    uint
	Point    PlotPoint
	Progress float64
	Now      uint64
	Motion   Motion
}

// PlotInk returns each datum's ink, given its own ink or the foreground.
type PlotInk func(at PlotInkAt, color Color) (Color, error)

// PlotTurn maps a sample's offset from the center, in sample columns and
// rows with y down, to its turn clockwise from twelve o'clock in [0,1).
type PlotTurn func(offset PlotPoint) (float64, error)

type PlotOptions struct {
	DataLimit, SampleStride uint
	AutoX, AutoY            bool
	Sampling                GlyphStyle
	Reveal                  PlotReveal
	Kind                    PlotKind
	Data                    []PlotDatum
	Domain                  *PlotBounds
	Baseline, HoleRatio     float64
	CellAspect              float64
	ASCII, EqualUnits       bool
	SampleColors            bool
	Preferred               Size
	Foreground, Background  Color

	// Bars: the centered fraction of a slot each bar covers (zero is 0.8),
	// sample columns cut from a wider bar, whole-sample slots and bars that
	// run left to right.
	BarFill                float64
	BarGap                 uint32
	BarSnap, BarHorizontal bool
	// Pie and donut, clockwise from twelve o'clock in degrees.
	StartDegrees, SweepDegrees, VisibleDegrees float64
	Counterclockwise                           bool
	RimInset, Radius                           float64
	Center                                     PlotPoint
	Turn                                       PlotTurn
	// Scatter, line and edges.
	SampleCenters bool
	Marker        PlotMarker
	Average       SampleAverage
	LineRule      LineRule
	Ground        PlotGround
	CellRule      CellRule
	Ink           PlotInk
	InkRepaintUs  uint64
	SamplePaint   *PlotPaint
}

func (plot PlotOptions) native(state *treeState, held *lease) (C.ArgandPlotOptions, []C.ArgandPlotDatum, error) {
	data := make([]C.ArgandPlotDatum, len(plot.Data))
	for index, datum := range plot.Data {
		data[index] = C.ArgandPlotDatum{point: C.ArgandPoint{x: C.double(datum.X), y: C.double(datum.Y)},
			color: datum.Color.native()}
	}
	options := C.ArgandPlotOptions{kind: C.ArgandPlotKind(plot.Kind), data: unsafe.SliceData(data),
		count: C.size_t(len(data)), data_limit: C.size_t(plot.DataLimit), sample_stride: C.size_t(plot.SampleStride),
		auto_x: C.bool(plot.Domain == nil || plot.AutoX), auto_y: C.bool(plot.Domain == nil || plot.AutoY),
		baseline: C.double(plot.Baseline), hole_ratio: C.double(plot.HoleRatio), cell_aspect: C.double(plot.CellAspect),
		ascii: C.bool(plot.ASCII), equal_units: C.bool(plot.EqualUnits), sample_colors: C.bool(plot.SampleColors),
		sampling: C.ArgandGlyphStyle(plot.Sampling), preferred: plot.Preferred.native(),
		foreground: plot.Foreground.native(), background: plot.Background.native(),
		reveal: plot.Reveal.native(), bar_fill: C.double(plot.BarFill), bar_gap: C.uint32_t(plot.BarGap),
		bar_snap: C.bool(plot.BarSnap), bar_horizontal: C.bool(plot.BarHorizontal),
		start_degrees: C.double(plot.StartDegrees), sweep_degrees: C.double(plot.SweepDegrees),
		visible_degrees: C.double(plot.VisibleDegrees), counterclockwise: C.bool(plot.Counterclockwise),
		rim_inset: C.double(plot.RimInset), radius: C.double(plot.Radius), center: plot.Center.native(),
		sample_centers: C.bool(plot.SampleCenters), marker: C.ArgandPlotMarker(plot.Marker),
		average: C.ArgandSampleAverage(plot.Average), line_rule: C.ArgandLineRule(plot.LineRule),
		ground: plot.Ground.native(), cell_rule: C.ArgandCellRule(plot.CellRule)}
	options.ink.repaint_us = C.ArgandTimeUs(plot.InkRepaintUs)
	if plot.Domain != nil {
		options.domain = plot.Domain.native()
	}
	var err error
	if options.sample_paint, err = plot.SamplePaint.native(held.storage(state)); err != nil {
		return options, data, err
	}
	var ink, turn cgo.Handle
	if plot.Ink != nil {
		ink = held.handle(&callbackTarget{owner: state, tree: state, phase: "plot ink", call: plot.Ink})
	}
	if plot.Turn != nil {
		turn = held.handle(&callbackTarget{owner: state, tree: state, phase: "plot turn", call: plot.Turn})
	}
	return C.go_plot_callbacks(options, C.uintptr_t(ink), C.uintptr_t(turn)), data, nil
}

// MountPlot copies the dataset. A nil domain selects the automatic axes. The
// tree keeps the ink, turn and sample paint until the next SetPlot or removal.
func (tree *Tree) MountPlot(parent Node, options MountOptions, plot PlotOptions) (Node, error) {
	return tree.mountLeased(parent, func(native *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId, held *lease) C.ArgandResult {
		record, data, err := plot.native(tree.state, held)
		if err != nil {
			return nativeStatus(err)
		}
		result := C.go_plot_mount(native, parent, options.native(), record, out)
		runtime.KeepAlive(data)
		return result
	})
}

func (tree *Tree) SetPlot(node Node, plot PlotOptions) error {
	return tree.setLeased(node, func(native *C.ArgandTree, id C.ArgandNodeId, held *lease) C.ArgandResult {
		record, data, err := plot.native(tree.state, held)
		if err != nil {
			return nativeStatus(err)
		}
		result := C.go_plot_set(native, id, record)
		runtime.KeepAlive(data)
		return result
	})
}

//export argandGoPlotInk
func argandGoPlotInk(handle C.uintptr_t, at *C.ArgandPlotInkAt, color *C.ArgandRgba) C.ArgandResult {
	target := callbackFrom(handle)
	ink := target.call.(PlotInk)
	return target.run(func() error {
		out, err := ink(PlotInkAt{Index: uint(at.index), Point: plotPointFromNative(at.point),
			Progress: float64(at.progress), Now: uint64(at.now), Motion: Motion(at.motion)}, colorFromNative(*color))
		if err == nil {
			*color = out.native()
		}
		return err
	})
}

//export argandGoPlotTurn
func argandGoPlotTurn(handle C.uintptr_t, offset C.ArgandPoint, turn *C.double) C.ArgandResult {
	target := callbackFrom(handle)
	rule := target.call.(PlotTurn)
	return target.run(func() error {
		out, err := rule(plotPointFromNative(offset))
		if err == nil {
			*turn = C.double(out)
		}
		return err
	})
}

// DigitsFace selects five-row strokes, seven segments on the sample grid that
// scale with the box, seven segments of whole cells, or a caller's cell face.
type DigitsFace uint32

const (
	DigitsStrokes  DigitsFace = C.ARGAND_DIGITS_STROKES
	DigitsSegments DigitsFace = C.ARGAND_DIGITS_SEGMENTS
	DigitsBlocks   DigitsFace = C.ARGAND_DIGITS_BLOCKS
	DigitsCells    DigitsFace = C.ARGAND_DIGITS_CELLS
)

// DigitsFit is how digits meet a box that is not of their size.
type DigitsFit uint32

const (
	// DigitsFitKeep keeps their proportions: segments as large as fit, the other faces at their scale or a smaller
	// one, and plain text where no shape fits.
	DigitsFitKeep DigitsFit = C.ARGAND_DIGITS_FIT_KEEP
	// DigitsFitGrow gives the other faces the largest scale that fits, too.
	DigitsFitGrow DigitsFit = C.ARGAND_DIGITS_FIT_GROW
	// DigitsFitFill stretches segments over the whole box, and cuts the other faces off.
	DigitsFitFill DigitsFit = C.ARGAND_DIGITS_FIT_FILL
)

// DigitsPlace is where digits stand in what is left over.
type DigitsPlace uint32

const (
	// DigitsPlaceAuto is the middle for segments, for DigitsFitGrow and for what had to become smaller, else the start.
	DigitsPlaceAuto   DigitsPlace = C.ARGAND_DIGITS_PLACE_AUTO
	DigitsPlaceStart  DigitsPlace = C.ARGAND_DIGITS_PLACE_START
	DigitsPlaceMiddle DigitsPlace = C.ARGAND_DIGITS_PLACE_MIDDLE
	DigitsPlaceEnd    DigitsPlace = C.ARGAND_DIGITS_PLACE_END
)

// DigitsSegment is one lit segment: its character slot from the left and its
// place in the order top, upper right, lower right, bottom, lower left, upper
// left, middle; a decimal point is segment 7.
type DigitsSegment struct {
	Slot, Segment uint32
	Now           uint64
	Motion        Motion
}

// DigitsInk returns a segment's ink, given the foreground.
type DigitsInk func(segment DigitsSegment, color Color) (Color, error)

// DigitsCell is one cell of a character in a cell face. An empty glyph
// leaves the cell untouched; Segment (0 to 7) selects the ink.
type DigitsCell struct {
	Glyph   Glyph
	Segment uint32
}

// DigitsCellFace draws each character from Cell, in slots of Columns by Rows
// face cells, Gap face columns apart.
type DigitsCellFace struct {
	Columns, Rows, Gap uint32
	Cell               func(character byte, x, y uint32) (DigitsCell, error)
}

// DigitsOptions displays a signed fixed-point integer, or up to 40 bytes of
// Text, in the selected face.
type DigitsOptions struct {
	Value                  int64
	FractionalDigits       uint8
	ASCII                  bool
	Foreground, Background Color

	Face                DigitsFace
	MinimumDigits       uint8
	Glyph               Glyph
	Stroke              uint32
	Sampling            GlyphStyle
	Average             SampleAverage
	Ink                 DigitsInk
	InkRepaintUs        uint64
	Text                string
	Scale               uint32
	LowGlyph, HighGlyph Glyph
	Cells               DigitsCellFace
	Reveal              PlotReveal
	Ground              PlotGround
	CellRule            CellRule
	SamplePaint         *PlotPaint
	Fit                 DigitsFit
	Across, Down        DigitsPlace
}

func (digits DigitsOptions) native(state *treeState, held *lease) (C.ArgandDigitsOptions, error) {
	glyph, err := digits.Glyph.native()
	if err != nil {
		return C.ArgandDigitsOptions{}, err
	}
	low, err := digits.LowGlyph.native()
	if err != nil {
		return C.ArgandDigitsOptions{}, err
	}
	high, err := digits.HighGlyph.native()
	if err != nil {
		return C.ArgandDigitsOptions{}, err
	}
	arena := held.storage(state)
	text, err := arenaByteView(arena, digits.Text)
	if err != nil {
		return C.ArgandDigitsOptions{}, err
	}
	options := C.ArgandDigitsOptions{value: C.int64_t(digits.Value), fractional_digits: C.uint8_t(digits.FractionalDigits),
		ascii: C.bool(digits.ASCII), foreground: digits.Foreground.native(), background: digits.Background.native(),
		face: C.ArgandDigitsFace(digits.Face), minimum_digits: C.uint8_t(digits.MinimumDigits), glyph: glyph,
		stroke: C.uint32_t(digits.Stroke), sampling: C.ArgandGlyphStyle(digits.Sampling),
		average: C.ArgandSampleAverage(digits.Average), text: text, scale: C.uint32_t(digits.Scale),
		low_glyph: low, high_glyph: high, reveal: digits.Reveal.native(), ground: digits.Ground.native(),
		cell_rule: C.ArgandCellRule(digits.CellRule), fit: C.ArgandDigitsFit(digits.Fit),
		across: C.ArgandDigitsPlace(digits.Across), down: C.ArgandDigitsPlace(digits.Down)}
	options.ink.repaint_us = C.ArgandTimeUs(digits.InkRepaintUs)
	options.cells.columns, options.cells.rows = C.uint32_t(digits.Cells.Columns), C.uint32_t(digits.Cells.Rows)
	options.cells.gap = C.uint32_t(digits.Cells.Gap)
	if options.sample_paint, err = digits.SamplePaint.native(arena); err != nil {
		return options, err
	}
	var ink, cell cgo.Handle
	if digits.Ink != nil {
		ink = held.handle(&callbackTarget{owner: state, tree: state, phase: "digits ink", call: digits.Ink})
	}
	if digits.Cells.Cell != nil {
		cell = held.handle(&callbackTarget{owner: state, tree: state, phase: "digits cell", call: digits.Cells.Cell})
	}
	C.go_digits_callbacks(&options, C.uintptr_t(ink), C.uintptr_t(cell))
	return options, nil
}

// MountDigits copies the text. The tree keeps the ink, face and sample paint
// until the next SetDigits or removal.
func (tree *Tree) MountDigits(parent Node, options MountOptions, digits DigitsOptions) (Node, error) {
	return tree.mountLeased(parent, func(native *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId, held *lease) C.ArgandResult {
		record, err := digits.native(tree.state, held)
		if err != nil {
			return nativeStatus(err)
		}
		return C.argand_digits_mount(native, parent, options.native(), &record, out)
	})
}

func (tree *Tree) SetDigits(node Node, digits DigitsOptions) error {
	return tree.setLeased(node, func(native *C.ArgandTree, id C.ArgandNodeId, held *lease) C.ArgandResult {
		record, err := digits.native(tree.state, held)
		if err != nil {
			return nativeStatus(err)
		}
		return C.argand_digits_set(native, id, &record)
	})
}

//export argandGoDigitsInk
func argandGoDigitsInk(handle C.uintptr_t, segment C.ArgandDigitsSegment, color *C.ArgandRgba) C.ArgandResult {
	target := callbackFrom(handle)
	ink := target.call.(DigitsInk)
	return target.run(func() error {
		out, err := ink(DigitsSegment{Slot: uint32(segment.slot), Segment: uint32(segment.segment),
			Now: uint64(segment.now), Motion: Motion(segment.motion)}, colorFromNative(*color))
		if err == nil {
			*color = out.native()
		}
		return err
	})
}

//export argandGoDigitsCell
func argandGoDigitsCell(handle C.uintptr_t, character C.char, x, y C.uint32_t, out *C.ArgandDigitsCell) C.ArgandResult {
	target := callbackFrom(handle)
	face := target.call.(func(byte, uint32, uint32) (DigitsCell, error))
	return target.run(func() error {
		cell, err := face(byte(character), uint32(x), uint32(y))
		if err != nil {
			return err
		}
		glyph, err := cell.Glyph.native()
		if err != nil {
			return err
		}
		*out = C.ArgandDigitsCell{glyph: glyph, segment: C.uint32_t(cell.Segment)}
		return nil
	})
}

type ParticleRecipe uint32

const (
	ParticleBurst    ParticleRecipe = C.ARGAND_PARTICLE_RECIPE_BURST
	ParticleNova     ParticleRecipe = C.ARGAND_PARTICLE_RECIPE_NOVA
	ParticleGlitter  ParticleRecipe = C.ARGAND_PARTICLE_RECIPE_GLITTER
	ParticleRain     ParticleRecipe = C.ARGAND_PARTICLE_RECIPE_RAIN
	ParticleSnow     ParticleRecipe = C.ARGAND_PARTICLE_RECIPE_SNOW
	ParticleEmbers   ParticleRecipe = C.ARGAND_PARTICLE_RECIPE_EMBERS
	ParticleLeaves   ParticleRecipe = C.ARGAND_PARTICLE_RECIPE_LEAVES
	ParticleSparks   ParticleRecipe = C.ARGAND_PARTICLE_RECIPE_SPARKS
	ParticleFirework ParticleRecipe = C.ARGAND_PARTICLE_RECIPE_FIREWORK
)

type ParticleEffectOptions struct {
	Recipe                ParticleRecipe
	Seed, Stream, StartUs uint64
	Preferred             *Size
}

func (effect ParticleEffectOptions) native() (C.ArgandParticleEffectOptions, C.ArgandResult) {
	var native C.ArgandParticleEffectOptions
	if result := C.argand_particle_effect_recipe(C.ArgandParticleRecipe(effect.Recipe), &native); result != C.ARGAND_RESULT_OK {
		return native, result
	}
	native.view.emitter.seed = C.uint64_t(effect.Seed)
	native.view.emitter.stream = C.uint64_t(effect.Stream)
	native.view.emitter.start_us = C.ArgandTimeUs(effect.StartUs)
	if effect.Preferred != nil {
		native.view.preferred = effect.Preferred.native()
	}
	return native, C.ARGAND_RESULT_OK
}

func (tree *Tree) MountParticleEffect(parent Node, options MountOptions, effect ParticleEffectOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		native, result := effect.native()
		if result != C.ARGAND_RESULT_OK {
			return result
		}
		return C.argand_particle_effect_mount(tree, parent, options.native(), &native, out)
	})
}

func (tree *Tree) SetParticleEffect(node Node, effect ParticleEffectOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		native, result := effect.native()
		if result != C.ARGAND_RESULT_OK {
			return result
		}
		return C.argand_particle_effect_set(tree, id, &native)
	})
}
