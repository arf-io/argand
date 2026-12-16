//! Paint sources: a color that varies over space, time and index. A solid
//! color, a gradient, a palette ramp, channel tracks or a Rust sampler can
//! color a material, a chart's samples or a digits face.

use crate::component::{callback, resolve, CallbackFailures, CallbackPhase};
use crate::{raw, status, Color, NativeError, Rgba};
use std::cell::RefCell;
use std::ffi::c_void;
use std::ptr;
use std::rc::Rc;

pub use raw::{
    ArgandPaintBoundary as PaintBoundary, ArgandPaintField as PaintField,
    ArgandPaintSample as PaintSample, ArgandPaintTrack as PaintTrack,
};

/// The Rust sampler of a paint: the color at a sample and an index.
pub type SamplerFn = dyn FnMut(PaintSample, f64) -> Result<Color, NativeError>;

/// One gradient stop.
#[derive(Clone, Copy, Debug)]
pub struct GradientStop {
    /// Nondecreasing in `[0, 1]`; equal positions are a hard stop.
    pub position: f64,
    pub color: Color,
    /// The easing from this stop to the next.
    pub easing: raw::ArgandEasing,
}

impl GradientStop {
    pub fn new(position: f64, color: Rgba) -> Self {
        Self {
            position,
            color: Color::from(color),
            easing: Default::default(),
        }
    }
}

/// Channel tracks: each channel of a color moves with time and index.
#[derive(Clone, Default)]
pub struct Channels {
    pub space: raw::ArgandColorSpace,
    pub channel: [PaintTrack; 4],
    pub alpha: Option<PaintTrack>,
    pub per_index: bool,
    pub hue_step: f64,
    /// Stops the stop position moves along, in `space`.
    pub stops: Vec<Color>,
    pub stop_position: PaintTrack,
    pub stop_spacing: f64,
    /// Colors indexed by the first channel, wrapped.
    pub palette: Vec<Rgba>,
}

/// What a paint is made of.
pub enum PaintContent {
    Solid(Rgba),
    Gradient {
        stops: Vec<GradientStop>,
        address: raw::ArgandPaintAddress,
        interpolation: raw::ArgandColorInterpolation,
    },
    Palette {
        colors: Vec<Rgba>,
        filter: raw::ArgandPaletteFilter,
        address: raw::ArgandPaintAddress,
        interpolation: raw::ArgandColorInterpolation,
        easing: raw::ArgandEasing,
    },
    Channels(Channels),
    Sampler(Box<SamplerFn>),
}

impl From<Rgba> for Color {
    fn from(rgba: Rgba) -> Self {
        Color {
            space: raw::ARGAND_COLOR_SRGB,
            channel: [
                f64::from(rgba.red) / 255.,
                f64::from(rgba.green) / 255.,
                f64::from(rgba.blue) / 255.,
                0.,
            ],
            alpha: f64::from(rgba.alpha) / 255.,
        }
    }
}

/// The native paint and everything it points at. Native code holds its address.
struct Native {
    paint: raw::ArgandPaint,
    stops: Vec<raw::ArgandGradientStop>,
    colors: Vec<Rgba>,
    channel_stops: Vec<Color>,
    alpha: Option<Box<PaintTrack>>,
    sampler: Option<Box<SamplerFn>>,
    failures: RefCell<CallbackFailures>,
}

/// A built paint. Clones share it, which is how a mounted component keeps the
/// paint it samples alive.
#[derive(Clone)]
pub struct PaintHandle(Rc<Box<Native>>);

unsafe extern "C" fn sampler_trampoline(
    user: *mut c_void,
    sample: raw::ArgandPaintSample,
    index: f64,
    out: *mut raw::ArgandColor,
) -> raw::ArgandResult {
    let native = unsafe { &mut *user.cast::<Native>() };
    let failures = native.failures.borrow().clone();
    callback(&failures, CallbackPhase::Ink, || {
        if let Some(sampler) = native.sampler.as_mut() {
            unsafe { *out = sampler(sample, index)? };
        }
        Ok(())
    })
}

impl PaintHandle {
    /// Build a paint from its content with `field` placing samples in space
    /// (a pattern, scale, rotation) and an `opacity` in `[0, 1]`. The field's
    /// phase track pointer is cleared.
    pub fn new(content: PaintContent, mut field: PaintField, opacity: f64) -> Self {
        field.phase_track = ptr::null();
        let mut native = Box::new(Native {
            paint: raw::ArgandPaint {
                field,
                opacity,
                ..Default::default()
            },
            stops: Vec::new(),
            colors: Vec::new(),
            channel_stops: Vec::new(),
            alpha: None,
            sampler: None,
            failures: RefCell::new(Rc::new(RefCell::new(Vec::new()))),
        });
        match content {
            PaintContent::Solid(rgba) => {
                native.paint.kind = raw::ARGAND_PAINT_SOLID;
                native.paint.content.solid = Color::from(rgba);
            }
            PaintContent::Gradient {
                stops,
                address,
                interpolation,
            } => {
                native.paint.kind = raw::ARGAND_PAINT_GRADIENT;
                native.stops = stops
                    .iter()
                    .map(|stop| raw::ArgandGradientStop {
                        position: stop.position,
                        color: stop.color,
                        from_here: stop.easing,
                    })
                    .collect();
                native.paint.content.gradient = raw::ArgandGradient {
                    stops: native.stops.as_ptr(),
                    count: native.stops.len(),
                    address,
                    interpolation,
                };
            }
            PaintContent::Palette {
                colors,
                filter,
                address,
                interpolation,
                easing,
            } => {
                native.paint.kind = raw::ARGAND_PAINT_PALETTE;
                native.colors = colors;
                native.paint.content.palette = raw::ArgandPaletteRamp {
                    palette: raw::ArgandPaletteView {
                        colors: native.colors.as_ptr(),
                        count: native.colors.len(),
                    },
                    filter,
                    address,
                    interpolation,
                    easing,
                };
            }
            PaintContent::Channels(channels) => {
                native.paint.kind = raw::ARGAND_PAINT_CHANNELS;
                native.channel_stops = channels.stops;
                native.colors = channels.palette;
                native.alpha = channels.alpha.map(|mut alpha| {
                    alpha.math = ptr::null();
                    Box::new(alpha)
                });
                let clean = |mut track: PaintTrack| {
                    track.math = ptr::null();
                    track
                };
                native.paint.content.channels = raw::ArgandPaintChannels {
                    space: channels.space,
                    channel: channels.channel.map(clean),
                    alpha: native.alpha.as_deref().map_or(ptr::null(), ptr::from_ref),
                    per_index: channels.per_index,
                    hue_step: channels.hue_step,
                    stops: native.channel_stops.as_ptr(),
                    stop_count: native.channel_stops.len(),
                    stop_position: clean(channels.stop_position),
                    stop_spacing: channels.stop_spacing,
                    palette: raw::ArgandPaletteView {
                        colors: native.colors.as_ptr(),
                        count: native.colors.len(),
                    },
                };
            }
            PaintContent::Sampler(sampler) => {
                native.paint.kind = raw::ARGAND_PAINT_SAMPLER;
                native.sampler = Some(sampler);
                let user: *mut c_void = ptr::from_mut(&mut *native).cast();
                native.paint.content.sampler = raw::ArgandPaintSampler {
                    sample: Some(sampler_trampoline),
                    user,
                };
            }
        }
        Self(Rc::new(native))
    }

    /// A paint of one color.
    pub fn solid(color: Rgba) -> Self {
        Self::new(PaintContent::Solid(color), Self::unit_field(1.), 1.)
    }

    /// A linear gradient over `stops`, one unit of position per `scale` cells.
    pub fn gradient(stops: &[(f64, Rgba)], scale: f64) -> Self {
        Self::new(
            PaintContent::Gradient {
                stops: stops
                    .iter()
                    .map(|&(position, color)| GradientStop::new(position, color))
                    .collect(),
                address: raw::ARGAND_PAINT_PAD,
                interpolation: raw::ArgandColorInterpolation::default(),
            },
            Self::unit_field(scale),
            1.,
        )
    }

    /// A paint whose color a Rust closure computes.
    pub fn sampler(
        sampler: impl FnMut(PaintSample, f64) -> Result<Color, NativeError> + 'static,
    ) -> Self {
        Self::new(
            PaintContent::Sampler(Box::new(sampler)),
            Self::unit_field(1.),
            1.,
        )
    }

    /// A linear pattern field with the same scale on both axes.
    pub fn unit_field(scale: f64) -> PaintField {
        PaintField {
            pattern: raw::ARGAND_PAINT_LINEAR,
            scale_x: scale,
            scale_y: scale,
            ..Default::default()
        }
    }

    pub(crate) fn raw(&self) -> *const raw::ArgandPaint {
        &self.0.paint
    }

    /// Route sampler failures into another failure list, such as a tree's.
    pub(crate) fn bind_failures(&self, failures: CallbackFailures) {
        *self.0.failures.borrow_mut() = failures;
    }

    fn failures(&self) -> CallbackFailures {
        self.0.failures.borrow().clone()
    }

    /// The paint's color at a sample and index. A sampler that fails reports
    /// its status; one that panics resumes unwinding here.
    pub fn sample(&self, sample: PaintSample, index: f64) -> Result<Color, NativeError> {
        let mut out = Color::default();
        let result = unsafe { raw::argand_paint_sample_index(self.raw(), sample, index, &mut out) };
        resolve(&self.failures(), result)?;
        Ok(out)
    }

    /// The same as encoded bytes, by a gamut policy and quantization rule.
    pub fn sample_rgba(
        &self,
        sample: PaintSample,
        index: f64,
        gamut: raw::ArgandGamutPolicy,
        rounding: raw::ArgandQuantize,
    ) -> Result<Rgba, NativeError> {
        let conversion = raw::ArgandRgbaConversion {
            gamut,
            rounding,
            ..Default::default()
        };
        let mut out = Rgba::default();
        let result = unsafe {
            raw::argand_paint_sample_index_rgba(self.raw(), sample, index, conversion, &mut out)
        };
        resolve(&self.failures(), result)?;
        Ok(out)
    }
}

/// A paint-track constant: a fixed value.
pub fn track_constant(value: f64) -> PaintTrack {
    unsafe { raw::argand_paint_track_constant(value) }
}

/// A track's value at an elapsed time and an index.
pub fn track_sample(track: &PaintTrack, elapsed_us: u64, index: f64) -> Result<f64, NativeError> {
    let mut out = 0.;
    status(unsafe { raw::argand_paint_track_sample(track, elapsed_us, index, &mut out) })?;
    Ok(out)
}
