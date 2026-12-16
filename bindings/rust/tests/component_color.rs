//! Color on ordinary components without a callback, after
//! `tests/consumer/component_color.c`: color effects, a material whose index
//! steps along a label's characters, blend modes on what a stock component
//! writes, and the same as scene material fields.

mod common;

use argand::raw;
use argand::{
    apply_effects, color_effects_valid, parse_color_effect, track_constant, BoxInsets, BoxLayout,
    Channels, ColorEffect, CompositeOptions, Material, Node, PaintContent, PaintHandle,
    PaintSample, PanelOptions, Point, Rgba, Scene, SceneOptions, Size, Tree,
};
use common::*;

const TEAL: Rgba = Rgba::new(40, 180, 160, 200);
const NIGHT: Rgba = Rgba::opaque(20, 30, 60);
const PAPER: Rgba = Rgba::opaque(240, 240, 240);
const ORANGE: Rgba = Rgba::opaque(250, 150, 40);
const INK_COLOR: Rgba = Rgba::opaque(200, 255, 220);
const SIZE: Size = Size {
    columns: 16,
    rows: 3,
};

fn one(kind: raw::ArgandColorEffectKind, amount: f64) -> Rgba {
    apply_effects(TEAL, &[ColorEffect::new(kind, amount)])
}

fn near(a: Rgba, b: Rgba) -> bool {
    a.red.abs_diff(b.red) <= 1 && a.green.abs_diff(b.green) <= 1 && a.blue.abs_diff(b.blue) <= 1
}

fn composite(backdrop: Rgba, source: Rgba, options: &CompositeOptions) -> Rgba {
    let mut out = Rgba::default();
    assert_eq!(
        unsafe { raw::argand_rgba_composite(backdrop, source, options, &mut out) },
        raw::ARGAND_RESULT_OK
    );
    out
}

fn blend(mode: raw::ArgandBlendMode) -> CompositeOptions {
    CompositeOptions {
        blend: mode,
        ..Default::default()
    }
}

#[test]
fn color_effects_have_known_values_apply_in_order_and_validate() {
    assert_eq!(apply_effects(TEAL, &[]), TEAL);
    assert_eq!(
        one(raw::ARGAND_EFFECT_INVERT, 1.),
        Rgba::new(215, 75, 95, 200)
    );
    assert_eq!(one(raw::ARGAND_EFFECT_INVERT, 0.), TEAL);
    assert_eq!(
        one(raw::ARGAND_EFFECT_OPACITY, 0.5),
        Rgba::new(40, 180, 160, 100)
    );
    let gray = one(raw::ARGAND_EFFECT_GRAYSCALE, 1.);
    assert!(gray.red == gray.green && gray.green == gray.blue && gray.red > 40 && gray.red < 180);
    let half = one(raw::ARGAND_EFFECT_GRAYSCALE, 0.5);
    assert!(half.red > 40 && half.green < 180 && half.green > half.red);
    let up = one(raw::ARGAND_EFFECT_EXPOSURE, 1.);
    assert!(up.red > 40 && up.green > 180 && up.blue > 160);
    assert_eq!(one(raw::ARGAND_EFFECT_EXPOSURE, 0.), TEAL);
    assert!(one(raw::ARGAND_EFFECT_EXPOSURE, -1.).green < 180);
    assert_eq!(one(raw::ARGAND_EFFECT_CONTRAST, 1.), TEAL);
    assert_eq!(
        one(raw::ARGAND_EFFECT_CONTRAST, 0.),
        Rgba::new(128, 128, 128, 200)
    );
    assert_eq!(
        one(raw::ARGAND_EFFECT_CONTRAST, 2.),
        Rgba::new(0, 233, 193, 200)
    );
    assert_eq!(one(raw::ARGAND_EFFECT_GAMMA, 1.), TEAL);
    assert!(
        one(raw::ARGAND_EFFECT_GAMMA, 2.).red > 40 && one(raw::ARGAND_EFFECT_GAMMA, 0.5).red < 40
    );
    assert_eq!(
        one(raw::ARGAND_EFFECT_POSTERIZE, 2.),
        Rgba::new(0, 255, 255, 200)
    );
    assert_eq!(
        one(raw::ARGAND_EFFECT_POSTERIZE, 3.),
        Rgba::new(0, 128, 128, 200)
    );
    assert_eq!(
        one(raw::ARGAND_EFFECT_THRESHOLD, 0.2),
        Rgba::new(255, 255, 255, 200)
    );
    assert_eq!(
        one(raw::ARGAND_EFFECT_THRESHOLD, 0.6),
        Rgba::new(0, 0, 0, 200)
    );
    let turned = one(raw::ARGAND_EFFECT_HUE, 180.);
    assert!(turned.red > turned.green && turned.alpha == 200);
    assert!(
        near(one(raw::ARGAND_EFFECT_HUE, 360.), TEAL)
            && near(one(raw::ARGAND_EFFECT_SATURATE, 1.), TEAL)
    );
    let flat = one(raw::ARGAND_EFFECT_SATURATE, 0.);
    assert!(flat.red.abs_diff(flat.green) <= 2 && flat.green.abs_diff(flat.blue) <= 2);
    assert_eq!(
        one(raw::ARGAND_EFFECT_BRIGHTNESS, 0.5),
        Rgba::new(20, 90, 80, 200)
    );
    assert_eq!(
        one(raw::ARGAND_EFFECT_BRIGHTNESS, 4.),
        Rgba::new(160, 255, 255, 200)
    );

    let chain = [
        ColorEffect::new(raw::ARGAND_EFFECT_GRAYSCALE, 1.),
        ColorEffect::new(raw::ARGAND_EFFECT_INVERT, 1.),
        ColorEffect::new(raw::ARGAND_EFFECT_OPACITY, 0.25),
    ];
    let (gray, both) = (
        apply_effects(TEAL, &chain[..1]),
        apply_effects(TEAL, &chain),
    );
    assert!(both.red == 255 - gray.red && both.alpha == 50);
    for bad in [
        ColorEffect::new(raw::ARGAND_EFFECT_INVERT, 2.),
        ColorEffect::new(raw::ARGAND_EFFECT_GAMMA, 0.),
        ColorEffect::new(raw::ARGAND_EFFECT_POSTERIZE, 1.),
        ColorEffect::new(raw::ARGAND_EFFECT_CONTRAST, -1.),
        ColorEffect::new(raw::ARGAND_EFFECT_OPACITY, f64::NAN),
        ColorEffect::new(40, 1.),
    ] {
        assert!(!color_effects_valid(&[bad]) && apply_effects(TEAL, &[bad]) == TEAL);
    }
    assert!(color_effects_valid(&[]));
    assert_eq!(
        parse_color_effect("posterize").unwrap(),
        raw::ARGAND_EFFECT_POSTERIZE
    );
    assert_eq!(
        parse_color_effect("sepia").unwrap_err().name(),
        Some("ARGAND_RESULT_UNSUPPORTED_CAPABILITY")
    );
}

/// A backing panel with the label ARCHWAYS over it, at (2, 1).
struct Stage {
    tree: Tree,
    stack: Node,
    label: Node,
}

fn extent(cells: u32) -> raw::ArgandExtentRange {
    raw::ArgandExtentRange {
        min: cells,
        max: cells,
        bounded: true,
    }
}

fn stage(back: Rgba, ink: Rgba, label_fill: Rgba) -> Stage {
    let mut tree = Tree::new().unwrap();
    let panel = tree
        .mount_panel(
            None,
            DISPLAY,
            PanelOptions {
                fill: back,
                ..Default::default()
            },
        )
        .unwrap();
    let stack = tree
        .mount_box_layout(
            Some(&panel),
            DISPLAY,
            &BoxLayout {
                kind: raw::ARGAND_BOX_LAYOUT_STACK,
                fallback: raw::ArgandBoxItem {
                    columns: extent(16),
                    rows: extent(3),
                    ..Default::default()
                },
                ..Default::default()
            },
        )
        .unwrap();
    let slot = tree
        .mount_box_layout(
            Some(&stack),
            DISPLAY,
            &BoxLayout {
                kind: raw::ARGAND_BOX_LAYOUT_STACK,
                padding: BoxInsets {
                    left: 2,
                    top: 1,
                    ..Default::default()
                },
                fallback: raw::ArgandBoxItem {
                    columns: extent(8),
                    rows: extent(1),
                    ..Default::default()
                },
                ..Default::default()
            },
        )
        .unwrap();
    let label = tree
        .mount_label(
            Some(&slot),
            DISPLAY,
            "ARCHWAYS",
            raw::ArgandLabelStyle {
                width: raw::ArgandWidthPolicy {
                    ambiguous: raw::ARGAND_WIDTH_ONE,
                    emoji: raw::ARGAND_WIDTH_TWO,
                },
                tab_stop: 4,
                color: raw::ArgandCellStyle {
                    foreground: ink,
                    background: label_fill,
                },
                ..Default::default()
            },
        )
        .unwrap();
    Stage { tree, stack, label }
}

impl Stage {
    fn show(&mut self, node: Option<&Node>, material: Option<Material>) {
        if let Some(material) = material {
            let node = node.unwrap_or(&self.label).clone();
            self.tree.set_material(&node, Some(material)).unwrap();
        }
        self.tree.tick(0, raw::ARGAND_MOTION_FULL).unwrap();
        self.tree.publish(SIZE).unwrap();
    }

    fn ink(&self, x: i32, y: i32) -> Rgba {
        style(&self.tree, x, y).foreground
    }

    fn ground(&self, x: i32, y: i32) -> Rgba {
        style(&self.tree, x, y).background
    }
}

/// A hue that turns 30 degrees per index.
fn hue() -> PaintHandle {
    PaintHandle::new(
        PaintContent::Channels(Channels {
            space: raw::ARGAND_COLOR_OKLCH,
            per_index: true,
            hue_step: 30.,
            channel: [
                track_constant(0.75),
                track_constant(0.14),
                track_constant(20.),
                track_constant(0.),
            ],
            ..Default::default()
        }),
        PaintHandle::unit_field(1.),
        1.,
    )
}

fn sample_at(paint: &PaintHandle, x: f64, index: f64) -> Rgba {
    let sample = PaintSample {
        x,
        y: 0.,
        motion: raw::ARGAND_MOTION_FULL,
        ..Default::default()
    };
    paint
        .sample_rgba(
            sample,
            index,
            raw::ARGAND_GAMUT_CLIP,
            raw::ARGAND_QUANTIZE_ENCODED,
        )
        .unwrap()
}

#[test]
fn a_label_ink_steps_along_its_characters_and_a_fill_along_its_cells() {
    let paint = hue();
    let mut s = stage(NIGHT, PAPER, Rgba::default());
    s.show(
        None,
        Some(Material {
            ink: Some(paint.clone()),
            ..Default::default()
        }),
    );
    let flat = s.ink(2, 1);
    assert!((3..10).all(|x| s.ink(x, 1) == flat));
    s.show(
        None,
        Some(Material {
            ink: Some(paint.clone()),
            index_step: 1.,
            ..Default::default()
        }),
    );
    assert_eq!(s.ink(2, 1), flat);
    for x in 2..10 {
        assert_eq!(
            glyph(&s.tree, x, 1),
            &"ARCHWAYS"[(x - 2) as usize..(x - 1) as usize]
        );
        assert_eq!(
            s.ink(x, 1),
            sample_at(&paint, f64::from(x - 2), f64::from(x - 2))
        );
        if x > 2 {
            assert_ne!(s.ink(x, 1), s.ink(x - 1, 1));
        }
    }
    s.show(
        None,
        Some(Material {
            fill: Some(paint.clone()),
            fill_index_step: 2.,
            ..Default::default()
        }),
    );
    assert_eq!(s.ground(5, 1), sample_at(&paint, 3., 6.));
    assert_ne!(s.ground(5, 1), s.ground(6, 1));
}

#[test]
fn blend_modes_composite_a_stock_components_fills_ink_and_fill_paint() {
    let (multiply, screen) = (
        blend(raw::ARGAND_BLEND_MULTIPLY),
        blend(raw::ARGAND_BLEND_SCREEN),
    );
    let mut s = stage(NIGHT, INK_COLOR, ORANGE);
    s.show(None, None);
    assert_eq!((s.ground(4, 1), s.ink(4, 1)), (ORANGE, INK_COLOR));
    s.show(
        None,
        Some(Material {
            fill_composite: Some(multiply),
            ink_composite: Some(screen),
            ..Default::default()
        }),
    );
    let plate = composite(NIGHT, ORANGE, &multiply);
    assert!(s.ground(4, 1) == plate && plate != ORANGE && plate.red < NIGHT.red + 1);
    assert_eq!(s.ink(4, 1), composite(plate, INK_COLOR, &screen));
    assert_eq!(glyph(&s.tree, 4, 1), "C");
    assert_eq!(s.ground(0, 0), NIGHT);
    s.show(
        None,
        Some(Material {
            ink_composite: Some(multiply),
            ..Default::default()
        }),
    );
    assert!(near(s.ground(4, 1), ORANGE) && s.ink(4, 1) == composite(ORANGE, INK_COLOR, &multiply));

    // A blended fill paint equals the composite function's result.
    let mut clear = stage(NIGHT, INK_COLOR, Rgba::default());
    clear.show(
        None,
        Some(Material {
            fill: Some(PaintHandle::solid(Rgba::opaque(255, 128, 128))),
            fill_composite: Some(screen),
            ..Default::default()
        }),
    );
    let expected = composite(NIGHT, Rgba::opaque(255, 128, 128), &screen);
    assert!(clear.ground(4, 1) == expected && expected.blue > NIGHT.blue && expected.blue < 255);

    // A plate screened over text: the text beneath shows through.
    let glass = Rgba::opaque(90, 60, 200);
    let mut under = stage(NIGHT, INK_COLOR, Rgba::default());
    let stack = under.stack.clone();
    let plate = under
        .tree
        .mount_panel(
            Some(&stack),
            DISPLAY,
            PanelOptions {
                fill: glass,
                ..Default::default()
            },
        )
        .unwrap();
    under.show(
        Some(&plate),
        Some(Material {
            fill_composite: Some(screen),
            ..Default::default()
        }),
    );
    let ground = composite(NIGHT, glass, &screen);
    assert!(under.ground(4, 1) == ground && glyph(&under.tree, 4, 1) == "C");
    assert!(
        under.ink(4, 1) == composite(INK_COLOR, glass, &screen) && under.ground(0, 0) == ground
    );

    // Dissolve varies by cell.
    let mut half = stage(NIGHT, INK_COLOR, Rgba::new(250, 150, 40, 128));
    half.show(
        None,
        Some(Material {
            fill_composite: Some(CompositeOptions {
                blend: raw::ARGAND_BLEND_DISSOLVE,
                seed: 5,
                ..Default::default()
            }),
            ..Default::default()
        }),
    );
    let panel = (2..10).filter(|&x| half.ground(x, 1) == NIGHT).count();
    assert!(panel > 0 && panel < 8);
}

#[test]
fn color_effects_apply_to_a_stock_components_ink_and_fills() {
    let gray = vec![ColorEffect::new(raw::ARGAND_EFFECT_GRAYSCALE, 1.)];
    let negative = vec![
        ColorEffect::new(raw::ARGAND_EFFECT_INVERT, 1.),
        ColorEffect::new(raw::ARGAND_EFFECT_BRIGHTNESS, 0.5),
    ];
    let mut s = stage(NIGHT, INK_COLOR, ORANGE);
    s.show(
        None,
        Some(Material {
            ink_effects: gray.clone(),
            fill_effects: negative.clone(),
            ..Default::default()
        }),
    );
    assert_eq!(s.ink(4, 1), apply_effects(INK_COLOR, &gray));
    assert_eq!(s.ground(4, 1), apply_effects(ORANGE, &negative));
    assert_eq!(s.ground(0, 0), NIGHT);
    s.show(
        None,
        Some(Material {
            ink: Some(PaintHandle::solid(Rgba::opaque(255, 0, 0))),
            ink_effects: negative[..1].to_vec(),
            ..Default::default()
        }),
    );
    assert_eq!(s.ink(4, 1), Rgba::opaque(0, 255, 255));
    let label = s.label.clone();
    s.tree
        .set_material(
            &label,
            Some(Material {
                ink_effects: vec![ColorEffect::new(raw::ARGAND_EFFECT_POSTERIZE, 1.)],
                ..Default::default()
            }),
        )
        .unwrap();
    let error = s.tree.publish(SIZE).unwrap_err();
    assert_eq!(
        error.native.and_then(|native| native.name()),
        Some("ARGAND_RESULT_INVALID_ARGUMENT")
    );
}

#[test]
fn a_mix_and_a_composite_together_fail_the_frame() {
    // The typed material has no mix rule; set the composite and the mix on
    // the raw record a mounted hook reads, as C does.
    let mut s = stage(NIGHT, INK_COLOR, ORANGE);
    s.show(None, None);
    let multiply = blend(raw::ARGAND_BLEND_MULTIPLY);
    let mix = raw::ArgandMaterialMix {
        fill_alpha: 0.5,
        ..Default::default()
    };
    let mut record = Box::new(raw::ArgandMaterialHook {
        fill_composite: &multiply,
        mix: &mix,
        ..Default::default()
    });
    let hook = unsafe { raw::argand_material_hook(&mut *record) };
    let label = s.label.clone();
    unsafe {
        s.tree
            .call_native(&label, |tree, id| {
                raw::argand_tree_set_paint_hook(tree, id, &hook)
            })
            .unwrap();
    }
    assert!(s.tree.publish(SIZE).is_err());
    drop(s);
}

#[test]
fn material_fields_in_a_scene_document() {
    let mut scene = Scene::new(SceneOptions::default()).unwrap();
    scene.register_stock().unwrap();
    scene
        .command(
            r##"[{"op":"paint","id":"hue","kind":"channels","channels":{"space":"oklch","perIndex":true,"hueStep":30,
            "channels":[{"initial":0.75,"minimum":0.75,"maximum":0.75},{"initial":0.14,"minimum":0.14,"maximum":0.14},
            {"initial":20,"minimum":20,"maximum":20},{}]}},
            {"op":"material","id":"rainbow","ink":"hue","indexStep":1,"fillComposite":{"blend":"multiply"},
            "inkEffects":[{"kind":"brightness","amount":0.5}]},
            {"op":"panel","id":"back","fill":"#fa9628"},
            {"op":"label","id":"word","parent":"back","text":"ARCHWAYS","foreground":"#ffffff","material":"rainbow"}]"##,
        )
        .unwrap();
    scene.advance(0, raw::ARGAND_MOTION_FULL).unwrap();
    let frame = scene
        .render(Size {
            columns: 12,
            rows: 2,
        })
        .unwrap();
    let mut previous = Rgba::default();
    for x in 0..8 {
        let cell = frame.cell(Point { x, y: 0 }).unwrap();
        assert_eq!(cell.glyph, &"ARCHWAYS"[x as usize..x as usize + 1]);
        let ink = cell.style.foreground;
        assert!(ink != previous && ink.red <= 128 && ink.green <= 128 && ink.blue <= 128);
        previous = ink;
    }
    for (document, field) in [
        (
            r#"{"op":"material","id":"m","mix":{"fillAlpha":0.5},"inkComposite":{"blend":"screen"}}"#,
            "mix",
        ),
        (
            r#"{"op":"material","id":"m","inkEffects":[{"kind":"gamma","amount":0}]}"#,
            "inkEffects",
        ),
        (
            r#"{"op":"material","id":"m","fillEffects":[{"kind":"sepia","amount":1}]}"#,
            "kind",
        ),
    ] {
        let mut scene = Scene::new(SceneOptions::default()).unwrap();
        scene.register_stock().unwrap();
        let error = scene.command(document).unwrap_err();
        assert!(error.message.contains(field), "{}", error.message);
    }
}
