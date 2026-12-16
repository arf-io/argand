package argand

/*
#include <argand/color.h>
#include <argand/frame.h>
#include <argand/numeric.h>

extern ArgandResult argandGoFrameColor(uintptr_t handle, ArgandFrameColor *color, ArgandRgba *out);

static ArgandResult go_frame_color(void *user, const ArgandFrameColor *color, ArgandRgba *out)
{
    return argandGoFrameColor((uintptr_t)user, (ArgandFrameColor *)color, out);
}

static ArgandResult go_frame_map_colors(ArgandFrame *frame, uintptr_t handle)
{
    return argand_frame_map_colors(frame, go_frame_color, (void *)handle);
}
*/
import "C"

import (
	"runtime/cgo"
)

// Hash32 is the stable lowbias32 avalanche, a bijection on 32 bits.
func Hash32(value uint32) uint32 { return uint32(C.argand_hash32(C.uint32_t(value))) }

// TableSin and TableCos read the SDK's 4096-segment sine table in degrees.
func TableSin(degrees float64) float64 { return float64(C.argand_table_sin(C.double(degrees))) }
func TableCos(degrees float64) float64 { return float64(C.argand_table_cos(C.double(degrees))) }

// Series functions evaluate fixed Taylor and Newton forms with no libm call.
func SeriesSin(radians float64) float64 { return float64(C.argand_series_sin(C.double(radians))) }
func SeriesCos(radians float64) float64 { return float64(C.argand_series_cos(C.double(radians))) }
func SeriesExpNegative(x float64) float64 {
	return float64(C.argand_series_exp_negative(C.double(x)))
}
func SeriesPow(x, power float64) float64 {
	return float64(C.argand_series_pow(C.double(x), C.double(power)))
}
func SeriesPowUnit(x, power float64) float64 {
	return float64(C.argand_series_pow_unit(C.double(x), C.double(power)))
}
func NewtonSqrt(x float64) float64 { return float64(C.argand_newton_sqrt(C.double(x))) }

type bundledMath struct{}

// Bundled evaluates the transcendental functions bundled from fdlibm, which
// give the same bits on every platform.
var Bundled bundledMath

func (bundledMath) Sin(x float64) float64      { return float64(C.argand_sin(C.double(x))) }
func (bundledMath) Cos(x float64) float64      { return float64(C.argand_cos(C.double(x))) }
func (bundledMath) Tan(x float64) float64      { return float64(C.argand_tan(C.double(x))) }
func (bundledMath) Atan(x float64) float64     { return float64(C.argand_atan(C.double(x))) }
func (bundledMath) Atan2(y, x float64) float64 { return float64(C.argand_atan2(C.double(y), C.double(x))) }
func (bundledMath) Exp(x float64) float64      { return float64(C.argand_exp(C.double(x))) }
func (bundledMath) Expm1(x float64) float64    { return float64(C.argand_expm1(C.double(x))) }
func (bundledMath) Log(x float64) float64      { return float64(C.argand_log(C.double(x))) }
func (bundledMath) Log1p(x float64) float64    { return float64(C.argand_log1p(C.double(x))) }
func (bundledMath) Pow(x, y float64) float64   { return float64(C.argand_pow(C.double(x), C.double(y))) }
func (bundledMath) Cbrt(x float64) float64     { return float64(C.argand_cbrt(C.double(x))) }
func (bundledMath) Hypot(x, y float64) float64 { return float64(C.argand_hypot(C.double(x), C.double(y))) }

type MathSource uint32

const (
	MathStock   MathSource = C.ARGAND_MATH_STOCK
	MathTable   MathSource = C.ARGAND_MATH_TABLE
	MathBundled MathSource = C.ARGAND_MATH_BUNDLED
)

type AngleUnit uint32

const (
	AngleDegrees AngleUnit = C.ARGAND_ANGLE_DEGREES
	AngleRadians AngleUnit = C.ARGAND_ANGLE_RADIANS
)

// Math selects the source of the elementary functions a component evaluates
// (colour conversion, eased tracks, camera rigs, graph layouts, waves). The
// zero value is each component's stock. Replacing individual members with
// custom functions is reachable through NativeAPI.
type Math struct {
	Source MathSource
	Unit   AngleUnit
}

func (math Math) native() C.ArgandMath {
	return C.ArgandMath{source: C.ArgandMathSource(math.Source), unit: C.ArgandAngleUnit(math.Unit)}
}

// nativeMath stores the record in arena memory for records that borrow it.
func (math *Math) nativeIn(arena *RawArena) (*C.ArgandMath, error) {
	if math == nil {
		return nil, nil
	}
	record, err := nativeSlice[C.ArgandMath](arena, 1)
	if err != nil {
		return nil, err
	}
	record[0] = math.native()
	return &record[0], nil
}

func (math Math) Valid() bool {
	native := math.native()
	return bool(C.argand_math_valid(&native))
}

// Sin and Cos take degrees, with the C library as stock.
func (math Math) Sin(degrees float64) float64 {
	native := math.native()
	return float64(C.argand_math_sin(&native, C.double(degrees)))
}

func (math Math) Cos(degrees float64) float64 {
	native := math.native()
	return float64(C.argand_math_cos(&native, C.double(degrees)))
}

// Quantize selects how a color becomes bytes.
type Quantize uint32

const (
	QuantizeEncoded Quantize = C.ARGAND_QUANTIZE_ENCODED
	QuantizeLinear  Quantize = C.ARGAND_QUANTIZE_LINEAR
)

// RGBAConversion is how a color becomes bytes. The zero value is
// PaintColor.RGBA's rule with GamutClip. Zero ChromaSteps is 40.
type RGBAConversion struct {
	Gamut       GamutPolicy
	Rounding    Quantize
	ChromaSteps uint8
	Math        *Math
}

func (conversion RGBAConversion) native(arena *RawArena) (C.ArgandRgbaConversion, error) {
	math, err := conversion.Math.nativeIn(arena)
	return C.ArgandRgbaConversion{gamut: C.ArgandGamutPolicy(conversion.Gamut), rounding: C.ArgandQuantize(conversion.Rounding),
		chroma_steps: C.uint8_t(conversion.ChromaSteps), math: math}, err
}

// RGBAWith converts by an explicit rule.
func (color PaintColor) RGBAWith(conversion RGBAConversion) (Color, error) {
	var arena RawArena
	defer arena.close()
	native, err := conversion.native(&arena)
	if err != nil {
		return Color{}, err
	}
	var out C.ArgandRgba
	status := C.argand_color_to_rgba_with(color.native(), native, &out)
	return colorFromNative(out), check(status)
}

// RotateHue rotates by finite degrees in HSL or OKLCH, keeping alpha.
func RotateHue(color Color, degrees float64, space ColorSpace, gamut GamutPolicy, quantize Quantize) (Color, error) {
	var out C.ArgandRgba
	status := C.argand_rgba_rotate_hue(color.native(), C.double(degrees), C.ArgandColorSpace(space), C.ArgandGamutPolicy(gamut),
		C.ArgandQuantize(quantize), &out)
	return colorFromNative(out), check(status)
}

// NearestEncoded is the nearest entry by squared distance between encoded
// bytes, alpha ignored; ties select the lowest index.
func (palette Palette) NearestEncoded(color Color) (uint, error) {
	var arena RawArena
	defer arena.close()
	native, err := palette.native(&arena)
	if err != nil {
		return 0, err
	}
	var out C.size_t
	status := C.argand_palette_nearest_encoded(native, color.native(), &out)
	return uint(out), check(status)
}

// FrameColor is one color of a finished frame offered to a color map.
type FrameColor struct {
	Cell       Point
	Foreground bool
	Color      Color
}

// MapColors rewrites the foreground of every glyph and the background of
// every cell. A callback failure leaves the frame as it was.
func (frame *OffscreenFrame) MapColors(mapping func(FrameColor) (Color, error)) error {
	if mapping == nil {
		return InvalidArgument
	}
	owner := &callOwner{}
	err := frame.call(func(native *C.ArgandFrame) C.ArgandResult {
		handle := cgo.NewHandle(&callbackTarget{owner: owner, phase: "color map", call: mapping})
		defer handle.Delete()
		return C.go_frame_map_colors(native, C.uintptr_t(handle))
	})
	return owner.result(err)
}

//export argandGoFrameColor
func argandGoFrameColor(handle C.uintptr_t, color *C.ArgandFrameColor, out *C.ArgandRgba) C.ArgandResult {
	target := callbackFrom(handle)
	mapping := target.call.(func(FrameColor) (Color, error))
	return target.run(func() error {
		mapped, err := mapping(FrameColor{Cell: pointFromNative(color.cell), Foreground: bool(color.foreground),
			Color: colorFromNative(color.color)})
		if err == nil {
			*out = mapped.native()
		}
		return err
	})
}
