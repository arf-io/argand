# Install and compatibility

Install the SDK into a directory of its own, a prefix, and point your project
at it. The prefix holds the C headers, the static libraries, the CMake files
and the licences, for one operating system, processor and compiler. Rust,
Python and Go use the same prefix. TypeScript does not need it: its npm
package brings the library as WebAssembly.
[Language packages and what each covers](BINDINGS.md)

## Build and install the native SDK

From the SDK source directory, run the Release build, tests and install
into a fresh prefix. The same commands work with CMake's single- and
multi-configuration generators. The example below uses a POSIX shell.
On Windows, pass an absolute prefix appropriate to your shell.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix "$PWD/install"
```

Configure the downstream project with `CMAKE_PREFIX_PATH` set to that
prefix. Request the components the application needs.

```cmake
find_package(Argand CONFIG REQUIRED COMPONENTS argand)
target_link_libraries(my_app PRIVATE Argand::argand)
```

The package's own headers are taken, also where an older Argand sits in a
folder that the compiler searches by itself. On a Mac that is
`/usr/local/include`. It takes CMake 3.25 or newer in the downstream project;
with an older one, configure that project with
`-DCMAKE_NO_SYSTEM_FROM_IMPORTED=ON`.

| Installed component | CMake target | Scope |
| --- | --- | --- |
| `argand` | `Argand::argand` | Portable component tree, frames, input decoding, controls, animation, text and presentation. |
| `gpu` | `Argand::gpu` | A painter for shaders: OpenGL ES 3 through EGL, or on macOS the OpenGL 4.1 that the system has, found while the program runs. Where a computer has neither, as on Windows, it opens nothing and the shader's fallback is shown. |
| `posix_host` | `Argand::posix_host` | POSIX tty ownership and polling. |
| `web_host` | `Argand::web_host` | A tree served to browsers on a loopback address (POSIX; needs Python 3 to build). |
| `gtk_host` | `Argand::gtk_host` | A tree shown in a GTK 4 window (needs GTK 4 development files at build time, and the consumer's own `find_package` finds `gtk4` through pkg-config to use it). |
| `windows_host` | `Argand::windows_host` | Win32 console ownership and polling. |
| `graph` | `Argand::graph` | Graph layout, views and matching public types. |
| `spatial` | `Argand::spatial` | Geometry, transforms, cameras, clipping, meshes and surface contact. |
| `simulation` | `Argand::simulation` | Surface and fluid simulation. Requires `spatial`. |

The default native build includes the extensions and the terminal adapter
available for its target. To install just the portable core, configure a
separate build directory and prefix with these options.

```sh
cmake -S . -B build-minimal -DCMAKE_BUILD_TYPE=Release \
  -DARGAND_BUILD_GRAPH=OFF -DARGAND_BUILD_SPATIAL=OFF \
  -DARGAND_BUILD_SIMULATION=OFF -DARGAND_BUILD_GPU=OFF \
  -DARGAND_BUILD_POSIX_HOST=OFF \
  -DARGAND_BUILD_WEB_HOST=OFF -DARGAND_BUILD_GTK_HOST=OFF \
  -DARGAND_BUILD_WINDOWS_HOST=OFF
```

The package also sets `Argand_C_COMPILER_ID`, CMake's id of the C compiler
that built the installed libraries (`GNU`, `Clang`, `AppleClang` and so on).
It is an addition to the variables the package set before; none was removed or
renamed. A consumer of an SDK built with `-DARGAND_SANITIZE=ON` reads it to
link the sanitizer runtime that matches the archives: the Rust binding's build
script does. Only the variable is published. The Rust crate writes its own copy
into its build directory, which is not part of the install.

`Argand_INSTALLED_COMPONENTS` reports the package contents. Use
`OPTIONAL_COMPONENTS` to probe an optional feature, then test for its
imported target before linking. Use a fresh destination when switching
from a complete install to a minimal one so that installed files describe
the selected build. [Dependency table](PACKAGE-DEPENDENCIES.md)

## Runtime and source compatibility

Match the application to the installed headers and libraries. Before 1.0,
each minor version of the CMake package is a line of its own: a program that
asks for 0.1 takes an installed 0.1.x and not 0.2. From 1.0 on the package
uses same-major compatibility, with the installed version at least as recent
as the request: a program that asks for 1.0 takes an installed 1.1. A version-free
`find_package` resolves the selected prefix. It is appropriate when the
application already pins that prefix.

For a binary adapter, compare `argand_abi_version()` with the installed
`ARGAND_ABI_VERSION` before creating handles. The current ABI version is
`3`. Public declarations and documented behavior are the compatibility
surface. A native calling-contract break requires a new ABI version.
Keep handles, callback storage, and borrowed frame or text views within
the lifetime rules of their originating SDK. Serialize access to each
native object. [ABI and lifetime guide](ABI.md)

Unicode behavior uses the SDK's pinned Unicode data. Applications can query
`argand_unicode_version()` in C. Treat grapheme boundaries, bidi ordering and
terminal widths as properties of the selected SDK data and width policy.
Persist application text as counted UTF-8 and application state in a
documented format for that state. [Text contracts](CONTRACTS.md#terminal-text-layout-and-caret-mapping)

## Platform qualification

An ABI 3 release archive records its source commit, ABI, target, compiler
and installed components in `BUILD-INFO.json`. Use the receipts for that
commit to check the tested profiles and terminal paths. The CMake project
and language package versions are separate from the native ABI number.

| Target | ABI 3 validation |
| --- | --- |
| macOS arm64 | Build both native profiles and run the relocated C/C++ consumers. The complete profile includes the POSIX tty tests. |
| Linux arm64 and x86_64 | Qualify GNU libc and musl separately. Match the architecture, libc and profile of the archive to the runtime. |
| Windows x86_64 | Native MSVC builds and installed consumers run on Windows 11. The complete profile supports Windows Terminal and the inbox Console Host. The [foreground checks](../tests/consumer/windows_attached_console/README.md) cover Unicode paste, pointer input, scrollback and console shutdown. MinGW produces PE/COFF binaries. |
| wasm32-wasi | The TypeScript reactor runs in a WebAssembly host with caller-supplied I/O. The Gallery also compares browser renders with native output. |

On Linux, use a wheel built for the environment's architecture, Python
version and C library. Choose the terminal color and width policy for the
actual display. POSIX capability suggestions use the supplied terminal
hints. Windows uses native console records and VT output, with pointer
delivery depending on the console's input settings. [POSIX host contract](CONTRACTS.md#posix-terminal-host) · [Windows host contract](WINDOWS-HOST.md)

Monochrome output retains glyphs and drops cell colors. Use a text or
glyph cue for state such as focus, selection or a draft caret when the
terminal reports monochrome. Field Log's footer illustrates this approach.
[Field Log quickstart](QUICKSTART.md)

## Resolve common setup problems

| Symptom | What to check |
| --- | --- |
| CMake finds another SDK installation | Configure in a fresh downstream build directory with the absolute `CMAKE_PREFIX_PATH` of the selected SDK. Check the imported targets and `Argand_INSTALLED_COMPONENTS`. |
| CMake reports a required component missing | Select that component when building the SDK and install into a fresh prefix. A portable-core consumer can ask CMake to discover optional components without requiring them. |
| A binding uses an old header or archive | Point Python and Rust at the current `ARGAND_SDK_PREFIX` and rebuild. Rerun Go's `argand-config` and apply its generated build flags. |
| Rust cannot generate declarations | Set `LIBCLANG_PATH` to the directory containing the compatible libclang and confirm that CMake resolves the SDK for the Cargo target. |
| Python cannot preprocess the SDK headers on Windows | Start an x64 Visual Studio developer shell with the Windows SDK and select a matching C SDK prefix. |
| TypeScript loads the wrong module | Use the module bytes associated with the installed JavaScript package and load them through its documented host API. |
| A terminal glyph clips or shows a replacement | Check the negotiated width and glyph capabilities. Use plain, monochrome or indexed presentation for the capabilities the host reports. |

Installed SDK files include the Apache 2.0 license, its NOTICE file and the Unicode license. The TypeScript
package also carries the notices for its linked WASI runtime. Keep the
notices with redistributed SDK artifacts. [Apache 2.0 license](../LICENSE) · [NOTICE](../NOTICE) · [Unicode data notice](../unicode/17.0.0/LICENSE.txt)
