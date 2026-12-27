//! Gestures of the fingers on a component, after tests/consumer/fingers.c.

use argand::raw;
use argand::{
    Component, Constraints, DispatchPolicy, Event, Fingers, Input, Measure, MountOptions,
    NativeError, Paint, Point, Size, Tree,
};
use std::cell::RefCell;
use std::rc::Rc;

#[derive(Default)]
struct Heard {
    fingers: Fingers,
    reports: Vec<raw::ArgandFingersReport>,
    pointers: Vec<raw::ArgandPointerInput>,
    long_presses: u32,
}

struct Touched(Rc<RefCell<Heard>>);

const SIZE: Size = Size {
    columns: 40,
    rows: 10,
};

impl Component for Touched {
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
            heard.pointers.extend(event.pointer());
            if event.kind() == raw::ARGAND_EVENT_POINTER_DOWN {
                reply.capture = raw::ARGAND_CAPTURE_TAKE;
            }
            let report = heard.fingers.event(event)?;
            heard.reports.push(report);
            reply.next = report.next;
        }
        Ok(())
    }

    fn update(&mut self, info: raw::ArgandUpdateInfo) -> Result<raw::ArgandUpdateReply, NativeError> {
        let mut heard = self.0.borrow_mut();
        let report = heard.fingers.tick(info.now)?;
        heard.long_presses += u32::from(report.long_press);
        Ok(raw::ArgandUpdateReply {
            invalidate: raw::ARGAND_INVALIDATE_NONE,
            next: report.next,
        })
    }
}

fn touched(fingers: Fingers) -> (Tree, Rc<RefCell<Heard>>) {
    let heard = Rc::new(RefCell::new(Heard {
        fingers,
        ..Default::default()
    }));
    let mut tree = Tree::new().unwrap();
    let options = MountOptions {
        enabled: true,
        focusable: false,
        hit_testable: true,
    };
    tree.mount(None, options, Touched(heard.clone())).unwrap();
    tree.publish(SIZE).unwrap();
    (tree, heard)
}

fn touch(tree: &mut Tree, at: u64, kind: raw::ArgandEventKind, id: u64, x: i32) {
    let primary = raw::ARGAND_BUTTON_PRIMARY;
    let mut pointer = raw::ArgandPointerInput {
        id,
        position: Point { x, y: 5 },
        button: primary,
        pressed: primary,
        has_position: true,
        kind: raw::ARGAND_POINTER_FINGER,
        pressure: 0.5,
        ..Default::default()
    };
    let input = match kind {
        raw::ARGAND_EVENT_POINTER_DOWN => {
            pointer.dx = 0.25;
            Input::PointerDown(pointer)
        }
        raw::ARGAND_EVENT_POINTER_MOVE => {
            pointer.button = 0;
            Input::PointerMove(pointer)
        }
        _ => {
            pointer.pressed = 0;
            Input::PointerUp(pointer)
        }
    };
    tree.dispatch(at, input, DispatchPolicy::default()).unwrap();
}

const DOWN: raw::ArgandEventKind = raw::ARGAND_EVENT_POINTER_DOWN;
const MOVE: raw::ArgandEventKind = raw::ARGAND_EVENT_POINTER_MOVE;
const UP: raw::ArgandEventKind = raw::ARGAND_EVENT_POINTER_UP;

#[test]
fn two_fingers_move_and_pinch() {
    let (mut tree, heard) = touched(Fingers::default());
    touch(&mut tree, 1, DOWN, 1, 10);
    touch(&mut tree, 2, DOWN, 2, 20);
    touch(&mut tree, 3, MOVE, 2, 30);
    touch(&mut tree, 4, UP, 1, 10);
    touch(&mut tree, 5, UP, 2, 30);
    let heard = heard.borrow();
    let moved = heard.reports[2];
    assert!((moved.pinch - 2.0).abs() < 1e-9);
    assert_eq!((moved.count, moved.pan_x, moved.turn), (2, 5.0, 0.0));
    assert!(heard
        .reports
        .iter()
        .all(|report| !report.long_press && report.swipe == raw::ARGAND_SWIPE_NONE));
    let second = heard.pointers[1];
    assert_eq!(
        (second.id, second.kind, second.pressure, second.dx),
        (2, raw::ARGAND_POINTER_FINGER, 0.5, 0.25)
    );
}

#[test]
fn one_finger_presses_long_and_swipes() {
    let (mut tree, heard) = touched(Fingers::default());
    touch(&mut tree, 1_000_000, DOWN, 1, 5);
    let next = heard.borrow().reports[0].next;
    assert_eq!((next.scheduled, next.at), (true, 1_500_000));
    tree.tick(1_499_999, raw::ARGAND_MOTION_FULL).unwrap();
    assert_eq!(heard.borrow().long_presses, 0);
    tree.tick(1_500_000, raw::ARGAND_MOTION_FULL).unwrap();
    assert_eq!(heard.borrow().long_presses, 1);
    touch(&mut tree, 1_600_000, UP, 1, 5);
    touch(&mut tree, 2_000_000, DOWN, 2, 5);
    touch(&mut tree, 2_100_000, UP, 2, 30);
    assert_eq!(
        heard.borrow().reports.last().unwrap().swipe,
        raw::ARGAND_SWIPE_RIGHT
    );
}

#[test]
fn gestures_can_be_left_out() {
    let options = raw::ArgandFingersOptions {
        no_pinch: true,
        ..Default::default()
    };
    let (mut tree, heard) = touched(Fingers::new(options));
    touch(&mut tree, 1, DOWN, 1, 10);
    touch(&mut tree, 2, DOWN, 2, 20);
    touch(&mut tree, 3, MOVE, 2, 30);
    let mut heard = heard.borrow_mut();
    assert_eq!((heard.reports[2].pinch, heard.reports[2].pan_x), (1.0, 5.0));
    heard.fingers.options.swipe_rows = -1.0;
    assert!(heard.fingers.tick(4).is_err());
}
