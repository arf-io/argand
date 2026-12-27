//! Sliders, after tests/consumer/slider.c.
mod common;

use argand::raw;
use argand::{DispatchPolicy, Input, Point, SliderChange, SliderOptions, SliderState, Tree};
use common::*;

fn pointer(x: i32, pressed: u32) -> raw::ArgandPointerInput {
    raw::ArgandPointerInput {
        id: 1,
        position: Point { x, y: 0 },
        button: raw::ARGAND_BUTTON_PRIMARY,
        pressed,
        has_position: true,
        ..Default::default()
    }
}

fn key(tree: &mut Tree, key: u32) {
    let input = Input::Key {
        key: raw::ArgandKeyInput {
            key,
            modifiers: 0,
            state: raw::ARGAND_KEY_PRESS,
            place: 0,
        },
        text: "",
    };
    tree.dispatch(0, input, DispatchPolicy::default()).unwrap();
}

fn changes(tree: &mut Tree) -> Vec<SliderChange> {
    let mut seen = Vec::new();
    while let Some(intent) = tree.peek_intent() {
        if intent.kind == raw::ARGAND_INTENT_SLIDER {
            seen.push(intent.slider_changed().unwrap());
        }
        tree.pop_intent();
    }
    seen
}

#[test]
fn slider_keys_drag_and_range() {
    let mut tree = Tree::new().unwrap();
    let options = SliderOptions {
        maximum: 10.0,
        step: 1.0,
        value: 3.0,
        show_value: true,
        ..SliderOptions::default()
    };
    let slider = tree.mount_slider(None, INTERACTIVE, &options).unwrap();
    publish(&mut tree, 24, 1);
    assert_eq!(glyph(&tree, 6, 0), "\u{25cf}");
    assert_eq!(glyph(&tree, 22, 0), "3");
    tree.set_focus(Some(&slider)).unwrap();
    publish(&mut tree, 24, 1);
    key(&mut tree, raw::ARGAND_KEY_RIGHT);
    assert_eq!(
        changes(&mut tree),
        vec![SliderChange {
            value: 4.0,
            high: 4.0,
            thumb: 0,
            done: true
        }]
    );
    tree.dispatch(0, Input::PointerDown(pointer(10, raw::ARGAND_BUTTON_PRIMARY)), DispatchPolicy::default())
        .unwrap();
    assert_eq!(
        tree.slider(&slider).unwrap(),
        SliderState {
            value: 5.0,
            high: 5.0,
            thumb: 0,
            dragged: 1,
            typing: false
        }
    );
    tree.dispatch(0, Input::PointerUp(pointer(20, 0)), DispatchPolicy::default())
        .unwrap();
    let seen = changes(&mut tree);
    assert_eq!(seen.len(), 2);
    assert!(!seen[0].done && seen[0].value == 5.0 && seen[1].done && seen[1].value == 10.0);

    let range = SliderOptions {
        maximum: 100.0,
        value: 20.0,
        high: 80.0,
        range: true,
        ..SliderOptions::default()
    };
    tree.configure_slider(&slider, &range).unwrap();
    publish(&mut tree, 21, 1);
    key(&mut tree, ' ' as u32);
    key(&mut tree, raw::ARGAND_KEY_PAGE_UP);
    assert_eq!(
        changes(&mut tree),
        vec![SliderChange {
            value: 20.0,
            high: 90.0,
            thumb: 1,
            done: true
        }]
    );
    tree.set_slider(&slider, 30.0, 40.0).unwrap();
    assert_eq!(tree.slider(&slider).unwrap().high, 40.0);
    assert!(changes(&mut tree).is_empty());
    assert!(tree.set_slider(&slider, 50.0, 40.0).is_err());
    assert!(tree
        .configure_slider(
            &slider,
            &SliderOptions {
                minimum: 2.0,
                maximum: 1.0,
                ..SliderOptions::default()
            }
        )
        .is_err());
    assert_eq!(tree.slider(&slider).unwrap().value, 30.0);
}
