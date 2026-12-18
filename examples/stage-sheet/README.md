# Stage Sheet

Write a screen the way you would write a shopping list, one part to a line, as
`key=value` fields in a text file, and this draws it. There are 14 kinds of part (text, box, rule,
button, item, cursor, progress, bars, pie, donut, scatter, line, digits, edge)
and areas to lay them out in, all made from the SDK's label, panel, rule, item,
cursor, wait, progress, plot and digits. It draws one frame, at the time you
ask for.

<!-- live: look background/aurora-stage, look digits/stage-digits -->

```sh
cmake -S examples/stage-sheet -B build-stage -DCMAKE_PREFIX_PATH=/path/to/argand-install
cmake --build build-stage
./build-stage/stage_sheet kind=progress x=8 y=5 width=37 height=3 style=1 value=910 fromValue=120 \
    changedMs=50 durationMs=1300 colorAnimation=1 --time 470
./build-stage/stage_sheet --nodes nodes.txt --size 144x48 --time 1200 --dump cells.tsv
```

`--nodes` reads one node per line. Lines can also define status areas and
messages, pattern materials, the stage scene background (`kind=scene`),
the environment sky, the header bar, the prompt and wait indicators, so a
whole screen is drawn by the SDK. The source comment in `main.c` lists every
key and option.

Pattern materials are the SDK's `<argand/pattern_material.h>`; the
`kind=scene` background is a stage background of
`<argand/stage_background.h>`, its `s.<field>` values the record's members,
and `s.quantize=1` or `2` the stock `ansi16` or `xterm256` reduction of
`<argand/color_reduction.h>`. The build
compiles one shared source from another example: the environment skies as
`examples/camera-sky` composes them from the SDK's `<argand/sky.h>`. It
needs the SDK's `spatial` component for `argand_backdrop_mount`.

The look comes from component options and skins, the SDK's stage inks,
cursor pulse and stage digit face (`<argand/stage_look.h>`), and paint
hooks that carry the example's composition: which glyph index each role
inks by, the reveal, and an integer cell compositing rule through
`ArgandPaintHook.blend`.
Tweened values are sampled with `argand_tween_sample` on the tree clock and set
on the components before each tick.

[Stage components](../../docs/areas/stage.md) lists which stock component
and option draws each node kind.
