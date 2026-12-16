"""Camera rigs and backdrops, after tests/consumer/camera_rig.c and backdrop.c."""

import math
import unittest

from argand import CallError, NativeError, Tree, available_components
from argand.raw import lib
from support import publish

if "spatial" not in available_components():
    raise unittest.SkipTest("spatial omitted from this wheel")

from argand.backdrop import BackdropGrid, BackdropView, FieldLayer, render
from argand.camera import (CameraPose, CameraRig, RigInput, RigKind, RigMode, dolly, fit, move, turn,
                             wrap_degrees)
from argand.canvas import SampleAverage, SamplingMode
from argand.numeric import Math


def near(a, b, tolerance):
    return all(abs(x - y) <= tolerance for x, y in zip(a, b))


def length(v):
    return math.sqrt(sum(c * c for c in v))


class CameraTests(unittest.TestCase):
    def test_basis_math_source_and_wrap(self):
        right, up, forward = CameraPose().basis()
        self.assertTrue(near(right, (1, 0, 0), 1e-15) and near(up, (0, 1, 0), 1e-15) and near(forward, (0, 0, -1), 1e-15))
        pose = CameraPose((1, 2, 3), 30, 20, 10)
        r, u, f = pose.basis()
        self.assertTrue(abs(sum(a * b for a, b in zip(r, u))) < 1e-14 and abs(length(f) - 1) < 1e-14)
        spatial = pose.to_spatial()
        self.assertTrue(near(spatial.backward, tuple(-c for c in f), 0))
        calls = []

        def counted(name, fn):
            def wrapper(degrees):
                calls.append(name)
                return fn(degrees * math.pi / 180)
            return wrapper

        counted_math = Math(sine=counted("sin", math.sin), cosine=counted("cos", math.cos))
        pose.basis(counted_math)
        self.assertEqual(len(calls), 6)
        self.assertAlmostEqual(wrap_degrees(190), -170, places=12)
        self.assertEqual(wrap_degrees(-180), -180)

        def failing(degrees):
            raise ValueError("math failed")

        with self.assertRaises(CallError):
            pose.basis(Math(sine=failing))

    def test_rigs_turn_move_dolly_and_fit(self):
        body = CameraPose((0, 0, 10))
        orbit = CameraRig(RigKind.ORBIT, body)
        self.assertEqual(orbit.mode, RigMode.ORBIT)
        axes = orbit.axes(RigMode.ORBIT)
        self.assertTrue(axes[0][2])                                  # the first axis is inverted
        body = orbit.input(RigInput(delta=(30, 20, 0)), body)
        self.assertAlmostEqual(length(body.position), 10, places=10)  # orbit keeps its distance to the pivot
        forward = body.basis()[2]
        self.assertTrue(near(tuple(-c * 10 for c in forward), body.position, 1e-9))   # and keeps looking at it
        composed = orbit.compose(body)
        self.assertTrue(near(composed.position, body.position, 1e-9))

        turned = turn(CameraPose((0, 0, 10)), 15, 5, orbit=True)
        self.assertAlmostEqual(length(turned.position), 10, places=10)
        pose, target = move(CameraPose(), (1, 0, -2), (0, 0, 0))
        self.assertEqual(target is not None, True)
        closer = dolly(CameraPose((0, 0, 10)), (0, 0, 0), 4, min_distance=.25, max_distance=100)
        self.assertAlmostEqual(length(closer.position), 6, places=10)
        fitted, aim = fit(CameraPose(), [(-4, -1, 0), (4, 1, 0)], fov_degrees=90, width=80, height=40, padding=1,
                          min_distance=1)
        self.assertEqual(aim, (0, 0, 0))
        self.assertAlmostEqual(fitted.position[2], 4, places=12)
        with self.assertRaises(NativeError):
            fit(CameraPose(), [], fov_degrees=90, width=80, height=40, padding=1, min_distance=1)
        with self.assertRaises(NativeError):
            CameraRig(99)


class BackdropTests(unittest.TestCase):
    VIEW = BackdropView((4, 2))
    RED, BLUE = (200, 0, 0, 255), (0, 0, 200, 255)

    def layer(self, **options):
        defaults = dict(scalar=lambda sample: sample.x + sample.width / 2,
                        color=lambda scalar: self.RED if scalar % 1 < .5 else self.BLUE,
                        threshold=lambda x, y, dot: .5, grid=BackdropGrid.SAMPLES, sampling=SamplingMode.HALF_BLOCK,
                        average=SampleAverage.SRGB)
        defaults.update(options)
        return FieldLayer(**defaults)

    def test_field_grids_dither_and_failures(self):
        with render([self.layer()], self.VIEW) as frame:
            cell = frame.cell((2, 1))
            self.assertEqual((cell.glyph, cell.foreground[:3]), ("▀", (100, 0, 100)))
        left_dots = lambda pixels: sum(1 << k for k, p in enumerate(pixels) if p[0])
        with render([self.layer(sampling=SamplingMode.BRAILLE, contrast=left_dots)], self.VIEW) as frame:
            cell = frame.cell((0, 0))
            self.assertEqual((cell.glyph, cell.foreground, cell.background), (chr(0x2800 + 1 + 2 + 4 + 64), self.RED, self.BLUE))
        with render([self.layer(grid=BackdropGrid.VERTICAL)], self.VIEW) as frame:
            cell = frame.cell((1, 0))
            self.assertEqual((cell.glyph, cell.foreground, cell.background), ("▌", self.RED, self.BLUE))
        with render([self.layer(grid=BackdropGrid.HALF)], self.VIEW) as frame:
            self.assertEqual(frame.cell((3, 1)).foreground, self.BLUE)
        with render([self.layer(grid=BackdropGrid.CELL)], self.VIEW) as frame:
            self.assertEqual((frame.cell((0, 0)).glyph, frame.cell((0, 0)).background), (" ", self.BLUE))
        with render([self.layer(grid=BackdropGrid.DITHER)], self.VIEW) as frame:
            self.assertEqual(frame.cell((2, 0)).glyph, chr(0x2800 + 8 + 16 + 32 + 128))
        with self.assertRaises(NativeError) as refused:
            render([self.layer(grid=BackdropGrid.DITHER, threshold=None)], self.VIEW)
        self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)

        def broken(sample):
            raise ValueError("scalar failed")

        with self.assertRaises(CallError) as failed:
            render([self.layer(scalar=broken)], self.VIEW)
        self.assertEqual(failed.exception.callbacks[0].phase, "backdrop scalar")

    def test_mounted_backdrop_repaints_and_releases_callbacks(self):
        layer = self.layer(grid=BackdropGrid.CELL, color=lambda scalar: (int(scalar * 40), 0, 0, 255))
        with Tree() as tree:
            node = tree.mount_backdrop([layer], BackdropView((4, 2)), repaint_us=100)
            tree.tick(0)
            publish(tree, 4, 2)
            self.assertEqual(tree.next_update, 100)
            self.assertEqual(tree.frame.cell((1, 0)).background[0], 60)
            tree.set_backdrop(node, [self.layer(grid=BackdropGrid.CELL, color=lambda scalar: self.BLUE)],
                              BackdropView((4, 2)))
            publish(tree, 4, 2)
            self.assertEqual(tree.frame.cell((1, 0)).background[:3], (0, 0, 200))
            tree.remove(node)
            self.assertEqual(tree._retained, {})
