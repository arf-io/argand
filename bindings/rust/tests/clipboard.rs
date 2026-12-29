//! Copying and links, after `tests/consumer/clipboard.c` and
//! `tests/consumer/links.c`.

mod common;

use argand::{
    clipboard_key, copy_to_terminal, raw, Component, Constraints, DispatchPolicy, Editor, Event,
    Input, LinkRun, Measure, NativeError, OffscreenFrame, Paint, Point, PromptOptions, Scene,
    SceneOptions, Size, Surface, TableColumn, TableOptions, Tree,
};
use common::*;
use std::io;

const ONE: &str = "https://example.org/one";
const TWO: &str = "https://example.org/two";
const LINKED: raw::ArgandRgba = raw::ArgandRgba {
    red: 90,
    green: 160,
    blue: 255,
    alpha: 255,
};
const ASKED: DispatchPolicy<'static> = DispatchPolicy {
    reserved: &[],
    traverse_focus: false,
    clipboard: true,
};

fn control(key: char) -> Input<'static> {
    Input::Key {
        key: key_input(key, raw::ARGAND_MOD_CONTROL, raw::ARGAND_KEY_PRESS),
        text: "",
    }
}

fn key_input(key: char, modifiers: u32, state: raw::ArgandKeyState) -> raw::ArgandKeyInput {
    raw::ArgandKeyInput {
        key: key.into(),
        modifiers,
        state,
        place: 0,
    }
}

fn run(x: i32, y: i32, columns: u32, address: &str) -> LinkRun<'_> {
    LinkRun {
        at: Point { x, y },
        columns,
        address,
    }
}

/// Two linked letters. It answers a copy with a word of its own.
struct Badge;

impl Component for Badge {
    fn measure(&self, _: &mut Measure<'_>, _: Constraints) -> Result<Size, NativeError> {
        Ok(Size {
            columns: 4,
            rows: 1,
        })
    }

    fn paint(&self, context: &mut Paint<'_>, _: Size) -> Result<(), NativeError> {
        context.link(ONE)?;
        context.glyph(Point { x: 0, y: 0 }, "a", 1, INK)?;
        context.glyph(Point { x: 1, y: 0 }, "b", 1, INK)?;
        context.link("")?;
        context.glyph(Point { x: 2, y: 0 }, "c", 1, INK)
    }

    fn event(
        &mut self,
        event: &mut Event<'_>,
        reply: &mut raw::ArgandEventReply,
    ) -> Result<(), NativeError> {
        if event.kind() == raw::ARGAND_EVENT_COPY {
            event.copy("badge ✓")?;
            reply.consume = true;
        }
        Ok(())
    }
}

#[test]
fn a_key_asks_for_one_of_four_things() {
    let control = |key| key_input(key, raw::ARGAND_MOD_CONTROL, raw::ARGAND_KEY_PRESS);
    assert_eq!(clipboard_key(&control('c')), Some(raw::ARGAND_EVENT_COPY));
    assert_eq!(clipboard_key(&control('x')), Some(raw::ARGAND_EVENT_CUT));
    assert_eq!(clipboard_key(&control('v')), Some(raw::ARGAND_EVENT_PASTE));
    assert_eq!(
        clipboard_key(&control('a')),
        Some(raw::ARGAND_EVENT_SELECT_ALL)
    );
    let plain = key_input('c', 0, raw::ARGAND_KEY_PRESS);
    let released = key_input('c', raw::ARGAND_MOD_CONTROL, raw::ARGAND_KEY_RELEASE);
    assert_eq!(
        (clipboard_key(&plain), clipboard_key(&released)),
        (None, None)
    );
}

#[test]
fn an_editor_in_a_tree_copies_cuts_and_takes_text() {
    let mut tree = Tree::new().unwrap();
    let editor = Editor::new("draft ☾", raw::ARGAND_EDITOR_MULTILINE).unwrap();
    let prompt = tree
        .mount_prompt(None, INTERACTIVE, PromptOptions::new(editor.clone()))
        .unwrap();
    publish(&mut tree, 20, 3);
    assert!(!tree.takes_text().unwrap());
    tree.set_focus(Some(&prompt)).unwrap();
    assert!(tree.takes_text().unwrap());
    // Nothing is a clipboard key until the program asks for it.
    let stock = DispatchPolicy::default;
    tree.dispatch(1, Input::SelectAll, stock()).unwrap();
    assert!(!tree.dispatch(2, control('c'), stock()).unwrap().copied);
    assert_eq!(tree.copied(), "");
    assert!(tree.dispatch(3, control('a'), ASKED).unwrap().consumed);
    assert!(tree.dispatch(4, control('c'), ASKED).unwrap().copied);
    assert_eq!(tree.copied(), "draft ☾");
    editor.set_private(true).unwrap();
    assert!(editor.private());
    assert!(!tree.dispatch(5, Input::Cut, ASKED).unwrap().copied);
    editor.set_private(false).unwrap();
    assert!(tree.dispatch(6, Input::Cut, ASKED).unwrap().copied);
    tree.dispatch(7, Input::Paste("a\x1b[Ab"), ASKED).unwrap();
    assert_eq!(editor.text(), "a[Ab");
    tree.copy("a button's").unwrap();
    assert!(tree.dispatch(8, Input::Text("!"), ASKED).unwrap().copied);
    assert_eq!(tree.copied(), "a button's");
}

#[test]
fn a_component_links_what_it_draws_and_answers_a_copy() {
    let mut tree = Tree::new().unwrap();
    let node = tree.mount(None, INTERACTIVE, Badge).unwrap();
    publish(&mut tree, 4, 1);
    assert_eq!(tree.frame().unwrap().links(), [run(0, 0, 2, ONE)]);
    tree.set_focus(Some(&node)).unwrap();
    let report = tree
        .dispatch(1, Input::Copy, DispatchPolicy::default())
        .unwrap();
    assert!(report.copied && report.consumed);
    assert_eq!(tree.copied(), "badge ✓");
}

#[test]
fn a_scene_links_its_labels_and_copies() {
    let size = Size {
        columns: 20,
        rows: 4,
    };
    let mut scene = Scene::new(SceneOptions::default()).unwrap();
    scene.register_stock().unwrap();
    scene
        .command(&format!(
            r##"[{{"op":"box","kind":"column","id":"root"}},
            {{"op":"label","id":"l","parent":"root","text":"docs","foreground":"#ffffff","link":"{ONE}"}},
            {{"op":"prompt","id":"p","parent":"root","text":"inner","focusable":true}}]"##
        ))
        .unwrap();
    assert_eq!(scene.render(size).unwrap().links(), [run(0, 0, 4, ONE)]);
    scene.command(r#"{"op":"focus","id":"p"}"#).unwrap();
    scene.render(size).unwrap();
    assert!(scene.dispatch(1, control('a'), ASKED).unwrap().consumed);
    let report = scene
        .dispatch(2, Input::Copy, DispatchPolicy::default())
        .unwrap();
    assert!(report.copied);
    assert_eq!(scene.copied(), "inner");
}

struct Broken;

impl io::Write for Broken {
    fn write(&mut self, _: &[u8]) -> io::Result<usize> {
        Err(io::Error::other("gone"))
    }
    fn flush(&mut self) -> io::Result<()> {
        Ok(())
    }
}

#[test]
fn a_terminal_gets_the_text_or_a_reason() {
    let mut out = Vec::new();
    assert_eq!(
        copy_to_terminal(&mut out, "hié", 0).unwrap(),
        raw::ARGAND_COPY_SENT
    );
    assert_eq!(out, b"\x1b]52;c;aGnDqQ==\x07");
    out.clear();
    assert_eq!(
        copy_to_terminal(&mut out, "", 0).unwrap(),
        raw::ARGAND_COPY_NONE
    );
    assert_eq!(
        copy_to_terminal(&mut out, "xxxxxxxxxxxxx", 12).unwrap(),
        raw::ARGAND_COPY_TOO_LONG
    );
    assert!(out.is_empty());
    assert_eq!(
        copy_to_terminal(&mut Broken, "x", 0)
            .unwrap_err()
            .to_string(),
        "gone"
    );
}

#[test]
fn labels_and_table_cells_lead_somewhere() {
    let mut tree = Tree::new().unwrap();
    let style = raw::ArgandLabelStyle {
        width: raw::ArgandWidthPolicy {
            ambiguous: raw::ARGAND_WIDTH_ONE,
            emoji: raw::ARGAND_WIDTH_TWO,
        },
        tab_stop: 4,
        color: INK,
        ..Default::default()
    };
    let label = tree
        .mount_link(None, DISPLAY, "水 docs", style, ONE)
        .unwrap();
    publish(&mut tree, 12, 1);
    let frame = tree.frame().unwrap();
    assert_eq!(frame.links(), [run(0, 0, 7, ONE)]);
    assert_eq!(frame.cell(Point { x: 1, y: 0 }).unwrap().link, ONE);
    assert_eq!(frame.cell(Point { x: 8, y: 0 }).unwrap().link, "");
    for address in ["two words", "https://example.org/é", "a\x1bb"] {
        assert!(tree.set_link(&label, "docs", style, address).is_err());
    }
    tree.set_label(&label, "docs", style).unwrap();
    publish(&mut tree, 12, 1);
    assert!(tree.frame().unwrap().links().is_empty());

    let columns = ["Name", "Page"].map(|title| TableColumn {
        title,
        width: 5,
        ..Default::default()
    });
    let mut table = TableOptions {
        columns: &columns,
        rows: &[&["ant", "one"], &["bee", "two"]],
        links: &[&["", ONE], &["", TWO]],
        link_foreground: LINKED,
        ..Default::default()
    };
    let mut tree = Tree::new().unwrap();
    let node = tree.mount_table(None, DISPLAY, &table).unwrap();
    publish(&mut tree, 12, 3);
    let frame = tree.frame().unwrap();
    let ink = |x| frame.cell(Point { x, y: 2 }).unwrap().style.foreground;
    assert!(ink(0) != LINKED && ink(frame.links()[1].at.x) == LINKED);
    let found: Vec<_> = frame
        .links()
        .iter()
        .map(|run| (run.at.y, run.address.to_owned()))
        .collect();
    assert_eq!(found, [(1, ONE.to_owned()), (2, TWO.to_owned())]);
    table.links = &[&[ONE]];
    assert!(tree.configure_table(&node, &table).is_err());
}

#[test]
fn a_frame_and_a_surface_link_what_they_write() {
    let mut frame = OffscreenFrame::new(Size {
        columns: 6,
        rows: 1,
    })
    .unwrap();
    let at = |x| Point { x, y: 0 };
    frame.view().link(ONE).unwrap();
    frame.view().set_glyph(at(0), "a", 1, INK, 0).unwrap();
    {
        let view = Surface::root(&mut frame).unwrap();
        view.link(TWO).unwrap();
        view.glyph(at(1), "b", 1, INK, 0).unwrap();
        view.link("").unwrap();
        view.glyph(at(2), "c", 1, INK, 0).unwrap();
        assert!(view.link("no spaces").is_err());
    }
    assert_eq!(
        frame.view().frame().links(),
        [run(0, 0, 1, ONE), run(1, 0, 1, TWO)]
    );
}
