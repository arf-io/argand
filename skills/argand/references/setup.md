# Building the SDK, the runner and the applications

You need a C99 compiler, CMake 3.20 or newer and Python 3. Pictures need
Pillow (`pip install pillow`).

To use the SDK, `./build-argand-now` is enough: it builds in `build`, installs
into `install` and builds the Gallery, Argand Stage and the player in
`build-apps`. The scene runner is step 3a below. To change the SDK, build it
with its tests, in the same folders.

## The three builds

```sh
# 1. The SDK and its tests
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DARGAND_BUILD_POSIX_HOST=ON
cmake --build build -j
ctest --test-dir build --output-on-failure

# 2. Install it; everything else builds against the install
cmake --install build --prefix "$PWD/install"

# 3a. The scene runner
cmake -S examples/scene-json -B build-scene -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-scene

# 3b. The Gallery, Argand Stage and the players
cmake -S apps -B build-apps -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-apps -j
ctest --test-dir build-apps --output-on-failure
```

The SDK builds in a minute or two; run long builds in the background and
keep working.

**After any change to the SDK, install again and rebuild what uses it.**
The runner and the applications link the installed library, not the build
tree. A change that "has no effect" is usually a stale install.

An application of your own is a separate CMake project:

```cmake
find_package(Argand 0.6 CONFIG REQUIRED COMPONENTS spatial)
target_link_libraries(my_app PRIVATE Argand::argand Argand::spatial)
```

configured with `-DCMAKE_PREFIX_PATH=/absolute/path/to/install`. The
optional parts are `graph`, `spatial`, `simulation` and the host adapters;
[docs/COMPATIBILITY.md](../../../docs/COMPATIBILITY.md) lists them.

## The runner

`build-scene/scene_json FILE` runs a document's steps in a scene and
renders it.

| Flag | What it does |
|---|---|
| `--size CxR` | render at this size instead of the document's |
| `--time MS` | advance the scene to this time, in milliseconds |
| `--dump FILE` | write the frame, one cell a line |
| `--pack FILE` | register a component pack first (repeatable) |
| `--help-doc FILE` | write every op, field, choice and help text as JSON |

`examples/scene-json/main.c` has the rest (`--info`, `--log`,
`--snapshot`, `--restore`, `--chunk`). The runner registers the stock,
graph, spatial and simulation vocabularies. A document that names a
callback only an example registers (a paint hook or a formula of that
example) is refused here with "No registered callback of this kind"; that
is the document's dependency, not a fault.

## When it does not build

| What you see | What it usually is |
|---|---|
| `Could not find a package configuration file provided by "Argand"` | `CMAKE_PREFIX_PATH` does not point at the install, or the install step was skipped |
| a `COMPONENTS` name is not found | the SDK was configured with that part off (`-DARGAND_BUILD_SPATIAL=OFF` and the like) |
| undefined `argand_posix_*` symbols | the SDK was configured without `-DARGAND_BUILD_POSIX_HOST=ON`, or the target does not link `Argand::posix_host` |
| a Rust binding build cannot find libclang | set `LIBCLANG_PATH`; the binding generates its raw declarations from the installed headers |
| a struct literal in the Rust binding no longer compiles | a public record grew; its typed wrapper must be updated (see [argand-contributing](../../argand-contributing/SKILL.md)) |

For a crash, build once with `-DARGAND_SANITIZE=ON` (address and
undefined-behaviour sanitizers) and run the failing program from that
build. Its output is what a bug report needs.
