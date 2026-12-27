//! Tabs, after tests/consumer/tabs.c.
mod common;

use argand::raw;
use argand::{DispatchPolicy, Input, Point, TabsOptions, TabsState, Tree};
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
    tree.dispatch(0, Input::PointerDown(pointer), DispatchPolicy::default())
        .unwrap();
    tree.dispatch(
        0,
        Input::PointerUp(raw::ArgandPointerInput {
            pressed: 0,
            ..pointer
        }),
        DispatchPolicy::default(),
    )
    .unwrap();
    publish(tree, columns, 6);
}

fn selected(tree: &mut Tree) -> Option<usize> {
    let mut page = None;
    while let Some(intent) = tree.peek_intent() {
        if intent.kind == raw::ARGAND_INTENT_TABS {
            page = Some(intent.tab_selected().unwrap());
        }
        tree.pop_intent();
    }
    page
}

#[test]
fn tabs_select_overflow_and_configure() {
    let names = ["One", "Two", "Three"];
    let mut tree = Tree::new().unwrap();
    let tabs = tree
        .mount_tabs(
            None,
            INTERACTIVE,
            &TabsOptions {
                names: &names,
                ..TabsOptions::default()
            },
        )
        .unwrap();
    publish(&mut tree, 30, 6);
    assert_eq!(glyph(&tree, 6, 0), "T");
    press(&mut tree, 12, 0, 30);
    assert_eq!(selected(&mut tree), Some(2));

    // Narrow: Two and Three go behind the guillemet, whose list selects.
    publish(&mut tree, 12, 6);
    assert_eq!(glyph(&tree, 6, 0), "\u{bb}");
    press(&mut tree, 6, 0, 12);
    assert_eq!(
        tree.tabs(&tabs).unwrap(),
        TabsState {
            selected: 2,
            hidden: 1,
            highlighted: Some(2),
            open: true
        }
    );
    press(&mut tree, 3, 2, 12);
    assert_eq!(selected(&mut tree), Some(1));

    tree.select_tab(&tabs, 0).unwrap();
    assert_eq!(selected(&mut tree), None);
    let two = ["Left", "Right"];
    tree.configure_tabs(
        &tabs,
        &TabsOptions {
            names: &two,
            selected: 1,
            ascii: true,
            ..TabsOptions::default()
        },
    )
    .unwrap();
    publish(&mut tree, 30, 6);
    assert_eq!(glyph(&tree, 7, 0), "R");
    assert!(tree
        .configure_tabs(
            &tabs,
            &TabsOptions {
                names: &two,
                selected: 2,
                ..TabsOptions::default()
            }
        )
        .is_err());
    assert!(tree.select_tab(&tabs, 5).is_err());
}
