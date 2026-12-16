# Tests

## Where they live

- `tests/` and `tests/consumer/` are the library's tests, registered in
  the root `CMakeLists.txt` (`add_test`). A consumer test is a C program
  that uses only the public headers, as an application would.
- `apps/gallery/test/` and `apps/studio/test/` are scripted tests of the
  applications: a script of steps drives the program and frames are
  dumped along the way.
- `tests/consumer/binding_replay` and each binding's own suite check
  that the four languages agree with C.
- `tools/scenes/check_documents.py` compares the example scene documents
  with the C examples they describe.

## A consumer test, in outline

Read one of the kind you are adding before you write yours
(`tests/consumer/sky.c` for an effect, `tests/consumer/component.c` for
a component, `tests/consumer/scene_pack.c` for packs). They share a
shape:

1. **It resolves.** Every name the header lists can be created.
2. **It draws.** Rendering changes cells; an effect that draws nothing
   passes no test.
3. **Options matter.** A parameter changed gives a different frame.
4. **It refuses.** An unknown name, an out-of-range option and (where it
   allocates) a failed allocation each return an error and leave nothing
   behind.
5. **The scene field equals the C call.** The frame from the scene
   command is the frame from the C function, cell for cell.

Both halves are required: a positive test alone does not show that bad
input is refused, and refusing is part of the contract.

## A screen's tests

A screen is held to the same standard in the form that fits it: a
scripted test that drives it and checks what changed, and pictures at
80x24, 120x36 and 200x56. Scripts are lines such as `wait 500`,
`key enter`, `text hello`, `click X Y`, `dump out.cells`.

## What tests may not do

Use the network, or depend on the machine's name, its clock or its
locale. Time comes from the test; data comes from the test.
