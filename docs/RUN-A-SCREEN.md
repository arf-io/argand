# Run the code

Every [component](https://argand.dev/docs/components/) on this site has a page with the code that
draws it, and this page gets that code running in your own terminal, where you
can start changing it. Each tab on a component's page is a whole program or a
whole document, so you can copy it as it stands.

Build and install the SDK first, with its optional parts and its programs. In the
folder of its source:

```sh
./build-argand-now
```

In what follows, `/path/to/install` is that folder and `/path/to/argand` is
the SDK's source.

## JSON

A screen is a document, and `argand-play` shows one. It is the program that
runs the pictures on these pages, and it is built with the SDK.

Save the JSON as `scene.json` and open it:

```sh
build-apps/gallery/argand-play scene.json
```

Ctrl+Q leaves. F4 opens a sheet where you change what the picture is drawn
with and its colours. `--serve` shows the same screen in a browser, and
`--size 80x24 --seconds 2 --dump out.cells` writes the cells after two seconds
without a terminal. `--check` names every part of the screen that nobody sees,
because it got no room or its colour is transparent, at three sizes, and says so
when there is none.

To see your changes as you save them, and to test a screen without a terminal,
use the scene runner: [Watch and test a screen](areas/scene-tests.md).

## C

Put the code in `main.c`, beside
[`argand_app.h`](../apps/players/c/argand_app.h). That header opens the
terminal, reads keys and the pointer, and runs the document. Build both with
this `CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.20)
project(screen LANGUAGES C)
find_package(Argand 0.6 CONFIG REQUIRED)
add_executable(screen main.c)
target_link_libraries(screen PRIVATE Argand::posix_host Argand::graph Argand::spatial Argand::simulation)
target_compile_definitions(screen PRIVATE _POSIX_C_SOURCE=200809L _DARWIN_C_SOURCE)
```

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/install
cmake --build build
./build/screen
```

## Rust

Put the code in `src/main.rs`, with
[`argand_app.rs`](../apps/studio/export/rust/argand_app.rs) beside it, and name
the crate in `Cargo.toml`:

```toml
[package]
name = "screen"
version = "0.1.0"
edition = "2021"

[dependencies]
argand = { path = "/path/to/argand/bindings/rust", features = ["graph", "spatial", "simulation", "posix-host"] }
```

```sh
ARGAND_SDK_PREFIX=/path/to/install cargo run --release
```

## Go

Put the code in `main.go`, with
[`argand_app.go`](../apps/studio/export/go/argand_app.go) beside it:

```sh
go mod init screen
go mod edit -require=github.com/arf-io/argand/bindings/go@v0.6.0 \
  -replace=github.com/arf-io/argand/bindings/go=/path/to/argand/bindings/go
go mod tidy
go run github.com/arf-io/argand/bindings/go/cmd/argand-config -prefix /path/to/install \
  -components graph,spatial,simulation,posix_host > go-env
. ./go-env
go run -tags "$ARGAND_GO_TAGS" .
```

## Python

Put the code in `main.py`, with
[`argand_app.py`](../apps/studio/export/python/argand_app.py) beside it:

```sh
python3 -m venv .venv
ARGAND_SDK_PREFIX=/path/to/install \
ARGAND_PYTHON_COMPONENTS=graph,spatial,simulation,posix_host \
  .venv/bin/pip install /path/to/argand/bindings/python
.venv/bin/python main.py
```

## TypeScript

Put the code in `main.ts`, with
[`argand_app.ts`](../apps/studio/export/typescript/argand_app.ts) beside it.
Node 24 or later runs it as it is:

```sh
npm init -y && npm pkg set type=module
npm install /path/to/argand/bindings/typescript
node main.ts
```

## Several screens

Argand Stage writes a project of several screens as a program too, in the same
five languages, with the runtime beside it that knows how to go from one screen
to the next. Your code has two places in it: `on_event` hears what happens (a
key, a button, an order), and `on_frame` is called before every picture. From
both you set shared data, raise an event or go somewhere:

```python
def on_event(app, event):
    if event.name == "/out/silence":
        app.set("alarm-is-off", True)
```

A whole day fits into a text file. Each line has a time in milliseconds and what
happens then, and `--events` plays it without a terminal, as fast as it goes:

```
at 1200 key b
at 1400 dump in-the-move.cells
at 2500 raise /app/order-in 3
at 4100 dump after.cells
```

```sh
python3 main.py --events day.events
```

Argand Stage takes the same file and writes the same cells, and so do the other
four languages, in the middle of a transition too.
[Projects](PROJECTS.md) says what a project holds and every line such a file
can have.

## Change it while it runs

The document is data, so a program changes the screen by sending more of it. A
command for an id that is there changes only the settings it names:

```json
{"op": "progress", "id": "plain", "value": 80}
```

Each program above takes a function that is called before every picture, where
you send such commands with your own numbers. [Scene documents](SCENE.md) has
the rest.
