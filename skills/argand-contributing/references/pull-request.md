# Writing it up

## A pull request

It needs three things, and stays open for help until it has them:

1. tests for what changed, positive and negative;
2. at least 70% line coverage of the code added or changed, with the
   last lines of `tools/coverage.py` pasted in;
3. a green run of the checks, linked.

Say also:

- **What it is and why**, in two or three plain sentences.
- **How it was made.** Written by a person, with a model, or wholly by
  one: say which. That is asked of everyone and held against no one.
- **What you ran and what you saw, with numbers**: "119 of 119 tests",
  "coverage 84% of changed lines in src/sky.c", "rendered at 80x24,
  120x36 and 200x56 at 0, 1.5 and 4 s". Attach the pictures for anything
  visible.
- **What you did not do** and what is unfinished.

Keep what you observed apart from what you infer. If a test fails, show
its output. A short true report is worth more than a long confident one.

Small is fine. A one-line fix with a test is a good pull request.

## A bug report

Open an issue at <https://github.com/arf-io/argand/issues> with:

- the commit (`git rev-parse --short HEAD`), the system, and the
  terminal if it matters;
- the smallest scene document or C program that shows it. A document is
  the best reproduction: anyone can run it;
- the command you ran, what you expected and what you got: the runner's
  message, or the `--dump` file and a picture rendered from it;
- for a crash, the output of a build with `-DARGAND_SANITIZE=ON`;
- what you have ruled out.

If you are not sure it is a bug, say so and file it anyway. A gap you
worked around is worth an issue too: the next person will meet it.

## Before you publish anything

Do not push, tag or open a pull request unless you were asked to. When
you are, compare the commit you are about to push with its parent and
with your working tree first, so it holds what you think it does and
nothing else.
