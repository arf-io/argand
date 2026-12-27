//! Pictures, after tests/consumer/picture.c, picture_view.c and
//! present_pictures.c. The files are made here.
mod common;

use argand::{
    picture_cells, raw, sniff_picture, Component, Constraints, NativeError, OffscreenFrame, Paint,
    Picture, PictureLimits, PictureLook, PicturePaint, PictureView, Point, Rect, Rgba, Scene, Size,
    Surface, Tree,
};
use common::{publish, DISPLAY};
use std::ffi::c_void;
use std::ptr;

const RED: Rgba = Rgba::opaque(255, 0, 0);
const BLUE: Rgba = Rgba::opaque(0, 0, 255);
const GREEN: Rgba = Rgba::opaque(0, 255, 0);
const CLEAR: Rgba = Rgba::new(0, 0, 0, 0);

fn size(columns: u32, rows: u32) -> Size {
    Size { columns, rows }
}

fn rect(x: i32, y: i32, columns: u32, rows: u32) -> Rect {
    Rect {
        origin: Point { x, y },
        size: size(columns, rows),
    }
}

/// A PNG file, its rows stored without packing.
fn png(width: u32, height: u32, at: impl Fn(u32, u32) -> Rgba) -> Vec<u8> {
    fn part(file: &mut Vec<u8>, kind: &[u8; 4], body: &[u8]) {
        file.extend((body.len() as u32).to_be_bytes());
        let start = file.len();
        file.extend(kind);
        file.extend(body);
        let mut crc = !0_u32;
        for byte in &file[start..] {
            crc ^= u32::from(*byte);
            for _ in 0..8 {
                crc = (crc >> 1) ^ (0xedb8_8320 & (crc & 1).wrapping_neg());
            }
        }
        file.extend((!crc).to_be_bytes());
    }
    let mut rows = Vec::new();
    for y in 0..height {
        rows.push(0);
        for x in 0..width {
            let color = at(x, y);
            rows.extend([color.red, color.green, color.blue, color.alpha]);
        }
    }
    assert!(rows.len() < 65536, "one stored block");
    let length = rows.len() as u16;
    let (mut a, mut b) = (1_u32, 0_u32);
    for byte in &rows {
        a = (a + u32::from(*byte)) % 65521;
        b = (b + a) % 65521;
    }
    let mut packed = vec![0x78, 0x01, 0x01];
    packed.extend(length.to_le_bytes());
    packed.extend((!length).to_le_bytes());
    packed.extend(rows);
    packed.extend((b << 16 | a).to_be_bytes());
    let mut header = Vec::new();
    header.extend(width.to_be_bytes());
    header.extend(height.to_be_bytes());
    header.extend([8, 6, 0, 0, 0]);
    let mut file = b"\x89PNG\r\n\x1a\n".to_vec();
    part(&mut file, b"IHDR", &header);
    part(&mut file, b"IDAT", &packed);
    part(&mut file, b"IEND", b"");
    file
}

fn plain(width: u32, height: u32, color: Rgba) -> Vec<u8> {
    png(width, height, |_, _| color)
}

fn decode(file: &[u8]) -> Picture {
    let (picture, _) = Picture::decode(file, &PictureLimits::default())
        .unwrap_or_else(|refused| panic!("{refused}"));
    picture
}

#[test]
fn a_file_is_read_with_its_pixels() {
    let file = png(3, 2, |x, y| {
        Rgba::new((x * 100) as u8, (y * 200) as u8, 7, 255 - x as u8)
    });
    assert_eq!(sniff_picture(&file), raw::ARGAND_PICTURE_PNG);
    assert_eq!(sniff_picture(b"hello"), raw::ARGAND_PICTURE_UNKNOWN);
    let (picture, report) = Picture::decode(&file, &PictureLimits::default()).unwrap();
    assert_eq!(
        (report.width, report.height, report.frames, report.reason.as_str()),
        (3, 2, 1, "")
    );
    let info = picture.info();
    assert!(info.id != 0 && info.transparent && info.duration_us == 0 && info.holders == 1);
    let pixels = picture.pixels(0).unwrap();
    assert_eq!((pixels.len(), pixels[5]), (6, Rgba::new(200, 200, 7, 253)));
    assert!(picture.pixels(1).is_err());
    let again = picture.clone();
    assert_eq!(
        (again.info().id, picture.info().holders),
        (info.id, 2),
        "a clone is the same picture"
    );
    drop(again);
    assert_eq!(picture.info().holders, 1);
}

#[test]
fn what_is_no_picture_or_too_large_is_refused_with_a_reason() {
    let file = plain(30, 20, RED);
    let stock = PictureLimits::default();
    let narrow = PictureLimits { side: 29, ..stock };
    let small = PictureLimits {
        pixels: 599,
        ..stock
    };
    for (bytes, limits, code) in [
        (&b""[..], &stock, raw::ARGAND_RESULT_INVALID_ARGUMENT),
        (b"no picture", &stock, raw::ARGAND_RESULT_INVALID_ARGUMENT),
        (&file[..20], &stock, raw::ARGAND_RESULT_INVALID_ARGUMENT),
        (&file, &narrow, raw::ARGAND_RESULT_OUT_OF_RANGE),
        (&file, &small, raw::ARGAND_RESULT_OUT_OF_RANGE),
    ] {
        let refused = Picture::decode(bytes, limits).err().expect("refused");
        assert_eq!(refused.native.code(), code as u32);
        assert!(!refused.report.reason.is_empty());
        assert!(refused.to_string().contains(&refused.report.reason));
    }
    assert!(Picture::decode_frames(&[], 0, &stock).is_err());
    let other = plain(30, 21, RED);
    let refused = Picture::decode_frames(&[(&file, 0), (&other, 0)], 0, &stock)
        .err()
        .expect("frames of two sizes");
    assert!(refused.report.reason.contains("size"));
    assert!(Picture::from_pixels(size(2, 2), &[RED; 3]).is_err());
    let picture = decode(&file);
    for look in [
        PictureLook { fit: 9, ..Default::default() },
        PictureLook { align_x: 1.5, ..Default::default() },
        PictureLook { transparency: 2.0, ..Default::default() },
    ] {
        assert!(picture.draw(0, &look, size(2, 1), size(8, 16), rect(0, 0, 16, 16)).is_err());
    }
    let look = PictureLook::default();
    let nothing = picture.draw(0, &look, size(2, 1), size(8, 16), rect(0, 0, 0, 4));
    assert!(nothing.unwrap().is_empty(), "no area is no pixels");
    let endless = rect(0, 0, 1 << 31, 1 << 31);
    assert_eq!(
        picture.draw(0, &look, size(2, 1), size(8, 16), endless).unwrap_err().code(),
        raw::ARGAND_RESULT_OUT_OF_RANGE as u32
    );
}

#[test]
fn it_is_drawn_measured_and_played() {
    let picture = Picture::from_pixels(size(2, 1), &[RED, BLUE]).unwrap();
    let look = PictureLook {
        fit: raw::ARGAND_PICTURE_STRETCH,
        nearest: true,
        ..Default::default()
    };
    let drawn = picture.draw(0, &look, size(2, 1), size(4, 8), rect(3, 0, 2, 8)).unwrap();
    assert_eq!((drawn.len(), drawn[14], drawn[15]), (16, RED, BLUE));
    assert_eq!(picture_cells(160, 160, Size::default(), 0), size(20, 10));
    assert_eq!(picture_cells(160, 160, size(10, 10), 6), size(6, 6));

    let (red, green) = (plain(4, 4, RED), plain(4, 4, GREEN));
    let (film, _) =
        Picture::decode_frames(&[(&red, 0), (&green, 40000)], 3, &PictureLimits::default()).unwrap();
    let info = film.info();
    assert_eq!(
        (info.format, info.frames, info.loops, info.duration_us),
        (raw::ARGAND_PICTURE_FRAMES, 2, 3, 140000)
    );
    assert_eq!(film.pixels(1).unwrap()[0], GREEN);
    let forever = raw::ARGAND_PICTURE_PLAY_FOREVER;
    assert_eq!(film.play_at(raw::ARGAND_PICTURE_PLAY_ONCE, 0.0, 50000), Ok((0, 50000)));
    assert_eq!(film.play_at(raw::ARGAND_PICTURE_PLAY_ONCE, 0.0, 900000), Ok((1, 0)));
    assert_eq!(film.play_at(forever, 2.0, 60000), Ok((1, 10000)));
    assert!(film.play_at(99, 0.0, 0).is_err());
}

#[test]
fn a_tree_shows_it_and_holds_it() {
    let mut tree = Tree::new().unwrap();
    tree.set_cell_pixels(size(10, 20)).unwrap();
    assert_eq!(tree.cell_pixels(), size(10, 20));
    assert!(tree.set_cell_pixels(size(10, 0)).is_err());
    let picture = decode(&png(32, 32, |x, _| if x < 16 { RED } else { BLUE }));
    let mut options = PictureView {
        picture: Some(&picture),
        preferred: size(8, 0),
        ..Default::default()
    };
    let node = tree.mount_picture(None, DISPLAY, &options).unwrap();
    options.speed = -1.0;
    assert!(tree.set_picture(&node, &options).is_err());
    drop(picture);
    tree.tick(1, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 8, 4);
    let kept = {
        let frame = tree.frame().unwrap();
        let place = frame.picture(Point { x: 6, y: 2 }).expect("the tree holds it");
        assert_eq!(
            (place.tile, place.bounds, place.cell, place.ground),
            (Point { x: 6, y: 2 }, size(8, 4), size(10, 20), CLEAR)
        );
        let drawn = place
            .picture
            .draw(place.frame, &place.look, place.bounds, place.cell, rect(60, 40, 10, 20))
            .unwrap();
        assert_eq!(drawn[0], BLUE);
        frame.copy().unwrap()
    };
    let bare = PictureView {
        background: GREEN,
        ..Default::default()
    };
    tree.set_picture(&node, &bare).unwrap();
    tree.tick(2, raw::ARGAND_MOTION_FULL).unwrap();
    publish(&mut tree, 8, 4);
    let frame = tree.frame().unwrap();
    assert!(frame.picture(Point { x: 6, y: 2 }).is_none());
    assert_eq!(frame.background(Point { x: 6, y: 2 }).unwrap().0, GREEN);
    assert!(kept.frame().picture(Point { x: 1, y: 0 }).is_some());
}

struct Poster(Picture);

impl Component for Poster {
    fn measure(
        &self,
        _: &mut argand::Measure<'_>,
        _: Constraints,
    ) -> Result<Size, NativeError> {
        Ok(size(4, 2))
    }

    fn paint(&self, paint: &mut Paint<'_>, assigned: Size) -> Result<(), NativeError> {
        let all = rect(0, 0, assigned.columns, assigned.rows);
        paint.picture(all, &self.0, &PicturePaint::default())
    }
}

#[test]
fn components_surfaces_and_scenes_show_it() {
    let picture = decode(&plain(16, 16, BLUE));
    let mut tree = Tree::new().unwrap();
    tree.mount(None, DISPLAY, Poster(picture.clone())).unwrap();
    publish(&mut tree, 4, 2);
    let at = Point { x: 3, y: 1 };
    assert_eq!(tree.frame().unwrap().picture(at).unwrap().tile, at);

    let mut canvas = OffscreenFrame::new(size(4, 2)).unwrap();
    let characters = PicturePaint {
        characters: true,
        sampling: raw::ARGAND_GLYPHS_HALF_BLOCK,
        ..Default::default()
    };
    {
        let surface = Surface::root(&mut canvas).unwrap();
        surface.picture(rect(0, 0, 4, 2), &picture, &characters, 7).unwrap();
        let missing = PicturePaint { frame: 4, ..Default::default() };
        assert!(surface.picture(rect(0, 0, 4, 2), &picture, &missing, 7).is_err());
    }
    assert!(canvas.frame().picture(at).is_none(), "characters were asked for");
    assert_eq!(canvas.frame().cell(at).unwrap().owner, 7);

    let mut scene = Scene::new(Default::default()).unwrap();
    scene.register_stock().unwrap();
    scene.set_cell_pixels(size(8, 16)).unwrap();
    scene.command(r##"{"op":"image","id":"dots","size":{"columns":2,"rows":1},"pixels":["#ff0000","#0000ff"]}"##).unwrap();
    scene.command(r#"{"op":"image-view","id":"view","image":"dots","fit":"stretch"}"#).unwrap();
    scene.advance(1000, raw::ARGAND_MOTION_FULL).unwrap();
    assert!(scene.render(size(4, 2)).unwrap().picture(at).is_some());
}

unsafe extern "C" fn collect(context: *mut c_void, part: raw::ArgandByteView) -> raw::ArgandResult {
    let out = unsafe { &mut *context.cast::<Vec<u8>>() };
    out.extend_from_slice(unsafe { std::slice::from_raw_parts(part.data.cast(), part.count) });
    raw::ARGAND_RESULT_OK
}

/// Through the raw layer, which is how a program shows a frame from Rust.
#[test]
fn a_terminal_gets_the_pixels() {
    let picture = decode(&plain(16, 16, BLUE));
    let mut canvas = OffscreenFrame::new(size(4, 2)).unwrap();
    Surface::root(&mut canvas)
        .unwrap()
        .picture(rect(0, 0, 4, 2), &picture, &PicturePaint::default(), 0)
        .unwrap();
    for (way, start) in [
        (raw::ARGAND_PICTURES_KITTY, "\x1b_G"),
        (raw::ARGAND_PICTURES_ITERM, "\x1b]1337;"),
        (raw::ARGAND_PICTURES_SIXEL, "\x1bP"),
        (raw::ARGAND_PICTURES_CHARACTERS, ""),
    ] {
        let mut sent = Vec::<u8>::new();
        let presenter = raw::ArgandAnsiPresenter {
            capabilities: raw::ArgandTerminalCapabilities {
                color: raw::ARGAND_COLOR_TRUECOLOR,
                interactive: true,
                utf8: true,
                width: raw::ArgandWidthPolicy {
                    ambiguous: raw::ARGAND_WIDTH_ONE,
                    emoji: raw::ARGAND_WIDTH_TWO,
                },
                pictures: raw::ArgandTerminalPictures {
                    way,
                    cell: size(8, 16),
                    ..Default::default()
                },
                ..Default::default()
            },
            matte: Rgba::opaque(0, 0, 0),
            write: Some(collect),
            write_context: (&raw mut sent).cast(),
            ..Default::default()
        };
        let mut diff = ptr::null_mut();
        // SAFETY: the frame, the presenter and what it writes to outlive the calls.
        let stats = unsafe {
            assert_eq!(raw::argand_ansi_diff_create(ptr::null(), &mut diff), raw::ARGAND_RESULT_OK);
            for _ in 0..100 {
                let shown = raw::argand_ansi_diff_present(
                    diff,
                    &presenter,
                    canvas.frame().as_ptr(),
                    ptr::null(),
                    true,
                );
                assert_eq!(shown, raw::ARGAND_RESULT_OK);
                if !raw::argand_ansi_diff_pending(diff) {
                    break;
                }
            }
            let stats = raw::argand_ansi_diff_stats(diff);
            raw::argand_ansi_diff_destroy(diff);
            stats
        };
        let sent = String::from_utf8_lossy(&sent);
        assert_eq!(stats.picture_way, way);
        assert!(sent.contains(start), "way {way}");
        if start.is_empty() {
            assert!(!sent.contains("\x1b_G") && !sent.contains("\x1bP") && !sent.contains("1337"));
        }
    }
}
