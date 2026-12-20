# The checks

Run them from the repository root. Long ones can run in the background
while you work; read the result before you rely on it.

| Check | Command | Proves | When it fails |
|---|---|---|---|
| The SDK builds and its tests pass | `cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug && cmake --build build -j && ctest --test-dir build --output-on-failure` | the library and every contract test | read the first failing test's output, not the summary |
| The applications build and their tests pass | `cmake --install build --prefix "$PWD/install" && cmake -S apps -B build-apps -DCMAKE_PREFIX_PATH="$PWD/install" && cmake --build build-apps -j && ctest --test-dir build-apps --output-on-failure` | the Gallery, Argand Stage and the exhibits against the installed SDK | a stale install is the usual cause: install again |
| Coverage of what you changed | `python3 tools/coverage.py --since origin/main --min 70` | tests run at least 70% of the lines you added or altered in each file under `src/` | add tests for the branches it lists; it builds with clang's source-based coverage |
| Bundled math | `python3 tools/use_bundled_math.py --check` | library code calls `argand_*` math only; it must report 0 | replace the C library call it names |
| Binding API is current | `python3 tools/generate_binding_api.py` (and `--check`) | the generated declarations match the public headers | commit what it regenerates, then update the typed wrappers |
| Scene documents still draw what the C examples draw | `python3 tools/scenes/check_documents.py` | the example documents and the C examples agree cell for cell | you changed drawing; decide whether that was intended |
| Packs are current | the `packs_current` test (`tools/packs/make_packs.py --check`) | `packs/*.json` match their generator | regenerate, or fix the generator |
| Installed consumers | `python3 tools/check_install.py build` | fresh C and C++ projects build against the install | a header or a target is missing from the install rules |
| A real terminal | `python3 tools/check_terminal.py` | the terminal example completes and restores the terminal, also when interrupted | a host change left the terminal in a bad state |
| Sanitizers | `cmake -S . -B build-sanitize -DARGAND_SANITIZE=ON && cmake --build build-sanitize && ctest --test-dir build-sanitize --output-on-failure` | no address or undefined-behaviour errors in the contract tests | fix it; attach the output if you report a crash |
| The skills | `python3 tools/skills/check_skills.py --runner build-scene/scene_json` | every skill has its frontmatter, its links resolve, its example documents render | fix the link or the document |

The workflow in `.github/workflows/ci.yml` builds and tests on Linux and
macOS and runs the coverage check on every pull request: one into main runs
every job, one into integration the jobs for the files it changes. Link its
green run in the pull request.

## Comparing frames

When you move or refactor code that draws, the frames must not change.
Dump the affected examples before and after and compare:

```sh
build-scene/scene_json examples/scene-json/scenes/sky-flight.json --time 2000 --dump before.cells
# ... make the change, rebuild, reinstall, rebuild the runner ...
build-scene/scene_json examples/scene-json/scenes/sky-flight.json --time 2000 --dump after.cells
cmp before.cells after.cells
```

That is how the repository's effects were moved into the SDK without
changing a cell.

## Another agent's "all tests pass"

It covers the tests that agent ran. Before building on work you were
handed, run the tests yourself and look at the frames yourself.
