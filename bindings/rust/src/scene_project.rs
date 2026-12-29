//! A program of several screens played from one JSON document
//! (`<argand/scene_project.h>`, `docs/PROJECTS.md`).

use crate::{
    bytes, ensure_abi, native_error, raw, view_str, DispatchPolicy, Input, OffscreenFrame,
    SceneDispatch, SceneError, Size,
};
use std::ffi::{c_char, c_void, CStr, CString};
use std::ptr::{self, NonNull};

/// Several screens, each a scene of its own, the data they share and how one
/// goes to another. It reads no clock and calls no server: what `set`,
/// `raise`, `go`, `deliver` and `fault` hand over takes effect in the next
/// `advance`. Every screen has the vocabularies of the enabled features.
#[derive(Debug)]
pub struct SceneProject {
    native: NonNull<raw::ArgandSceneProject>,
}

/// Something that happened, for the program.
#[derive(Clone, Debug, PartialEq)]
pub struct SceneProjectEvent {
    /// The path, such as `/out/called`.
    pub name: String,
    /// The screen it came from; empty for the rules of any screen.
    pub screen: String,
    /// JSON, or empty.
    pub payload: String,
    pub value: f64,
    /// The project's time in microseconds.
    pub at: u64,
    /// How many before it were dropped because nobody fetched them.
    pub dropped: u64,
}

unsafe extern "C" fn prepare(
    _context: *mut c_void,
    scene: *mut raw::ArgandScene,
    _screen: *const c_char,
) -> raw::ArgandResult {
    let registrations: &[unsafe extern "C" fn(*mut raw::ArgandScene) -> raw::ArgandResult] = &[
        #[cfg(feature = "graph")]
        raw::argand_scene_register_graph,
        #[cfg(feature = "spatial")]
        raw::argand_scene_register_spatial,
        #[cfg(feature = "simulation")]
        raw::argand_scene_register_simulation,
    ];
    let _ = scene;
    for register in registrations {
        let result = register(scene);
        if result != raw::ARGAND_RESULT_OK {
            return result;
        }
    }
    raw::ARGAND_RESULT_OK
}

fn failure(result: raw::ArgandResult, message: String) -> SceneError {
    SceneError {
        native: Some(native_error(result)),
        message,
        callbacks: Vec::new(),
    }
}

fn name(text: &str) -> Result<CString, SceneError> {
    CString::new(text).map_err(|_| {
        failure(
            raw::ARGAND_RESULT_INVALID_ARGUMENT,
            "A name has no NUL in it".to_owned(),
        )
    })
}

impl SceneProject {
    /// Read a document and make its screens. A refusal names the place and
    /// why.
    pub fn new(document: &str) -> Result<Self, SceneError> {
        ensure_abi().map_err(|error| SceneError {
            native: Some(error),
            message: String::new(),
            callbacks: Vec::new(),
        })?;
        let options = raw::ArgandSceneProjectOptions {
            prepare: Some(prepare),
            ..Default::default()
        };
        let mut handle = ptr::null_mut();
        let mut why = [0 as c_char; 512];
        let result = unsafe {
            raw::argand_scene_project_create(
                ptr::null(),
                bytes(document),
                &options,
                &mut handle,
                why.as_mut_ptr(),
                why.len(),
            )
        };
        if result != raw::ARGAND_RESULT_OK {
            let why = unsafe { CStr::from_ptr(why.as_ptr()) };
            return Err(failure(result, why.to_string_lossy().into_owned()));
        }
        Ok(Self {
            native: NonNull::new(handle).expect("successful project creation returned no handle"),
        })
    }

    fn check(&self, result: raw::ArgandResult) -> Result<(), SceneError> {
        if result == raw::ARGAND_RESULT_OK {
            Ok(())
        } else {
            Err(failure(result, self.error().to_owned()))
        }
    }

    /// Give a shared field of the program (`"by": "program"`) a value, as
    /// JSON of its kind. `null`: it has none for now, and the last one stays.
    pub fn set(&mut self, field: &str, json: &str) -> Result<(), SceneError> {
        let field = name(field)?;
        self.check(unsafe {
            raw::argand_scene_project_set(self.native.as_ptr(), field.as_ptr(), bytes(json))
        })
    }

    /// An event for the rules of the screen in view, and then for those of
    /// any screen. `payload` is JSON or empty.
    pub fn raise(&mut self, event: &str, value: f64, payload: &str) -> Result<(), SceneError> {
        let event = name(event)?;
        self.check(unsafe {
            raw::argand_scene_project_raise(
                self.native.as_ptr(),
                event.as_ptr(),
                value,
                bytes(payload),
            )
        })
    }

    /// Ask for a move by its id, for a screen by its id, or for `"back"`.
    pub fn go(&mut self, move_or_screen: &str) -> Result<(), SceneError> {
        let wanted = name(move_or_screen)?;
        self.check(unsafe { raw::argand_scene_project_go(self.native.as_ptr(), wanted.as_ptr()) })
    }

    /// Hand over what a source sent, to be read as its connection says. An
    /// answer that cannot be read is no error: it makes the source failed.
    pub fn deliver(&mut self, connection: &str, answer: &[u8]) -> Result<(), SceneError> {
        let connection = name(connection)?;
        let view = raw::ArgandByteView {
            data: answer.as_ptr().cast(),
            count: answer.len(),
        };
        self.check(unsafe {
            raw::argand_scene_project_deliver(self.native.as_ptr(), connection.as_ptr(), view)
        })
    }

    /// Say that a source did not answer, and why in plain words.
    pub fn fault(&mut self, connection: &str, why: &str) -> Result<(), SceneError> {
        let (connection, why) = (name(connection)?, name(why)?);
        self.check(unsafe {
            raw::argand_scene_project_fault(self.native.as_ptr(), connection.as_ptr(), why.as_ptr())
        })
    }

    /// What is there now, as JSON: `/shared/wind`, `/known/wind`,
    /// `/source/weather/state`, `/source/weather/age` or
    /// `/source/weather/why`; `None` for a path that names nothing. What was
    /// set is there from the next advance on.
    pub fn value(&self, path: &str) -> Option<&str> {
        let path = CString::new(path).ok()?;
        let view = unsafe { raw::argand_scene_project_value(self.native.as_ptr(), path.as_ptr()) };
        (view.count > 0).then(|| unsafe { view_str(view) })
    }

    /// From the next advance on, give the fields that a connection sets made-up
    /// values, the same for a seed in every language. `case` is everyday, empty,
    /// one, long, wide, missing, late, huge, below-zero, error or burst; `""` is
    /// the document's own, `None` ends it. A seed of 0 is the document's. While
    /// it is on, `deliver` and `fault` are refused.
    pub fn mock(&mut self, case: Option<&str>, seed: u32) -> Result<(), SceneError> {
        let case = case.map(name).transpose()?;
        let case = case.as_ref().map_or(std::ptr::null(), |text| text.as_ptr());
        self.check(unsafe { raw::argand_scene_project_mock(self.native.as_ptr(), case, seed) })
    }

    /// Route one input to the screen in view and, for a key it does not take,
    /// to the rules of any screen.
    pub fn dispatch(
        &mut self,
        at: u64,
        input: Input<'_>,
        policy: DispatchPolicy<'_>,
    ) -> Result<SceneDispatch, SceneError> {
        let (event, text) = input.native(at);
        let policy = policy.native();
        let mut out = raw::ArgandDispatchResult::default();
        self.check(unsafe {
            raw::argand_scene_project_dispatch(
                self.native.as_ptr(),
                &event,
                text,
                &policy,
                &mut out,
            )
        })?;
        Ok(SceneDispatch {
            reserved: out.reserved,
            consumed: out.consumed,
            text_delivered: out.text_delivered,
            copied: out.copied,
        })
    }

    /// What was last copied on the screen in view, or `""`. A `dispatch` that
    /// says `copied` has just changed it.
    pub fn copied(&self) -> &str {
        unsafe { view_str(raw::argand_scene_project_copied(self.native.as_ptr())) }
    }

    /// What a clock in the live data shows at the project's time zero: Unix
    /// time, and local time minus UTC, both in seconds. Until it is said that
    /// is midnight of 1 January 1970.
    pub fn set_clock(
        &mut self,
        wall_seconds: i64,
        utc_offset_seconds: i32,
    ) -> Result<(), SceneError> {
        self.check(unsafe {
            raw::argand_scene_project_set_clock(
                self.native.as_ptr(),
                wall_seconds,
                utc_offset_seconds,
            )
        })
    }

    /// How many pixels a cell has where the project is shown, for the
    /// pictures on every screen.
    pub fn set_cell_pixels(&mut self, cell: Size) -> Result<(), SceneError> {
        self.check(unsafe { raw::argand_scene_project_set_cell_pixels(self.native.as_ptr(), cell) })
    }

    /// The key that a press of a hint, as "n next", has made on any of the
    /// screens, to be given to `dispatch` (`Tree::take_pressed_key`).
    pub fn take_pressed_key(&mut self) -> Option<(raw::ArgandKeyInput, String)> {
        let mut key = std::mem::MaybeUninit::uninit();
        let mut text = std::mem::MaybeUninit::uninit();
        // SAFETY: the project fills both when it answers true, and lends the text until its next call.
        unsafe {
            raw::argand_scene_project_take_pressed_key(self.native.as_ptr(), key.as_mut_ptr(), text.as_mut_ptr())
                .then(|| (key.assume_init(), view_str(text.assume_init()).to_owned()))
        }
    }

    /// `Tree::set_finger_size` for every screen.
    pub fn set_finger_size(&mut self, cells: Size) -> Result<(), SceneError> {
        self.check(unsafe {
            raw::argand_scene_project_set_finger_size(self.native.as_ptr(), cells)
        })
    }

    /// What happens at which time, a line each, such as `at 1200 key b`
    /// (docs/PROJECTS.md, "The same cells, twice"). A line is done in the
    /// first `advance` that reaches its time, before that frame; the very
    /// first `advance` does none. An error names the line, and changes
    /// nothing.
    pub fn script(&mut self, text: &str) -> Result<(), SceneError> {
        let view = raw::ArgandByteView {
            data: text.as_ptr().cast(),
            count: text.len(),
        };
        self.check(unsafe { raw::argand_scene_project_script(self.native.as_ptr(), view) })
    }

    /// The file the script wants the frame written to, if any. Ask after
    /// every `render` until there is none: the lines after a dump wait for it.
    pub fn script_dump(&mut self) -> Result<Option<String>, SceneError> {
        let mut path = raw::ArgandByteView::default();
        let mut present = false;
        self.check(unsafe {
            raw::argand_scene_project_script_dump(self.native.as_ptr(), &mut path, &mut present)
        })?;
        Ok(present.then(|| unsafe { view_str(path).to_owned() }))
    }

    /// How many lines of the script are still to come.
    pub fn script_left(&self) -> usize {
        unsafe { raw::argand_scene_project_script_left(self.native.as_ptr()) }
    }

    /// Run up to `now`, in microseconds. A rule that is refused stops nothing
    /// else: the frame is finished, and then the refusal returned.
    pub fn advance(&mut self, now: u64, motion: raw::ArgandMotionPolicy) -> Result<(), SceneError> {
        self.check(unsafe { raw::argand_scene_project_advance(self.native.as_ptr(), now, motion) })
    }

    fn draw(&mut self) -> Result<(*const raw::ArgandFrame, u64), SceneError> {
        let (mut frame, mut generation) = (ptr::null(), 0);
        self.check(unsafe {
            raw::argand_scene_project_render(self.native.as_ptr(), &mut frame, &mut generation)
        })?;
        Ok((frame, generation))
    }

    /// The frame at the document's size, a copy of your own, and its
    /// generation: the same number as before when nothing changed.
    pub fn render(&mut self) -> Result<(OffscreenFrame, u64), SceneError> {
        let (frame, generation) = self.draw()?;
        let mut copy = ptr::null_mut();
        let result = unsafe { raw::argand_frame_copy(ptr::null(), frame, &mut copy) };
        if result != raw::ARGAND_RESULT_OK {
            return Err(failure(result, String::new()));
        }
        Ok((OffscreenFrame::from_native(copy), generation))
    }

    /// Draw, and say only which frame it is.
    pub fn generation(&mut self) -> Result<u64, SceneError> {
        Ok(self.draw()?.1)
    }

    /// The next thing that happened.
    pub fn next_event(&mut self) -> Result<Option<SceneProjectEvent>, SceneError> {
        let mut out = raw::ArgandSceneProjectEvent::default();
        let mut present = false;
        self.check(unsafe {
            raw::argand_scene_project_next_event(self.native.as_ptr(), &mut out, &mut present)
        })?;
        Ok(present.then(|| unsafe {
            SceneProjectEvent {
                name: view_str(out.name).to_owned(),
                screen: view_str(out.screen).to_owned(),
                payload: view_str(out.payload).to_owned(),
                value: out.value,
                at: out.at,
                dropped: out.dropped,
            }
        }))
    }

    /// The size of every screen.
    pub fn size(&self) -> Size {
        unsafe { raw::argand_scene_project_size(self.native.as_ptr()) }
    }

    /// The project's time in microseconds.
    pub fn time(&self) -> u64 {
        unsafe { raw::argand_scene_project_time(self.native.as_ptr()) }
    }

    /// The id of the screen in view; during a transition the one that
    /// arrives.
    pub fn screen(&self) -> &str {
        unsafe { text(raw::argand_scene_project_screen(self.native.as_ptr())) }
    }

    /// The case of mock data that is on.
    pub fn mocking(&self) -> Option<&str> {
        let case = unsafe { raw::argand_scene_project_mocking(self.native.as_ptr()) };
        (!case.is_null()).then(|| unsafe { text(case) })
    }

    /// The ids of all screens, as the document has them.
    pub fn screens(&self) -> Vec<&str> {
        let native = self.native.as_ptr();
        let count = unsafe { raw::argand_scene_project_screen_count(native) };
        (0..count)
            .map(|index| unsafe { text(raw::argand_scene_project_screen_id(native, index)) })
            .collect()
    }

    /// Whether a transition is on its way.
    pub fn moving(&self) -> bool {
        unsafe { raw::argand_scene_project_moving(self.native.as_ptr()) }
    }

    /// "where: why" of the last call, or "". After an `advance` that
    /// succeeded it can name a move or a source that was refused.
    pub fn error(&self) -> &str {
        unsafe { text(raw::argand_scene_project_error(self.native.as_ptr())) }
    }
}

unsafe fn text<'a>(message: *const c_char) -> &'a str {
    if message.is_null() {
        ""
    } else {
        CStr::from_ptr(message).to_str().unwrap_or("")
    }
}

impl Drop for SceneProject {
    fn drop(&mut self) {
        unsafe { raw::argand_scene_project_destroy(self.native.as_ptr()) };
    }
}
