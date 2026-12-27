"""The graphics processor, without a window: it draws a scene's shaders and 3D models, and the SDK shows what it drew in
characters, in a terminal as in a window. The wheel has it when it was built with the component `gpu`.

    from argand.gpu import Gpu

    try:
        scene.set_shader_painter(Gpu())
    except NativeError:
        pass    # none here: a shader shows what its element names beside it, a model is drawn by the processor

It is OpenGL ES 3, or on macOS the OpenGL 4.1 that the system has, found while the program runs. One thread uses it.
"""

from ._base import NativeError, check, ensure_abi
from ._components import available_components
from .raw import ffi, lib


class Gpu:
    """One that is open. A scene that draws with it keeps it open until the scene is closed or draws with another."""

    def __init__(self, *, hardware_only=False):
        """`hardware_only` refuses one that draws with the processor. NativeError with UNSUPPORTED_CAPABILITY where
        there is none to open."""
        ensure_abi()
        if "gpu" not in available_components():
            raise NativeError(lib.ARGAND_RESULT_UNSUPPORTED_CAPABILITY)
        out = ffi.new("ArgandGpu **")
        check(lib.argand_gpu_open(ffi.new("ArgandGpuOptions *", {"hardware_only": hardware_only}), out))
        self._native = ffi.gc(out[0], lib.argand_gpu_close)
        info = ffi.new("ArgandGpuInfo *")
        check(lib.argand_gpu_info(self._native, info))
        self.renderer = ffi.string(info.renderer).decode("utf-8", "replace")
        self.version = ffi.string(info.version).decode("utf-8", "replace")
        self.software = bool(info.software)

    def _painter(self):
        if self._native is None:
            raise ReferenceError("Argand graphics processor is closed")
        return ffi.new("ArgandShaderPainter *", lib.argand_gpu_shader_painter(self._native))

    def close(self):
        """Let go of it. It ends at once, or with the last scene that draws with it."""
        self._native = None

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()
