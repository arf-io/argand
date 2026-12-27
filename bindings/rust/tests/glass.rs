//! Glass, and cells that are laid over cells, after
//! `tests/consumer/glass_panel.c` and `cell_blend_surface.c`.

mod common;

use argand::{
    raw, BoxLayout, CellStyle, CompositeOptions, Glass, OffscreenFrame, PanelOptions, Point, Rect,
    Rgba, ShadeCell, Size, Surface, Tree,
};
use common::*;

const RED: Rgba = Rgba::opaque(255, 0, 0);
const BLUE: Rgba = Rgba::opaque(0, 0, 255);
const GREEN: Rgba = Rgba::opaque(0, 255, 0);
const WHITE: Rgba = Rgba::opaque(255, 255, 255);

fn row_of(columns: u32) -> Rect {
    Rect {
        origin: Point { x: 0, y: 0 },
        size: Size { columns, rows: 1 },
    }
}

fn ink(foreground: Rgba) -> CellStyle {
    CellStyle {
        foreground,
        ..Default::default()
    }
}

fn half(mut color: Rgba) -> Rgba {
    color.alpha = 128;
    color
}

fn inside() -> CompositeOptions {
    CompositeOptions {
        method: raw::ARGAND_COMPOSITE_METHOD_SUBCELL,
        ..Default::default()
    }
}

/// A blue left half of a cell, a letter, and night, and what a call does there.
fn stage<R>(draw: impl FnOnce(&Surface<'_>) -> R) -> (OffscreenFrame, R) {
    let mut frame = OffscreenFrame::new(row_of(6).size).unwrap();
    let surface = Surface::root(&mut frame).unwrap();
    surface.fill(row_of(6), Rgba::opaque(0, 0, 0), 3).unwrap();
    surface
        .glyph(Point { x: 0, y: 0 }, "\u{258c}", 1, ink(BLUE), 3)
        .unwrap();
    surface
        .glyph(Point { x: 3, y: 0 }, "a", 1, ink(WHITE), 3)
        .unwrap();
    let done = draw(&surface);
    drop(surface);
    (frame, done)
}

fn read(frame: &OffscreenFrame, x: i32) -> (String, CellStyle, u64) {
    let view = frame.frame();
    let cell = view.cell(Point { x, y: 0 }).unwrap();
    (cell.glyph.to_owned(), cell.style, cell.owner)
}

#[test]
fn glass_on_a_surface() {
    let (plain, ()) = stage(|_| ());
    let (clear, result) = stage(|surface| surface.glass(row_of(6), &Glass::default(), 0));
    result.unwrap();
    assert!((0..6).all(|x| read(&plain, x) == read(&clear, x)));

    let tinted = Glass {
        tint: half(RED),
        ..Default::default()
    };
    let (frame, result) = stage(|surface| surface.glass(row_of(6), &tinted, 9));
    result.unwrap();
    let (glyph, style, owner) = read(&frame, 3);
    assert_eq!((glyph.as_str(), owner), ("a", 9));
    assert!(style.background.red > 60 && style.foreground.green < 250);

    let frosted = Glass {
        frost: 1.5,
        ..Default::default()
    };
    let (frame, result) = stage(|surface| surface.glass(row_of(6), &frosted, 0));
    result.unwrap();
    assert!((0..6).all(|x| read(&frame, x).0 != "a"));

    let moved = Glass {
        refraction: [1., 0.],
        ..Default::default()
    };
    let (frame, result) = stage(|surface| surface.glass(row_of(6), &moved, 0));
    result.unwrap();
    assert_eq!(read(&frame, 4).0, "a");

    let glyphs_alone = CompositeOptions {
        glyphs: raw::ARGAND_GLYPH_SET_SEXTANTS,
        ..Default::default()
    };
    for wrong in [
        Glass {
            frost: -1.,
            ..Default::default()
        },
        Glass {
            refraction: [f64::NAN, 0.],
            ..Default::default()
        },
        Glass {
            composite: Some(glyphs_alone),
            ..Default::default()
        },
    ] {
        let (frame, result) = stage(|surface| surface.glass(row_of(6), &wrong, 0));
        assert_eq!(
            result.unwrap_err().code(),
            raw::ARGAND_RESULT_INVALID_ARGUMENT
        );
        assert_eq!(read(&frame, 3), read(&plain, 3));
    }
}

#[test]
fn cells_over_cells() {
    let above = [ShadeCell {
        glyph: "\u{2590}".into(),
        columns: 1,
        style: ink(RED),
    }];
    let (frame, result) =
        stage(|surface| surface.blend_cells(row_of(1), &above, Some(&inside()), 5));
    result.unwrap();
    let (_, style, owner) = read(&frame, 0);
    let colors = (style.foreground, style.background);
    assert!(colors == (RED, BLUE) || colors == (BLUE, RED));
    assert_eq!(owner, 5);

    let (frame, result) = stage(|surface| surface.blend_cells(row_of(1), &above, None, 0));
    result.unwrap();
    assert_eq!(read(&frame, 0).0, "\u{2590}");
    let (frame, result) = stage(|surface| surface.blend_fill(row_of(6), GREEN, None, 0));
    result.unwrap();
    assert_eq!(read(&frame, 0).1.background, GREEN);
    let (frame, result) =
        stage(|surface| surface.blend_fill(row_of(6), half(RED), Some(&inside()), 0));
    result.unwrap();
    assert_eq!(read(&frame, 3).0, "a");

    let (_, few) = stage(|surface| surface.blend_cells(row_of(2), &above, None, 0));
    let unknown = CompositeOptions {
        method: 7,
        ..Default::default()
    };
    let (_, method) = stage(|surface| surface.blend_cells(row_of(1), &above, Some(&unknown), 0));
    for refused in [few, method] {
        assert_eq!(
            refused.unwrap_err().code(),
            raw::ARGAND_RESULT_INVALID_ARGUMENT
        );
    }
}

#[test]
fn a_panel_of_glass() {
    let mut tree = Tree::new().unwrap();
    let layers = tree
        .mount_box_layout(
            None,
            DISPLAY,
            &BoxLayout {
                kind: raw::ARGAND_BOX_LAYOUT_STACK,
                fallback: raw::ArgandBoxItem {
                    grow_columns: true,
                    grow_rows: true,
                    ..Default::default()
                },
                ..Default::default()
            },
        )
        .unwrap();
    let words = raw::ArgandLabelStyle {
        width: raw::ArgandWidthPolicy {
            ambiguous: raw::ARGAND_WIDTH_ONE,
            emoji: raw::ARGAND_WIDTH_TWO,
        },
        tab_stop: 4,
        color: ink(WHITE),
        ..Default::default()
    };
    tree.mount_label(Some(&layers), DISPLAY, "letters beneath", words)
        .unwrap();
    let framed = PanelOptions {
        framed: true,
        border: ink(WHITE),
        ..Default::default()
    };
    let red = Glass {
        tint: half(RED),
        ..Default::default()
    };
    let node = tree
        .mount_glass_panel(Some(&layers), DISPLAY, framed, &red)
        .unwrap();
    publish(&mut tree, 15, 3);
    assert_ne!(glyph(&tree, 0, 0), "l");
    assert!(style(&tree, 3, 1).background.red > 60);

    let blue = Glass {
        tint: half(BLUE),
        composite: Some(CompositeOptions::default()),
        ..Default::default()
    };
    tree.set_glass_panel(&node, PanelOptions::default(), &blue)
        .unwrap();
    publish(&mut tree, 15, 3);
    assert_eq!(glyph(&tree, 0, 0), "l");
    assert!(style(&tree, 3, 1).background.blue > 60);
    let wrong = Glass {
        frost: -1.,
        ..Default::default()
    };
    assert!(tree
        .set_glass_panel(&node, PanelOptions::default(), &wrong)
        .is_err());
    publish(&mut tree, 15, 3);
    assert_eq!(glyph(&tree, 0, 0), "l");
}
