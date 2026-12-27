//! Breadcrumbs, after tests/consumer/breadcrumb.c.
mod common;

use argand::raw;
use argand::{BreadcrumbOptions, BreadcrumbState, DispatchPolicy, Input, Point, Tree};
use common::*;

fn press(tree: &mut Tree, x: i32, y: i32, columns: u32) {
    let pointer = raw::ArgandPointerInput {
        id: 1,
        position: Point { x, y },
        button: raw::ARGAND_BUTTON_PRIMARY,
        pressed: raw::ARGAND_BUTTON_PRIMARY,
        has_position: true,
        ..Default::default()
    };
    tree.dispatch(0, Input::PointerDown(pointer), DispatchPolicy::default()).unwrap();
    tree.dispatch(0, Input::PointerUp(raw::ArgandPointerInput { pressed: 0, ..pointer }), DispatchPolicy::default())
        .unwrap();
    publish(tree, columns, 8);
}

fn chosen(tree: &mut Tree) -> Option<usize> {
    let mut part = None;
    while let Some(intent) = tree.peek_intent() {
        if intent.kind == raw::ARGAND_INTENT_BREADCRUMB {
            part = Some(intent.crumb_chosen().unwrap());
        }
        tree.pop_intent();
    }
    part
}

#[test]
fn breadcrumb_choose_fold_and_configure() {
    let mut tree = Tree::new().unwrap();
    let path = ["Home", "Projects", "Argand", "docs", "guide"];
    let node = tree.mount_breadcrumb(None, INTERACTIVE, &BreadcrumbOptions { parts: &path, ..Default::default() }).unwrap();
    tree.mount_button(Some(&node), INTERACTIVE, "inside", None).unwrap();
    publish(&mut tree, 50, 8);
    assert_eq!((glyph(&tree, 8, 0), glyph(&tree, 1, 1)), ("P".into(), "i".into()));
    press(&mut tree, 20, 0, 50);
    assert_eq!(chosen(&mut tree), Some(2));
    publish(&mut tree, 30, 8);
    assert_eq!(glyph(&tree, 8, 0), "\u{2026}");
    press(&mut tree, 8, 0, 30);
    assert_eq!(
        tree.breadcrumb(&node).unwrap(),
        BreadcrumbState { current: 2, hidden: 1..3, highlighted: Some(2), open: true }
    );
    press(&mut tree, 9, 2, 30);
    assert_eq!(chosen(&mut tree), Some(1));
    tree.configure_breadcrumb(&node, &BreadcrumbOptions { parts: &path[..2], ascii: true, ..Default::default() }).unwrap();
    publish(&mut tree, 30, 8);
    assert_eq!(glyph(&tree, 6, 0), ">");
    assert_eq!(tree.breadcrumb(&node).unwrap().hidden, 2..2);
}
