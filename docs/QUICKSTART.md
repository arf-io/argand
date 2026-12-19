# Build a terminal program with Argand

Here you build Field Log, a small C program for keeping notes while you
work, and then open it up to see how it is put together. You type a note, press
Enter to save it, and go back through the ones you saved, with a guide to read
beside them. It has an input line, a list, a page that scrolls and, in the
header, a pulse that was written for this program, and those are most of the
things that an application of your own will need. The notes are gone when you
quit, because it keeps them in memory only. Teaching it to remember them makes
a good first change.
[Field Log source](../examples/field-log/main.c)

If something does not install, look at
[installation and compatibility](COMPATIBILITY.md). To write in another
language, start from the [binding guide](BINDINGS.md). If you are making a
binding yourself, the [C ABI guide](ABI.md) is for you.

## Install or unpack the SDK

You need a terminal on Linux, macOS or another POSIX system, a C compiler and
CMake 3.20 or newer. From a checkout of the SDK:

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DARGAND_BUILD_POSIX_HOST=ON
cmake --build build-release --parallel
cmake --install build-release --prefix "$PWD/argand-install"
sdk="$PWD/argand-install"
example="$PWD/examples/field-log"
```

If you have a complete release archive instead, unpack it: the SDK and the
example are both in it. The name here is the one for macOS on arm64.

```sh
archive=argand-sdk-0.3.0-darwin-arm64-complete
tar -xzf "$archive.tar.gz"
sdk="$PWD/$archive"
example="$sdk/share/argand/examples/field-log"
```

## Build the program

Copy it somewhere of its own, so that it finds the SDK you installed and not
the checkout.

```sh
cp -R "$example" ./field-log-app
cmake -S ./field-log-app -B ./field-log-build -DCMAKE_PREFIX_PATH="$sdk"
cmake --build ./field-log-build
./field-log-build/field_log
```

Type a note and press **Enter** to save. **Tab** and **Shift+Tab** move
focus between the draft, Save button, saved notes, guide and guide
scrollbar. Use **Up** and **Down** in the list and **Page Up** and
**Page Down** in the guide. In the draft, **Up** recalls a previously
submitted note and **Ctrl+Z** undoes an edit. **Ctrl+Q** quits and
restores the terminal. Pass `--reduced-motion` to keep the pulse steady.
Resize the terminal while the app is open to see the layout adapt.
Without colour, the footer names the control you are in, and while you are
in the draft it says which character you are at, counting from one.

With Python 3 and tmux you can also check it without touching it: this
drives the program in a tmux server of its own and compares the terminal's
settings before and after it quits.

```sh
python3 ./field-log-app/verify_terminal.py ./field-log-build/field_log
```

## Build your own

1. Use `find_package(Argand 0.3 CONFIG REQUIRED)` and link
   `Argand::posix_host` for the POSIX adapter. Windows applications
   can use [the Windows console host](WINDOWS-HOST.md). Link
   `Argand::argand` for the portable core with a host of your own.
2. Create an `ArgandTree`. Mount a box layout or another container, then add
   your components. Set `focusable` for keyboard controls and
   `hit_testable` for their pointer regions.
3. Create any editors before mounting their views. An editor view borrows
   its editor. Pass explicit key bindings for editing commands. Use the
   selected terminal capability report for width and output choices.
   With indexed output, supply a palette such as `argand_xterm256_palette`
   and keep its storage alive until the host closes.
4. Open the tty adapter, pass it monotonic microseconds and call
   `argand_posix_host_step`. Keep the caller's clock and polling policy
   explicit. The adapter handles input, layout at terminal resizes and
   presentation. Use tree update and input deadlines to bound the wait.
5. Drain `argand_tree_peek_intent` and decode control intents before popping
   them. The host's optional `after_input` callback lets the app apply
   actions before the next input event. Field Log copies and clears the
   draft there so each Enter saves the text preceding it, even when
   several submissions arrive together. It updates the list and progress
   and records editor history explicitly.
6. Close and destroy the host before destroying the tree. Destroy borrowed
   editors and other app-owned component state after removing their mounts
   or destroying the tree.

[Controls and runnable fixtures](CONTROL-REFERENCE.md) · [Custom component tutorial](CUSTOM-COMPONENT.md) · [API contracts](CONTRACTS.md)

## Something with water in it

Surface Lab puts a float on a small patch of waves. It works out how much
water the float pushes aside and how it rises, and shows that in a panel, a
line plot and a drawing of its own. It is in `examples/surface-lab` in the
source checkout and in `share/argand/examples/surface-lab` in a release
archive. It needs `Argand::simulation`, and prints one plain frame after as
many steps as you ask for.
