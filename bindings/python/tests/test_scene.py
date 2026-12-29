"""The JSON scene layer, after tests/consumer/scene.c and scene_layer.c."""

import json
import unittest

from argand import CallError, Input, NativeError
from argand.paint import PaintHook
from argand.raw import lib
from argand._components import available_components
from argand.scene import (BOUNDED, DYNAMIC, REQUIRED, Scene, SceneCallback, SceneError, SceneField, SceneOp,
                            SceneOpKind, SceneProject, SceneType, SceneOptions, PackLimits)
from argand.plot import DigitsInk

SIZE = (40, 8)
BUILD = [
    {"op": "define", "path": "/n", "value": 3},
    {"op": "define", "path": "/name", "value": "lamp"},
    {"op": "panel", "id": "root", "fill": "#101319"},
    {"op": "box", "id": "col", "parent": "root", "kind": "column"},
    {"op": "label", "id": "title", "parent": "col",
     "text": {"expression": {"concat": ["name=", {"path": "/name"}]}}, "foreground": "#71c2bc"},
    {"op": "progress", "id": "bar", "parent": "col",
     "value": {"expression": {"multiply": [{"path": "/n"}, 10]}}, "maximum": 100,
     "filled": {"foreground": "#ffffff"}},
    {"op": "checkbox", "id": "check", "parent": "col", "label": "go", "checked": False},
    {"op": "define", "path": "/clicks"},
    {"op": "trigger", "id": 1, "source": "/n", "threshold": 0, "event": "/element/check/checkbox-changed",
     "target": "/clicks", "action": "increment", "value": 1},
]


def rows(scene):
    frame = scene.render(*SIZE)
    return ["".join(frame.cell((x, y)).glyph or " " for x in range(SIZE[0])) for y in range(SIZE[1])]


def observe(scene):
    """The whole observable state: info, snapshot and every frame cell."""
    frame = scene.render(*SIZE)
    cells = [(frame.cell((x, y)).glyph, frame.cell((x, y)).foreground, frame.cell((x, y)).background)
             for y in range(SIZE[1]) for x in range(SIZE[0])]
    return json.dumps(scene.info(), sort_keys=True), scene.snapshot(), cells


def refused(test, scene, commands, where=None):
    with test.assertRaises(SceneError) as caught:
        scene.command(commands)
    if where is not None:
        test.assertTrue(caught.exception.explanation.startswith(where), caught.exception.explanation)
    return caught.exception


FLAKY_FIELDS = (SceneField("fail", SceneType.BOOLEAN, help="Reject this realization."),
                SceneField("text", SceneType.STRING))
COUNTER_FIELDS = (SceneField("path", SceneType.PATH, REQUIRED),
                  SceneField("by", SceneType.NUMBER, DYNAMIC, fallback="1"))


def flaky(context, args):
    if args["fail"].boolean():
        context.fail("fail", "Asked to fail")
    tree, text, node = context.tree, args["text"].text(), context.node
    if node is not None:
        tree.set_label(node, text, foreground=(200, 200, 200, 255), background=(0, 0, 0, 255))
        return
    node = tree.mount_label(text, parent=context.parent, foreground=(200, 200, 200, 255),
                            background=(0, 0, 0, 255))
    context.bind(node)


def bump(context, args):
    path = args["path"].text()
    context.command({"op": "set", "path": path,
                     "expression": {"add": [{"path": path}, args["by"].number()]}})


class SceneTests(unittest.TestCase):
    def test_commands_values_and_atomicity(self):
        with Scene() as scene:
            scene.command(BUILD)
            self.assertIn("name=lamp", rows(scene)[0])
            scene.command({"op": "set", "path": "/name", "value": "moth"})
            self.assertIn("name=moth", rows(scene)[0])
            self.assertEqual(scene.error, "")

            before = observe(scene)
            refused(self, scene, [{"op": "label", "id": "title", "text": "replaced"},
                                  {"op": "remove", "id": "bar"},
                                  {"op": "label", "id": "extra", "parent": "col", "text": "new"},
                                  {"op": "set", "path": "/missing", "value": 1}], "$[3].path")
            self.assertEqual(scene.error[:8], "$[3].pat")
            self.assertEqual(observe(scene), before)

            scene.register_op(SceneOp("flaky", SceneOpKind.ELEMENT, flaky, FLAKY_FIELDS, help="A label that can refuse."))
            scene.command({"op": "flaky", "id": "f", "parent": "col", "text": "steady"})
            before = observe(scene)
            refused(self, scene, [{"op": "set", "path": "/n", "value": 9},
                                  {"op": "label", "id": "title", "text": "gone"},
                                  {"op": "label", "id": "late", "parent": "col", "text": "late"},
                                  {"op": "flaky", "id": "f", "fail": True}], "element f.fail")
            self.assertEqual(observe(scene), before)
            self.assertIn("name=moth", rows(scene)[0])
            self.assertIn("steady", rows(scene)[3])

            for hostile in ("", "[", '{"op":"set","op":"set"}', '{"op":"nope"}', '{"id":"x"}', "[1]",
                            '{"op":"label","id":"x","parent":"col","text":3}',
                            '{"op":"label","id":"x","parent":"col","bogus":1}',
                            '{"op":"define","path":"/big","value":1e400}',
                            '{"op":"label","id":"x","parent":"col","paintHook":"unregistered"}'):
                with self.subTest(hostile=hostile):
                    exception = refused(self, scene, hostile)
                    self.assertTrue(exception.explanation)
            self.assertEqual(observe(scene), before)
            with self.assertRaises(NativeError):
                scene.command(b'{"op":"set","path":"/n","value":1}\0')

    def test_ops_registered_from_python(self):
        with Scene() as scene:
            scene.command(BUILD)
            scene.register_op(SceneOp("flaky", SceneOpKind.ELEMENT, flaky, FLAKY_FIELDS))
            scene.command({"op": "flaky", "id": "f", "parent": "col", "text": "x"})
            with self.assertRaises(NativeError) as phase:
                scene.unregister_op("flaky")            # an element still uses it
            self.assertEqual(phase.exception.code, lib.ARGAND_RESULT_WRONG_PHASE)
            scene.command({"op": "remove", "id": "f"})
            scene.unregister_op("flaky")
            self.assertFalse(scene.has_op("flaky"))
            refused(self, scene, {"op": "flaky", "id": "g"})

            with self.assertRaises(NativeError):
                scene.register_op(SceneOp("x", SceneOpKind.ELEMENT, flaky, (SceneField("id", SceneType.STRING),)))
            scene.register_op(SceneOp("bump", SceneOpKind.COMMAND, bump, COUNTER_FIELDS, help="Add to a value."))
            scene.command({"op": "bump", "path": "/n"})
            self.assertEqual(scene.info()["values"]["/n"], 4)
            scene.command({"op": "bump", "path": "/n", "by": {"expression": {"subtract": [{"path": "/n"}, 1]}}})
            self.assertEqual(scene.info()["values"]["/n"], 7)
            refused(self, scene, {"op": "bump", "path": "/n", "by": 5}, "element bar")   # the bar would overflow
            self.assertEqual(scene.info()["values"]["/n"], 7)

            level = SceneField("level", SceneType.NUMBER, BOUNDED, 0, 1)
            scene.register_op(SceneOp("levels", SceneOpKind.COMMAND, bump,
                                      (SceneField("styles", SceneType.MAP, REQUIRED, fields=(level,), max_items=4),)))
            refused(self, scene, {"op": "levels", "styles": {"a": 0.5, "b": 2}}, "$.styles.b")
            refused(self, scene, {"op": "levels", "styles": [0.5]}, "$.styles")
            names = [entry["op"] for entry in scene.help()["operations"]]
            self.assertIn("bump", names)
            self.assertNotIn("flaky", names)
            scene.register_op(SceneOp("set", SceneOpKind.COMMAND, bump, COUNTER_FIELDS, help="Overridden."))
            self.assertTrue(scene.has_op("set"))

    def test_python_failures_become_call_errors(self):
        def explode(context, args):
            raise ValueError("op exploded")

        with Scene() as scene:
            scene.register_op(SceneOp("explode", SceneOpKind.COMMAND, explode))
            with self.assertRaises(CallError) as caught:
                scene.command({"op": "explode"})
            self.assertEqual(str(caught.exception.callbacks[0].cause), "op exploded")
            self.assertEqual(caught.exception.callbacks[0].phase, "scene apply")
            scene.command({"op": "define", "path": "/ok", "value": 1})          # the scene is still usable

            stash = {}

            def keep_context(context, args):
                stash["context"], stash["args"] = context, args

            scene.register_op(SceneOp("keep", SceneOpKind.COMMAND, keep_context))
            scene.command({"op": "keep"})
            with self.assertRaises(ReferenceError):
                stash["context"].time
            with self.assertRaises(ReferenceError):
                stash["args"].get("anything")

    def test_named_paint_hook_callbacks_with_instances(self):
        made, released = [], []

        def make(params, element):
            if "red" not in params:
                raise ValueError("parameters need red")
            made.append(params["red"])

            def glyph(cell, red=params["red"]):
                cell.foreground = (red, *cell.foreground[1:])

            return PaintHook(glyph=glyph)

        with Scene() as scene:
            scene.register_callback(SceneCallback("tint", hook=PaintHook(glyph=True), make=make,
                                                  release=released.append, help="Foreground from params.red."))
            self.assertTrue(scene.has_callback("tint"))
            scene.command({"op": "label", "id": "l", "text": "x", "foreground": "#ffffff",
                           "paintHook": {"callback": "tint", "params": {"red": 200}}})
            self.assertEqual(scene.render(*SIZE).cell((0, 0)).foreground[0], 200)
            scene.command({"op": "label", "id": "l", "paintHook": {"callback": "tint", "params": {"red": 90}}})
            self.assertEqual(scene.render(*SIZE).cell((0, 0)).foreground[0], 90)
            self.assertEqual(made[:2], [200, 90])
            self.assertEqual(len(made) - len(released), 1)          # one live instance per element
            with self.assertRaises(CallError) as refused_make:
                scene.command({"op": "label", "id": "l", "paintHook": {"callback": "tint", "params": {"blue": 1}}})
            self.assertEqual(str(refused_make.exception.callbacks[0].cause), "parameters need red")
            self.assertEqual(scene.render(*SIZE).cell((0, 0)).foreground[0], 90)
            self.assertEqual(len(made) - len(released), 1)
            scene.command({"op": "remove", "id": "l"})
            self.assertEqual(len(made) - len(released), 0)
            self.assertEqual(scene._instances, {})

            def plain(cell):
                cell.glyph = "Q"

            scene.register_callback(SceneCallback("shout", hook=PaintHook(glyph=plain)))
            scene.command({"op": "label", "id": "m", "text": "x", "foreground": "#ffffff", "paintHook": "shout"})
            self.assertEqual(scene.render(*SIZE).cell((0, 0)).glyph, "Q")
            with self.assertRaises(ValueError):
                scene.register_callback(SceneCallback("none"))

    def test_digits_ink_callback_and_render_errors(self):
        def ink(segment, color):
            return (200, 10, 10, 255)

        with Scene() as scene:
            scene.register_callback(SceneCallback("ink", ink=DigitsInk(color=ink)))
            self.assertTrue(scene.has_callback("ink"))
            scene.command({"op": "digits", "id": "d", "value": 7, "face": "segments", "minimumDigits": 2,
                           "sampling": "braille", "foreground": "#ffffff", "ink": "ink"})
            frame = scene.render(8, 3)
            reds = {frame.cell((x, y)).foreground[0] for x in range(8) for y in range(3) if frame.cell((x, y)).glyph}
            self.assertEqual(reds, {200})
            self.assertTrue(frame.cell((0, 0)).glyph)
            self.assertEqual(scene.time, 0)

    def test_dispatch_snapshot_restore_info_and_help(self):
        with Scene() as scene:
            scene.command(BUILD)
            scene.render(*SIZE)
            primary = lib.ARGAND_BUTTON_PRIMARY
            scene.dispatch(1000, Input.pointer(lib.ARGAND_EVENT_POINTER_DOWN, 1, (1, 2), button=primary, pressed=primary))
            scene.dispatch(2000, Input.pointer(lib.ARGAND_EVENT_POINTER_UP, 1, (1, 2), button=primary))
            self.assertEqual(scene.info()["values"]["/clicks"], 1)

            snapshot = scene.snapshot()
            scene.command({"op": "set", "path": "/name", "value": "later"})
            scene.advance(500_000)
            self.assertEqual(scene.time, 500_000)
            self.assertIsNone(scene.next_update)
            scene.command({"op": "schedule", "id": 71, "atUs": 900_000, "command": {"op": "define", "path": "/later"}})
            self.assertEqual(scene.next_update, 900_000)
            self.assertIn("name=later", rows(scene)[0])
            scene.restore(snapshot)
            self.assertIn("name=lamp", rows(scene)[0])
            self.assertEqual(scene.info()["values"]["/clicks"], 1)
            with self.assertRaises(SceneError):
                scene.restore(b"{}")
            self.assertIn("name=lamp", rows(scene)[0])
            help_text = json.dumps(scene.help())
            self.assertTrue("progress" in help_text and "label" in help_text)
            frame = scene.render(*SIZE)
            scene.render(*SIZE)
            with self.assertRaises(ReferenceError):
                frame.cell((0, 0))
        with self.assertRaises(ReferenceError):
            scene.info()

    def test_a_part_that_nobody_sees_is_named(self):
        with Scene() as scene:
            scene.command([{"op": "box", "id": "page", "kind": "column"}, {"op": "label", "id": "ghost", "parent": "page", "text": "boo", "foreground": "#00000000"},
                           {"op": "label", "id": "seen", "parent": "page", "text": "here", "foreground": "#ffffff"}])
            scene.render(*SIZE)
            self.assertEqual(scene.blank(), [{"id": "ghost", "op": "label", "why": "nothing-drawn", "bounds": [0, 0, 3, 1]}])
            scene.command({"op": "label", "id": "ghost", "foreground": "#ffffff"})
            scene.render(*SIZE)
            self.assertEqual(scene.blank(), [])

    def test_resource_ops_save_and_load(self):
        saved = {"value": 7}

        def blob(context, args):
            context.provide({"bytes": args["size"].integer()})

        def show(context, args):
            obj, op = context.resource(args["blob"])
            text = f"{op}:{obj['bytes']}"
            tree = context.tree
            node = context.node
            if node is not None:
                tree.set_label(node, text)
            else:
                context.bind(tree.mount_label(text, parent=context.parent))

        def save(context):
            return {"live": saved["value"]}

        def load(context, value):
            saved["value"] = value["live"]

        with Scene() as scene:
            scene.register_op(SceneOp("blob", SceneOpKind.RESOURCE, blob, (SceneField("size", SceneType.INTEGER),)))
            scene.register_op(SceneOp("show", SceneOpKind.ELEMENT, show,
                                      (SceneField("blob", SceneType.RESOURCE, REQUIRED, choices="blob"),),
                                      save=save, load=load))
            scene.command([{"op": "blob", "id": "b", "size": 12}, {"op": "show", "id": "s", "blob": "b"}])
            self.assertIn("blob:12", rows(scene)[0])
            snapshot = scene.snapshot()
            self.assertIn(b'"live":7', snapshot.replace(b" ", b""))
            saved["value"] = 99
            scene.restore(snapshot)
            self.assertEqual(saved["value"], 7)
            scene.command({"op": "blob", "id": "b", "size": 13})
            self.assertIn("blob:13", rows(scene)[0])
            refused(self, scene, {"op": "remove-resource", "id": "b"})
            scene.command({"op": "remove", "id": "s"})
            scene.command({"op": "remove-resource", "id": "b"})
        from argand.scene import _RESOURCES
        self.assertEqual(_RESOURCES, {})


class SceneRetentionTests(unittest.TestCase):
    def test_reset_restore_and_close_release_what_mounted_nodes_borrowed(self):
        from argand import available_components
        if "spatial" not in available_components():
            self.skipTest("spatial omitted from this wheel")
        from argand.spatial import Mesh, ModelViewOptions
        mesh = Mesh.from_obj("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n")

        def show(context, args):
            context.bind(context.tree.mount_model_view(ModelViewOptions.recommended(mesh), parent=context.parent))

        scene = Scene()
        scene.register_op(SceneOp("view", SceneOpKind.ELEMENT, show))
        scene.command({"op": "view", "id": "v"})
        with self.assertRaises(RuntimeError):
            mesh.close()                                         # a live node borrows it
        scene.command({"op": "reset"})                            # a new tree replaces the old one
        self.assertEqual(mesh._pins, 0)
        scene.command({"op": "view", "id": "v"})
        self.assertEqual(mesh._pins, 1)
        snapshot = scene.snapshot()
        scene.restore(snapshot)
        self.assertEqual(mesh._pins, 1)                           # restore realized the element again
        scene.close()
        self.assertEqual(mesh._pins, 0)
        mesh.close()


class SceneContextTests(unittest.TestCase):
    def test_authored_fields_and_element_list(self):
        seen = {}

        def inspect(context, args):
            seen["time"] = context.authored_time
            seen["elements"] = context.elements
            seen["authored"] = context.authored(context.element)
            tree = context.tree
            if context.node is None:
                context.bind(tree.mount_label("x", parent=context.parent))

        with Scene() as scene:
            scene.register_op(SceneOp("inspect", SceneOpKind.ELEMENT, inspect, (SceneField("note", SceneType.STRING),)))
            scene.command([{"op": "box", "id": "root"}, {"op": "label", "id": "first", "parent": "root", "text": "a"}])
            scene.command({"op": "inspect", "id": "second", "parent": "root", "note": "hi"})
            self.assertEqual(seen["elements"][-1], ("second", "inspect"))
            self.assertIn(("first", "label"), seen["elements"])
            self.assertEqual(seen["authored"][0], "inspect")
            self.assertEqual(seen["authored"][1]["note"], "hi")
            self.assertEqual(seen["time"], 0)


PACK = {"format": "argand.pack.v1", "name": "binding-test", "title": "Binding test", "version": "1",
        "description": "One label.", "components": [
            {"name": "word", "title": "Word", "description": "A word.", "size": [10, 1],
             "params": {"text": {"default": "night"}},
             "commands": [{"op": "label", "id": "$id", "text": "$(text)", "foreground": "$bright"}]}]}


class ScenePackTests(unittest.TestCase):
    """Component packs (docs/PACKS.md): register, expand, place in a palette, unregister."""

    def test_register_expand_place(self):
        with Scene() as scene:
            with self.assertRaises(SceneError) as caught:
                scene.register_pack({"format": "argand.pack.v0"})
            self.assertTrue(caught.exception.explanation.startswith("$.format"), caught.exception.explanation)
            scene.register_pack(PACK)
            self.assertEqual([pack["name"] for pack in scene.help()["packs"]], ["binding-test"])
            expanded = scene.expand({"pack": "binding-test", "component": "word", "id": "w", "palette": "ember"})
            self.assertEqual(expanded["root"], "w")
            self.assertEqual(expanded["commands"][0]["text"], "night")
            colours = []
            for palette in ("ember", "frost"):
                scene.command([{"op": "reset"}, {"op": "place", "pack": "binding-test", "component": "word", "id": "w",
                                                 "palette": palette, "params": {"text": "dawn"}}])
                self.assertEqual(rows(scene)[0].rstrip(), "dawn")
                colours.append(scene.render(*SIZE).cell((0, 0)).foreground)
            self.assertNotEqual(colours[0], colours[1])
            scene.unregister_pack("binding-test")
            with self.assertRaises(NativeError):
                scene.unregister_pack("binding-test")
            refused(self, scene, {"op": "place", "pack": "binding-test", "component": "word", "id": "v"}, "$.pack")

    def test_made_from_another_and_limits(self):
        with Scene() as scene:
            scene.register_pack(PACK)
            scene.register_pack('{"format": "argand.pack.v2", "name": "binding-made", "title": "Made", "version": "1", "description": "From the word.", "components": [{"name": "loud", "title": "Loud", "description": "The word, in capitals.", "base": {"pack": "binding-test", "component": "word"}, "params": {"text": {"default": "NIGHT"}}}]}')
            scene.command({"op": "place", "pack": "binding-made", "component": "loud", "id": "w", "parts": {"$id": {"text": "DAWN"}}})
            self.assertEqual(rows(scene)[0].rstrip(), "DAWN")
            self.assertEqual(scene.expand({"pack": "binding-made", "component": "loud", "id": "w"})["commands"][0]["text"], "NIGHT")
            scene.pack_put("mine", '{"name": "quiet", "title": "Quiet", "description": "The word, low.", "base": {"pack": "binding-test", "component": "word"}, "params": {"text": {"default": "hush"}}}')
            written = scene.pack_write("mine")
            self.assertEqual([c["name"] for c in written["components"]], ["quiet"])
            scene.command([{"op": "reset"}, {"op": "place", "pack": "mine", "component": "quiet", "id": "w"}])
            self.assertEqual(rows(scene)[0].rstrip(), "hush")
            scene.render(*SIZE)
            made = scene.make_component({"element": "w", "name": "copy"})
            self.assertEqual(made["commands"][0]["text"], "hush")
            scene.pack_put("mine", made)
            scene.pack_remove("mine", "copy")
            scene.pack_remove("mine", "quiet")
            with self.assertRaises(SceneError):
                scene.pack_write("mine")
        with Scene(SceneOptions(id_bytes=4)) as scene:
            scene.command({"op": "label", "id": "abc", "text": "x"})
            with self.assertRaises(SceneError):
                scene.command({"op": "label", "id": "abcd", "text": "x"})
        with Scene(SceneOptions(store_path_bytes=5)) as scene:
            scene.command({"op": "define", "path": "/abc", "value": 1})
            with self.assertRaises(SceneError):
                scene.command({"op": "define", "path": "/abcd", "value": 1})
        with Scene(SceneOptions(packs=PackLimits(size=5))) as scene:
            with self.assertRaises(SceneError) as caught:
                scene.register_pack(PACK)
            self.assertIn("from 1 to 5", caught.exception.explanation)


class SceneImportTests(unittest.TestCase):
    """Reading a program's scene commands without running it (argand_scene_import)."""

    def test_reads_a_program_and_refuses_other_files(self):
        source = ('const TITLE = "Harbour";\n'
                  'scene.command(`{"op":"label","id":"t","text":"${TITLE}","value":${n}}`);\n')
        with Scene() as scene:
            read = scene.import_source("main.ts", source)
            self.assertEqual(read["language"], "typescript")
            self.assertEqual(read["commands"], [{"line": 2, "command": {"op": "label", "id": "t", "text": "Harbour"}, "computed": True}])
            self.assertIn("is set once, on line 1", read["assumed"][0]["what"])
            self.assertIn("is computed (from `n`)", read["unread"][0]["what"])
            with self.assertRaises(SceneError) as caught:
                scene.import_source("notes.txt", source)
            self.assertIn("not a C, Rust, Go, Python or TypeScript source", caught.exception.explanation)
            with self.assertRaises(SceneError) as caught:
                scene.import_source("latin.c", b"// caf\xe9\n")
            self.assertIn("not text: a byte that is not UTF-8 at line 1", caught.exception.explanation)


class SceneFeedTests(unittest.TestCase):
    def test_live_data_on_a_pinned_clock_and_refusals(self):
        from argand.scene import SceneFeeds
        with Scene() as scene:
            scene.command(BUILD)
            feeds = SceneFeeds([{"op": "label", "id": "title", "field": "text", "source": "clock", "format": "%H:%M:%S"},
                                {"op": "progress", "id": "bar", "field": "value", "source": "counter", "min": 10,
                                 "max": 30, "step": 10, "intervalUs": 100000}], wall_seconds=3600)
            self.assertEqual(len(feeds), 2)
            feeds.run(scene, 0)
            def info():
                return json.dumps(scene.info(), separators=(",", ":"), ensure_ascii=False)
            self.assertIn('"text":"01:00:00"', info())
            feeds.run(scene, 1000000)
            info = info()
            self.assertIn('"text":"01:00:01"', info)
            self.assertIn('"value":20', info)
            self.assertEqual(feeds.error, "")
            wrong = SceneFeeds('[{"op":"label","id":"title","field":"text","source":"counter"}]')
            with self.assertRaises(SceneError) as raised:
                wrong.run(scene, 2000000)
            self.assertTrue(raised.exception.explanation.startswith("title.text: "))
            for bad in ("", "{}", '[{"op":"label","id":"title","field":"text","source":"weather"}]',
                        '[{"op":"label","id":"title","source":"walk"}]'):
                with self.assertRaises(NativeError) as refused:
                    SceneFeeds(bad)
                self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)
            wrong.close()
            with self.assertRaises(ReferenceError):
                len(wrong)


PROJECT = {"schema": "argand.screens.v1", "size": {"columns": 30, "rows": 3},
 "shared": [{"id": "wind", "kind": "number", "low": 0, "high": 60, "first": 12, "by": "connection"},
            {"id": "boat", "kind": "text", "longest": 20, "first": "none", "by": "program"}],
 "connections": [{"id": "weather", "reads": "json", "take": [{"from": "/wind", "to": "wind"}]}],
 "screens": [
   {"id": "menu", "commands": [
     {"op": "box", "id": "col", "kind": "column"},
     {"op": "label", "id": "wind", "parent": "col", "text": {"expression": {"concat": ["Wind ", {"text": {"path": "/shared/wind"}}]}}},
     {"op": "label", "id": "state", "parent": "col", "text": {"expression": {"path": "/source/weather/state"}}},
     {"op": "trigger", "id": 1, "event": "/key/m", "whenExpression": True,
      "commands": [{"op": "emit-intent", "event": "/project/go", "payload": "to-map"}]}]},
   {"id": "map", "commands": [
     {"op": "label", "id": "here", "text": {"expression": {"concat": ["Boat ", {"path": "/shared/boat"}]}}}]}],
 "rules": [{"op": "trigger", "id": 1, "event": "/host/call", "whenExpression": True,
            "commands": [{"op": "emit-intent", "event": "/out/called", "value": 3, "payload": "Tern"}]}],
 "moves": [{"id": "to-map", "from": "menu", "to": "map"}]}


def project_rows(project):
    frame, _ = project.render()
    columns, lines = project.size
    with frame:
        return ["".join(frame.cell((x, y)).glyph or " " for x in range(columns)).rstrip() for y in range(lines)]


class SceneProjectTests(unittest.TestCase):
    def test_two_screens_with_shared_data_and_a_source(self):
        with SceneProject(PROJECT) as project:
            self.assertEqual((project.screens, project.screen, project.size), (["menu", "map"], "menu", (30, 3)))
            project.advance(16667)
            self.assertEqual(project_rows(project)[:2], ["Wind 12", "waiting"])
            first = project.generation()
            project.advance(33333)
            self.assertEqual(project.generation(), first)
            project.deliver("weather", b'{"wind": 7}')
            project.set("boat", "Tern")
            project.advance(50000)
            self.assertEqual(project_rows(project)[:2], ["Wind 7", "live"])
            self.assertNotEqual(project.generation(), first)
            project.fault("weather", "no answer")
            project.advance(66667)
            self.assertEqual(project_rows(project)[1], "failed")
            project.dispatch(66667, Input.key(ord("m"), text="m"))
            project.advance(83333)
            self.assertEqual((project.screen, project.moving, project.time), ("map", False, 83333))
            self.assertEqual(project_rows(project)[0], "Boat Tern")
            project.raise_event("/host/call")
            project.go("back")
            project.advance(100000)
            self.assertEqual(project.screen, "menu")
            events = project.events()
            self.assertEqual([event.name for event in events], ["/key/m", "/project/moved", "/out/called", "/project/moved"])
            self.assertEqual((events[1].payload, events[1].at), ({"from": "menu", "to": "map"}, 83333))
            self.assertEqual((events[2].value, events[2].payload, events[2].screen, events[2].dropped), (3.0, "Tern", "", 0))
            self.assertIsNone(project.next_event())

    def test_a_hint_on_a_screen_presses_its_key(self):
        with SceneProject({"schema": "argand.screens.v1", "size": {"columns": 20, "rows": 3}, 
                "rules": [{"op": "trigger", "id": 1, "event": "/key/n", "whenExpression": True, "commands": [{"op": "emit-intent", "event": "/project/go", "payload": "b"}]}], 
                "screens": [{"id": "a", "commands": [{"op": "label", "id": "keys", "text": "n next", "keys": True}]}, {"id": "b", "commands": []}]}) as project:
            def press(y):
                for kind, pressed in ((lib.ARGAND_EVENT_POINTER_DOWN, 1), (lib.ARGAND_EVENT_POINTER_UP, 0)):
                    project.dispatch(0, Input.pointer(kind, 1, (1, y), button=lib.ARGAND_BUTTON_PRIMARY, pressed=pressed))
                return project.take_pressed_key()
            project.advance(0)
            project.render()[0].close()
            self.assertIsNone(press(1))
            project.set_finger_size(4, 3)
            self.assertIsNotNone(press(1))
            project.set_finger_size(0, 0)
            key = press(0)
            self.assertIsNone(project.take_pressed_key())
            project.dispatch(0, key)
            project.advance(20_000)
            self.assertEqual(project.screen, "b")

    def test_a_clock_what_is_copied_and_the_size_of_a_cell(self):
        with SceneProject({"schema": "argand.screens.v1", "size": {"columns": 30, "rows": 3}, "screens": [{"id": "one", "commands": [
                {"op": "box", "id": "col", "kind": "column"}, {"op": "label", "id": "time", "parent": "col"},
                {"op": "prompt", "id": "name", "parent": "col"}, {"op": "focus", "id": "name"}],
                "live": [{"op": "label", "id": "time", "field": "text", "source": "clock"}]}]}) as project:
            project.advance(0)
            self.assertEqual(project_rows(project)[0], "00:00:00")
            project.set_clock(36000, -3600)
            project.set_cell_pixels(9, 20)
            project.advance(1_000_000)
            self.assertEqual((project_rows(project)[0], project.copied), ("09:00:01", ""))
            project.dispatch(1_000_000, Input.key(ord("x"), text="x"))
            for key in "ac":
                project.dispatch(1_000_000, Input.key(ord(key), modifiers=lib.ARGAND_MOD_CONTROL), clipboard=True)
            self.assertEqual(project.copied, "x")
            for call in (lambda: project.set_clock(0, 100000), lambda: project.set_cell_pixels(9, 0)):
                with self.assertRaises(SceneError):
                    call()

    def test_mock_data_has_the_same_values_in_every_language(self):
        document = {"schema": "argand.screens.v1", "size": {"columns": 30, "rows": 2},
         "shared": [{"id": "wind", "kind": "number", "low": 0, "high": 60, "first": 12, "by": "connection"},
                    {"id": "note", "kind": "text", "by": "connection"},
                    {"id": "state", "kind": "one-of", "choices": ["in", "out", "under way"], "by": "connection"},
                    {"id": "tides", "kind": "numbers", "low": 0, "high": 5, "longest": 6, "by": "connection"},
                    {"id": "swell", "kind": "number", "low": 0, "high": 100, "decimals": 2, "by": "connection"}],
         "connections": [{"id": "weather"}],
         "screens": [{"id": "sea", "commands": [
           {"op": "label", "id": "wind", "text": {"expression": {"concat": ["Wind ", {"text": {"path": "/shared/wind"}}]}}}]}],
         "mock": {"fields": {"swell": {"how": "waves", "wild": 1}}}}
        with SceneProject(document) as project:
            self.assertIsNone(project.mocking)
            project.mock()
            self.assertEqual(project.mocking, "everyday")
            for at, wind, note, state, tides, swell in (
                    (10, 6, "Two came in and one went out", "under way", [0.4, 0.2, 0, 0.2, 0.4, 0.6], 41.79),
                    (3600, 8, "One more is on its way", "out", [0.2, 0.2, 0.2, 0.2, 0.2, 0.2], 2.88)):
                project.advance(at * 1_000_000)
                self.assertEqual([project.value("/shared/" + name) for name in ("wind", "note", "state", "tides", "swell")],
                                 [wind, note, state, tides, swell])
                self.assertEqual(project_rows(project)[0], "Wind %d" % wind)
            self.assertIs(project.value("/known/wind"), True)
            self.assertEqual(project.value("/source/weather/state"), "mock")
            self.assertIsNone(project.value("/shared/none"))
            with self.assertRaises(SceneError):
                project.deliver("weather", b"{}")
            with self.assertRaises(SceneError):
                project.mock("sunny")
            project.mock("error", 7)
            project.advance(3_601_000_000)
            self.assertEqual((project.mocking, project.value("/source/weather/why")), ("error", "the server answered 503"))
            project.mock(None)
            project.advance(3_602_000_000)
            self.assertEqual((project.mocking, project.value("/shared/wind"), project.value("/known/wind")), (None, 12, False))

    def test_a_script_plays_and_says_when_to_dump(self):
        with SceneProject({"schema": "argand.screens.v1", "size": {"columns": 30, "rows": 1}, "screens": [{"id": "one", "commands": [
                {"op": "prompt", "id": "name"}, {"op": "focus", "id": "name"}]}]}) as project:
            project.script("# Hello.\nat 0 text ahoy\nat 100 dump then.cells\nat 100 key x\n")
            project.advance(0)
            project.advance(100_000)
            self.assertIn("ahoy", project_rows(project)[0])
            self.assertNotIn("ahoyx", project_rows(project)[0])
            self.assertEqual((project.script_dump(), project.script_dump(), project.script_left), ("then.cells", None, 1))
            project.advance(200_000)
            self.assertIn("ahoyx", project_rows(project)[0])
            with self.assertRaisesRegex(SceneError, "line 2: "):
                project.script("at 0 key b\nat 0 go nowhere")

    def test_the_vocabularies_the_wheel_links_are_there(self):
        for component, op in (("spatial", "model-view"), ("graph", "graph"), ("simulation", "simulation-view")):
            if component not in available_components():
                continue
            with self.assertRaises(SceneError) as caught:
                SceneProject({"schema": "argand.screens.v1", "size": {"columns": 9, "rows": 3},
                              "screens": [{"id": "one", "commands": [{"op": op, "id": "part", "nowhere": 1}]}]})
            self.assertIn("nowhere", caught.exception.explanation)

    def test_refusals_say_where_and_why(self):
        wrong = json.loads(json.dumps(PROJECT))
        wrong["moves"][0]["to"] = "moon"
        with self.assertRaises(SceneError) as caught:
            SceneProject(wrong)
        self.assertTrue(caught.exception.explanation.startswith("$.moves[0].to: "), caught.exception.explanation)
        for bad in ("", "{}", "[]"):
            with self.assertRaises(NativeError) as caught:
                SceneProject(bad)
            self.assertEqual(caught.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)
        project = SceneProject(PROJECT)
        for call in (lambda: project.set("wind", 7), lambda: project.set("moon", 1), lambda: project.deliver("moon", ""),
                     lambda: project.fault("moon", "no"), lambda: project.go("moon"), lambda: project.raise_event("moon")):
            with self.assertRaises(SceneError) as caught:
                call()
            self.assertEqual(caught.exception.explanation, project.error)
            self.assertTrue(project.error)
        project.close()
        project.close()
        with self.assertRaises(ReferenceError):
            project.advance(1)
