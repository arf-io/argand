# Code and Markdown

Your program gets text from people, from files and from machines that talk a
lot, and much of it is Markdown with code in it. These two components show it
the way it was meant: headings that look like headings, tables whose cells
wrap, code in color. The text may still be arriving. You can watch it think.

## Headers and functions

| Header | What it gives you |
|---|---|
| [`<argand/markdown.h>`](../../include/argand/markdown.h) | `argand_markdown_mount`, `argand_markdown_configure`, `argand_markdown_set`, `argand_markdown_append`, `argand_markdown_view` |
| [`<argand/code.h>`](../../include/argand/code.h) | `argand_code_mount` and `argand_code_configure` (the component), `argand_code_language_find`, `argand_code_language_at` and `argand_code_language_count` (the languages), `argand_code_next` (the colors, for a component of your own) |

Neither has a scroll of its own. Put them into a viewport, and it gives them all
the rows they ask for. Only what is in view is drawn.

```c
ArgandNodeId window, answer;
argand_viewport_mount(tree, parent, (ArgandMountOptions){.enabled = true}, (ArgandViewportOptions){.scroll_rows = true}, &window);
argand_markdown_mount(tree, window, (ArgandMountOptions){.enabled = true}, &(ArgandMarkdownOptions){.open = true}, &answer);

/* As it comes, cut anywhere: in a word, in a mark, in the middle of a letter. */
argand_markdown_append(tree, answer, piece, true);
argand_markdown_append(tree, answer, last, false);
```

In a scene document they are the elements `markdown` and `code`. An update names
only what changes, so more text is `{"op": "markdown", "id": "answer", "text":
"..."}` with all of the text so far. When it begins with the text that is there,
only what is new is read.

## While the text arrives

With `open`, what is begun at the end is shown as if it were finished: `**bo`
is strong already, and a link has its color before it has its address. A mark
that could still become anything waits. A lonely `-` may be a rule, an item or a
heading's underline, so it stays out of sight until it makes up its mind. Without
`open`, the same marks are what they are.

Blocks that are finished are not read again. Each frame on the way is the one
that the text so far would give by itself, and the last one is that of the whole
text, however it was cut.

## What is read

| | |
|---|---|
| Headings | `# One` to `###### Six`, and lines of `=` or `-` under a text |
| Paragraphs | lines flow together; two spaces or a backslash at the end of a line, or `<br>`, break it |
| Lists | `-`, `+` or `*`, numbers with `.` or `)`, `- [ ]` and `- [x]` for tasks, within each other |
| Quotes | `>`, with anything in them |
| Code | three backticks or `~~~` with a language behind them, or four spaces |
| Tables | a heading row, `|---|:-:|--:|` for the sides the columns stand at, and cells that wrap when it gets tight |
| Rules | `---`, `***`, `___` |
| In a line | `*emphasis*`, `**strong**`, `~~struck~~`, `` `code` ``, `[text](address)`, `[text][name]`, `<https://...>`, `https://...` by itself, `\*`, `&amp;` |

A picture is its description, leading to its address. HTML is shown as it is.
Whatever is no Markdown is text: nothing you feed it is an error, apart from
bytes that are not UTF-8 and more of them than `max_bytes` allows.

It follows [CommonMark](https://spec.commonmark.org/) and differs from it in
this:

- HTML is not read, only shown, so a block of it is a paragraph.
- Of the named entities it knows the ones people write, 28 of them; every
  number works.
- The name of a link counts in any case for the letters A to Z only.
- Between two blocks there is one empty row. Between items there is one where the
  text has one.

Every emphasis is a color, and the letters that go with it: strong is bold,
emphasis slanted, struck text struck, a link has a line under it and a heading
is bold. Strong inside emphasis is both. A terminal that shows no such letters
shows the colors, and so does a program that asks for `plain`.
`ArgandMarkdownStyle` has the colors, and zero is the stock one.

A table too wide for its place gives every column its share and wraps the cells.
A column keeps three cells at least; when even that does not fit, the table is
cut at the edge.

## Languages

The SDK colors C, Go, Python, Rust, TypeScript with JavaScript, JSON, shell,
YAML, TOML and SQL, under the names people write behind the backticks: `py`,
`rs`, `tsx`, `bash`. It looks for words, strings, comments and numbers and reads
no grammar, so half a program has its colors too.

A language is a few lists of words. Bring your own, and it is asked first:

```c
static const ArgandCodeLanguage pond = {
    .names = {"pond", 4}, .keywords = {"duck reed splash", 16}, .comments = {"%", 1}, .strings = {"\" \"", 3},
};
```

In a block of Markdown a name that nobody knows is plain text, for it is the
writer's word. In `code` it is refused, for it is yours.

`argand_code_next` gives the pieces of one line and what is still open at its
end. That is all an editor of your own needs.

## Limits

| Setting | Stock | What happens beyond it |
|---|---|---|
| `max_bytes` | 1 MiB | the text is refused, and what was there stays |
| `max_depth` | 16, at most 64 | deeper quotes and lists are text |
| `max_columns` | 32, at most 256 | the table is text |

An address of more than 2,048 bytes does not become a link. The time to read a
text grows with its length and not with its square, also for a text that was
made to be slow.

## Tests

[`tests/consumer/markdown.c`](../../tests/consumer/markdown.c) looks at rows and
colors, cuts a document at every byte, and runs out of memory at every request.
[`tests/consumer/code_language.c`](../../tests/consumer/code_language.c),
[`tests/consumer/code.c`](../../tests/consumer/code.c) and
[`tests/consumer/scene_markdown.c`](../../tests/consumer/scene_markdown.c) do the
rest. The four languages have a test each.
