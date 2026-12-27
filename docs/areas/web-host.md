# Web host

Start a terminal program with the web host in it, open the address it gives you,
and the same program is in your browser, keys and pointer included. The web host
shows a tree in a browser on the same machine and takes the
browser's keyboard, text, paste, pointer and wheel input back, from the
same process. It listens on a loopback address (127.0.0.1 by default) over
HTTP and WebSocket and serves one self-contained page, which draws the
frame on a canvas the way the public site's renderer does: Braille, block
elements, sextants and box drawing as cell geometry, other glyphs from the
system's monospace fonts, at whole device pixels per cell. It can drive the
tree alone (DRIVE) or show what a terminal host publishes (MIRROR), so one
program can run in a terminal and a browser at once.

Here is the Signal Desk, a screen of the Gallery, drawn in this page by the
same rules:

<!-- live: play signal -->

## Headers and functions

| Header | What it gives you |
|---|---|
| [`<argand/web_host.h>`](../../include/argand/web_host.h) | `argand_web_host_open` (bind and listen), `argand_web_host_url` (a new single-use address each call), `argand_web_host_step` (accept, read, deliver input, send frames), `argand_web_host_poll_fds` and `argand_web_host_deadline` (what to wait on and until when), `argand_web_host_port`, `argand_web_host_close`, `argand_web_host_destroy` |

The library is `Argand::web_host`, built on POSIX platforms when the
configure step finds Python 3 (it generates the page from
`gallery/web/glyph-geometry.mjs`, `glyphs.mjs`, `canvas.mjs`, `clipboard.mjs`,
`keys.mjs` and `links.mjs`). Turn it off with
`-DARGAND_BUILD_WEB_HOST=OFF`.

## Options

| Option | Zero means | Notes |
|---|---|---|
| `bind_address` | `127.0.0.1` | Any IPv4 `127.0.0.0/8` literal or `::1`; nothing else. |
| `port` | a free port | 80 is refused. |
| `mode` | DRIVE | MIRROR when a terminal host also runs on the tree. |
| `access` | TOKEN | OPEN lets any local user watch and type; do not use it on a shared machine. |
| `view_only` | input allowed | Discards every browser's input except the lead's `resize`. |
| `size`, `min_size`, `max_size` | follow the first browser; 20x6; 400x120 | DRIVE only; at most 1024x512 and 50,000 cells on the wire. |
| `matte`, `motion` | black, full motion | As the terminal host's. |
| `links` | off | What the program links is a link on the page: the pointer shows the address and a click opens it in a new tab. `http`, `https` and `mailto` only. |
| `clipboard` | off | The browser's copy, cut and select all reach the focus, and what it copied goes to the clipboard of the browser that asked. |
| `link_bytes`, `page_link_bytes` | 2083; 262,144 | The longest address, and all addresses of one screen together. What does not fit is plain text. |
| `clipboard_bytes` | 1,048,576 | The longest text a browser gets to copy. A longer one is `TOO_LONG` in the step. |
| `key_release` | off | Browsers tell when a key is let go, and the tree knows [which keys are down](keys.md). |
| `fingers` | off | Each [finger](fingers.md) is a pointer of its own, and every pointer says what it is, how hard it is pressed and how far it went. |
| `max_clients` | 8 | Browsers at once. |
| `max_pending` | 64 | HTTP connections not yet a browser's; at capacity a new one replaces the earliest. |
| `reserved_key`, `after_input` | none | As the terminal host's callbacks; a failure drops that event only. |

## Security in brief

Under TOKEN, a browser needs the address `argand_web_host_url` returns. Its
secret is in the address fragment, works once, and expires if unused for
10 minutes. The connection it opens
receives, in a message to that connection only, a session token of its own
and the application's verifier; the tab keeps both in `sessionStorage`.
The token reconnects that tab after a drop or a reload, but admits one
connection at a time: while a connection holds it, a second one is
refused. It lasts until the application closes or 64 newer tokens have
been made (the oldest token no connection holds is retired first). The
page checks the verifier before sending input on a reconnect through its
session; an admission through a new address may come from a new run of
the application and gives the tab a new session. The `Host` header must be the IP
literal, so DNS rebinding and other names are refused, and a foreign
`Origin` is refused. What TOKEN does not stop: whoever reads the address
before your browser uses it can connect first. Show it on the terminal,
not in a log, and never open `localhost` (another user can own `::1` on
the same port). Under OPEN, any local user or process can watch the screen
and type into the application. The [contract](../CONTRACTS.md#web-host)
states all of it, with the MIRROR caller contract.

## Links and copying

Turn on `links` and `clipboard`, and the page behaves as people expect of a
page. A browser copies only when its person does, so what one browser copies
never lands on the clipboard of another, nor on the terminal's beside it. The
page has no menu of its own for it: the keys work, and so do the entries of
the browser's Edit menu where it has one. What the program copies by itself,
without anyone's key, goes to no browser, because browsers refuse a page that
writes to the clipboard on its own.
[Links and copying](links-and-copy.md) has the rest.

A [picture](pictures.md) is drawn with characters on the page.

## In an application

The app kit does this for every application: `--serve [PORT]` runs the
terminal and a browser together, `--web-only [PORT]` a browser alone. The
address is shown only on a terminal: standard output when it is one,
otherwise the controlling terminal. With neither (output redirected and
no terminal), `--web-only` exits with status 2 and the message
"--web-only needs a terminal to show its address", so the address never
lands in a file or a log. `examples/web-mirror` does the same.

An address works once, within 10 minutes of being shown, and the line
that shows it says so. With `--web-only`, a fresh address is shown after
each one is used, and after 9 minutes with no browser connected, so there
is always a way in. With `--serve` the terminal is in the application's
own screen, so only the first address is shown: open the browser within
10 minutes of starting the application, or restart it to get a new
address. A tab that has connected can reload and reconnect without one.

```c
ArgandWebHost *web = NULL;
const ArgandWebHostOptions web_options = {.title = "My app", .mode = ARGAND_HOST_MODE_MIRROR};
argand_web_host_open(tree, 0, NULL, &web_options, &web);
printf("open %s\n", argand_web_host_url(web));   /* on the terminal, before the alternate screen */
/* then open the POSIX host with report_focus = false, and each frame: */
argand_posix_host_step(terminal, now, &policy, &posix_step);
if (argand_web_host_step(web, now, &policy, &web_step) != ARGAND_RESULT_OK) {
    argand_web_host_destroy(web);   /* the terminal goes on */
    web = NULL;
}
```

## Example

`examples/web-mirror` draws a box-drawn frame, a moving Braille wave, a
block ramp and wide glyphs, and shows what was typed and where the pointer
is, from either side.

```sh
cmake -S examples/web-mirror -B build-web-mirror -DCMAKE_PREFIX_PATH="$PWD/install" && cmake --build build-web-mirror
build-web-mirror/web-mirror                  # terminal and browser; press Enter after copying the address
build-web-mirror/web-mirror --web-only --port 8800
```

From another machine, forward the same port and open the address exactly
as printed:

```sh
ssh -o ExitOnForwardFailure=yes -L 127.0.0.1:8800:127.0.0.1:8800 the-host
```

## Tests

| Test | What it checks |
|---|---|
| `web_host_unit` | SHA-1, HMAC-SHA-1 and the RFC 6455 accept vector; every refusal of `open`; zeroed options give TOKEN on 127.0.0.1; `::1` is IPv6-only; a fresh address per call; the same chord from the terminal decoder and from a browser reaches the tree as the same key and text (15 chords); `SIGPIPE` stays at its default and a reset peer does not kill the process; an encode failure is returned and recovered from; a complete page reaches a loopback reader alongside 9, 24 and 64 backpressured socketpairs, with oldest-first replacement at capacity |
| `web_host_wire` | Over loopback sockets: the page and its headers, hello and full frame against the tree, glyph and colour rules, secrets and sessions (a token per admission, one connection at a time, retired after 64 newer ones), nothing ahead of the 101, a burst of 100 connections, a page header that does not fit, pongs that do not keep a slot, a hello shared while clients are dropped, the application's callbacks, deadlines with connections, a page sent in parts and the page deadline, address expiry, the request grammar and check order, `Host` and `Origin`, head deadlines, the admitted-browser limit, `EMFILE`, input round trips and every dropped input, WebSocket framing and close codes, 1 MiB in 10,000 fragments with pings, fairness, queue limits, a non-reader dropped 5 s after its last progress, the lead passed on, view-only, error isolation, re-entrancy, pointer cancels, bytes before authentication, close, and a mirror beside a POSIX host on a pseudoterminal in both step orders, where a focus-out report the terminal was not asked for is ignored; no secret in any log or response |
| `web_host_page` | The committed `src/web_host_page.html` is what the generator makes, and the generator refuses imports and exports it cannot inline |
| `kit_serve` (applications) | The Gallery and Argand Stage with `--serve` and `--web-only` on a pseudoterminal; `--web-only` with no terminal exits 2 and writes no address; the refused ports |

Run the real-browser fixture against an installed SDK example with `python3 -I tests/consumer/web_host_browser.py /path/to/web-mirror`. It checks that Chromium displays a frame and that a keypress reaches the application. `python3 -I tests/consumer/web_page.py build/argand_web_host_probe` does the same for links and copying, with a clipboard of its own.
