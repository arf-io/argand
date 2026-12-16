"""Cell layers, after tests/consumer/cell_layer.c."""

import unittest

from argand import CallError, NativeError
from argand.cell_layer import CellLayer, CompositeOptions
from argand.mix import MixRounding, MixRules
from argand.surface import OffscreenFrame


class CellLayerTests(unittest.TestCase):
    def test_cells_frames_glyphs_tints_and_lines(self):
        with CellLayer(4, 2) as layer:
            self.assertEqual(layer.size, (4, 2))
            layer.fill(ord("."), (10, 20, 30, 255), (1, 2, 3, 255))
            self.assertEqual(layer.get((3, 1)), (ord("."), (10, 20, 30, 255), (1, 2, 3, 255)))
            layer.set((0, 0), ord("A"), (200, 0, 0, 255), (0, 0, 0, 255))
            layer.glyph((1, 0), ord("B"), (200, 100, 0, 255), 1.0)
            self.assertEqual((layer.get((1, 0))[0], layer.get((1, 0))[1][:3]), (ord("B"), (200, 100, 0)))
            layer.glyph((2, 0), ord("C"), (255, 255, 255, 255), 0.5)
            half = layer.get((2, 0))[1]
            self.assertTrue(10 < half[0] < 255)
            layer.tint((3, 0), (255, 0, 0, 255), 1.0)
            self.assertEqual(layer.get((3, 0))[2][:3], (255, 0, 0))
            layer.dot((0, 4), (0, 255, 0, 255))
            layer.line((0, 1), (3.5, 1), (0, 0, 255, 255))
            with OffscreenFrame(4, 2) as frame:
                layer.write_frame(frame)
                self.assertEqual(frame.rows()[0][:3], "ABC")
                other = CellLayer(4, 2)
                other.read_frame(frame)
                self.assertEqual(other.get((0, 0))[0], ord("A"))
            with self.assertRaises(NativeError):
                layer.get((9, 9))
            with self.assertRaises(NativeError):
                layer.glyph((0, 0), 0x110000, (1, 1, 1, 255))
        with self.assertRaises(ReferenceError):
            layer.size

    def test_composite_with_placement_and_rules(self):
        with CellLayer(4, 1) as host, CellLayer(2, 1) as source:
            host.fill(ord("-"), (1, 1, 1, 255), (0, 0, 0, 255))
            source.set((0, 0), ord("x"), (255, 0, 0, 255), (0, 0, 0, 255))
            source.set((1, 0), ord("y"), (0, 255, 0, 255), (0, 0, 0, 255))
            host.composite(source, CompositeOptions(origin=(1, 0)))
            self.assertEqual(host.text(), ["-xy-"])
            host.fill(ord("-"))
            host.composite(source, CompositeOptions(place=lambda cell: (3 - cell[0], 0)))
            self.assertEqual(host.text()[0][2:], "yx")
            host.fill(ord("-"))
            host.composite(source, CompositeOptions(place=lambda cell: None))
            self.assertEqual(host.text(), ["----"])
            host.composite(source, CompositeOptions(rules=MixRules(rounding=MixRounding.LINEAR_LIGHT)))

            def broken(cell):
                raise ValueError("place failed")

            with self.assertRaises(CallError) as failed:
                host.composite(source, CompositeOptions(place=broken))
            self.assertEqual(failed.exception.callbacks[0].phase, "cell placement")
