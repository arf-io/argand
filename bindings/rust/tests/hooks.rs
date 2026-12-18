//! Paint hooks, taps, post-processes, shades and ink callbacks implemented in
//! Rust, after `tests/consumer/skin.c`.

mod common;

use argand::raw;
use argand::{
    CallbackCause, CallbackPhase, DigitsOptions, Glyph, LabelStyle, NativeError, OffscreenFrame,
    PaintHook, PanelBackground, PanelOptions, PlotDatum, PlotOptions, Point, Rect, Rgba,
    RuleOptions, ShadeCell, Size, Surface, SurfaceTap, Tree,
};
use common::*;
use std::cell::{Cell, RefCell};
use std::rc::Rc;

#[derive(Default)]
struct Counts {
    glyphs: Cell<u32>,
    before: Cell<u32>,
    after: Cell<u32>,
    drop_second: Cell<bool>,
    fail: Cell<bool>,
}

fn rule_hook(counts: &Rc<Counts>, repaint: u64, replace: bool) -> PaintHook {
    let (glyph, before, after) = (counts.clone(), counts.clone(), counts.clone());
    PaintHook::new()
        .glyph(move |cell| {
            glyph.glyphs.set(glyph.glyphs.get() + 1);
            if glyph.fail.get() {
                return Err(NativeError::from_code(2).unwrap());
            }
            if glyph.drop_second.get() && cell.lead.x == 1 {
                cell.keep = false;
            }
            // Recolor by position and time, and swap the last cell's glyph.
            cell.style.foreground.red = (cell.lead.x * 10 + cell.now as i32) as u8;
            if cell.lead.x as u32 + 1 == cell.assigned.columns {
                cell.glyph = "»".to_owned();
            }
            Ok(())
        })
        .before(move |paint, assigned| {
            before.before.set(before.before.get() + 1);
            paint.fill(
                Rect {
                    origin: Point { x: 0, y: 0 },
                    size: assigned,
                },
                Rgba::opaque(9, 9, 9),
            )
        })
        .after(move |paint, _| {
            after.after.set(after.after.get() + 1);
            paint.glyph(Point { x: 0, y: 0 }, "*", 1, INK)
        })
        .repaint_every(repaint)
        .replace(replace)
}

#[test]
fn paint_hook_restyles_drops_underlays_overlays_replaces_and_fails() {
    let mut tree = Tree::new().unwrap();
    let rule = tree
        .mount_rule(
            None,
            DISPLAY,
            &RuleOptions {
                color: INK,
                ..Default::default()
            },
        )
        .unwrap();
    let counts = Rc::new(Counts::default());
    // Only the glyph callback first.
    let glyph_only = {
        let counts = counts.clone();
        PaintHook::new().glyph(move |cell| {
            counts.glyphs.set(counts.glyphs.get() + 1);
            cell.style.foreground.red = (cell.lead.x * 10 + cell.now as i32) as u8;
            if cell.lead.x as u32 + 1 == cell.assigned.columns {
                cell.glyph = "»".to_owned();
            }
            Ok(())
        })
    };
    tree.set_paint_hook(&rule, Some(glyph_only)).unwrap();
    tree.tick(3, raw::ARGAND_MOTION_FULL).unwrap();
    assert_eq!(tree.next_update(), None);
    publish(&mut tree, 4, 1);
    assert_eq!(counts.glyphs.get(), 4);
    row(&tree, 0, &["─", "─", "─", "»"]);
    assert_eq!(style(&tree, 2, 0).foreground.red, 23);

    // Drop one glyph, paint beneath and above, and repaint on a cadence.
    let counts = Rc::new(Counts::default());
    counts.drop_second.set(true);
    tree.set_paint_hook(&rule, Some(rule_hook(&counts, 100, false)))
        .unwrap();
    assert_eq!(tree.next_update(), Some(3));
    tree.tick(3, raw::ARGAND_MOTION_FULL).unwrap();
    assert_eq!(tree.next_update(), Some(103));
    publish(&mut tree, 4, 1);
    assert_eq!(
        (counts.before.get(), counts.after.get(), counts.glyphs.get()),
        (1, 1, 4)
    );
    row(&tree, 0, &["*", "", "─", "»"]);
    assert_eq!(style(&tree, 1, 0).background.red, 9);
    tree.tick(103, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 4, 1);
    assert_eq!(style(&tree, 2, 0).foreground.red, 123);
    tree.tick(203, raw::ARGAND_MOTION_REDUCED).unwrap();
    assert_eq!(tree.next_update(), None);

    // Replace the component's own paint, then fail a frame and keep the last one.
    let counts = Rc::new(Counts::default());
    tree.set_paint_hook(&rule, Some(rule_hook(&counts, 0, true)))
        .unwrap();
    publish(&mut tree, 4, 1);
    assert_eq!(counts.glyphs.get(), 0);
    row(&tree, 0, &["*", "", "", ""]);
    let counts = Rc::new(Counts::default());
    counts.fail.set(true);
    tree.set_paint_hook(&rule, Some(rule_hook(&counts, 0, false)))
        .unwrap();
    let error = tree
        .publish(Size {
            columns: 4,
            rows: 1,
        })
        .unwrap_err();
    assert_eq!(
        error.native.unwrap().name(),
        Some("ARGAND_RESULT_OUT_OF_RANGE")
    );
    assert_eq!(error.callbacks[0].phase, CallbackPhase::Hook);
    row(&tree, 0, &["*", "", "", ""]);

    tree.set_paint_hook(&rule, None).unwrap();
    publish(&mut tree, 4, 1);
    row(&tree, 0, &["─", "─", "─", "─"]);
}

#[test]
fn a_panicking_hook_is_caught_at_the_boundary_and_reported() {
    let mut tree = Tree::new().unwrap();
    let rule = tree
        .mount_rule(
            None,
            DISPLAY,
            &RuleOptions {
                color: INK,
                ..Default::default()
            },
        )
        .unwrap();
    tree.set_paint_hook(
        &rule,
        Some(PaintHook::new().glyph(|_| panic!("hook failed"))),
    )
    .unwrap();
    let error = tree
        .publish(Size {
            columns: 2,
            rows: 1,
        })
        .unwrap_err();
    let failure = &error.callbacks[0];
    assert_eq!(failure.phase, CallbackPhase::Hook);
    match &failure.cause {
        CallbackCause::Panic(panic) => assert_eq!(panic.message(), Some("hook failed")),
        other => panic!("unexpected cause {other:?}"),
    }
    // The tree survives and paints again without the hook.
    tree.set_paint_hook(&rule, None).unwrap();
    publish(&mut tree, 2, 1);
    row(&tree, 0, &["─", "─"]);
}

#[test]
fn hooks_see_label_text_and_panel_fills() {
    let mut tree = Tree::new().unwrap();
    let panel = tree
        .mount_panel(
            None,
            DISPLAY,
            PanelOptions {
                fill: Rgba::opaque(5, 5, 5),
                padding: raw::ArgandBoxInsets {
                    top: 1,
                    ..Default::default()
                },
                ..Default::default()
            },
        )
        .unwrap();
    let label = tree
        .mount_label(
            Some(&panel),
            DISPLAY,
            "ab c!",
            LabelStyle {
                width: raw::ArgandWidthPolicy {
                    ambiguous: raw::ARGAND_WIDTH_ONE,
                    emoji: raw::ARGAND_WIDTH_TWO,
                },
                tab_stop: 8,
                color: INK,
                ..Default::default()
            },
        )
        .unwrap();
    let seen = Rc::new(RefCell::new(String::new()));
    let fills = Rc::new(Cell::new(0));
    let hook = |seen: Rc<RefCell<String>>, fills: Rc<Cell<u32>>| {
        PaintHook::new()
            .glyph(move |cell| {
                if cell.glyph.len() == 1 {
                    let letter = cell.glyph.chars().next().unwrap();
                    seen.borrow_mut().push(letter);
                    if letter.is_ascii_lowercase() {
                        cell.glyph = letter.to_ascii_uppercase().to_string();
                    }
                    if letter == '!' {
                        cell.lead.x = 2;
                    }
                }
                cell.style.foreground = Rgba::opaque((cell.lead.x * 20) as u8, 0, 0);
                Ok(())
            })
            .fill(move |fill| {
                fills.set(fills.get() + 1);
                fill.color = Rgba::opaque(0, 0, 77);
                fill.bounds.size.columns = fill.assigned.columns - 1;
                Ok(())
            })
    };
    tree.set_paint_hook(&label, Some(hook(seen.clone(), fills.clone())))
        .unwrap();
    publish(&mut tree, 6, 2);
    assert!(seen.borrow().starts_with("ab"));
    row(&tree, 1, &["A", "B", "!", "C", "", ""]);
    assert_eq!(style(&tree, 1, 1).foreground.red, 20);
    assert_eq!(style(&tree, 3, 1).foreground.red, 60);

    // The same hook on the panel recolors its fill and leaves the label alone.
    seen.borrow_mut().clear();
    fills.set(0);
    tree.set_paint_hook(&label, None).unwrap();
    tree.set_paint_hook(&panel, Some(hook(seen.clone(), fills.clone())))
        .unwrap();
    publish(&mut tree, 6, 2);
    assert_eq!(fills.get(), 1);
    assert!(seen.borrow().is_empty());
    assert_eq!(style(&tree, 0, 0).background.blue, 77);
    assert_ne!(style(&tree, 5, 0).background.blue, 77);
    row(&tree, 1, &["a", "b", " ", "c", "!", ""]);
}

#[test]
fn a_blend_hook_decides_what_each_cell_keeps() {
    let mut tree = Tree::new().unwrap();
    let rule = tree
        .mount_rule(
            None,
            DISPLAY,
            &RuleOptions {
                color: INK,
                ..Default::default()
            },
        )
        .unwrap();
    let writes = Rc::new(Cell::new(0));
    let seen = writes.clone();
    tree.set_paint_hook(
        &rule,
        Some(PaintHook::new().blend(move |cell| {
            seen.set(seen.get() + 1);
            // Store every glyph as a dot over a fixed background.
            cell.glyph = "·".to_owned();
            cell.style.background = Rgba::opaque(1, 2, 3);
            Ok(())
        })),
    )
    .unwrap();
    publish(&mut tree, 3, 1);
    row(&tree, 0, &["·", "·", "·"]);
    assert_eq!(style(&tree, 1, 0).background, Rgba::opaque(1, 2, 3));
    assert!(writes.get() >= 3);
}

#[test]
fn a_surface_tap_recolors_with_origin_relative_positions() {
    let mut frame = OffscreenFrame::new(Size {
        columns: 8,
        rows: 2,
    })
    .unwrap();
    let seen = Rc::new(Cell::new(0));
    let counter = seen.clone();
    {
        let mut root = Surface::root(&mut frame).unwrap();
        root.set_tap(SurfaceTap::new(Point { x: 2, y: 0 }).glyph(move |glyph| {
            counter.set(counter.get() + 1);
            glyph.style.foreground.red = (100 + glyph.position.x) as u8;
            Ok(())
        }));
        root.glyph(Point { x: 5, y: 0 }, "a", 1, INK, 0).unwrap();
        let child = root
            .child(
                Rect {
                    origin: Point { x: 4, y: 1 },
                    size: Size {
                        columns: 4,
                        rows: 1,
                    },
                },
                None,
            )
            .unwrap();
        child.glyph(Point { x: 1, y: 0 }, "b", 1, INK, 0).unwrap();
    }
    assert_eq!(seen.get(), 2);
    let view = frame.frame();
    assert_eq!(
        view.cell(Point { x: 5, y: 0 })
            .unwrap()
            .style
            .foreground
            .red,
        103
    );
    assert_eq!(
        view.cell(Point { x: 5, y: 1 })
            .unwrap()
            .style
            .foreground
            .red,
        103
    );
    assert_eq!(view.rows(), ["     a  ", "     b  "]);
}

#[test]
fn a_post_process_reduces_the_published_frame_and_failure_keeps_the_last() {
    let mut tree = Tree::new().unwrap();
    let panel = tree
        .mount_panel(
            None,
            DISPLAY,
            PanelOptions {
                fill: Rgba::opaque(20, 10, 30),
                ..Default::default()
            },
        )
        .unwrap();
    tree.mount_label(
        Some(&panel),
        DISPLAY,
        "hi",
        LabelStyle {
            width: raw::ArgandWidthPolicy {
                ambiguous: raw::ARGAND_WIDTH_ONE,
                emoji: raw::ARGAND_WIDTH_TWO,
            },
            tab_stop: 8,
            color: argand::CellStyle {
                foreground: Rgba::opaque(230, 40, 20),
                background: Rgba::new(0, 0, 0, 0),
            },
            ..Default::default()
        },
    )
    .unwrap();
    publish(&mut tree, 4, 1);
    assert_eq!(style(&tree, 0, 0).foreground.red, 230);
    assert_eq!(style(&tree, 3, 0).background.blue, 30);

    let fail_at = Rc::new(Cell::new(0));
    let limit = fail_at.clone();
    tree.set_post_process(Some(
        move |frame: &mut argand::FrameMut<'_>, _now, _motion| {
            let mut calls = 0;
            frame.map_colors(|color| {
                calls += 1;
                if limit.get() != 0 && calls == limit.get() {
                    return Err(NativeError::from_code(2).unwrap());
                }
                // Two-color palette: red or black by the red channel.
                let bright = color.color.red > 100;
                Ok(Rgba::new(
                    if bright { 255 } else { 0 },
                    0,
                    0,
                    color.color.alpha,
                ))
            })
        },
    ))
    .unwrap();
    publish(&mut tree, 4, 1);
    assert_eq!(glyph(&tree, 0, 0), "h");
    assert_eq!(style(&tree, 0, 0).foreground.red, 255);
    assert_eq!(style(&tree, 0, 0).foreground.green, 0);
    assert_eq!(style(&tree, 3, 0).background.red, 0);

    // A failing pass fails the publish and keeps the last frame.
    fail_at.set(3);
    tree.invalidate(&panel, raw::ARGAND_INVALIDATE_PAINT)
        .unwrap();
    let error = tree
        .publish(Size {
            columns: 4,
            rows: 1,
        })
        .unwrap_err();
    assert_eq!(error.native.unwrap().code(), 2);
    assert_eq!(style(&tree, 0, 0).foreground.red, 255);

    tree.set_post_process(
        None::<fn(&mut argand::FrameMut<'_>, u64, u32) -> Result<(), NativeError>>,
    )
    .unwrap();
    publish(&mut tree, 4, 1);
    assert_eq!(style(&tree, 0, 0).foreground.red, 230);
}

#[test]
fn a_frame_color_map_that_fails_changes_nothing() {
    let mut frame = OffscreenFrame::new(Size {
        columns: 2,
        rows: 1,
    })
    .unwrap();
    let mut view = frame.view();
    view.set_glyph(
        Point { x: 0, y: 0 },
        "a",
        1,
        argand::CellStyle {
            foreground: Rgba::opaque(200, 200, 200),
            background: Rgba::opaque(9, 9, 9),
        },
        0,
    )
    .unwrap();
    let mut calls = 0;
    let error = view
        .map_colors(|_| {
            calls += 1;
            if calls == 2 {
                Err(NativeError::from_code(2).unwrap())
            } else {
                Ok(Rgba::opaque(255, 0, 0))
            }
        })
        .unwrap_err();
    assert_eq!(error.code(), 2);
    let cell = view.frame().cell(Point { x: 0, y: 0 }).unwrap().style;
    assert_eq!((cell.foreground.red, cell.background.red), (200, 9));
    view.map_colors(|_| Ok(Rgba::opaque(255, 0, 0))).unwrap();
    assert_eq!(
        view.frame()
            .cell(Point { x: 0, y: 0 })
            .unwrap()
            .style
            .foreground
            .red,
        255
    );
}

#[test]
fn panel_backgrounds_shade_every_cell_under_the_panel() {
    let mut tree = Tree::new().unwrap();
    let seen = Rc::new(Cell::new(0));
    let counter = seen.clone();
    tree.mount_panel(
        None,
        DISPLAY,
        PanelOptions {
            fill: Rgba::opaque(40, 40, 40),
            background: Some(PanelBackground::shade(
                move |sample, cell: &mut ShadeCell| {
                    counter.set(counter.get() + 1);
                    let bg = sample.below.style.background;
                    cell.style.background = Rgba::opaque(bg.red / 2, bg.green / 2, bg.blue / 2);
                    cell.glyph = if sample.position.x == 0 {
                        "▏".into()
                    } else {
                        String::new()
                    };
                    cell.columns = u8::from(sample.position.x == 0);
                    Ok(true)
                },
            )),
            ..Default::default()
        },
    )
    .unwrap();
    publish(&mut tree, 4, 2);
    assert_eq!(seen.get(), 8);
    assert_eq!(style(&tree, 3, 1).background, Rgba::opaque(20, 20, 20));
    assert_eq!(glyph(&tree, 0, 0), "▏");
}

#[test]
fn digits_take_their_segment_ink_from_a_closure() {
    let mut tree = Tree::new().unwrap();
    let red = Rgba::opaque(255, 0, 0);
    let blue = Rgba::opaque(0, 0, 255);
    let calls = Rc::new(Cell::new(0));
    let counter = calls.clone();
    let mut options = DigitsOptions::new(7).ink(100, move |segment, _| {
        counter.set(counter.get() + 1);
        let mut color = if segment.slot != 0 { blue } else { red };
        if segment.now >= 100 {
            color.green = 200;
        }
        Ok(color)
    });
    options.options.foreground = red;
    options.options.background = Rgba::opaque(17, 23, 30);
    options.options.face = raw::ARGAND_DIGITS_SEGMENTS;
    options.options.minimum_digits = 2;
    options.options.sampling = raw::ARGAND_GLYPHS_BRAILLE;
    let digits = tree.mount_digits(None, DISPLAY, options).unwrap();
    tree.tick(0, raw::ARGAND_MOTION_FULL).unwrap();
    assert_eq!(tree.next_update(), Some(100));
    publish(&mut tree, 8, 3);
    assert_eq!(calls.get(), 9, "six segments of zero and three of seven");
    row(&tree, 0, &["⣤", "⠛", "⣤", "", "", "⠛", "⣤", ""]);
    row(&tree, 1, &["⠛", "", "⠛", "", "", "", "⠛", ""]);
    row(&tree, 2, &["⠛", "⣤", "⠛", "", "", "", "⠛", ""]);
    assert_eq!(style(&tree, 0, 0).foreground, red);
    assert_eq!(style(&tree, 6, 2).foreground, blue);
    tree.tick(100, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 8, 3);
    assert_eq!(style(&tree, 0, 0).foreground, Rgba::opaque(255, 200, 0));

    // The strokes face takes a caller glyph, and zero padding widens it.
    let mut number = DigitsOptions::new(7);
    number.options.foreground = red;
    number.options.background = Rgba::opaque(17, 23, 30);
    number.options.minimum_digits = 2;
    number.options.glyph = Glyph::new("▓").unwrap();
    tree.set_digits(&digits, number).unwrap();
    publish(&mut tree, 8, 5);
    row(&tree, 0, &["▓", "▓", "▓", "", "▓", "▓", "▓", ""]);
    row(&tree, 1, &["▓", "", "▓", "", "", "", "▓", ""]);

    let mut invalid = DigitsOptions::new(7);
    invalid.options.minimum_digits = 20;
    assert!(tree.set_digits(&digits, invalid).is_err());
}

#[test]
fn bars_take_their_ink_per_datum_and_pie_angles_from_a_rule() {
    let mut tree = Tree::new().unwrap();
    let red = Rgba::opaque(255, 0, 0);
    let blue = Rgba::opaque(0, 0, 255);
    let data = vec![
        PlotDatum {
            point: raw::ArgandPoint { x: 0., y: 1. },
            color: red,
        },
        PlotDatum {
            point: raw::ArgandPoint { x: 1., y: 0.5 },
            color: red,
        },
    ];
    let mut bars = PlotOptions::new(raw::ARGAND_PLOT_BARS, data.clone())
        .ink(0, move |at, color| {
            Ok(if at.index == 1 { blue } else { color })
        });
    bars.options.domain = raw::ArgandPlotBounds {
        x: raw::ArgandPlotDomain { min: 0., max: 1. },
        y: raw::ArgandPlotDomain { min: 0., max: 1. },
    };
    bars.options.sampling = raw::ARGAND_GLYPHS_BRAILLE;
    bars.options.sample_colors = true;
    bars.options.foreground = red;
    bars.options.background = Rgba::opaque(17, 23, 30);
    let plot = tree.mount_plot(None, DISPLAY, bars).unwrap();
    publish(&mut tree, 4, 1);
    row(&tree, 0, &["⣿", "⣿", "⣤", "⣤"]);
    assert_eq!(style(&tree, 0, 0).foreground, red);
    assert_eq!(style(&tree, 3, 0).foreground, blue);

    // A pie takes its slice angles from a rule: everything starts a quarter turn late.
    let mut pie = PlotOptions::new(raw::ARGAND_PLOT_PIE, data).turn(|offset| {
        let turn = (offset.x.atan2(-offset.y) / std::f64::consts::TAU).rem_euclid(1.0);
        Ok(turn)
    });
    for datum in pie.data.iter_mut() {
        datum.point.y = 1.;
    }
    pie.options.sampling = raw::ARGAND_GLYPHS_BRAILLE;
    pie.options.sample_colors = true;
    pie.options.background = Rgba::opaque(17, 23, 30);
    tree.set_plot(&plot, pie).unwrap();
    publish(&mut tree, 8, 4);
    assert_eq!(style(&tree, 5, 1).foreground, red);
}

#[test]
fn a_shade_on_paint_context_and_surface_rewrites_cells() {
    let mut frame = OffscreenFrame::new(Size {
        columns: 10,
        rows: 4,
    })
    .unwrap();
    {
        let mut view = frame.view();
        for y in 0..4 {
            for x in 0..10 {
                view.set_glyph(
                    Point { x, y },
                    &char::from(b'a' + x as u8).to_string(),
                    1,
                    argand::CellStyle {
                        foreground: Rgba::opaque(0xc0, 0xc0, 0xc0),
                        background: Rgba::opaque(0x20, 0x40, 0x60),
                    },
                    0,
                )
                .unwrap();
            }
        }
    }
    let calls = Cell::new(0);
    {
        let root = Surface::root(&mut frame).unwrap();
        root.shade(
            Rect {
                origin: Point { x: 1, y: 0 },
                size: Size {
                    columns: 3,
                    rows: 2,
                },
            },
            7,
            raw::ARGAND_MOTION_FULL,
            0,
            |sample, out| {
                calls.set(calls.get() + 1);
                assert_eq!(sample.now, 7);
                assert_eq!(sample.cell.x, sample.position.x + 1);
                if sample.position == (Point { x: 0, y: 0 }) {
                    return Ok(false);
                }
                let bg = sample.below.style.background;
                out.style.background = Rgba::opaque(bg.red / 2, bg.green / 2, bg.blue / 2);
                Ok(true)
            },
        )
        .unwrap();
    }
    assert_eq!(calls.get(), 6);
    let view = frame.frame();
    assert_eq!(
        view.cell(Point { x: 1, y: 0 })
            .unwrap()
            .style
            .background
            .red,
        0x20
    );
    assert_eq!(
        view.cell(Point { x: 2, y: 0 })
            .unwrap()
            .style
            .background
            .red,
        0x10
    );
    assert_eq!(
        view.cell(Point { x: 5, y: 0 })
            .unwrap()
            .style
            .background
            .red,
        0x20
    );
}

#[test]
fn a_child_surface_reports_a_panic_from_the_tap_it_inherited() {
    let mut frame = OffscreenFrame::new(Size {
        columns: 8,
        rows: 2,
    })
    .unwrap();
    let mut root = Surface::root(&mut frame).unwrap();
    root.set_tap(SurfaceTap::new(Point { x: 0, y: 0 }).glyph(|_| panic!("inherited tap")));
    let child = root
        .child(
            Rect {
                origin: Point { x: 4, y: 0 },
                size: Size {
                    columns: 4,
                    rows: 1,
                },
            },
            None,
        )
        .unwrap();
    let unwound = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
        let _ = child.glyph(Point { x: 0, y: 0 }, "x", 1, INK, 0);
    }));
    assert_eq!(
        unwound.unwrap_err().downcast_ref::<&str>(),
        Some(&"inherited tap")
    );
    // The panic is not left behind for an unrelated later call.
    root.fill(
        Rect {
            origin: Point { x: 0, y: 1 },
            size: Size {
                columns: 1,
                rows: 1,
            },
        },
        Rgba::opaque(1, 2, 3),
        0,
    )
    .unwrap();
}

#[test]
fn an_alpha_mask_gives_a_child_view_per_cell_coverage() {
    let mut frame = OffscreenFrame::new(Size {
        columns: 4,
        rows: 1,
    })
    .unwrap();
    let root = Surface::root(&mut frame).unwrap();
    let alpha = [255u8, 0, 128, 255];
    let child = root
        .child(
            Rect {
                origin: Point { x: 0, y: 0 },
                size: Size {
                    columns: 4,
                    rows: 1,
                },
            },
            Some(argand::SurfaceMask::Alpha {
                bounds: Rect {
                    origin: Point { x: 0, y: 0 },
                    size: Size {
                        columns: 4,
                        rows: 1,
                    },
                },
                stride: 4,
                alpha: &alpha,
            }),
        )
        .unwrap();
    assert_eq!(child.coverage(Point { x: 0, y: 0 }).unwrap(), 1.);
    assert_eq!(child.coverage(Point { x: 1, y: 0 }).unwrap(), 0.);
    assert!((child.coverage(Point { x: 2, y: 0 }).unwrap() - 128. / 255.).abs() < 1e-9);
    child.glyph(Point { x: 0, y: 0 }, "a", 1, INK, 0).unwrap();
    // A write at zero coverage draws nothing.
    let _ = child.glyph(Point { x: 1, y: 0 }, "b", 1, INK, 0);
    drop(child);
    drop(root);
    assert_eq!(frame.frame().rows()[0], "a   ");
}

#[test]
fn a_wait_sequence_and_ink_alpha_and_a_panel_body_mask_reach_the_frame() {
    let mut tree = Tree::new().unwrap();
    let wait = tree
        .mount_wait(
            None,
            DISPLAY,
            &argand::WaitOptions {
                style: INK,
                phase_us: 10,
                sequence: "ab",
                ..Default::default()
            },
        )
        .unwrap();
    tree.tick(0, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 1, 1);
    assert_eq!(glyph(&tree, 0, 0), "a");
    tree.tick(10, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 1, 1);
    assert_eq!(glyph(&tree, 0, 0), "b");
    let alpha_ink = Rgba::opaque(255, 0, 0);
    tree.set_wait(
        &wait,
        &argand::WaitOptions {
            style: INK,
            phase_us: 10,
            sequence: "ab",
            ink: alpha_ink,
            ink_alpha: 0.5,
            ..Default::default()
        },
    )
    .unwrap();
    publish(&mut tree, 1, 1);
    assert_ne!(
        style(&tree, 0, 0).foreground,
        INK.foreground,
        "a positive ink alpha mixes the ink"
    );

    // A body mask clips the child to its spans.
    let mut tree = Tree::new().unwrap();
    let spans = [raw::ArgandRowSpan {
        first: Point { x: 1, y: 0 },
        columns: 2,
    }];
    let panel = tree
        .mount_panel(
            None,
            DISPLAY,
            PanelOptions {
                fill: Rgba::opaque(5, 5, 5),
                body_mask: Some(&spans),
                ..Default::default()
            },
        )
        .unwrap();
    tree.mount_rule(
        Some(&panel),
        DISPLAY,
        &RuleOptions {
            color: INK,
            ..Default::default()
        },
    )
    .unwrap();
    publish(&mut tree, 6, 1);
    row(&tree, 0, &["", "─", "─", "", "", ""]);
}

#[test]
fn a_sample_paint_replaces_chart_and_digits_ink_dot_by_dot() {
    let mut tree = Tree::new().unwrap();
    let red = Rgba::opaque(200, 0, 0);
    let blue = Rgba::opaque(0, 0, 200);
    let bars = |paint: Option<argand::SamplePaint>| {
        let mut options = PlotOptions::new(
            raw::ARGAND_PLOT_BARS,
            vec![PlotDatum {
                point: raw::ArgandPoint { x: 0., y: 1. },
                color: blue,
            }],
        );
        options.options.domain = raw::ArgandPlotBounds {
            x: raw::ArgandPlotDomain { min: 0., max: 1. },
            y: raw::ArgandPlotDomain { min: 0., max: 1. },
        };
        options.options.sampling = raw::ARGAND_GLYPHS_BRAILLE;
        options.options.sample_colors = true;
        options.options.foreground = blue;
        options.options.background = Rgba::opaque(17, 23, 30);
        options.sample_paint = paint;
        options
    };
    let plot = tree.mount_plot(None, DISPLAY, bars(None)).unwrap();
    publish(&mut tree, 4, 1);
    assert_eq!(style(&tree, 0, 0).foreground, blue);
    // The paint's own color replaces the datum's ink; a sampler sees cell positions.
    let seen = Rc::new(Cell::new(0));
    let counter = seen.clone();
    let paint = argand::PaintHandle::sampler(move |sample, _| {
        counter.set(counter.get() + 1);
        assert!(sample.x >= 0. && sample.x <= 4.);
        Ok(argand::Color::from(Rgba::opaque(200, 0, 0)))
    });
    tree.set_plot(&plot, bars(Some(argand::SamplePaint::new(paint))))
        .unwrap();
    publish(&mut tree, 4, 1);
    assert!(seen.get() > 0);
    assert_eq!(style(&tree, 0, 0).foreground, red);
    // The same through the solid shortcut on the digits face.
    let mut digits = DigitsOptions::new(8);
    digits.options.face = raw::ARGAND_DIGITS_SEGMENTS;
    digits.options.sampling = raw::ARGAND_GLYPHS_BRAILLE;
    digits.options.foreground = blue;
    digits.options.background = Rgba::opaque(17, 23, 30);
    digits.sample_paint = Some(argand::SamplePaint::new(argand::PaintHandle::solid(red)));
    let node = tree.mount_digits(None, DISPLAY, digits);
    assert!(node.is_err(), "a second root is refused");
    let mut fresh = Tree::new().unwrap();
    let mut digits = DigitsOptions::new(8);
    digits.options.face = raw::ARGAND_DIGITS_SEGMENTS;
    digits.options.sampling = raw::ARGAND_GLYPHS_BRAILLE;
    digits.options.foreground = blue;
    digits.options.background = Rgba::opaque(17, 23, 30);
    digits.sample_paint = Some(argand::SamplePaint::new(argand::PaintHandle::solid(red)));
    fresh.mount_digits(None, DISPLAY, digits).unwrap();
    publish(&mut fresh, 4, 3);
    let reds = (0..4)
        .flat_map(|x| (0..3).map(move |y| (x, y)))
        .filter(|&(x, y)| style(&fresh, x, y).foreground == red)
        .count();
    assert!(reds > 0);
}
