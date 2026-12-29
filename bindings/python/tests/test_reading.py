"""What the screen says, after tests/consumer/reading.c."""

import unittest

from argand import NativeError, Tree
from argand.raw import ffi, lib
from argand.reading import ReadingState, Role
from argand.scene import Scene


class ReadingTests(unittest.TestCase):
    def test_the_screen_is_told(self):
        with Tree() as tree:
            with self.assertRaises(NativeError) as refused:
                tree.read()
            self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_WRONG_PHASE)
            button = tree.mount_button("Save", focusable=True)
            tree.publish(12, 1)
            tree.set_focus(button)
            reading = tree.read(front_only=True)
            self.assertEqual(str(reading), 'button "Save", focused\n')
            (item,) = reading
            self.assertEqual((item.node, item.role, item.state), (button, Role.BUTTON, ReadingState.FOCUSED))
            self.assertEqual((item.name, item.value, item.level, item.bounds[3], item.places), ("Save", "", 0, 1, 0))

            tree.set_name(button, "Save the draft")
            self.assertEqual(tree.name(button), "Save the draft")
            self.assertEqual(tree.read().items[0].name, "Save the draft")
            self.assertEqual(item.name, "Save")
            with self.assertRaises(NativeError):
                tree.set_name(button, b"\xff")
            tree.set_name(button, "")
            self.assertEqual(tree.name(button), "")

    def test_every_role_has_a_name(self):
        self.assertEqual(Role.LIST_ITEM.words, "list item")
        self.assertEqual(len({role.words for role in Role}), len(Role))
        self.assertEqual(lib.argand_role_name(len(Role)), ffi.NULL)

    def test_a_scene_names_its_elements(self):
        with Scene() as scene:
            scene.command([{"op": "label", "id": "l", "text": "12 %", "says": "Load"}])
            scene.render(12, 1)
            reading = scene.tree.read()
            self.assertEqual([item.name for item in reading], ["Load"])


if __name__ == "__main__":
    unittest.main()
