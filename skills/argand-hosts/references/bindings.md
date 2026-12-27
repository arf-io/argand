# Choosing a language

How each package is built and consumed, what is typed and what is raw,
which hosts each reaches, and how the players prove that every language
draws the same cells. From `docs/BINDINGS.md`, `docs/COMPATIBILITY.md`,
`bindings/<language>/README.md` and `apps/players/<language>/` at this
commit. What was built and run here is marked.

Contents:

- The packages
- Typed wrappers and raw calls
- Which hosts each language reaches
- The players: the same cells in every language
- How to choose

## The packages

Every package is version 0.5.1 and expects C ABI 3 (`argand_abi_version()`
against `ARGAND_ABI_VERSION`, `<argand/abi.h>`). Rust, Python and Go link
the native SDK you installed; TypeScript carries its own WebAssembly build.

| Language | Get it | Build needs | Choose optional parts |
|---|---|---|---|
| C, C++ | `cmake --install build --prefix install`, then `find_package(Argand 0.5 CONFIG REQUIRED COMPONENTS ...)` | a C99 compiler, CMake 3.20 | components `posix_host`, `windows_host`, `graph`, `spatial`, `simulation`; targets `Argand::<name>` |
| Rust | crate `argand`, a path dependency on `bindings/rust`; in code it is `argand` | `ARGAND_SDK_PREFIX`, CMake, libclang (`LIBCLANG_PATH` if not found) | Cargo features `posix-host`, `graph`, `spatial`, `simulation` |
| Python | the wheel `argand`, built with `pip wheel ./bindings/python` | `ARGAND_SDK_PREFIX`, CMake, a C compiler; CFFI at run time | `ARGAND_PYTHON_COMPONENTS=posix_host,graph,spatial,simulation` |
| Go | module `github.com/arf-io/argand/bindings/go` | Go 1.23, cgo, CMake; `go run ./cmd/argand-config -prefix PREFIX` prints the cgo settings | `-components ...`; pass the printed `ARGAND_GO_TAGS` to every `go` command |
| TypeScript | the npm tarball `@arf-io/argand` | Node, CMake, a WASI toolchain and a wasm32-wasi install of the SDK | the optional modules present in that install; check `sdk.availableComponents` |

The exact commands are in each README; `docs/COMPATIBILITY.md` covers
prefixes, components and the common setup failures.

## Typed wrappers and raw calls

Each binding has a typed layer and a way to call any C function:

- Rust: `argand::raw`, generated from the installed headers (a test fails
  if a declaration is missing). Typed: `Tree`, `Component`, `Scene`,
  stock widgets, canvas, spatial, backdrops and more; the README lists what
  is reachable only through `raw`. A panic in a callback is caught at the
  FFI boundary and reported in `CallError`.
- Python: `argand.raw` (`ffi`, `lib`). Typed submodules per capability
  (`scene`, `controls`, `paint`, `spatial`...). Exceptions in callbacks
  arrive in `CallError`.
- Go: typed helpers for much of the API, and `NativeAPI()` for every
  function of the linked headers, with `WithArena` for temporary records
  and `Tree.WithNative` to borrow a managed tree.
- TypeScript: typed `sdk` functions and `sdk.raw`, with `withArena` and
  `tree.withNative`.

The coverage table in `docs/BINDINGS.md` ("Coverage") says, row by row,
which capability is typed in which language and which goes through raw
calls. Read the row for what you need before choosing, and check the
binding's source when a cell is empty: the table's "JSON scene layer" row
is empty for Go, yet `bindings/go/scene.go` has `NewScene` and the Go
player is built on it (its README lists what that `Scene` still lacks).

## Which hosts each language reaches

| Language | POSIX terminal host | Notes |
|---|---|---|
| C | `Argand::posix_host`, typed C | the reference |
| Rust | through `raw` (`posix-host` feature) | "The binding has no typed POSIX host, and `Tree` keeps its native pointer to itself, so the tree, the stage and the host calls use `argand::raw` directly" (`apps/players/rust/README.md`). The player destroys the host in `Drop`. |
| Python | through `argand.raw` (`posix_host` component) | the player opens it with `lib.argand_posix_host_open` and closes it in `finally` |
| Go | not used by the player | a `Scene` does not lend out its tree, so `apps/players/go` has a loop of its own: raw mode with termios (`tty.go`), the SDK's `InputDecoder` for input and its `ANSIDiff` for output, which takes `SceneFrame.Frame()` |
| TypeScript | none | the package is wasm32-wasi; "The host supplies the input, clock and output pipe" (`bindings/typescript/README.md`). `sdk.createAnsiDiff` writes what changed to a terminal, as `apps/studio/export/typescript/argand_app.ts` does; `writeTerminalRows` writes a frame's glyphs to a line-oriented host |

The Windows console host is C only (`docs/WINDOWS-HOST.md`: "This optional
host API is exposed through C. Foreign language applications can continue
to use their own terminal drivers"). No binding has a web or window host;
those are application code ([web.md](web.md), [window.md](window.md)).

## The players: the same cells in every language

`apps/players/<language>/` each play one exhibit (`apps/exhibits/<id>/`:
`scene.json` and a feed per language) in a terminal, or headless:

```sh
build-apps/gallery/argand-play signal --size 120x36 --fps 60 --seconds 2 --dump c.cells
apps/players/rust/target/release/argand-play-rust signal --size 120x36 --fps 60 --seconds 2 --dump rust.cells
cmp c.cells rust.cells && echo identical
```

Headless time is exact: frame k is fed, advanced and rendered at
`k * 1000000 / fps` microseconds, and the last frame is written as
`x y scalar fg bg lead` with colours flattened over black, and a seventh
number, the marks, where a glyph is bold, italic, underlined or struck. Feeds use the
binding's bundled math (`argand::math::sin` in Rust, `kit.Sin` in Go),
never the language's own `sin`, which differs across platforms.

Observed here against an installed SDK:

- the Rust player (`cargo build --release --locked`, cargo 1.100.1,
  `CARGO_TARGET_DIR` outside the checkout) and the Go player (`go build`
  with the `argand-config` profile, Go 1.27.4, `GOPROXY=off`) each wrote
  a `signal` dump byte-identical to the C player's (4320 cells);
- the Python player was not built: the wheel build needs `setuptools` and
  `wheel`, which were not installed and would have been fetched from the
  network.

## How to choose

- **If the screen is a scene document, the language matters less than you
  think.** The document is data; every binding sends the same commands and
  gets the same cells, as the players show. The language then only hosts:
  it reads the clock, runs the feed (the commands that change values) and
  forwards input. Choose the language your data lives in.
- **C** when you need the terminal hosts fully typed, the Windows console
  host, the app kit (`apps/kit`, one program for terminal, page and
  headless), or custom components whose paint runs for every cell every
  frame without a language boundary.
- **Rust** for a typed scene, owned handles freed in `Drop`, and panics
  caught at the boundary; reach the POSIX host through `raw` as the player
  does.
- **Python** for the shortest path from data to screen (feeds, tests,
  tools); the host through `argand.raw`, closed in `finally`.
- **Go** for its typed coverage of the component API; for a scene in a
  terminal, read `apps/players/go/README.md` first, because the host has to
  be written in Go.
- **TypeScript** for the web, or for Node programs that own their I/O.
- Whatever the language: keep a headless mode that writes a dump, and
  compare it with the C player or `scene_json` for the same document and
  time. That one `cmp` catches a binding gap, a wrong clock and a feed
  that is not deterministic.
