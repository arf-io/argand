//! Page numbers, after tests/consumer/pages.c.
mod common;

use argand::raw;
use argand::{DispatchPolicy, Input, PagesOptions, PagesState, Point, Tree};
use common::*;

fn press(tree: &mut Tree, x: i32, columns: u32) {
    let pointer = raw::ArgandPointerInput {
        id: 1,
        position: Point { x, y: 0 },
        button: raw::ARGAND_BUTTON_PRIMARY,
        pressed: raw::ARGAND_BUTTON_PRIMARY,
        has_position: true,
        ..Default::default()
    };
    tree.dispatch(0, Input::PointerDown(pointer), DispatchPolicy::default()).unwrap();
    tree.dispatch(0, Input::PointerUp(raw::ArgandPointerInput { pressed: 0, ..pointer }), DispatchPolicy::default())
        .unwrap();
    publish(tree, columns, 3);
}

fn turned(tree: &mut Tree) -> Option<usize> {
    let mut page = None;
    while let Some(intent) = tree.peek_intent() {
        if intent.kind == raw::ARGAND_INTENT_PAGES {
            page = Some(intent.page_chosen().unwrap());
        }
        tree.pop_intent();
    }
    page
}

#[test]
fn pages_turn_fold_and_configure() {
    let mut tree = Tree::new().unwrap();
    let node = tree.mount_pages(None, INTERACTIVE, &PagesOptions { count: 5, ..Default::default() }).unwrap();
    publish(&mut tree, 40, 3);
    assert_eq!((glyph(&tree, 1, 0), glyph(&tree, 4, 0)), ("\u{2039}".into(), "1".into()));
    press(&mut tree, 10, 40);
    assert_eq!(turned(&mut tree), Some(2));
    press(&mut tree, 10, 40);
    assert_eq!(turned(&mut tree), None);
    tree.configure_pages(&node, &PagesOptions { count: 20, current: 9, ..Default::default() }).unwrap();
    publish(&mut tree, 30, 3);
    assert_eq!(glyph(&tree, 7, 0), "\u{2026}");
    press(&mut tree, 7, 30);
    assert_eq!(turned(&mut tree), Some(4));
    tree.set_page(&node, 19).unwrap();
    assert_eq!(tree.pages(&node).unwrap(), PagesState { current: 19, count: 20 });
    assert!(tree.set_page(&node, 20).is_err());
    tree.configure_pages(&node, &PagesOptions { count: 3, current: 99, ascii: true, ..Default::default() }).unwrap();
    publish(&mut tree, 30, 3);
    assert_eq!(glyph(&tree, 1, 0), "<");
    assert_eq!(tree.pages(&node).unwrap().current, 2);
}
