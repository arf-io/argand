#!/usr/bin/env python3
"""record.py takes pictures for other people: the program it runs is told so, and shows nothing of this machine."""
import os
import stat
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
PROGRAM = '''#!{python}
import os, sys
open({said!r}, 'w').write(os.environ.get('ARGAND_KIT_ANONYMOUS', 'not told') + ' ' + os.environ.get('KEPT', 'lost'))
sys.exit('enough')
'''


class Record(unittest.TestCase):
    def test_the_program_is_told_to_stay_anonymous(self):
        with tempfile.TemporaryDirectory() as top:
            said, program, steps = (os.path.join(top, name) for name in ('said', 'program', 'steps.txt'))
            os.mkdir(os.path.join(top, 'PIL'))       # the test makes no picture, so it needs no Pillow
            open(os.path.join(top, 'PIL', '__init__.py'), 'w').close()
            open(os.path.join(top, 'PIL', 'Image.py'), 'w').close()
            with open(program, 'w') as file:
                file.write(PROGRAM.format(python=sys.executable, said=said))
            os.chmod(program, stat.S_IRWXU)
            with open(steps, 'w') as file:
                file.write('wait 250\n')
            environment = {k: v for k, v in os.environ.items() if k != 'ARGAND_KIT_ANONYMOUS'}
            ran = subprocess.run([sys.executable, '-B', os.path.join(HERE, 'record.py'), program, '80x24', steps, os.path.join(top, 'out.webp')],
                                 env={**environment, 'PYTHONPATH': top, 'KEPT': 'kept'}, capture_output=True, text=True, timeout=60)
            self.assertIn('the program exited 1: enough', ran.stderr)
            with open(said) as file:
                self.assertEqual(file.read(), '1 kept')


if __name__ == '__main__':
    unittest.main()
