//! After tests/consumer/keys_down.c.

use argand::raw;
use argand::{
    Component, Constraints, DispatchPolicy, Event, Input, KeysDown, Measure, MountOptions,
    NativeError, Paint, Size, Tree,
};
use std::cell::RefCell;
use std::rc::Rc;

#[derive(Default)]
struct Heard {
    keys: Vec<(char, u32, raw::ArgandKeyState, usize)>,
    updated: usize,
}

struct Listener(Rc<RefCell<Heard>>);

impl Component for Listener {
    fn measure(&self, _: &mut Measure<'_>, _: Constraints) -> Result<Size, NativeError> {
        Ok(Size {
            columns: 1,
            rows: 1,
        })
    }

    fn update(
        &mut self,
        info: raw::ArgandUpdateInfo,
    ) -> Result<raw::ArgandUpdateReply, NativeError> {
        self.0.borrow_mut().updated = KeysDown::at_update(&info).len();
        Ok(raw::ArgandUpdateReply {
            invalidate: raw::ARGAND_INVALIDATE_NONE,
            next: raw::ArgandDeadline {
                scheduled: false,
                at: 0,
            },
        })
    }

    fn paint(&self, _: &mut Paint<'_>, _: Size) -> Result<(), NativeError> {
        Ok(())
    }

    fn event(
        &mut self,
        event: &mut Event<'_>,
        _: &mut raw::ArgandEventReply,
    ) -> Result<(), NativeError> {
        if event.phase() == raw::ARGAND_EVENT_TARGET {
            if let Some(key) = event.key() {
                let down = event.keys_down().len();
                self.0.borrow_mut().keys.push((
                    char::from_u32(key.key).unwrap(),
                    key.place,
                    key.state,
                    down,
                ));
            }
        }
        Ok(())
    }
}

fn press(tree: &mut Tree, at: u64, key: char, place: u32, state: raw::ArgandKeyState) {
    let key = raw::ArgandKeyInput {
        key: u32::from(key),
        modifiers: 0,
        state,
        place,
    };
    tree.dispatch(at, Input::Key { key, text: "" }, DispatchPolicy::default())
        .unwrap();
}

#[test]
fn the_keys_that_are_down_are_known_together() {
    let heard = Rc::new(RefCell::new(Heard::default()));
    let mut tree = Tree::new().unwrap();
    let options = MountOptions {
        enabled: true,
        focusable: true,
        hit_testable: false,
    };
    let node = tree.mount(None, options, Listener(heard.clone())).unwrap();
    tree.publish(Size {
        columns: 4,
        rows: 1,
    })
    .unwrap();
    tree.set_focus(Some(&node)).unwrap();
    let (w, d) = (u32::from('w'), u32::from('d'));

    press(&mut tree, 1, 'x', 0, raw::ARGAND_KEY_PRESS);
    assert!(tree.keys_down().is_empty() && !tree.key_releases());
    tree.set_key_releases(true).unwrap();
    assert!(tree.key_releases());
    heard.borrow_mut().keys.clear();
    // A French keyboard: Z is where W is.
    press(&mut tree, 2, 'z', w, raw::ARGAND_KEY_PRESS);
    press(&mut tree, 3, 'd', d, raw::ARGAND_KEY_PRESS);
    let down = tree.keys_down();
    assert_eq!(
        (down.len(), down[0].key, down[0].place, down[0].since),
        (2, u32::from('z'), w, 2)
    );
    assert!(
        down.has(u32::from('z'))
            && down.has_place(w)
            && !down.has(w)
            && !down.has_place(u32::from('z'))
    );
    tree.tick(4, raw::ARGAND_MOTION_FULL).unwrap();
    assert_eq!(heard.borrow().updated, 2);
    // It types something else by now.
    press(&mut tree, 5, 'Z', w, raw::ARGAND_KEY_RELEASE);
    tree.let_go_keys(6).unwrap();
    assert!(tree.keys_down().is_empty());
    assert_eq!(
        heard.borrow().keys,
        [
            ('z', w, raw::ARGAND_KEY_PRESS, 1),
            ('d', d, raw::ARGAND_KEY_PRESS, 2),
            ('z', w, raw::ARGAND_KEY_RELEASE, 1),
            ('d', d, raw::ARGAND_KEY_RELEASE, 0)
        ]
    );

    tree.set_key_releases(false).unwrap();
    tree.set_key_hold(raw::ArgandKeyHold {
        repeats: true,
        first_us: 500_000,
        next_us: 0,
    })
    .unwrap();
    assert!(tree.key_hold().repeats && tree.key_hold().first_us == 500_000);
    press(&mut tree, 1_000_000, 'a', 0, raw::ARGAND_KEY_PRESS);
    tree.tick(1_499_999, raw::ARGAND_MOTION_FULL).unwrap();
    assert!(tree.keys_down().has_place(u32::from('a')));
    tree.tick(1_500_000, raw::ARGAND_MOTION_FULL).unwrap();
    assert!(tree.keys_down().is_empty());
}
