package argand

/*
#include <argand/mix.h>
#include <argand/paint_mix.h>
*/
import "C"

import "runtime"

// MixRounding selects how a channel moves toward another by a coverage.
// MixRoundStock is the stock of whatever record carries the rules.
type MixRounding uint32

const (
	MixRoundStock      MixRounding = C.ARGAND_MIX_ROUND_STOCK
	MixRoundNearest    MixRounding = C.ARGAND_MIX_ROUND_NEAREST
	MixRoundWeighted   MixRounding = C.ARGAND_MIX_ROUND_WEIGHTED
	MixTruncatePermill MixRounding = C.ARGAND_MIX_TRUNCATE_PERMILLE
	MixLinearLight     MixRounding = C.ARGAND_MIX_LINEAR_LIGHT
	MixRatioNearest    MixRounding = C.ARGAND_MIX_RATIO_NEAREST
	MixRatioFloor      MixRounding = C.ARGAND_MIX_RATIO_FLOOR
)

// Flatten selects the coverage of a glyph when its cell reads as one color.
type Flatten uint32

const (
	FlattenStock      Flatten = C.ARGAND_FLATTEN_STOCK
	FlattenCoverage   Flatten = C.ARGAND_FLATTEN_COVERAGE
	FlattenHalfBlocks Flatten = C.ARGAND_FLATTEN_HALF_BLOCKS
	FlattenBackground Flatten = C.ARGAND_FLATTEN_BACKGROUND
	FlattenShapes     Flatten = C.ARGAND_FLATTEN_SHAPES
)

// MixRules is the one rule set every painter that mixes over what is drawn
// uses. The zero value is the stock of the record that carries it. Scale is
// coverage units per whole (zero is one). Custom classify and mix callbacks
// are reachable through NativeAPI.
type MixRules struct {
	Rounding MixRounding
	Flatten  Flatten
	Scale    uint32
}

func (rules MixRules) native() C.ArgandMixRules {
	return C.ArgandMixRules{rounding: C.ArgandMixRounding(rules.Rounding), flatten: C.ArgandFlatten(rules.Flatten),
		scale: C.uint32_t(rules.Scale)}
}

func mixRulesFromNative(rules *C.ArgandMixRules) MixRules {
	if rules == nil {
		return MixRules{}
	}
	return MixRules{Rounding: MixRounding(rules.rounding), Flatten: Flatten(rules.flatten), Scale: uint32(rules.scale)}
}

// Valid reports whether the rounding and flatten are known.
func (rules MixRules) Valid() bool {
	native := rules.native()
	return bool(C.argand_mix_rules_valid(&native))
}

// MixRGBA moves from toward to by coverage / Scale under the rules.
func MixRGBA(from, to Color, coverage float64, rules MixRules) Color {
	native := rules.native()
	return colorFromNative(C.argand_rgba_mix(from.native(), to.native(), C.double(coverage), &native))
}

// FlattenGlyph returns the one opaque color a cell reads as: its background
// mixed toward its ink by the coverage of its glyph.
func FlattenGlyph(glyph string, style Style, rules MixRules) Color {
	native := rules.native()
	out := C.argand_glyph_flatten(nativeBytes(glyph), style.native(), &native)
	runtime.KeepAlive(glyph)
	return colorFromNative(out)
}

// GlyphInk is how a glyph already in a cell takes part in a mix.
type GlyphInk struct {
	Coverage         float64
	Tint, Decorative bool
}

// InkOf classifies a glyph by the stock rule.
func InkOf(glyph string) GlyphInk {
	out := C.argand_glyph_ink(nativeBytes(glyph))
	runtime.KeepAlive(glyph)
	return GlyphInk{Coverage: float64(out.coverage), Tint: bool(out.tint), Decorative: bool(out.decorative)}
}

// MixInk and MixErase select what a mixed fill does to the glyphs beneath.
type MixInk uint32

const (
	MixInkKeep   MixInk = C.ARGAND_MIX_INK_KEEP
	MixInkTinted MixInk = C.ARGAND_MIX_INK_TINTED
	MixInkAll    MixInk = C.ARGAND_MIX_INK_ALL
)

type MixErase uint32

const (
	MixEraseNone MixErase = C.ARGAND_MIX_ERASE_NONE
	MixEraseText MixErase = C.ARGAND_MIX_ERASE_TEXT
	MixEraseAll  MixErase = C.ARGAND_MIX_ERASE_ALL
)

// MixOptions mix paints over the frame in encoded sRGB by exact coverage.
// The zero value keeps glyphs and their ink. A zero width policy writes every
// glyph one column.
type MixOptions struct {
	Ink                        MixInk
	Erase                      MixErase
	Rules                      MixRules
	AmbiguousWidth, EmojiWidth WidthChoice
}

func (options MixOptions) native() C.ArgandMixOptions {
	return C.ArgandMixOptions{ink: C.ArgandMixInk(options.Ink), erase: C.ArgandMixErase(options.Erase), rules: options.Rules.native(),
		width: C.ArgandWidthPolicy{ambiguous: C.ArgandWidthChoice(options.AmbiguousWidth), emoji: C.ArgandWidthChoice(options.EmojiWidth)}}
}

// Tint is a color mixed over the frame at a coverage.
type Tint struct {
	Color Color
	Alpha float64
}

func (tint Tint) native() C.ArgandTint {
	return C.ArgandTint{color: tint.Color.native(), alpha: C.double(tint.Alpha)}
}

// MixFill mixes color into the background of each visible cell in bounds.
func (context *Paint) MixFill(bounds Rect, color Color, alpha float64, options MixOptions) error {
	if err := context.check(); err != nil {
		return err
	}
	native := options.native()
	return check(C.argand_paint_mix_fill(context.native, bounds.native(), color.native(), C.double(alpha), &native))
}

// MixGlyph writes one single-column glyph whose ink is color mixed over the cell.
func (context *Paint) MixGlyph(at Point, glyph string, color Color, alpha float64, options MixOptions) error {
	if err := context.check(); err != nil {
		return err
	}
	native := options.native()
	result := C.argand_paint_mix_glyph(context.native, at.native(), nativeBytes(glyph), color.native(), C.double(alpha), &native)
	runtime.KeepAlive(glyph)
	return check(result)
}

// MixCell writes one glyph over a scrim mixed toward the cell beneath.
func (context *Paint) MixCell(at Point, glyph string, ink, scrim Tint, options MixOptions) error {
	if err := context.check(); err != nil {
		return err
	}
	native := options.native()
	result := C.argand_paint_mix_cell(context.native, at.native(), nativeBytes(glyph), ink.native(), scrim.native(), &native)
	runtime.KeepAlive(glyph)
	return check(result)
}

// Peek reads the cell at a local position as it stands under this paint.
// The Boolean is false outside the node's visible clip.
func (context *Paint) Peek(at Point) (Cell, bool, error) {
	if err := context.check(); err != nil {
		return Cell{}, false, err
	}
	var out C.ArgandCellView
	if !bool(C.argand_paint_peek(context.native, at.native(), &out)) {
		return Cell{}, false, nil
	}
	glyph, err := copyBytes(out.glyph)
	return Cell{Glyph: glyph, Lead: pointFromNative(out.lead), Columns: uint8(out.glyph_columns),
		Owner: uint64(out.owner), Style: styleFromNative(out.style)}, true, err
}
