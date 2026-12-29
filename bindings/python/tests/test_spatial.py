"""Mesh colors, layers, lines, points, light, shaders and the model view, after tests/consumer/model_view.c."""

import math
import unittest
from dataclasses import replace

from argand import CallError, NativeError, Tree, available_components
from argand.blend import Composite
from argand.canvas import SampleAverage, SampleOptions, GlyphStyle
from argand.input import Input
from argand.raw import lib
from support import publish

if "spatial" not in available_components():
    raise unittest.SkipTest("spatial omitted from this wheel")

from argand.spatial import (Camera, Light, Lines, Mesh, MeshInstance, ModelDraw, ModelGesture, ModelMirror, ModelViewOptions,
                              Points, Projection, RasterOptions, Transform, rasterize)

WHITE = (255, 255, 255, 255)
VIEW = RasterOptions(projection=Projection(half_width=1, half_height=1, near_depth=1, far_depth=100),
                     samples=(4, 4), background=(0, 0, 0, 255))
CUBE = ("v -1 -1 -1 1 0 0\nv 1 -1 -1 1 0 0\nv 1 1 -1 0 1 0\nv -1 1 -1 0 1 0\n"
        "v -1 -1 1 0 0 1\nv 1 -1 1 0 0 1\nv 1 1 1 1 1 0\nv -1 1 1 1 1 0\n"
        "f 1 4 3 2\nf 5 6 7 8\nf 1 2 6 5\nf 2 3 7 6\nf 3 4 8 7\nf 4 1 5 8\n")


def wall(depth, vertex_colors=None, face_colors=None):
    """A screen-filling quad at view depth `depth`, as two triangles."""
    vertices = [((-9, -9, -depth), (0, 0)), ((9, -9, -depth), (1, 0)), ((9, 9, -depth), (1, 1)),
                ((-9, 9, -depth), (0, 1))]
    return Mesh.create(vertices, [((0, 1, 2), 10), ((0, 2, 3), 11)], vertex_colors=vertex_colors,
                       face_colors=face_colors)



def traced_square(count):
    """count points around the unit square's edges, a quarter on each."""
    side = count // 4
    for i in range(count):
        edge, t = divmod(i, side)
        t /= side
        yield [(t, 0), (1, t), (1 - t, 1), (0, 1 - t)][edge]


class MeshColorTests(unittest.TestCase):
    def test_face_vertex_and_obj_colors(self):
        faces = [(200, 0, 0, 255), (0, 0, 200, 255)]
        with wall(2, face_colors=faces) as mesh:
            data = mesh.data()
            self.assertEqual(data.face_colors[1][2], 200)
            self.assertIsNone(data.vertex_colors)
            with rasterize(VIEW, [MeshInstance(mesh, object_id=1, tint=WHITE)]) as raster:
                self.assertEqual(raster.sample((3, 3)).color[0], 200)
                self.assertEqual(raster.sample((3, 3)).primitive_id, 10)
                self.assertEqual((raster.sample((0, 0)).color[2], raster.sample((0, 0)).primitive_id), (200, 11))
            with rasterize(VIEW, [MeshInstance(mesh, object_id=1, tint=(255, 255, 255, 128))]) as raster:
                sample = raster.sample((3, 3))
                self.assertTrue(sample.covered and 100 < sample.color[0] < 200)

        corners = [(255, 0, 0, 255), (0, 0, 255, 255), (0, 0, 255, 255), (255, 0, 0, 255)]
        with wall(9, vertex_colors=corners) as mesh, rasterize(VIEW, [MeshInstance(mesh, tint=WHITE)]) as raster:
            left, right = raster.sample((0, 2)).color, raster.sample((3, 2)).color
            self.assertTrue(left[0] > right[0] and right[2] > left[2] and left[0] + left[2] >= 254)

        with Mesh.from_obj("v 0 0 0 1 0 0\nv 1 0 0\nv 0 1 0 0 0.5 1\nf 1 2 3\n") as mesh:
            colors = mesh.data().vertex_colors
            self.assertEqual((colors[0][:3], colors[1][0], colors[1][2], colors[2][1:3]),
                             ((255, 0, 0), 255, 255, (128, 255)))
        for source in ("v 0 0 0 1 0\n", "v 0 0 0 -1 0 0\n"):
            with self.assertRaises(NativeError) as refused:
                Mesh.from_obj(source)
            self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)
        with Mesh.from_obj("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n") as mesh:
            self.assertIsNone(mesh.data().vertex_colors)
        quad = "v 0 0 0\nv 1 0 0\nv 1 1 1\nv 0 1 0\nf 1 2 3 4\n"
        Mesh.from_obj(quad).close()
        with self.assertRaises(NativeError):
            Mesh.from_obj("v 0 0 0\nv 1 1 0\nv 1 0 0\nv 0 1 0\nf 1 2 3 4\n", strict_polygons=True)
        # The longest number is a setting: 1.25 is four bytes.
        triangle = "v 1.25 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"
        with self.assertRaises(NativeError) as refused:
            Mesh.from_obj(triangle, max_number_bytes=3)
        self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_OUT_OF_RANGE)
        Mesh.from_obj(triangle, max_number_bytes=4).close()
        # So is the most corners of a face: a square traced by 300 points along its edges.
        square = "".join(f"v {x} {y} 0\n" for x, y in traced_square(300)) + "f " + " ".join(str(i) for i in range(1, 301)) + "\n"
        with self.assertRaises(NativeError) as refused:
            Mesh.from_obj(square)
        self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_OUT_OF_RANGE)
        mesh = Mesh.from_obj(square, max_face_vertices=300)
        self.assertEqual(len(mesh.data().faces), 298)
        mesh.close()


class LayerLineAndLightTests(unittest.TestCase):
    def test_translucent_layers_and_limit(self):
        with wall(6) as back, wall(3) as glass, wall(2) as veil:
            draws = [MeshInstance(glass, object_id=2, owner=22, tint=(0, 0, 255, 128)),
                     MeshInstance(back, object_id=1, owner=11, tint=(255, 0, 0, 255)),
                     MeshInstance(veil, object_id=3, owner=33, tint=(0, 255, 0, 64))]
            options = replace(VIEW, composite=Composite(space=lib.ARGAND_COLOR_SRGB))
            with rasterize(options, draws) as raster:
                sample = raster.sample((1, 1))
                self.assertEqual((sample.covered, sample.object_id, sample.owner, sample.depth), (True, 3, 33, 2))
                self.assertTrue(all(abs(a - b) <= 2 for a, b in zip(sample.color[:3], (96, 64, 96))))
            with rasterize(replace(options, layers=1), draws) as raster:
                sample = raster.sample((1, 1))
                self.assertTrue(sample.object_id == 3 and abs(sample.color[0] - 191) <= 2 and sample.color[2] <= 2)
            with self.assertRaises(NativeError):
                rasterize(replace(options, layers=17), draws)

    def test_lines_points_and_bias(self):
        with wall(6) as back:
            draw = MeshInstance(back, object_id=1, tint=(40, 40, 40, 255))
            segments = ((-3, 2.25, -3), (3, 2.25, -3), (-8, -5.25, -7), (8, -5.25, -7))
            ends = ((255, 0, 0, 255), (0, 0, 255, 255), WHITE, WHITE)
            lines = Lines(segments, colors=ends, object_id=7, owner=70)
            points = Points(((0, 0, -2), (0, 0, -9)), color=(0, 255, 0, 255), object_id=8, owner=80)
            options = replace(VIEW, samples=(8, 8), lines=(lines,), points=(points,))
            with rasterize(options, [draw]) as raster:
                sample = raster.sample((0, 1))
                self.assertEqual((sample.object_id, sample.owner, sample.depth), (7, 70, 3))
                self.assertGreater(sample.color[0], 200)
                self.assertTrue(raster.sample((7, 1)).object_id == 7 and raster.sample((7, 1)).color[2] > 200)
                self.assertTrue(raster.sample((3, 1)).color[0] > 60 and raster.sample((3, 1)).color[2] > 60)
                self.assertTrue(all(raster.sample((x, 7)).object_id == 1 for x in range(8)))
                lit = sum(raster.sample((x, y)).object_id == 8 for y in range(8) for x in range(8))
                self.assertEqual((lit, raster.sample((4, 4)).object_id, raster.sample((4, 4)).depth), (1, 8, 2))
            with rasterize(replace(options, points=(replace(points, radius=2),)), [draw]) as raster:
                self.assertEqual(sum(raster.sample((x, y)).object_id == 8 for y in range(8) for x in range(8)), 12)

            flush = Lines(((-5, .75, -6), (5, .75, -6)), object_id=9)
            with rasterize(replace(options, lines=(flush,), points=()), [draw]) as raster:
                self.assertEqual(raster.sample((4, 3)).object_id, 1)
            with rasterize(replace(options, lines=(replace(flush, depth_bias=.01),), points=()), [draw]) as raster:
                self.assertEqual(raster.sample((4, 3)).object_id, 9)
            with self.assertRaises(NativeError):
                rasterize(replace(options, points=(replace(points, radius=-1),)), [draw])

    def test_light_and_shade_callback(self):
        with wall(4) as mesh:
            draw = MeshInstance(mesh, object_id=1, tint=(200, 200, 200, 255))
            with rasterize(replace(VIEW, light=Light((0, 0, -1), 0)), [draw]) as raster:
                self.assertEqual(raster.sample((1, 1)).color[0], 200)
            with rasterize(replace(VIEW, light=Light((1, 0, 0), .25)), [draw]) as raster:
                self.assertTrue(90 < raster.sample((1, 1)).color[0] < 120)
            with self.assertRaises(NativeError):
                rasterize(replace(VIEW, light=Light((1, 0, 0), 2)), [draw])

            seen = []

            def checker(fragment):
                seen.append(fragment)
                if (fragment.sample[0] + fragment.sample[1]) % 2:
                    return (*fragment.color[:3], 0)
                return (9, 8, 7, 255)

            with rasterize(replace(VIEW, shade=checker), [draw]) as raster:
                self.assertGreaterEqual(len(seen), 16)
                self.assertTrue(raster.sample((0, 0)).covered and raster.sample((0, 0)).color[0] == 9)
                self.assertTrue(not raster.sample((1, 0)).covered and raster.sample((1, 0)).color[0] == 0)
            self.assertGreater(seen[0].normal[2], .99)

            def explode(fragment):
                raise ValueError("shade failed")

            with self.assertRaises(CallError) as failed:
                rasterize(replace(VIEW, shade=explode), [draw])
            self.assertEqual(failed.exception.callbacks[0].phase, "fragment shade")

    def test_raster_frame_cell_hit_transform_and_camera(self):
        with wall(4) as mesh:
            draw = MeshInstance(mesh, object_id=1, tint=(200, 0, 0, 255), transform=Transform.create(translation=(0, 0, 0)))
            with rasterize(replace(VIEW, samples=(8, 8)), [draw]) as raster:
                self.assertEqual((raster.size, raster.cell_size), ((8, 8), (4, 2)))
                hit = raster.cell_hit((1, 1))
                self.assertEqual(hit.sample.object_id, 1)
                with raster.frame(SampleOptions(GlyphStyle.CELL, SampleAverage.SRGB)) as frame:
                    self.assertEqual(frame.size, (4, 2))
                    self.assertEqual(frame.cell((1, 1)).background[0], 200)
        moved = Transform.create(translation=(1, 2, 3)).point((1, 1, 1))
        self.assertEqual(moved, (2, 3, 4))
        camera = Camera.look_at((0, 0, 5), (0, 0, 0))
        self.assertEqual(camera.to_view((0, 0, 0)), (0, 0, -5))
        self.assertTrue(Projection().project((0, 0, -5))[0])


class ModelViewTests(unittest.TestCase):
    def ink(self, tree, size):
        frame = tree.frame
        return sum(len(frame.cell((x, y)).glyph.encode()) > 1 for y in range(size[1]) for x in range(size[0]))

    def test_mount_hit_modes_turn_and_pin(self):
        size = (24, 12)
        mesh = Mesh.from_obj(CUBE)
        with Tree() as tree:
            options = ModelViewOptions.recommended(mesh)
            node = tree.mount_model_view(options)
            tree.tick(0)
            publish(tree, *size)
            faces = self.ink(tree, size)
            self.assertTrue(40 < faces < 24 * 12)
            self.assertIsNone(tree.next_update)
            hit = tree.model_view_hit(node, (12, 6))
            self.assertTrue(hit.sample.object_id == 1 and hit.sample.depth > 0)
            self.assertIsNone(tree.model_view_hit(node, (0, 0)))
            self.assertIsNone(tree.model_view_hit(node, (99, 0)))
            with self.assertRaises(RuntimeError):
                mesh.close()

            tree.set_model_view(node, replace(options, draw=ModelDraw.WIRE))
            publish(tree, *size)
            wire = self.ink(tree, size)
            self.assertTrue(10 < wire < faces)
            tree.set_model_view(node, replace(options, draw=ModelDraw.POINTS))
            publish(tree, *size)
            dots = self.ink(tree, size)
            self.assertTrue(4 <= dots < wire)
            tree.set_model_view(node, replace(options, draw=ModelDraw.FACES_AND_WIRE, wire=WHITE))
            publish(tree, *size)
            self.assertGreaterEqual(self.ink(tree, size), faces)
            tree.set_model_view(node, ModelViewOptions(mesh=mesh))
            publish(tree, *size)
            self.assertEqual(tree.frame.cell((12, 6)).background[3], 255)

            turning = replace(options, turn_per_second=1)
            tree.set_model_view(node, turning)
            tree.tick(0)
            publish(tree, *size)
            self.assertEqual(tree.next_update, 16666)
            before = tree.model_view_hit(node, (12, 6)).sample.depth
            tree.tick(700000)
            publish(tree, *size)
            self.assertGreater(abs(tree.model_view_hit(node, (12, 6)).sample.depth - before), 1e-6)
            tree.tick(800000, lib.ARGAND_MOTION_REDUCED)
            self.assertIsNone(tree.next_update)

            with self.assertRaises(NativeError):
                tree.set_model_view(node, replace(options, draw=9))
            with self.assertRaises(NativeError):
                tree.set_model_view(node, ModelViewOptions())
            tree.remove(node)
            mesh.close()
            with self.assertRaises(ReferenceError):
                mesh.data()

    def test_model_view_gestures(self):
        with Mesh.from_obj(CUBE) as mesh, Tree() as tree:
            options = ModelViewOptions.recommended(mesh)
            node = tree.mount_model_view(options)
            publish(tree, 40, 20)
            primary = lib.ARGAND_BUTTON_PRIMARY

            def drag():
                for kind, x, button, pressed in ((lib.ARGAND_EVENT_POINTER_DOWN, 10, primary, primary),
                                                 (lib.ARGAND_EVENT_POINTER_MOVE, 20, 0, primary),
                                                 (lib.ARGAND_EVENT_POINTER_UP, 20, primary, 0)):
                    tree.dispatch(1, Input.pointer(kind, 1, (x, 10), button=button, pressed=pressed,
                                                   device=lib.ARGAND_POINTER_FINGER))
                    publish(tree, 40, 20)
                return tree.model_view_orbit(node)

            self.assertEqual(drag(), (0, 0, 1))
            every = ModelGesture.TURN | ModelGesture.ZOOM | ModelGesture.RETURN | ModelGesture.MOUSE
            tree.set_model_view(node, replace(options, gestures=every))
            azimuth, elevation, zoom = drag()
            self.assertAlmostEqual(azimuth, -math.pi / 4)
            self.assertEqual((elevation, zoom), (0, 1))
            tree.set_model_view_orbit(node, elevation=.25, zoom=2)
            self.assertEqual(tree.model_view_orbit(node), (0, .25, 2))
            tree.set_model_view_orbit(node)
            self.assertEqual(tree.model_view_orbit(node), (0, 0, 1))
            with self.assertRaises(NativeError):
                tree.set_model_view_orbit(node, zoom=9)

    def test_mirror_of_the_nearest_a_named_and_no_backdrop(self):
        import argand.backdrop as b
        view = b.BackdropView((24, 12), background=(4, 6, 14, 255), fov_degrees=70, far_depth=1000)
        layers = [b.StarLayer(source=b.StarSource.LATTICE, cell_size=12, radius=80, per_cell=2)]
        with Mesh.from_obj(CUBE) as mesh, Tree() as tree, Tree() as other:
            stack = tree.mount_box(fallback=((24, 24), (12, 12), False, False))
            stars = tree.mount_backdrop(layers, view, parent=stack)
            tree.mount_backdrop([], view, parent=stack)
            options = ModelViewOptions.recommended(mesh)
            self.assertEqual(options.mirror, ModelMirror(0, None))
            node = tree.mount_model_view(options, parent=stack)

            def look(mirror):
                tree.set_model_view(node, replace(options, mirror=mirror))
                frame = publish(tree, 24, 12)
                cells = [frame.cell((x, y)) for y in range(12) for x in range(24)]
                return [(cell.glyph, cell.foreground, cell.background) for cell in cells]

            plain, dark, starry = look(ModelMirror()), look(ModelMirror(1)), look(ModelMirror(1, stars))
            self.assertNotEqual(plain, dark)
            self.assertNotEqual(dark, starry)
            self.assertNotEqual(plain, starry)
            self.assertEqual(plain, look(ModelMirror(0, stars)))
            foreign = other.mount_backdrop(layers, view)
            for wrong in (ModelMirror(1.5), ModelMirror(-1), ModelMirror(1, node), ModelMirror(1, foreign)):
                with self.assertRaises(NativeError):
                    tree.set_model_view(node, replace(options, mirror=wrong))
            tree.remove(node)

    def test_model_view_extras_shade_and_failure(self):
        calls = []

        def shade(fragment):
            calls.append(fragment.kind)
            return None

        with Mesh.from_obj(CUBE) as mesh, Tree() as tree:
            lines = Lines(((-2, 0, 0), (2, 0, 0)), color=WHITE, object_id=7)
            options = replace(ModelViewOptions.recommended(mesh), lines=(lines,), shade=shade,
                              custom_camera=True, camera=Camera.look_at((0, 0, 6), (0, 0, 0)),
                              projection=Projection(half_width=1, half_height=.9, near_depth=1.5, far_depth=1e6),
                              background=(11, 15, 22, 255))
            node = tree.mount_model_view(options)
            publish(tree, 24, 12)
            self.assertTrue(calls)
            self.assertEqual(tree.frame.cell((0, 0)).background[:3], (11, 15, 22))

            def explode(fragment):
                raise ValueError("view shade failed")

            tree.set_model_view(node, replace(options, shade=explode))
            with self.assertRaises(CallError):
                tree.publish(24, 12)
            with self.assertRaises(RuntimeError):
                mesh.close()
        # The tree closed: the mesh is released by the context manager above without error.
