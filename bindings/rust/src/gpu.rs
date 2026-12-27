//! The graphics processor, without a window (`<argand/gpu.h>`): it draws a
//! scene's shaders and 3D models, and the SDK shows what it drew in
//! characters, in a terminal as in a window. Needs the `gpu` feature.

use std::ffi::{c_char, CStr};
use std::ptr::{self, NonNull};
use std::rc::Rc;

use crate::{ensure_abi, raw, status, NativeError};

struct Open(NonNull<raw::ArgandGpu>);

impl Drop for Open {
    fn drop(&mut self) {
        unsafe { raw::argand_gpu_close(self.0.as_ptr()) };
    }
}

/// One that is open: OpenGL ES 3, or on macOS the OpenGL 4.1 that the system
/// has, found while the program runs. A clone is the same one, and it ends with the last clone and the last [`crate::Scene`]
/// that draws with it. One thread uses it.
#[derive(Clone)]
pub struct Gpu {
    native: Rc<Open>,
    renderer: Rc<str>,
    version: Rc<str>,
    software: bool,
}

fn text(bytes: &[c_char]) -> Rc<str> {
    unsafe { CStr::from_ptr(bytes.as_ptr()) }
        .to_string_lossy()
        .into()
}

impl Gpu {
    /// Open one. `hardware_only` refuses one that draws with the processor.
    /// `UNSUPPORTED_CAPABILITY` where there is none.
    pub fn open(hardware_only: bool) -> Result<Self, NativeError> {
        ensure_abi()?;
        let options = raw::ArgandGpuOptions {
            hardware_only,
            allocator: ptr::null(),
        };
        let mut handle = ptr::null_mut();
        status(unsafe { raw::argand_gpu_open(&options, &mut handle) })?;
        let native = Rc::new(Open(
            NonNull::new(handle).expect("a graphics processor that opened has a handle"),
        ));
        let mut info = raw::ArgandGpuInfo::default();
        status(unsafe { raw::argand_gpu_info(handle, &mut info) })?;
        Ok(Self {
            native,
            renderer: text(&info.renderer),
            version: text(&info.version),
            software: info.software,
        })
    }

    /// What the driver calls itself.
    pub fn renderer(&self) -> &str {
        &self.renderer
    }

    pub fn version(&self) -> &str {
        &self.version
    }

    /// Whether it draws with the processor.
    pub fn software(&self) -> bool {
        self.software
    }

    pub(crate) fn painter(&self) -> raw::ArgandShaderPainter {
        unsafe { raw::argand_gpu_shader_painter(self.native.0.as_ptr()) }
    }
}
