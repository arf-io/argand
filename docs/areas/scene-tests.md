# Watch and test a screen

Change a color, press save, and look: it is there already, in the terminal
beside your editor. What you typed into the form is still in the form. That is
`--watch`. When you like what you see, write down what it has to do, and
`--test` presses the buttons for you from then on.

Both belong to the scene runner of [`examples/scene-json`](../../examples/scene-json),
and both take a [scene document](../SCENE.md). Build the runner against an
installed SDK:

```sh
cmake -S examples/scene-json -B build-scene -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-scene --target scene_json
```

## While you write

```sh
build-scene/scene_json --watch examples/scene-json/tests/settings.json
```

The scene runs with your keys and your pointer. The last row belongs to the
runner, and nothing is written over the scene. Ctrl+R starts it from the
beginning, Ctrl+Q leaves.

Save a mistake, and the screen stays as it was. The last row tells you where to
look, in red: `settings.json:12:7: Missing comma`. The same goes for a field
that nobody knows and for a color that is none. The next good save takes the
place of the bad one.

| Flag | What it does |
|---|---|
| `--test FILE...` | Runs these tests after each save. The last row says that they hold, or which one does not. They come after the document |
| `--time MS` | Stands still at that moment. Good for a transition you want to catch halfway |
| `--size 80x24` | Draws at that size, whatever the terminal has. Without it the scene fills the terminal; the document's own `size` is for when there is none |
| `--pack FILE` | A [component pack](../PACKS.md) to use. It is followed too, so a pack can be written this way |
| `--dump FILE` | Writes the last screen as cells when you leave |

It needs a terminal, so it is there on Linux and macOS and wherever else the SDK
was built with `ARGAND_BUILD_POSIX_HOST=ON`.

### What stays after a save

The clock goes on, so a scene does not begin again with every comma. What you
did by hand stays, too: values, typed text, ticks, the row you chose in a table,
the focus, and what a button has opened. The rule is short. **Where the file says the same as before, yours
stays. Where the file says something new, the file wins.**

To know which is which, the runner plays the old file once more without you, up
to the same moment, and compares. So a rule that counted your three presses does
not count them again.

- A part that a press has made keeps the text it was made with. Change that text
  in the rule, and you see it with the next press or after Ctrl+R.
- A part that is another kind of part now, or gone, takes what was in it along.
- If what you did does not fit the new file at all, the last row says so, and
  you see the new file without it.
- Some parts keep to themselves what they were moved to: a slider, tabs, a split,
  an accordion, a viewport, a menu, an open select, a color picker. They start
  over, unless a value of the document says where they stand.
- Pictures are drawn in characters here, also in a terminal that could show
  their pixels.

### Half empty

A document can be taken and still show less than it says. The last row then names
the first part that is not seen, in amber, and where it should be. To ask without
a terminal:

```sh
build-scene/scene_json screen.json --check --size 80x24
```

It names all of them and ends with 1, or says that every part is seen. In a
program of your own, `argand_scene_blank` gives the same as a list.

## A test

```json
{"scene": "settings.json", "steps": [
  {"see": "nothing saved yet", "in": "status"},
  {"click": "name"},
  {"text": "Ada"},
  {"see": "Ada", "in": "name"},
  {"key": "tab"},
  {"focus": "horn"},
  {"click": "save"},
  {"see": "saved, and the lamp is lit", "in": "status"},
  {"value": "/saved", "is": 1},
  {"wait": 500000},
  {"unseen": "nothing saved yet"},
  {"picture": "settings-saved"}
]}
```

```sh
build-scene/scene_json --test examples/scene-json/tests/settings.test.json
```

```
examples/scene-json/tests/settings.test.json: 7 expectations hold
```

No terminal is opened, and no real time passes: a test that waits ten minutes is
done at once. `scene` is the file of the screen, beside the test. `size` is the
size to draw at, else the document's own, else 80x24. A test without a `scene`
builds one with its own steps.

### What it can do

| Step | |
|---|---|
| `{"click": "save"}` | Presses an element in its middle, by its id. `press`, `move` and `release` take an id as well. All four take `[column, row]` too |
| `{"text": "Ada"}`, `{"paste": "..."}` | Types into what has the focus |
| `{"key": "enter", "modifiers": ["shift"]}` | One key, by name. Tab moves the focus, as it does for a person |
| `{"wait": 500000}` | Lets that many microseconds pass. The document plays along |
| `{"advance": 2000000}` | Goes on to that moment |
| `{"op": ...}` or a list of them | Any [command of a scene](../SCENE.md) |

### What it can expect

| Step | It holds when |
|---|---|
| `{"see": "Saved"}` | the text stands somewhere, within one row. With `"in": "status"`, in that element |
| `{"unseen": "Error"}` | it does not. `in` works here too |
| `{"shown": "dialog"}`, `{"gone": "dialog"}` | some of that element is on the screen, or none |
| `{"value": "/saved", "is": 1}` | the value is that, of whatever type. `"within": 0.01` allows for a difference |
| `{"focus": "horn"}` | the focus is on that element or in it. `null` is nowhere |
| `{"cell": [2, 1], "glyph": "L", "foreground": "#e6f6f5"}` | the cell has that glyph, that `foreground`, that `background`, and is `bold`, `italic`, `underline` or `strike`, true or false; name one or more |
| `{"picture": "settings-saved"}` | the whole screen is the picture `settings-saved.cells` beside the test, letters and colors |

What does not hold ends the test, and you get the place in the file and the
screen as it was:

```
settings.test.json:9:3: expected to see "saved, and the lamp is on" in status
the screen at 0.000 s, 44x12:
  |                                            |
  |  Lighthouse                                |
  ...
```

The runner ends with 0 when everything holds, with 1 when something does not,
and with 2 when a file is no test. So it fits into a script or a build.

### Pictures

`--keep` writes the pictures that a test names. Look at one before you keep it:
from then on it is right by definition.

```sh
build-scene/scene_json --test settings.test.json --keep
python3 tools/render/cells2png.py settings-saved.cells settings-saved.png
```

When the screen is another one, you see the rows that differ, as they were and
as they are. `--now FOLDER` writes the new picture there, and two of them side by
side show the rest:

```sh
build-scene/scene_json --test settings.test.json --now /tmp
python3 tools/render/cells2png.py settings-saved.cells /tmp/settings-saved.cells both.png --columns 2
```

A cell of a picture holds one character. A glyph made of several, such as a flag
or a letter with its accent apart, is kept as the replacement character, so a
picture does not tell two of those apart. `see` and `cell` do.

### A test does not hold by accident

A part that the document has and the picture does not show, because it got no
room or its color is transparent, fails the test too: `"spacer" (label) draws
nothing at [2, 4], 8x1`. If it is meant to, name it: `"blank": ["spacer"]` beside
`steps`. Parts with a good reason are not told of: they are empty, on their way,
scrolled away, folded up, or lie under another.

A misspelled field, a step the scene refuses, a button that lies under something
else, a picture that was never kept: each of them fails by name. A test that
expects nothing is refused, because it could never fail.

## Limits

- `see` looks along one row. For a text that wraps, look for a part of it.
- An element is found by its id. A part of a component that you placed as `cpu`
  has an id such as `cpu-bar`; the pack says which parts there are.
- The harness is a program that reads files. A program of your own that draws
  its tree in C, Go, Rust, Python or TypeScript is tested with that language's
  own tools: send it events, publish, and read the cells of its frame.

## Tests

| Test | What it checks |
|---|---|
| `scene_document` ([`tests/consumer/scene_document.c`](../../tests/consumer/scene_document.c)) | A document played in small steps and at once ends the same; steps, sizes and times that are none are refused |
| `scene_check` ([`tests/consumer/scene_check.c`](../../tests/consumer/scene_check.c)) | What holds, what does not, what is no test, and pictures that are the same, other, broken, and of another size |
| `scene_carry` ([`tests/consumer/scene_carry.c`](../../tests/consumer/scene_carry.c)) | What stays after a save: forms, pages, rules that count, formulas, commands that are due later, and 56 documents of this repository |
| `scene_watch` ([`tests/consumer/scene_watch.py`](../../tests/consumer/scene_watch.py)) | The runner on a pseudo-terminal: good and bad saves, a file that goes away and comes back, sizes down to one cell, and the terminal left as it was |
| `scene_sample` | The test on this page |
