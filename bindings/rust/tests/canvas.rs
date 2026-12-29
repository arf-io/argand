//! Canvas depth, fragments, render options and sampler averaging rules, after
//! `tests/consumer/depth.c` and the sampler checks of `skin.c`.

use argand::raw;
use argand::{
    cell_shape, fit_cell, parse_glyph_style, sample_cell, Canvas, CanvasFragment, CanvasRender,
    CellSamples, CompositeOptions, DepthRule, Ink, NativeError, Point, Rgba, SampleOptions,
    SampledCell, Size,
};
use std::cell::Cell;
use std::rc::Rc;

const NIGHT: Rgba = Rgba::opaque(10, 20, 30);
const RED: Rgba = Rgba::opaque(200, 0, 0);
const BLUE: Rgba = Rgba::opaque(0, 0, 200);

fn fragment(x: i32, y: i32, depth: f64, color: Rgba, opacity: u32) -> CanvasFragment {
    CanvasFragment {
        sample: Point { x, y },
        depth,
        ink: Ink::new(color),
        opacity,
    }
}

fn square(size: u32) -> Canvas {
    Canvas::new(Size {
        columns: size,
        rows: size,
    })
    .unwrap()
}

fn color(canvas: &Canvas, x: i32, y: i32) -> Rgba {
    canvas.pixel(Point { x, y }).unwrap().color
}

fn name(error: NativeError) -> &'static str {
    error.name().unwrap()
}

#[test]
fn the_depth_plane_tests_mixes_and_writes_fragments() {
    let mut canvas = square(4);
    canvas.clear(NIGHT).unwrap();
    let near = CanvasFragment {
        ink: Ink {
            owner: 7,
            ..Ink::new(RED)
        },
        ..fragment(1, 1, 2., RED, 0)
    };
    assert_eq!(
        name(canvas.depth(Point { x: 0, y: 0 }).unwrap_err()),
        "ARGAND_RESULT_WRONG_PHASE"
    );
    assert_eq!(
        name(canvas.fragment(None, near).unwrap_err()),
        "ARGAND_RESULT_WRONG_PHASE"
    );
    canvas.depth_clear(100.).unwrap();
    assert_eq!(canvas.depth(Point { x: 1, y: 1 }).unwrap(), 100.);
    assert_eq!(
        name(canvas.depth(Point { x: 4, y: 0 }).unwrap_err()),
        "ARGAND_RESULT_OUT_OF_RANGE"
    );

    // The zero rule: nearer is smaller, opaque, depth always written.
    assert!(canvas.fragment(None, near).unwrap());
    let pixel = canvas.pixel(Point { x: 1, y: 1 }).unwrap();
    assert_eq!((pixel.color, pixel.covered, pixel.owner), (RED, true, 7));
    assert_eq!(canvas.depth(Point { x: 1, y: 1 }).unwrap(), 2.);
    assert!(!canvas.fragment(None, fragment(1, 1, 5., BLUE, 0)).unwrap());
    assert_eq!(color(&canvas, 1, 1), RED);
    let tie = fragment(1, 1, 2., BLUE, 0);
    assert!(!canvas.fragment(None, tie).unwrap());
    let mut or_equal = DepthRule {
        compare: raw::ARGAND_DEPTH_LESS_EQUAL,
        ..Default::default()
    };
    assert!(canvas.fragment(Some(&mut or_equal), tie).unwrap());
    assert_eq!(color(&canvas, 1, 1), BLUE);
    assert!(!canvas.fragment(None, fragment(9, 9, 1., RED, 0)).unwrap());

    // Larger is nearer, integer mix, depth kept under a translucent layer.
    canvas.clear(NIGHT).unwrap();
    canvas.depth_clear(0.).unwrap();
    let mut glass = DepthRule {
        compare: raw::ARGAND_DEPTH_GREATER_EQUAL,
        mix: raw::ARGAND_MIX_RATIO_FLOOR,
        opacity_scale: 1000,
        write_threshold: 900,
        blend: None,
    };
    assert!(canvas
        .fragment(Some(&mut glass), fragment(2, 2, 10., RED, 1000))
        .unwrap());
    assert!(canvas
        .fragment(Some(&mut glass), fragment(2, 2, 20., BLUE, 333))
        .unwrap());
    // 200*667/1000 = 133.4 and 200*333/1000 = 66.6, both rounded down.
    assert_eq!(color(&canvas, 2, 2), Rgba::opaque(133, 0, 66));
    assert_eq!(canvas.depth(Point { x: 2, y: 2 }).unwrap(), 10.);
    assert!(canvas
        .fragment(Some(&mut glass), fragment(2, 2, 15., RED, 1000))
        .unwrap());
    assert_eq!(canvas.depth(Point { x: 2, y: 2 }).unwrap(), 15.);
    assert!(!canvas
        .fragment(Some(&mut glass), fragment(2, 2, 30., BLUE, 0))
        .unwrap());
    glass.mix = raw::ARGAND_MIX_RATIO_NEAREST;
    canvas.clear(NIGHT).unwrap();
    canvas.depth_clear(0.).unwrap();
    canvas
        .fragment(Some(&mut glass), fragment(2, 2, 10., RED, 1000))
        .unwrap();
    canvas
        .fragment(Some(&mut glass), fragment(2, 2, 20., BLUE, 333))
        .unwrap();
    assert_eq!(color(&canvas, 2, 2), Rgba::opaque(133, 0, 67));

    // Stock compositing scales the ink alpha by the opacity ratio.
    canvas.clear(Rgba::opaque(0, 0, 0)).unwrap();
    canvas.depth_clear(9.).unwrap();
    let mut half = DepthRule {
        opacity_scale: 2,
        ..Default::default()
    };
    let veil = CanvasFragment {
        ink: Ink {
            composite: Some(CompositeOptions {
                space: raw::ARGAND_COLOR_SRGB,
                ..Default::default()
            }),
            ..Ink::new(Rgba::opaque(255, 255, 255))
        },
        ..fragment(0, 0, 1., RED, 1)
    };
    assert!(canvas.fragment(Some(&mut half), veil).unwrap());
    let mixed = color(&canvas, 0, 0);
    assert!((127..=129).contains(&mixed.red) && mixed.alpha == 255);

    // A blend closure replaces the mix.
    let calls = Rc::new(Cell::new(0));
    let counter = calls.clone();
    let mut custom = DepthRule {
        compare: raw::ARGAND_DEPTH_ALWAYS,
        blend: Some(Box::new(move |fragment| {
            counter.set(counter.get() + 1);
            Ok(Rgba::opaque(
                ((u32::from(fragment.backdrop.red) + u32::from(fragment.source.red)) / 2) as u8,
                7,
                7,
            ))
        })),
        ..Default::default()
    };
    assert!(canvas
        .fragment(
            Some(&mut custom),
            fragment(3, 3, -4., Rgba::opaque(100, 0, 0), 0)
        )
        .unwrap());
    assert_eq!(calls.get(), 1);
    assert_eq!(color(&canvas, 3, 3), Rgba::opaque(50, 7, 7));

    let mut bad = DepthRule {
        compare: 9,
        ..Default::default()
    };
    assert_eq!(
        name(
            canvas
                .fragment(Some(&mut bad), fragment(3, 3, -4., RED, 0))
                .unwrap_err()
        ),
        "ARGAND_RESULT_INVALID_ARGUMENT"
    );
    assert_eq!(
        name(
            canvas
                .fragment(Some(&mut half), fragment(0, 0, 1., RED, 3))
                .unwrap_err()
        ),
        "ARGAND_RESULT_INVALID_ARGUMENT"
    );
}

#[test]
fn a_failing_blend_closure_fails_the_fragment_and_a_panicking_one_unwinds() {
    let mut canvas = square(2);
    canvas.depth_clear(0.).unwrap();
    let mut failing = DepthRule {
        blend: Some(Box::new(|_| Err(NativeError::from_code(2).unwrap()))),
        ..Default::default()
    };
    assert_eq!(
        canvas
            .fragment(Some(&mut failing), fragment(0, 0, -1., RED, 0))
            .unwrap_err()
            .code(),
        2
    );
    let mut panicking = DepthRule {
        blend: Some(Box::new(|_| panic!("blend exploded"))),
        ..Default::default()
    };
    let unwound = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
        let _ = canvas.fragment(Some(&mut panicking), fragment(0, 0, -1., RED, 0));
    }));
    let payload = unwound.unwrap_err();
    assert_eq!(payload.downcast_ref::<&str>(), Some(&"blend exploded"));
}

#[test]
fn coverage_and_average_decide_the_rendered_cell() {
    let mut canvas = square(4);
    canvas.clear(NIGHT).unwrap();
    canvas.depth_clear(0.).unwrap();
    let mut always = DepthRule {
        compare: raw::ARGAND_DEPTH_ALWAYS,
        ..Default::default()
    };
    // Cell 0: one red and one background-colored sample. Cell 1: 10 and 13 red.
    for (x, ink) in [
        (0, RED),
        (1, NIGHT),
        (2, Rgba::opaque(10, 0, 0)),
        (3, Rgba::opaque(13, 0, 0)),
    ] {
        canvas
            .fragment(Some(&mut always), fragment(x, 0, 1., ink, 0))
            .unwrap();
    }
    let render = |average, coverage| CanvasRender {
        sample: SampleOptions {
            mode: raw::ARGAND_GLYPHS_BRAILLE,
            average,
        },
        coverage,
    };
    let floor_geometric = render(
        raw::ARGAND_AVERAGE_SRGB_FLOOR,
        raw::ARGAND_COVERAGE_GEOMETRIC,
    );
    let floor_contrast = render(
        raw::ARGAND_AVERAGE_SRGB_FLOOR,
        raw::ARGAND_COVERAGE_CONTRAST,
    );
    assert_eq!(
        canvas
            .cell(Point { x: 0, y: 0 }, floor_geometric)
            .unwrap()
            .glyph(),
        "⠉"
    );
    let contrast = canvas.cell(Point { x: 0, y: 0 }, floor_contrast).unwrap();
    assert_eq!(contrast.glyph(), "⠁");
    assert_eq!(
        (contrast.style.foreground, contrast.style.background),
        (RED, NIGHT)
    );
    assert_eq!(
        canvas
            .cell(Point { x: 1, y: 0 }, floor_contrast)
            .unwrap()
            .style
            .foreground
            .red,
        11
    );
    let rounded = render(raw::ARGAND_AVERAGE_SRGB, raw::ARGAND_COVERAGE_CONTRAST);
    assert_eq!(
        canvas
            .cell(Point { x: 1, y: 0 }, rounded)
            .unwrap()
            .style
            .foreground
            .red,
        12
    );
    assert_eq!(
        name(
            canvas
                .cell(Point { x: 2, y: 0 }, floor_contrast)
                .unwrap_err()
        ),
        "ARGAND_RESULT_OUT_OF_RANGE"
    );
    let bad = render(raw::ARGAND_AVERAGE_SRGB_FLOOR, 5);
    assert_eq!(
        name(canvas.cell(Point { x: 0, y: 0 }, bad).unwrap_err()),
        "ARGAND_RESULT_INVALID_ARGUMENT"
    );

    let frame = canvas.render_with(floor_contrast).unwrap();
    assert_eq!(frame.frame().cell(Point { x: 0, y: 0 }).unwrap().glyph, "⠁");
    assert_eq!(
        frame.frame().size(),
        Size {
            columns: 2,
            rows: 1
        }
    );
    // The stock render still works.
    let stock = canvas.render(raw::ARGAND_GLYPHS_BRAILLE).unwrap();
    assert_eq!(
        stock.frame().size(),
        Size {
            columns: 2,
            rows: 1
        }
    );
}

#[test]
fn an_empty_canvas_has_a_depth_plane_once_cleared_and_skips_every_fragment() {
    let mut canvas = Canvas::new(Size {
        columns: 0,
        rows: 4,
    })
    .unwrap();
    let ink = fragment(0, 0, 1., RED, 0);
    assert_eq!(
        name(canvas.fragment(None, ink).unwrap_err()),
        "ARGAND_RESULT_WRONG_PHASE"
    );
    canvas.depth_clear(5.).unwrap();
    assert!(!canvas.fragment(None, ink).unwrap());
    assert_eq!(
        name(canvas.depth(Point { x: 0, y: 0 }).unwrap_err()),
        "ARGAND_RESULT_OUT_OF_RANGE"
    );
}

fn same_rgb(color: Rgba, red: u8, green: u8, blue: u8) -> bool {
    (color.red, color.green, color.blue) == (red, green, blue)
}

#[test]
fn sample_averages_linear_srgb_floor_oklab_oklch_hsl_last_and_transparent_weight() {
    let mut samples = CellSamples::default();
    samples.pixels[0] = raw::ArgandCanvasPixel {
        color: Rgba::opaque(200, 0, 0),
        covered: true,
        ..Default::default()
    };
    samples.pixels[1] = raw::ArgandCanvasPixel {
        color: Rgba::opaque(101, 0, 0),
        covered: true,
        ..Default::default()
    };
    let with = |samples: &CellSamples, average| {
        sample_cell(
            samples,
            SampleOptions {
                mode: raw::ARGAND_GLYPHS_BRAILLE,
                average,
            },
        )
    };
    let cell = with(&samples, raw::ARGAND_AVERAGE_SRGB).unwrap();
    assert_eq!(cell.glyph(), "⠉");
    assert!(same_rgb(cell.style.foreground, 151, 0, 0));
    let cell = with(&samples, raw::ARGAND_AVERAGE_SRGB_FLOOR).unwrap();
    assert!(same_rgb(cell.style.foreground, 150, 0, 0));
    let cell = with(&samples, raw::ARGAND_AVERAGE_LAST).unwrap();
    assert!(same_rgb(cell.style.foreground, 101, 0, 0));
    let linear = with(&samples, raw::ARGAND_AVERAGE_LINEAR).unwrap();
    let mut stock = SampledCell::default();
    assert_eq!(
        unsafe { raw::argand_cell_sample(&samples, raw::ARGAND_GLYPHS_BRAILLE, &mut stock) },
        raw::ARGAND_RESULT_OK
    );
    assert_eq!(linear.style, stock.style);
    assert!(linear.style.foreground.red > 151);

    // Red and blue: OKLab passes near grey-purple, the hue rules keep the chroma.
    samples.pixels[0].color = Rgba::opaque(255, 0, 0);
    samples.pixels[1].color = Rgba::opaque(0, 0, 255);
    let lab = with(&samples, raw::ARGAND_AVERAGE_OKLAB)
        .unwrap()
        .style
        .foreground;
    let lch = with(&samples, raw::ARGAND_AVERAGE_OKLCH)
        .unwrap()
        .style
        .foreground;
    let hsl = with(&samples, raw::ARGAND_AVERAGE_HSL)
        .unwrap()
        .style
        .foreground;
    assert!(lab.red != 0 && lab.blue != 0 && lch.red != 0 && lch.blue != 0);
    assert!(lch.green < lab.green);
    assert!(same_rgb(hsl, 255, 0, 255));
    // A transparent sample carries no weight in any rule.
    samples.pixels[1].color = Rgba::new(0, 255, 0, 0);
    for rule in raw::ARGAND_AVERAGE_LINEAR..=raw::ARGAND_AVERAGE_LAST {
        let cell = with(&samples, rule).unwrap();
        assert!(same_rgb(cell.style.foreground, 255, 0, 0), "rule {rule}");
    }
    assert_eq!(
        name(with(&samples, 99).unwrap_err()),
        "ARGAND_RESULT_INVALID_ARGUMENT"
    );
}

#[test]
fn drawing_primitives_and_line_rules_cover_the_expected_samples() {
    let mut canvas = square(8);
    canvas.clear(NIGHT).unwrap();
    canvas
        .line(Point { x: 0, y: 0 }, Point { x: 7, y: 0 }, Ink::new(RED))
        .unwrap();
    canvas
        .line_with(
            Point { x: 0, y: 3 },
            Point { x: 7, y: 3 },
            Ink::new(BLUE),
            raw::ARGAND_LINE_BRESENHAM,
        )
        .unwrap();
    for x in 0..8 {
        assert!(canvas.pixel(Point { x, y: 0 }).unwrap().covered);
        assert_eq!(color(&canvas, x, 3), BLUE);
    }
    assert!(!canvas.pixel(Point { x: 0, y: 1 }).unwrap().covered);
    canvas
        .fill(
            raw::ArgandCellRect {
                origin: Point { x: 2, y: 5 },
                size: Size {
                    columns: 2,
                    rows: 2,
                },
            },
            Ink::new(RED),
        )
        .unwrap();
    assert_eq!(color(&canvas, 3, 6), RED);
    assert_eq!(parse_mode("braille"), raw::ARGAND_GLYPHS_BRAILLE);
}

fn parse_mode(name: &str) -> raw::ArgandGlyphStyle {
    argand::parse_glyph_style(name).unwrap()
}

#[test]
fn a_cell_is_fitted_to_its_samples() {
    let grid = |columns, rows| Size { columns, rows };
    let cell = fit_cell(
        &[RED, BLUE, BLUE, BLUE, BLUE, BLUE],
        grid(2, 3),
        raw::ARGAND_GLYPH_SET_SEXTANTS,
    )
    .unwrap();
    assert_eq!(cell.glyph(), "\u{1fb00}");
    assert_eq!((cell.style.foreground, cell.style.background), (RED, BLUE));
    assert_eq!(cell.owner, 0);
    assert_eq!(fit_cell(&[RED; 32], grid(4, 8), 0).unwrap().glyph(), " ");
    assert_eq!(
        parse_glyph_style("finest").unwrap(),
        raw::ARGAND_GLYPHS_FINEST
    );
    for (count, size, glyphs) in [
        (1, grid(2, 3), 0),
        (10, grid(2, 5), 0),
        (8, grid(2, 4), 512),
        (0, grid(0, 0), 0),
    ] {
        assert_eq!(
            name(fit_cell(&vec![RED; count], size, glyphs).unwrap_err()),
            "ARGAND_RESULT_INVALID_ARGUMENT"
        );
    }
}

#[test]
fn the_shapes_of_cells_are_pixels() {
    let lower_half = cell_shape('\u{2584}', 6, 12).unwrap().unwrap();
    assert_eq!(lower_half.len(), 72);
    assert!(lower_half[..36].iter().all(|pixel| *pixel == 0));
    assert!(lower_half[36..].iter().all(|pixel| *pixel == 255));
    assert_eq!(cell_shape('A', 6, 12).unwrap(), None);
    for (width, height) in [(0, 12), (6, 0), (1025, 12)] {
        assert_eq!(
            name(cell_shape('\u{2584}', width, height).unwrap_err()),
            "ARGAND_RESULT_INVALID_ARGUMENT"
        );
    }
}
