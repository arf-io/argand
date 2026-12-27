//! Toasts, after tests/consumer/toasts.c.
mod common;

use argand::raw;
use argand::{DispatchPolicy, Input, Point, Toast, ToastsOptions, ToastsState, Tree};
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
}

fn events(tree: &mut Tree) -> Vec<(raw::ArgandNotificationEventKind, u64, u64)> {
    let mut found = Vec::new();
    while let Some(intent) = tree.peek_event_intent() {
        if intent.intent.kind == raw::ARGAND_INTENT_NOTIFICATION {
            let event = intent.notification_event().unwrap();
            found.push((event.kind, event.notification, event.action));
        }
        tree.pop_intent();
    }
    found
}

#[test]
fn toasts_stack_wait_and_configure() {
    let mut tree = Tree::new().unwrap();
    let mount = argand::MountOptions { enabled: true, focusable: false, hit_testable: true };
    let node = tree.mount_toasts(None, mount, &ToastsOptions { gap: 1, margin: 1, ..Default::default() }).unwrap();
    tree.mount_button(Some(&node), INTERACTIVE, "under", None).unwrap();
    let mut newest = None;
    for (index, title) in ["One", "Two", "Three", "Four"].iter().enumerate() {
        let actions: &[(u64, &str)] = if index == 3 { &[(7, "Show")] } else { &[] };
        let card = Toast { id: index as u64 + 1, title, actions, columns: 20, ..Default::default() };
        newest = Some(tree.post_toast(&node, &card, 0).unwrap());
    }
    publish(&mut tree, 60, 24);
    assert_eq!(tree.toasts(&node).unwrap(), ToastsState { shown: 3, waiting: 1 });
    assert_eq!(glyph(&tree, 1, 0), "u");
    // The newest card is lowest; its action row is second from its bottom, Dismiss is last.
    let bounds = tree.geometry(&newest.unwrap()).unwrap().bounds;
    let bottom = bounds.origin.y + bounds.size.rows as i32;
    press(&mut tree, bounds.origin.x + 1, bottom - 2);
    assert_eq!(events(&mut tree), [(raw::ARGAND_NOTIFICATION_PERFORMED, 4, 7)]);
    press(&mut tree, bounds.origin.x + 1, bottom - 1);
    assert_eq!(events(&mut tree), [(raw::ARGAND_NOTIFICATION_DISMISSED_EVENT, 4, 0)]);
    publish(&mut tree, 60, 24);
    assert_eq!(tree.toasts(&node).unwrap(), ToastsState { shown: 3, waiting: 0 });
    tree.post_toast(&node, &Toast { id: 9, title: "Brief", columns: 20, ..Default::default() }, 1000).unwrap();
    assert_eq!(tree.toasts(&node).unwrap(), ToastsState { shown: 3, waiting: 1 });
    tree.configure_toasts(&node, &ToastsOptions { corner: raw::ARGAND_TOASTS_TOP_START, shown: 1, ..Default::default() })
        .unwrap();
    publish(&mut tree, 60, 24);
    assert_eq!(tree.toasts(&node).unwrap(), ToastsState { shown: 1, waiting: 3 });
    assert!(tree.post_toast(&node, &Toast::default(), 0).is_err());
}
