"""Bold, slanted, underlined and struck letters, after tests/consumer/letters.c."""

import unittest

from argand import Component, Letters, NativeError, Tree
from argand.markdown import MarkdownOptions
from argand.raw import lib
from argand.surface import OffscreenFrame, Surface
from argand.table import TableColumn, TableOptions
from argand.text_effect import TextEffect, paint
from support import publish

B, I, U, S = Letters.BOLD, Letters.ITALIC, Letters.UNDERLINE, Letters.STRIKE
PLAIN = Letters(0)
INK = (235, 240, 250, 255)


def row(frame, y, columns):
    return [(frame.cell((x, y)).glyph, frame.cell((x, y)).letters) for x in range(columns)]


class Marks(Component):
    """Four letters, each written another way."""

    def __init__(self, marks):
        self.marks = marks

    def measure(self, context, limits):
        return len(self.marks), 1

    def paint(self, context, assigned):
        for x, marks in enumerate(self.marks):
            context.letters(marks)
            context.glyph((x, 0), "abcd"[x], 1, INK)


class LettersTests(unittest.TestCase):
    def test_the_marks_are_a_set(self):
        self.assertEqual(int(B | I | U | S), lib.ARGAND_LETTERS_ALL)
        self.assertEqual((B | U) & ~U, B)
        self.assertFalse(PLAIN)

    def test_a_component_writes_them_and_a_cell_reads_them(self):
        with Tree() as tree:
            tree.mount(Marks([B, PLAIN, I | S, B | I | U | S]))
            publish(tree, 6, 1)
            self.assertEqual(row(tree.frame, 0, 4), [("a", B), ("b", PLAIN), ("c", I | S), ("d", B | I | U | S)])
            self.assertEqual(tree.frame.cell((5, 0)).letters, PLAIN)

    def test_a_label_a_heading_and_markdown(self):
        with Tree() as tree:
            root = tree.mount_box(kind=lib.ARGAND_BOX_LAYOUT_COLUMN)
            label = tree.mount_label("水 up", parent=root, letters=B | U)
            table = TableOptions(columns=[TableColumn("Name"), TableColumn("Age")], rows=[["ant", "3"]], header_letters=B)
            tree.mount_table(table, parent=root)
            tree.mount_markdown(MarkdownOptions("**so** *it* ~~is~~"), parent=root)
            tree.mount_markdown(MarkdownOptions("**so**", plain=True), parent=root)
            publish(tree, 24, 6)
            frame = tree.frame
            # Both halves of a wide glyph have the marks.
            self.assertEqual([frame.cell((x, 0)).letters for x in (0, 1, 3)], [B | U] * 3)
            text = ["".join(glyph or " " for glyph, _ in row(frame, y, 24)) for y in range(6)]
            heading, body = (next(y for y, line in enumerate(text) if word in line) for word in ("Name", "ant"))
            self.assertEqual(frame.cell((text[heading].index("Name"), heading)).letters, B)
            self.assertEqual(frame.cell((text[body].index("ant"), body)).letters, PLAIN)
            strong = [y for y, line in enumerate(text) if "so" in line]
            self.assertEqual([frame.cell((text[y].index("so"), y)).letters for y in strong], [B, PLAIN])
            self.assertEqual([frame.cell((text[strong[0]].index(word), strong[0])).letters for word in ("it", "is")], [I, S])
            tree.set_label(label, "水 up")
            publish(tree, 24, 6)
            self.assertEqual(tree.frame.cell((0, 0)).letters, PLAIN)

    def test_a_frame_a_surface_and_a_text(self):
        with OffscreenFrame(8, 3) as frame:
            frame.letters(U)
            frame.set_glyph((0, 0), "a", 1, INK)
            view = Surface.root(frame)
            view.letters(I)
            paint(view, (0, 1), "bc", TextEffect(), letters=B)
            view.letters(PLAIN)
            paint(view, (0, 2), "d", TextEffect())
            self.assertEqual([frame.cell(at).letters for at in ((0, 0), (0, 1), (1, 1), (0, 2))], [U, I | B, I | B, PLAIN])
            with self.assertRaises(NativeError) as refused:
                paint(view, (0, 2), "e", TextEffect(), letters=16)
            self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)

    def test_a_mark_that_is_none_is_refused_and_changes_nothing(self):
        with OffscreenFrame(4, 1) as frame, Tree() as tree:
            frame.letters(S)
            for unknown in (16, int(B) | 256, 2**32 - 1):
                for refuse in (frame.letters, Surface.root(frame).letters, lambda marks: tree.mount_label("x", letters=marks)):
                    with self.assertRaises(NativeError) as refused:
                        refuse(unknown)
                    self.assertEqual(refused.exception.code, lib.ARGAND_RESULT_INVALID_ARGUMENT)
            frame.set_glyph((0, 0), "a", 1, INK)
            self.assertEqual(frame.cell((0, 0)).letters, S)
            with self.assertRaises(NativeError):
                tree.mount_table(TableOptions(columns=[TableColumn("Name")], header_letters=16))


if __name__ == "__main__":
    unittest.main()
