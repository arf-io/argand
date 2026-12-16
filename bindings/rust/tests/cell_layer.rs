//! Cell layers: mixing painters, composite, frames and shades, after
//! `tests/consumer/cell_layer.c`.

use argand::raw;
use argand::{
    CellCompositeOptions, CellLayer, LayerCell, MixRules, OffscreenFrame, Point, Rgba, ShadeCell,
    Size,
};

fn rgb(value: u32) -> Rgba {
    Rgba::opaque((value >> 16) as u8, (value >> 8) as u8, value as u8)
}

fn packed(color: Rgba) -> u32 {
    u32::from(color.red) << 16 | u32::from(color.green) << 8 | u32::from(color.blue)
}

fn at(x: i32, y: i32) -> Point {
    Point { x, y }
}

fn get(layer: &CellLayer, x: i32, y: i32) -> LayerCell {
    layer.get(at(x, y)).unwrap()
}

#[test]
fn glyphs_dots_lines_and_tints_mix_into_cells() {
    let mut layer = CellLayer::new(Size {
        columns: 6,
        rows: 3,
    })
    .unwrap();
    let rules = MixRules::default();
    layer
        .fill(LayerCell {
            scalar: 32,
            foreground: rgb(0x111111),
            background: rgb(0x101010),
        })
        .unwrap();
    // A glyph over a half block keeps the flattened color as background.
    layer
        .set(
            at(1, 1),
            LayerCell {
                scalar: 0x2580,
                foreground: rgb(0x204060),
                background: rgb(0),
            },
        )
        .unwrap();
    layer
        .glyph(at(1, 1), '*', rgb(0xffffff), 0.5, rules)
        .unwrap();
    let cell = get(&layer, 1, 1);
    assert_eq!(cell.scalar, '*' as u32);
    assert_eq!(packed(cell.background), 0x102030);
    assert_eq!(packed(cell.foreground), 0x889098);
    layer
        .glyph(at(-1, 9), '*', rgb(0xffffff), 1., rules)
        .unwrap();

    // Dots accumulate bits; the last dot sets the ink.
    layer.dot(at(0, 0), rgb(0xff0000), 1., rules).unwrap();
    layer.dot(at(1, 3), rgb(0x0000ff), 1., rules).unwrap();
    let cell = get(&layer, 0, 0);
    assert_eq!(cell.scalar, 0x2881);
    assert_eq!(
        (packed(cell.foreground), packed(cell.background)),
        (0x0000ff, 0x101010)
    );

    // A horizontal line along sample row 4 lights every sample of row 1's top.
    layer
        .line((0., 1.), (5.5, 1.), rgb(0x00ff00), 1., rules)
        .unwrap();
    for x in 2..6 {
        assert_eq!(get(&layer, x, 1).scalar, 0x2809);
    }
    layer
        .line((-9., -9.), (-5., -1.), rgb(0x00ff00), 1., rules)
        .unwrap();
    layer
        .line((-2., 2.25), (20., 2.25), rgb(0x00ff00), 1., rules)
        .unwrap();
    assert!(get(&layer, 0, 2).scalar == 0x2812 && get(&layer, 5, 2).scalar == 0x2812);
    layer
        .tint(at(4, 0), rgb(0xffffff), 1., false, rules)
        .unwrap();
    assert_eq!(packed(get(&layer, 4, 0).background), 0xffffff);
    assert_eq!(
        layer
            .line((0., 0.), (f64::NAN, 1.), rgb(0), 1., rules)
            .unwrap_err()
            .name(),
        Some("ARGAND_RESULT_INVALID_ARGUMENT")
    );
}

#[test]
fn composites_place_cells_and_frames_round_trip() {
    let rules = MixRules::default();
    let mut layer = CellLayer::new(Size {
        columns: 6,
        rows: 3,
    })
    .unwrap();
    let mut tile = CellLayer::new(Size {
        columns: 3,
        rows: 1,
    })
    .unwrap();
    tile.tint(at(0, 0), rgb(0x646464), 1., false, rules)
        .unwrap();
    tile.glyph(at(2, 0), '+', rgb(0xc8c8c8), 1., rules).unwrap();
    layer
        .fill(LayerCell {
            scalar: 32,
            foreground: rgb(0),
            background: rgb(0),
        })
        .unwrap();
    let mut options = CellCompositeOptions::stock();
    options.origin_x = 2.6;
    options.origin_y = 0.2;
    options.pivot = at(1, 0);
    options.background_weight = 0.5;
    layer.composite(&tile, options, None).unwrap();
    assert_eq!(packed(get(&layer, 2, 0).background), 0x323232);
    assert_eq!(get(&layer, 3, 0).scalar, 32);
    let cell = get(&layer, 4, 0);
    assert!(
        cell.scalar == '+' as u32
            && packed(cell.foreground) == 0xc8c8c8
            && packed(cell.background) == 0
    );

    // A placement closure moves each source cell down a row, or skips it.
    let mut other = CellLayer::new(Size {
        columns: 6,
        rows: 3,
    })
    .unwrap();
    let mut seen = Vec::new();
    let mut place = |source: Point| {
        seen.push(source);
        (source.x != 0).then_some(Point {
            x: source.x,
            y: source.y + 1,
        })
    };
    other
        .composite(&tile, CellCompositeOptions::stock(), Some(&mut place))
        .unwrap();
    assert!(!seen.is_empty());
    assert_eq!(get(&other, 2, 1).scalar, '+' as u32);

    // Frames round-trip scalars and colors.
    let mut frame = OffscreenFrame::new(Size {
        columns: 6,
        rows: 3,
    })
    .unwrap();
    layer.write_frame(&mut frame.view()).unwrap();
    let mut copy = CellLayer::new(Size {
        columns: 6,
        rows: 3,
    })
    .unwrap();
    copy.read_frame(&frame.frame()).unwrap();
    for y in 0..3 {
        for x in 0..6 {
            let (a, b) = (get(&layer, x, y), get(&copy, x, y));
            assert_eq!(a.scalar, b.scalar);
            assert_eq!(packed(a.foreground), packed(b.foreground));
            assert_eq!(packed(a.background), packed(b.background));
        }
    }
}

#[test]
fn a_panicking_placement_resumes_after_the_call() {
    let mut layer = CellLayer::new(Size {
        columns: 2,
        rows: 1,
    })
    .unwrap();
    let mut tile = CellLayer::new(Size {
        columns: 1,
        rows: 1,
    })
    .unwrap();
    tile.tint(at(0, 0), rgb(0x646464), 1., false, MixRules::default())
        .unwrap();
    let mut place = |_: Point| -> Option<Point> { panic!("placement") };
    let unwound = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
        let _ = layer.composite(&tile, CellCompositeOptions::stock(), Some(&mut place));
    }));
    assert_eq!(
        unwound.unwrap_err().downcast_ref::<&str>(),
        Some(&"placement")
    );
}

#[test]
fn a_layer_shade_replaces_tints_and_stamps_each_cell() {
    let mut layer = CellLayer::new(Size {
        columns: 4,
        rows: 3,
    })
    .unwrap();
    layer
        .fill(LayerCell {
            scalar: 32,
            foreground: rgb(0x111111),
            background: rgb(0x222222),
        })
        .unwrap();
    let rules = MixRules {
        rounding: raw::ARGAND_MIX_ROUND_WEIGHTED,
        flatten: raw::ARGAND_FLATTEN_HALF_BLOCKS,
        ..Default::default()
    };
    let mut calls = 0;
    layer
        .shade(
            raw::ArgandCellRect {
                origin: at(0, 0),
                size: Size {
                    columns: 4,
                    rows: 3,
                },
            },
            5,
            raw::ARGAND_MOTION_FULL,
            rules,
            |sample: &argand::ShadeSample, out: &mut ShadeCell| {
                calls += 1;
                assert_eq!(sample.now, 5);
                assert_eq!((sample.below.columns, sample.below.glyph.len()), (1, 1));
                assert_eq!(sample.rules.rounding, raw::ARGAND_MIX_ROUND_WEIGHTED);
                if sample.cell.x == 0 {
                    *out = ShadeCell {
                        glyph: "#".into(),
                        columns: 1,
                        style: argand::CellStyle {
                            foreground: rgb(0x010203),
                            background: rgb(0x040506),
                        },
                    };
                }
                if sample.cell.x == 3 {
                    *out = out.tint(rgb(0xffffff), 1., false, Some(&sample.rules));
                }
                Ok(sample.cell.y != 2 || sample.cell.x != 1)
            },
        )
        .unwrap();
    assert_eq!(calls, 12);
    assert_eq!(get(&layer, 0, 0).scalar, '#' as u32);
    assert_eq!(packed(get(&layer, 0, 0).background), 0x040506);
    assert_eq!(packed(get(&layer, 3, 1).background), 0xffffff);
    assert_eq!(get(&layer, 1, 2).scalar, 32);
}

#[test]
fn mix_rules_own_their_closures_and_a_panic_is_recorded_for_the_caller() {
    use argand::{flatten_glyph, mix_rgba, GlyphInk, MixRulesHandle};
    let classified = std::rc::Rc::new(std::cell::RefCell::new(Vec::new()));
    let seen = classified.clone();
    let rules = MixRulesHandle::new(
        MixRules::default(),
        Some(Box::new(move |glyph| {
            seen.borrow_mut().push(glyph.to_owned());
            GlyphInk {
                coverage: if glyph == "#" { 0.5 } else { 0. },
                tint: false,
                decorative: false,
            }
        })),
        None,
    );
    let maximum = MixRulesHandle::new(
        MixRules::default(),
        None,
        Some(Box::new(|from, to, _| {
            // Every channel takes the larger of the two, whatever the coverage.
            Rgba::opaque(
                from.red.max(to.red),
                from.green.max(to.green),
                from.blue.max(to.blue),
            )
        })),
    );
    let style = argand::CellStyle {
        foreground: rgb(0x80_80_80),
        background: rgb(0x00_00_00),
    };
    // The classification replaces the flatten rule: a half-covering glyph
    // reads as halfway between ink and background.
    let half = flatten_glyph("#", style, Some(&rules.rules()));
    assert!((i32::from(half.red) - 64).abs() <= 1, "{half:?}");
    assert_eq!(flatten_glyph("-", style, Some(&rules.rules())), rgb(0));
    assert_eq!(classified.borrow().as_slice(), ["#", "-"]);
    // The mix closure replaces the rounding.
    assert_eq!(
        mix_rgba(
            rgb(0x10_20_30),
            rgb(0x30_10_20),
            0.5,
            Some(&maximum.rules())
        ),
        rgb(0x30_20_30)
    );
    // A layer painter under the closure rules uses them too.
    let mut layer = CellLayer::new(Size {
        columns: 1,
        rows: 1,
    })
    .unwrap();
    layer
        .set(
            at(0, 0),
            LayerCell {
                scalar: '#' as u32,
                foreground: rgb(0x80_80_80),
                background: rgb(0),
            },
        )
        .unwrap();
    layer
        .tint(at(0, 0), rgb(0x00_00_40), 1., true, rules.rules())
        .unwrap();
    assert!(!classified.borrow().is_empty());
    assert_eq!(get(&layer, 0, 0).background.blue, 0x40);

    // A panic cannot cross the boundary: the stock result is used and the
    // panic waits for the caller.
    let panicking = MixRulesHandle::new(
        MixRules::default(),
        Some(Box::new(|_| panic!("classify"))),
        None,
    );
    assert_eq!(flatten_glyph("#", style, Some(&panicking.rules())), rgb(0));
    let payload = panicking.take_panic().expect("the panic was recorded");
    assert_eq!(payload.downcast_ref::<&str>(), Some(&"classify"));
    assert!(panicking.take_panic().is_none());

    // A mounted component keeps the handle with its node.
    let art = argand::CellArt::from_words(
        &[0x41, 0xffffff, 0x000000],
        Size {
            columns: 1,
            rows: 1,
        },
    )
    .unwrap();
    let mut tree = argand::Tree::new().unwrap();
    let node = tree
        .mount_cell_art_with_rules(None, common_display(), &art, 0.5, &rules)
        .unwrap();
    drop(rules);
    tree.publish(Size {
        columns: 1,
        rows: 1,
    })
    .unwrap();
    tree.remove(&node).unwrap();
}

fn common_display() -> argand::MountOptions {
    argand::MountOptions {
        enabled: true,
        focusable: false,
        hit_testable: false,
    }
}
