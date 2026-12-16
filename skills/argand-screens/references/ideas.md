# Ideas

These are things worth trying, not patterns to follow. Each was either
built while this skill was written or follows from a field the SDK has.
Take what suits the screen and leave the rest.

## For a screen that watches something

- **The past has a colour.** When a live screen is paused or shows an
  earlier moment, change one accent role and stop the ground. Nobody
  should have to read a label to know the numbers are old.
- **One strip of time on every page.** A row at the bottom with the
  whole recording as tiny bars, events as dots above it and one bright
  line for "now". Moving that line moves every panel.
- **A dot is traffic.** On a graph of who talks to whom, a dot rides
  each edge at the pace of its rate (an edge `tip` driven by a `wave`).
- **The alert is a case, not a line.** When several things point at one
  cause, show them as one timeline with what happened in order, and the
  actions beside it.
- **Say what you cannot see.** A panel whose data needs a permission
  the program lacks says so, in the place the data would be, with the
  one command that grants it.
- **The ground is a gauge.** A weather or a sky field behind the page
  whose density follows load: calm when the machine is idle, busy when it
  is not. Keep it in the darkest roles so the page stays readable.
- **Bars that brighten as they grow** (the `bar-ink` look), so the
  tallest bar is also the lightest and the eye goes there first.

## For a screen that asks something

- **A prompt with a material** for the one place a person types: a
  command line, a search, a filter. The typing itself can be the motion.
- **The form is the sentence.** "when a [network flow] matches [...]
  then [notify]" reads better than a grid of labelled fields, and stock
  selects and checkboxes fit inside it.
- **Test the rule before saving it.** If there is history, say what the
  thing being configured would have done to it.

## For a screen that opens

- **Arrivals in reading order.** Name, then the number, then each panel,
  a tenth of a second apart. Two seconds in all; after that it is in the
  way.
- **The first screen says what it can do.** A list of what was found on
  this machine and what was not, each line arriving, is a loading screen
  that is also the truth.
- **Lettering from labels.** Block letters made of rows of full-block
  labels let the ground show between them; cell art does not.

## For a small terminal

- **Numbers before charts.** At 80x24 a row of gauges with their values
  carries more than one chart.
- **Tabs become digits.** Show the name of the page you are on and the
  numbers of the rest.

## Things the vocabulary does not have yet

At this commit `--help-doc` lists no table with columns, no heat map, no
tree map and no flame graph. Each can be drawn from stock parts for one
size (rows of labels, cell art), and each deserves a real component:
[argand-components](../../argand-components/SKILL.md) has the way to
write one and give it back.
