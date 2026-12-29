//! What a publish changed (`<argand/damage.h>`).

use crate::{raw, status, NativeError, Rect, Tree};
use std::ffi::CStr;
use std::mem::MaybeUninit;

/// Why a publish changed every cell, or `raw::ARGAND_DAMAGE_PARTIAL` when only
/// its rectangles changed.
pub type DamageReason = raw::ArgandDamageReason;

/// What the tree's last successful publish changed. With a partial reason
/// every cell outside `rects` is the generation before's; with any other
/// reason every cell may differ.
#[derive(Clone, Debug)]
pub struct Damage {
    pub generation: u64,
    pub reason: DamageReason,
    pub rects: Vec<Rect>,
}

/// The reason's name: "partial", "first", ... "gap"; `None` for none.
pub fn damage_reason_name(reason: DamageReason) -> Option<&'static str> {
    let name = unsafe { raw::argand_damage_reason_name(reason) };
    if name.is_null() {
        return None;
    }
    unsafe { CStr::from_ptr(name) }.to_str().ok()
}

impl Tree {
    /// What the last successful publish changed. Generation 0, with
    /// `ARGAND_DAMAGE_FIRST`, before the first publish.
    pub fn damage(&self) -> Result<Damage, NativeError> {
        // SAFETY: the tree is alive.
        unsafe { read(self.raw()) }
    }
}

/// # Safety
/// `tree` must be alive.
pub(crate) unsafe fn read(tree: *const raw::ArgandTree) -> Result<Damage, NativeError> {
    let mut out = MaybeUninit::uninit();
    status(unsafe { raw::argand_tree_damage(tree, out.as_mut_ptr()) })?;
    let view = unsafe { out.assume_init() };
    let rects = if view.count > 0 && !view.rects.is_null() {
        unsafe { std::slice::from_raw_parts(view.rects, view.count) }.to_vec()
    } else {
        Vec::new()
    };
    Ok(Damage {
        generation: view.generation,
        reason: view.reason,
        rects,
    })
}
