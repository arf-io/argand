//! The interactive player, on the SDK's POSIX host: raw mode, the alternate
//! screen, hidden cursor, bracketed paste, SGR mouse with motion (1003/1006),
//! focus reports, the input decoder, resize, and synchronized differential
//! presentation (one write per frame of only the cells that changed). The
//! host restores the terminal when it is closed, and `Host` closes it on
//! every way out of this module, panics included.
use crate::exhibit::Exhibit;
use crate::stage::Stage;
use argand::{raw, Size};
use std::io::IsTerminal;
use std::ptr;
use std::time::{Duration, Instant};

const FRAME: Duration = Duration::from_micros(16_666);

/// An open POSIX host. Dropping it restores the terminal.
struct Host(*mut raw::ArgandPosixHost);

impl Drop for Host {
    fn drop(&mut self) {
        // SAFETY: the host is live until this destroy, which also closes it.
        unsafe { raw::argand_posix_host_destroy(self.0) };
    }
}

/// Run until the exhibit quits, a signal arrives or the host fails. The
/// result is the process status.
pub fn run(
    exhibit: &mut Exhibit,
    stage: &mut Stage,
    mut size: Size,
    motion: raw::ArgandMotionPolicy,
) -> Result<i32, String> {
    let (stdin, stdout) = (
        std::io::stdin().is_terminal(),
        std::io::stdout().is_terminal(),
    );
    let mut report = raw::ArgandPosixTerminalReport::default();
    // SAFETY: descriptors 0 and 1; the report is written on success.
    let probed = unsafe { raw::argand_posix_terminal_probe(0, 1, ptr::null(), &mut report) };
    if probed != raw::ARGAND_RESULT_OK || !report.host_available || !stdin || !stdout {
        return Err(
            "needs a terminal on stdin and stdout (or --dump PATH, or --seconds S)".to_owned(),
        );
    }
    let mut palette = [raw::ArgandRgba::default(); raw::ARGAND_XTERM256_COLORS as usize];
    // SAFETY: the palette holds the count it is asked for.
    unsafe { raw::argand_xterm256_palette(palette.as_mut_ptr(), palette.len()) };
    let options = raw::ArgandPosixHostOptions {
        input_fd: 0,
        output_fd: 1,
        capabilities: raw::ArgandTerminalCapabilities {
            // A terminal that says it knows more than the least gets the links, and what is copied.
            clipboard: report.extensions,
            links: report.extensions,
            // Pictures: with its own pixels where the terminal says it can, else with characters.
            pictures: raw::ArgandTerminalPictures {
                way: if report.extensions {
                    raw::ARGAND_PICTURES_ASK
                } else {
                    raw::ARGAND_PICTURES_CHARACTERS
                },
                ..Default::default()
            },
            ..report.capabilities
        },
        matte: raw::ArgandRgba {
            red: 0,
            green: 0,
            blue: 0,
            alpha: 255,
        },
        palette: raw::ArgandPaletteView {
            colors: palette.as_ptr(),
            count: palette.len(),
        },
        input: ptr::null(),
        motion,
        output_timeout_ms: 5000,
        alternate_screen: true,
        hide_cursor: true,
        report_focus: true,
        catch_signals: true,
        reserved_key: None,
        reserved_context: ptr::null_mut(),
        after_input: None,
        input_context: ptr::null_mut(),
        color_reason: report.color_reason,
        ask_color: report.ask_color,
        ..Default::default()
    };
    let mut native = ptr::null_mut();
    // SAFETY: the tree outlives the host (the host is dropped first); the
    // palette and options are copied during open.
    let opened =
        unsafe { raw::argand_posix_host_open(stage.tree(), 0, ptr::null(), &options, &mut native) };
    if opened != raw::ARGAND_RESULT_OK {
        return Err(format!("could not open the terminal ({opened})"));
    }
    let host = Host(native);
    // Hover: report pointer motion with no button held (DEC 1003). A colour one level from what the terminal shows is
    // not sent while the picture moves. At the end of a synchronized frame tmux paints its whole pane again: it gets
    // the changes alone.
    let tuning = raw::ArgandPosixHostTuning {
        hover: true,
        color_tolerance: 1,
        unsynchronized: std::env::var_os("TMUX").is_some(),
        ..Default::default()
    };
    // SAFETY: the host is open.
    let tuned = unsafe { raw::argand_posix_host_tune(host.0, &tuning) };
    if tuned != raw::ARGAND_RESULT_OK {
        return Err(format!("could not enable pointer motion ({tuned})"));
    }

    let policy = raw::ArgandDispatchPolicy {
        reserved: ptr::null(),
        reserved_count: 0,
        traverse_focus: false,
        clipboard: true,
    };
    let epoch = Instant::now();
    while !exhibit.shared.quit.get() {
        let frame_start = Instant::now();
        let now = epoch.elapsed().as_micros() as u64;
        // Pictures in the scene keep their shape by the cells of this terminal.
        let cell = stage.cell_pixels();
        let told = exhibit.shared.scene.borrow_mut().set_cell_pixels(cell);
        told.map_err(|error| error.message)?;
        exhibit.advance(now, size);
        stage.prepare();
        let mut step = raw::ArgandPosixStep::default();
        // SAFETY: the host is open; a failure or signal closes it before returning.
        let stepped = unsafe { raw::argand_posix_host_step(host.0, now, &policy, &mut step) };
        if stepped != raw::ARGAND_RESULT_OK {
            return Err(format!("the terminal host failed ({stepped})"));
        }
        if step.signal_number != 0 {
            return Ok(128 + step.signal_number);
        }
        if step.size.columns != 0 {
            size = step.size;
        }
        if let Some(rest) = FRAME.checked_sub(frame_start.elapsed()) {
            std::thread::sleep(rest);
        }
    }
    Ok(0)
}
