#!/usr/bin/env python3
"""What tab_terminal.py reads off a terminal's colors."""
import contextlib
import io
import sys
import unittest
from unittest import mock

sys.dont_write_bytecode = True
import tab_terminal  # noqa: E402
from tab_terminal import ground_after, moved  # noqa: E402

AMBER = '48;2;255;191;0'


class Ground(unittest.TestCase):
    def test_a_background_is_read(self):
        self.assertEqual(ground_after(AMBER, ''), AMBER)
        self.assertEqual(ground_after('1;38;2;1;2;3;' + AMBER, ''), AMBER)
        self.assertEqual(ground_after('48:2:255:191:0', ''), AMBER)
        self.assertEqual(ground_after('48;5;214', AMBER), '48;5;214')
        self.assertEqual(ground_after('41', AMBER), '41')

    def test_a_letter_color_leaves_it_alone(self):
        """Both were taken for the end of the background, for a part of the letters' color is 49."""
        for codes in ('38;2;68;49;69', '38;2;49;24;42', '38;2;0;0;49', '38;5;49', '58;2;49;49;49', '38;2;48;2;49', '1', '39'):
            self.assertEqual(ground_after(codes, AMBER), AMBER, codes)

    def test_it_ends_where_it_is_told_to(self):
        for codes in ('', '0', '49', '38;2;1;2;3;49', '0;38;2;1;2;3', '1;49'):
            self.assertEqual(ground_after(codes, AMBER), '', codes)
        self.assertEqual(ground_after('0;' + AMBER, '41'), AMBER)


class Red(unittest.TestCase):
    """What is told where the mark is not found: red, but for the one fault that is known, and only where it is seen."""

    WANTED = (4, 0, 5, 2)

    @staticmethod
    def screen(left, wide=5, top=0):
        """Two rows of a mark in a terminal of 20 columns and 4 rows."""
        return {(x, y): AMBER if left <= x < left + wide and top <= y < top + 2 else '' for y in range(4) for x in range(20)}

    def end(self, cells, drops):
        terminal = tab_terminal.Terminal.__new__(tab_terminal.Terminal)
        with mock.patch.object(terminal, 'grounds', return_value=cells), mock.patch.object(terminal, 'drops', return_value=drops) as asked, \
                mock.patch.object(tab_terminal, 'patient', return_value=0), contextlib.redirect_stdout(io.StringIO()) as said, self.assertRaises(SystemExit) as end:
            terminal.until(self.WANTED, 'after 1 presses of Tab')
        return end.exception.code, said.getvalue(), asked.called

    def test_how_far_the_mark_is_off(self):
        for left, off in ((4, 0), (3, 1), (0, 4), (6, 0)):
            self.assertEqual(moved(self.screen(left), self.WANTED), off, left)
        self.assertEqual(moved(self.screen(2, wide=2), self.WANTED), 0, 'too little of it')
        self.assertEqual(moved(self.screen(2, top=2), self.WANTED), 0, 'in other rows')

    def test_no_mark_or_one_elsewhere_is_red_whatever_tmux_does(self):
        for cells in (self.screen(4, wide=0), self.screen(2, wide=2), self.screen(8), self.screen(2, top=2)):
            code, _, asked = self.end(cells, True)
            self.assertIn('FAILED: after 1 presses of Tab', code)
            self.assertFalse(asked)

    def test_a_mark_too_far_to_the_left_is_red_where_tmux_drops_nothing(self):
        self.assertIn('FAILED: after 1 presses of Tab', self.end(self.screen(2), False)[0])

    def test_the_known_fault_says_so(self):
        code, said, _ = self.end(self.screen(2), True)
        self.assertEqual(code, 77)
        self.assertIn('a known fault of Argand', said)
        self.assertIn('2 cells too far to the left', said)


if __name__ == '__main__':
    unittest.main()
