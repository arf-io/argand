# Giving an effect back

The terms are in CONTRIBUTING.md (tests that show it works and that it
refuses bad input, 70% coverage of what you changed, a green run of the
checks); repository-wide practice is in
[`../../argand-contributing/SKILL.md`](../../argand-contributing/SKILL.md).
This page is what an effect's pull request contains, in the order to do
it, and how to report it.

## In this order

1. **The prototype, proved.** The formula in an application, registered
   by name, frames at three sizes and several times
   ([prototype-in-an-app.md](prototype-in-an-app.md)). Keep its dumps.
2. **The SDK change.** Header, source, scene field, in the family's shape
   ([writing-one.md](writing-one.md)). The prototype's document, switched
   to the stock name, draws byte-for-byte the frames you kept.
3. **The consumer test,** in `tests/consumer/`, registered in
   `CMakeLists.txt`: every name resolves; the effect changes cells over
   time; each parameter changes the frame; an unknown name and each
   out-of-range parameter are refused; the scene field draws the same
   cells as the C call at more than one time; the help lists the names in
   the SDK's order.
4. **The checks, run:** `ctest --test-dir build`,
   `python3 tools/use_bundled_math.py --check`,
   `python3 tools/coverage.py --since origin/main --min 70`, and, if a
   public header changed, `python3 tools/generate_binding_api.py` with its
   outputs committed and the binding suites run.
5. **The starter** at the end of its group in `apps/studio/starters.json`,
   then the applications rebuilt against a fresh install and
   `ctest --test-dir build-apps`.
6. **The docs:** the row in `docs/areas/`, the paragraph, and every count
   of the family wherever it is written.
7. **The pictures:** the starter (or a small document using the name) at
   80x24, 120x36 and 200x56, each at an early, a middle and a settled or
   later time.

## The report

Say what you built, what you ran and what you saw, with numbers, and keep
what you observed apart from what you expect:

- the names added and their parameters, each with its stock value and
  range;
- the commands run and their last lines (the test's summary lines,
  "would rewrite 0 call(s) in 0 file(s)", the coverage table's last lines,
  the count of tests passed in both suites);
- the byte-for-byte comparison: which documents, which times, `cmp`
  silent;
- the pictures, named by size and time, and one sentence on each saying
  what it shows;
- what it costs (its area and cadence) and what it does under reduced
  motion;
- what you did not do, and anything you found broken on the way, with the
  smallest document that shows it.

Say that the change was written with a model if it was, and be ready to
explain the formula.
