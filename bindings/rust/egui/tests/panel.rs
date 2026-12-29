//! The panel in an egui that has no window: what goes in is a frame's events, what comes out is its textures.

use argand::{
    raw, CellStyle, Component, Constraints, FocusStop, Measure, MountOptions, NativeError, Paint, Point, Rect, Rgba,
    Size, Tree,
};
use argand_egui::{Options, Panel};
use egui::{pos2, vec2, Color32, Event, Key, Modifiers, PointerButton, Pos2, RawInput};
use std::cell::RefCell;
use std::collections::HashMap;
use std::rc::Rc;

const ROOM: egui::Vec2 = vec2(400.0, 240.0);
const INK: CellStyle = CellStyle { foreground: Rgba::opaque(230, 240, 250), background: Rgba::opaque(10, 20, 30) };

/// What a component in the panel was told.
#[derive(Clone, Default)]
struct Log(Rc<RefCell<Vec<String>>>);

impl Log {
    fn take(&self) -> Vec<String> {
        std::mem::take(&mut self.0.borrow_mut())
    }
    fn has(&self, wanted: &[&str]) {
        assert_eq!(self.take(), wanted);
    }
}

/// Three buttons in a row and what was typed below them.
struct Board {
    log: Log,
    typed: String,
    types: bool,
    scrolls: bool,
    /// Consumes Tab and Escape itself.
    greedy: bool,
    link: Option<&'static str>,
    /// Says "n next" in the fifth row, which can be pressed.
    hint: bool,
}

impl Board {
    fn new(log: &Log) -> Self {
        Self { log: log.clone(), typed: String::new(), types: false, scrolls: true, greedy: false, link: None, hint: false }
    }
}

impl Component for Board {
    fn measure(&self, _: &mut Measure<'_>, within: Constraints) -> Result<Size, NativeError> {
        Ok(Size { columns: within.columns.max, rows: within.rows.max })
    }

    fn paint(&self, paint: &mut Paint<'_>, size: Size) -> Result<(), NativeError> {
        paint.fill(Rect { origin: Point { x: 0, y: 0 }, size }, INK.background)?;
        for n in 0..3 {
            let bounds = Rect { origin: Point { x: n * 5, y: 0 }, size: Size { columns: 4, rows: 1 } };
            paint.stop(&FocusStop { bounds, id: 1, data: n, section: 0, kind: raw::ARGAND_STOP_CLICK })?;
            paint.glyph(Point { x: n * 5 + 1, y: 0 }, ["A", "B", "C"][n as usize], 1, INK)?;
        }
        let (mut x, mut left) = (0, self.typed.as_str());
        while let Some(letter) = left.chars().next() {
            // An accent goes with the letter before it, and a Chinese one takes two cells.
            let next = left.char_indices().skip(1).find(|(_, c)| *c != '\u{301}').map_or(left.len(), |(n, _)| n);
            let columns = if letter > '\u{2e80}' { 2 } else { 1 };
            if x + columns as i32 > size.columns as i32 {
                break;
            }
            paint.glyph(Point { x, y: 2 }, &left[..next], columns, INK)?;
            x += columns as i32;
            left = &left[next..];
        }
        if self.hint {
            let bounds = Rect { origin: Point { x: 1, y: 5 }, size: Size { columns: 6, rows: 1 } };
            paint.stop(&argand::key_hints("n next")?[0].stop(bounds))?;
            for (x, letter) in "n next".chars().enumerate() {
                paint.glyph(Point { x: x as i32 + 1, y: 5 }, &letter.to_string(), 1, INK)?;
            }
        }
        if let Some(link) = self.link {
            paint.link(link)?;
            paint.glyph(Point { x: 1, y: 3 }, "L", 1, INK)?;
        }
        Ok(())
    }

    fn event(&mut self, event: &mut argand::Event<'_>, reply: &mut raw::ArgandEventReply) -> Result<(), NativeError> {
        let say = |text: String| self.log.0.borrow_mut().push(text);
        let at = event.local_position().map(|p| format!("{},{}", p.x, p.y)).unwrap_or_default();
        match event.kind() {
            raw::ARGAND_EVENT_KEY => {
                let key = event.key().unwrap();
                let name = char::from_u32(key.key).filter(char::is_ascii_graphic).map_or(format!("{:#x}", key.key), String::from);
                let state = match key.state {
                    raw::ARGAND_KEY_RELEASE => " up",
                    raw::ARGAND_KEY_REPEAT => " again",
                    _ => "",
                };
                say(format!("key {name}+{}{state}", key.modifiers));
                let own = key.key == raw::ARGAND_KEY_TAB as u32 || key.key == raw::ARGAND_KEY_ESCAPE as u32;
                reply.consume = own && self.greedy;
            }
            raw::ARGAND_EVENT_TEXT if self.types => {
                let text = event.text().unwrap_or("").to_owned();
                say(format!("text {text}"));
                self.typed.push_str(&text);
                reply.consume = true;
                reply.invalidate = raw::ARGAND_INVALIDATE_PAINT;
            }
            raw::ARGAND_EVENT_PASTE if self.types => {
                // An empty one asks whether text is wanted.
                let text = event.text().unwrap_or("").to_owned();
                if !text.is_empty() {
                    say(format!("paste {text}"));
                }
                reply.consume = true;
            }
            raw::ARGAND_EVENT_COPY => {
                event.copy("copied words")?;
                reply.consume = true;
            }
            raw::ARGAND_EVENT_POINTER_DOWN => {
                say(format!("down {at} b{}", event.pointer().unwrap().button));
                reply.consume = true;
                reply.capture = raw::ARGAND_CAPTURE_TAKE;
            }
            raw::ARGAND_EVENT_POINTER_UP => {
                say(format!("up {at}"));
                reply.consume = true;
            }
            raw::ARGAND_EVENT_POINTER_CANCEL => say("cancel".to_owned()),
            raw::ARGAND_EVENT_WHEEL if self.scrolls => {
                let wheel = event.wheel().unwrap();
                say(format!("wheel {},{}{}", wheel.dx, wheel.dy, if wheel.cells { " cells" } else { "" }));
                reply.consume = true;
            }
            _ => {}
        }
        Ok(())
    }
}

const ALL: MountOptions = MountOptions { enabled: true, focusable: true, hit_testable: true };

fn panel_of(board: Board) -> Panel {
    let mut tree = Tree::new().unwrap();
    let node = tree.mount(None, ALL, board).unwrap();
    // The focus can be on what has a place.
    tree.publish(Size { columns: 20, rows: 5 }).unwrap();
    tree.set_focus(Some(&node)).unwrap();
    Panel::new(tree, Options::default())
}

/// An egui without a window. It keeps the textures as a painter would.
struct Desk {
    ctx: egui::Context,
    time: f64,
    scale: f32,
    side: usize,
    store: HashMap<egui::TextureId, egui::ColorImage>,
    /// Pixels sent to textures in the last frame, without egui's own.
    sent: usize,
    out: Option<egui::PlatformOutput>,
    delay: std::time::Duration,
    shown: Vec<(egui::TextureId, egui::Rect)>,
    modifiers: Modifiers,
    told: Modifiers,
}

impl Desk {
    fn new() -> Self {
        Self {
            ctx: egui::Context::default(),
            time: 0.0,
            scale: 1.0,
            side: 2048,
            store: HashMap::new(),
            sent: 0,
            out: None,
            delay: std::time::Duration::ZERO,
            shown: Vec::new(),
            modifiers: Modifiers::NONE,
            told: Modifiers::NONE,
        }
    }

    fn frame(&mut self, mut events: Vec<Event>, ui: impl FnMut(&mut egui::Ui)) {
        // egui asks for one more frame after every event, so nothing is said where nothing happens.
        if std::mem::replace(&mut self.told, self.modifiers) != self.modifiers {
            events.insert(0, Event::ModifiersChanged(self.modifiers));
        }
        self.time += 0.02;
        let mut input = RawInput {
            screen_rect: Some(egui::Rect::from_min_size(Pos2::ZERO, ROOM)),
            time: Some(self.time),
            max_texture_side: Some(self.side),
            events,
            focused: true,
            ..Default::default()
        };
        input.viewports.entry(egui::ViewportId::ROOT).or_default().native_pixels_per_point = Some(self.scale);
        let mut out = self.ctx.run_ui(input, ui);
        self.sent = 0;
        for (id, deltas) in std::mem::take(&mut out.textures_delta.set) {
            for delta in deltas {
                let egui::ImageData::Color(image) = &delta.image;
                if id != egui::TextureId::default() {
                    self.sent += image.pixels().len();
                }
                match delta.pos {
                    None => drop(self.store.insert(id, (**image).clone())),
                    Some([x, y]) => {
                        let whole = self.store.get_mut(&id).expect("a part of a texture that is there");
                        for (n, line) in image.pixels().chunks(image.width()).enumerate() {
                            let from = (y + n) * whole.width() + x;
                            whole.pixels_mut()[from..from + line.len()].copy_from_slice(line);
                        }
                    }
                }
            }
        }
        for id in std::mem::take(&mut out.textures_delta.free) {
            self.store.remove(&id);
        }
        self.delay = out.viewport_output[&egui::ViewportId::ROOT].repaint_delay;
        self.shown.clear();
        for clipped in &out.shapes {
            if let egui::Shape::Rect(shape) = &clipped.shape {
                if let Some(brush) = &shape.brush {
                    self.shown.push((brush.fill_texture_id, shape.rect));
                }
            }
            if let egui::Shape::Mesh(mesh) = &clipped.shape {
                self.shown.push((mesh.texture_id, mesh.calc_bounds()));
            }
        }
        self.out = Some(out.platform_output);
    }

    /// The panel alone in the window.
    fn alone(&mut self, panel: &mut Panel, events: Vec<Event>) {
        self.frame(events, |ui| {
            egui::Frame::NONE.show(ui, |ui| panel.show(ui));
        });
        if let Some(error) = panel.take_error() {
            panic!("the panel refused: {error}");
        }
    }

    fn picture(&self) -> &egui::ColorImage {
        assert_eq!(self.shown.len(), 1);
        &self.store[&self.shown[0].0]
    }

    fn cell(&self, panel: &Panel) -> egui::Vec2 {
        let size = self.picture().resolution();
        vec2(size[0] as f32 / panel.size().columns as f32, size[1] as f32 / panel.size().rows as f32) / self.scale
    }

    /// The middle of a cell on the screen.
    fn middle(&self, panel: &Panel, x: i32, y: i32) -> Pos2 {
        self.shown[0].1.min + (vec2(x as f32, y as f32) + vec2(0.5, 0.5)) * self.cell(panel)
    }
}

fn key(key: Key, modifiers: Modifiers) -> Event {
    Event::Key { key, physical_key: None, pressed: true, repeat: false, modifiers }
}

fn up(k: Key) -> Event {
    Event::Key { key: k, physical_key: None, pressed: false, repeat: false, modifiers: Modifiers::NONE }
}

fn text(text: &str) -> Event {
    Event::Text(text.to_owned())
}

fn button(pos: Pos2, pressed: bool) -> Event {
    Event::PointerButton { pos, button: PointerButton::Primary, pressed, modifiers: Modifiers::NONE }
}

fn click(desk: &mut Desk, panel: &mut Panel, at: Pos2) {
    desk.alone(panel, vec![Event::PointerMoved(at)]);
    desk.alone(panel, vec![button(at, true)]);
    desk.alone(panel, vec![button(at, false)]);
}

fn stop(panel: &Panel) -> Option<i32> {
    panel.source().focus_stop().map(|(_, stop)| stop.data)
}

/// Two frames, one to be laid out and one to be under the pointer, and the focus.
fn ready(desk: &mut Desk, panel: &mut Panel, log: &Log) {
    desk.alone(panel, vec![]);
    let at = desk.middle(panel, 16, 1);
    click(desk, panel, at);
    log.take();
}

#[test]
fn it_fills_the_room_and_sends_only_what_changed() {
    let log = Log::default();
    let mut desk = Desk::new();
    let mut panel = panel_of(Board { types: true, ..Board::new(&log) });
    desk.alone(&mut panel, vec![]);
    let size = panel.size();
    assert!(size.columns >= 40 && size.rows >= 10, "{size:?}");
    let whole = desk.picture().pixels().len();
    assert_eq!(desk.sent, whole);
    ready(&mut desk, &mut panel, &log);

    desk.alone(&mut panel, vec![text("x")]);
    log.has(&["text x"]);
    assert!(desk.sent > 0 && desk.sent * 20 < whole, "{} of {whole} pixels for one letter", desk.sent);
    desk.alone(&mut panel, vec![text("y"), text("字"), text("e\u{301}")]);
    desk.alone(&mut panel, vec![]);
    assert_eq!(desk.sent, 0);
    let in_parts = desk.picture().clone();

    // The same drawn all at once, by a panel that has never seen it before.
    let mut again = Panel::new(panel.into_source(), Options::default());
    let mut fresh = Desk::new();
    fresh.alone(&mut again, vec![]);
    fresh.alone(&mut again, vec![]);
    let ground = Color32::from_rgb(INK.background.red, INK.background.green, INK.background.blue);
    assert_eq!(fresh.picture().resolution(), in_parts.resolution());
    let wrong = fresh.picture().pixels().iter().zip(in_parts.pixels()).filter(|(a, b)| a != b).count();
    assert_eq!(wrong, 0);
    assert!(in_parts.pixels().iter().any(|pixel| *pixel != ground), "there are letters");
}

#[test]
fn a_picture_that_stands_still_asks_for_nothing() {
    let log = Log::default();
    let mut desk = Desk::new();
    let mut panel = panel_of(Board::new(&log));
    for _ in 0..6 {
        desk.alone(&mut panel, vec![]);
    }
    let tree = panel.source();
    let asks = format!("pending {}, next {:?} at {}, {:?}", tree.pending(), tree.next_update(), panel.now(), desk.ctx.repaint_causes());
    assert_eq!(desk.delay, std::time::Duration::MAX, "{asks}");
    let node = panel.source().focus().unwrap();
    panel.source_mut().invalidate(&node, raw::ARGAND_INVALIDATE_PAINT).unwrap();
    desk.alone(&mut panel, vec![]);
    assert_eq!(desk.sent, 0, "painted once more, and nothing of it is new");
}

#[test]
fn a_scene_moves_by_its_own_clock() {
    // The second one repaints itself once in ten seconds, but what it paints goes by the time: the scene knows, and asks
    // for the next frame with nothing pending.
    for repaint in [16_666, 10_000_000] {
        let mut scene = argand::Scene::new(argand::SceneOptions::default()).unwrap();
        scene.register_stock().unwrap();
        let shade = format!(r#"{{"op":"shade","id":"background","background":"plasma","repaintUs":{repaint}}}"#);
        scene.command(&shade).unwrap();
        let mut desk = Desk::new();
        let mut panel = Panel::new(scene, Options::default());
        let mut looks = std::collections::HashSet::new();
        for _ in 0..30 {
            desk.frame(vec![], |ui| {
                egui::Frame::NONE.show(ui, |ui| panel.show(ui));
            });
            assert!(panel.take_error().is_none());
            assert!(desk.delay < std::time::Duration::from_secs(1), "it wakes egui by itself");
            looks.insert(format!("{:?}", desk.picture().pixels()));
        }
        assert!(looks.len() > 5, "{} pictures with a repaint in {repaint} us", looks.len());
        panel.options.reduced_motion = true;
        desk.frame(vec![], |ui| {
            egui::Frame::NONE.show(ui, |ui| panel.show(ui));
        });
        assert!(panel.take_error().is_none());
    }
}

#[test]
fn keys_and_text_arrive_once() {
    let log = Log::default();
    let mut desk = Desk::new();
    let mut panel = panel_of(Board { types: true, ..Board::new(&log) });
    ready(&mut desk, &mut panel, &log);
    let none = Modifiers::NONE;

    desk.alone(&mut panel, vec![key(Key::A, none), text("a"), up(Key::A)]);
    log.has(&["key a+0", "text a"]);
    desk.alone(&mut panel, vec![key(Key::A, Modifiers::SHIFT), text("A")]);
    log.has(&[&format!("key a+{}", raw::ARGAND_MOD_SHIFT as u32), "text A"]);
    // A dead key types nothing until the next one, and an input method says the word when it is done.
    desk.alone(&mut panel, vec![key(Key::Quote, none)]);
    log.has(&[]);
    desk.alone(&mut panel, vec![Event::Ime(egui::ImeEvent::Commit("日本".to_owned()))]);
    log.has(&["text 日本"]);
    // Alt makes another character on some keyboards: then that is what was typed.
    desk.alone(&mut panel, vec![key(Key::L, Modifiers::ALT), text("@"), up(Key::L)]);
    log.has(&["text @"]);
    desk.alone(&mut panel, vec![key(Key::L, Modifiers::ALT)]);
    log.has(&[&format!("key l+{}", raw::ARGAND_MOD_ALT as u32)]);
    desk.alone(&mut panel, vec![key(Key::D, Modifiers::CTRL), up(Key::D)]);
    log.has(&[&format!("key d+{}", raw::ARGAND_MOD_CONTROL as u32)]);
    desk.alone(&mut panel, vec![key(Key::F5, none), key(Key::ArrowLeft, none)]);
    log.has(&[&format!("key {:#x}+0", raw::ARGAND_KEY_F5 as u32), &format!("key {:#x}+0", raw::ARGAND_KEY_LEFT as u32)]);

    // A key that is let go is told only when it is asked for, and only when its press was told.
    panel.options.key_release = true;
    desk.alone(&mut panel, vec![key(Key::D, Modifiers::CTRL), up(Key::D), up(Key::E)]);
    log.has(&[&format!("key d+{}", raw::ARGAND_MOD_CONTROL as u32), "key d+0 up"]);
    // The tree knows then which are down, and when the window has no keys any more none is.
    desk.alone(&mut panel, vec![key(Key::D, Modifiers::CTRL)]);
    assert_eq!(panel.source().keys_down().iter().map(|held| held.key).collect::<Vec<_>>(), ['d' as u32]);
    desk.alone(&mut panel, vec![Event::WindowFocused(false)]);
    assert_eq!(panel.source().keys_down().iter().count(), 0);
    log.has(&[&format!("key d+{}", raw::ARGAND_MOD_CONTROL as u32), "key d+0 up"]);
    panel.options.key_release = false;
    desk.alone(&mut panel, vec![key(Key::D, Modifiers::CTRL), up(Key::D)]);
    assert_eq!(panel.source().keys_down().iter().count(), 0);
    log.has(&[&format!("key d+{}", raw::ARGAND_MOD_CONTROL as u32)]);
}

#[test]
fn copy_cut_and_paste_go_through_egui() {
    let log = Log::default();
    let mut desk = Desk::new();
    let mut panel = panel_of(Board { types: true, ..Board::new(&log) });
    ready(&mut desk, &mut panel, &log);
    desk.alone(&mut panel, vec![Event::Copy]);
    let copied = |desk: &Desk| {
        desk.out.as_ref().unwrap().commands.iter().any(|c| matches!(c, egui::OutputCommand::CopyText(t) if t == "copied words"))
    };
    assert!(copied(&desk));
    desk.alone(&mut panel, vec![Event::Paste("two\nlines".to_owned())]);
    log.has(&["paste two\nlines"]);
    // Nobody cuts here: the key itself arrives, which is what a shell wants of it.
    desk.modifiers = Modifiers::CTRL;
    desk.alone(&mut panel, vec![Event::Cut]);
    log.has(&[&format!("key x+{}", raw::ARGAND_MOD_CONTROL as u32)]);
    panel.options.clipboard = false;
    desk.alone(&mut panel, vec![Event::Copy]);
    assert!(!copied(&desk));
}

#[test]
fn tab_goes_through_the_panel_and_on() {
    let log = Log::default();
    let mut desk = Desk::new();
    let mut panel = panel_of(Board::new(&log));
    // egui's button, the panel, egui's button: where is the focus?
    let mut show = |desk: &mut Desk, panel: &mut Panel, events: Vec<Event>| {
        let mut on = "nothing";
        desk.frame(events, |ui| {
            egui::Frame::NONE.show(ui, |ui| {
                let first = ui.button("first");
                let room = ui.allocate_ui(vec2(300.0, 120.0), |ui| panel.show(ui)).inner;
                let last = ui.button("last");
                for (r, name) in [(&first, "first"), (&room, "panel"), (&last, "last")] {
                    if r.has_focus() {
                        on = name;
                    }
                }
            });
        });
        assert!(panel.take_error().is_none());
        (on, stop(panel))
    };
    let tab = || vec![key(Key::Tab, Modifiers::NONE)];
    let back = || vec![key(Key::Tab, Modifiers::SHIFT)];
    show(&mut desk, &mut panel, vec![]);
    show(&mut desk, &mut panel, vec![]);
    let settle = |desk: &mut Desk, panel: &mut Panel, show: &mut dyn FnMut(&mut Desk, &mut Panel, Vec<Event>) -> (&'static str, Option<i32>), events| {
        show(desk, panel, events);
        show(desk, panel, vec![])
    };
    let went: Vec<_> = (0..5).map(|_| settle(&mut desk, &mut panel, &mut show, tab())).collect();
    let all = [("first", None), ("panel", Some(0)), ("panel", Some(1)), ("panel", Some(2)), ("last", None)];
    assert_eq!(went, all);
    let went: Vec<_> = (0..4).map(|_| settle(&mut desk, &mut panel, &mut show, back())).collect();
    assert_eq!(went, [("panel", Some(2)), ("panel", Some(1)), ("panel", Some(0)), ("first", None)]);

    // A hurried hand: both keys in one frame, and in two with nothing between.
    let two = || vec![key(Key::Tab, Modifiers::NONE), key(Key::Tab, Modifiers::NONE)];
    show(&mut desk, &mut panel, tab());
    assert_eq!(settle(&mut desk, &mut panel, &mut show, tab()), ("panel", Some(1)));
    assert_eq!(settle(&mut desk, &mut panel, &mut show, vec![key(Key::Tab, Modifiers::SHIFT)]), ("panel", Some(0)));
    assert_eq!(settle(&mut desk, &mut panel, &mut show, two()), ("panel", Some(2)));

    // Enter presses what Tab is on, and Escape gives the keys back to egui.
    log.take();
    settle(&mut desk, &mut panel, &mut show, vec![key(Key::Enter, Modifiers::NONE)]);
    assert!(log.take().iter().any(|line| line.starts_with("down 1") && line.ends_with("b1")));
    assert_eq!(settle(&mut desk, &mut panel, &mut show, vec![key(Key::Escape, Modifiers::NONE)]).0, "nothing");

    // Off: one step, and the key never arrives.
    panel.options.tab = false;
    show(&mut desk, &mut panel, vec![]);
    log.take();
    let went: Vec<_> = (0..4).map(|_| settle(&mut desk, &mut panel, &mut show, tab()).0).collect();
    let at = went.iter().position(|on| *on == "panel").expect("a step");
    assert_eq!(went.iter().filter(|on| **on == "panel").count(), 1, "{went:?}");
    assert_eq!(went.get(at + 1).copied().unwrap_or("last"), "last");
    assert!(!log.take().iter().any(|line| line.contains(&format!("{:#x}", raw::ARGAND_KEY_TAB as u32))));
}

/// A checkbox has a look of its own for the focus. It must not keep it when egui's button has the focus.
#[test]
fn nothing_in_it_looks_focused_after_tab_went_on() {
    let mut scene = argand::Scene::new(argand::SceneOptions::default()).unwrap();
    scene.register_stock().unwrap();
    let lamp = r##"{"op":"checkbox","id":"lamp","label":"Lamp","checked":true,"focusable":true,"hitTestable":true,"style":{
        "normal":{"foreground":"#cfe3ff","background":"#0b1220"},"focused":{"foreground":"#ffffff","background":"#1d3350"},
        "engaged":{"foreground":"#0b1220","background":"#ffb86b"},"marks":{"checkboxOff":"o ","checkboxOn":"x "}}}"##;
    scene.command(&lamp.replace('\n', "")).unwrap();
    let mut desk = Desk::new();
    let mut panel = Panel::new(scene, Options::default());
    let mut show = |events: Vec<Event>| {
        let mut on = false;
        desk.frame(events, |ui| {
            ui.allocate_ui(vec2(300.0, 60.0), |ui| panel.show(ui));
            on = ui.button("next").has_focus();
        });
        assert!(panel.take_error().is_none());
        let own: Vec<_> = desk.store.iter().filter(|(id, _)| **id != egui::TextureId::default()).collect();
        assert_eq!(own.len(), 1);
        (on, own[0].1.pixels().to_vec())
    };
    let mut press = |events: Vec<Event>| {
        show(events);
        show(vec![]);
        show(vec![])
    };
    let before = press(vec![]);
    let on_it = press(vec![key(Key::Tab, Modifiers::NONE)]);
    assert!(!on_it.0 && on_it.1 != before.1, "Tab is seen on it");
    let after = press(vec![key(Key::Tab, Modifiers::NONE)]);
    assert!(after.0, "Tab went on to egui's button");
    assert!(after.1 == before.1, "it looks as before Tab came");
}

#[test]
fn arrows_and_escape_stay_in_the_panel_that_uses_them() {
    let log = Log::default();
    let mut desk = Desk::new();
    let mut panel = panel_of(Board { greedy: true, ..Board::new(&log) });
    ready(&mut desk, &mut panel, &log);
    for k in [Key::ArrowDown, Key::ArrowRight, Key::Escape, Key::ArrowUp] {
        desk.alone(&mut panel, vec![key(k, Modifiers::NONE)]);
        desk.alone(&mut panel, vec![]);
    }
    assert_eq!(log.take().len(), 4);
}

#[test]
fn the_mouse_hits_the_cell_it_is_on() {
    let log = Log::default();
    for scale in [1.0, 1.5, 2.0] {
        let mut desk = Desk { scale, ..Desk::new() };
        let mut panel = panel_of(Board::new(&log));
        ready(&mut desk, &mut panel, &log);
        let at = desk.middle(&panel, 7, 3);
        click(&mut desk, &mut panel, at);
        log.has(&["down 7,3 b1", "up 7,3"]);
        // Pulled out of the panel and let go there: the press ends in the panel.
        desk.alone(&mut panel, vec![button(at, true)]);
        desk.alone(&mut panel, vec![Event::PointerMoved(pos2(-50.0, -50.0)), button(pos2(-50.0, -50.0), false)]);
        log.has(&["down 7,3 b1", "up 0,0"]);
        // The window goes away under a press.
        desk.alone(&mut panel, vec![Event::PointerMoved(at)]);
        desk.alone(&mut panel, vec![button(at, true)]);
        desk.alone(&mut panel, vec![Event::WindowFocused(false)]);
        log.has(&["down 7,3 b1", "cancel"]);
    }
}

#[test]
fn a_hint_presses_its_key() {
    let log = Log::default();
    let mut board = Board::new(&log);
    board.hint = true;
    let (mut desk, mut panel) = (Desk::new(), panel_of(board));
    ready(&mut desk, &mut panel, &log);
    let at = desk.middle(&panel, 2, 5);
    click(&mut desk, &mut panel, at);
    log.has(&["key n+0"]);
    // Tab goes on to it after the three buttons, and Enter does the same.
    for _ in 0..4 {
        desk.alone(&mut panel, vec![key(Key::Tab, Modifiers::NONE)]);
    }
    log.take();
    desk.alone(&mut panel, vec![key(Key::Enter, Modifiers::NONE)]);
    assert!(log.take().contains(&"key n+0".to_owned()));

    // A mouse a row above it means what is there; a finger means the hint, unless the program wants it otherwise.
    let above = desk.middle(&panel, 2, 4);
    let touch = |phase| Event::Touch {
        device_id: egui::TouchDeviceId(1),
        id: egui::TouchId(1),
        phase,
        pos: above,
        force: None,
    };
    for (finger, size, pressed) in [(false, 44.0, false), (true, 44.0, true), (true, 0.0, false), (false, 44.0, false)] {
        panel.options.finger = size;
        let mut events = vec![Event::PointerMoved(above), button(above, true)];
        if finger {
            events.insert(0, touch(egui::TouchPhase::Start));
        }
        desk.alone(&mut panel, events);
        let mut events = vec![button(above, false)];
        if finger {
            events.insert(0, touch(egui::TouchPhase::End));
            events.push(Event::PointerGone);
        }
        desk.alone(&mut panel, events);
        let said = log.take();
        assert_eq!(said.contains(&"key n+0".to_owned()), pressed, "finger {finger}, {size}: {said:?}");
        assert_eq!(said.iter().any(|line| line.starts_with("down")), !pressed, "finger {finger}, {size}: {said:?}");
    }
}

#[test]
fn the_wheel_scrolls_the_panel_and_not_what_it_is_in() {
    for scrolls in [true, false] {
        let log = Log::default();
        let mut desk = Desk::new();
        let mut panel = panel_of(Board { scrolls, ..Board::new(&log) });
        let mut offset = 0.0;
        let mut show = |desk: &mut Desk, panel: &mut Panel, events: Vec<Event>| {
            desk.frame(events, |ui| {
                let area = egui::ScrollArea::vertical().show(ui, |ui| {
                    ui.allocate_ui(vec2(300.0, 100.0), |ui| panel.show(ui));
                    ui.allocate_space(vec2(10.0, 900.0));
                });
                offset = area.state.unclamped_offset().y;
            });
            offset
        };
        let over = pos2(60.0, 60.0);
        show(&mut desk, &mut panel, vec![Event::PointerMoved(over)]);
        show(&mut desk, &mut panel, vec![Event::PointerMoved(over)]);
        let turn = Event::MouseWheel {
            unit: egui::MouseWheelUnit::Line,
            source: egui::MouseWheelSource::Wheel,
            delta: vec2(0.0, -2.0),
            phase: egui::TouchPhase::Move,
            modifiers: Modifiers::NONE,
        };
        show(&mut desk, &mut panel, vec![turn]);
        let mut to = 0.0;
        for _ in 0..20 {
            to = show(&mut desk, &mut panel, vec![]);
        }
        assert_eq!(to == 0.0, scrolls, "scrolled the outside by {to}");
        let said = log.take();
        assert_eq!(said, if scrolls { vec!["wheel 0,2"] } else { vec![] });
    }
}

#[test]
fn a_finger_scrolls_by_cells_and_a_wheel_by_notches() {
    use egui::MouseWheelUnit::{Line, Page, Point};
    let log = Log::default();
    let mut desk = Desk::new();
    let mut panel = panel_of(Board { scrolls: true, ..Board::new(&log) });
    ready(&mut desk, &mut panel, &log);
    let at = desk.middle(&panel, 1, 3);
    desk.alone(&mut panel, vec![Event::PointerMoved(at)]);
    let row = desk.middle(&panel, 1, 4).y - at.y;
    let page = format!("wheel 0,{} cells", -(panel.size().rows as i32));
    for (unit, by, says) in [(Page, 1.0, page.as_str()), (Line, -1.0, "wheel 0,1"), (Point, -2.1 * row, "wheel 0,2 cells")] {
        let turn = Event::MouseWheel {
            unit,
            source: egui::MouseWheelSource::Wheel,
            delta: vec2(0.0, by),
            phase: egui::TouchPhase::Move,
            modifiers: Modifiers::NONE,
        };
        desk.alone(&mut panel, vec![turn]);
        let said = log.take();
        assert_eq!(said, [says], "{unit:?}");
    }
}

#[test]
fn a_link_opens_with_control_and_a_click() {
    for (link, opens) in [("https://example.org/a", true), ("file:///etc/hosts", false)] {
        for on in [true, false] {
            let log = Log::default();
            let mut desk = Desk::new();
            let mut panel = panel_of(Board { link: Some(link), ..Board::new(&log) });
            panel.options.links = on;
            ready(&mut desk, &mut panel, &log);
            let at = desk.middle(&panel, 1, 3);
            desk.alone(&mut panel, vec![Event::PointerMoved(at)]);
            let held = Modifiers::CTRL;
            desk.alone(
                &mut panel,
                vec![Event::PointerButton { pos: at, button: PointerButton::Primary, pressed: true, modifiers: held }],
            );
            let opened = desk.out.as_ref().unwrap().commands.iter().any(|c| matches!(c, egui::OutputCommand::OpenUrl(_)));
            assert_eq!(opened, on && opens, "{link}");
            assert_eq!(log.take().is_empty(), opened);
        }
    }
}

#[test]
fn a_picture_larger_than_a_texture_is_cut_in_pieces() {
    let log = Log::default();
    let mut desk = Desk { side: 1024, ..Desk::new() };
    let mut panel = panel_of(Board { types: true, ..Board::new(&log) });
    panel.options.cell = Some(Size { columns: 10, rows: 20 });
    panel.options.size = Some(Size { columns: 150, rows: 60 });
    desk.alone(&mut panel, vec![]);
    assert_eq!(panel.size(), Size { columns: 150, rows: 60 });
    assert_eq!(desk.shown.len(), 4);
    let area: usize = desk.shown.iter().map(|(id, _)| desk.store[id].pixels().len()).sum();
    assert_eq!(area, 1500 * 1200);
    assert!(desk.shown.iter().all(|(id, _)| desk.store[id].width() <= 1024 && desk.store[id].height() <= 1024));
    // Fewer cells again: the pieces that are not needed go away.
    panel.options.size = Some(Size { columns: 20, rows: 5 });
    desk.alone(&mut panel, vec![]);
    desk.alone(&mut panel, vec![]);
    assert_eq!(desk.shown.len(), 1);
    assert_eq!(desk.store.keys().filter(|id| **id != egui::TextureId::default()).count(), 1);
}

#[test]
fn it_can_only_be_looked_at() {
    let log = Log::default();
    let mut desk = Desk::new();
    let mut panel = panel_of(Board { types: true, ..Board::new(&log) });
    panel.options.view_only = true;
    ready(&mut desk, &mut panel, &log);
    let at = desk.middle(&panel, 2, 0);
    click(&mut desk, &mut panel, at);
    desk.alone(&mut panel, vec![key(Key::A, Modifiers::NONE), text("a")]);
    log.has(&[]);
}

#[test]
fn an_input_method_is_told_where_the_text_goes() {
    let log = Log::default();
    for types in [true, false] {
        let mut desk = Desk::new();
        let mut panel = panel_of(Board { types, ..Board::new(&log) });
        ready(&mut desk, &mut panel, &log);
        desk.alone(&mut panel, vec![]);
        assert_eq!(desk.out.as_ref().unwrap().ime.is_some(), types);
    }
}

#[test]
fn it_goes_on_after_something_was_refused() {
    struct Broken(Tree, bool);
    // A source of one's own: everything is the tree's, but a frame can fail.
    impl argand_egui::Source for Broken {
        fn advance(&mut self, now: u64, motion: raw::ArgandMotionPolicy) -> Result<(), argand_egui::Error> {
            argand_egui::Source::advance(&mut self.0, now, motion)
        }
        fn pending(&self) -> bool {
            true
        }
        fn next_update(&self) -> Option<u64> {
            None
        }
        fn publish(&mut self, size: Size) -> Result<(), argand_egui::Error> {
            if self.1 {
                return Err("no paper".into());
            }
            argand_egui::Source::publish(&mut self.0, size)
        }
        fn frame(&self) -> Option<argand::Frame<'_>> {
            self.0.frame()
        }
        fn damage(&self) -> Result<argand::Damage, argand_egui::Error> {
            argand_egui::Source::damage(&self.0)
        }
        fn dispatch(
            &mut self,
            at: u64,
            input: argand::Input<'_>,
            policy: argand::DispatchPolicy<'_>,
        ) -> Result<argand_egui::Answer, argand_egui::Error> {
            argand_egui::Source::dispatch(&mut self.0, at, input, policy)
        }
        fn copied(&self) -> &str {
            self.0.copied()
        }
        fn takes_text(&mut self) -> Result<bool, argand_egui::Error> {
            Ok(false)
        }
        fn focused(&self) -> Option<Rect> {
            None
        }
        fn focus_options(&self) -> argand::FocusOptions {
            self.0.focus_options()
        }
        fn set_focus_options(&mut self, options: &argand::FocusOptions) -> Result<(), argand_egui::Error> {
            argand_egui::Source::set_focus_options(&mut self.0, options)
        }
        fn focus_outside(&mut self) -> Result<(), argand_egui::Error> {
            argand_egui::Source::focus_outside(&mut self.0)
        }
        fn set_cell_pixels(&mut self, cell: Size) -> Result<(), argand_egui::Error> {
            argand_egui::Source::set_cell_pixels(&mut self.0, cell)
        }
        fn text(&self) -> String {
            String::new()
        }
    }
    let mut tree = Tree::new().unwrap();
    tree.mount(None, ALL, Board::new(&Log::default())).unwrap();
    let mut desk = Desk::new();
    let mut panel = Panel::new(Broken(tree, true), Options { name: "broken".to_owned(), ..Options::default() });
    let show = |desk: &mut Desk, panel: &mut Panel<Broken>| {
        desk.frame(vec![], |ui| {
            egui::Frame::NONE.show(ui, |ui| panel.show(ui));
        });
    };
    show(&mut desk, &mut panel);
    assert_eq!(panel.take_error().unwrap().to_string(), "no paper");
    assert!(panel.take_error().is_none());
    assert!(desk.shown.is_empty());
    panel.source_mut().1 = false;
    show(&mut desk, &mut panel);
    assert!(panel.take_error().is_none());
    assert_eq!(desk.shown.len(), 1);
}

/// The example's own scene, as high as a large window makes it: the big number is in shape, and in the middle.
#[test]
fn the_number_of_the_bay_keeps_its_shape() {
    let mut scene = argand::Scene::new(argand::SceneOptions::default()).unwrap();
    scene.register_stock().unwrap();
    let bay = include_str!("../example/src/bay.json").replace(r#"{"op": "throw-bottle"}"#, r#"{"op": "set", "path": "/tide", "value": 0}"#);
    scene.command(&bay).unwrap();
    for (columns, rows) in [(72, 22), (72, 40), (100, 60)] {
        let frame = scene.render(Size { columns, rows }).unwrap();
        let (mut top, mut bottom, mut left, mut right) = (i32::MAX, 0, i32::MAX, 0);
        for y in 0..rows as i32 {
            for x in 0..columns as i32 {
                let cell = frame.cell(Point { x, y }).unwrap();
                if !cell.glyph.trim().is_empty() && cell.style.foreground == Rgba::opaque(0xff, 0xb8, 0x6b) {
                    (top, bottom, left, right) = (top.min(y), bottom.max(y), left.min(x), right.max(x));
                }
            }
        }
        // Two digits of eight cells and their gap, nine rows high; the panel around them ends six rows above the last.
        assert!(left >= 6 && right <= 23 && (7..=10).contains(&(bottom - top + 1)), "{columns}x{rows}: {left}-{right}, {top}-{bottom}");
        let (above, below) = (top - 5, rows as i32 - 8 - bottom);
        assert!((above - below).abs() <= 2, "{columns}x{rows}: {above} above, {below} below");
    }
}
