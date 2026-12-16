//! The player's own tree: one stage component that paints the exhibit's
//! frame and hands every event it receives to the scene. The tree is the one
//! the SDK's POSIX host drives in a terminal and the one the dump reads.
//!
//! The binding's `Tree` keeps its native pointer to itself and its `Frame`
//! keeps its own, and the host and the panel projection need both, so this
//! module builds the tree, mounts the stage and reads the result through
//! `argand::raw`. The scene is the binding's `Scene`.
use argand::{raw, DispatchPolicy, Frame, Input, Point, Rgba, Scene, Size};
use std::cell::{Cell, RefCell};
use std::ffi::c_void;
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::ptr;
use std::rc::Rc;

/// What the stage and the player share: the scene, its latest frame, and
/// whether the player should stop.
pub struct Shared {
    pub scene: RefCell<Scene>,
    pub snapshot: RefCell<Snapshot>,
    pub quit: Cell<bool>,
    /// Set when the document, an advance or a render failed.
    pub failure: RefCell<Option<String>>,
    pub trace: bool,
}

impl Shared {
    /// Route one tree event into the scene's dispatch. True when the exhibit
    /// consumed it.
    fn dispatch(&self, event: &raw::ArgandEvent) -> bool {
        if self.failure.borrow().is_some() {
            return false;
        }
        let Some(input) = input_of(event) else {
            return false;
        };
        let Ok(mut scene) = self.scene.try_borrow_mut() else {
            return false;
        };
        let policy = DispatchPolicy {
            reserved: &[],
            traverse_focus: true,
        };
        match scene.dispatch(event.at, input, policy) {
            Ok(report) => report.consumed,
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

/// One cell of the exhibit's frame, kept for the stage to paint.
struct SnapCell {
    glyph_start: usize,
    glyph_len: usize,
    columns: u8,
    lead: bool,
    foreground: Rgba,
    background: Rgba,
}

/// The exhibit's frame copied cell by cell, so the stage can paint it while
/// the scene is free to render the next one.
#[derive(Default)]
pub struct Snapshot {
    size: Size,
    cells: Vec<SnapCell>,
    glyphs: String,
}

impl Snapshot {
    pub fn update(&mut self, frame: &Frame<'_>) {
        self.size = frame.size();
        self.cells.clear();
        self.glyphs.clear();
        for y in 0..self.size.rows as i32 {
            for x in 0..self.size.columns as i32 {
                let point = Point { x, y };
                let background = frame.background(point).map(|(color, _)| color);
                let background = background.unwrap_or_default();
                let cell = match frame.cell(point) {
                    Ok(cell) => cell,
                    Err(_) => {
                        self.cells.push(SnapCell {
                            glyph_start: 0,
                            glyph_len: 0,
                            columns: 0,
                            lead: false,
                            foreground: Rgba::default(),
                            background,
                        });
                        continue;
                    }
                };
                let glyph_start = self.glyphs.len();
                self.glyphs.push_str(cell.glyph);
                self.cells.push(SnapCell {
                    glyph_start,
                    glyph_len: cell.glyph.len(),
                    columns: cell.columns,
                    lead: cell.lead == point,
                    foreground: cell.style.foreground,
                    background,
                });
            }
        }
    }

    /// Backgrounds as horizontal runs, then the glyphs over them.
    fn paint(&self, paint: *mut raw::ArgandPaintContext) -> raw::ArgandResult {
        let columns = self.size.columns as usize;
        if columns == 0 {
            return raw::ARGAND_RESULT_OK;
        }
        for (y, row) in self.cells.chunks(columns).enumerate() {
            let mut x = 0;
            while x < row.len() {
                let color = row[x].background;
                let mut end = x + 1;
                while end < row.len() && row[end].background == color {
                    end += 1;
                }
                if color.alpha != 0 {
                    let bounds = raw::ArgandCellRect {
                        origin: Point {
                            x: x as i32,
                            y: y as i32,
                        },
                        size: Size {
                            columns: (end - x) as u32,
                            rows: 1,
                        },
                    };
                    // SAFETY: `paint` is the live context of this callback.
                    let result = unsafe { raw::argand_paint_fill(paint, bounds, color) };
                    if result != raw::ARGAND_RESULT_OK {
                        return result;
                    }
                }
                x = end;
            }
        }
        for (index, cell) in self.cells.iter().enumerate() {
            if !cell.lead || cell.glyph_len == 0 || cell.columns == 0 {
                continue;
            }
            let at = Point {
                x: (index % columns) as i32,
                y: (index / columns) as i32,
            };
            let glyph = &self.glyphs[cell.glyph_start..cell.glyph_start + cell.glyph_len];
            let style = raw::ArgandCellStyle {
                foreground: cell.foreground,
                background: Rgba::default(),
            };
            // SAFETY: as above; the glyph bytes outlive the call.
            let result =
                unsafe { raw::argand_paint_glyph(paint, at, byte_view(glyph), cell.columns, style) };
            if result != raw::ARGAND_RESULT_OK {
                return result;
            }
        }
        raw::ARGAND_RESULT_OK
    }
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
        match shared.snapshot.try_borrow() {
            Ok(snapshot) => snapshot.paint(context),
            Err(_) => raw::ARGAND_RESULT_OK,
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
        let mut types = false;
        if event.kind == raw::ARGAND_EVENT_KEY {
            // SAFETY: a key event carries a key.
            let pressed = unsafe { event.data.key };
            let quits = pressed.key == u32::from('q') || pressed.key == u32::from('c');
            if quits && pressed.modifiers & raw::ARGAND_MOD_CONTROL != 0 {
                shared.quit.set(true);
                return raw::ARGAND_RESULT_OK;
            }
            let chord = raw::ARGAND_MOD_ALT
                | raw::ARGAND_MOD_CONTROL
                | raw::ARGAND_MOD_SUPER
                | raw::ARGAND_MOD_HYPER
                | raw::ARGAND_MOD_META;
            types = pressed.state != raw::ARGAND_KEY_RELEASE
                && pressed.modifiers & chord == 0
                && pressed.key >= 0x20
                && pressed.key != 0x7f
                && pressed.key < 0x110000;
        }
        let used = shared.dispatch(event);
        if event.kind == raw::ARGAND_EVENT_POINTER_DOWN {
            reply.capture = raw::ARGAND_CAPTURE_TAKE;
        }
        if event.kind == raw::ARGAND_EVENT_POINTER_UP {
            reply.capture = raw::ARGAND_CAPTURE_RELEASE;
        }
        // The tree sends a key's text only when the key was not consumed: a key
        // that types a character is left for its text to follow, unless the
        // exhibit used the key itself.
        reply.consume = used || !types;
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
