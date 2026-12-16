//! Deterministic math, after `tests/consumer/numeric.c`.

use argand::math::*;
use argand::raw;
use argand::{AngleUnit, Math, MathSource};

const INF: f64 = f64::INFINITY;
const NAN: f64 = f64::NAN;

#[test]
fn fdlibm_functions_follow_c99_annex_f() {
    assert!(pow(1., NAN) == 1. && pow(1., INF) == 1. && pow(1., -INF) == 1.);
    assert!(pow(-1., INF) == 1. && pow(-1., -INF) == 1.);
    assert!(pow(NAN, 0.) == 1. && pow(NAN, -0.0) == 1. && pow(INF, 0.) == 1.);
    assert!(pow(NAN, 1.).is_nan() && pow(2., NAN).is_nan() && pow(-2., 0.5).is_nan());
    assert!(
        pow(0.5, INF) == 0. && pow(2., INF) == INF && pow(0.5, -INF) == INF && pow(2., -INF) == 0.
    );
    assert!(pow(-0.0, 3.) == 0. && pow(-0.0, 3.).is_sign_negative() && pow(-0.0, -3.) == -INF);
    assert!(pow(0., -2.) == INF && pow(-INF, 3.) == -INF && pow(-INF, -3.).is_sign_negative());
    assert!(pow(2., 10.) == 1024. && pow(10., 15.) == 1e15 && pow(4., 0.5) == 2.);
    assert!(hypot(INF, NAN) == INF && hypot(NAN, -INF) == INF && hypot(NAN, 1.).is_nan());
    assert!(hypot(3., 4.) == 5. && hypot(1.5e308, 1.5e308) == INF);
    assert_eq!(hypot(1e308, 1e308), f64::from_bits(0x7fe92c80954c51f5));
    assert!(
        exp(-INF) == 0. && exp(INF) == INF && exp(0.) == 1. && exp(710.) == INF && exp(-746.) == 0.
    );
    assert!(expm1(-INF) == -1. && expm1(INF) == INF && expm1(-0.0).is_sign_negative());
    assert!(log(0.) == -INF && log(-0.0) == -INF && log(-1.).is_nan() && log(1.) == 0.);
    assert!(log1p(-1.) == -INF && log1p(-2.).is_nan() && log1p(-0.0).is_sign_negative());
    assert!(cbrt(-27.) == -3. && cbrt(INF) == INF && cbrt(-0.0).is_sign_negative());
    assert!(sin(INF).is_nan() && cos(-INF).is_nan() && tan(INF).is_nan());
    assert_eq!(atan(INF), std::f64::consts::FRAC_PI_2);
    assert_eq!(atan2(0., -1.), std::f64::consts::PI);
    assert!(atan2(-0.0, 1.).is_sign_negative() && atan2(-0.0, -1.) == -std::f64::consts::PI);
}

#[test]
fn table_and_series_methods_are_exact_where_documented() {
    assert_eq!(table_sin(0.), 0.);
    assert_eq!(table_sin(90.), 1.);
    assert_eq!(table_cos(0.), table_sin(90.));
    assert!((series_sin(std::f64::consts::FRAC_PI_6) - 0.5).abs() < 1e-12);
    assert!((series_cos(std::f64::consts::PI) + 1.).abs() < 1e-12);
    assert_eq!(series_exp_negative(0.), 1.);
    assert_eq!(series_exp_negative(746.), 0.);
    assert!(series_exp_negative(-1.).is_nan());
    assert!((series_pow(2., 10.) - 1024.).abs() < 1e-9);
    assert_eq!(series_pow(0., 0.), 1.);
    assert!((series_pow_unit(0.5, 2.) - 0.25).abs() < 1e-12);
    assert!((newton_sqrt(2.) - std::f64::consts::SQRT_2).abs() < 1e-14);
    assert_eq!(newton_sqrt(-4.), 0.);
    // lowbias32 is a bijection, and a nonzero value never maps to itself.
    assert_eq!(hash32(0), 0);
    assert_ne!(hash32(1), hash32(2));
    assert_eq!(hash32(0x12345678), hash32(0x12345678));
}

#[test]
fn a_math_record_selects_a_source_and_validates() {
    let stock = Math::default();
    assert!(stock.is_valid());
    let table = Math::new(raw::ARGAND_MATH_TABLE, raw::ARGAND_ANGLE_DEGREES);
    let bundled = Math::new(raw::ARGAND_MATH_BUNDLED, raw::ARGAND_ANGLE_RADIANS);
    assert!(table.is_valid() && bundled.is_valid());
    assert_eq!(table.sin(30.), table_sin(30.));
    assert_eq!(table.cos(30.), table_cos(30.));
    assert!((stock.sin(30.) - 0.5).abs() < 1e-12);
    let invalid = Math::new(9 as MathSource, 0 as AngleUnit);
    assert!(!invalid.is_valid());
    assert!(invalid.sin(1.).is_nan());
}
