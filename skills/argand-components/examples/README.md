# Examples

Run from the root of a repository checkout with the SDK installed in
`install/` and the scene runner built in `build-scene/` (the build and
look loop is in [../../argand/SKILL.md](../../argand/SKILL.md)).
`cells2png.py` needs Pillow.

| Example | What it shows |
|---|---|
| [`level/level.c`](level/level.c), [`level/level.h`](level/level.h) | A custom component in C99: measure within constraints, a half-block fill coloured by height (`argand_cell_sample_with`, `argand_color_mix`), a caption laid out by the SDK (wide glyphs included), arrow keys and a press that emit a typed intent, an ease on caller time with explicit deadlines, reduced motion, typed properties with a two-phase caption write, ownership and disposal. |
| [`level/demo.c`](level/demo.c) | A headless host for it: mounts two gauges in a stock panel and box, ticks at each deadline, dispatches keys and a press, drains intents, writes a property, refuses bad input, and prints or dumps the frames. |
| [`level/scene.c`](level/scene.c), [`level/level-scene.json`](level/level-scene.json) | The same component as the scene op `level` (field table, mount-or-update `apply`, property-backed fields, `collect` raising `changed`), and a small runner. The document needs this runner; the stock `scene_json` does not know the op. |
| [`pack/readouts.pack.json`](pack/readouts.pack.json), [`pack/readouts-placed.json`](pack/readouts-placed.json) | A pack of two components made of stock parts (palette roles, a parameter, a hidden part and a rule), placed in the `tidal` and `ember` palettes. The document needs `--pack`. |

## The component, through the C API

```sh
cmake -S skills/argand-components/examples/level -B build-level -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-level
build-level/level_demo
build-level/level_demo --dump .
python3 tools/render/cells2png.py t0000.cells t0420.cells t2000.cells level.png --columns 3
```

`level_demo` prints `refused` for a mount with value 2.0, two intents
(0.45, 0.55) for two Up keys, one (1.00) for a press on the second
gauge's top row, `no intent` after the application writes the value,
`refused` for a write of 1.5, and `next update none` under reduced
motion. The three frames show the first gauge at 0.35, part way up at
420 ms with its caption lit by focus, and at 0.1 at 2 s, beside the
second gauge filling to the top. To run the demo under the
sanitizers:

```sh
cmake -S skills/argand-components/examples/level -B build-level-asan -DCMAKE_PREFIX_PATH="$PWD/install" \
    -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_FLAGS="-fsanitize=address,undefined" \
    -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build build-level-asan
build-level-asan/level_demo
```

## The component as a scene op

```sh
build-level/level_scene skills/argand-components/examples/level/level-scene.json
build-level/level_scene skills/argand-components/examples/level/level-scene.json --dump scene.cells
python3 tools/render/cells2png.py scene.cells scene.png
```

Three Up keys take the gauge from 0.3 to 0.6. The `changed` event from
`collect` writes 0.6 into `/last`, which a `progress` and a `digits`
element show; a trigger on the raw intent event
`/element/tank/intent-4c564c31` counts 3 presses.

## The pack

```sh
build-scene/scene_json skills/argand-components/examples/pack/readouts-placed.json \
    --pack skills/argand-components/examples/pack/readouts.pack.json --time 500 --dump pack.cells
python3 tools/render/cells2png.py pack.cells pack.png
```

The left column is in `tidal`, the right in `ember`. Enter on the focused
right checkbox runs the rule that shows the hidden `ALARM ARMED` line;
the left one stays hidden. `{"render": true}` is a step of the
`scene_json` runner, not a scene command: it publishes a frame so that
the `focus` before it takes effect before the key.
