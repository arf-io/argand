//! Bold, slanted, underlined and struck letters, after `tests/consumer/letters.c`.

mod common;

use argand::{
    raw, Component, Constraints, Frame, Label, Letters, MarkdownOptions, Measure, NativeError,
    OffscreenFrame, Paint, Point, Scene, SceneOptions, Size, Surface, TableColumn, TableOptions,
    Tree,
};
use common::*;

const ONE: &str = "https://example.org/one";
const UNKNOWN: [Letters; 3] = [Letters(16), Letters(257), Letters(u32::MAX)];

fn label_style() -> raw::ArgandLabelStyle {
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

fn at(x: i32) -> Point {
    Point { x, y: 0 }
}

/// How the first letter of a word on the screen looks.
fn looks(frame: &Frame<'_>, word: &str) -> Letters {
    let size = frame.size();
    for y in 0..size.rows as i32 {
        let line: String = (0..size.columns as i32)
            .map(|x| match frame.cell(Point { x, y }).unwrap().glyph {
                "" => " ",
                glyph => glyph,
            })
            .collect();
        if let Some(found) = line.find(word) {
            let x = line[..found].chars().count() as i32;
            return frame.cell(Point { x, y }).unwrap().letters;
        }
    }
    panic!("{word} is not on the screen");
}

/// Writes a letter for each entry, looking as the entry says.
struct Marks(Vec<Letters>);

impl Component for Marks {
    fn measure(&self, _: &mut Measure<'_>, _: Constraints) -> Result<Size, NativeError> {
        Ok(Size {
            columns: self.0.len() as u32,
            rows: 1,
        })
    }

    fn paint(&self, context: &mut Paint<'_>, _: Size) -> Result<(), NativeError> {
        for (x, letters) in self.0.iter().enumerate() {
            context.letters(*letters)?;
            context.glyph(at(x as i32), &"abcd"[x..=x], 1, INK)?;
        }
        Ok(())
    }
}

#[test]
fn the_marks_are_a_set() {
    let mut letters = Letters::BOLD | Letters::ITALIC | Letters::UNDERLINE;
    assert!(letters.contains(Letters::ITALIC) && !letters.contains(Letters::STRIKE));
    letters |= Letters::STRIKE;
    assert_eq!(letters, Letters::ALL);
    assert_eq!(Letters::default(), Letters::PLAIN);
}

#[test]
fn a_component_writes_them_and_a_cell_reads_them() {
    let marks = [
        Letters::BOLD,
        Letters::PLAIN,
        Letters::ITALIC | Letters::STRIKE,
        Letters::ALL,
    ];
    let mut tree = Tree::new().unwrap();
    tree.mount(None, DISPLAY, Marks(marks.to_vec())).unwrap();
    publish(&mut tree, 5, 1);
    let frame = tree.frame().unwrap();
    let read: Vec<_> = (0..5).map(|x| frame.cell(at(x)).unwrap().letters).collect();
    assert_eq!(read[..4], marks);
    assert_eq!(read[4], Letters::PLAIN);
}

#[test]
fn labels_headings_and_markdown_have_them() {
    let mut tree = Tree::new().unwrap();
    let root = tree
        .mount_box(
            None,
            DISPLAY,
            raw::ARGAND_BOX_LAYOUT_COLUMN,
            Default::default(),
        )
        .unwrap();
    let label = Label {
        link: ONE,
        letters: Letters::BOLD | Letters::UNDERLINE,
        ..Label::new("up", label_style())
    };
    let node = tree.mount_label_with(Some(&root), DISPLAY, &label).unwrap();
    let table = TableOptions {
        columns: &[TableColumn {
            title: "Name",
            ..Default::default()
        }],
        rows: &[&["ant"]],
        header_letters: Letters::BOLD,
        ..Default::default()
    };
    tree.mount_table(Some(&root), DISPLAY, &table).unwrap();
    for (text, plain) in [
        ("**strong** *slant* ~~struck~~", false),
        ("**alone**", true),
    ] {
        let options = MarkdownOptions {
            text,
            plain,
            ..Default::default()
        };
        tree.mount_markdown(Some(&root), DISPLAY, &options).unwrap();
    }
    publish(&mut tree, 24, 6);
    let frame = tree.frame().unwrap();
    for (word, letters) in [
        ("up", Letters::BOLD | Letters::UNDERLINE),
        ("Name", Letters::BOLD),
        ("ant", Letters::PLAIN),
        ("strong", Letters::BOLD),
        ("slant", Letters::ITALIC),
        ("struck", Letters::STRIKE),
        ("alone", Letters::PLAIN),
    ] {
        assert_eq!(looks(&frame, word), letters, "{word}");
    }
    assert_eq!(frame.links()[0].address, ONE);
    // What is left out is gone.
    tree.set_label(&node, "up", label_style()).unwrap();
    publish(&mut tree, 24, 6);
    assert_eq!(looks(&tree.frame().unwrap(), "up"), Letters::PLAIN);
}

#[test]
fn a_frame_a_surface_and_a_scene_have_them() {
    let mut frame = OffscreenFrame::new(Size {
        columns: 4,
        rows: 1,
    })
    .unwrap();
    frame.view().letters(Letters::UNDERLINE).unwrap();
    frame.view().set_glyph(at(0), "a", 1, INK, 0).unwrap();
    {
        let view = Surface::root(&mut frame).unwrap();
        view.letters(Letters::ITALIC).unwrap();
        view.glyph(at(1), "b", 1, INK, 0).unwrap();
        view.letters(Letters::PLAIN).unwrap();
        view.glyph(at(2), "c", 1, INK, 0).unwrap();
    }
    let read = |x| frame.frame().cell(at(x)).unwrap().letters;
    assert_eq!(
        [read(0), read(1), read(2)],
        [Letters::UNDERLINE, Letters::ITALIC, Letters::PLAIN]
    );

    let mut scene = Scene::new(SceneOptions::default()).unwrap();
    scene.register_stock().unwrap();
    scene
        .command(r##"{"op":"label","id":"l","text":"up","foreground":"#ffffff","bold":true}"##)
        .unwrap();
    let frame = scene
        .render(Size {
            columns: 4,
            rows: 1,
        })
        .unwrap();
    assert_eq!(looks(&frame, "up"), Letters::BOLD);
}

#[test]
fn a_mark_that_is_none_is_refused_and_changes_nothing() {
    let mut frame = OffscreenFrame::new(Size {
        columns: 2,
        rows: 1,
    })
    .unwrap();
    let mut tree = Tree::new().unwrap();
    frame.view().letters(Letters::STRIKE).unwrap();
    for letters in UNKNOWN {
        assert!(frame.view().letters(letters).is_err());
        assert!(Surface::root(&mut frame).unwrap().letters(letters).is_err());
        let label = Label {
            letters,
            ..Label::new("x", label_style())
        };
        assert!(tree.mount_label_with(None, DISPLAY, &label).is_err());
        let table = TableOptions {
            columns: &[TableColumn {
                title: "Name",
                ..Default::default()
            }],
            header_letters: letters,
            ..Default::default()
        };
        assert!(tree.mount_table(None, DISPLAY, &table).is_err());
    }
    frame.view().set_glyph(at(0), "a", 1, INK, 0).unwrap();
    assert_eq!(frame.frame().cell(at(0)).unwrap().letters, Letters::STRIKE);
}
