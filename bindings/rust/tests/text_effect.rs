//! Text transitions mounted as a view, with the pose formula in Rust.

mod common;

use argand::raw;
use argand::{
    CallbackPhase, NativeError, TextEffectView, TextExtra, TextLeg, TextPath, TextSparks, Tree,
};
use common::*;
use std::cell::Cell;
use std::rc::Rc;

fn view<'a>(text: &'a str, visibility: raw::ArgandTextVisibility) -> TextEffectView<'a> {
    let mut view = TextEffectView {
        text,
        ..Default::default()
    };
    view.options.layout.width = raw::ArgandWidthPolicy {
        ambiguous: raw::ARGAND_WIDTH_ONE,
        emoji: raw::ARGAND_WIDTH_TWO,
    };
    view.options.layout.tab_stop = 8;
    view.options.paint.base.color = INK;
    view.options.effect.duration_us = 1000;
    view.options.effect.visibility = visibility;
    view.options.frame_us = 100;
    view.options.preferred = raw::ArgandCellSize {
        columns: 6,
        rows: 1,
    };
    view
}

#[test]
fn a_reveal_uncovers_text_over_its_duration_and_a_formula_changes_poses() {
    let mut tree = Tree::new().unwrap();
    let node = tree
        .mount_text_effect_view(None, DISPLAY, view("Hi", raw::ARGAND_TEXT_REVEAL))
        .unwrap();
    tree.tick(0, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 6, 1);
    let hidden = (glyph(&tree, 0, 0), glyph(&tree, 1, 0));
    assert_ne!(
        hidden,
        ("H".to_owned(), "i".to_owned()),
        "nothing is revealed at time zero"
    );
    assert_eq!(
        tree.next_update(),
        Some(100),
        "a running effect repaints on its frame cadence"
    );
    tree.tick(5000, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 6, 1);
    row(&tree, 0, &["H", "i"]);

    // A formula: every cluster draws upper case and is offered in every phase.
    let poses = Rc::new(Cell::new(0));
    let counter = poses.clone();
    let mut shouting = view("Hi", raw::ARGAND_TEXT_REVEAL);
    shouting.options.effect.transform_all = true;
    shouting.transform = Some(Box::new(move |sample, pose| {
        counter.set(counter.get() + 1);
        assert!(sample.count == 2);
        pose.glyph = pose.glyph.to_uppercase();
        Ok(())
    }));
    tree.set_text_effect_view(&node, shouting).unwrap();
    tree.tick(5000, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 6, 1);
    row(&tree, 0, &["H", "I"]);
    assert!(poses.get() >= 2);

    // A failing formula fails the frame and is reported with its phase.
    let mut failing = view("Hi", raw::ARGAND_TEXT_REVEAL);
    failing.options.effect.transform_all = true;
    failing.transform = Some(Box::new(|_, _| Err(NativeError::from_code(2).unwrap())));
    tree.set_text_effect_view(&node, failing).unwrap();
    let error = tree
        .publish(argand::Size {
            columns: 6,
            rows: 1,
        })
        .unwrap_err();
    assert_eq!(error.native.unwrap().code(), 2);
    assert_eq!(error.callbacks[0].phase, CallbackPhase::Hook);

    // The scramble effect draws from a borrowed alphabet.
    let mut scramble = view("Hi", raw::ARGAND_TEXT_VISIBLE);
    scramble.options.effect.glyphs.kind = raw::ARGAND_TEXT_SCRAMBLE;
    scramble.options.effect.glyphs.interval_us = 100;
    scramble.options.effect.glyphs.rotations = 2;
    scramble.alphabet = &["x", "y"];
    tree.set_text_effect_view(&node, scramble).unwrap();
    tree.tick(6000, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 6, 1);
    assert!(["x", "y", "H"].contains(&glyph(&tree, 0, 0).as_str()));
}

#[test]
fn stock_pose_formulas_are_available_to_the_hook() {
    let mut tree = Tree::new().unwrap();
    let mut moving = view("ab", raw::ARGAND_TEXT_VISIBLE);
    moving.options.effect.transform_all = true;
    let moved = Rc::new(Cell::new(false));
    let seen = moved.clone();
    moving.transform = Some(Box::new(move |sample, pose| {
        let motion = argand::TextMotion {
            travel: raw::ArgandPoint { x: 1., y: 0. },
            ..Default::default()
        };
        let stock = argand::pose_motion(sample, &motion)?;
        seen.set(true);
        pose.offset = stock.offset;
        let noise = argand::pose_noise(sample, raw::ArgandPoint { x: 0., y: 0. }, 100, false)?;
        assert_eq!(noise.offset.x, 0.);
        Ok(())
    }));
    tree.mount_text_effect_view(None, DISPLAY, moving).unwrap();
    tree.tick(0, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 6, 1);
    assert!(moved.get());
}

/// The effect and the rows of languages() in tests/consumer/text_path.c.
#[test]
fn letters_leave_their_place_and_come_home() {
    let red = raw::ArgandRgba {
        red: 255,
        green: 0,
        blue: 0,
        alpha: 255,
    };
    let hundred = raw::ArgandTextLeg {
        duration_us: 100,
        ..Default::default()
    };
    let legs = [
        TextLeg {
            options: hundred,
            glyphs: &["x"],
            colors: &[red],
            ..Default::default()
        },
        TextLeg {
            options: hundred,
            ..Default::default()
        },
    ];
    let mut path = TextPath {
        legs: &legs,
        ..Default::default()
    };
    path.options.start.offset.x = 4.;
    path.options.shown = true;
    let mut bar = TextExtra {
        glyphs: &["|"],
        ..Default::default()
    };
    bar.options.writes = true;
    bar.options.offset.x = 6.;
    let extras = [bar];
    let mut moving = view("ab", raw::ARGAND_TEXT_REVEAL);
    moving.options.effect.duration_us = 0;
    moving.options.preferred.columns = 8;
    moving.path = path;
    moving.sparks = TextSparks {
        options: raw::ArgandTextSparks {
            count: 1,
            every: 2,
            life_us: 100,
            speed: 0.001,
            ..Default::default()
        },
        glyphs: &["^"],
        ..Default::default()
    };
    moving.extras = &extras;
    let mut tree = Tree::new().unwrap();
    let node = tree.mount_text_effect_view(None, DISPLAY, moving).unwrap();
    for (at, cells) in [
        (50, ["", "", "", "", "x", "x", "", "|"]),
        (150, ["", "", "a", "b", "", "", "", "|"]),
        (250, ["^", "b", "", "", "", "", "", ""]),
        (300, ["a", "b", "", "", "", "", "", ""]),
    ] {
        tree.tick(at, raw::ARGAND_MOTION_FULL).unwrap();
        publish(&mut tree, 8, 1);
        row(&tree, 0, &cells);
    }
    assert_eq!(
        tree.next_update(),
        None,
        "the view rests once the last spark is out"
    );

    // An extra without a character, a leg that fades by more than all.
    let mut empty = view("ab", raw::ARGAND_TEXT_REVEAL);
    let characterless = [TextExtra::default()];
    empty.extras = &characterless;
    assert!(tree.set_text_effect_view(&node, empty).is_err());
    let faded = [TextLeg {
        options: raw::ArgandTextLeg {
            dim: 2.,
            ..Default::default()
        },
        ..Default::default()
    }];
    let mut wrong = view("ab", raw::ARGAND_TEXT_REVEAL);
    wrong.path.legs = &faded;
    assert!(tree.set_text_effect_view(&node, wrong).is_err());
}
