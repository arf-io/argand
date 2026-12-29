//! What the screen says, in the order a person reads it: for a screen reader,
//! for a test that asks for a button by its name, for a search, and for a
//! program that has to describe what it shows.
//!
//! [`Tree::read`](crate::Tree::read) and [`Scene::read`](crate::Scene::read)
//! tell what was published last; [`Tree::set_name`](crate::Tree::set_name)
//! names a component that has no words of its own.
use crate::{bytes, raw, status, view_str, CallError, NativeError, Node, Tree};
use std::{ffi::CStr, mem::MaybeUninit, ptr};

/// One thing on the screen. `role` is `raw::ARGAND_ROLE_*`, `state` any of
/// `raw::ARGAND_READING_*` together, `level` how many items it is in, `bounds`
/// what can be seen of it in cells of the screen. `place` of `places` is "the
/// third of seven", 0 of 0 when nothing is counted. `node` is the component it is
/// a part of, `None` in the reading of a scene, which owns its nodes.
#[derive(Clone, Debug)]
pub struct ReadingItem {
    pub node: Option<Node>,
    pub role: raw::ArgandRole,
    pub state: u32,
    pub level: u32,
    pub bounds: raw::ArgandCellRect,
    pub name: String,
    pub value: String,
    pub place: usize,
    pub places: usize,
}

/// A copy of what the screen said. `text` is the whole of it, a line for each
/// item, the same bytes for the same screen.
#[derive(Clone, Debug, Default)]
pub struct Reading {
    pub items: Vec<ReadingItem>,
    pub text: String,
}

/// "list item" for `raw::ARGAND_ROLE_LIST_ITEM`; `None` for a number that is no
/// role.
pub fn role_name(role: raw::ArgandRole) -> Option<&'static str> {
    let name = unsafe { raw::argand_role_name(role) };
    // SAFETY: a name is a constant of the library.
    (!name.is_null()).then(|| unsafe { CStr::from_ptr(name) }.to_str().unwrap_or(""))
}

struct Held(*mut raw::ArgandReading);

impl Drop for Held {
    fn drop(&mut self) {
        unsafe { raw::argand_reading_destroy(self.0) }
    }
}

/// # Safety
/// `tree` must be a live tree.
pub(crate) unsafe fn read(
    tree: *const raw::ArgandTree,
    front_only: bool,
    node: impl Fn(raw::ArgandNodeId) -> Option<Node>,
) -> Result<Reading, NativeError> {
    let options = raw::ArgandReadingOptions { front_only };
    let mut held = Held(ptr::null_mut());
    status(unsafe { raw::argand_tree_read(tree, &options, &mut held.0) })?;
    let count = unsafe { raw::argand_reading_count(held.0) };
    let mut items = Vec::with_capacity(count);
    for index in 0..count {
        let mut item = MaybeUninit::<raw::ArgandReadingItem>::uninit();
        status(unsafe { raw::argand_reading_item(held.0, index, item.as_mut_ptr()) })?;
        // SAFETY: the call succeeded, and the strings live as long as `held`.
        let item = unsafe { item.assume_init() };
        items.push(ReadingItem {
            node: node(item.node),
            role: item.role,
            state: item.state,
            level: item.level,
            bounds: item.bounds,
            name: unsafe { view_str(item.name) }.to_owned(),
            value: unsafe { view_str(item.value) }.to_owned(),
            place: item.place,
            places: item.places,
        });
    }
    let mut required = 0;
    let asked = unsafe { raw::argand_reading_text(held.0, ptr::null_mut(), 0, &mut required) };
    if required == 0 {
        status(asked)?;
    }
    let mut text = vec![0u8; required];
    if required > 0 {
        status(unsafe {
            raw::argand_reading_text(held.0, text.as_mut_ptr().cast(), required, ptr::null_mut())
        })?;
    }
    Ok(Reading {
        items,
        text: String::from_utf8(text).unwrap_or_default(),
    })
}

impl Tree {
    /// Tell what the tree published last. `front_only` leaves out what a dialog
    /// keeps the keys from. `WRONG_PHASE` before the first publish.
    pub fn read(&self, front_only: bool) -> Result<Reading, NativeError> {
        unsafe { read(self.raw(), front_only, |id| self.node_from(id)) }
    }

    /// Say what a component is called, for one that has no words of its own, such
    /// as a slider or a drawing, or in place of those it has. An empty name takes
    /// it away.
    pub fn set_name(&mut self, node: &Node, name: &str) -> Result<(), CallError> {
        self.call_with(node, |tree, id| unsafe {
            raw::argand_tree_set_name(tree, id, bytes(name))
        })
    }

    /// The name given with [`Tree::set_name`], empty for none.
    pub fn name(&self, node: &Node) -> Result<&str, NativeError> {
        let mut view = raw::ArgandByteView {
            data: ptr::null(),
            count: 0,
        };
        self.read_with(node, |tree, id| unsafe {
            raw::argand_tree_name(tree, id, &mut view)
        })?;
        // SAFETY: the tree holds the bytes until the name is set again or the node
        // goes, and both need the tree to be borrowed anew.
        Ok(unsafe { view_str(view) })
    }
}
