"""Materials: paint a mounted node's colors from paint samples.

A `Paint` is solid or a sampler callback `sampler(PaintSample, index) -> (r, g, b, a)` evaluated at a point in
cells and a clock. A `Material` recolors every glyph a node writes (`ink`) and fills the node's area (`fill`)
from paints, so a pattern lines up across nodes through `origin`; its index can step along the glyphs and cells,
its writes can blend with what is beneath, and color effects can adjust them. Install it on any stock component with
`Tree.set_material`; sampler failures fail the frame and arrive as `CallError` from `publish`.
"""

from dataclasses import dataclass

from ._bridge import Call, Hooks, run
from ._values import cell_point, rgba_tuple, rgba_tuple_of
from .blend import Composite
from .color import RgbaConversion, effects_array
from .raw import ffi, lib


@dataclass(frozen=True)
class PaintSample:
    """Where and when a sampler is asked: a point in cells, the elapsed time and the motion policy."""

    x: float
    y: float
    elapsed_us: int
    motion: int


@ffi.def_extern(error=lib.ARGAND_RESULT_CALLBACK_FAILED)
def argand_py_paint_sampler(user, sample, index, color):
    def body(hooks):
        red, green, blue, alpha = rgba_tuple_of(hooks.callables["sampler"](
            PaintSample(sample.x, sample.y, int(sample.elapsed_us), int(sample.motion)), index))
        color.space = lib.ARGAND_COLOR_SRGB
        color.channel[0], color.channel[1], color.channel[2], color.channel[3] = red / 255, green / 255, blue / 255, 0.0
        color.alpha = alpha / 255

    return run(user, "paint sampler", body)


@dataclass(frozen=True)
class Paint:
    """A solid color or a sampler callback, with an opacity multiplier."""

    color: tuple | None = None
    sampler: object = None
    opacity: float = 1.0

    @classmethod
    def solid(cls, color, opacity=1.0):
        return cls(color=color, opacity=opacity)

    @classmethod
    def sample(cls, sampler, opacity=1.0):
        return cls(sampler=sampler, opacity=opacity)

    def _native(self, owner, keep):
        paint = ffi.new("ArgandPaint *")
        paint.opacity = self.opacity
        if self.sampler is not None:
            hooks = Hooks(owner, sampler=self.sampler)
            keep.append(hooks)
            paint.kind = lib.ARGAND_PAINT_SAMPLER
            paint.content.sampler.sample = lib.argand_py_paint_sampler
            paint.content.sampler.user = hooks.handle
        else:
            red, green, blue, alpha = rgba_tuple_of(self.color)
            paint.kind = lib.ARGAND_PAINT_SOLID
            paint.content.solid.space = lib.ARGAND_COLOR_SRGB
            paint.content.solid.channel[0:3] = [red / 255, green / 255, blue / 255]
            paint.content.solid.alpha = alpha / 255
        keep.append(paint)
        return paint


def sample_paint(paint, x, y, elapsed_us=0, motion=lib.ARGAND_MOTION_FULL, gamut=0):
    """One sample of a paint as RGBA at a point in cells (`argand_paint_sample_rgba`)."""
    call, keep = Call(), []
    out = ffi.new("ArgandRgba *")
    sample = {"x": x, "y": y, "elapsed_us": elapsed_us, "motion": motion}
    call._finish(lib.argand_paint_sample_rgba(paint._native(call, keep), sample, gamut, out))
    return rgba_tuple(out)


@dataclass(frozen=True)
class Material:
    """`origin` is where the node's local (0, 0) lies in the paint's space (normally its screen position);
    each cell samples at origin + local, plus one half when `centers` is set. `ink_opacity` and `fill_opacity`
    multiply the sampled alpha (zero is opaque). `repaint_us` zero repaints every 20 ms under full motion.

    `index_step` walks the ink's sample index along the node's glyphs (glyph n samples at index + index_step * n)
    and `fill_index_step` the fill's along its cells in row order. `ink_composite` and `fill_composite` (each a
    `blend.Composite`) set how the node's glyph ink and fills combine with what is beneath; a glyph beneath a
    composited fill shows through the same composite. They are not combined with a mix rule. `ink_effects` and
    `fill_effects` are lists of `color.ColorEffect` applied in order to every glyph's ink and every fill."""

    ink: Paint | None = None
    fill: Paint | None = None
    origin: tuple = (0, 0)
    centers: bool = False
    index: float = 0.0
    ink_opacity: float = 0.0
    fill_opacity: float = 0.0
    conversion: RgbaConversion = RgbaConversion()
    repaint_us: int = 0
    index_step: float = 0.0
    fill_index_step: float = 0.0
    ink_composite: Composite | None = None
    fill_composite: Composite | None = None
    ink_effects: tuple = ()
    fill_effects: tuple = ()

    def _native(self, owner, keep):
        ink = self.ink._native(owner, keep) if self.ink is not None else ffi.NULL
        fill = self.fill._native(owner, keep) if self.fill is not None else ffi.NULL
        math = self.conversion.math._native(owner, keep) if self.conversion.math is not None else ffi.NULL
        ink_effects, ink_effect_count = effects_array(self.ink_effects, keep)
        fill_effects, fill_effect_count = effects_array(self.fill_effects, keep)
        record = ffi.new("ArgandMaterialHook *", {
            "ink": ink, "fill": fill, "origin": cell_point(self.origin), "centers": self.centers,
            "index": self.index, "ink_opacity": self.ink_opacity, "fill_opacity": self.fill_opacity,
            "conversion": {"gamut": self.conversion.gamut, "rounding": self.conversion.rounding,
                           "chroma_steps": self.conversion.chroma_steps, "math": math},
            "repaint_us": self.repaint_us, "index_step": self.index_step,
            "fill_index_step": self.fill_index_step,
            "ink_composite": self.ink_composite._native(keep) if self.ink_composite is not None else ffi.NULL,
            "fill_composite": self.fill_composite._native(keep) if self.fill_composite is not None else ffi.NULL,
            "ink_effects": ink_effects, "ink_effect_count": ink_effect_count,
            "fill_effects": fill_effects, "fill_effect_count": fill_effect_count})
        keep.append(record)
        return record


class MaterialMixin:
    """`Tree.set_material`."""

    def set_material(self, node, material):
        """Install, change or clear (None) the material of one node. The record, its paints and their callbacks
        stay alive until the node is removed or the material replaced."""
        with self._lock:
            if material is None:
                self._finish(self._call(lib.argand_tree_set_paint_hook, self._id(node), ffi.NULL))
                self.retain(node, "paint_hook")
                return
            keep = []
            record = material._native(self, keep)
            hook = ffi.new("ArgandPaintHook *")
            hook[0] = lib.argand_material_hook(record)
            self._finish(self._call(lib.argand_tree_set_paint_hook, self._id(node), hook))
            self.retain(node, "paint_hook", material, hook, *keep)
