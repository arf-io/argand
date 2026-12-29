import unittest
from dataclasses import replace

from argand import Input, NativeError, Tree
from argand.raw import lib
from argand.terminal import Terminal, TerminalColorScheme, TerminalLine, TerminalRange, TerminalView

RED = (200, 0, 0, 255)


class TerminalTests(unittest.TestCase):
    def test_without_a_tree(self):
        with Terminal(10, 2, colors=TerminalColorScheme(palette=((0, 0, 0), RED))) as terminal:
            # A character cut in two, in a color of the palette.
            terminal.write(b"\x1b]2;kettle\a\x1b[31m\xc3")
            terminal.write(b"\xa9\x1b[0mtea\a\x1b[6n")
            info = terminal.info()
            self.assertEqual((info.title, info.bells, info.cursor, info.cursor_visible, info.size), ("kettle", 1, (4, 0), True, (10, 2)))
            cell = terminal.cell(info.top, 0)
            self.assertEqual((cell.glyph, cell.foreground, cell.columns), ("\u00e9", RED, 1))
            line = terminal.line(info.top)
            self.assertEqual(line, TerminalLine(line.revision, 4, False))
            # Its answer waits, and what is typed after it.
            self.assertTrue(terminal.event(Input.key(lib.ARGAND_KEY_UP)))
            self.assertEqual(terminal.output, b"\x1b[1;5R\x1b[A")
            terminal.sent(6)
            self.assertEqual(terminal.output, b"\x1b[A")
            self.assertFalse(terminal.focus(True))
            terminal.write("\x1b[?1004h")
            self.assertTrue(terminal.focus(False))
            self.assertEqual(terminal.output, b"\x1b[A\x1b[O")
            terminal.resize(3, 2)
            info = terminal.info()
            self.assertEqual(terminal.text(TerminalRange(info.first, 0, info.top + 1, 3)), "\u00e9tea")
            self.assertEqual(terminal.text(TerminalRange(info.first, 0, info.first, 0)), "")
            terminal.set_colors(TerminalColorScheme((1, 2, 3)))
            terminal.reset()
            info = terminal.info()
            self.assertEqual((info.title, info.cursor), ("", (0, 0)))
            terminal.write("a")
            self.assertEqual(terminal.cell(info.top, 0).foreground, (1, 2, 3, 255))

    def test_what_is_refused(self):
        with self.assertRaises(NativeError):
            Terminal(5000, 1)
        with Terminal(4, 2, scrollback=0) as terminal:
            terminal.write("1\r\n2\r\n3")
            info = terminal.info()
            self.assertEqual((info.first, info.top), (1, 1))
            for refused in (lambda: terminal.cell(info.top, 4), lambda: terminal.line(0), lambda: terminal.sent(1),
                            lambda: terminal.resize(3, 0)):
                with self.assertRaises(NativeError):
                    refused()
            with self.assertRaises(TypeError):
                terminal.event("a")
        terminal.close()
        with self.assertRaises(ReferenceError):
            terminal.write("x")

    def test_in_a_tree(self):
        with Terminal(colors=TerminalColorScheme(background=(0, 0, 0))) as terminal, Tree() as tree:
            view = TerminalView(terminal)
            node = tree.mount_terminal(view)
            tree.publish(12, 3)
            self.assertEqual(terminal.info().size, (12, 3))
            first = terminal.info().top
            terminal.write("1\r\n2\r\n3\r\nfour words")
            self.assertEqual((terminal.info().first, terminal.info().top), (first, first + 1))
            tree.publish(12, 3)
            self.assertEqual(tree.frame.cell((0, 2)).glyph, "f")
            tree.set_focus(node)
            tree.dispatch(0, Input.key(lib.ARGAND_KEY_ENTER))
            event = tree.peek_terminal_event()
            self.assertEqual((event.kind, event.count), (lib.ARGAND_TERMINAL_VIEW_OUTPUT, 1))
            self.assertIsNone(tree.peek_lanes_event())
            tree.pop_intent()
            tree.dispatch(0, Input.key(lib.ARGAND_KEY_PAGE_UP, modifiers=lib.ARGAND_MOD_SHIFT))
            event = tree.peek_terminal_event()
            self.assertEqual((event.kind, event.line), (lib.ARGAND_TERMINAL_VIEW_SCROLLED, first))
            tree.pop_intent()
            self.assertIsNone(tree.peek_terminal_event())
            tree.scroll_terminal(node)
            chosen = TerminalRange(first + 3, 0, first + 3, 4)
            tree.select_terminal(node, chosen)
            shown = tree.terminal_shown(node)
            self.assertEqual((shown.size, shown.line, shown.follows, shown.selection), ((12, 3), first + 1, True, chosen))
            tree.configure_terminal(node, replace(view, fixed=True, selected=(RED, (1, 2, 3))))
            self.assertEqual(tree.terminal_shown(node), shown)
            with self.assertRaises(NativeError):
                tree.select_terminal(node, TerminalRange(90, 0, 90, 1))
            tree.select_terminal(node)
            self.assertIsNone(tree.terminal_shown(node).selection)
            terminal.close()
            tree.publish(12, 3)
            with self.assertRaises(ReferenceError):
                tree.configure_terminal(node, view)
            with self.assertRaises(TypeError):
                tree.configure_terminal(node, replace(view, terminal=None))
