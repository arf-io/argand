# argand-play-go

The Gallery, with Go at the controls. This plays an exhibit in your terminal: it loads the exhibit's `scene.json`, runs its
Go feed (`apps/exhibits/<id>/feed.go`) and shows the result. It can
also write a frame as a list of cells without a terminal, which must match
what the C player (`apps/players/c`) writes, cell for cell.

```
argand-play-go ID [--exhibits DIR] [--size CxR --fps N --seconds S --dump PATH]
argand-play-go --list [--exhibits DIR]
```

`--exhibits` defaults to `apps/exhibits` relative to the current directory.
Giving `--dump` or `--seconds` selects headless mode: frame k (k = 0, 1, ...)
is fed, advanced and rendered at `round(k * 1e6 / fps)` microseconds while
that time is within `--seconds`, and the last frame is written to `PATH`
(`x y scalar fg bg lead`, one line per cell, and how its letters look where
they are bold, italic, underlined or struck). Defaults: 120x36, 30 fps, 4 s.
Without them it is an interactive terminal program: Ctrl+C copies
what is selected, Ctrl+Q quits, and so does Ctrl+C when nothing is selected.

## Prerequisites

Go 1.23 or newer with cgo, a C compiler, and an installed Argand 3 C SDK
with the POSIX host, graph, spatial and simulation components (the `install/`
directory of this checkout is one). The player is a Go module in this
directory; it uses the binding in `bindings/go` through a `replace`
directive and needs no download.

## Build and run

From the root of the checkout:

```sh
sdk_profile=$(mktemp)
(cd bindings/go && go run ./cmd/argand-config -prefix "$OLDPWD/install" \
    -components posix_host,graph,spatial,simulation) > "$sdk_profile"
. "$sdk_profile"
rm "$sdk_profile"

go vet -C apps/players/go -tags "$ARGAND_GO_TAGS" ./...
go build -C apps/players/go -tags "$ARGAND_GO_TAGS" -o argand-play-go .

apps/players/go/argand-play-go --list
apps/players/go/argand-play-go signal
apps/players/go/argand-play-go signal --size 120x36 --fps 60 --seconds 2 --dump out.cells
go test -C apps/players/go -tags "$ARGAND_GO_TAGS" ./...
python3 apps/players/copy_test.py --exhibits apps/players/go/argand-play-go    # copying and links, on a terminal of its own
```

`argand-config` prints the cgo flags for the installed SDK; the tags it
prints (`ARGAND_GO_TAGS`) must be passed to every `go` command. On a Mac
`ld` warns about duplicate libraries (for `bindings/go/examples` too), which
does no harm. `-ldflags=-extldflags=-Wl,-no_warn_duplicate_libraries` stops
it; other linkers do not know that option.

To compare with the reference player (`argand-play`, built from `apps/players/c`):

```sh
argand-play signal --size 120x36 --fps 60 --seconds 2 --dump ref.cells
apps/players/go/argand-play-go signal --size 120x36 --fps 60 --seconds 2 --dump go.cells
cmp ref.cells go.cells
```

## How it is put together

| file | |
|---|---|
| `main.go` | arguments, `--list` |
| `exhibit.go` | the exhibit: document, feed, and the feed / advance / render order of `exhibit_advance` |
| `headless.go` | the exact clock and the dump format of `argand_kit_dump_frame` |
| `terminal.go`, `tty.go`, `present.go` | the interactive loop, termios, and the SDK's differential presenter with the question about pictures |
| `exhibits.go` | one import per exhibit that has a Go feed |
| `feed/` | the `Feed` interface (`Open`, `Feed`, `Close`) and its registry |
| `kit/` | `Clamp`, `Smooth`, `Hash`, `Noise` (as `argand_kit_*`) and `Sin` (`argand_sin`) |
| `exhibits/<id>/feed.go` | symlinks to `apps/exhibits/<id>/feed.go` |

The document's `steps` array is sent as one command, byte for byte. An exhibit
with no Go feed still plays, and says so on stderr.

Terminal mode puts the tty in raw mode, enters the alternate screen, hides the
cursor and turns on bracketed paste, focus reports and SGR mouse reporting with
motion (1003 and 1006). Input goes through the SDK's own decoder
(`argand.InputDecoder`) and then `Scene.Dispatch` with focus traversal;
`SIGWINCH` resizes. Frames are paced at 60 fps. Each frame is one write,
wrapped in `ESC[?2026h` / `ESC[?2026l` (not in tmux, which paints its whole pane
again at the end of such a frame), of only the cells that changed against the
previous frame. Colour is truecolor, xterm-256 or none, as the SDK's
terminal probe reports. The terminal is asked how it shows pictures: one that knows
the kitty protocol, the inline images of iTerm2 or sixels gets their pixels, and
every other gets characters. Every way out (quit keys, `SIGINT`, `SIGTERM`, `SIGHUP`,
`SIGQUIT`, end of input, an error, a panic) takes the pictures back, leaves the
alternate screen and restores the tty first.

## Adding the feed of an exhibit

A feed only sends scene commands, so it is the C feed in Go, written as plainly:
the same throttle, the same arithmetic, the same JSON text. Read
`apps/exhibits/signal/feed.go` first.

1. Write `apps/exhibits/<id>/feed.go`, `package <id>`. It registers itself:

   ```go
   func init() { feed.Register("<id>", func() feed.Feed { return &myFeed{} }) }
   ```

   and implements `Open(scene)`, `Feed(scene, nowUs)` (the scene's own time;
   call `scene.Command(json)`) and `Close()`. Use `kit.Noise`, `kit.Smooth`,
   `kit.Hash`, `kit.Clamp`, and `kit.Sin` for sine: `math.Sin` is not
   deterministic across platforms, `argand_sin` is.
2. Link it into the player's module. Go will not build a package whose
   directory holds C sources unless it uses cgo, and `feed.c` sits next to
   `feed.go`, so the package directory is under the module and holds a symlink:

   ```sh
   mkdir apps/players/go/exhibits/<id>
   ln -s ../../../../exhibits/<id>/feed.go apps/players/go/exhibits/<id>/feed.go
   ```
3. Add `_ "github.com/arf-io/argand/apps/players/go/exhibits/<id>"` to
   `exhibits.go`.
4. Dump it at 120x36 and `cmp` it with the C player's dump.

## What the binding does not give this player yet

The SDK's POSIX host (`argand_posix_host_*`) drives an `ArgandTree`, and a
`Scene` does not lend out its own. So the player has a loop of its own around the
parts that the binding wraps: `ProbeTerminal`, `InputDecoder` and `ANSIDiff`, which
takes a scene's frame as `SceneFrame.Frame()`. Raw mode and the window size have no
wrapper: they are termios, in `tty.go`.
