# Scene gallery

Four complete screens in one program: Flight Deck, Tidal Console, Orbital Review and Signal Desk. They are what you can make when you draw on the SDK's canvas yourself, dot by dot, with its colour mixing, its tweens, its input and its water waves, and they are meant to be pulled apart. The flight data and the review conversation are written into the example: the review follows a script, though you can type into it.

Build it against a complete SDK and run it in a POSIX terminal with UTF-8, braille and true colour, at least 112 columns by 36 rows.

```sh
cmake -S examples/scene-gallery -B scene-build -DCMAKE_PREFIX_PATH=/path/to/argand
cmake --build scene-build
./scene-build/argand_scenes agents
```

- F1 opens Flight Deck. Left and Right change heading.
- F2 opens Tidal Console. SDK wave samples drive the water in the background.
- F3 opens Orbital Review. Press Enter to write and submit a prompt. Click an approval, or press A or D. Click a file, or press 1 through 3, to open its diff. Escape closes the diff.
- F4 opens Signal Desk. The scope and four signal levels animate independently.
- Q exits from the scene. Ctrl+C also exits and restores the terminal.

The other examples are in the [reference by area](../../docs/areas/README.md).
