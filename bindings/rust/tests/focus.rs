//! Tab through what a component draws, after `tests/consumer/focus_stops.c`.

mod common;

use argand::{
    finger_cells, focus_mark, key_hints, raw, Component, Constraints, DispatchPolicy, Event,
    FocusOptions, FocusReveal, FocusStop, Input, KeyHint, Label, Measure, NativeError, Node, Paint,
    Point, Rect, Rgba, Size, Tree,
};
use common::*;
use std::cell::{Cell, RefCell};
use std::rc::Rc;

/// Buttons in a row, one in each section; what Tab asks for is shown later.
struct Buttons {
    shown: Rc<Cell<i32>>,
    pressed: Rc<RefCell<Vec<i32>>>,
}

fn button(section: i32) -> FocusStop {
    FocusStop {
        bounds: Rect {
            origin: Point {
                x: section * 6,
                y: 0,
            },
            size: Size {
                columns: 4,
                rows: 1,
            },
        },
        id: 7,
        data: section,
        section,
        kind: raw::ARGAND_STOP_CLICK,
    }
}

impl Component for Buttons {
    fn measure(&self, _: &mut Measure<'_>, _: Constraints) -> Result<Size, NativeError> {
        Ok(SIZE)
    }

    fn paint(&self, context: &mut Paint<'_>, _: Size) -> Result<(), NativeError> {
        let refused = context.stop(&FocusStop {
            kind: 99,
            ..button(0)
        });
        assert_eq!(
            refused.unwrap_err().code() as raw::ArgandResult,
            raw::ARGAND_RESULT_INVALID_ARGUMENT
        );
        for section in 0..self.shown.get() {
            context.stop(&button(section))?;
        }
        Ok(())
    }

    fn event(
        &mut self,
        event: &mut Event<'_>,
        reply: &mut raw::ArgandEventReply,
    ) -> Result<(), NativeError> {
        if event.kind() == raw::ARGAND_EVENT_POINTER_DOWN {
            if let Some(at) = event.local_position() {
                self.pressed.borrow_mut().push(at.x);
                reply.consume = true;
            }
        }
        Ok(())
    }
}

const SIZE: Size = Size {
    columns: 20,
    rows: 2,
};

fn press(tree: &mut Tree, now: &mut u64, key: u32, modifiers: u32) -> bool {
    *now += 1000;
    let policy = DispatchPolicy {
        reserved: &[],
        traverse_focus: true,
        clipboard: false,
    };
    let key = raw::ArgandKeyInput {
        key,
        modifiers,
        state: raw::ARGAND_KEY_PRESS,
        place: 0,
    };
    let done = tree
        .dispatch(*now, Input::Key { key, text: "" }, policy)
        .unwrap();
    tree.publish(SIZE).unwrap();
    done.consumed
}

fn at(tree: &Tree, node: &Node) -> Option<i32> {
    let (on, stop) = tree.focus_stop()?;
    assert!(on == *node && stop.id == 7 && stop.section == stop.data);
    Some(stop.data)
}

#[test]
fn tab_goes_from_button_to_button_and_enter_presses() {
    let shown = Rc::new(Cell::new(2));
    let pressed = Rc::new(RefCell::new(Vec::new()));
    let mut tree = Tree::new().unwrap();
    let buttons = Buttons {
        shown: Rc::clone(&shown),
        pressed: Rc::clone(&pressed),
    };
    let node = tree.mount(None, INTERACTIVE, buttons).unwrap();
    tree.publish(SIZE).unwrap();
    let (more, wanted) = (Rc::clone(&shown), Rc::new(Cell::new(0)));
    let asked = Rc::clone(&wanted);
    tree.set_focus_reveal(
        &node,
        Some(move |reveal: FocusReveal| {
            let next = !reveal.reverse && reveal.from == 1 && more.get() == 2;
            if next && !reveal.asking {
                asked.set(asked.get() + 1);
            }
            next.then_some(2)
        }),
    )
    .unwrap();
    tree.set_focus_options(&FocusOptions {
        leaves: true,
        ..FocusOptions::default()
    })
    .unwrap();
    assert!(tree.focus_options().leaves);
    tree.focus_outside().unwrap();
    let mut now = 0;
    assert_eq!(at(&tree, &node), None);
    assert!(press(&mut tree, &mut now, raw::ARGAND_KEY_TAB, 0));
    assert_eq!(at(&tree, &node), Some(0));
    assert!(tree.focus_by_key());
    assert!(press(&mut tree, &mut now, raw::ARGAND_KEY_TAB, 0));
    assert_eq!(at(&tree, &node), Some(1));
    assert!(press(&mut tree, &mut now, raw::ARGAND_KEY_ENTER, 0));
    assert_eq!(pressed.borrow().len(), 1);
    assert!((6..10).contains(&pressed.borrow()[0]));

    // The third is not shown yet: Tab does not leave, and comes to it when it is there.
    assert!(!tree.tab_leaves(false).unwrap());
    assert_eq!(wanted.get(), 0);
    assert!(press(&mut tree, &mut now, raw::ARGAND_KEY_TAB, 0));
    assert_eq!(wanted.get(), 1);
    shown.set(3);
    tree.invalidate(&node, raw::ARGAND_INVALIDATE_PAINT)
        .unwrap();
    tree.publish(SIZE).unwrap();
    assert_eq!(at(&tree, &node), Some(2));
    assert!(tree.tab_leaves(false).unwrap());
    assert!(!press(&mut tree, &mut now, raw::ARGAND_KEY_TAB, 0));
    assert_eq!(at(&tree, &node), None);
    assert!(press(
        &mut tree,
        &mut now,
        raw::ARGAND_KEY_TAB,
        raw::ARGAND_MOD_SHIFT
    ));
    assert_eq!(at(&tree, &node), Some(2));
}

#[test]
fn a_node_says_what_it_does_with_tab() {
    let mut tree = Tree::new().unwrap();
    let node = tree
        .mount(
            None,
            INTERACTIVE,
            Buttons {
                shown: Rc::default(),
                pressed: Rc::default(),
            },
        )
        .unwrap();
    assert_eq!(tree.tab(&node).unwrap(), raw::ARGAND_TAB_AUTOMATIC);
    tree.set_tab(&node, raw::ARGAND_TAB_PASSED).unwrap();
    assert_eq!(tree.tab(&node).unwrap(), raw::ARGAND_TAB_PASSED);
    assert!(tree.set_tab(&node, 99).is_err());
    let refused = FocusOptions {
        mark: 99,
        ..FocusOptions::default()
    };
    assert!(tree.set_focus_options(&refused).is_err());
    let calm = FocusOptions {
        accent: Rgba::opaque(200, 220, 120),
        ascii: true,
        ..FocusOptions::default()
    };
    tree.set_focus_options(&calm).unwrap();
    let now = tree.focus_options();
    assert!(now.ascii && now.accent.green == 220 && now.accent.alpha == 255);
    tree.set_focus_reveal(&node, None::<fn(FocusReveal) -> Option<i32>>)
        .unwrap();
}

#[test]
fn a_mark_has_a_name() {
    assert_eq!(focus_mark("edge").unwrap(), raw::ARGAND_FOCUS_MARK_EDGE);
    assert_eq!(focus_mark("strong").unwrap(), raw::ARGAND_FOCUS_MARK_EDGE);
    assert_eq!(
        focus_mark("calm").unwrap(),
        raw::ARGAND_FOCUS_MARK_AUTOMATIC
    );
    assert_eq!(focus_mark("none").unwrap(), raw::ARGAND_FOCUS_MARK_NONE);
    assert!(focus_mark("bold").is_err());
    assert!(focus_mark("ed\0ge").is_err());
}

const LOW: Size = Size {
    columns: 20,
    rows: 3,
};

fn hints(text: &str) -> (Tree, Node) {
    let mut tree = Tree::new().unwrap();
    let label = Label {
        text,
        keys: true,
        style: raw::ArgandLabelStyle {
            width: raw::ArgandWidthPolicy {
                ambiguous: raw::ARGAND_WIDTH_ONE,
                emoji: raw::ARGAND_WIDTH_TWO,
            },
            tab_stop: 4,
            ..Default::default()
        },
        ..Label::default()
    };
    let node = tree.mount_label_with(None, INTERACTIVE, &label).unwrap();
    tree.publish(LOW).unwrap();
    (tree, node)
}

fn click(tree: &mut Tree, x: i32, y: i32) -> Option<(char, u32)> {
    let pointer = raw::ArgandPointerInput {
        id: 1,
        position: Point { x, y },
        button: raw::ARGAND_BUTTON_PRIMARY,
        pressed: raw::ARGAND_BUTTON_PRIMARY,
        has_position: true,
        modifiers: 0,
        ..Default::default()
    };
    let released = raw::ArgandPointerInput {
        pressed: 0,
        ..pointer
    };
    for input in [Input::PointerDown(pointer), Input::PointerUp(released)] {
        tree.dispatch(0, input, DispatchPolicy::default()).unwrap();
    }
    tree.publish(LOW).unwrap();
    pressed(tree)
}

fn pressed(tree: &mut Tree) -> Option<(char, u32)> {
    let (key, text) = tree.take_pressed_key()?;
    let typed = char::from_u32(key.key).unwrap();
    assert_eq!(key.state, raw::ARGAND_KEY_PRESS);
    assert!(key.modifiers != 0 || text == typed.to_string());
    Some((typed, key.modifiers))
}

#[test]
fn a_line_of_hints_is_read() {
    let hint = |begin, end, key, modifiers, more| KeyHint {
        begin,
        end,
        key,
        modifiers,
        more,
    };
    assert_eq!(
        key_hints("← back   ctrl+s save   1-9 colour").unwrap(),
        [
            hint(0, 8, raw::ARGAND_KEY_LEFT, 0, 0),
            hint(11, 22, 's' as u32, raw::ARGAND_MOD_CONTROL, 0),
            hint(25, 35, '1' as u32, 0, 8)
        ]
    );
    assert_eq!(key_hints("only words").unwrap(), []);
    let bounds = button(0).bounds;
    let stop = hint(0, 6, 'n' as u32, 0, 0).stop(bounds);
    assert_eq!((stop.kind, stop.data), (raw::ARGAND_STOP_KEY, 'n' as i32));
    assert_eq!((stop.id, stop.bounds), (0, bounds));
}

#[test]
fn each_hint_of_a_label_can_be_pressed() {
    let (mut tree, node) = hints("n next   1-9 it");
    assert!(tree.take_pressed_key().is_none());
    assert_eq!(click(&mut tree, 1, 0), Some(('n', 0)));
    assert_eq!(click(&mut tree, 10, 0), Some(('1', 0)));
    assert_eq!(click(&mut tree, 10, 0), Some(('2', 0)));
    assert_eq!(click(&mut tree, 7, 0), None);
    let (on, stop) = tree.stop_at(Point { x: 1, y: 0 }).unwrap();
    assert!(on == node && stop.unwrap().data == 'n' as i32);
    assert!(tree.stop_at(Point { x: 7, y: 0 }).is_none());
    let mut now = 0;
    press(&mut tree, &mut now, raw::ARGAND_KEY_TAB, 0);
    press(&mut tree, &mut now, raw::ARGAND_KEY_ENTER, 0);
    assert_eq!(pressed(&mut tree), Some(('n', 0)));
}

#[test]
fn a_finger_has_more_of_a_hint() {
    let (mut tree, _) = hints("q");
    let finger = finger_cells(raw::ARGAND_FINGER_PIXELS.into(), 9.0, 18.0);
    let (none, wide) = (
        Size::default(),
        Size {
            columns: 5,
            rows: 3,
        },
    );
    assert_eq!(finger, wide);
    for (size, want) in [(none, None), (finger, Some(('q', 0))), (none, None)] {
        tree.set_finger_size(size).unwrap();
        assert_eq!(tree.finger_size(), size);
        assert_eq!(click(&mut tree, 4, 2), want);
    }
    let huge = Size {
        columns: 1000,
        rows: 3,
    };
    assert!(tree.set_finger_size(huge).is_err());
}

/// Presses a key when it is clicked, as a screen within a component does.
struct Presses;

impl Component for Presses {
    fn measure(&self, _: &mut Measure<'_>, _: Constraints) -> Result<Size, NativeError> {
        Ok(LOW)
    }

    fn paint(&self, _: &mut Paint<'_>, _: Size) -> Result<(), NativeError> {
        Ok(())
    }

    fn event(
        &mut self,
        event: &mut Event<'_>,
        reply: &mut raw::ArgandEventReply,
    ) -> Result<(), NativeError> {
        if event.kind() == raw::ARGAND_EVENT_POINTER_DOWN {
            reply.consume = true;
            event.press_key(&raw::ArgandKeyInput {
                key: 'x' as u32,
                modifiers: raw::ARGAND_MOD_CONTROL,
                state: raw::ARGAND_KEY_PRESS,
                place: 0,
            })?;
        }
        Ok(())
    }
}

#[test]
fn a_component_presses_a_key() {
    let mut tree = Tree::new().unwrap();
    tree.mount(None, INTERACTIVE, Presses).unwrap();
    tree.publish(LOW).unwrap();
    assert_eq!(click(&mut tree, 1, 1), Some(('x', raw::ARGAND_MOD_CONTROL)));
}
