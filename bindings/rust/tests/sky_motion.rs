//! A sky that moves by itself, after `tests/consumer/sky_motion.c`: twinkle
//! levels, the stock star look as data, stock twinkling cells, a view that
//! flies its plan, drift, a mounted backdrop that repaints itself and a scene
//! document.

use argand::raw;
use argand::{twinkle_level, CellStars, Rgba, Twinkle};

fn near(a: f64, b: f64) -> bool {
    (a - b).abs() < 1e-9
}

fn twinkle(
    shape: raw::ArgandTwinkleShape,
    period_us: u64,
    range_us: u64,
    floor: f64,
    peak: f64,
) -> Twinkle {
    Twinkle {
        period_range_us: range_us,
        ..Twinkle::new(shape, period_us, floor, peak)
    }
}

#[test]
fn twinkle_levels_at_known_points() {
    assert_eq!(twinkle_level(None, 5, 0.3, 0.3), (1., 0.));
    let none = Twinkle::new(raw::ARGAND_TWINKLE_NONE, 1_000_000, 0.2, 0.);
    assert!(none.valid() && none.level(250_000, 0., 0.).0 == 1.);
    let steady = Twinkle::new(raw::ARGAND_TWINKLE_SINE, 0, 0.2, 0.);
    assert_eq!(steady.level(250_000, 0., 0.).0, 1.);

    let sine = Twinkle::new(raw::ARGAND_TWINKLE_SINE, 1_000_000, 0.66, 1.);
    let (level, rise) = sine.level(250_000, 0., 0.);
    assert!(near(level, 1.) && near(rise, 1.));
    let (level, rise) = sine.level(750_000, 0., 0.);
    assert!(near(level, 0.66) && near(rise, 0.));
    assert!(near(sine.level(0, 0., 0.).0, 0.83));
    assert!(near(sine.level(0, 0.25, 0.).0, 1.));
    assert!(near(sine.level(1_250_000, 0., 0.).0, 1.));

    let pulse = Twinkle::new(raw::ARGAND_TWINKLE_PULSE, 2_000_000, 0., 0.7);
    assert!(near(pulse.level(1_000_000, 0., 0.).0, 0.7) && pulse.level(0, 0., 0.).0 == 0.);
    let quarter = (std::f64::consts::PI / 4.).sin().powi(8);
    assert!(near(pulse.level(500_000, 0., 0.).0, 0.7 * quarter));
    let soft = Twinkle {
        exponent: 1.,
        ..pulse
    };
    assert!(soft.level(500_000, 0., 0.).0 > pulse.level(500_000, 0., 0.).0);

    let envelope = Twinkle {
        duty: 0.5,
        attack: 0.35,
        ..Twinkle::new(raw::ARGAND_TWINKLE_ENVELOPE, 1_000_000, 0.025, 1.)
    };
    assert!(near(envelope.level(600_000, 0., 0.).0, 0.025));
    let (level, rise) = envelope.level(175_000, 0., 0.);
    assert!(near(level, 1.) && near(rise, 1.));
    let (level, rise) = envelope.level(87_500, 0., 0.);
    assert!(near(level, 0.025 + 0.975 * 0.5) && near(rise, 0.5));
    assert!(envelope.level(400_000, 0., 0.).0 < envelope.level(300_000, 0., 0.).0);

    let ranged = twinkle(raw::ARGAND_TWINKLE_SINE, 1_000_000, 1_000_000, 0., 1.);
    assert!(near(ranged.level(375_000, 0., 0.5).0, 1.)); // period 1.5 s
    let bad = [
        Twinkle::new(9, 0, 0., 0.),
        Twinkle::new(raw::ARGAND_TWINKLE_SINE, 0, 1.5, 0.),
        Twinkle::new(raw::ARGAND_TWINKLE_SINE, 0, 0., -1.),
        Twinkle {
            exponent: -2.,
            ..Twinkle::new(raw::ARGAND_TWINKLE_PULSE, 0, 0., 0.)
        },
        Twinkle {
            duty: 2.,
            ..Twinkle::new(raw::ARGAND_TWINKLE_ENVELOPE, 0, 0., 0.)
        },
    ];
    for twinkle in bad {
        assert!(!twinkle.valid() && twinkle.level(1, 0., 0.).0 == 1.);
    }
}

#[test]
fn cell_stars_sample_as_a_pure_function() {
    let stars = CellStars {
        seed: 4,
        density: 0.5,
        glyphs: "*".into(),
        color: Rgba::opaque(255, 255, 255),
        twinkle: Twinkle::new(raw::ARGAND_TWINKLE_SINE, 2_000_000, 0.2, 0.),
        ..Default::default()
    };
    assert!(stars.valid());
    let lit: Vec<_> = (0..40)
        .map(|x| stars.sample(0, x, 0).unwrap())
        .filter(|star| star.visible)
        .collect();
    assert!(lit.len() > 5 && lit.len() < 35);
    assert!(lit
        .iter()
        .all(|star| star.glyph == Some('*') && star.alpha > 0. && star.alpha <= 1.));
    assert_eq!(
        stars.sample(7, 3, 2).unwrap(),
        stars.sample(7, 3, 2).unwrap()
    );
    let invalid = CellStars {
        density: 3.,
        ..Default::default()
    };
    assert!(!invalid.valid() && invalid.sample(0, 0, 0).is_err());
}

#[cfg(feature = "spatial")]
mod sky {
    use super::*;
    use argand::{
        backdrop_animates, render_backdrop, BackdropLayer, BackdropOptions, BackdropView,
        CameraPose, FlightPlan, FlightStep, MountOptions, OffscreenFrame, Point, Scene,
        SceneOptions, Size, StarDrift, StarLayer, StarStyle, Tree, Vec3,
    };

    const SKY: Rgba = Rgba::opaque(4, 6, 14);
    const WARM: [Rgba; 3] = [
        Rgba::opaque(255, 190, 120),
        Rgba::opaque(250, 120, 90),
        Rgba::opaque(255, 235, 170),
    ];
    const W: i32 = 48;
    const H: i32 = 16;
    const SIZE: Size = Size {
        columns: W as u32,
        rows: H as u32,
    };
    const DISPLAY: MountOptions = MountOptions {
        enabled: true,
        focusable: false,
        hit_testable: false,
    };

    /// A cell as (glyph, foreground, background).
    type Shot = Vec<(String, Rgba, Rgba)>;

    fn shot(frame: &argand::Frame<'_>) -> Shot {
        (0..H)
            .flat_map(|y| (0..W).map(move |x| Point { x, y }))
            .map(|at| {
                let cell = frame.cell(at).unwrap();
                (
                    cell.glyph.to_owned(),
                    cell.style.foreground,
                    cell.style.background,
                )
            })
            .collect()
    }

    /// An empty sky cell is a space, or a block in the background's own color.
    fn drawn(cell: &(String, Rgba, Rgba)) -> bool {
        !cell.0.is_empty() && cell.0 != " " && cell.1 != cell.2
    }

    fn compare(a: &Shot, b: &Shot) -> (usize, usize, usize) {
        let (mut glyphs, mut inks, mut stars) = (0, 0, 0);
        for (p, q) in a.iter().zip(b) {
            stars += usize::from(drawn(p));
            if p.0 != q.0 {
                glyphs += 1;
            } else if drawn(p) && p.1 != q.1 {
                inks += 1;
            }
        }
        (glyphs, inks, stars)
    }

    fn same(a: &Shot, b: &Shot) -> bool {
        a.iter()
            .zip(b)
            .all(|(p, q)| p.0 == q.0 && (!drawn(p) || p.1 == q.1))
    }

    fn count(a: &Shot) -> usize {
        a.iter().filter(|cell| drawn(cell)).count()
    }

    fn view(time: u64) -> BackdropView {
        BackdropView {
            size: SIZE,
            time,
            background: SKY,
            camera: CameraPose::default(),
            fov_degrees: 70.,
            near_depth: 0.,
            far_depth: 0.,
        }
    }

    fn lattice(style: StarStyle) -> StarLayer {
        StarLayer {
            style,
            ..StarLayer::lattice(12., 80., 2)
        }
    }

    fn render(options: &BackdropOptions) -> Shot {
        let mut frame = OffscreenFrame::new(SIZE).unwrap();
        render_backdrop(options, &mut frame.view()).unwrap();
        shot(&frame.frame())
    }

    fn stars(layer: StarLayer, time: u64) -> BackdropOptions {
        BackdropOptions::new(vec![BackdropLayer::Stars(layer)], view(time))
    }

    fn refused(options: &BackdropOptions) -> bool {
        let mut frame = OffscreenFrame::new(SIZE).unwrap();
        render_backdrop(options, &mut frame.view())
            .is_err_and(|error| error.name() == Some("ARGAND_RESULT_INVALID_ARGUMENT"))
    }

    fn in_palette(color: Rgba, palette: &[Rgba]) -> bool {
        palette.iter().any(|p| {
            let alpha = (f64::from(color.red) - f64::from(SKY.red))
                / (f64::from(p.red) - f64::from(SKY.red));
            let at = |sky: u8, to: u8, got: u8| {
                (f64::from(sky) + alpha * (f64::from(to) - f64::from(sky)) - f64::from(got)).abs()
                    <= 2.5
            };
            alpha > 0.
                && alpha <= 1.01
                && at(SKY.green, p.green, color.green)
                && at(SKY.blue, p.blue, color.blue)
        })
    }

    #[test]
    fn a_stock_starfield_is_still_without_a_style_and_changes_with_a_twinkle() {
        let still = stars(lattice(StarStyle::default()), 0);
        assert!(!backdrop_animates(&still));
        let still0 = render(&still);
        let still1 = render(&stars(lattice(StarStyle::default()), 3_300_000));
        let (glyphs, inks, drawn_cells) = compare(&still0, &still1);
        assert!(drawn_cells > 20 && glyphs == 0 && inks == 0);

        let lit = StarStyle {
            twinkle: twinkle(raw::ARGAND_TWINKLE_SINE, 4_000_000, 5_000_000, 0.3, 1.),
            ..Default::default()
        };
        assert!(backdrop_animates(&stars(lattice(lit.clone()), 0)));
        let lit0 = render(&stars(lattice(lit.clone()), 0));
        let lit1 = render(&stars(lattice(lit), 1_700_000));
        let (glyphs, inks, drawn_cells) = compare(&lit0, &lit1);
        assert!(glyphs == 0 && inks > drawn_cells / 2);
        for (steady, dimmed) in still0.iter().zip(&lit1) {
            if drawn(steady) {
                assert!(dimmed.1.red <= steady.1.red);
            }
        }

        // The look as data: a glyph and a palette picked by each star's hue.
        let warm = render(&stars(
            lattice(StarStyle {
                palette: WARM.to_vec(),
                glyph: Some('*'),
                ..Default::default()
            }),
            0,
        ));
        for (cell, steady) in warm.iter().zip(&still0) {
            assert_eq!(drawn(cell), drawn(steady));
            if drawn(cell) {
                assert!(cell.0 == "*" && in_palette(cell.1, &WARM), "{cell:?}");
            }
        }
        assert_eq!(count(&warm), count(&still0));

        let blue = render(&stars(
            lattice(StarStyle {
                color: Rgba::opaque(90, 200, 255),
                alpha: 0.5,
                ..Default::default()
            }),
            0,
        ));
        for cell in blue.iter().filter(|cell| drawn(cell)) {
            assert!(cell.1.blue > cell.1.red && u32::from(cell.1.blue) <= 14 + (255 - 14) / 2 + 1);
        }

        let peaks = render(&stars(
            lattice(StarStyle {
                color: Rgba::opaque(40, 40, 255),
                peak: Rgba::opaque(255, 40, 40),
                twinkle: Twinkle::new(raw::ARGAND_TWINKLE_SINE, 1_000_000, 1., 1.),
                ..Default::default()
            }),
            250_000,
        ));
        let reddish = peaks
            .iter()
            .filter(|c| drawn(c) && c.1.red > c.1.blue)
            .count();
        let bluish = peaks
            .iter()
            .filter(|c| drawn(c) && c.1.red <= c.1.blue)
            .count();
        assert!(reddish > 3 && bluish > 3);

        for style in [
            StarStyle {
                alpha: 2.,
                ..Default::default()
            },
            StarStyle {
                glyph: Some('\u{7}'),
                ..Default::default()
            },
            StarStyle {
                twinkle: Twinkle::new(raw::ARGAND_TWINKLE_SINE, 0, 3., 0.),
                ..Default::default()
            },
        ] {
            assert!(refused(&stars(
                StarLayer {
                    style,
                    ..Default::default()
                },
                0
            )));
        }
    }

    #[test]
    fn a_cell_layer_draws_the_stock_cell_stars_it_samples() {
        let sky = CellStars {
            seed: 7,
            density: 0.1,
            glyphs: "\u{2726}+".into(),
            palette: WARM.to_vec(),
            twinkle: twinkle(raw::ARGAND_TWINKLE_PULSE, 2_600_000, 5_800_000, 0., 0.7),
            ..Default::default()
        };
        let options =
            |time| BackdropOptions::new(vec![BackdropLayer::Cells(sky.clone())], view(time));
        assert!(backdrop_animates(&options(1_300_000)));
        let a = render(&options(1_300_000));
        let (mut visible_now, mut placed) = (0, 0);
        for y in 0..H {
            for x in 0..W {
                let star = sky.sample(1_300_000, x, y).unwrap();
                placed += usize::from(
                    (0..45).any(|step| sky.sample(step * 200_000, x, y).unwrap().visible),
                );
                let cell = &a[(y * W + x) as usize];
                if !drawn(cell) {
                    continue;
                }
                assert!(star.visible);
                visible_now += 1;
                assert_eq!(
                    Some(cell.0.as_str()),
                    star.glyph.map(String::from).as_deref()
                );
            }
        }
        assert!(placed > 45 && placed < 115 && visible_now > 0 && visible_now < placed);
        let (glyphs, inks, _) = compare(&a, &render(&options(2_500_000)));
        assert!(glyphs + inks > 0);

        let stock = |time| {
            BackdropOptions::new(vec![BackdropLayer::Cells(CellStars::default())], view(time))
        };
        let (glyphs, inks, drawn_cells) = compare(&render(&stock(0)), &render(&stock(5_000_000)));
        assert!(drawn_cells > 5 && drawn_cells < 60 && glyphs == 0 && inks == 0);
        assert!(!backdrop_animates(&stock(0)));
        let dense = CellStars {
            density: 1.5,
            ..Default::default()
        };
        assert!(refused(&BackdropOptions::new(
            vec![BackdropLayer::Cells(dense)],
            view(0)
        )));
    }

    fn steps() -> [FlightStep; 2] {
        [
            FlightStep {
                kind: raw::ARGAND_FLIGHT_CRUISE,
                duration_us: 2_000_000,
                speed: 12.,
                ..Default::default()
            },
            FlightStep {
                kind: raw::ARGAND_FLIGHT_TURN,
                duration_us: 2_000_000,
                speed: 12.,
                degrees: 60.,
                bank: 20.,
                coordinated: true,
                ..Default::default()
            },
        ]
    }

    #[test]
    fn a_view_flies_its_plan_and_equals_a_render_at_the_computed_pose() {
        let steps = steps();
        let mut plan = FlightPlan::new(raw::ARGAND_FLIGHT_PLAN_STEPS, CameraPose::default());
        plan.steps = &steps;
        let layer = lattice(StarStyle::default());
        let flying = |time, exposure_us, layer: StarLayer| {
            let mut options = stars(layer, time).flying(&plan, 500_000, exposure_us);
            // The given camera is not used: every render samples the plan.
            options.view.camera.position = Vec3 {
                x: 500.,
                y: 500.,
                z: 500.,
            };
            options
        };
        assert!(backdrop_animates(&flying(0, 0, layer.clone())));
        let mut frames = Vec::new();
        for time in [0, 500_000, 1_500_000, 3_400_000, 9_000_000] {
            let flown = render(&flying(time, 0, layer.clone()));
            let mut manual = stars(layer.clone(), time);
            manual.view.camera = plan.pose(time.saturating_sub(500_000), None).unwrap();
            assert!(same(&flown, &render(&manual)), "at {time}");
            frames.push(flown);
        }
        assert!(same(&frames[0], &frames[1])); // before the start the plan holds its origin
        assert!((1..4).all(|i| !same(&frames[i], &frames[i + 1])));

        let no_trail = render(&flying(1_500_000, 400_000, layer.clone()));
        assert!(same(&no_trail, &frames[2]));
        let trail = render(&flying(
            1_500_000,
            400_000,
            lattice(StarStyle {
                trail_alpha: 0.6,
                ..Default::default()
            }),
        ));
        assert!(count(&trail) > count(&no_trail) + 10);

        let broken = FlightPlan::new(9, CameraPose::default());
        assert!(refused(&stars(layer, 0).flying(&broken, 0, 0)));
    }

    #[test]
    fn brighter_stars_take_their_own_glyphs_and_streak_by_their_light() {
        let plain = render(&stars(lattice(StarStyle::default()), 0));
        let graded = render(&stars(
            lattice(StarStyle {
                glyphs: [Some('+'), Some('x'), Some('#')],
                ..Default::default()
            }),
            0,
        ));
        let (glyphs, _, drawn_cells) = compare(&plain, &graded);
        assert!(glyphs > 0 && drawn_cells > 20);
        let streaks = |trail_by_light| {
            render(&stars(
                StarLayer {
                    cull: raw::ARGAND_STARS_CUBE,
                    drift: StarDrift {
                        velocity: Vec3 {
                            x: 0.,
                            y: 0.,
                            z: -30.,
                        },
                        trail_us: 200_000,
                        ..Default::default()
                    },
                    ..lattice(StarStyle {
                        trail_alpha: 0.6,
                        trail_by_light,
                        ..Default::default()
                    })
                },
                2_000_000,
            ))
        };
        let (glyphs, inks, _) = compare(&streaks(false), &streaks(true));
        assert!(glyphs + inks > 0);
    }

    #[test]
    fn stars_drift_under_a_still_camera_and_wrap() {
        let layer = |drift: StarDrift, trail_alpha| StarLayer {
            cull: raw::ARGAND_STARS_CUBE,
            drift,
            ..lattice(StarStyle {
                trail_alpha,
                ..Default::default()
            })
        };
        let still = render(&stars(layer(StarDrift::default(), 0.), 2_000_000));
        let zero = StarDrift {
            trail_us: 200_000,
            ..Default::default()
        };
        assert!(!backdrop_animates(&stars(layer(zero, 0.), 2_000_000)));
        assert!(same(&still, &render(&stars(layer(zero, 0.), 2_000_000))));
        let drift = StarDrift {
            velocity: Vec3 {
                x: 0.,
                y: 0.,
                z: -30.,
            },
            ..zero
        };
        assert!(backdrop_animates(&stars(layer(drift, 0.), 2_000_000)));
        let moved = render(&stars(layer(drift, 0.), 2_000_000));
        let later = render(&stars(layer(drift, 0.), 2_400_000));
        assert!(!same(&still, &moved) && !same(&moved, &later) && count(&moved) > 20);
        let much_later = render(&stars(layer(drift, 0.), 3_600_000_000));
        assert!(count(&much_later) > count(&moved) / 2);
        let streaks = render(&stars(layer(drift, 0.6), 2_000_000));
        assert!(count(&streaks) > count(&moved) + 10);
        let wrap = StarDrift { wrap: -1., ..drift };
        assert!(refused(&stars(layer(wrap, 0.), 2_000_000)));
    }

    #[test]
    fn a_mounted_backdrop_flies_twinkles_and_schedules_its_own_repaint() {
        let steps = steps();
        let mut plan = FlightPlan::new(raw::ARGAND_FLIGHT_PLAN_STEPS, CameraPose::default());
        plan.steps = &steps;
        let layers = vec![
            BackdropLayer::Stars(lattice(StarStyle {
                trail_alpha: 0.5,
                palette: WARM.to_vec(),
                twinkle: Twinkle::new(raw::ARGAND_TWINKLE_SINE, 9_000_000, 0.66, 0.),
                ..Default::default()
            })),
            BackdropLayer::Cells(CellStars {
                density: 0.04,
                glyphs: "+*".into(),
                twinkle: twinkle(raw::ARGAND_TWINKLE_PULSE, 2_600_000, 5_800_000, 0., 0.7),
                ..Default::default()
            }),
        ];
        let options =
            |time| BackdropOptions::new(layers.clone(), view(time)).flying(&plan, 0, 120_000);
        let mut tree = Tree::new().unwrap();
        let node = {
            // The tree alone keeps the palette, the glyphs and the plan's steps.
            let mounted = options(0);
            tree.mount_backdrop(None, DISPLAY, &mounted).unwrap()
        };
        tree.tick(0, raw::ARGAND_MOTION_FULL).unwrap();
        tree.publish(SIZE).unwrap();
        let first = shot(&tree.frame().unwrap());
        assert!(same(&first, &render(&options(0))));
        assert_eq!(tree.next_update(), Some(16_666)); // no cadence: a moving sky asks for 60 fps
        tree.tick(2_000_000, raw::ARGAND_MOTION_FULL).unwrap();
        tree.publish(SIZE).unwrap();
        let later = shot(&tree.frame().unwrap());
        assert!(same(&later, &render(&options(2_000_000))) && !same(&later, &first));
        tree.tick(2_500_000, raw::ARGAND_MOTION_REDUCED).unwrap();
        tree.publish(SIZE).unwrap();
        tree.tick(4_000_000, raw::ARGAND_MOTION_REDUCED).unwrap();
        tree.publish(SIZE).unwrap();
        assert!(same(
            &shot(&tree.frame().unwrap()),
            &render(&options(2_500_000))
        ));
        tree.set_backdrop(&node, &stars(lattice(StarStyle::default()), 0))
            .unwrap();
        tree.tick(5_000_000, raw::ARGAND_MOTION_FULL).unwrap();
        tree.publish(SIZE).unwrap();
        assert_eq!(tree.next_update(), None);
    }

    fn scene(document: &str) -> Scene {
        let mut scene = Scene::new(SceneOptions::default()).unwrap();
        scene.register_stock().unwrap();
        scene.register_spatial().unwrap();
        scene.command(document).unwrap();
        scene
    }

    fn scene_shot(scene: &mut Scene, time: u64) -> Shot {
        scene.advance(time, raw::ARGAND_MOTION_FULL).unwrap();
        shot(&scene.render(SIZE).unwrap())
    }

    #[test]
    fn a_scene_document_flies_and_twinkles_from_fields() {
        let mut flight = scene(
            r##"{"op":"backdrop","id":"sky","layers":[{"kind":"stars","stars":{"source":"lattice","cellSize":12,"radius":80,"perCell":2,
            "style":{"trailAlpha":0.5}}}],
            "view":{"background":"#04060e","fovDegrees":70,"camera":{"flight":{"kind":"cruise","cruiseSpeed":9},"exposureUs":120000}}}"##,
        );
        let a = scene_shot(&mut flight, 0);
        let b = scene_shot(&mut flight, 1_500_000);
        let c = scene_shot(&mut flight, 3_000_000);
        assert!(!same(&a, &b) && !same(&b, &c) && count(&b) > 10);
        let mut cruise = FlightPlan::new(raw::ARGAND_FLIGHT_PLAN_CRUISE, CameraPose::default());
        cruise.plan.cruise_speed = 9.;
        let direct = stars(
            lattice(StarStyle {
                trail_alpha: 0.5,
                ..Default::default()
            }),
            1_500_000,
        )
        .flying(&cruise, 0, 120_000);
        assert!(same(&b, &render(&direct)));

        let mut twinkling = scene(
            r##"{"op":"backdrop","id":"sky","layers":[
            {"kind":"stars","stars":{"source":"lattice","cellSize":12,"radius":80,"perCell":2,"style":{"glyph":"*",
            "palette":["#ffbe78","#fa785a","#ffebaa"],"twinkle":{"shape":"sine","periodUs":4000000,"periodRangeUs":5000000,"floor":0.3}}}},
            {"kind":"cells","cells":{"stars":{"seed":7,"density":0.1,"glyphs":"+.","color":"#9fd8ff",
            "twinkle":{"shape":"pulse","periodUs":2600000,"periodRangeUs":5800000,"peak":0.7}}}}],
            "view":{"background":"#04060e","fovDegrees":70}}"##,
        );
        let a = scene_shot(&mut twinkling, 0);
        let b = scene_shot(&mut twinkling, 1_700_000);
        let (glyphs, inks, drawn_cells) = compare(&a, &b);
        assert!(drawn_cells > 20 && glyphs + inks > drawn_cells / 3);
        assert!(b
            .iter()
            .filter(|cell| drawn(cell))
            .all(|cell| ["*", "+", "."].contains(&cell.0.as_str())));
        assert!(b.iter().filter(|cell| drawn(cell) && cell.0 == "*").count() > 10);

        let mut refused = Scene::new(SceneOptions::default()).unwrap();
        refused.register_stock().unwrap();
        refused.register_spatial().unwrap();
        let error = refused
            .command(r#"{"op":"backdrop","id":"sky","layers":[{"kind":"stars","stars":{"style":{"twinkle":{"shape":"sine","floor":4}}}}]}"#)
            .unwrap_err();
        assert!(error.message.contains("floor"), "{}", error.message);
    }
}
