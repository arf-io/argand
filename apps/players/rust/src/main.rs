//! argand-play-rust: one exhibit, the whole window, in Rust.
//!
//! The reference player is apps/players/c. This one loads the same
//! documents, runs the same feeds (ported to Rust) and must produce the same
//! cells: `--dump` writes a frame to compare.
//!
//!   argand-play-rust ID                         in a terminal
//!   argand-play-rust ID --size 120x36 --fps 60 --seconds 2 --dump out.cells
//!   argand-play-rust --list
//!
//! Headless time is exact: frame k is fed, advanced and rendered at
//! round(k * 1000000 / fps) microseconds, k = 0, 1, ... and the last frame
//! is dumped.
mod dump;
mod exhibit;
mod feeds;
mod kit;
mod stage;
mod terminal;

use exhibit::Exhibit;
use argand::{raw, Rgba, Size};
use stage::Stage;
use std::panic::{self, catch_unwind};
use std::path::{Path, PathBuf};
use std::process::ExitCode;
use std::sync::Mutex;

const USAGE: &str = "usage: argand-play-rust ID [--exhibits DIR] [--size CxR] [--fps N] [--seconds S] [--dump PATH] [--reduced]\n       argand-play-rust --list [--exhibits DIR]";

/// Panic messages, kept until the terminal is back to normal.
static PANICS: Mutex<Vec<String>> = Mutex::new(Vec::new());

struct Args {
    id: Option<String>,
    exhibits: PathBuf,
    size: Size,
    fps: f64,
    seconds: Option<f64>,
    dump: Option<String>,
    reduced: bool,
    list: bool,
}

fn parse(args: impl Iterator<Item = String>) -> Result<Args, String> {
    let mut parsed = Args {
        id: None,
        exhibits: PathBuf::from("apps/exhibits"),
        size: Size {
            columns: 120,
            rows: 36,
        },
        fps: 60.0,
        seconds: None,
        dump: None,
        reduced: false,
        list: false,
    };
    let mut args = args;
    while let Some(arg) = args.next() {
        let mut value = |name: &str| args.next().ok_or(format!("{name} needs a value"));
        match arg.as_str() {
            "--list" => parsed.list = true,
            "--reduced" => parsed.reduced = true,
            "--exhibits" => parsed.exhibits = PathBuf::from(value("--exhibits")?),
            "--dump" => parsed.dump = Some(value("--dump")?),
            "--size" => {
                let text = value("--size")?;
                let (columns, rows) = text
                    .split_once('x')
                    .and_then(|(c, r)| Some((c.parse().ok()?, r.parse().ok()?)))
                    .filter(|&(c, r)| c > 0 && r > 0)
                    .ok_or("--size CxR")?;
                parsed.size = Size { columns, rows };
            }
            "--fps" => {
                let text = value("--fps")?;
                let fps: f64 = text
                    .parse()
                    .map_err(|_| format!("--fps: not a number: {text}"))?;
                // As the reference does, a nonsense rate is the default.
                parsed.fps = if fps > 0.0 { fps } else { 60.0 };
            }
            "--seconds" => {
                let text = value("--seconds")?;
                parsed.seconds = Some(
                    text.parse()
                        .map_err(|_| format!("--seconds: not a number: {text}"))?,
                );
            }
            flag if flag.starts_with("--") => return Err(format!("unknown option {flag}")),
            id if parsed.id.is_none() => parsed.id = Some(id.to_owned()),
            extra => return Err(format!("unexpected argument {extra}")),
        }
    }
    Ok(parsed)
}

/// The ids in DIR/ORDER, one per line.
fn hanging(dir: &Path) -> Result<Vec<String>, String> {
    let order = dir.join("ORDER");
    let text = std::fs::read_to_string(&order)
        .map_err(|e| format!("cannot read {}: {e}", order.display()))?;
    Ok(text
        .lines()
        .map(str::trim)
        .filter(|line| !line.is_empty() && !line.starts_with('#'))
        .map(str::to_owned)
        .collect())
}

fn list(dir: &Path) -> Result<ExitCode, String> {
    for id in hanging(dir)? {
        let feed = if feeds::find(&id).is_some() {
            "rust feed"
        } else {
            "document only"
        };
        println!("{id:<12} {feed}");
    }
    Ok(ExitCode::SUCCESS)
}

/// Frame k is at round(k * 1e6 / fps) microseconds, whatever was run before it.
fn headless(
    exhibit: &mut Exhibit,
    stage: &mut Stage,
    args: &Args,
    motion: raw::ArgandMotionPolicy,
) -> Result<(), String> {
    let mut frame = |now: u64| {
        exhibit.advance(now, args.size);
        stage.prepare();
        stage.tick_publish(now, motion, args.size)
    };
    frame(0)?;
    let end = (args.seconds.unwrap_or(4.0) * 1e6 + 0.5) as u64;
    let mut index = 1u64;
    loop {
        let next = (index as f64 * 1e6 / args.fps + 0.5) as u64;
        if next > end {
            break;
        }
        frame(next)?;
        index += 1;
    }
    if let Some(path) = &args.dump {
        let matte = Rgba {
            red: 0,
            green: 0,
            blue: 0,
            alpha: 255,
        };
        // SAFETY: the frame belongs to the stage's live tree.
        unsafe { dump::dump_frame(stage.frame(), matte, path) }
            .map_err(|e| format!("cannot write {path}: {e}"))?;
    }
    Ok(())
}

fn run() -> Result<ExitCode, (String, u8)> {
    let args = parse(std::env::args().skip(1)).map_err(|e| (format!("{e}\n{USAGE}"), 2))?;
    if args.list {
        return list(&args.exhibits).map_err(|e| (e, 1));
    }
    let Some(id) = args.id.clone() else {
        return Err((USAGE.to_owned(), 2));
    };
    if id.is_empty()
        || !id
            .bytes()
            .all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b == b'_')
    {
        return Err((
            format!(
                "'{id}' is not an exhibit id (lowercase letters, digits, underscores)\n{USAGE}"
            ),
            2,
        ));
    }
    let path = args.exhibits.join(&id).join("scene.json");
    if !path.is_file() {
        return Err((
            format!("no exhibit '{id}': {} does not exist", path.display()),
            2,
        ));
    }
    let document = std::fs::read_to_string(&path)
        .map_err(|e| (format!("cannot read {}: {e}", path.display()), 1))?;
    let feed = feeds::find(&id);
    if feed.is_none() {
        eprintln!("argand-play-rust: exhibit '{id}' has no Rust feed; playing its document only");
    }
    let motion = if args.reduced {
        raw::ARGAND_MOTION_REDUCED
    } else {
        raw::ARGAND_MOTION_FULL
    };
    let trace = std::env::var_os("ARGAND_KIT_TRACE").is_some();
    let mut exhibit = Exhibit::open(&id, &document, feed, motion, trace)
        .map_err(|e| (format!("{id}: {e}"), 1))?;
    let mut stage = Stage::new(&exhibit.shared).map_err(|e| (e, 1))?;

    if args.dump.is_some() || args.seconds.is_some() {
        headless(&mut exhibit, &mut stage, &args, motion).map_err(|e| (e, 1))?;
    } else {
        let status = terminal::run(&mut exhibit, &mut stage, args.size, motion)
            .map_err(|e| (format!("{id}: {e}"), 1))?;
        if status != 0 {
            return Ok(ExitCode::from(status as u8));
        }
    }
    match exhibit.failure() {
        Some(message) => Err((format!("{id}: {message}"), 1)),
        None => Ok(ExitCode::SUCCESS),
    }
}

fn main() -> ExitCode {
    // A panic must not print into the alternate screen: keep the message,
    // let the unwind close the terminal host, then print it.
    panic::set_hook(Box::new(|info| {
        if let Ok(mut panics) = PANICS.lock() {
            panics.push(info.to_string());
        }
    }));
    let result = catch_unwind(run);
    if let Ok(panics) = PANICS.lock() {
        for message in panics.iter() {
            eprintln!("argand-play-rust: panic: {message}");
        }
    }
    match result {
        Ok(Ok(code)) => code,
        Ok(Err((message, status))) => {
            eprintln!("argand-play-rust: {message}");
            ExitCode::from(status)
        }
        Err(_) => ExitCode::from(101),
    }
}
