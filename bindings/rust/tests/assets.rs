//! Palettes, cell art, TheDraw fonts, TrueType fonts and materials, after the
//! C consumer tests `palette.c`, `cell_art.c`, `tdf.c`, `outline_font.c` and
//! `material.c`.

mod common;

use argand::raw;
use argand::{
    track_constant, track_sample, AnsiArtOptions, ArtCell, Canvas, CellArt, Channels, Color, Ink,
    Material, OutlineFont, OutlineTextOptions, PaintContent, PaintHandle, PaintSample, PaintTrack,
    PaletteSet, Point, Rgba, Size, TdfFontSet, TdfTextOptions, Tree,
};
use common::*;

fn rgb(color: Rgba) -> u32 {
    u32::from(color.red) << 16 | u32::from(color.green) << 8 | u32::from(color.blue)
}

fn name(error: argand::NativeError) -> &'static str {
    error.name().unwrap()
}

const PALETTES: &str = r##"[{"id": "dusk", "name": "Dusk — 🌙", "group": "g", "background": "#11100e",
  "ink": "#E2D9C9", "colors": ["#31354f", 6649465, "#abc"], "note": "", "extra": {"x": [1, 2.5e3, null]}},
 {"id": "plain", "colors": [0]}]"##;

#[test]
fn palettes_decode_find_and_reject_malformed_json() {
    let set = PaletteSet::from_json(PALETTES, 0, 0).unwrap();
    assert_eq!(set.len(), 2);
    let dusk = set.find("dusk").unwrap();
    assert_eq!(dusk.name, "Dusk \u{2014} \u{1f319}");
    assert_eq!(dusk.group, "g");
    assert_eq!(rgb(dusk.background), 0x11100e);
    assert_eq!(rgb(dusk.ink), 0xe2d9c9);
    assert_eq!(
        dusk.colors.iter().map(|c| rgb(*c)).collect::<Vec<_>>(),
        [0x31354f, 6649465, 0xaabbcc]
    );
    let plain = set.entry(1).unwrap();
    assert_eq!(
        (plain.id.as_str(), plain.background.alpha, plain.ink.alpha),
        ("plain", 0, 0)
    );
    assert_eq!(
        name(set.find("missing").unwrap_err()),
        "ARGAND_RESULT_OUT_OF_RANGE"
    );
    assert_eq!(
        name(set.entry(2).unwrap_err()),
        "ARGAND_RESULT_OUT_OF_RANGE"
    );
    for broken in [
        "[",
        r#"[{"id":"a","colors":[0],"id":"b"}]"#,
        r#"[{"id":"a","colors":[0]},{"id":"a","colors":[1]}]"#,
        r#"[{"id":"a","colors":[16777216]}]"#,
        r#"[{"id":5,"colors":[0]}]"#,
    ] {
        assert_eq!(
            name(PaletteSet::from_json(broken, 0, 0).err().unwrap()),
            "ARGAND_RESULT_INVALID_ARGUMENT",
            "{broken}"
        );
    }
    assert_eq!(
        name(PaletteSet::from_json(PALETTES, 1, 0).err().unwrap()),
        "ARGAND_RESULT_OUT_OF_RANGE"
    );
    assert_eq!(rgb(argand::parse_hex_color("#F00").unwrap()), 0xff0000);
    assert!(argand::parse_hex_color("red").is_err());
    assert_eq!(rgb(argand::xterm_color(196).unwrap()), 0xff0000);
    assert!(argand::xterm_color(256).is_err());
    let three = [
        Rgba::opaque(0, 0, 0),
        Rgba::opaque(255, 255, 255),
        Rgba::opaque(255, 0, 0),
    ];
    assert_eq!(
        argand::nearest_palette_index(&three, Rgba::opaque(200, 30, 30)).unwrap(),
        2
    );
    assert_eq!(
        argand::nearest_palette_index(&three[..2], Rgba::new(128, 128, 128, 0)).unwrap(),
        1
    );
    assert!(argand::nearest_palette_index(&[], Rgba::default()).is_err());
}

#[test]
fn cell_art_decodes_ansi_words_and_mounts_as_a_leaf() {
    let art = CellArt::from_ansi(
        "\x1b[31mab\x1b[0m\r\n\x1b[48;2;1;2;3mc",
        AnsiArtOptions::default(),
    )
    .unwrap();
    assert_eq!(
        art.size(),
        Size {
            columns: 2,
            rows: 2
        }
    );
    let first = art.cell(Point { x: 0, y: 0 }).unwrap();
    assert_eq!(first.scalar, 'a' as u32);
    assert_ne!(rgb(first.foreground), 0xdddddd);
    assert_eq!(
        rgb(art.cell(Point { x: 0, y: 1 }).unwrap().background),
        0x010203
    );
    assert!(art.cell(Point { x: 2, y: 0 }).is_none());
    assert_eq!(
        name(
            CellArt::from_ansi(
                "abcd",
                AnsiArtOptions {
                    max_columns: 3,
                    ..Default::default()
                }
            )
            .err()
            .unwrap()
        ),
        "ARGAND_RESULT_OUT_OF_RANGE"
    );
    let words = CellArt::from_words(
        &[0x41, 0xff0000, 0x000000, 0x42, 0x00ff00, 0x0000ff],
        Size {
            columns: 2,
            rows: 1,
        },
    )
    .unwrap();
    assert_eq!(words.cell(Point { x: 1, y: 0 }).unwrap().scalar, 'B' as u32);
    assert!(CellArt::from_words(
        &[0x41, 0, 0],
        Size {
            columns: 2,
            rows: 1
        }
    )
    .is_err());

    let mut grid = CellArt::new(Size {
        columns: 3,
        rows: 1,
    })
    .unwrap();
    let cell = ArtCell {
        scalar: '#' as u32,
        foreground: Rgba::opaque(10, 20, 30),
        background: Rgba::opaque(1, 2, 3),
    };
    assert!(argand::art_cell_valid(cell));
    grid.set(Point { x: 1, y: 0 }, cell).unwrap();
    assert!(grid.set(Point { x: 3, y: 0 }, cell).is_err());
    let mut tree = Tree::new().unwrap();
    let node = tree.mount_cell_art(None, DISPLAY, &grid, 1.).unwrap();
    publish(&mut tree, 3, 1);
    assert_eq!(glyph(&tree, 1, 0), "#");
    assert_eq!(style(&tree, 1, 0).background, Rgba::opaque(1, 2, 3));
    grid.set(
        Point { x: 1, y: 0 },
        ArtCell {
            scalar: '@' as u32,
            ..cell
        },
    )
    .unwrap();
    tree.update_cell_art(&node, &grid, 1.).unwrap();
    publish(&mut tree, 3, 1);
    assert_eq!(glyph(&tree, 1, 0), "@");
}

fn put(bytes: &mut Vec<u8>, data: &[u8]) {
    bytes.extend_from_slice(data);
}

/// One TheDraw font: `glyphs` is a list of (character, stream) pairs.
fn font(bytes: &mut Vec<u8>, name: &str, kind: u8, spacing: u8, glyphs: &[(u8, &[u8])]) {
    let mut block = Vec::new();
    let mut offsets = [0xffffu16; 94];
    for (character, stream) in glyphs {
        offsets[usize::from(*character) - 33] = block.len() as u16;
        block.extend_from_slice(stream);
    }
    put(bytes, &[0x55, 0xaa, 0x00, 0xff]);
    bytes.push(name.len() as u8);
    let mut padded = [0u8; 12];
    padded[..name.len()].copy_from_slice(name.as_bytes());
    put(bytes, &padded);
    put(bytes, &[0; 4]);
    bytes.push(kind);
    bytes.push(spacing);
    put(bytes, &(block.len() as u16).to_le_bytes());
    for offset in offsets {
        put(bytes, &offset.to_le_bytes());
    }
    put(bytes, &block);
}

fn tdf_file() -> Vec<u8> {
    let mut bytes = Vec::new();
    put(&mut bytes, b"\x13TheDraw FONTS file\x1a");
    font(
        &mut bytes,
        "Colour",
        2,
        1,
        &[
            (b'A', &[2, 2, 0xdb, 0x14, 0xdf, 0x0e, 13, b' ', 0x8e, 0]),
            (b'B', &[1, 1, 0xb0, 0x02, b'&', 0]),
        ],
    );
    font(
        &mut bytes,
        "Block",
        1,
        0,
        &[(b'A', &[2, 2, 0xb2, 0xb2, 13, 0xff, 0xb1, 0])],
    );
    font(
        &mut bytes,
        "Outline",
        0,
        1,
        &[(b'A', &[3, 2, b'E', b'A', b'F', 13, b'K', b'@', b'L', 0])],
    );
    bytes
}

#[test]
fn thedraw_fonts_render_color_block_and_outline_lettering() {
    let set = TdfFontSet::decode(&tdf_file()).unwrap();
    assert_eq!(set.len(), 3);
    let info = set.font(0).unwrap();
    assert_eq!(
        (
            info.name.as_str(),
            info.kind,
            info.spacing,
            info.height,
            info.glyphs
        ),
        ("Colour", raw::ARGAND_TDF_COLOR, 1, 2, 2)
    );
    assert_eq!(name(set.font(3).unwrap_err()), "ARGAND_RESULT_OUT_OF_RANGE");

    // "AB A": A (2) + gap 1, B (1) + gap 1, space skipped, A + gap.
    let art = set.render("AB A", &TdfTextOptions::default()).unwrap();
    assert_eq!(
        art.size(),
        Size {
            columns: 8,
            rows: 2
        }
    );
    let at = |x, y| art.cell(Point { x, y }).unwrap();
    assert!(at(0, 0).scalar == 0x2588 && rgb(at(0, 0).foreground) == 0xaa0000);
    assert_eq!(rgb(at(0, 0).background), 0x0000aa);
    assert!(at(1, 0).scalar == 0x2580 && rgb(at(1, 0).foreground) == 0xffff55);
    assert!(at(0, 1).scalar == ' ' as u32 && rgb(at(0, 1).background) == 0);
    assert!(at(2, 0).scalar == ' ' as u32 && rgb(at(2, 0).foreground) == 0xdddddd);
    assert!(at(3, 0).scalar == 0x2591 && rgb(at(3, 0).foreground) == 0x00aa00);
    assert_eq!(at(5, 0).scalar, 0x2588);

    let spaced = TdfTextOptions {
        ice_colors: true,
        transparent_blanks: true,
        space_columns: 3,
        extra_spacing: -1,
        ..Default::default()
    };
    let art = set.render("A A\nB", &spaced).unwrap();
    assert_eq!(
        art.size(),
        Size {
            columns: 7,
            rows: 3
        }
    );
    let at = |x, y| art.cell(Point { x, y }).unwrap();
    assert!(rgb(at(0, 1).background) == 0x555555 && at(0, 1).scalar == 0);
    assert!(at(2, 0).scalar == 0 && at(5, 0).scalar == 0x2588 && at(0, 2).scalar == 0x2591);

    let block = TdfTextOptions {
        font: 1,
        colors: raw::ArgandCellStyle {
            foreground: Rgba::opaque(1, 2, 3),
            background: Rgba::opaque(4, 5, 6),
        },
        ..Default::default()
    };
    let art = set.render("A", &block).unwrap();
    let at = |x, y| art.cell(Point { x, y }).unwrap();
    assert!(at(0, 0).scalar == 0x2593 && rgb(at(0, 0).foreground) == 0x010203);
    assert!(
        at(0, 1).scalar == ' ' as u32 && at(1, 1).scalar == 0x2592,
        "a hard blank"
    );

    // An outline font needs an outline style.
    let outline = TdfTextOptions {
        font: 2,
        ..Default::default()
    };
    assert_eq!(
        name(set.render("A", &outline).err().unwrap()),
        "ARGAND_RESULT_INVALID_ARGUMENT"
    );
    let mut line = [0u32; 18];
    for (i, glyph) in line.iter_mut().enumerate() {
        *glyph = 'a' as u32 + i as u32;
    }
    (line[4], line[0], line[5], line[10], line[11]) = (0x250c, 0x2500, 0x2510, 0x2514, 0x2518);
    let art = set
        .render(
            "A",
            &TdfTextOptions {
                outline: Some(line),
                ..outline.clone()
            },
        )
        .unwrap();
    let at = |x, y| art.cell(Point { x, y }).unwrap();
    assert!(at(0, 0).scalar == 0x250c && at(1, 0).scalar == 0x2500 && at(2, 0).scalar == 0x2510);
    assert!(
        at(0, 1).scalar == 0x2514 && at(1, 1).scalar == ' ' as u32 && at(2, 1).scalar == 0x2518
    );
    line[3] = 0xd800;
    assert!(set
        .render(
            "A",
            &TdfTextOptions {
                outline: Some(line),
                ..outline
            }
        )
        .is_err());
    assert!(set
        .render(
            "A",
            &TdfTextOptions {
                font: 9,
                ..Default::default()
            }
        )
        .is_err());
    assert_eq!(argand::cp437_scalar(0xdb), 0x2588);
    // Malformed files at every truncation never decode into something unsafe.
    let file = tdf_file();
    for length in 0..file.len() {
        let _ = TdfFontSet::decode(&file[..length]);
    }
}

fn w16(bytes: &mut Vec<u8>, value: u32) {
    bytes.extend_from_slice(&(value as u16).to_be_bytes());
}

fn w32(bytes: &mut Vec<u8>, value: u32) {
    bytes.extend_from_slice(&value.to_be_bytes());
}

fn pad(bytes: &mut Vec<u8>) {
    while bytes.len() % 4 != 0 {
        bytes.push(0);
    }
}

/// A TrueType font with one square glyph 'A' (glyph 1) and a kerning pair.
fn truetype() -> Vec<u8> {
    let mut glyf = Vec::new();
    // Glyph 1: square 100..600 x 0..700.
    for value in [1, 100, 0, 600, 700, 3, 0] {
        w16(&mut glyf, value);
    }
    glyf.extend_from_slice(&[1, 1, 1, 1]);
    let (xs, ys) = ([100i32, 100, 600, 600], [0i32, 700, 700, 0]);
    let mut previous = 0;
    for x in xs {
        w16(&mut glyf, (x - previous) as u32 & 0xffff);
        previous = x;
    }
    previous = 0;
    for y in ys {
        w16(&mut glyf, (y - previous) as u32 & 0xffff);
        previous = y;
    }
    pad(&mut glyf);
    let loca_values = [
        0,
        0,
        glyf.len() as u32,
        glyf.len() as u32,
        glyf.len() as u32,
    ];
    let mut loca = Vec::new();
    for value in loca_values {
        w32(&mut loca, value);
    }
    let mut head = Vec::new();
    for value in [0x00010000, 0, 0, 0x5f0f3cf5] {
        w32(&mut head, value);
    }
    w16(&mut head, 0);
    w16(&mut head, 1000);
    for _ in 0..14 {
        w16(&mut head, 0);
    }
    for value in [0, 1, 0] {
        w16(&mut head, value);
    }
    let mut maxp = Vec::new();
    w32(&mut maxp, 0x00010000);
    w16(&mut maxp, 4);
    for _ in 0..13 {
        w16(&mut maxp, 0);
    }
    let mut hhea = Vec::new();
    w32(&mut hhea, 0x00010000);
    for value in [800, 0xff38, 90] {
        w16(&mut hhea, value);
    }
    for _ in 0..12 {
        w16(&mut hhea, 0);
    }
    w16(&mut hhea, 4);
    let mut hmtx = Vec::new();
    for advance in [500, 700, 900, 1100] {
        w16(&mut hmtx, advance);
        w16(&mut hmtx, 0);
    }
    // cmap format 4: 'A' -> 1.
    let mut cmap = Vec::new();
    for value in [0, 1, 3, 1] {
        w16(&mut cmap, value);
    }
    w32(&mut cmap, 12);
    for value in [
        4, 32, 0, 4, 4, 1, 0, 'A' as u32, 0xffff, 0, 'A' as u32, 0xffff,
    ] {
        w16(&mut cmap, value);
    }
    w16(&mut cmap, (1u32.wrapping_sub('A' as u32)) & 0xffff);
    w16(&mut cmap, 1);
    w16(&mut cmap, 0);
    w16(&mut cmap, 0);
    let mut kern = Vec::new();
    for value in [0, 1, 0, 20, 1, 1, 6, 0, 0, 1, 2, 0xff9c] {
        w16(&mut kern, value);
    }
    let tables: [(&[u8; 4], Vec<u8>); 8] = [
        (b"cmap", cmap),
        (b"glyf", glyf),
        (b"head", head),
        (b"hhea", hhea),
        (b"hmtx", hmtx),
        (b"kern", kern),
        (b"loca", loca),
        (b"maxp", maxp),
    ];
    let mut font = Vec::new();
    w32(&mut font, 0x00010000);
    for value in [8, 128, 3, 0] {
        w16(&mut font, value);
    }
    let mut at = 12 + 16 * 8;
    for (tag, table) in &tables {
        font.extend_from_slice(*tag);
        w32(&mut font, 0);
        w32(&mut font, at as u32);
        w32(&mut font, table.len() as u32);
        at += table.len().div_ceil(4) * 4;
    }
    for (_, table) in &tables {
        font.extend_from_slice(table);
        pad(&mut font);
    }
    font
}

#[test]
fn truetype_fonts_report_metrics_and_draw_coverage_onto_a_canvas() {
    let font = OutlineFont::decode(&truetype()).unwrap();
    let metrics = font.metrics().unwrap();
    assert_eq!(
        (
            metrics.units_per_em,
            metrics.ascender,
            metrics.descender,
            metrics.glyphs
        ),
        (1000, 800, -200, 4)
    );
    assert_eq!(metrics.line_gap, 90);
    let glyph = font.glyph('A').unwrap();
    assert_eq!(glyph, 1);
    assert_eq!(font.glyph('Z').unwrap(), 0);
    assert_eq!(font.advance(glyph).unwrap(), 700);
    assert_eq!(font.kerning(1, 2).unwrap(), -100);

    let options = OutlineTextOptions {
        size: 8.,
        x: 0.,
        y: 8.,
        aspect: 1.,
        ink: Ink::new(Rgba::opaque(255, 255, 255)),
        threshold: 0.5,
        coverage_alpha: false,
        oversample: 4,
        kerning: false,
        tracking: 0.,
    };
    let mut canvas = Canvas::new(Size {
        columns: 16,
        rows: 12,
    })
    .unwrap();
    canvas.clear(Rgba::opaque(0, 0, 0)).unwrap();
    let advance = font.draw(&mut canvas, "A", &options).unwrap();
    assert!((advance - 5.6).abs() < 1e-6, "advance {advance}");
    assert!((font.measure("A", &options).unwrap() - advance).abs() < 1e-9);
    let covered = (0..16)
        .flat_map(|x| (0..12).map(move |y| Point { x, y }))
        .filter(|&p| canvas.pixel(p).unwrap().covered)
        .count();
    assert!(covered > 10, "the square covers samples: {covered}");
    // Truncations decode to an error, never to garbage.
    let bytes = truetype();
    for length in 0..bytes.len() {
        let _ = OutlineFont::decode(&bytes[..length]);
    }
    assert!(OutlineFont::decode(b"not a font").is_err());
}

#[test]
fn a_material_colors_a_mounted_node_from_paint_samples() {
    let mut tree = Tree::new().unwrap();
    let rule = tree
        .mount_rule(
            None,
            DISPLAY,
            &argand::RuleOptions {
                color: INK,
                ..Default::default()
            },
        )
        .unwrap();
    tree.set_material(
        &rule,
        Some(Material {
            ink: Some(PaintHandle::solid(Rgba::opaque(200, 10, 20))),
            ..Default::default()
        }),
    )
    .unwrap();
    publish(&mut tree, 4, 1);
    assert_eq!(style(&tree, 1, 0).foreground, Rgba::opaque(200, 10, 20));
    assert_eq!(
        glyph(&tree, 1, 0),
        "─",
        "a material colors glyphs without changing them"
    );
    tree.set_material(&rule, None).unwrap();
    publish(&mut tree, 4, 1);
    assert_eq!(style(&tree, 1, 0).foreground, INK.foreground);
    // A fill paints the area beneath a node that draws nothing of its own.
    let mut tree = Tree::new().unwrap();
    let area = tree
        .mount_box_layout(None, DISPLAY, &argand::BoxLayout::default())
        .unwrap();
    tree.set_material(
        &area,
        Some(Material {
            fill: Some(PaintHandle::gradient(
                &[
                    (0., Rgba::opaque(0, 0, 0)),
                    (1., Rgba::opaque(255, 255, 255)),
                ],
                4.,
            )),
            ..Default::default()
        }),
    )
    .unwrap();
    publish(&mut tree, 4, 1);
    let (left, right) = (style(&tree, 0, 0).background, style(&tree, 3, 0).background);
    // A gradient without stops is installed and fails the frame it paints.
    let empty = Material {
        fill: Some(PaintHandle::gradient(&[], 1.)),
        ..Default::default()
    };
    tree.set_material(&area, Some(empty)).unwrap();
    assert!(tree
        .publish(Size {
            columns: 4,
            rows: 1
        })
        .is_err());
    assert!(
        right.red > left.red,
        "the gradient brightens along the row: {left:?} {right:?}"
    );
}

struct ArtPaint(CellArt);

impl argand::Component for ArtPaint {
    fn measure(
        &self,
        _context: &mut argand::Measure<'_>,
        _constraints: argand::Constraints,
    ) -> Result<Size, argand::NativeError> {
        Ok(Size {
            columns: 3,
            rows: 1,
        })
    }

    fn paint(
        &self,
        context: &mut argand::Paint<'_>,
        _assigned: Size,
    ) -> Result<(), argand::NativeError> {
        context.cell_art(
            Point { x: 0, y: 0 },
            &self.0,
            1.,
            raw::ArgandMixRules::default(),
        )
    }
}

#[test]
fn a_component_paints_cell_art_through_its_paint_context() {
    let art = CellArt::from_ansi("\x1b[31mab", AnsiArtOptions::default()).unwrap();
    let mut tree = Tree::new().unwrap();
    tree.mount(None, INTERACTIVE, ArtPaint(art)).unwrap();
    publish(&mut tree, 3, 1);
    row(&tree, 0, &["a", "b", ""]);
    assert_ne!(rgb(style(&tree, 0, 0).foreground), 0xdddddd);
}

fn at(x: f64, y: f64, elapsed_us: u64) -> PaintSample {
    PaintSample {
        x,
        y,
        elapsed_us,
        motion: raw::ARGAND_MOTION_FULL,
    }
}

fn bytes_of(paint: &PaintHandle, elapsed_us: u64, index: f64) -> u32 {
    let color = paint
        .sample_rgba(
            at(0., 0., elapsed_us),
            index,
            raw::ARGAND_GAMUT_REDUCE_CHROMA,
            raw::ARGAND_QUANTIZE_ENCODED,
        )
        .unwrap();
    rgb(color)
}

#[test]
fn paint_sources_sample_channels_stops_palettes_and_caller_samplers() {
    // Material 2 of the examples: OKLCH .76 / .08 / 190.
    let mut channels = Channels {
        space: raw::ARGAND_COLOR_OKLCH,
        ..Default::default()
    };
    channels.channel[0] = track_constant(0.76);
    channels.channel[1] = track_constant(0.08);
    channels.channel[2] = track_constant(190.);
    let plain = |channels: Channels| {
        PaintHandle::new(
            PaintContent::Channels(channels),
            PaintHandle::unit_field(1.),
            1.,
        )
    };
    assert_eq!(bytes_of(&plain(channels.clone()), 0, 0.), 0x71c2bc);
    // hue_step only applies per index.
    channels.hue_step = 90.;
    assert_eq!(bytes_of(&plain(channels.clone()), 0, 1.), 0x71c2bc);
    channels.per_index = true;
    assert_ne!(bytes_of(&plain(channels), 0, 1.), 0x71c2bc);

    // Two stops on a loop: the position's fraction runs once around.
    let mut ramp = Channels {
        space: raw::ARGAND_COLOR_SRGB,
        stops: vec![
            Color::from(Rgba::opaque(255, 0, 0)),
            Color::from(Rgba::opaque(0, 0, 255)),
        ],
        ..Default::default()
    };
    ramp.stop_position = PaintTrack {
        rate: 1.,
        maximum: 1.,
        boundary: raw::ARGAND_PAINT_LOOP,
        ..Default::default()
    };
    let ramp = plain(ramp);
    assert_eq!(bytes_of(&ramp, 0, 0.), 0xff0000);
    assert_eq!(bytes_of(&ramp, 500_000, 0.), 0x0000ff);
    assert_eq!(bytes_of(&ramp, 250_000, 0.), 0x800080);
    // Reduced motion samples at time zero.
    let still = ramp
        .sample_rgba(
            PaintSample {
                motion: raw::ARGAND_MOTION_REDUCED,
                ..at(0., 0., 250_000)
            },
            0.,
            raw::ARGAND_GAMUT_CLIP,
            raw::ARGAND_QUANTIZE_ENCODED,
        )
        .unwrap();
    assert_eq!(rgb(still), 0xff0000);

    // Indexed colors by the first channel, wrapped.
    let mut indexed = Channels {
        space: raw::ARGAND_COLOR_SRGB,
        palette: vec![
            Rgba::opaque(1, 2, 3),
            Rgba::opaque(4, 5, 6),
            Rgba::opaque(7, 8, 9),
        ],
        ..Default::default()
    };
    indexed.channel[0] = PaintTrack {
        rate: 1.,
        minimum: -100.,
        maximum: 100.,
        period_us: 100_000,
        ..Default::default()
    };
    let indexed = plain(indexed);
    assert_eq!(bytes_of(&indexed, 0, 0.), 0x010203);
    assert_eq!(bytes_of(&indexed, 100_000, 0.), 0x040506);
    assert_eq!(bytes_of(&indexed, 400_000, 0.), 0x040506);
    assert_eq!(track_sample(&track_constant(2.5), 10, 0.).unwrap(), 2.5);

    // A palette ramp steps through its colors.
    let palette = PaintHandle::new(
        PaintContent::Palette {
            colors: vec![Rgba::opaque(255, 0, 0), Rgba::opaque(0, 0, 255)],
            filter: raw::ARGAND_PALETTE_STEP,
            address: raw::ARGAND_PAINT_PAD,
            interpolation: Default::default(),
            easing: Default::default(),
        },
        PaintHandle::unit_field(2.),
        1.,
    );
    assert_eq!(bytes_of(&palette, 0, 0.), 0xff0000);
    assert_eq!(
        rgb(palette
            .sample_rgba(
                at(1.9, 0., 0),
                0.,
                raw::ARGAND_GAMUT_CLIP,
                raw::ARGAND_QUANTIZE_ENCODED
            )
            .unwrap()),
        0x0000ff
    );

    // A caller sampler computes the color; one that fails fails the sample.
    let checker = PaintHandle::sampler(|sample, index| {
        let on = (sample.x.floor() as i64 + sample.y.floor() as i64 + index as i64) & 1 == 1;
        let level = if on { 1. } else { 0. };
        Ok(Color {
            space: raw::ARGAND_COLOR_SRGB,
            channel: [level, level, level, 0.],
            alpha: 1.,
        })
    });
    let cell = |x, index| {
        rgb(checker
            .sample_rgba(
                at(x, 0., 0),
                index,
                raw::ARGAND_GAMUT_CLIP,
                raw::ARGAND_QUANTIZE_ENCODED,
            )
            .unwrap())
    };
    assert_eq!((cell(1., 0.), cell(1., 1.)), (0xffffff, 0));
    let wild = PaintHandle::sampler(|_, _| {
        Ok(Color {
            space: raw::ARGAND_COLOR_SRGB,
            channel: [2., 0., 0., 0.],
            alpha: 1.,
        })
    });
    assert_eq!(
        wild.sample_rgba(
            at(0., 0., 0),
            0.,
            raw::ARGAND_GAMUT_CLIP,
            raw::ARGAND_QUANTIZE_ENCODED
        )
        .unwrap_err()
        .name(),
        Some("ARGAND_RESULT_CALLBACK_FAILED")
    );
    let panicking = PaintHandle::sampler(|_, _| panic!("sampler"));
    let unwound = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
        let _ = panicking.sample(at(0., 0., 0), 0.);
    }));
    assert_eq!(
        unwound.unwrap_err().downcast_ref::<&str>(),
        Some(&"sampler")
    );
}

#[test]
fn a_sampler_material_recolors_glyphs_by_absolute_cell_and_a_failing_one_fails_the_frame() {
    let mut tree = Tree::new().unwrap();
    let root = tree
        .mount_box_layout(
            None,
            DISPLAY,
            &argand::BoxLayout {
                kind: raw::ARGAND_BOX_LAYOUT_STACK,
                padding: raw::ArgandBoxInsets {
                    left: 3,
                    top: 2,
                    ..Default::default()
                },
                fallback: raw::ArgandBoxItem {
                    columns: raw::ArgandExtentRange {
                        min: 6,
                        max: 6,
                        bounded: true,
                    },
                    rows: raw::ArgandExtentRange {
                        min: 1,
                        max: 1,
                        bounded: true,
                    },
                    ..Default::default()
                },
                ..Default::default()
            },
        )
        .unwrap();
    let rule = tree
        .mount_rule(
            Some(&root),
            DISPLAY,
            &argand::RuleOptions {
                color: argand::CellStyle {
                    foreground: Rgba::opaque(255, 255, 255),
                    background: Rgba::opaque(0, 0, 0),
                },
                ..Default::default()
            },
        )
        .unwrap();
    let checker = PaintHandle::sampler(|sample, _| {
        let on = (sample.x.floor() as i64 + sample.y.floor() as i64) & 1 == 1;
        let level = if on { 1. } else { 0. };
        Ok(Color {
            space: raw::ARGAND_COLOR_SRGB,
            channel: [level, 0., 0., 0.],
            alpha: 1.,
        })
    });
    tree.set_material(
        &rule,
        Some(Material {
            ink: Some(checker),
            origin: Point { x: 3, y: 2 },
            ..Default::default()
        }),
    )
    .unwrap();
    tree.tick(0, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 12, 4);
    for x in 3..9 {
        let expected = if (x + 2) % 2 == 1 { 255 } else { 0 };
        assert_eq!(style(&tree, x, 2).foreground.red, expected, "column {x}");
    }
    // A sampler that panics is reported by the frame it painted.
    tree.set_material(
        &rule,
        Some(Material {
            ink: Some(PaintHandle::sampler(|_, _| panic!("paint"))),
            ..Default::default()
        }),
    )
    .unwrap();
    let error = tree
        .publish(Size {
            columns: 12,
            rows: 4,
        })
        .unwrap_err();
    assert_eq!(
        error.native.unwrap().name(),
        Some("ARGAND_RESULT_CALLBACK_FAILED")
    );
    assert!(matches!(
        error.callbacks[0].cause,
        argand::CallbackCause::Panic(_)
    ));
}
