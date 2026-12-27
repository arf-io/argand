//! The modal stack, window chrome and status areas, after
//! `tests/consumer/modal.c`, `presentation.c` and `status_area.c`.

mod common;

use argand::raw;
use argand::{
    BorderGlyphs, Glyph, LabelStyle, ModalLayer, PanelBackground, PanelOptions, Point, Rect, Rgba,
    Size, StatusAction, StatusAreaOptions, StatusMessage, Tint, Tree, WindowChrome, WindowControl,
};
use common::*;
use std::cell::Cell;
use std::rc::Rc;

fn label_style() -> LabelStyle {
    LabelStyle {
        width: raw::ArgandWidthPolicy {
            ambiguous: raw::ARGAND_WIDTH_ONE,
            emoji: raw::ARGAND_WIDTH_TWO,
        },
        tab_stop: 4,
        color: INK,
        ..Default::default()
    }
}

#[test]
fn a_modal_layer_paints_a_backdrop_captures_the_stack_and_restores_on_dismiss() {
    let mut tree = Tree::new().unwrap();
    let stack = tree.mount_modal_stack(None, DISPLAY).unwrap();
    tree.mount_panel(
        Some(&stack),
        DISPLAY,
        PanelOptions {
            fill: Rgba::opaque(200, 100, 50),
            ..Default::default()
        },
    )
    .unwrap();
    publish(&mut tree, 10, 6);
    assert_eq!(tree.modal_depth(&stack).unwrap(), 0);
    assert!(tree.modal_top(&stack).unwrap().is_none());
    assert_eq!(style(&tree, 9, 5).background, Rgba::opaque(200, 100, 50));

    let backdrop_calls = Rc::new(Cell::new(0));
    let counter = backdrop_calls.clone();
    let layer = tree
        .push_modal(
            &stack,
            ModalLayer {
                bounds: Rect {
                    origin: Point { x: 3, y: 1 },
                    size: Size {
                        columns: 4,
                        rows: 3,
                    },
                },
                dismissible: true,
                backdrop: Some(PanelBackground::shade(move |sample, cell| {
                    counter.set(counter.get() + 1);
                    let b = sample.below.style.background;
                    cell.style.background = Rgba::opaque(b.red / 2, b.green / 2, b.blue / 2);
                    Ok(true)
                })),
            },
        )
        .unwrap();
    tree.mount_label(Some(&layer), DISPLAY, "ok", label_style())
        .unwrap();
    assert_eq!(tree.modal_depth(&stack).unwrap(), 1);
    assert_eq!(tree.modal_top(&stack).unwrap().unwrap(), layer);
    publish(&mut tree, 10, 6);
    assert!(
        backdrop_calls.get() >= 60,
        "the backdrop shades the whole stack"
    );
    assert_eq!(style(&tree, 9, 5).background, Rgba::opaque(100, 50, 25));
    assert_eq!(glyph(&tree, 3, 1), "o");

    // A force-less dismiss removes a dismissible layer and the backdrop with it.
    assert!(tree.dismiss_modal(&stack, false).unwrap());
    publish(&mut tree, 10, 6);
    assert_eq!(style(&tree, 9, 5).background, Rgba::opaque(200, 100, 50));
    assert_eq!(tree.modal_depth(&stack).unwrap(), 0);
    assert!(
        !tree.dismiss_modal(&stack, true).unwrap(),
        "nothing left to remove"
    );

    // A layer that is not dismissible needs force, and clear removes them all.
    let sticky = tree.push_modal(&stack, ModalLayer::default()).unwrap();
    assert!(!tree.dismiss_modal(&stack, false).unwrap());
    tree.set_modal_layer(
        &sticky,
        ModalLayer {
            dismissible: true,
            ..Default::default()
        },
    )
    .unwrap();
    tree.push_modal(&stack, ModalLayer::default()).unwrap();
    assert_eq!(tree.modal_depth(&stack).unwrap(), 2);
    tree.clear_modals(&stack).unwrap();
    assert_eq!(tree.modal_depth(&stack).unwrap(), 0);
    tree.settle_modals(&stack).unwrap();
}

fn chrome<'a>() -> WindowChrome<'a> {
    let control = |action, text: &'a str| WindowControl {
        action,
        glyph: Glyph::new(text).unwrap(),
        ink: INK,
        ..Default::default()
    };
    WindowChrome {
        controls: vec![
            control(raw::ARGAND_WINDOW_ACTION_CLOSE, "x"),
            control(raw::ARGAND_WINDOW_ACTION_MINIMIZE, "-"),
        ],
        side: raw::ARGAND_WINDOW_CHROME_RIGHT,
        control: Size {
            columns: 3,
            rows: 1,
        },
        inset: 1,
        gap: 1,
        top: 0,
        placement: raw::ARGAND_WINDOW_CHROME_TEXT_FRAMED,
    }
}

#[test]
fn window_chrome_lays_out_hits_and_mounts_controls() {
    let chrome = chrome();
    let rects = chrome.layout(20).unwrap();
    assert_eq!(rects.len(), 2);
    assert_eq!(
        rects[0].size,
        Size {
            columns: 3,
            rows: 1
        }
    );
    let first = rects[0].origin;
    assert_eq!(chrome.hit(20, first).unwrap(), Some(0));
    assert_eq!(chrome.hit(20, rects[1].origin).unwrap(), Some(1));
    assert_eq!(chrome.hit(20, Point { x: 0, y: 5 }).unwrap(), None);
    // Twelve controls, more than the eight the record once held.
    let mut twelve = chrome.clone();
    twelve.controls = vec![twelve.controls[0]; 12];
    twelve.side = raw::ARGAND_WINDOW_CHROME_LEFT;
    twelve.inset = 0;
    twelve.gap = 0;
    let rects = twelve.layout(40).unwrap();
    assert_eq!((rects.len(), rects[11].origin.x), (12, 33));
    assert_eq!(twelve.hit(40, rects[11].origin).unwrap(), Some(11));
    let mut none = chrome.clone();
    none.controls.clear();
    assert!(none.layout(20).unwrap().is_empty());

    let mut tree = Tree::new().unwrap();
    let bar = tree
        .mount_window_chrome(None, INTERACTIVE, &chrome)
        .unwrap();
    publish(&mut tree, 20, 1);
    let drawn = (0..20).map(|x| glyph(&tree, x, 0)).collect::<String>();
    assert!(drawn.contains('x') && drawn.contains('-'), "{drawn:?}");
    let mut framed = chrome.clone();
    framed.controls[0].framed = true;
    framed.controls[0].border = BorderGlyphs::style(raw::ARGAND_BORDER_ROUNDED);
    tree.set_window_chrome(&bar, &framed).unwrap();
    publish(&mut tree, 20, 1);
}

#[test]
fn a_status_area_posts_expires_coalesces_and_reports_records() {
    let mut tree = Tree::new().unwrap();
    let area = tree
        .mount_status_area(
            None,
            INTERACTIVE,
            StatusAreaOptions {
                text: Tint {
                    color: Rgba::opaque(255, 255, 255),
                    alpha: 1.,
                },
                layout: raw::ARGAND_STATUS_ORDERED,
                ..Default::default()
            },
            None,
        )
        .unwrap();
    tree.tick(0, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 20, 4);
    let first = tree
        .post_status(
            &area,
            &StatusMessage {
                text: "hello",
                mode: raw::ARGAND_STATUS_STATIC,
                duration_us: 1000,
                ..Default::default()
            },
        )
        .unwrap();
    assert_ne!(first, 0);
    tree.tick(10, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 20, 4);
    row(&tree, 0, &["h", "e", "l", "l", "o"]);
    let record = tree.status_record(&area, first).unwrap();
    assert_eq!(record.state, raw::ARGAND_STATUS_SHOWN);

    // Past its duration the message expires and leaves the area.
    tree.tick(5000, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 20, 4);
    assert_eq!(
        tree.status_record(&area, first).unwrap().state,
        raw::ARGAND_STATUS_EXPIRED
    );
    assert_ne!(glyph(&tree, 0, 0), "h");

    // An important message needs acknowledgement; keyed messages coalesce.
    let disk = StatusMessage {
        text: "disk",
        key: "disk",
        coalesce: raw::ARGAND_STATUS_COALESCE_COUNT,
        ..Default::default()
    };
    let counted = tree.post_status(&area, &disk).unwrap();
    assert_eq!(
        tree.post_status(&area, &disk).unwrap(),
        counted,
        "an identical keyed message counts an occurrence"
    );
    assert_eq!(tree.status_record(&area, counted).unwrap().occurrences, 2);
    let id = tree
        .post_status(
            &area,
            &StatusMessage {
                text: "fatal",
                important: true,
                actions: vec![StatusAction {
                    id: 7,
                    label: "ok",
                    value: 1.,
                    dismiss: true,
                }],
                ..Default::default()
            },
        )
        .unwrap();
    assert!(!tree.status_record(&area, id).unwrap().acknowledged);
    tree.acknowledge_status(&area, id).unwrap();
    assert!(tree.status_record(&area, id).unwrap().acknowledged);
    tree.dismiss_status(&area, id).unwrap();
    assert_eq!(
        tree.status_record(&area, id).unwrap().state,
        raw::ARGAND_STATUS_DISMISSED
    );
    assert!(tree.status_record(&area, 999).is_err());
}

#[test]
fn a_status_ink_closure_recolors_each_cluster() {
    let mut tree = Tree::new().unwrap();
    let calls = Rc::new(Cell::new(0));
    let counter = calls.clone();
    let area = tree
        .mount_status_area(
            None,
            DISPLAY,
            StatusAreaOptions {
                text: Tint {
                    color: Rgba::opaque(255, 255, 255),
                    alpha: 1.,
                },
                ..Default::default()
            },
            Some(Box::new(move |_, cluster, _, _, mut ink| {
                counter.set(counter.get() + 1);
                ink.color = Rgba::opaque(cluster as u8 * 50, 0, 0);
                Ok(ink)
            })),
        )
        .unwrap();
    tree.tick(0, raw::ARGAND_MOTION_FULL).unwrap();
    tree.post_status(
        &area,
        &StatusMessage {
            text: "abc",
            ..Default::default()
        },
    )
    .unwrap();
    tree.tick(1, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 8, 2);
    assert!(calls.get() >= 3);
    row(&tree, 0, &["a", "b", "c"]);
    assert!(style(&tree, 2, 0).foreground.red > style(&tree, 0, 0).foreground.red);
}

#[test]
fn a_pressed_status_action_raises_an_intent_decoded_from_a_borrowed_event_view() {
    let mut tree = Tree::new().unwrap();
    let ink = Rgba::opaque(113, 194, 188);
    let root = tree
        .mount_panel(
            None,
            DISPLAY,
            PanelOptions {
                fill: Rgba::opaque(17, 16, 24),
                ..Default::default()
            },
        )
        .unwrap();
    let slot = tree
        .mount_box_layout(
            Some(&root),
            DISPLAY,
            &argand::BoxLayout {
                kind: raw::ARGAND_BOX_LAYOUT_STACK,
                padding: raw::ArgandBoxInsets {
                    left: 2,
                    top: 3,
                    ..Default::default()
                },
                fallback: raw::ArgandBoxItem {
                    columns: raw::ArgandExtentRange {
                        min: 30,
                        max: 30,
                        bounded: true,
                    },
                    rows: raw::ArgandExtentRange {
                        min: 5,
                        max: 5,
                        bounded: true,
                    },
                    ..Default::default()
                },
                ..Default::default()
            },
        )
        .unwrap();
    let tint = |alpha| Tint { color: ink, alpha };
    let options = StatusAreaOptions {
        text: tint(1.),
        action: raw::ArgandStatusActionStyle {
            fill: Tint {
                color: Rgba::opaque(39, 67, 61),
                alpha: 0.78,
            },
            border: tint(0.9),
            label: tint(1.),
        },
        action_used: raw::ArgandStatusActionStyle {
            fill: Tint {
                color: Rgba::opaque(23, 38, 43),
                alpha: 0.78,
            },
            border: tint(0.4),
            label: tint(0.45),
        },
        action_border: BorderGlyphs::style(raw::ARGAND_BORDER_ROUNDED),
        ..Default::default()
    };
    let area = tree
        .mount_status_area(Some(&slot), INTERACTIVE, options, None)
        .unwrap();
    tree.tick(0, raw::ARGAND_MOTION_FULL).unwrap();
    let id = tree
        .post_status(
            &area,
            &StatusMessage {
                text: "Pick one",
                mode: raw::ARGAND_STATUS_POP,
                actions: vec![
                    StatusAction {
                        id: 4,
                        label: "Go",
                        value: 2.5,
                        dismiss: false,
                    },
                    StatusAction {
                        id: 5,
                        label: "Stop",
                        value: -1.,
                        dismiss: true,
                    },
                ],
                ..Default::default()
            },
        )
        .unwrap();
    publish(&mut tree, 40, 12);
    // Text on row 3, buttons below: "Go" is 6 x 3 at (2, 4), "Stop" 8 x 3 at (9, 4).
    assert_eq!(
        (
            glyph(&tree, 2, 4).as_str(),
            glyph(&tree, 3, 5).as_str(),
            glyph(&tree, 10, 5).as_str()
        ),
        ("╭", "G", "S")
    );
    let pointer = raw::ArgandPointerInput {
        id: 1,
        position: Point { x: 3, y: 5 },
        button: raw::ARGAND_BUTTON_PRIMARY,
        pressed: raw::ARGAND_BUTTON_PRIMARY,
        has_position: true,
        ..Default::default()
    };
    let routed = tree
        .dispatch(
            0,
            argand::Input::PointerDown(pointer),
            argand::DispatchPolicy::default(),
        )
        .unwrap();
    assert!(routed.consumed);
    {
        let intent = tree
            .peek_event_intent()
            .expect("the press raised an intent");
        assert_eq!(intent.intent.kind, raw::ARGAND_INTENT_STATUS);
        let fields = intent.fields.expect("a status intent carries typed fields");
        assert!(!fields.is_empty());
        let event = intent.status_event().unwrap();
        assert_eq!((event.message, event.action, event.value), (id, 4, 2.5));
    }
    tree.pop_intent();
    assert!(tree.peek_event_intent().is_none());
    publish(&mut tree, 40, 12);
    let label = style(&tree, 3, 5);
    assert_ne!(
        label.foreground, label.background,
        "the used action is dimmed"
    );
}
