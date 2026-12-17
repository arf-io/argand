//! Stock widgets dressed by skins and options, from Rust, and a model view
//! of an OBJ string.
//!
//! ```text
//! widget_looks <rule|progress|ramp|digits|donut|model> [default|active]
//!               [--time MS] [--dump PATH] [--print-obj]
//! ```
//!
//! `rule`, `progress`, `digits` and `donut` mount the same stock components
//! with the same options as the C `examples/widget-sheet`, at the same place
//! on an 80 x 24 screen, and `--dump` writes the same tab-separated cells
//! (x, y, scalar, foreground, background). `ramp` is the stock progress bar
//! with a braille ramp. `model` shows an OBJ string through the stock model
//! view at 80 x 32 and `--dump` matches `examples/model-view --dump` on the
//! OBJ that `--print-obj` writes. Without `--dump` the frame prints as ANSI
//! truecolor text.

use argand::raw;
use argand::{
    mix_rgba, CellStyle, Color, DigitsOptions, GlyphPattern, GlyphRamp, Math, ModelView,
    MountOptions, NativeError, Node, PaintHook, PanelOptions, PlotDatum, PlotOptions, Point,
    ProgressOptions, Rgba, RuleOptions, Size, SpatialMesh, Tree,
};
use std::fmt::Write as _;
use std::process::ExitCode;

const PLAIN: MountOptions = MountOptions {
    enabled: true,
    focusable: false,
    hit_testable: false,
};
const SCREEN: Size = Size {
    columns: 80,
    rows: 24,
};
/// The widget's place on the screen.
const ORIGIN: Point = Point { x: 8, y: 5 };

/// A cube with vertex colors, as an OBJ string.
const CUBE: &str = "v -1 -1 -1 1 0 0\nv 1 -1 -1 1 0 0\nv 1 1 -1 0 1 0\nv -1 1 -1 0 1 0\n\
    v -1 -1 1 0 0 1\nv 1 -1 1 0 0 1\nv 1 1 1 1 1 0\nv -1 1 1 1 1 0\n\
    f 1 4 3 2\nf 5 6 7 8\nf 1 2 6 5\nf 2 3 7 6\nf 3 4 8 7\nf 4 1 5 8\n";

fn rgb(value: u32) -> Rgba {
    Rgba::opaque((value >> 16) as u8, (value >> 8) as u8, value as u8)
}

/// The example's OKLCH to bytes: the table cosine, 16 chroma bisection steps
/// and the byte nearest in linear light.
fn oklch(lightness: f64, chroma: f64, hue: f64) -> Result<Rgba, NativeError> {
    let table = Math::new(raw::ARGAND_MATH_TABLE, raw::ARGAND_ANGLE_DEGREES);
    Color::oklch(lightness, chroma, hue).to_rgba(
        raw::ARGAND_GAMUT_REDUCE_CHROMA,
        raw::ARGAND_QUANTIZE_LINEAR,
        16,
        Some(&table),
    )
}

/// Blend toward a highlight the way the example's meters brighten with value.
fn mix(a: Rgba, b: Rgba, amount: f64) -> Rgba {
    let channel =
        |a: u8, b: u8| (f64::from(a) + (f64::from(b) - f64::from(a)) * amount + 0.5) as u8;
    Rgba::opaque(
        channel(a.red, b.red),
        channel(a.green, b.green),
        channel(a.blue, b.blue),
    )
}

struct Sheet {
    active: bool,
    fill: Rgba,
    ink: Rgba,
}

impl Sheet {
    fn style(&self) -> CellStyle {
        CellStyle {
            foreground: self.ink,
            background: self.fill,
        }
    }

    /// The stock plot options of the charts: the sample grid over a fixed
    /// unit range, both ends of each axis on a sample, mixed dots averaged as
    /// integers, each lit cell starting from the cell beneath.
    fn plot(&self, kind: raw::ArgandPlotKind, data: Vec<PlotDatum>) -> PlotOptions {
        let mut plot = PlotOptions::new(kind, data);
        let o = &mut plot.options;
        o.sampling = raw::ARGAND_GLYPHS_BRAILLE;
        o.average = raw::ARGAND_AVERAGE_SRGB;
        o.foreground = self.ink;
        o.background = self.fill;
        o.domain = raw::ArgandPlotBounds {
            x: raw::ArgandPlotDomain { min: 0., max: 1. },
            y: raw::ArgandPlotDomain { min: 0., max: 1. },
        };
        o.sample_centers = true;
        o.ground = raw::ArgandPlotGround {
            kind: raw::ARGAND_PLOT_GROUND_BENEATH,
            ..Default::default()
        };
        o.cell_rule = raw::ARGAND_CELL_RULE_BLOCK;
        o.reveal.easing = raw::ARGAND_SMOOTH;
        o.line_rule = raw::ARGAND_LINE_BRESENHAM;
        plot
    }
}

fn region(
    tree: &mut Tree,
    parent: &Node,
    columns: u32,
    rows: u32,
) -> Result<Node, argand::CallError> {
    let fixed = raw::ArgandExtentRange {
        min: columns,
        max: columns,
        bounded: true,
    };
    tree.mount_box_layout(
        Some(parent),
        PLAIN,
        &argand::BoxLayout {
            kind: raw::ARGAND_BOX_LAYOUT_STACK,
            fallback: raw::ArgandBoxItem {
                columns: fixed,
                rows: raw::ArgandExtentRange {
                    min: rows,
                    max: rows,
                    bounded: true,
                },
                ..Default::default()
            },
            ..Default::default()
        },
    )
}

/// The rule inks each cell with an OKLCH hue that advances along the rule
/// and with time. A paint hook recolors the stock rule's glyphs.
fn rule(tree: &mut Tree, slot: &Node, sheet: &Sheet) -> Result<(), Box<dyn std::error::Error>> {
    let node = tree.mount_rule(
        Some(slot),
        PLAIN,
        &RuleOptions {
            color: sheet.style(),
            pattern: GlyphPattern::new("─·_‾-━", 150_000).ok_or("pattern")?,
            ..Default::default()
        },
    )?;
    let hue = PaintHook::new()
        .glyph(|cell| {
            let hue = ((i64::from(cell.lead.x) * 7 + (cell.now / 20_000) as i64) % 360) as f64;
            cell.style.foreground = oklch(0.70, 0.065, hue)?;
            Ok(())
        })
        .repaint_every(20_000);
    tree.set_paint_hook(&node, Some(hue))?;
    Ok(())
}

/// The progress meter is a chart too: one bar across the top row of the box,
/// extending from the left, one sample column per half cell.
fn progress(tree: &mut Tree, slot: &Node, sheet: &Sheet) -> Result<(), Box<dyn std::error::Error>> {
    let row = region(tree, slot, 60, 1)?;
    let value = if sheet.active { 0.8 } else { 0.35 };
    let datum = PlotDatum {
        point: raw::ArgandPoint { x: 0., y: value },
        color: mix(sheet.ink, rgb(0xe4e8bf), value * 0.3),
    };
    let mut plot = sheet.plot(raw::ARGAND_PLOT_BARS, vec![datum]);
    // Whole-sample slots packed from the left, one cell between bars; the
    // meter runs across the columns without the gap and without the ink.
    plot.options.sample_colors = true;
    plot.options.bar_fill = 1.;
    plot.options.bar_snap = true;
    plot.options.reveal.style = raw::ARGAND_PLOT_REVEAL_GROW;
    plot.options.bar_horizontal = true;
    plot.options.bar_gap = 0;
    tree.mount_plot(Some(&row), PLAIN, plot)?;
    Ok(())
}

/// The stock progress bar with a braille ramp.
fn ramp(tree: &mut Tree, slot: &Node, sheet: &Sheet) -> Result<(), Box<dyn std::error::Error>> {
    let row = region(tree, slot, 60, 1)?;
    tree.mount_progress(
        Some(&row),
        PLAIN,
        &ProgressOptions {
            value: if sheet.active { 80 } else { 35 },
            maximum: 100,
            filled: sheet.style(),
            remaining: CellStyle {
                foreground: mix(sheet.ink, sheet.fill, 0.7),
                background: sheet.fill,
            },
            ramp: GlyphRamp::kind(raw::ARGAND_RAMP_BRAILLE_RIGHT),
            ..Default::default()
        },
    )?;
    Ok(())
}

/// Two seven-segment digits that fill the box, each segment its own hue that
/// turns with time.
fn digits(tree: &mut Tree, slot: &Node, sheet: &Sheet) -> Result<(), Box<dyn std::error::Error>> {
    let mut digits =
        DigitsOptions::new(if sheet.active { 92 } else { 67 }).ink(20_000, |segment, _| {
            let hue = (u64::from(segment.segment) * 47
                + u64::from(segment.slot) * 90
                + segment.now / 20_000)
                % 360;
            oklch(0.78, 0.11, hue as f64)
        });
    let o = &mut digits.options;
    o.foreground = sheet.ink;
    o.background = sheet.fill;
    o.face = raw::ARGAND_DIGITS_SEGMENTS;
    o.minimum_digits = 2;
    o.sampling = raw::ARGAND_GLYPHS_BRAILLE;
    o.average = raw::ARGAND_AVERAGE_SRGB;
    o.reveal.easing = raw::ARGAND_SMOOTH;
    o.ground.kind = raw::ARGAND_PLOT_GROUND_BENEATH;
    o.cell_rule = raw::ARGAND_CELL_RULE_BLOCK;
    o.sample_paint.origin = raw::ArgandPoint {
        x: f64::from(ORIGIN.x),
        y: f64::from(ORIGIN.y),
    };
    o.sample_paint.repaint_us = 16_666;
    tree.mount_digits(Some(slot), PLAIN, digits)?;
    Ok(())
}

/// A donut: slice hues step around OKLCH; the active state reverses the weights.
fn donut(tree: &mut Tree, slot: &Node, sheet: &Sheet) -> Result<(), Box<dyn std::error::Error>> {
    let weights = [3., 5., 2., 4.];
    let data = (0..4)
        .map(|i| {
            Ok(PlotDatum {
                point: raw::ArgandPoint {
                    x: i as f64,
                    y: weights[if sheet.active { 3 - i } else { i }],
                },
                color: oklch(0.72, 0.09, ((i * 79 + 180) % 360) as f64)?,
            })
        })
        .collect::<Result<Vec<_>, NativeError>>()?;
    let mut plot = sheet.plot(raw::ARGAND_PLOT_DONUT, data);
    let o = &mut plot.options;
    o.sample_colors = true;
    // Slices start at three o'clock, half a sample inside the fitted circle.
    o.start_degrees = 90.;
    o.rim_inset = 0.5;
    o.hole_ratio = 0.616_441_400_296_897_6;
    tree.mount_plot(Some(slot), PLAIN, plot)?;
    Ok(())
}

fn scalar(glyph: &str) -> u32 {
    glyph.chars().next().map_or(32, u32::from)
}

fn packed(color: Rgba) -> u32 {
    u32::from(color.red) << 16 | u32::from(color.green) << 8 | u32::from(color.blue)
}

fn dump(tree: &Tree, size: Size) -> Result<String, NativeError> {
    let frame = tree.frame().expect("a published frame");
    let mut out = String::new();
    for y in 0..size.rows as i32 {
        for x in 0..size.columns as i32 {
            let cell = frame.cell(Point { x, y })?;
            let _ = writeln!(
                out,
                "{x}\t{y}\t{}\t{}\t{}",
                scalar(cell.glyph),
                packed(cell.style.foreground),
                packed(cell.style.background)
            );
        }
    }
    Ok(out)
}

fn ansi(tree: &Tree, size: Size) -> Result<String, NativeError> {
    let frame = tree.frame().expect("a published frame");
    let mut out = String::new();
    for y in 0..size.rows as i32 {
        for x in 0..size.columns as i32 {
            let cell = frame.cell(Point { x, y })?;
            if cell.lead != (Point { x, y }) {
                continue;
            }
            let (f, b) = (cell.style.foreground, cell.style.background);
            let _ = write!(
                out,
                "\x1b[38;2;{};{};{};48;2;{};{};{}m{}",
                f.red,
                f.green,
                f.blue,
                b.red,
                b.green,
                b.blue,
                if cell.glyph.is_empty() {
                    " "
                } else {
                    cell.glyph
                }
            );
        }
        out.push_str("\x1b[0m\n");
    }
    Ok(out)
}

fn run() -> Result<(), Box<dyn std::error::Error>> {
    let mut args = std::env::args().skip(1);
    let kind = args.next().ok_or(
        "usage: widget_looks <kind> [default|active] [--time MS] [--dump PATH] [--print-obj]",
    )?;
    let (mut active, mut time_ms, mut dump_path, mut print_obj) = (false, None, None, false);
    while let Some(arg) = args.next() {
        match arg.as_str() {
            "default" => active = false,
            "active" => active = true,
            "--time" => time_ms = Some(args.next().ok_or("--time needs a value")?.parse::<u64>()?),
            "--dump" => dump_path = Some(args.next().ok_or("--dump needs a path")?),
            "--print-obj" => print_obj = true,
            other => return Err(format!("unknown argument {other}").into()),
        }
    }
    if print_obj {
        print!("{CUBE}");
        return Ok(());
    }
    let mut tree = Tree::new()?;
    let size;
    if kind == "model" {
        size = Size {
            columns: 80,
            rows: 32,
        };
        let mut view = ModelView::new(SpatialMesh::from_obj(CUBE, false)?);
        view.options.background = rgb(0x0b0f16);
        tree.mount_model_view(
            None,
            MountOptions {
                enabled: true,
                focusable: false,
                hit_testable: true,
            },
            view,
        )?;
        tree.tick(time_ms.unwrap_or(0) * 1000, raw::ARGAND_MOTION_FULL)?;
    } else {
        size = SCREEN;
        let geometry = match kind.as_str() {
            "rule" => (60, 3),
            "progress" | "ramp" => (60, 10),
            "digits" => (30, 10),
            "donut" => (28, 12),
            other => return Err(format!("unknown kind {other}").into()),
        };
        // The widget fill: 0x142029, or 0x304844 when selected, mixed over the
        // screen at the state's alpha.
        let sheet = Sheet {
            active,
            fill: mix_rgba(
                rgb(0x101319),
                rgb(if active { 0x304844 } else { 0x142029 }),
                if active { 0.7 } else { 0.3 },
                None,
            ),
            ink: rgb(0x71c2bc),
        };
        let root = tree.mount_panel(
            None,
            PLAIN,
            PanelOptions {
                fill: rgb(0x101319),
                ..Default::default()
            },
        )?;
        let fixed = raw::ArgandBoxItem {
            columns: raw::ArgandExtentRange {
                min: geometry.0,
                max: geometry.0,
                bounded: true,
            },
            rows: raw::ArgandExtentRange {
                min: geometry.1,
                max: geometry.1,
                bounded: true,
            },
            ..Default::default()
        };
        let place = tree.mount_box_layout(
            Some(&root),
            PLAIN,
            &argand::BoxLayout {
                kind: raw::ARGAND_BOX_LAYOUT_STACK,
                padding: raw::ArgandBoxInsets {
                    left: ORIGIN.x as u32,
                    top: ORIGIN.y as u32,
                    ..Default::default()
                },
                fallback: fixed,
                ..Default::default()
            },
        )?;
        let slot = tree.mount_panel(
            Some(&place),
            PLAIN,
            PanelOptions {
                fill: sheet.fill,
                ..Default::default()
            },
        )?;
        match kind.as_str() {
            "rule" => rule(&mut tree, &slot, &sheet)?,
            "progress" => progress(&mut tree, &slot, &sheet)?,
            "ramp" => ramp(&mut tree, &slot, &sheet)?,
            "digits" => digits(&mut tree, &slot, &sheet)?,
            _ => donut(&mut tree, &slot, &sheet)?,
        }
        tree.tick(
            time_ms.map_or(if active { 650_000 } else { 0 }, |ms| ms * 1000),
            raw::ARGAND_MOTION_FULL,
        )?;
    }
    tree.publish(size)?;
    match dump_path {
        Some(path) => std::fs::write(path, dump(&tree, size)?)?,
        None => print!("{}", ansi(&tree, size)?),
    }
    Ok(())
}

fn main() -> ExitCode {
    match run() {
        Ok(()) => ExitCode::SUCCESS,
        Err(error) => {
            eprintln!("widget_looks: {error}");
            ExitCode::FAILURE
        }
    }
}
