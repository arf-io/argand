//! Accordions, after tests/consumer/accordion.c.
mod common;

use argand::raw;
use argand::{AccordionOptions, AccordionState, DispatchPolicy, Input, Point, Tree};
use common::*;

fn press(tree: &mut Tree, x: i32, y: i32) {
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
    publish(tree, 30, 8);
}

fn toggles(tree: &mut Tree) -> Vec<(usize, bool)> {
    let mut seen = Vec::new();
    while let Some(intent) = tree.peek_intent() {
        if intent.kind == raw::ARGAND_INTENT_ACCORDION {
            seen.push(intent.accordion_toggled().unwrap());
        }
        tree.pop_intent();
    }
    seen
}

#[test]
fn accordion_open_close_and_configure() {
    let mut tree = Tree::new().unwrap();
    let titles = ["One", "Two", "Three"];
    let node = tree.mount_accordion(None, INTERACTIVE, &AccordionOptions { titles: &titles, open: &[0], ..Default::default() })
        .unwrap();
    for text in ["first", "second", "third"] {
        tree.mount_button(Some(&node), INTERACTIVE, text, None).unwrap();
    }
    publish(&mut tree, 30, 8);
    assert_eq!((glyph(&tree, 3, 0), glyph(&tree, 1, 1), glyph(&tree, 3, 2)), ("O".into(), "f".into(), "T".into()));
    press(&mut tree, 3, 2);
    assert_eq!(toggles(&mut tree), vec![(1, true)]);
    assert_eq!(glyph(&tree, 1, 3), "s");
    assert_eq!(tree.accordion(&node).unwrap(), AccordionState { current: 1, opened: 2 });
    let single = AccordionOptions { titles: &titles, open: &[2], single: true, ..Default::default() };
    tree.configure_accordion(&node, &single).unwrap();
    tree.set_section(&node, 0, true).unwrap();
    assert!(!tree.section_open(&node, 2).unwrap());
    assert!(toggles(&mut tree).is_empty());
    assert!(tree.configure_accordion(&node, &AccordionOptions { titles: &titles, open: &[3], ..Default::default() }).is_err());
    assert!(tree
        .configure_accordion(&node, &AccordionOptions { titles: &titles, open: &[0, 1], single: true, ..Default::default() })
        .is_err());
    assert!(tree.set_section(&node, 5, true).is_err());
    assert!(tree.section_open(&node, 5).is_err());
}
