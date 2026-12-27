// The standalone Rust program decodes the scene with the installed SDK's JSON reader.
export function generateRust({name}) {
    const main = String.raw`use argand::{raw, Frame, Letters, Point, Rgba, Scene, SceneOptions, Size};
use std::error::Error;
use std::ffi::CStr;
use std::fs::{self, File};
use std::io::{self, BufWriter, Write};
use std::path::PathBuf;
use std::ptr::{self, NonNull};

const NONE: u32 = raw::ARGAND_JSON_NONE as u32;
type Failure = Box<dyn Error>;

struct Json(NonNull<raw::ArgandJson>);

impl Json {
    fn parse(bytes: &[u8]) -> Result<Self, Failure> {
        let input = raw::ArgandByteView {
            data: bytes.as_ptr().cast(),
            count: bytes.len(),
        };
        let mut json = ptr::null_mut();
        let mut error = raw::ArgandJsonError::default();
        // The parser copies the input into its own storage and initializes error on failure.
        let status =
            unsafe { raw::argand_json_parse(ptr::null(), input, ptr::null(), &mut json, &mut error) };
        if status != raw::ARGAND_RESULT_OK {
            let reason = unsafe { CStr::from_ptr(error.message.as_ptr()) }.to_string_lossy();
            return Err(format!("invalid scene JSON at byte {}: {reason}", error.offset).into());
        }
        Ok(Self(NonNull::new(json).ok_or("missing parsed scene")?))
    }

    fn token(&self, index: u32) -> Option<&raw::ArgandJsonToken> {
        // All token borrows end before the owned JSON is destroyed.
        unsafe { raw::argand_json_token(self.0.as_ptr(), index).as_ref() }
    }

    fn field(&self, object: u32, key: &CStr) -> u32 {
        unsafe { raw::argand_json_field(self.0.as_ptr(), object, key.as_ptr()) }
    }

    fn first(&self, container: u32) -> u32 {
        unsafe { raw::argand_json_first(self.0.as_ptr(), container) }
    }

    fn after(&self, container: u32, child: u32) -> u32 {
        unsafe { raw::argand_json_after(self.0.as_ptr(), container, child) }
    }

    fn text(&self, index: u32) -> Result<&str, Failure> {
        let view = unsafe { raw::argand_json_span(self.0.as_ptr(), index) };
        if view.count == 0 || view.data.is_null() {
            return Err("missing scene value".into());
        }
        let bytes = unsafe { std::slice::from_raw_parts(view.data.cast(), view.count) };
        Ok(std::str::from_utf8(bytes)?)
    }

    fn unsigned(&self, index: u32, name: &str) -> Result<u64, Failure> {
        if self
            .token(index)
            .is_some_and(|token| token.type_ == raw::ARGAND_JSON_NUMBER)
        {
            if let Ok(value) = self.text(index)?.parse::<u64>() {
                return Ok(value);
            }
        }
        Err(format!("{name} must be an unsigned integer").into())
    }

    fn size(&self) -> Result<Size, Failure> {
        let index = self.field(0, c"size");
        if !self
            .token(index)
            .is_some_and(|token| token.type_ == raw::ARGAND_JSON_ARRAY && token.count == 2)
        {
            return Err("scene size must contain positive columns and rows".into());
        }
        let first = self.first(index);
        let columns = self.unsigned(first, "columns")?;
        let rows = self.unsigned(self.after(index, first), "rows")?;
        if columns == 0 || rows == 0 || columns > i32::MAX as u64 || rows > i32::MAX as u64 {
            return Err("scene size is out of range".into());
        }
        Ok(Size {
            columns: columns as u32,
            rows: rows as u32,
        })
    }
}

impl Drop for Json {
    fn drop(&mut self) {
        unsafe { raw::argand_json_destroy(self.0.as_ptr()) };
    }
}

fn play(scene: &mut Scene, doc: &Json, target: u64) -> Result<(), Failure> {
    let steps = doc.field(0, c"steps");
    if !doc
        .token(steps)
        .is_some_and(|token| token.type_ == raw::ARGAND_JSON_ARRAY)
    {
        return Err("scene requires a steps array".into());
    }
    let mut step = doc.first(steps);
    let mut index = 0;
    while step != NONE {
        let advance = doc.field(step, c"advance");
        if advance != NONE && doc.field(step, c"op") == NONE {
            let at = doc.unsigned(advance, &format!("step {index} advance"))?;
            if at > target {
                break;
            }
            scene
                .advance(at, raw::ARGAND_MOTION_FULL)
                .map_err(|error| format!("step {index} advance: {error}"))?;
        } else {
            scene
                .command(doc.text(step)?)
                .map_err(|error| format!("step {index}: {error}"))?;
        }
        step = doc.after(steps, step);
        index += 1;
    }
    scene
        .advance(target, raw::ARGAND_MOTION_FULL)
        .map_err(|error| format!("final advance: {error}"))?;
    Ok(())
}

fn packed(color: Rgba) -> u32 {
    (u32::from(color.red) << 16) | (u32::from(color.green) << 8) | u32::from(color.blue)
}

fn scalar(glyph: &str) -> u32 {
    let mut chars = glyph.chars();
    match (chars.next(), chars.next()) {
        (None, _) => u32::from(' '),
        (Some(first), None) => u32::from(first),
        _ => 0xfffd,
    }
}

fn write_frame(dst: impl Write, frame: &Frame<'_>, dump: bool) -> Result<(), Failure> {
    let mut out = BufWriter::new(dst);
    let size = frame.size();
    for y in 0..size.rows as i32 {
        for x in 0..size.columns as i32 {
            let point = Point { x, y };
            let cell = frame.cell(point)?;
            let (fg, bg) = (cell.style.foreground, cell.style.background);
            if dump {
                write!(
                    out,
                    "{x}\t{y}\t{}\t{}\t{}",
                    scalar(cell.glyph),
                    packed(fg),
                    packed(bg)
                )?;
                if cell.letters != Letters::PLAIN {
                    write!(out, "\t{}\t{}", u8::from(cell.lead == point), cell.letters.0)?;
                }
                writeln!(out)?;
            } else if cell.glyph.is_empty() || cell.lead == point {
                let glyph = if cell.glyph.is_empty() {
                    " "
                } else {
                    cell.glyph
                };
                write!(
                    out,
                    "\x1b[38;2;{};{};{};48;2;{};{};{}m{glyph}",
                    fg.red, fg.green, fg.blue, bg.red, bg.green, bg.blue
                )?;
            }
        }
        if !dump {
            writeln!(out, "\x1b[0m")?;
        }
    }
    Ok(out.flush()?)
}

fn run() -> Result<(), Failure> {
    let mut args = std::env::args_os().skip(1);
    let (mut scene_path, mut dump_path, mut target) = (PathBuf::from("scene.json"), None, None);
    while let Some(flag) = args.next() {
        match flag.to_str() {
            Some("--help" | "-h") => {
                println!("usage: scene [--scene PATH] [--time MS] [--dump PATH]");
                return Ok(());
            }
            Some("--scene") => scene_path = args.next().ok_or("--scene requires a path")?.into(),
            Some("--dump") => {
                dump_path = Some(PathBuf::from(args.next().ok_or("--dump requires a path")?))
            }
            Some("--time") => {
                target = Some(
                    args.next()
                        .and_then(|value| value.to_str().and_then(|text| text.parse::<u64>().ok()))
                        .and_then(|ms| ms.checked_mul(1000))
                        .ok_or("time must be a nonnegative integer in milliseconds")?,
                );
            }
            _ => return Err(format!("unexpected argument {:?}", flag).into()),
        }
    }
    let bytes =
        fs::read(&scene_path).map_err(|error| format!("{}: {error}", scene_path.display()))?;
    let doc = Json::parse(&bytes)?;
    let size = doc.size()?;
    let default_time = doc.unsigned(doc.field(0, c"timeUs"), "timeUs")?;
    let mut scene = Scene::new(SceneOptions::default())?;
    scene.register_stock()?;
    scene.register_spatial()?;
    scene.register_graph()?;
    scene.register_simulation()?;
    play(&mut scene, &doc, target.unwrap_or(default_time))?;
    let frame = scene.render(size)?;
    match dump_path {
        Some(path) => write_frame(File::create(path)?, &frame, true),
        None => write_frame(io::stdout().lock(), &frame, false),
    }
}

fn main() {
    if let Err(error) = run() {
        eprintln!("scene: {error}");
        std::process::exit(1);
    }
}
`;
    const manifest = `[package]
name = "${name}"
version = "0.1.0"
edition = "2021"

[[bin]]
name = "${name}"
path = "main.rs"

[dependencies]
argand = { version = "=0.5.1", path = "argand-0.5.1", features = ["graph", "spatial", "simulation"] }
`;
    const readme = `# Argand Workshop scene for Rust

Use an installed complete Argand 3 SDK with CMake and libclang. Put the
Argand 3 Rust crate beside this project by unpacking the release's
argand-0.5.1.crate. Cargo also needs the binding's build dependencies
available in its local cache or vendor directory for an offline build.

    tar -xzf /path/to/argand-0.5.1.crate
    ${''}export ARGAND_SDK_PREFIX=/path/to/argand
    cargo run --offline
    cargo run --offline -- --time 500 --dump cells.tsv

Set LIBCLANG_PATH if libclang is outside the toolchain's search path.
The program opens scene.json from the current directory by default. Use
--scene PATH to point it at another compiled scene. It writes an ANSI frame
to stdout or a TSV frame with physical x, y, glyph scalar, foreground RGB,
and background RGB columns. Time is in milliseconds. Import project.json
in the Workshop to edit and re-export the project.
`;
    return {'main.rs': main, 'Cargo.toml': manifest, 'README.md': readme};
}
