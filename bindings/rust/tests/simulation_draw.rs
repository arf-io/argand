#![cfg(feature = "simulation")]
//! Surface response, foam, waves and floating bodies, after
//! `tests/consumer/surface_response.c`.

use argand::raw;
use argand::{
    angular_wave_sample, AngularWave, FloatSphere, FloatSphereOptions, FoamCell, FoamOptions, Rgba,
    SurfaceResponse, SurfaceResponseOptions, SurfaceResponseShade, Vec3, WaterSurfacePoint,
};

#[test]
fn a_surface_wets_heats_evaporates_and_shades() {
    let options = SurfaceResponseOptions {
        wetness_gain: 0.05,
        evaporation: 0.025,
        thermal_evaporation: 0.1,
        heat_gain: 0.3,
        cooling: 0.06,
    };
    let mut state = SurfaceResponse::default();
    state.wet(&options, 2.).unwrap();
    assert!((state.wetness - 0.1).abs() < 1e-15);
    state.heat(&options, 1., 0.5).unwrap();
    assert!((state.heat - 0.15).abs() < 1e-15);
    state.step(&options, 0.).unwrap();
    assert!((state.wetness - (0.1 - (0.025 + 0.1 * 0.15) / 120.)).abs() < 1e-15);
    assert!((state.heat - (0.15 - 0.06 / 120.)).abs() < 1e-15);
    state.add(5., -5.).unwrap();
    assert_eq!((state.wetness, state.heat), (1., 0.));
    for _ in 0..100_000 {
        state.step(&options, 120.).unwrap();
    }
    assert_eq!((state.wetness, state.heat), (0., 0.));

    let shade = SurfaceResponseShade {
        wetness: 0.5,
        darkening: 0.5,
        wet_color: Rgba::opaque(0, 0, 0),
        heat: 1.,
        heat_strength: 0.5,
        heat_color: Rgba::opaque(255, 136, 68),
        ..Default::default()
    };
    // 200 -> 150 -> 202.5 rounds to 203; 100 -> 75 -> 105.5 -> 106; 51 -> 38.25 -> 38 -> 53.
    assert_eq!(
        shade.apply(Rgba::new(200, 100, 51, 184)).unwrap(),
        Rgba::new(203, 106, 53, 184)
    );
    assert_eq!(
        SurfaceResponseShade::default()
            .apply(Rgba::new(1, 2, 3, 4))
            .unwrap(),
        Rgba::new(1, 2, 3, 4)
    );
}

#[test]
fn foam_keeps_an_exact_budget() {
    let options = FoamOptions {
        source_rate: 0.6,
        curvature_threshold: 0.01,
        decay: 0.5,
        impact_gain: 0.08,
    };
    let mut cell = FoamCell::default();
    cell.impact(&options, 0.05, -10.).unwrap();
    assert!((cell.density - 0.08 * 0.05 * 0.05 * 10.).abs() < 1e-15);
    cell.add(3.).unwrap();
    assert!(cell.density == 1. && cell.saturated > 2.);
    for i in 0..600 {
        cell.step(&options, if i % 2 == 1 { 0.5 } else { -0.2 }, 0.)
            .unwrap();
    }
    assert!(cell.density > 0. && cell.density < 1.);
    assert!((cell.generated - cell.density - cell.decayed - cell.saturated).abs() < 1e-12);
    let mut flat = FoamCell::default();
    flat.step(&options, 0.009, 0.).unwrap();
    assert_eq!(flat.generated, 0.);
}

#[test]
fn a_floating_sphere_is_buoyant_and_waves_sum() {
    let radius = 0.5;
    let options = FloatSphereOptions {
        radius,
        mass: 1000. * 2. * std::f64::consts::PI * radius.powi(3) / 3.,
        drag: 3.,
        ..Default::default()
    };
    let calm = WaterSurfacePoint {
        normal: Vec3 {
            x: 0.,
            y: 1.,
            z: 0.,
        },
        ..Default::default()
    };
    let mut sphere = FloatSphere {
        position: Vec3 {
            x: 1.,
            y: 0.,
            z: 2.,
        },
        ..Default::default()
    };
    sphere.step(&options, Some(&calm), 0.).unwrap();
    assert!((sphere.immersion - 0.5).abs() < 1e-12);
    assert!((sphere.buoyant_force - options.mass * 9.81).abs() < 1e-9);
    // Dry: free fall for one step at 60 steps per second.
    let mut dry = FloatSphere {
        position: Vec3 {
            x: 0.,
            y: 5.,
            z: 0.,
        },
        ..Default::default()
    };
    dry.step(&options, None, 60.).unwrap();
    assert!(dry.immersion == 0. && (dry.velocity.y + 9.81 / 60.).abs() < 1e-15);
    let bad = FloatSphereOptions {
        radius: -1.,
        ..Default::default()
    };
    assert_eq!(
        sphere.step(&bad, Some(&calm), 0.).unwrap_err().name(),
        Some("ARGAND_RESULT_INVALID_ARGUMENT")
    );

    let waves = [
        AngularWave {
            amplitude: 0.2,
            kx: 0.5,
            kz: 0.2,
            omega: 1.3,
            phase: 0.,
        },
        AngularWave {
            amplitude: 0.1,
            kx: -0.3,
            kz: 0.6,
            omega: 0.8,
            phase: 1.,
        },
    ];
    let sample = angular_wave_sample(&waves, (1., 2.), 0.5, None).unwrap();
    assert!(sample.height.is_finite() && sample.height.abs() <= 0.3 + 1e-9);
    assert!(sample.normal.y > 0.);
    let bundled_math = argand::Math::new(raw::ARGAND_MATH_BUNDLED, raw::ARGAND_ANGLE_RADIANS);
    let bundled = angular_wave_sample(&waves, (1., 2.), 0.5, Some(&bundled_math)).unwrap();
    assert!((bundled.height - sample.height).abs() < 1e-9);
}
