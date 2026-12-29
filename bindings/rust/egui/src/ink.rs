//! Cells to pixels: egui's own letters, and Argand's own lines and blocks.
//!
//! The letters come from the fonts of the program (`Context::fonts_mut`), so
//! everything egui finds a letter in is there, and a font the program changes
//! changes here too. They are cut out of egui's font picture once and kept.

use argand::{raw, Cell, Frame, Letters, Point, Rect, Rgba};
use egui::text::LayoutJob;
use egui::{Color32, ColorImage, Context, FontId};
use std::collections::HashMap;

/// Letters that are kept before all of them are cut out anew.
const KEPT: usize = 4096;

enum Stamp {
    /// How much of each pixel is covered; `font` for letters, which want more of it where they are light on dark.
    Cover { cover: Vec<u8>, font: bool },
    /// A letter with colours of its own.
    Picture(Vec<Color32>),
    Nothing,
}

/// What the kept letters were made with.
#[derive(Clone, PartialEq)]
struct Made {
    font: FontId,
    scale: f32,
    fonts: u64,
}

pub struct Pen {
    /// A cell in pixels.
    pub cell: [usize; 2],
    made: Option<Made>,
    stamps: HashMap<(String, u8, bool, bool), Stamp>,
    /// Coverage as the font picture has it, back to what it was measured as.
    back: Vec<u8>,
    /// What each cell of the picture shows, as a number.
    shown: Vec<u64>,
}

/// A number that is another one when the program's fonts are others.
fn fonts_of(ctx: &Context) -> u64 {
    use std::hash::{Hash, Hasher};
    ctx.fonts(|fonts| {
        let mut sum = std::collections::hash_map::DefaultHasher::new();
        let all = fonts.definitions();
        for (name, data) in &all.font_data {
            (name, std::sync::Arc::as_ptr(data) as usize).hash(&mut sum);
        }
        all.families.hash(&mut sum);
        fonts.discovered_fonts().len().hash(&mut sum);
        format!("{:?}", fonts.options()).hash(&mut sum);
        sum.finish()
    })
}

impl Pen {
    pub fn new() -> Self {
        Self { cell: [0, 0], made: None, stamps: HashMap::new(), back: Vec::new(), shown: Vec::new() }
    }

    /// Look at the fonts, the size and the scale. True when every cell has to be drawn anew.
    pub fn prepare(&mut self, ctx: &Context, font: &FontId, cell: Option<argand::Size>) -> bool {
        let scale = ctx.pixels_per_point();
        let made = Made { font: font.clone(), scale, fonts: fonts_of(ctx) };
        let fresh = self.made.as_ref() != Some(&made);
        let size = match cell {
            Some(cell) => [cell.columns.clamp(1, 1024) as usize, cell.rows.clamp(1, 1024) as usize],
            None if !fresh => self.cell,
            None => ctx.fonts_mut(|fonts| {
                let pixels = |points: f32| (points * scale).round().clamp(1.0, 1024.0) as usize;
                [pixels(fonts.glyph_width(font, 'M')), pixels(fonts.row_height(font))]
            }),
        };
        if !fresh && size == self.cell {
            return false;
        }
        self.stamps.clear();
        self.cell = size;
        let transfer = ctx.fonts(|fonts| fonts.options().color_transfer_function);
        // The inverse of a rule that never falls, a byte at a time.
        let ahead: Vec<u8> = (0..=255u8)
            .map(|cover| (transfer.alpha_from_coverage(f32::from(cover) / 255.0) * 255.0).round() as u8)
            .collect();
        self.back = (0..=255u8)
            .map(|alpha| {
                let near = ahead.iter().enumerate().min_by_key(|(_, made)| made.abs_diff(alpha));
                near.map_or(alpha, |(cover, _)| cover as u8)
            })
            .collect();
        self.made = Some(made);
        true
    }

    /// The parts of `rects` whose cells are not what they were. A component that draws one letter anew has drawn all of
    /// its cells, and most of them are the same. With `fresh` nothing of the picture is known.
    pub fn changed(&mut self, frame: &Frame<'_>, rects: &[Rect], fresh: bool) -> Vec<Rect> {
        let columns = frame.size().columns as usize;
        let count = columns * frame.size().rows as usize;
        if fresh || self.shown.len() != count {
            self.shown = vec![0; count];
        }
        let area = |r: &Rect| r.size.columns as usize * r.size.rows as usize;
        let mut out: Vec<Rect> = Vec::new();
        for rect in rects {
            let first = out.len();
            for y in rect.origin.y..rect.origin.y + rect.size.rows as i32 {
                let mut span: Option<(i32, i32)> = None;
                for x in rect.origin.x..rect.origin.x + rect.size.columns as i32 {
                    let shows = mark(frame, Point { x, y });
                    if std::mem::replace(&mut self.shown[y as usize * columns + x as usize], shows) != shows {
                        span = Some((span.map_or(x, |s| s.0), x + 1));
                    }
                }
                let Some((from, to)) = span else { continue };
                let row = Rect { origin: Point { x: from, y }, size: argand::Size { columns: (to - from) as u32, rows: 1 } };
                // Rows that lie together go as one piece, unless that would take much that is the same.
                if let Some(last) = out[first..].last_mut().filter(|r| r.origin.y + r.size.rows as i32 == y) {
                    let x = from.min(last.origin.x);
                    let columns = (to.max(last.origin.x + last.size.columns as i32) - x) as u32;
                    let both = Rect { origin: Point { x, y: last.origin.y }, size: argand::Size { columns, rows: last.size.rows + 1 } };
                    if area(&both) <= 2 * (area(last) + area(&row)) {
                        *last = both;
                        continue;
                    }
                }
                out.push(row);
            }
        }
        out
    }

    /// Cut out the letters of `rects` that are not kept yet.
    pub fn collect(&mut self, ctx: &Context, frame: &Frame<'_>, rects: &[Rect]) {
        if self.stamps.len() > KEPT {
            self.stamps.clear();
        }
        let mut wanted = Vec::new();
        for rect in rects {
            for point in points(rect) {
                let Ok(cell) = frame.cell(point) else { continue };
                if blank(&cell) {
                    continue;
                }
                let key = key(&cell);
                if self.stamps.contains_key(&key) {
                    continue;
                }
                let size = [self.cell[0] * usize::from(key.1), self.cell[1]];
                let mut letters = key.0.chars();
                let first = letters.next().filter(|_| letters.next().is_none());
                let shape = first.and_then(|c| argand::cell_shape(c, size[0] as u32, size[1] as u32).ok()?);
                match shape {
                    Some(cover) => {
                        self.stamps.insert(key, Stamp::Cover { cover, font: false });
                    }
                    None => {
                        self.stamps.insert(key.clone(), Stamp::Nothing);
                        wanted.push(key);
                    }
                }
            }
        }
        if wanted.is_empty() {
            return;
        }
        let Some(made) = self.made.clone() else { return };
        let (galleys, picture) = ctx.fonts_mut(|fonts| {
            let mut lay = |text: &str, font: FontId| {
                fonts.layout_job(LayoutJob::simple(text.to_owned(), font, Color32::WHITE, f32::INFINITY))
            };
            let galleys: Vec<_> = wanted
                .iter()
                .map(|(text, columns, ..)| {
                    let galley = lay(text, made.font.clone());
                    // A letter of another font may be wider than its cells: then it is written smaller.
                    let room = (self.cell[0] * usize::from(*columns)) as f32 / made.scale;
                    let wide = galley.size().x;
                    if wide <= room * 1.08 {
                        return galley;
                    }
                    lay(text, FontId::new(made.font.size * room / wide, made.font.family.clone()))
                })
                .collect();
            (galleys, fonts.image())
        });
        for (key, galley) in wanted.into_iter().zip(galleys) {
            let stamp = self.cut(&key, &galley, &picture, made.scale);
            self.stamps.insert(key, stamp);
        }
    }

    fn cut(&self, key: &(String, u8, bool, bool), galley: &egui::Galley, picture: &ColorImage, scale: f32) -> Stamp {
        let [w, h] = [self.cell[0] * usize::from(key.1), self.cell[1]];
        let Some(row) = galley.rows.first() else { return Stamp::Nothing };
        let across = ((w as f32 - row.row.size.x * scale) / 2.0).round();
        let down = ((h as f32 - row.row.size.y * scale) / 2.0).round();
        let mut out = vec![Color32::TRANSPARENT; w * h];
        let (mut colored, mut any) = (false, false);
        for glyph in &row.row.glyphs {
            let from = glyph.uv_rect;
            if from.is_nothing() {
                continue;
            }
            colored |= glyph.is_color;
            let left = across + ((glyph.pos.x + from.offset.x) * scale).round();
            let top = down + ((glyph.pos.y + from.offset.y) * scale).round();
            for v in from.min[1]..from.max[1] {
                let y = top as i64 + i64::from(v - from.min[1]);
                if y < 0 || y >= h as i64 {
                    continue;
                }
                for u in from.min[0]..from.max[0] {
                    let mut x = left as i64 + i64::from(u - from.min[0]);
                    if key.3 && !glyph.is_color {
                        // Leaning letters: a pixel across for five down, about the middle.
                        x += (h as i64 / 2 - y).div_euclid(5);
                    }
                    let ink = picture[(usize::from(u), usize::from(v))];
                    let thick = if key.2 && !glyph.is_color { 1 + (scale / 2.0) as i64 } else { 0 };
                    for x in x..=x + thick {
                        if x >= 0 && x < w as i64 && ink.a() > 0 {
                            let at = &mut out[y as usize * w + x as usize];
                            any = true;
                            if ink.a() > at.a() {
                                *at = ink;
                            }
                        }
                    }
                }
            }
        }
        match (any, colored) {
            (false, _) => Stamp::Nothing,
            (_, true) => Stamp::Picture(out),
            _ => Stamp::Cover { cover: out.iter().map(|ink| self.back[usize::from(ink.a())]).collect(), font: true },
        }
    }

    /// Paint the cells of `rect`, whose letters [`collect`](Pen::collect) has seen.
    pub fn paint(&self, frame: &Frame<'_>, rect: Rect, matte: Rgba) -> ColorImage {
        let [cw, ch] = self.cell;
        let width = rect.size.columns as usize * cw;
        let mut pixels = vec![Color32::BLACK; width * rect.size.rows as usize * ch];
        for point in points(&rect) {
            let x0 = (point.x - rect.origin.x) as usize * cw;
            let y0 = (point.y - rect.origin.y) as usize * ch;
            let rows = (0..ch).map(|y| (y0 + y) * width + x0);
            let Ok(cell) = frame.cell(point) else {
                rows.for_each(|at| pixels[at..at + cw].fill(opaque(matte)));
                continue;
            };
            // A wide letter's other cell has the colours of its first.
            let style = if cell.lead == point { cell.style } else { frame.cell(cell.lead).map_or(cell.style, |lead| lead.style) };
            let ground = over(Rgba { alpha: 255, ..matte }, style.background);
            let fore = over(ground, style.foreground);
            rows.for_each(|at| pixels[at..at + cw].fill(opaque(ground)));
            if style.foreground.alpha == 0 {
                continue;
            }
            let stamp = if blank(&cell) { None } else { self.stamps.get(&key(&cell)) };
            let (whole, from) = (cw * usize::from(cell.columns.max(1)), (point.x - cell.lead.x).max(0) as usize * cw);
            let light = bright(fore) > bright(ground);
            for y in 0..ch {
                let line = &mut pixels[(y0 + y) * width + x0..][..cw];
                match stamp {
                    Some(Stamp::Cover { cover, font }) => {
                        for (pixel, c) in line.iter_mut().zip(&cover[y * whole + from..]) {
                            let c = u32::from(*c);
                            // egui's own rule for light letters on a dark ground, which look thin without it.
                            let share = if *font && light { (2 * c * 255 - c * c) / 255 } else { c };
                            *pixel = mix(ground, fore, share);
                        }
                    }
                    Some(Stamp::Picture(ink)) => {
                        for (pixel, ink) in line.iter_mut().zip(&ink[y * whole + from..]) {
                            let rest = 255 - u32::from(ink.a());
                            let add = |a: u8, b: u8| (u32::from(a) + (u32::from(b) * rest + 127) / 255).min(255) as u8;
                            *pixel = Color32::from_rgb(add(ink.r(), ground.red), add(ink.g(), ground.green), add(ink.b(), ground.blue));
                        }
                    }
                    Some(Stamp::Nothing) | None => {}
                }
            }
            let thick = ((ch as f32 / 16.0).round() as usize).max(1);
            for (letters, share) in [(Letters::UNDERLINE, 0.86), (Letters::STRIKE, 0.52)] {
                if cell.letters.contains(letters) {
                    let top = (ch as f32 * share).round() as usize;
                    for y in top..(top + thick).min(ch) {
                        pixels[(y0 + y) * width + x0..][..cw].fill(opaque(fore));
                    }
                }
            }
        }
        ColorImage::new([width, rect.size.rows as usize * ch], pixels)
    }
}

fn points(rect: &Rect) -> impl Iterator<Item = Point> {
    let (from, size) = (rect.origin, rect.size);
    (0..size.rows as i32).flat_map(move |y| (0..size.columns as i32).map(move |x| Point { x: from.x + x, y: from.y + y }))
}

/// All that [`Pen::paint`] reads of a cell, as one number.
fn mark(frame: &Frame<'_>, point: Point) -> u64 {
    use std::hash::{Hash, Hasher};
    let mut sum = std::collections::hash_map::DefaultHasher::new();
    if let Ok(cell) = frame.cell(point) {
        let style = if cell.lead == point { cell.style } else { frame.cell(cell.lead).map_or(cell.style, |lead| lead.style) };
        for c in [style.foreground, style.background] {
            [c.red, c.green, c.blue, c.alpha].hash(&mut sum);
        }
        let letters = [Letters::BOLD, Letters::ITALIC, Letters::UNDERLINE, Letters::STRIKE].map(|l| cell.letters.contains(l));
        (cell.glyph, cell.columns, point.x - cell.lead.x, letters).hash(&mut sum);
    }
    sum.finish()
}

fn blank(cell: &Cell<'_>) -> bool {
    cell.glyph.is_empty() || cell.glyph == " "
}

fn key(cell: &Cell<'_>) -> (String, u8, bool, bool) {
    (cell.glyph.to_owned(), cell.columns.max(1), cell.letters.contains(Letters::BOLD), cell.letters.contains(Letters::ITALIC))
}

fn opaque(color: Rgba) -> Color32 {
    Color32::from_rgb(color.red, color.green, color.blue)
}

fn over(below: Rgba, above: Rgba) -> Rgba {
    match above.alpha {
        255 => above,
        0 => below,
        _ => {
            let mut out = below;
            // The library's own rule, so that a colour is the same in every window.
            unsafe { raw::argand_rgba_composite(below, above, std::ptr::null(), &mut out) };
            out
        }
    }
}

fn bright(color: Rgba) -> u32 {
    2 * u32::from(color.red) + 5 * u32::from(color.green) + u32::from(color.blue)
}

fn mix(ground: Rgba, fore: Rgba, share: u32) -> Color32 {
    let one = |a: u8, b: u8| ((u32::from(a) * (255 - share) + u32::from(b) * share + 127) / 255) as u8;
    Color32::from_rgb(one(ground.red, fore.red), one(ground.green, fore.green), one(ground.blue, fore.blue))
}
