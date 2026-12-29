#!/usr/bin/env python3
"""check_junit.py on junit files written here, in ctest's own form."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOL = Path(__file__).with_name('check_junit.py')


def junit(cases):
    body = ''.join(f'<testcase name="{n}" classname="{n}" status="{s}">{inner}</testcase>' for n, s, inner in cases)
    return f'<?xml version="1.0"?><testsuite name="(empty)">{body}</testsuite>'


class Junit(unittest.TestCase):
    def run_tool(self, cases, *args):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory, 'results.xml')
            path.write_text(junit(cases))
            return subprocess.run([sys.executable, '-I', str(TOOL), *args, str(path)], capture_output=True, text=True)

    def test_passing_run_passes(self):
        self.assertEqual(self.run_tool([('a', 'run', ''), ('b', 'run', '')]).returncode, 0)

    def test_a_skip_fails_and_is_named(self):
        done = self.run_tool([('a', 'run', ''), ('studio_export_go', 'run', '<skipped message="Skipped"/>')])
        self.assertEqual(done.returncode, 1)
        self.assertIn('studio_export_go', done.stdout)

    def test_not_run_status_is_a_skip(self):
        self.assertEqual(self.run_tool([('a', 'notrun', '')]).returncode, 1)

    def test_a_named_skip_is_allowed_only_by_name(self):
        cases = [('a', 'run', '<skipped/>'), ('b', 'run', '<skipped/>')]
        self.assertEqual(self.run_tool(cases, '--allow', 'a', '--allow', 'b').returncode, 0)
        done = self.run_tool(cases, '--allow', 'a')
        self.assertEqual(done.returncode, 1)
        self.assertIn('b (', done.stdout)
        self.assertNotIn('a (', done.stdout)

    def test_failure_fails_even_when_allowed(self):
        self.assertEqual(self.run_tool([('a', 'fail', '<failure/>')], '--allow', 'a').returncode, 1)

    def test_status_fail_without_a_failure_element_fails(self):
        done = self.run_tool([('a', 'fail', '')])
        self.assertEqual(done.returncode, 1)
        self.assertIn('failed', done.stdout)

    def test_annotate_names_what_failed_and_its_last_words(self):
        cases = [('good', 'run', '<system-out>fine</system-out>'), ('skips', 'notrun', '<skipped/>'),
                 ('bad', 'fail', '<failure/><system-out>' + 'x' * 5000 + 'line 1\n50% off</system-out>'), ('silent', 'fail', '')]
        done = self.run_tool(cases, '--annotate', 'never/written.xml')
        self.assertEqual(done.returncode, 0, done.stderr)
        bad, silent = done.stdout.splitlines()
        self.assertTrue(bad.startswith('::error title=bad::x') and bad.endswith('line 1%0A50%25 off'), bad[-60:])
        self.assertLess(len(bad), 3100)
        self.assertEqual(silent, '::error title=silent::it printed nothing')

    def test_a_file_with_no_test_cases_fails(self):
        done = self.run_tool([])
        self.assertEqual(done.returncode, 1)
        self.assertIn('no test cases', done.stdout)

    def test_a_required_test_must_have_run(self):
        self.assertEqual(self.run_tool([('a', 'run', '')], '--require', 'a').returncode, 0)
        done = self.run_tool([('a', 'run', '')], '--require', 'b')
        self.assertEqual(done.returncode, 1)
        self.assertIn('b: required', done.stdout)
        self.assertEqual(self.run_tool([('b', 'run', '<skipped/>')], '--allow', 'b', '--require', 'b').returncode, 1)


if __name__ == '__main__':
    unittest.main()
