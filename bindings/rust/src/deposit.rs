//! The deposit store: one bounded store of particles that settled, with
//! per-surface caps, merging into tiles, retention and fade, and an expiry
//! hook.

use crate::component::{callback, resolve, CallbackFailures, CallbackPhase};
use crate::{ensure_abi, raw, status, NativeError};
use std::cell::RefCell;
use std::ffi::c_void;
use std::ptr::{self, NonNull};
use std::rc::Rc;

pub use raw::{
    ArgandDeposit as Deposit, ArgandDepositOutcome as DepositOutcome,
    ArgandDepositRules as DepositRules, ArgandDepositShape as DepositShape,
    ArgandDepositTile as DepositTile,
};

/// What an expiry hook is handed: a single deposit or a whole tile.
pub enum Expired<'a> {
    Deposit(&'a Deposit),
    Tile(&'a DepositTile),
}

/// Called when a retained entry's hold ends; the entry leaves the store after
/// the hook returns (the hook can re-add what it releases). A failure fails
/// the advance.
pub type ExpiredFn = dyn FnMut(usize, Expired<'_>) -> Result<(), NativeError>;

struct State {
    expired: Option<Box<ExpiredFn>>,
    failures: CallbackFailures,
}

unsafe extern "C" fn expired_trampoline(
    user: *mut c_void,
    slot: usize,
    deposit: *const raw::ArgandDeposit,
    tile: *const raw::ArgandDepositTile,
) -> raw::ArgandResult {
    let state = unsafe { &mut *user.cast::<State>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        if let Some(hook) = state.expired.as_mut() {
            let entry = if deposit.is_null() {
                Expired::Tile(unsafe { &*tile })
            } else {
                Expired::Deposit(unsafe { &*deposit })
            };
            hook(slot, entry)?;
        }
        Ok(())
    })
}

/// An owned deposit store.
pub struct Deposits {
    native: NonNull<raw::ArgandDeposits>,
    state: Box<State>,
}

impl Deposits {
    /// A store of `capacity` individual deposits and `tile_capacity` tiles
    /// (at most `ARGAND_DEPOSIT_MAX` each).
    pub fn new(capacity: u32, tile_capacity: u32) -> Result<Self, NativeError> {
        Self::with_hook(capacity, tile_capacity, None)
    }

    /// The same with an expiry hook.
    pub fn with_hook(
        capacity: u32,
        tile_capacity: u32,
        expired: Option<Box<ExpiredFn>>,
    ) -> Result<Self, NativeError> {
        Self::with_limit(capacity, tile_capacity, 0, expired)
    }

    /// The same with the most either capacity may be (zero: `ARGAND_DEPOSIT_MAX`).
    pub fn with_limit(
        capacity: u32,
        tile_capacity: u32,
        max_capacity: u32,
        expired: Option<Box<ExpiredFn>>,
    ) -> Result<Self, NativeError> {
        ensure_abi()?;
        let mut state = Box::new(State {
            expired,
            failures: Rc::new(RefCell::new(Vec::new())),
        });
        let options = raw::ArgandDepositsOptions {
            capacity,
            tile_capacity,
            expired: state.expired.is_some().then_some(expired_trampoline as _),
            user: ptr::from_mut(&mut *state).cast(),
            max_capacity,
        };
        let mut handle = ptr::null_mut();
        status(unsafe { raw::argand_deposits_create(ptr::null(), &options, &mut handle) })?;
        Ok(Self {
            native: NonNull::new(handle).expect("successful creation returned no handle"),
            state,
        })
    }

    pub(crate) fn raw(&self) -> *mut raw::ArgandDeposits {
        self.native.as_ptr()
    }

    /// Set the rules of one surface (0 to `ARGAND_DEPOSIT_SURFACES - 1`). Zero
    /// rules keep nothing.
    pub fn set_rules(&mut self, surface: u32, rules: &DepositRules) -> Result<(), NativeError> {
        status(unsafe { raw::argand_deposits_set_rules(self.raw(), surface, rules) })
    }

    pub fn rules(&self, surface: u32) -> Result<DepositRules, NativeError> {
        let mut out = DepositRules::default();
        status(unsafe { raw::argand_deposits_rules(self.raw(), surface, &mut out) })?;
        Ok(out)
    }

    /// Add a deposit, with the tile shape it opens when it merges. Returns the
    /// outcome and the slot it lives in.
    pub fn add(
        &mut self,
        deposit: &Deposit,
        shape: Option<&DepositShape>,
        now: u64,
    ) -> Result<(DepositOutcome, usize), NativeError> {
        let mut outcome = raw::ARGAND_DEPOSIT_STORED;
        let mut slot = 0;
        status(unsafe {
            raw::argand_deposits_add(
                self.raw(),
                deposit,
                shape.map_or(ptr::null(), ptr::from_ref),
                now,
                &mut outcome,
                &mut slot,
            )
        })?;
        Ok((outcome, slot))
    }

    /// Retire everything whose retention has run out. A panic in the expiry
    /// hook resumes unwinding here.
    pub fn advance(&mut self, now: u64) -> Result<(), NativeError> {
        let result = unsafe { raw::argand_deposits_advance(self.raw(), now) };
        resolve(&self.state.failures, result)
    }

    /// Individual and tile capacity.
    pub fn capacity(&self) -> Result<(usize, usize), NativeError> {
        let (mut capacity, mut tiles) = (0, 0);
        status(unsafe { raw::argand_deposits_capacity(self.raw(), &mut capacity, &mut tiles) })?;
        Ok((capacity, tiles))
    }

    /// Held individuals and tiles of one surface.
    pub fn count(&self, surface: u32) -> Result<(usize, usize), NativeError> {
        let (mut held, mut tiles) = (0, 0);
        status(unsafe { raw::argand_deposits_count(self.raw(), surface, &mut held, &mut tiles) })?;
        Ok((held, tiles))
    }

    /// The deposit in a slot, or `None` for a free slot.
    pub fn get(&self, slot: usize) -> Result<Option<Deposit>, NativeError> {
        let (mut used, mut out) = (false, Deposit::default());
        status(unsafe { raw::argand_deposits_get(self.raw(), slot, &mut used, &mut out) })?;
        Ok(used.then_some(out))
    }

    /// The tile in a slot, or `None` for a free slot.
    pub fn tile(&self, slot: usize) -> Result<Option<DepositTile>, NativeError> {
        let (mut used, mut out) = (false, DepositTile::default());
        status(unsafe { raw::argand_deposits_tile(self.raw(), slot, &mut used, &mut out) })?;
        Ok(used.then_some(out))
    }

    pub fn remove(&mut self, slot: usize) -> Result<(), NativeError> {
        status(unsafe { raw::argand_deposits_remove(self.raw(), slot) })
    }

    /// Take `count` particles out of a tile.
    pub fn take(&mut self, tile_slot: usize, count: u32) -> Result<(), NativeError> {
        status(unsafe { raw::argand_deposits_take(self.raw(), tile_slot, count) })
    }

    /// Restore a deposit into a slot (`None` frees it), as a capture does.
    pub fn put(&mut self, slot: usize, deposit: Option<&Deposit>) -> Result<(), NativeError> {
        let empty = Deposit::default();
        status(unsafe {
            raw::argand_deposits_put(
                self.raw(),
                slot,
                deposit.is_some(),
                deposit.unwrap_or(&empty),
            )
        })
    }

    pub fn put_tile(&mut self, slot: usize, tile: Option<&DepositTile>) -> Result<(), NativeError> {
        let empty = DepositTile::default();
        status(unsafe {
            raw::argand_deposits_put_tile(self.raw(), slot, tile.is_some(), tile.unwrap_or(&empty))
        })
    }

    /// Replace `to` with a copy of this store (same capacities).
    pub fn copy_to(&self, to: &mut Deposits) -> Result<(), NativeError> {
        status(unsafe { raw::argand_deposits_copy(self.raw(), to.raw()) })
    }
}

impl Drop for Deposits {
    fn drop(&mut self) {
        unsafe { raw::argand_deposits_destroy(self.native.as_ptr()) };
    }
}

/// The remaining opacity of an entry set at `at_us`, at `now`, under `rules`:
/// one through retention, falling to zero over the fade.
pub fn deposit_fade(rules: &DepositRules, at_us: u64, now: u64) -> Result<f64, NativeError> {
    let mut out = 0.;
    status(unsafe { raw::argand_deposits_fade(rules, at_us, now, &mut out) })?;
    Ok(out)
}
