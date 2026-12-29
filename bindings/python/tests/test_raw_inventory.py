"""Every public name of the installed headers is reachable through `argand.raw`.

Set ARGAND_SDK_PREFIX to the SDK prefix the wheel was built against (the build's own variable); the test reads the
installed headers of the components the wheel links and checks each function, type, enumerator and macro constant.
"""

import os
import re
import unittest
from pathlib import Path

from argand import available_components
from argand import raw
from argand.raw import ffi, lib

HEADERS = {"gpu.h": "gpu", "posix_host.h": "posix_host", "web_host.h": "web_host", "gtk_host.h": "gtk_host", "windows_host.h": "windows_host", "graph.h": "graph",
           "scene_graph.h": "graph", "spatial.h": "spatial", "spatial_mesh.h": "spatial",
           "spatial_surface.h": "spatial", "model_view.h": "spatial", "pins.h": "spatial", "camera_rig.h": "spatial",
           "backdrop.h": "spatial", "layer_raster.h": "spatial", "spatial_ribbon.h": "spatial",
           "graph_spatial.h": "spatial", "layer_view.h": "spatial", "scene_spatial.h": "spatial",
           "window_background_warp.h": "spatial", "weather.h": "spatial", "sky.h": "spatial",
           "stage_background.h": "spatial",
           "simulation.h": "simulation", "simulation_view.h": "simulation", "scene_simulation.h": "simulation"}
COMMENT = re.compile(r"/\*.*?\*/|//[^\n]*", re.S)
FUNCTION = re.compile(r"\b(argand_[a-z0-9_]+)\s*\(")
TYPE = re.compile(r"\b(Argand[A-Za-z0-9]+)\b")
CONSTANT = re.compile(r"\b(ARGAND_[A-Z0-9_]+)\b")
GUARD = re.compile(r"ARGAND_[A-Z0-9_]+_H$")


@unittest.skipUnless(os.environ.get("ARGAND_SDK_PREFIX"), "set ARGAND_SDK_PREFIX to the install the wheel used")
class RawInventoryTests(unittest.TestCase):
    def names(self):
        include = Path(os.environ["ARGAND_SDK_PREFIX"]) / "include" / "argand"
        linked = set(available_components())
        functions, types, constants = set(), set(), set()
        for header in sorted(include.glob("*.h")):
            component = HEADERS.get(header.name)
            if component is not None and component not in linked:
                continue
            text = COMMENT.sub("", header.read_text(encoding="utf-8"))
            text = re.sub(r"^\s*#\s*include[^\n]*\n", "", text, flags=re.M)
            functions.update(FUNCTION.findall(text))
            types.update(TYPE.findall(text))
            constants.update(name for name in CONSTANT.findall(text) if not GUARD.match(name))
        return functions, types, constants

    def test_functions_types_and_constants_are_reachable(self):
        functions, types, constants = self.names()
        self.assertGreater(len(functions), 500)
        missing_functions = sorted(name for name in functions if not hasattr(lib, name))
        missing_types = []
        for name in types:
            try:
                ffi.typeof(name)
            except (ffi.error, TypeError, ValueError):
                missing_types.append(name)
        missing_constants = sorted(name for name in constants if not hasattr(lib, name) and not hasattr(raw, name))
        self.assertEqual(missing_functions, [])
        self.assertEqual(sorted(missing_types), [])
        self.assertEqual(missing_constants, [])
        print(f"raw inventory: {len(functions)} functions, {len(types)} types, {len(constants)} constants")
