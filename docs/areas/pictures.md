# Pictures: PNG, JPEG and GIF files

The SDK reads still and moving pictures from the bytes of a file, without
another library, and shows them on the screen. A picture can be drawn at any
size, whole, filling its box, stretched or at its own size, with part of it
cut out.

## Headers and functions

| Header | What it gives you |
|---|---|
| [`<argand/picture.h>`](../../include/argand/picture.h) | `argand_picture_decode` (PNG, JPEG, GIF), `argand_picture_decode_frames` (a moving picture from still files), `argand_picture_from_pixels`, `argand_picture_info`, `argand_picture_frame_at`, `argand_picture_pixels`, `argand_picture_draw`, `argand_picture_cells` |
| [`<argand/picture_view.h>`](../../include/argand/picture_view.h) | `argand_picture_view_mount` and `argand_picture_view_set` (the component), `argand_paint_picture` and `argand_surface_picture` (inside a component of your own), `argand_picture_play` |
| [`<argand/present.h>`](../../include/argand/present.h) | `ArgandTerminalPictures`, how pictures go to a terminal |
| [`<argand/picture_ask.h>`](../../include/argand/picture_ask.h) | `argand_pictures_ask_terminal` and `argand_pictures_answered`, for a terminal host of your own |

The library never opens a file: read it yourself and pass the bytes.

```c
ArgandPicture *picture;
ArgandPictureReport report;
if (argand_picture_decode((ArgandByteView){bytes, count}, NULL, NULL, &picture, &report) != ARGAND_RESULT_OK)
    fprintf(stderr, "%s\n", report.reason);   /* "This is not a PNG, JPEG or GIF file." */
```

A picture is counted: `argand_picture_retain` adds a holder and
`argand_picture_release` removes one.

## What is read

| File | Read | Not read |
|---|---|---|
| PNG | every color type and bit depth, interlaced files, transparency, also by one named color | color profiles and gamma (colors are taken as sRGB); an animated PNG shows its still picture |
| JPEG | baseline and progressive, gray, color and four inks, every chroma layout, restart marks, the Exif orientation | arithmetic coding, 12 bits a color, lossless files |
| GIF | every frame, with local palettes, transparency, all disposal kinds, interlacing, delays and the number of repeats | text extensions |

A damaged file that still holds some of its picture shows that part, and
`report.reason` says that some is missing. Any other file is refused with one
sentence that says why.

## Limits

The size a file states is compared with the limits before memory is taken for
it. `ArgandPictureLimits` changes them.

| Limit | Stock |
|---|---|
| `side` | 16,384 pixels |
| `pixels` | 40,000,000 in one frame |
| `frames` | 10,000 |
| `all_pixels` | 1,000,000,000 drawn by all frames of a GIF, or gone over by all scans of a JPEG |
| `cache_bytes` | 64 MiB of decoded frames of one moving picture |

A file of a few bytes that states a large picture is refused too, before
memory is taken: packed data can only grow so much.

The readers are the SDK's own. It depends on no other library, a picture has
the same pixels on every platform and on a web page, and memory, limits and
errors go the SDK's way.

A moving picture keeps its file and decodes a frame when it is shown; the
first frame and the one shown last always stay decoded.

## Time

`argand_picture_frame_at` gives the frame for a time since the start and how long
it still shows, so a program wakes up only when the picture changes. A GIF
delay of 10 ms or less is played as 100 ms, as browsers do.

## Drawing

`argand_picture_draw` draws any part of a box of cells into pixels. Each output
pixel is the mean, in linear light, of what it covers; enlarged pictures are
smoothed, or with `nearest` keep whole pixels. At its own size, a picture has
eight pixels to a column, and as many to a row as keep its shape.

| `ArgandPictureLook` | Meaning |
|---|---|
| `fit` | whole (`CONTAIN`), filling the box and cut (`COVER`), filling it out of shape (`STRETCH`), own size (`NONE`) |
| `align_x`, `align_y` | -1 left or top, 0 middle, 1 right or bottom |
| `crop` | the part shown, in shares of the width and height |
| `transparency` | 0 opaque to 1 clear |
| `nearest` | whole pixels when enlarged |

## On the screen

```c
ArgandNodeId node;
argand_picture_view_mount(tree, parent, (ArgandMountOptions){.enabled = true},
                          &(ArgandPictureViewOptions){.picture = picture}, &node);
```

The component holds the picture, asks for the size that keeps its shape, and
plays a moving one, waking the tree only when the picture changes. Under
reduced motion it shows the first frame and sleeps.

`paint.sampling` says which characters it is drawn with. Quadrants are stock,
since nearly every font has them; `ARGAND_GLYPHS_FINEST` comes closest to the
picture, and `ARGAND_GLYPHS_GLOW` turns it into lights in the dark. A tree
with a glyph style of its own (`argand_tree_set_glyph_style`) draws its
pictures in that.

Where a picture is clear, what is beneath stays, letters too. Everywhere else
it takes the place of the character there.

A cell is taken to be eight pixels wide and sixteen high. A program that knows
better says so with `argand_tree_set_cell_pixels`, and circles are round again.

The characters of a picture are kept with it, so it costs little to draw
it again while other things on the screen move.

A scene inside a scene keeps its pictures, and so does a layer that is laid
down whole: at full opacity, not turned or scaled, and without a mask. What is seen through
a cut-out picture is then whatever lies beneath it now.

The frame remembers more than the characters: `argand_frame_picture` says which
part of which picture a cell shows. A host that can draw pixels finds there
what to put in the characters' place. Anything that writes to the cell, blends
it or changes its colors ends that: the cell is a character like the others.
`paint.characters`, or `"characters": true` in a scene, asks for characters
and nothing else.

## Real pixels in a terminal

Characters come first, and in a terminal that can do more the pixels follow.
Tell the terminal host to ask:

```c
options.capabilities.pictures.way = ARGAND_PICTURES_ASK;
```

The terminal is asked when the host opens, and again when its cells change size.
Until it answers, and if it says nothing for a second, pictures are characters. An answer that comes later, as
over a slow connection, still counts: the pixels follow then. Nothing is asked and no
pixels are sent unless a program sets this. `argand_picture_way_parse` takes the
way by its name, for an option of your program; the Gallery and Argand Stage have
`--pictures ask|characters|kitty|iterm|sixel`, and ask if you say nothing.

| `pictures.way` | What the terminal gets |
|---|---|
| `ARGAND_PICTURES_CHARACTERS` (stock) | characters |
| `ARGAND_PICTURES_ASK` | the best way it says it knows |
| `ARGAND_PICTURES_KITTY` | the kitty graphics protocol with placeholders: the picture is sent once, and moves, scrolls and is covered like text |
| `ARGAND_PICTURES_ITERM` | iTerm2's inline images, painted over the cells |
| `ARGAND_PICTURES_SIXEL` | sixels, painted over the cells, in at most 255 colors |

Edges are drawn to the pixel, also where a cell holds too little of the picture to make a character of it. Only a letter
that stands there keeps its cell.

A picture never holds up the rest of the screen: a step draws and sends at most
`step_pixels` of it (65,536).

**A terminal that keeps pictures (kitty).** The characters stay until all of a
picture is there. A film shows the last frame that arrived until the next one
has. The terminal holds at most `terminal_bytes` (128 MiB) at a time, a picture
of more than `most_pixels` (4,194,304) is sent smaller, and a box of more than
297 columns or rows stays characters. When the program ends, also by a signal,
its pictures are taken back.

**A terminal that does not (iTerm2, sixels).** Pixels are painted over the cells from the
top down, a step at a time, so a large picture fills in while you watch. A film
that is faster than its pixels shows parts of two frames, one above the other,
and skips the frames in between: one that fills 120x36 cells of 10 by 20 pixels
is 14 steps, so at 60 steps a second it gets four or five whole frames a second.
Raise `step_pixels` if the line and the machine can take more. Text ends the pixels of the cell it is written
in, and only the cells that need it are painted again. What is clear in the
picture is mixed with the color beneath. The last row of the screen stays
characters, because an image there can scroll it.

**Sixels have few colors.** Each picture gets its own, chosen from all over it: a
drawing in a few flat colors keeps them, and a photograph gets a fine grain
instead of bands. The terminal says how many colors it has and how large an image
may be; a large picture is sent as several, and their edges do not show. Two
things sixels cannot do: they are not enlarged, so the size of a cell must be
known to the pixel, and until it is the picture is characters. And each pixel
takes about one byte on the way, so over a slow line a film is no fun.
`--pictures characters`, or `ARGAND_PICTURES_CHARACTERS` in your own program, gives the line a rest.

tmux and screen answer for themselves and not for the terminal around them. So the
Gallery and Argand Stage ask tmux, with its own command, which terminal it is in. If
that is kitty 0.28 or Ghostty 1.0, or newer, and tmux's option `allow-passthrough` is
on, you get pixels. When the same session is open in several terminals, all of them
have to be such ones. In any other terminal pictures stay characters, unless you know
better: `--pictures kitty`. If tmux does not pass them on, the picture's place then
stays empty.

In your own program, `ARGAND_PICTURES_KITTY` with `pictures.tmux` says the same.
Argand does not ask the outer terminal through tmux. The answers would come back as
if you had typed them: Alt+\ splits the window for some people, and it is how every
answer ends.

`argand_ansi_present`, the full presentation, plain output and
`ARGAND_COLOR_MONO` always give characters, and so do the GTK and Windows hosts
and the web page.

A loop of your own sends a picture on while `argand_ansi_diff_pending` is true.
With the terminal host, `argand_posix_host_input_deadline` asks for those steps.

## In the other languages

Go, Python, Rust and TypeScript read pictures, show them, paint them inside a component of your own and give them their
pixels in a terminal. `DecodePicture`, `Picture.decode`, `Picture::decode` and `sdk.decodePicture` are where to start,
and [BINDINGS.md](../BINDINGS.md) has the rest. The programs that Argand Stage writes, in all five languages, ask
their terminal too.

## In a scene

The `image` resource holds a picture. Give it one of these:

```json
{"op": "image", "id": "photo", "base64": "iVBORw0KGgo..."}
{"op": "image", "id": "film", "loops": 0, "frames": [{"base64": "...", "durationUs": 40000}, {"base64": "..."}]}
{"op": "image", "id": "dots", "size": {"columns": 2, "rows": 1}, "pixels": ["#ff0000", "#00ff00"]}
```

A document carries the file itself and never a path, because a document can
come from someone else. The `image-view` element shows it:

```json
{"op": "image-view", "id": "view", "image": "photo", "fit": "cover", "sampling": "finest"}
```

It also takes `alignX`, `alignY`, `crop`, `transparency`, `nearest`,
`background` and `preferred`, and for a moving picture `play` (`as-file`,
`forever`, `once`, `still`), `speed`, `startUs` and `frame`. `model-view` uses
an image as its `texture`; a moving one gives its first frame.

## In Argand Stage and the Gallery

Drop a PNG, JPEG or GIF file of up to 6 MiB on Argand Stage, or type its path
at a Picture's desk, in the row "from an image file". It goes into the selected
Picture, or becomes a new one in its own shape. The screen keeps the file, so
the program you export has it too. The shelf has a photograph, a GIF that plays
and a bit of pixel art to begin with, under Pictures.

The Gallery's postcard shows what your terminal makes of all this:

```sh
argand-gallery --exhibit postcard --inside
```

Space turns to the next card. All three pictures were drawn by
[`tools/packs/harbour.py`](../../tools/packs/harbour.py), so nobody had to go to the sea.

## Tests

| Test | What it checks |
|---|---|
| `picture` | pixels of 12 small files against another reader's, time, limits, refusals, every allocation failing in turn, and drawing |
| `picture`, hostile files | ten thousand frames without a delay, frames larger than their picture, lengths and tables that are wrong, sizes no file that short can fill, scans that never end, and each of the 12 files cut off at every length |
| `picture_fuzz` | 60,000 damaged files: each is read or refused, within a bound on memory |
| `picture_view` | the characters of each glyph style, clear and translucent parts, what ends a picture in a cell and what leaves it, what is seen of a box larger than the screen, every allocation failing in turn, playing, reduced motion, and the size it asks for |
| `frame_pictures` | the numbers a frame's cells keep for the pictures they show, and that what is no longer shown is let go of |
| `picture_write` | the PNG writer: files of many shapes, read back |
| `sixel` | the sixel writer: read back pixel by pixel, whole and in pieces, with few colors, many and too many, and clear parts |
| `picture_ask` | the answers of 27 terminals, whole and in pieces, late ones, and silence |
| `present_pictures` | a terminal that keeps pictures and one that does not: every cell's pixels, films, limits, lost writes, memory that runs out, taking back |
| `pictures_terminal` | the terminal host in a pseudo-terminal, read by a separate program in Python: asked, named, late, silent, and ended by a signal, with kitty's protocol, iTerm2's and sixels, few colors, small images, and another font while it runs |
| `pictures_tmux` | the same picture through a real tmux, 3.3 or later, into that terminal; skipped where there is none |
| `scene_picture` | the `image` resource and the `image-view` element, and what they say about what they cannot use |
| `gallery_pictures`, `gallery_postcard` | the postcard and the hall in terminals that speak each of the three ways, in one that says nothing, and in characters |
| `player_copy` | the player in C on a terminal that has pixels: it gives them, and takes them back; `apps/players/copy_test.py` does the same with the players in Go, Rust and Python |
| `studio_photos` | files dropped on Argand Stage and typed at its desk, bad ones among them, saved, exported and drawn by the exported C program |

`tests/consumer/picture_files.py` makes the small files again (it needs Pillow).
