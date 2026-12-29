//! Differences and their view, after `tests/consumer/diff.c` and `diff_view.c`.

mod common;

use argand::{
    diff_style, raw, Diff, DiffOptions, DiffState, DiffViewOptions, Rgba, RowCell, RowSource,
    RowSourceOptions, Tree,
};
use common::*;

const PATCH: &str = "--- a/x.txt\n+++ b/x.txt\n@@ -1,2 +1,2 @@ top\n-one\n+two\n same\n";

fn texts() -> (String, String) {
    let before: String = (1..=20).map(|line| format!("line {line}\n")).collect();
    let after = before.replace("line 3\n", "line 3 n\u{f6}w\n");
    (before, after)
}

#[test]
fn two_texts() {
    let (before, after) = texts();
    let diff = Diff::new(&before, &after, DiffOptions::default()).unwrap();
    let info = diff.info();
    assert_eq!((info.removed, info.added, info.files), (1, 1, 0));
    let gone = (0..info.lines)
        .map(|index| diff.line(index).unwrap())
        .find(|line| line.kind == raw::ARGAND_DIFF_REMOVED)
        .unwrap();
    let became = diff.line(gone.other.unwrap()).unwrap();
    assert_eq!((gone.text, gone.before, gone.after), (&b"line 3"[..], Some(3), None));
    assert_eq!(became.text, "line 3 n\u{f6}w".as_bytes());
    let marked: Vec<u8> = became
        .marks
        .iter()
        .flat_map(|mark| became.text[mark.clone()].to_vec())
        .collect();
    assert!(String::from_utf8(marked).unwrap().contains("n\u{f6}w"));
    let last = diff.section(info.sections - 1).unwrap();
    assert_eq!((last.kind, last.title), (raw::ARGAND_DIFF_UNCHANGED, &b""[..]));
    assert_eq!(diff.apply(0, &before).unwrap(), after.as_bytes());

    assert!(diff.apply(0, "something else\n").is_err());
    assert!(diff.line(999).is_err());
    assert!(diff.section(999).is_err());
    let small = DiffOptions {
        max_bytes: 4,
        ..Default::default()
    };
    assert!(Diff::new(&before, &after, small).is_err());

    let bytes = Diff::new(b"\xff\n", b"\xfe\n", DiffOptions::default()).unwrap();
    assert_eq!(bytes.line(0).unwrap().text, b"\xff");
    assert_eq!(bytes.apply(0, b"\xff\n").unwrap(), b"\xfe\n");
    let empty = Diff::new("", "", DiffOptions::default()).unwrap();
    assert_eq!((empty.info().lines, empty.apply(0, "").unwrap()), (0, vec![]));
}

#[test]
fn a_patch() {
    let diff = Diff::from_patch(PATCH, DiffOptions::default()).unwrap();
    let titles = [0, 1].map(|index| diff.section(index).unwrap().title);
    assert_eq!(titles, [&b"x.txt"[..], b"top"]);
    assert_eq!(diff.apply(0, "one\nsame\n").unwrap(), b"two\nsame\n");
    assert!(Diff::from_patch("no patch", DiffOptions::default()).is_err());
}

#[test]
fn the_view() {
    let (before, after) = texts();
    let mut colors = diff_style();
    colors.added.background = Rgba::opaque(1, 2, 3);
    let options = || DiffViewOptions {
        before: before.as_str().into(),
        after: after.as_str().into(),
        style: Some(&colors),
        ..Default::default()
    };
    let mut tree = Tree::new().unwrap();
    let node = tree.mount_diff(None, INTERACTIVE, &options()).unwrap();
    publish(&mut tree, 40, 12);
    let first = tree.diff(&node).unwrap();
    assert_eq!((first.state, first.side_by_side), (DiffState::default(), false));
    assert_eq!(first.info.added, 1);
    assert_eq!(style(&tree, 39, 3).background, colors.added.background);
    let folded = first.info.sections - 1;
    assert!(tree.diff_folded(&node, folded).unwrap());
    tree.fold_diff(&node, Some(folded), false).unwrap();
    assert!(!tree.diff_folded(&node, folded).unwrap());
    assert!(tree.diff(&node).unwrap().rows > first.rows);
    tree.fold_diff(&node, None, true).unwrap();
    assert!(tree.diff_folded(&node, folded).unwrap());

    publish(&mut tree, 40, 12);
    tree.set_focus(Some(&node)).unwrap();
    press(&mut tree, raw::ARGAND_KEY_DOWN);
    let intent = tree.peek_event_intent().unwrap();
    let event = intent.diff_event().unwrap();
    assert_eq!((event.kind, event.section), (raw::ARGAND_DIFF_SELECTED, 0));
    assert!(intent.lanes_event().is_err());

    let added = (0..first.info.lines)
        .find(|&line| tree.diff_line(&node, line).unwrap().kind == raw::ARGAND_DIFF_ADDED);
    let line = DiffState {
        line: added,
        ..Default::default()
    };
    tree.set_diff(&node, line).unwrap();
    let beside = DiffViewOptions {
        layout: raw::ARGAND_DIFF_SIDE_BY_SIDE,
        ..options()
    };
    tree.configure_diff(&node, &beside).unwrap();
    publish(&mut tree, 80, 12);
    let shown = tree.diff(&node).unwrap();
    assert!(shown.side_by_side);
    assert_eq!((shown.state.line, shown.state.section), (added, Some(0)));
    assert_eq!(tree.diff_section(&node, 0).unwrap().added, 1);

    // Refused, and nothing is changed.
    let nothing = DiffViewOptions {
        patch: b"no patch",
        ..Default::default()
    };
    let both = DiffViewOptions {
        patch: PATCH.as_bytes(),
        ..options()
    };
    assert!(tree.configure_diff(&node, &nothing).is_err());
    assert!(tree.configure_diff(&node, &both).is_err());
    let nowhere = DiffState {
        line: Some(9999),
        ..Default::default()
    };
    assert!(tree.set_diff(&node, nowhere).is_err());
    assert!(tree.fold_diff(&node, Some(99), true).is_err());
    assert!(tree.diff_section(&node, 99).is_err());
    let after = tree.diff(&node).unwrap();
    assert_eq!((after.state, after.rows), (shown.state, shown.rows));
}

#[test]
fn texts_out_of_rows() {
    let row = |text| {
        [RowCell {
            text,
            ..Default::default()
        }]
    };
    let source = RowSource::new(RowSourceOptions {
        columns: 1,
        ..Default::default()
    })
    .unwrap();
    source.write(0, &[&row("one"), &row("two")]).unwrap();
    let options = DiffViewOptions {
        before: "one\ntwo\n".into(),
        after: (&source).into(),
        ..Default::default()
    };
    let mut tree = Tree::new().unwrap();
    let node = tree.mount_diff(None, DISPLAY, &options).unwrap();
    publish(&mut tree, 40, 5);
    assert_eq!(tree.diff(&node).unwrap().info.added, 0);
    source.write(1, &[&row("three")]).unwrap();
    tree.tick(1, raw::ARGAND_MOTION_FULL).unwrap();
    let info = tree.diff(&node).unwrap().info;
    assert_eq!((info.removed, info.added), (1, 1));
}
