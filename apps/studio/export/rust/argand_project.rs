//! argand_app.rs: run a project of several screens as a terminal application, in Rust.
//!
//! On the Argand Rust binding, with no other code behind it. Argand Stage's
//! export of such a project puts it beside main.rs (in the SDK's sources it is
//! apps/studio/export/rust/argand_project.rs; a project of one screen gets the
//! smaller argand_app.rs beside it there):
//!
//! ```text
//! mod argand_app;
//! use argand_app::{App, Event, Program};
//!
//! fn on_event(app: &mut App, event: &Event) -> Result<(), argand::SceneError> {
//!     if event.name == "/out/silence" {
//!         app.set("alarm-is-off", true)?;
//!     }
//!     Ok(())
//! }
//!
//! fn main() -> std::process::ExitCode {
//!     Program::new("Harbour desk", DOCUMENT).on_event(on_event).run()
//! }
//! ```
//!
//! DOCUMENT is an argand.screens.v1 document (docs/PROJECTS.md): the screens,
//! what they share and how one goes to another. `on_event` gets every `Event`
//! once, in order: /out/... is what the document says to its program,
//! /project/moved and /project/refused are the player's own.
//! `Program::on_frame` sets a function called before every frame with the
//! project's time in microseconds: the place for data of your own that
//! changes. Both get the `App`, whose `set`, `raise`, `go` and `quit` take
//! effect in the next frame; an error either of them returns ends the program.
//!
//! The screens are drawn at their designed size, centred in the terminal.
//! Keys, text, paste, the pointer and the wheel go to the screen in view.
//! Ctrl+C copies what is selected in it; with nothing selected it leaves, and
//! so does Ctrl+Q. In a terminal of a kind that knows more than the least, a
//! copy goes to its clipboard and the document's links can be opened; one that
//! answers that it has pixels gets the document's pictures with them. Headless:
//!
//! ```text
//! program [--events FILE] [--seconds S] [--fps N] [--dump PATH] [--mock] [--seed N] [--case NAME]
//! ```
//!
//! runs frame k at round(k * 1e6 / N) microseconds (N defaults to 60) while
//! that is within S. FILE says what happens at which time, a line each, such as
//! "at 1200 key b" and "at 1400 dump in-the-move.cells" (docs/PROJECTS.md, "The
//! same cells, twice"); without --seconds the run then ends with its last line.
//! The clocks show midnight, 1 January 1970, plus the project's time, and the
//! last frame is written to PATH, one line per cell: x y scalar fg bg lead,
//! colours flattened over black, and how its letters look where they are not
//! plain. Argand Stage and its exports in every language write the same cells
//! for the same project and the same FILE.
//!
//! --mock makes up what the program's connections would bring: the same values
//! for the same --seed, in every language. --case NAME shows them empty, missing,
//! late, much too large and so on (docs/PROJECTS.md, "Mock data"). Either of
//! the two turns it on. The window's title and a line after the end then say
//! that it was mock data.
//!
//! The terminal is the SDK's POSIX host, reached through `argand::raw`, as in
//! the Rust player (apps/players/rust): one stage component paints a copy of
//! the frame and hands every event to the project.
#![allow(dead_code)]

use argand::{clipboard_key, raw, DispatchPolicy, Frame, Input, Letters, OffscreenFrame, Point, Rect, Rgba, SceneError, SceneProject, Size};
use std::cell::{Cell, RefCell, RefMut};
use std::ffi::c_void;
use std::fs::{self, File};
use std::io::{BufWriter, IsTerminal, Read, Write};
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::process::ExitCode;
use std::ptr;
use std::rc::Rc;
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

/// Something that happened in the project.
pub type Event = argand::SceneProjectEvent;

type OnEvent = Box<dyn FnMut(&mut App, &Event) -> Result<(), SceneError>>;
type OnFrame = Box<dyn FnMut(&mut App, u64) -> Result<(), SceneError>>;

/// A document of several screens and what the program does with it.
pub struct Program {
    title: String,
    document: String,
    on_event: Option<OnEvent>,
    on_frame: Option<OnFrame>,
}

/// The running project, for `on_event` and `on_frame`.
pub struct App {
    shared: Rc<Shared>,
}

/// What the stage and the loop share.
struct Shared {
    project: RefCell<SceneProject>,
    size: Size,
    /// A copy, so that the stage can paint it while the project goes on, and which frame it is.
    picture: RefCell<Option<(OffscreenFrame, u64)>>,
    origin: Cell<Point>,
    quit: Cell<bool>,
}

/// A value that a shared field can take, as JSON of its kind.
pub trait Value {
    fn json(&self) -> String;
}

macro_rules! plain_values {
    ($($kind:ty),*) => { $(impl Value for $kind { fn json(&self) -> String { self.to_string() } })* };
}
plain_values!(bool, i32, i64, u32, u64, usize);

impl Value for f64 {
    fn json(&self) -> String {
        if self.is_finite() { self.to_string() } else { "null".to_owned() }
    }
}

impl Value for f32 {
    fn json(&self) -> String {
        f64::from(*self).json()
    }
}

impl Value for str {
    fn json(&self) -> String {
        let mut out = String::from("\"");
        for letter in self.chars() {
            match letter {
                '"' => out.push_str("\\\""),
                '\\' => out.push_str("\\\\"),
                letter if (letter as u32) < 0x20 => out.push_str(&format!("\\u{:04x}", letter as u32)),
                letter => out.push(letter),
            }
        }
        out.push('"');
        out
    }
}

impl Value for String {
    fn json(&self) -> String {
        self.as_str().json()
    }
}

impl<T: Value + ?Sized> Value for &T {
    fn json(&self) -> String {
        (**self).json()
    }
}

/// `None`: the field has no value now.
impl<T: Value> Value for Option<T> {
    fn json(&self) -> String {
        self.as_ref().map_or_else(|| "null".to_owned(), Value::json)
    }
}

/// JSON as it is, for a list of numbers or a table.
pub struct Json<'a>(pub &'a str);

impl Value for Json<'_> {
    fn json(&self) -> String {
        self.0.to_owned()
    }
}

impl App {
    /// Give a shared field that the program sets a value of its kind.
    pub fn set(&mut self, field: &str, value: impl Value) -> Result<(), SceneError> {
        self.project().set(field, &value.json())
    }

    /// An event for the rules of the screen in view and of any screen; `payload` is JSON.
    pub fn raise(&mut self, event: &str, value: f64, payload: Option<&str>) -> Result<(), SceneError> {
        self.project().raise(event, value, payload.unwrap_or(""))
    }

    /// A move by its id, a screen by its id, or "back".
    pub fn go(&mut self, move_or_screen: &str) -> Result<(), SceneError> {
        self.project().go(move_or_screen)
    }

    /// End the program after this frame.
    pub fn quit(&mut self) {
        self.shared.quit.set(true);
    }

    /// The player itself. Give it back before the function returns.
    pub fn project(&self) -> RefMut<'_, SceneProject> {
        self.shared.project.borrow_mut()
    }
}

impl Program {
    pub fn new(title: &str, document: &str) -> Self {
        Self { title: title.to_owned(), document: document.to_owned(), on_event: None, on_frame: None }
    }

    /// A function to call with everything that happens in the project.
    pub fn on_event(mut self, on_event: impl FnMut(&mut App, &Event) -> Result<(), SceneError> + 'static) -> Self {
        self.on_event = Some(Box::new(on_event));
        self
    }

    /// A function to call before every frame.
    pub fn on_frame(mut self, on_frame: impl FnMut(&mut App, u64) -> Result<(), SceneError> + 'static) -> Self {
        self.on_frame = Some(Box::new(on_frame));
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
        let (mut seconds, mut fps, mut dump, mut events) = (None, 60.0f64, None, None);
        let (mut mock, mut seed, mut case) = (false, None, None);
        let mut args = args.into_iter();
        while let Some(arg) = args.next() {
            let mut value = || args.next().ok_or(("an option needs a value".to_owned(), 2));
            match arg.as_str() {
                "--events" => events = Some(value()?),
                "--seconds" => seconds = Some(value()?.parse::<f64>().map_err(|_| ("--seconds: not a number".to_owned(), 2))?),
                "--fps" => fps = value()?.parse::<f64>().map_err(|_| ("--fps: not a number".to_owned(), 2))?,
                "--dump" => dump = Some(value()?),
                "--mock" => mock = true,
                "--seed" => {
                    let number = value()?.parse::<u32>().ok().filter(|seed| *seed != 0);
                    seed = Some(number.ok_or(("--seed is 1 to 4294967295".to_owned(), 2))?);
                }
                "--case" => case = Some(value()?),
                other => return Err((format!("unknown argument {other}\nusage: [--events FILE] [--seconds S] [--fps N] [--dump PATH] [--mock] [--seed N] [--case NAME]"), 2)),
            }
        }
        let headless = dump.is_some() || seconds.is_some() || events.is_some();
        // As long as was asked for, or as the file of events takes, or four seconds.
        if headless && seconds.is_none() && events.is_none() {
            seconds = Some(4.0);
        }
        if headless && (!seconds.is_none_or(|seconds| (0.0..=3600.0).contains(&seconds)) || !(1.0..=1000.0).contains(&fps)) {
            return Err(("--seconds is 0 to 3600 and --fps 1 to 1000".to_owned(), 2));
        }
        let mut project = SceneProject::new(&self.document).map_err(|e| (e.message, 1))?;
        if mock || seed.is_some() || case.is_some() {
            project.mock(Some(case.as_deref().unwrap_or("")), seed.unwrap_or(0)).map_err(|e| (e.message, 2))?;
        }
        let mocking = project.mocking().is_some();
        let mut app = self.open(project, headless, events.as_deref()).map_err(|e| (e, 1))?;
        let ended = if headless {
            self.headless(&mut app, seconds, fps, dump.as_deref()).map(|()| 0)
        } else {
            self.terminal(&mut app, mocking)
        };
        if mocking {
            eprintln!("{}: that was mock data, made up by the program", self.title);
        }
        ended.map_err(|e| (e, 1))
    }

    /// The project with the clock of a run without a terminal or of this machine, the file of events, and the first
    /// screen at time zero, drawn once: as Argand Stage opens it.
    fn open(&mut self, mut project: SceneProject, headless: bool, events: Option<&str>) -> Result<App, String> {
        if !headless {
            let wall = SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0);
            project.set_clock(wall as i64, utc_offset()).map_err(|e| e.message)?;
        }
        if let Some(path) = events {
            let mut text = String::new();
            let file = File::open(path).map_err(|e| format!("cannot read {path}: {e}"))?;
            file.take((16 << 20) + 1).read_to_string(&mut text).map_err(|e| format!("cannot read {path}: {e}"))?;
            project.script(&text).map_err(|e| format!("{path}: {}", e.message))?;
        }
        let size = project.size();
        let mut app = App {
            shared: Rc::new(Shared {
                project: RefCell::new(project),
                size,
                picture: RefCell::new(None),
                origin: Cell::new(Point { x: 0, y: 0 }),
                quit: Cell::new(false),
            }),
        };
        self.step(&mut app, 0, headless)?;
        Ok(app)
    }

    /// One frame at `now`; which one it is. A rule that is refused ends a headless run, and in a terminal stops nothing else.
    fn step(&mut self, app: &mut App, now: u64, strict: bool) -> Result<u64, String> {
        if let Some(on_frame) = self.on_frame.as_mut() {
            on_frame(app, now).map_err(|e| e.message)?;
        }
        let advanced = app.project().advance(now, raw::ARGAND_MOTION_FULL);
        if let (Err(refused), true) = (advanced, strict) {
            return Err(format!("at {:.3} s: {}", now as f64 / 1e6, refused.message));
        }
        let generation = app.project().generation().map_err(|e| e.message)?;
        // Only another picture is taken, and painted, again.
        let known = app.shared.picture.borrow().as_ref().map(|(_, known)| *known);
        if known != Some(generation) {
            let drawn = app.project().render().map_err(|e| e.message)?;
            *app.shared.picture.borrow_mut() = Some(drawn);
        }
        // The frames that the file of events asks for.
        loop {
            let Some(path) = app.project().script_dump().map_err(|e| e.message)? else { break };
            app.dump(&path)?;
        }
        loop {
            let Some(event) = app.project().next_event().map_err(|e| e.message)? else { break };
            if let Some(on_event) = self.on_event.as_mut() {
                on_event(app, &event).map_err(|e| e.message)?;
            }
        }
        Ok(generation)
    }

    /// Without a terminal on an exact clock, up to `seconds` or, without them, to the last line of the file of events.
    fn headless(&mut self, app: &mut App, seconds: Option<f64>, fps: f64, dump: Option<&str>) -> Result<(), String> {
        let end = seconds.map(|seconds| (seconds * 1e6 + 0.5) as u64);
        let mut k = 0u64;
        while !app.shared.quit.get() {
            let now = (k as f64 * 1e6 / fps + 0.5) as u64;
            if end.is_some_and(|end| now > end) {
                break;
            }
            self.step(app, now, true)?;
            if end.is_none() && app.project().script_left() == 0 {
                break;
            }
            k += 1;
        }
        dump.map_or(Ok(()), |path| app.dump(path))
    }

    fn terminal(&mut self, app: &mut App, mocking: bool) -> Result<u8, String> {
        let mut report = raw::ArgandPosixTerminalReport::default();
        // SAFETY: descriptors 0 and 1; the report is written on success.
        let probed = unsafe { raw::argand_posix_terminal_probe(0, 1, ptr::null(), &mut report) };
        if probed != raw::ARGAND_RESULT_OK || !report.host_available || !std::io::stdin().is_terminal() || !std::io::stdout().is_terminal() {
            return Err("needs a terminal on stdin and stdout (or --dump PATH)".to_owned());
        }
        let stage = Stage::new(&app.shared)?;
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
        // Dropped after the host, which gives the terminal back first.
        let _titled = (mocking && report.extensions).then(|| Titled::new(&self.title));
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
        if unsafe { raw::argand_tree_publish(stage.tree, app.shared.size) } == raw::ARGAND_RESULT_OK {
            stage.prepare(true);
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
        let mut shown = None;
        while !app.shared.quit.get() {
            let started = Instant::now();
            let now = epoch.elapsed().as_micros() as u64;
            // Pictures on the screens keep their shape by the cells of this terminal.
            // SAFETY: the tree is live.
            let cell = unsafe { raw::argand_tree_cell_pixels(stage.tree) };
            app.project().set_cell_pixels(cell).map_err(|e| e.message)?;
            let generation = Some(self.step(app, now, false)?);
            // Only another picture is painted again.
            stage.prepare(generation != shown);
            shown = generation;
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

/// The window's title says that the values are made up; its own comes back at the end.
struct Titled;

impl Titled {
    fn new(title: &str) -> Self {
        let plain: String = title.chars().filter(|letter| !letter.is_control()).collect();
        print!("\x1b[22;2t\x1b]2;{plain}, mock data\x1b\\");
        let _ = std::io::stdout().flush();
        Self
    }
}

impl Drop for Titled {
    fn drop(&mut self) {
        print!("\x1b[23;2t");
        let _ = std::io::stdout().flush();
    }
}

impl App {
    fn dump(&self, path: &str) -> Result<(), String> {
        let picture = self.shared.picture.borrow();
        let Some((frame, _)) = picture.as_ref() else { return Err("no frame to write".to_owned()) };
        dump_frame(&frame.frame(), path).map_err(|e| format!("cannot write {path}: {e}"))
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

/// The project's input from a tree event, the pointer moved by `origin`.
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
        let Some((picture, _)) = picture.as_ref() else { return raw::ARGAND_RESULT_OK };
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
        if let (Some(input), Ok(mut project)) = (input, shared.project.try_borrow_mut()) {
            if let Ok(report) = project.dispatch(event.at, input, DispatchPolicy { reserved: &[], traverse_focus: true, clipboard: true }) {
                used = report.consumed;
                if report.copied {
                    // SAFETY: `context` is the live context of this callback, and the tree copies the bytes. The host
                    // puts them on the terminal's clipboard.
                    unsafe { raw::argand_event_copy(context, byte_view(project.copied())) };
                }
                // A press on a hint, as "n next", presses its key around the screen: this program hears it as from the
                // keyboard.
                if let Some((key, _)) = project.take_pressed_key() {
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

    /// Before each frame: keep the stage focused, and ask it to repaint when there is something new.
    fn prepare(&self, fresh: bool) {
        // SAFETY: the tree is live and owned by this stage.
        unsafe {
            if raw::argand_tree_focus(self.tree).tree.is_null() {
                let _ = raw::argand_tree_set_focus(self.tree, self.node);
            }
            if fresh {
                let _ = raw::argand_tree_invalidate(self.tree, self.node, raw::ARGAND_INVALIDATE_PAINT);
            }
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
