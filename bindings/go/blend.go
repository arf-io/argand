package argand

/*
#include <argand/blend.h>
*/
import "C"

import (
	"runtime"
	"strings"
	"unsafe"
)

type BlendMode uint32

const (
	BlendNormal       BlendMode = C.ARGAND_BLEND_NORMAL
	BlendMultiply     BlendMode = C.ARGAND_BLEND_MULTIPLY
	BlendScreen       BlendMode = C.ARGAND_BLEND_SCREEN
	BlendOverlay      BlendMode = C.ARGAND_BLEND_OVERLAY
	BlendDarken       BlendMode = C.ARGAND_BLEND_DARKEN
	BlendLighten      BlendMode = C.ARGAND_BLEND_LIGHTEN
	BlendColorDodge   BlendMode = C.ARGAND_BLEND_COLOR_DODGE
	BlendColorBurn    BlendMode = C.ARGAND_BLEND_COLOR_BURN
	BlendHardLight    BlendMode = C.ARGAND_BLEND_HARD_LIGHT
	BlendSoftLight    BlendMode = C.ARGAND_BLEND_SOFT_LIGHT
	BlendDifference   BlendMode = C.ARGAND_BLEND_DIFFERENCE
	BlendExclusion    BlendMode = C.ARGAND_BLEND_EXCLUSION
	BlendHue          BlendMode = C.ARGAND_BLEND_HUE
	BlendSaturation   BlendMode = C.ARGAND_BLEND_SATURATION
	BlendColor        BlendMode = C.ARGAND_BLEND_COLOR
	BlendLuminosity   BlendMode = C.ARGAND_BLEND_LUMINOSITY
	BlendAdd          BlendMode = C.ARGAND_BLEND_ADD
	BlendSubtract     BlendMode = C.ARGAND_BLEND_SUBTRACT
	BlendDivide       BlendMode = C.ARGAND_BLEND_DIVIDE
	BlendLinearBurn   BlendMode = C.ARGAND_BLEND_LINEAR_BURN
	BlendLinearLight  BlendMode = C.ARGAND_BLEND_LINEAR_LIGHT
	BlendVividLight   BlendMode = C.ARGAND_BLEND_VIVID_LIGHT
	BlendPinLight     BlendMode = C.ARGAND_BLEND_PIN_LIGHT
	BlendHardMix      BlendMode = C.ARGAND_BLEND_HARD_MIX
	BlendDarkerColor  BlendMode = C.ARGAND_BLEND_DARKER_COLOR
	BlendLighterColor BlendMode = C.ARGAND_BLEND_LIGHTER_COLOR
	BlendDissolve     BlendMode = C.ARGAND_BLEND_DISSOLVE
)

type CompositeOperator uint32

const (
	CompositeSourceOver      CompositeOperator = C.ARGAND_COMPOSITE_SOURCE_OVER
	CompositeSource          CompositeOperator = C.ARGAND_COMPOSITE_SOURCE
	CompositeDestination     CompositeOperator = C.ARGAND_COMPOSITE_DESTINATION
	CompositeClear           CompositeOperator = C.ARGAND_COMPOSITE_CLEAR
	CompositeSourceIn        CompositeOperator = C.ARGAND_COMPOSITE_SOURCE_IN
	CompositeSourceOut       CompositeOperator = C.ARGAND_COMPOSITE_SOURCE_OUT
	CompositeSourceAtop      CompositeOperator = C.ARGAND_COMPOSITE_SOURCE_ATOP
	CompositeDestinationOver CompositeOperator = C.ARGAND_COMPOSITE_DESTINATION_OVER
	CompositeDestinationIn   CompositeOperator = C.ARGAND_COMPOSITE_DESTINATION_IN
	CompositeDestinationOut  CompositeOperator = C.ARGAND_COMPOSITE_DESTINATION_OUT
	CompositeDestinationAtop CompositeOperator = C.ARGAND_COMPOSITE_DESTINATION_ATOP
	CompositeXOR             CompositeOperator = C.ARGAND_COMPOSITE_XOR
	CompositeLighter         CompositeOperator = C.ARGAND_COMPOSITE_LIGHTER
)

// CompositeMethod is what a color joins of a cell.
type CompositeMethod uint32

const (
	// CompositeChannels joins the ground and the ink of a cell, each with a color.
	CompositeChannels CompositeMethod = C.ARGAND_COMPOSITE_METHOD_CHANNELS
	// CompositeSubcell joins the pictures inside the cells and draws the result with the characters of Glyphs. A single
	// color, a canvas and a mesh have no picture: InvalidArgument.
	CompositeSubcell CompositeMethod = C.ARGAND_COMPOSITE_METHOD_SUBCELL
)

// CompositeOptions maps directly to the native options. Its zero value uses
// encoded sRGB. Start with DefaultCompositeOptions to customize the linear
// sRGB defaults shared by nil options and TypeScript's omitted fields.
type CompositeOptions struct {
	Blend             BlendMode
	Operation         CompositeOperator
	Space             ColorSpace
	Gamut             GamutPolicy
	Hue               HueInterpolation
	Seed, SampleIndex uint64
	Method            CompositeMethod
	Glyphs            CellGlyphs // The characters of CompositeSubcell; zero with CompositeChannels.
}

// DefaultCompositeOptions returns the options used by a nil options pointer.
func DefaultCompositeOptions() CompositeOptions {
	return CompositeOptions{Space: ColorLinearSRGB}
}

func (options CompositeOptions) record() C.ArgandCompositeOptions {
	return C.ArgandCompositeOptions{blend: C.ArgandBlendMode(options.Blend), operation: C.ArgandCompositeOperator(options.Operation),
		space: C.ArgandColorSpace(options.Space), gamut: C.ArgandGamutPolicy(options.Gamut), hue: C.ArgandHueInterpolation(options.Hue),
		seed: C.uint64_t(options.Seed), sample_index: C.uint64_t(options.SampleIndex),
		method: C.ArgandCompositeMethod(options.Method), glyphs: C.uint32_t(options.Glyphs)}
}

func (options *CompositeOptions) native() *C.ArgandCompositeOptions {
	if options == nil {
		return nil
	}
	record := options.record()
	return &record
}

// ParseBlendMode resolves a canonical lowercase blend name.
func ParseBlendMode(name string) (BlendMode, error) {
	if err := ensureABI(); err != nil {
		return 0, err
	}
	if strings.IndexByte(name, 0) >= 0 {
		return 0, InvalidArgument
	}
	terminated := name + "\x00"
	var out C.ArgandBlendMode
	status := C.argand_blend_mode_parse((*C.char)(unsafe.Pointer(unsafe.StringData(terminated))), &out)
	runtime.KeepAlive(terminated)
	return BlendMode(out), check(status)
}

// ParseCompositeOperator resolves a canonical lowercase compositing operator.
func ParseCompositeOperator(name string) (CompositeOperator, error) {
	if err := ensureABI(); err != nil {
		return 0, err
	}
	if strings.IndexByte(name, 0) >= 0 {
		return 0, InvalidArgument
	}
	terminated := name + "\x00"
	var out C.ArgandCompositeOperator
	status := C.argand_composite_operator_parse((*C.char)(unsafe.Pointer(unsafe.StringData(terminated))), &out)
	runtime.KeepAlive(terminated)
	return CompositeOperator(out), check(status)
}

// CompositeColor returns an unquantized color. Nil options select normal
// source-over with linear-sRGB interpolation and gamut clipping.
func CompositeColor(backdrop, source PaintColor, options *CompositeOptions) (PaintColor, error) {
	if err := ensureABI(); err != nil {
		return PaintColor{}, err
	}
	var out C.ArgandColor
	status := C.argand_color_composite(backdrop.native(), source.native(), options.native(), &out)
	return paintColorFromNative(out, status)
}

// CompositeRGBA returns straight encoded sRGB channels quantized once.
func CompositeRGBA(backdrop, source Color, options *CompositeOptions) (Color, error) {
	if err := ensureABI(); err != nil {
		return Color{}, err
	}
	var out C.ArgandRgba
	err := check(C.argand_rgba_composite(backdrop.native(), source.native(), options.native(), &out))
	return colorFromNative(out), err
}
