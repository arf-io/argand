//! Colors in words, page palettes, color maps, glyph styles and the color
//! picker, after `tests/color_picker.c`.

mod common;

use argand::raw;
use argand::{
    color_channels, color_contrast, color_picker_word, color_space_name, colors_apart,
    page_palette, page_palettes, parse_color, parse_color_space, shipped_palette, shipped_palettes,
    Color, ColorMap, ColorPickerEvent, ColorPickerOptions, ColorsApart, DigitsOptions,
    DispatchPolicy, Input, NamedPalette, PagePalette, PanelOptions, Rgba, Size, Tree,
};
use common::*;

const INVALID: u32 = raw::ARGAND_RESULT_INVALID_ARGUMENT as u32;

fn picture(tree: &mut Tree, columns: u32, rows: u32) -> String {
    tree.publish(Size { columns, rows }).unwrap();
    let mut text = String::new();
    for y in 0..rows as i32 {
        for x in 0..columns as i32 {
            let glyph = glyph(tree, x, y);
            text.push_str(if glyph.is_empty() { " " } else { &glyph });
        }
        text.push('\n');
    }
    text
}

fn press(tree: &mut Tree, key: u32, modifiers: u32) {
    let key = raw::ArgandKeyInput {
        key,
        modifiers,
        state: raw::ARGAND_KEY_PRESS,
        place: 0,
    };
    tree.dispatch(0, Input::Key { key, text: "" }, DispatchPolicy::default())
        .unwrap();
}

fn next(tree: &mut Tree) -> Option<ColorPickerEvent> {
    let event = tree.peek_intent()?.color_event().unwrap();
    tree.pop_intent();
    Some(event)
}

#[test]
fn colors_in_words() {
    let blue = Color::oklch(0.72, 0.13, 250.);
    assert_eq!(blue.text().unwrap(), "oklch 0.72 0.13 250");
    assert_eq!(parse_color("oklch 0.72 0.13 250").unwrap(), blue);
    let glass = parse_color("hsl(200, 0.5, 0.6 / 0.8)").unwrap();
    assert_eq!((glass.space, glass.alpha), (raw::ARGAND_COLOR_HSL, 0.8));
    for refused in ["", "sea", "oklch 0.72", "#12"] {
        assert_eq!(
            parse_color(refused).unwrap_err().code(),
            INVALID,
            "{refused}"
        );
    }
    for space in raw::ARGAND_COLOR_SRGB..=raw::ARGAND_COLOR_CMYK {
        let name = color_space_name(space).unwrap();
        assert_eq!(parse_color_space(name).unwrap(), space);
    }
    assert_eq!(color_space_name(7), None);
    assert!(parse_color_space("a\0b").is_err() && color_channels(7).is_empty());
    let channels = color_channels(raw::ARGAND_COLOR_OKLCH);
    assert_eq!((channels.len(), channels[2].name), (3, "hue"));
    assert!(channels[2].turns && channels[2].high == 360.);
    assert_eq!(color_channels(raw::ARGAND_COLOR_CMYK).len(), 4);
}

#[test]
fn page_palettes_and_color_maps() {
    let (pages, shipped) = (page_palettes(), shipped_palettes().unwrap());
    assert_eq!((pages.len(), shipped.len()), (9, 48));
    assert_eq!(pages[0].name, "velvet");
    assert_eq!(page_palette("tidal").unwrap(), pages[1]);
    assert_eq!(page_palette("nowhere").unwrap_err().code(), INVALID);
    assert_eq!(shipped_palette(&shipped[47].id).unwrap(), shipped[47]);
    assert!(shipped_palette("nowhere").is_err());
    let first = &shipped[0];
    let made = PagePalette::make(&first.colors, first.background, first.ink).unwrap();
    assert_ne!(
        made.role(raw::ARGAND_PAGE_INK),
        made.role(raw::ARGAND_PAGE_TEXT)
    );
    let none = Rgba::default();
    assert_eq!(
        PagePalette::make(&[], none, none).unwrap_err().code(),
        INVALID
    );

    let (deep, through) = (
        pages[0].role(raw::ARGAND_PAGE_DEEP),
        pages[1].role(raw::ARGAND_PAGE_DEEP),
    );
    let mut tree = Tree::new().unwrap();
    let panel = PanelOptions {
        fill: deep,
        ..Default::default()
    };
    let panel = tree.mount_panel(None, DISPLAY, panel).unwrap();
    {
        // The tree keeps the map it shows through.
        let story = ColorMap::story(&pages[0], &pages[1]).unwrap();
        assert_eq!(story.apply(deep), through);
        tree.set_color_map(Some(&story)).unwrap();
    }
    publish(&mut tree, 4, 2);
    assert_eq!(style(&tree, 1, 1).background, through);
    for (own, shown) in [(true, deep), (false, through)] {
        tree.set_own_colors(&panel, own).unwrap();
        publish(&mut tree, 4, 2);
        assert_eq!(style(&tree, 1, 1).background, shown);
    }
    tree.set_color_map(None).unwrap();
    publish(&mut tree, 4, 2);
    assert_eq!(style(&tree, 1, 1).background, deep);
    assert!(ColorMap::new(&[]).is_err());
    assert!(ColorMap::new(&[(deep, through), (deep, deep)]).is_err());
}

#[test]
fn a_glyph_style_for_every_picture() {
    let mut tree = Tree::new().unwrap();
    let mut digits = DigitsOptions {
        text: "8",
        ..Default::default()
    };
    digits.options.face = raw::ARGAND_DIGITS_SEGMENTS;
    digits.options.foreground = Rgba::opaque(200, 210, 220);
    tree.mount_digits(None, DISPLAY, digits).unwrap();
    let drawn = picture(&mut tree, 16, 8);
    tree.set_glyph_style(raw::ARGAND_GLYPHS_BRAILLE).unwrap();
    assert_eq!(tree.glyph_style(), raw::ARGAND_GLYPHS_BRAILLE);
    let dots = picture(&mut tree, 16, 8);
    assert_ne!(dots, drawn);
    assert!(dots.chars().any(|c| ('\u{2801}'..='\u{28ff}').contains(&c)));
    assert!(dots
        .chars()
        .all(|c| c.is_whitespace() || ('\u{2800}'..='\u{28ff}').contains(&c)));
    assert!(tree
        .set_glyph_style(raw::ARGAND_GLYPHS_SHAPES_SEXTANTS + 1)
        .is_err());
}

#[test]
fn a_color_by_keys_and_events() {
    let blue = Color::oklch(0.72, 0.13, 250.);
    let mut tree = Tree::new().unwrap();
    let node = tree
        .mount_color_picker(None, INTERACTIVE, &ColorPickerOptions::default(), blue)
        .unwrap();
    publish(&mut tree, 90, 28);
    tree.set_focus(Some(&node)).unwrap();
    assert!(picture(&mut tree, 90, 28).contains("chroma across, lightness up"));
    assert_eq!(tree.picked_color(&node).unwrap(), blue);
    press(&mut tree, raw::ARGAND_KEY_RIGHT as u32, 0);
    let event = next(&mut tree).unwrap();
    assert!(
        event.has(raw::ARGAND_COLOR_PICKER_CHANGED) && !event.has(raw::ARGAND_COLOR_PICKER_KEPT)
    );
    assert_eq!(event.color, tree.picked_color(&node).unwrap());
    assert!(event.color.channel[1] > 0.13);
    press(&mut tree, 'c' as u32, raw::ARGAND_MOD_CONTROL as u32);
    let copied = next(&mut tree).unwrap();
    assert!(copied.has(raw::ARGAND_COLOR_PICKER_COPIED));
    assert_eq!(copied.text, event.color.text().unwrap());
    tree.set_picked_color(&node, parse_color("#ff8800").unwrap())
        .unwrap();
    assert_eq!(next(&mut tree), None);
    assert!(picture(&mut tree, 90, 28).contains("#ff8800"));
}

#[test]
fn a_picker_made_over() {
    let mine = [NamedPalette {
        id: "mine".into(),
        name: "Harbour".into(),
        group: String::new(),
        note: String::new(),
        background: Rgba::default(),
        ink: Rgba::default(),
        colors: vec![
            Rgba::opaque(0x11, 0x22, 0x33),
            Rgba::opaque(0x44, 0x55, 0x66),
        ],
    }];
    let ember = page_palette("ember").unwrap();
    let mut options = ColorPickerOptions {
        page: Some(&ember),
        palettes: &mine,
        words: &[(raw::ARGAND_COLOR_WORD_GIVE, "u: take it")],
        ..Default::default()
    };
    options.options.parts =
        (raw::ARGAND_COLOR_PICKER_PALETTES | raw::ARGAND_COLOR_PICKER_HINTS) as u32;
    options.options.palette_sets =
        (raw::ARGAND_COLOR_PICKER_OWN | raw::ARGAND_COLOR_PICKER_PAGES) as u32;
    options.options.give = true;
    options.options.given = 2;
    let mut tree = Tree::new().unwrap();
    let node = tree
        .mount_color_picker(None, INTERACTIVE, &options, Color::oklch(0.72, 0.13, 250.))
        .unwrap();
    publish(&mut tree, 90, 20);
    tree.set_focus(Some(&node)).unwrap();
    let said = picture(&mut tree, 90, 20);
    for words in ["Harbour", "#445566", "Velvet Circuitry", "u: take it"] {
        assert!(said.contains(words), "no {words:?} in\n{said}");
    }
    press(&mut tree, 'u' as u32, 0);
    let given = next(&mut tree).unwrap();
    assert!(given.has(raw::ARGAND_COLOR_PICKER_GIVEN) && given.palette == 0);

    let mut strip = ColorPickerOptions::default();
    strip.options.form = raw::ARGAND_COLOR_PICKER_STRIP;
    strip.options.spaces = 1 << raw::ARGAND_COLOR_HSL;
    tree.configure_color_picker(&node, &strip).unwrap();
    assert_eq!(
        tree.picked_color(&node).unwrap().space,
        raw::ARGAND_COLOR_HSL
    );
    strip.options.channel = 5;
    assert!(tree.configure_color_picker(&node, &strip).is_err());
    for refused in [
        ColorPickerOptions {
            title: "a\0b",
            ..Default::default()
        },
        ColorPickerOptions {
            words: &[(999, "word")],
            ..Default::default()
        },
    ] {
        assert!(tree.configure_color_picker(&node, &refused).is_err());
    }
    assert_eq!(color_picker_word(raw::ARGAND_COLOR_WORD_HEX), Some("hex"));
    assert_eq!(color_picker_word(999), None);
}

#[test]
fn colors_for_telling_things_apart() {
    let color = |red, green, blue| Rgba::opaque(red, green, blue);
    let four = [
        color(112, 179, 247),
        color(222, 160, 82),
        color(225, 143, 198),
        color(97, 197, 148),
    ];
    assert_eq!(colors_apart(&ColorsApart::default(), 4).unwrap(), four);
    assert_eq!(colors_apart(&ColorsApart::default(), 9).unwrap()[..4], four);
    let paper = ColorsApart {
        ground: color(250, 248, 240),
        contrast: 4.5,
        turn: 90.0,
        ..Default::default()
    };
    let made = colors_apart(&paper, 3).unwrap();
    assert_eq!(made[0], color(142, 86, 124));
    assert!(made
        .iter()
        .all(|&one| color_contrast(one, paper.ground) >= 4.5));
    assert!(colors_apart(&paper, 0).unwrap().is_empty());
    let gray = ColorsApart {
        ground: color(118, 118, 118),
        contrast: 7.0,
        ..Default::default()
    };
    assert_eq!(
        colors_apart(&gray, 2).unwrap_err().code(),
        raw::ARGAND_RESULT_OUT_OF_RANGE as u32
    );
    let bright = ColorsApart {
        lightness: 2.0,
        ..Default::default()
    };
    assert_eq!(colors_apart(&bright, 2).unwrap_err().code(), INVALID);
}
