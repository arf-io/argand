"""The graphics processor and a scene that draws with it, after tests/gpu_shader.c and tests/scene_shader.c."""

import gc
import unittest

from argand import NativeError
from argand._components import available_components
from argand.gpu import Gpu
from argand.raw import lib
from argand.scene import Scene, SceneError

PAGE = '''[{"op":"panel","id":"base","fill":"#010203"},{"op":"box","id":"page","parent":"base","kind":"stack","item":{"growColumns":true,"growRows":true}},{"op":"shade","id":"s","parent":"page","shader":{"source":"void mainImage(out vec4 c, in vec2 at) { c = vec4(1.0, 0.0, 0.2, 1.0); }"},"recolor":{"pairs":[{"from":"#010203","to":"#405060"}]}}]'''
RED, BESIDE = (255, 0, 51, 255), (0x40, 0x50, 0x60, 255)


def ground(scene):
    return tuple(scene.render(12, 4).cell((5, 2)).background)


class GpuTests(unittest.TestCase):
    def setUp(self):
        try:
            self.gpu = Gpu()
        except NativeError as refused:
            self.assertEqual(refused.code, lib.ARGAND_RESULT_UNSUPPORTED_CAPABILITY)
            self.gpu = None

    def test_a_scene_without_one_shows_what_is_beside_the_shader(self):
        with Scene() as scene:
            scene.command(PAGE)
            self.assertEqual(ground(scene), BESIDE)
            scene.set_shader_painter(None)
            self.assertEqual(ground(scene), BESIDE)
        with self.assertRaises(ReferenceError):
            scene.set_shader_painter(None)

    def test_a_scene_draws_with_it_and_keeps_it_open(self):
        if self.gpu is None:
            self.skipTest("no graphics processor" if "gpu" in available_components() else "built without the gpu component")
        self.assertTrue(self.gpu.renderer and self.gpu.version)
        scene, gpu, self.gpu = Scene(), self.gpu, None
        scene.command(PAGE)
        scene.set_shader_painter(gpu)
        self.assertEqual(ground(scene), RED)
        gpu.close()
        with self.assertRaises(ReferenceError):
            scene.set_shader_painter(gpu)
        self.assertEqual(ground(scene), RED)
        with self.assertRaises(SceneError) as refused:
            scene.command({"op": "shade", "id": "t", "parent": "page", "shader": {"source": "void mainImage(out vec4 c, in vec2 at) { c = nothing; }"}})
        self.assertIn("nothing", str(refused.exception))
        scene.set_shader_painter(None)
        self.assertEqual(ground(scene), BESIDE)
        scene.close()

    def test_they_end_in_any_order(self):
        if self.gpu is None:
            self.skipTest("no graphics processor")
        scene = Scene()
        scene.command(PAGE)
        scene.set_shader_painter(self.gpu)
        self.assertEqual(ground(scene), RED)
        scene.itself, scene.gpu, self.gpu = scene, self.gpu, None
        del scene
        gc.collect()


if __name__ == "__main__":
    unittest.main()
