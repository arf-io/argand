"""The keys that are down."""

from dataclasses import dataclass

from .raw import ffi


def _code(key):
    return ord(key) if isinstance(key, str) else key


@dataclass(frozen=True)
class HeldKey:
    """A key that is down. `place` is where it is: the key that is there on a US keyboard, in lower case; 0 when the host
    does not know."""

    key: int
    place: int
    since: int


class KeysDown(tuple):
    """The keys that are down (`HeldKey`), the oldest first."""

    __slots__ = ()

    def has(self, key):
        """Whether a key is down, by what it types."""
        return any(held.key == _code(key) for held in self)

    def has_place(self, place):
        """Whether a key is down, by where it is. A key whose place nobody said is where it types."""
        return any((held.place or held.key) == _code(place) for held in self)


@dataclass(frozen=True)
class KeyHold:
    """For a host that has no releases: a key counts as let go when its repeats stop. A keyboard repeats only the key that
    was pressed last. `first_us` is how long the first repeat may take (0: 700 ms), `next_us` how long each one after it
    (0: 150 ms)."""

    repeats: bool = False
    first_us: int = 0
    next_us: int = 0

    def _native(self):
        return ffi.new("ArgandKeyHold *", {"repeats": self.repeats, "first_us": self.first_us, "next_us": self.next_us})[0]


def keys_down(view):
    return KeysDown(HeldKey(key.key, key.place, key.since) for key in (view.keys[i] for i in range(view.count)))
