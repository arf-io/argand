//! The app kit's run session, reached through the `kit` feature: the
//! harness kinds a build can open, a headless run that dumps the cells of a
//! tree, and the window refused where the kit cannot open one.
#![cfg(feature = "kit")]

use argand::raw;
use std::ffi::{c_char, CString};
use std::fs;
use std::ptr;
use std::sync::Mutex;

// The kit keeps one run per process (argand_kit_run_current), so the runs here take
// turns.
static ONE_RUN: Mutex<()> = Mutex::new(());

const SIZE: raw::ArgandCellSize = raw::ArgandCellSize {
    columns: 12,
    rows: 2,
};

/// Whether the installed kit was built with its window harness, as the
/// build found it (ArgandKit_HAVE_GTK).
fn kit_has_window() -> bool {
    env!("ARGAND_KIT_GTK") == "1"
}

/// A tree holding one label, `text`, in light ink on a dark ground.
fn tree_with_label(text: &str) -> *mut raw::ArgandTree {
    let mut tree = ptr::null_mut();
    assert_eq!(
        unsafe { raw::argand_tree_create(ptr::null(), &mut tree) },
        raw::ARGAND_RESULT_OK
    );
    let style = raw::ArgandLabelStyle {
        width: raw::ArgandWidthPolicy {
            ambiguous: raw::ARGAND_WIDTH_ONE,
            emoji: raw::ARGAND_WIDTH_TWO,
        },
        wrap: raw::ARGAND_WRAP_NONE,
        align: raw::ARGAND_ALIGN_START,
        direction: raw::ARGAND_DIRECTION_AUTO,
        tab_stop: 4,
        ellipsis: false,
        color: raw::ArgandCellStyle {
            foreground: raw::ArgandRgba {
                red: 235,
                green: 240,
                blue: 250,
                alpha: 255,
            },
            background: raw::ArgandRgba {
                red: 25,
                green: 30,
                blue: 45,
                alpha: 255,
            },
        },
    };
    let options = raw::ArgandLabelOptions {
        text: raw::ArgandByteView {
            data: text.as_ptr().cast(),
            count: text.len(),
        },
        style,
        ..Default::default()
    };
    let mount = raw::ArgandMountOptions {
        enabled: true,
        focusable: false,
        hit_testable: true,
    };
    let root = raw::ArgandNodeId {
        tree: ptr::null(),
        slot: 0,
        generation: 0,
    };
    let mut label = raw::ArgandNodeId::default();
    assert_eq!(
        unsafe { raw::argand_label_mount(tree, root, mount, &options, &mut label) },
        raw::ARGAND_RESULT_OK
    );
    tree
}

/// A run and the tree it borrows, closed and destroyed in that order however
/// the test ends: a failed assertion leaves no run open for the next test (the
/// kit keeps one a process, and a second open is refused with WRONG_PHASE) and
/// no tree destroyed under a run that still borrows it.
struct Opened {
    run: *mut raw::ArgandKitRun,
    tree: *mut raw::ArgandTree,
}

impl Drop for Opened {
    fn drop(&mut self) {
        unsafe {
            if !self.run.is_null() {
                raw::argand_kit_run_close(self.run);
            }
            raw::argand_tree_destroy(self.tree);
        }
    }
}

/// The program name and `flags` as a C argv the kit may rearrange. The
/// strings outlive the run: the kit keeps pointers into them (its dump and
/// record paths) until it is closed.
struct Argv {
    _owned: Vec<CString>,
    pointers: Vec<*mut c_char>,
}

impl Argv {
    fn new(flags: &[&str]) -> Self {
        let owned: Vec<CString> = std::iter::once("kit-test")
            .chain(flags.iter().copied())
            .map(|flag| CString::new(flag).unwrap())
            .collect();
        let mut pointers: Vec<*mut c_char> =
            owned.iter().map(|flag| flag.as_ptr().cast_mut()).collect();
        pointers.push(ptr::null_mut());
        Self {
            _owned: owned,
            pointers,
        }
    }

    fn count(&self) -> i32 {
        (self.pointers.len() - 1) as i32
    }
}

fn run_options(tree: *mut raw::ArgandTree, harnesses: u32) -> raw::ArgandKitRunOptions {
    raw::ArgandKitRunOptions {
        name: c"kit-test".as_ptr(),
        tree,
        size: SIZE,
        harnesses,
        ..Default::default()
    }
}

// Asking which harnesses a build has opens no run, so this test does not take
// a turn.
#[test]
fn the_harnesses_a_build_can_open_include_a_window_only_with_gtk() {
    let kinds = unsafe { raw::argand_kit_run_available() };
    assert_ne!(kinds & raw::ARGAND_KIT_HARNESS_TUI, 0, "{kinds:#x}");
    assert_ne!(kinds & raw::ARGAND_KIT_HARNESS_HEADLESS, 0, "{kinds:#x}");
    assert_eq!(
        kinds & raw::ARGAND_KIT_HARNESS_GUI != 0,
        kit_has_window(),
        "argand_kit_run_available {kinds:#x}, kit built with GTK: {}",
        kit_has_window()
    );
}

#[test]
fn a_headless_run_dumps_the_cells_of_its_tree() {
    let _turn = ONE_RUN
        .lock()
        .unwrap_or_else(|poisoned| poisoned.into_inner());
    let dir = std::env::temp_dir().join(format!("argand-kit-test-{}", std::process::id()));
    fs::create_dir_all(&dir).unwrap();
    let dump = dir.join("label.cells");
    let mut argv = Argv::new(&["--dump", dump.to_str().unwrap(), "--seconds", "0.1"]);
    let mut argc = argv.count();
    let mut opened = Opened {
        run: ptr::null_mut(),
        tree: tree_with_label("kit"),
    };
    let options = run_options(opened.tree, 0);
    let result = unsafe {
        raw::argand_kit_run_open(
            &options,
            &mut argc,
            argv.pointers.as_mut_ptr(),
            &mut opened.run,
        )
    };
    assert_eq!(result, raw::ARGAND_RESULT_OK);
    assert!(!opened.run.is_null());
    assert!(unsafe { raw::argand_kit_run_headless(opened.run) });
    // The kit took its own flags out of argv and left the program's name.
    assert_eq!(argc, 1);
    let status = unsafe { raw::argand_kit_run_script(opened.run) };
    drop(opened);
    assert_eq!(status, 0);

    // One line a cell: column, row, scalar, ink, ground, lead.
    let cells = fs::read_to_string(&dump).unwrap();
    let _ = fs::remove_dir_all(&dir);
    let rows: Vec<Vec<u32>> = cells
        .lines()
        .map(|line| {
            line.split(' ')
                .map(|field| field.parse().unwrap())
                .collect()
        })
        .collect();
    assert_eq!(rows.len(), (SIZE.columns * SIZE.rows) as usize, "{cells}");
    let first_row: String = rows
        .iter()
        .filter(|cell| cell[1] == 0)
        .map(|cell| char::from_u32(cell[2]).unwrap())
        .collect();
    assert_eq!(first_row.trim_end(), "kit", "{cells}");
    let k = &rows[0];
    assert_eq!(k[3], 0x00eb_f0fa, "the label's ink");
    assert_eq!(k[4], 0x0019_1e2d, "the label's ground");
}

#[test]
fn a_window_is_refused_where_the_kit_cannot_open_one() {
    let display = std::env::var_os("DISPLAY").is_some_and(|value| !value.is_empty())
        || std::env::var_os("WAYLAND_DISPLAY").is_some_and(|value| !value.is_empty());
    if kit_has_window() && display {
        // A window can open here; the refusal is not what this build shows.
        eprintln!("skipped: the kit has its window harness and a display is set");
        return;
    }
    let _turn = ONE_RUN
        .lock()
        .unwrap_or_else(|poisoned| poisoned.into_inner());
    let mut argv = Argv::new(&[]);
    let mut argc = argv.count();
    let mut refused = Opened {
        run: ptr::null_mut(),
        tree: tree_with_label("kit"),
    };
    let options = run_options(refused.tree, raw::ARGAND_KIT_HARNESS_GUI);
    let opened = unsafe {
        raw::argand_kit_run_open(
            &options,
            &mut argc,
            argv.pointers.as_mut_ptr(),
            &mut refused.run,
        )
    };
    assert!(refused.run.is_null());
    drop(refused);
    // Without the harness the build cannot; with it but no display, the
    // window cannot open.
    let expected = if kit_has_window() {
        raw::ARGAND_RESULT_TRANSPORT_FAILED
    } else {
        raw::ARGAND_RESULT_UNSUPPORTED_CAPABILITY
    };
    assert_eq!(opened, expected);
}
