//! Popovers, after tests/consumer/popover.c.
mod common;

use argand::raw;
use argand::{BoxLayout, DispatchPolicy, Input, MountOptions, Point, Popover, Size, Tree};
use common::*;

fn extent(cells: u32) -> raw::ArgandExtentRange {
    raw::ArgandExtentRange { min: cells, max: cells, bounded: true }
}

#[test]
fn popover_beside_its_anchor_and_closing() {
    let mut tree = Tree::new().unwrap();
    let quiet = MountOptions { enabled: true, focusable: false, hit_testable: false };
    let stack = tree.mount_modal_stack(None, quiet).unwrap();
    let layout = BoxLayout {
        kind: raw::ARGAND_BOX_LAYOUT_COLUMN,
        fallback: raw::ArgandBoxItem { columns: extent(10), rows: extent(1), ..Default::default() },
        ..Default::default()
    };
    let column = tree.mount_box_layout(Some(&stack), quiet, &layout).unwrap();
    let save = tree.mount_button(Some(&column), INTERACTIVE, "Save", None).unwrap();
    let open = tree.mount_button(Some(&column), INTERACTIVE, "Open", None).unwrap();
    let pop = tree.push_popover(&stack, &Popover { anchor: Some(&save), ..Default::default() }).unwrap();
    assert!(tree.popover_placed(&pop).unwrap().is_none());
    let yes = tree.mount_button(Some(&pop), INTERACTIVE, "Yes", None).unwrap();
    publish(&mut tree, 30, 8);
    let placed = tree.popover_placed(&pop).unwrap().unwrap();
    assert_eq!((placed.rect.origin.x, placed.rect.origin.y, placed.side), (0, 1, raw::ARGAND_PLACE_BELOW));
    assert_eq!(glyph(&tree, 1, 1), "Y");
    assert_eq!(tree.focus(), Some(yes));
    let right = Popover { anchor: Some(&open), side: raw::ARGAND_PLACE_RIGHT, size: Size { columns: 12, rows: 0 }, ..Default::default() };
    tree.set_popover(&pop, &right).unwrap();
    publish(&mut tree, 30, 8);
    let placed = tree.popover_placed(&pop).unwrap().unwrap();
    assert_eq!((placed.rect.origin.x, placed.rect.origin.y, placed.rect.size.columns), (10, 1, 12));
    let pointer = raw::ArgandPointerInput {
        id: 1,
        position: Point { x: 25, y: 6 },
        button: raw::ARGAND_BUTTON_PRIMARY,
        pressed: raw::ARGAND_BUTTON_PRIMARY,
        has_position: true,
        ..Default::default()
    };
    tree.dispatch(0, Input::PointerDown(pointer), DispatchPolicy::default()).unwrap();
    assert_eq!(tree.peek_intent().map(|intent| intent.kind), Some(raw::ARGAND_INTENT_MODAL_DISMISS));
    assert!(tree.set_popover(&pop, &Popover { anchor: Some(&pop), ..Default::default() }).is_err());
    assert!(tree.dismiss_modal(&stack, false).unwrap());
}
