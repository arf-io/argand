"""Surface taps and post-processing, after tests/consumer/skin.c."""

import unittest

from argand import CallError, NativeError, Tree
from argand.controls import PanelOptions
from argand.raw import ffi, lib
from argand.surface import OffscreenFrame, Surface, SurfaceTap
from support import publish

INK = ((113, 194, 188, 255), (17, 23, 30, 255))
THREE = [(0, 0, 0, 255), (255, 255, 255, 255), (255, 0, 0, 255)]


def nearest(palette, color):
    colors = ffi.new("ArgandRgba[]", [dict(zip(("red", "green", "blue", "alpha"), c)) for c in palette])
    index = ffi.new("size_t *")
    if lib.argand_palette_nearest_encoded({"colors": colors, "count": len(palette)},
                                      dict(zip(("red", "green", "blue", "alpha"), color)), index):
        raise AssertionError("palette lookup failed")
    return palette[index[0]]


class SurfaceTapTests(unittest.TestCase):
    def test_origin_relative_positions_inheritance_and_refusal(self):
        seen = []

        def recolor(glyph):
            seen.append(glyph.position)
            glyph.foreground = (100 + glyph.position[0], *glyph.foreground[1:])

        with OffscreenFrame(8, 2) as frame:
            view = Surface.root(frame, tap=SurfaceTap(glyph=recolor, origin=(2, 0)))
            view.glyph((5, 0), "a", 1, INK[0])
            self.assertEqual(frame.cell((5, 0)).foreground[0], 103)
            child = view.child((4, 1, 4, 1))
            child.glyph((1, 0), "b", 1, INK[0])
            self.assertEqual(frame.cell((5, 1)).foreground[0], 103)
            self.assertEqual(seen, [(3, 0), (3, 1)])
            self.assertEqual(view.clip, (0, 0, 8, 2))
            self.assertEqual(frame.rows(), ["     a  ", "     b  "])

            raised = Surface.root(frame, tap=SurfaceTap(glyph=recolor, origin=(-2**31, 0)))
            with self.assertRaises(NativeError) as refused:
                raised.glyph((0, 0), "c", 1, INK[0])
            self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_OUT_OF_RANGE)

    def test_drop_blend_and_callback_failure(self):
        def drop(glyph):
            glyph.keep = glyph.glyph != "x"

        def blend(cell):
            cell.glyph = cell.glyph.upper()
            cell.foreground = (7, 7, 7, 255)

        def explode(glyph):
            raise RuntimeError("tap failed")

        with OffscreenFrame(4, 1) as frame:
            view = Surface.root(frame, tap=SurfaceTap(glyph=drop, blend=blend))
            view.glyph((0, 0), "x", 1, INK[0])
            view.glyph((1, 0), "y", 1, INK[0])
            self.assertEqual(frame.rows(), [" Y  "])
            self.assertEqual(frame.cell((1, 0)).foreground[:3], (7, 7, 7))
            view.fill((0, 0, 4, 1), (9, 9, 9, 255))
            self.assertEqual(frame.cell((0, 0)).background[0], 9)

            bad = Surface.root(frame, tap=SurfaceTap(glyph=explode))
            with self.assertRaises(CallError) as caught:
                bad.glyph((2, 0), "z", 1, INK[0])
            self.assertEqual(str(caught.exception.callbacks[0].cause), "tap failed")
            self.assertEqual(frame.cell((2, 0)).glyph, "")
        with self.assertRaises(ReferenceError):
            frame.cell((0, 0))


class PostProcessTests(unittest.TestCase):
    def test_palette_reduction_failure_keeps_last_frame(self):
        reduce_calls = {"count": 0, "fail_at": None}

        def reduce(frame, now, motion):
            def color_map(color):
                reduce_calls["count"] += 1
                if reduce_calls["count"] == reduce_calls["fail_at"]:
                    raise ValueError("map failed")
                return (*nearest(THREE, color.color)[:3], color.color[3])

            frame.map_colors(color_map)

        with Tree() as tree:
            panel = tree.mount_panel(PanelOptions(fill=(20, 10, 30, 255)))
            tree.mount_label("hi", parent=panel, foreground=(230, 40, 20, 255))
            frame = publish(tree, 4, 1)
            self.assertEqual(frame.cell((0, 0)).foreground[0], 230)
            self.assertEqual(frame.cell((3, 0)).background[2], 30)

            tree.set_post_process(reduce)
            self.assertEqual(tree.pending, lib.ARGAND_INVALIDATE_PAINT)
            frame = publish(tree, 4, 1)
            self.assertEqual(frame.cell((0, 0)).glyph, "h")
            self.assertEqual(frame.cell((0, 0)).foreground[:3], (255, 0, 0))
            self.assertEqual(frame.cell((3, 0)).background[:3], (0, 0, 0))

            reduce_calls.update(count=0, fail_at=3)
            tree.invalidate(panel)
            with self.assertRaises(CallError) as caught:
                tree.publish(4, 1)
            # The color map ran inside the post-process, so its failure arrives as that callback's cause.
            inner = caught.exception.callbacks[0].cause
            self.assertIsInstance(inner, CallError)
            self.assertEqual(str(inner.callbacks[0].cause), "map failed")
            self.assertEqual(tree.frame.cell((0, 0)).foreground[:3], (255, 0, 0))

            tree.set_post_process(None)
            publish(tree, 4, 1)
            self.assertEqual(tree.frame.cell((0, 0)).foreground[0], 230)
            self.assertNotIn("post_process", tree._tree_retained)

    def test_frame_color_map_on_an_offscreen_frame_is_atomic(self):
        with OffscreenFrame(2, 1) as frame:
            frame.set_glyph((0, 0), "a", 1, (200, 200, 200, 255), (9, 9, 9, 255))
            calls = []

            def failing(color):
                calls.append(color)
                if len(calls) == 2:
                    raise ValueError("late")
                return (1, 2, 3, 255)

            with self.assertRaises(CallError):
                frame.map_colors(failing)
            self.assertEqual(frame.cell((0, 0)).foreground[0], 200)
            frame.map_colors(lambda color: (*nearest(THREE, color.color)[:3], 255))
            cell = frame.cell((0, 0))
            self.assertEqual((cell.foreground[:3], cell.background[:3]), ((255, 255, 255), (0, 0, 0)))
