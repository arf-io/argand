//! The prompt over an editor with input effects, a caret style hook and
//! per-cluster ink, after `tests/consumer/prompt.c`.

mod common;

use argand::raw;
use argand::{
    BoxInsets, BoxLayout, DispatchPolicy, Editor, Input, PromptOptions, Rgba, Tint, Tree,
};
use common::*;
use std::cell::Cell;
use std::rc::Rc;

fn fixture(options: impl FnOnce(&mut PromptOptions<'_>)) -> (Tree, argand::Node, Editor) {
    let mut tree = Tree::new().unwrap();
    let editor = Editor::new("", raw::ARGAND_EDITOR_MULTILINE).unwrap();
    let root = tree
        .mount_panel(
            None,
            DISPLAY,
            argand::PanelOptions {
                fill: Rgba::opaque(17, 16, 24),
                ..Default::default()
            },
        )
        .unwrap();
    // The prompt sits at the bottom, two rows above the edge.
    let stack = tree
        .mount_box_layout(
            Some(&root),
            DISPLAY,
            &BoxLayout {
                kind: raw::ARGAND_BOX_LAYOUT_STACK,
                padding: BoxInsets {
                    bottom: 2,
                    ..Default::default()
                },
                vertical: raw::ARGAND_ALIGN_END,
                fallback: raw::ArgandBoxItem {
                    columns: raw::ArgandExtentRange {
                        min: 40,
                        max: 40,
                        bounded: true,
                    },
                    ..Default::default()
                },
                ..Default::default()
            },
        )
        .unwrap();
    let mut prompt = PromptOptions::new(editor.clone());
    prompt.options.insets = BoxInsets {
        left: 2,
        right: 1,
        ..Default::default()
    };
    prompt.options.text = Tint {
        color: Rgba::opaque(228, 218, 204),
        alpha: 1.,
    };
    options(&mut prompt);
    let node = tree
        .mount_prompt(Some(&stack), INTERACTIVE, prompt)
        .unwrap();
    tree.tick(0, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 40, 10);
    tree.set_focus(Some(&node)).unwrap();
    (tree, node, editor)
}

#[test]
fn input_effects_land_on_the_cells_where_the_glyphs_are_drawn() {
    let (mut tree, node, editor) = fixture(|prompt| {
        prompt.options.caret.shape = raw::ARGAND_CARET_HIDDEN;
        prompt.options.effects = raw::ArgandInputEffectOptions {
            enabled: true,
            intensity: 0.6,
            ..Default::default()
        };
    });
    tree.tick(5000, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 40, 10);
    tree.dispatch(5000, Input::Text("ab"), DispatchPolicy::default())
        .unwrap();
    tree.tick(9000, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 40, 10);
    tree.dispatch(9000, Input::Paste("cd\nef"), DispatchPolicy::default())
        .unwrap();
    assert_eq!(editor.text(), "abcd\nef");

    let records = tree.take_input_effects(&node).unwrap();
    assert_eq!(records.len(), 6, "the hard break is skipped");
    publish(&mut tree, 40, 10);
    for (i, record) in records.iter().enumerate() {
        assert_eq!(record.serial, i as u64 + 1);
        assert_eq!(record.intensity, 0.6);
        assert_eq!(
            record.kind,
            if i < 2 {
                raw::ARGAND_INPUT_TYPED
            } else {
                raw::ARGAND_INPUT_PASTED
            }
        );
        assert_eq!(record.at, if i < 2 { 5000 } else { 9000 });
        assert_eq!(record.cell.y, 7);
        assert_eq!(
            glyph(&tree, record.cell.x, record.cell.y),
            (record.text.utf8[0] as u8 as char).to_string()
        );
    }
    assert_eq!(
        (records[0].cell.x, records[5].cell.x),
        (2, 8),
        "the break keeps a blank column"
    );
    assert!(tree.take_input_effects(&node).unwrap().is_empty());
}

#[test]
fn a_draft_reports_only_the_changed_middle() {
    let (mut tree, node, editor) = fixture(|prompt| {
        prompt.options.effects = raw::ArgandInputEffectOptions {
            enabled: true,
            paste: raw::ARGAND_PASTE_OFF,
            ..Default::default()
        };
    });
    tree.dispatch(0, Input::Text("xyz0123456q"), DispatchPolicy::default())
        .unwrap();
    tree.take_input_effects(&node).unwrap();
    tree.draft_prompt(&node, "xyzA0123456q", 12).unwrap();
    let records = tree.take_input_effects(&node).unwrap();
    assert_eq!(records.len(), 1);
    assert_eq!(records[0].kind, raw::ARGAND_INPUT_DRAFTED);
    assert_eq!(records[0].text.utf8[0] as u8, b'A');
    assert_eq!(editor.text(), "xyzA0123456q");
    editor
        .move_caret(raw::ARGAND_TEXT_MOVE_DOCUMENT_START, false)
        .unwrap();
    editor.delete(false).unwrap();
    assert_eq!(editor.text(), "yzA0123456q");
}

#[test]
fn caret_style_and_cluster_ink_closures_shape_the_frame() {
    let styled = Rc::new(Cell::new(0));
    let inked = Rc::new(Cell::new(0));
    let (styled_in, inked_in) = (styled.clone(), inked.clone());
    let (mut tree, node, _editor) = fixture(move |prompt| {
        prompt.options.caret.shape = raw::ARGAND_CARET_GLYPH;
        prompt.options.caret.glyph = argand::Glyph::new("▌").unwrap();
        prompt.caret_style = Some(Box::new(move |state| {
            styled_in.set(styled_in.get() + 1);
            state.color = Rgba::opaque(1, 2, 3);
            Ok(())
        }));
        prompt.ink = Some(Box::new(move |cluster, _, mut color| {
            inked_in.set(inked_in.get() + 1);
            color.red = 10 * cluster as u8;
            Ok(color)
        }));
    });
    tree.dispatch(0, Input::Text("hey"), DispatchPolicy::default())
        .unwrap();
    publish(&mut tree, 40, 10);
    assert!(styled.get() > 0 && inked.get() >= 3);
    row(&tree, 7, &["", "", "h", "e", "y"]);
    assert!(style(&tree, 4, 7).foreground.red > style(&tree, 2, 7).foreground.red);
    assert_eq!(
        glyph(&tree, 5, 7),
        "▌",
        "the caret glyph sits after the text"
    );
    // Twelve labels, more than the eight the record once held, are taken.
    let editor = Editor::new("", raw::ARGAND_EDITOR_SINGLE_LINE).unwrap();
    let mut crowded = PromptOptions::new(editor);
    crowded.labels = vec![(raw::ArgandPromptLabel::default(), "x"); 12];
    assert!(tree.set_prompt(&node, crowded).is_ok());
}

#[test]
fn caret_frames_take_any_number_of_glyphs() {
    // Ten frames, more than the eight a pattern once held, one per 100 us.
    let (mut tree, _node, _editor) = fixture(|prompt| {
        prompt.options.caret.shape = raw::ARGAND_CARET_GLYPH;
        prompt.options.caret.blink_us = 0;
        prompt.caret_frames = argand::GlyphPattern::new("abcdefghij", 100).unwrap();
    });
    tree.dispatch(0, Input::Text("hey"), DispatchPolicy::default())
        .unwrap();
    tree.tick(950, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 40, 10);
    assert_eq!(glyph(&tree, 5, 7), "j", "the tenth frame at 950 us");
}

#[test]
fn the_stock_key_map_binds_editing_keys_and_without_it_no_key_commands_run() {
    let keys = argand::stock_editor_keys();
    assert!(!std::ptr::eq(keys, std::ptr::null()));
    let backspace = Input::Key {
        key: raw::ArgandKeyInput {
            key: raw::ARGAND_KEY_BACKSPACE,
            modifiers: 0,
            state: raw::ARGAND_KEY_PRESS,
            place: 0,
        },
        text: "",
    };
    for (stock, expected) in [(true, "a"), (false, "ab")] {
        let (mut tree, _node, editor) = fixture(|prompt| prompt.stock_keys = stock);
        tree.dispatch(0, Input::Text("ab"), DispatchPolicy::default())
            .unwrap();
        tree.dispatch(1, backspace_of(&backspace), DispatchPolicy::default())
            .unwrap();
        assert_eq!(editor.text(), expected, "stock keys: {stock}");
    }
}

fn backspace_of<'a>(input: &Input<'a>) -> Input<'a> {
    match input {
        Input::Key { key, text } => Input::Key { key: *key, text },
        _ => unreachable!(),
    }
}

#[test]
fn a_lone_combining_mark_is_a_glyph_and_a_scalar_prompt_stores_it_bare_on_request() {
    let mark = argand::Glyph::new("\u{301}").unwrap();
    assert_eq!(mark.length, 2);
    assert!(mark.is_valid());
    let mut tree = Tree::new().unwrap();
    tree.mount_cursor(
        None,
        DISPLAY,
        argand::CursorOptions {
            style: INK,
            visible: true,
            glyph: mark,
            ..Default::default()
        },
    )
    .unwrap();
    publish(&mut tree, 3, 1);
    assert_eq!(glyph(&tree, 0, 0), "\u{301}");

    for bare in [false, true] {
        let editor = Editor::new("e\u{301}", raw::ARGAND_EDITOR_MULTILINE).unwrap();
        let mut tree = Tree::new().unwrap();
        let mut options = PromptOptions::new(editor).bare_marks(bare);
        options.options.unit = raw::ARGAND_PROMPT_SCALAR;
        tree.mount_prompt(None, DISPLAY, options).unwrap();
        publish(&mut tree, 6, 1);
        let found = (0..6)
            .map(|x| glyph(&tree, x, 0))
            .filter(|g| g == if bare { "\u{301}" } else { "\u{25cc}\u{301}" })
            .count();
        assert_eq!(found, 1, "bare marks: {bare}");
    }
}
