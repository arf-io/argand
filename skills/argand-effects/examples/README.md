# Examples

Each document runs as it is with the scene runner and was rendered and
looked at, at 80x24, 120x36 and 200x56. Run one at two times and compare:

```sh
build-scene/scene_json skills/argand-effects/examples/sky-flight.json --time 1000 --dump a.cells
build-scene/scene_json skills/argand-effects/examples/sky-flight.json --time 3000 --dump b.cells
python3 tools/render/cells2png.py b.cells b.png
```

| Document | What it shows | Times worth rendering |
|---|---|---|
| [text-transition.json](text-transition.json) | Two text transitions with options, each in a one-row box entry, the second starting 1.2 s after the first | 0.5, 1.5, 4 s |
| [window-transition.json](window-transition.json) | An alert window popping in on a panel mesh from a `frame` resource, sized one cell to one cell | 0.3, 0.6, 2 s |
| [weather-bound.json](weather-bound.json) | A weather's intensity bound to a value that a later step raises; the event repeats every 1.5 s | 1, 2.6 s |
| [sky-flight.json](sky-flight.json) | A haze sky and source stars under a cruising camera, quieted with `hazeEnergy`, a page in front in a stack | 1, 4 s |
| [material-plot.json](material-plot.json) | A stock pattern material with its own palette colouring a bar plot | 1, 3 s |
| [stage-background.json](stage-background.json) | A stage background with two ripple impulses at given times, text over it | 0.9, 2.2 s |
| [widget-looks.json](widget-looks.json) | The stock widget looks: `rule-hue` with params, `segment-hue` digits, `bar-ink` bars | 0.6, 2.5 s |
| [colour-reduction.json](colour-reduction.json) | A colour reduction to the 16 VGA colours over a stage background; the dim field becomes black and grey | 1, 3 s |
| [window-background.json](window-background.json) | A window background on a shade in braille, a glass pane with text centred over it | 1, 3 s |
| [prompt-look.json](prompt-look.json) | A prompt material with its captions replaced and a scrim under the input row | 1, 3 s |

The window transition's `viewport` and the weather's camera are fixed in
cells and world units, so at 200x56 they keep their 80x24 size and place;
the fields fill the screen at every size.
