package argand

/*
#include <argand/canvas.h>
#include <argand/cell_fit.h>
#include <argand/cell_shape.h>
*/
import "C"

import (
	"runtime"
	"strings"
	"sync"
	"unsafe"
)

// ParseGlyphStyle resolves a style's name: as-drawn, cell, half-block, quadrant, sextant, octant, wedge, braille, finest,
// shapes, glow, shades, shapes-sextants, hybrid, half-columns, samples or dither.
func ParseGlyphStyle(name string) (GlyphStyle, error) {
	if err := ensureABI(); err != nil {
		return 0, err
	}
	if strings.IndexByte(name, 0) >= 0 {
		return 0, InvalidArgument
	}
	terminated := name + "\x00"
	var out C.ArgandGlyphStyle
	status := C.argand_glyph_style_parse((*C.char)(unsafe.Pointer(unsafe.StringData(terminated))), &out)
	runtime.KeepAlive(terminated)
	return GlyphStyle(out), check(status)
}

// CanvasPixel is one sample. Stamp numbers the canvas's sample writes in
// draw order from one.
type CanvasPixel struct {
	Color   Color
	Owner   uint64
	Covered bool
	Stamp   uint64
}

// CellSamples holds an entire 2-by-4 tile in row-major order.
type CellSamples struct {
	Pixels     [8]CanvasPixel
	Background [8]Color
}

type SampledCell struct {
	Glyph string
	Style Style
	Owner uint64
}

func (tile CellSamples) native() C.ArgandCellSamples {
	var input C.ArgandCellSamples
	for index, pixel := range tile.Pixels {
		input.pixels[index] = C.ArgandCanvasPixel{color: pixel.Color.native(),
			owner: C.ArgandOwnerToken(pixel.Owner), covered: C.bool(pixel.Covered), stamp: C.uint64_t(pixel.Stamp)}
		input.background[index] = tile.Background[index].native()
	}
	return input
}

func sampledCellFromNative(out C.ArgandSampledCell) SampledCell {
	return SampledCell{Glyph: C.GoStringN(&out.glyph[0], C.int(out.glyph_size)),
		Style: styleFromNative(out.style), Owner: uint64(out.owner)}
}

func ReduceCellSamples(tile CellSamples, mode GlyphStyle) (SampledCell, error) {
	if err := ensureABI(); err != nil {
		return SampledCell{}, err
	}
	input := tile.native()
	var out C.ArgandSampledCell
	if err := check(C.argand_cell_sample(&input, C.ArgandGlyphStyle(mode), &out)); err != nil {
		return SampledCell{}, err
	}
	return sampledCellFromNative(out), nil
}

// CellGlyphs are the sets of characters FitCell may choose from; combine them with |. Zero is CellGlyphsFinest, every
// set but the octants, which many fonts lack.
type CellGlyphs uint32

const (
	CellGlyphsQuadrants      CellGlyphs = C.ARGAND_GLYPH_SET_QUADRANTS
	CellGlyphsSextants       CellGlyphs = C.ARGAND_GLYPH_SET_SEXTANTS
	CellGlyphsOctants        CellGlyphs = C.ARGAND_GLYPH_SET_OCTANTS
	CellGlyphsEighths        CellGlyphs = C.ARGAND_GLYPH_SET_EIGHTHS
	CellGlyphsWedges         CellGlyphs = C.ARGAND_GLYPH_SET_WEDGES
	CellGlyphsFinest         CellGlyphs = C.ARGAND_GLYPH_SET_FINEST
	CellGlyphsShapes         CellGlyphs = C.ARGAND_GLYPH_SET_SHAPES
	CellGlyphsShades         CellGlyphs = C.ARGAND_GLYPH_SET_SHADES
	CellGlyphsShapesSextants CellGlyphs = C.ARGAND_GLYPH_SET_SHAPES_SEXTANTS
	CellGlyphsGlow           CellGlyphs = C.ARGAND_GLYPH_SET_GLOW
	CellGlyphsHalfBlocks     CellGlyphs = C.ARGAND_GLYPH_SET_HALF_BLOCKS
	CellGlyphsBraille        CellGlyphs = C.ARGAND_GLYPH_SET_BRAILLE
)

// FitCell finds the character and the two colors closest to the samples of a cell, row by row from the upper left on a
// grid of 2 x 2, 2 x 3, 2 x 4 or 4 x 8.
func FitCell(samples []Color, grid Size, glyphs CellGlyphs) (SampledCell, error) {
	if err := ensureABI(); err != nil {
		return SampledCell{}, err
	}
	if grid.Columns > 4 || grid.Rows > 8 || len(samples) != int(grid.Columns*grid.Rows) {
		return SampledCell{}, InvalidArgument
	}
	var input [32]C.ArgandRgba
	for index, sample := range samples {
		input[index] = sample.native()
	}
	var out C.ArgandSampledCell
	if err := check(C.argand_cell_fit(&input[0], grid.native(), C.uint32_t(glyphs), &out)); err != nil {
		return SampledCell{}, err
	}
	return sampledCellFromNative(out), nil
}

// CellFit says what FitCellFor may choose from: the characters, and what the terminal shows. Cell is where the cell is, so
// that the dots which mix two colors of a palette do not line up with those of its neighbors.
type CellFit struct {
	Glyphs   CellGlyphs
	Terminal TerminalColors
	Cell     Point
	// Space is what the samples are averaged and compared in: ColorOKLab, ColorOKLCH, ColorLinearSRGB or ColorSRGB. Nil
	// is ColorOKLab.
	Space *ColorSpace
	// Gamut is what becomes of a mean in OKLab that lies outside sRGB. Zero clips it.
	Gamut GamutPolicy
}

// FitCellFor is FitCell for the terminal that shows the cell. CellGlyphsHalfBlocks, CellGlyphsShades and CellGlyphsBraille
// may join the others.
func FitCellFor(samples []Color, grid Size, fit CellFit) (SampledCell, error) {
	if err := ensureABI(); err != nil {
		return SampledCell{}, err
	}
	if grid.Columns > 4 || grid.Rows > 8 || len(samples) != int(grid.Columns*grid.Rows) {
		return SampledCell{}, InvalidArgument
	}
	var arena RawArena
	defer arena.close()
	terminal, err := fit.Terminal.native(&arena)
	if err != nil {
		return SampledCell{}, err
	}
	var input [32]C.ArgandRgba
	for index, sample := range samples {
		input[index] = sample.native()
	}
	options := C.ArgandCellFitOptions{glyphs: C.uint32_t(fit.Glyphs), terminal: terminal, cell: fit.Cell.native(),
		gamut: C.ArgandGamutPolicy(fit.Gamut)}
	if fit.Space != nil {
		options.set, options.space = C.ARGAND_CELL_FIT_SET_SPACE, C.ArgandColorSpace(*fit.Space)
	}
	var out C.ArgandSampledCell
	if err := check(C.argand_cell_fit_for(&input[0], grid.native(), &options, &out)); err != nil {
		return SampledCell{}, err
	}
	return sampledCellFromNative(out), nil
}

// CellShape says how much of each pixel of a cell a character covers, row by row from the upper left, 0 for none and 255
// for all: lines, blocks, shades, dots, sextants, octants and wedges, which are geometry and no letters. It is for a host
// that draws its own cells. Nil is a character that a font draws. Give one that is two columns wide the width of both.
func CellShape(character rune, width, height uint32) ([]byte, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	var drawn C.bool
	scalar := C.uint32_t(character)
	if err := check(C.argand_cell_shape(scalar, C.uint32_t(width), C.uint32_t(height), nil, 0, &drawn)); err != nil {
		return nil, err
	}
	if !bool(drawn) {
		return nil, nil
	}
	coverage := make([]byte, int(width)*int(height))
	if err := check(C.argand_cell_shape(scalar, C.uint32_t(width), C.uint32_t(height), (*C.uint8_t)(&coverage[0]),
		C.size_t(len(coverage)), &drawn)); err != nil {
		return nil, err
	}
	return coverage, nil
}

// CanvasInk specifies sample color and owner. Nil Composite selects the native
// source-over default in linear sRGB.
type CanvasInk struct {
	Color     Color
	Owner     uint64
	Composite *CompositeOptions
}

// Canvas owns an RGBA sample grid. Copies share the same owner.
type Canvas struct{ state *canvasState }

type canvasState struct {
	mu     sync.Mutex
	native *C.ArgandCanvas
}

func NewCanvas(size Size) (*Canvas, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	state := &canvasState{}
	if err := check(C.argand_canvas_create(nil, size.native(), &state.native)); err != nil {
		return nil, err
	}
	return &Canvas{state}, nil
}

func (canvas *Canvas) call(operation func(*C.ArgandCanvas) C.ArgandResult) error {
	if canvas == nil || canvas.state == nil {
		return StaleReference
	}
	state := canvas.state
	state.mu.Lock()
	defer state.mu.Unlock()
	if state.native == nil {
		return StaleReference
	}
	return check(operation(state.native))
}

func (canvas *Canvas) Close() {
	if canvas == nil || canvas.state == nil {
		return
	}
	state := canvas.state
	state.mu.Lock()
	defer state.mu.Unlock()
	C.argand_canvas_destroy(state.native)
	state.native = nil
}

func (canvas *Canvas) Size() (Size, error) {
	var size Size
	err := canvas.call(func(value *C.ArgandCanvas) C.ArgandResult {
		size = sizeFromNative(C.argand_canvas_size(value))
		return C.ARGAND_RESULT_OK
	})
	return size, err
}

func (canvas *Canvas) Clear(background Color) error {
	return canvas.call(func(value *C.ArgandCanvas) C.ArgandResult {
		return C.argand_canvas_clear(value, background.native())
	})
}

func (canvas *Canvas) Pixel(at Point) (CanvasPixel, error) {
	var out C.ArgandCanvasPixel
	err := canvas.call(func(value *C.ArgandCanvas) C.ArgandResult {
		return C.argand_canvas_pixel(value, at.native(), &out)
	})
	return CanvasPixel{Color: colorFromNative(out.color), Owner: uint64(out.owner), Covered: bool(out.covered),
		Stamp: uint64(out.stamp)}, err
}

func (canvas *Canvas) draw(ink CanvasInk, draw func(*C.ArgandCanvas, C.ArgandCanvasInk) C.ArgandResult) error {
	return canvas.call(func(canvas *C.ArgandCanvas) C.ArgandResult {
		native := C.ArgandCanvasInk{color: ink.Color.native(), owner: C.ArgandOwnerToken(ink.Owner)}
		if ink.Composite != nil {
			var arena RawArena
			defer arena.close()
			composite, err := nativeSlice[C.ArgandCompositeOptions](&arena, 1)
			if err != nil {
				return C.ARGAND_RESULT_ALLOCATION_FAILED
			}
			composite[0] = *ink.Composite.native()
			native.composite = &composite[0]
		}
		return draw(canvas, native)
	})
}

func (canvas *Canvas) Point(at Point, ink CanvasInk) error {
	return canvas.draw(ink, func(value *C.ArgandCanvas, ink C.ArgandCanvasInk) C.ArgandResult {
		return C.argand_canvas_point(value, at.native(), ink)
	})
}

func (canvas *Canvas) Line(from, to Point, ink CanvasInk) error {
	return canvas.draw(ink, func(value *C.ArgandCanvas, ink C.ArgandCanvasInk) C.ArgandResult {
		return C.argand_canvas_line(value, from.native(), to.native(), ink)
	})
}

func (canvas *Canvas) Triangle(a, b, c Point, ink CanvasInk) error {
	return canvas.draw(ink, func(value *C.ArgandCanvas, ink C.ArgandCanvasInk) C.ArgandResult {
		return C.argand_canvas_triangle(value, a.native(), b.native(), c.native(), ink)
	})
}

func (canvas *Canvas) Fill(bounds Rect, ink CanvasInk) error {
	return canvas.draw(ink, func(value *C.ArgandCanvas, ink C.ArgandCanvasInk) C.ArgandResult {
		return C.argand_canvas_fill(value, bounds.native(), ink)
	})
}

func (canvas *Canvas) Border(bounds Rect, ink CanvasInk) error {
	return canvas.draw(ink, func(value *C.ArgandCanvas, ink C.ArgandCanvasInk) C.ArgandResult {
		return C.argand_canvas_border(value, bounds.native(), ink)
	})
}

// Render returns a frame that owns its cells independently of the canvas.
func (canvas *Canvas) Render(mode GlyphStyle) (*OffscreenFrame, error) {
	state := &offscreenState{}
	if err := canvas.call(func(value *C.ArgandCanvas) C.ArgandResult {
		return C.argand_canvas_render(value, C.ArgandGlyphStyle(mode), nil, &state.native)
	}); err != nil {
		return nil, err
	}
	return &OffscreenFrame{state}, nil
}
