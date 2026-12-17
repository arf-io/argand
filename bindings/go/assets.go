package argand

/*
#include <argand/cell_art.h>
#include <argand/cell_layer.h>
#include <argand/material.h>
#include <argand/outline_font.h>
#include <argand/palette.h>
#include <argand/shade.h>
#include <argand/tdf.h>

extern ArgandResult argandGoCellShade(uintptr_t handle, ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep);

static ArgandResult go_layer_shade(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    return argandGoCellShade((uintptr_t)context, (ArgandShadeSample *)sample, out, keep);
}

static ArgandResult go_cell_layer_shade(ArgandCellLayer *layer, ArgandCellRect bounds, ArgandTimeUs now, ArgandMotionPolicy motion,
                                    ArgandMixRules rules, uintptr_t handle)
{
    return argand_cell_layer_shade(layer, bounds, now, motion, rules, go_layer_shade, (void *)handle);
}
*/
import "C"

import (
	"runtime"
	"runtime/cgo"
	"sync"
	"unsafe"
)

func assetBytes(data []byte) C.ArgandByteView {
	return C.ArgandByteView{data: (*C.char)(unsafe.Pointer(unsafe.SliceData(data))), count: C.size_t(len(data))}
}

// LayerCell is one resolved cell: a scalar (32 is a space) and opaque colors.
type LayerCell struct {
	Scalar                 rune
	Foreground, Background Color
}

func (cell LayerCell) native() C.ArgandDrawnCell {
	return C.ArgandDrawnCell{scalar: C.uint32_t(cell.Scalar), foreground: cell.Foreground.native(),
		background: cell.Background.native()}
}

func layerCellFromNative(cell C.ArgandDrawnCell) LayerCell {
	return LayerCell{Scalar: rune(cell.scalar), Foreground: colorFromNative(cell.foreground),
		Background: colorFromNative(cell.background)}
}

// CellLayer is a grid of resolved cells painted after sample resolution:
// glyph stamps, braille dots, tints and layers composited onto a host. Its
// zero mix rules mix by weighted rounding and flatten by half blocks. Copies
// share one owner. Concurrent and reentrant operations return WrongPhase.
type CellLayer struct{ state *cellLayerState }

type cellLayerState struct {
	mu     sync.Mutex
	native *C.ArgandCellLayer
}

func NewCellLayer(size Size) (*CellLayer, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	state := &cellLayerState{}
	if err := check(C.argand_cell_layer_create(nil, size.native(), &state.native)); err != nil {
		return nil, err
	}
	return &CellLayer{state: state}, nil
}

func (layer *CellLayer) borrow() (*C.ArgandCellLayer, func(), error) {
	if layer == nil || layer.state == nil {
		return nil, nil, StaleReference
	}
	state := layer.state
	if !state.mu.TryLock() {
		return nil, nil, WrongPhase
	}
	if state.native == nil {
		state.mu.Unlock()
		return nil, nil, StaleReference
	}
	return state.native, state.mu.Unlock, nil
}

func (layer *CellLayer) call(operation func(*C.ArgandCellLayer) C.ArgandResult) error {
	native, release, err := layer.borrow()
	if err != nil {
		return err
	}
	defer release()
	return check(operation(native))
}

// Close releases the layer and invalidates any copies of it.
func (layer *CellLayer) Close() error {
	native, release, err := layer.borrow()
	if err == StaleReference {
		return nil
	}
	if err != nil {
		return err
	}
	defer release()
	C.argand_cell_layer_destroy(native)
	layer.state.native = nil
	return nil
}

func (layer *CellLayer) Size() (Size, error) {
	var size Size
	err := layer.call(func(native *C.ArgandCellLayer) C.ArgandResult {
		size = sizeFromNative(C.argand_cell_layer_size(native))
		return C.ARGAND_RESULT_OK
	})
	return size, err
}

func (layer *CellLayer) Fill(cell LayerCell) error {
	return layer.call(func(native *C.ArgandCellLayer) C.ArgandResult { return C.argand_cell_layer_fill(native, cell.native()) })
}

func (layer *CellLayer) Cell(at Point) (LayerCell, error) {
	var out C.ArgandDrawnCell
	err := layer.call(func(native *C.ArgandCellLayer) C.ArgandResult { return C.argand_cell_layer_get(native, at.native(), &out) })
	return layerCellFromNative(out), err
}

func (layer *CellLayer) SetCell(at Point, cell LayerCell) error {
	return layer.call(func(native *C.ArgandCellLayer) C.ArgandResult {
		return C.argand_cell_layer_set(native, at.native(), cell.native())
	})
}

// Glyph stamps a scalar: the background becomes the flattened cell and the
// ink mixes from it toward color by alpha.
func (layer *CellLayer) Glyph(at Point, scalar rune, color Color, alpha float64, rules MixRules) error {
	return layer.call(func(native *C.ArgandCellLayer) C.ArgandResult {
		return C.argand_cell_layer_glyph(native, at.native(), C.uint32_t(scalar), color.native(), C.double(alpha), rules.native())
	})
}

// Tint mixes the background toward color by alpha, from the flattened cell
// when flatten is set.
func (layer *CellLayer) Tint(at Point, color Color, alpha float64, flatten bool, rules MixRules) error {
	return layer.call(func(native *C.ArgandCellLayer) C.ArgandResult {
		return C.argand_cell_layer_tint(native, at.native(), color.native(), C.double(alpha), C.bool(flatten), rules.native())
	})
}

// Dot lights one braille dot at a sample of the 2 by 4 grid.
func (layer *CellLayer) Dot(sample Point, color Color, alpha float64, rules MixRules) error {
	return layer.call(func(native *C.ArgandCellLayer) C.ArgandResult {
		return C.argand_cell_layer_dot(native, sample.native(), color.native(), C.double(alpha), rules.native())
	})
}

// Line draws a braille line between cell-unit points.
func (layer *CellLayer) Line(from, to ContinuousPoint, color Color, alpha float64, rules MixRules) error {
	return layer.call(func(native *C.ArgandCellLayer) C.ArgandResult {
		return C.argand_cell_layer_line(native, C.double(from.X), C.double(from.Y), C.double(to.X), C.double(to.Y),
			color.native(), C.double(alpha), rules.native())
	})
}

// Shade rewrites every cell of a region in row order through a Go shade.
func (layer *CellLayer) Shade(bounds Rect, now uint64, motion Motion, rules MixRules, shade CellShade) error {
	if shade == nil {
		return InvalidArgument
	}
	owner := &callOwner{}
	defer owner.close()
	handle := cgo.NewHandle(&callbackTarget{owner: owner, phase: "layer shade", call: shade})
	defer handle.Delete()
	err := layer.call(func(native *C.ArgandCellLayer) C.ArgandResult {
		return C.go_cell_layer_shade(native, bounds.native(), C.ArgandTimeUs(now), C.ArgandMotionPolicy(motion), rules.native(),
			C.uintptr_t(handle))
	})
	return owner.result(err)
}

// CellComposite places a source layer onto a host: each cell lands at
// floor(Origin + source - Pivot + 0.5). Cells matching Key contribute
// nothing on that channel; weights mix the background and stamp the glyph.
type CellComposite struct {
	Origin                             ContinuousPoint
	Pivot                              Point
	ForegroundWeight, BackgroundWeight float64
	Key                                Color
	Rules                              MixRules
}

// DefaultCellComposite has both weights one, a black key and stock rules.
func DefaultCellComposite() CellComposite {
	native := C.argand_cell_composite_options_default()
	return CellComposite{Origin: ContinuousPoint{float64(native.origin_x), float64(native.origin_y)},
		Pivot: pointFromNative(native.pivot), ForegroundWeight: float64(native.foreground_weight),
		BackgroundWeight: float64(native.background_weight), Key: colorFromNative(native.key),
		Rules: mixRulesFromNative(&native.rules)}
}

func (layer *CellLayer) Composite(source *CellLayer, options CellComposite) error {
	if source == nil || layer != nil && layer.state != nil && source.state == layer.state {
		return InvalidArgument
	}
	sourceNative, release, err := source.borrow()
	if err != nil {
		return err
	}
	defer release()
	record := C.ArgandCellCompositeOptions{origin_x: C.double(options.Origin.X), origin_y: C.double(options.Origin.Y),
		pivot: options.Pivot.native(), foreground_weight: C.double(options.ForegroundWeight),
		background_weight: C.double(options.BackgroundWeight), key: options.Key.native(), rules: options.Rules.native()}
	return layer.call(func(native *C.ArgandCellLayer) C.ArgandResult {
		return C.argand_cell_layer_composite(native, sourceNative, &record)
	})
}

// ReadFrame copies a frame's lead cells into a layer of the same size.
func (layer *CellLayer) ReadFrame(frame Frame) error {
	native, release, err := frame.borrow()
	if err != nil {
		return err
	}
	defer release()
	return layer.call(func(cells *C.ArgandCellLayer) C.ArgandResult { return C.argand_cell_layer_read_frame(cells, native) })
}

// WriteFrame stores each scalar of the layer as one column with owner zero.
func (layer *CellLayer) WriteFrame(frame *OffscreenFrame) error {
	cells, release, err := layer.borrow()
	if err != nil {
		return err
	}
	defer release()
	return frame.call(func(native *C.ArgandFrame) C.ArgandResult { return C.argand_cell_layer_write_frame(cells, native) })
}

// ArtCell is one cell of art. Scalar zero is transparent.
type ArtCell struct {
	Scalar                 rune
	Foreground, Background Color
}

// CellArt owns a retained rectangle of art cells. Copies share one owner.
type CellArt struct{ state *cellArtState }

type cellArtState struct {
	mu     sync.Mutex
	native *C.ArgandCellArt
}

func NewCellArt(size Size) (*CellArt, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	art := &CellArt{state: &cellArtState{}}
	if err := check(C.argand_cell_art_create(nil, size.native(), &art.state.native)); err != nil {
		return nil, err
	}
	return art, nil
}

// ANSIArtLimits bound decoding; zero is unbounded extents and 8 Mi cells.
type ANSIArtLimits struct {
	MaxColumns, MaxRows uint32
	MaxCells            uint64
}

// DecodeANSIArt reads UTF-8 text with SGR colors, CR and LF.
func DecodeANSIArt(text string, limits ANSIArtLimits) (*CellArt, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	options := C.ArgandAnsiArtOptions{max_columns: C.uint32_t(limits.MaxColumns), max_rows: C.uint32_t(limits.MaxRows),
		max_cells: C.uint64_t(limits.MaxCells)}
	art := &CellArt{state: &cellArtState{}}
	status := C.argand_cell_art_decode_ansi(nativeBytes(text), &options, nil, &art.state.native)
	runtime.KeepAlive(text)
	if err := check(status); err != nil {
		return nil, err
	}
	return art, nil
}

func (art *CellArt) borrow() (*C.ArgandCellArt, func(), error) {
	if art == nil || art.state == nil {
		return nil, nil, StaleReference
	}
	state := art.state
	if !state.mu.TryLock() {
		return nil, nil, WrongPhase
	}
	if state.native == nil {
		state.mu.Unlock()
		return nil, nil, StaleReference
	}
	return state.native, state.mu.Unlock, nil
}

// Close releases the art and invalidates any copies of it.
func (art *CellArt) Close() error {
	native, release, err := art.borrow()
	if err == StaleReference {
		return nil
	}
	if err != nil {
		return err
	}
	defer release()
	C.argand_cell_art_destroy(native)
	art.state.native = nil
	return nil
}

func (art *CellArt) Set(at Point, cell ArtCell) error {
	native, release, err := art.borrow()
	if err != nil {
		return err
	}
	defer release()
	return check(C.argand_cell_art_set(native, at.native(), C.ArgandDrawnCell{scalar: C.uint32_t(cell.Scalar),
		foreground: cell.Foreground.native(), background: cell.Background.native()}))
}

// Cells copies the art's size and row-major cells.
func (art *CellArt) Cells() (Size, []ArtCell, error) {
	native, release, err := art.borrow()
	if err != nil {
		return Size{}, nil, err
	}
	defer release()
	view := C.argand_cell_art_view(native)
	size := sizeFromNative(view.size)
	cells := make([]ArtCell, int(size.Columns)*int(size.Rows))
	for i, cell := range unsafe.Slice(view.cells, len(cells)) {
		cells[i] = ArtCell{Scalar: rune(cell.scalar), Foreground: colorFromNative(cell.foreground),
			Background: colorFromNative(cell.background)}
	}
	return size, cells, nil
}

// CellArtOptions draw art at an opacity; below one the art mixes with the
// color each cell beneath flattens to.
type CellArtOptions struct {
	Art     *CellArt
	Opacity float64
	Mix     MixRules
}

func (options CellArtOptions) with(draw func(*C.ArgandCellArtOptions) C.ArgandResult) C.ArgandResult {
	native, release, err := options.Art.borrow()
	if err != nil {
		return nativeStatus(err)
	}
	defer release()
	record := C.ArgandCellArtOptions{art: C.argand_cell_art_view(native), opacity: C.double(options.Opacity), mix: options.Mix.native()}
	return draw(&record)
}

// MountCellArt mounts a leaf that measures to the art and draws a copy of it.
func (tree *Tree) MountCellArt(parent Node, mount MountOptions, options CellArtOptions) (Node, error) {
	return tree.mountNative(parent, func(native *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		return options.with(func(record *C.ArgandCellArtOptions) C.ArgandResult {
			return C.argand_cell_art_mount(native, parent, mount.native(), record, out)
		})
	})
}

func (tree *Tree) UpdateCellArt(node Node, options CellArtOptions) error {
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return options.with(func(record *C.ArgandCellArtOptions) C.ArgandResult { return C.argand_cell_art_update(native, id, record) })
	})
}

// CellArt draws art in the component clip at a local cell.
func (context *Paint) CellArt(at Point, options CellArtOptions) error {
	if err := context.check(); err != nil {
		return err
	}
	return check(options.with(func(record *C.ArgandCellArtOptions) C.ArgandResult {
		return C.argand_paint_cell_art(context.native, at.native(), record)
	}))
}

// CellArt draws art with its upper left at a view-local cell.
func (surface Surface) CellArt(at Point, options CellArtOptions, owner uint64) error {
	return surface.withView(func(_ *RawArena, view *C.ArgandSurfaceView) error {
		return check(options.with(func(record *C.ArgandCellArtOptions) C.ArgandResult {
			return C.argand_surface_cell_art(view, at.native(), record, C.ArgandOwnerToken(owner))
		}))
	})
}

type TDFKind uint32

const (
	TDFOutline TDFKind = C.ARGAND_TDF_OUTLINE
	TDFBlock   TDFKind = C.ARGAND_TDF_BLOCK
	TDFColor   TDFKind = C.ARGAND_TDF_COLOR
)

// TDFFontInfo describes one TheDraw font of a file.
type TDFFontInfo struct {
	Name            string
	Kind            TDFKind
	Spacing, Height uint8
	Glyphs          uint32
}

// TDFFonts owns a decoded TheDraw font file. Copies share one owner.
type TDFFonts struct{ state *tdfFontsState }

type tdfFontsState struct {
	mu     sync.Mutex
	native *C.ArgandTdfFontSet
}

func DecodeTDF(data []byte) (*TDFFonts, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	set := &TDFFonts{state: &tdfFontsState{}}
	status := C.argand_tdf_decode(assetBytes(data), nil, &set.state.native)
	runtime.KeepAlive(data)
	if err := check(status); err != nil {
		return nil, err
	}
	return set, nil
}

func (set *TDFFonts) use(call func(*C.ArgandTdfFontSet) error) error {
	if set == nil || set.state == nil {
		return StaleReference
	}
	state := set.state
	state.mu.Lock()
	defer state.mu.Unlock()
	if state.native == nil {
		return StaleReference
	}
	return call(state.native)
}

func (set *TDFFonts) Close() {
	_ = set.use(func(native *C.ArgandTdfFontSet) error {
		C.argand_tdf_destroy(native)
		set.state.native = nil
		return nil
	})
}

func (set *TDFFonts) Count() (uint, error) {
	var count uint
	err := set.use(func(native *C.ArgandTdfFontSet) error {
		count = uint(C.argand_tdf_font_count(native))
		return nil
	})
	return count, err
}

func (set *TDFFonts) Info(font uint) (TDFFontInfo, error) {
	var info TDFFontInfo
	err := set.use(func(native *C.ArgandTdfFontSet) error {
		var out C.ArgandTdfFontInfo
		if err := check(C.argand_tdf_font_info(native, C.size_t(font), &out)); err != nil {
			return err
		}
		name, err := copyBytes(out.name)
		info = TDFFontInfo{Name: name, Kind: TDFKind(out.kind), Spacing: uint8(out.spacing), Height: uint8(out.height),
			Glyphs: uint32(out.glyphs)}
		return err
	})
	return info, err
}

// TDFTextOptions lay out lettering. Outline maps an outline font's codes
// 'A'..'R' to scalars and is required for outline fonts.
type TDFTextOptions struct {
	Font              uint
	Colors            Style
	Outline           *[18]rune
	ExtraSpacing      int32
	SpaceColumns      uint32
	TransparentBlanks bool
	ICEColors         bool
}

// Render lays out text as owned cell art.
func (set *TDFFonts) Render(text string, options TDFTextOptions) (*CellArt, error) {
	art := &CellArt{state: &cellArtState{}}
	err := set.use(func(native *C.ArgandTdfFontSet) error {
		record := C.ArgandTdfTextOptions{font: C.size_t(options.Font), colors: options.Colors.native(),
			extra_spacing: C.int32_t(options.ExtraSpacing), space_columns: C.uint32_t(options.SpaceColumns),
			transparent_blanks: C.bool(options.TransparentBlanks), ice_colors: C.bool(options.ICEColors)}
		var arena RawArena
		defer arena.close()
		if options.Outline != nil {
			outline, err := nativeSlice[C.ArgandTdfOutlineStyle](&arena, 1)
			if err != nil {
				return err
			}
			for i, scalar := range options.Outline {
				outline[0].glyphs[i] = C.uint32_t(scalar)
			}
			record.outline = &outline[0]
		}
		status := C.argand_tdf_render(native, nativeBytes(text), &record, nil, &art.state.native)
		runtime.KeepAlive(text)
		return check(status)
	})
	if err != nil {
		return nil, err
	}
	return art, nil
}

// CP437Scalar is the Unicode scalar of one CP437 byte.
func CP437Scalar(value byte) rune { return rune(C.argand_cp437_scalar(C.uint8_t(value))) }

// NamedPalette is one palette of a palette file.
type NamedPalette struct {
	ID, Name, Group, Note string
	Background, Ink       Color
	Colors                Palette
}

// PaletteLimits bound decoding; zero is 4096 palettes of 256 colors.
type PaletteLimits struct{ MaxPalettes, MaxColors uint32 }

// DecodePalettes reads the palettes.json format and
// returns copies of every palette in order.
func DecodePalettes(json []byte, limits PaletteLimits) ([]NamedPalette, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	var set *C.ArgandPaletteSet
	native := C.ArgandPaletteLimits{max_palettes: C.uint32_t(limits.MaxPalettes), max_colors: C.uint32_t(limits.MaxColors)}
	status := C.argand_palette_set_decode_json(assetBytes(json), &native, nil, &set)
	runtime.KeepAlive(json)
	if err := check(status); err != nil {
		return nil, err
	}
	defer C.argand_palette_set_destroy(set)
	palettes := make([]NamedPalette, int(C.argand_palette_set_count(set)))
	for i := range palettes {
		var entry C.ArgandNamedPalette
		if err := check(C.argand_palette_set_entry(set, C.size_t(i), &entry)); err != nil {
			return nil, err
		}
		palette, err := namedPaletteFromNative(&entry)
		if err != nil {
			return nil, err
		}
		palettes[i] = palette
	}
	return palettes, nil
}

func namedPaletteFromNative(entry *C.ArgandNamedPalette) (NamedPalette, error) {
	palette := NamedPalette{Background: colorFromNative(entry.background), Ink: colorFromNative(entry.ink)}
	for _, text := range []struct {
		view C.ArgandByteView
		out  *string
	}{{entry.id, &palette.ID}, {entry.name, &palette.Name}, {entry.group, &palette.Group}, {entry.note, &palette.Note}} {
		value, err := copyBytes(text.view)
		if err != nil {
			return NamedPalette{}, err
		}
		*text.out = value
	}
	for _, color := range unsafe.Slice(entry.colors.colors, int(entry.colors.count)) {
		palette.Colors = append(palette.Colors, colorFromNative(color))
	}
	return palette, nil
}

// ParseHexColor reads "#rrggbb" or "#rgb", opaque.
func ParseHexColor(text string) (Color, error) {
	var out C.ArgandRgba
	status := C.argand_color_parse_hex(nativeBytes(text), &out)
	runtime.KeepAlive(text)
	return colorFromNative(out), check(status)
}

// XtermColor is entry 0..255 of the xterm palette.
func XtermColor(index uint32) (Color, error) {
	var out C.ArgandRgba
	status := C.argand_palette_xterm(C.uint32_t(index), &out)
	return colorFromNative(out), check(status)
}

// OutlineFontMetrics are a font's design units.
type OutlineFontMetrics struct {
	UnitsPerEm                   uint16
	Ascender, Descender, LineGap int16
	Glyphs                       uint32
}

// OutlineFont owns a TrueType or OpenType CFF font that draws onto a canvas.
// Copies share one owner.
type OutlineFont struct{ state *outlineFontState }

type outlineFontState struct {
	mu     sync.Mutex
	native *C.ArgandOutlineFont
}

func DecodeOutlineFont(data []byte) (*OutlineFont, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	font := &OutlineFont{state: &outlineFontState{}}
	status := C.argand_outline_font_decode(assetBytes(data), nil, &font.state.native)
	runtime.KeepAlive(data)
	if err := check(status); err != nil {
		return nil, err
	}
	return font, nil
}

func (font *OutlineFont) use(call func(*C.ArgandOutlineFont) C.ArgandResult) error {
	if font == nil || font.state == nil {
		return StaleReference
	}
	state := font.state
	state.mu.Lock()
	defer state.mu.Unlock()
	if state.native == nil {
		return StaleReference
	}
	return check(call(state.native))
}

func (font *OutlineFont) Close() {
	_ = font.use(func(native *C.ArgandOutlineFont) C.ArgandResult {
		C.argand_outline_font_destroy(native)
		font.state.native = nil
		return C.ARGAND_RESULT_OK
	})
}

func (font *OutlineFont) Metrics() (OutlineFontMetrics, error) {
	var out C.ArgandOutlineFontMetrics
	err := font.use(func(native *C.ArgandOutlineFont) C.ArgandResult { return C.argand_outline_font_metrics(native, &out) })
	return OutlineFontMetrics{UnitsPerEm: uint16(out.units_per_em), Ascender: int16(out.ascender),
		Descender: int16(out.descender), LineGap: int16(out.line_gap), Glyphs: uint32(out.glyphs)}, err
}

// Glyph maps a scalar to its glyph index, zero when unmapped.
func (font *OutlineFont) Glyph(scalar rune) (uint32, error) {
	var out C.uint32_t
	err := font.use(func(native *C.ArgandOutlineFont) C.ArgandResult {
		return C.argand_outline_font_glyph(native, C.uint32_t(scalar), &out)
	})
	return uint32(out), err
}

func (font *OutlineFont) Advance(glyph uint32) (int32, error) {
	var out C.int32_t
	err := font.use(func(native *C.ArgandOutlineFont) C.ArgandResult {
		return C.argand_outline_font_advance(native, C.uint32_t(glyph), &out)
	})
	return int32(out), err
}

func (font *OutlineFont) Kerning(left, right uint32) (int32, error) {
	var out C.int32_t
	err := font.use(func(native *C.ArgandOutlineFont) C.ArgandResult {
		return C.argand_outline_font_kerning(native, C.uint32_t(left), C.uint32_t(right), &out)
	})
	return int32(out), err
}

// OutlineText places text in canvas samples: Size samples per em, the pen at
// X, Y on the baseline. Zero Aspect is one, zero Threshold is one half, zero
// Oversample is 16.
type OutlineText struct {
	Size, X, Y, Aspect float64
	Ink                CanvasInk
	Threshold          float64
	CoverageAlpha      bool
	Oversample         uint8
	Kerning            bool
	Tracking           float64
}

func (text OutlineText) native(ink C.ArgandCanvasInk) C.ArgandOutlineTextOptions {
	return C.ArgandOutlineTextOptions{size: C.double(text.Size), x: C.double(text.X), y: C.double(text.Y),
		aspect: C.double(text.Aspect), ink: ink, threshold: C.double(text.Threshold),
		coverage_alpha: C.bool(text.CoverageAlpha), oversample: C.uint8_t(text.Oversample),
		kerning: C.bool(text.Kerning), tracking: C.double(text.Tracking)}
}

// Draw draws UTF-8 text onto the canvas and returns the pen travel.
func (font *OutlineFont) Draw(canvas *Canvas, text string, options OutlineText) (float64, error) {
	var advance C.double
	err := canvas.draw(options.Ink, func(value *C.ArgandCanvas, ink C.ArgandCanvasInk) C.ArgandResult {
		record := options.native(ink)
		err := font.use(func(native *C.ArgandOutlineFont) C.ArgandResult {
			return C.argand_outline_text_draw(native, value, nativeBytes(text), &record, &advance)
		})
		runtime.KeepAlive(text)
		if err != nil {
			return nativeStatus(err)
		}
		return C.ARGAND_RESULT_OK
	})
	return float64(advance), err
}

// Measure returns the width in samples Draw would advance.
func (font *OutlineFont) Measure(text string, options OutlineText) (float64, error) {
	var advance C.double
	record := options.native(C.ArgandCanvasInk{})
	err := font.use(func(native *C.ArgandOutlineFont) C.ArgandResult {
		return C.argand_outline_text_measure(native, nativeBytes(text), &record, &advance)
	})
	runtime.KeepAlive(text)
	return float64(advance), err
}

// MaterialMix writes a node's fills and glyphs by the encoded-sRGB mix rule
// at exact coverages instead of the surface's linear-light blend.
type MaterialMix struct {
	FillAlpha, InkAlpha float64
	Fill, Glyph         MixOptions
}

// Material colors a mounted node from paint samples: Ink recolors every
// glyph, Fill fills the node beneath its own output. Origin is where the
// node's local origin lies in the paint's space.
//
// IndexStep walks the ink's sample index along the node's glyphs (glyph n
// samples at Index + IndexStep*n) and FillIndexStep the fill's along its
// cells in row order. InkComposite and FillComposite set how the node's glyph
// ink and fills combine with what is beneath (nil is source-over); a glyph
// beneath a composited fill shows through the same composite. They are not
// combined with Mix. InkEffects and FillEffects apply in order to every
// glyph's ink and every fill color.
type Material struct {
	Ink, Fill                   *PaintSource
	Origin                      Point
	Centers                     bool
	Index                       float64
	InkOpacity, FillOpacity     float64
	Conversion                  RGBAConversion
	RepaintUs                   uint64
	Mix                         *MaterialMix
	IndexStep, FillIndexStep    float64
	InkComposite, FillComposite *CompositeOptions
	InkEffects, FillEffects     []ColorEffect
}

// SetMaterial installs a material as the node's paint hook, replacing any
// hook. SetPaintHook(node, nil) removes it.
func (tree *Tree) SetMaterial(node Node, material Material) error {
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		held := &lease{}
		arena := held.storage(tree.state)
		record, err := nativeSlice[C.ArgandMaterialHook](arena, 1)
		if err != nil {
			held.release()
			return nativeStatus(err)
		}
		hook := &record[0]
		if hook.ink, err = material.Ink.native(arena); err == nil {
			if hook.fill, err = material.Fill.native(arena); err == nil {
				hook.conversion, err = material.Conversion.native(arena)
			}
		}
		if err == nil && material.Mix != nil {
			mix, allocated := nativeSlice[C.ArgandMaterialMix](arena, 1)
			if err = allocated; err == nil {
				mix[0] = C.ArgandMaterialMix{fill_alpha: C.double(material.Mix.FillAlpha), ink_alpha: C.double(material.Mix.InkAlpha),
					fill: material.Mix.Fill.native(), glyph: material.Mix.Glyph.native()}
				hook.mix = &mix[0]
			}
		}
		if err != nil {
			held.release()
			return nativeStatus(err)
		}
		if err == nil {
			hook.ink_effects, hook.ink_effect_count, err = arenaEffects(arena, material.InkEffects)
		}
		if err == nil {
			hook.fill_effects, hook.fill_effect_count, err = arenaEffects(arena, material.FillEffects)
		}
		for _, composite := range []struct {
			options *CompositeOptions
			out     **C.ArgandCompositeOptions
		}{{material.InkComposite, &hook.ink_composite}, {material.FillComposite, &hook.fill_composite}} {
			if err != nil || composite.options == nil {
				continue
			}
			record, allocated := nativeSlice[C.ArgandCompositeOptions](arena, 1)
			if err = allocated; err == nil {
				record[0] = *composite.options.native()
				*composite.out = &record[0]
			}
		}
		if err != nil {
			held.release()
			return nativeStatus(err)
		}
		hook.index_step, hook.fill_index_step = C.double(material.IndexStep), C.double(material.FillIndexStep)
		hook.origin, hook.centers, hook.index = material.Origin.native(), C.bool(material.Centers), C.double(material.Index)
		hook.ink_opacity, hook.fill_opacity = C.double(material.InkOpacity), C.double(material.FillOpacity)
		hook.repaint_us = C.ArgandTimeUs(material.RepaintUs)
		paint := C.argand_material_hook(hook)
		status := C.argand_tree_set_paint_hook(native, id, &paint)
		if status == C.ARGAND_RESULT_OK {
			tree.state.keep(id, leasePaintHook, held)
		} else {
			held.release()
		}
		return status
	})
}
