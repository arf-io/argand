//! The placement rule and the menu, after tests/consumer/placement.c and tests/consumer/menu.c.
mod common;

use argand::raw;
use argand::{place, DispatchPolicy, Input, MenuItem, MenuOptions, MenuState, Point, Size, Tree};
use common::*;

fn rect(x: i32, y: i32, columns: u32, rows: u32) -> raw::ArgandCellRect {
    raw::ArgandCellRect {
        origin: raw::ArgandCellPoint { x, y },
        size: raw::ArgandCellSize { columns, rows },
    }
}

fn size(columns: u32, rows: u32) -> raw::ArgandCellSize {
    raw::ArgandCellSize { columns, rows }
}

fn press(tree: &mut Tree, x: i32, y: i32) {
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
    publish(tree, 30, 10);
}

#[test]
fn placement_sides_moves_and_refusals() {
    let area = rect(0, 0, 40, 12);
    let below = place(
        rect(2, 1, 6, 1),
        size(10, 4),
        area,
        raw::ARGAND_PLACE_BELOW,
        raw::ARGAND_ALIGN_START,
    )
    .unwrap();
    assert_eq!(
        (
            below.rect.origin.x,
            below.rect.origin.y,
            below.side,
            below.moved
        ),
        (2, 2, raw::ARGAND_PLACE_BELOW, false)
    );
    let corner = place(
        rect(39, 11, 0, 0),
        size(8, 3),
        area,
        raw::ARGAND_PLACE_BELOW,
        raw::ARGAND_ALIGN_START,
    )
    .unwrap();
    assert_eq!(
        (
            corner.rect.origin.x,
            corner.rect.origin.y,
            corner.side,
            corner.moved
        ),
        (32, 8, raw::ARGAND_PLACE_ABOVE, true)
    );
    assert!(place(
        rect(0, 0, 1, 1),
        size(0, 2),
        area,
        raw::ARGAND_PLACE_BELOW,
        raw::ARGAND_ALIGN_START
    )
    .is_err());
}

#[test]
fn menu_opens_chooses_and_closes() {
    let items = [
        MenuItem { label: "File", id: 1, ..MenuItem::default() },
        MenuItem { label: "New", shortcut: "^N", depth: 1, id: 10, ..MenuItem::default() },
        MenuItem { depth: 1, separator: true, ..MenuItem::default() },
        MenuItem { label: "Recent", depth: 1, id: 12, ..MenuItem::default() },
        MenuItem { label: "a.txt", depth: 2, id: 30, checked: true, ..MenuItem::default() },
        MenuItem { label: "Help", id: 3, ..MenuItem::default() },
    ];
    let mut tree = Tree::new().unwrap();
    let menu = tree
        .mount_menu(
            None,
            INTERACTIVE,
            &MenuOptions {
                items: &items,
                ..MenuOptions::default()
            },
        )
        .unwrap();
    publish(&mut tree, 30, 10);
    assert_eq!(glyph(&tree, 1, 0), "F");
    press(&mut tree, 2, 0);
    assert_eq!(
        tree.menu(&menu).unwrap(),
        MenuState {
            open: 1,
            highlighted: None,
            active: true
        }
    );
    assert_eq!(glyph(&tree, 2, 2), "N");
    press(&mut tree, 3, 2);
    let mut chosen = None;
    while let Some(intent) = tree.peek_intent() {
        if intent.kind == raw::ARGAND_INTENT_MENU {
            chosen = Some(intent.menu_chosen().unwrap());
        }
        tree.pop_intent();
    }
    let chosen = chosen.expect("choosing New raised an intent");
    assert_eq!((chosen.id, chosen.index), (10, 1));
    assert_eq!(tree.menu(&menu).unwrap().open, 0);
    tree.open_menu_at(&menu, 28, 9).unwrap();
    assert_eq!(tree.menu(&menu).unwrap().open, 1);
    tree.close_menu(&menu).unwrap();
    let one = [MenuItem {
        label: "Go",
        id: 7,
        ..MenuItem::default()
    }];
    tree.configure_menu(
        &menu,
        &MenuOptions {
            items: &one,
            ascii: true,
            ..MenuOptions::default()
        },
    )
    .unwrap();
    tree.publish(Size {
        columns: 30,
        rows: 10,
    })
    .unwrap();
    assert_eq!(glyph(&tree, 1, 0), "G");
    let bad = [MenuItem {
        separator: true,
        ..MenuItem::default()
    }];
    assert!(tree
        .configure_menu(
            &menu,
            &MenuOptions {
                items: &bad,
                ..MenuOptions::default()
            }
        )
        .is_err());
}
