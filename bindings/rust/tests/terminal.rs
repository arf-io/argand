//! A terminal without a program, after `tests/consumer/terminal.c`.

mod common;

use argand::{
    raw, CellStyle, DispatchPolicy, Input, Point, Rgba, Size, Terminal, TerminalColorScheme,
    TerminalOptions, TerminalRange, TerminalViewOptions, Tree,
};
use common::*;

const RED: Rgba = Rgba::opaque(200, 0, 0);
const BLACK: Rgba = Rgba::opaque(0, 0, 0);

fn key(key: u32, modifiers: u32) -> Input<'static> {
    let state = raw::ARGAND_KEY_PRESS;
    Input::Key {
        key: raw::ArgandKeyInput {
            key,
            modifiers,
            state,
            ..Default::default()
        },
        text: "",
    }
}

fn sized(columns: u32, rows: u32) -> TerminalOptions<'static> {
    TerminalOptions {
        size: Some(Size { columns, rows }),
        ..Default::default()
    }
}

#[test]
fn it_needs_no_tree() {
    let terminal = Terminal::new(&TerminalOptions {
        colors: TerminalColorScheme {
            palette: &[BLACK, RED],
            ..Default::default()
        },
        ..sized(10, 2)
    })
    .unwrap();
    // A character cut in two, in a color of the palette.
    terminal
        .write(b"\x1b]2;kettle\x07\x1b[31m\xc3")
        .and_then(|()| terminal.write(b"\xa9\x1b[0mtea\x07\x1b[6n"))
        .unwrap();
    let info = terminal.info();
    assert_eq!((info.title.as_str(), info.bells), ("kettle", 1));
    assert_eq!(
        (info.cursor, info.cursor_visible),
        (Point { x: 4, y: 0 }, true)
    );
    let cell = terminal.cell(info.top, 0).unwrap();
    assert_eq!((cell.glyph.as_str(), cell.columns), ("\u{e9}", 1));
    assert_eq!(cell.style.foreground, RED);
    let line = terminal.line(info.top).unwrap();
    assert_eq!((line.columns, line.wraps), (4, false));

    // Its answer waits, and what is typed after it.
    assert!(terminal.event(key(raw::ARGAND_KEY_UP, 0)).unwrap());
    assert_eq!(terminal.output(), b"\x1b[1;5R\x1b[A");
    terminal.sent(6).unwrap();
    assert_eq!(terminal.output(), b"\x1b[A");
    assert!(!terminal.focus(true).unwrap());
    terminal.write(b"\x1b[?1004h").unwrap();
    assert!(terminal.focus(false).unwrap());
    assert_eq!(terminal.output(), b"\x1b[A\x1b[O");

    terminal
        .resize(Size {
            columns: 3,
            rows: 2,
        })
        .unwrap();
    let info = terminal.info();
    let all = TerminalRange {
        first_line: info.first,
        last_line: info.top + 1,
        last_column: 3,
        ..Default::default()
    };
    assert_eq!(terminal.text(all).unwrap(), "\u{e9}tea");
    let nothing = TerminalRange {
        last_line: info.first,
        last_column: 0,
        ..all
    };
    assert_eq!(terminal.text(nothing).unwrap(), "");

    let blue = Rgba::opaque(1, 2, 3);
    let colors = TerminalColorScheme {
        foreground: blue,
        ..Default::default()
    };
    terminal.set_colors(&colors).unwrap();
    terminal.reset().unwrap();
    terminal.write(b"a").unwrap();
    let info = terminal.info();
    assert_eq!(info.title, "");
    let cell = terminal.cell(info.top, 0).unwrap();
    assert_eq!(cell.style.foreground, blue);
}

#[test]
fn what_is_refused_changes_nothing() {
    assert!(Terminal::new(&sized(5000, 1)).is_err());
    let terminal = Terminal::new(&TerminalOptions {
        scrollback: Some(0),
        ..sized(4, 2)
    })
    .unwrap();
    terminal.write(b"1\r\n2\r\n3").unwrap();
    let info = terminal.info();
    assert_eq!((info.first, info.top), (1, 1));
    assert!(terminal.cell(info.top, 4).is_err());
    assert!(terminal.line(0).is_err());
    assert!(terminal.sent(1).is_err());
    let flat = Size {
        columns: 3,
        rows: 0,
    };
    assert!(terminal.resize(flat).is_err());
    assert_eq!(terminal.info(), info);
}

#[test]
fn a_view_takes_the_keys_and_scrolls() {
    let terminal = Terminal::new(&TerminalOptions {
        colors: TerminalColorScheme {
            background: BLACK,
            ..Default::default()
        },
        ..Default::default()
    })
    .unwrap();
    let mut tree = Tree::new().unwrap();
    let mut options = TerminalViewOptions::new(&terminal);
    let node = tree.mount_terminal(None, INTERACTIVE, &options).unwrap();
    publish(&mut tree, 12, 3);
    let first = terminal.info().top;
    terminal.write(b"1\r\n2\r\n3\r\nfour words").unwrap();
    let size = Size {
        columns: 12,
        rows: 3,
    };
    assert_eq!((terminal.info().size, terminal.info().top), (size, first + 1));
    publish(&mut tree, 12, 3);
    row(&tree, 2, &["f", "o", "u", "r"]);

    tree.set_focus(Some(&node)).unwrap();
    press(&mut tree, raw::ARGAND_KEY_ENTER);
    let intent = tree.peek_event_intent().unwrap();
    let event = intent.terminal_event().unwrap();
    assert_eq!((event.kind, event.count), (raw::ARGAND_TERMINAL_VIEW_OUTPUT, 1));
    assert!(intent.lanes_event().is_err());
    tree.pop_intent();
    let back = key(raw::ARGAND_KEY_PAGE_UP, raw::ARGAND_MOD_SHIFT as u32);
    tree.dispatch(0, back, DispatchPolicy::default()).unwrap();
    let event = tree.peek_event_intent().unwrap().terminal_event().unwrap();
    assert_eq!(
        (event.kind, event.line),
        (raw::ARGAND_TERMINAL_VIEW_SCROLLED, first)
    );
    tree.pop_intent();

    tree.scroll_terminal(&node, None).unwrap();
    let chosen = TerminalRange {
        first_line: first + 3,
        last_line: first + 3,
        last_column: 4,
        ..Default::default()
    };
    tree.select_terminal(&node, Some(chosen)).unwrap();
    let shown = tree.terminal_shown(&node).unwrap();
    assert_eq!((shown.size, shown.line), (size, first + 1));
    assert_eq!((shown.follows, shown.selection), (true, Some(chosen)));
    options.fixed = true;
    options.selected = CellStyle {
        foreground: RED,
        background: BLACK,
    };
    tree.configure_terminal(&node, &options).unwrap();
    assert_eq!(tree.terminal_shown(&node).unwrap(), shown);
    let nowhere = TerminalRange {
        first_line: 90,
        last_line: 90,
        ..chosen
    };
    assert!(tree.select_terminal(&node, Some(nowhere)).is_err());
    tree.select_terminal(&node, None).unwrap();
    assert_eq!(tree.terminal_shown(&node).unwrap().selection, None);

    drop(terminal);
    publish(&mut tree, 12, 3);
    row(&tree, 2, &["", "", "", ""]);
}
