//! Copy, cut, paste and select all, for a program that reads a terminal itself.
//!
//! With [`DispatchPolicy::clipboard`](crate::DispatchPolicy) the keys for them
//! work where no component uses them. A dispatch that reports `copied` has its
//! text in [`Tree::copied`](crate::Tree::copied) or
//! [`Scene::copied`](crate::Scene::copied); [`copy_to_terminal`] writes it to
//! the terminal's clipboard. A paste key ([`clipboard_key`]) that nothing used
//! is the program's to answer, with [`Input::Paste`](crate::Input::Paste).
use crate::{bytes, raw, status, NativeError};
use std::ffi::c_void;
use std::io::{self, Write};

/// What a key asks for: copy, cut, paste (`ARGAND_EVENT_PASTE`) or select all, or
/// `None` for any other key and for a release.
pub fn clipboard_key(key: &raw::ArgandKeyInput) -> Option<raw::ArgandEventKind> {
    let mut wanted = raw::ARGAND_EVENT_KEY;
    unsafe { raw::argand_clipboard_key(key, &mut wanted) }.then_some(wanted)
}

unsafe extern "C" fn collect(context: *mut c_void, part: raw::ArgandByteView) -> raw::ArgandResult {
    if part.count > 0 {
        // SAFETY: `context` is the vector copy_to_terminal lends for the call,
        // and the view is valid during it.
        unsafe {
            (*context.cast::<Vec<u8>>())
                .extend_from_slice(std::slice::from_raw_parts(part.data.cast(), part.count));
        }
    }
    raw::ARGAND_RESULT_OK
}

/// Write text to a terminal's clipboard with OSC 52. `limit` zero is the stock
/// one, `ARGAND_CLIPBOARD_TERMINAL_BYTES`. The status is SENT, TOO_LONG, or NONE
/// for no text. The error is the writer's; a refused call is `InvalidInput`.
pub fn copy_to_terminal(
    out: &mut impl Write,
    text: &str,
    limit: usize,
) -> io::Result<raw::ArgandCopyStatus> {
    let mut sequence = Vec::new();
    let mut copied = raw::ARGAND_COPY_NONE;
    let result: Result<(), NativeError> = status(unsafe {
        raw::argand_clipboard_to_terminal(
            bytes(text),
            limit,
            Some(collect),
            (&raw mut sequence).cast(),
            &mut copied,
        )
    });
    result.map_err(|error| io::Error::new(io::ErrorKind::InvalidInput, error))?;
    out.write_all(&sequence)?;
    Ok(copied)
}
