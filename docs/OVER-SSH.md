# Over SSH

A program written with Argand runs on another machine and is seen in the terminal
you sit at. What travels is text, so nothing is installed on your side: a
terminal and an SSH client are enough. The other machine needs the program and
nothing else.

```sh
ssh -t host yourprogram
```

`-t` asks for a terminal on the other side. Without it `ssh host yourprogram`
gives the program a pipe, and it finds no terminal to draw in. After a plain
`ssh host` you are in a shell that has one, and start the program as usual.

Keys, the pointer, the wheel and pasted text go to the program, and it follows
when you change the size of the window. When it ends, or the connection does,
your terminal is as it was before.

## Colours

You get every colour. SSH passes on only the name of your terminal, `TERM`, and
that name is no promise of fewer: nearly every terminal that shows every colour
calls itself `xterm-256color`. The program asks the terminal as it starts, and one
that says it shows fewer gets 256 from then on. tmux takes every colour and
shows the nearest that the terminal around it has. The console of Linux gets sixteen,
a VT100 none.

Two kinds of terminal cannot be told apart from the far end, and show wrong
colours: Apple's Terminal before macOS 26, and mosh before 1.4. Say 256 for them,
for one run:

```sh
ssh -t host ARGAND_COLORS=256 yourprogram
```

`ARGAND_COLORS` is `auto`, `truecolor`, `256`, `16` or `none`, and counts before
everything else. To say it for good, put this into `~/.ssh/config` on your side,

```
Host host
    SendEnv ARGAND_COLORS LANG LC_*
```

and this into the other machine's `sshd_config`:

```
AcceptEnv ARGAND_COLORS LANG LC_*
```

The kit's programs (the Gallery, the Studio, the exhibits and what you export
from the Studio with the kit) also take `--color` with the same words, and F8
goes through them while the program runs. In the program, `step.color` says how
many colours go out, and `step.color_reason` why.

Do not let two close colours alone carry a meaning; the
[reduction to fewer colours](CONTRACTS.md#colour-reductions) can make them one.

## Characters

If you see question marks where lines and blocks should be, the other machine
does not know that your terminal takes UTF-8. It reads that from `LC_ALL`, `LC_CTYPE`
or `LANG`, in this order. The two settings above pass them on; for one run:

```sh
ssh -t host LC_ALL=C.UTF-8 yourprogram
```

## A slow connection

A moving picture can be more than a slow line carries. There are two things a
program can do with the pictures that do not fit:

| | What you see | |
|---|---|---|
| leave them out | fewer pictures, each of them as things are now; a key is answered at once | `--behind skip`; so it is without the option |
| send every one | all pictures, later and later as long as it moves | `--behind send` |

The options are those of the kit. A program with its own loop around the terminal
host sets it as `keep_up`, also while it runs:

```c
argand_posix_host_tune(host, &(ArgandPosixHostTuning){.keep_up = true});
```

There it is off until you set it. The programs that Argand Studio writes for you
have no option for it yet and send every picture. The host asks the terminal after each picture
whether it is ready, which every common terminal answers; the
[contract](CONTRACTS.md#posix-terminal-host) says what happens with one that does
not. To send less in the first place, draw fewer frames a second (`--fps 10`), move
less (`--reduced`), or have SSH compress (`ssh -C`).

## tmux in between

tmux is a terminal of its own: the program draws in tmux, and tmux draws in your
terminal. It matters on which side it runs.

**On your side** (you call `ssh` inside tmux) nothing changes. tmux says
`COLORTERM=truecolor` to its panes, so what is said above about passing it on holds,
and a slow line is noticed as it is without tmux.

**On the other machine** (you attach to a session there) the program finds true
colour, whatever your terminal takes, and tmux brings it down to what `TERM` says of
your terminal. With `xterm-256color` those are 256 colours. For all of them, pass on
`COLORTERM` when you attach, or put this into the other machine's `~/.tmux.conf`:

```
set -as terminal-features ",xterm-256color:RGB"
```

There are two more things to know about it:

- `missing or unsuitable terminal: xterm-ghostty` (or `xterm-kitty`) means that the
  other machine has no description of your terminal. Attach with
  `TERM=xterm-256color ssh -t host tmux attach`, or install the description there.
- tmux answers the question whether the terminal is ready by itself, as soon as it has
  read the picture, so the program does not notice that the line behind tmux is slow.
  On one of 60,000 bytes a second with a picture that changed in every cell, it took
  20 seconds until `q` was seen to end it. Draw fewer frames there (`--fps 5`), or run
  tmux on your side.

This was tried with tmux 3.8a.

## Who may connect

SSH decides that, as it does for a shell. Argand opens no port, reads no key and
knows no password. To give someone the program and no shell, name it in front of
their key in `authorized_keys`: `restrict,pty,command="/usr/local/bin/yourprogram" ssh-ed25519 ...`

## How this is checked

`ctest -R over_ssh` starts an `sshd` of its own on the loopback address, with keys
made for the occasion, and runs a program through `ssh`: in true colour, 256
colours and none; with keys, pointer, wheel, paste and new sizes; left by a key, a
signal and a broken connection, after which the terminal's settings and modes are
the old ones; on a line of 60,000 bytes a second, on one that takes 60 ms each way,
and to a terminal that never answers. It is skipped where there is no `sshd`.
