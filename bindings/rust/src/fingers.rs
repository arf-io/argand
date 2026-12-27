use std::mem::MaybeUninit;

use crate::component::Event;
use crate::{raw, CallError, NativeError, Tree};

/// Makes gestures of pointer events: two fingers move, pinch and turn, one presses long or swipes. A component keeps one,
/// captures every finger that goes down on it and gives `event` every event it hears.
#[derive(Clone, Copy, Debug, Default)]
pub struct Fingers {
    /// Which gestures there are, and their bounds. The default is every gesture, by fingers and pens.
    pub options: raw::ArgandFingersOptions,
    state: raw::ArgandFingers,
}

impl Fingers {
    pub fn new(options: raw::ArgandFingersOptions) -> Self {
        Self {
            options,
            ..Self::default()
        }
    }

    fn report(
        result: raw::ArgandResult,
        out: MaybeUninit<raw::ArgandFingersReport>,
    ) -> Result<raw::ArgandFingersReport, NativeError> {
        match NativeError::from_code(result) {
            Some(error) => Err(error),
            None => Ok(unsafe { out.assume_init() }),
        }
    }

    /// Take an event a component hears. Other events than a pointer's change nothing. `ArgandUpdateReply::next` takes the
    /// report's `next` as it is.
    pub fn event(&mut self, event: &Event<'_>) -> Result<raw::ArgandFingersReport, NativeError> {
        let mut out = MaybeUninit::uninit();
        let result = unsafe {
            raw::argand_fingers_event(
                &mut self.state,
                &self.options,
                event.native(),
                out.as_mut_ptr(),
            )
        };
        Self::report(result, out)
    }

    /// Report a long press when its time has come.
    pub fn tick(&mut self, now: u64) -> Result<raw::ArgandFingersReport, NativeError> {
        let mut out = MaybeUninit::uninit();
        let result = unsafe {
            raw::argand_fingers_tick(&mut self.state, &self.options, now, out.as_mut_ptr())
        };
        Self::report(result, out)
    }
}

impl Tree {
    /// Whether fingers scroll and zoom as the wheel does: the component under them hears `Input::Wheel` with `cells`. A
    /// press gives way to that when `ArgandEventReply::yield_` says so. The default is off: every finger is a pointer of
    /// its own. Fingers that are down at a change go on as they began, but scroll no more.
    pub fn set_finger_wheel(&mut self, wheel: raw::ArgandFingerWheel) -> Result<(), CallError> {
        self.finish(unsafe { raw::argand_tree_set_finger_wheel(self.raw(), wheel) })
    }

    pub fn finger_wheel(&self) -> raw::ArgandFingerWheel {
        unsafe { raw::argand_tree_finger_wheel(self.raw()) }
    }
}
