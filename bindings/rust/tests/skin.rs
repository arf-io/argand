//! Glyph skins and the stock widgets that wear them, after the C consumer
//! test `tests/consumer/skin.c`.

mod common;

use argand::raw;
use argand::{
    BorderGlyphs, BoxLayout, ChoiceEntry, ChoiceOptions, ControlMarks, ControlStyle, CursorOptions,
    Glyph, GlyphPattern, GlyphRamp, Mark, PanelOptions, Point, ProgressOptions, RuleOptions,
    ScrollBarOptions, Tree, WaitOptions,
};
use common::*;

const COLUMN: BoxLayout = BoxLayout {
    kind: raw::ARGAND_BOX_LAYOUT_COLUMN,
    padding: raw::ArgandBoxInsets {
        left: 0,
        top: 0,
        right: 0,
        bottom: 0,
    },
    gap: 0,
    horizontal: raw::ARGAND_ALIGN_START,
    vertical: raw::ARGAND_ALIGN_START,
    fallback: raw::ArgandBoxItem {
        columns: raw::ArgandExtentRange {
            min: 0,
            max: 0,
            bounded: false,
        },
        rows: raw::ArgandExtentRange {
            min: 0,
            max: 0,
            bounded: false,
        },
        grow_columns: true,
        grow_rows: false,
    },
    items: &[],
    offset: Point { x: 0, y: 0 },
};

#[test]
fn glyph_ramp_pattern_and_border_values() {
    assert_eq!(Glyph::new("█").unwrap().as_str(), "█");
    assert_eq!(Glyph::new("#").unwrap().length, 1);
    assert_eq!(Glyph::from_char('█').unwrap().length, 3);
    assert!(Glyph::new("").unwrap().is_empty());
    assert!(Glyph::new("ab").is_none(), "two clusters");
    assert!(Glyph::new("漢").is_none(), "two columns");
    assert!(Glyph::EMPTY.is_valid());
    let mut broken = Glyph::new("│").unwrap();
    assert!(broken.is_valid());
    broken.length = 2;
    assert!(!broken.is_valid());

    assert_eq!(GlyphRamp::kind(raw::ARGAND_RAMP_EIGHTHS_RIGHT).count(), 9);
    assert_eq!(GlyphRamp::kind(raw::ARGAND_RAMP_BRAILLE_RIGHT).count(), 3);
    assert_eq!(GlyphRamp::kind(raw::ARGAND_RAMP_ASCII).count(), 2);
    assert_eq!(GlyphRamp::kind(99).count(), 0);
    let ramp = GlyphRamp::new(&["·", "◆"]).unwrap();
    assert_eq!(ramp.steps().collect::<Vec<_>>(), ["·", "◆"]);
    assert!(GlyphRamp::new(&["·"]).is_none());
    assert!(GlyphRamp::new(&["·", "ab"]).is_none());
    // Any number of steps, more than the nine a ramp once held.
    let seventeen: Vec<String> = ('a'..='q').map(String::from).collect();
    let seventeen: Vec<&str> = seventeen.iter().map(String::as_str).collect();
    assert_eq!(GlyphRamp::new(&seventeen).unwrap().count(), 17);

    let pattern = GlyphPattern::new("─·_‾-━", 150_000).unwrap();
    assert_eq!(pattern.count(), 6);
    assert_eq!(pattern.step_us, 150_000);
    assert_eq!(pattern.glyphs().last(), Some("━"));
    // Any number of glyphs, more than the eight a pattern once held.
    assert_eq!(GlyphPattern::new("123456789", 0).unwrap().count(), 9);
    assert!(GlyphPattern::new("a漢", 0).is_none());
    assert!(GlyphPattern::new("", 0).is_none());

    assert_eq!(
        BorderGlyphs::style(raw::ARGAND_BORDER_ROUNDED)
            .top_left
            .as_str(),
        "╭"
    );
    assert!(BorderGlyphs::style(99).horizontal.is_empty());
}

#[test]
fn progress_ramps_ascii_reversed_and_vertical() {
    let mut tree = Tree::new().unwrap();
    let mut options = ProgressOptions {
        value: 21,
        maximum: 64,
        filled: INK,
        remaining: DIM,
        ..Default::default()
    };
    let node = tree.mount_progress(None, DISPLAY, &options).unwrap();
    publish(&mut tree, 8, 1);
    // 21 of 64 over eight cells is two full cells and five eighths.
    row(&tree, 0, &["█", "█", "▋", " ", " ", " ", " ", " "]);
    assert_eq!(style(&tree, 2, 0).foreground, INK.foreground);
    assert_eq!(style(&tree, 2, 0).background, DIM.background);

    options.ramp = GlyphRamp::kind(raw::ARGAND_RAMP_BRAILLE_RIGHT);
    options.value = 20;
    tree.set_progress(&node, &options).unwrap();
    publish(&mut tree, 8, 1);
    row(&tree, 0, &["⣿", "⣿", "⡇", " ", " ", " ", " ", " "]);

    options.ramp = GlyphRamp::default();
    options.ascii = true;
    tree.set_progress(&node, &options).unwrap();
    publish(&mut tree, 8, 1);
    row(&tree, 0, &["#", "#", "-", "-", "-", "-", "-", "-"]);

    options.ascii = false;
    options.reversed = true;
    options.value = 32;
    tree.set_progress(&node, &options).unwrap();
    publish(&mut tree, 8, 1);
    row(&tree, 0, &[" ", " ", " ", " ", "█", "█", "█", "█"]);

    options.vertical = true;
    options.value = 20;
    tree.set_progress(&node, &options).unwrap();
    publish(&mut tree, 1, 4);
    assert_eq!(glyph(&tree, 0, 3), "█");
    assert_eq!(glyph(&tree, 0, 2), "▂");
    assert_eq!(glyph(&tree, 0, 1), " ");

    options.ramp = GlyphRamp::new(&["·", "◆"]).unwrap();
    options.vertical = false;
    options.reversed = false;
    options.value = 32;
    tree.set_progress(&node, &options).unwrap();
    publish(&mut tree, 4, 1);
    row(&tree, 0, &["◆", "◆", "·", "·"]);

    // The bar reads its ramp back as a copy.
    assert_eq!(tree.progress(&node).unwrap().ramp.steps().collect::<Vec<_>>(), ["·", "◆"]);

    // Seventeen steps resolve a sixteenth of a cell: 41 of 64 over two cells.
    let seventeen: Vec<String> = ('a'..='q').map(String::from).collect();
    let seventeen: Vec<&str> = seventeen.iter().map(String::as_str).collect();
    let mut fine = options.clone();
    fine.ramp = GlyphRamp::new(&seventeen).unwrap();
    fine.value = 41;
    tree.set_progress(&node, &fine).unwrap();
    publish(&mut tree, 2, 1);
    row(&tree, 0, &["q", "e"]);
    assert_eq!(tree.progress(&node).unwrap().ramp, fine.ramp);
    tree.set_progress(&node, &options).unwrap();
    publish(&mut tree, 4, 1);

    // A ramp of one step is refused and the prior options keep painting.
    options.ramp = GlyphRamp::from_glyphs(vec![Glyph::new("·").unwrap()]);
    let error = tree.set_progress(&node, &options).unwrap_err();
    assert_eq!(
        error.native.unwrap().name(),
        Some("ARGAND_RESULT_INVALID_ARGUMENT")
    );
    options.ramp = GlyphRamp::from_glyphs(vec![Glyph::new("·").unwrap(), Glyph::EMPTY]);
    assert!(tree.set_progress(&node, &options).is_err());
    publish(&mut tree, 4, 1);
    row(&tree, 0, &["◆", "◆", "·", "·"]);
    assert_eq!(tree.progress(&node).unwrap().value, 32);
}

#[test]
fn scrollbar_cursor_and_wait_wear_caller_glyphs() {
    let mut tree = Tree::new().unwrap();
    let boxed = tree.mount_box_layout(None, DISPLAY, &COLUMN).unwrap();
    let mut options = ScrollBarOptions {
        content: 40,
        viewport: 10,
        offset: 30,
        thumb: INK,
        track: DIM,
        ..Default::default()
    };
    let bar = tree
        .mount_scrollbar(Some(&boxed), INTERACTIVE, options)
        .unwrap();
    let cursor = tree
        .mount_cursor(
            Some(&boxed),
            DISPLAY,
            CursorOptions {
                style: INK,
                visible: true,
                glyph: Glyph::new("▁").unwrap(),
                ..Default::default()
            },
        )
        .unwrap();
    tree.mount_wait(
        Some(&boxed),
        DISPLAY,
        &WaitOptions {
            style: INK,
            phase_us: 10,
            frames: GlyphPattern::new("◐◓◑◒◇", 0).unwrap(),
            ..Default::default()
        },
    )
    .unwrap();
    tree.tick(0, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 8, 3);
    row(&tree, 0, &["─", "─", "─", "─", "─", "─", "█", "█"]);
    assert_eq!(glyph(&tree, 0, 1), "▁");
    assert_eq!(glyph(&tree, 0, 2), "◐");
    tree.tick(40, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 8, 3);
    assert_eq!(glyph(&tree, 0, 2), "◇", "the fifth of five frames");
    tree.set_focus(Some(&bar)).unwrap();
    publish(&mut tree, 8, 3);
    row(&tree, 0, &["━", "━", "━", "━", "━", "━", "█", "█"]);

    options.thumb_glyph = Glyph::new("▓").unwrap();
    options.track_glyph = Glyph::new("░").unwrap();
    options.focused_thumb_glyph = Glyph::new("◆").unwrap();
    tree.set_scrollbar(&bar, options).unwrap();
    publish(&mut tree, 8, 3);
    row(&tree, 0, &["░", "░", "░", "░", "░", "░", "◆", "◆"]);
    tree.set_focus(None).unwrap();
    publish(&mut tree, 8, 3);
    assert_eq!(glyph(&tree, 7, 0), "▓");

    let ascii = ScrollBarOptions {
        content: 40,
        viewport: 10,
        thumb: INK,
        track: DIM,
        ascii: true,
        ..Default::default()
    };
    tree.set_scrollbar(&bar, ascii).unwrap();
    tree.set_focus(Some(&bar)).unwrap();
    publish(&mut tree, 8, 3);
    row(&tree, 0, &["@", "@", ".", ".", ".", ".", ".", "."]);

    let mut bad = options;
    bad.track_glyph.length = raw::ARGAND_GLYPH_BYTES as u8 + 1;
    assert!(tree.set_scrollbar(&bar, bad).is_err());
    let mut wide = Glyph::default();
    for (slot, byte) in wide.utf8.iter_mut().zip(b"ab") {
        *slot = *byte as _;
    }
    wide.length = 2;
    let refused = tree.set_cursor(
        &cursor,
        CursorOptions {
            style: INK,
            visible: true,
            glyph: wide,
            ..Default::default()
        },
    );
    assert!(refused.is_err());
    assert_eq!(tree.scrollbar(&bar).unwrap().content, 40);
}

#[test]
fn rule_patterns_travel_and_panel_borders_take_strokes() {
    let mut tree = Tree::new().unwrap();
    let boxed = tree.mount_box_layout(None, DISPLAY, &COLUMN).unwrap();
    let mut rule = RuleOptions {
        color: INK,
        pattern: GlyphPattern::new("─·_‾-━", 150).unwrap(),
        ..Default::default()
    };
    let rule_node = tree.mount_rule(Some(&boxed), DISPLAY, &rule).unwrap();
    let panel = |glyphs| PanelOptions {
        framed: true,
        border: INK,
        glyphs,
        ..Default::default()
    };
    let frame_node = tree
        .mount_panel(
            Some(&boxed),
            DISPLAY,
            panel(BorderGlyphs::style(raw::ARGAND_BORDER_ROUNDED)),
        )
        .unwrap();
    tree.mount_rule(
        Some(&frame_node),
        DISPLAY,
        &RuleOptions {
            color: INK,
            ..Default::default()
        },
    )
    .unwrap();
    tree.tick(0, raw::ARGAND_MOTION_FULL).unwrap();
    assert_eq!(tree.next_update(), Some(150));
    publish(&mut tree, 8, 4);
    row(&tree, 0, &["─", "·", "_", "‾", "-", "━", "─", "·"]);
    row(&tree, 1, &["╭", "─", "─", "─", "─", "─", "─", "╮"]);
    assert_eq!(glyph(&tree, 0, 2), "│");
    row(&tree, 3, &["╰", "─", "─", "─", "─", "─", "─", "╯"]);

    // The pattern travels one glyph per step and holds still under reduced motion.
    tree.tick(310, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 8, 4);
    row(&tree, 0, &["_", "‾", "-", "━", "─", "·", "_", "‾"]);
    assert_eq!(tree.next_update(), Some(450));
    tree.tick(450, raw::ARGAND_MOTION_REDUCED).unwrap();
    publish(&mut tree, 8, 4);
    row(&tree, 0, &["─", "·", "_", "‾", "-", "━", "─", "·"]);
    assert_eq!(tree.next_update(), None);

    rule.pattern = GlyphPattern::default();
    tree.set_rule(&rule_node, &rule).unwrap();
    let single = BorderGlyphs {
        top_left: Glyph::new("◆").unwrap(),
        horizontal: Glyph::new("═").unwrap(),
        ..Default::default()
    };
    tree.set_panel(&frame_node, panel(single)).unwrap();
    tree.tick(460, raw::ARGAND_MOTION_FULL).unwrap();
    assert_eq!(tree.next_update(), None);
    publish(&mut tree, 8, 4);
    row(&tree, 1, &["◆", "═", "═", "═", "═", "═", "═", "┐"]);

    let mut heavy = BorderGlyphs::style(raw::ARGAND_BORDER_HEAVY);
    heavy.vertical.length = raw::ARGAND_GLYPH_BYTES as u8 + 1;
    assert!(tree.set_panel(&frame_node, panel(heavy)).is_err());
    rule.pattern = GlyphPattern::from_glyphs(vec![Glyph::new("-").unwrap(), Glyph::EMPTY]);
    assert!(tree.set_rule(&rule_node, &rule).is_err());

    // Ten glyphs, more than the eight a pattern once held, repeat along the rule.
    rule.pattern = GlyphPattern::new("0123456789", 0).unwrap();
    tree.set_rule(&rule_node, &rule).unwrap();
    publish(&mut tree, 12, 4);
    row(&tree, 0, &["0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "1"]);
}

#[test]
fn control_marks_reserve_width_and_refuse_wide_marks() {
    assert_eq!(Mark::new("[x] ").unwrap().as_str(), "[x] ");
    assert_eq!(Mark::new("● ").unwrap().length, 4);
    assert!(Mark::new("漢").is_none());
    assert!(Mark::new("123456789012345678901234").is_none());
    assert_eq!(ControlMarks::stock().checkbox_on.as_str(), "[x] ");

    let mut style = ControlStyle::stock();
    assert!(!style.custom_marks);
    assert_eq!(style.marks.button_open.length, 1);
    style.custom_marks = true;
    let mark = |text| Mark::new(text).unwrap();
    style.marks = ControlMarks {
        button_open: mark("▐"),
        button_close: mark("▌"),
        item_off: mark("○ "),
        item_on: mark("● "),
        checkbox_off: mark("□ "),
        checkbox_on: mark("■■ "),
        radio_off: mark("◇ "),
        radio_on: mark("◆ "),
        choice_disabled: mark("× "),
        select_closed: mark("▾ "),
        select_open: mark("▴ "),
        ..Default::default()
    };
    let entries = [
        ChoiceEntry {
            label: "One",
            disabled: false,
        },
        ChoiceEntry {
            label: "Two",
            disabled: true,
        },
        ChoiceEntry {
            label: "Six",
            disabled: false,
        },
    ];
    let mut tree = Tree::new().unwrap();
    let boxed = tree.mount_box_layout(None, DISPLAY, &COLUMN).unwrap();
    tree.mount_button(Some(&boxed), INTERACTIVE, "Go", Some(&style))
        .unwrap();
    let item = tree
        .mount_item(Some(&boxed), INTERACTIVE, "It", Some(&style), true)
        .unwrap();
    let check = tree
        .mount_checkbox(Some(&boxed), INTERACTIVE, "Ck", Some(&style), false)
        .unwrap();
    tree.mount_choice(
        Some(&boxed),
        INTERACTIVE,
        &ChoiceOptions {
            kind: raw::ARGAND_CHOICE_RADIO,
            entries: &entries,
            selected: Some(0),
            visible_rows: 0,
            style: Some(&style),
        },
    )
    .unwrap();
    let select = tree
        .mount_choice(
            Some(&boxed),
            INTERACTIVE,
            &ChoiceOptions {
                kind: raw::ARGAND_CHOICE_SELECT,
                entries: &entries,
                selected: Some(2),
                visible_rows: 0,
                style: Some(&style),
            },
        )
        .unwrap();
    publish(&mut tree, 8, 7);
    row(&tree, 0, &["▐", "G", "o", "", "", "", "", "▌"]);
    row(&tree, 1, &["●", " ", "I", "t"]);
    // The unchecked box reserves the three columns of the checked mark.
    row(&tree, 2, &["□", " ", "", "C", "k"]);
    row(&tree, 3, &["◆", " ", "O", "n", "e"]);
    row(&tree, 4, &["×", " ", "T", "w", "o"]);
    row(&tree, 5, &["◇", " ", "S", "i", "x"]);
    row(&tree, 6, &["▾", " ", "S", "i", "x"]);
    tree.set_item(&item, false).unwrap();
    tree.set_checkbox(&check, true).unwrap();
    publish(&mut tree, 8, 7);
    row(&tree, 1, &["○", " ", "I", "t"]);
    row(&tree, 2, &["■", "■", " ", "C", "k"]);
    assert!(!tree.item(&item).unwrap());
    assert!(tree.checkbox(&check).unwrap());
    let state = tree.choice(&select).unwrap();
    assert_eq!((state.selected, state.expanded), (Some(2), false));

    // A wide mark is refused before anything is mounted.
    let mut wide = style;
    wide.marks.item_on = raw::ArgandMark {
        utf8: {
            let mut utf8 = [0; raw::ARGAND_MARK_BYTES as usize];
            for (slot, byte) in utf8.iter_mut().zip("漢".as_bytes()) {
                *slot = *byte as _;
            }
            utf8
        },
        length: 3,
    };
    let refused = tree.mount_item(Some(&boxed), INTERACTIVE, "It", Some(&wide), true);
    assert_eq!(
        refused.unwrap_err().native.unwrap().name(),
        Some("ARGAND_RESULT_INVALID_ARGUMENT")
    );
    // Unused marks are not inspected when custom marks are off.
    wide.custom_marks = false;
    tree.mount_item(Some(&boxed), INTERACTIVE, "It", Some(&wide), true)
        .unwrap();
}
