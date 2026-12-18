# Where a component belongs, and giving it back

Contents

- Choosing where it goes
- In your own repository
- In the SDK: the ordered steps
- The pull request

[CONTRIBUTING.md](https://github.com/arf-io/argand/blob/main/CONTRIBUTING.md) "Where things go" and
[AGENTS.md](https://github.com/arf-io/argand/blob/main/AGENTS.md) "What done means" are the rules; this page
puts them in the order an agent should work, with the command that shows
each step is done. The general build, test and coverage workflow is in
[../../argand-contributing/SKILL.md](../../argand-contributing/SKILL.md).

## Choosing where it goes

| It is | It goes | Because |
|---|---|---|
| A composition of stock components, with palette roles and rules | a pack ([packs.md](packs.md)); in `tools/packs/make_packs.py` to ship it | it needs no new drawing or behaviour |
| A new look for something that exists (glyphs, colours, a material, a post-process) | the SDK, as a named look ([../../argand-effects/SKILL.md](../../argand-effects/SKILL.md)) | "Effects, looks and palettes belong in the SDK" (AGENTS.md) |
| New drawing or behaviour that only your application needs | your repository, built against an installed SDK | the protocol is public; nothing in the SDK changes |
| New drawing or behaviour other applications want | `src/` and `include/argand/` | it then gets a scene op, an Argand Stage starter and the four bindings |
| A finished screen | `apps/exhibits/<id>/` ([../../argand-screens/SKILL.md](../../argand-screens/SKILL.md)) | screens are example code built from the SDK |

A component that works around a missing capability ("A limitation is a
defect", AGENTS.md) is the wrong shape: add the capability, or report it.

## In your own repository

`examples/level/` is the shape: a header and a source for the component,
`find_package(Argand 0.3 CONFIG REQUIRED)`, and `Argand::argand`.

```sh
cmake -S path/to/your/component -B build-yours -DCMAKE_PREFIX_PATH="$PWD/install" -DCMAKE_C_FLAGS=-Werror
cmake --build build-yours
```

Register your op in your own program's scene (`argand_scene_register`); the
stock `scene_json` will not know it. Test the same things an SDK
component is tested for (below); a headless program that ticks, dispatches,
drains intents and dumps frames, as `examples/level/demo.c` does, covers
most of it.

## In the SDK: the ordered steps

Each step names what shows it is done. Steps 1 to 4 are the component;
5 to 9 make it reachable; 10 to 12 are the gate.

1. **Header** `include/argand/<name>.h`. Public names `argand_*`, `Argand*`,
   `ARGAND_*`; functions return `ArgandResult`; an options record where zero is
   the stock behaviour (and appended members keep that true); `mount`,
   `set` (or `configure`) and `get`; an intent kind and a decoder if it
   emits intents; a comment on each function saying what is copied, what
   is borrowed and what a failure leaves. Copy the shape of a neighbour
   (`controls.h`, `plot.h`).
2. **Source** `src/<name>.c`, added to the library's source list in the
   top-level `CMakeLists.txt`. Allocate through the tree's allocator as
   the stock components do (`src/digits.c`), so a test with a refusing
   allocator reaches your code. Use the bundled math:
   `python3 tools/use_bundled_math.py --check` prints `Would rewrite 0
   call(s) in 0 file(s)`.
3. **Consumer test** `tests/consumer/<name>.c`, registered in the
   top-level `CMakeLists.txt` with `add_executable`,
   `target_link_libraries(... Argand::argand)` and `add_test`, like
   its neighbours. Positive: it measures and draws the expected cells
   (`argand_frame_cell`), options change the frame, a key or press emits the
   intent, time moves it and reduced motion settles it with no deadline.
   Negative: invalid options and unknown names are refused and change
   nothing; an allocation failure (an `ArgandAllocator` whose `allocate` can
   be told to refuse, as in `tests/consumer/controls.c`) leaves the tree
   and frame as they were; a stale node id is refused. Tests never use
   the network, the clock, the machine's name or locale.
   `ctest --test-dir build -R <name> --output-on-failure`.
4. **Properties** where the state is a value a user changes
   ([properties-and-state.md](properties-and-state.md)), with tests that
   write, read, refuse a wrong kind and roll back a failed batch.
5. **Scene op** in `src/scene_stock.c` (or the vocabulary of its library):
   a field table with help on every field, `apply` that mounts or sets,
   `realizes` naming the mount and set functions
   ([scene-vocabulary.md](scene-vocabulary.md)). Then
   `ctest --test-dir build -R "^scene_vocabulary$" -V` prints a line such
   as `scene_vocabulary: 75 ops cover all 40 mount functions of 92
   headers`; a public mount without an op fails it with `no scene op
   realizes ...`. Add a consumer test that the scene field draws the same
   cells as the C call.
6. **Documentation**: an entry in `docs/component-contracts.json` (the
   schema is `docs/component-contract.schema.json`; required: `id`,
   `module`, `status`, `capability_ids`, `contract`, `ownership`,
   `operations`), its row in `docs/COMPONENTS.md`, a row in
   `docs/CONTROL-REFERENCE.md` if it is a control, and a paragraph and a
   table row in its page under `docs/areas/`.
7. **Argand Stage starter** in `apps/studio/starters.json`, after the existing
   entries of its group (scripted tests click fixed rows). Rebuild the
   applications against a fresh install, then
   `build-apps/studio/argand-stage --starters` (ends `0 element kinds
   are not under BUILD`) and `--check-fields` (ends `0 problems`).
8. **Bindings**: `python3 tools/generate_binding_api.py`, commit what it
   regenerates (`--check` exits 0 when nothing is stale), and add typed
   wrappers in Rust, Go, Python and TypeScript. Rust refuses a struct
   literal with a missing field, so a record that grows breaks its build
   until the wrapper changes. Each binding's README has its test command
   (`cargo test --manifest-path bindings/rust/Cargo.toml --locked`,
   `go test -tags "$ARGAND_GO_TAGS" ./...`, `npm test`,
   `python -m unittest discover -s bindings/python/tests`; each needs the
   setup its README describes, not reproduced here);
   [../../argand-hosts/SKILL.md](../../argand-hosts/SKILL.md) covers
   the bindings.
9. **Look at it**: dump and render at 80x24, 120x36 and 200x56, at more
   than one time if it moves (CLAUDE.md "Look at what you draw").
10. `ctest --test-dir build --output-on-failure` and
    `ctest --test-dir build-apps --output-on-failure` pass.
11. `python3 tools/coverage.py --since origin/main --min 70`: at least
    70% of the lines you added or changed under `src/` run in tests. Paste
    its last lines into the pull request.
12. A green run of `.github/workflows/ci.yml`.

## The pull request

Say how the change was made (a model may have written all of it), what
you ran and what you saw, with numbers. Do not push to `main`. Bug reports
and gaps you found on the way (such as the ones in this skill's SKILL.md
"Traps") go to the issue tracker with the smallest document or program
that shows them.
