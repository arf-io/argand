# Projects: a program of several screens

A menu that opens the map, a map that opens the harbor, and a wind reading that
all three of them show: that is a project. One JSON document holds every screen,
the data they share and the way from one to the next, and `argand_scene_project_*`
from `<argand/scene_project.h>` plays it. Each screen is a [scene](SCENE.md) of its
own, so everything a scene can do still holds.

The player reads no clock, opens no file and calls no server. Time, input and what
a source sent are handed to it, and what your program has to do comes out as
events. The same document with the same input gives the same frames, every time.

## The smallest one

```json
{"schema": "argand.screens.v1", "size": {"columns": 80, "rows": 24},
 "screens": [
   {"id": "menu", "commands": [
     {"op": "label", "id": "hello", "text": "m opens the map"},
     {"op": "trigger", "id": 1, "event": "/key/m", "whenExpression": true,
      "commands": [{"op": "emit-intent", "event": "/project/go", "payload": "to-map"}]}]},
   {"id": "map", "commands": [
     {"op": "label", "id": "here", "text": "Here be boats. Escape goes back"},
     {"op": "trigger", "id": 1, "event": "/key/escape", "whenExpression": true,
      "commands": [{"op": "emit-intent", "event": "/project/go", "payload": "back"}]}]}],
 "moves": [{"id": "to-map", "from": "menu", "to": "map",
            "transition": {"name": "circular-iris", "durationUs": 420000}}]}
```

```c
ArgandSceneProject *project;
char why[256];
if (argand_scene_project_create(NULL, document, NULL, &project, why, sizeof why)) return complain(why);
uint64_t shown = 0, generation;
for (;;) {
    /* argand_scene_project_dispatch for each key and click */
    argand_scene_project_advance(project, now_us, ARGAND_MOTION_FULL);
    const ArgandFrame *frame;
    argand_scene_project_render(project, &frame, &generation);
    if (generation != shown) show(frame);   /* the same number: nothing changed, so nothing to draw */
    shown = generation;
    ArgandSceneProjectEvent event;
    bool there;
    while (!argand_scene_project_next_event(project, &event, &there) && there) handle(&event);
}
```

Go has `NewSceneProject`, Python `argand.scene.SceneProject`, TypeScript
`createSceneProject` and Rust `SceneProject`, with the same calls.

## The document

A member the player does not know is refused by its name, and so is a field, a
move or a part that is not there. Ids have letters, digits, `_`, `-` and `.`, at
most 63 of them; `any` and `back` are taken.

| Member | What it is |
|---|---|
| `schema` | `"argand.screens.v1"` |
| `size` | `columns` and `rows` of every screen |
| `opens` | The screen it starts with; the first one where it is missing |
| `screens` | `id`, `commands` (what `argand_scene_command` takes), `live` ([below](#live-data)), `tables` ([below](#tables-and-long-lists)) and `onReturn`. At most 24 |
| `shared` | The data all screens can read ([below](#shared-data)). At most 256 fields |
| `rules` | Commands without parts: triggers, timers and values that work whichever screen is in view |
| `moves` | The ways from screen to screen ([below](#moves)). At most 128 |
| `connections` | How to read what a source sends ([below](#what-a-source-sent)). At most 16 |
| `mock` | Made up values to play with while there is no source ([below](#mock-data)) |

## Shared data

```json
"shared": [
  {"id": "wind", "kind": "number", "low": 0, "high": 60, "first": 12, "unit": "kn", "by": "connection"},
  {"id": "boat", "kind": "text", "longest": 40, "by": "screens"},
  {"id": "storm", "kind": "yes-no", "by": "worked-out", "is": {"greaterThan": [{"path": "/shared/wind"}, 30]}}]
```

A screen reads a field at `/shared/wind`, like any value. `/known/wind` says
whether it really has one: until the first value arrives it is `false` and
`/shared/wind` is the field's `first`, so a dash can stand where a made up number
would mislead.

| `kind` | Its settings |
|---|---|
| `number` | `low`, `high`, `beyond` |
| `text` | `longest`, in characters |
| `yes-no` | |
| `one-of` | `choices`, a list of texts |
| `numbers` | `low`, `high`, `beyond`, `longest`: 120 where it says nothing, at most 4096 |
| `table` | `columns` (each an `id` and a `kind`: `text`, `number` or `yes-no`) and `longest`, at most 1000 rows |

A server does not know your limits, so what a connection brings is shown as it is,
even 900 knots where the highest is 60: better a number that looks wrong than one
that looks right and is not. `"beyond": "limit"` brings it to the limits instead.

`unit` is for whoever draws or edits the project, and `decimals` too, but for mock
data, which rounds to them; the player leaves both alone. `by` says who may set the field, and everybody else gets a
refusal:

- `connection`: what a source sent.
- `screens`: any rule, with `{"op": "set", "path": "/shared/boat", "value": "Tern"}`.
  What is beyond the limits is brought to them.
- `program`: `argand_scene_project_set`. What is beyond the limits is refused.
- `worked-out`: the expression in `is`, which may read other worked out fields, but
  not in a circle. It is known when everything it reads is.

The program reads any of them with `argand_scene_project_value(project, "/shared/boat")`, as JSON; `/known/boat` and
`/source/weather/state` work too.

A change made by one screen stands in the others when they come into view, and a
screen that comes takes the values as how things stand: a rule "wind above 30"
does not fire because the wind was already at 40 when you walked in.

### Tables and long lists

A value of a scene holds 4095 bytes, which a table outgrows quickly. A screen
names the part that shows it instead:

```json
{"id": "fleet", "commands": [...], "tables": [
  {"table": "boats", "part": "list", "field": "rows"},
  {"table": "boats", "part": "speeds", "field": "values", "column": "knots", "as": "numbers"}]}
```

Without `column` the part gets every row. With it, it gets that column `as`
`texts`, `numbers` or `points` (`{"x", "y"}`, for charts).

## Live data

Not everything that moves needs a server. A screen's `live` is a list of small
engines, as `<argand/scene_feed.h>` has them: numbers that wander, counters, words
that take turns, a log that keeps scrolling, and a clock.

```json
{"id": "overview", "commands": [...], "live": [
  {"op": "label", "id": "time", "field": "text", "source": "clock", "format": "%H:%M"},
  {"op": "progress", "id": "tide", "field": "value", "source": "walk", "min": 10, "max": 90, "step": 4}]}
```

They write while their screen is in view and hold their breath while it is not, so
the tide is where you left it. The clock is honest: it shows the right time in the
very first frame you see it again. What the time is, your program says once, with
`argand_scene_project_set_clock`; until then it is midnight of 1 January 1970, and a
recording made today equals one made next year. A screen that starts anew starts its
live data anew.

## Moves

| Member | What it is |
|---|---|
| `id` | What a rule asks for |
| `from` | A screen, or `any` |
| `to` | A screen, or `back` |
| `transition` | `name` and `durationUs` (400000 where it says nothing) with the settings of [coming and going](SCENE.md#coming-and-going); `null` or missing is at once |
| `back` | How the way back looks: `{"transition": "reversed"}`, which is what it does when nothing is said, one of its own, or `null` for at once |
| `onReturn` | `as-left` or `from-the-start`, before what the screen says of itself |

Ask for one with `emit-intent` and the event `/project/go`. The payload is the id
of a move, the id of a screen (at once, no transition) or `"back"`. The host can
ask too, with `argand_scene_project_go`. One move is made per frame: the screen's
wish first, then that of the rules for any screen, then the host's.

- A screen keeps everything while it is away: the text in a field, the row that is
  selected, the scroll position. Its clock stands still and goes on when it comes
  back. With `from-the-start` it is made anew.
- `back` retraces the way here, 32 steps of it. Going to a screen that is already on
  the way back shortens it, so walking in circles does not grow the list, and the
  opening screen empties it.
- A reversed way back plays the same frames in the other order. Asked for on the way
  out, it turns round where it is.
- A press gives the keys to the part it lands on, if that takes any.
- During a transition keys go to the screen that comes. A pointer press ends the
  transition and does nothing else, because what is under the pointer is not where it
  seems to be. Another move ends it too.
- With reduced motion every move is at once.
- A move asked for by commands that were refused is not made.
- A screen that comes into view hears `/project/arrived`, with the id of the screen
  that was left (`""` for the first one). A rule on it that sends a
  `timer` gives "after ten seconds here", counted anew for every visit.

## Events

One frame goes in this order: shared values, then the events the host raised, then
the time of the screen in view, then that of the rules for any screen, then at most
one move. So a rule that hears `/data/weather/arrived` already reads the new wind.

An event goes to the screen in view and then to `rules`. A key goes to the part
that has the focus, then to the screen's rules, then to `rules`; a key that a field
took reaches only rules that say `whileTyping`. Every rule that listens fires, once.
What a screen raises itself with `emit-intent` is heard by `rules` as well.

`argand_scene_project_next_event` gives your program what happened, with the screen
it came from. By custom a document tells its program things at `/out/<name>`. The
player adds two of its own:

| Event | Payload |
|---|---|
| `/project/moved` | `{"from": "menu", "to": "map"}` |
| `/project/refused` | `{"asked": "to-map", "why": "It starts from another screen"}` |

Your program hears everything that happens on a screen: the keys a rule asked for,
the timers, the clicks. What it raised itself it knows already, so that is left out.
A rule that could not do its work is named by `argand_scene_project_error` until your
next call.

256 events wait for the program. When nobody fetches them the oldest go, and the
next one that is fetched says how many. Rules are not affected: a program that
listens to nothing still works after a hundred thousand of them.

## The same cells, twice

Live data never repeats itself, which is lovely on a wall and useless in a test. So
write down what happens and when, and every run draws the same cells, in any
language and in Argand Stage, halfway through a transition too:

```
# The boats come in.
at 1200 key b
at 1400 dump in-the-move.cells
at 2500 raise /app/order-in 3
at 4000 webhook dock-bell {"berth": 4}
at 4100 dump after.cells
```

| Line | What it does |
|---|---|
| `key NAME [ctrl] [shift] [alt] [held]` | One key: a character, or `enter`, `escape`, `tab`, `backspace`, `insert`, `delete`, `home`, `end`, `pageup`, `pagedown`, `up`, `down`, `left`, `right`, `space`, `f1` to `f12` |
| `text WORDS`, `paste WORDS` | Typed key by key, or pasted at once |
| `move X Y`, `down X Y`, `up X Y`, `click X Y`, `wheel X Y DY` | The pointer, with `ctrl`, `shift`, `alt` and, for a button, `right` |
| `raise EVENT [NUMBER] [JSON]` | An event from the program |
| `set FIELD JSON` | A shared field the program sets; `null` for no value |
| `go ID` | A move, a screen or `back` |
| `webhook ID BYTES`, `answer ID BYTES` | What a connection sent. For one that reads lines, text or CSV, `"a JSON\nstring"` holds several lines |
| `fault ID WHY` | A connection that did not answer |
| `dump FILE` | The frame at that time |

Times are milliseconds from the start and never go back. A line is done just before
the first frame that has reached its time, and a `dump` is that frame. A program
hands the file to `argand_scene_project_script` and asks
`argand_scene_project_script_dump` after every frame; nothing else changes in how it
runs, and no connection is asked for anything.

## What a source sent

The player does not fetch anything. Your program does, and hands over the bytes:

```json
"connections": [{"id": "weather", "reads": "json", "everyMs": 60000,
                 "take": [{"from": "/current/wind", "to": "wind"},
                          {"from": "/harbors", "to": "boats", "each": ["/name", "/speed/knots"]}]}]
```

```c
argand_scene_project_deliver(project, "weather", bytes);
argand_scene_project_fault(project, "weather", "no answer in 10 s");
```

`reads` is `json`, `lines` (a list of texts), `text` (one text) or `csv` (a list of
rows, or of objects when `header` is `true`). `from` is a JSON pointer into that,
where `-1` is the last of a list, and `""` is all of it. `each` picks the columns
of a table out of every item, or the one number of a list.

A number may come as a text (`"7.5"`), a yes-no as `yes`, `no`, `1` or `0`. A number
beyond the limits stays what it is unless the field says `"beyond": "limit"`, texts are cut at a character, tables at a
row. A place that is missing leaves its field as it was, with `/known/` false, and
does not stop the others. An answer that cannot be read changes no field at all.

| A screen reads | |
|---|---|
| `/source/weather/state` | `waiting`, `live`, `late` (nothing for twice `everyMs`), `failed` or `mock` |
| `/source/weather/age` | Seconds since the last answer |
| `/source/weather/why` | Why it failed or what was missing, in plain words |

Rules hear `/data/weather/arrived` and `/data/weather/failed`. When it is the others who call, say so with
`"webhook": true`: then they hear `/webhook/weather` too, and what came is already in the fields by then.

What a source sends is data, whatever is in it. It is never read as commands, control
characters become spaces (the end of a line stays one) before a text reaches a cell, and an answer above 1 MiB is
refused.

## Mock data

The server is not up yet, the network is down, or it is Sunday and nothing happens.
Mock data moves every field that a connection sets, without asking anybody:

```c
argand_scene_project_mock(project, "", 0);      /* On: the case and the seed of the document. */
argand_scene_project_mock(project, "huge", 7);  /* Another case, another seed. */
argand_scene_project_mock(project, NULL, 0);    /* Off. */
```

A value is worked out from the seed, the field's id and the time, and from nothing
else. The same seed shows the same values at any frame rate, after a jump, and in all
five languages, so a picture of it can stand in a test. While it is on,
`/source/weather/state` is `mock`, answers are refused, and what the program sets
waits. When it goes off, the fields of the connections have their first values again
and `/known/` is false: a made up number never passes for a real one. A project where no
connection sets a field, and `fields` names none, has nothing to make up; asking for mock
data is refused then, with those words.

The programs that Argand Stage writes have it on their command line, and so has Argand
Stage: `--mock`, `--seed 7`, `--case huge`. The seed and the case turn it on by themselves.
As long as it is on, the window's title ends in "mock data", and a line after the program
has ended says it once more.

```json
"mock": {"on": false, "case": "everyday", "seed": 2030, "everyUs": 1000000,
         "fields": {"wind": {"how": "waves", "wild": 0.6, "low": 5, "high": 40},
                    "crew": {"how": "steps", "everyUs": 5000000}}}
```

All of it may be left out. `fields` says how one of them moves, and brings in a field
that the program sets.

| Of a field | |
|---|---|
| `how` | `steady`, `wanders`, `waves`, `steps`, `recorded` or `like-recorded`. It wanders where it says nothing, but a text that has a `first` stays |
| `wild` | From 0, calm, to 1; 0.3 where it says nothing |
| `everyUs` | How often it has a new value; the `everyUs` of all, a second, where it says nothing |
| `low`, `high` | Between what a number stays; the field's own limits where it says nothing |

A number stays between its limits, a one-of is one of its choices, a table has its
columns, and the rows of its `first` when it has some.

### The awkward cases

Everyday data is the easy part. These are the days that break a screen:

| `case` | What the fields get |
|---|---|
| `everyday` | As above |
| `empty` | Empty texts, tables and lists with nothing in them |
| `one` | One row, one number |
| `long` | Texts as long as they may be, without a space to break at |
| `wide` | Chinese, Japanese, Korean, Czech and Greek, accents written on their own, emoji |
| `missing` | Each field in turn is not there for three seconds |
| `late` | Nothing new for a minute, and `/source/` says so |
| `huge` | The highest, ten times that, and 1000000000000 |
| `below-zero` | Below zero, also where the lowest is 0 |
| `error` | Every source fails with "the server answered 503" |
| `burst` | Everything changes sixty times a second |

### From a recording

What a real source sent can be played again, or lend its range and pace:

```json
"mock": {"fields": {"wind": {"how": "recorded"}},
         "recordings": [{"connection": "weather", "lengthUs": 60000000,
                         "takes": [[0, {"wind": 12}], [30000000, {"wind": 19}]]}]}
```

`recorded` plays it over and over. `like-recorded` makes new values between its lowest
and its highest, as often as it had some. A recording has at most 256 KiB.

## When something is wrong

`argand_scene_project_create` says `where: why`, such as
`$.moves[2].to: No screen has this id`, and makes nothing. While it plays, a rule
that cannot run changes nothing and stops nothing: the frame is finished, the call
returns the failure, and `argand_scene_project_error` names it.

## What else the program does

- `ArgandDispatchResult.copied` says that somebody copied something;
  `argand_scene_project_copied` has the text for the system's clipboard.
- `argand_scene_project_set_cell_pixels` says how many pixels a cell has, so that a
  round picture is round on every screen, also on those made anew.
- `argand_scene_project_take_pressed_key` gives the key of a hint somebody pressed,
  such as "n next". Call it after each dispatch until it is false, and handle the
  key like one from the keyboard; it is found even when the press changed the screen.
- `argand_scene_project_set_finger_size` says how many cells a finger covers, before
  its events; the hints of every screen are then as large as a finger needs.

`argand_scene_project_scene` hands out the scene of a screen, or the one with the
shared data, to look into. `ArgandSceneProjectOptions.prepare` is called with each
scene before its commands run, to register operations, callbacks or packs of your
own, and the optional vocabularies such as `argand_scene_register_spatial`.
