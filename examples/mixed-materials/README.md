# Mixed Materials

One donut, baked three times: in whole cells, in half blocks and in braille dots,
with a progress bar, a line and some text over moving waves. It is a good screen
for seeing what each kind of character does to the same shape, and how the parts
mix with what is behind them. The screen is 160 × 52, the `material`
screen of the catalogue, and every part of it is the SDK's.

<!-- live: look donut-chart -->

```sh
cmake -S examples/mixed-materials -B build-mixed -DCMAKE_PREFIX_PATH=/path/to/argand-install
cmake --build build-mixed
./build-mixed/mixed_materials --time 1200
./build-mixed/mixed_materials --time 400 --dump frame.tsv
```

Bottom to top:

| Layer | SDK |
|---|---|
| Wave environment, 75 stars, hybrid sampling | `argand_backdrop_render` with the SDK's wave sky and study starfield as camera-sky composes them (`../camera-sky/sky.c`), in a cell field |
| Four text widgets | `argand_mix_text_mount` |
| Donuts in cell, half-block and braille sampling, revealing over 1.6 s | `argand_plot_mount`, `ARGAND_PLOT_GROUND_BENEATH`, `ARGAND_CELL_RULE_BLOCK`, smoothstep reveal |
| Progress 0.67 in cell sampling on a 0.1 fill | a horizontal-bar plot under a paint hook running `argand_paint_mix_fill` |
| Braille line of 80 samples | `argand_plot_mount`, `ARGAND_LINE_BRESENHAM` |
| Prompt, status line, header bar | `argand_prompt_mount`, `argand_status_area_mount`, a paint hook (the weather catalog's chrome looks) |

[Plots](../../docs/areas/plots.md) describes the SDK side.
