"""Code in color and Markdown that arrives, after tests/consumer/code.c and markdown.c."""

import unittest

from argand import NativeError, Tree
from argand.markdown import CodeLanguage, CodeOptions, CodeStyle, MarkdownOptions, MarkdownStyle, MarkdownView
from support import publish


def ink(letter):
    return ord(letter), 0, 0, 255


def rows(tree, columns, height):
    """The rows of a frame without the spaces behind them, and for each cell its foreground's red as a letter."""
    frame = publish(tree, columns, height)
    cells = [[frame.cell((x, y)) for x in range(columns)] for y in range(height)]
    seen = "/".join("".join(cell.glyph or " " for cell in row).rstrip() for row in cells)
    inks = "/".join("".join(chr(cell.foreground[0]) if (cell.glyph or " ") != " " else " " for cell in row).rstrip() for row in cells)
    return seen.rstrip("/"), inks.rstrip("/")


class Markdown(unittest.TestCase):
    def test_code_in_color(self):
        style = CodeStyle(*map(ink, ".cktns0af"), numbers=ink("N"))
        with Tree() as tree:
            text = "int a; // b\n\tf(7)"
            node = tree.mount_code(CodeOptions(text, "C", style=style, numbers=True, first_number=9, tab_stop=2))
            self.assertEqual(rows(tree, 20, 3), (" 9  int a; // b/10    f(7)", " N  ttt .. cc c/NN    f.0."))
            tree.configure_code(node, CodeOptions(text, "pond", [CodeLanguage("pond", keywords="a")], style))
            self.assertEqual(rows(tree, 20, 1)[1], "... k. .. .")
            with self.assertRaises(NativeError):
                tree.configure_code(node, CodeOptions(text, "klingon"))

    def test_markdown_arrives(self):
        style = MarkdownStyle(text=ink("."), marks=ink("m"), headings=[ink("1")], strong=ink("S"), emphasis=ink("E"), link=ink("L"), code=ink("C"))
        with Tree() as tree:
            node = tree.mount_markdown(MarkdownOptions("# A\n- *b* **c", open=True, style=style, ascii=True))
            self.assertEqual(rows(tree, 12, 6), ("A/============//- b c", "1/mmmmmmmmmmmm//m E S"))
            # The two bytes of one letter come one after the other.
            tree.append_markdown(node, b"\xc3", open=True)
            tree.append_markdown(node, b"\xa9** [d](e)")
            self.assertEqual(rows(tree, 12, 6), ("A/============//- b c\u00e9 d", "1/mmmmmmmmmmmm//m E SS L"))
            self.assertEqual(tree.markdown(node), MarkdownView(24, 2, False))
            with self.assertRaises(NativeError):
                tree.append_markdown(node, b"\xff", open=True)
            tree.set_markdown(node, "`x`")
            self.assertEqual(rows(tree, 12, 2), ("x", "C"))
            tree.configure_markdown(node, MarkdownOptions("a|b\n-|-\n", style=style, ascii=True))
            self.assertEqual(rows(tree, 12, 3)[0], "a | b/--+--")
            with self.assertRaises(ValueError):
                tree.configure_markdown(node, MarkdownOptions("x", style=MarkdownStyle(headings=[ink("1")] * 7)))


if __name__ == "__main__":
    unittest.main()
