# Testing a live screen

## The idea

A frame is a function of the commands sent and the scene time. So a test
is: known commands at known times, a dump, a comparison. No terminal and
no real data are involved.

## A document as a test

Stand in for the feed with scheduled commands or with steps, render at
chosen times, and compare:

```sh
build-scene/scene_json skills/argand-live-data/examples/threshold.json --time 2500 --dump got.cells
cmp got.cells expected.cells
```

A dump is text (`x y scalar fg bg`), so a failing test can say which
cells differ. Keep expected dumps small: a small screen that shows one
behaviour is a better fixture than the whole application.

A test can also say what matters instead of keeping every cell. It is a file
beside the document, and it needs no terminal:

```json
{"scene": "threshold.json", "size": [60, 12], "steps": [
  {"wait": 2500000}, {"see": "over 80"}, {"picture": "threshold-over"}]}
```

```sh
build-scene/scene_json --test threshold.test.json
```

It can click an element by its id, type, and look at values, the focus and
single cells ([Watch and test a screen](https://github.com/arf-io/argand/blob/main/docs/areas/scene-tests.md)).

Test the refusals too. A document with a field out of range must fail,
and the runner's message names the path. A feed that sends a bad
command must leave the frame as it was: every transaction is all or
nothing, and the SDK's own tests check that the frame is byte for byte
unchanged after a failure.

## An application as a test

Give your host a headless mode from the first day: a size, a time or a
number of seconds, a source of readings from a file, and a dump at the
end. The Gallery, Argand Stage and the players all have one
(`--size`, `--seconds`, `--dump`, `--script`), and
`tools/render/record.py` turns a script into an animated picture.

Then a test is: a recorded set of readings, a script of keys, and the
dumps expected at marked moments. The same mode is how an agent looks at
its own work.

## A feed in more than one language

`apps/players/` plays the Signal Desk exhibit from C, Go, Rust and
Python, and their frame dumps are identical byte for byte. If your feed
exists in two languages, or is being ported, that is the check: same
arguments, `--dump` from each, `cmp`.

For that to hold, a feed must use the SDK's math where it draws
(`argand::math::sin` in Rust, never `f64::sin`) and must take time
from the scene.

## What to assert

- **After a reading, the element shows it**: the label's text, the
  gauge's fill (count the filled cells in its row), the plot's last
  point.
- **A threshold fires once and stays** until the value has fallen below
  the band, not on every tick above it.
- **A missing reading shows the placeholder**, not zero and not the last
  value.
- **Held means held**: with the cursor stopped, later readings do not
  change the charts; returning to live shows them.
- **Every size class lays out**: the same record at 80x24, 120x36 and
  200x56 produces a frame with nothing clipped that matters.
- **Reduced motion is complete**: the same record with reduced motion
  ends on the same final frame.

## Looking is still required

A dump that matches yesterday's proves nothing changed, not that the
screen is good. When the expected dump changes on purpose, render it and
look at it before making it the new expectation
([../../argand/references/looking.md](../../argand/references/looking.md)).
