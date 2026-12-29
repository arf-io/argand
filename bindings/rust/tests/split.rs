//! Splits, after tests/consumer/split.c.
mod common;

use argand::raw;
use argand::{DispatchPolicy, Input, MountOptions, Point, SplitMove, SplitOptions, SplitState, Tree};
use common::*;

fn pointer(x: i32, button: u32, pressed: u32) -> raw::ArgandPointerInput {
    raw::ArgandPointerInput {
        id: 1,
        position: Point { x, y: 0 },
        button,
        pressed,
        has_position: true,
        ..Default::default()
    }
}

fn moves(tree: &mut Tree) -> Vec<SplitMove> {
    let mut seen = Vec::new();
    while let Some(intent) = tree.peek_intent() {
        if intent.kind == raw::ARGAND_INTENT_SPLIT {
            seen.push(intent.split_moved().unwrap());
        }
        tree.pop_intent();
    }
    seen
}

const QUIET: MountOptions = MountOptions {
    enabled: true,
    focusable: false,
    hit_testable: false,
};

#[test]
fn split_shares_drag_keys_and_back() {
    let mut tree = Tree::new().unwrap();
    let options = SplitOptions {
        shares: &[1.0, 2.0],
        least: &[3],
        ..SplitOptions::default()
    };
    let split = tree.mount_split(None, INTERACTIVE, &options).unwrap();
    for text in ["left", "right"] {
        let style = raw::ArgandLabelStyle {
            width: raw::ArgandWidthPolicy { ambiguous: raw::ARGAND_WIDTH_ONE, emoji: raw::ARGAND_WIDTH_TWO },
            wrap: raw::ARGAND_WRAP_NONE,
            align: raw::ARGAND_ALIGN_START,
            direction: raw::ARGAND_DIRECTION_AUTO,
            tab_stop: 4,
            ..raw::ArgandLabelStyle::default()
        };
        tree.mount_label(Some(&split), QUIET, text, style).unwrap();
    }
    publish(&mut tree, 21, 2);
    assert_eq!(tree.split_sizes(&split).unwrap(), vec![7, 13]);
    assert_eq!(glyph(&tree, 7, 0), "\u{2502}");
    let primary = raw::ARGAND_BUTTON_PRIMARY;
    tree.dispatch(0, Input::PointerDown(pointer(7, primary, primary)), DispatchPolicy::default()).unwrap();
    assert_eq!(tree.split(&split).unwrap(), SplitState { parts: 2, edge: 0, dragged: Some(0) });
    tree.dispatch(0, Input::PointerMove(pointer(12, 0, primary)), DispatchPolicy::default()).unwrap();
    tree.dispatch(0, Input::PointerUp(pointer(1, primary, 0)), DispatchPolicy::default()).unwrap();
    assert_eq!(
        moves(&mut tree),
        vec![SplitMove { edge: 0, at: 12, done: false }, SplitMove { edge: 0, at: 3, done: true }]
    );
    publish(&mut tree, 21, 2);
    assert_eq!(tree.split_sizes(&split).unwrap(), vec![3, 17]);
    assert_eq!(tree.split(&split).unwrap().dragged, None);

    tree.set_focus(Some(&split)).unwrap();
    publish(&mut tree, 21, 2);
    let enter = Input::Key {
        key: raw::ArgandKeyInput { key: raw::ARGAND_KEY_ENTER, modifiers: 0, state: raw::ARGAND_KEY_PRESS, place: 0 },
        text: "",
    };
    tree.dispatch(0, enter, DispatchPolicy::default()).unwrap();
    assert_eq!(moves(&mut tree), vec![SplitMove { edge: 0, at: 7, done: true }]);
    tree.set_split(&split, &[1.0, 1.0]).unwrap();
    publish(&mut tree, 21, 2);
    assert_eq!(tree.split_sizes(&split).unwrap(), vec![10, 10]);
    assert!(moves(&mut tree).is_empty());

    let stacked = SplitOptions { stacked: true, ascii: true, ..SplitOptions::default() };
    tree.configure_split(&split, &stacked).unwrap();
    publish(&mut tree, 4, 5);
    assert_eq!(tree.split_sizes(&split).unwrap(), vec![2, 2]);
    assert_eq!(glyph(&tree, 0, 2), "-");
}

#[test]
fn split_refusals() {
    let mut tree = Tree::new().unwrap();
    let zero = SplitOptions { shares: &[1.0, 0.0], ..SplitOptions::default() };
    assert!(tree.mount_split(None, INTERACTIVE, &zero).is_err());
    let split = tree.mount_split(None, INTERACTIVE, &SplitOptions::default()).unwrap();
    assert!(tree.set_split(&split, &[f64::NAN]).is_err());
    assert!(tree.configure_split(&split, &SplitOptions { shares: &[-1.0], ..SplitOptions::default() }).is_err());
    assert!(tree.split_sizes(&split).unwrap().is_empty());
}
