#!/usr/bin/env python3
"""Tests of what an SDK archive carries beside the library: gathered from this copy, without a build.
Run: python3 tools/test_package_release.py"""
import json
import pathlib
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import package_release  # noqa: E402


class Material(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.prefix = pathlib.Path(folder.name)

    def test_every_component_has_its_page_and_every_link_an_end(self):
        """It stopped at "Missing contract for component sortable-table" (27 December 2026): the pages were a list by hand."""
        package_release.install_consumer_material(ROOT, self.prefix)
        for component in json.loads((ROOT / "docs/component-contracts.json").read_text(encoding="utf-8"))["components"]:
            page = component["contract"].partition("#")[0]
            self.assertTrue((self.prefix / "share/argand" / page).is_file(), component["id"])

    def test_a_page_that_is_missing_is_refused(self):
        package_release.install_consumer_material(ROOT, self.prefix)
        (self.prefix / "share/argand/docs/areas/tables.md").unlink()
        with self.assertRaisesRegex(ValueError, "Missing contract for component"):
            package_release.check_component_contract_links(self.prefix / "share/argand")


if __name__ == "__main__":
    unittest.main()
