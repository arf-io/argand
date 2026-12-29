//! The command palette, after tests/consumer/palette_command.c.
mod common;

use argand::raw;
use argand::{DispatchPolicy, Input, MenuItem, PaletteCommandOptions, PaletteCommandState, Tree};
use common::*;

fn key(tree: &mut Tree, key: u32) {
    let key = raw::ArgandKeyInput { key, modifiers: 0, state: raw::ARGAND_KEY_PRESS, place: 0 };
    tree.dispatch(0, Input::Key { key, text: "" }, DispatchPolicy::default()).unwrap();
}

fn chosen(tree: &mut Tree) -> Option<(u64, usize)> {
    let mut found = None;
    while let Some(intent) = tree.peek_intent() {
        if intent.kind == raw::ARGAND_INTENT_MENU {
            let chosen = intent.menu_chosen().unwrap();
            found = Some((chosen.id, chosen.index));
        }
        tree.pop_intent();
    }
    found
}

#[test]
fn palette_command_matches_chooses_and_configures() {
    let items = [
        MenuItem { label: "File", ..Default::default() },
        MenuItem { label: "New", shortcut: "Ctrl+N", depth: 1, id: 1, ..Default::default() },
        MenuItem { label: "Save", depth: 1, id: 2, ..Default::default() },
        MenuItem { label: "Save As", depth: 1, id: 3, ..Default::default() },
        MenuItem { label: "View", ..Default::default() },
        MenuItem { label: "Zoom", depth: 1, disabled: true, ..Default::default() },
        MenuItem { label: "In", depth: 2, id: 5, ..Default::default() },
        MenuItem { label: "Help", id: 6, ..Default::default() },
    ];
    let mut tree = Tree::new().unwrap();
    let options = PaletteCommandOptions { items: &items, placeholder: "Find", ascii: true, ..Default::default() };
    let node = tree.mount_palette_command(None, INTERACTIVE, &options).unwrap();
    publish(&mut tree, 40, 10);
    tree.set_focus(Some(&node)).unwrap();
    let state = |matches, highlighted| PaletteCommandState { commands: 5, matches, highlighted };
    assert_eq!(tree.palette_command(&node).unwrap(), state(5, Some(1)));
    tree.set_palette_query(&node, "sav").unwrap();
    assert_eq!(tree.palette_matches(&node).unwrap(), [2, 3]);
    tree.dispatch(0, Input::Text("a"), DispatchPolicy::default()).unwrap();
    assert_eq!(tree.palette_query(&node).unwrap(), "sava");
    key(&mut tree, raw::ARGAND_KEY_BACKSPACE);
    key(&mut tree, raw::ARGAND_KEY_DOWN);
    key(&mut tree, raw::ARGAND_KEY_ENTER);
    assert_eq!(chosen(&mut tree), Some((3, 3)));
    tree.set_palette_query(&node, "zi").unwrap();
    assert_eq!(tree.palette_command(&node).unwrap(), state(1, None));
    let zip = [MenuItem { label: "Zip", id: 9, ..Default::default() }];
    tree.configure_palette_command(&node, &PaletteCommandOptions { items: &zip, ..Default::default() }).unwrap();
    assert_eq!(
        tree.palette_command(&node).unwrap(),
        PaletteCommandState { commands: 1, matches: 1, highlighted: Some(0) }
    );
    assert!(tree.set_palette_query(&node, "two\nlines").is_err());
    let deep = [MenuItem { label: "Deep", depth: 1, ..Default::default() }];
    assert!(tree.configure_palette_command(&node, &PaletteCommandOptions { items: &deep, ..Default::default() }).is_err());
    assert_eq!(tree.palette_query(&node).unwrap(), "zi");
}
