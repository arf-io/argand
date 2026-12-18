---
name: argand-contributing
description: Changing the Argand SDK repository and getting the change accepted - where each kind of change goes, the build and test loop, the checks that define done (tests that pass and tests that refuse, 70% coverage of changed lines, bundled math, binding API regeneration), and what a pull request and a bug report must contain. Use it before editing anything under src/, include/, bindings/, apps/, packs/, docs/ or skills/ in the SDK, and when preparing a pull request or an issue.
---

# Contributing to the SDK

[CONTRIBUTING.md](https://github.com/arf-io/argand/blob/main/CONTRIBUTING.md) has the terms and
[AGENTS.md](https://github.com/arf-io/argand/blob/main/AGENTS.md) the working rules; both bind you and this
skill does not replace them. It gives the order to work in and the
reasons, so the rules are easier to keep. People and agents are welcome
on the same terms: say how the change was made, and be able to explain
it.

## First, where does it go

| You made | It goes | Because |
|---|---|---|
| an effect, a look, a palette, a material | `src/` and a header in `include/argand/`, selectable by name | looks belong to the SDK so every screen can use them |
| a component | `src/` and `include/argand/` if a second application would want it; your own repository if not | the same protocol either way |
| a finished screen | `apps/exhibits/<id>/`: a scene document and a feed | a screen is example code built from what the SDK provides |
| a ready composition of stock parts | a component in a pack under `packs/` | a pack is data: no C to review |
| an Argand Stage starter | `apps/studio/starters.json`, **after** the entries of its group, and a look in `tools/packs/components_index.py` | the shelf lists `packs/components.json`, and scripted tests click fixed rows of it |
| a binding change | `bindings/<language>/`, with the other three kept in step | the four packages promise the same contracts |
| a skill | `skills/<name>/` | see [skills/README.md](../README.md) |

The rule that settles most questions: if a screen needs a look the SDK
lacks, add the look to the SDK and use it from there. Do not draw it by
hand inside an exhibit and call the exhibit done.

## The order of work

1. **Read first.** The header for the area, its page under
   `docs/areas/`, and one existing thing of the same kind from header to
   test. `src/sky.c` with `include/argand/sky.h` is a compact model of
   an effect.
2. **Build and run the tests before changing anything**, so you know
   what green looks like here and how long it takes.
3. **Write the test that will prove it**, positive and negative, beside
   the tests of its kind. Watch it fail.
4. **Make the change.** C99; `argand_*`, `Argand*`, `ARGAND_*`; return `ArgandResult`
   and refuse bad input; zero in an options record stays the stock
   behaviour; library code calls the bundled math.
5. **Run the checks** in [references/checks.md](references/checks.md),
   all of them, and read their output.
6. **Look at it** if anything visible changed: three sizes, more than
   one time. If you moved drawing code, dump before and after and
   compare the files byte for byte.
7. **Write it up** ([references/pull-request.md](references/pull-request.md)).

## What done means

All of these, run by you and not assumed:

- `ctest --test-dir build` and `ctest --test-dir build-apps` pass.
- The change has tests that show it works and tests that show it
  refuses bad input.
- `python3 tools/coverage.py --since origin/main --min 70` passes: in
  every file you touched under `src/`, tests run at least 70% of the
  lines you added or altered.
- `python3 tools/use_bundled_math.py --check` reports 0.
- If a public header changed: `python3 tools/generate_binding_api.py`
  was run and its output committed, the typed wrappers in the bindings
  were updated, and the binding test suites pass.
- If anything visible changed: you rendered it and looked.

## The rules that are easy to break

- **Zero is stock.** A member appended to an options record must leave
  a zeroed record behaving as before.
- **Bundled math only** in library code (`argand_sin`, `argand_cos`, `argand_hypot`,
  ...), so a frame is identical on every platform.
- **Refuse, do not guess.** An unknown name or an out-of-range value is
  an error with a reason, never a silent default.
- **Tests never use the network**, and never depend on the machine's
  name, clock or locale.
- **A record that grows breaks the Rust build** until its wrapper is
  updated: Rust refuses a struct literal with a missing field.
- **Rebuild the applications against a fresh install** after any change
  to the SDK. They link the installed library.
- **No third-party asset** (font, art, model) without its licence beside
  it.
- **Public text is playful.** "Playful, public, poofery": ARF is a playful
  organisation and Argand a playful terminal. It's fun, seriously; it's
  seriously fun. Pages, the front page, READMEs, docs and descriptions show
  off what a picture does and how little code it takes, with wit and
  delight. Every claim stays true of the code; no invented numbers.
- **A limitation is a defect.** Add the capability with a test, or
  report it. Do not work around it and move on.

## Working with the maintainer

Do not push to `main`, do not force-push, and do not push, tag or open a
pull request unless you were asked to. Before publishing, check that the
commit holds what you think it does: compare it with its parent and with
your working tree. A maintainer may ask about the idea or ask you to run
something; answer with what you observe.

## References

- [checks.md](references/checks.md): each check, its command, what it
  proves and what a failure usually is.
- [tests.md](references/tests.md): where tests live, what a consumer
  test looks like, scripted application tests, pictures.
- [pull-request.md](references/pull-request.md): what to write, how to
  report your work, and how to file a bug.

For the anatomy of a new effect see
[argand-effects](../argand-effects/SKILL.md); for a new component,
[argand-components](../argand-components/SKILL.md).
