#![cfg(feature = "spatial")]
//! Camera poses, rigs, flight plans and backdrop fields, after
//! `tests/consumer/camera_rig.c` and `backdrop.c`.

use argand::raw;
use argand::{
    wrap_degrees, BackdropView, CameraPose, CameraRig, CameraRigInput, FieldLayer, FlightPlan,
    FlightStep, Math, NativeError, OffscreenFrame, Point, Rgba, Size, Vec3,
};

fn vec3(x: f64, y: f64, z: f64) -> Vec3 {
    Vec3 { x, y, z }
}

fn near(a: f64, b: f64, tolerance: f64) -> bool {
    (a - b).abs() <= tolerance
}

fn near_vec(a: Vec3, b: Vec3, tolerance: f64) -> bool {
    near(a.x, b.x, tolerance) && near(a.y, b.y, tolerance) && near(a.z, b.z, tolerance)
}

fn dot(a: Vec3, b: Vec3) -> f64 {
    a.x * b.x + a.y * b.y + a.z * b.z
}

fn length(a: Vec3) -> f64 {
    dot(a, a).sqrt()
}

fn pose(position: Vec3, yaw: f64, pitch: f64, roll: f64) -> CameraPose {
    CameraPose {
        position,
        yaw,
        pitch,
        roll,
    }
}

#[test]
fn a_pose_has_an_orthonormal_basis_and_orients_back() {
    let (right, up, forward) = CameraPose::default().basis(None).unwrap();
    assert!(near_vec(right, vec3(1., 0., 0.), 1e-15));
    assert!(near_vec(up, vec3(0., 1., 0.), 1e-15));
    assert!(near_vec(forward, vec3(0., 0., -1.), 1e-15));
    for original in [
        pose(vec3(1., 2., 3.), 30., 20., 10.),
        pose(vec3(0., 0., 0.), -170., -60., 175.),
        pose(vec3(5., 0., 0.), 90., 0., -45.),
    ] {
        let (r, u, f) = original.basis(None).unwrap();
        assert!(
            near(dot(r, u), 0., 1e-14) && near(dot(r, f), 0., 1e-14) && near(dot(u, f), 0., 1e-14)
        );
        assert!(
            near(length(r), 1., 1e-14) && near(length(u), 1., 1e-14) && near(length(f), 1., 1e-14)
        );
        let mut back = pose(original.position, 0., 0., 0.);
        back.orient(r, f, None).unwrap();
        assert!(near(back.yaw, original.yaw, 1e-11) && near(back.pitch, original.pitch, 1e-11));
        assert!(near(back.roll, original.roll, 1e-11));
    }
    let spatial = pose(vec3(1., 2., 3.), 30., 20., 10.)
        .to_spatial(None)
        .unwrap();
    let (_, _, forward) = pose(vec3(1., 2., 3.), 30., 20., 10.).basis(None).unwrap();
    assert!(near_vec(
        spatial.backward,
        vec3(-forward.x, -forward.y, -forward.z),
        0.
    ));
    // A Math record selects the same functions the stock uses, within rounding.
    let table = Math::new(raw::ARGAND_MATH_TABLE, raw::ARGAND_ANGLE_DEGREES);
    let (_, _, tabled) = pose(vec3(1., 2., 3.), 30., 20., 10.)
        .basis(Some(&table))
        .unwrap();
    assert!(near_vec(tabled, forward, 1e-4));
    assert!(near(wrap_degrees(190.), -170., 1e-12) && wrap_degrees(-180.) == -180.);
}

#[test]
fn an_orbit_rig_keeps_its_distance_and_limits_clamp() {
    let mut body = pose(vec3(0., 0., 10.), 0., 0., 0.);
    let mut orbit = CameraRig::new(raw::ARGAND_CAMERA_RIG_ORBIT, &body).unwrap();
    assert_eq!(orbit.record().mode, raw::ARGAND_CAMERA_MODE_ORBIT);
    orbit
        .input(
            &CameraRigInput {
                delta: vec3(30., 20., 0.),
                ..Default::default()
            },
            &mut body,
            None,
        )
        .unwrap();
    assert!(near(length(body.position), 10., 1e-12));
    let (_, _, forward) = body.basis(None).unwrap();
    let p = body.position;
    assert!(near_vec(
        forward,
        vec3(-p.x / 10., -p.y / 10., -p.z / 10.),
        1e-12
    ));

    let mut clamped = CameraRig::new(
        raw::ARGAND_CAMERA_RIG_ORBIT,
        &pose(vec3(0., 0., 10.), 0., 0., 0.),
    )
    .unwrap();
    clamped.record().limits = argand::CameraLimits {
        pitch: true,
        distance: true,
        pitch_min: -10.,
        pitch_max: 10.,
        distance_min: 2.,
        distance_max: 6.,
    };
    let mut limited = pose(vec3(0., 0., 10.), 0., 0., 0.);
    clamped
        .input(
            &CameraRigInput {
                delta: vec3(0., 40., 0.),
                ..Default::default()
            },
            &mut limited,
            None,
        )
        .unwrap();
    assert!(near(limited.pitch, -10., 1e-12) && near(length(limited.position), 6., 1e-12));
    assert_eq!(
        CameraRig::new(9, &body).err().unwrap().name(),
        Some("ARGAND_RESULT_INVALID_ARGUMENT")
    );
    let composed = orbit.compose(&body, vec3(0., 0., 0.), None).unwrap();
    assert!(near(length(composed.position), 10., 1e-9));
}

#[test]
fn pose_motion_fits_dollies_and_damps() {
    let mut camera = pose(vec3(0., 0., 10.), 0., 0., 0.);
    camera.dolly(vec3(0., 0., 0.), 4., 2., 20., None).unwrap();
    assert!(near(camera.position.z, 6., 1e-9), "{:?}", camera.position);
    camera.move_local(vec3(1., 0., 0.), None, None).unwrap();
    assert!(near(camera.position.x, 1., 1e-9));
    let target = pose(vec3(10., 0., 0.), 90., 0., 0.);
    let halfway = camera.damp(&target, 1., 0.5).unwrap();
    assert!(halfway.position.x > camera.position.x && halfway.position.x < 10.);
    let points = [vec3(-1., -1., 0.), vec3(1., 1., 0.)];
    let mut fitted = pose(vec3(0., 0., 1.), 0., 0., 0.);
    let target = fitted.fit(&points, 90., (80., 40.), 1., 1., None).unwrap();
    assert!(near_vec(target, vec3(0., 0., 0.), 0.));
    assert!(near(fitted.position.z, 1., 1e-9) || fitted.position.z > 1.);
}

#[test]
fn flight_plans_cruise_and_report_their_duration() {
    let origin = pose(vec3(0., 0., 0.), -18., 8., 12.);
    let (_, _, forward) = origin.basis(None).unwrap();
    let steps = [FlightStep {
        kind: raw::ARGAND_FLIGHT_CRUISE,
        duration_us: 4_000_000,
        speed: 5.,
        ..Default::default()
    }];
    let mut plan = FlightPlan::new(raw::ARGAND_FLIGHT_PLAN_STEPS, origin);
    plan.steps = &steps;
    let at = plan.pose(2_000_000, None).unwrap();
    assert!(near_vec(
        at.position,
        vec3(forward.x * 10., forward.y * 10., forward.z * 10.),
        1e-12
    ));
    let beyond = plan.pose(9_000_000, None).unwrap();
    assert!(near_vec(
        beyond.position,
        vec3(forward.x * 20., forward.y * 20., forward.z * 20.),
        1e-12
    ));
    assert_eq!(plan.duration().unwrap(), 4_000_000);
    let mut travel = FlightPlan::new(raw::ARGAND_FLIGHT_PLAN_CRUISE, origin);
    travel.plan.cruise_speed = 5.;
    let at = travel.pose(2_000_000, None).unwrap();
    assert!(near_vec(
        at.position,
        vec3(forward.x * 10., forward.y * 10., forward.z * 10.),
        1e-12
    ));
}

#[test]
fn flight_steps_combine_angles_and_plans_repeat() {
    // Yaw at a fixed pitch is a helix: two turns come back above the start.
    let spiral = [FlightStep {
        kind: raw::ARGAND_FLIGHT_CRUISE,
        duration_us: 8_000_000,
        speed: 10.,
        yaw: 720.,
        roll: 720.,
        ..Default::default()
    }];
    let mut plan = FlightPlan::new(
        raw::ARGAND_FLIGHT_PLAN_STEPS,
        pose(vec3(3., -1., 2.), 25., 20., 0.),
    );
    plan.steps = &spiral;
    let rise = 80. * 20f64.to_radians().sin();
    let end = plan.pose(8_000_000, None).unwrap();
    assert!(near_vec(end.position, vec3(3., -1. + rise, 2.), 1e-12));
    let quarter = plan.pose(1_000_000, None).unwrap();
    assert!(
        near(quarter.yaw, 115., 1e-9)
            && near(quarter.pitch, 20., 1e-9)
            && near(quarter.roll, 90., 1e-9)
    );

    // A repeating there-and-back: a thousand passes go a thousand times as far.
    let origin = pose(vec3(2., 3., -4.), 15., 5., -10.);
    let weave = [
        FlightStep {
            kind: raw::ARGAND_FLIGHT_CRUISE,
            duration_us: 1_000_000,
            speed: 3.,
            yaw: 40.,
            ..Default::default()
        },
        FlightStep {
            kind: raw::ARGAND_FLIGHT_CRUISE,
            duration_us: 1_000_000,
            speed: 3.,
            yaw: -40.,
            ..Default::default()
        },
    ];
    let mut repeating = FlightPlan::new(raw::ARGAND_FLIGHT_PLAN_STEPS, origin);
    repeating.steps = &weave;
    repeating.plan.repeat = true;
    assert_eq!(repeating.duration().unwrap(), 2_000_000);
    let one = repeating.pose(2_000_000, None).unwrap().position;
    let many = repeating.pose(2_000_000_000, None).unwrap().position;
    let o = origin.position;
    assert!(near_vec(
        vec3(many.x - o.x, many.y - o.y, many.z - o.z),
        vec3(
            (one.x - o.x) * 1000.,
            (one.y - o.y) * 1000.,
            (one.z - o.z) * 1000.
        ),
        1e-9
    ));

    // A pass that keeps climbing repeats too: 10 degrees a second at speed 3 is a vertical circle.
    let climbing = [FlightStep {
        kind: raw::ARGAND_FLIGHT_CRUISE,
        duration_us: 1_000_000,
        speed: 3.,
        pitch: 10.,
        ..Default::default()
    }];
    repeating.steps = &climbing;
    let there = repeating.pose(100_000_000, None).unwrap().position;
    let (radius, turned, yaw) = (
        3. / 10f64.to_radians(),
        (5. + 10. * 100f64).to_radians(),
        15f64.to_radians(),
    );
    let along = radius * (turned.sin() - 5f64.to_radians().sin());
    let up = radius * (5f64.to_radians().cos() - turned.cos());
    assert!(near_vec(
        there,
        vec3(2. + along * yaw.sin(), 3. + up, -4. - along * yaw.cos()),
        1e-7
    ));
}

fn backdrop_view(size: Size) -> BackdropView {
    BackdropView {
        size,
        time: 0,
        background: Rgba::opaque(0, 0, 0),
        camera: CameraPose::default(),
        fov_degrees: 90.,
        near_depth: 0.1,
        far_depth: 100.,
    }
}

fn scalar_at(frame: &OffscreenFrame, x: i32, y: i32) -> (u32, raw::ArgandCellStyle) {
    let frame = frame.frame();
    let cell = frame.cell(Point { x, y }).unwrap();
    (
        cell.glyph.chars().next().map_or(' ' as u32, |c| c as u32),
        cell.style,
    )
}

#[test]
fn a_backdrop_field_reduces_samples_to_cells_by_grid_and_sampling() {
    let red = Rgba::opaque(200, 0, 0);
    let blue = Rgba::opaque(0, 0, 200);
    let black = Rgba::opaque(0, 0, 0);
    let size = Size {
        columns: 4,
        rows: 2,
    };
    let mut frame = OffscreenFrame::new(size).unwrap();
    let layer = |grid, sampling| {
        let mut layer = FieldLayer::new(
            |_, at| Ok(at.x + at.width / 2.),
            move |_, scalar| Ok(if scalar % 1. < 0.5 { red } else { blue }),
        )
        .threshold(|_, _, _| Ok(0.5));
        layer.grid = grid;
        layer.sampling = sampling;
        layer.average = raw::ARGAND_AVERAGE_SRGB;
        layer.background = black;
        layer
    };
    // Half-block reduction: each half averages one red and one blue column.
    argand::render_field(
        layer(raw::ARGAND_BACKDROP_SAMPLES, raw::ARGAND_SAMPLE_HALF_BLOCK),
        &backdrop_view(size),
        &mut frame.view(),
    )
    .unwrap();
    let (scalar, style) = scalar_at(&frame, 2, 1);
    assert_eq!(
        (scalar, style.foreground),
        (0x2580, Rgba::opaque(100, 0, 100))
    );
    // Direct encodings.
    argand::render_field(
        layer(raw::ARGAND_BACKDROP_VERTICAL, raw::ARGAND_SAMPLE_HALF_BLOCK),
        &backdrop_view(size),
        &mut frame.view(),
    )
    .unwrap();
    let (scalar, style) = scalar_at(&frame, 1, 0);
    assert_eq!(
        (scalar, style.foreground, style.background),
        (0x258c, red, blue)
    );
    argand::render_field(
        layer(raw::ARGAND_BACKDROP_CELL, raw::ARGAND_SAMPLE_HALF_BLOCK),
        &backdrop_view(size),
        &mut frame.view(),
    )
    .unwrap();
    let (scalar, style) = scalar_at(&frame, 0, 0);
    assert_eq!((scalar, style.background), (' ' as u32, blue));
    // Dither: the right samples' scalars have fraction .75 > .5, the left .25.
    argand::render_field(
        layer(raw::ARGAND_BACKDROP_DITHER, raw::ARGAND_SAMPLE_HALF_BLOCK),
        &backdrop_view(size),
        &mut frame.view(),
    )
    .unwrap();
    let (scalar, style) = scalar_at(&frame, 2, 0);
    assert_eq!(
        (scalar, style.background),
        (0x2800 + 8 + 16 + 32 + 128, black)
    );

    // A field closure that fails fails the render; one that panics unwinds.
    let failing = FieldLayer::new(
        |_, _| Err(NativeError::from_code(2).unwrap()),
        move |_, _| Ok(red),
    );
    assert_eq!(
        argand::render_field(failing, &backdrop_view(size), &mut frame.view())
            .unwrap_err()
            .name(),
        Some("ARGAND_RESULT_CALLBACK_FAILED")
    );
    let panicking = FieldLayer::new(|_, _| panic!("field"), move |_, _| Ok(red));
    let unwound = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
        let _ = argand::render_field(panicking, &backdrop_view(size), &mut frame.view());
    }));
    assert_eq!(unwound.unwrap_err().downcast_ref::<&str>(), Some(&"field"));
}
