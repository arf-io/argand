package argand

/*
#include <argand/color.h>
*/
import "C"

import (
	"runtime"
	"strings"
	"unsafe"
)

// ColorEffectKind is one adjustment of a color. Invert, opacity, grayscale and
// threshold take 0 to 1; exposure is in photographic stops; contrast,
// saturate and brightness are not negative (1 is unchanged); gamma is
// positive; posterize is 2 to 256 levels; hue is degrees in OKLCH. Only
// opacity changes alpha.
type ColorEffectKind uint32

const (
	EffectInvert     ColorEffectKind = C.ARGAND_EFFECT_INVERT
	EffectOpacity    ColorEffectKind = C.ARGAND_EFFECT_OPACITY
	EffectGrayscale  ColorEffectKind = C.ARGAND_EFFECT_GRAYSCALE
	EffectExposure   ColorEffectKind = C.ARGAND_EFFECT_EXPOSURE
	EffectContrast   ColorEffectKind = C.ARGAND_EFFECT_CONTRAST
	EffectGamma      ColorEffectKind = C.ARGAND_EFFECT_GAMMA
	EffectPosterize  ColorEffectKind = C.ARGAND_EFFECT_POSTERIZE
	EffectThreshold  ColorEffectKind = C.ARGAND_EFFECT_THRESHOLD
	EffectHue        ColorEffectKind = C.ARGAND_EFFECT_HUE
	EffectSaturate   ColorEffectKind = C.ARGAND_EFFECT_SATURATE
	EffectBrightness ColorEffectKind = C.ARGAND_EFFECT_BRIGHTNESS
)

// ColorEffect is one adjustment and its amount. A list applies in order.
type ColorEffect struct {
	Kind   ColorEffectKind
	Amount float64
}

func nativeEffects(effects []ColorEffect) []C.ArgandColorEffect {
	native := make([]C.ArgandColorEffect, len(effects))
	for index, effect := range effects {
		native[index] = C.ArgandColorEffect{kind: C.ArgandColorEffectKind(effect.Kind), amount: C.double(effect.Amount)}
	}
	return native
}

// arenaEffects copies effects into arena for a record that borrows them.
func arenaEffects(arena *RawArena, effects []ColorEffect) (*C.ArgandColorEffect, C.size_t, error) {
	native, err := nativeSlice[C.ArgandColorEffect](arena, len(effects))
	if err != nil {
		return nil, 0, err
	}
	copy(native, nativeEffects(effects))
	return unsafe.SliceData(native), C.size_t(len(native)), nil
}

// ApplyEffects returns the color after every effect in order. An invalid list
// returns the color as given.
func ApplyEffects(color Color, effects []ColorEffect) Color {
	native := nativeEffects(effects)
	out := C.argand_rgba_apply_effects(color.native(), unsafe.SliceData(native), C.size_t(len(native)))
	runtime.KeepAlive(native)
	return colorFromNative(out)
}

// ColorEffectsValid reports whether every amount is in its effect's range. An
// empty list is valid.
func ColorEffectsValid(effects []ColorEffect) bool {
	native := nativeEffects(effects)
	valid := bool(C.argand_color_effects_valid(unsafe.SliceData(native), C.size_t(len(native))))
	runtime.KeepAlive(native)
	return valid
}

// ParseColorEffect resolves a lowercase effect name such as "posterize".
func ParseColorEffect(name string) (ColorEffectKind, error) {
	if err := ensureABI(); err != nil {
		return 0, err
	}
	if strings.IndexByte(name, 0) >= 0 {
		return 0, InvalidArgument
	}
	terminated := name + "\x00"
	var out C.ArgandColorEffectKind
	status := C.argand_color_effect_parse((*C.char)(unsafe.Pointer(unsafe.StringData(terminated))), &out)
	runtime.KeepAlive(terminated)
	return ColorEffectKind(out), check(status)
}
