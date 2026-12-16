# Examples

Each of these is accepted by `build-scene/scene_json` as it is. Render
one at several sizes and times with

```sh
python3 skills/argand/scripts/look.py skills/argand-screens/examples/area-chart.json --sizes 84x22,120x36 --times 300,900,2500
```

| Document | Shows | Look at |
|---|---|---|
| `area-chart.json` | a glass panel over a slow ground, big digits, a filled chart uncovered by a reveal | 300, 900 and 2500 ms: the reveal in flight and landed |
| `table-rows.json` | a table from rows of labels with shared column bounds, thin `line` bars, a selected row on a `raised` plate | any time; several widths |
| `links.json` | a `graph-scene` of cards with braille edges, nodes that travel in, a dot riding each edge | 300, 900 and 2500 ms |
| `land-a-card.json` | a card arriving in a window transition, replaced by the real panel at 1.25 s with `schedule` | 300, 900 and 2500 ms: resampled text in flight, exact text at rest |
| `press-a-button.json` | focus, a key press and an event rule, scripted in the document | the label reads "running" after the steps |
