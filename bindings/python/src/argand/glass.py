"""Glass over what is on the screen: tinted, frosted, moved aside.

    with Tree() as tree:
        page = tree.mount_label("What lies beneath")
        tree.mount_glass_panel(PanelOptions(framed=True), Glass(tint=(60, 120, 200, 90), frost=2))

`Surface.glass` lays the same glass over a frame, and `Surface.blend_fill` and `Surface.blend_cells` lay colors and cells
over it by an `argand.blend.Composite`, whose method SUBCELL mixes the pictures inside the cells."""

from dataclasses import dataclass

from ._values import point2, rgba
from .blend import Composite
from .raw import ffi, lib


@dataclass(frozen=True)
class Glass:
    """A pane of glass. `tint` is the color of the glass, with the alpha it has. `frost` blurs what is beneath, in columns,
    up to `lib.ARGAND_GLASS_FROST_MAX`; letters in it are no longer to be read. `refraction` moves it, (columns, rows), in
    parts of a cell too. Without a `composite` the tint is mixed inside the cells (SUBCELL), in OKLab, and comes into the
    gamut by its chroma. CHANNELS keeps each character as it is."""

    tint: tuple = (0, 0, 0, 0)
    frost: float = 0.0
    refraction: tuple = (0.0, 0.0)
    composite: "Composite | None" = None

    def _record(self):
        record = {"tint": rgba(self.tint), "frost": self.frost, "refraction": point2(self.refraction),
                  "as_given": self.composite is not None}
        if self.composite is not None:
            record["composite"] = self.composite._record()
        return record


class GlassMixin:
    """Tree methods that show glass."""

    def _glass_panel(self, panel, glass, keep):
        return ffi.new("ArgandGlassPanelOptions *", {"panel": panel._native(self, keep)[0], "glass": glass._record()})

    def mount_glass_panel(self, panel, glass, *, parent=None, enabled=True, focusable=False, hit_testable=False):
        """Mount a panel (`argand.controls.PanelOptions`) of `Glass`. Its fill, if it has one, lies on the glass."""
        keep = []
        node = self._mount_stock(lib.argand_glass_panel_mount, parent, (enabled, focusable, hit_testable), self._glass_panel(panel, glass, keep))
        self.retain(node, "panel", *keep)
        return node

    def set_glass_panel(self, node, panel, glass):
        """Change all of it, the panel and its glass."""
        keep = []
        self._update_stock(lib.argand_glass_panel_set, node, self._glass_panel(panel, glass, keep))
        self.retain(node, "panel", *keep)
