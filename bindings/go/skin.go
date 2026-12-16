package argand

/*
#include <stdlib.h>
#include <argand/controls.h>
#include <argand/skin.h>
*/
import "C"

import (
	"runtime"
	"strings"
	"unsafe"
)

// Glyph is one single-column grapheme cluster a stock component draws. The
// empty glyph selects the component's stock glyph. A mount or setter given a
// malformed, wide, zero-width or multi-cluster glyph fails with
// InvalidArgument.
type Glyph string

func (glyph Glyph) native() (C.ArgandGlyph, error) {
	if glyph == "" {
		return C.ArgandGlyph{}, nil
	}
	out := C.argand_glyph_utf8(nativeBytes(string(glyph)))
	runtime.KeepAlive(glyph)
	if out.length == 0 {
		return out, InvalidArgument
	}
	return out, nil
}

func glyphFromNative(glyph C.ArgandGlyph) Glyph {
	return Glyph(C.GoStringN(&glyph.utf8[0], C.int(glyph.length)))
}

// GlyphOf returns the glyph of one Unicode scalar, or the empty glyph when
// the scalar is not one column wide.
func GlyphOf(scalar rune) Glyph {
	return glyphFromNative(C.argand_glyph_scalar(C.uint32_t(scalar)))
}

// Valid reports whether the native constructors accept the glyph.
func (glyph Glyph) Valid() bool {
	_, err := glyph.native()
	return err == nil
}

// GlyphRampSteps and GlyphPatternSteps bound the fixed-size skins.
const (
	GlyphRampSteps    = C.ARGAND_GLYPH_RAMP_STEPS
	GlyphPatternSteps = C.ARGAND_GLYPH_PATTERN_STEPS
)

// GlyphRamp lists coverage steps for one cell, from untouched to full. A zero
// Count selects the component's stock ramp.
type GlyphRamp struct {
	Steps [GlyphRampSteps]Glyph
	Count uint8
}

type GlyphRampKind uint32

const (
	RampSolid        GlyphRampKind = C.ARGAND_RAMP_SOLID
	RampEighthsRight GlyphRampKind = C.ARGAND_RAMP_EIGHTHS_RIGHT
	RampEighthsUp    GlyphRampKind = C.ARGAND_RAMP_EIGHTHS_UP
	RampBrailleRight GlyphRampKind = C.ARGAND_RAMP_BRAILLE_RIGHT
	RampBrailleUp    GlyphRampKind = C.ARGAND_RAMP_BRAILLE_UP
	RampShade        GlyphRampKind = C.ARGAND_RAMP_SHADE
	RampSquares      GlyphRampKind = C.ARGAND_RAMP_SQUARES
	RampLine         GlyphRampKind = C.ARGAND_RAMP_LINE
	RampASCII        GlyphRampKind = C.ARGAND_RAMP_ASCII
)

// StockRamp returns one of the SDK's ramps.
func StockRamp(kind GlyphRampKind) GlyphRamp {
	return rampFromNative(C.argand_glyph_ramp(C.ArgandGlyphRampKind(kind)))
}

// NewGlyphRamp builds a ramp from two to nine steps.
func NewGlyphRamp(steps ...Glyph) (GlyphRamp, error) {
	if len(steps) == 1 || len(steps) > GlyphRampSteps {
		return GlyphRamp{}, OutOfRange
	}
	var ramp GlyphRamp
	for index, step := range steps {
		if !step.Valid() {
			return GlyphRamp{}, InvalidArgument
		}
		ramp.Steps[index] = step
	}
	ramp.Count = uint8(len(steps))
	return ramp, nil
}

func (ramp GlyphRamp) native() (C.ArgandGlyphRamp, error) {
	out := C.ArgandGlyphRamp{count: C.uint8_t(ramp.Count)}
	if int(ramp.Count) > GlyphRampSteps {
		return out, InvalidArgument
	}
	for index := range ramp.Steps {
		glyph, err := ramp.Steps[index].native()
		if err != nil {
			return out, err
		}
		out.steps[index] = glyph
	}
	return out, nil
}

func rampFromNative(ramp C.ArgandGlyphRamp) GlyphRamp {
	out := GlyphRamp{Count: uint8(ramp.count)}
	for index := range out.Steps {
		out.Steps[index] = glyphFromNative(ramp.steps[index])
	}
	return out
}

// GlyphPattern repeats glyphs along a run of cells. Cell i shows
// Glyphs[(i + Offset + elapsed / StepUs) mod Count]; Backward travels toward
// the start. A zero Count selects the component's stock glyph.
type GlyphPattern struct {
	Glyphs   [GlyphPatternSteps]Glyph
	Count    uint8
	Offset   int32
	StepUs   uint64
	Backward bool
}

// NewGlyphPattern makes one glyph per scalar of text, at most eight. Invalid
// text returns the empty pattern.
func NewGlyphPattern(text string, stepUs uint64) GlyphPattern {
	if strings.IndexByte(text, 0) >= 0 {
		return GlyphPattern{}
	}
	native := C.CString(text)
	defer C.free(unsafe.Pointer(native))
	return patternFromNative(C.argand_glyph_pattern(native, C.ArgandTimeUs(stepUs)))
}

func (pattern GlyphPattern) native() (C.ArgandGlyphPattern, error) {
	out := C.ArgandGlyphPattern{count: C.uint8_t(pattern.Count), offset: C.int32_t(pattern.Offset),
		step_us: C.ArgandTimeUs(pattern.StepUs), backward: C.bool(pattern.Backward)}
	if int(pattern.Count) > GlyphPatternSteps {
		return out, InvalidArgument
	}
	for index := range pattern.Glyphs {
		glyph, err := pattern.Glyphs[index].native()
		if err != nil {
			return out, err
		}
		out.glyphs[index] = glyph
	}
	return out, nil
}

func patternFromNative(pattern C.ArgandGlyphPattern) GlyphPattern {
	out := GlyphPattern{Count: uint8(pattern.count), Offset: int32(pattern.offset),
		StepUs: uint64(pattern.step_us), Backward: bool(pattern.backward)}
	for index := range out.Glyphs {
		out.Glyphs[index] = glyphFromNative(pattern.glyphs[index])
	}
	return out
}

// BorderGlyphs are the six strokes of a frame. An empty stroke falls back to
// the stock stroke for that position.
type BorderGlyphs struct {
	Horizontal, Vertical                       Glyph
	TopLeft, TopRight, BottomLeft, BottomRight Glyph
}

type BorderStyle uint32

const (
	BorderSquare  BorderStyle = C.ARGAND_BORDER_SQUARE
	BorderRounded BorderStyle = C.ARGAND_BORDER_ROUNDED
	BorderDouble  BorderStyle = C.ARGAND_BORDER_DOUBLE
	BorderHeavy   BorderStyle = C.ARGAND_BORDER_HEAVY
	BorderASCII   BorderStyle = C.ARGAND_BORDER_ASCII
)

// StockBorder returns one of the SDK's stroke sets.
func StockBorder(style BorderStyle) BorderGlyphs {
	return bordersFromNative(C.argand_border_glyphs(C.ArgandBorderStyle(style)))
}

func (border BorderGlyphs) native() (C.ArgandBorderGlyphs, error) {
	var out C.ArgandBorderGlyphs
	for _, stroke := range []struct {
		glyph Glyph
		out   *C.ArgandGlyph
	}{
		{border.Horizontal, &out.horizontal}, {border.Vertical, &out.vertical},
		{border.TopLeft, &out.top_left}, {border.TopRight, &out.top_right},
		{border.BottomLeft, &out.bottom_left}, {border.BottomRight, &out.bottom_right},
	} {
		glyph, err := stroke.glyph.native()
		if err != nil {
			return out, err
		}
		*stroke.out = glyph
	}
	return out, nil
}

func bordersFromNative(border C.ArgandBorderGlyphs) BorderGlyphs {
	return BorderGlyphs{Horizontal: glyphFromNative(border.horizontal), Vertical: glyphFromNative(border.vertical),
		TopLeft: glyphFromNative(border.top_left), TopRight: glyphFromNative(border.top_right),
		BottomLeft: glyphFromNative(border.bottom_left), BottomRight: glyphFromNative(border.bottom_right)}
}

// Mark is a short run of one-column scalars drawn beside a control label.
// Malformed, wide or oversized text becomes the empty mark.
type Mark string

func (mark Mark) native() C.ArgandMark {
	if mark == "" || strings.IndexByte(string(mark), 0) >= 0 {
		return C.ArgandMark{}
	}
	text := C.CString(string(mark))
	defer C.free(unsafe.Pointer(text))
	return C.argand_mark_text(text)
}

func markFromNative(mark C.ArgandMark) Mark {
	return Mark(C.GoStringN(&mark.utf8[0], C.int(mark.length)))
}

// ControlMarks are the marks of every press and choice control. A two-state
// control reserves the wider of its marks so the label never moves.
type ControlMarks struct {
	ButtonOpen, ButtonClose  Mark
	ItemOff, ItemOn          Mark
	CheckboxOff, CheckboxOn  Mark
	RadioOff, RadioOn        Mark
	ListOff, ListOn          Mark
	ChoiceDisabled           Mark
	SelectClosed, SelectOpen Mark
}

func (marks ControlMarks) fields(out *C.ArgandControlMarks) []struct {
	mark   *Mark
	native *C.ArgandMark
} {
	return []struct {
		mark   *Mark
		native *C.ArgandMark
	}{
		{&marks.ButtonOpen, &out.button_open}, {&marks.ButtonClose, &out.button_close},
		{&marks.ItemOff, &out.item_off}, {&marks.ItemOn, &out.item_on},
		{&marks.CheckboxOff, &out.checkbox_off}, {&marks.CheckboxOn, &out.checkbox_on},
		{&marks.RadioOff, &out.radio_off}, {&marks.RadioOn, &out.radio_on},
		{&marks.ListOff, &out.list_off}, {&marks.ListOn, &out.list_on},
		{&marks.ChoiceDisabled, &out.choice_disabled},
		{&marks.SelectClosed, &out.select_closed}, {&marks.SelectOpen, &out.select_open},
	}
}

func (marks ControlMarks) native() C.ArgandControlMarks {
	var out C.ArgandControlMarks
	for _, field := range marks.fields(&out) {
		*field.native = field.mark.native()
	}
	return out
}

func controlMarksFrom(native *C.ArgandControlMarks) ControlMarks {
	return ControlMarks{
		ButtonOpen: markFromNative(native.button_open), ButtonClose: markFromNative(native.button_close),
		ItemOff: markFromNative(native.item_off), ItemOn: markFromNative(native.item_on),
		CheckboxOff: markFromNative(native.checkbox_off), CheckboxOn: markFromNative(native.checkbox_on),
		RadioOff: markFromNative(native.radio_off), RadioOn: markFromNative(native.radio_on),
		ListOff: markFromNative(native.list_off), ListOn: markFromNative(native.list_on),
		ChoiceDisabled: markFromNative(native.choice_disabled),
		SelectClosed:   markFromNative(native.select_closed), SelectOpen: markFromNative(native.select_open),
	}
}

// DefaultControlMarks returns the stock ASCII marks as a starting point.
func DefaultControlMarks() ControlMarks {
	native := C.argand_control_marks_default()
	return controlMarksFrom(&native)
}
