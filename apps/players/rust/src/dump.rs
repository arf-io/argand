//! The frame dump the players compare: `argand_kit_dump_frame` of apps/kit/kit_app.c.
//! One line per cell, `x y scalar fg bg lead`, in decimal, with the colours
//! flattened over an opaque matte, and a seventh number for a cell whose
//! letters are bold, italic, underlined or struck.
use argand::{raw, Point, Rgba};
use std::fs::{self, File};
use std::io::{self, BufWriter, Write};

/// `argand_kit_flatten`: `above` composited over `below` in linear light.
fn over(below: Rgba, above: Rgba) -> io::Result<Rgba> {
    // Linear-light source-over, as the terminal presenter flattens a cell.
    let mut color = below;
    // SAFETY: both colours are plain values and the options pointer may be null.
    let result = unsafe { raw::argand_rgba_composite(below, above, std::ptr::null(), &mut color) };
    if result == raw::ARGAND_RESULT_OK {
        Ok(color)
    } else {
        Err(io::Error::other(format!("compositing a cell failed ({result})")))
    }
}

fn packed(color: Rgba) -> u32 {
    u32::from(color.red) << 16 | u32::from(color.green) << 8 | u32::from(color.blue)
}

/// Has `write` fill `PATH.tmp` and renames it over `path` when that succeeded,
/// so a failure leaves no partial file and keeps the file that was there.
fn write_atomically(
    path: &str,
    write: impl FnOnce(&mut BufWriter<File>) -> io::Result<()>,
) -> io::Result<()> {
    let temporary = format!("{path}.tmp");
    let result = (|| {
        let mut out = BufWriter::new(File::create(&temporary)?);
        write(&mut out)?;
        // The data reaches the disk before the name does.
        out.into_inner().map_err(|error| error.into_error())?.sync_all()?;
        fs::rename(&temporary, path)
    })();
    if result.is_err() {
        let _ = fs::remove_file(&temporary);
    }
    result
}

/// Write `frame` to `path`.
///
/// # Safety
/// `frame` must be a live frame, or null.
pub unsafe fn dump_frame(frame: *const raw::ArgandFrame, matte: Rgba, path: &str) -> io::Result<()> {
    if frame.is_null() {
        return Err(io::Error::other("no frame to dump"));
    }
    let matte = Rgba {
        alpha: 255,
        ..matte
    };
    write_atomically(path, |out| unsafe { write_cells(out, frame, matte) })
}

/// The cells of `frame`, one line each.
///
/// # Safety
/// `frame` must be a live frame.
unsafe fn write_cells(out: &mut impl Write, frame: *const raw::ArgandFrame, matte: Rgba) -> io::Result<()> {
    let size = unsafe { raw::argand_frame_size(frame) };
    for y in 0..size.rows as i32 {
        for x in 0..size.columns as i32 {
            let at = Point { x, y };
            let mut cell = raw::ArgandCellView::default();
            if unsafe { raw::argand_frame_cell(frame, at, &mut cell) } != raw::ARGAND_RESULT_OK {
                continue;
            }
            let mut background = raw::ArgandCellBackground::default();
            let _ = unsafe { raw::argand_frame_background(frame, at, &mut background) };
            let bg = over(matte, background.color)?;
            let fg = over(bg, cell.style.foreground)?;
            let lead = cell.lead == at;
            let mut scalar = 0x20;
            if cell.glyph.count != 0 && cell.style.foreground.alpha != 0 && lead {
                let bytes = unsafe {
                    std::slice::from_raw_parts(cell.glyph.data.cast::<u8>(), cell.glyph.count)
                };
                if let Some(first) = std::str::from_utf8(bytes)
                    .ok()
                    .and_then(|glyph| glyph.chars().next())
                {
                    scalar = u32::from(first);
                }
            }
            write!(
                out,
                "{x} {y} {scalar} {} {} {}",
                packed(fg),
                packed(bg),
                u8::from(lead)
            )?;
            // The marks of its letters, only where it has any.
            if cell.letters != 0 {
                write!(out, " {}", cell.letters)?;
            }
            writeln!(out)?;
        }
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::write_atomically;
    use std::fs;
    use std::io::{self, Write};

    #[test]
    fn a_failed_dump_keeps_the_previous_one_and_leaves_no_file_beside_it() {
        let dir = std::env::temp_dir().join(format!("argand-dump-{}", std::process::id()));
        fs::create_dir_all(&dir).unwrap();
        let path = dir.join("frame.cells");
        let path = path.to_str().unwrap();

        write_atomically(path, |out| out.write_all(b"first\n")).unwrap();
        assert_eq!(fs::read_to_string(path).unwrap(), "first\n");
        assert_eq!(fs::read_dir(&dir).unwrap().count(), 1);

        let failed = write_atomically(path, |out| {
            out.write_all(b"second, cut sho")?;
            Err(io::Error::other("composite failed"))
        });
        assert!(failed.is_err());
        assert_eq!(fs::read_to_string(path).unwrap(), "first\n");
        assert_eq!(fs::read_dir(&dir).unwrap().count(), 1);

        let fresh = dir.join("fresh.cells");
        let failed = write_atomically(fresh.to_str().unwrap(), |out| {
            out.write_all(b"partial")?;
            Err(io::Error::other("composite failed"))
        });
        assert!(failed.is_err());
        assert!(!fresh.exists());

        let folder = dir.join("folder");
        fs::create_dir(&folder).unwrap();
        assert!(write_atomically(folder.to_str().unwrap(), |out| out.write_all(b"x")).is_err());
        assert!(!dir.join("folder.tmp").exists());
        fs::remove_dir_all(&dir).unwrap();
    }
}
