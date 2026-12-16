//! Surface, foam, flow and floating-body steps that drive a simulation's
//! drawing, as plain value types with safe step functions. Available with the
//! `simulation` feature.

use crate::{raw, status, Math, NativeError, Rgba};
use std::ptr;

pub use raw::{
    ArgandAngularWave as AngularWave, ArgandFloatSphere as FloatSphere,
    ArgandFloatSphereOptions as FloatSphereOptions, ArgandFoamCell as FoamCell,
    ArgandFoamOptions as FoamOptions, ArgandSurfaceResponse as SurfaceResponse,
    ArgandSurfaceResponseOptions as SurfaceResponseOptions,
    ArgandSurfaceResponseShade as SurfaceResponseShade,
    ArgandWaterSurfacePoint as WaterSurfacePoint, ArgandWaterWaveSample as WaveSample,
};

impl SurfaceResponse {
    /// Wet the surface by a contact of `size`.
    pub fn wet(&mut self, options: &SurfaceResponseOptions, size: f64) -> Result<(), NativeError> {
        status(unsafe { raw::argand_surface_response_wet(options, self, size) })
    }

    /// Heat the surface by a contact of `size` and `heat`.
    pub fn heat(
        &mut self,
        options: &SurfaceResponseOptions,
        size: f64,
        heat: f64,
    ) -> Result<(), NativeError> {
        status(unsafe { raw::argand_surface_response_heat(options, self, size, heat) })
    }

    /// Add amounts already scaled by their gains, clamping to 0..1.
    pub fn add(&mut self, wetness: f64, heat: f64) -> Result<(), NativeError> {
        status(unsafe { raw::argand_surface_response_add(self, wetness, heat) })
    }

    /// One evaporation and cooling step; zero steps per second is 120.
    pub fn step(
        &mut self,
        options: &SurfaceResponseOptions,
        steps_per_second: f64,
    ) -> Result<(), NativeError> {
        status(unsafe { raw::argand_surface_response_step(options, self, steps_per_second) })
    }
}

impl SurfaceResponseShade {
    /// The surface color: the base mixes toward the wet color by wetness times
    /// darkening, then toward the heat color, then toward the foam color. Alpha is kept.
    pub fn apply(&self, base: Rgba) -> Result<Rgba, NativeError> {
        let mut out = Rgba::default();
        status(unsafe { raw::argand_surface_response_shade(self, base, &mut out) })?;
        Ok(out)
    }
}

impl FoamCell {
    /// Add foam; density above 1 moves to saturated.
    pub fn add(&mut self, amount: f64) -> Result<(), NativeError> {
        status(unsafe { raw::argand_foam_add(self, amount) })
    }

    /// An impact adds `impact_gain * size^2 * normal_speed`.
    pub fn impact(
        &mut self,
        options: &FoamOptions,
        size: f64,
        normal_speed: f64,
    ) -> Result<(), NativeError> {
        status(unsafe { raw::argand_foam_impact(options, self, size, normal_speed) })
    }

    /// One step: sourcing where curvature exceeds the threshold, then decay.
    pub fn step(
        &mut self,
        options: &FoamOptions,
        curvature: f64,
        steps_per_second: f64,
    ) -> Result<(), NativeError> {
        status(unsafe { raw::argand_foam_step(options, self, curvature, steps_per_second) })
    }
}

impl FloatSphere {
    /// Step a floating sphere against the water surface under it (`None` is
    /// dry), by `1 / steps_per_second` of a second; zero steps only report.
    pub fn step(
        &mut self,
        options: &FloatSphereOptions,
        surface: Option<&WaterSurfacePoint>,
        steps_per_second: f64,
    ) -> Result<(), NativeError> {
        status(unsafe {
            raw::argand_float_sphere_step(
                options,
                self,
                surface.map_or(ptr::null(), ptr::from_ref),
                steps_per_second,
            )
        })
    }
}

/// The height, normal and vertical velocity of a sum of angular waves at a
/// horizontal point and time.
pub fn angular_wave_sample(
    waves: &[AngularWave],
    xz: Point2,
    seconds: f64,
    math: Option<&Math>,
) -> Result<WaveSample, NativeError> {
    let mut out = WaveSample::default();
    status(unsafe {
        raw::argand_angular_wave_sample(
            waves.as_ptr(),
            waves.len(),
            raw::ArgandPoint { x: xz.0, y: xz.1 },
            seconds,
            math.map_or(ptr::null(), ptr::from_ref),
            &mut out,
        )
    })?;
    Ok(out)
}

/// A horizontal position `(x, z)`.
pub type Point2 = (f64, f64);
