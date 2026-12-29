//! Gradients, after `tests/consumer/gradient_fill.c`, `gradient_view.c` and
//! `cell_fit.c`.

mod common;

use argand::{
    fit_cell, fit_cell_for, fit_cell_with, raw, CellFit, CompositeOptions, Gradient, GradientFill,
    GradientText, Label, Letters, OffscreenFrame, Point, Rect, Rgba, Scene, Size, Surface,
    TerminalColors, Tree,
};
use common::*;

const RED: Rgba = Rgba::opaque(255, 0, 0);
const BLUE: Rgba = Rgba::opaque(0, 0, 255);
const BLACK: Rgba = Rgba::opaque(0, 0, 0);
const WHITE: Rgba = Rgba::opaque(255, 255, 255);

fn size(columns: u32, rows: u32) -> Size {
    Size { columns, rows }
}

fn whole(columns: u32, rows: u32) -> Rect {
    Rect {
        origin: Point { x: 0, y: 0 },
        size: size(columns, rows),
    }
}

fn sweep() -> GradientFill<'static> {
    GradientFill {
        gradient: Gradient::of(&[RED, BLUE]),
        ..Default::default()
    }
}

fn two_colors(palette: &[Rgba]) -> TerminalColors {
    TerminalColors {
        depth: raw::ARGAND_DEPTH_PALETTE,
        palette: palette.to_vec(),
        ..Default::default()
    }
}

fn words(text: &str) -> Label<'_> {
    Label::new(
        text,
        raw::ArgandLabelStyle {
            width: raw::ArgandWidthPolicy {
                ambiguous: raw::ARGAND_WIDTH_ONE,
                emoji: raw::ARGAND_WIDTH_TWO,
            },
            tab_stop: 4,
            ..Default::default()
        },
    )
}

/// What a fill leaves on a frame of 12 by 2 cells.
fn painted(fill: &GradientFill<'_>) -> Vec<Rgba> {
    let mut frame = OffscreenFrame::new(size(12, 2)).unwrap();
    Surface::root(&mut frame)
        .unwrap()
        .fill_gradient(whole(12, 2), fill)
        .unwrap();
    (0..12)
        .map(|x| frame.frame().background(Point { x, y: 1 }).unwrap().0)
        .collect()
}

#[test]
fn a_gradient_on_a_surface() {
    let stock = painted(&sweep());
    assert!(stock[0].red > 230 && stock[0].blue < 60 && stock[11].blue > 230 && stock[11].red < 60);
    // Nothing said is OKLab, and a record given is taken as it stands.
    let mixed = |interpolation| {
        painted(&GradientFill {
            interpolation: Some(interpolation),
            ..sweep()
        })
    };
    assert_ne!(mixed(Default::default())[6], stock[6]);
    for (space, gamut) in [
        (raw::ARGAND_COLOR_OKLAB, raw::ARGAND_GAMUT_REDUCE_CHROMA),
        (raw::ARGAND_COLOR_DEFAULT, raw::ARGAND_GAMUT_DEFAULT),
    ] {
        assert_eq!(
            mixed(raw::ArgandColorInterpolation {
                space,
                gamut,
                ..Default::default()
            }),
            stock
        );
    }

    let mut frame = OffscreenFrame::new(size(12, 2)).unwrap();
    let surface = Surface::root(&mut frame).unwrap();
    let outside = Rect {
        origin: Point { x: 12, y: 0 },
        size: size(3, 2),
    };
    let refused = |fill: GradientFill<'_>, area| {
        surface.fill_gradient(area, &fill).unwrap_err().code()
            == raw::ARGAND_RESULT_INVALID_ARGUMENT
    };
    for wrong in [
        GradientFill::default(),
        GradientFill {
            from: [3., 0.],
            to: [3., 0.],
            ..sweep()
        },
        GradientFill {
            glyphs: raw::ARGAND_GLYPH_SET_SEXTANTS,
            ..sweep()
        },
        GradientFill {
            background: Some(Gradient::of(&[BLUE, RED])),
            ..sweep()
        },
        GradientFill {
            shape: 9,
            ..sweep()
        },
        GradientFill {
            composite: Some(CompositeOptions {
                method: raw::ARGAND_COMPOSITE_METHOD_SUBCELL,
                ..Default::default()
            }),
            ..sweep()
        },
    ] {
        assert!(refused(wrong, whole(12, 2)));
    }
    assert_eq!(
        surface.fill_gradient(outside, &sweep()).unwrap_err().code(),
        raw::ARGAND_RESULT_OUT_OF_RANGE
    );
    let clear = Rgba::default();
    assert_eq!(
        frame.frame().background(Point { x: 6, y: 0 }).unwrap().0,
        clear
    );
}

#[test]
fn a_gradient_inside_the_cells() {
    let shows = two_colors(&[BLACK, WHITE]);
    let mut frame = OffscreenFrame::new(size(16, 4)).unwrap();
    Surface::root(&mut frame)
        .unwrap()
        .fill_gradient(
            whole(16, 4),
            &GradientFill {
                gradient: Gradient::of(&[BLACK, WHITE]),
                target: raw::ARGAND_GRADIENT_CELL,
                terminal: Some(&shows),
                ..Default::default()
            },
        )
        .unwrap();
    let mut drawn = 0;
    for x in 0..16 {
        let at = Point { x, y: 1 };
        let view = frame.frame();
        assert!(shows.palette.contains(&view.background(at).unwrap().0));
        let cell = view.cell(at).unwrap();
        if !cell.glyph.trim().is_empty() {
            drawn += 1;
            assert!(shows.palette.contains(&cell.style.foreground));
        }
    }
    assert!(drawn > 5, "{drawn} cells mix the two colors");
}

#[test]
fn gradient_components() {
    let mut tree = Tree::new().unwrap();
    let node = tree.mount_gradient_fill(None, DISPLAY, &sweep()).unwrap();
    publish(&mut tree, 12, 2);
    assert!(style(&tree, 0, 0).background.red > 230);
    let back = GradientFill {
        gradient: Gradient::of(&[BLUE, RED]),
        shape: raw::ARGAND_GRADIENT_DIAMOND,
        ..Default::default()
    };
    tree.set_gradient_fill(&node, &back).unwrap();
    publish(&mut tree, 12, 2);
    assert!(style(&tree, 11, 0).background.red > 200);
    assert!(tree
        .set_gradient_fill(&node, &GradientFill::default())
        .is_err());
    publish(&mut tree, 12, 2);
    assert!(style(&tree, 11, 0).background.red > 200);
    tree.remove(&node).unwrap();

    let mut text = GradientText {
        label: Label {
            link: "https://example.org/",
            letters: Letters::BOLD,
            ..words("gradients")
        },
        ink: sweep(),
        under: Some(back),
    };
    let node = tree.mount_gradient_text(None, DISPLAY, &text).unwrap();
    publish(&mut tree, 12, 2);
    row(&tree, 0, &["g", "r", "a", "d", "i", "e", "n", "t", "s"]);
    assert!(style(&tree, 0, 0).foreground.red > 230 && style(&tree, 8, 0).foreground.blue > 220);
    {
        let frame = tree.frame().unwrap();
        let first = frame.cell(Point { x: 0, y: 0 }).unwrap();
        assert_eq!(
            (first.link, first.letters),
            ("https://example.org/", Letters::BOLD)
        );
    }
    text.ink.target = raw::ARGAND_GRADIENT_BOTH;
    assert!(tree.set_gradient_text(&node, &text).is_err());
    tree.set_gradient_text(
        &node,
        &GradientText {
            label: words("new"),
            ink: sweep(),
            under: None,
        },
    )
    .unwrap();
    publish(&mut tree, 12, 2);
    let frame = tree.frame().unwrap();
    let first = frame.cell(Point { x: 0, y: 0 }).unwrap();
    assert_eq!((first.glyph, first.link), ("n", ""));
}

#[test]
fn what_the_terminal_shows() {
    let shows = TerminalColors {
        matte: Rgba::opaque(0, 9, 0),
        ascii: true,
        lacks: raw::ARGAND_GLYPH_SET_BRAILLE,
        ..two_colors(&[RED, BLUE, RED])
    };
    let unknown = TerminalColors {
        depth: 7,
        ..Default::default()
    };
    let mut tree = Tree::new().unwrap();
    let stock = tree.terminal_colors().unwrap();
    assert!(stock.depth == raw::ARGAND_DEPTH_TRUECOLOR && stock.palette.is_empty());
    tree.set_terminal_colors(&shows).unwrap();
    assert!(tree.set_terminal_colors(&unknown).is_err());
    let has = tree.terminal_colors().unwrap();
    assert_eq!(has.palette, [RED, BLUE]);
    assert_eq!(
        (has.depth, has.matte.green, has.ascii, has.lacks),
        (shows.depth, 9, true, shows.lacks)
    );

    let mut scene = Scene::new(Default::default()).unwrap();
    scene.register_stock().unwrap();
    scene.set_terminal_colors(&shows).unwrap();
    assert!(scene.set_terminal_colors(&unknown).is_err());
    scene.command(r##"{"op":"gradient-fill","id":"sky","target":"cell","stops":[{"position":0,"color":"#ff0000"},{"position":1,"color":"#0000ff"}]}"##).unwrap();
    scene.advance(1000, raw::ARGAND_MOTION_FULL).unwrap();
    let frame = scene.render(size(8, 2)).unwrap();
    let cell = frame.cell(Point { x: 4, y: 1 }).unwrap();
    assert!(cell.glyph.len() < 2 && [RED, BLUE].contains(&cell.style.background));
}

#[test]
fn a_cell_for_a_terminal() {
    let gray = [Rgba::opaque(128, 128, 128); 32];
    let at = Point { x: 3, y: 0 };
    let fit = |terminal: &TerminalColors| fit_cell_for(&gray, size(4, 8), 0, terminal, at);
    let plain = fit(&Default::default()).unwrap();
    let stock = fit_cell(&gray, size(4, 8), 0).unwrap();
    assert_eq!(
        (plain.glyph(), plain.style.background),
        (stock.glyph(), stock.style.background)
    );
    let mono = TerminalColors {
        depth: raw::ARGAND_DEPTH_MONO,
        ..Default::default()
    };
    assert!(!fit(&mono).unwrap().glyph().trim().is_empty());
    assert_eq!(
        fit(&two_colors(&[RED; 257])).unwrap_err().code(),
        raw::ARGAND_RESULT_OUT_OF_RANGE
    );
    // A gray of 128 fills half a cell in sRGB, a quarter in linear light and three fifths in OKLab.
    let dots = |space| {
        let fit = CellFit {
            glyphs: raw::ARGAND_GLYPH_SET_BRAILLE,
            terminal: Some(&mono),
            space: Some(space),
            ..Default::default()
        };
        fit_cell_with(&gray, size(4, 8), &fit).map(|cell| cell.glyph().to_owned())
    };
    let lab = dots(raw::ARGAND_COLOR_OKLAB).unwrap();
    let encoded = dots(raw::ARGAND_COLOR_SRGB).unwrap();
    let linear = dots(raw::ARGAND_COLOR_LINEAR_SRGB).unwrap();
    assert!(lab != encoded && encoded != linear && lab != linear);
    assert_eq!(
        dots(raw::ARGAND_COLOR_HSL).unwrap_err().code(),
        raw::ARGAND_RESULT_INVALID_ARGUMENT
    );
    let green = Rgba::opaque(0, 255, 0);
    let mixed = [green, BLUE, BLUE, green, green, BLUE, BLUE, green];
    let ground = |gamut| {
        let fit = CellFit {
            glyphs: raw::ARGAND_GLYPH_SET_QUADRANTS,
            gamut,
            ..Default::default()
        };
        let cell = fit_cell_with(&mixed, size(2, 4), &fit).unwrap();
        cell.style.background
    };
    assert_ne!(
        ground(raw::ARGAND_GAMUT_CLIP),
        ground(raw::ARGAND_GAMUT_REDUCE_CHROMA)
    );
    assert_eq!(
        fit_cell_for(&gray[1..], size(4, 8), 0, &mono, at)
            .unwrap_err()
            .code(),
        raw::ARGAND_RESULT_INVALID_ARGUMENT
    );
}
