//! egui's keys as Argand names them.

use argand::raw;
use egui::{Key, Modifiers};

pub fn modifiers(held: Modifiers) -> u32 {
    let pairs = [
        (held.shift, raw::ARGAND_MOD_SHIFT),
        (held.alt, raw::ARGAND_MOD_ALT),
        (held.ctrl, raw::ARGAND_MOD_CONTROL),
        (held.mac_cmd, raw::ARGAND_MOD_SUPER),
    ];
    pairs.iter().filter(|(on, _)| *on).fold(0, |all, (_, bit)| all | *bit as u32)
}

/// A key that types nothing. `None` for a key that does, and for one Argand has no name for (F13 and later, media keys).
pub fn named(key: Key) -> Option<u32> {
    let functions = [
        Key::F1, Key::F2, Key::F3, Key::F4, Key::F5, Key::F6, Key::F7, Key::F8, Key::F9, Key::F10, Key::F11, Key::F12,
    ];
    if let Some(n) = functions.iter().position(|f| *f == key) {
        return Some(raw::ARGAND_KEY_F1 as u32 + n as u32);
    }
    Some(match key {
        Key::Escape => raw::ARGAND_KEY_ESCAPE,
        Key::Enter => raw::ARGAND_KEY_ENTER,
        Key::Tab => raw::ARGAND_KEY_TAB,
        Key::Backspace => raw::ARGAND_KEY_BACKSPACE,
        Key::Insert => raw::ARGAND_KEY_INSERT,
        Key::Delete => raw::ARGAND_KEY_DELETE,
        Key::Home => raw::ARGAND_KEY_HOME,
        Key::End => raw::ARGAND_KEY_END,
        Key::PageUp => raw::ARGAND_KEY_PAGE_UP,
        Key::PageDown => raw::ARGAND_KEY_PAGE_DOWN,
        Key::ArrowUp => raw::ARGAND_KEY_UP,
        Key::ArrowDown => raw::ARGAND_KEY_DOWN,
        Key::ArrowLeft => raw::ARGAND_KEY_LEFT,
        Key::ArrowRight => raw::ARGAND_KEY_RIGHT,
        _ => return None,
    } as u32)
}

/// The character of a key that types one, in lower case, when egui sent no text with it.
pub fn symbol(key: Key) -> Option<char> {
    Some(match key {
        Key::Space => ' ',
        Key::Minus => '-',
        Key::Quote => '\'',
        _ => {
            let mut letters = key.symbol_or_name().chars();
            let letter = letters.next().filter(|_| letters.next().is_none())?;
            letter.to_ascii_lowercase()
        }
    })
}

/// A character and what is held, as a terminal reports the same chord: a letter
/// is lower case with Shift, anything else carries no Shift.
pub fn chord(letter: char, held: u32) -> (u32, u32) {
    let shift = raw::ARGAND_MOD_SHIFT as u32;
    if letter.is_ascii_uppercase() {
        (letter.to_ascii_lowercase() as u32, held | shift)
    } else if letter.is_ascii_lowercase() {
        (letter as u32, held)
    } else {
        (letter as u32, held & !shift)
    }
}

/// The character of a text that is one character that can be printed.
pub fn single(text: &str) -> Option<char> {
    let mut letters = text.chars();
    let letter = letters.next()?;
    (letters.next().is_none() && !letter.is_control()).then_some(letter)
}
