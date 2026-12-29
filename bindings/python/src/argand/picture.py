"""Pictures from PNG, JPEG and GIF files, still and moving.

    with Picture.decode(open("card.png", "rb").read()) as picture, Tree() as tree:
        tree.mount_picture(PictureView(picture))

A tree that shows a picture holds it too, so it may be closed while it is on the screen. A terminal that can show pixels
gets the picture itself, any other gets characters: `lib.argand_posix_host_open` asks it when the capabilities'
`pictures.way` is `lib.ARGAND_PICTURES_ASK`. What shows the same picture shares it without a lock: use it, and run the
trees that show it, from one thread at a time.
"""

from dataclasses import dataclass, field
from enum import IntEnum

from ._base import NativeError, check, counted, ensure_abi
from ._values import cell_point, cell_size, rgba, rgba_tuple, rgba_tuple_of
from .assets import _Owned
from .canvas import GlyphStyle
from .raw import ffi, lib


class PictureFormat(IntEnum):
    UNKNOWN = lib.ARGAND_PICTURE_UNKNOWN
    PIXELS = lib.ARGAND_PICTURE_PIXELS
    PNG = lib.ARGAND_PICTURE_PNG
    JPEG = lib.ARGAND_PICTURE_JPEG
    GIF = lib.ARGAND_PICTURE_GIF
    #: Several still files played one after the other.
    FRAMES = lib.ARGAND_PICTURE_FRAMES


class PictureFit(IntEnum):
    """How a picture fills its box."""

    #: All of it, as large as fits.
    CONTAIN = lib.ARGAND_PICTURE_CONTAIN
    #: Fills the box; what is over is cut off.
    COVER = lib.ARGAND_PICTURE_COVER
    #: Fills the box out of shape.
    STRETCH = lib.ARGAND_PICTURE_STRETCH
    #: At its own size, eight pixels to a column.
    OWN_SIZE = lib.ARGAND_PICTURE_NONE


class PicturePlay(IntEnum):
    """How a moving picture plays."""

    AS_FILE = lib.ARGAND_PICTURE_PLAY_AS_FILE
    FOREVER = lib.ARGAND_PICTURE_PLAY_FOREVER
    ONCE = lib.ARGAND_PICTURE_PLAY_ONCE
    #: Shows `PicturePaint.frame` and does not move.
    STILL = lib.ARGAND_PICTURE_PLAY_STILL


class PictureError(NativeError):
    """A file that was refused. `reason` says why in one sentence, `report` how far it was read."""

    def __init__(self, code, report):
        super().__init__(code)
        self.report, self.reason = report, report.reason
        if report.reason:
            self.args = (f"{report.reason} {self.args[0]}",)


@dataclass(frozen=True)
class PictureLimits:
    """What a file may ask for. Zero is stock: 16,384 pixels on a side, 40,000,000 in a frame, 10,000 frames,
    1,000,000,000 pixels drawn by all frames and 64 MiB of decoded frames kept."""

    side: int = 0
    frames: int = 0
    pixels: int = 0
    all_pixels: int = 0
    cache_bytes: int = 0

    def _native(self):
        return ffi.new("ArgandPictureLimits *", {"side": self.side, "frames": self.frames, "pixels": self.pixels,
                                                 "all_pixels": self.all_pixels, "cache_bytes": self.cache_bytes})


@dataclass(frozen=True)
class PictureReport:
    """What a file says it is. After a success `reason` is empty, or says what is missing from a damaged file that still
    shows."""

    format: PictureFormat
    width: int
    height: int
    frames: int
    reason: str


@dataclass(frozen=True)
class PictureInfo:
    id: int
    format: PictureFormat
    width: int
    height: int
    frames: int
    #: Zero plays for ever.
    loops: int
    duration_us: int
    transparent: bool


@dataclass(frozen=True)
class PictureLook:
    """How a picture sits in its box. `align` goes from -1, left and top, to 1; `crop` is the part shown, (x, y, width,
    height) in shares of its size, where a width or height of zero reaches the far edge; `transparency` 1 is clear;
    `nearest` keeps whole pixels when enlarged, for pixel art."""

    fit: PictureFit = PictureFit.CONTAIN
    align: tuple = (0.0, 0.0)
    crop: tuple = (0.0, 0.0, 0.0, 0.0)
    transparency: float = 0.0
    nearest: bool = False

    def _record(self):
        return {"fit": self.fit, "align_x": self.align[0], "align_y": self.align[1],
                "crop": dict(zip(("x", "y", "width", "height"), self.crop, strict=True)),
                "transparency": self.transparency, "nearest": self.nearest}

    @classmethod
    def _read(cls, native):
        crop = native.crop
        return cls(PictureFit(native.fit), (native.align_x, native.align_y), (crop.x, crop.y, crop.width, crop.height),
                   native.transparency, bool(native.nearest))


@dataclass(frozen=True)
class PicturePaint:
    """What to paint of a picture and how. `sampling` zero is quadrants, and the tree's own glyph style comes first.
    `characters` keeps it characters also where the terminal has pixels."""

    frame: int = 0
    look: PictureLook = field(default_factory=PictureLook)
    sampling: GlyphStyle = GlyphStyle.AS_DRAWN
    characters: bool = False

    def _record(self):
        return {"frame": self.frame, "look": self.look._record(), "sampling": self.sampling, "characters": self.characters}

    def _native(self):
        return ffi.new("ArgandPicturePaint *", self._record())


@dataclass(frozen=True)
class PictureView:
    """A mounted picture. `preferred` zero is the picture's own size; with one side given the other keeps its shape.
    A `picture` of None shows nothing but the background."""

    picture: "Picture | None" = None
    paint: PicturePaint = field(default_factory=PicturePaint)
    background: tuple = (0, 0, 0, 0)
    play: PicturePlay = PicturePlay.AS_FILE
    speed: float = 1.0
    start_us: int = 0
    preferred: tuple = (0, 0)

    def _native(self):
        return ffi.new("ArgandPictureViewOptions *", {
            "picture": self.picture._handle() if self.picture is not None else ffi.NULL, "paint": self.paint._record(),
            "background": rgba(self.background), "play": self.play, "speed": self.speed, "start_us": self.start_us,
            "preferred": cell_size(self.preferred)})


@dataclass(frozen=True)
class PicturePlace:
    """The part of a picture that a cell shows: `picture.draw(place.box, place.cell, look=place.look, frame=place.frame,
    area=...)` draws what stands there, and `tile` times `cell` is where this cell lies in it. `ground` is what is seen
    through it, clear where it is opaque."""

    picture: "Picture"
    frame: int
    look: PictureLook
    box: tuple
    cell: tuple
    tile: tuple
    ground: tuple


def _report(native):
    return PictureReport(PictureFormat(native.format), native.width, native.height, native.frames,
                         ffi.string(native.reason).decode("utf-8"))


class Picture(_Owned):
    """A still or moving picture. Make one with `decode`, `decode_frames` or `from_pixels`."""

    _noun = "picture"

    def __init__(self):
        raise TypeError("make a picture with Picture.decode, decode_frames or from_pixels")

    @classmethod
    def _own(cls, native, report=None):
        picture = cls.__new__(cls)
        picture._adopt(native, lib.argand_picture_release)
        #: What was said of the file it was read from; None for one made of pixels.
        picture.report = report
        return picture

    @classmethod
    def _read(cls, function, *arguments, limits):
        out, report = ffi.new("ArgandPicture **"), ffi.new("ArgandPictureReport *")
        result = function(*arguments, limits._native() if limits is not None else ffi.NULL, ffi.NULL, out, report)
        if result != lib.ARGAND_RESULT_OK:
            raise PictureError(result, _report(report))
        return cls._own(out[0], _report(report))

    @classmethod
    def decode(cls, file, limits=None):
        """Read the bytes of a PNG, JPEG or GIF file. A file that is none, or over a limit, is a `PictureError`."""
        ensure_abi()
        owner, view = counted(bytes(file))
        return cls._read(lib.argand_picture_decode, view, limits=limits)

    @classmethod
    def decode_frames(cls, frames, loops=0, limits=None):
        """A moving picture of still files of one size: `frames` are (bytes, duration in microseconds), and a duration of
        zero is 100 ms. Zero loops play it for ever."""
        ensure_abi()
        keep, records = [], []
        for file, duration in frames:
            owner, view = counted(bytes(file))
            keep.append(owner)
            records.append({"bytes": view, "duration_us": duration})
        native = ffi.new("ArgandPictureFrame[]", records)
        return cls._read(lib.argand_picture_decode_frames, native, len(records), loops, limits=limits)

    @classmethod
    def from_pixels(cls, size, pixels):
        """A still picture from colors, row by row."""
        ensure_abi()
        colors = ffi.new("ArgandRgba[]", [rgba_tuple_of(color) for color in pixels])
        view = ffi.new("ArgandImageView *", {"pixels": colors, "size": cell_size(size), "stride": size[0], "count": len(colors)})
        out = ffi.new("ArgandPicture **")
        check(lib.argand_picture_from_pixels(view, ffi.NULL, out))
        return cls._own(out[0])

    @property
    def info(self):
        with self._lock:
            native = lib.argand_picture_info(self._handle())
        return PictureInfo(int(native.id), PictureFormat(native.format), native.width, native.height, native.frames, native.loops,
                           int(native.duration_us), bool(native.transparent))

    def play_at(self, elapsed_us, play=PicturePlay.AS_FILE, speed=1.0):
        """(frame, remaining): the frame shown this long after the start, and how long until the next, zero when none
        follows."""
        frame, remaining = ffi.new("uint32_t *"), ffi.new("ArgandTimeUs *")
        with self._lock:
            check(lib.argand_picture_play(self._handle(), play, speed, elapsed_us, frame, remaining))
        return int(frame[0]), int(remaining[0])

    def pixels(self, frame=0):
        """The straight RGBA bytes of a frame, row by row, without gaps."""
        out = ffi.new("ArgandImageView *")
        with self._lock:
            check(lib.argand_picture_pixels(self._handle(), frame, out))
            columns, rows = out.size.columns, out.size.rows
            if out.stride == columns:
                return bytes(ffi.buffer(out.pixels, columns * rows * 4))
            return b"".join(bytes(ffi.buffer(out.pixels + row * out.stride, columns * 4)) for row in range(rows))

    def draw(self, box, cell, *, look=PictureLook(), frame=0, area=None):
        """The straight RGBA bytes of a box of cells, each of them `cell` pixels large, or of an `area` of it, (x, y,
        width, height) in those pixels. Where the picture does not reach they are clear."""
        x, y, width, height = area if area is not None else (0, 0, box[0] * cell[0], box[1] * cell[1])
        if width < 0 or height < 0 or width * height > 1 << 29:
            raise ValueError("an area has at most 536,870,912 pixels")
        draw = ffi.new("ArgandPictureDraw *", {
            "frame": frame, "look": look._record(), "box": cell_size(box), "cell": cell_size(cell),
            "area": {"origin": cell_point((x, y)), "size": cell_size((width, height))}})
        out = ffi.new("ArgandRgba[]", width * height)
        with self._lock:
            check(lib.argand_picture_draw(self._handle(), draw, out, width, width * height))
        return bytes(ffi.buffer(out))


def sniff(file):
    """The `PictureFormat` that the first bytes of a file say."""
    ensure_abi()
    owner, view = counted(bytes(file))
    return PictureFormat(lib.argand_picture_sniff(view))


def picture_cells(size, *, cell=(0, 0), columns=0):
    """The cells of a picture of (width, height) pixels at its own size or, with columns, the rows that keep its shape at
    that width. A zero cell is eight by sixteen pixels."""
    ensure_abi()
    out = lib.argand_picture_cells(size[0], size[1], cell_size(cell), columns)
    return out.columns, out.rows


def read_picture(frame, at):
    """The `PicturePlace` of a cell of a native ArgandFrame pointer, or None."""
    out = ffi.new("ArgandPicturePlace *")
    if not lib.argand_frame_picture(frame, ffi.new("ArgandCellPoint *", cell_point(at))[0], out):
        return None
    return PicturePlace(Picture._own(lib.argand_picture_retain(out.picture)), out.frame, PictureLook._read(out.look),
                        (out.box.columns, out.box.rows), (out.cell.columns, out.cell.rows), (out.tile.x, out.tile.y),
                        rgba_tuple(out.ground))


class PictureMixin:
    """Tree methods that show pictures."""

    def mount_picture(self, options, *, parent=None, enabled=True, focusable=False, hit_testable=False):
        """Mount a `PictureView`. A moving picture wakes the tree when its frame changes."""
        return self._mount_stock(lib.argand_picture_view_mount, parent, (enabled, focusable, hit_testable), options._native())

    def set_picture(self, node, options):
        self._update_stock(lib.argand_picture_view_set, node, options._native())

    @property
    def cell_pixels(self):
        """The pixels of a cell where the tree is shown, (0, 0) while unknown."""
        with self._lock:
            size = lib.argand_tree_cell_pixels(self._handle())
            return size.columns, size.rows

    def set_cell_pixels(self, size):
        """Say how many pixels a cell has where the tree is shown, so that pictures keep their shape. (0, 0) counts as
        eight by sixteen."""
        with self._lock:
            self._finish(self._call(lib.argand_tree_set_cell_pixels, cell_size(size)))
