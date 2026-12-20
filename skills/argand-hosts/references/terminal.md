# Terminal hosts

The POSIX host (`<argand/posix_host.h>`, CMake component `posix_host`,
target `Argand::posix_host`) and the Windows console host
(`<argand/windows_host.h>`). Facts about the POSIX host are from the
header and `src/posix_host.c` at this commit, and the behaviour marked
"observed" was run on macOS arm64 with tmux 3.8. The Windows host was not
run; that section is from `docs/WINDOWS-HOST.md` and the header.

Contents:

- Probe first
- Open
- What a step does
- The loop around the step
- Presentation and tuning
- Leaving: every way out
- Redirected output: the presenter without a host
- tmux and SSH
- How the repository checks a real terminal
- The Windows console host
- Models to copy

## Probe first

`argand_posix_terminal_probe(input_fd, output_fd, hints, &report)` inspects the
descriptors and the environment. It changes no tty state and sends no
query. `NULL` hints read `TERM`, `COLORTERM`, the locale (`LC_ALL`, then
`LC_CTYPE`, then `LANG`) and `NO_COLOR`. What it decides
(`argand_posix_terminal_probe` in `src/posix_host.c`):

- **interactive**: `TERM` starts with a known family (`xterm`, `screen`,
  `tmux`, `rxvt`, `alacritty`, `foot`, `kitty`, `wezterm`, `konsole`, `st`,
  `putty`, or the basic `ansi`, `vt100`, `vt102`, `vt220`, `linux`,
  `cygwin`) and the output is a writable tty. A family name followed by
  `-` matches too, so `xterm-kitty` counts as `xterm` (read from
  `family_list`, not run); `dumb` and unknown names are not interactive.
- **host_available**: interactive, and input and output are the same
  terminal. `argand_posix_host_open` needs this.
- **colour**: truecolour when `COLORTERM` is `truecolor` or `24bit`, or
  `TERM` ends in `-direct` or `-truecolor`; indexed when `TERM` ends in
  `-256color`; otherwise monochrome. `NO_COLOR` set and non-empty, or a
  non-interactive output, gives monochrome.
- **utf8**: the locale's encoding is `UTF-8` or `utf8` (any case).
  `en_US.UTF_8`, with an underscore, is not, and then every glyph outside
  ASCII is drawn as `?` (observed: the progress bar of a test screen came
  out as a row of `?`).
- **glyphs** (`ARGAND_GLYPH_SET_HALF_BLOCKS`, `ARGAND_GLYPH_SET_BRAILLE`):
  UTF-8, and either not interactive or a family from the first list.
- **pointer, bracketed_paste**: the host is available and the family is
  from the first list.
- **width**: ambiguous-width characters one column, emoji two.

The report is a suggestion. `posix_host.h` says the caller can override it,
and the applications here do: `gallery/native/main.c` forces pointer and
bracketed paste on. A `--color` or `--ascii` flag of your own is the place
to let a user correct a wrong guess.

## Open

`argand_posix_host_open(tree, now, allocator, &options, &host)`.
`ArgandPosixHostOptions` holds the descriptors, the capabilities, the `matte`
(the colour under transparent cells), the `palette`, the input decoder
options, the `motion` policy, `output_timeout_ms`, the switches
`alternate_screen`, `hide_cursor`, `report_focus`, `catch_signals`, and three
callbacks: `reserved_key` (a reserved chord was pressed), `after_input`
(after each dispatch; may drain intents and change the tree) and, set with
`argand_posix_host_set_after_resize`, a resize callback.

Open refuses:

- capabilities that are not interactive (`ARGAND_RESULT_UNSUPPORTED_CAPABILITY`)
  and input and output that are not one terminal;
- **indexed colour without a palette** (`ARGAND_RESULT_INVALID_ARGUMENT`,
  `argand_ansi_capabilities_valid` in `src/present_internal.h`): an
  interactive indexed presenter needs 1 to 256 opaque entries. Fill them
  with `argand_xterm256_palette`, or pass a terminal's own palette, or only 16
  entries for a 16-colour terminal;
- a second open host in the same process (`ARGAND_RESULT_WRONG_PHASE`).

Then it saves the terminal settings and puts input in raw mode with
signal keys off (`ISIG` cleared), so Ctrl+C, Ctrl+Z and Ctrl+\ arrive as
key events and never as signals. It makes the output non-blocking and
enables, as asked: the alternate screen (`?1049`), a hidden cursor
(`?25`), focus reports (`?1004`), bracketed paste (`?2004`), and SGR
pointer reporting with button tracking (`?1002`, `?1006`). With
`catch_signals` it handles `SIGINT`, `SIGTERM`, `SIGHUP` and `SIGQUIT`.

## What a step does

`argand_posix_host_step(host, now, &policy, &step)` with a time no earlier than
the last (`ARGAND_RESULT_OUT_OF_RANGE` otherwise), in this order:

1. Tick the tree at `now` with the host's motion policy.
2. Read the terminal size (`TIOCGWINSZ`). On a change: publish at the new
   size, forget what the screen shows, dispatch `ARGAND_EVENT_RESIZE`, and run
   the resize callback.
3. Read whatever input is waiting, without blocking, decode it and dispatch
   each event with `policy`. Pointer events are dropped when
   `capabilities.pointer` is off and paste when `bracketed_paste` is off.
   Reserved chords go to `reserved_key`; every dispatch is followed by
   `after_input`.
4. Publish if anything is invalid, and present if it published or resized.

`ArgandPosixStep` reports the `size`, `input_events`, `resized`, `presented`,
and `signal_number`. A processing failure or a caught signal closes the
host before the step returns; `cleanup_result` says whether the restore
worked.

There is no `SIGWINCH` handler. The size is read at each step, so a
program that sleeps for seconds notices a resize seconds late.

## The loop around the step

Your loop owns the clock and the waiting:

```c
const ArgandTimeUs epoch = monotonic_us();
while (!quit) {
    const ArgandTimeUs now = monotonic_us() - epoch;
    /* advance your model or scene to now, invalidate what changed */
    ArgandPosixStep step;
    if (argand_posix_host_step(host, now, &policy, &step) != ARGAND_RESULT_OK) break;
    if (step.signal_number) break;              /* the host is already closed */
    /* poll stdin until: the next frame, argand_posix_host_input_deadline (a lone
       Escape), or argand_tree_next_update(tree) (an animation's next frame) */
}
```

`examples/field-log/main.c` (`wait_input`) waits on the tree's next update
and the input deadline, and at most 50 ms "to observe resize".
`gallery/native/main.c` waits 16 ms while playing and 250 ms when idle.
`apps/kit/kit_run.c` waits for the next beat (`apps/kit/kit_pace.h`), sixty a
second where the pictures can keep it.

## Presentation and tuning

An open host presents differentially: each frame is one write of only the
cells that changed, bracketed by synchronized output (DEC 2026), so a
terminal that supports it shows whole frames. `argand_posix_host_tune(host,
&tuning)` changes that while open:

- `present = ARGAND_POSIX_PRESENT_FULL`: clear and repaint every frame (still
  one write);
- `unsynchronized = true`: no DEC 2026 brackets; set it in tmux
  (`getenv("TMUX")`), which paints its whole pane again at the end of a
  bracketed frame, however little changed;
- `hover = true`: report pointer motion with no button held (`?1003`
  instead of `?1002`), when `capabilities.pointer` is set;
- `color_tolerance = 1`: while the picture moves, leave a cell that is one
  level of 255 from what it shows. A sky or a slow fade is then a half to a
  third of the bytes. The exact colors are written once nothing has been
  drawn for a quarter of a second. At most 8; zero is exact.

Every call also makes the next frame a full repaint; call it after anything
else wrote to the terminal. `argand_posix_host_present_stats` gives the frames,
bytes and changed cells written since open. Below the host, the same
machinery is public: `ArgandAnsiDiff` with `argand_ansi_diff_present` and
`argand_ansi_diff_set_tolerance` in `present.h`.

Call the host on an even beat, sixty times a second or a whole fraction of
it. Where a picture takes longer than that to draw or to write, use every
second or third sixtieth for all of them: pictures that come after 16, 40
and 16 ms are seen to stop and go, and ones that come every 33 ms are not.
Inside tmux keep the bytes low. It drops what it cannot pass on to its
client and then shows nothing for a tenth of a second.

## Leaving: every way out

`argand_posix_host_close` is idempotent. It closes an unfinished synchronized
frame, resets attributes, turns the modes off in reverse order, restores the
terminal settings, the output flags and the previous signal handlers, and
dispatches a host cancellation to the tree. `argand_posix_host_destroy` closes
and frees.

What restores the terminal:

- your quit key, then `close` or `destroy`;
- a caught signal: the step closes the host and reports `signal_number`;
  exit after it. The Rust and Python players and `examples/signal-c` exit with
  `128 + signal`; `argand_kit_app_run` (the C player, the Gallery, Argand Stage)
  returns 0;
- a processing failure inside a step.

What does not: a crash, `abort()`, `_exit()`, `kill -9`, or leaving `main`
without closing. The host installs no `atexit` handler. In a binding, put
the close where unwinding reaches it: the Rust player wraps the host in a
type whose `Drop` destroys it and prints a panic message after the restore;
the Python player closes it in `finally`; the Go player (which drives the
terminal itself) restores on quit keys, signals, end of input, an error and
a panic, per its README.

Observed here, a scene document on the POSIX host inside tmux, checked with
`tmux display -p '#{alternate_on} #{cursor_flag}'`:

| Way out | While running | After | Exit status |
|---|---|---|---|
| `q` (a key handled by the program) | `1 0` | `0 1` | 0 |
| Ctrl+C (arrives as a key) | `1 0` | `0 1` | 0 |
| `kill -TERM` (caught signal) | `1 0` | `0 1` | 143 |

## Redirected output: the presenter without a host

When the probe says `host_available` is false (output to a file or a
pipe, no terminal on input), do not open the host. Present the frame
yourself:

```c
ArgandAnsiPresenter presenter = {.capabilities = report.capabilities,
                             .write = file_write, .write_context = stdout};
const ArgandFrameSink sink = {.context = &presenter, .present = argand_ansi_present};
argand_frame_present(&sink, frame, NULL, now);
```

The damage is NULL here: `argand_ansi_present` writes every cell whatever it
says. A sink of your own that sends only what changed takes the tree's damage
(`ArgandDamageView damage; argand_tree_damage(tree, &damage);`) and is passed
`&damage`.

With `interactive` false, `argand_ansi_present` writes plain rows with no
control sequences. `tests/consumer/terminal_profile.c` does exactly this;
`examples/signal-c` falls back to a line-oriented mode;
`build-scene/scene_json FILE.json` without `--dump` writes a frame this way.
The write callback must take the whole slice before returning success.

## tmux and SSH

Observed with tmux 3.8 on macOS: a pane gets `TERM=tmux-256color` and
`COLORTERM=truecolor`, so the probe chooses truecolour. With `COLORTERM`
removed it chose indexed (the pane received `38;5;N`); with `TERM=xterm` and
no `COLORTERM` it chose monochrome (no colour sequences at all); with
`NO_COLOR=1` monochrome.

Over SSH the probe still reads only the remote environment. Whether
`COLORTERM` and the locale arrive depends on the SSH configuration, not on
Argand; this was not tested here. If colours look wrong remotely, print
`TERM`, `COLORTERM` and the locale on the remote side before suspecting
the SDK.

## How the repository checks a real terminal

| Check | What it drives | How |
|---|---|---|
| `tests/consumer/posix_host.py` (ctest `posix_terminal`) | a POSIX host consumer | a Python pty: exact enable and restore bytes, paste, reservation, resize, hover, tuning, each signal, a hang-up |
| `tests/consumer/terminal_profile.py` (ctest `terminal_profiles`, and `terminal_profiles_tmux` when tmux is found) | `terminal_profile.c` | a pty under many `TERM`/`COLORTERM`/locale settings; glyph fallbacks; a redirected pipe |
| `tools/check_terminal.py` | `examples/motion.c`, which writes ANSI by hand | a pty, normal completion and SIGINT; output must end with reset, cursor shown, alternate screen left |
| `tools/check_presentation.py build` | an installed, relocated presentation consumer | tmux `capture-pane` of two placements |

The first three were run here against a built tree and passed;
`check_presentation.py` was not run (it creates its work directory in
`/tmp`). For a program of your own, copy the tmux approach: a private
server (`tmux -L NAME -f /dev/null`), the program inside `sh -c '...; echo
exit=$?; sleep 30'` so the pane outlives it, `capture-pane -p` (add `-e`
for colours), `send-keys`, and `kill-server` at the end.

## The Windows console host

Not run here; from `docs/WINDOWS-HOST.md` and `windows_host.h`. Link
`Argand::windows_host` (built by default on Windows,
`ARGAND_BUILD_WINDOWS_HOST`). The shape matches the POSIX host:
`argand_windows_terminal_probe(input_handle, output_handle, &report)`, then
`argand_windows_host_open`, `argand_windows_host_step` on nondecreasing time,
`argand_windows_host_close`, `argand_windows_host_destroy`. Differences the
document states:

- The probe suggests monochrome; choose the colour mode yourself. A
  legacy console that refuses VT mode gives
  `ARGAND_RESULT_UNSUPPORTED_CAPABILITY` at open.
- `bracketed_paste` must be false: console records have no paste event.
- There is no signal catching. Register a console control handler, have it
  ask the thread that drives the host to close, and finish within Windows'
  deadline; forced termination can leave console modes changed.
- A new frame clears and paints the viewport; writes are synchronous.

## Models to copy

| Source | What it shows |
|---|---|
| `apps/players/c/argand_app.h` | a scene document as a terminal program in one header: stage, dispatch, Ctrl+Q/Ctrl+C, a headless check mode |
| `apps/kit/kit_app.c` (`argand_kit_app_run`) | one run loop with three modes: terminal, headless dump/script/record, and `--reduced` |
| `apps/kit/kit_shell.c` | a root that lays every child over the whole window |
| `examples/field-log/main.c` | reserved quit chord, `after_input` for intents, focus after geometry, idle waiting, monochrome cues |
| `examples/signal-c/signal.c` | probe, terminal mode or a line-oriented fallback, exit `128 + signal` |
| `tests/consumer/terminal_profile.c` | probe, host when available, `ArgandAnsiPresenter` to a pipe when not |
| `gallery/native/main.c` (`run_terminal`) | reserved keys, overriding the probe, idle-aware waiting |
