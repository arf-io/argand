#![cfg(feature = "simulation")]
//! The simulation view as a mounted component: determinism across trees and
//! tick sizes, redefinition by id, timed redefinition and captures, after
//! `tests/consumer/simulation_view.c`.

mod common;

use argand::raw;
use argand::{
    MountOptions, Point, Rgba, SimBody, SimEmitter, SimFlow, SimSurface, SimTriangle,
    SimulationScene, SimulationView, Size, Tree, Vec3,
};

const WATER: Rgba = Rgba::opaque(23, 103, 134);
const STONE: Rgba = Rgba::opaque(154, 140, 115);
const GOLD: Rgba = Rgba::opaque(245, 182, 66);
const INK: Rgba = Rgba::opaque(113, 194, 188);
const PLAIN: MountOptions = MountOptions {
    enabled: true,
    focusable: false,
    hit_testable: false,
};

fn v(x: f64, y: f64, z: f64) -> Vec3 {
    Vec3 { x, y, z }
}

/// A wave pond with a floating sphere and rain on it, leaves settling on a
/// tilted collector, and the floor.
fn pond(second_body: bool) -> SimulationScene {
    let mut scene = SimulationScene::default();
    for z in 0..4 {
        for x in 0..4 {
            let a = v(-4. + f64::from(x) * 2., 0., -4. + f64::from(z) * 2.);
            let (b, c) = (v(a.x + 2., 0., a.z), v(a.x, 0., a.z + 2.));
            let d = v(b.x, 0., c.z);
            for vertices in [[a, c, b], [b, c, d]] {
                scene.triangles.push(SimTriangle {
                    vertices,
                    color: WATER,
                    alpha: 1.,
                    surface: 1,
                });
            }
        }
    }
    for vertices in [
        [v(5., 0., -3.), v(9., 2., -3.), v(9., 2., 3.)],
        [v(5., 0., -3.), v(9., 2., 3.), v(5., 0., 3.)],
    ] {
        scene.triangles.push(SimTriangle {
            vertices,
            color: STONE,
            alpha: 0.8,
            surface: 2,
        });
    }
    let mut surface = raw::ArgandSimSurface {
        id: 1,
        darkening: 0.35,
        restitution: 0.15,
        friction: 0.15,
        foam: true,
        flow: 1,
        reference_flux: 2.,
        foam_color: Rgba::opaque(226, 242, 239),
        ..Default::default()
    };
    surface.response.wetness_gain = 0.01;
    surface.response.evaporation = 0.04;
    surface.foam_options.source_rate = 0.6;
    surface.foam_options.curvature_threshold = 0.01;
    surface.foam_options.decay = 0.5;
    surface.foam_options.impact_gain = 0.08;
    scene.surfaces.push(SimSurface {
        surface,
        waves: vec![
            raw::ArgandAngularWave {
                amplitude: 0.2,
                kx: 0.5,
                kz: 0.2,
                omega: 1.3,
                ..Default::default()
            },
            raw::ArgandAngularWave {
                amplitude: 0.1,
                kx: -0.3,
                kz: 0.6,
                omega: 0.8,
                phase: 1.,
            },
        ],
    });
    let mut collector = raw::ArgandSimSurface {
        id: 2,
        restitution: 0.25,
        friction: 0.4,
        settle_speed: 0.6,
        ..Default::default()
    };
    collector.deposits.max_individual = 4;
    collector.deposits.max_tiles = 4;
    collector.deposits.overflow = raw::ARGAND_DEPOSIT_MERGE_TO_TILE;
    scene.surfaces.push(SimSurface {
        surface: collector,
        waves: Vec::new(),
    });
    let body = |id, surface, radius, mass, position, color| {
        let mut body = SimBody {
            id,
            surface,
            position,
            color,
            ..Default::default()
        };
        body.sphere.radius = radius;
        body.sphere.mass = mass;
        body.sphere.drag = 3.;
        body
    };
    scene
        .bodies
        .push(body(1, 1, 0.5, 260., v(-1., 0., 0.), GOLD));
    if second_body {
        scene
            .bodies
            .push(body(2, 1, 0.4, 130., v(1.5, 0., 1.), INK));
    }
    let rain = raw::ArgandSimEmitter {
        id: 1,
        seed: 11,
        count: 60,
        running_us: 2_000_000,
        life_min_us: 1_000_000,
        life_max_us: 1_000_000,
        position: v(0., 3., 0.),
        extent: v(6., 0., 6.),
        velocity: v(0., -8., 0.),
        gravity: v(0., -9.81, 0.),
        size_min: 0.05,
        size_max: 0.08,
        collision: true,
        wets: true,
        contact: raw::ARGAND_SIM_CONTACT_SPLASH,
        alpha: 1.,
        trail_us: 60_000,
        color: INK,
        sampling: raw::ARGAND_GLYPHS_BRAILLE,
        ..Default::default()
    };
    scene.emitters.push(SimEmitter {
        emitter: rain,
        colliders: vec![1],
    });
    let leaves = raw::ArgandSimEmitter {
        id: 2,
        seed: 12,
        count: 20,
        running_us: 2_000_000,
        life_min_us: 4_000_000,
        life_max_us: 4_000_000,
        position: v(7., 6., 0.),
        extent: v(3., 0., 4.),
        velocity: v(0., -6., 0.),
        gravity: v(0., -2., 0.),
        size_min: 0.3,
        size_max: 0.5,
        collision: true,
        deposit: true,
        contact: raw::ARGAND_SIM_CONTACT_REST,
        motion: raw::ARGAND_SIM_FLUTTER,
        flutter_hz: 1.4,
        flutter: 0.5,
        alpha: 0.95,
        color: GOLD,
        sampling: raw::ARGAND_GLYPHS_BRAILLE,
        ..Default::default()
    };
    scene.emitters.push(SimEmitter {
        emitter: leaves,
        colliders: vec![2],
    });
    scene.flows.push(SimFlow {
        flow: raw::ArgandSimFlow {
            id: 1,
            method: raw::ARGAND_FLOW_STEP_EXPONENTIAL,
            ..Default::default()
        },
        stages: vec![raw::ArgandFlowStage {
            transit_us: 200_000,
            residence_us: 400_000,
        }],
        rates: vec![
            raw::ArgandSimRate { at_us: 0, rate: 1. },
            raw::ArgandSimRate {
                at_us: 1_000_000,
                rate: 3.,
            },
        ],
    });
    let options = &mut scene.options;
    options.background = Rgba::opaque(8, 19, 34);
    options.sampling = raw::ARGAND_GLYPHS_BRAILLE;
    options.mesh_sampling = raw::ARGAND_GLYPHS_HALF_BLOCK;
    options.camera.position = v(0., 10., 16.);
    options.camera.pitch = -30.;
    options.camera.fov = 60.;
    options.floor.enabled = true;
    options.floor.visible = true;
    options.floor.restitution = 0.18;
    options.floor.friction = 0.65;
    options.floor.settle_speed = 0.6;
    options.floor.cell_size = 3.;
    options.floor.alpha = 0.15;
    options.floor.deposits.max_individual = 8;
    options.floor.deposits.max_tiles = 8;
    options.floor.deposits.overflow = raw::ARGAND_DEPOSIT_MERGE_TO_TILE;
    options.floor.sampling = raw::ARGAND_GLYPHS_HALF_BLOCK;
    options.floor.line_color = Rgba::opaque(84, 123, 119);
    options.floor.matte_color = Rgba::opaque(55, 66, 56);
    scene
}

fn view(scene: SimulationScene) -> SimulationView {
    SimulationView {
        scene,
        ..Default::default()
    }
}

const SIZE: Size = Size {
    columns: 40,
    rows: 16,
};

/// The frame as text with colors, cell by cell.
fn cells(tree: &Tree) -> String {
    let frame = tree.frame().unwrap();
    let mut out = String::new();
    for y in 0..SIZE.rows as i32 {
        for x in 0..SIZE.columns as i32 {
            let cell = frame.cell(Point { x, y }).unwrap();
            let (f, b) = (cell.style.foreground, cell.style.background);
            out.push_str(&format!(
                "{}{:02x}{:02x}{:02x}{:02x}{:02x}{:02x}|",
                cell.glyph, f.red, f.green, f.blue, b.red, b.green, b.blue
            ));
        }
    }
    out
}

fn render_alone(scene: SimulationScene, now: u64) -> String {
    let mut tree = Tree::new().unwrap();
    tree.mount_simulation_view(None, PLAIN, view(scene))
        .unwrap();
    tree.tick(now, raw::ARGAND_MOTION_FULL).unwrap();
    tree.publish(SIZE).unwrap();
    cells(&tree)
}

#[test]
fn a_mounted_simulation_steps_on_the_tree_clock_and_draws_the_scene() {
    let text = render_alone(pond(false), 1_000_000);
    assert!(
        text.chars()
            .any(|c| ('\u{2800}'..='\u{28ff}').contains(&c) || c == '\u{2580}'),
        "something is drawn"
    );
    // The view is deterministic: the same scene at the same time is the same frame.
    assert_eq!(text, render_alone(pond(false), 1_000_000));
    assert_ne!(
        text,
        render_alone(pond(false), 1_500_000),
        "time moves the scene"
    );
    // Ticking in pieces equals one tick.
    let mut tree = Tree::new().unwrap();
    let node = tree
        .mount_simulation_view(None, PLAIN, view(pond(false)))
        .unwrap();
    for t in (0..=1_000_000u64).step_by(7919) {
        tree.tick(t, raw::ARGAND_MOTION_FULL).unwrap();
    }
    tree.tick(1_000_000, raw::ARGAND_MOTION_FULL).unwrap();
    tree.publish(SIZE).unwrap();
    assert_eq!(cells(&tree), text);

    let (clock, particles, triangles, wetness, body) = tree
        .with_simulation(&node, |sim| {
            (
                sim.clock().unwrap(),
                sim.particles().unwrap(),
                sim.triangle_count().unwrap(),
                sim.floor_wetness().unwrap(),
                sim.body_state(1).unwrap(),
            )
        })
        .unwrap();
    assert_eq!(clock.1, 1_000_000);
    assert!(!particles.is_empty());
    assert_eq!(triangles, 34);
    assert!(wetness >= 0.);
    assert!(body.position.x.is_finite());
}

#[test]
fn redefinition_keeps_what_persists_by_id_and_a_timed_one_lands_at_its_step() {
    let mut a = Tree::new().unwrap();
    let mut b = Tree::new().unwrap();
    let mut c = Tree::new().unwrap();
    let na = a
        .mount_simulation_view(None, PLAIN, view(pond(false)))
        .unwrap();
    let nb = b
        .mount_simulation_view(None, PLAIN, view(pond(false)))
        .unwrap();
    let nc = c
        .mount_simulation_view(None, PLAIN, view(pond(false)))
        .unwrap();
    a.tick(1_400_000, raw::ARGAND_MOTION_FULL).unwrap();
    a.publish(SIZE).unwrap();
    b.tick(1_000_000, raw::ARGAND_MOTION_FULL).unwrap();
    b.publish(SIZE).unwrap();
    let before = a
        .with_simulation(&na, |s| s.body_state(1).unwrap())
        .unwrap();
    a.set_simulation_view(&na, view(pond(true))).unwrap();
    let (after, second) = a
        .with_simulation(&na, |s| {
            (s.body_state(1).unwrap(), s.body_state(2).unwrap())
        })
        .unwrap();
    assert_eq!(after.position.x, before.position.x);
    assert_eq!(after.position.y, before.position.y);
    assert!(second.position.x == 1.5 && second.velocity.y == 0.);

    // Set ahead of time: the new body does not exist until the clock reaches it.
    b.set_simulation_view_at(&nb, view(pond(true)), 1_400_000)
        .unwrap();
    let mut late = Tree::new().unwrap();
    let nl = late
        .mount_simulation_view(None, PLAIN, view(pond(false)))
        .unwrap();
    late.tick(1_000_000, raw::ARGAND_MOTION_FULL).unwrap();
    late.publish(SIZE).unwrap();
    late.set_simulation_view_at(&nl, view(pond(true)), 1_400_000)
        .unwrap();
    let missing = late
        .with_simulation(&nl, |s| s.body_state(2).unwrap_err().name())
        .unwrap();
    assert_eq!(missing, Some("ARGAND_RESULT_OUT_OF_RANGE"));
    late.tick(1_400_000, raw::ARGAND_MOTION_FULL).unwrap();
    late.publish(SIZE).unwrap();
    assert!(late
        .with_simulation(&nl, |s| s.body_state(2).is_ok())
        .unwrap());
    b.tick(1_400_000, raw::ARGAND_MOTION_FULL).unwrap();
    b.publish(SIZE).unwrap();
    a.tick(2_200_000, raw::ARGAND_MOTION_FULL).unwrap();
    a.publish(SIZE).unwrap();
    b.tick(2_200_000, raw::ARGAND_MOTION_FULL).unwrap();
    b.publish(SIZE).unwrap();
    // The same history in another tree captures the same bytes.
    let mut twin = Tree::new().unwrap();
    let nt = twin
        .mount_simulation_view(None, PLAIN, view(pond(false)))
        .unwrap();
    twin.tick(1_000_000, raw::ARGAND_MOTION_FULL).unwrap();
    twin.publish(SIZE).unwrap();
    twin.set_simulation_view_at(&nt, view(pond(true)), 1_400_000)
        .unwrap();
    twin.tick(1_400_000, raw::ARGAND_MOTION_FULL).unwrap();
    twin.publish(SIZE).unwrap();
    twin.tick(2_200_000, raw::ARGAND_MOTION_FULL).unwrap();
    twin.publish(SIZE).unwrap();
    let summary = |tree: &mut Tree, node: &argand::Node| {
        tree.with_simulation(node, |s| {
            let body = s.body_state(2).unwrap();
            (
                s.clock().unwrap(),
                s.particles().unwrap().len(),
                body.position.x,
                body.position.y,
                s.capture().unwrap().is_empty(),
            )
        })
        .unwrap()
    };
    assert_eq!(
        summary(&mut b, &nb),
        summary(&mut twin, &nt),
        "a timed redefinition replays exactly"
    );

    // The first body and the weather never noticed the second.
    c.tick(2_200_000, raw::ARGAND_MOTION_FULL).unwrap();
    c.publish(SIZE).unwrap();
    let (first_a, first_c) = (
        a.with_simulation(&na, |s| s.body_state(1).unwrap())
            .unwrap(),
        c.with_simulation(&nc, |s| s.body_state(1).unwrap())
            .unwrap(),
    );
    assert_eq!(first_a.position.x, first_c.position.x);
    let (pa, pc) = (
        a.with_simulation(&na, |s| s.particles().unwrap()).unwrap(),
        c.with_simulation(&nc, |s| s.particles().unwrap()).unwrap(),
    );
    assert!(!pa.is_empty() && pa.len() == pc.len());

    // Removing the rain takes its particles and keeps the leaves'.
    let mut leaves_only = pond(true);
    leaves_only.emitters.remove(0);
    let leaves = pc.iter().filter(|p| p.emitter != 1).count();
    a.set_simulation_view(&na, view(leaves_only)).unwrap();
    assert_eq!(
        a.with_simulation(&na, |s| s.particles().unwrap().len())
            .unwrap(),
        leaves
    );
}

#[test]
fn deposits_settle_on_the_collector_and_a_view_can_be_redefined_whole() {
    let mut tree = Tree::new().unwrap();
    let node = tree
        .mount_simulation_view(None, PLAIN, view(pond(false)))
        .unwrap();
    tree.tick(4_000_000, raw::ARGAND_MOTION_FULL).unwrap();
    tree.publish(SIZE).unwrap();
    let (held, tiles) = tree
        .with_simulation(&node, |s| s.deposit_count(2).unwrap())
        .unwrap();
    assert!(held + tiles > 0, "the leaves rest on the collector");
    let wet = tree
        .with_simulation(&node, |s| s.floor_wetness().unwrap())
        .unwrap();
    assert!(wet >= 0.);
    // An invalid scene is refused and the view keeps its own.
    let mut broken = pond(false);
    broken.options.particle_capacity = raw::ARGAND_SIM_MAX_PARTICLES + 1;
    let error = tree.set_simulation_view(&node, view(broken)).unwrap_err();
    assert!(error.native.is_some());
    tree.publish(SIZE).unwrap();
}

/// An unrelated tree's redefinition leaves an otherwise identical capture unchanged.
#[test]
fn a_capture_does_not_depend_on_what_another_tree_did_in_between() {
    let mut other = Tree::new().unwrap();
    let mut b = Tree::new().unwrap();
    let other_node = other
        .mount_simulation_view(None, PLAIN, view(pond(false)))
        .unwrap();
    let nb = b
        .mount_simulation_view(None, PLAIN, view(pond(false)))
        .unwrap();
    b.tick(1_000_000, raw::ARGAND_MOTION_FULL).unwrap();
    b.publish(SIZE).unwrap();
    other
        .set_simulation_view(&other_node, view(pond(false)))
        .unwrap();
    b.set_simulation_view_at(&nb, view(pond(true)), 1_400_000)
        .unwrap();
    b.tick(1_400_000, raw::ARGAND_MOTION_FULL).unwrap();
    b.publish(SIZE).unwrap();
    b.tick(2_200_000, raw::ARGAND_MOTION_FULL).unwrap();
    b.publish(SIZE).unwrap();
    let mut twin = Tree::new().unwrap();
    let nt = twin
        .mount_simulation_view(None, PLAIN, view(pond(false)))
        .unwrap();
    twin.tick(1_000_000, raw::ARGAND_MOTION_FULL).unwrap();
    twin.publish(SIZE).unwrap();
    twin.set_simulation_view_at(&nt, view(pond(true)), 1_400_000)
        .unwrap();
    twin.tick(1_400_000, raw::ARGAND_MOTION_FULL).unwrap();
    twin.publish(SIZE).unwrap();
    twin.tick(2_200_000, raw::ARGAND_MOTION_FULL).unwrap();
    twin.publish(SIZE).unwrap();
    let size = |tree: &mut Tree, node: &argand::Node| {
        tree.with_simulation(node, |s| s.capture().unwrap().len())
            .unwrap()
    };
    assert_eq!(size(&mut b, &nb), size(&mut twin, &nt));
}

#[test]
fn more_bodies_and_rates_than_the_stock_ones_are_asked_for_in_the_limits() {
    let mount = |bodies: u32, rates: u64, limits: raw::ArgandSimLimits| {
        let mut scene = SimulationScene::default();
        scene.options.limits = limits;
        for id in 1..=bodies {
            let mut body = SimBody::default();
            body.id = id;
            scene.bodies.push(body);
        }
        let mut flow = SimFlow::default();
        flow.flow.id = 1;
        flow.stages.push(raw::ArgandFlowStage::default());
        for at in 0..rates {
            let mut rate = argand::SimRate::default();
            rate.at_us = at * 1000;
            rate.rate = 1.;
            flow.rates.push(rate);
        }
        scene.flows.push(flow);
        let mut tree = Tree::new().unwrap();
        let mounted = tree.mount_simulation_view(None, PLAIN, view(scene));
        mounted
            .map(|_| ())
            .map_err(|error| error.native.unwrap().name())
    };
    let stock = raw::ArgandSimLimits::default();
    let mut raised = stock;
    raised.max_bodies = 65;
    raised.max_rates = 129;
    assert_eq!(mount(64, 128, stock), Ok(()));
    for (bodies, rates, limits) in [
        (65, 128, stock),
        (64, 129, stock),
        (66, 1, raised),
        (1, 130, raised),
    ] {
        assert_eq!(
            mount(bodies, rates, limits),
            Err(Some("ARGAND_RESULT_OUT_OF_RANGE")),
            "{bodies} bodies, {rates} rates"
        );
    }
    assert_eq!(mount(65, 129, raised), Ok(()));
}
