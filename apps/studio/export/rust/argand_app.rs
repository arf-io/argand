//! argand_app.rs: run a scene document as a terminal application, in Rust.
//!
//! The Rust twin of the C export's argand_app.h, on the Argand Rust
//! binding. An Argand Stage export puts it beside main.rs:
//!
//! ```text
//! mod argand_app;
//! fn main() -> std::process::ExitCode {
//!     argand_app::App::new("Title", STEPS, LIVE, Size { columns: 96, rows: 28 }).run()
//! }
//! ```
//!
//! STEPS is the document's array of commands (JSON text); LIVE is its live
//! data (a JSON array, see <argand/scene_feed.h>) or "". `App::feed` sets a
//! function called before every frame with the scene and its time in
//! microseconds.
//!
//! The document is drawn at its designed size, centred in the terminal. Keys,
//! text, paste, the pointer and the wheel go to the scene. Ctrl+C copies what is
//! selected in it; with nothing selected it leaves, and so does Ctrl+Q. In a
//! terminal of a kind that knows more than the least, a copy goes to its
//! clipboard and the document's links can be opened; one that answers that it has
//! pixels gets the document's pictures with them. Headless:
//!
//! ```text
//! program --seconds S [--fps N] [--dump PATH]
//! ```
//!
//! runs frame k at round(k * 1e6 / N) microseconds (N defaults to 60) while
//! that is within S, the live data's clock showing midnight, 1 January 1970,
//! plus the scene's time, and writes the last frame to PATH, one line per
//! cell: x y scalar fg bg lead, colours flattened over black, and how its
//! letters look where they are not plain. Every Argand Stage export, in every language, writes the same cells for the same screen.
//!
//! The terminal is the SDK's POSIX host, reached through `argand::raw`, as
//! in the Rust player (apps/players/rust): one stage component paints a copy
//! of the scene's frame and hands every event to the scene.
#![allow(dead_code)]

use argand::{
    clipboard_key, raw, DispatchPolicy, Frame, Input, Letters, OffscreenFrame, Point, Rect, Rgba, Scene, SceneFeedOptions,
    SceneFeeds, SceneOptions, Size,
};
use std::cell::{Cell, RefCell};
use std::ffi::c_void;
use std::fs::{self, File};
use std::io::{BufWriter, IsTerminal, Write};
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::process::ExitCode;
use std::ptr;
use std::rc::Rc;
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

type Feed = Box<dyn FnMut(&mut Scene, u64)>;

/// A scene document with its live data, at its designed size.
pub struct App {
    title: String,
    steps: String,
    live: String,
    size: Size,
    feed: Option<Feed>,
}

/// What the stage and the loop share.
struct Shared {
    scene: RefCell<Scene>,
    /// A copy, so that the stage can paint it while the scene renders the next one.
    picture: RefCell<Option<OffscreenFrame>>,
    origin: Cell<Point>,
    quit: Cell<bool>,
}

impl App {
    pub fn new(title: &str, steps: &str, live: &str, size: Size) -> Self {
        Self {
            title: title.to_owned(),
            steps: steps.to_owned(),
            live: live.to_owned(),
            size,
            feed: None,
        }
    }

    /// A function to call before every frame, after the live data.
    pub fn feed(mut self, feed: impl FnMut(&mut Scene, u64) + 'static) -> Self {
        self.feed = Some(Box::new(feed));
        self
    }

    /// Run with the process's arguments; the result is its exit status.
    pub fn run(mut self) -> ExitCode {
        match self.main(std::env::args().skip(1).collect()) {
            Ok(code) => ExitCode::from(code),
            Err((message, code)) => {
                eprintln!("{}: {message}", self.title);
                ExitCode::from(code)
            }
        }
    }

    fn main(&mut self, args: Vec<String>) -> Result<u8, (String, u8)> {
        let (mut seconds, mut fps, mut dump) = (None, 60.0f64, None);
        let mut args = args.into_iter();
        while let Some(arg) = args.next() {
            let mut value = || args.next().ok_or(("an option needs a value".to_owned(), 2));
            match arg.as_str() {
                "--seconds" => seconds = Some(value()?.parse::<f64>().map_err(|_| ("--seconds: not a number".to_owned(), 2))?),
                "--fps" => fps = value()?.parse::<f64>().map_err(|_| ("--fps: not a number".to_owned(), 2))?,
                "--dump" => dump = Some(value()?),
                other => return Err((format!("unknown argument {other}\nusage: [--seconds S] [--fps N] [--dump PATH]"), 2)),
            }
        }
        let headless = dump.is_some() || seconds.is_some();
        let seconds = seconds.unwrap_or(4.0);
        if headless && (!(0.0..=3600.0).contains(&seconds) || !(1.0..=1000.0).contains(&fps)) {
            return Err(("--seconds is 0 to 3600 and --fps 1 to 1000".to_owned(), 2));
        }
        let (shared, mut live) = self.open(headless).map_err(|e| (e, 1))?;
        if headless {
            self.headless(&shared, live.as_mut(), seconds, fps, dump.as_deref()).map_err(|e| (e, 1))?;
            return Ok(0);
        }
        self.terminal(&shared, live.as_mut()).map_err(|e| (e, 1))
    }

    /// The scene with every vocabulary and the live data, then the document
    /// and the scene at time zero, drawn once: as Argand Stage opens it.
    fn open(&mut self, headless: bool) -> Result<(Rc<Shared>, Option<SceneFeeds>), String> {
        let mut scene = Scene::new(SceneOptions::default()).map_err(|e| format!("create: {e}"))?;
        scene
            .register_stock()
            .and_then(|()| scene.register_graph())
            .and_then(|()| scene.register_spatial())
            .and_then(|()| scene.register_simulation())
            .map_err(|e| format!("create: {e}"))?;
        let live = if self.live.is_empty() {
            None
        } else {
            let mut options = SceneFeedOptions::default();
            if !headless {
                let wall = SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0);
                options.wall_seconds = wall as i64;
                options.utc_offset_seconds = utc_offset();
            }
            Some(SceneFeeds::new(&self.live, options).map_err(|e| format!("the live data is not valid: {e}"))?)
        };
        scene.command(&self.steps).map_err(|_| scene.error().to_owned())?;
        scene.advance(0, raw::ARGAND_MOTION_FULL).map_err(|_| scene.error().to_owned())?;
        let shared = Rc::new(Shared {
            scene: RefCell::new(scene),
            picture: RefCell::new(None),
            origin: Cell::new(Point { x: 0, y: 0 }),
            quit: Cell::new(false),
        });
        {
            let mut scene = shared.scene.borrow_mut();
            let frame = scene.render(self.size).map_err(|e| e.message.clone())?;
            *shared.picture.borrow_mut() = Some(frame.copy().map_err(|e| e.to_string())?);
        }
        Ok((shared, live))
    }

    /// One frame at `now`: the live data, the feed, the clock and the frame.
    fn step(&mut self, shared: &Shared, live: Option<&mut SceneFeeds>, now: u64, strict: bool) -> Result<(), String> {
        let mut scene = shared.scene.borrow_mut();
        if let Some(live) = live {
            if live.run(&mut scene, now).is_err() && strict {
                return Err(format!("live data refused at {:.3} s: {}", now as f64 / 1e6, live.error()));
            }
        }
        if let Some(feed) = self.feed.as_mut() {
            feed(&mut scene, now);
        }
        scene.advance(now, raw::ARGAND_MOTION_FULL).map_err(|e| e.message.clone())?;
        let frame = scene.render(self.size).map_err(|e| e.message.clone())?;
        *shared.picture.borrow_mut() = Some(frame.copy().map_err(|e| e.to_string())?);
        Ok(())
    }

    fn headless(&mut self, shared: &Shared, mut live: Option<&mut SceneFeeds>, seconds: f64, fps: f64, dump: Option<&str>) -> Result<(), String> {
        let end = (seconds * 1e6 + 0.5) as u64;
        let mut k = 0u64;
        loop {
            let now = (k as f64 * 1e6 / fps + 0.5) as u64;
            if now > end {
                break;
            }
            self.step(shared, live.as_deref_mut(), now, true)?;
            k += 1;
        }
        if let Some(path) = dump {
            let mut scene = shared.scene.borrow_mut();
            let frame = scene.render(self.size).map_err(|e| e.message.clone())?;
            dump_frame(&frame, path).map_err(|e| format!("cannot write {path}: {e}"))?;
        }
        Ok(())
    }

    fn terminal(&mut self, shared: &Rc<Shared>, mut live: Option<&mut SceneFeeds>) -> Result<u8, String> {
        let mut report = raw::ArgandPosixTerminalReport::default();
        // SAFETY: descriptors 0 and 1; the report is written on success.
        let probed = unsafe { raw::argand_posix_terminal_probe(0, 1, ptr::null(), &mut report) };
        if probed != raw::ARGAND_RESULT_OK || !report.host_available || !std::io::stdin().is_terminal() || !std::io::stdout().is_terminal() {
            return Err("needs a terminal on stdin and stdout (or --dump PATH)".to_owned());
        }
        let stage = Stage::new(shared)?;
        let mut palette = [raw::ArgandRgba::default(); raw::ARGAND_XTERM256_COLORS as usize];
        // SAFETY: the palette holds the count it is asked for.
        unsafe { raw::argand_xterm256_palette(palette.as_mut_ptr(), palette.len()) };
        let options = raw::ArgandPosixHostOptions {
            input_fd: 0,
            output_fd: 1,
            capabilities: raw::ArgandTerminalCapabilities {
                // A terminal that says it knows more than the least gets the links, and what is copied.
                clipboard: report.extensions,
                links: report.extensions,
                // Pictures: with its own pixels where the terminal says it can, else with characters.
                pictures: raw::ArgandTerminalPictures {
                    way: if report.extensions { raw::ARGAND_PICTURES_ASK } else { raw::ARGAND_PICTURES_CHARACTERS },
                    ..Default::default()
                },
                ..report.capabilities
            },
            matte: Rgba { red: 0, green: 0, blue: 0, alpha: 255 },
            palette: raw::ArgandPaletteView { colors: palette.as_ptr(), count: palette.len() },
            input: ptr::null(),
            motion: raw::ARGAND_MOTION_FULL,
            output_timeout_ms: 5000,
            alternate_screen: true,
            hide_cursor: true,
            report_focus: true,
            catch_signals: true,
            reserved_key: None,
            reserved_context: ptr::null_mut(),
            after_input: None,
            input_context: ptr::null_mut(),
            color_reason: report.color_reason,
            ask_color: report.ask_color,
            ..Default::default()
        };
        let mut native = ptr::null_mut();
        // SAFETY: the tree outlives the host (the host is dropped first); the
        // palette and options are copied during open.
        let opened = unsafe { raw::argand_posix_host_open(stage.tree, 0, ptr::null(), &options, &mut native) };
        if opened != raw::ARGAND_RESULT_OK {
            return Err(format!("could not open the terminal ({opened})"));
        }
        let host = Host(native);
        // Placed and focused before any input is read: what is typed before the first picture reaches the screen.
        // SAFETY: the tree is live and no frame of it is borrowed.
        if unsafe { raw::argand_tree_publish(stage.tree, self.size) } == raw::ARGAND_RESULT_OK {
            stage.prepare();
        }
        // At the end of a synchronized frame tmux paints its whole pane again: it gets the changes alone.
        let tuning = raw::ArgandPosixHostTuning {
            hover: true,
            color_tolerance: 1,
            unsynchronized: std::env::var_os("TMUX").is_some(),
            ..Default::default()
        };
        // SAFETY: the host is open.
        unsafe { raw::argand_posix_host_tune(host.0, &tuning) };
        let policy = raw::ArgandDispatchPolicy { reserved: ptr::null(), reserved_count: 0, traverse_focus: false, clipboard: true };
        let epoch = Instant::now();
        let period = Duration::from_micros(16_666);
        while !shared.quit.get() {
            let started = Instant::now();
            let now = epoch.elapsed().as_micros() as u64;
            // Pictures in the scene keep their shape by the cells of this terminal.
            // SAFETY: the tree is live.
            let cell = unsafe { raw::argand_tree_cell_pixels(stage.tree) };
            shared.scene.borrow_mut().set_cell_pixels(cell).map_err(|e| e.message)?;
            self.step(shared, live.as_deref_mut(), now, false)?;
            stage.prepare();
            let mut step = raw::ArgandPosixStep::default();
            // SAFETY: the host is open; a failure or signal closes it before returning.
            let stepped = unsafe { raw::argand_posix_host_step(host.0, now, &policy, &mut step) };
            if stepped != raw::ARGAND_RESULT_OK {
                return Err(format!("the terminal host failed ({stepped})"));
            }
            if step.signal_number != 0 {
                return Ok((128 + step.signal_number).clamp(0, 255) as u8);
            }
            if let Some(rest) = period.checked_sub(started.elapsed()) {
                std::thread::sleep(rest);
            }
        }
        drop(host);
        Ok(0)
    }
}

/// Local time minus UTC, in seconds, from the C library's zone.
fn utc_offset() -> i32 {
    #[repr(C, align(8))]
    struct Tm([i32; 9], [u8; 64]);
    extern "C" {
        fn time(out: *mut i64) -> i64;
        fn gmtime_r(at: *const i64, out: *mut Tm) -> *mut Tm;
        fn mktime(tm: *mut Tm) -> i64;
    }
    // SAFETY: time, gmtime_r and mktime read and write only the values given;
    // Tm is larger than any platform's struct tm and starts with its nine ints.
    unsafe {
        let now = time(ptr::null_mut());
        let mut utc = Tm([0; 9], [0; 64]);
        if gmtime_r(&now, &mut utc).is_null() {
            return 0;
        }
        utc.0[8] = -1; // tm_isdst: let mktime decide
        (now - mktime(&mut utc)) as i32
    }
}

// ---- the dump -----------------------------------------------------------------

/// `above` composited over `below` in linear light, as the terminal presenter does.
fn over(below: Rgba, above: Rgba) -> std::io::Result<Rgba> {
    // Linear-light source-over, as the terminal presenter flattens a cell.
    let mut color = below;
    // SAFETY: both colours are plain values and the options pointer may be null.
    let result = unsafe { raw::argand_rgba_composite(below, above, std::ptr::null(), &mut color) };
    if result == raw::ARGAND_RESULT_OK {
        Ok(color)
    } else {
        Err(std::io::Error::other(format!("compositing a cell failed ({result})")))
    }
}

fn packed(color: Rgba) -> u32 {
    u32::from(color.red) << 16 | u32::from(color.green) << 8 | u32::from(color.blue)
}

/// Has `write` fill `PATH.tmp` and renames it over `path` when that succeeded,
/// so a failure leaves no partial file and keeps the file that was there.
fn write_atomically(
    path: &str,
    write: impl FnOnce(&mut BufWriter<File>) -> std::io::Result<()>,
) -> std::io::Result<()> {
    let temporary = format!("{path}.tmp");
    let result = (|| {
        let mut out = BufWriter::new(File::create(&temporary)?);
        write(&mut out)?;
        // The data reaches the disk before the name does.
        out.into_inner().map_err(|error| error.into_error())?.sync_all()?;
        fs::rename(&temporary, path)
    })();
    if result.is_err() {
        let _ = fs::remove_file(&temporary);
    }
    result
}

/// One line per cell, `x y scalar fg bg lead`: colours flattened over black,
/// scalar 32 for a cell with no visible glyph, lead 0 for the continuation of
/// a wide glyph.
fn dump_frame(frame: &Frame<'_>, path: &str) -> std::io::Result<()> {
    write_atomically(path, |out| write_cells(out, frame))
}

fn write_cells(out: &mut impl Write, frame: &Frame<'_>) -> std::io::Result<()> {
    let matte = Rgba { red: 0, green: 0, blue: 0, alpha: 255 };
    let size = frame.size();
    for y in 0..size.rows as i32 {
        for x in 0..size.columns as i32 {
            let at = Point { x, y };
            let Ok(cell) = frame.cell(at) else { continue };
            let background = frame.background(at).map(|(color, _)| color).unwrap_or_default();
            let bg = over(matte, background)?;
            let fg = over(bg, cell.style.foreground)?;
            let lead = cell.lead == at;
            let mut scalar = 0x20;
            if !cell.glyph.is_empty() && cell.style.foreground.alpha != 0 && lead {
                scalar = cell.glyph.chars().next().map_or(0x20, u32::from);
            }
            write!(out, "{x} {y} {scalar} {} {} {}", packed(fg), packed(bg), u8::from(lead))?;
            // How its letters look, only where they are not plain.
            if cell.letters != Letters::PLAIN {
                write!(out, " {}", cell.letters.0)?;
            }
            writeln!(out)?;
        }
    }
    Ok(())
}

// ---- the stage ------------------------------------------------------------------

/// Lay the part of a frame that fits down at `origin`, with its links and its pictures.
fn lay(paint: *mut raw::ArgandPaintContext, frame: Frame<'_>, origin: Point, room: Size) -> raw::ArgandResult {
    let size = Size { columns: frame.size().columns.min(room.columns), rows: frame.size().rows.min(room.rows) };
    let layer = raw::ArgandPanelLayer {
        source: frame.as_ptr(),
        region: Rect { origin: Point { x: 0, y: 0 }, size },
        viewport: Rect { origin, size },
        pose: raw::ArgandPanelPose { scale: raw::ArgandPoint { x: 1.0, y: 1.0 }, opacity: 1.0, ..Default::default() },
        ..Default::default()
    };
    // SAFETY: `paint` is the live context of the caller's callback, and the frame outlives the call.
    unsafe { raw::argand_paint_project_panels(paint, &layer, 1) }
}

fn byte_view(text: &str) -> raw::ArgandByteView {
    raw::ArgandByteView { data: text.as_ptr().cast(), count: text.len() }
}

fn text_of<'a>(view: raw::ArgandByteView) -> Option<&'a str> {
    if view.count == 0 {
        return Some("");
    }
    // SAFETY: the event owns these bytes for the callback; the slice is not kept past it.
    let bytes = unsafe { std::slice::from_raw_parts(view.data.cast::<u8>(), view.count) };
    std::str::from_utf8(bytes).ok()
}

/// The scene's input from a tree event, the pointer moved by `origin`.
fn input_of(event: &raw::ArgandEvent, origin: Point) -> Option<Input<'_>> {
    let moved = |mut pointer: raw::ArgandPointerInput| {
        pointer.position.x -= origin.x;
        pointer.position.y -= origin.y;
        pointer
    };
    // SAFETY: each arm reads the union member the event kind selects.
    unsafe {
        Some(match event.kind {
            raw::ARGAND_EVENT_KEY => Input::Key { key: event.data.key, text: "" },
            raw::ARGAND_EVENT_TEXT => Input::Text(text_of(event.data.text)?),
            raw::ARGAND_EVENT_PASTE => Input::Paste(text_of(event.data.text)?),
            raw::ARGAND_EVENT_POINTER_DOWN => Input::PointerDown(moved(event.data.pointer)),
            raw::ARGAND_EVENT_POINTER_MOVE => Input::PointerMove(moved(event.data.pointer)),
            raw::ARGAND_EVENT_POINTER_UP => Input::PointerUp(moved(event.data.pointer)),
            raw::ARGAND_EVENT_WHEEL => {
                let mut wheel = event.data.wheel;
                wheel.position.x -= origin.x;
                wheel.position.y -= origin.y;
                Input::Wheel(wheel)
            }
            raw::ARGAND_EVENT_POINTER_CANCEL => Input::PointerCancel(event.data.pointer_cancel),
            raw::ARGAND_EVENT_HOST_CANCEL => Input::HostCancel(event.data.reason),
            raw::ARGAND_EVENT_COPY => Input::Copy,
            raw::ARGAND_EVENT_CUT => Input::Cut,
            raw::ARGAND_EVENT_SELECT_ALL => Input::SelectAll,
            _ => return None,
        })
    }
}

/// A callback body that never unwinds into C.
fn guard(body: impl FnOnce() -> raw::ArgandResult) -> raw::ArgandResult {
    catch_unwind(AssertUnwindSafe(body)).unwrap_or(raw::ARGAND_RESULT_CALLBACK_FAILED)
}

unsafe extern "C" fn measure(_: *const c_void, _: *mut raw::ArgandMeasureContext, constraints: raw::ArgandConstraints, preferred: *mut Size) -> raw::ArgandResult {
    let pick = |range: raw::ArgandExtentRange, fallback: u32| if range.bounded { range.max } else { fallback };
    unsafe { *preferred = Size { columns: pick(constraints.columns, 80), rows: pick(constraints.rows, 24) } };
    raw::ARGAND_RESULT_OK
}

unsafe extern "C" fn layout(_: *const c_void, _: *mut raw::ArgandLayoutContext, _: Size) -> raw::ArgandResult {
    raw::ARGAND_RESULT_OK
}

unsafe extern "C" fn paint(state: *const c_void, context: *mut raw::ArgandPaintContext, assigned: Size) -> raw::ArgandResult {
    guard(|| {
        let shared = unsafe { &*state.cast::<Shared>() };
        let Ok(picture) = shared.picture.try_borrow() else { return raw::ARGAND_RESULT_OK };
        let Some(picture) = picture.as_ref() else { return raw::ARGAND_RESULT_OK };
        let size = picture.frame().size();
        let origin = Point {
            x: (assigned.columns.saturating_sub(size.columns) / 2) as i32,
            y: (assigned.rows.saturating_sub(size.rows) / 2) as i32,
        };
        shared.origin.set(origin);
        lay(context, picture.frame(), origin, assigned)
    })
}

unsafe extern "C" fn event(state: *mut c_void, context: *mut raw::ArgandEventContext, event: *const raw::ArgandEvent, reply: *mut raw::ArgandEventReply) -> raw::ArgandResult {
    guard(|| {
        let shared = unsafe { &*state.cast::<Shared>() };
        let (event, reply) = unsafe { (&*event, &mut *reply) };
        if unsafe { raw::argand_event_phase(context) } != raw::ARGAND_EVENT_TARGET {
            return raw::ARGAND_RESULT_OK;
        }
        let mut input = input_of(event, shared.origin.get());
        // Left for the host when the screen has no use for it: a key that types a character, a paste key, and what a
        // menu asks for.
        let mut leaves = matches!(event.kind, raw::ARGAND_EVENT_COPY | raw::ARGAND_EVENT_CUT | raw::ARGAND_EVENT_SELECT_ALL)
            || matches!(input, Some(Input::Paste("")));
        let mut ends = false;
        if event.kind == raw::ARGAND_EVENT_KEY {
            // SAFETY: a key event carries a key.
            let pressed = unsafe { event.data.key };
            let down = pressed.state != raw::ARGAND_KEY_RELEASE;
            if down && pressed.modifiers & raw::ARGAND_MOD_CONTROL != 0 {
                if pressed.key == u32::from('q') {
                    shared.quit.set(true);
                    return raw::ARGAND_RESULT_OK;
                }
                if pressed.key == u32::from('c') {
                    // Ctrl+C copies what is selected in the screen, and ends the program when nothing is.
                    ends = true;
                    input = Some(Input::Copy);
                }
            }
            let chord = raw::ARGAND_MOD_ALT | raw::ARGAND_MOD_CONTROL | raw::ARGAND_MOD_SUPER | raw::ARGAND_MOD_HYPER | raw::ARGAND_MOD_META;
            let types = down && pressed.modifiers & chord == 0 && pressed.key >= 0x20 && pressed.key != 0x7f && pressed.key < 0x110000;
            leaves = types || clipboard_key(&pressed) == Some(raw::ARGAND_EVENT_PASTE);
        }
        let mut used = false;
        if let (Some(input), Ok(mut scene)) = (input, shared.scene.try_borrow_mut()) {
            if let Ok(report) = scene.dispatch(event.at, input, DispatchPolicy { reserved: &[], traverse_focus: true, clipboard: true }) {
                used = report.consumed;
                if report.copied {
                    // SAFETY: `context` is the live context of this callback, and the tree copies the bytes. The host
                    // puts them on the terminal's clipboard.
                    unsafe { raw::argand_event_copy(context, byte_view(scene.copied())) };
                }
                // A press on a hint, as "n next", presses its key around the screen: this program hears it as from the
                // keyboard.
                if let Some((key, _)) = scene.take_pressed_key() {
                    // SAFETY: as above.
                    unsafe { raw::argand_event_press_key(context, &key) };
                }
            }
        }
        if ends && !used {
            shared.quit.set(true);
        }
        if event.kind == raw::ARGAND_EVENT_POINTER_DOWN {
            reply.capture = raw::ARGAND_CAPTURE_TAKE;
        }
        if event.kind == raw::ARGAND_EVENT_POINTER_UP {
            reply.capture = raw::ARGAND_CAPTURE_RELEASE;
        }
        // A key that types a character is left unconsumed so its text follows, unless the screen used the key itself.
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

/// The terminal's tree with the stage mounted in it.
struct Stage {
    tree: *mut raw::ArgandTree,
    node: raw::ArgandNodeId,
}

impl Stage {
    fn new(shared: &Rc<Shared>) -> Result<Self, String> {
        let mut tree = ptr::null_mut();
        // SAFETY: stock allocator; `tree` is written on success.
        let result = unsafe { raw::argand_tree_create(ptr::null(), &mut tree) };
        if result != raw::ARGAND_RESULT_OK {
            return Err(format!("could not create the tree ({result})"));
        }
        let root = raw::ArgandNodeId { tree: ptr::null(), slot: 0, generation: 0 };
        let mut node = root;
        let state = Rc::into_raw(Rc::clone(shared)).cast_mut().cast::<c_void>();
        let options = raw::ArgandMountOptions { enabled: true, focusable: true, hit_testable: true };
        // SAFETY: the root parent is the zero id; the state is released by `dispose`.
        let result = unsafe { raw::argand_tree_mount(tree, root, &OPS, state, options, &mut node) };
        if result != raw::ARGAND_RESULT_OK {
            drop(unsafe { Rc::from_raw(state.cast::<Shared>()) });
            unsafe { raw::argand_tree_destroy(tree) };
            return Err(format!("could not mount the stage ({result})"));
        }
        Ok(Self { tree, node })
    }

    /// Before each frame: keep the stage focused and ask it to repaint.
    fn prepare(&self) {
        // SAFETY: the tree is live and owned by this stage.
        unsafe {
            if raw::argand_tree_focus(self.tree).tree.is_null() {
                let _ = raw::argand_tree_set_focus(self.tree, self.node);
            }
            let _ = raw::argand_tree_invalidate(self.tree, self.node, raw::ARGAND_INVALIDATE_PAINT);
        }
    }
}

impl Drop for Stage {
    fn drop(&mut self) {
        // SAFETY: the host that borrowed this tree is closed before the stage drops.
        unsafe { raw::argand_tree_destroy(self.tree) };
    }
}

/// An open POSIX host. Dropping it restores the terminal.
struct Host(*mut raw::ArgandPosixHost);

impl Drop for Host {
    fn drop(&mut self) {
        // SAFETY: the host is live until this destroy, which also closes it.
        unsafe { raw::argand_posix_host_destroy(self.0) };
    }
}
