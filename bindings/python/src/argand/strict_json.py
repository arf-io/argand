"""A strict, bounded JSON reader and writer for untrusted input.

The reader accepts RFC 8259 JSON with extra rules: strings are valid UTF-8 without raw control characters,
object keys are unique after unescaping, and numbers convert to the correctly rounded binary64 value with
magnitude at most 1e100. `parse` returns Python values (every number a `float`); `Document` keeps the
native table of parsed values for exact comparison. `JsonWriter` is an owned buffer that inserts commas
itself.
"""

from dataclasses import dataclass
from threading import RLock

from ._base import NativeError, check, copy_view, counted, ensure_abi
from .raw import ffi, lib


class JsonError(ValueError):
    """The byte offset and reason of a rejected document."""

    def __init__(self, offset, message):
        self.offset = offset
        self.message = message
        super().__init__(f"{message} at byte {offset}")


@dataclass(frozen=True)
class JsonLimits:
    """Zero members select the stock limits: 16 MiB of text, 16384 entries and a depth of 24 values."""

    bytes: int = 0
    entries: int = 0
    depth: int = 0


class Document:
    """A parsed document owned natively. Close it, or use it as a context manager.

    Entries are numbered in document order; entry 0 is the root."""

    def __init__(self, text, limits=JsonLimits()):
        ensure_abi()
        owner, view = counted(text)
        native_limits = ffi.new("ArgandJsonLimits *", {"bytes": limits.bytes, "tokens": limits.entries,
                                                    "depth": limits.depth})
        out = ffi.new("ArgandJson **")
        error = ffi.new("ArgandJsonError *")
        result = lib.argand_json_parse(ffi.NULL, view, native_limits, out, error)
        if result != lib.ARGAND_RESULT_OK:
            if result == lib.ARGAND_RESULT_INVALID_ARGUMENT and error.message[0]:
                raise JsonError(int(error.offset), ffi.string(error.message).decode("utf-8"))
            raise NativeError(result)
        self._native = ffi.gc(out[0], lib.argand_json_destroy)
        self._lock = RLock()

    def _handle(self):
        if self._native == ffi.NULL:
            raise ReferenceError("Argand JSON document is closed")
        return self._native

    def close(self):
        with self._lock:
            handle, self._native = self._native, ffi.NULL
            if handle != ffi.NULL:
                ffi.release(handle)

    def __enter__(self):
        self._handle()
        return self

    def __exit__(self, *_):
        self.close()

    def __len__(self):
        """The number of entries."""
        return int(lib.argand_json_count(self._handle()))

    @property
    def text(self):
        return copy_view(lib.argand_json_text(self._handle()))

    def span(self, index=0):
        """The exact source bytes of one value, escapes included."""
        return copy_view(lib.argand_json_span(self._handle(), index))

    def field(self, index, key):
        """The entry index of an object member's value, or None."""
        found = lib.argand_json_field(self._handle(), index, key.encode("utf-8"))
        return None if found == lib.ARGAND_JSON_NONE else int(found)

    def value(self, index=0):
        """The Python value of one entry and everything under it."""
        document = self._handle()
        entry = lib.argand_json_token(document, index)
        if entry == ffi.NULL:
            raise IndexError(index)
        kind = entry.type
        if kind == lib.ARGAND_JSON_NUMBER:
            return entry.number
        if kind == lib.ARGAND_JSON_TRUE:
            return True
        if kind == lib.ARGAND_JSON_FALSE:
            return False
        if kind == lib.ARGAND_JSON_NULL:
            return None
        if kind == lib.ARGAND_JSON_STRING:
            return self._string(index)
        children = []
        child = lib.argand_json_first(document, index)
        while child != lib.ARGAND_JSON_NONE:
            children.append(int(child))
            child = lib.argand_json_after(document, index, child)
        if kind == lib.ARGAND_JSON_ARRAY:
            return [self.value(child) for child in children]
        return {self._string(key): self.value(key + 1) for key in children}

    def _string(self, index):
        document = self._handle()
        entry = lib.argand_json_token(document, index)
        capacity = int(entry.end - entry.start) * 2 + 1
        out = ffi.new("char[]", capacity)
        length = ffi.new("size_t *")
        check(lib.argand_json_string(document, index, out, capacity, length))
        return ffi.string(out, length[0]).decode("utf-8")

    def equals(self, other, index=0, other_index=0):
        """Deep, type-strict equality: numbers by value, strings by scalars, objects regardless of order."""
        return bool(lib.argand_json_equal(self._handle(), index, other._handle(), other_index))


def parse(text, limits=JsonLimits()):
    """The Python value of a strict JSON document."""
    with Document(text, limits) as document:
        return document.value()


def decimal(text):
    """The exact binary64 value of one JSON number spelling."""
    owner, view = counted(text)
    out = ffi.new("double *")
    check(lib.argand_json_decimal(view, out))
    return out[0]


def number_format(value):
    """The exact decimal expansion of a finite binary64 value of magnitude at most 1e100."""
    out = ffi.new("char[]", 1080)
    length = ffi.new("size_t *")
    check(lib.argand_json_number_format(value, out, 1080, length))
    return ffi.string(out, length[0]).decode("ascii")


def base64_decode(text):
    """Strict RFC 4648 base64 with padding; whitespace is not allowed."""
    owner, view = counted(text)
    count = ffi.new("size_t *")
    check(lib.argand_base64_decode(view, ffi.NULL, 0, count))
    out = ffi.new("char[]", max(count[0], 1))
    check(lib.argand_base64_decode(view, out, count[0], count))
    return bytes(ffi.buffer(out, count[0]))


class JsonWriter:
    """A growable output buffer. The first failure is sticky: later writes do nothing and `status` reports it."""

    def __init__(self, limit=0):
        ensure_abi()
        out = ffi.new("ArgandJsonWriter **")
        check(lib.argand_json_writer_create(ffi.NULL, limit, out))
        self._native = ffi.gc(out[0], lib.argand_json_writer_destroy)

    def _handle(self):
        if self._native == ffi.NULL:
            raise ReferenceError("Argand JSON writer is closed")
        return self._native

    def close(self):
        handle, self._native = self._native, ffi.NULL
        if handle != ffi.NULL:
            ffi.release(handle)

    def __enter__(self):
        self._handle()
        return self

    def __exit__(self, *_):
        self.close()

    def reset(self):
        lib.argand_json_writer_reset(self._handle())

    @property
    def status(self):
        return int(lib.argand_json_writer_status(self._handle()))

    def bytes(self):
        return copy_view(lib.argand_json_writer_view(self._handle()))

    def begin(self, bracket):
        check(lib.argand_json_write_begin(self._handle(), bracket.encode("ascii")))

    def end(self):
        check(lib.argand_json_write_end(self._handle()))

    def key(self, name):
        check(lib.argand_json_write_key(self._handle(), name.encode("utf-8")))

    def string(self, text):
        owner, view = counted(text)
        check(lib.argand_json_write_string(self._handle(), view))

    def number(self, value):
        check(lib.argand_json_write_number(self._handle(), value))

    def integer(self, value):
        check(lib.argand_json_write_integer(self._handle(), value))

    def boolean(self, value):
        check(lib.argand_json_write_bool(self._handle(), value))

    def null(self):
        check(lib.argand_json_write_null(self._handle()))

    def raw(self, text):
        owner, view = counted(text)
        check(lib.argand_json_write_raw(self._handle(), view))

    def value(self, value):
        """Write a Python value (dict, list, str, int, float, bool, None)."""
        if isinstance(value, dict):
            self.begin("{")
            for key, item in value.items():
                self.key(key)
                self.value(item)
            self.end()
        elif isinstance(value, (list, tuple)):
            self.begin("[")
            for item in value:
                self.value(item)
            self.end()
        elif isinstance(value, bool):
            self.boolean(value)
        elif isinstance(value, int):
            self.integer(value)
        elif isinstance(value, float):
            self.number(value)
        elif isinstance(value, str):
            self.string(value)
        elif value is None:
            self.null()
        else:
            raise TypeError(f"not a JSON value: {value!r}")


def dumps(value):
    """The strict-writer bytes of a Python value."""
    with JsonWriter() as writer:
        writer.value(value)
        return writer.bytes()
