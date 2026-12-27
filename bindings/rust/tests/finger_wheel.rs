//! Fingers that scroll and zoom, after tests/consumer/finger_wheel.c.

use argand::raw;
use argand::{
    Component, Constraints, DispatchPolicy, Event, Input, Measure, MountOptions, NativeError,
    Paint, Point, Size, Tree,
};
use std::cell::RefCell;
use std::rc::Rc;

#[derive(Default)]
struct Heard {
    yields: raw::ArgandPressYield,
    kinds: Vec<raw::ArgandEventKind>,
    wheels: Vec<raw::ArgandWheelInput>,
}

struct Scrolled(Rc<RefCell<Heard>>);

const SIZE: Size = Size {
    columns: 40,
    rows: 10,
};

impl Component for Scrolled {
    fn measure(&self, _: &mut Measure<'_>, _: Constraints) -> Result<Size, NativeError> {
        Ok(SIZE)
    }

    fn paint(&self, _: &mut Paint<'_>, _: Size) -> Result<(), NativeError> {
        Ok(())
    }

    fn event(
        &mut self,
        event: &mut Event<'_>,
        reply: &mut raw::ArgandEventReply,
    ) -> Result<(), NativeError> {
        if event.phase() == raw::ARGAND_EVENT_TARGET {
            let mut heard = self.0.borrow_mut();
            heard.wheels.extend(event.wheel());
            if event.wheel().is_none() {
                heard.kinds.push(event.kind());
            }
            if event.kind() == DOWN {
                reply.capture = raw::ARGAND_CAPTURE_TAKE;
                reply.yield_ = heard.yields;
            }
        }
        Ok(())
    }
}

fn scrolled(yields: raw::ArgandPressYield) -> (Tree, Rc<RefCell<Heard>>) {
    let heard = Rc::new(RefCell::new(Heard {
        yields,
        ..Default::default()
    }));
    let mut tree = Tree::new().unwrap();
    let options = MountOptions {
        enabled: true,
        focusable: false,
        hit_testable: true,
    };
    tree.mount(None, options, Scrolled(heard.clone())).unwrap();
    tree.publish(SIZE).unwrap();
    (tree, heard)
}

fn touch(tree: &mut Tree, kind: raw::ArgandEventKind, id: u64, x: i32, y: i32) {
    let primary = raw::ARGAND_BUTTON_PRIMARY;
    let pointer = raw::ArgandPointerInput {
        id,
        position: Point { x, y },
        button: if kind == MOVE { 0 } else { primary },
        pressed: if kind == UP { 0 } else { primary },
        has_position: true,
        kind: raw::ARGAND_POINTER_FINGER,
        ..Default::default()
    };
    let input = match kind {
        DOWN => Input::PointerDown(pointer),
        MOVE => Input::PointerMove(pointer),
        _ => Input::PointerUp(pointer),
    };
    tree.dispatch(1, input, DispatchPolicy::default()).unwrap();
}

/// One finger three rows up: what was heard of it.
fn drag(tree: &mut Tree, heard: &RefCell<Heard>) -> (Vec<raw::ArgandEventKind>, i32) {
    touch(tree, DOWN, 1, 5, 8);
    touch(tree, MOVE, 1, 5, 5);
    touch(tree, UP, 1, 5, 5);
    let mut heard = heard.borrow_mut();
    let rows = std::mem::take(&mut heard.wheels);
    assert!(rows.iter().all(|wheel| wheel.cells));
    (
        std::mem::take(&mut heard.kinds),
        rows.iter().map(|wheel| wheel.dy).sum(),
    )
}

const DOWN: raw::ArgandEventKind = raw::ARGAND_EVENT_POINTER_DOWN;
const MOVE: raw::ArgandEventKind = raw::ARGAND_EVENT_POINTER_MOVE;
const UP: raw::ArgandEventKind = raw::ARGAND_EVENT_POINTER_UP;
const GONE: raw::ArgandEventKind = raw::ARGAND_EVENT_POINTER_CANCEL;

fn wheel(scroll: raw::ArgandFingerScroll, pinch: bool) -> raw::ArgandFingerWheel {
    raw::ArgandFingerWheel { scroll, pinch }
}

#[test]
fn every_choice_and_a_change_between_them() {
    let (mut tree, heard) = scrolled(raw::ARGAND_PRESS_YIELDS);
    let set = tree.finger_wheel();
    assert!(set.scroll == raw::ARGAND_FINGER_SCROLL_OFF && !set.pinch);
    assert_eq!(drag(&mut tree, &heard), (vec![DOWN, MOVE, UP], 0));

    tree.set_finger_wheel(wheel(raw::ARGAND_FINGER_SCROLL_ONE, false))
        .unwrap();
    assert_eq!(drag(&mut tree, &heard), (vec![DOWN, GONE], 3));

    tree.set_finger_wheel(wheel(raw::ARGAND_FINGER_SCROLL_TWO, true))
        .unwrap();
    assert!(tree.finger_wheel().pinch);
    assert_eq!(drag(&mut tree, &heard), (vec![DOWN, MOVE, UP], 0));
    touch(&mut tree, DOWN, 1, 10, 5);
    touch(&mut tree, DOWN, 2, 20, 5);
    touch(&mut tree, MOVE, 1, 5, 5);
    touch(&mut tree, MOVE, 2, 25, 5);
    touch(&mut tree, UP, 1, 5, 5);
    touch(&mut tree, UP, 2, 25, 5);
    let zooms = std::mem::take(&mut *heard.borrow_mut()).wheels;
    let zooms: Vec<_> = zooms
        .iter()
        .filter(|wheel| wheel.modifiers & raw::ARGAND_MOD_CONTROL != 0)
        .map(|wheel| (wheel.dy, wheel.cells))
        .collect();
    assert_eq!(zooms, [(-1, false); 3]);

    heard.borrow_mut().yields = raw::ARGAND_PRESS_YIELDS;
    tree.set_finger_wheel(Default::default()).unwrap();
    assert_eq!(drag(&mut tree, &heard), (vec![DOWN, MOVE, UP], 0));
}

#[test]
fn a_press_that_keeps_its_finger() {
    let (mut tree, heard) = scrolled(raw::ARGAND_PRESS_KEEPS);
    tree.set_finger_wheel(wheel(raw::ARGAND_FINGER_SCROLL_ONE, false))
        .unwrap();
    assert_eq!(drag(&mut tree, &heard), (vec![DOWN, MOVE, UP], 0));
    assert!(tree.set_finger_wheel(wheel(3, false)).is_err());
    assert_eq!(tree.finger_wheel().scroll, raw::ARGAND_FINGER_SCROLL_ONE);
}
