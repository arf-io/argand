//! Shared helpers for the typed-layer tests.
#![allow(dead_code)]

use argand::{CellStyle, MountOptions, Point, Rgba, Size, Tree};

pub const INTERACTIVE: MountOptions = MountOptions {
    enabled: true,
    focusable: true,
    hit_testable: true,
};
pub const DISPLAY: MountOptions = MountOptions {
    enabled: true,
    focusable: false,
    hit_testable: false,
};
pub const INK: CellStyle = CellStyle {
    foreground: Rgba::opaque(113, 194, 188),
    background: Rgba::opaque(17, 23, 30),
};
pub const DIM: CellStyle = CellStyle {
    foreground: Rgba::opaque(41, 66, 70),
    background: Rgba::opaque(17, 23, 30),
};

pub fn publish(tree: &mut Tree, columns: u32, rows: u32) {
    tree.publish(Size { columns, rows }).unwrap();
}

/// The glyph of one cell of the published frame.
pub fn glyph(tree: &Tree, x: i32, y: i32) -> String {
    let frame = tree.frame().expect("published frame");
    frame.cell(Point { x, y }).unwrap().glyph.to_owned()
}

pub fn style(tree: &Tree, x: i32, y: i32) -> CellStyle {
    let frame = tree.frame().expect("published frame");
    frame.cell(Point { x, y }).unwrap().style
}

/// Assert that the first `expected.len()` glyphs of row `y` match.
pub fn row(tree: &Tree, y: i32, expected: &[&str]) {
    let actual: Vec<String> = (0..expected.len() as i32)
        .map(|x| glyph(tree, x, y))
        .collect();
    assert_eq!(actual, expected, "row {y}");
}
