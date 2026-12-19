"""The prompt, after tests/consumer/prompt.c."""

import unittest
from dataclasses import replace

from argand import CallError, Input, NativeError, Tree
from argand.controls import PanelOptions
from argand.editor import Editor, stock_keys
from argand.prompt import (CaretOptions, CaretShape, InputEffectKind, InputEffects, PastePolicy, PromptLabel,
                             PromptOptions)
from argand.raw import lib
from support import publish

TEXT = ((228, 218, 204, 255), 1.0)


class Fixture:
    def __init__(self, options, left, columns):
        self.editor = Editor("")
        self.tree = Tree()
        self.now = 0
        root = self.tree.mount_panel(PanelOptions(fill=(10, 10, 10, 255)))
        layers = self.tree.mount_box(parent=root, kind=lib.ARGAND_BOX_LAYOUT_STACK, padding=(left, 0, 0, 2),
                                     vertical=lib.ARGAND_ALIGN_END, fallback=((columns, columns), (0, None), False, False))
        self.prompt = self.tree.mount_prompt(replace(options, editor=self.editor), parent=layers)
        self.publish()
        self.tree.set_focus(self.prompt)

    def publish(self):
        publish(self.tree, 40, 10, now=self.now)

    def send(self, text, paste=False):
        self.tree.dispatch(self.now, Input.paste(text) if paste else Input.text(text))

    def drain(self, capacity=64):
        return self.tree.prompt_input_effects(self.prompt, capacity)

    def close(self):
        self.tree.close()
        self.editor.close()


class PromptTests(unittest.TestCase):
    def test_effects_follow_the_frame(self):
        options = PromptOptions(insets=(2, 0, 1, 0), text=TEXT, caret=CaretOptions(shape=CaretShape.HIDDEN),
                                effects=InputEffects(enabled=True, intensity=.6))
        f = Fixture(options, 0, 40)
        try:
            f.now = 5000
            f.publish()
            f.send("ab")
            f.now = 9000
            f.publish()
            f.send("cd\nef", paste=True)
            records = f.drain(16)
            self.assertEqual(len(records), 6)                          # the hard break is skipped
            f.publish()
            for i, record in enumerate(records):
                self.assertEqual((record.serial, record.intensity), (i + 1, .6))
                self.assertEqual(record.kind, InputEffectKind.TYPED if i < 2 else InputEffectKind.PASTED)
                self.assertEqual((record.at, record.cell[1]), (5000 if i < 2 else 9000, 7))
                self.assertEqual(f.tree.frame.cell(record.cell).glyph, record.text)
            self.assertEqual((records[0].cell[0], records[5].cell[0]), (2, 8))
            self.assertEqual(f.drain(16), [])
        finally:
            f.close()

    def test_paste_policies_limits_and_drafts(self):
        options = PromptOptions(insets=(2, 0, 1, 0), effects=InputEffects(enabled=True, paste=PastePolicy.BURST, limit=3))
        f = Fixture(options, 0, 12)
        try:
            f.send("xyz", paste=True)
            records = f.drain()
            self.assertEqual((len(records), records[0].text, records[0].cell[0]), (1, "z", 4))
            f.send("0123456")
            records = f.drain()
            self.assertEqual((len(records), records[0].text, records[2].text), (3, "4", "6"))
            self.assertEqual((records[2].cell[0], records[1].cell[0]), (9, 8))         # the marquee keeps the caret last
            f.tree.set_prompt(f.prompt, replace(options, editor=f.editor, effects=InputEffects(
                enabled=True, paste=PastePolicy.OFF, limit=3)))
            f.send("q", paste=True)
            self.assertEqual(f.drain(), [])
            f.publish()
            f.tree.prompt_draft(f.prompt, "xyzA0123456q", 12)
            records = f.drain()
            self.assertEqual((len(records), records[0].kind, records[0].text), (1, InputEffectKind.DRAFTED, "A"))
        finally:
            f.close()

    def test_presentation_labels_caret_style_and_ownership(self):
        styled = []

        def caret_style(state):
            styled.append(state.under)
            state.color = (1, 2, 3, 255)

        options = PromptOptions(
            insets=(1, 0, 1, 0), text=TEXT, framed=False, prefix="> ", prefix_ink=TEXT,
            labels=(PromptLabel("mode", max_columns=6, ink=TEXT),),
            caret=CaretOptions(shape=CaretShape.TINT, style=caret_style), keys=stock_keys())
        f = Fixture(options, 0, 20)
        try:
            f.send("hi")
            f.publish()
            row = "".join(f.tree.frame.cell((x, 7)).glyph or " " for x in range(20))
            self.assertIn(">", row)
            self.assertIn("hi", row)
            self.assertTrue(styled)
            with self.assertRaises(RuntimeError):
                f.editor.close()                                       # the mounted prompt borrows it

            def explode(cluster, now, color):
                raise ValueError("ink failed")

            f.tree.set_prompt(f.prompt, replace(options, editor=f.editor, ink=explode))
            with self.assertRaises(CallError):
                f.publish()
            with self.assertRaises(NativeError):
                f.tree.mount_prompt(PromptOptions(editor=Editor("x"), min_rows=5, max_rows=1))
            with self.assertRaises(ValueError):
                f.tree.mount_prompt(PromptOptions())
        finally:
            f.close()
