//! The prompt as a material with no closure, after
//! `tests/consumer/prompt_material.c`: a paint for the field behind it, for
//! the selection and for the ink of each character, and stock twinkling stars
//! beneath the text.

mod common;

use argand::raw;
use argand::{
    track_constant, CellStars, Channels, Editor, PaintContent, PaintHandle, PaintSample,
    PaintTrack, Point, PromptOptions, Rgba, Scene, SceneOptions, Size, Tree, Twinkle,
};
use common::*;

const SIZE: Size = Size {
    columns: 24,
    rows: 3,
};

fn channels(lightness: PaintTrack, chroma: f64, hue: f64, hue_step: f64) -> PaintHandle {
    PaintHandle::new(
        PaintContent::Channels(Channels {
            space: raw::ARGAND_COLOR_OKLCH,
            per_index: true,
            hue_step,
            channel: [
                lightness,
                track_constant(chroma),
                track_constant(hue),
                track_constant(0.),
            ],
            ..Default::default()
        }),
        PaintHandle::unit_field(1.),
        1.,
    )
}

/// A hue that turns 40 degrees per index.
fn hue() -> PaintHandle {
    channels(track_constant(0.78), 0.13, 30., 40.)
}

/// A lightness that falls per index.
fn bands() -> PaintHandle {
    let lightness = PaintTrack {
        initial: 0.5,
        step: -0.15,
        minimum: 0.,
        maximum: 1.,
        ..Default::default()
    };
    channels(lightness, 0.08, 260., 0.)
}

fn sky() -> CellStars {
    CellStars {
        seed: 4,
        density: 0.5,
        glyphs: "*".into(),
        color: Rgba::opaque(255, 255, 255),
        twinkle: Twinkle {
            period_range_us: 2_000_000,
            ..Twinkle::new(raw::ARGAND_TWINKLE_SINE, 2_000_000, 0.2, 0.)
        },
        ..Default::default()
    }
}

fn options(editor: &Editor, ink: &PaintHandle) -> PromptOptions<'static> {
    let mut options = PromptOptions::new(editor.clone())
        .fill_index_rows(true)
        .ink_index(0., 1.);
    options.options.flow = raw::ARGAND_PROMPT_GROW;
    options.options.min_rows = 3;
    options.options.max_rows = 3;
    options.options.text.color = Rgba::opaque(200, 200, 200);
    options.fill_paint = Some(bands());
    options.ink_paint = Some(ink.clone());
    options.selection_paint = Some(PaintHandle::solid(Rgba::opaque(255, 204, 51)));
    options.stars = Some(sky());
    options
}

#[test]
fn a_prompt_paints_its_field_selection_and_ink_and_draws_stars_beneath_the_text() {
    let editor = Editor::new("night\nsky", raw::ARGAND_EDITOR_MULTILINE).unwrap();
    editor
        .move_caret(raw::ARGAND_TEXT_MOVE_DOCUMENT_START, false)
        .unwrap();
    editor
        .move_caret(raw::ARGAND_TEXT_MOVE_NEXT_CLUSTER, false)
        .unwrap();
    for _ in 0..2 {
        editor
            .move_caret(raw::ARGAND_TEXT_MOVE_NEXT_CLUSTER, true)
            .unwrap();
    }
    let ink = hue();
    let mut tree = Tree::new().unwrap();
    let prompt = tree
        .mount_prompt(None, DISPLAY, options(&editor, &ink))
        .unwrap();
    tree.tick(0, raw::ARGAND_MOTION_FULL).unwrap();
    tree.publish(SIZE).unwrap();
    // No cadence was given: a prompt with a material repaints by itself.
    assert_eq!(tree.next_update(), Some(16_666));

    // The ink steps along the characters: every cluster has the next hue.
    let mut previous = Rgba::default();
    for x in 0..5 {
        assert_eq!(glyph(&tree, x, 0), &"night"[x as usize..x as usize + 1]);
        let sample = PaintSample {
            x: f64::from(x),
            motion: raw::ARGAND_MOTION_FULL,
            ..Default::default()
        };
        let expected = ink
            .sample_rgba(
                sample,
                f64::from(x),
                raw::ARGAND_GAMUT_CLIP,
                raw::ARGAND_QUANTIZE_ENCODED,
            )
            .unwrap();
        let actual = style(&tree, x, 0).foreground;
        if x != 1 && x != 2 {
            assert_eq!(actual, expected, "cluster {x}");
        }
        assert_ne!(actual, previous);
        previous = actual;
    }
    assert_eq!(glyph(&tree, 0, 1), "s");

    // The field is banded by distance from the caret's row: further rows are darker.
    let rows: Vec<Rgba> = (0..3).map(|y| style(&tree, 20, y).background).collect();
    assert!(rows[0].blue > rows[1].blue && rows[1].blue > rows[2].blue);

    // The selection takes its paint.
    let picked = style(&tree, 1, 0).background;
    assert!(picked.red > 200 && picked.blue < 120);
    assert!(style(&tree, 2, 0).background == picked && style(&tree, 3, 0).background != picked);

    // Stars lie on the field beneath the text, where the sampler puts them, and twinkle.
    let stars = sky();
    let mut before = Vec::new();
    for y in 0..3 {
        for x in 0..24 {
            if glyph(&tree, x, y) == "*" {
                assert!(stars.sample(0, x, y).unwrap().visible);
                before.push((x, y, style(&tree, x, y).foreground));
            }
        }
    }
    assert!(before.len() > 10 && before.len() < 60);
    tree.tick(700_000, raw::ARGAND_MOTION_FULL).unwrap();
    tree.publish(SIZE).unwrap();
    let changed = before
        .iter()
        .filter(|&&(x, y, ink)| glyph(&tree, x, y) == "*" && style(&tree, x, y).foreground != ink)
        .count();
    assert!(changed > before.len() / 3);
    assert_eq!(glyph(&tree, 0, 0), "n"); // text stays above the stars

    // Invalid stars are refused at set.
    let mut invalid = options(&editor, &ink);
    invalid.stars = Some(CellStars {
        density: 3.,
        ..Default::default()
    });
    let error = tree.set_prompt(&prompt, invalid).unwrap_err();
    assert_eq!(
        error.native.and_then(|native| native.name()),
        Some("ARGAND_RESULT_INVALID_ARGUMENT")
    );
}

#[test]
fn a_prompt_samples_its_ink_from_the_paint_origin_and_index() {
    let seen = std::rc::Rc::new(std::cell::RefCell::new(Vec::new()));
    let record = seen.clone();
    let ink = PaintHandle::sampler(move |sample, index| {
        record.borrow_mut().push((sample.x, sample.y, index));
        Ok(argand::Color::oklch(0.7, 0.1, index * 10.))
    });
    let editor = Editor::new("abc", raw::ARGAND_EDITOR_MULTILINE).unwrap();
    let mut options = PromptOptions::new(editor)
        .ink_index(5., 2.)
        .paint_origin(Point { x: 10, y: 4 })
        .bare_marks(true);
    options.ink_paint = Some(ink);
    let mut tree = Tree::new().unwrap();
    tree.mount_prompt(None, DISPLAY, options).unwrap();
    tree.tick(0, raw::ARGAND_MOTION_FULL).unwrap();
    tree.publish(Size {
        columns: 24,
        rows: 1,
    })
    .unwrap();
    let indices: Vec<f64> = seen.borrow().iter().map(|&(_, _, index)| index).collect();
    assert!(
        [5., 7., 9.].iter().all(|index| indices.contains(index)),
        "{indices:?}"
    );
    assert!(seen
        .borrow()
        .iter()
        .any(|&(x, y, index)| x == 10. && y == 4. && index == 5.));
}

#[test]
fn prompt_material_fields_in_a_scene_document() {
    let mut scene = Scene::new(SceneOptions::default()).unwrap();
    scene.register_stock().unwrap();
    scene
        .command(
            r#"[{"op":"paint","id":"hue","kind":"channels","channels":{"space":"oklch","perIndex":true,"hueStep":40,
            "channels":[{"initial":0.78,"minimum":0.78,"maximum":0.78},{"initial":0.13,"minimum":0.13,"maximum":0.13},
            {"initial":30,"minimum":30,"maximum":30},{}]}},
            {"op":"paint","id":"dusk","kind":"solid","solid":{"space":"srgb","channels":[0.1,0.1,0.3,0]}},
            {"op":"prompt","id":"p","text":"abc","fillPaint":"dusk","inkPaint":"hue","inkIndexStep":1,
            "stars":{"seed":4,"density":0.5,"glyphs":"*","twinkle":{"shape":"sine","periodUs":2000000,"floor":0.2}}}]"#,
        )
        .unwrap();
    scene.advance(0, raw::ARGAND_MOTION_FULL).unwrap();
    let frame = scene
        .render(Size {
            columns: 24,
            rows: 2,
        })
        .unwrap();
    let cell = |x| frame.cell(Point { x, y: 0 }).unwrap();
    assert_eq!(
        (cell(0).glyph, cell(1).glyph, cell(2).glyph),
        ("a", "b", "c")
    );
    assert!(cell(0).style.foreground != cell(1).style.foreground);
    assert!(cell(1).style.foreground != cell(2).style.foreground);
    let far = cell(23).style.background;
    assert!(far.blue > far.red && far.blue >= 70);
    assert!((3..24).filter(|&x| cell(x).glyph == "*").count() > 3);
}
