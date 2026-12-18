//! What each publish changed, read through `Tree::damage`, after `tests/consumer/damage.c`.

mod common;

use argand::raw;
use argand::{damage_reason_name, DigitsOptions, Rgba, Size, Tree};
use common::*;

#[test]
fn what_each_publish_changed() {
    let mut tree = Tree::new().unwrap();
    let before = tree.damage().unwrap();
    assert_eq!(
        (before.generation, before.reason, before.rects.len()),
        (0, raw::ARGAND_DAMAGE_FIRST, 0)
    );
    let mut digits = DigitsOptions {
        text: "8",
        ..Default::default()
    };
    digits.options.face = raw::ARGAND_DIGITS_SEGMENTS;
    digits.options.foreground = Rgba::opaque(200, 210, 220);
    tree.mount_digits(None, DISPLAY, digits).unwrap();
    let size = Size {
        columns: 16,
        rows: 8,
    };
    tree.publish(size).unwrap();
    let first = tree.damage().unwrap();
    assert_eq!(
        (first.generation, first.reason),
        (1, raw::ARGAND_DAMAGE_FIRST)
    );
    tree.set_glyph_style(raw::ARGAND_GLYPHS_BRAILLE).unwrap();
    tree.publish(size).unwrap();
    let styled = tree.damage().unwrap();
    assert_eq!(
        (styled.generation, styled.reason, styled.rects.len()),
        (2, raw::ARGAND_DAMAGE_GLYPHS, 0)
    );
    tree.publish(size).unwrap();
    let again = tree.damage().unwrap();
    assert_eq!(
        (again.generation, again.reason),
        (3, raw::ARGAND_DAMAGE_EXPLICIT)
    );
    assert_eq!(
        damage_reason_name(raw::ARGAND_DAMAGE_PARTIAL),
        Some("partial")
    );
    assert_eq!(damage_reason_name(raw::ARGAND_DAMAGE_GAP), Some("gap"));
    assert_eq!(damage_reason_name(raw::ARGAND_DAMAGE_GAP + 1), None);
}
