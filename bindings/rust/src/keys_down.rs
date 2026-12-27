use std::ops::Deref;

use crate::component::Event;
use crate::tree::Tree;
use crate::{raw, CallError};

/// The keys that are down, the oldest first. `place` is where a key is: the key that is there on a US keyboard, in lower
/// case, or zero when the host does not know.
#[derive(Clone, Copy)]
pub struct KeysDown<'a>(&'a [raw::ArgandHeldKey]);

impl<'a> KeysDown<'a> {
    fn new(view: raw::ArgandKeysView) -> Self {
        Self(match view.count {
            0 => &[],
            count => unsafe { std::slice::from_raw_parts(view.keys, count) },
        })
    }

    /// The keys an update was given: for the component with the focus and those around it.
    pub fn at_update(info: &'a raw::ArgandUpdateInfo) -> Self {
        Self::new(info.keys)
    }

    /// Whether a key is down, by what it types.
    pub fn has(&self, key: u32) -> bool {
        self.0.iter().any(|held| held.key == key)
    }

    /// Whether a key is down, by where it is. A key whose place nobody said is where it types.
    pub fn has_place(&self, place: u32) -> bool {
        self.0.iter().any(|held| {
            place
                == if held.place == 0 {
                    held.key
                } else {
                    held.place
                }
        })
    }
}

impl Deref for KeysDown<'_> {
    type Target = [raw::ArgandHeldKey];

    fn deref(&self) -> &Self::Target {
        self.0
    }
}

impl Event<'_> {
    /// The keys that are down now.
    pub fn keys_down(&self) -> KeysDown<'_> {
        KeysDown::new(unsafe { raw::argand_event_keys_down(self.context()) })
    }
}

impl Tree {
    /// The keys that are down. The tree knows them after `set_key_releases` or `set_key_hold`, or when a host that has
    /// releases told it; until then there are none.
    pub fn keys_down(&self) -> KeysDown<'_> {
        KeysDown::new(unsafe { raw::argand_tree_keys_down(self.raw()) })
    }

    /// Whether every key that is pressed is let go in a later event. A component that loses the focus then gets the
    /// releases of the keys that are down.
    pub fn set_key_releases(&mut self, come: bool) -> Result<(), CallError> {
        self.finish(unsafe { raw::argand_tree_set_key_releases(self.raw(), come) })
    }

    pub fn key_releases(&self) -> bool {
        unsafe { raw::argand_tree_key_releases(self.raw()) }
    }

    /// For a host that has no releases: a key counts as let go when its repeats stop.
    pub fn set_key_hold(&mut self, hold: raw::ArgandKeyHold) -> Result<(), CallError> {
        self.finish(unsafe { raw::argand_tree_set_key_hold(self.raw(), hold) })
    }

    pub fn key_hold(&self) -> raw::ArgandKeyHold {
        unsafe { raw::argand_tree_key_hold(self.raw()) }
    }

    /// Let go of every key now, as when the keyboard goes to another window. The focus stays.
    pub fn let_go_keys(&mut self, at: u64) -> Result<(), CallError> {
        self.finish(unsafe { raw::argand_tree_let_go_keys(self.raw(), at) })
    }
}
