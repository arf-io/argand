//! Tooltips, after tests/consumer/tooltip.c.
mod common;

use argand::raw;
use argand::{BoxLayout, DispatchPolicy, Input, MountOptions, Node, Point, Tree, TooltipOptions};
use common::*;

const HOST: MountOptions = MountOptions {
    enabled: true,
    focusable: false,
    hit_testable: true,
};

fn extent(cells: u32) -> raw::ArgandExtentRange {
    raw::ArgandExtentRange { min: cells, max: cells, bounded: true }
}

fn screen(options: &TooltipOptions<'_>) -> (Tree, Node, Node, Node) {
    let mut tree = Tree::new().unwrap();
    let host = tree.mount_tooltips(None, HOST, options).unwrap();
    let layout = BoxLayout {
        kind: raw::ARGAND_BOX_LAYOUT_COLUMN,
        fallback: raw::ArgandBoxItem { columns: extent(21), rows: extent(1), ..Default::default() },
        ..Default::default()
    };
    let column = tree
        .mount_box_layout(Some(&host), MountOptions { enabled: true, focusable: false, hit_testable: false }, &layout)
        .unwrap();
    let save = tree.mount_button(Some(&column), INTERACTIVE, "Save", None).unwrap();
    let open = tree.mount_button(Some(&column), INTERACTIVE, "Open", None).unwrap();
    (tree, host, save, open)
}

fn at(tree: &mut Tree, now: u64) {
    tree.tick(now, raw::ARGAND_MOTION_FULL).unwrap();
    publish(tree, 30, 6);
}

fn rest(tree: &mut Tree, now: u64, x: i32, y: i32) {
    let pointer = raw::ArgandPointerInput {
        id: 1,
        position: Point { x, y },
        button: 0,
        pressed: 0,
        has_position: true,
        ..Default::default()
    };
    tree.dispatch(now, Input::PointerMove(pointer), DispatchPolicy::default()).unwrap();
}

#[test]
fn tooltip_rest_switch_and_leave() {
    let (mut tree, host, save, open) = screen(&TooltipOptions::default());
    tree.set_tooltip(&host, &save, "Save the file").unwrap();
    tree.set_tooltip(&host, &open, "Open").unwrap();
    at(&mut tree, 0);
    rest(&mut tree, 1_000_000, 3, 0);
    at(&mut tree, 1_000_000);
    assert_eq!(tree.tooltips(&host).unwrap().waiting, Some(save.clone()));
    at(&mut tree, 1_500_000);
    assert_eq!(tree.tooltips(&host).unwrap().showing, Some(save.clone()));
    assert_eq!(glyph(&tree, 1, 1), "S");
    rest(&mut tree, 1_600_000, 3, 1);
    at(&mut tree, 1_600_000);
    assert_eq!(tree.tooltips(&host).unwrap().showing, Some(open.clone()));
    assert_eq!(glyph(&tree, 1, 0), "O");
    rest(&mut tree, 1_700_000, 25, 4);
    at(&mut tree, 1_700_000);
    let state = tree.tooltips(&host).unwrap();
    assert_eq!((state.showing, state.waiting, state.tips), (None, None, 2));
    tree.set_tooltip(&host, &open, "").unwrap();
    assert_eq!(tree.tooltips(&host).unwrap().tips, 1);
}

#[test]
fn tooltip_below_wrapped_and_refused() {
    let (mut tree, host, save, open) = screen(&TooltipOptions { width: 8, below: true, delay_us: 10, ..Default::default() });
    tree.set_tooltip(&host, &open, "Open a file").unwrap();
    at(&mut tree, 0);
    rest(&mut tree, 100, 3, 1);
    at(&mut tree, 100);
    at(&mut tree, 110);
    assert_eq!((glyph(&tree, 1, 2), glyph(&tree, 1, 3)), ("O".to_string(), "f".to_string()));
    tree.configure_tooltips(&host, &TooltipOptions { width: 40, below: true, ..Default::default() }).unwrap();
    at(&mut tree, 200);
    assert_eq!(glyph(&tree, 8, 2), "f");
    assert!(tree.set_tooltip(&host, &host, "itself").is_err());
    assert!(tree.tooltips(&save).is_err());
}
