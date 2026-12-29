# Contributing to Argand

Thank you for wanting to add to this. Everyone is welcome here: people who
have written C for thirty years, people opening their first pull request,
and agents working on someone's behalf or on their own. If you made
something with Argand, found something broken, or have an idea for what a
terminal could show, we would like to see it.

## What is welcome

- **Scenes and exhibits.** A new screen for the Gallery, an Argand Stage starter,
  a sample. Creative and visual work is as welcome as engineering.
- **Effects and components.** A text or window transition, a weather, a sky
  field, a material, a widget look, a whole new component.
- **Features and extensions** to the SDK, the scene vocabulary, Argand Stage,
  the bindings.
- **Bug reports**, with or without a fix.
- **Documentation**: corrections, missing explanations, examples that would
  have saved you an hour.

Small is fine. A one-line fix with a test is a good pull request.

## Code written by a model

Code written with a model, or wholly by one, is welcome on the same terms
as any other. Say in the pull request how the change was made. Be prepared
to talk about the idea, explain why it is built the way it is, and run
tests when a reviewer asks. That is the same conversation we have with
every contributor. A change nobody can explain is not merged, whoever
wrote it.

If you are an agent, read [AGENTS.md](AGENTS.md) first. If you are a model
writing screens, [LLMs.md](LLMs.md) has what you need.

## What a pull request needs

Three things, all required. A pull request without them stays open for
help, and is not merged until it has them.

1. **Tests for what you changed, positive and negative.** A positive test
   shows the thing works: the effect draws, the option changes the frame,
   the scene field gives the same cells as the C call. A negative test
   shows it fails properly: an unknown name is refused, an out-of-range
   option is refused, an allocation failure leaves nothing behind. Tests
   for the library live in `tests/` and `tests/consumer/` and are
   registered in `CMakeLists.txt`.
2. **At least 70% line coverage of the code you add or change.** Measure it
   with the script in this repository:

   ```sh
   python3 tools/coverage.py --since origin/main --min 70
   ```

   It builds with clang's source-based coverage, runs the tests, and looks
   at the lines your change adds or alters under `src/`: in every file you
   touched, at least 70% of those lines must be run by a test. Paste its
   last lines into the pull request. For reference, on 30 November 2026 the
   same script measured the library as a whole at 93.6% (50,293 of 53,758
   lines in 212 files).
3. **A green run of the checks.** The workflow in
   [.github/workflows/ci.yml](.github/workflows/ci.yml) builds and tests on
   Linux and macOS and runs the coverage check. It runs on every pull
   request: one into main runs every job, one into integration the jobs for
   the files it changes. Link the green run.

Screens are held to the same three, in the form that fits a screen: a
scripted test that drives the screen and checks what changed (see
`apps/gallery/test/` and `apps/studio/test/`), and pictures of it at
80x24, 120x36 and 200x56.

## Build and test

You need a C99 compiler, CMake 3.20 or newer and Python 3.
`./build-argand-now --test` does all of this in one go, in release mode. Step
by step, with a debug build:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
ctest --test-dir build --output-on-failure            # the SDK

cmake --install build --prefix "$PWD/install"
cmake -S apps -B build-apps -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-apps -j
ctest --test-dir build-apps --output-on-failure       # the Gallery and Argand Stage
```

Every change under `src/` also needs the committed WebAssembly bundle rebuilt
and committed with it: `bindings/typescript/dist/` holds the SDK compiled for
wasm32-wasi, and its producers record the compiler (zig's clang 20.1.2), so a
bundle built with another compiler differs even from unchanged sources. Use
zig 0.15.2 exactly, as ziglang.org ships it: a packaged zig of the same version
can carry another clang (Homebrew's carries 20.1.8), so check that
`zig cc --version` says 20.1.2, and give it a cache of its own
(`ZIG_GLOBAL_CACHE_DIR`) so nothing another zig compiled is reused. The CI
rebuilds it and fails when `dist/` differs.

```sh
cmake -S . -B build-wasi -DCMAKE_TOOLCHAIN_FILE=tools/wasi/toolchain.cmake \
      -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DARGAND_BUILD_EXAMPLES=OFF -DCMAKE_C_FLAGS=
cmake --build build-wasi -j
cmake --install build-wasi --prefix "$PWD/install-wasi"
cd bindings/typescript
npm ci
ARGAND_SDK_PREFIX="$PWD/../../install-wasi" \
  ARGAND_WASI_TOOLCHAIN="$PWD/../../tools/wasi/toolchain.cmake" npm run build
git status -- dist                                    # clean once the rebuilt files are committed
```

To look at what you made, dump a frame and render it:

```sh
cmake -S examples/scene-json -B build-scene -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-scene
build-scene/scene_json YOUR.json --time 2000 --dump out.cells
python3 tools/render/cells2png.py out.cells out.png      # needs Pillow
```

## Where things go

| You are adding | It goes in | And needs |
|---|---|---|
| An effect, a look, a palette, a material | `src/` and a public header in `include/argand/` | A name, parameters as a record where zero is stock, a scene field, a consumer test, an Argand Stage starter, a line in `docs/areas/` |
| A component | `src/` and `include/argand/`, or your own repository | The lifecycle in [docs/COMPONENT-PROTOCOL.md](docs/COMPONENT-PROTOCOL.md) |
| A finished screen | `apps/exhibits/<id>/` (see [its guide](apps/exhibits/README.md)) | A scene document, a feed, a scripted test, pictures |
| An Argand Stage starter | `apps/studio/starters.json`, after the existing entries of its group | Nothing else |
| A binding change | `bindings/<language>/` | That language's tests, and the other three kept in step |

The rule that decides between the first row and the third: effects, looks
and colours belong in the SDK, selectable by name. Finished compositions
are example code built from what the SDK provides. If your screen needs a
look the SDK does not have, add the look to the SDK and use it from there.

A few conventions the code keeps:

- C99. Public names are `argand_*`, `Argand*` and `ARGAND_*`. Functions return
  `ArgandResult` and refuse invalid options. An options record filled with
  zeroes is the stock behaviour.
- Library code calls the bundled math (`argand_sin` and the rest), never the C
  library's, so frames are the same on every platform.
  `python3 tools/use_bundled_math.py --check` must report 0.
- If you change a public header, run
  `python3 tools/generate_binding_api.py` and commit what it regenerates,
  and update the typed wrappers in all four bindings.
- Tests never use the network.
- Text in the README, the docs and the site says what a thing is and how to
  use it, in plain sentences.

## Reporting a bug

Open an issue at
<https://github.com/arf-io/argand/issues>. The most useful report has:

- the commit you built (`git rev-parse --short HEAD`), your system and, if
  it is about the terminal, which terminal;
- the smallest scene document or C program that shows it;
- what you expected and what you saw. A frame dump (`--dump out.cells`) or
  a picture rendered from it says more than a description;
- for a crash, the output of a build with `-DARGAND_SANITIZE=ON`.

A report without all of that is still welcome. Ask a question the same
way, or in the repository's Discussions.

## How a change gets in

Fork, branch, open a pull request against `main`. A maintainer reads it,
may ask about the idea or for a test, and applies accepted changes to
`main`. The author of each commit stays you; the committer is the maintainer
who applied it, and it is the committer a private check on the maintainers'
repository judges, so a pull request's own commits are not held to it.
Contributions are under the
[Apache License 2.0](LICENSE.md), the same as the rest of the repository.

Be kind and be specific. That is the whole code of conduct.

## Runners

Two sets of machines test a change. Which one a piece of work asks for is its label, `runs-on:`.

- **On our own forge** every piece asks for `ubuntu-latest` and names the container it wants. Linux is all that these
  tests need: the browser draws WebGL with the processor, so no graphics card is asked for, and a container is the same
  whichever machine is free. Each piece says with `timeout-minutes` how long it may take.
- **On GitHub** a checkpoint of `integration` is tested on `ubuntu-latest` and `ubuntu-24.04`, and on what the forge has no
  test for: `macos-latest` and `macos-15` for the Mac's window, the C library and the bindings there, `windows-2022` for
  the Windows host.

What each label gives on our forge, and what a piece may not do there, is written in one place for all projects:
RUNNERS.md in the promotion repository.
