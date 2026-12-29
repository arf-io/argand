# Tab goes everywhere

Put the mouse away. Press Tab, and a bright mark lands on the first thing you
could have clicked. Tab again for the next, Shift+Tab to go back, Enter or
Space to press it. It works in a menu, in a toolbar you drew yourself and on a
whole page of pictures, in a terminal, a browser and a window, and a component
that already takes clicks needs no new code to be pressed.

## Turning it on

It is one switch in the policy that you already hand to the dispatcher:

```c
const ArgandDispatchPolicy policy = {.traverse_focus = true};
argand_tree_dispatch(tree, now, &event, &policy, &result);
```

From there Tab walks from one focusable node to the next. In a program built
with the app kit it is on already.

## Many things in one node

A program that draws its own page often draws all of it in one node. It says
where its buttons are, while it paints them:

```c
static ArgandResult paint(const void *state, ArgandPaintContext *paint, ArgandCellSize size)
{
    draw_a_button(paint, 2, 1);
    return argand_paint_stop(paint, &(ArgandFocusStop){.bounds = {{2, 1}, {10, 1}}, .id = SAVE});
}
```

That is a **stop**. Enter on it sends the node the same press and release that
a mouse sends, in the middle of the stop, so the code that answers a click
answers the key as well. The order is that of reading: by `section`, then down
the rows, then along each. A header, a column and a footer are three sections.

| Kind | What it says |
|---|---|
| `ARGAND_STOP_CLICK` | a click here does something |
| `ARGAND_STOP_COVER` | something lies on top here, so what is under it is out of reach |
| `ARGAND_STOP_ALONE` | a dialog begins: Tab stays in what is said from here on |
| `ARGAND_STOP_CHOSEN` | the arrow keys chose this one, and Tab goes on from it |
| `ARGAND_STOP_KEY` | this is a key: a press here is that key, typed |

What is scrolled out of sight can be reached too. In a viewport the tree does
the scrolling. A program that scrolls by itself gives a function with
`argand_tree_set_focus_reveal`: it is asked for the next section, begins to
bring it into view, and the focus waits for it to arrive. Until it has, Enter
and Space do nothing: nobody presses what they cannot see yet.

## Keys you can press without a keyboard

`n next   m mirror   esc back`. Lovely, unless you are holding a phone. So make
the hint the button:

```c
argand_label_mount(tree, parent, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true},
                   &(ArgandLabelOptions){.text = {text, strlen(text)}, .keys = true}, &hint);
```

or `"keys": true` on a label in a scene. Argand reads the line, finds the keys
in it, and each one with its words becomes something to click, to tap, and to
reach with Tab and press with Enter. What arrives is the key itself, for
whatever had the focus before, so the code that already answers `n` answers a
thumb. Not a line of yours changes, and `n` still works, of course.

A narrow window is where thumbs live, so give the line `ARGAND_WRAP_GROUP`
(`"wrap": "group"`) and room for a second row: it then breaks between two hints
and never inside one. A hint that has been cut off is a button nobody gets.
Between two rows of hints the nearer one is meant, so there a finger has less
than its 44 pixels: one row, where there is room for one, is kinder.

It knows letters, `esc`, `enter`, `space`, the arrows by sign and by name, `f1`
to `f12` and the rest, with `ctrl+`, `alt+` and `shift+` before them, side by
side (`+ - zoom`) or as a range (`1-9`: each press is the next one). Keep two
spaces, a dot or a bar between one hint and the next. "a great many pages" is
prose, and stays prose.

A thumb is not a mouse pointer. For a finger each hint is at least 44 pixels
wide and high, however small it is drawn, and where two of them would overlap
the nearer one wins. The hosts for the web and GTK see to it, and
`argand_tree_set_finger_size` is for a host of your own.

Drawing the line yourself? `argand_key_hints` reads any text, and
`argand_key_hint_stop` turns what it found into stops. A program of the app kit
calls `argand_kit_key_hints` once, after the line.

## Programs that want Tab themselves

`argand_tree_set_tab` says it for one node:

| Use | What Tab does there |
|---|---|
| `ARGAND_TAB_AUTOMATIC` | goes through the stops; without stops, or while text is typed, the component is asked first |
| `ARGAND_TAB_KEPT` | the component is always asked first: an editor in which Tab writes |
| `ARGAND_TAB_TAKEN` | the component never sees it: an editor that Tab leaves |
| `ARGAND_TAB_INNER` | goes into the tree that the component shows, and out again at its end |
| `ARGAND_TAB_PASSED` | walks past; a click still gives it the focus |

Leave `traverse_focus` out of the policy and no Tab is taken anywhere.

## The mark

One row or two are filled. Anything larger gets a thin line round it, calm
enough to look at all day: letters on its way stay and take its colour, and a
picture makes room. The colour is amber on dark, blue on light, or another where
neither would stand out. A program that has an accent of its own says so
(`accent`), and gets it wherever it stands out by 3 to 1. Once the mark has a
colour on a thing it keeps it, however wildly the picture behind it dances, and
picks another only when most of what is behind it no longer lets it be seen.
`argand_tree_set_focus_options` changes all of it: `mark` is `calm` (also called
`automatic`), `strong` (or `edge`: a solid frame one cell wide, to be found from
across the room), `fill` or `none`; `color` is yours to choose, and `ascii` draws
the line with `+`, `-` and `|`. With `none` you draw your own from
`argand_tree_focus_stop`. A press of the pointer puts the mark
away; the next Tab brings it back where it was.

## Leaving at the end

After the last stop comes the first. With `ArgandFocusOptions.leaves` Tab is
left unused there instead, for whatever is around the tree: the links of a web
page, the other widgets of a window. A modal window keeps the focus until it
closes, either way. `argand_tree_tab_leaves` tells a host beforehand, and
`argand_tree_focus_outside` says that the focus is elsewhere. Then nothing in
the tree is drawn as focused: a component that asks `argand_tree_focus` while it
paints is told that nobody is.

The app kit's web page does this for you: Tab comes into the canvas at the
first thing, goes out after the last, and Shift+Tab does the same backwards.
Nobody is ever stuck in a picture. Escape followed by Tab leaves at once.

## What the person at the keyboard can choose

Every program of the app kit takes these, from its command line, from the
environment, or from the file `keyboard` in the person's Argand data folder,
in this order:

| Flag | Environment | File | Choices |
|---|---|---|---|
| `--tab` | `ARGAND_TAB` | `tab = on` | `on` (as it comes), or `off`: Tab is the program's own key |
| `--focus-mark` | `ARGAND_FOCUS_MARK` | `focus-mark = calm` | `calm` (as it comes: a thin frame in the colours of what is shown), `strong` (a solid one in amber), `fill`, `none` |
| `--finger` | `ARGAND_FINGER` | `finger = 44` | `44` (as it comes), or 1 to 400: how many pixels a key's hint has for a finger; `1` is as it is drawn |

Argand Stage has all three in its menu, and keeps what you choose there.

## Lists that show something beside them

Argand Stage's packs, samples and library show what the chosen row is, next to
the list. There Tab strolls over the rows and chooses none of them, and the
looks of the chosen row come straight after it, so four hundred packs never
stand between you and a picture. Press Right, Up or Down, and that key starts
from the row Tab is on. Enter does what a click there does.

The screens, conditions, moves and map of a project with several screens work
the same way: Tab goes by and changes nothing, and the next key is about the
control Tab is on. Left and Right turn its value, a digit begins its number.
An open list of choices keeps Tab inside until Enter takes one or Escape closes
it, a value being typed is kept as Enter would keep it, and a control that is
waiting to be told a key takes Tab for that key.

## In the other languages

| C | Go | Rust | Python | TypeScript |
|---|---|---|---|---|
| `argand_paint_stop` | `Paint.Stop` | `Paint::stop` | `Paint.stop` | `Paint.stop` |
| `argand_tree_set_tab` | `Tree.SetTab` | `Tree::set_tab` | `Tree.set_tab` | `Tree.setTab` |
| `argand_tree_set_focus_reveal` | `Tree.SetFocusReveal` | `Tree::set_focus_reveal` | `Tree.set_focus_reveal` | `Tree.setFocusReveal` |
| `argand_tree_set_focus_options` | `Tree.SetFocusOptions` | `Tree::set_focus_options` | `Tree.set_focus_options` | `Tree.setFocusOptions` |
| `argand_tree_focus_stop` | `Tree.FocusStop` | `Tree::focus_stop` | `Tree.focus_stop` | `Tree.focusStop` |
| `argand_tree_stop_at` | `Tree.StopAt` | `Tree::stop_at` | `Tree.stop_at` | `Tree.stopAt` |
| `ArgandLabelOptions.keys` | `Label.Keys` | `Label::keys` | `mount_label(keys=True)` | `mountLabel`, its last argument |
| `argand_key_hints` | `KeyHints` | `key_hints` | `focus.key_hints` | `Argand.keyHints` |
| `argand_key_hint_stop` | `KeyHint.Stop` | `KeyHint::stop` | `KeyHint.stop` | `Argand.keyHintStop` |
| `argand_tree_take_pressed_key` | `Tree.TakePressedKey` | `Tree::take_pressed_key` | `Tree.take_pressed_key` | `Tree.takePressedKey` |
| `argand_event_press_key` | `Event.PressKey` | `Event::press_key` | `event.press_key` | `event.pressKey` |
| `argand_tree_set_finger_size` | `Tree.SetFingerSize` | `Tree::set_finger_size` | `Tree.finger_size` | `Tree.setFingerSize` |

A loop of your own reads the keyboard and calls `dispatch` itself. Let it take
the pressed key after each one and dispatch that too, and its hints are buttons.
A project with several screens has the same two of its own,
`argand_scene_project_take_pressed_key` and `argand_scene_project_set_finger_size`.

## Headers

| Header | What it gives you |
|---|---|
| [`<argand/focus.h>`](../../include/argand/focus.h) | `argand_paint_stop`, `argand_tree_set_tab`, `argand_tree_set_focus_reveal`, `argand_tree_set_focus_options`, `argand_tree_focus_stop`, `argand_tree_stop_at`, `argand_tree_tab_leaves`, `argand_focus_mark_parse`, `argand_key_hints`, `argand_key_hint_stop`, `argand_tree_take_pressed_key`, `argand_tree_set_finger_size` |
| [`<argand/component.h>`](../../include/argand/component.h) | `ArgandDispatchPolicy.traverse_focus`, `argand_tree_set_focus` |

## Tests

| Test | What it checks |
|---|---|
| `focus_stops` | The order, what covers what, dialogs, viewports, what is scrolled out of sight, trees in trees, the way out at both ends, every mark, and what is refused |
| `key_hints` | What is read as a key in a line of text, and what is not |
| `key_stops` | A hint pressed by pointer, finger and Tab gives its key to what had the focus before; how large it is for a finger |
| `gallery_keys` | The Gallery's own hints, and an exhibit's: pointer, finger, Tab with Enter, and the key |
| `kit_keyboard` | The three settings: every choice, from the file, the environment and the command line, and what is kept |
| `gallery_tab`, `studio_tab_*`, `front_tab` and the other walks | A script that tabs through a whole program, looks for anything clickable that Tab misses, and compares what Enter does with what a click does |
| `studio_tab_lists` | Tab leaves the chosen row of the packs, samples and library alone, and the next key takes the row Tab is on |
| `studio_move_by_mouse` | A press on a control of a move gives that move the keys |
| `gallery_tab_terminal`, `studio_tab_terminal`, `front_tab_terminal` | Real keys in a real terminal, there and back: the mark has to be on the cells it should be on. They need tmux |
