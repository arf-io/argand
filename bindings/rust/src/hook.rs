//! Paint hooks: restyle, augment or replace what one mounted node draws,
//! for a stock component as much as a custom one, with Rust closures.

use crate::component::{callback, CallbackFailures, CallbackPhase};
use crate::tree::Kept;
use crate::{bytes, raw, view_str, CallError, CellStyle, NativeError, Node, Paint, Point, Rect};
use crate::{Size, Tree};
use std::ffi::c_void;

/// One glyph a component is about to write, by any route. Change the
/// fields to restyle, move or replace it; clear `keep` to drop it.
#[derive(Clone, Debug)]
pub struct GlyphCell {
    /// Component-local lead position.
    pub lead: Point,
    pub glyph: String,
    pub columns: u8,
    pub style: CellStyle,
    pub keep: bool,
    pub assigned: Size,
    pub now: u64,
    pub motion: raw::ArgandMotionPolicy,
    /// Glyphs the component offered before this one in this paint.
    pub sequence: u32,
}

/// One background fill a component is about to write.
#[derive(Clone, Debug)]
pub struct FillCell {
    pub bounds: Rect,
    pub color: raw::ArgandRgba,
    pub keep: bool,
    pub assigned: Size,
    pub now: u64,
    pub motion: raw::ArgandMotionPolicy,
}

/// One cell a glyph or fill is about to change, for a hook that composites
/// by its own rule. `glyph` and `style` arrive as written and the cell
/// stores them exactly as the callback leaves them. An empty glyph clears.
#[derive(Clone, Debug)]
pub struct BlendCell {
    pub lead: Point,
    /// True when a fill, not a glyph, wrote the cell.
    pub fill: bool,
    pub beneath_glyph: String,
    pub beneath: CellStyle,
    pub glyph: String,
    pub style: CellStyle,
    pub assigned: Size,
    pub now: u64,
    pub motion: raw::ArgandMotionPolicy,
}

type GlyphFn = dyn FnMut(&mut GlyphCell) -> Result<(), NativeError>;
type FillFn = dyn FnMut(&mut FillCell) -> Result<(), NativeError>;
type PaintFn = dyn FnMut(&mut Paint<'_>, Size) -> Result<(), NativeError>;
type BlendFn = dyn FnMut(&mut BlendCell) -> Result<(), NativeError>;

/// A paint hook. Every member is optional. A failing or panicking closure
/// fails the frame and is reported by the operation that painted it.
#[derive(Default)]
pub struct PaintHook {
    glyph: Option<Box<GlyphFn>>,
    fill: Option<Box<FillFn>>,
    before: Option<Box<PaintFn>>,
    after: Option<Box<PaintFn>>,
    blend: Option<Box<BlendFn>>,
    replace: bool,
    repaint_us: u64,
}

/// Which members of a paint hook are present, with its flags. A callback that
/// makes hooks declares these up front.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct PaintHookMembers {
    pub glyph: bool,
    pub fill: bool,
    pub before: bool,
    pub after: bool,
    pub blend: bool,
    pub replace: bool,
    pub repaint_us: u64,
}

impl PaintHookMembers {
    /// The native record with these members' trampolines and no user pointer.
    pub(crate) fn template(&self) -> raw::ArgandPaintHook {
        raw::ArgandPaintHook {
            glyph: self.glyph.then_some(glyph_hook as _),
            fill: self.fill.then_some(fill_hook as _),
            before: self.before.then_some(before_hook as _),
            after: self.after.then_some(after_hook as _),
            blend: self.blend.then_some(blend_hook as _),
            replace: self.replace,
            repaint_us: self.repaint_us,
            user: std::ptr::null_mut(),
        }
    }
}

impl PaintHook {
    /// The members this hook has.
    pub fn members(&self) -> PaintHookMembers {
        PaintHookMembers {
            glyph: self.glyph.is_some(),
            fill: self.fill.is_some(),
            before: self.before.is_some(),
            after: self.after.is_some(),
            blend: self.blend.is_some(),
            replace: self.replace,
            repaint_us: self.repaint_us,
        }
    }

    pub fn new() -> Self {
        Self::default()
    }

    /// Runs for each glyph the component writes: single glyphs, label and
    /// editor text, text effects, sampled canvases and rasters alike.
    pub fn glyph(
        mut self,
        hook: impl FnMut(&mut GlyphCell) -> Result<(), NativeError> + 'static,
    ) -> Self {
        self.glyph = Some(Box::new(hook));
        self
    }

    /// Runs for each background fill.
    pub fn fill(
        mut self,
        hook: impl FnMut(&mut FillCell) -> Result<(), NativeError> + 'static,
    ) -> Self {
        self.fill = Some(Box::new(hook));
        self
    }

    /// Paints beneath the component's own output.
    pub fn before(
        mut self,
        hook: impl FnMut(&mut Paint<'_>, Size) -> Result<(), NativeError> + 'static,
    ) -> Self {
        self.before = Some(Box::new(hook));
        self
    }

    /// Paints above the component's own output.
    pub fn after(
        mut self,
        hook: impl FnMut(&mut Paint<'_>, Size) -> Result<(), NativeError> + 'static,
    ) -> Self {
        self.after = Some(Box::new(hook));
        self
    }

    /// Replaces the stock compositing of every cell the component writes.
    pub fn blend(
        mut self,
        hook: impl FnMut(&mut BlendCell) -> Result<(), NativeError> + 'static,
    ) -> Self {
        self.blend = Some(Box::new(hook));
        self
    }

    /// Skips the component's own paint, leaving `before` and `after`.
    pub fn replace(mut self, replace: bool) -> Self {
        self.replace = replace;
        self
    }

    /// Repaints the node on this cadence under full motion.
    pub fn repaint_every(mut self, microseconds: u64) -> Self {
        self.repaint_us = microseconds;
        self
    }
}

/// The Rust state behind one installed hook. Native code holds its address.
pub(crate) struct HookState {
    hook: PaintHook,
    failures: CallbackFailures,
    scratch: String,
}

unsafe fn state<'a>(user: *mut c_void) -> &'a mut HookState {
    unsafe { &mut *user.cast::<HookState>() }
}

unsafe extern "C" fn glyph_hook(
    user: *mut c_void,
    cell: *mut raw::ArgandPaintCell,
    keep: *mut bool,
) -> raw::ArgandResult {
    let state = unsafe { state(user) };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        let native = unsafe { &mut *cell };
        let original = unsafe { view_str(native.glyph) };
        let mut value = GlyphCell {
            lead: native.lead,
            glyph: original.to_owned(),
            columns: native.columns,
            style: native.style,
            keep: unsafe { *keep },
            assigned: native.assigned,
            now: native.now,
            motion: native.motion,
            sequence: native.sequence,
        };
        let Some(hook) = state.hook.glyph.as_mut() else {
            return Ok(());
        };
        hook(&mut value)?;
        native.lead = value.lead;
        native.columns = value.columns;
        native.style = value.style;
        if value.glyph != original {
            state.scratch = value.glyph;
            native.glyph = bytes(&state.scratch);
        }
        unsafe { *keep = value.keep };
        Ok(())
    })
}

unsafe extern "C" fn fill_hook(
    user: *mut c_void,
    cell: *mut raw::ArgandPaintFill,
    keep: *mut bool,
) -> raw::ArgandResult {
    let state = unsafe { state(user) };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        let native = unsafe { &mut *cell };
        let mut value = FillCell {
            bounds: native.bounds,
            color: native.color,
            keep: unsafe { *keep },
            assigned: native.assigned,
            now: native.now,
            motion: native.motion,
        };
        let Some(hook) = state.hook.fill.as_mut() else {
            return Ok(());
        };
        hook(&mut value)?;
        native.bounds = value.bounds;
        native.color = value.color;
        unsafe { *keep = value.keep };
        Ok(())
    })
}

unsafe extern "C" fn blend_hook(
    user: *mut c_void,
    cell: *mut raw::ArgandPaintBlend,
) -> raw::ArgandResult {
    let state = unsafe { state(user) };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        let native = unsafe { &mut *cell };
        let original = unsafe { view_str(native.glyph) };
        let mut value = BlendCell {
            lead: native.lead,
            fill: native.fill,
            beneath_glyph: unsafe { view_str(native.beneath_glyph) }.to_owned(),
            beneath: native.beneath,
            glyph: original.to_owned(),
            style: native.style,
            assigned: native.assigned,
            now: native.now,
            motion: native.motion,
        };
        let Some(hook) = state.hook.blend.as_mut() else {
            return Ok(());
        };
        hook(&mut value)?;
        native.style = value.style;
        if value.glyph != original {
            state.scratch = value.glyph;
            native.glyph = bytes(&state.scratch);
        }
        Ok(())
    })
}

unsafe fn paint_hook(
    user: *mut c_void,
    paint: *mut raw::ArgandPaintContext,
    assigned: Size,
    after: bool,
) -> raw::ArgandResult {
    let state = unsafe { state(user) };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        let hook = if after {
            state.hook.after.as_mut()
        } else {
            state.hook.before.as_mut()
        };
        match hook {
            Some(hook) => hook(&mut Paint::from_raw(paint), assigned),
            None => Ok(()),
        }
    })
}

unsafe extern "C" fn before_hook(
    user: *mut c_void,
    paint: *mut raw::ArgandPaintContext,
    assigned: Size,
) -> raw::ArgandResult {
    unsafe { paint_hook(user, paint, assigned, false) }
}

unsafe extern "C" fn after_hook(
    user: *mut c_void,
    paint: *mut raw::ArgandPaintContext,
    assigned: Size,
) -> raw::ArgandResult {
    unsafe { paint_hook(user, paint, assigned, true) }
}

impl HookState {
    pub(crate) fn new(hook: PaintHook, failures: CallbackFailures) -> Box<Self> {
        Box::new(Self {
            hook,
            failures,
            scratch: String::new(),
        })
    }

    /// The native record. It points at this state, which must stay at this
    /// address and outlive the node or the next replacement.
    pub(crate) fn native(&mut self) -> raw::ArgandPaintHook {
        let mut native = self.hook.members().template();
        native.user = (self as *mut Self).cast();
        native
    }
}

impl Tree {
    /// Install, replace or clear the paint hook of a node. The tree keeps the
    /// hook's closures until the node is removed or the hook is replaced.
    pub fn set_paint_hook(
        &mut self,
        node: &Node,
        hook: Option<PaintHook>,
    ) -> Result<(), CallError> {
        let mut state = hook.map(|hook| HookState::new(hook, self.failures()));
        let native = state.as_mut().map(|state| state.native());
        self.call_with(node, |tree, id| unsafe {
            raw::argand_tree_set_paint_hook(
                tree,
                id,
                native.as_ref().map_or(std::ptr::null(), std::ptr::from_ref),
            )
        })?;
        match state {
            Some(state) => self.keep(node, Kept::Hook, state),
            None => self.unkeep(node, Kept::Hook),
        }
        Ok(())
    }
}
