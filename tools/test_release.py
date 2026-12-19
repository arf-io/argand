#!/usr/bin/env python3
"""Tests of tools/release.py: what a rise of the version changes, and the rises it refuses."""
import importlib.util
import os

spec = importlib.util.spec_from_file_location("release", os.path.join(os.path.dirname(os.path.abspath(__file__)), "release.py"))
release = importlib.util.module_from_spec(spec)
spec.loader.exec_module(release)
failures = 0


def expect(condition, what):
    global failures
    if not condition:
        failures += 1
        print("FAILED:", what)


def refused(old, kind):
    try:
        release.rise(old, kind)
    except SystemExit as stop:
        return str(stop)
    return None


# Before 1.0 a minor version is a line of its own, so find_package moves with it.
expect(release.rise("0.1.0", "patch") == ("0.1.1", None, None), "a patch before 1.0 leaves find_package")
expect(release.rise("0.1.3", "minor") == ("0.2.0", "0.1", "0.2"), "a minor rise before 1.0 moves find_package")
# The rise to 1.0.0: find_package asks for 1.0, and nothing else changes by hand.
expect(release.rise("0.1.0", "major") == ("1.0.0", "0.1", "1.0"), "0.1.0 rises to 1.0.0 and find_package to 1.0")
expect(release.rise("0.4.2", "major") == ("1.0.0", "0.4", "1.0"), "any 0.x rises to 1.0.0")
# From 1.0 a later minor version takes the place of an earlier one: find_package(Argand 1.0) stays.
expect(release.rise("1.0.0", "minor") == ("1.1.0", None, None), "a minor rise from 1.0 leaves find_package")
expect(release.rise("1.4.7", "patch") == ("1.4.8", None, None), "a patch from 1.0 leaves find_package")
# A major rise from 1 changes the Go module path and the ABI: by hand.
expect(refused("1.0.0", "major") and "by hand" in refused("1.0.0", "major"), "1.0.0 does not rise to 2.0.0 here")
expect(refused("2.3.4", "major") is not None, "nor any later major")
expect(refused("0.1.0", "sideways") is not None, "an unknown rise is refused")

# Another thing's version is told from the SDK's by its file and what comes before it; the SDK's version in a
# place that is not listed is still found.
expect(release.other_thing("packs/sky.json", '{"format": "argand.pack.v1", "name": "sky", "version": "'), "a pack's own version")
expect(release.other_thing("tests/consumer/scene_pack.c", '"{\\"format\\": \\"argand.pack.v1\\", \\"version\\": \\"'), "a test pack's, in a C string")
expect(release.other_thing("tools/packs/make_packs.py", 'VERSION = "'), "the packs' version where they are made")
expect(not release.other_thing("packs/sky.json", 'the SDK '), "not just anything in a pack")
expect(not release.other_thing("bindings/new/package.json", '  "version": "'), "nor a version key in a file it does not name")
expect(not release.other_thing("README.md", 'Version '), "nor the README's")

print(f"release tool: {'ok' if not failures else f'{failures} failed'}")
raise SystemExit(1 if failures else 0)
