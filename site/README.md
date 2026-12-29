# The Argand site

The project's web pages, built into `dist-site/` as static files.

```sh
node site/build.mjs                     # everything
python3 -m http.server -d dist-site     # then open http://localhost:8000/
```

The first run needs [zig](https://ziglang.org) for the WebAssembly builds
(`tools/wasi/toolchain.cmake`), CMake and Node 22 or newer. Later runs can
name only the steps that changed: `sdk`, `apps`, `catalogue`, `pages`.

## What is on it

| Address | What it is | Where it comes from |
|---|---|---|
| `/` | The front: one program from the top of the page to the bottom, which goes from scene to scene as the page is scrolled, with the Gallery's exhibits running in it | `apps/front` and `apps/players/c` as WebAssembly, `site/pages.mjs` |
| `/gallery/` | The Gallery, in the whole window | `apps/gallery` as WebAssembly |
| `/stage/` | Argand Stage, in the whole window (`/studio/`, its address before, sends you there) | `apps/studio` as WebAssembly |
| `/docs/components/`, `/docs/bar-chart/`, … | Every component, running, with its looks, its settings and its code in six forms | `packs/`, Argand Stage's starters and the SDK's own vocabulary, through `site/components.mjs` |
| `/docs/…` | The documentation | the repository's Markdown, listed in `DOCS` in `site/pages.mjs` |
| `/catalogue/`, `/workshop/` | Every catalogue entry live; the scene composer | `tools/gallery/build.mjs pages` |

Nothing on the site is a recording of the SDK. The front, the Gallery and Argand Stage are the C programs under
`apps/`, compiled for wasm32-wasi with `apps/kit/kit_web.c` as their run
loop, and `site/src/js/host.mjs` is the page's half: a small WASI host, the
frame loop, and the browser's input turned into SDK events. A program that
writes a file (Argand Stage saving or exporting) hands the page a download.

Argand Stage keeps its library in the browser's IndexedDB. On `/stage/`, a
Wavefront OBJ file chosen with "open a file" or dropped on the stage is
written into the program's files as `/models/<name>` and its path pasted
into Argand Stage, as a terminal pastes the path of a dragged file; the file
is kept in IndexedDB and handed to Argand Stage again after a reload. Nothing
is sent anywhere with it.

TheDraw fonts of the [tdfiglet](https://github.com/arf-io/tdfiglet)
collection are not part of the site. When a visitor picks one in Argand Stage
(for example `fonts/fraktur.tdf`), the page fetches that one file from
GitHub's raw file host and keeps it in IndexedDB beside the library. For
that, and only that, Argand Stage page's Content-Security-Policy is
`connect-src 'self' https://raw.githubusercontent.com`: no other host can be
reached, and every other page keeps `connect-src 'self'`. `node site/test/studio-files.mjs dist-site` serves the built site itself,
with a local stand-in for the raw file host, and checks the export, the model
harness, the reload, the font fetch and the policy.

## The top of the front page

The front is a terminal program, and the page shows its cells and nothing else: the sky, the word and the text are
characters with two colours each, as they are in a terminal. The exhibits are terminals of their own. The front keeps a
place for each and says where those places are (`apps/kit/kit.h`, `argand_kit_app_screens`): the ground they come out of, whether
the one in the middle is being played, and for each its slot, its name, its place in whole cells and how far it has come
in. The page runs `argand-play ID` at that place, in a thread of its own, with cells of its own size.

Shaders and models are drawn by the browser's graphics processor and become cells as well. A scene asks its painter for
a picture of four by eight points a cell (`ArgandShaderPainter` in `argand/shader.h`; on a page that is
`gallery/web/painter.mjs`, in a window or a terminal `src/gpu_gl.c`), and the SDK chooses the character that is nearest to
those points: blocks, sextants, wedges, octants, braille, corner triangles. Where there is no graphics processor, or only
one that is drawn by the processor, the SDK draws a model itself, with the same result to within a few points.

Nothing is sent or drawn that has not changed. `argand_kit_web_changed` says which cells of a frame differ from the frame before, and
only those go to the graphics card. The page draws each grid with one call (`src/js/layers.mjs`).

One exhibit runs at a time: the one in the middle. One at the side runs until it has drawn itself, for three seconds of
its own clock, and again while it moves to the middle or away. An exhibit is started with `ARGAND_KIT_PACE=display` in its
environment, and takes a step for every picture the display shows; `argand_kit_app_step` is how it asks. Time comes from the
page's clock in every program, so a slow machine shows fewer pictures of the same motion.

A press on the exhibit in the middle, or Enter, plays it where it hangs: the pointer, the keys and the wheel are its own
until Escape or a press beside it. The link under it opens it in the Gallery. An address inside an exhibit does not open
from here, and that is on purpose: a press on an exhibit is there to play it, and must not send a visitor away. In the
Gallery the same address opens.

The front loads first. When the programs in it are fetched is the visitor's choice, in the foot of the page or with P:
early (the default: as soon as the front has settled, so that each is there when somebody comes to it), when its place is
reached, or only when its place is pressed. The browser keeps the choice under `argand-programs`. A browser that asks to
save data starts with "when reached" until something is chosen. `src/js/programs.mjs` holds the rule, and each place says
whether its program waits, loads, starts, is there or did not load.

Where the browser has no WebGL2 each exhibit lies over the front on a canvas of its own, with the same cells. Adding
`?renderer=2d` to the address shows that. Where it has no module workers the exhibits run in the page. Without scripts the
hero is text.

## Parts

- `build.mjs`: the build. `pages.mjs`: what each page says and the shell
  they share. `markdown.mjs`: the Markdown renderer for the documentation
  (no packages). `src/js/highlight.mjs`: colour for code.
- `src/js/front.mjs`: the top of the front page. `src/js/layers.mjs`: its
  canvas, drawn with WebGL2. `src/js/player.mjs`: an exhibit in a thread of
  its own.
- `src/js/letters.mjs`: how large the letters are in the Gallery and Argand
  Stage. The visitor chooses it in the bar under the program and the browser
  keeps it, one choice for both. Fitted is the default: the whole program is in
  the window. A program larger than the window is moved in it with two fingers.
- `src/js/host.mjs`: one application on one canvas. `src/js/files.mjs`: the
  files it reads and writes, and the ones the browser keeps. `src/js/site.mjs`:
  starts the stages as they near the viewport, the code tabs, Argand Stage's
  demonstration. `src/site.css`: the colours are the app kit's Velvet
  Circuitry story.
- `components.mjs`: every component with its looks, each a whole small screen,
  made by the SDK (`argand-play --expand`) from `packs/` and Argand Stage's
  starters. `src/js/program.mjs`: a screen as a JSON document and as a program
  in C, Rust, Go, Python and TypeScript. `src/js/live.mjs`: starts the pictures
  of the documentation as they come near the window.
- A line `<!-- live: look bar-chart/equalizer -->` alone in a Markdown file puts
  that look there, running. Several with commas between them stand side by side.
  `scene PATH` plays a document of the repository, `play signal` a screen of the
  Gallery, `gallery` and `studio` those programs.
- `programs.mjs`: writes the pages' programs as files. The applications' tests
  `page_program_*` build and run some in each language and compare their cells
  with the page's. `test/component-pages.mjs`: plays every look of a built site.
- `test/markdown.test.mjs`: `node --test site/test/*.test.mjs`.
  `test/shots.mjs`: screenshots of every page in headless Chrome, and a
  failure if a page logs an error.
- `test/front-program.mjs`: the programs of the front page with no browser: what
  changes, what they draw it with, and what it costs. `test/front-page.mjs`:
  the top of the front page as a visitor uses it. `test/title-page.mjs`: its
  title stands out from the sun behind it. `test/phone.mjs`: the front
  page at three telephone widths and pixel ratios of 2 and 3, with a finger.
  `test/letters.mjs`: each size of the letters in the Gallery and Argand Stage.
  `test/slow-programs.mjs`: its programs on a slow line, on one that breaks,
  when one does not start, and with each choice of when they are fetched.
  `test/front-end.mjs`: the foot of the front page.
  `test/touch.mjs`: links, buttons and menus are large enough for a finger.
  `test/tab.mjs`: Tab goes into each program from the page, through it, and out
  again. `test/built-pages.mjs`: no page links to the site by its own full address, and
  code that looks like an e-mail address is marked. `test/painter.mjs`: the
  graphics processor behind shaders and models. `test/hero.mjs`: what the top
  of the front page costs to open and to draw, and pictures of it at eleven
  sizes.

## Addresses that change with the content

The build asks for each program (`wasm/*.wasm`), each script and the
stylesheet by a hash of its content (`?v=…`), so a browser that kept an
earlier build fetches the new one and never runs one build's script
against another build's program. The pages themselves keep their
addresses.

## Publishing

`dist-site/` uses only relative addresses, so it can be served from any
path. The page for a missing address (`404.html`) links to the root of
`ADDRESS` in `pages.mjs`, which is `https://argand.dev/`. A link to that
address in the repository's Markdown becomes a relative one here, so a copy
of the site keeps its visitors; only `canonical` and `og:url` name it in full.

Cloudflare, which serves argand.dev, writes words like `tool@v1.2.3` anew as
protected e-mail addresses. The build puts its `<!--email_off-->` marks around
such words in code, so no setting there is needed.

Each release carries the site its checks built and tested, as
`argand-site-VERSION.tar.gz` beside the SDK archives and in the same
`SHA256SUMS`. argand.dev serves the contents of that archive.
