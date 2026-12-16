"""Which optional native components the wheel links."""

from .raw import lib

OPTIONAL = ("posix_host", "gpu", "graph", "spatial", "simulation")


def available_components():
    mask = int(lib.ARGAND_PYTHON_COMPONENTS_MASK)
    return ("argand", *(name for bit, name in enumerate(OPTIONAL) if mask & (1 << bit)))


def require(*names):
    """Raise ImportError when the wheel omits any of the named components."""
    missing = [name for name in names if name not in available_components()]
    if missing:
        raise ImportError(f"this wheel omits the {', '.join(missing)} component; rebuild with "
                          f"ARGAND_PYTHON_COMPONENTS={','.join(names)}")
