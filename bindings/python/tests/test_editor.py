"""The stock editor key map, after tests/consumer/editor_history.c."""

import unittest

from argand import Input, NativeError
from argand.editor import Editor, EditorAction, TextMove, stock_keys
from argand.raw import lib


class StockKeyTests(unittest.TestCase):
    def test_every_action_of_the_library_has_its_name_here(self):
        names = {name for name in dir(lib) if name.startswith("ARGAND_EDITOR_ACTION_")}
        self.assertEqual({"ARGAND_EDITOR_ACTION_" + action.name for action in EditorAction}, names)
        self.assertTrue(all(getattr(lib, "ARGAND_EDITOR_ACTION_" + action.name) == action for action in EditorAction))

    def test_the_stock_map_deletes_a_word_each_way(self):
        def press(editor, key):
            return editor.input(Input.key(key, modifiers=lib.ARGAND_MOD_CONTROL), stock_keys())

        with Editor("one two three") as editor:
            editor.move(TextMove.DOCUMENT_END)
            self.assertTrue(press(editor, lib.ARGAND_KEY_BACKSPACE))
            self.assertEqual(editor.text, "one two ")
            editor.move(TextMove.DOCUMENT_START)
            self.assertTrue(press(editor, lib.ARGAND_KEY_DELETE))
            self.assertNotIn("one", editor.text)
            self.assertIn("two", editor.text)

    def test_the_stock_map_is_data_and_null_enables_nothing(self):
        keys = stock_keys()
        self.assertGreater(len(keys), 10)
        self.assertEqual(keys._native, stock_keys()._native)
        backspace = [b for b in keys.bindings if b.key == lib.ARGAND_KEY_BACKSPACE and b.modifiers == 0]
        self.assertEqual([b.action for b in backspace], [EditorAction.DELETE_PREVIOUS])
        self.assertTrue(any(b.action == EditorAction.MOVE and b.move == TextMove.DOCUMENT_END for b in keys.bindings))
        for action in (EditorAction.DELETE_WORD_PREVIOUS, EditorAction.DELETE_WORD_NEXT):
            self.assertTrue(any(b.action == action for b in keys.bindings))

        def press(editor, key, modifiers=0, with_keys=keys):
            return editor.input(Input.key(key, modifiers=modifiers), with_keys)

        with Editor("ab\ncd") as editor:
            editor.set_undo_limit(8)
            editor.move(TextMove.DOCUMENT_END)
            self.assertFalse(press(editor, lib.ARGAND_KEY_BACKSPACE, with_keys=None))
            self.assertEqual(editor.text, "ab\ncd")
            self.assertTrue(press(editor, lib.ARGAND_KEY_BACKSPACE))
            self.assertEqual(editor.text, "ab\nc")
            self.assertTrue(press(editor, lib.ARGAND_KEY_HOME) and press(editor, lib.ARGAND_KEY_DELETE))
            self.assertEqual(editor.text, "ab\n")
            self.assertTrue(press(editor, lib.ARGAND_KEY_HOME, lib.ARGAND_MOD_CONTROL))
            self.assertEqual(editor.selection[1][0], 0)
            self.assertTrue(press(editor, lib.ARGAND_KEY_RIGHT, lib.ARGAND_MOD_SHIFT))
            self.assertTrue(press(editor, lib.ARGAND_KEY_END, lib.ARGAND_MOD_SHIFT))
            self.assertEqual((editor.selection[0][0], editor.selection[1][0]), (0, 2))
            self.assertEqual(editor.selected_text, "ab")
            self.assertTrue(press(editor, lib.ARGAND_KEY_BACKSPACE))
            self.assertEqual(editor.text, "\n")
            self.assertTrue(press(editor, lib.ARGAND_KEY_ENTER, lib.ARGAND_MOD_SHIFT))
            self.assertEqual(editor.text, "\n\n")
            self.assertTrue(press(editor, "z", lib.ARGAND_MOD_CONTROL) and press(editor, "z", lib.ARGAND_MOD_CONTROL))
            self.assertEqual(editor.text, "ab\n")
            self.assertTrue(press(editor, "y", lib.ARGAND_MOD_CONTROL))
            self.assertEqual(editor.text, "\n")
            self.assertTrue(press(editor, "z", lib.ARGAND_MOD_CONTROL | lib.ARGAND_MOD_SHIFT))
            self.assertEqual(editor.text, "\n\n")
            self.assertFalse(press(editor, "q", lib.ARGAND_MOD_CONTROL))
            self.assertTrue(editor.input(Input.text("é👩‍💻")))                 # text needs no key map
            self.assertIn("é👩‍💻", editor.text)
        with self.assertRaises(ReferenceError):
            editor.text

    def test_history_and_read_only(self):
        with Editor("x", single_line=True) as editor:
            editor.set_history_limit(4)
            editor.set_undo_limit(8)
            editor.history_add("first")
            editor.history_add("second")
            self.assertEqual(editor.history, ["second", "first"])             # newest first
            self.assertTrue(editor.history_step(older=True))
            self.assertEqual(editor.text, "second")
            editor.replace_selection("!")
            self.assertEqual(editor.undo_state[0], 2)          # the history step and the edit
            self.assertTrue(editor.undo())
        with Editor("fixed", read_only=True) as editor:
            with self.assertRaises(NativeError):
                editor.replace_selection("x")
