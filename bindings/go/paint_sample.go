package argand

/*
#include <argand/paint_sample.h>

static void go_paint_solid(ArgandPaint *paint, ArgandColor color) { paint->content.solid = color; }
static void go_paint_gradient(ArgandPaint *paint, ArgandGradient gradient) { paint->content.gradient = gradient; }
static void go_paint_palette(ArgandPaint *paint, ArgandPaletteRamp palette) { paint->content.palette = palette; }
static void go_paint_channels(ArgandPaint *paint, ArgandPaintChannels channels) { paint->content.channels = channels; }

extern ArgandResult argandGoPaintSampler(uintptr_t handle, ArgandPaintSample sample, double index, ArgandColor *out);

static ArgandResult go_paint_sampler_call(void *user, ArgandPaintSample sample, double index, ArgandColor *out)
{
    return argandGoPaintSampler((uintptr_t)user, sample, index, out);
}

static void go_paint_sampler(ArgandPaint *paint, uintptr_t handle)
{
    paint->content.sampler = (ArgandPaintSampler){.sample = go_paint_sampler_call, .user = (void *)handle};
}
*/
import "C"

import "unsafe"

type ColorSpace uint32

const (
	ColorSRGB       ColorSpace = C.ARGAND_COLOR_SRGB
	ColorLinearSRGB ColorSpace = C.ARGAND_COLOR_LINEAR_SRGB
	ColorHSL        ColorSpace = C.ARGAND_COLOR_HSL
	ColorHSV        ColorSpace = C.ARGAND_COLOR_HSV
	ColorOKLab      ColorSpace = C.ARGAND_COLOR_OKLAB
	ColorOKLCH      ColorSpace = C.ARGAND_COLOR_OKLCH
	ColorCMYK       ColorSpace = C.ARGAND_COLOR_CMYK
	// ColorDefault is no space of a color. In options it stands for OKLab, or OKLCH where a direction of hue is named.
	ColorDefault ColorSpace = C.ARGAND_COLOR_DEFAULT
)

type GamutPolicy uint32

const (
	GamutClip         GamutPolicy = C.ARGAND_GAMUT_CLIP
	GamutReduceChroma GamutPolicy = C.ARGAND_GAMUT_REDUCE_CHROMA
	GamutReject       GamutPolicy = C.ARGAND_GAMUT_REJECT
	GamutDefault      GamutPolicy = C.ARGAND_GAMUT_DEFAULT // GamutReduceChroma.
)

type HueInterpolation uint32

const (
	HueShorter    HueInterpolation = C.ARGAND_HUE_SHORTER
	HueLonger     HueInterpolation = C.ARGAND_HUE_LONGER
	HueIncreasing HueInterpolation = C.ARGAND_HUE_INCREASING
	HueDecreasing HueInterpolation = C.ARGAND_HUE_DECREASING
)

type AlphaInterpolation uint32

const (
	AlphaPremultiplied AlphaInterpolation = C.ARGAND_ALPHA_PREMULTIPLIED
	AlphaStraight      AlphaInterpolation = C.ARGAND_ALPHA_STRAIGHT
)

// PaintColor is an unquantized color with straight alpha and a channel order
// determined by its color space. Only CMYK uses the fourth channel.
type PaintColor struct {
	Space    ColorSpace
	Channels [4]float64
	Alpha    float64
}

func (color PaintColor) native() C.ArgandColor {
	value := C.ArgandColor{space: C.ArgandColorSpace(color.Space), alpha: C.double(color.Alpha)}
	for i, channel := range color.Channels {
		value.channel[i] = C.double(channel)
	}
	return value
}

func paintColorFromNative(value C.ArgandColor, status C.ArgandResult) (PaintColor, error) {
	if err := check(status); err != nil {
		return PaintColor{}, err
	}
	color := PaintColor{Space: ColorSpace(value.space), Alpha: float64(value.alpha)}
	for i, channel := range value.channel {
		color.Channels[i] = float64(channel)
	}
	return color, nil
}

// PaintColorFromRGBA converts encoded sRGB bytes to normalized channels.
func PaintColorFromRGBA(color Color) PaintColor {
	value, _ := paintColorFromNative(C.argand_color_from_rgba(color.native()), C.ARGAND_RESULT_OK)
	return value
}

func (color PaintColor) Convert(space ColorSpace, gamut GamutPolicy) (PaintColor, error) {
	if err := ensureABI(); err != nil {
		return PaintColor{}, err
	}
	var out C.ArgandColor
	status := C.argand_color_convert(color.native(), C.ArgandColorSpace(space), C.ArgandGamutPolicy(gamut), &out)
	return paintColorFromNative(out, status)
}

func (color PaintColor) RGBA(gamut GamutPolicy) (Color, error) {
	if err := ensureABI(); err != nil {
		return Color{}, err
	}
	var out C.ArgandRgba
	status := C.argand_color_to_rgba(color.native(), C.ArgandGamutPolicy(gamut), &out)
	return colorFromNative(out), check(status)
}

type ColorInterpolation struct {
	Space ColorSpace
	Gamut GamutPolicy
	Hue   HueInterpolation
	Alpha AlphaInterpolation
}

func (value ColorInterpolation) native() C.ArgandColorInterpolation {
	return C.ArgandColorInterpolation{space: C.ArgandColorSpace(value.Space), gamut: C.ArgandGamutPolicy(value.Gamut),
		hue: C.ArgandHueInterpolation(value.Hue), alpha: C.ArgandAlphaInterpolation(value.Alpha)}
}

func MixPaintColor(a, b PaintColor, progress float64, interpolation ColorInterpolation) (PaintColor, error) {
	if err := ensureABI(); err != nil {
		return PaintColor{}, err
	}
	var out C.ArgandColor
	status := C.argand_color_mix(a.native(), b.native(), C.double(progress), interpolation.native(), &out)
	return paintColorFromNative(out, status)
}

type PaintAddress uint32

const (
	PaintPad     PaintAddress = C.ARGAND_PAINT_PAD
	PaintRepeat  PaintAddress = C.ARGAND_PAINT_REPEAT
	PaintReflect PaintAddress = C.ARGAND_PAINT_REFLECT
)

type GradientStop struct {
	Position float64
	Color    PaintColor
	Easing   Easing
}

type Gradient struct {
	Stops         []GradientStop
	Address       PaintAddress
	Interpolation ColorInterpolation
}

func (gradient Gradient) native(arena *RawArena) (C.ArgandGradient, error) {
	stops, err := nativeSlice[C.ArgandGradientStop](arena, len(gradient.Stops))
	if err != nil {
		return C.ArgandGradient{}, err
	}
	for i, stop := range gradient.Stops {
		stops[i] = C.ArgandGradientStop{position: C.double(stop.Position), color: stop.Color.native(),
			from_here: C.ArgandEasing(stop.Easing)}
	}
	return C.ArgandGradient{stops: unsafe.SliceData(stops), count: C.size_t(len(stops)),
		address: C.ArgandPaintAddress(gradient.Address), interpolation: gradient.Interpolation.native()}, nil
}

func (gradient Gradient) Sample(coordinate float64) (PaintColor, error) {
	if err := ensureABI(); err != nil {
		return PaintColor{}, err
	}
	var arena RawArena
	defer arena.close()
	native, err := gradient.native(&arena)
	if err != nil {
		return PaintColor{}, err
	}
	var out C.ArgandColor
	status := C.argand_gradient_sample(&native, C.double(coordinate), &out)
	return paintColorFromNative(out, status)
}

type PaletteFilter uint32

const (
	PaletteLinear PaletteFilter = C.ARGAND_PALETTE_LINEAR
	PaletteStep   PaletteFilter = C.ARGAND_PALETTE_STEP
)

type Palette []Color

func (palette Palette) native(arena *RawArena) (C.ArgandPaletteView, error) {
	colors, err := nativeSlice[C.ArgandRgba](arena, len(palette))
	if err != nil {
		return C.ArgandPaletteView{}, err
	}
	for i, color := range palette {
		colors[i] = color.native()
	}
	return C.ArgandPaletteView{colors: unsafe.SliceData(colors), count: C.size_t(len(colors))}, nil
}

func (palette Palette) Lookup(index uint) (Color, error) {
	if err := ensureABI(); err != nil {
		return Color{}, err
	}
	var arena RawArena
	defer arena.close()
	native, err := palette.native(&arena)
	if err != nil {
		return Color{}, err
	}
	var out C.ArgandRgba
	status := C.argand_palette_lookup(native, C.size_t(index), &out)
	return colorFromNative(out), check(status)
}

func (palette Palette) Nearest(color PaintColor, gamut GamutPolicy) (uint, error) {
	if err := ensureABI(); err != nil {
		return 0, err
	}
	var arena RawArena
	defer arena.close()
	native, err := palette.native(&arena)
	if err != nil {
		return 0, err
	}
	var out C.size_t
	status := C.argand_palette_nearest(native, color.native(), C.ArgandGamutPolicy(gamut), &out)
	return uint(out), check(status)
}

type PaletteRamp struct {
	Palette       Palette
	Filter        PaletteFilter
	Address       PaintAddress
	Interpolation ColorInterpolation
	Easing        Easing
}

func (ramp PaletteRamp) native(arena *RawArena) (C.ArgandPaletteRamp, error) {
	palette, err := ramp.Palette.native(arena)
	if err != nil {
		return C.ArgandPaletteRamp{}, err
	}
	return C.ArgandPaletteRamp{palette: palette, filter: C.ArgandPaletteFilter(ramp.Filter),
		address: C.ArgandPaintAddress(ramp.Address), interpolation: ramp.Interpolation.native(),
		easing: C.ArgandEasing(ramp.Easing)}, nil
}

func (ramp PaletteRamp) Sample(coordinate float64) (PaintColor, error) {
	if err := ensureABI(); err != nil {
		return PaintColor{}, err
	}
	var arena RawArena
	defer arena.close()
	native, err := ramp.native(&arena)
	if err != nil {
		return PaintColor{}, err
	}
	var out C.ArgandColor
	status := C.argand_palette_sample(&native, C.double(coordinate), &out)
	return paintColorFromNative(out, status)
}

type PaintPattern uint32

const (
	PaintLinear       PaintPattern = C.ARGAND_PAINT_LINEAR
	PaintRadial       PaintPattern = C.ARGAND_PAINT_RADIAL
	PaintConic        PaintPattern = C.ARGAND_PAINT_CONIC
	PaintWave         PaintPattern = C.ARGAND_PAINT_WAVE
	PaintPlasma       PaintPattern = C.ARGAND_PAINT_PLASMA
	PaintMoire        PaintPattern = C.ARGAND_PAINT_MOIRE
	PaintAurora       PaintPattern = C.ARGAND_PAINT_AURORA
	PaintInterference PaintPattern = C.ARGAND_PAINT_INTERFERENCE
	PaintChevrons     PaintPattern = C.ARGAND_PAINT_CHEVRONS
	PaintDiamond      PaintPattern = C.ARGAND_PAINT_DIAMOND
	PaintChecker      PaintPattern = C.ARGAND_PAINT_CHECKER
	PaintUniform      PaintPattern = C.ARGAND_PAINT_UNIFORM
)

type PaintRotation uint32

const (
	PaintFixed PaintRotation = C.ARGAND_PATTERN_TURN_FIXED
	PaintSpin  PaintRotation = C.ARGAND_PATTERN_TURN_SPIN
	PaintSwing PaintRotation = C.ARGAND_PATTERN_TURN_SWING
)

// PaintField defines the coordinate and clock of a procedural sampler.
// Both scale axes must be positive, including for a uniform field.
type PaintField struct {
	Pattern          PaintPattern
	Origin, Scale    ContinuousPoint
	AngleDegrees     float64
	Rotation         PaintRotation
	RotationPeriodUs uint64
	SwingDegrees     float64
	ReverseRotation  bool
	Phase            float64
	WaveAmplitude    float64
	PhaseTrack       *Tween
}

func (field PaintField) native(arena *RawArena) (C.ArgandPaintField, error) {
	result := C.ArgandPaintField{pattern: C.ArgandPaintPattern(field.Pattern),
		origin_x: C.double(field.Origin.X), origin_y: C.double(field.Origin.Y),
		scale_x: C.double(field.Scale.X), scale_y: C.double(field.Scale.Y),
		angle_degrees: C.double(field.AngleDegrees), rotation: C.ArgandPatternTurn(field.Rotation),
		rotation_period_us: C.ArgandTimeUs(field.RotationPeriodUs), swing_degrees: C.double(field.SwingDegrees),
		reverse_rotation: C.bool(field.ReverseRotation), phase: C.double(field.Phase),
		wave_amplitude: C.double(field.WaveAmplitude)}
	if field.PhaseTrack != nil {
		track, err := nativeSlice[C.ArgandTween](arena, 1)
		if err != nil {
			return C.ArgandPaintField{}, err
		}
		track[0] = field.PhaseTrack.native()
		result.phase_track = &track[0]
	}
	return result, nil
}

type PaintSample struct {
	Position  ContinuousPoint
	ElapsedUs uint64
	Motion    Motion
}

func (sample PaintSample) native() C.ArgandPaintSample {
	return C.ArgandPaintSample{x: C.double(sample.Position.X), y: C.double(sample.Position.Y),
		elapsed_us: C.ArgandTimeUs(sample.ElapsedUs), motion: C.ArgandMotionPolicy(sample.Motion)}
}

func (field PaintField) Coordinate(sample PaintSample) (float64, error) {
	if err := ensureABI(); err != nil {
		return 0, err
	}
	var arena RawArena
	defer arena.close()
	native, err := field.native(&arena)
	if err != nil {
		return 0, err
	}
	var out C.double
	status := C.argand_paint_coordinate(&native, sample.native(), &out)
	return float64(out), check(status)
}

type PaintKind uint32

const (
	PaintSolid    PaintKind = C.ARGAND_PAINT_SOLID
	PaintGradient PaintKind = C.ARGAND_PAINT_GRADIENT
	PaintPalette  PaintKind = C.ARGAND_PAINT_PALETTE
	PaintChannels PaintKind = C.ARGAND_PAINT_CHANNELS
	PaintSampler  PaintKind = C.ARGAND_PAINT_SAMPLER
)

// PaintBoundary maps a track's raw value into its range.
type PaintBoundary uint32

const (
	PaintClamp        PaintBoundary = C.ARGAND_PAINT_CLAMP
	PaintLoop         PaintBoundary = C.ARGAND_PAINT_LOOP
	PaintBounce       PaintBoundary = C.ARGAND_PAINT_BOUNCE
	PaintRandom       PaintBoundary = C.ARGAND_PAINT_RANDOM
	PaintSmoothRandom PaintBoundary = C.ARGAND_PAINT_SMOOTH_RANDOM
)

// PaintTrack is a value moving with time and sample index: Initial + Step *
// index + Rate * elapsed / PeriodUs, mapped into [Minimum, Maximum].
type PaintTrack struct {
	Initial, Step, Rate float64
	Minimum, Maximum    float64
	PeriodUs            uint64
	Boundary            PaintBoundary
	Easing              Easing
	Seed                uint32
	Math                *Math
}

// ConstantTrack is a fixed value.
func ConstantTrack(value float64) PaintTrack {
	return paintTrackFromNative(C.argand_paint_track_constant(C.double(value)))
}

func paintTrackFromNative(track C.ArgandPaintTrack) PaintTrack {
	return PaintTrack{Initial: float64(track.initial), Step: float64(track.step), Rate: float64(track.rate),
		Minimum: float64(track.minimum), Maximum: float64(track.maximum), PeriodUs: uint64(track.period_us),
		Boundary: PaintBoundary(track.boundary), Easing: Easing(track.easing), Seed: uint32(track.seed)}
}

func (track PaintTrack) native(arena *RawArena) (C.ArgandPaintTrack, error) {
	math, err := track.Math.nativeIn(arena)
	return C.ArgandPaintTrack{initial: C.double(track.Initial), step: C.double(track.Step), rate: C.double(track.Rate),
		minimum: C.double(track.Minimum), maximum: C.double(track.Maximum), period_us: C.ArgandTimeUs(track.PeriodUs),
		boundary: C.ArgandPaintBoundary(track.Boundary), easing: C.ArgandEasing(track.Easing), seed: C.uint32_t(track.Seed),
		math: math}, err
}

// Sample evaluates the track at elapsed time and sample index.
func (track PaintTrack) Sample(elapsedUs uint64, index float64) (float64, error) {
	var arena RawArena
	defer arena.close()
	native, err := track.native(&arena)
	if err != nil {
		return 0, err
	}
	var out C.double
	status := C.argand_paint_track_sample(&native, C.ArgandTimeUs(elapsedUs), C.double(index), &out)
	return float64(out), check(status)
}

// PaintChannelSet authors a color as one track per channel of a space.
// Stops, when present, replace the channel
// tracks with a cyclic gradient; a palette selects entries by the first
// channel.
type PaintChannelSet struct {
	Space        ColorSpace
	Channel      [4]PaintTrack
	Alpha        *PaintTrack
	PerIndex     bool
	HueStep      float64
	Stops        []PaintColor
	StopPosition PaintTrack
	StopSpacing  float64
	Palette      Palette
}

func (set PaintChannelSet) native(arena *RawArena) (C.ArgandPaintChannels, error) {
	out := C.ArgandPaintChannels{space: C.ArgandColorSpace(set.Space), per_index: C.bool(set.PerIndex),
		hue_step: C.double(set.HueStep), stop_spacing: C.double(set.StopSpacing)}
	var err error
	for index := range set.Channel {
		if out.channel[index], err = set.Channel[index].native(arena); err != nil {
			return out, err
		}
	}
	if set.Alpha != nil {
		alpha, err := nativeSlice[C.ArgandPaintTrack](arena, 1)
		if err != nil {
			return out, err
		}
		if alpha[0], err = set.Alpha.native(arena); err != nil {
			return out, err
		}
		out.alpha = &alpha[0]
	}
	if len(set.Stops) != 0 {
		stops, err := nativeSlice[C.ArgandColor](arena, len(set.Stops))
		if err != nil {
			return out, err
		}
		for index, stop := range set.Stops {
			stops[index] = stop.native()
		}
		out.stops, out.stop_count = &stops[0], C.size_t(len(stops))
	}
	if out.stop_position, err = set.StopPosition.native(arena); err != nil {
		return out, err
	}
	out.palette, err = set.Palette.native(arena)
	return out, err
}

// PaintSamplerFunc is a caller formula used wherever a paint is: the color of
// one sample at one index. It must be pure for given arguments.
type PaintSamplerFunc func(sample PaintSample, index float64) (PaintColor, error)

//export argandGoPaintSampler
func argandGoPaintSampler(handle C.uintptr_t, sample C.ArgandPaintSample, index C.double, out *C.ArgandColor) C.ArgandResult {
	target := callbackFrom(handle)
	sampler := target.call.(PaintSamplerFunc)
	return target.run(func() error {
		color, err := sampler(PaintSample{Position: ContinuousPoint{X: float64(sample.x), Y: float64(sample.y)},
			ElapsedUs: uint64(sample.elapsed_us), Motion: Motion(sample.motion)}, float64(index))
		if err == nil {
			*out = color.native()
		}
		return err
	})
}

// PaintSource describes a sampled color. Opacity is a straight-alpha
// multiplier in [0,1]. One selects full opacity.
type PaintSource struct {
	Kind         PaintKind
	Solid        PaintColor
	Gradient     Gradient
	Palette      PaletteRamp
	Field        PaintField
	Opacity      float64
	OpacityTrack *KeyframeTrack
	Channels     PaintChannelSet
	Sampler      PaintSamplerFunc
}

func (paint *PaintSource) native(arena *RawArena) (*C.ArgandPaint, error) {
	if paint == nil {
		return nil, nil
	}
	source, err := nativeSlice[C.ArgandPaint](arena, 1)
	if err != nil {
		return nil, err
	}
	native := &source[0]
	native.kind = C.ArgandPaintKind(paint.Kind)
	native.opacity = C.double(paint.Opacity)
	switch paint.Kind {
	case PaintSolid:
		C.go_paint_solid(native, paint.Solid.native())
	case PaintGradient:
		gradient, err := paint.Gradient.native(arena)
		if err != nil {
			return nil, err
		}
		C.go_paint_gradient(native, gradient)
	case PaintPalette:
		ramp, err := paint.Palette.native(arena)
		if err != nil {
			return nil, err
		}
		C.go_paint_palette(native, ramp)
	case PaintChannels:
		channels, err := paint.Channels.native(arena)
		if err != nil {
			return nil, err
		}
		C.go_paint_channels(native, channels)
	case PaintSampler:
		if paint.Sampler == nil {
			return nil, InvalidArgument
		}
		C.go_paint_sampler(native, C.uintptr_t(arena.callback("paint sampler", paint.Sampler)))
	}
	if paint.Kind == PaintGradient || paint.Kind == PaintPalette {
		native.field, err = paint.Field.native(arena)
		if err != nil {
			return nil, err
		}
	}
	if track := paint.OpacityTrack; track != nil {
		keys, err := nativeSlice[C.ArgandKeyframe](arena, len(track.Keys))
		if err != nil {
			return nil, err
		}
		for i, key := range track.Keys {
			keys[i] = key.native()
		}
		record, err := nativeSlice[C.ArgandKeyframeTrack](arena, 1)
		if err != nil {
			return nil, err
		}
		record[0] = C.ArgandKeyframeTrack{keys: unsafe.SliceData(keys), count: C.size_t(len(keys)),
			delay_us: C.ArgandTimeUs(track.DelayUs), repeat: C.ArgandRepeat(track.Repeat)}
		native.opacity_track = &record[0]
	}
	return native, nil
}

func (paint PaintSource) Sample(sample PaintSample) (PaintColor, error) {
	if err := ensureABI(); err != nil {
		return PaintColor{}, err
	}
	var arena RawArena
	defer arena.close()
	native, err := paint.native(&arena)
	if err != nil {
		return PaintColor{}, err
	}
	var out C.ArgandColor
	status := C.argand_paint_sample(native, sample.native(), &out)
	return paintColorFromNative(out, status)
}

// SampleIndex samples per-index channel paint and samplers at an index and
// converts by an explicit rule.
func (paint PaintSource) SampleIndex(sample PaintSample, index float64, conversion RGBAConversion) (Color, error) {
	owner := &callOwner{}
	arena := RawArena{owner: owner}
	defer arena.close()
	native, err := paint.native(&arena)
	if err != nil {
		return Color{}, err
	}
	rule, err := conversion.native(&arena)
	if err != nil {
		return Color{}, err
	}
	var out C.ArgandRgba
	status := C.argand_paint_sample_index_rgba(native, sample.native(), C.double(index), rule, &out)
	return colorFromNative(out), owner.result(check(status))
}

func (paint PaintSource) SampleRGBA(sample PaintSample, gamut GamutPolicy) (Color, error) {
	if err := ensureABI(); err != nil {
		return Color{}, err
	}
	var arena RawArena
	defer arena.close()
	native, err := paint.native(&arena)
	if err != nil {
		return Color{}, err
	}
	var out C.ArgandRgba
	status := C.argand_paint_sample_rgba(native, sample.native(), C.ArgandGamutPolicy(gamut), &out)
	return colorFromNative(out), check(status)
}
