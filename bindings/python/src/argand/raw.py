"""The CFFI declarations selected from the installed Argand SDK."""

from ._native import ffi, lib

# Floating macros of the headers (such as ARGAND_DATA_NUMBER_LIMIT) cannot be
# CFFI constants, so the build exposes each as a const variable.
_PREFIX = "argand_const_"
_FLOATS = {name[len(_PREFIX):]: getattr(lib, name) for name in dir(lib) if name.startswith(_PREFIX)}
globals().update(_FLOATS)

__all__ = ["ffi", "lib", *_FLOATS]
