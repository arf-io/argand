"""Color conversion with a deterministic math source, and color effects."""

from dataclasses import dataclass
from enum import IntEnum

from ._base import check, counted
from ._bridge import Call
from ._values import rgba, rgba_tuple
from .numeric import Math
from .raw import ffi, lib


class ColorSpace(IntEnum):
    SRGB = lib.ARGAND_COLOR_SRGB
    LINEAR_SRGB = lib.ARGAND_COLOR_LINEAR_SRGB
    HSL = lib.ARGAND_COLOR_HSL
    HSV = lib.ARGAND_COLOR_HSV
    OKLAB = lib.ARGAND_COLOR_OKLAB
    OKLCH = lib.ARGAND_COLOR_OKLCH
    CMYK = lib.ARGAND_COLOR_CMYK


class GamutPolicy(IntEnum):
    CLIP = lib.ARGAND_GAMUT_CLIP
    REDUCE_CHROMA = lib.ARGAND_GAMUT_REDUCE_CHROMA
    REJECT = lib.ARGAND_GAMUT_REJECT


class Quantize(IntEnum):
    """ENCODED rounds each encoded channel to the nearest byte; LINEAR selects the byte whose decoded value
    is nearest in linear light."""

    ENCODED = lib.ARGAND_QUANTIZE_ENCODED
    LINEAR = lib.ARGAND_QUANTIZE_LINEAR


@dataclass(frozen=True)
class RgbaConversion:
    """How a color becomes bytes. A default record is `argand_color_to_rgba`'s rule; `chroma_steps` zero is 40."""

    gamut: int = GamutPolicy.CLIP
    rounding: int = Quantize.ENCODED
    chroma_steps: int = 0
    math: Math | None = None


def to_rgba(space, channels, alpha=1.0, conversion=RgbaConversion()):
    """The RGBA8 of a color given as a space and its channels (`argand_color_to_rgba_with`)."""
    call, keep = Call(), []
    color = ffi.new("ArgandColor *", {"space": space, "channel": list(channels) + [0.0] * (4 - len(channels)),
                                  "alpha": alpha})
    math = conversion.math._native(call, keep) if conversion.math is not None else ffi.NULL
    out = ffi.new("ArgandRgba *")
    call._finish(lib.argand_color_to_rgba_with(color[0], {"gamut": conversion.gamut, "rounding": conversion.rounding,
                                                      "chroma_steps": conversion.chroma_steps, "math": math}, out))
    return rgba_tuple(out)


def oklch(lightness, chroma, hue, alpha=1.0, conversion=RgbaConversion()):
    return to_rgba(ColorSpace.OKLCH, (lightness, chroma, hue), alpha, conversion)


@dataclass(frozen=True)
class SpaceColor:
    """A color in its own space: three channels (four for CMYK) and an alpha."""

    space: int
    channels: tuple
    alpha: float = 1.0

    def _native(self):
        return {"space": int(self.space), "channel": [*self.channels, *[0.0] * (4 - len(self.channels))], "alpha": self.alpha}

    @classmethod
    def _read(cls, native):
        space = ColorSpace(native.space)
        return cls(space, tuple(native.channel[i] for i in range(lib.argand_color_channel_count(space))), native.alpha)

    def rgba(self, conversion=RgbaConversion()):
        return to_rgba(self.space, self.channels, self.alpha, conversion)

    def __str__(self):
        """"oklch 0.72 0.11 250", with the alpha last when it is not 1 (`argand_color_format`)."""
        out = ffi.new("char[]", lib.ARGAND_COLOR_TEXT_BYTES)
        check(lib.argand_color_format(ffi.new("ArgandColor *", self._native())[0], out, lib.ARGAND_COLOR_TEXT_BYTES, ffi.NULL))
        return ffi.string(out).decode("ascii")


def parse_color(text):
    """The `SpaceColor` of what a person types: "#rrggbb", "#rrggbbaa", "#rgb", or a space and its channels,
    "oklch 0.72 0.11 250" or "hsl(200, 0.5, 0.6 / 0.8)"."""
    owner, view = counted(text)
    out = ffi.new("ArgandColor *")
    check(lib.argand_color_parse(view, out))
    return SpaceColor._read(out)


@dataclass(frozen=True)
class ColorChannel:
    """A channel as a person sets it: what may be typed, what a control slides over, and whether it goes round."""

    name: str
    minimum: float
    maximum: float
    low: float
    high: float
    turns: bool


def color_space_name(space):
    """The space's name as scene documents have it: "oklch"."""
    name = lib.argand_color_space_name(int(space))
    if name == ffi.NULL:
        raise ValueError(f"no color space {space}")
    return ffi.string(name).decode("ascii")


def parse_color_space(name):
    out = ffi.new("ArgandColorSpace *")
    check(lib.argand_color_space_parse(name.encode("utf-8"), out))
    return ColorSpace(out[0])


def color_channels(space):
    """The channels of a space, in their order."""
    out, channels = ffi.new("ArgandColorChannel *"), []
    for index in range(lib.argand_color_channel_count(int(space))):
        check(lib.argand_color_channel(int(space), index, out))
        channels.append(ColorChannel(ffi.string(out.name).decode("ascii"), out.minimum, out.maximum, out.low, out.high,
                                     bool(out.turns)))
    return tuple(channels)


class ColorEffectKind(IntEnum):
    """INVERT, OPACITY, GRAYSCALE and THRESHOLD take 0 to 1; EXPOSURE is in stops; CONTRAST, SATURATE and
    BRIGHTNESS are not negative (1 is unchanged); GAMMA is positive; POSTERIZE is 2 to 256 levels; HUE is degrees
    in OKLCH. Only OPACITY changes alpha."""

    INVERT = lib.ARGAND_EFFECT_INVERT
    OPACITY = lib.ARGAND_EFFECT_OPACITY
    GRAYSCALE = lib.ARGAND_EFFECT_GRAYSCALE
    EXPOSURE = lib.ARGAND_EFFECT_EXPOSURE
    CONTRAST = lib.ARGAND_EFFECT_CONTRAST
    GAMMA = lib.ARGAND_EFFECT_GAMMA
    POSTERIZE = lib.ARGAND_EFFECT_POSTERIZE
    THRESHOLD = lib.ARGAND_EFFECT_THRESHOLD
    HUE = lib.ARGAND_EFFECT_HUE
    SATURATE = lib.ARGAND_EFFECT_SATURATE
    BRIGHTNESS = lib.ARGAND_EFFECT_BRIGHTNESS


@dataclass(frozen=True)
class ColorEffect:
    """One adjustment of a color; a list applies in order."""

    kind: int
    amount: float = 1.0


def effects_array(effects, keep):
    """A kept ArgandColorEffect[] for a list of `ColorEffect` (NULL when empty) and its count."""
    if not effects:
        return ffi.NULL, 0
    native = ffi.new("ArgandColorEffect[]", [{"kind": e.kind, "amount": e.amount} for e in effects])
    keep.append(native)
    return native, len(effects)


def apply_effects(color, effects):
    """The color after every effect in order (`argand_rgba_apply_effects`); an invalid list returns it unchanged."""
    keep = []
    native, count = effects_array(effects, keep)
    return rgba_tuple(lib.argand_rgba_apply_effects(rgba(color), native, count))


def color_effects_valid(effects):
    keep = []
    native, count = effects_array(effects, keep)
    return bool(lib.argand_color_effects_valid(native, count))


def parse_color_effect(name):
    """The `ColorEffectKind` of a lowercase name; an unknown name raises `NativeError`."""
    out = ffi.new("ArgandColorEffectKind *")
    check(lib.argand_color_effect_parse(name.encode("ascii"), out))
    return ColorEffectKind(out[0])


def nearest_encoded(palette, color):
    """The index in `palette` of the color nearest by squared encoded-sRGB distance (ties: lowest index)."""
    colors = ffi.new("ArgandRgba[]", [rgba(c) for c in palette])
    index = ffi.new("size_t *")
    check(lib.argand_palette_nearest_encoded({"colors": colors, "count": len(palette)}, rgba(color), index))
    return int(index[0])
