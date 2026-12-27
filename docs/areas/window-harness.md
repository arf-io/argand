# Window harness

Write one program and choose on the command line where it appears. The app kit's
window harness shows a tree in a native GTK 4 window and takes the window's
keyboard, text, pointer and wheel input back. One
executable runs in a terminal (`--tui`, the default), in a window
(`--gui`), in both at once (`--tui --gui`), in browsers (`--serve`,
`--web-only`) and headless (`--script`, `--dump`, `--record`). The window
shows the cells a truecolor terminal shows: 24-bit colour, wide glyphs,
and Braille, block elements, sextants and box drawing drawn as cell
geometry with the rules of the [web host](web-host.md)'s page, so they do
not depend on the fonts installed.

The harness is part of the app kit in `apps/kit`, not of the SDK's
libraries. The kit links GTK 4 itself and does not use the SDK's
[GTK host](gtk-host.md), which is the one SDK library that links GTK or
GLib.

## Headers and functions

| Header | What it gives you |
|---|---|
| [`kit_run.h`](../../apps/kit/kit_run.h) | The run session: `argand_kit_run` (open, loop, close), `argand_kit_run_open` and `argand_kit_run_step` for an application that owns its loop, `argand_kit_run_attach` and `argand_kit_run_detach` for a harness at run time, `argand_kit_run_available` (the harness kinds this build can open), `argand_kit_run_last_origin` (which harness the last input came from) |
| [`kit_glib.h`](../../apps/kit/kit_glib.h) | `argand_kit_run_glib_source`: the run as a `GSource`, for an application with its own GLib loop |
| [`kit_harness.h`](../../apps/kit/kit_harness.h) | The interface a harness implements, for a host the kit does not have |
| [`kit.h`](../../apps/kit/kit.h) | `argand_kit_app_run`, the simpler entry point the Gallery, Argand Stage and the front page use; it takes the same flags |

The library is `ArgandKit::kit`. Its build option is `ARGAND_KIT_GUI`:

| `ARGAND_KIT_GUI` | Meaning |
|---|---|
| `AUTO` (default) | Build the window harness when `pkg-config` finds `gtk4`. |
| `ON` | The same, and stop with an error when it does not. |
| `OFF` | No window harness and no GTK. |

Without the harness the kit builds as before, `kit_glib.h` is not
installed, and `--gui` is refused with the message "--gui is not
available: this build has no window harness (GTK 4 was not found)" and
exit status 1.

## One tree, several hosts

Each step has one driver. With a terminal, the POSIX host ticks and
publishes the tree, and the window presents what it published; the
terminal's size is published, and the window scales that frame to fit,
letterboxed in the matte. With a window and no terminal, the run ticks and
publishes, and the window's size in cells is published. The window's
frame clock paces the steps, so motion advances once per frame the window
shows; when the window is hidden and its clock stops, the run falls back
to its own 60 Hz deadline after two frame periods. Under GLib the run is a
source below GTK's redraw priority, so a step slower than a frame does not
keep the window from painting. A run stepped by an application with a loop
of its own and no GLib loop gets the window's events another way: each
step takes the GLib events that are pending, up to a bound, before it
delivers the window's input, so the window paints, ticks its frame clock
and takes input under that loop too.

Input from the window is queued and delivered at the start of the next
step, so the tree is touched only inside a step. Keys arrive as the
terminal's do: arrows, Home, End, Page Up and Down, Insert, Delete, Tab,
Enter, Escape, Backspace, the keypad and F1 to F12 as named keys, and
printable keys with their text. The pointer is id 1 at the cell under it,
and one wheel notch is one step of the wheel at the cell the pointer was
last over. Hooks see which harness an input came from
(`ArgandKitOrigin`).

With `key_release` in `ArgandKitAppOptions` or `ArgandKitRunOptions` the
program also hears when a key is let go, and its tree knows
[which keys are down](keys.md). A script then says `key w down` and later
`key w up`; `key w` alone is both.

With `fingers` each [finger](fingers.md) on the window and in a browser is a
pointer of its own, and a script says `finger 1 down 10 5`, `finger 1 move 12 5`,
`finger 1 up 12 5` or `finger 1 gone`.

Two rules keep a terminal and a window from undoing each other:

- The terminal is not asked for focus reports while a window is part of
  the run, as it is not beside a web mirror: the terminal loses focus each
  time the user clicks into the window, and its focus loss would cancel
  the window's press and clear the tree's focus. A terminal opened before
  the first window is reopened without focus reports at the end of the
  step that attaches the window.
- When the terminal closes (lent to a child process, detached, or failed)
  the tree cancels every press, the window's too. The window counts its
  buttons as the tree received them and does not deliver the release of a
  cancelled press.

`--gui` is refused together with `--serve` and `--web-only`.

## Checking what the window shows

`ARGAND_KIT_GTK_CAPTURE=FILE.png` renders the window through GTK's own renderer
once a second after the first frame is shown, and once more as the window
closes. A `%d` in the name numbers the images (`000`, `001`, ...).
Together with `--dump`-style cell files this checks a window with no one
looking at a screen; `kit_window` does exactly that.

## In an application

Build and install the SDK, then the kit, then link the kit:

```sh
cmake -S . -B build -DARGAND_BUILD_POSIX_HOST=ON && cmake --build build -j
cmake --install build --prefix "$PWD/install"
cmake -S apps/kit -B build-kit -DCMAKE_PREFIX_PATH="$PWD/install" && cmake --build build-kit -j
cmake --install build-kit --prefix "$PWD/install"
```

```cmake
find_package(ArgandKit 0.1 CONFIG REQUIRED)
target_link_libraries(hello PRIVATE ArgandKit::kit)
# ArgandKit_HAVE_GTK is true when the installed kit has the window harness.
```

```c
#include "kit_run.h"

int main(int argc, char **argv)
{
    ArgandTree *tree = NULL;
    /* ... argand_tree_create, mount the components ... */
    const ArgandKitRunOptions options = {.name = "hello", .tree = tree, .matte = {10, 10, 16, 255}, .size = {40, 4}};
    const int status = argand_kit_run(&options, &argc, argv);   /* hello --gui opens a window */
    argand_tree_destroy(tree);
    return status;
}
```

An application with its own GLib loop opens the run with `argand_kit_run_open`
and attaches `argand_kit_run_glib_source(run)` to its context instead of calling
`argand_kit_run`.

From Rust, the binding's `kit` feature declares the run session in
`argand::raw` and links the installed kit. An application that owns its
loop opens the run over its tree with `argand_kit_run_open`, waits on
`argand_kit_run_poll_fds` until `argand_kit_run_next_deadline`, and calls `argand_kit_run_step`
until `argand_kit_run_done`; with a window, each step takes the window's pending
events itself, so no GLib loop is needed. `argand_kit_run_available` says whether this build has the
window; where it does not, `argand_kit_run_open` with `ARGAND_KIT_HARNESS_GUI` returns
`ARGAND_RESULT_UNSUPPORTED_CAPABILITY`, and with no display
`ARGAND_RESULT_TRANSPORT_FAILED`. The binding's `tests/kit.rs` runs a tree
headless and reads its cells back from `--dump`.

## Example

Every application in `apps` takes `--gui`:

```sh
cmake -S apps -B build-apps -DCMAKE_PREFIX_PATH="$PWD/install" && cmake --build build-apps -j
./build-apps/gallery/argand-gallery --gui
./build-apps/gallery/argand-gallery --tui --gui --exhibit oblique
```

## Tests

| Test | What it checks |
|---|---|
| `kit_run` (applications) | On a pseudoterminal: one tick and one publish per step, signal dispositions restored, harnesses attached and detached, focus reports asked for in a terminal alone, keys and reserved keys with their origin, the clipboard (OSC 52), URL refusal, lending the terminal to a child and taking it back, headless counts, and every refused flag combination, including `--gui` in a build without GTK |
| `kit_window` (applications, builds with GTK 4) | Under its own Xvfb: the captured window against the frame's cells (size, the background of every cell, block elements and Braille by pixel position, wide glyphs, text not blank); keys, pointer and wheel sent through XTest reach the tree with the window as their origin; the same capture and input when the application steps the run from a loop of its own, with no GLib loop (`kit-probe --own-loop`); closing the window ends the run; `--tui --gui` shows the same backgrounds and glyphs in the terminal and the window, translucent cells included; a terminal focus-out beside a window cancels nothing; the terminal lent while a window button is held; the Oblique Sky moves from capture to capture. Skips (status 77) without Xvfb, libX11 or libXtst |
