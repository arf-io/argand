use crate::{bytes, raw, status, Letters, NativeError, Point, Rect, Size};
use std::any::Any;
use std::cell::RefCell;
use std::ffi::c_void;
use std::fmt;
use std::marker::PhantomData;
use std::mem::MaybeUninit;
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::rc::Rc;

pub use raw::{
    ArgandCellStyle as CellStyle, ArgandConstraints as Constraints,
    ArgandMountOptions as MountOptions,
};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CallbackPhase {
    Measure,
    Layout,
    Update,
    Paint,
    Event,
    Dispose,
    /// A paint hook, a shade, a cell face or another host paint callback.
    Hook,
    /// An ink, turn or sample callback of a chart, digits or surface.
    Ink,
    /// A frame post-process or color map.
    Frame,
    /// A scene op, scene callback or other scene host callback.
    Scene,
}

#[derive(Debug)]
pub enum CallbackCause {
    Status(NativeError),
    Panic(CallbackPanic),
}

pub struct CallbackPanic(Box<dyn Any + Send>);

impl CallbackPanic {
    pub(crate) fn new(payload: Box<dyn Any + Send>) -> Self {
        Self(payload)
    }

    pub fn message(&self) -> Option<&str> {
        self.0
            .downcast_ref::<String>()
            .map(String::as_str)
            .or_else(|| self.0.downcast_ref::<&str>().copied())
    }

    pub fn into_payload(self) -> Box<dyn Any + Send> {
        self.0
    }
}

impl fmt::Debug for CallbackPanic {
    fn fmt(&self, out: &mut fmt::Formatter<'_>) -> fmt::Result {
        out.debug_tuple("CallbackPanic")
            .field(&self.message())
            .finish()
    }
}

#[derive(Debug)]
pub struct CallbackFailure {
    pub phase: CallbackPhase,
    pub cause: CallbackCause,
}

pub(crate) type CallbackFailures = Rc<RefCell<Vec<CallbackFailure>>>;

pub struct Measure<'call> {
    native: *mut raw::ArgandMeasureContext,
    borrow: PhantomData<&'call mut raw::ArgandMeasureContext>,
}

impl Measure<'_> {
    pub fn child_count(&self) -> usize {
        unsafe { raw::argand_measure_child_count(self.native) }
    }

    pub fn child(&mut self, index: usize, constraints: Constraints) -> Result<Size, NativeError> {
        let mut id = MaybeUninit::uninit();
        status(unsafe { raw::argand_measure_child_at(self.native, index, id.as_mut_ptr()) })?;
        let mut size = MaybeUninit::uninit();
        status(unsafe {
            raw::argand_measure_child(
                self.native,
                id.assume_init(),
                constraints,
                size.as_mut_ptr(),
            )
        })?;
        Ok(unsafe { size.assume_init() })
    }
}

pub struct Layout<'call> {
    native: *mut raw::ArgandLayoutContext,
    borrow: PhantomData<&'call mut raw::ArgandLayoutContext>,
}

impl Layout<'_> {
    pub fn child_count(&self) -> usize {
        unsafe { raw::argand_layout_child_count(self.native) }
    }

    fn id(&self, index: usize) -> Result<raw::ArgandNodeId, NativeError> {
        let mut id = MaybeUninit::uninit();
        status(unsafe { raw::argand_layout_child_at(self.native, index, id.as_mut_ptr()) })?;
        Ok(unsafe { id.assume_init() })
    }

    pub fn child_size(&self, index: usize) -> Result<Size, NativeError> {
        let mut size = MaybeUninit::uninit();
        status(unsafe {
            raw::argand_layout_child_size(self.native, self.id(index)?, size.as_mut_ptr())
        })?;
        Ok(unsafe { size.assume_init() })
    }

    pub fn place(&mut self, index: usize, bounds: Rect, z_index: i32) -> Result<(), NativeError> {
        status(unsafe {
            raw::argand_layout_place(
                self.native,
                self.id(index)?,
                bounds,
                z_index,
                std::ptr::null(),
            )
        })
    }
}

pub struct Paint<'call> {
    pub(crate) native: *mut raw::ArgandPaintContext,
    borrow: PhantomData<&'call mut raw::ArgandPaintContext>,
}

impl Paint<'_> {
    /// Wrap a native paint context for the duration of one callback.
    pub(crate) fn from_raw(native: *mut raw::ArgandPaintContext) -> Self {
        Self {
            native,
            borrow: PhantomData,
        }
    }

    pub fn clip(&self) -> Rect {
        unsafe { raw::argand_paint_clip(self.native) }
    }

    pub fn glyph(
        &mut self,
        point: Point,
        glyph: &str,
        columns: u8,
        style: CellStyle,
    ) -> Result<(), NativeError> {
        status(unsafe { raw::argand_paint_glyph(self.native, point, bytes(glyph), columns, style) })
    }

    /// What is written from here on leads to an address, until the next call;
    /// an empty one ends it. Printable ASCII without spaces. It ends with
    /// this paint.
    pub fn link(&mut self, address: &str) -> Result<(), NativeError> {
        status(unsafe { raw::argand_paint_link(self.native, bytes(address)) })
    }

    /// What is written from here on has these letters, however it is written,
    /// until the next call; [`Letters::PLAIN`] is plain again. It ends with
    /// this paint.
    pub fn letters(&mut self, letters: Letters) -> Result<(), NativeError> {
        status(unsafe { raw::argand_paint_letters(self.native, letters.0) })
    }

    pub fn fill(&mut self, bounds: Rect, color: raw::ArgandRgba) -> Result<(), NativeError> {
        status(unsafe { raw::argand_paint_fill(self.native, bounds, color) })
    }

    pub fn erase_glyph(&mut self, lead: Point) -> Result<(), NativeError> {
        status(unsafe { raw::argand_paint_erase_glyph(self.native, lead) })
    }

    /// The tree time of the latest tick, in microseconds.
    pub fn time(&self) -> u64 {
        unsafe { raw::argand_paint_time(self.native) }
    }

    pub fn motion(&self) -> raw::ArgandMotionPolicy {
        unsafe { raw::argand_paint_motion(self.native) }
    }
}

pub struct Event<'call> {
    native: &'call raw::ArgandEvent,
    context: *mut raw::ArgandEventContext,
}

impl Event<'_> {
    pub fn kind(&self) -> raw::ArgandEventKind {
        self.native.kind
    }

    pub fn time(&self) -> u64 {
        self.native.at
    }

    pub fn phase(&self) -> raw::ArgandEventPhase {
        unsafe { raw::argand_event_phase(self.context) }
    }

    pub(crate) fn native(&self) -> *const raw::ArgandEvent {
        self.native
    }

    pub(crate) fn context(&self) -> *const raw::ArgandEventContext {
        self.context
    }

    pub fn key(&self) -> Option<raw::ArgandKeyInput> {
        match self.kind() {
            raw::ARGAND_EVENT_KEY => Some(unsafe { self.native.data.key }),
            _ => None,
        }
    }

    pub fn pointer(&self) -> Option<raw::ArgandPointerInput> {
        match self.kind() {
            raw::ARGAND_EVENT_POINTER_DOWN
            | raw::ARGAND_EVENT_POINTER_MOVE
            | raw::ARGAND_EVENT_POINTER_UP => Some(unsafe { self.native.data.pointer }),
            _ => None,
        }
    }

    pub fn wheel(&self) -> Option<raw::ArgandWheelInput> {
        match self.kind() {
            raw::ARGAND_EVENT_WHEEL => Some(unsafe { self.native.data.wheel }),
            _ => None,
        }
    }

    pub fn local_position(&self) -> Option<Point> {
        let mut point = MaybeUninit::uninit();
        unsafe {
            raw::argand_event_local_position(self.context, point.as_mut_ptr())
                .then(|| point.assume_init())
        }
    }

    pub fn text(&self) -> Option<&str> {
        if !matches!(
            self.kind(),
            raw::ARGAND_EVENT_TEXT | raw::ARGAND_EVENT_PASTE
        ) {
            return None;
        }
        let view = unsafe { self.native.data.text };
        if view.count == 0 {
            return Some("");
        }
        let data = unsafe { std::slice::from_raw_parts(view.data.cast(), view.count) };
        Some(std::str::from_utf8(data).expect("Argand text events contain UTF-8"))
    }

    pub fn emit(&mut self, kind: u32, payload: &[u8]) -> Result<(), NativeError> {
        let bytes = raw::ArgandByteView {
            data: payload.as_ptr().cast(),
            count: payload.len(),
        };
        status(unsafe { raw::argand_event_emit(self.context, kind, bytes) })
    }

    /// Press a key in the tree this component is in, as when a hint was
    /// pressed in a tree of its own ([`Tree::take_pressed_key`](crate::Tree)).
    pub fn press_key(&mut self, key: &raw::ArgandKeyInput) -> Result<(), NativeError> {
        status(unsafe { raw::argand_event_press_key(self.context, key) })
    }

    /// Answer a copy or cut event with the text; consume the event too.
    pub fn copy(&mut self, text: &str) -> Result<(), NativeError> {
        status(unsafe { raw::argand_event_copy(self.context, bytes(text)) })
    }
}

/// A Rust component mounted in the ordinary native tree.
pub trait Component: 'static {
    fn measure(
        &self,
        context: &mut Measure<'_>,
        constraints: Constraints,
    ) -> Result<Size, NativeError>;

    fn layout(&self, _context: &mut Layout<'_>, _assigned: Size) -> Result<(), NativeError> {
        Ok(())
    }

    fn update(
        &mut self,
        _info: raw::ArgandUpdateInfo,
    ) -> Result<raw::ArgandUpdateReply, NativeError> {
        Ok(raw::ArgandUpdateReply {
            invalidate: raw::ARGAND_INVALIDATE_NONE,
            next: raw::ArgandDeadline {
                scheduled: false,
                at: 0,
            },
        })
    }

    fn paint(&self, context: &mut Paint<'_>, assigned: Size) -> Result<(), NativeError>;

    fn event(
        &mut self,
        _event: &mut Event<'_>,
        _reply: &mut raw::ArgandEventReply,
    ) -> Result<(), NativeError> {
        Ok(())
    }
}

pub(crate) struct State<C> {
    pub value: C,
    pub failures: CallbackFailures,
}

pub(crate) fn callback(
    failures: &CallbackFailures,
    phase: CallbackPhase,
    operation: impl FnOnce() -> Result<(), NativeError>,
) -> raw::ArgandResult {
    let (code, cause) = match catch_unwind(AssertUnwindSafe(operation)) {
        Ok(Ok(())) => return raw::ARGAND_RESULT_OK,
        Ok(Err(error)) => (
            error.code() as raw::ArgandResult,
            CallbackCause::Status(error),
        ),
        Err(panic) => (
            raw::ARGAND_RESULT_CALLBACK_FAILED,
            CallbackCause::Panic(CallbackPanic(panic)),
        ),
    };
    failures.borrow_mut().push(CallbackFailure { phase, cause });
    code
}

unsafe extern "C" fn measure<C: Component>(
    state: *const c_void,
    context: *mut raw::ArgandMeasureContext,
    limits: Constraints,
    out: *mut Size,
) -> raw::ArgandResult {
    let state = unsafe { &*state.cast::<State<C>>() };
    callback(&state.failures, CallbackPhase::Measure, || {
        let mut measure = Measure {
            native: context,
            borrow: PhantomData,
        };
        let preferred = state.value.measure(&mut measure, limits)?;
        unsafe { out.write(preferred) };
        Ok(())
    })
}

unsafe extern "C" fn layout<C: Component>(
    state: *const c_void,
    context: *mut raw::ArgandLayoutContext,
    assigned: Size,
) -> raw::ArgandResult {
    let state = unsafe { &*state.cast::<State<C>>() };
    callback(&state.failures, CallbackPhase::Layout, || {
        let mut layout = Layout {
            native: context,
            borrow: PhantomData,
        };
        state.value.layout(&mut layout, assigned)
    })
}

unsafe extern "C" fn update<C: Component>(
    state: *mut c_void,
    info: raw::ArgandUpdateInfo,
    reply: *mut raw::ArgandUpdateReply,
) -> raw::ArgandResult {
    let state = unsafe { &mut *state.cast::<State<C>>() };
    callback(&state.failures, CallbackPhase::Update, || {
        let result = state.value.update(info)?;
        unsafe { reply.write(result) };
        Ok(())
    })
}

unsafe extern "C" fn paint<C: Component>(
    state: *const c_void,
    context: *mut raw::ArgandPaintContext,
    assigned: Size,
) -> raw::ArgandResult {
    let state = unsafe { &*state.cast::<State<C>>() };
    callback(&state.failures, CallbackPhase::Paint, || {
        let mut paint = Paint {
            native: context,
            borrow: PhantomData,
        };
        state.value.paint(&mut paint, assigned)
    })
}

unsafe extern "C" fn event<C: Component>(
    state: *mut c_void,
    context: *mut raw::ArgandEventContext,
    native: *const raw::ArgandEvent,
    reply: *mut raw::ArgandEventReply,
) -> raw::ArgandResult {
    let state = unsafe { &mut *state.cast::<State<C>>() };
    callback(&state.failures, CallbackPhase::Event, || {
        let mut event = Event {
            native: unsafe { &*native },
            context,
        };
        state.value.event(&mut event, unsafe { &mut *reply })
    })
}

unsafe extern "C" fn dispose<C: Component>(state: *mut c_void) {
    let state = unsafe { Box::from_raw(state.cast::<State<C>>()) };
    let failures = Rc::clone(&state.failures);
    callback(&failures, CallbackPhase::Dispose, || {
        drop(state);
        Ok(())
    });
}

pub(crate) fn ops<C: Component>() -> raw::ArgandComponentOps {
    raw::ArgandComponentOps {
        measure: Some(measure::<C>),
        layout: Some(layout::<C>),
        update: Some(update::<C>),
        paint: Some(paint::<C>),
        event: Some(event::<C>),
        dispose: Some(dispose::<C>),
    }
}

/// Resolve a native result against the callback failures recorded while it ran:
/// a panicking closure resumes unwinding, a failing one reports its status.
pub(crate) fn resolve(
    failures: &CallbackFailures,
    result: raw::ArgandResult,
) -> Result<(), NativeError> {
    let mut failed = std::mem::take(&mut *failures.borrow_mut());
    if let Some(index) = failed
        .iter()
        .position(|failure| matches!(failure.cause, CallbackCause::Panic(_)))
    {
        if let CallbackCause::Panic(panic) = failed.swap_remove(index).cause {
            std::panic::resume_unwind(panic.into_payload());
        }
    }
    status(result)
}

/// Run a native call that invokes borrowed Rust closures. A failing closure
/// reports its status; a panicking closure resumes unwinding once native
/// code has returned, so it surfaces where the caller can handle it.
pub(crate) fn scoped(
    _phase: CallbackPhase,
    operation: impl FnOnce(&CallbackFailures) -> raw::ArgandResult,
) -> Result<(), NativeError> {
    let failures: CallbackFailures = Rc::new(RefCell::new(Vec::new()));
    let result = operation(&failures);
    resolve(&failures, result)
}
