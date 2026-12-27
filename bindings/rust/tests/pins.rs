#![cfg(feature = "spatial")]
//! Pins on a model view, after `tests/consumer/pins.c`.

mod common;

use argand::{raw, ModelView, Pin, PinsOptions, SpatialMesh, Tree, Vec3};
use common::*;

const CUBE: &str = "v -1 -1 -1\nv 1 -1 -1\nv 1 1 -1\nv -1 1 -1\nv -1 -1 1\nv 1 -1 1\nv 1 1 1\nv -1 1 1\n\
                    f 1 4 3 2\nf 5 6 7 8\nf 1 2 6 5\nf 2 3 7 6\nf 3 4 8 7\nf 4 1 5 8\n";

fn words() -> raw::ArgandLabelStyle {
    raw::ArgandLabelStyle {
        width: raw::ArgandWidthPolicy {
            ambiguous: raw::ARGAND_WIDTH_ONE,
            emoji: raw::ARGAND_WIDTH_TWO,
        },
        tab_stop: 4,
        color: INK,
        ..Default::default()
    }
}

fn at(z: f64) -> Pin {
    Pin {
        point: Vec3 { x: 0., y: 0., z },
        side: raw::ARGAND_PLACE_RIGHT,
        ..Pin::default()
    }
}

#[test]
fn words_follow_points_and_hide_behind_the_body() {
    let mut tree = Tree::new().unwrap();
    let options = PinsOptions {
        gap: 1,
        crowd: false,
    };
    let pins = tree.mount_pins(None, DISPLAY, options).unwrap();
    let view = ModelView::new(SpatialMesh::from_obj(CUBE, false).unwrap());
    tree.mount_model_view(Some(&pins), DISPLAY, view).unwrap();
    let front = tree.mount_pin(&pins, DISPLAY, at(1.)).unwrap();
    tree.mount_label(Some(&front), DISPLAY, "door", words())
        .unwrap();
    let back = tree.mount_pin(&pins, DISPLAY, at(-1.)).unwrap();
    tree.mount_label(Some(&back), DISPLAY, "yard", words()).unwrap();
    let state = |tree: &Tree, node| tree.pin_report(node).unwrap().state;
    assert_eq!(state(&tree, &front), raw::ARGAND_PIN_NOWHERE);
    tree.tick(0, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 40, 16);
    let shown = tree.pin_report(&front).unwrap();
    assert_eq!(shown.state, raw::ARGAND_PIN_SHOWN);
    assert_eq!(shown.side, raw::ARGAND_PLACE_RIGHT);
    assert_eq!((shown.at.size.columns, shown.at.size.rows), (4, 1));
    assert_eq!(glyph(&tree, shown.at.origin.x, shown.at.origin.y), "d");
    let hidden = tree.pin_report(&back).unwrap();
    assert_eq!(hidden.state, raw::ARGAND_PIN_BEHIND);
    assert!(shown.depth > 0. && shown.depth < hidden.depth);

    let through = Pin {
        through: true,
        over: true,
        ..at(-1.)
    };
    tree.set_pin(&back, through).unwrap();
    let crowded = PinsOptions {
        gap: 0,
        crowd: true,
    };
    tree.set_pins(&pins, crowded).unwrap();
    publish(&mut tree, 40, 16);
    assert_eq!(state(&tree, &back), raw::ARGAND_PIN_SHOWN);
    assert!(tree.mount_pin(&front, DISPLAY, at(0.)).is_err());
    let beside = Pin { side: 9, ..at(1.) };
    assert!(tree.set_pin(&front, beside).is_err());
}
