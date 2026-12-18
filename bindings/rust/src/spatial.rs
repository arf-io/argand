//! Spatial meshes, depth-tested lines and points, lights, translucent
//! layers, fragment shades, OBJ decoding, raster snapshots and the mounted
//! model view. Available with the `spatial` feature.

use crate::component::{callback, scoped, CallbackFailures, CallbackPhase};
use crate::tree::Kept;
use crate::{
    ensure_abi, native_error, raw, status, CallError, CompositeOptions, MountOptions, NativeError,
    Node, OffscreenFrame, Paint, Point, Rgba, SampleOptions, Size, Tree, Vec3,
};
use std::ffi::c_void;
use std::ptr::{self, NonNull};
use std::rc::Rc;

pub use raw::{
    ArgandSpatialCamera as SpatialCamera, ArgandSpatialCellHit as SpatialCellHit,
    ArgandSpatialFace as SpatialFace, ArgandSpatialFragment as SpatialFragment,
    ArgandSpatialLight as SpatialLight, ArgandSpatialProjection as SpatialProjection,
    ArgandSpatialRasterSample as SpatialRasterSample, ArgandSpatialTransform as SpatialTransform,
    ArgandSpatialVertex as SpatialVertex,
};

fn invalid() -> NativeError {
    native_error(raw::ARGAND_RESULT_INVALID_ARGUMENT)
}

/// An RGBA texture the raster samples by normalized UV.
#[derive(Clone, Debug)]
pub struct Texture {
    pub size: Size,
    /// Row-major, `size.columns * size.rows` pixels.
    pub pixels: Vec<Rgba>,
}

impl Texture {
    fn native(&self) -> Result<raw::ArgandImageView, NativeError> {
        if self.pixels.len() != self.size.columns as usize * self.size.rows as usize {
            return Err(invalid());
        }
        Ok(raw::ArgandImageView {
            pixels: self.pixels.as_ptr(),
            size: self.size,
            stride: self.size.columns as usize,
            count: self.pixels.len(),
        })
    }
}

/// Mesh data to copy: finite vertices and indexed triangles, with optional
/// colors one per vertex or one per face. A fragment's color is the
/// instance tint multiplied by its face color and its interpolated vertex
/// colors, so any of them can carry translucency.
#[derive(Clone, Copy, Debug, Default)]
pub struct MeshData<'a> {
    pub vertices: &'a [SpatialVertex],
    pub faces: &'a [SpatialFace],
    pub vertex_colors: Option<&'a [Rgba]>,
    pub face_colors: Option<&'a [Rgba]>,
}

struct MeshInner(NonNull<raw::ArgandSpatialMesh>);

impl Drop for MeshInner {
    fn drop(&mut self) {
        unsafe { raw::argand_spatial_mesh_destroy(self.0.as_ptr()) };
    }
}

/// An owned mesh. Clones share the native mesh, which a mounted model view
/// keeps alive for as long as it borrows it.
#[derive(Clone)]
pub struct SpatialMesh(Rc<MeshInner>);

/// How the OBJ reader reads: zero limits are the stock ones.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct SpatialObjOptions {
    /// Reject nonplanar and self-crossing polygons instead of cutting them.
    pub strict_polygons: bool,
    /// The longest number or index, in bytes (zero: 128). A number of any
    /// length rounds to the nearest double.
    pub max_number_bytes: u32,
    /// The most corners of one face (zero: 256). Cutting a face takes time
    /// that grows with the square of its corners or faster.
    pub max_face_vertices: u32,
}

impl SpatialMesh {
    pub fn new(data: MeshData<'_>) -> Result<Self, NativeError> {
        ensure_abi()?;
        if data
            .vertex_colors
            .is_some_and(|c| c.len() != data.vertices.len())
            || data
                .face_colors
                .is_some_and(|c| c.len() != data.faces.len())
        {
            return Err(invalid());
        }
        let native = raw::ArgandSpatialMeshData {
            vertices: data.vertices.as_ptr(),
            vertex_count: data.vertices.len(),
            faces: data.faces.as_ptr(),
            face_count: data.faces.len(),
            vertex_colors: data.vertex_colors.map_or(ptr::null(), <[Rgba]>::as_ptr),
            face_colors: data.face_colors.map_or(ptr::null(), <[Rgba]>::as_ptr),
        };
        let mut handle = ptr::null_mut();
        status(unsafe { raw::argand_spatial_mesh_create(ptr::null(), &native, &mut handle) })?;
        Ok(Self::adopt(handle))
    }

    /// Decode the polygonal Wavefront OBJ subset. Vertices written with the
    /// `v x y z r g b` extension keep their colors. `strict_polygons` rejects
    /// nonplanar and self-crossing polygons instead of cutting them.
    pub fn from_obj(source: &str, strict_polygons: bool) -> Result<Self, NativeError> {
        Self::from_obj_with(
            source,
            SpatialObjOptions {
                strict_polygons,
                ..SpatialObjOptions::default()
            },
        )
    }

    /// The same, with the reader's limits as `options` sets them.
    pub fn from_obj_with(source: &str, options: SpatialObjOptions) -> Result<Self, NativeError> {
        ensure_abi()?;
        let options = raw::ArgandSpatialObjOptions {
            strict_polygons: options.strict_polygons,
            max_number_bytes: options.max_number_bytes,
            max_face_vertices: options.max_face_vertices,
        };
        let mut handle = ptr::null_mut();
        status(unsafe {
            raw::argand_spatial_mesh_decode_obj_with(
                ptr::null(),
                crate::bytes(source),
                &options,
                &mut handle,
            )
        })?;
        Ok(Self::adopt(handle))
    }

    fn adopt(handle: *mut raw::ArgandSpatialMesh) -> Self {
        Self(Rc::new(MeshInner(
            NonNull::new(handle).expect("successful mesh creation returned no handle"),
        )))
    }

    pub(crate) fn raw(&self) -> *const raw::ArgandSpatialMesh {
        self.0 .0.as_ptr()
    }

    fn data(&self) -> raw::ArgandSpatialMeshData {
        let mut out = raw::ArgandSpatialMeshData::default();
        let result = unsafe { raw::argand_spatial_mesh_data(self.raw(), &mut out) };
        debug_assert_eq!(result, raw::ARGAND_RESULT_OK);
        out
    }

    pub fn vertices(&self) -> &[SpatialVertex] {
        let data = self.data();
        unsafe { slice(data.vertices, data.vertex_count) }
    }

    pub fn faces(&self) -> &[SpatialFace] {
        let data = self.data();
        unsafe { slice(data.faces, data.face_count) }
    }

    /// The per-vertex colors, when the mesh has them.
    pub fn vertex_colors(&self) -> Option<&[Rgba]> {
        let data = self.data();
        (!data.vertex_colors.is_null())
            .then(|| unsafe { slice(data.vertex_colors, data.vertex_count) })
    }

    /// The per-face colors, when the mesh has them.
    pub fn face_colors(&self) -> Option<&[Rgba]> {
        let data = self.data();
        (!data.face_colors.is_null()).then(|| unsafe { slice(data.face_colors, data.face_count) })
    }
}

unsafe fn slice<'a, T>(data: *const T, count: usize) -> &'a [T] {
    if count == 0 || data.is_null() {
        &[]
    } else {
        unsafe { std::slice::from_raw_parts(data, count) }
    }
}

/// Depth-tested line segments: consecutive pairs, or one connected strip.
/// Colors interpolate along each segment.
#[derive(Clone, Debug, Default)]
pub struct Lines {
    pub points: Vec<Vec3>,
    /// One per point, or `None` to use `color`.
    pub colors: Option<Vec<Rgba>>,
    pub color: Rgba,
    pub strip: bool,
    /// View units toward the camera.
    pub depth_bias: f64,
    pub transform: Option<SpatialTransform>,
    pub object_id: u64,
    pub owner: u64,
}

/// Depth-tested points drawn as discs. `radius` is in samples and
/// `world_radius` in world units at the point's depth; they add.
#[derive(Clone, Debug, Default)]
pub struct Points {
    pub points: Vec<Vec3>,
    pub colors: Option<Vec<Rgba>>,
    pub color: Rgba,
    pub radius: f64,
    pub world_radius: f64,
    pub depth_bias: f64,
    pub transform: Option<SpatialTransform>,
    pub object_id: u64,
    pub owner: u64,
}

fn raw_lines(lines: &[Lines]) -> Result<Vec<raw::ArgandSpatialLines>, NativeError> {
    lines
        .iter()
        .map(|set| {
            if set
                .colors
                .as_ref()
                .is_some_and(|c| c.len() != set.points.len())
            {
                return Err(invalid());
            }
            Ok(raw::ArgandSpatialLines {
                points: set.points.as_ptr(),
                count: set.points.len(),
                colors: set.colors.as_ref().map_or(ptr::null(), |c| c.as_ptr()),
                color: set.color,
                strip: set.strip,
                depth_bias: set.depth_bias,
                transform: set.transform.as_ref().map_or(ptr::null(), ptr::from_ref),
                object_id: set.object_id,
                owner: set.owner,
            })
        })
        .collect()
}

fn raw_points(points: &[Points]) -> Result<Vec<raw::ArgandSpatialPoints>, NativeError> {
    points
        .iter()
        .map(|set| {
            if set
                .colors
                .as_ref()
                .is_some_and(|c| c.len() != set.points.len())
            {
                return Err(invalid());
            }
            Ok(raw::ArgandSpatialPoints {
                points: set.points.as_ptr(),
                count: set.points.len(),
                colors: set.colors.as_ref().map_or(ptr::null(), |c| c.as_ptr()),
                color: set.color,
                radius: set.radius,
                world_radius: set.world_radius,
                depth_bias: set.depth_bias,
                transform: set.transform.as_ref().map_or(ptr::null(), ptr::from_ref),
                object_id: set.object_id,
                owner: set.owner,
            })
        })
        .collect()
}

/// Replaces the color of every fragment before it is layered; return the new
/// color, with alpha zero to discard the fragment.
pub type FragmentShadeFn = dyn FnMut(&SpatialFragment) -> Result<Rgba, NativeError>;

/// A fragment shade that only has to outlive one rasterization.
pub type ScopedFragmentShade<'a> = dyn FnMut(&SpatialFragment) -> Result<Rgba, NativeError> + 'a;

struct ShadeState<'a> {
    shade: &'a mut ScopedFragmentShade<'a>,
    failures: CallbackFailures,
}

unsafe extern "C" fn fragment_shade(
    user: *mut c_void,
    fragment: *const raw::ArgandSpatialFragment,
    color: *mut raw::ArgandRgba,
) -> raw::ArgandResult {
    let state = unsafe { &mut *user.cast::<ShadeState<'_>>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        unsafe { *color = (state.shade)(&*fragment)? };
        Ok(())
    })
}

/// One mesh drawn by a raster.
#[derive(Clone, Copy)]
pub struct MeshInstance<'a> {
    pub mesh: &'a SpatialMesh,
    /// `None` selects identity.
    pub transform: Option<SpatialTransform>,
    pub object_id: u64,
    pub owner: u64,
    pub tint: Rgba,
    pub texture: Option<&'a Texture>,
    pub sampling: raw::ArgandImageSampling,
}

impl<'a> MeshInstance<'a> {
    pub fn new(mesh: &'a SpatialMesh) -> Self {
        Self {
            mesh,
            transform: None,
            object_id: 0,
            owner: 0,
            tint: Rgba::opaque(255, 255, 255),
            texture: None,
            sampling: raw::ArgandImageSampling::default(),
        }
    }
}

/// Options of a raster snapshot. Translucent fragments are kept per sample,
/// nearest first, and mixed back to front over the nearest opaque fragment
/// and the background.
#[derive(Default)]
pub struct RasterOptions<'a> {
    pub projection: SpatialProjection,
    /// `None` treats transformed coordinates as view space.
    pub camera: Option<SpatialCamera>,
    /// Sample extent; each cell is 2 by 4 samples.
    pub samples: Size,
    pub background: Rgba,
    /// Zero selects the representable limit.
    pub sample_limit: usize,
    pub triangle_limit: usize,
    pub lines: &'a [Lines],
    pub points: &'a [Points],
    /// A zero direction leaves colors unlit.
    pub light: SpatialLight,
    /// Translucent fragments kept per sample: zero selects 4, at most 16.
    pub layers: u32,
    /// How each layer joins the color behind it; `None` is stock.
    pub composite: Option<CompositeOptions>,
    pub shade: Option<&'a mut ScopedFragmentShade<'a>>,
}

/// An owned raster snapshot: samples need no scene, camera or texture after
/// the rasterization that made it.
pub struct SpatialRaster(NonNull<raw::ArgandSpatialRaster>);

/// Shade every closed triangle, line and point at each sample center, nearest
/// first. A panic in the shade closure resumes unwinding here.
pub fn rasterize(
    options: RasterOptions<'_>,
    instances: &[MeshInstance<'_>],
) -> Result<SpatialRaster, NativeError> {
    ensure_abi()?;
    let lines = raw_lines(options.lines)?;
    let points = raw_points(options.points)?;
    let textures: Vec<Option<raw::ArgandImageView>> = instances
        .iter()
        .map(|instance| instance.texture.map(Texture::native).transpose())
        .collect::<Result<_, _>>()?;
    let native_instances: Vec<raw::ArgandSpatialMeshInstance> = instances
        .iter()
        .zip(&textures)
        .map(|(instance, texture)| raw::ArgandSpatialMeshInstance {
            mesh: instance.mesh.raw(),
            transform: instance
                .transform
                .as_ref()
                .map_or(ptr::null(), ptr::from_ref),
            object_id: instance.object_id,
            owner: instance.owner,
            tint: instance.tint,
            texture: texture.as_ref().map_or(ptr::null(), ptr::from_ref),
            sampling: instance.sampling,
        })
        .collect();
    let mut shade = options.shade;
    let mut handle = ptr::null_mut();
    scoped(CallbackPhase::Hook, |failures| {
        let mut state = shade.as_mut().map(|shade| ShadeState {
            shade: &mut **shade,
            failures: failures.clone(),
        });
        let mut native = raw::ArgandSpatialRasterOptions {
            projection: options.projection,
            camera: options.camera.as_ref().map_or(ptr::null(), ptr::from_ref),
            samples: options.samples,
            background: options.background,
            sample_limit: options.sample_limit,
            triangle_limit: options.triangle_limit,
            lines: lines.as_ptr(),
            line_count: lines.len(),
            points: points.as_ptr(),
            point_count: points.len(),
            light: options.light,
            layers: options.layers,
            composite: options
                .composite
                .as_ref()
                .map_or(ptr::null(), ptr::from_ref),
            ..Default::default()
        };
        if let Some(state) = state.as_mut() {
            native.shade = Some(fragment_shade);
            native.shade_user = ptr::from_mut(state).cast();
        }
        unsafe {
            raw::argand_spatial_rasterize(
                ptr::null(),
                &native,
                native_instances.as_ptr(),
                native_instances.len(),
                &mut handle,
            )
        }
    })?;
    Ok(SpatialRaster(
        NonNull::new(handle).expect("successful rasterization returned no handle"),
    ))
}

impl SpatialRaster {
    fn raw(&self) -> *const raw::ArgandSpatialRaster {
        self.0.as_ptr()
    }

    pub fn size(&self) -> Size {
        unsafe { raw::argand_spatial_raster_size(self.raw()) }
    }

    /// Cell dimensions of the 2 by 4 reduction.
    pub fn cell_size(&self) -> Size {
        unsafe { raw::argand_spatial_raster_cell_size(self.raw()) }
    }

    pub fn sample(&self, position: Point) -> Result<SpatialRasterSample, NativeError> {
        let mut out = SpatialRasterSample::default();
        status(unsafe { raw::argand_spatial_raster_sample(self.raw(), position, &mut out) })?;
        Ok(out)
    }

    /// Reduce the tiles into an owned terminal frame.
    pub fn frame(&self, options: SampleOptions) -> Result<OffscreenFrame, NativeError> {
        let mut out = ptr::null_mut();
        status(unsafe {
            raw::argand_spatial_raster_frame_with(self.raw(), options, ptr::null(), &mut out)
        })?;
        Ok(OffscreenFrame::from_native(out))
    }

    /// The covered sample closest to a cell's center, or `None` on a miss.
    pub fn cell_hit(&self, cell: Point) -> Result<Option<SpatialCellHit>, NativeError> {
        let mut found = false;
        let mut out = SpatialCellHit::default();
        status(unsafe {
            raw::argand_spatial_raster_cell_hit(self.raw(), cell, &mut found, &mut out)
        })?;
        Ok(found.then_some(out))
    }
}

impl Drop for SpatialRaster {
    fn drop(&mut self) {
        unsafe { raw::argand_spatial_raster_destroy(self.0.as_ptr()) };
    }
}

impl Paint<'_> {
    /// Paint a raster at a component-local cell origin.
    pub fn paint_raster(
        &mut self,
        raster: &SpatialRaster,
        origin: Point,
        options: SampleOptions,
    ) -> Result<(), NativeError> {
        status(unsafe {
            raw::argand_spatial_raster_paint_with(raster.raw(), self.native, origin, options)
        })
    }
}

/// A mounted view of one mesh, with optional extra lines and points, drawn
/// through the spatial raster. Every member is optional except the mesh. The
/// native pointer members of `options` are filled in from the typed members
/// when mounted, whatever they hold.
pub struct ModelView {
    /// Start from `raw::argand_model_view_options`' recommended view with `new`.
    pub options: raw::ArgandModelViewOptions,
    pub mesh: SpatialMesh,
    pub texture: Option<Texture>,
    pub lines: Vec<Lines>,
    pub points: Vec<Points>,
    pub composite: Option<CompositeOptions>,
    pub shade: Option<Box<FragmentShadeFn>>,
}

impl ModelView {
    /// Braille sampling, a light that follows the camera from its upper left,
    /// and a three-quarter orbit.
    pub fn new(mesh: SpatialMesh) -> Self {
        Self {
            options: unsafe { raw::argand_model_view_options(mesh.raw()) },
            mesh,
            texture: None,
            lines: Vec::new(),
            points: Vec::new(),
            composite: None,
            shade: None,
        }
    }

    pub fn shade(
        mut self,
        shade: impl FnMut(&SpatialFragment) -> Result<Rgba, NativeError> + 'static,
    ) -> Self {
        self.shade = Some(Box::new(shade));
        self
    }
}

/// What a mounted model view keeps: everything its native options borrow.
struct ModelViewState {
    _mesh: SpatialMesh,
    _texture: Option<Box<(Texture, raw::ArgandImageView)>>,
    _lines: Vec<Lines>,
    raw_lines: Vec<raw::ArgandSpatialLines>,
    _points: Vec<Points>,
    raw_points: Vec<raw::ArgandSpatialPoints>,
    composite: Option<Box<CompositeOptions>>,
    shade: Option<Box<ViewShade>>,
}

/// The closure of a model view's shade, with the tree's failure list.
struct ViewShade {
    shade: Box<FragmentShadeFn>,
    failures: CallbackFailures,
}

unsafe extern "C" fn view_shade(
    user: *mut c_void,
    fragment: *const raw::ArgandSpatialFragment,
    color: *mut raw::ArgandRgba,
) -> raw::ArgandResult {
    // The user pointer is the boxed `ViewShade`, whose address never changes.
    let state = unsafe { &mut *user.cast::<ViewShade>() };
    let failures = state.failures.clone();
    callback(&failures, CallbackPhase::Hook, || {
        unsafe { *color = (state.shade)(&*fragment)? };
        Ok(())
    })
}

impl ModelView {
    fn build(
        self,
        failures: CallbackFailures,
    ) -> Result<(raw::ArgandModelViewOptions, Box<ModelViewState>), NativeError> {
        let texture = match self.texture {
            Some(texture) => {
                let view = texture.native()?;
                Some(Box::new((texture, view)))
            }
            None => None,
        };
        let raw_lines = raw_lines(&self.lines)?;
        let raw_points = raw_points(&self.points)?;
        let mut state = Box::new(ModelViewState {
            _mesh: self.mesh.clone(),
            _texture: texture,
            _lines: self.lines,
            raw_lines,
            _points: self.points,
            raw_points,
            composite: self.composite.map(Box::new),
            shade: None,
        });
        let mut native = self.options;
        native.mesh = self.mesh.raw();
        // The view's own texture view must not move: it lives in the box.
        native.texture = state
            ._texture
            .as_ref()
            .map_or(ptr::null(), |boxed| &boxed.1 as *const _);
        native.lines = state.raw_lines.as_ptr();
        native.line_count = state.raw_lines.len();
        native.points = state.raw_points.as_ptr();
        native.point_count = state.raw_points.len();
        native.composite = state
            .composite
            .as_deref()
            .map_or(ptr::null(), ptr::from_ref);
        native.shade = None;
        native.shade_user = ptr::null_mut();
        if let Some(shade) = self.shade {
            let mut view_shade_state = Box::new(ViewShade { shade, failures });
            native.shade = Some(view_shade);
            native.shade_user = ptr::from_mut(&mut *view_shade_state).cast();
            state.shade = Some(view_shade_state);
        }
        Ok((native, state))
    }
}

impl Tree {
    /// Mount a model view: a leaf that fills its assigned cells. The tree
    /// keeps the mesh, texture and extra geometry for the life of the node.
    pub fn mount_model_view(
        &mut self,
        parent: Option<&Node>,
        mount: MountOptions,
        view: ModelView,
    ) -> Result<Node, CallError> {
        let (native, state) = view.build(self.failures())?;
        let node = self.mount_with(parent, |tree, parent, out| unsafe {
            raw::argand_model_view_mount(tree, parent, mount, &native, out)
        })?;
        self.keep(&node, Kept::Content, state);
        Ok(node)
    }

    /// Replace every option of a mounted model view, or leave the prior ones.
    pub fn set_model_view(&mut self, node: &Node, view: ModelView) -> Result<(), CallError> {
        let (native, state) = view.build(self.failures())?;
        self.call_with(node, |tree, id| unsafe {
            raw::argand_model_view_set(tree, id, &native)
        })?;
        self.keep(node, Kept::Content, state);
        Ok(())
    }

    /// The mesh fragment under a component-local cell of the last painted
    /// frame, or `None` on a miss.
    pub fn model_view_hit(
        &self,
        node: &Node,
        cell: Point,
    ) -> Result<Option<SpatialCellHit>, NativeError> {
        let mut found = false;
        let mut out = SpatialCellHit::default();
        self.read_with(node, |tree, id| unsafe {
            raw::argand_model_view_hit(tree, id, cell, &mut found, &mut out)
        })?;
        Ok(found.then_some(out))
    }
}
