//! Code in color and Markdown that arrives, after tests/consumer/code.c and markdown.c.

mod common;

use argand::{
    raw, CodeLanguage, CodeOptions, CodeStyle, MarkdownOptions, MarkdownStyle, MountOptions, Tree,
};

fn ink(letter: char) -> raw::ArgandRgba {
    raw::ArgandRgba {
        red: letter as u8,
        green: 0,
        blue: 0,
        alpha: 255,
    }
}

/// The rows of a frame without the spaces behind them, and for each cell its
/// foreground's red as a letter.
fn rows(tree: &mut Tree, columns: u32, rows: u32) -> (String, String) {
    tree.publish(raw::ArgandCellSize { columns, rows }).unwrap();
    let frame = tree.frame().unwrap();
    let (mut seen, mut inks) = (String::new(), String::new());
    for y in 0..rows as i32 {
        let (mut row, mut ink) = (String::new(), String::new());
        for x in 0..columns as i32 {
            let cell = frame.cell(raw::ArgandCellPoint { x, y }).unwrap();
            let glyph = cell.glyph;
            if glyph.trim().is_empty() {
                row.push(' ');
                ink.push(' ');
            } else {
                row.push_str(glyph);
                ink.push(cell.style.foreground.red as char);
            }
        }
        seen += row.trim_end();
        inks += ink.trim_end();
        seen.push('/');
        inks.push('/');
    }
    (
        seen.trim_end_matches('/').to_owned(),
        inks.trim_end_matches('/').to_owned(),
    )
}

fn pair(seen: &str, inks: &str) -> (String, String) {
    (seen.to_owned(), inks.to_owned())
}

const STILL: MountOptions = MountOptions {
    enabled: true,
    focusable: false,
    hit_testable: false,
};

#[test]
fn code_has_its_colors() {
    let mut tree = Tree::new().unwrap();
    let style = CodeStyle {
        plain: ink('.'),
        comment: ink('c'),
        keyword: ink('k'),
        kind: ink('t'),
        number: ink('0'),
        function: ink('f'),
        numbers: ink('N'),
        ..Default::default()
    };
    let mut options = CodeOptions {
        text: "int a; // b\n\tf(7)",
        language: "C",
        style: Some(&style),
        numbers: true,
        first_number: 9,
        tab_stop: 2,
        ..Default::default()
    };
    let node = tree.mount_code(None, STILL, &options).unwrap();
    assert_eq!(
        rows(&mut tree, 20, 3),
        pair(" 9  int a; // b/10    f(7)", " N  ttt .. cc c/NN    f.0.")
    );
    let own = [CodeLanguage {
        names: "pond",
        keywords: "a",
        ..Default::default()
    }];
    options.languages = &own;
    options.language = "pond";
    options.numbers = false;
    tree.configure_code(&node, &options).unwrap();
    assert_eq!(rows(&mut tree, 20, 1).1, "... k. .. .");
    options.language = "klingon";
    assert!(tree.configure_code(&node, &options).is_err());
}

#[test]
fn markdown_arrives() {
    let mut tree = Tree::new().unwrap();
    let mut style = MarkdownStyle {
        text: ink('.'),
        marks: ink('m'),
        strong: ink('S'),
        emphasis: ink('E'),
        link: ink('L'),
        code: ink('C'),
        ..Default::default()
    };
    style.heading[0] = ink('1');
    let options = MarkdownOptions {
        text: "# A\n- *b* **c",
        open: true,
        style: Some(&style),
        ascii: true,
        ..Default::default()
    };
    let node = tree.mount_markdown(None, STILL, &options).unwrap();
    assert_eq!(
        rows(&mut tree, 12, 6),
        pair("A/============//- b c", "1/mmmmmmmmmmmm//m E S")
    );
    // The two bytes of one letter come one after the other.
    tree.append_markdown(&node, b"\xc3", true).unwrap();
    tree.append_markdown(&node, b"\xa9** [d](e)", false)
        .unwrap();
    assert_eq!(
        rows(&mut tree, 12, 6),
        pair("A/============//- b c\u{e9} d", "1/mmmmmmmmmmmm//m E SS L")
    );
    let view = tree.markdown(&node).unwrap();
    assert_eq!((view.bytes, view.blocks, view.open), (24, 2, false));
    assert!(tree.append_markdown(&node, b"\xff", true).is_err());
    tree.set_markdown(&node, "`x`", false).unwrap();
    assert_eq!(rows(&mut tree, 12, 2), pair("x", "C"));
    let table = MarkdownOptions {
        text: "a|b\n-|-\n",
        open: false,
        ..options
    };
    tree.configure_markdown(&node, &table).unwrap();
    assert_eq!(rows(&mut tree, 12, 3).0, "a | b/--+--");
}
