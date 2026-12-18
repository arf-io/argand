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

// GlyphRamp lists coverage steps for one cell, from untouched to full; any
// number of two or more. No steps select the component's stock ramp. A
// progress bar copies the steps when it is mounted or set.
type GlyphRamp struct {
	Steps []Glyph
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

// NewGlyphRamp builds a ramp from two or more steps.
func NewGlyphRamp(steps ...Glyph) (GlyphRamp, error) {
	if len(steps) == 1 {
		return GlyphRamp{}, OutOfRange
	}
	for _, step := range steps {
		if !step.Valid() {
			return GlyphRamp{}, InvalidArgument
		}
	}
	return GlyphRamp{Steps: append([]Glyph(nil), steps...)}, nil
}

// native lowers the steps into the arena, which lives for the call.
func (ramp GlyphRamp) native(arena *RawArena) (C.ArgandGlyphRamp, error) {
	if len(ramp.Steps) > int(^uint32(0)) {
		return C.ArgandGlyphRamp{}, OutOfRange
	}
	steps, err := nativeSlice[C.ArgandGlyph](arena, len(ramp.Steps))
	if err != nil {
		return C.ArgandGlyphRamp{}, err
	}
	for index, step := range ramp.Steps {
		if steps[index], err = step.native(); err != nil {
			return C.ArgandGlyphRamp{}, err
		}
	}
	return C.ArgandGlyphRamp{steps: unsafe.SliceData(steps), count: C.uint32_t(len(steps))}, nil
}

// rampFromNative copies the steps a native ramp points at.
func rampFromNative(ramp C.ArgandGlyphRamp) GlyphRamp {
	if ramp.count == 0 || ramp.steps == nil {
		return GlyphRamp{}
	}
	native := unsafe.Slice(ramp.steps, int(ramp.count))
	out := GlyphRamp{Steps: make([]Glyph, len(native))}
	for index := range native {
		out.Steps[index] = glyphFromNative(native[index])
	}
	return out
}

// GlyphPattern repeats glyphs along a run of cells, any number of them. Cell
// i shows Glyphs[(i + Offset + elapsed / StepUs) mod len(Glyphs)]; Backward
// travels toward the start. No glyphs select the component's stock glyph. A
// rule and a wait mark copy the glyphs when mounted or set.
type GlyphPattern struct {
	Glyphs   []Glyph
	Offset   int32
	StepUs   uint64
	Backward bool
}

// NewGlyphPattern makes one glyph per scalar of text. Invalid text returns
// the empty pattern.
func NewGlyphPattern(text string, stepUs uint64) GlyphPattern {
	if text == "" || strings.IndexByte(text, 0) >= 0 {
		return GlyphPattern{}
	}
	native := C.CString(text)
	defer C.free(unsafe.Pointer(native))
	// One glyph per scalar: the text's length in bytes is always enough.
	storage := (*C.ArgandGlyph)(C.calloc(C.size_t(len(text)), C.size_t(unsafe.Sizeof(C.ArgandGlyph{}))))
	if storage == nil {
		return GlyphPattern{}
	}
	defer C.free(unsafe.Pointer(storage))
	var out C.ArgandGlyphPattern
	if C.argand_glyph_pattern(native, C.ArgandTimeUs(stepUs), storage, C.size_t(len(text)), &out) != C.ARGAND_RESULT_OK {
		return GlyphPattern{}
	}
	return patternFromNative(out)
}

// native lowers the glyphs into the arena, which lives for the call.
func (pattern GlyphPattern) native(arena *RawArena) (C.ArgandGlyphPattern, error) {
	out := C.ArgandGlyphPattern{offset: C.int32_t(pattern.Offset), step_us: C.ArgandTimeUs(pattern.StepUs),
		backward: C.bool(pattern.Backward)}
	if len(pattern.Glyphs) > int(^uint32(0)) {
		return out, OutOfRange
	}
	glyphs, err := nativeSlice[C.ArgandGlyph](arena, len(pattern.Glyphs))
	if err != nil {
		return out, err
	}
	for index, glyph := range pattern.Glyphs {
		if glyphs[index], err = glyph.native(); err != nil {
			return out, err
		}
	}
	out.glyphs, out.count = unsafe.SliceData(glyphs), C.uint32_t(len(glyphs))
	return out, nil
}

// patternFromNative copies the glyphs a native pattern points at.
func patternFromNative(pattern C.ArgandGlyphPattern) GlyphPattern {
	out := GlyphPattern{Offset: int32(pattern.offset), StepUs: uint64(pattern.step_us), Backward: bool(pattern.backward)}
	if pattern.count == 0 || pattern.glyphs == nil {
		return out
	}
	native := unsafe.Slice(pattern.glyphs, int(pattern.count))
	out.Glyphs = make([]Glyph, len(native))
	for index := range native {
		out.Glyphs[index] = glyphFromNative(native[index])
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
