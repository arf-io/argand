# Writing an effect into the SDK

Contents: [before you start](#before-you-start) ·
[path A: a new name in a family](#path-a-a-new-name-in-an-existing-family) ·
[path B: a new family](#path-b-a-new-family) ·
[the rules that bite](#the-rules-that-bite) ·
[the commands and what they print](#the-commands-and-what-they-print)

Read [anatomy.md](anatomy.md) first: it shows each part in the sky family.
This page is the order to do the work in and the commands to run.

## Before you start

- Prove the look in an application first ([prototype-in-an-app.md](prototype-in-an-app.md)):
  a registered callback, a document that uses it, pictures at three sizes
  and several times. Write the formula with the bundled math from the
  first line, so moving it changes no cell.
- Decide whether it is a new name in an existing family (most are: a new
  sky field, a new weather, a new transition) or a new family. A new name
  is much less work and reaches every place the family is already named.
- Read the family's header comment end to end. Your formula is written
  there in the same style, with its stock parameters and their ranges.

## Path A: a new name in an existing family

In this order, building and running the family's test after each step:

1. **The table and the formula.** Append the name and a one-sentence
   description to the family's table in `src/` (for the sky, `fields[]` in
   `src/sky.c`) and add its formula. Append; do not insert, because the
   index is the scene's choice index and existing documents and tests
   rely on the order.
2. **Parameters.** If it needs a parameter the record lacks, append a
   member to the options record. Where the record has a `set` mask, add a
   bit and widen the mask of known bits (for the sky, the `0x3ffffu` test
   in `argand_sky_init_`; `tests/consumer/sky.c` uses `1u << 18` as its
   unknown bit, which then must move). The zero record must still be the
   stock.
3. **The header comment.** State the formula, the new member's stock value
   and range, and update the count in the comment.
4. **The scene field.** Append the name to the choices string in the same
   position (for the sky, `SKY_FIELDS` in `src/scene_spatial.c`), and add
   any new option to the options field table with bounds and an "absent:"
   help text, and to the code that copies it into the record.
5. **The consumer test.** Extend the family's test: the expected name list
   and count, the new name drawing and moving, each new parameter changing
   the frame, its out-of-range values refused, and a document using the
   name drawing the same cells as the C call.
6. **The starter.** Add an entry at the end of the family's group in
   `apps/studio/starters.json`, with a label and hint no earlier starter
   matches.
7. **The docs.** The family's table in `docs/areas/<page>.md`, then every
   count: `LLMs.md` (the families table), `docs/SCENE.md`, `README.md`,
   `docs/areas/README.md`, `docs/CONTRACTS.md` and the header. Search for
   the old number (see anatomy.md, "The docs row").

## Path B: a new family

Everything in path A, plus:

- **A header** `include/argand/<family>.h` with `count`, `info`, `find`,
  a create-by-name with an options record whose zero is the stock (or a
  `_stock(name, &record)` filler; see anatomy.md, "Two shapes"), destroy,
  the public formulas, and the comment that states them.
- **The build.** In `CMakeLists.txt`: the source in its library's
  `add_library` list (core `argand`, or `argand_spatial` for anything
  using backdrops, cameras or layer rasters), the source in the
  `-ffp-contract=off` list if it is a spatial effect, the header in that
  library's `install(FILES ...)`, and, for an optional library, a
  `PATTERN "<family>.h" EXCLUDE` line so the core install skips it.
- **The bindings' raw API.** For a header of an optional library, add it
  to that library's tuple in `OPTIONAL` in `tools/generate_binding_api.py`
  (an unlisted header is treated as core), then run the generator.
- **The scene.** A field on the op that will name it, with the names as
  choices, built from the same table, an options object, and refusals with
  a message that says which member is wrong. The op's registration record
  (`ArgandSceneOp.realizes`) names the C functions it drives; the vocabulary
  test checks every public mount function has an op.
- **The test** as a new file in `tests/consumer/`, registered in
  `CMakeLists.txt` with `add_executable`, `target_link_libraries` and
  `add_test`, next to the family it resembles.
- **Contracts.** A section in `docs/CONTRACTS.md` and an entry in
  `docs/component-contracts.json`, as the sky has (`#stock-skies`,
  `"stock-sky"`).
- **A docs row** in the `docs/areas/` page it belongs to, or a new page
  listed in `docs/areas/README.md`.

## The rules that bite

- **Bundled math only.** Library code calls `argand_sin`, `argand_cos`, `argand_tan`,
  `argand_atan2`, `argand_exp`, `argand_log`, `argand_pow`, `argand_hypot` and the rest of
  `<argand/numeric.h>`, or the table and series sines
  (`argand_table_sin`, `argand_series_sin`) and `argand_newton_sqrt` that the stock
  effects use. `sqrt`, `floor`, `fabs`, `fmod` and the other exactly
  rounded operations may stay on `<math.h>`.
- **Determinism.** Time comes in from the caller (`view->time`, the
  sample's elapsed time, a `now` argument); randomness is `argand_hash32` of a
  seed in the options. No clock, no locale, no `rand`. A spatial effect's
  source goes in the `-ffp-contract=off` list.
- **Refuse, do not guess.** Unknown name or enum: `ARGAND_RESULT_INVALID_ARGUMENT`.
  A number out of range or not finite: `ARGAND_RESULT_OUT_OF_RANGE`. Check
  every member before allocating; on refusal set `*out` to NULL and leave
  nothing allocated.
- **Zero is stock, appending included.** A new member's zero must mean
  "as before", or it needs a `set` bit.
- **A public header change** means `python3 tools/generate_binding_api.py`
  and its two outputs committed, and the typed wrappers updated in all
  four bindings (AGENTS.md, "What done means"). Find the existing wrappers
  of a record with `grep -rl <RecordName> bindings/`: for the sky, only
  the two generated `raw_api.inc` files mention it at this commit. Rust
  refuses a struct literal with a missing field, so a grown record breaks
  the Rust build until its wrapper has the field. All four binding test
  suites must pass. If you are unsure what a new family's typed wrappers
  should be, ask in the pull request.
- **Moving drawing code changes no cell.** Before moving a formula from an
  application or an example into `src/`, dump the frames it draws at
  several times and sizes; after, dump again and `cmp` the files.
- **Coverage.** At least 70% of the lines you add or change in each file
  under `src/` must run in a test.

## The commands and what they print

Run from the repository root, with the build directories the SDK's docs
use (`build`, `install`, `build-scene`, `build-apps`). What is shown was
printed at this commit unless marked.

```sh
cmake --build build -j && ctest --test-dir build -R '^sky$' --output-on-failure
```
prints `1/1 Test #38: sky ... Passed` (the number is the test's position)
and `100% tests passed out of 1`. Run the binary itself
(`build/argand_sky`) to see the one line per claim listed in
anatomy.md; your test should say as much about yours.

```sh
python3 tools/use_bundled_math.py --check
```
prints `would rewrite 0 call(s) in 0 file(s)` and exits 0. Without
`--check` it rewrites the sources; a name it cannot rewrite (`asin`,
`tanh`, a pointer to `sin`) is reported on stderr and exits 1.

```sh
python3 tools/generate_binding_api.py --check
```
prints nothing and exits 0 when `bindings/go/raw_api.inc` and
`bindings/typescript/native/raw_api.inc` are current; otherwise it fails
with "Regenerate ... with generate_binding_api.py". It needs `clang`.

```sh
python3 tools/coverage.py --since origin/main --min 70
```
builds `build-coverage` with clang's coverage, runs the tests and fails if
any changed file under `src/` is below 70%. It needs `clang`,
`llvm-profdata` and `llvm-cov`. (Read from its docstring; not run for this
skill.)

```sh
cmake --install build --prefix "$PWD/install"
cmake --build build-scene
build-scene/scene_json your-starter.json --time 1500 --dump out.cells
python3 tools/render/cells2png.py out.cells out.png
```
renders the starter as a document. Then the full suites, as AGENTS.md
lists them: `ctest --test-dir build` and, after rebuilding the
applications against the fresh install, `ctest --test-dir build-apps`
(Argand Stage's every-kind test places every starter).
