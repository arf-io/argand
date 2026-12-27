"""Copying and links, after tests/consumer/clipboard.c and tests/consumer/links.c."""

import unittest

from argand import Component, Input, NativeError, Tree
from argand.clipboard import CopyStatus, clipboard_key, copy_to_terminal
from argand.editor import Editor
from argand.prompt import PromptOptions
from argand.raw import lib
from argand.scene import Scene
from argand.surface import OffscreenFrame, Surface
from argand.table import TableColumn, TableOptions
from support import publish

CONTROL = lib.ARGAND_MOD_CONTROL
ONE, TWO = "https://example.org/one", "https://example.org/two"
INK = (235, 240, 250, 255)


def runs(frame):
    return [(run.at, run.columns, run.address) for run in frame.links]


class Badge(Component):
    """Two linked letters. It answers a copy with a word of its own."""

    def measure(self, context, limits):
        return 4, 1

    def paint(self, context, assigned):
        context.link(ONE)
        context.glyph((0, 0), "a", 1, INK)
        context.glyph((1, 0), "b", 1, INK)
        context.link("")
        context.glyph((2, 0), "c", 1, INK)

    def event(self, event):
        if event.kind == lib.ARGAND_EVENT_COPY:
            event.copy("badge ✓")
            event.consume()


class ClipboardTests(unittest.TestCase):
    def test_keys(self):
        self.assertEqual(clipboard_key("c", modifiers=CONTROL), lib.ARGAND_EVENT_COPY)
        self.assertEqual(clipboard_key("x", modifiers=CONTROL), lib.ARGAND_EVENT_CUT)
        self.assertEqual(clipboard_key("v", modifiers=CONTROL), lib.ARGAND_EVENT_PASTE)
        self.assertEqual(clipboard_key("a", modifiers=CONTROL), lib.ARGAND_EVENT_SELECT_ALL)
        self.assertIsNone(clipboard_key("c"))
        self.assertIsNone(clipboard_key("c", modifiers=CONTROL, state=lib.ARGAND_KEY_RELEASE))

    def test_an_editor_in_a_tree(self):
        with Editor("draft ☾") as editor, Tree() as tree:
            prompt = tree.mount_prompt(PromptOptions(editor=editor))
            publish(tree, 20, 3)
            self.assertFalse(tree.takes_text)
            tree.set_focus(prompt)
            self.assertTrue(tree.takes_text)
            self.assertEqual(tree.copied, "")
            # Nothing is a clipboard key until the program asks for it.
            self.assertFalse(tree.dispatch(1, Input.select_all()).copied)
            self.assertFalse(tree.dispatch(2, Input.key("c", modifiers=CONTROL)).copied)
            self.assertTrue(tree.dispatch(3, Input.key("a", modifiers=CONTROL), clipboard=True).consumed)
            done = tree.dispatch(4, Input.key("c", modifiers=CONTROL), clipboard=True)
            self.assertTrue(done.copied and done.consumed)
            self.assertEqual((tree.copied, editor.text), ("draft ☾", "draft ☾"))
            editor.private = True
            self.assertTrue(editor.private)
            self.assertFalse(tree.dispatch(5, Input.cut(), clipboard=True).copied)
            editor.private = False
            self.assertTrue(tree.dispatch(6, Input.cut(), clipboard=True).copied)
            self.assertEqual(editor.text, "")
            tree.dispatch(7, Input.paste("a\x1b[Ab"), clipboard=True)
            self.assertEqual(editor.text, "a[Ab")
            tree.copy("a button's")
            self.assertTrue(tree.dispatch(8, Input.text("!"), clipboard=True).copied)
            self.assertEqual(tree.copied, "a button's")

    def test_a_component_of_its_own(self):
        with Tree() as tree:
            node = tree.mount(Badge(), focusable=True)
            publish(tree, 4, 1)
            self.assertEqual(runs(tree.frame), [((0, 0), 2, ONE)])
            tree.set_focus(node)
            self.assertTrue(tree.dispatch(1, Input.copy()).copied)
            self.assertEqual(tree.copied, "badge ✓")

    def test_a_scene(self):
        with Scene() as scene:
            scene.command([{"op": "box", "kind": "column", "id": "root"},
                           {"op": "label", "id": "l", "parent": "root", "text": "docs", "foreground": "#ffffff",
                            "link": ONE},
                           {"op": "prompt", "id": "p", "parent": "root", "text": "inner", "focusable": True}])
            self.assertEqual(runs(scene.render(20, 4)), [((0, 0), 4, ONE)])
            scene.command({"op": "focus", "id": "p"})
            scene.render(20, 4)
            self.assertFalse(scene.dispatch(1, Input.key("a", modifiers=CONTROL)).copied)
            self.assertTrue(scene.dispatch(2, Input.key("a", modifiers=CONTROL), clipboard=True).consumed)
            self.assertTrue(scene.dispatch(3, Input.copy()).copied)
            self.assertEqual(scene.tree.copied, "inner")

    def test_a_terminal(self):
        out = []
        self.assertEqual(copy_to_terminal(out.append, "hié"), CopyStatus.SENT)
        self.assertEqual(b"".join(out), b"\x1b]52;c;aGnDqQ==\a")
        del out[:]
        self.assertEqual(copy_to_terminal(out.append, ""), CopyStatus.NONE)
        self.assertEqual(copy_to_terminal(out.append, "x" * 13, limit=12), CopyStatus.TOO_LONG)
        self.assertEqual(out, [])

        def broken(part):
            raise OSError("gone")

        with self.assertRaises(Exception) as failure:
            copy_to_terminal(broken, "x")
        self.assertIn("gone", repr(failure.exception.callbacks[0].cause))


class LinkTests(unittest.TestCase):
    def test_a_label(self):
        with Tree() as tree:
            label = tree.mount_label("水 docs", link=ONE)
            publish(tree, 12, 1)
            self.assertEqual(runs(tree.frame), [((0, 0), 7, ONE)])
            self.assertEqual((tree.frame.cell((1, 0)).link, tree.frame.cell((8, 0)).link), (ONE, ""))
            tree.set_label(label, "docs", link=TWO)
            publish(tree, 12, 1)
            self.assertEqual(runs(tree.frame), [((0, 0), 4, TWO)])
            for address in ("two words", "https://example.org/é", "a\x1bb"):
                with self.assertRaises(NativeError):
                    tree.set_label(label, "docs", link=address)
            tree.set_label(label, "docs")
            publish(tree, 12, 1)
            self.assertEqual(tree.frame.links, [])

    def test_a_table(self):
        columns = [TableColumn("Name", 5), TableColumn("Page", 5)]
        with Tree() as tree:
            tree.mount_table(TableOptions(columns=columns, rows=[["ant", "one"], ["bee", "two"]],
                                          links=[["", ONE], ["", TWO]], link_foreground=(90, 160, 255, 255)))
            publish(tree, 12, 3)
            found = runs(tree.frame)
            self.assertEqual([(at[1], address) for at, _, address in found], [(1, ONE), (2, TWO)])
            self.assertEqual([tree.frame.cell((x, 2)).foreground == (90, 160, 255, 255) for x in (0, found[1][0][0])], [False, True])
            with self.assertRaises(ValueError):
                tree.mount_table(TableOptions(columns=columns, rows=[["ant", "one"]], links=[[ONE]]))

    def test_a_frame_and_a_surface(self):
        with OffscreenFrame(6, 1) as frame:
            frame.link(ONE)
            frame.set_glyph((0, 0), "a", 1, INK)
            view = Surface.root(frame)
            view.link(TWO)
            view.glyph((1, 0), "b", 1, INK)
            view.link("")
            view.glyph((2, 0), "c", 1, INK)
            self.assertEqual(runs(frame), [((0, 0), 1, ONE), ((1, 0), 1, TWO)])
            self.assertEqual(frame.cell((2, 0)).link, "")
            with self.assertRaises(NativeError):
                frame.link("no spaces")


if __name__ == "__main__":
    unittest.main()
