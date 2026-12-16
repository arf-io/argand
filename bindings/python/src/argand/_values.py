"""Plain-value conversions shared by the typed wrappers."""

from ._base import counted
from .raw import ffi


def rgba(color):
    """ArgandRgba fields from (r, g, b), (r, g, b, a) or 0xRRGGBB."""
    if isinstance(color, int):
        color = (color >> 16 & 255, color >> 8 & 255, color & 255)
    if len(color) == 3:
        color = (*color, 255)
    return dict(zip(("red", "green", "blue", "alpha"), color, strict=True))


def rgba_tuple(native):
    return native.red, native.green, native.blue, native.alpha


def write_rgba(native, color):
    native.red, native.green, native.blue, native.alpha = rgba_tuple_of(color)


def rgba_tuple_of(color):
    fields = rgba(color)
    return fields["red"], fields["green"], fields["blue"], fields["alpha"]


def cell_style(foreground, background=(0, 0, 0, 0)):
    return {"foreground": rgba(foreground), "background": rgba(background)}


def style_tuple(native):
    return rgba_tuple(native.foreground), rgba_tuple(native.background)


def write_style(native, foreground, background):
    write_rgba(native.foreground, foreground)
    write_rgba(native.background, background)


def cell_point(value):
    return {"x": value[0], "y": value[1]}


def cell_size(value):
    return {"columns": value[0], "rows": value[1]}


def vec3(value):
    return {"x": value[0], "y": value[1], "z": value[2]}


def vec3_tuple(native):
    return native.x, native.y, native.z


def point2(value):
    return {"x": value[0], "y": value[1]}


def text_of(view):
    """Copy a native byte view to str."""
    return bytes(ffi.buffer(view.data, view.count)).decode("utf-8") if view.count else ""


def view_of(text, keep):
    """An ArgandByteView over text. The owner is appended to keep, which must outlive the call."""
    owner, view = counted(text)
    keep.append(owner)
    return view


def check_enum(value, names, what):
    if value not in names:
        raise ValueError(f"unknown {what}: {value!r}")
    return value


def c_string(text, keep):
    """A NUL-terminated copy of text, kept alive by keep."""
    if text is None:
        return ffi.NULL
    encoded = ffi.new("char[]", text.encode("utf-8") + b"\0")
    keep.append(encoded)
    return encoded


def array(ctype, items, keep):
    """A kept native array of ctype built from dict or scalar items; NULL when empty."""
    if not items:
        return ffi.NULL
    native = ffi.new(f"{ctype}[]", list(items))
    keep.append(native)
    return native


def mount_options(enabled, focusable, hit_testable):
    return ffi.new("ArgandMountOptions *", {"enabled": enabled, "focusable": focusable,
                                       "hit_testable": hit_testable})[0]
