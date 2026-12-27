import unittest
from dataclasses import replace

from argand import Input, NativeError, Tree
from argand.diff import (Diff, DiffKind, DiffLayout, DiffSectionKind, DiffState, DiffStyle, DiffViewOptions)
from argand.raw import lib
from argand.rows import RowSource

BEFORE = "".join(f"line {n}\n" for n in range(1, 21))
AFTER = BEFORE.replace("line 3\n", "line 3 n\u00f6w\n")
PATCH = "--- a/x.txt\n+++ b/x.txt\n@@ -1,2 +1,2 @@ top\n-one\n+two\n same\n"


class DiffTests(unittest.TestCase):
    def test_two_texts(self):
        with Diff(BEFORE, AFTER) as diff:
            self.assertEqual((diff.info.removed, diff.info.added, diff.info.files), (1, 1, 0))
            changed = [line for line in diff.lines() if line.kind != DiffKind.SAME]
            self.assertEqual([line.text for line in changed], ["line 3", "line 3 n\u00f6w"])
            self.assertEqual((changed[0].before, changed[0].after, changed[1].after), (3, 0, 3))
            self.assertEqual(diff.lines(changed[0].other, 1), (changed[1],))
            self.assertIn("n\u00f6w", "".join(changed[1].text[start:stop] for start, stop in changed[1].marks))
            self.assertEqual([part.kind for part in diff.sections()], [DiffSectionKind.CHANGED, DiffSectionKind.UNCHANGED])
            self.assertEqual(diff.apply(BEFORE).decode(), AFTER)
            with self.assertRaises(NativeError):
                diff.apply("something else\n")
            with self.assertRaises(NativeError):
                diff.lines(999, 1)
        with self.assertRaises(ReferenceError):
            diff.info
        with Diff(b"\xff\n", b"\xfe\n") as diff:
            self.assertEqual(diff.apply(b"\xff\n"), b"\xfe\n")
            self.assertEqual(diff.lines(0, 1)[0].text.encode("utf-8", "surrogateescape"), b"\xff")
        with Diff("", "") as diff:
            self.assertEqual((diff.lines(), diff.sections(), diff.apply("")), ((), (), b""))

    def test_a_patch(self):
        with Diff.of_patch(PATCH) as diff:
            self.assertEqual([part.title for part in diff.sections()], ["x.txt", "top"])
            self.assertEqual(diff.apply("one\nsame\n"), b"two\nsame\n")
        with self.assertRaises(NativeError):
            Diff.of_patch("no patch")

    def test_the_view(self):
        options = DiffViewOptions(BEFORE, AFTER, style=DiffStyle(added=((255, 255, 255), (1, 2, 3))))
        with Tree() as tree:
            node = tree.mount_diff(options)
            tree.publish(40, 12)
            shown = tree.diff(node)
            self.assertEqual((shown.side_by_side, shown.state, shown.info.added), (False, DiffState(), 1))
            self.assertEqual(tree.frame.cell((39, 3)).background, (1, 2, 3, 255))
            folded = len(tree.diff_sections(node)) - 1
            self.assertTrue(tree.diff_folded(node, folded))
            tree.fold_diff(node, folded, False)
            self.assertEqual((tree.diff_folded(node, folded), tree.diff(node).rows > shown.rows), (False, True))
            tree.fold_diff(node)
            self.assertTrue(tree.diff_folded(node, folded))
            tree.publish(40, 12)
            tree.set_focus(node)
            tree.dispatch(0, Input.key(lib.ARGAND_KEY_DOWN))
            event = tree.peek_diff_event()
            self.assertEqual((event.kind, event.section), (lib.ARGAND_DIFF_SELECTED, 0))
            self.assertIsNone(tree.peek_table_event())
            line = next(i for i, line in enumerate(tree.diff_lines(node)) if line.kind == DiffKind.ADDED)
            tree.set_diff(node, DiffState(line=line))
            self.assertEqual((tree.diff(node).state.line, tree.diff(node).state.section), (line, 0))
            tree.configure_diff(node, replace(options, layout=DiffLayout.SIDE_BY_SIDE))
            tree.publish(80, 12)
            self.assertEqual((tree.diff(node).side_by_side, tree.diff(node).state.line), (True, line))
            before = tree.diff(node)
            for refused in (lambda: tree.configure_diff(node, DiffViewOptions(patch="no patch")),
                            lambda: tree.configure_diff(node, replace(options, patch=PATCH)),
                            lambda: tree.set_diff(node, DiffState(line=9999)), lambda: tree.fold_diff(node, 99)):
                with self.assertRaises(NativeError):
                    refused()
            self.assertEqual(tree.diff(node), before)

    def test_texts_out_of_rows(self):
        with RowSource(1) as rows, Tree() as tree:
            rows.write(0, (("one",), ("two",)))
            node = tree.mount_diff(DiffViewOptions("one\ntwo\n", rows))
            tree.publish(40, 5)
            self.assertEqual(tree.diff(node).info.added, 0)
            rows.write(1, (("three",),))
            tree.tick(1)
            tree.publish(40, 5)
            self.assertEqual((tree.diff(node).info.removed, tree.diff(node).info.added), (1, 1))


if __name__ == "__main__":
    unittest.main()
