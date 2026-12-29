# Differences

What became of a text. Lines that went are red, lines that came are green, the
words that changed within a line stand out, and the long quiet stretches
between are folded away until somebody asks.

## In a scene

```json
{"op":"diff-view","id":"soup","layout":"by-width",
 "before":"4 onions\n1 spoon of butter\nStir.\n",
 "after":"6 onions\n1 spoon of butter\nStir, and wait.\n"}
```

Or give a `patch` in place of both texts, as `diff -u` and `git diff` write it,
with one file or many:

```json
{"op":"diff-view","id":"lamp",
 "patch":"--- a/lamp.py\n+++ b/lamp.py\n@@ -3,2 +3,2 @@ def evening(lamp):\n     lamp.warm()\n-    lamp.level = 40\n+    lamp.level = 25\n"}
```

- `layout` is `one-column`, `side-by-side`, or `by-width`: side by side where
  there are 100 columns. Both sides always scroll together.
- `context` is how many lines around a change stay in view; 3 if you do not say.
  `whole` folds nothing away.
- `open`, said anew, opens or folds everything at once.
- `headings` puts a row above every changed part. A patch always has them.
- `numbers: false` leaves out the line numbers. The signs `+` and `-` stay, so
  the view reads without colors too.
- `beforeSource` and `afterSource` take a text from a `rows` resource, a line to
  each row. When a row changes the view compares again.

## Getting about

Up and Down, Page Up and Page Down, Home and End select a row; `n` and `p` go to
the next and the previous change. On a heading Left folds and Right unfolds;
elsewhere they scroll sideways. Enter, Space or a click folds or unfolds a
heading and activates a line.

## What it tells you

`diff-selected`, `diff-activated`, `diff-folded` and `diff-unfolded` carry a
payload that names the place: `kind`, the line numbers `before` and `after`,
and the `file` of a patch. `diff-scrolled` carries the first row.

## In an application

[`<argand/diff_view.h>`](../../include/argand/diff_view.h) is the view:
`argand_diff_view_mount`, `argand_diff_view_configure`, `argand_diff_view_set`,
`argand_diff_view_fold` and `argand_diff_view_shown`. To change a few of the
stock colors, begin with `argand_diff_style_default`.

[`<argand/diff.h>`](../../include/argand/diff.h) is the comparison by itself,
which draws nothing:

```c
ArgandDiff *diff;
argand_diff_create(NULL, before, after, NULL, &diff);
ArgandDiffInfo info;
argand_diff_info(diff, &info);              /* info.removed, info.added */
size_t count;
argand_diff_apply(diff, 0, before, room, sizeof room, &count);   /* room holds after */
argand_diff_destroy(diff);
```

`argand_diff_create_patch` reads a patch, and `argand_diff_apply` refuses a text
it does not fit rather than guess. Bytes are compared as they are, the ends of
the lines too.

It finds the smallest set of lines to take out and put in. Where two long texts
have hardly anything in common it settles for a small one, so that the time it
takes stays in proportion to their length.

Go has `NewDiff`, `NewPatchDiff` and `MountDiff`, Rust `Diff::new`,
`Diff::from_patch` and `mount_diff`, Python `Diff`, `Diff.of_patch` and
`mount_diff`, TypeScript `createDiff`, `readPatch` and `mountDiff`.

| Setting | Stock value |
| --- | --- |
| Lines around a change | 3 |
| Bytes of a text | at most 16 MiB, `max_bytes` changes it |
| Lines of a text | at most 1,048,576 |
| Tab stops | every 4 columns |
