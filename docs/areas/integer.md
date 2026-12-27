# The integer core

The haze, a drifting starfield and the 36 stock text transitions, in cells and
in pixels, with no floating point, no allocation and no C library: for places
where Argand itself cannot run, such as the Linux kernel console and a UEFI
boot menu. The floating-point renderer stays the definition of the look. The
transitions whose letters leave their place (`path` in
`ArgandTextTransitionInfo`) are not in it.

Sources: `src/integer/` (`argand_integer.h` is the whole interface), with
`argand_integer_port.h` for the few things a host must supply and `gentab.c`,
which writes the tables at build time.

## What it offers

| Function | Draws |
|---|---|
| `argand_int_sky_init` | nothing; checks the options and builds the colour ramps into the caller's `ArgandIntSky` (36 KB) |
| `argand_int_haze_cells`, `argand_int_haze_pixels` | the haze, a band of rows at a time; pixels at every pixel or every 2, 4, 8 or 16 |
| `argand_int_stars_cells`, `argand_int_stars_pixels` | stars and their braille trails over it |
| `argand_int_text_init`, `argand_int_text_pose` | nothing; a transition over the caller's placed code points |
| `argand_int_text_cells`, `argand_int_text_pixels` | the text at a moment; in pixels with the console's own bitmap font |

Not here: every other sky and backdrop layer, weather and components; `SOURCE_PAINT` and
`ink_at`; bold, italic, underline and links; grapheme layout (the caller places
the code points).

## Limits and bounds

Every function checks its arguments; a refused call writes nothing. The sizes,
counts and the longest time are the `ARGAND_INT_MAX_*` of the header, and they
bound the work of one call. No function needs more than 1024 bytes of stack for
its own frame, and the deepest chain stays within 2048 bytes (1128 by gcc -O0,
928 by -O2), the console font's callback not counted.

## How close it is

`tests/consumer/integer_compare.c` and `integer_text_compare.c` draw the same
frames with Argand and with the core:

- haze and star cells: the same glyphs, every colour channel within 1;
- haze pixels: within 1 at step 1 and 4, within 2 at step 8;
- text cells: the same glyphs, every channel within 2 (1 measured), but for a
  cell in 20000 changed cells that is Argand's own cell less than 2 us earlier
  or later, at the edge of a glyph's step from one cell to the next.

Star pixels have no counterpart in Argand's cells and are checked for place:
every Argand star has a lit pixel, and no pixel lies off a mark.

## Licence

The files in `src/integer`, and the tables generated from them, are licensed
`GPL-2.0-only OR Apache-2.0`, as you choose, so that they can be part of the Linux
kernel. The rest of Argand is under the Apache License 2.0 alone: do not copy
code of others, or from `src/fdlibm` and shadyterm's parts, into this folder.

## Building it

CMake builds `argand_integer` on 64-bit hosts. A host outside the tree compiles
`color.c`, `sky.c`, `text.c` and the generated `argand_integer_tables.h`; on
UEFI it supplies nothing else, in the kernel the stack protector's symbols are
the kernel's own.

```sh
cmake -S . -B build && cmake --build build -j4
ctest --test-dir build -R integer
python3 tools/integer_check.py --source src/integer --tables build/integer \
        --kbuild /usr/lib/modules/$(uname -r)/build      # also by Kbuild; nothing is loaded
```

`integer_cost` prints the time of a frame. Haze in pixels is the dear part:
use a large `step`, draw in bands on several processors, or draw it once and
move only stars and text. Both pixel functions read the surface they blend
into, so draw into ordinary memory and copy to the screen.
