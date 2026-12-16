//! Deterministic math: transcendental and table functions whose bits do not
//! depend on the platform's libm, and the `Math` record that components take
//! to evaluate their elementary functions the same way everywhere.

use crate::raw;

pub use raw::{ArgandAngleUnit as AngleUnit, ArgandMath as Math, ArgandMathSource as MathSource};

/// The lowbias32 integer finalizer: a bijection on 32 bits.
pub fn hash32(value: u32) -> u32 {
    unsafe { raw::argand_hash32(value) }
}

/// Sine of an angle in degrees from a 4096-segment table, linearly interpolated.
pub fn table_sin(degrees: f64) -> f64 {
    unsafe { raw::argand_table_sin(degrees) }
}

/// Cosine of an angle in degrees: the table sine at `degrees + 90`.
pub fn table_cos(degrees: f64) -> f64 {
    unsafe { raw::argand_table_cos(degrees) }
}

/// Sine of an angle in radians by reduction and twelve Taylor terms.
pub fn series_sin(radians: f64) -> f64 {
    unsafe { raw::argand_series_sin(radians) }
}

pub fn series_cos(radians: f64) -> f64 {
    unsafe { raw::argand_series_cos(radians) }
}

/// `e^-x` for `x >= 0`: zero above 745, and NaN for negative or non-finite `x`.
pub fn series_exp_negative(x: f64) -> f64 {
    unsafe { raw::argand_series_exp_negative(x) }
}

/// `x^power` for `x >= 0` and finite `power`.
pub fn series_pow(x: f64, power: f64) -> f64 {
    unsafe { raw::argand_series_pow(x, power) }
}

/// `x^power` for `x` in `[0, 1]` and `power >= 0`; clamps `x`.
pub fn series_pow_unit(x: f64, power: f64) -> f64 {
    unsafe { raw::argand_series_pow_unit(x, power) }
}

/// Square root by seven Newton steps; zero for `x <= 0`.
pub fn newton_sqrt(x: f64) -> f64 {
    unsafe { raw::argand_newton_sqrt(x) }
}

/// Transcendental functions bundled from fdlibm 5.3: the same bits on every
/// platform that evaluates doubles in double under round-to-nearest.
pub fn sin(x: f64) -> f64 {
    unsafe { raw::argand_sin(x) }
}

pub fn cos(x: f64) -> f64 {
    unsafe { raw::argand_cos(x) }
}

pub fn tan(x: f64) -> f64 {
    unsafe { raw::argand_tan(x) }
}

pub fn atan(x: f64) -> f64 {
    unsafe { raw::argand_atan(x) }
}

pub fn atan2(y: f64, x: f64) -> f64 {
    unsafe { raw::argand_atan2(y, x) }
}

pub fn exp(x: f64) -> f64 {
    unsafe { raw::argand_exp(x) }
}

pub fn expm1(x: f64) -> f64 {
    unsafe { raw::argand_expm1(x) }
}

pub fn log(x: f64) -> f64 {
    unsafe { raw::argand_log(x) }
}

pub fn log1p(x: f64) -> f64 {
    unsafe { raw::argand_log1p(x) }
}

pub fn pow(x: f64, y: f64) -> f64 {
    unsafe { raw::argand_pow(x, y) }
}

pub fn cbrt(x: f64) -> f64 {
    unsafe { raw::argand_cbrt(x) }
}

pub fn hypot(x: f64, y: f64) -> f64 {
    unsafe { raw::argand_hypot(x, y) }
}

impl Math {
    /// A record selecting a source (`raw::ARGAND_MATH_STOCK`, `ARGAND_MATH_TABLE` or
    /// `ARGAND_MATH_BUNDLED`) and the angle unit of its members. The replacement
    /// function members stay empty.
    pub fn new(source: MathSource, unit: AngleUnit) -> Self {
        Self {
            source,
            unit,
            ..Default::default()
        }
    }

    /// False for an unknown source or unit.
    pub fn is_valid(&self) -> bool {
        unsafe { raw::argand_math_valid(self) }
    }

    /// Sine of degrees through the record, with the C library as stock; NaN
    /// for an invalid record.
    pub fn sin(&self, degrees: f64) -> f64 {
        unsafe { raw::argand_math_sin(self, degrees) }
    }

    pub fn cos(&self, degrees: f64) -> f64 {
        unsafe { raw::argand_math_cos(self, degrees) }
    }
}
