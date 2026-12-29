# Links and copying

Point at a word, click, and a page opens. Drag over a line in a prompt or an
editor, press Ctrl+C, and it is on the clipboard. People expect both of a page
and are pleasantly surprised to find them in a terminal. In Argand a link is
one more word beside the text, and copying is one switch.

## Links

```json
{"op":"label","id":"docs","text":"Read the docs","foreground":"#8ab4f8","link":"https://example.org/docs"}
```

- `link` works on `label` and `text-effect`, on a span of its text, and on
  the title of a `panel` or a `window`. A `table` takes `links` beside the
  `cells` of a row: one address per column, empty for nowhere. A table that
  reads its rows through `readRow` reads their addresses through `readLinks`.
- An address is printable ASCII without spaces. Anything else is refused,
  because an address goes to the terminal as it is written. Write a space as
  `%20`.
- A link looks like nothing in particular. Give it the color you like; a table
  has `linkForeground` for its linked cells.

In C a link is the state of the pen, whatever you write with:

```c
argand_paint_link(paint, address);      /* from here on it leads somewhere */
argand_paint_glyph(paint, at, glyph, 1, ink);
argand_paint_link(paint, (ArgandByteView){0});
```

`argand_frame_link` and `argand_surface_link` do the same for a frame and for
a surface, `ArgandLabelOptions.link` for a label and `ArgandTableOptions.links`
for a table. The link belongs to the glyph. It goes where the glyph goes,
through panels, transitions and other trees, and disappears with it.
`ArgandCellView.link` tells you where a cell leads, and
`argand_frame_next_link` walks through all of them in reading order.

## Copying

With `ArgandDispatchPolicy.clipboard` the usual keys work in prompts and in
editors, and in every component of yours that answers them:

| Key | What it does |
|---|---|
| Ctrl+C, Ctrl+Shift+C, Ctrl+Insert, Super+C | copies the selection |
| Ctrl+X, Ctrl+Shift+X, Shift+Delete, Super+X | cuts it |
| Ctrl+V, Ctrl+Shift+V, Shift+Insert, Super+V | pastes |
| Ctrl+A, Super+A | selects everything |

A component sees such a key first and may use it for something else. Only a
key that nobody used becomes `ARGAND_EVENT_COPY`, `ARGAND_EVENT_CUT` or
`ARGAND_EVENT_SELECT_ALL` for the focus. Editors and prompts answer all three.
A color picker copies its color. Your own component answers with
`argand_event_copy(context, text)` and consumes the event.

Ctrl+C has a second job: it ends programs. Reserve it in the policy and it
does both. With something selected it copies; with nothing selected it is
yours, as before.

`argand_tree_copy` copies without a key, for a Copy button.
`argand_tree_copied` is the program's own clipboard, which works even where
the terminal keeps its clipboard to itself. `argand_editor_set_private` keeps
a password from being copied at all.

## Where it works

Both are off until you ask, because the program knows best what its terminal
can do. `ArgandPosixTerminalReport.extensions` says whether the terminal is of
a family that knows such things:

```c
ArgandPosixTerminalReport terminal;
argand_posix_terminal_probe(0, 1, NULL, &terminal);
terminal.capabilities.links = terminal.capabilities.clipboard = terminal.extensions;
```

| Host | Links | Copying |
|---|---|---|
| POSIX and Windows terminals | sent as OSC 8; the terminal shows and opens them | sent as OSC 52; the terminal decides whether to take it |
| Browser ([web host](web-host.md)) | `links`: the pointer shows the address, a click opens it in a new tab | `clipboard`: to the browser that copied, and to no other |
| GTK window | not opened; `argand_frame_next_link` lists them | to the desktop's clipboard |

A terminal that does not know OSC 8 shows the text alone. A terminal need not
say whether it took a copy, so `ArgandPosixStep.copied` is honest about it:
`SENT`, then `TAKEN` when the terminal says that programs may write its
clipboard, or `UNSURE` when it does not. tmux keeps both to itself until its
settings say otherwise: `set-clipboard on` passes a copy on, and
`terminal-features` with `hyperlinks` for the terminal outside passes links on.
The library never asks a terminal what its clipboard
holds.

## Limits

| Setting | Zero means | What happens beyond it |
|---|---|---|
| `ArgandTerminalCapabilities.link_bytes` | 2083 | the text is shown without its link |
| `ArgandPosixHostOptions.clipboard_bytes` | 74,994 | nothing is sent, and the step says `TOO_LONG` |
| `ArgandWebHostOptions.link_bytes` | 2083 | the text is shown without its link |
| `ArgandWebHostOptions.page_link_bytes` | 262,144 for one screen | the links that do not fit are plain text |
| `ArgandWebHostOptions.clipboard_bytes` | 1,048,576 | nothing is sent, and the step says `TOO_LONG` |

## Good manners

- A program may show what somebody else wrote. A host that opens an address
  itself takes only the kinds it knows. The web host's page opens `http`,
  `https` and `mailto` and leaves the rest alone.
- Pasted text is text. With the switch on, editors and prompts drop the
  control characters in it and turn its line ends into line feeds, or into
  spaces where there is one line.

## Headers

| Header | What it gives you |
|---|---|
| [`<argand/clipboard.h>`](../../include/argand/clipboard.h) | `argand_clipboard_key`, `argand_tree_copied`, `argand_tree_copy`, `argand_tree_takes_text`, `argand_clipboard_to_terminal`, `ArgandCopyStatus` |
| [`<argand/frame.h>`](../../include/argand/frame.h) | `argand_frame_link`, `argand_frame_next_link`, `ArgandCellView.link` |
| [`<argand/paint.h>`](../../include/argand/paint.h), [`<argand/surface.h>`](../../include/argand/surface.h) | `argand_paint_link`, `argand_surface_link` |
| [`<argand/component.h>`](../../include/argand/component.h), [`<argand/event.h>`](../../include/argand/event.h) | `ArgandDispatchPolicy.clipboard`, `argand_event_copy`, `ArgandDispatchResult.copied` |

Go, Python, Rust and TypeScript link text and table cells, list the links of a
frame, and copy; [BINDINGS.md](../BINDINGS.md) has their names. The callback
that reads a table's links, and the hosts for a browser and a GTK window, are
for programs in C.

## Tests

| Test | What it checks |
|---|---|
| `links` | Addresses taken and refused; links that survive colors, layers, panels and other trees; labels, tables, rich text and scene documents; the bytes a terminal gets, whole and in differences; the limit; twenty thousand addresses one after the other |
| `clipboard` | Every key and its near misses; copying, cutting and pasting in one line and in many; a private document; a policy that reserves Ctrl+C; a component that shows another tree; the color picker; the bytes a terminal gets; nothing changed while nobody asked |
| `clipboard_terminal` | A program on a pseudoterminal that answers, stays silent or answers late: what it is sent, and what each step says of it |
| `web_host_wire`, `web_host_page` | The browser's copy and links on the wire, and the page that shows them |
