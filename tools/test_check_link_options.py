#!/usr/bin/env python3
"""check_link_options.py: reading the options an SDK install publishes, and
judging what a binding's link flags carry. The programs it drives (go run,
cmake) are exercised by Argand Stage export tests against a sanitized install."""
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_link_options as tool

TARGETS = '''add_library(Argand::argand STATIC IMPORTED)
set_target_properties(Argand::argand PROPERTIES
  INTERFACE_COMPILE_OPTIONS "%s"
  INTERFACE_LINK_OPTIONS "%s"
)
'''


def install(compile_options, link_options):
    directory = tempfile.TemporaryDirectory()
    target = Path(directory.name, 'lib', 'cmake', 'Argand')
    target.mkdir(parents=True)
    (target / 'ArgandTargets.cmake').write_text(TARGETS % (compile_options, link_options))
    return directory


class LinkOptions(unittest.TestCase):
    def test_a_sanitized_install_publishes_its_option(self):
        with install('-fsanitize=address,undefined;-fno-omit-frame-pointer', '-fsanitize=address,undefined') as prefix:
            self.assertEqual(tool.published(prefix), ['-fsanitize=address,undefined'])

    def test_a_plain_install_publishes_none(self):
        with tempfile.TemporaryDirectory() as prefix:
            self.assertEqual(tool.published(prefix), [])

    def test_passing_case_a_binding_that_carries_them(self):
        self.assertEqual(tool.lacking(['-fsanitize=address,undefined'], ['x.a', '-lm', '-fsanitize=address,undefined']), [])

    def test_failing_case_a_binding_that_drops_them(self):
        self.assertEqual(tool.lacking(['-fsanitize=address,undefined'], ['x.a', '-lm']), ['-fsanitize=address,undefined'])

    def test_no_options_is_carried_trivially(self):
        self.assertEqual(tool.lacking([], ['x.a']), [])


if __name__ == '__main__':
    unittest.main()
