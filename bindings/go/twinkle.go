package argand

/*
#include <argand/twinkle.h>
*/
import "C"

import "unsafe"

// TwinkleShape selects how a light's brightness varies with time.
type TwinkleShape uint32

const (
	// TwinkleNone is a steady light.
	TwinkleNone TwinkleShape = C.ARGAND_TWINKLE_NONE
	// TwinkleSine waves between floor and peak.
	TwinkleSine TwinkleShape = C.ARGAND_TWINKLE_SINE
	// TwinklePulse flares once a period, sharper with the exponent (zero is 8).
	TwinklePulse TwinkleShape = C.ARGAND_TWINKLE_PULSE
	// TwinkleEnvelope is lit for Duty of the period (zero: 0.5), rising for
	// Attack of the lit time (zero: 0.35), and at floor otherwise.
	TwinkleEnvelope TwinkleShape = C.ARGAND_TWINKLE_ENVELOPE
)

// Twinkle is a light's brightness over time. Every light has its own period,
// PeriodUs plus its variation's share of PeriodRangeUs, and starts at its own
// phase. A zero Peak is 1; TwinkleNone, or a zero period, is steady at 1.
type Twinkle struct {
	Shape                               TwinkleShape
	PeriodUs, PeriodRangeUs             uint64
	Floor, Peak, Exponent, Duty, Attack float64
}

func (twinkle Twinkle) native() C.ArgandTwinkle {
	return C.ArgandTwinkle{shape: C.ArgandTwinkleShape(twinkle.Shape), period_us: C.ArgandTimeUs(twinkle.PeriodUs),
		period_range_us: C.ArgandTimeUs(twinkle.PeriodRangeUs), floor: C.double(twinkle.Floor),
		peak: C.double(twinkle.Peak), exponent: C.double(twinkle.Exponent), duty: C.double(twinkle.Duty),
		attack: C.double(twinkle.Attack)}
}

// Valid reports whether the shape is known and every member is in range.
func (twinkle Twinkle) Valid() bool {
	native := twinkle.native()
	return bool(C.argand_twinkle_valid(&native))
}

// Level is TwinkleLevel of this twinkle.
func (twinkle Twinkle) Level(time uint64, phase, variation float64) (level, rise float64) {
	return TwinkleLevel(&twinkle, time, phase, variation)
}

// TwinkleLevel returns the brightness in [0, 1] at time of a light with
// phase and variation in [0, 1), and how far it is from floor (0) toward
// peak (1). A nil or invalid twinkle is a steady (1, 0).
func TwinkleLevel(twinkle *Twinkle, time uint64, phase, variation float64) (level, rise float64) {
	var native *C.ArgandTwinkle
	if twinkle != nil {
		record := twinkle.native()
		native = &record
	}
	var out C.double
	level = float64(C.argand_twinkle_level(native, C.ArgandTimeUs(time), C.double(phase), C.double(variation), &out))
	return level, float64(out)
}

// CellStars is a flat sky of stock twinkling stars fixed to the screen. A cell
// holds a star with probability Density (zero: 0.03), chosen by a hash of Seed
// and the cell. The star draws one of Glyphs (empty: a middle dot, a period, a
// plus and an asterisk) in one of Palette (empty: Color, or a pale white when
// that is transparent), at Alpha (zero: 1) times the twinkle.
type CellStars struct {
	Seed    uint32
	Density float64
	Glyphs  []rune
	Palette []Color
	Color   Color
	Alpha   float64
	Twinkle Twinkle
}

// CellStar is one sampled cell of a sky of CellStars.
type CellStar struct {
	// Visible is false for an empty cell or a star whose light is out.
	Visible bool
	Glyph   rune
	Color   Color
	Alpha   float64
}

// native builds the record with its glyph and palette arrays in arena, which
// must outlive every native read of the record.
func (stars *CellStars) native(arena *RawArena) (C.ArgandCellStars, error) {
	glyphs, err := nativeSlice[C.uint32_t](arena, len(stars.Glyphs))
	if err != nil {
		return C.ArgandCellStars{}, err
	}
	for index, glyph := range stars.Glyphs {
		glyphs[index] = C.uint32_t(glyph)
	}
	palette, err := arenaColors(arena, stars.Palette)
	if err != nil {
		return C.ArgandCellStars{}, err
	}
	return C.ArgandCellStars{seed: C.uint32_t(stars.Seed), density: C.double(stars.Density),
		glyphs: unsafe.SliceData(glyphs), glyph_count: C.size_t(len(glyphs)), palette: palette,
		palette_count: C.size_t(len(stars.Palette)), color: stars.Color.native(), alpha: C.double(stars.Alpha),
		twinkle: stars.Twinkle.native()}, nil
}

// arenaColors copies colors into arena; nil when there are none.
func arenaColors(arena *RawArena, colors []Color) (*C.ArgandRgba, error) {
	native, err := nativeSlice[C.ArgandRgba](arena, len(colors))
	if err != nil {
		return nil, err
	}
	for index, color := range colors {
		native[index] = color.native()
	}
	return unsafe.SliceData(native), nil
}

func (stars *CellStars) with(call func(*C.ArgandCellStars) error) error {
	if err := ensureABI(); err != nil {
		return err
	}
	arena := &RawArena{}
	defer arena.close()
	record, err := stars.native(arena)
	if err != nil {
		return err
	}
	return call(&record)
}

// Valid reports whether the density, alpha, palette and twinkle are in range.
func (stars CellStars) Valid() bool {
	valid := false
	_ = stars.with(func(record *C.ArgandCellStars) error {
		valid = bool(C.argand_cell_stars_valid(record))
		return nil
	})
	return valid
}

// Sample returns the star of cell (x, y) at time: the pure function a
// backdrop cell layer and a prompt draw from.
func (stars CellStars) Sample(time uint64, x, y int32) (CellStar, error) {
	var star CellStar
	err := stars.with(func(record *C.ArgandCellStars) error {
		var visible C.bool
		var scalar C.uint32_t
		var color C.ArgandRgba
		var alpha C.double
		if err := check(C.argand_cell_stars_sample(record, C.ArgandTimeUs(time), C.int32_t(x), C.int32_t(y), &visible,
			&scalar, &color, &alpha)); err != nil {
			return err
		}
		star = CellStar{Visible: bool(visible), Glyph: rune(scalar), Color: colorFromNative(color), Alpha: float64(alpha)}
		return nil
	})
	return star, err
}
