//! The player's own tree: one stage component that paints the exhibit's
//! frame and hands every event it receives to the scene. The tree is the one
//! the SDK's POSIX host drives in a terminal and the one the dump reads.
//!
//! The binding's `Tree` keeps its native pointer to itself and the host needs
//! it, so this module builds the tree, mounts the stage and reads the result
//! through `argand::raw`. The scene is the binding's `Scene`.
use argand::{
    clipboard_key, raw, DispatchPolicy, Frame, Input, OffscreenFrame, Point, Rect, Rgba, Scene, Size,
};
use std::cell::{Cell, RefCell};
use std::ffi::c_void;
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::ptr;
use std::rc::Rc;

/// What the stage and the player share: the scene, its latest frame, and
/// whether the player should stop.
pub struct Shared {
    pub scene: RefCell<Scene>,
    /// A copy, so that the stage can paint it while the scene renders the next one.
    pub picture: RefCell<Option<OffscreenFrame>>,
    pub quit: Cell<bool>,
    /// Set when the document, an advance or a render failed.
    pub failure: RefCell<Option<String>>,
    pub trace: bool,
}

impl Shared {
    /// Give the scene one input. True when the exhibit used it. What it
    /// copied is passed on to the player's tree, whose host shares it.
    fn dispatch(
        &self,
        context: *mut raw::ArgandEventContext,
        at: u64,
        input: Option<Input<'_>>,
    ) -> bool {
        if self.failure.borrow().is_some() {
            return false;
        }
        let Some(input) = input else {
            return false;
        };
        let Ok(mut scene) = self.scene.try_borrow_mut() else {
            return false;
        };
        let policy = DispatchPolicy {
            reserved: &[],
            traverse_focus: true,
            clipboard: true,
        };
        match scene.dispatch(at, input, policy) {
            Ok(report) => {
                if report.copied {
                    // SAFETY: `context` is the live context of this callback;
                    // the tree copies the bytes.
                    unsafe { raw::argand_event_copy(context, byte_view(scene.copied())) };
                }
                // A press on "n next" is the key n, for the player as for the
                // exhibit.
                if let Some((key, _)) = scene.take_pressed_key() {
                    // SAFETY: as above.
                    unsafe { raw::argand_event_press_key(context, &key) };
                }
                report.consumed
            }
            Err(error) => {
                if self.trace {
                    eprintln!("dispatch: {}", error.message);
                }
                false
            }
        }
    }
}

/// The scene's input, from a normalized tree event. Focus changes are the
/// tree's own and have no scene input.
fn input_of(event: &raw::ArgandEvent) -> Option<Input<'_>> {
    // SAFETY: each arm reads the union member the event kind selects.
    unsafe {
        Some(match event.kind {
            raw::ARGAND_EVENT_KEY => Input::Key {
                key: event.data.key,
                text: "",
            },
            raw::ARGAND_EVENT_TEXT => Input::Text(text_of(event.data.text)?),
            raw::ARGAND_EVENT_PASTE => Input::Paste(text_of(event.data.text)?),
            raw::ARGAND_EVENT_POINTER_DOWN => Input::PointerDown(event.data.pointer),
            raw::ARGAND_EVENT_POINTER_MOVE => Input::PointerMove(event.data.pointer),
            raw::ARGAND_EVENT_POINTER_UP => Input::PointerUp(event.data.pointer),
            raw::ARGAND_EVENT_WHEEL => Input::Wheel(event.data.wheel),
            raw::ARGAND_EVENT_POINTER_CANCEL => Input::PointerCancel(event.data.pointer_cancel),
            raw::ARGAND_EVENT_HOST_CANCEL => Input::HostCancel(event.data.reason),
            raw::ARGAND_EVENT_RESIZE => Input::Resize(event.data.resize),
            raw::ARGAND_EVENT_COPY => Input::Copy,
            raw::ARGAND_EVENT_CUT => Input::Cut,
            raw::ARGAND_EVENT_SELECT_ALL => Input::SelectAll,
            _ => return None,
        })
    }
}

fn text_of<'a>(view: raw::ArgandByteView) -> Option<&'a str> {
    if view.count == 0 {
        return Some("");
    }
    // SAFETY: the event owns these bytes for the callback; the caller does
    // not keep the slice past it.
    let bytes = unsafe { std::slice::from_raw_parts(view.data.cast::<u8>(), view.count) };
    std::str::from_utf8(bytes).ok()
}

pub fn byte_view(text: &str) -> raw::ArgandByteView {
    raw::ArgandByteView {
        data: text.as_ptr().cast(),
        count: text.len(),
    }
}

/// Lay a frame down whole, with its links and its pictures.
fn lay(paint: *mut raw::ArgandPaintContext, frame: Frame<'_>) -> raw::ArgandResult {
    let all = Rect {
        origin: Point { x: 0, y: 0 },
        size: frame.size(),
    };
    let layer = raw::ArgandPanelLayer {
        source: frame.as_ptr(),
        region: all,
        viewport: all,
        pose: raw::ArgandPanelPose {
            scale: raw::ArgandPoint { x: 1.0, y: 1.0 },
            opacity: 1.0,
            ..Default::default()
        },
        ..Default::default()
    };
    // SAFETY: `paint` is the live context of the caller's callback, and the frame outlives the call.
    unsafe { raw::argand_paint_project_panels(paint, &layer, 1) }
}

/// A callback body that never unwinds into C. A panic is reported as a
/// failed callback; the player's panic hook has already kept its message.
fn guard(body: impl FnOnce() -> raw::ArgandResult) -> raw::ArgandResult {
    catch_unwind(AssertUnwindSafe(body)).unwrap_or(raw::ARGAND_RESULT_CALLBACK_FAILED)
}

unsafe extern "C" fn measure(
    _state: *const c_void,
    _context: *mut raw::ArgandMeasureContext,
    constraints: raw::ArgandConstraints,
    preferred: *mut Size,
) -> raw::ArgandResult {
    let pick = |range: raw::ArgandExtentRange, fallback: u32| {
        if range.bounded {
            range.max
        } else {
            fallback
        }
    };
    unsafe {
        *preferred = Size {
            columns: pick(constraints.columns, 120),
            rows: pick(constraints.rows, 36),
        };
    }
    raw::ARGAND_RESULT_OK
}

unsafe extern "C" fn layout(
    _state: *const c_void,
    _context: *mut raw::ArgandLayoutContext,
    _assigned: Size,
) -> raw::ArgandResult {
    raw::ARGAND_RESULT_OK
}

unsafe extern "C" fn paint(
    state: *const c_void,
    context: *mut raw::ArgandPaintContext,
    _assigned: Size,
) -> raw::ArgandResult {
    guard(|| {
        let shared = unsafe { &*state.cast::<Shared>() };
        if let Some(message) = shared.failure.borrow().as_deref() {
            return paint_message(context, message);
        }
        match shared.picture.try_borrow().as_deref() {
            Ok(Some(picture)) => lay(context, picture.frame()),
            _ => raw::ARGAND_RESULT_OK,
        }
    })
}

/// A failure shown where the exhibit would be, in the scene-free red of the
/// C player.
fn paint_message(paint: *mut raw::ArgandPaintContext, message: &str) -> raw::ArgandResult {
    let style = raw::ArgandCellStyle {
        foreground: Rgba {
            red: 0xe0,
            green: 0x7a,
            blue: 0x86,
            alpha: 255,
        },
        background: Rgba::default(),
    };
    let mut buffer = [0u8; 4];
    for (index, ch) in message.chars().enumerate() {
        let at = Point {
            x: 2 + index as i32,
            y: 1,
        };
        let glyph = ch.encode_utf8(&mut buffer);
        // SAFETY: `paint` is the live context of this callback.
        let result = unsafe { raw::argand_paint_glyph(paint, at, byte_view(glyph), 1, style) };
        if result != raw::ARGAND_RESULT_OK {
            return result;
        }
    }
    raw::ARGAND_RESULT_OK
}

unsafe extern "C" fn event(
    state: *mut c_void,
    context: *mut raw::ArgandEventContext,
    event: *const raw::ArgandEvent,
    reply: *mut raw::ArgandEventReply,
) -> raw::ArgandResult {
    guard(|| {
        let shared = unsafe { &*state.cast::<Shared>() };
        let (event, reply) = unsafe { (&*event, &mut *reply) };
        if unsafe { raw::argand_event_phase(context) } != raw::ARGAND_EVENT_TARGET {
            return raw::ARGAND_RESULT_OK;
        }
        // A key that types, a paste key, and what a menu asks for: left for the
        // host when the exhibit has no use for them.
        let mut leaves = matches!(
            event.kind,
            raw::ARGAND_EVENT_COPY | raw::ARGAND_EVENT_CUT | raw::ARGAND_EVENT_SELECT_ALL
        );
        if event.kind == raw::ARGAND_EVENT_PASTE {
            // SAFETY: a paste carries text.
            leaves = unsafe { event.data.text }.count == 0;
        }
        if event.kind == raw::ARGAND_EVENT_KEY {
            // SAFETY: a key event carries a key.
            let pressed = unsafe { event.data.key };
            let control = pressed.state != raw::ARGAND_KEY_RELEASE
                && pressed.modifiers & raw::ARGAND_MOD_CONTROL != 0;
            // Ctrl+C copies what is selected, and ends when nothing is.
            if control && pressed.key == u32::from('c') {
                if !shared.dispatch(context, event.at, Some(Input::Copy)) {
                    shared.quit.set(true);
                }
                reply.consume = true;
                reply.invalidate = raw::ARGAND_INVALIDATE_PAINT;
                return raw::ARGAND_RESULT_OK;
            }
            if control && pressed.key == u32::from('q') {
                shared.quit.set(true);
                return raw::ARGAND_RESULT_OK;
            }
            let chord = raw::ARGAND_MOD_ALT
                | raw::ARGAND_MOD_CONTROL
                | raw::ARGAND_MOD_SUPER
                | raw::ARGAND_MOD_HYPER
                | raw::ARGAND_MOD_META;
            leaves = clipboard_key(&pressed) == Some(raw::ARGAND_EVENT_PASTE)
                || (pressed.state != raw::ARGAND_KEY_RELEASE
                    && pressed.modifiers & chord == 0
                    && pressed.key >= 0x20
                    && pressed.key != 0x7f
                    && pressed.key < 0x110000);
        }
        let used = shared.dispatch(context, event.at, input_of(event));
        if event.kind == raw::ARGAND_EVENT_POINTER_DOWN {
            reply.capture = raw::ARGAND_CAPTURE_TAKE;
        }
        if event.kind == raw::ARGAND_EVENT_POINTER_UP {
            reply.capture = raw::ARGAND_CAPTURE_RELEASE;
        }
        // The tree sends a key's text only when the key was not consumed: a key
        // that types a character is left for its text to follow, unless the
        // exhibit used the key itself.
        reply.consume = used || !leaves;
        reply.invalidate = raw::ARGAND_INVALIDATE_PAINT;
        raw::ARGAND_RESULT_OK
    })
}

unsafe extern "C" fn dispose(state: *mut c_void) {
    // SAFETY: `state` is the reference `Stage::new` leaked for this node.
    drop(unsafe { Rc::from_raw(state.cast::<Shared>()) });
}

const OPS: raw::ArgandComponentOps = raw::ArgandComponentOps {
    measure: Some(measure),
    layout: Some(layout),
    update: None,
    paint: Some(paint),
    event: Some(event),
    dispose: Some(dispose),
};

/// The native tree with the stage mounted in it.
pub struct Stage {
    tree: *mut raw::ArgandTree,
    node: raw::ArgandNodeId,
}

impl Stage {
    pub fn new(shared: &Rc<Shared>) -> Result<Self, String> {
        let mut tree = ptr::null_mut();
        // SAFETY: stock allocator; `tree` is written on success.
        let result = unsafe { raw::argand_tree_create(ptr::null(), &mut tree) };
        if result != raw::ARGAND_RESULT_OK {
            return Err(format!("could not create the tree ({result})"));
        }
        let mut node = raw::ArgandNodeId {
            tree: ptr::null(),
            slot: 0,
            generation: 0,
        };
        let state = Rc::into_raw(Rc::clone(shared)).cast_mut().cast::<c_void>();
        let options = raw::ArgandMountOptions {
            enabled: true,
            focusable: true,
            hit_testable: true,
        };
        // SAFETY: the root parent is the zero id; the state is released by `dispose`.
        let result = unsafe {
            raw::argand_tree_mount(
                tree,
                raw::ArgandNodeId {
                    tree: ptr::null(),
                    slot: 0,
                    generation: 0,
                },
                &OPS,
                state,
                options,
                &mut node,
            )
        };
        if result != raw::ARGAND_RESULT_OK {
            // A failed mount did not take the state.
            drop(unsafe { Rc::from_raw(state.cast::<Shared>()) });
            unsafe { raw::argand_tree_destroy(tree) };
            return Err(format!("could not mount the stage ({result})"));
        }
        Ok(Self { tree, node })
    }

    /// The native tree, for the POSIX host. Valid until the stage is dropped.
    pub fn tree(&self) -> *mut raw::ArgandTree {
        self.tree
    }

    /// The pixels of a cell of the terminal, zero while they are unknown.
    pub fn cell_pixels(&self) -> Size {
        // SAFETY: the tree is live and owned by this stage.
        unsafe { raw::argand_tree_cell_pixels(self.tree) }
    }

    /// Before each frame: keep the stage focused and ask it to repaint.
    pub fn prepare(&mut self) {
        // SAFETY: the tree is live and owned by this stage.
        unsafe {
            if raw::argand_tree_focus(self.tree).tree.is_null() {
                let _ = raw::argand_tree_set_focus(self.tree, self.node);
            }
            let _ = raw::argand_tree_invalidate(self.tree, self.node, raw::ARGAND_INVALIDATE_PAINT);
        }
    }

    /// One headless step: update the tree to `now` and publish it at `size`.
    pub fn tick_publish(
        &mut self,
        now: u64,
        motion: raw::ArgandMotionPolicy,
        size: Size,
    ) -> Result<(), String> {
        // SAFETY: the tree is live and owned by this stage.
        unsafe {
            let ticked = raw::argand_tree_tick(self.tree, now, motion);
            if ticked != raw::ARGAND_RESULT_OK {
                return Err(format!("tick failed: {ticked}"));
            }
            let published = raw::argand_tree_publish(self.tree, size);
            if published != raw::ARGAND_RESULT_OK {
                return Err(format!("publish failed: {published}"));
            }
        }
        Ok(())
    }

    /// The published frame of the tree.
    pub fn frame(&self) -> *const raw::ArgandFrame {
        // SAFETY: the tree is live and owned by this stage.
        unsafe { raw::argand_tree_frame(self.tree) }
    }
}

impl Drop for Stage {
    fn drop(&mut self) {
        // SAFETY: the host that borrowed this tree is closed before the stage drops.
        unsafe { raw::argand_tree_destroy(self.tree) };
    }
}
