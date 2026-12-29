#!/usr/bin/env python3
"""readme_lines.py on tables written here: what it refuses, what it runs, and that it passes over nothing in silence."""
import contextlib
import io
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import readme_lines

HEAD = '# A\n\n## One program in five languages\n\nWords.\n\n| Language | Program | Run it |\n|---|---|---|\n'
GOOD = {'C': 'echo "Signal level"; cat', 'Rust': 'echo built; echo "Signal level"; cat', 'Go': 'echo "Signal level"; cat', 'Python': 'echo "Signal level"; cat', 'TypeScript': 'echo "Signal level"; cat'}


class Lines(unittest.TestCase):
    def setUp(self):
        self.top = tempfile.TemporaryDirectory()
        self.addCleanup(self.top.cleanup)
        self.before = dict(readme_lines.NEEDS)
        self.addCleanup(lambda: readme_lines.NEEDS.update(self.before))
        readme_lines.NEEDS.update({name: () for name in readme_lines.NEEDS})        # what this machine has does not count here

    def table(self, lines, head=HEAD, more=''):
        os.makedirs(os.path.join(self.top.name, 'signal'), exist_ok=True)
        for name in lines:
            open(os.path.join(self.top.name, 'signal', f'{name}.x'), 'w').close()
        with open(os.path.join(self.top.name, 'README.md'), 'w') as file:
            file.write(head + ''.join(f'| {name} | [signal/{name}.x](signal/{name}.x) | `{line}` |\n' for name, line in lines.items()) + more + '\n## Next\n\n| X | [y](y) | `z` |\n')

    def run_lines(self, *wanted, everything=False):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            failed = readme_lines.run(self.top.name, list(wanted), everything)
        return failed, out.getvalue()

    def test_a_good_table(self):
        self.table({name: line + f' # {name}.x' for name, line in GOOD.items()})
        self.assertEqual(readme_lines.check(self.top.name), [])
        failed, out = self.run_lines()
        self.assertEqual(failed, 0, out)
        self.assertIn('5 of 5 languages print the same frames: C, Rust, Go, Python, TypeScript', out)

    def test_what_is_wrong_with_a_table(self):
        good = {name: f'run {name}.x' for name in GOOD}
        for change, words in (({'Go': None}, 'Go has no row'), ({'Zig': 'run Zig.x'}, 'Zig is not one of the five'), ({'C': 'run it'}, 'does not run signal/C.x'), ({'C': 'run C.x /path/to/install'}, 'a place to fill in')):
            self.table({name: line for name, line in {**good, **change}.items() if line})
            self.assertTrue(any(words in wrong for wrong in readme_lines.check(self.top.name)), (words, readme_lines.check(self.top.name)))
        self.table(good)
        os.unlink(os.path.join(self.top.name, 'signal', 'Rust.x'))
        self.assertEqual(readme_lines.check(self.top.name), ['Rust: signal/Rust.x is not there'])
        self.table(good, head='# A\n')
        self.assertIn('has no part', readme_lines.check(self.top.name)[0])
        # Words beside the line are what nobody types: this is how the table went wrong.
        self.table(good, more='| C | [signal/C.x](signal/C.x) | `run C.x`, in `bindings` |\n')
        self.assertIn('nothing beside it', readme_lines.check(self.top.name)[0])

    def test_lines_that_fail(self):
        for line, words in (('echo no such thing >&2; exit 3', 'FAILED with 3'), ('true', 'Go printed no frame'), ('echo "Signal level"; cat; echo more', 'Go does not print what C prints')):
            self.table({**GOOD, 'Go': line})
            failed, out = self.run_lines()
            self.assertEqual(failed, 1, out)
            self.assertIn(words, out)
            self.assertNotIn('print the same frames', out)
        self.assertEqual(self.run_lines('Perl')[0], 1)

    def test_a_language_that_is_not_installed_is_named(self):
        self.table(GOOD)
        readme_lines.NEEDS['Rust'] = ('no-such-tool',)
        failed, out = self.run_lines()
        self.assertEqual(failed, 0)
        self.assertIn('Rust: LEFT OUT, no-such-tool is not installed', out)
        self.assertIn('4 of 5 languages', out)
        self.assertEqual(self.run_lines(everything=True)[0], 1)


if __name__ == '__main__':
    unittest.main()
