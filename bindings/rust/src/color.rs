//! Color conversion with the SDK's gamut and quantization rules, and color
//! effects.

use crate::{raw, status, Math, NativeError, Rgba};
use std::ffi::{c_char, CStr, CString};
use std::ptr;

pub use raw::ArgandColor as Color;
pub use raw::ArgandColorEffect as ColorEffect;
/// How [`colors_apart`] makes its colors. The default is the stock one.
pub use raw::ArgandColorsApart as ColorsApart;

impl ColorEffect {
    /// One adjustment: `kind` is a `raw::ARGAND_EFFECT_*` (invert, opacity,
    /// grayscale, exposure, contrast, gamma, posterize, threshold, hue,
    /// saturate or brightness) and `amount` its strength.
    pub const fn new(kind: raw::ArgandColorEffectKind, amount: f64) -> Self {
        Self { kind, amount }
    }
}

fn effects_ptr(effects: &[ColorEffect]) -> *const ColorEffect {
    if effects.is_empty() {
        ptr::null()
    } else {
        effects.as_ptr()
    }
}

/// The color after every effect, in order. An invalid list returns it as given.
pub fn apply_effects(color: Rgba, effects: &[ColorEffect]) -> Rgba {
    unsafe { raw::argand_rgba_apply_effects(color, effects_ptr(effects), effects.len()) }
}

/// Whether every amount is in its effect's range; an empty list is valid.
pub fn color_effects_valid(effects: &[ColorEffect]) -> bool {
    unsafe { raw::argand_color_effects_valid(effects_ptr(effects), effects.len()) }
}

/// The color of what a person types: `#rrggbb`, `#rrggbbaa`, `#rgb`, or a
/// space and its channels, `oklch 0.72 0.11 250` or `hsl(200, 0.5, 0.6 / 0.8)`.
pub fn parse_color(text: &str) -> Result<Color, NativeError> {
    let mut out = Color::default();
    status(unsafe { raw::argand_color_parse(crate::bytes(text), &mut out) })?;
    Ok(out)
}

/// A `raw::ARGAND_COLOR_*` space's name as scene documents have it, `"oklch"`.
pub fn color_space_name(space: raw::ArgandColorSpace) -> Option<&'static str> {
    stock(unsafe { raw::argand_color_space_name(space) })
}

/// A string of the library's own, which lives as long as the program.
pub(crate) fn stock(text: *const c_char) -> Option<&'static str> {
    (!text.is_null()).then(|| {
        unsafe { CStr::from_ptr(text) }
            .to_str()
            .expect("the library's words are UTF-8")
    })
}

/// The space of such a name.
pub fn parse_color_space(name: &str) -> Result<raw::ArgandColorSpace, NativeError> {
    let name =
        CString::new(name).map_err(|_| crate::native_error(raw::ARGAND_RESULT_INVALID_ARGUMENT))?;
    let mut out = raw::ArgandColorSpace::default();
    status(unsafe { raw::argand_color_space_parse(name.as_ptr(), &mut out) })?;
    Ok(out)
}

/// A channel as a person sets it: what may be typed (`minimum` to `maximum`),
/// what a control slides over (`low` to `high`), and whether it goes round.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct ColorChannel {
    pub name: &'static str,
    pub minimum: f64,
    pub maximum: f64,
    pub low: f64,
    pub high: f64,
    pub turns: bool,
}

/// The channels of a space in their order; none for no space.
pub fn color_channels(space: raw::ArgandColorSpace) -> Vec<ColorChannel> {
    (0..unsafe { raw::argand_color_channel_count(space) })
        .filter_map(|index| {
            let mut out = raw::ArgandColorChannel::default();
            status(unsafe { raw::argand_color_channel(space, index, &mut out) }).ok()?;
            Some(ColorChannel {
                name: stock(out.name)?,
                minimum: out.minimum,
                maximum: out.maximum,
                low: out.low,
                high: out.high,
                turns: out.turns,
            })
        })
        .collect()
}

/// The effect kind of a lowercase name (`"posterize"`, ...).
pub fn parse_color_effect(name: &str) -> Result<raw::ArgandColorEffectKind, NativeError> {
    let name =
        CString::new(name).map_err(|_| crate::native_error(raw::ARGAND_RESULT_INVALID_ARGUMENT))?;
    let mut out = raw::ArgandColorEffectKind::default();
    status(unsafe { raw::argand_color_effect_parse(name.as_ptr(), &mut out) })?;
    Ok(out)
}

impl Color {
    /// An OKLCH color: lightness and chroma in the unit scale, hue in degrees.
    pub fn oklch(lightness: f64, chroma: f64, hue: f64) -> Self {
        Self {
            space: raw::ARGAND_COLOR_OKLCH,
            channel: [lightness, chroma, hue, 0.],
            alpha: 1.,
        }
    }

    /// `"oklch 0.72 0.11 250"`, with the alpha last when it is not 1.
    pub fn text(&self) -> Result<String, NativeError> {
        let mut out = [0 as c_char; raw::ARGAND_COLOR_TEXT_BYTES as usize];
        status(unsafe {
            raw::argand_color_format(*self, out.as_mut_ptr(), out.len(), ptr::null_mut())
        })?;
        let text = unsafe { CStr::from_ptr(out.as_ptr()) };
        Ok(text.to_string_lossy().into_owned())
    }

    /// Convert to encoded sRGB bytes. `gamut` is a `raw::ARGAND_GAMUT_*` policy,
    /// `rounding` a `raw::ARGAND_QUANTIZE_*` rule, `chroma_steps` the bisection
    /// steps of `ARGAND_GAMUT_REDUCE_CHROMA` (zero is 40) and `math` the
    /// elementary functions of the OKLCH hue (`None` is stock).
    pub fn to_rgba(
        &self,
        gamut: raw::ArgandGamutPolicy,
        rounding: raw::ArgandQuantize,
        chroma_steps: u8,
        math: Option<&Math>,
    ) -> Result<Rgba, NativeError> {
        let conversion = raw::ArgandRgbaConversion {
            gamut,
            rounding,
            chroma_steps,
            math: math.map_or(ptr::null(), ptr::from_ref),
        };
        let mut out = Rgba::default();
        status(unsafe { raw::argand_color_to_rgba_with(*self, conversion, &mut out) })?;
        Ok(out)
    }
}

/// How far apart two colors are in the light they give, 1 to 21: small text is
/// read from 4.5, lines from 3. Alpha is ignored.
pub fn color_contrast(a: Rgba, b: Rgba) -> f64 {
    unsafe { raw::argand_color_contrast(a, b) }
}

/// `count` colors for telling things apart: one lightness (zero is 0.75) and
/// one chroma (zero is 0.12) in OKLCH, and hues of which each halves the widest
/// gap left before it, so that more of them leave the first ones as they are.
/// With an alpha in `ground` each keeps the `contrast` (zero is 3) with it.
pub fn colors_apart(options: &ColorsApart, count: usize) -> Result<Vec<Rgba>, NativeError> {
    let mut out = vec![Rgba::default(); count];
    status(unsafe { raw::argand_colors_apart(options, out.as_mut_ptr(), count) })?;
    Ok(out)
}
