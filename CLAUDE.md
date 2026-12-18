# Instructions for Claude

@AGENTS.md

Everything in [AGENTS.md](AGENTS.md) applies to you in full; it is imported
above. [LLMs.md](LLMs.md) is the guide to making screens and components.
What follows is specific to how you work.

## Look at what you draw

You can read images, so use that. After any change that affects a frame,
dump it, render it with `tools/render/cells2png.py` and open the PNG. Do
this at 80x24, 120x36 and 200x56, and at more than one time for anything
that moves. Do not describe a screen you have not looked at, and do not
accept "the command exited 0" as proof that a screen is right: a document
can be accepted and still draw nothing.

For interaction, drive the Gallery or Argand Stage with `--script` and dump
frames along the way. For the web page, serve `dist-site/` on a port of
your own and check that the server you are talking to is yours before you
trust a screenshot.

## Read before you conclude

Before saying the SDK cannot do something, read the header under
`include/argand/` and the field table (`scene_json --help-doc`). Most
"limits" turn out to be a field nobody looked up. When there is a real
gap, the fix belongs in the SDK, not in a workaround.

## Long builds and background work

The SDK, the applications, the WebAssembly site and four binding suites
each take minutes. Run them in the background and keep working. When you
hand part of a task to another agent, check its result yourself before you
build on it: rerun the tests it says it ran, and look at the frames it says
it looked at. An agent's "all tests pass" covers the tests it ran, which
may not be all of them.

## Verify by comparison

When you move or refactor code that draws, the frames must not change.
Dump the affected examples before and after and compare the files byte for
byte. That is how this repository's effects were moved into the SDK
without changing a cell.

## Say what is true

Report what you ran and what you observed, and keep that apart from what
you were told or expect. If something failed, say so and show the output.
If you did not finish, say what is left. If you made a mistake, say what
it was and what you did about it.

## Before you publish anything

Do not push, tag or open a pull request unless you were asked to. When you
are, check that the commit you are about to push contains what you think
it does: compare it with its parent and with your working tree first.
