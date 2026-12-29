# Keys that are down

Hold W to walk, hold D as well to walk in a curve, let go and stand still.
That takes more than key presses: a program has to know which keys are down at
this moment. Argand keeps that list for you, tells you where each key sits on
the keyboard, and never leaves one behind when the window loses the keyboard.

## Asking for them

A host sends key releases when you ask it to:

| Host | How | What you get |
|---|---|---|
| Terminal | `ArgandPosixHostOptions.key_release`, or `argand_posix_host_set_key_release` while it is open | Releases from terminals with the kitty keyboard protocol: kitty, foot, Ghostty, WezTerm, Alacritty and others |
| GTK window | `ArgandGtkHostOptions.key_release` | Releases, always |
| Windows console | `ArgandWindowsHostOptions.key_release` | The console sends releases anyway; this adds the list |
| Browser | `ArgandWebHostOptions.key_release` | Releases, always |
| egui | `Options.key_release` of [`argand-egui`](egui.md) | Releases, always |
| AppKit, UIKit, SwiftUI | `keyRelease` of [the Swift package](swift.md)'s options | Releases, always |
| App kit | `ArgandKitAppOptions.key_release` | All of the above, wherever the program runs, and on the website |
| Your own host | `argand_tree_set_key_releases(tree, true)` | Whatever you dispatch with `ARGAND_KEY_RELEASE` |

They are off until a program asks. A component that acts on every key event
would otherwise act twice, so look at `event->data.key.state` before you turn
them on.

## Which keys are down

```c
static ArgandResult walk(void *state, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    Walker *walker = state;
    if (argand_keys_have_place(info.keys, 'w')) walker->y -= walker->speed;
    if (argand_keys_have_place(info.keys, 'd')) walker->x += walker->speed;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    reply->next = (ArgandDeadline){.scheduled = info.keys.count > 0, .at = info.now + 16000};
    return ARGAND_RESULT_OK;
}
```

- `ArgandUpdateInfo.keys` has them in every update of the component with the
  focus and of those around it. Everybody else gets none.
- `argand_event_keys_down` has them during an event, `argand_tree_keys_down`
  between events. The oldest key comes first, each with the time it went down.
- 32 keys at once are kept.
- In Go, Python, Rust and TypeScript the list is `tree.KeysDown()`,
  `tree.keys_down`, `tree.keys_down()` and `tree.keysDown`, and the update and
  the event have it too.

When the focus moves to another component, or the whole window loses the
keyboard, the component that had it gets a release for each key that is down.
So a walker stops, even if the real release goes to somebody else. In a host
of your own, call `argand_tree_let_go_keys` when the window loses the keyboard.

## Where a key is

`ArgandKeyInput.key` is what a key types. `ArgandKeyInput.place` is where it
is: the letter that a US keyboard has there, in lower case. On a French
keyboard the four keys under your left hand type Z, Q, S and D, and their
places are still `w`, `a`, `s` and `d`. Use the place for anything that is
about fingers, and the key for anything that is about letters.

A host of your own turns the system's key numbers into places with
`argand_key_place_scan` (PC scan codes, and Linux's key codes, which are the
same for these keys) and `argand_key_place_mac` (macOS virtual key codes).

A place of zero means that the host does not know. `argand_keys_have_place`
then goes by what the key types. Number pads have no place, and GTK on Windows
has none for the keys that type.

## Terminals that cannot say

`ArgandPosixStep.key_releases` says how it went: `ASKED` for up to a second,
then `COME` or `NONE`. Where there are none, a key that is held repeats, and
one that repeats no more was let go:

```c
if (step.key_releases == ARGAND_KEY_RELEASES_NONE)
    argand_tree_set_key_hold(tree, (ArgandKeyHold){.repeats = true});
```

A key then counts as let go 700 ms after its press or 150 ms after its last
repeat; `first_us` and `next_us` change that. A keyboard repeats only the key
that was pressed last, so two keys at once do not work this way.

While releases come from a terminal, four pairs of keys that look alike to a
plain terminal are told apart: Tab and Ctrl+I, Enter and Ctrl+M, Backspace and
Ctrl+H, Escape and Ctrl+[.

Several hosts can show one tree. If a terminal without releases stands beside
a browser that has them, a key typed in the terminal goes down and comes up at
once, so it never stays down.

## After a crash

A terminal that tells everything about its keys is no good to a shell: nothing
you type arrives. The host puts it back when it closes, and also when the
program crashes. `ArgandPosixHostOptions.crash` decides about the crash:

| `crash` | What happens |
|---|---|
| `ARGAND_POSIX_CRASH_WITH_KEYS` | The terminal is given back if releases were asked for (the default) |
| `ARGAND_POSIX_CRASH_RESTORE` | It is always given back |
| `ARGAND_POSIX_CRASH_LEAVE` | The host does nothing |

The program still crashes as it would have, through its own handler if it had
one before the host opened.

Headers: `argand/event.h`, `argand/component.h`, and one for each host. Tests:
`tests/consumer/keys_down.c`, `tests/consumer/keys_terminal.c`,
`tests/consumer/web_host.py`, `tests/key_place.c`, `apps/kit/test/keys.c`,
`site/test/keys.test.mjs`.
