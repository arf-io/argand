#!/usr/bin/env python3
"""tools/name.py: earlier names are put right, and the letters of a picture are nobody's name."""
import base64
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import name  # noqa: E402

# Put together here, so that this file has no earlier name itself.
OLD_TYPE, OLD_CALL, OLD_FULL = 'N' + 't', 'n' + 't_', 'noc' + 'turne'


class Names(unittest.TestCase):
    def test_earlier_names_are_put_right(self):
        for before, after in ((f'{OLD_TYPE}Frame *f={OLD_TYPE}Make(a);', 'ArgandFrame *f=ArgandMake(a);'),
                              (f'{OLD_CALL}frame_create(1);', 'argand_frame_create(1);'), (f'include <{OLD_FULL}/frame.h>', 'include <argand/frame.h>'),
                              (f'see src/{OLD_TYPE}Frame', 'see src/ArgandFrame')):
            self.assertEqual(name.rewritten('notes.txt', before), after)

    def test_what_is_right_stays(self):
        text = 'ArgandFrame *f = argand_frame_create(1); /* CONSTANTS, PaNtS, a+b/c */'
        self.assertEqual(name.rewritten('a.c', text), text)

    def test_a_picture_in_letters_keeps_every_byte(self):
        """After a slash or a plus the letters may be those of an earlier prefix: they are a part of the picture."""
        for start in (f'/{OLD_TYPE}Q', f'+{OLD_TYPE}A', f'/{OLD_FULL}/', f'/{"N" + "k"}Z'):
            letters = base64.b64encode(bytes(range(256)) * 2).decode()[:400] + start + 'A' * (400 - len(start)) + '=='
            for text in (f'{{"base64": "{letters}"}}', f'data:image/png;base64,{letters}', letters):
                self.assertEqual(name.rewritten('scene.json', text), text)

    def test_names_beside_a_picture_are_still_seen(self):
        letters = f'/{OLD_TYPE}Q' + 'A' * 397
        self.assertEqual(name.rewritten('scene.json', f'{OLD_TYPE}Frame "{letters}" {OLD_CALL}tree'), f'ArgandFrame "{letters}" argand_tree')

    def test_a_long_line_of_names_is_no_picture(self):
        many = ' '.join([f'{OLD_TYPE}Frame'] * 60)
        self.assertEqual(name.rewritten('a.txt', many), ' '.join(['ArgandFrame'] * 60))


if __name__ == '__main__':
    unittest.main()
