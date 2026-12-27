//! Pictures from PNG, JPEG and GIF files, still and moving.
//!
//! A tree or frame that shows a [`Picture`] holds it too, so it may be dropped
//! while it is on the screen. A terminal that can show pixels gets the picture
//! itself, any other gets characters: the terminal host asks it when
//! `capabilities.pictures.way` is `raw::ARGAND_PICTURES_ASK`.
use crate::frame::{Frame, OffscreenFrame};
use crate::{
    ensure_abi, raw, status, CallError, MountOptions, NativeError, Node, Paint, Point, Rect, Rgba,
    Size, Tree,
};
use std::ffi::CStr;
use std::fmt;
use std::ptr::{self, NonNull};

pub use raw::{
    ArgandPictureCrop as PictureCrop, ArgandPictureFit as PictureFit,
    ArgandPictureFormat as PictureFormat, ArgandPictureInfo as PictureInfo,
    ArgandPictureLimits as PictureLimits, ArgandPictureLook as PictureLook,
    ArgandPicturePaint as PicturePaint, ArgandPicturePlay as PicturePlay,
};

/// What a file says it is, filled in as far as it was read.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct PictureReport {
    pub format: PictureFormat,
    pub width: u32,
    pub height: u32,
    pub frames: u32,
    /// Why it was refused, in one sentence. After a success it is empty, or
    /// says what is missing from a damaged file that still shows.
    pub reason: String,
}

/// A file that was refused.
#[derive(Clone, Debug)]
pub struct PictureError {
    pub native: NativeError,
    pub report: PictureReport,
}

impl fmt::Display for PictureError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        if self.report.reason.is_empty() {
            write!(f, "{}", self.native)
        } else {
            write!(f, "{} ({})", self.report.reason, self.native)
        }
    }
}

impl std::error::Error for PictureError {
    fn source(&self) -> Option<&(dyn std::error::Error + 'static)> {
        Some(&self.native)
    }
}

impl From<NativeError> for PictureError {
    fn from(native: NativeError) -> Self {
        Self {
            native,
            report: PictureReport::default(),
        }
    }
}

fn read(
    call: impl FnOnce(*mut *mut raw::ArgandPicture, *mut raw::ArgandPictureReport) -> raw::ArgandResult,
) -> Result<(Picture, PictureReport), PictureError> {
    ensure_abi()?;
    let mut handle = ptr::null_mut();
    let mut native = raw::ArgandPictureReport::default();
    let result = status(call(&mut handle, &mut native));
    let report = PictureReport {
        format: native.format,
        width: native.width,
        height: native.height,
        frames: native.frames,
        // SAFETY: the reason is always ended with a zero.
        reason: unsafe { CStr::from_ptr(native.reason.as_ptr()) }
            .to_string_lossy()
            .into_owned(),
    };
    match result {
        Ok(()) => Ok((Picture::adopt(handle), report)),
        Err(native) => Err(PictureError { native, report }),
    }
}

fn view(file: &[u8]) -> raw::ArgandByteView {
    raw::ArgandByteView {
        data: file.as_ptr().cast(),
        count: file.len(),
    }
}

/// The kind of file that the first bytes are, `raw::ARGAND_PICTURE_UNKNOWN` for
/// none that is read.
pub fn sniff_picture(file: &[u8]) -> PictureFormat {
    unsafe { raw::argand_picture_sniff(view(file)) }
}

/// The cells of a picture at its own size or, with `columns`, the rows that
/// keep its shape at that width. A zero cell is eight by sixteen pixels.
pub fn picture_cells(width: u32, height: u32, cell: Size, columns: u32) -> Size {
    unsafe { raw::argand_picture_cells(width, height, cell, columns) }
}

/// A still or moving picture. A clone is the same picture, held once more.
pub struct Picture(NonNull<raw::ArgandPicture>);

impl Picture {
    fn adopt(handle: *mut raw::ArgandPicture) -> Self {
        Self(NonNull::new(handle).expect("successful decoding returned no handle"))
    }

    /// Read a PNG, JPEG or GIF file. Zero limits are stock; see
    /// `<argand/picture.h>`.
    pub fn decode(
        file: &[u8],
        limits: &PictureLimits,
    ) -> Result<(Self, PictureReport), PictureError> {
        read(|out, report| unsafe {
            raw::argand_picture_decode(view(file), limits, ptr::null(), out, report)
        })
    }

    /// A moving picture of still files of one size, each with its time in
    /// microseconds; zero is 100 ms. Zero `loops` play it for ever.
    pub fn decode_frames(
        frames: &[(&[u8], u64)],
        loops: u32,
        limits: &PictureLimits,
    ) -> Result<(Self, PictureReport), PictureError> {
        let native: Vec<_> = frames
            .iter()
            .map(|(file, duration_us)| raw::ArgandPictureFrame {
                bytes: view(file),
                duration_us: *duration_us,
            })
            .collect();
        read(|out, report| unsafe {
            raw::argand_picture_decode_frames(
                native.as_ptr(),
                native.len(),
                loops,
                limits,
                ptr::null(),
                out,
                report,
            )
        })
    }

    /// A still picture from colors, row by row.
    pub fn from_pixels(size: Size, pixels: &[Rgba]) -> Result<Self, NativeError> {
        ensure_abi()?;
        let image = raw::ArgandImageView {
            pixels: pixels.as_ptr(),
            size,
            stride: size.columns as usize,
            count: pixels.len(),
        };
        let mut handle = ptr::null_mut();
        status(unsafe { raw::argand_picture_from_pixels(&image, ptr::null(), &mut handle) })?;
        Ok(Self::adopt(handle))
    }

    /// For calls of the raw layer. The picture stays this one's.
    pub fn as_ptr(&self) -> *mut raw::ArgandPicture {
        self.0.as_ptr()
    }

    pub fn info(&self) -> PictureInfo {
        unsafe { raw::argand_picture_info(self.as_ptr()) }
    }

    /// The frame shown `elapsed` microseconds after the start, played this way
    /// at `speed` (zero: 1), and how long until the next; zero when none
    /// follows.
    pub fn play_at(
        &self,
        play: PicturePlay,
        speed: f64,
        elapsed: u64,
    ) -> Result<(u32, u64), NativeError> {
        let (mut frame, mut remaining) = (0, 0);
        status(unsafe {
            raw::argand_picture_play(
                self.as_ptr(),
                play,
                speed,
                elapsed,
                &mut frame,
                &mut remaining,
            )
        })?;
        Ok((frame, remaining))
    }

    /// The straight RGBA pixels of a frame, row by row, without gaps.
    pub fn pixels(&self, frame: u32) -> Result<Vec<Rgba>, NativeError> {
        let mut image = raw::ArgandImageView::default();
        status(unsafe { raw::argand_picture_pixels(self.as_ptr(), frame, &mut image) })?;
        let columns = image.size.columns as usize;
        let mut out = Vec::with_capacity(columns * image.size.rows as usize);
        for row in 0..image.size.rows as usize {
            // SAFETY: the view has `count` pixels, valid until another frame
            // is asked for, and each row lies in it.
            out.extend_from_slice(unsafe {
                std::slice::from_raw_parts(image.pixels.add(row * image.stride), columns)
            });
        }
        Ok(out)
    }

    /// The pixels of `area`, in output pixels from the top left of a box of
    /// `bounds` cells, each `cell` pixels large. Where the picture does not
    /// reach they are clear.
    pub fn draw(
        &self,
        frame: u32,
        look: &PictureLook,
        bounds: Size,
        cell: Size,
        area: Rect,
    ) -> Result<Vec<Rgba>, NativeError> {
        let count = (area.size.columns as usize)
            .checked_mul(area.size.rows as usize)
            .filter(|count| *count <= i32::MAX as usize)
            .ok_or_else(|| status(raw::ARGAND_RESULT_OUT_OF_RANGE).unwrap_err())?;
        let mut out = vec![Rgba::default(); count];
        let draw = raw::ArgandPictureDraw {
            frame,
            look: *look,
            box_: bounds,
            cell,
            area,
        };
        status(unsafe {
            raw::argand_picture_draw(
                self.as_ptr(),
                &draw,
                out.as_mut_ptr(),
                area.size.columns as usize,
                count,
            )
        })?;
        Ok(out)
    }
}

impl Clone for Picture {
    fn clone(&self) -> Self {
        Self::adopt(unsafe { raw::argand_picture_retain(self.as_ptr()) })
    }
}

impl Drop for Picture {
    fn drop(&mut self) {
        unsafe { raw::argand_picture_release(self.as_ptr()) };
    }
}

/// A mounted picture. No picture shows nothing but the background. A zero
/// `preferred` is the picture's own size, with one side given the other keeps
/// its shape; a zero `speed` is 1.
#[derive(Default)]
pub struct PictureView<'a> {
    pub picture: Option<&'a Picture>,
    pub paint: PicturePaint,
    pub background: Rgba,
    pub play: PicturePlay,
    pub speed: f64,
    pub start_us: u64,
    pub preferred: Size,
}

impl PictureView<'_> {
    fn native(&self) -> raw::ArgandPictureViewOptions {
        raw::ArgandPictureViewOptions {
            picture: self.picture.map_or(ptr::null_mut(), Picture::as_ptr),
            paint: self.paint,
            background: self.background,
            play: self.play,
            speed: self.speed,
            start_us: self.start_us,
            preferred: self.preferred,
        }
    }
}

/// The part of a picture that a cell shows. [`Picture::draw`] with `bounds`
/// and `cell` draws what the characters stand for, and `tile` times `cell` is
/// where this cell lies in it.
pub struct PicturePlace {
    pub picture: Picture,
    pub frame: u32,
    pub look: PictureLook,
    pub bounds: Size,
    pub cell: Size,
    pub tile: Point,
    /// What is seen through it, clear where it is opaque.
    pub ground: Rgba,
}

impl Frame<'_> {
    /// The picture a cell is a part of. A host of your own that has pixels
    /// puts them there in place of the character.
    pub fn picture(&self, at: Point) -> Option<PicturePlace> {
        let mut out = raw::ArgandPicturePlace::default();
        unsafe { raw::argand_frame_picture(self.as_ptr(), at, &mut out) }.then(|| PicturePlace {
            picture: Picture::adopt(unsafe { raw::argand_picture_retain(out.picture) }),
            frame: out.frame,
            look: out.look,
            bounds: out.box_,
            cell: out.cell,
            tile: out.tile,
            ground: out.ground,
        })
    }

    /// A frame of its own that stays when this one is replaced, with its links
    /// and its pictures.
    pub fn copy(&self) -> Result<OffscreenFrame, NativeError> {
        let mut handle = ptr::null_mut();
        status(unsafe { raw::argand_frame_copy(ptr::null(), self.as_ptr(), &mut handle) })?;
        Ok(OffscreenFrame::from_native(handle))
    }
}

impl Paint<'_> {
    /// Paint a picture over `bounds`. Where it is clear, what is beneath stays.
    pub fn picture(
        &mut self,
        bounds: Rect,
        picture: &Picture,
        options: &PicturePaint,
    ) -> Result<(), NativeError> {
        status(unsafe {
            raw::argand_paint_picture(self.native, bounds, picture.as_ptr(), options)
        })
    }
}

impl Tree {
    /// Mount a picture. The tree holds it, and wakes when a moving one changes.
    pub fn mount_picture(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        options: &PictureView<'_>,
    ) -> Result<Node, CallError> {
        let native = options.native();
        self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_picture_view_mount(tree, parent, mount, &native, out)
        })
    }

    pub fn set_picture(&mut self, node: &Node, options: &PictureView<'_>) -> Result<(), CallError> {
        let native = options.native();
        self.call_with(node, |tree, id| unsafe {
            raw::argand_picture_view_set(tree, id, &native)
        })
    }

    /// Say how many pixels a cell has where the tree is shown, so that pictures
    /// keep their shape. Zero is unknown, which counts as eight by sixteen.
    pub fn set_cell_pixels(&mut self, cell: Size) -> Result<(), CallError> {
        self.finish(unsafe { raw::argand_tree_set_cell_pixels(self.raw(), cell) })
    }

    pub fn cell_pixels(&self) -> Size {
        unsafe { raw::argand_tree_cell_pixels(self.raw()) }
    }
}
