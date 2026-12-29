---
name: argand
description: Entry point for any work with the Argand SDK, a C99 kit for dynamic terminal interfaces drawn as a tree of components into a grid of cells, with a JSON scene layer and Rust, Go, Python and TypeScript bindings. Use it first when building a screen, a dashboard, a component or an effect with Argand, or when changing the SDK; it gives the model of the SDK, how to build it and look at a frame, and which other argand skill to load.
---

# Argand

Argand draws an interface as a tree of components into a grid of cells.
A cell holds a glyph, a foreground and a background; half blocks and
braille give detail finer than a cell. The same frame is shown in a
terminal, in a window and in a web page. Read this once, then load only
the skill the task needs.

## The model, in six sentences

1. **A tree of components fills a frame of cells.** Rows, columns and
   stacks lay the tree out; nothing is positioned by hand.
2. **A screen can be data.** A scene document is JSON commands that build
   and change the tree; the first use of an `id` creates an element and a
   later command with that `id` updates it.
3. **Time is passed in.** The application owns the clock and advances the
   scene to a time. Nothing in the SDK reads a clock, so a frame at a
   given time is the same on every machine and in every language.
4. **A look is data.** Glyphs, colours, ramps, transitions, weathers and
   skies are values and names the caller passes in. Stock components draw
   nothing house-styled.
5. **Zero is stock.** An options record of zeroes is the standard
   behaviour. In C an absent colour is transparent; in a scene document a
   label, a plot, a bar or a frame without one takes a role of the palette.
6. **The SDK refuses; it does not guess.** An unknown name or a value out
   of range is an error that says where and why.

[references/mental-model.md](references/mental-model.md) is the same model
with the parts named: tree, frame, scene, values, hosts.

## Before anything else: build it and look

```sh
cmake -S . -B build -DARGAND_BUILD_POSIX_HOST=ON && cmake --build build -j
cmake --install build --prefix "$PWD/install"
cmake -S examples/scene-json -B build-scene -DCMAKE_PREFIX_PATH="$PWD/install" && cmake --build build-scene

python3 skills/argand/scripts/look.py skills/argand/examples/quiet.json
```

`look.py` renders a document at 80x24, 120x36 and 200x56 and at three
times, writes a contact sheet for each size and prints how many cells
changed between frames. Open the sheets. **A document the runner accepts
can still draw an empty or broken screen**, and motion that does not move
looks the same as motion that does until you compare two times.
[references/setup.md](references/setup.md) covers a build that fails;
[references/looking.md](references/looking.md) covers what to look for.

## Find out; do not guess

Names and fields change with the SDK. These are always current:

| You want | Ask |
|---|---|
| every scene op, field, choice and help text | `build-scene/scene_json any.json --help-doc help.json` |
| a working fragment for one component or effect | `apps/studio/starters.json` |
| a whole screen that combines them | `apps/exhibits/*/scene.json` and their `feed.c` |
| what a C function promises | the header in `include/argand/`, then `docs/CONTRACTS.md` |
| ready components with motion and rules | `packs/*.json`, placed with the `place` op |

When a command is refused the runner prints the path and the reason
(`step failed: $.prefix: String required`). Read it and look the field up.
Before saying the SDK cannot do something, read the header: most limits
turn out to be a field nobody looked up. A real gap is a defect to fix or
report, not something to draw around by hand.

## Which skill next

| The task | Load |
|---|---|
| Lay out a screen, choose colours, show numbers and histories, make it move, take input | [argand-screens](../argand-screens/SKILL.md) |
| Show data that changes: a feed, values and rules, history, rewind, replay, tests of a live screen | [argand-live-data](../argand-live-data/SKILL.md) |
| Pick a transition, weather, sky, material or look; or write a new one | [argand-effects](../argand-effects/SKILL.md) |
| Use a stock component or a pack; or write a component, a scene op or a pack | [argand-components](../argand-components/SKILL.md) |
| Run it in a terminal, a window or a web page; choose C, Rust, Go, Python or TypeScript | [argand-hosts](../argand-hosts/SKILL.md) |
| Change the SDK and open a pull request | [argand-contributing](../argand-contributing/SKILL.md) |

A dashboard usually needs screens and live data. A new chart needs
components, then contributing. Load a second skill when the first sends
you there, not before.

## What holds in every task

- **Change one thing, render, look.** At more than one size and more than
  one time.
- **Copy structure from something that runs** (an exhibit, a starter)
  before inventing it.
- **Keep colours in one place**, as page palette roles
  (`<argand/page_palette.h>`), so a screen can be redrawn in another
  palette.
- **Say what you ran and what you saw.** "It renders" is a claim; a sheet
  at three sizes is evidence. Keep what you observed apart from what you
  expect.
- **Give back what you had to build.** An effect, a component or a
  correction that a second application would want belongs in the SDK.
- **Raise a limit before you work around it.** Where the SDK has a size
  limit it is a setting: a member of the area's options record
  (`ArgandSceneOptions.id_bytes`), a call
  (`argand_window_workspace_set_max_windows`) or a scene field
  (`maxWindows`), zero for its stock value. Past it is
  `ARGAND_RESULT_OUT_OF_RANGE`, never a silent cut. `docs/CONTRACTS.md`
  gives each stock value, and `docs/SCENE.md` a scene's own.

## In this skill

- [references/mental-model.md](references/mental-model.md): the parts and
  how they fit. Open it when a term here is unclear.
- [references/setup.md](references/setup.md): building the SDK, the runner
  and the applications; what each failure means.
- [references/looking.md](references/looking.md): the dump format, the
  renderer, scripted input, recordings, and a list of what to check in a
  frame.
- [scripts/look.py](scripts/look.py): sizes, times and a contact sheet in
  one command.
- [examples/quiet.json](examples/quiet.json): a small still screen to
  prove the build.
