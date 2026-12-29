//! Lanes over time, after `tests/consumer/lanes.c`.

mod common;

use argand::{
    lanes_style, raw, Lane, LaneMark, LanesOptions, LanesState, Rgba, RowCell, RowSource,
    RowSourceOptions, Tree,
};
use common::*;

const RED: Rgba = Rgba::opaque(200, 0, 0);

#[test]
fn marks_are_drawn_and_answer() {
    let lanes = [
        Lane {
            name: "a",
            ink: RED,
        },
        Lane {
            name: "b",
            ..Default::default()
        },
    ];
    let mark = |lane, start, end| LaneMark {
        lane,
        start,
        end,
        ..Default::default()
    };
    let marks = [
        mark(0, 0., Some(10.)),
        mark(1, 5., None),
        LaneMark {
            open: true,
            ..mark(1, 8., None)
        },
    ];
    let mut options = LanesOptions {
        lanes: &lanes,
        marks: &marks,
        last: 20.,
        name_columns: 2,
        ..Default::default()
    };
    let mut tree = Tree::new().unwrap();
    let node = tree.mount_lanes(None, INTERACTIVE, &options).unwrap();
    publish(&mut tree, 40, 4);
    let view = tree.lanes(&node).unwrap();
    assert_eq!((view.lanes, view.marks, view.last), (2, 3, 20.));
    assert_eq!((view.state, view.pointed), (LanesState::default(), None));
    let place = tree.lane_mark_place(&node, 0).unwrap().unwrap();
    assert_eq!(place.size.rows, 1);
    let ground = style(&tree, place.origin.x, place.origin.y).background;
    assert_eq!(ground, RED);

    tree.set_focus(Some(&node)).unwrap();
    press(&mut tree, raw::ARGAND_KEY_HOME);
    let intent = tree.peek_event_intent().unwrap();
    let event = intent.lanes_event().unwrap();
    assert_eq!((event.kind, event.mark), (raw::ARGAND_LANES_SELECTED, 0));
    assert!(intent.diff_event().is_err() && intent.table_event().is_err());
    tree.pop_intent();

    let state = LanesState {
        start: 12.,
        end: 20.,
        cursor: Some(15.),
        ..Default::default()
    };
    tree.set_lanes(&node, state).unwrap();
    publish(&mut tree, 40, 4);
    assert_eq!(tree.lane_mark_place(&node, 0).unwrap(), None);
    let mut colors = lanes_style();
    colors.mark = Rgba::opaque(1, 2, 3);
    options.style = Some(&colors);
    tree.configure_lanes(&node, &options).unwrap();
    let view = tree.lanes(&node).unwrap();
    assert_eq!((view.state, view.start, view.end), (state, 12., 20.));

    // Refused, and nothing is changed.
    let wrong = [mark(7, 0., Some(1.)), mark(0, 2., Some(1.))];
    for wrong in wrong.chunks(1) {
        options.marks = wrong;
        assert!(tree.configure_lanes(&node, &options).is_err());
    }
    let nowhere = LanesState {
        selected: Some(9),
        ..Default::default()
    };
    assert!(tree.set_lanes(&node, nowhere).is_err());
    assert!(tree.lane_mark_place(&node, 9).is_err());
    assert_eq!(tree.lanes(&node).unwrap(), view);
}

#[test]
fn marks_out_of_rows() {
    let source = RowSource::new(RowSourceOptions {
        columns: 4,
        ..Default::default()
    })
    .unwrap();
    let cell = |text| RowCell {
        text,
        ..Default::default()
    };
    source
        .write(
            0,
            &[
                &[cell("a"), cell("0"), cell("10"), cell("one")],
                &[cell("new"), cell("5"), cell("+"), cell("two")],
            ],
        )
        .unwrap();
    let options = LanesOptions {
        lanes: &[Lane {
            name: "a",
            ink: RED,
        }],
        source: Some(&source),
        ..Default::default()
    };
    let mut tree = Tree::new().unwrap();
    let node = tree.mount_lanes(None, DISPLAY, &options).unwrap();
    publish(&mut tree, 40, 4);
    let view = tree.lanes(&node).unwrap();
    assert_eq!((view.lanes, view.marks), (2, 2));
    drop(source);
    publish(&mut tree, 40, 4);
    assert_eq!(tree.lanes(&node).unwrap().marks, 0);
}
