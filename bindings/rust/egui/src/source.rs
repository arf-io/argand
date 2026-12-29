//! What a panel shows: a component tree or a scene.

use crate::Error;
use argand::{raw, Damage, DispatchPolicy, FocusOptions, Frame, Input, Rect, Scene, Size, Tree};

/// What became of one input.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Answer {
    /// Something in the panel used it.
    pub consumed: bool,
    /// It copied text: [`Source::copied`] has it.
    pub copied: bool,
}

/// What a [`Panel`](crate::Panel) can show. A [`Tree`] and a [`Scene`] are
/// sources; so is a type of your own that holds one of them and does more, such
/// as handling its intents after each input.
pub trait Source {
    /// The time it is now, in microseconds: the panel's clock begins here.
    fn clock(&self) -> u64 {
        0
    }
    /// Let the time pass.
    fn advance(&mut self, now: u64, motion: raw::ArgandMotionPolicy) -> Result<(), Error>;
    /// Whether it has to be drawn anew at once, also when nothing is pressed and no time passes.
    fn pending(&self) -> bool;
    /// When the picture changes by itself, `None` for never.
    fn next_update(&self) -> Option<u64>;
    /// Draw a frame of this size, unless the last one still stands.
    fn publish(&mut self, size: Size) -> Result<(), Error>;
    /// The frame that was drawn last.
    fn frame(&self) -> Option<Frame<'_>>;
    /// What that frame changed.
    fn damage(&self) -> Result<Damage, Error>;
    /// Give it a key, text, the pointer or the wheel.
    fn dispatch(&mut self, at: u64, input: Input<'_>, policy: DispatchPolicy<'_>) -> Result<Answer, Error>;
    /// The text the last input copied.
    fn copied(&self) -> &str;
    /// The key the last input pressed on the screen, by a hint such as "n next", and the text it types.
    fn take_pressed_key(&mut self) -> Option<(raw::ArgandKeyInput, String)> {
        None
    }
    /// How many cells a hint is at least for the pointer that comes next. A source without hints needs neither of the two.
    fn set_finger_size(&mut self, _cells: Size) -> Result<(), Error> {
        Ok(())
    }
    /// Whether it is told when keys are let go. A source that keeps no keys needs it not.
    fn set_key_releases(&mut self, _come: bool) -> Result<(), Error> {
        Ok(())
    }
    /// Whether the thing in focus wants text.
    fn takes_text(&mut self) -> Result<bool, Error>;
    /// Where the thing in focus is, for the window of an input method.
    fn focused(&self) -> Option<Rect>;
    /// How the mark of Tab looks and whether Tab leaves at the ends.
    fn focus_options(&self) -> FocusOptions;
    fn set_focus_options(&mut self, options: &FocusOptions) -> Result<(), Error>;
    /// The keys are elsewhere: take the mark away, and begin at the end Tab comes from.
    fn focus_outside(&mut self) -> Result<(), Error>;
    /// How large a cell is in pixels, for pictures that keep their shape.
    fn set_cell_pixels(&mut self, cell: Size) -> Result<(), Error>;
    /// What the screen says, for a screen reader.
    fn text(&self) -> String;
}

fn focused(reading: Result<argand::Reading, argand::NativeError>) -> Option<Rect> {
    let items = reading.ok()?.items;
    let found = items.iter().rev().find(|item| item.state & raw::ARGAND_READING_FOCUSED as u32 != 0)?;
    Some(found.bounds)
}

impl Source for Tree {
    fn clock(&self) -> u64 {
        self.time()
    }
    fn advance(&mut self, now: u64, motion: raw::ArgandMotionPolicy) -> Result<(), Error> {
        Ok(self.tick(now, motion)?)
    }
    fn pending(&self) -> bool {
        Tree::pending(self) != raw::ARGAND_INVALIDATE_NONE
    }
    fn next_update(&self) -> Option<u64> {
        Tree::next_update(self)
    }
    fn publish(&mut self, size: Size) -> Result<(), Error> {
        if Source::pending(self) || Tree::frame(self).is_none_or(|frame| frame.size() != size) {
            Tree::publish(self, size)?;
        }
        Ok(())
    }
    fn frame(&self) -> Option<Frame<'_>> {
        Tree::frame(self)
    }
    fn damage(&self) -> Result<Damage, Error> {
        Ok(Tree::damage(self)?)
    }
    fn dispatch(&mut self, at: u64, input: Input<'_>, policy: DispatchPolicy<'_>) -> Result<Answer, Error> {
        let done = Tree::dispatch(self, at, input, policy)?;
        Ok(Answer { consumed: done.consumed, copied: done.copied })
    }
    fn copied(&self) -> &str {
        Tree::copied(self)
    }
    fn take_pressed_key(&mut self) -> Option<(raw::ArgandKeyInput, String)> {
        Tree::take_pressed_key(self)
    }
    fn set_finger_size(&mut self, cells: Size) -> Result<(), Error> {
        Ok(Tree::set_finger_size(self, cells)?)
    }
    fn set_key_releases(&mut self, come: bool) -> Result<(), Error> {
        Ok(Tree::set_key_releases(self, come)?)
    }
    fn takes_text(&mut self) -> Result<bool, Error> {
        Ok(Tree::takes_text(self)?)
    }
    fn focused(&self) -> Option<Rect> {
        focused(self.read(true))
    }
    fn focus_options(&self) -> FocusOptions {
        Tree::focus_options(self)
    }
    fn set_focus_options(&mut self, options: &FocusOptions) -> Result<(), Error> {
        Ok(Tree::set_focus_options(self, options)?)
    }
    fn focus_outside(&mut self) -> Result<(), Error> {
        Ok(Tree::focus_outside(self)?)
    }
    fn set_cell_pixels(&mut self, cell: Size) -> Result<(), Error> {
        Ok(Tree::set_cell_pixels(self, cell)?)
    }
    fn text(&self) -> String {
        self.read(true).map(|reading| reading.text).unwrap_or_default()
    }
}

impl Source for Scene {
    fn clock(&self) -> u64 {
        self.time()
    }
    fn advance(&mut self, now: u64, motion: raw::ArgandMotionPolicy) -> Result<(), Error> {
        Ok(Scene::advance(self, now, motion)?)
    }
    fn pending(&self) -> bool {
        Scene::pending(self) != raw::ARGAND_INVALIDATE_NONE
    }
    fn next_update(&self) -> Option<u64> {
        Scene::next_update(self)
    }
    fn publish(&mut self, size: Size) -> Result<(), Error> {
        // The scene knows best: what it painted may go by the time with nothing pending.
        self.render(size)?;
        Ok(())
    }
    fn frame(&self) -> Option<Frame<'_>> {
        Scene::frame(self)
    }
    fn damage(&self) -> Result<Damage, Error> {
        Ok(Scene::damage(self)?)
    }
    fn dispatch(&mut self, at: u64, input: Input<'_>, policy: DispatchPolicy<'_>) -> Result<Answer, Error> {
        let done = Scene::dispatch(self, at, input, policy)?;
        Ok(Answer { consumed: done.consumed, copied: done.copied })
    }
    fn copied(&self) -> &str {
        Scene::copied(self)
    }
    fn take_pressed_key(&mut self) -> Option<(raw::ArgandKeyInput, String)> {
        Scene::take_pressed_key(self)
    }
    fn set_finger_size(&mut self, cells: Size) -> Result<(), Error> {
        Ok(Scene::set_finger_size(self, cells)?)
    }
    fn set_key_releases(&mut self, come: bool) -> Result<(), Error> {
        Ok(Scene::set_key_releases(self, come)?)
    }
    fn takes_text(&mut self) -> Result<bool, Error> {
        Ok(Scene::takes_text(self)?)
    }
    fn focused(&self) -> Option<Rect> {
        focused(self.read(true))
    }
    fn focus_options(&self) -> FocusOptions {
        Scene::focus_options(self)
    }
    fn set_focus_options(&mut self, options: &FocusOptions) -> Result<(), Error> {
        Ok(Scene::set_focus_options(self, options)?)
    }
    fn focus_outside(&mut self) -> Result<(), Error> {
        Ok(Scene::focus_outside(self)?)
    }
    fn set_cell_pixels(&mut self, cell: Size) -> Result<(), Error> {
        Ok(Scene::set_cell_pixels(self, cell)?)
    }
    fn text(&self) -> String {
        self.read(true).map(|reading| reading.text).unwrap_or_default()
    }
}
