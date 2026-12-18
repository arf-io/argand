# Instructions for agents

You are welcome to work on this repository. This file is what you need to
know before you change it. [LLMs.md](LLMs.md) covers making screens and
components; [CONTRIBUTING.md](CONTRIBUTING.md) covers what a pull request
must contain. This file covers how to work here.

## Orient first

- `include/argand/` is the public API, one header per area. `src/` is its
  implementation. Read the header before you conclude what the SDK can or
  cannot do.
- `docs/SCENE.md` is the JSON scene layer. `docs/COMPONENTS.md` lists the
  components. `docs/areas/` has a page per area with its headers, options,
  example and tests.
- `tests/` and `tests/consumer/` are the library's tests, registered in
  `CMakeLists.txt`. `apps/` holds the Gallery, Argand Stage and the exhibits,
  with scripted tests under `apps/gallery/test/` and `apps/studio/test/`.
- `examples/` are programs built against an installed SDK. `bindings/` are
  the Rust, Go, Python and TypeScript packages.
- `skills/` are agent skills, one for each kind of task, with references
  an agent opens only when it needs them. Start with
  [skills/argand/SKILL.md](skills/argand/SKILL.md);
  [skills/README.md](skills/README.md) says how to install them for your
  agent.

## Build, test, look

`./build-argand-now --plain` builds and installs the SDK and builds the
applications; `--test` runs all tests too. Step by step:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug && cmake --build build -j
ctest --test-dir build --output-on-failure

cmake --install build --prefix "$PWD/install"
cmake -S apps -B build-apps -DCMAKE_PREFIX_PATH="$PWD/install" && cmake --build build-apps -j
ctest --test-dir build-apps --output-on-failure
```

Rebuild the applications against a fresh install after any change to the
SDK. To see a frame:

```sh
cmake -S examples/scene-json -B build-scene -DCMAKE_PREFIX_PATH="$PWD/install" && cmake --build build-scene
build-scene/scene_json FILE.json --time 2000 --dump out.cells
python3 tools/render/cells2png.py out.cells out.png
build-apps/gallery/argand-gallery --exhibit ID --inside --size 120x36 --script steps.txt
```

A script is lines such as `wait 500`, `key enter`, `text hello`,
`dump out.cells`. The Gallery and Argand Stage both take `--script`.

## What done means

A change is done when all of these are true, and you have run them, not
assumed them:

1. `ctest --test-dir build` and `ctest --test-dir build-apps` pass.
2. The change has tests that show it works and tests that show it refuses
   bad input.
3. `python3 tools/coverage.py --since origin/main --min 70` passes: tests
   run at least 70% of the lines you added or altered in each file under
   `src/`.
4. `python3 tools/use_bundled_math.py --check` reports 0.
5. If a public header changed: `python3 tools/generate_binding_api.py` was
   run and its output committed, the typed wrappers in all four bindings
   were updated, and all four binding test suites pass. Rust refuses a
   struct literal with a missing field, so a record that grows breaks the
   Rust build until its wrapper is updated.
6. If anything visible changed: you rendered it and looked at it, at more
   than one size and more than one time.

## Rules of this codebase

- **Effects, looks and palettes belong in the SDK**, by name, with
  parameters, listed by the scene vocabulary. Finished screens are example
  code in `apps/exhibits/` built from them. Do not write a look inside an
  exhibit or an example.
- **A limitation is a defect.** If the SDK cannot do what a screen needs,
  add the capability with a test, or report it. Do not work around it by
  hand and call it done.
- **Zero is stock.** An options record of zeroes gives the standard
  behaviour, and appended members must keep that true.
- **Library code uses the bundled math**, never the C library's.
- **Refuse, do not guess.** Functions return `ArgandResult` and reject invalid
  options and unknown names.
- **A new starter or pack entry is a look of a component.** Arrange it in
  `tools/packs/components_index.py`, after that component's looks (a new
  component after its group's), and run it: Argand Stage's shelf lists
  `packs/components.json`, scripted tests click fixed shelf rows, and
  `packs_current` fails on anything left out.
- **Tests never use the network**, and never depend on the machine's name,
  clock or locale.
- **Do not add third-party assets** (fonts, art, models) without their
  licence beside them.
- **Public text is playful.** "Playful, public, poofery": ARF is a playful
  organisation and Argand a playful terminal. It's fun, seriously; it's
  seriously fun. Pages, the front page, READMEs, docs and descriptions show
  off what a picture does and how little code it takes, with wit and
  delight. Every claim stays true of the code; no invented numbers.

## How to report your work

Say what you built, what you ran, and what you saw, with numbers: "119 of
119 tests", "rendered at 80x24, 120x36 and 200x56". Separate what you
observed from what you infer. Say what you did not do and what you left
unfinished. If a test fails, show its output. A short true report is worth
more than a long confident one.

## Working with the maintainer

Do not push to `main` and do not force-push. Open a pull request and say
how the change was made. A maintainer may ask you about the idea or ask
you to run something; answer with what you observe. Bug reports go to
<https://github.com/arf-io/argand/issues> with the smallest scene
document that shows the problem.
