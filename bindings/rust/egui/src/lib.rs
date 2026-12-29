//! Argand in an egui program.
//!
//! ```no_run
//! # fn main() -> Result<(), Box<dyn std::error::Error>> {
//! # let ui: &mut egui::Ui = unimplemented!();
//! let mut tree = argand::Tree::new()?;
//! // ... mount what you like in it ...
//! let mut panel = argand_egui::Panel::new(tree, argand_egui::Options::default());
//! // and in every egui frame, wherever it should be:
//! panel.show(ui);
//! # Ok(()) }
//! ```
//!
//! A [`Panel`] takes the room that is left in the [`egui::Ui`], draws a
//! [`Tree`](argand::Tree) or a [`Scene`](argand::Scene) in it and gives it the
//! keys, the text, the mouse, the wheel and the clipboard. It asks egui for
//! another frame only when the picture changes by itself, so a picture that
//! stands still costs nothing. The letters are those of your egui program.
//!
//! It draws into egui's own textures and sends only the cells that changed, so it
//! runs with wgpu, with glow and with any painter of your own.
//!
//! **Tab** goes from one thing to the next in the panel, in reading order, and at
//! the end on to egui's next widget; Shift+Tab goes back the same way. A
//! component that needs Tab for itself keeps it (`Tree::set_tab`), and
//! [`Options::tab`] makes the whole panel one step.
//!
//! When you change the tree outside of `show`, tell egui: `ctx.request_repaint()`.

mod ink;
mod keys;
mod source;

pub use argand;
pub use source::{Answer, Source};

use argand::{raw, DispatchPolicy, Input, Point, Rect, Rgba, Size, Tree};
use egui::{
    pos2, vec2, Color32, ColorImage, Event, EventFilter, FocusDirection, FontId, ImeEvent, Key, PointerButton, Pos2,
    Sense, TextureHandle, TextureOptions, Vec2,
};
use std::sync::atomic::{AtomicU64, Ordering};

/// What can go wrong in a panel: whatever the tree or the scene refused.
pub type Error = Box<dyn std::error::Error>;

/// How a panel looks and behaves. They can change while it runs:
/// [`Panel::options`] is read at every frame.
#[derive(Clone, Debug, PartialEq)]
pub struct Options {
    /// The letters. A cell is as wide as an M and as high as a line of them.
    pub font: FontId,
    /// A cell in pixels of the screen, instead of the font's.
    pub cell: Option<Size>,
    /// How many cells there are. `None` takes as many as fit.
    pub size: Option<Size>,
    /// What is behind everything, and round the cells where they do not fill the panel.
    pub matte: Color32,
    /// Tab goes through what the panel draws. Off, the panel is one step for Tab and never sees the key.
    pub tab: bool,
    /// Copied text goes on the clipboard, and the keys for copy, cut and select all work.
    pub clipboard: bool,
    /// Ctrl and a click, or the command key and a click, opens a link in the browser.
    pub links: bool,
    /// Tell the tree when a key is let go.
    pub key_release: bool,
    /// How many rows a notch of the wheel is worth.
    pub wheel_scale: f32,
    /// How large each hint of a key is for a finger, in points, however small it is drawn. A mouse has to hit it.
    /// Zero: a finger has to hit it too.
    pub finger: f32,
    /// Show movement as its last picture.
    pub reduced_motion: bool,
    /// Only show: no keys and no mouse.
    pub view_only: bool,
    /// What a screen reader calls the panel.
    pub name: String,
}

impl Default for Options {
    fn default() -> Self {
        Self {
            font: FontId::monospace(14.0),
            cell: None,
            size: None,
            matte: Color32::BLACK,
            tab: true,
            clipboard: true,
            links: true,
            key_release: false,
            wheel_scale: 1.0,
            finger: raw::ARGAND_FINGER_PIXELS as f32,
            reduced_motion: false,
            view_only: false,
            name: "Argand".to_owned(),
        }
    }
}

struct Tile {
    /// The cells it shows.
    cells: Rect,
    texture: TextureHandle,
}

/// A tree or a scene in an egui program.
pub struct Panel<S: Source = Tree> {
    /// How it looks and behaves.
    pub options: Options,
    source: S,
    salt: u64,
    pen: ink::Pen,
    tiles: Vec<Tile>,
    size: Size,
    generation: u64,
    matte: Rgba,
    began: Option<(f64, u64)>,
    now: u64,
    frame: Option<(egui::ViewportId, u64)>,
    buttons: u32,
    held: Vec<(Key, u32)>,
    /// The source knows that keys are let go.
    releases: bool,
    pointer: Option<Point>,
    /// The pointer is a finger.
    finger: bool,
    wheel: Vec2,
    wheel_used: bool,
    focused: bool,
    error: Option<Error>,
}

/// What one `show` learns while it hands out the input.
struct Pass {
    rect: egui::Rect,
    /// The upper left corner of the cells, on a whole pixel.
    origin: Pos2,
    /// A cell in points.
    cell: Vec2,
    under: bool,
    focused: bool,
    pressed: bool,
    changed: bool,
    from_global: Option<egui::emath::TSTransform>,
}

impl Pass {
    fn local(&self, at: Pos2) -> Pos2 {
        self.from_global.map_or(at, |t| t * at)
    }

    fn cell_at(&self, at: Pos2, size: Size) -> Point {
        let at = (self.local(at) - self.origin) / self.cell;
        let inside = |v: f32, count: u32| v.floor().clamp(0.0, count.saturating_sub(1) as f32) as i32;
        Point { x: inside(at.x, size.columns), y: inside(at.y, size.rows) }
    }
}

impl<S: Source> Panel<S> {
    pub fn new(source: S, options: Options) -> Self {
        static PANELS: AtomicU64 = AtomicU64::new(0);
        Self {
            options,
            source,
            salt: PANELS.fetch_add(1, Ordering::Relaxed),
            pen: ink::Pen::new(),
            tiles: Vec::new(),
            size: Size { columns: 0, rows: 0 },
            generation: 0,
            matte: Rgba::default(),
            began: None,
            now: 0,
            frame: None,
            buttons: 0,
            held: Vec::new(),
            releases: false,
            pointer: None,
            finger: false,
            wheel: Vec2::ZERO,
            wheel_used: false,
            focused: false,
            error: None,
        }
    }

    /// The tree or the scene.
    pub fn source(&self) -> &S {
        &self.source
    }

    /// To change what is shown. Outside of an egui frame, `ctx.request_repaint()` afterwards.
    pub fn source_mut(&mut self) -> &mut S {
        &mut self.source
    }

    pub fn into_source(self) -> S {
        self.source
    }

    /// The panel's time in microseconds, which the tree's animations go by.
    pub fn now(&self) -> u64 {
        self.now
    }

    /// The panel's cells.
    pub fn size(&self) -> Size {
        self.size
    }

    /// The last thing that was refused, once. The panel goes on with the frame it has.
    pub fn take_error(&mut self) -> Option<Error> {
        self.error.take()
    }

    fn keep<T>(&mut self, result: Result<T, Error>) -> Option<T> {
        match result {
            Ok(value) => Some(value),
            Err(error) => {
                self.error = Some(error);
                None
            }
        }
    }

    /// Draw the panel in the room that is left, and give it its input. The
    /// response is `changed` when something in the panel used a key, text or the mouse.
    pub fn show(&mut self, ui: &mut egui::Ui) -> egui::Response {
        let ctx = ui.ctx().clone();
        let scale = ctx.pixels_per_point();
        let mut whole = self.pen.prepare(&ctx, &self.options.font, self.options.cell);
        let pixels = self.pen.cell;
        let cell = vec2(pixels[0] as f32, pixels[1] as f32) / scale;

        let room = ui.available_size();
        let fits = |room: f32, cell: f32, else_: u32| {
            if room.is_finite() {
                // A room that is as large as its cells holds them all, whatever the last bit of the division says.
                ((room / cell + 0.001).floor().max(1.0) as u32).min(4096)
            } else {
                else_
            }
        };
        let size = match self.options.size {
            Some(size) => Size { columns: size.columns.max(1), rows: size.rows.max(1) },
            None => Size { columns: fits(room.x, cell.x, 80), rows: fits(room.y, cell.y, 24) },
        };
        let mut wanted = vec2(size.columns as f32 * cell.x, size.rows as f32 * cell.y);
        if self.options.size.is_none() {
            wanted = vec2(
                if room.x.is_finite() { room.x.max(wanted.x) } else { wanted.x },
                if room.y.is_finite() { room.y.max(wanted.y) } else { wanted.y },
            );
        }
        let rect = ui.allocate_space(wanted).1;
        let id = ui.make_persistent_id(("argand-egui", self.salt));

        // The time goes on in every frame, but the input of a frame is handed out once, also when egui lays it out twice.
        let time = ctx.input(|i| i.time);
        let (began, start) = *self.began.get_or_insert((time, self.source.clock()));
        self.now = self.now.max(start + ((time - began).max(0.0) * 1e6) as u64).max(self.source.clock());
        let motion = if self.options.reduced_motion { raw::ARGAND_MOTION_REDUCED } else { raw::ARGAND_MOTION_FULL };
        let advanced = self.source.advance(self.now, motion);
        self.keep(advanced);

        let mut focus = self.source.focus_options();
        if focus.leaves != self.options.tab {
            focus.leaves = self.options.tab;
            let set = self.source.set_focus_options(&focus);
            self.keep(set);
        }

        let releases = self.options.key_release && !self.options.view_only;
        if self.releases != releases {
            self.release_keys();
            self.releases = releases;
            let set = self.source.set_key_releases(releases);
            self.keep(set);
        }

        let this = (ctx.viewport_id(), ctx.cumulative_frame_nr());
        let first = self.frame != Some(this);
        self.frame = Some(this);
        let round = |v: f32| (v * scale).round() / scale;
        let before = ctx.read_response(id);
        let mut pass = Pass {
            rect,
            origin: pos2(round(rect.min.x), round(rect.min.y)),
            cell,
            under: before.is_some_and(|r| r.contains_pointer()),
            focused: ctx.memory(|m| m.has_focus(id)),
            pressed: false,
            changed: false,
            from_global: ctx.layer_transform_from_global(ui.layer_id()),
        };
        let active = !self.options.view_only && ui.is_enabled();
        if active && first {
            if self.size.columns == 0 {
                self.size = size;
            }
            self.input(&ctx, id, ui.layer_id(), &mut pass);
        } else if !active {
            self.let_go(raw::ARGAND_CANCEL_HOST);
        }

        // egui moves the focus here: after the keys, so that a Tab nobody used goes on from this widget.
        let sense = if self.options.view_only { Sense::hover() } else { Sense::click_and_drag() };
        let mut response = ui.interact(rect, id, sense);
        if pass.pressed {
            response.request_focus();
        }
        let has = active && ctx.memory(|m| m.has_focus(id));
        if has && !self.focused && !pass.focused {
            // Tab came here from the widget before.
            self.enter(&ctx, &mut pass);
        } else if !has && self.focused {
            let out = self.source.focus_outside();
            self.keep(out);
            self.release_keys();
        }
        self.focused = has;
        if has {
            let all = EventFilter {
                tab: self.options.tab,
                horizontal_arrows: true,
                vertical_arrows: true,
                escape: true,
            };
            ctx.memory_mut(|m| m.set_focus_lock_filter(id, all));
        }

        if ui.is_rect_visible(rect) {
            self.publish(size, pixels);
            let matte = self.options.matte;
            let matte = Rgba { red: matte.r(), green: matte.g(), blue: matte.b(), alpha: 255 };
            whole |= matte != self.matte;
            self.matte = matte;
            self.draw(&ctx, whole);
            let painter = ui.painter_at(rect);
            painter.rect_filled(rect, 0.0, self.options.matte.to_opaque());
            for tile in &self.tiles {
                let from = pass.origin + vec2(tile.cells.origin.x as f32, tile.cells.origin.y as f32) * cell;
                let size = vec2(tile.cells.size.columns as f32, tile.cells.size.rows as f32) * cell;
                let uv = egui::Rect::from_min_max(pos2(0.0, 0.0), pos2(1.0, 1.0));
                painter.image(tile.texture.id(), egui::Rect::from_min_size(from, size), uv, Color32::WHITE);
            }
            if self.source.pending() {
                ctx.request_repaint();
            } else if let Some(at) = self.source.next_update() {
                ctx.request_repaint_after(std::time::Duration::from_micros(at.saturating_sub(self.now)));
            }
            if has {
                self.offer_text(&ctx, &pass, ui.layer_id());
            }
        }

        if pass.changed {
            response.mark_changed();
        }
        let (name, enabled) = (&self.options.name, ui.is_enabled());
        response.widget_info(|| {
            let mut info = egui::WidgetInfo::labeled(egui::Role::Terminal, enabled, name);
            info.current_text_value = Some(self.source.text());
            info
        });
        response
    }

    // ---- input ---------------------------------------------------------------------------------------------------

    /// Give it an input, and the key a hint was pressed for, as if it had been typed.
    fn give(&mut self, ctx: &egui::Context, input: Input<'_>, pass: &mut Pass) -> bool {
        let used = self.give_one(ctx, input, pass);
        while let Some((key, text)) = self.source.take_pressed_key() {
            self.give_one(ctx, Input::Key { key, text: &text }, pass);
        }
        used
    }

    /// egui says that a finger is there before it says what its pointer does.
    fn aim(&mut self, events: &[Event], cell: Vec2) {
        if events.iter().any(|event| matches!(event, Event::Touch { .. })) {
            self.finger = true;
        } else if events.iter().any(|event| matches!(event, Event::PointerMoved(_) | Event::PointerButton { .. })) {
            self.finger = false;
        }
        let finger = if self.finger { self.options.finger } else { 0.0 };
        let done = self.source.set_finger_size(argand::finger_cells(finger.into(), cell.x.into(), cell.y.into()));
        self.keep(done);
    }

    fn give_one(&mut self, ctx: &egui::Context, input: Input<'_>, pass: &mut Pass) -> bool {
        let policy = DispatchPolicy { traverse_focus: self.options.tab, clipboard: self.options.clipboard, ..Default::default() };
        let answer = self.source.dispatch(self.now, input, policy);
        let Some(answer) = self.keep(answer) else { return false };
        if answer.copied && self.options.clipboard {
            ctx.copy_text(self.source.copied().to_owned());
        }
        pass.changed |= answer.consumed;
        answer.consumed
    }

    fn give_key(&mut self, ctx: &egui::Context, key: u32, held: u32, state: raw::ArgandKeyState, text: &str, pass: &mut Pass) -> bool {
        let key = raw::ArgandKeyInput { key, modifiers: held, state, place: 0 };
        self.give(ctx, Input::Key { key, text }, pass)
    }

    /// Tab brought the focus here from egui's widget before or after this one.
    fn enter(&mut self, ctx: &egui::Context, pass: &mut Pass) {
        let held = match ctx.memory(|m| m.focused_via()) {
            Some(FocusDirection::Next) => 0,
            Some(FocusDirection::Previous) => raw::ARGAND_MOD_SHIFT as u32,
            _ => return,
        };
        let out = self.source.focus_outside();
        self.keep(out);
        if self.options.tab {
            self.give_key(ctx, raw::ARGAND_KEY_TAB as u32, held, raw::ARGAND_KEY_PRESS, "", pass);
            if self.releases {
                self.give_key(ctx, raw::ARGAND_KEY_TAB as u32, held, raw::ARGAND_KEY_RELEASE, "", pass);
            }
        }
    }

    fn input(&mut self, ctx: &egui::Context, id: egui::Id, layer: egui::LayerId, pass: &mut Pass) {
        let (events, held_now) = ctx.input(|i| (i.events.clone(), i.modifiers));
        self.aim(&events, pass.cell);
        if pass.focused {
            if !self.focused {
                self.enter(ctx, pass);
            }
            // The arrows, Escape and Tab are the panel's: what it does not use is put back below.
            let on = ctx.memory(|m| m.focused_via());
            if on.is_some() && (self.options.tab || !events.iter().any(is_tab)) {
                ctx.memory_mut(|m| m.move_focus(FocusDirection::None));
            }
        }
        let mut skip = false;
        for (n, event) in events.iter().enumerate() {
            if std::mem::take(&mut skip) {
                continue;
            }
            match event {
                Event::Key { key, pressed, repeat, modifiers, .. } => {
                    if !pressed {
                        self.key_up(ctx, *key, keys::modifiers(*modifiers), pass);
                        continue;
                    }
                    if !pass.focused || (*key == Key::Tab && !self.options.tab) {
                        continue;
                    }
                    let text = match events.get(n + 1) {
                        Some(Event::Text(text)) => Some(text.as_str()),
                        _ => None,
                    };
                    let (used, took) = self.key_down(ctx, *key, *repeat, *modifiers, text, pass);
                    skip = took;
                    if used {
                        continue;
                    }
                    match key {
                        Key::Tab if !modifiers.ctrl && !modifiers.alt && !modifiers.mac_cmd => {
                            let on = if modifiers.shift { FocusDirection::Previous } else { FocusDirection::Next };
                            ctx.memory_mut(|m| m.move_focus(on));
                            // The rest of this frame's keys are for the widget that has the focus next.
                            pass.focused = false;
                        }
                        Key::Escape if !modifiers.any() => {
                            ctx.memory_mut(|m| m.surrender_focus(id));
                            pass.focused = false;
                        }
                        _ => {}
                    }
                }
                Event::Text(text) | Event::Ime(ImeEvent::Commit(text)) if pass.focused && !text.is_empty() => {
                    self.give(ctx, Input::Text(text), pass);
                }
                Event::Paste(text) if pass.focused => {
                    self.give(ctx, Input::Paste(text), pass);
                }
                // egui takes these keys for itself: a component that wants the chord, such as a shell's interrupt, still gets it.
                Event::Copy if pass.focused => {
                    if !self.give(ctx, Input::Copy, pass) && held_now.ctrl {
                        self.give_key(ctx, 'c' as u32, raw::ARGAND_MOD_CONTROL as u32, raw::ARGAND_KEY_PRESS, "", pass);
                        self.hold(Key::C, 'c' as u32);
                    }
                }
                Event::Cut if pass.focused => {
                    if !self.give(ctx, Input::Cut, pass) && held_now.ctrl {
                        self.give_key(ctx, 'x' as u32, raw::ARGAND_MOD_CONTROL as u32, raw::ARGAND_KEY_PRESS, "", pass);
                        self.hold(Key::X, 'x' as u32);
                    }
                }
                Event::PointerMoved(at) => {
                    // Of a run of moves the last one counts.
                    if !matches!(events.get(n + 1), Some(Event::PointerMoved(_))) {
                        self.moved(ctx, *at, keys::modifiers(held_now), pass);
                    }
                }
                Event::PointerButton { pos, button, pressed, modifiers } => {
                    self.button(ctx, *pos, *button, *pressed, *modifiers, layer, pass);
                }
                Event::MiddleClickPaste { text, .. } if pass.under && pass.focused => {
                    self.give(ctx, Input::Paste(text), pass);
                }
                Event::MouseWheel { unit, delta, modifiers, .. } if pass.under => {
                    self.wheel(ctx, *unit, *delta, keys::modifiers(*modifiers), pass);
                }
                Event::PointerGone => self.left(ctx, pass),
                Event::WindowFocused(false) => {
                    self.let_go(raw::ARGAND_CANCEL_FOCUS_LOSS);
                    self.release_keys();
                }
                _ => {}
            }
        }
        if !pass.under && self.buttons == 0 {
            self.left(ctx, pass);
        }
        if self.wheel_used && pass.under {
            // The panel scrolled: whatever it is in does not.
            ctx.input_mut(|i| i.smooth_scroll_delta = Vec2::ZERO);
        } else {
            self.wheel_used = false;
        }
    }

    /// Whether it was used, and whether the text after it went with it.
    fn key_down(
        &mut self,
        ctx: &egui::Context,
        key: Key,
        repeat: bool,
        modifiers: egui::Modifiers,
        text: Option<&str>,
        pass: &mut Pass,
    ) -> (bool, bool) {
        let mut held = keys::modifiers(modifiers);
        let commands = modifiers.ctrl || modifiers.mac_cmd;
        let state = if repeat { raw::ARGAND_KEY_REPEAT } else { raw::ARGAND_KEY_PRESS };
        let typed = text.and_then(keys::single);
        let mut own = "";
        let code = if let Some(code) = keys::named(key) {
            code
        } else if let (Some(letter), false) = (typed, commands || modifiers.alt) {
            own = text.unwrap_or("");
            let (code, with) = keys::chord(letter, held);
            held = with;
            code
        } else {
            // With Alt a layout may make another character, and that is what was meant.
            let symbol = keys::symbol(key);
            let same = typed.is_none() || typed.map(|c| c.to_ascii_lowercase()) == symbol;
            let chord = commands || modifiers.alt;
            match symbol {
                Some(letter) if chord && text.is_none_or(|_| typed.is_some()) && same => {
                    let (code, with) = keys::chord(letter, held);
                    held = with;
                    code
                }
                // A key that waits for the next one, or that an input method kept, types nothing; other text follows by itself.
                _ => return (true, false),
            }
        };
        let used = self.give_key(ctx, code, held, state, own, pass);
        self.hold(key, code);
        (used, !own.is_empty() || (typed.is_some() && keys::named(key).is_none()))
    }

    /// The key went down, and is let go later.
    fn hold(&mut self, key: Key, code: u32) {
        if self.releases && !self.held.iter().any(|(k, _)| *k == key) {
            self.held.push((key, code));
        }
    }

    fn key_up(&mut self, ctx: &egui::Context, key: Key, held: u32, pass: &mut Pass) {
        if let Some(at) = self.held.iter().position(|(k, _)| *k == key) {
            let (_, code) = self.held.swap_remove(at);
            self.give_key(ctx, code, held, raw::ARGAND_KEY_RELEASE, "", pass);
        }
    }

    fn release_keys(&mut self) {
        for (_, code) in std::mem::take(&mut self.held) {
            let key = raw::ArgandKeyInput { key: code, modifiers: 0, state: raw::ARGAND_KEY_RELEASE, place: 0 };
            let done = self.source.dispatch(self.now, Input::Key { key, text: "" }, DispatchPolicy::default());
            self.keep(done);
        }
    }

    fn pointer_input(&self, at: Point, button: u32, held: u32) -> raw::ArgandPointerInput {
        raw::ArgandPointerInput {
            id: 0,
            position: at,
            button,
            pressed: self.buttons,
            has_position: true,
            modifiers: held,
            kind: if self.finger { raw::ARGAND_POINTER_FINGER } else { raw::ARGAND_POINTER_MOUSE },
            pressure: 0.0,
            dx: 0.0,
            dy: 0.0,
        }
    }

    fn moved(&mut self, ctx: &egui::Context, at: Pos2, held: u32, pass: &mut Pass) {
        if !pass.under && self.buttons == 0 {
            return;
        }
        let at = pass.cell_at(at, self.size);
        if self.pointer != Some(at) {
            self.pointer = Some(at);
            let input = self.pointer_input(at, 0, held);
            self.give(ctx, Input::PointerMove(input), pass);
        }
    }

    /// The pointer is over something else.
    fn left(&mut self, ctx: &egui::Context, pass: &mut Pass) {
        if let Some(at) = self.pointer.take() {
            let input = raw::ArgandPointerInput { has_position: false, ..self.pointer_input(at, 0, 0) };
            self.give(ctx, Input::PointerMove(input), pass);
        }
    }

    #[allow(clippy::too_many_arguments)]
    fn button(
        &mut self,
        ctx: &egui::Context,
        pos: Pos2,
        button: PointerButton,
        down: bool,
        modifiers: egui::Modifiers,
        layer: egui::LayerId,
        pass: &mut Pass,
    ) {
        let bit = match button {
            PointerButton::Primary => raw::ARGAND_BUTTON_PRIMARY,
            PointerButton::Middle => raw::ARGAND_BUTTON_MIDDLE,
            PointerButton::Secondary => raw::ARGAND_BUTTON_SECONDARY,
            PointerButton::Extra1 => raw::ARGAND_BUTTON_8,
            PointerButton::Extra2 => raw::ARGAND_BUTTON_9,
        } as u32;
        let held = keys::modifiers(modifiers);
        let at = pass.cell_at(pos, self.size);
        if down {
            let inside = pass.under && pass.rect.contains(pass.local(pos)) && ctx.memory(|m| m.allows_interaction(layer));
            if !inside || self.buttons & bit != 0 {
                return;
            }
            pass.pressed = true;
            pass.focused = true;
            if button == PointerButton::Primary && (modifiers.ctrl || modifiers.mac_cmd) && self.open_link(ctx, at) {
                return;
            }
            self.pointer = Some(at);
            self.buttons |= bit;
            let input = self.pointer_input(at, bit, held);
            self.give(ctx, Input::PointerDown(input), pass);
        } else if self.buttons & bit != 0 {
            self.pointer = Some(at);
            self.buttons &= !bit;
            let input = self.pointer_input(at, bit, held);
            self.give(ctx, Input::PointerUp(input), pass);
        }
    }

    fn open_link(&self, ctx: &egui::Context, at: Point) -> bool {
        if !self.options.links {
            return false;
        }
        let Some(frame) = self.source.frame() else { return false };
        let Ok(cell) = frame.cell(at) else { return false };
        let safe = ["https://", "http://", "mailto:"].iter().any(|start| cell.link.starts_with(start));
        if safe {
            ctx.open_url(egui::OpenUrl::new_tab(cell.link));
        }
        safe
    }

    fn wheel(&mut self, ctx: &egui::Context, unit: egui::MouseWheelUnit, delta: Vec2, held: u32, pass: &mut Pass) {
        let notch = self.options.wheel_scale;
        // egui tells how far the page moves; the tree wants to know where the reader goes.
        let by = -match unit {
            egui::MouseWheelUnit::Line => delta * notch,
            egui::MouseWheelUnit::Page => delta * vec2(self.size.columns as f32, self.size.rows as f32),
            egui::MouseWheelUnit::Point => delta / pass.cell * notch,
        };
        self.wheel += by;
        if !self.wheel.is_finite() {
            self.wheel = Vec2::ZERO;
        }
        let steps = vec2(self.wheel.x.trunc(), self.wheel.y.trunc());
        self.wheel -= steps;
        if steps == Vec2::ZERO {
            return;
        }
        let at = match ctx.input(|i| i.pointer.latest_pos()) {
            Some(at) => pass.cell_at(at, self.size),
            None => self.pointer.unwrap_or(Point { x: 0, y: 0 }),
        };
        // A notch is as many rows as the thing under it likes; a finger went exactly so far.
        let cells = unit != egui::MouseWheelUnit::Line;
        let input = raw::ArgandWheelInput { position: at, dx: steps.x as i32, dy: steps.y as i32, modifiers: held, cells };
        self.wheel_used = self.give(ctx, Input::Wheel(input), pass);
    }

    /// A press that nobody will end.
    fn let_go(&mut self, reason: raw::ArgandCancelReason) {
        if self.buttons != 0 {
            self.buttons = 0;
            let cancel = raw::ArgandPointerCancel { id: 0, reason };
            let done = self.source.dispatch(self.now, Input::PointerCancel(cancel), DispatchPolicy::default());
            self.keep(done);
        }
    }

    /// Tell egui where text goes, so that an input method opens its window there.
    fn offer_text(&mut self, ctx: &egui::Context, pass: &Pass, layer: egui::LayerId) {
        let takes = self.source.takes_text();
        if self.keep(takes) != Some(true) {
            return;
        }
        let cells = self.source.focused().unwrap_or(Rect { origin: Point { x: 0, y: 0 }, size: self.size });
        let from = pass.origin + vec2(cells.origin.x as f32, cells.origin.y as f32) * pass.cell;
        let to = from + vec2(cells.size.columns as f32, cells.size.rows as f32) * pass.cell;
        let rect = egui::Rect::from_min_max(from, to).intersect(pass.rect);
        let line = egui::Rect::from_min_max(pos2(rect.min.x, rect.max.y - pass.cell.y), pos2(rect.min.x + 1.0, rect.max.y));
        let global = ctx.layer_transform_to_global(layer).unwrap_or_default();
        ctx.output_mut(|o| {
            o.ime = Some(egui::output::IMEOutput {
                purpose: egui::IMEPurpose::Normal,
                rect: global * rect,
                cursor_rect: global * line,
                should_interrupt_composition: false,
            });
        });
    }

    // ---- the picture ----------------------------------------------------------------------------------------------

    fn publish(&mut self, size: Size, pixels: [usize; 2]) {
        let resized = size != self.size || self.source.frame().is_none_or(|frame| frame.size() != size);
        if self.generation == 0 || resized {
            let told = self.source.set_cell_pixels(Size { columns: pixels[0] as u32, rows: pixels[1] as u32 });
            self.keep(told);
        }
        let done = self.source.publish(size);
        if self.keep(done).is_some() && resized {
            self.size = size;
            let done = self.source.dispatch(self.now, Input::Resize(size), DispatchPolicy::default());
            self.keep(done);
        }
    }

    fn draw(&mut self, ctx: &egui::Context, whole: bool) {
        let damage = self.source.damage();
        let Some(damage) = self.keep(damage) else { return };
        let Some(frame) = self.source.frame() else { return };
        let size = frame.size();
        if size.columns == 0 || size.rows == 0 {
            return;
        }
        let all = Rect { origin: Point { x: 0, y: 0 }, size };
        let side = ctx.input(|i| i.max_texture_side).max(1024);
        let [cw, ch] = self.pen.cell;
        let most = Size { columns: ((side / cw) as u32).max(1), rows: ((side / ch) as u32).max(1) };
        let shaped = tiles(size, most);
        let same = !whole && self.tiles.len() == shaped.len() && self.tiles.iter().zip(&shaped).all(|(a, b)| a.cells == *b);
        if same && damage.generation == self.generation {
            return;
        }
        let rects = if same && damage.reason == raw::ARGAND_DAMAGE_PARTIAL && damage.generation == self.generation + 1 {
            // The other half of a wide letter lies beside the cell that changed.
            damage.rects.iter().map(|r| cut(wider(*r), all)).filter(|r| r.size.columns > 0 && r.size.rows > 0).collect()
        } else {
            vec![all]
        };
        let rects = self.pen.changed(&frame, &rects, !same);
        self.pen.collect(ctx, &frame, &rects);
        if !same {
            self.tiles.clear();
        }
        let look = TextureOptions::NEAREST;
        for (n, cells) in shaped.iter().enumerate() {
            let Some(tile) = self.tiles.get_mut(n) else {
                let image = self.pen.paint(&frame, *cells, self.matte);
                let texture = ctx.load_texture(format!("argand {} {n}", self.salt), image, look);
                self.tiles.push(Tile { cells: *cells, texture });
                continue;
            };
            for part in rects.iter().map(|r| cut(*r, *cells)).filter(|r| r.size.columns > 0 && r.size.rows > 0) {
                let image: ColorImage = self.pen.paint(&frame, part, self.matte);
                if part == *cells {
                    tile.texture.set(image, look);
                } else {
                    let x = (part.origin.x - cells.origin.x) as usize * cw;
                    let y = (part.origin.y - cells.origin.y) as usize * ch;
                    tile.texture.set_partial([x, y], image, look);
                }
            }
        }
        self.generation = damage.generation;
    }
}

fn is_tab(event: &Event) -> bool {
    matches!(event, Event::Key { key: Key::Tab, pressed: true, .. })
}

/// A size in pieces that a texture can hold.
fn tiles(size: Size, most: Size) -> Vec<Rect> {
    let mut out = Vec::new();
    for y in (0..size.rows).step_by(most.rows as usize) {
        for x in (0..size.columns).step_by(most.columns as usize) {
            out.push(Rect {
                origin: Point { x: x as i32, y: y as i32 },
                size: Size { columns: most.columns.min(size.columns - x), rows: most.rows.min(size.rows - y) },
            });
        }
    }
    out
}

fn wider(rect: Rect) -> Rect {
    Rect {
        origin: Point { x: rect.origin.x - 1, y: rect.origin.y },
        size: Size { columns: rect.size.columns + 2, rows: rect.size.rows },
    }
}

fn cut(a: Rect, b: Rect) -> Rect {
    let end = |at: i32, size: u32| i64::from(at) + i64::from(size);
    let (x, y) = (a.origin.x.max(b.origin.x), a.origin.y.max(b.origin.y));
    let right = end(a.origin.x, a.size.columns).min(end(b.origin.x, b.size.columns));
    let below = end(a.origin.y, a.size.rows).min(end(b.origin.y, b.size.rows));
    Rect {
        origin: Point { x, y },
        size: Size { columns: (right - i64::from(x)).max(0) as u32, rows: (below - i64::from(y)).max(0) as u32 },
    }
}
