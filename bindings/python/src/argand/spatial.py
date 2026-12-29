"""Spatial geometry, meshes, the depth-tested rasterizer and the mounted model view.

Vectors are (x, y, z) tuples and colors are (r, g, b, a) tuples or 0xRRGGBB. An owned `Mesh`, `Raster`
or `Path` is closed explicitly or by its context manager. A mesh mounted in a model view is pinned by
the tree until that node is removed or its options are replaced, and refuses to close meanwhile.
Rasterizer callbacks (`shade`) report failures as `CallError`.
"""

from dataclasses import dataclass, field
from enum import IntEnum, IntFlag
from threading import RLock

from ._base import check, counted, ensure_abi
from ._bridge import Call, Hooks, run
from ._components import require
from ._values import cell_point, cell_size, point2, rgba, rgba_tuple, vec3, vec3_tuple, write_rgba
from .blend import Composite
from .canvas import SampleOptions, GlyphStyle
from .raw import ffi, lib
from .surface import OffscreenFrame

require("spatial")

IDENTITY = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0))


class ProjectionKind(IntEnum):
    PERSPECTIVE = lib.ARGAND_SPATIAL_PERSPECTIVE
    ORTHOGRAPHIC = lib.ARGAND_SPATIAL_ORTHOGRAPHIC


class FragmentKind(IntEnum):
    TRIANGLE = lib.ARGAND_SPATIAL_TRIANGLE
    LINE = lib.ARGAND_SPATIAL_LINE
    POINT = lib.ARGAND_SPATIAL_POINT


class ModelDraw(IntEnum):
    FACES = lib.ARGAND_MODEL_FACES
    WIRE = lib.ARGAND_MODEL_WIRE
    FACES_AND_WIRE = lib.ARGAND_MODEL_FACES_AND_WIRE
    POINTS = lib.ARGAND_MODEL_POINTS


class ModelGesture(IntFlag):
    """What a hand does with a model view's orbit."""

    TURN = lib.ARGAND_MODEL_GESTURE_TURN
    ZOOM = lib.ARGAND_MODEL_GESTURE_ZOOM
    RETURN = lib.ARGAND_MODEL_GESTURE_RETURN
    MOUSE = lib.ARGAND_MODEL_GESTURE_MOUSE


@dataclass(frozen=True)
class Transform:
    """An affine transform: a row-major 3x3 linear part acting on column vectors, then a translation."""

    linear: tuple = IDENTITY
    translation: tuple = (0.0, 0.0, 0.0)

    @classmethod
    def create(cls, *, translation=(0, 0, 0), pivot=(0, 0, 0), scale=(1, 1, 1), rotation_axis=(0, 0, 1),
               rotation_radians=0.0):
        """Scale, then rotate about the pivot, then translate."""
        options = ffi.new("ArgandSpatialTransformOptions *", {
            "translation": vec3(translation), "pivot": vec3(pivot), "scale": vec3(scale),
            "rotation_axis": vec3(rotation_axis), "rotation_radians": rotation_radians})
        out = ffi.new("ArgandSpatialTransform *")
        check(lib.argand_spatial_transform_create(options, out))
        return cls._read(out)

    @classmethod
    def _read(cls, native):
        return cls(tuple(tuple(native.linear[row][column] for column in range(3)) for row in range(3)),
                   vec3_tuple(native.translation))

    def _native(self):
        return ffi.new("ArgandSpatialTransform *", {"linear": [list(row) for row in self.linear],
                                               "translation": vec3(self.translation)})

    def compose(self, inner):
        """The transform that applies `inner` first and this one second."""
        out = ffi.new("ArgandSpatialTransform *")
        check(lib.argand_spatial_transform_compose(self._native(), inner._native(), out))
        return Transform._read(out)

    def inverse(self):
        out = ffi.new("ArgandSpatialTransform *")
        check(lib.argand_spatial_transform_inverse(self._native(), out))
        return Transform._read(out)

    def point(self, value):
        out = ffi.new("ArgandVec3 *")
        check(lib.argand_spatial_transform_point(self._native(), vec3(value), out))
        return vec3_tuple(out)

    def direction(self, value):
        out = ffi.new("ArgandVec3 *")
        check(lib.argand_spatial_transform_direction(self._native(), vec3(value), out))
        return vec3_tuple(out)


@dataclass(frozen=True)
class Camera:
    """A camera pose in world space: a right-handed orthonormal basis; visible points have negative view z."""

    position: tuple
    right: tuple
    up: tuple
    backward: tuple
    tolerance: float = 0.0

    @classmethod
    def _read(cls, native):
        return cls(vec3_tuple(native.position), vec3_tuple(native.right), vec3_tuple(native.up),
                   vec3_tuple(native.backward), native.tolerance)

    def _record(self):
        return {"position": vec3(self.position), "right": vec3(self.right), "up": vec3(self.up),
                "backward": vec3(self.backward), "tolerance": self.tolerance}

    def _native(self):
        return ffi.new("ArgandSpatialCamera *", self._record())

    @classmethod
    def look_at(cls, position, target, up_hint=(0, 1, 0)):
        out = ffi.new("ArgandSpatialCamera *")
        check(lib.argand_spatial_camera_look_at(vec3(position), vec3(target), vec3(up_hint), out))
        return cls._read(out)

    @classmethod
    def orbit(cls, target, radius, azimuth, elevation):
        """Orbit world +Y; at zero azimuth and elevation the camera is on +Z."""
        out = ffi.new("ArgandSpatialCamera *")
        check(lib.argand_spatial_camera_orbit(vec3(target), radius, azimuth, elevation, out))
        return cls._read(out)

    def fly(self, local_translation, yaw=0.0, pitch=0.0, roll=0.0):
        out = ffi.new("ArgandSpatialCamera *")
        check(lib.argand_spatial_camera_fly(self._native(), vec3(local_translation), yaw, pitch, roll, out))
        return Camera._read(out)

    def to_view(self, world_point):
        out = ffi.new("ArgandVec3 *")
        check(lib.argand_spatial_camera_to_view(self._native(), vec3(world_point), out))
        return vec3_tuple(out)


@dataclass(frozen=True)
class Projection:
    """In perspective mode the half extents are slopes at depth one; in orthographic mode they are
    view-space distances. Depth is -view.z."""

    kind: int = ProjectionKind.PERSPECTIVE
    half_width: float = 1.0
    half_height: float = 1.0
    near_depth: float = 1.0
    far_depth: float = 100.0

    def _record(self):
        return {"kind": self.kind, "half_width": self.half_width, "half_height": self.half_height,
                "near_depth": self.near_depth, "far_depth": self.far_depth}

    def project(self, view):
        """(visible, screen x, screen y, depth) of a view-space point."""
        visible = ffi.new("bool *")
        out = ffi.new("ArgandSpatialProjected *")
        check(lib.argand_spatial_project(ffi.new("ArgandSpatialProjection *", self._record()), vec3(view), visible, out))
        return bool(visible[0]), out.screen.x, out.screen.y, out.depth


@dataclass(frozen=True)
class Image:
    """RGBA pixels, row-major, for a mesh texture."""

    width: int
    height: int
    pixels: tuple
    filter: int = lib.ARGAND_IMAGE_NEAREST

    def _native(self, keep):
        colors = ffi.new("ArgandRgba[]", [rgba(p) for p in self.pixels])
        keep.append(colors)
        view = ffi.new("ArgandImageView *", {"pixels": colors, "size": cell_size((self.width, self.height)),
                                         "stride": self.width, "count": len(self.pixels)})
        keep.append(view)
        return view, {"filter": self.filter}


@dataclass(frozen=True)
class MeshData:
    vertices: tuple        # ((x, y, z), (u, v)) per vertex
    faces: tuple           # ((a, b, c), primitive_id) per face
    vertex_colors: tuple | None = None
    face_colors: tuple | None = None


class Mesh:
    """An owned indexed triangle mesh. Close it, or use it as a context manager.

    While a node borrows the mesh (a model view) `close` raises `RuntimeError`."""

    def __init__(self, native):
        self._native = ffi.gc(native, lib.argand_spatial_mesh_destroy)
        self._lock = RLock()
        self._pins = 0

    @classmethod
    def create(cls, vertices, faces, *, vertex_colors=None, face_colors=None):
        """A copy of finite `vertices` ((x, y, z) or ((x, y, z), (u, v))) and `faces` ((a, b, c) or
        ((a, b, c), primitive_id)), with optional per-vertex or per-face colors."""
        ensure_abi()
        native_vertices = ffi.new("ArgandSpatialVertex[]", [
            {"position": vec3(v[0] if isinstance(v[0], tuple) else v),
             "uv": point2(v[1] if isinstance(v[0], tuple) else (0, 0))} for v in vertices])
        native_faces = ffi.new("ArgandSpatialFace[]", [
            {"indices": list(f[0] if isinstance(f[0], tuple) else f), "primitive_id": f[1] if isinstance(f[0], tuple) else i}
            for i, f in enumerate(faces)])
        colors = ffi.new("ArgandRgba[]", [rgba(c) for c in vertex_colors]) if vertex_colors else ffi.NULL
        face_native = ffi.new("ArgandRgba[]", [rgba(c) for c in face_colors]) if face_colors else ffi.NULL
        data = ffi.new("ArgandSpatialMeshData *", {
            "vertices": native_vertices, "vertex_count": len(vertices), "faces": native_faces,
            "face_count": len(faces), "vertex_colors": colors, "face_colors": face_native})
        out = ffi.new("ArgandSpatialMesh **")
        check(lib.argand_spatial_mesh_create(ffi.NULL, data, out))
        return cls(out[0])

    @classmethod
    def from_obj(cls, source, *, strict_polygons=False, max_number_bytes=0, max_face_vertices=0):
        """Decode the Wavefront OBJ subset: counted bytes or text. Vertices written `v x y z r g b` keep
        their colors. `strict_polygons` rejects nonplanar or self-crossing polygons instead of cutting them.
        `max_number_bytes` is the longest number or index, in bytes (zero: 128), and `max_face_vertices` the most
        corners of one face (zero: 256)."""
        ensure_abi()
        owner, view = counted(source)
        options = ffi.new("ArgandSpatialObjOptions *", {"strict_polygons": strict_polygons, "max_number_bytes": max_number_bytes,
                                                         "max_face_vertices": max_face_vertices})
        out = ffi.new("ArgandSpatialMesh **")
        check(lib.argand_spatial_mesh_decode_obj_with(ffi.NULL, view, options, out))
        return cls(out[0])

    def _handle(self):
        if self._native == ffi.NULL:
            raise ReferenceError("Argand mesh is closed")
        return self._native

    def _pin(self):
        with self._lock:
            self._pins += 1

    def _unpin(self):
        with self._lock:
            self._pins -= 1

    def close(self):
        with self._lock:
            if self._pins:
                raise RuntimeError("the mesh is mounted in a model view")
            handle, self._native = self._native, ffi.NULL
            if handle != ffi.NULL:
                ffi.release(handle)

    def __enter__(self):
        self._handle()
        return self

    def __exit__(self, *_):
        self.close()

    def data(self):
        """A copy of the mesh's vertices, faces and colors."""
        out = ffi.new("ArgandSpatialMeshData *")
        check(lib.argand_spatial_mesh_data(self._handle(), out))
        vertices = tuple((vec3_tuple(out.vertices[i].position), (out.vertices[i].uv.x, out.vertices[i].uv.y))
                         for i in range(out.vertex_count))
        faces = tuple((tuple(out.faces[i].indices), int(out.faces[i].primitive_id)) for i in range(out.face_count))
        vertex_colors = tuple(rgba_tuple(out.vertex_colors[i]) for i in range(out.vertex_count)) \
            if out.vertex_colors != ffi.NULL else None
        face_colors = tuple(rgba_tuple(out.face_colors[i]) for i in range(out.face_count)) \
            if out.face_colors != ffi.NULL else None
        return MeshData(vertices, faces, vertex_colors, face_colors)


@dataclass(frozen=True)
class MeshInstance:
    mesh: Mesh
    transform: Transform | None = None
    object_id: int = 0
    owner: int = 0
    tint: tuple = (255, 255, 255, 255)
    texture: Image | None = None

    def _record(self, keep):
        transform = None
        if self.transform is not None:
            transform = self.transform._native()
            keep.append(transform)
        texture, sampling = (None, {})
        if self.texture is not None:
            texture, sampling = self.texture._native(keep)
        return {"mesh": self.mesh._handle(), "transform": transform or ffi.NULL, "object_id": self.object_id,
                "owner": self.owner, "tint": rgba(self.tint), "texture": texture or ffi.NULL,
                "sampling": sampling}


@dataclass(frozen=True)
class Lines:
    """Depth-tested line segments: consecutive pairs, or one connected `strip`. Colors interpolate along
    each segment; `depth_bias` moves toward the camera in view units."""

    points: tuple
    colors: tuple | None = None
    color: tuple = (255, 255, 255, 255)
    strip: bool = False
    depth_bias: float = 0.0
    transform: Transform | None = None
    object_id: int = 0
    owner: int = 0

    def _record(self, keep):
        points = ffi.new("ArgandVec3[]", [vec3(p) for p in self.points])
        colors = ffi.new("ArgandRgba[]", [rgba(c) for c in self.colors]) if self.colors else ffi.NULL
        transform = self.transform._native() if self.transform else ffi.NULL
        keep.extend((points, colors, transform))
        return {"points": points, "count": len(self.points), "colors": colors, "color": rgba(self.color),
                "strip": self.strip, "depth_bias": self.depth_bias, "transform": transform,
                "object_id": self.object_id, "owner": self.owner}


@dataclass(frozen=True)
class Points:
    """Depth-tested points drawn as discs; `radius` is in samples and `world_radius` in world units at the
    point's depth; they add, and a total of zero draws the single nearest sample."""

    points: tuple
    colors: tuple | None = None
    color: tuple = (255, 255, 255, 255)
    radius: float = 0.0
    world_radius: float = 0.0
    depth_bias: float = 0.0
    transform: Transform | None = None
    object_id: int = 0
    owner: int = 0

    def _record(self, keep):
        points = ffi.new("ArgandVec3[]", [vec3(p) for p in self.points])
        colors = ffi.new("ArgandRgba[]", [rgba(c) for c in self.colors]) if self.colors else ffi.NULL
        transform = self.transform._native() if self.transform else ffi.NULL
        keep.extend((points, colors, transform))
        return {"points": points, "count": len(self.points), "colors": colors, "color": rgba(self.color),
                "radius": self.radius, "world_radius": self.world_radius, "depth_bias": self.depth_bias,
                "transform": transform, "object_id": self.object_id, "owner": self.owner}


@dataclass(frozen=True)
class Light:
    """Flat lighting. A zero direction leaves colors unlit. intensity = ambient + (1 - ambient) *
    max(0, normal . -direction), in linear light. `view_space` makes the direction follow the camera."""

    direction: tuple = (0.0, 0.0, 0.0)
    ambient: float = 0.0
    view_space: bool = False

    def _record(self):
        return {"direction": vec3(self.direction), "ambient": self.ambient, "view_space": self.view_space}

    @classmethod
    def _read(cls, native):
        return cls(vec3_tuple(native.direction), native.ambient, bool(native.view_space))


@dataclass(frozen=True)
class Fragment:
    """One shaded fragment offered to a shade callback."""

    kind: int
    object_id: int
    primitive_id: int
    sample: tuple
    depth: float
    view: tuple
    normal: tuple
    weights: tuple
    uv: tuple
    color: tuple


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_fragment_shade(user, fragment, color):
    def body(hooks):
        value = Fragment(FragmentKind(fragment.kind), int(fragment.object_id), int(fragment.primitive_id),
                         (fragment.sample.x, fragment.sample.y), fragment.depth, vec3_tuple(fragment.view),
                         vec3_tuple(fragment.normal), vec3_tuple(fragment.weights), (fragment.uv.x, fragment.uv.y),
                         rgba_tuple(fragment.color))
        replacement = hooks.callables["shade"](value)
        if replacement is not None:
            write_rgba(color[0], replacement)

    return run(user, "fragment shade", body)


@dataclass(frozen=True)
class RasterOptions:
    """What to rasterize: `samples` is the (columns, rows) sample grid, 2 by 4 samples per cell.

    `layers` keeps that many translucent fragments per sample (zero is 4, at most 16); `composite` is how
    each layer joins the color behind it. `shade(Fragment) -> color | None` replaces the color of every
    fragment before it is layered; alpha zero discards the fragment."""

    projection: Projection = field(default_factory=Projection)
    camera: Camera | None = None
    samples: tuple = (0, 0)
    background: tuple = (0, 0, 0, 255)
    sample_limit: int = 0
    triangle_limit: int = 0
    lines: tuple = ()
    points: tuple = ()
    light: Light = field(default_factory=Light)
    layers: int = 0
    composite: Composite | None = None
    shade: object = None

    def _record(self, call, keep):
        lines = ffi.new("ArgandSpatialLines[]", [item._record(keep) for item in self.lines]) if self.lines else ffi.NULL
        points = ffi.new("ArgandSpatialPoints[]", [item._record(keep) for item in self.points]) if self.points else ffi.NULL
        camera = self.camera._native() if self.camera else ffi.NULL
        composite = self.composite._native(keep) if self.composite else ffi.NULL
        hooks = call.hooks(shade=self.shade)
        keep.extend((lines, points, camera, hooks))
        return {"projection": self.projection._record(), "camera": camera, "samples": cell_size(self.samples),
                "background": rgba(self.background), "sample_limit": self.sample_limit,
                "triangle_limit": self.triangle_limit, "lines": lines, "line_count": len(self.lines),
                "points": points, "point_count": len(self.points), "light": self.light._record(),
                "layers": self.layers, "composite": composite,
                "shade": lib.argand_py_fragment_shade if self.shade else ffi.NULL, "shade_user": hooks.handle}


@dataclass(frozen=True)
class RasterSample:
    color: tuple
    owner: int
    covered: bool
    object_id: int
    primitive_id: int
    depth: float
    uv: tuple

    @classmethod
    def _read(cls, native):
        return cls(rgba_tuple(native.color), int(native.owner), bool(native.covered), int(native.object_id),
                   int(native.primitive_id), native.depth, (native.uv.x, native.uv.y))


@dataclass(frozen=True)
class CellHit:
    sample_position: tuple
    sample: RasterSample


def _cell_hit(native):
    return CellHit((native.sample_position.x, native.sample_position.y), RasterSample._read(native.sample))


class Raster:
    """An owned snapshot of rasterized samples; it needs no scene, camera or texture after creation."""

    def __init__(self, native):
        self._native = ffi.gc(native, lib.argand_spatial_raster_destroy)

    def _handle(self):
        if self._native == ffi.NULL:
            raise ReferenceError("Argand raster is closed")
        return self._native

    def close(self):
        handle, self._native = self._native, ffi.NULL
        if handle != ffi.NULL:
            ffi.release(handle)

    def __enter__(self):
        self._handle()
        return self

    def __exit__(self, *_):
        self.close()

    @property
    def size(self):
        size = lib.argand_spatial_raster_size(self._handle())
        return size.columns, size.rows

    @property
    def cell_size(self):
        size = lib.argand_spatial_raster_cell_size(self._handle())
        return size.columns, size.rows

    def sample(self, at):
        out = ffi.new("ArgandSpatialRasterSample *")
        check(lib.argand_spatial_raster_sample(self._handle(), ffi.new("ArgandCellPoint *", cell_point(at))[0], out))
        return RasterSample._read(out)

    def cell_hit(self, cell):
        """The covered sample closest to the cell center, or None."""
        found = ffi.new("bool *")
        out = ffi.new("ArgandSpatialCellHit *")
        check(lib.argand_spatial_raster_cell_hit(self._handle(), ffi.new("ArgandCellPoint *", cell_point(cell))[0],
                                             found, out))
        return _cell_hit(out) if found[0] else None

    def frame(self, options=SampleOptions(GlyphStyle.BRAILLE)):
        """The 2 by 4 tiles reduced to an owned `OffscreenFrame`."""
        out = ffi.new("ArgandFrame **")
        check(lib.argand_spatial_raster_frame_with(self._handle(), options._native(), ffi.NULL, out))
        return OffscreenFrame._adopt(out[0])

    def paint(self, paint, origin=(0, 0), options=SampleOptions(GlyphStyle.BRAILLE)):
        """Paint at a component-local cell origin through a `Paint` context."""
        check(lib.argand_spatial_raster_paint_with(self._handle(), paint._handle(),
                                               ffi.new("ArgandCellPoint *", cell_point(origin))[0], options._native()))


def rasterize(options, instances):
    """Shade every closed triangle, line and point at each sample center, nearest first (argand_spatial_rasterize)."""
    ensure_abi()
    call = Call()
    keep = []
    records = ffi.new("ArgandSpatialMeshInstance[]", [item._record(keep) for item in instances]) if instances else ffi.NULL
    native = ffi.new("ArgandSpatialRasterOptions *", options._record(call, keep))
    out = ffi.new("ArgandSpatialRaster **")
    call._finish(lib.argand_spatial_rasterize(ffi.NULL, native, records, len(instances), out))
    return Raster(out[0])


@dataclass(frozen=True)
class ModelMirror:
    """A surface that shows the stars of the backdrop the model stands in. `strength` is 0 to 1, how much of the
    surface is mirror; zero reflects nothing. `backdrop` is the node to reflect, wherever it is in the tree; None
    takes the nearest one beneath the model. It follows the stars by itself as they twinkle, drift and turn."""

    strength: float = 0.0
    backdrop: object = None


@dataclass(frozen=True)
class ModelViewOptions:
    """A mounted view of one mesh with optional extra lines and points. A default record draws the mesh
    unlit, one color per cell, framed by an orbit camera that fits its bounds; `ModelViewOptions.recommended`
    returns the SDK's starting point (braille sampling, a light that follows the camera from its upper left,
    and a three-quarter orbit).

    `transform` None is identity; `tint` with zero alpha selects opaque white; `camera` and `projection` apply
    when `custom_camera` is set; otherwise `azimuth`, `elevation`, `distance` (zero fits the bounds),
    `field_of_view` (zero is 0.7) and `orthographic` frame the mesh. `turn_per_second` adds to the azimuth
    under full motion, repainting every `frame_us` (zero is 33 ms). `wire` colors the wire and point modes;
    zero alpha selects the mesh's vertex colors, or the tint. `gestures` adds `ModelGesture` flags together:
    what a hand does with the orbit of a hit testable view; 0 hears nothing.
    `mirror` reflects the stars behind the model."""

    mesh: Mesh | None = None
    preferred: tuple = (0, 0)
    transform: Transform | None = None
    tint: tuple = (0, 0, 0, 0)
    background: tuple = (0, 0, 0, 0)
    wire: tuple = (0, 0, 0, 0)
    texture: Image | None = None
    draw: int = ModelDraw.FACES
    custom_camera: bool = False
    orthographic: bool = False
    camera: Camera | None = None
    projection: Projection | None = None
    azimuth: float = 0.0
    elevation: float = 0.0
    distance: float = 0.0
    field_of_view: float = 0.0
    turn_per_second: float = 0.0
    frame_us: int = 0
    light: Light = field(default_factory=Light)
    point_radius: float = 0.0
    sample: SampleOptions = field(default_factory=SampleOptions)
    lines: tuple = ()
    points: tuple = ()
    layers: int = 0
    composite: Composite | None = None
    shade: object = None
    gestures: int = 0
    mirror: ModelMirror = field(default_factory=ModelMirror)

    @classmethod
    def recommended(cls, mesh):
        native = lib.argand_model_view_options(mesh._handle())
        return cls(mesh=mesh, light=Light._read(native.light), sample=SampleOptions(native.sample.mode,
                                                                                    native.sample.average),
                   azimuth=native.azimuth, elevation=native.elevation, field_of_view=native.field_of_view,
                   frame_us=int(native.frame_us), tint=rgba_tuple(native.tint), background=rgba_tuple(native.background))

    def _native(self, owner, keep):
        native = ffi.new("ArgandModelViewOptions *")
        native.mesh = self.mesh._handle() if self.mesh is not None else ffi.NULL
        native.preferred = cell_size(self.preferred)
        if self.transform is not None:
            native.transform = self.transform._native()[0]
        native.tint, native.background, native.wire = rgba(self.tint), rgba(self.background), rgba(self.wire)
        if self.texture is not None:
            view, sampling = self.texture._native(keep)
            native.texture, native.texture_sampling = view, sampling
        native.draw = self.draw
        native.custom_camera, native.orthographic = self.custom_camera, self.orthographic
        if self.camera is not None:
            native.camera = self.camera._native()[0]
        if self.projection is not None:
            native.projection = ffi.new("ArgandSpatialProjection *", self.projection._record())[0]
        native.azimuth, native.elevation, native.distance = self.azimuth, self.elevation, self.distance
        native.field_of_view, native.turn_per_second, native.frame_us = (self.field_of_view,
                                                                         self.turn_per_second, self.frame_us)
        native.light = ffi.new("ArgandSpatialLight *", self.light._record())[0]
        native.point_radius = self.point_radius
        native.sample = self.sample._native()
        if self.lines:
            lines = ffi.new("ArgandSpatialLines[]", [item._record(keep) for item in self.lines])
            keep.append(lines)
            native.lines, native.line_count = lines, len(self.lines)
        if self.points:
            points = ffi.new("ArgandSpatialPoints[]", [item._record(keep) for item in self.points])
            keep.append(points)
            native.points, native.point_count = points, len(self.points)
        native.layers = self.layers
        if self.composite is not None:
            native.composite = self.composite._native(keep)
        if self.shade is not None:
            hooks = Hooks(owner, shade=self.shade)
            keep.append(hooks)
            native.shade, native.shade_user = lib.argand_py_fragment_shade, hooks.handle
        native.gestures = self.gestures
        native.mirror.strength = self.mirror.strength
        native.mirror.backdrop = owner._id(self.mirror.backdrop)
        keep.append(native)
        return native


class ModelViewMixin:
    """Tree methods for the mounted model view."""

    def mount_model_view(self, options, *, parent=None, enabled=True, focusable=False, hit_testable=True):
        """Mount a leaf that fills its assigned cells. The tree keeps the mesh, texture, extra geometry and
        shade alive until the node is removed or `set_model_view` replaces them."""
        keep = []
        native = options._native(self, keep)
        node = self._mount_stock(lib.argand_model_view_mount, parent, (enabled, focusable, hit_testable), native)
        self.retain(node, "model_view", options.mesh, *keep)
        return node

    def set_model_view(self, node, options):
        keep = []
        native = options._native(self, keep)
        self._update_stock(lib.argand_model_view_set, node, native)
        self.retain(node, "model_view", options.mesh, *keep)

    def model_view_orbit(self, node):
        """What hands have added to the options' orbit: (azimuth, elevation, zoom), in radians and times as near."""
        with self._lock:
            out = ffi.new("ArgandModelOrbit *")
            check(lib.argand_model_view_orbit(self._handle(), self._id(node), out))
            return (out.azimuth, out.elevation, out.zoom)

    def set_model_view_orbit(self, node, azimuth=0.0, elevation=0.0, zoom=1.0):
        """Put the orbit elsewhere; without numbers it is as the options have it."""
        with self._lock:
            check(lib.argand_model_view_set_orbit(self._handle(), self._id(node),
                                                  ffi.new("ArgandModelOrbit *", (azimuth, elevation, zoom))))

    def model_view_hit(self, node, cell):
        """The mesh fragment under a component-local cell of the last painted frame, or None."""
        with self._lock:
            found = ffi.new("bool *")
            out = ffi.new("ArgandSpatialCellHit *")
            check(lib.argand_model_view_hit(self._handle(), self._id(node),
                                        ffi.new("ArgandCellPoint *", cell_point(cell))[0], found, out))
            return _cell_hit(out) if found[0] else None
