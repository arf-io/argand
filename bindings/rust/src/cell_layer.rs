//! Cell layers: a grid of scalar, ink and background cells that painters
//! mix into by one rule set, composite over each other, and exchange with
//! frames.

use crate::component::{scoped, CallbackPhase};
use crate::shade::{shade_trampoline, MixRules, ShadeState};
use crate::{
    ensure_abi, raw, status, FrameMut, NativeError, Point, Rgba, ShadeCell, ShadeSample, Size,
};
use std::ffi::c_void;
use std::ptr::{self, NonNull};

pub use raw::{ArgandCellCompositeOptions as CellCompositeOptions, ArgandLayerCell as LayerCell};

/// Where a composite places a source cell: return the destination, or `None`
/// to skip the cell. It only has to live for one composite.
pub type PlacementFn<'a> = dyn FnMut(Point) -> Option<Point> + 'a;

struct PlacementState<'a> {
    place: &'a mut PlacementFn<'a>,
    panic: Option<Box<dyn std::any::Any + Send>>,
}

unsafe extern "C" fn place_trampoline(
    context: *mut c_void,
    source: raw::ArgandCellPoint,
    destination: *mut raw::ArgandCellPoint,
) -> bool {
    let state = unsafe { &mut *context.cast::<PlacementState<'_>>() };
    let outcome = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| (state.place)(source)));
    match outcome {
        Ok(Some(point)) => {
            unsafe { *destination = point };
            true
        }
        Ok(None) => false,
        // A panic cannot cross the boundary: the cell is left unplaced and the
        // panic resumes once native code has returned.
        Err(payload) => {
            state.panic.get_or_insert(payload);
            false
        }
    }
}

/// An owned cell layer.
pub struct CellLayer(NonNull<raw::ArgandCellLayer>);

impl CellLayer {
    /// A layer a native callback is handed. It must not be dropped.
    pub(crate) fn borrowed(layer: *mut raw::ArgandCellLayer) -> std::mem::ManuallyDrop<CellLayer> {
        std::mem::ManuallyDrop::new(CellLayer(
            NonNull::new(layer).expect("native callbacks pass a layer"),
        ))
    }

    pub fn new(size: Size) -> Result<Self, NativeError> {
        ensure_abi()?;
        let mut handle = ptr::null_mut();
        status(unsafe { raw::argand_cell_layer_create(ptr::null(), size, &mut handle) })?;
        Ok(Self(
            NonNull::new(handle).expect("successful layer creation returned no handle"),
        ))
    }

    pub(crate) fn raw(&self) -> *mut raw::ArgandCellLayer {
        self.0.as_ptr()
    }

    pub fn size(&self) -> Size {
        unsafe { raw::argand_cell_layer_size(self.raw()) }
    }

    pub fn fill(&mut self, cell: LayerCell) -> Result<(), NativeError> {
        status(unsafe { raw::argand_cell_layer_fill(self.raw(), cell) })
    }

    pub fn get(&self, at: Point) -> Result<LayerCell, NativeError> {
        let mut out = LayerCell::default();
        status(unsafe { raw::argand_cell_layer_get(self.raw(), at, &mut out) })?;
        Ok(out)
    }

    pub fn set(&mut self, at: Point, cell: LayerCell) -> Result<(), NativeError> {
        status(unsafe { raw::argand_cell_layer_set(self.raw(), at, cell) })
    }

    /// Read the scalars and colors of a frame of the same size.
    pub fn read_frame(&mut self, frame: &crate::Frame<'_>) -> Result<(), NativeError> {
        status(unsafe { raw::argand_cell_layer_read_frame(self.raw(), frame.raw()) })
    }

    /// Write every cell to a frame of the same size.
    pub fn write_frame(&self, frame: &mut FrameMut<'_>) -> Result<(), NativeError> {
        status(unsafe { raw::argand_cell_layer_write_frame(self.raw(), frame.raw()) })
    }

    /// Mix a glyph of one scalar over a cell by `alpha`; outside the layer is a no-op.
    pub fn glyph(
        &mut self,
        at: Point,
        scalar: char,
        color: Rgba,
        alpha: f64,
        rules: MixRules,
    ) -> Result<(), NativeError> {
        status(unsafe {
            raw::argand_cell_layer_glyph(self.raw(), at, u32::from(scalar), color, alpha, rules)
        })
    }

    /// Mix a tint into a cell's background, starting from the flattened color
    /// when `flatten` is set.
    pub fn tint(
        &mut self,
        at: Point,
        color: Rgba,
        alpha: f64,
        flatten: bool,
        rules: MixRules,
    ) -> Result<(), NativeError> {
        status(unsafe { raw::argand_cell_layer_tint(self.raw(), at, color, alpha, flatten, rules) })
    }

    /// Light one braille dot at a sample position (two columns by four rows per cell).
    pub fn dot(
        &mut self,
        sample: Point,
        color: Rgba,
        alpha: f64,
        rules: MixRules,
    ) -> Result<(), NativeError> {
        status(unsafe { raw::argand_cell_layer_dot(self.raw(), sample, color, alpha, rules) })
    }

    /// A braille line between two points in cell units, clipped to the layer.
    pub fn line(
        &mut self,
        from: (f64, f64),
        to: (f64, f64),
        color: Rgba,
        alpha: f64,
        rules: MixRules,
    ) -> Result<(), NativeError> {
        status(unsafe {
            raw::argand_cell_layer_line(self.raw(), from.0, from.1, to.0, to.1, color, alpha, rules)
        })
    }

    /// Composite `source` over this layer. `placement` optionally places each
    /// source cell; a panic in it resumes unwinding after the call.
    pub fn composite(
        &mut self,
        source: &CellLayer,
        options: CellCompositeOptions,
        placement: Option<&mut PlacementFn<'_>>,
    ) -> Result<(), NativeError> {
        let mut options = options;
        let mut state = placement.map(|place| PlacementState { place, panic: None });
        options.placement = raw::ArgandCellPlacement::default();
        if let Some(state) = state.as_mut() {
            options.placement.place = Some(place_trampoline);
            options.placement.context = ptr::from_mut(state).cast();
        }
        let result =
            unsafe { raw::argand_cell_layer_composite(self.raw(), source.raw(), &options) };
        if let Some(payload) = state.and_then(|state| state.panic) {
            std::panic::resume_unwind(payload);
        }
        status(result)
    }

    /// Rewrite every cell of a region in row order by the layer's rules. A cell
    /// reads as its scalar in one column and stores the one scalar written back.
    pub fn shade<S>(
        &mut self,
        bounds: raw::ArgandCellRect,
        now: u64,
        motion: raw::ArgandMotionPolicy,
        rules: MixRules,
        shade: S,
    ) -> Result<(), NativeError>
    where
        S: FnMut(&ShadeSample, &mut ShadeCell) -> Result<bool, NativeError>,
    {
        let layer = self.raw();
        scoped(CallbackPhase::Hook, |failures| {
            let mut state = ShadeState::new(shade, failures.clone());
            unsafe {
                raw::argand_cell_layer_shade(
                    layer,
                    bounds,
                    now,
                    motion,
                    rules,
                    Some(shade_trampoline::<S>),
                    ptr::from_mut(&mut state).cast(),
                )
            }
        })
    }
}

impl CellCompositeOptions {
    /// Origin zero, pivot zero, both weights one and stock rules.
    pub fn stock() -> Self {
        unsafe { raw::argand_cell_composite_options_default() }
    }
}

impl Drop for CellLayer {
    fn drop(&mut self) {
        unsafe { raw::argand_cell_layer_destroy(self.0.as_ptr()) };
    }
}
