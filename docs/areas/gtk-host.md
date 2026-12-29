# GTK host

A program written for a terminal can have a window of its own as well, without a
change to what it draws. The GTK host shows a tree in a GTK 4 window and takes
the window's keyboard, pointer, wheel, focus, resize and close input back, from
the same process. It draws the frame as the terminal presenter colours it:
Braille, block elements, sextants and box drawing as cell geometry, other
glyphs from the font you name, at whole device pixels per cell. It can
drive the tree alone (DRIVE) or show what a terminal host or a web host
publishes (MIRROR), so one program can run in a terminal, a browser and a
window at once. The application owns the loop and calls one step function.

## Headers and functions

| Header | What it gives you |
|---|---|
| [`<argand/gtk_host.h>`](../../include/argand/gtk_host.h) | `argand_gtk_host_open` (open a window), `argand_gtk_host_step` (run GTK, deliver input, tick, publish, present), `argand_gtk_host_poll_fds` and `argand_gtk_host_deadline` (what to wait on and until when), `argand_gtk_host_present_stats` (presents, changed cells, rows drawn, frame clock ticks, paints), `argand_gtk_host_close`, `argand_gtk_host_destroy` |

The library is `Argand::gtk_host`. It is built when the configure step
finds GTK 4 (`pkg-config gtk4`); turn it off with
`-DARGAND_BUILD_GTK_HOST=OFF`, and `-DARGAND_BUILD_GTK_HOST=ON` is an
error where GTK 4 is missing. A consumer's `find_package` lists
`gtk_host` among the installed components only where it can find GTK 4
itself. No other Argand library links GTK or GLib. No language binding
builds the host; its header is listed in the raw inventories as the web
host's is.

## Options

Every member of `ArgandGtkHostOptions` is a choice of the application; a zero
record gives the defaults.

| Option | Zero means | Notes |
|---|---|---|
| `title` | empty | UTF-8. |
| `mode` | DRIVE | MIRROR when another host publishes the tree. |
| `close` | REPORT | The step reports a close request and the window stays; WINDOW closes it at the end of the step. |
| `view_only`, `key_release` | input allowed, no releases | With `key_release` the tree also knows [which keys are down](keys.md). |
| `fingers` | the first finger is the pointer | Each [finger](fingers.md) is a pointer of its own, numbered on from `pointer_id`, and every pointer says what it is, how hard it is pressed and how far it went. |
| `size` | 80x24 cells | The initial window; DRIVE then follows the window, at least 1x1. |
| `cell_width`, `cell_height`, `font_size`, `font_family`, `scale` | 9x19 pixels, 14 pixel "Monospace", 1 | `scale` multiplies cell and font. |
| `matte`, `motion` | black, full motion | As the terminal host's; the matte's alpha is ignored (the window is opaque). |
| `pointer_id` | 2^62 | Clear of the web host's ids and the terminal's. |
| `wheel_scale` | 1 | Wheel steps per notch; negative inverts the wheel. |
| `paste_limit`, `no_paste_chords` | 1 MiB; chords on | A larger paste is discarded and counted, as the decoder discards it; the host reads no further than one byte past the limit (at most 1 GiB), whether the text is offered as UTF-8 or as plain text, and gives up a selection whose owner sends nothing for five seconds. `no_paste_chords` leaves Ctrl+Shift+V, Shift+Insert and Shift+middle button to the application; `argand_gtk_host_paste` pastes on request. |
| `frame_interval_us`, `idle_interval_us` | no minimum; 16666 | Pacing above the frame clock, and while the window is not shown. |
| `queue_limit`, `pump_limit`, `layout_cache` | 1024 events; 64 sources; 4096 glyphs | The cache drops what it holds when full and goes on drawing. The queue never drops an event that ends something (a release, a cancel, a focus loss). |
| `reserved_key`, `after_input`, `wake` | none | As the terminal host's callbacks; a failure drops that event only. |

## Speed

The host asks GTK's frame clock for a tick only when a frame is pending or
the tree's next update is due within one idle interval (a later one wakes
the caller's loop through `argand_gtk_host_deadline`), draws only the rows of cells that changed, and gives GTK a texture
for each row. `ArgandGtkPresentStats` counts what it did. Measured on a
shared development machine under a private Xvfb (software rendering), for
a tree whose every cell changes at every frame, at 9x19 pixels a cell:

| Cells | Window | Frames per second | Load average |
|---|---|---|---|
| 80x24 | 720x456 | 57 | 6.1 |
| 120x36 | 1080x684 | 50 | 6.2 |
| 200x56 | 1800x1064 | 20 | 6.1 |

At 200x56 the host's own drawing is about 6 ms of each frame; the rest is
GTK compositing the picture and the X server taking it, which a software
X server makes slow. GTK's `ngl` renderer under the same server gave 20
frames per second at 200x56 as well. The probe reports the same numbers: `python3 -I tests/consumer/gtk_host.py PROBE speed --speed 5 -- --scene flow --size 200x56`.

On the session's own display (Wayland or X, GTK's default renderer), for one window opened for the measurement and closed: `python3 -I tests/consumer/gtk_host.py PROBE speed --session --speed 5`. It prints the same `SPEED` line. The test suite never runs it. In an optimised build the speed test also asserts the host's own cost per frame (processor time of copying and painting, from the host's counters) stays under 16.7 ms, one frame at 60 a second, at 200x56.

## Links and copying

With `ArgandDispatchPolicy.clipboard` in the policy of a step, what the tree
copies goes on the desktop's clipboard. The window draws linked text as the
rest and opens nothing. `argand_frame_next_link` lists the links for a program
that opens them itself. See [Links and copying](links-and-copy.md).

A [picture](pictures.md) is drawn with characters here, as finely as its
`sampling` says. The Windows console host does the same.

## Example

`examples/gtk-mirror` draws a box-drawn frame, a moving Braille wave, a
block ramp and wide glyphs, and shows what was typed and where the pointer
is, from either side.

```sh
cmake -S examples/gtk-mirror -B build-gtk-mirror -DCMAKE_PREFIX_PATH="$PWD/install" && cmake --build build-gtk-mirror
build-gtk-mirror/gtk-mirror                  # the terminal, mirrored in a window
build-gtk-mirror/gtk-mirror --window-only    # a window alone
```

## Tests

Run under a private Xvfb the test starts; they skip (status 77) without
Xvfb or the X libraries. Input is sent through XTest and the picture is
read back with `XGetImage`.

| Test | What it checks |
|---|---|
| `gtk_host_unit` | Every refusal of `open` and of `step`, `close` and the statistics; no display gives `UNSUPPORTED_CAPABILITY` and leaves nothing |
| `gtk_host_render`, `gtk_host_render_small_cache` | The window's picture against the frame cell by cell: backgrounds, half and full blocks, Braille, box drawing, a wide glyph, translucent colours in linear light, text; again with a cache of two glyphs |
| `gtk_host_input` | Keys, text, the pointer and its buttons, the wheel and its scale, key release, `view_only` |
| `gtk_host_close` | The REPORT and WINDOW policies, close and destroy from a handler, idempotence |
| `gtk_host_resize` | DRIVE publishes whole cells; scale and cell options |
| `gtk_host_mirror` | A window beside a terminal host on a pseudoterminal shows the terminal's cells; focus does not fight |
| `gtk_host_lifetime` | A slow application does not starve painting (in a poll loop and in a GLib loop); the release of a cancelled press is dropped; close and destroy from the window's own handler do not touch freed memory |
| `gtk_host_speed` | Observes the frame rate of a changing window; asserts that it paints repeatedly and, in an optimised build that is not sanitised, that the host's own cost per painted frame (processor time spent copying the frame and inside the window's draw) is under 16.7 ms, one frame at 60 a second. That bounds the host's own work, not the frame rate. The CI job `gtk-speed` builds Release and sets `ARGAND_GTK_REQUIRE_OPTIMIZED`, so the group fails if its build is not optimised |
| `gtk_host_queue` | A held button or key whose release arrives with the queue full is released; a focus loss with the queue full cancels |
| `gtk_host_idle` | A far-off deadline leaves the frame clock and the loop idle |
| `gtk_host_text` | A dead key, a compose sequence and a Latin shortcut on another layout; paste from the clipboard and the primary selection, the chords and the limit |
| `gtk_host_paint` | One changed row draws one row; a full redraw looks as the reused rows; `frame_interval`, `pump_limit`, `idle_interval`; device scale 2 |
| `gtk_host_extra` | A second button while one is held; the wheel after the window moved; a key held at focus loss; a window destroyed by someone else |
| `gtk_host_example` | `examples/gtk-mirror` in its default (mirror) mode, on a pseudoterminal: its loop wakes for the tree's own updates, so the terminal is written to many times a second and not once a second |

The unit test also fails every allocation of a paint, fails the allocation inside `argand_gtk_host_poll_fds` and `argand_gtk_host_deadline` and checks that later steps still run what is ready, destroys the window from outside the host (between steps, inside a step and inside close), and opens and closes windows to see that nothing the host allocated stays live.
