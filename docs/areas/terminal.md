# A terminal within your screen

The screen of a program: a shell, an editor, a game, or a recording of one.
The program's bytes go in, and what a person types comes out. Colors, letters,
links, wide characters, scrolling back, selecting and copying are all there.

What is not there is the program. Argand starts none and opens no
pseudoterminal: that is your application's part, and it may do so on another
machine altogether.

## In a scene

```json
{"op":"terminal-view","id":"shell","text":"\u001b[35m❯\u001b[0m make tea\r\n"}
```

Write to it with `terminal-write`, in whatever pieces the bytes arrive. A
program's bytes can end in the middle of a character. Send such a piece in
`base64`.

```json
[{"op":"terminal-write","id":"shell","text":"filling the kettle \u001b[32mok\u001b[0m\r\n"},
 {"op":"terminal-write","id":"shell","base64":"4pWu"},
 {"op":"terminal-write","id":"shell","reset":true,"text":"another program begins\r\n"}]
```

What is written comes on the screen when its transaction stands, so a refused
one leaves no trace of it. `schedule` plays a recording back at its own pace.

| Field | What it does |
| --- | --- |
| `text` | what the program wrote so far, when the element is created |
| `columns`, `rows` | the size it begins with and prefers |
| `fixed` | it keeps that size, and what has no room is cut off |
| `scrollback` | how many lines stay above the screen, 0 for none |
| `readOnly` | nothing a person does reaches the program |
| `tabLeaves` | Tab goes on to the next element in place of the program |
| `steady` | the cursor never blinks |
| `ignoreCopies` | the program may not hand over text to copy |
| `style` | `foreground`, `background`, `cursor`, the `palette` of numbered colors, `selected`, `width` |

Without `fixed` the terminal gets the size of the element, and an event says
so: the program has to be told.

Give it a `background` when you can. Without one the cursor lets through what
lies under it, and to bring that back the whole screen is painted again.

## What it tells you

| Event | Its value | In its payload |
| --- | --- | --- |
| `terminal-output` | how many bytes | `text`: write it to the program |
| `terminal-resized` | the columns | `columns` and `rows` for the pseudoterminal |
| `terminal-titled` | | `title` and `directory`, as the program says them |
| `terminal-bell` | how often it rang | |
| `terminal-copied` | how many bytes | `text`: what the program asks to copy |
| `terminal-scrolled` | how many lines above the screen, 0 at the screen | |
| `terminal-selected` | how many bytes, 0 for nothing | |

`terminal-output` holds what a person typed and also the terminal's answers:
programs ask where the cursor is, and wait for it. So send it on even when
nobody touches a key.

What a program copies is only an event. Whether it gets to a clipboard is for
you to say. No program is ever told what the clipboard holds.

## Keys and pointer

With the focus every key goes to the program, except these.

| Key or button | What it does |
| --- | --- |
| Shift with Page Up, Page Down, Home, End | scroll through what went by |
| the wheel | the same, unless the program wants the wheel |
| Ctrl+Shift+C, Super+C | copy what is selected; Ctrl+C alone is the program's |
| a drag | select; with Alt a block |
| a double or triple press | select words or lines |
| Shift with a press | go on from where the selection began |

A program that asks for the mouse gets it. Then Shift selects.

## The application's own terminal

An application that already has the bytes in C can keep the terminal itself.
Register a callback with the signature `terminal` that returns an
`ArgandTerminal`, and name it in `terminal`. The application writes to it and
takes what waits in `argand_terminal_output`; `terminal-output` then says only
how much that is.

## Snapshots

A scene's snapshot holds the screen and up to 1,000 lines above it, with their
colors and links, the title, the folder and the cursor. It does not hold what
the program asked of keys and mouse, nor the screen beneath the alternate one.
Of a terminal of the application it holds nothing.

## In an application

[`<argand/terminal.h>`](../../include/argand/terminal.h) is the terminal
without a view: bytes in, cells out, events in, bytes for the program out. It
draws nothing and needs no tree, so a console, a recorder or a test can use it
alone. `argand_terminal_line` says when a line last changed, for whoever paints
only what is new.

```c
ArgandTerminal *terminal;
argand_terminal_create(NULL, &(ArgandTerminalOptions){.size = {100, 30}}, &terminal);
argand_terminal_write(terminal, (ArgandByteView){bytes, count}, NULL);

ArgandTerminalInfo info;
ArgandCellView cell;
argand_terminal_info(terminal, &info);
argand_terminal_cell(terminal, info.top, 0, &cell);
```

[`<argand/terminal_view.h>`](../../include/argand/terminal_view.h) shows one in
a tree: `argand_terminal_view_mount`. The terminal is borrowed and may be
destroyed first, then the view is empty. Read what a person did with
`argand_terminal_view_event_decode`.

| | The terminal | The view |
| --- | --- | --- |
| Go | `NewTerminal` | `MountTerminal` |
| Rust | `Terminal::new` | `mount_terminal` |
| Python | `argand.terminal.Terminal` | `mount_terminal` |
| TypeScript | `createTerminal` | `mountTerminal` |

## What it understands

It is a terminal of the kind `TERM=xterm-256color` names, and it reads UTF-8.
Beyond that it has true color, links, the alternate screen, scrolling regions,
mouse reports, bracketed paste, synchronized updates, focus events and the
kitty keyboard's flags 1, 2 and 8.

What it does not know it leaves out as a whole, pictures among it. A broken
sequence changes nothing but this screen, however the bytes were cut.

| Setting | Stock value |
| --- | --- |
| Size | 80 by 24, at most 4,096 each way |
| Lines kept above the screen | 10,000, at most 10,000,000 |
| Bytes that wait for the program | answers stop at 65,536; typing does not |
