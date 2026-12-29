"""Python integration for the Argand C component SDK.

The package root holds text, the tree, custom components, input and animation. Typed wrappers for the rest are
submodules, imported on use: `skin`, `controls`, `paint`, `shade`, `mix`, `plot`, `canvas`, `surface`, `blend`,
`color`, `gradient`, `glass`, `palettes`, `color_picker`, `clipboard`, `focus`, `picture`, `numeric`, `assets`, `material`, `text_effect`, `window`, `status`, `prompt`,
`editor`, `scene`,
`strict_json`, `cell_layer`, `table`, `rows`, `lanes`, `diff`, `terminal`, `reading`, `deposit`, `particle`, `twinkle`, and, when the wheel links the optional components, `spatial`,
`camera`, `backdrop`, `graph3d` and `simulation_view`. `argand.raw` exposes every native declaration."""

from ._base import NativeError
from ._components import available_components
from .animation import AnimationPhase, AnimationSample, Easing, Repeat, sample_tween
from ._bridge import CallbackFailure, CallError
from .component import Component, Constraints, Event, Layout, Measure, Paint, Update
from .input import DispatchError, Input
from .raw import ffi, lib
from .text import Cluster, Text
from .tree import Cell, Dispatch, Frame, Geometry, Intent, Letters, LinkRun, Node, Tree


def abi_version():
    return int(lib.argand_abi_version())


def unicode_version():
    return ffi.string(lib.argand_unicode_version()).decode("ascii")


__all__ = ["AnimationPhase", "AnimationSample", "CallbackFailure", "CallError", "Cell", "Cluster", "Component",
           "Constraints", "Dispatch", "DispatchError", "Easing", "Event", "Frame", "Geometry", "Input", "Intent",
           "Layout", "Letters", "LinkRun", "Measure", "NativeError", "Node", "Paint", "Repeat", "Text", "Tree", "Update",
           "abi_version", "available_components", "sample_tween", "unicode_version"]
