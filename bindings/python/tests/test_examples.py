"""The examples run, and their rendered cells carry the skins and options they set."""

import importlib.util
import unittest
from pathlib import Path

from argand import available_components

EXAMPLES = Path(__file__).resolve().parent.parent / "examples"


def load(name):
    spec = importlib.util.spec_from_file_location(name, EXAMPLES / f"{name}.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def rows(frame):
    columns, height = frame.size
    return ["".join(frame.cell((x, y)).glyph or " " for x in range(columns)) for y in range(height)]


@unittest.skipUnless("spatial" in available_components(), "spatial omitted from this wheel")
class WidgetLooksTests(unittest.TestCase):
    def setUp(self):
        self.look = load("widget_looks")

    def sheet(self, kind, state):
        out = []
        self.look.render_sheet(kind, state, lambda frame: out.append(rows(frame)))
        return out[0]

    def test_widgets_draw_their_skin_glyphs(self):
        progress = self.sheet("progress", "default")[5]
        self.assertIn("⣿", progress)
        rule = self.sheet("rule", "default")[5][8:68]
        self.assertEqual(rule[:8], "─·_‾-━─·")
        digits = "".join(self.sheet("digits", "active")[5:15])
        self.assertTrue(any(ch in digits for ch in "⣿⠛⣤"))
        donut = self.sheet("donut", "default")
        self.assertTrue(sum(line[8:36].count("⣿") + line[8:36].count("█") for line in donut) > 20)

    def test_model_view_of_an_obj_string(self):
        out = []
        self.look.render_model(self.look.CUBE, (24, 12), "faces", 0, 0x0B0F16, self.look.SampleAverage.LINEAR, False,
                               lambda frame: out.append(rows(frame)))
        ink = sum(ch != " " for line in out[0] for ch in line)
        self.assertTrue(40 < ink < 24 * 12)

    def test_the_gallery_prints_ansi(self):
        import contextlib
        import io
        buffer = io.StringIO()
        with contextlib.redirect_stdout(buffer):
            self.assertEqual(self.look.main([]), 0)
        self.assertGreater(buffer.getvalue().count("\n"), 20)
