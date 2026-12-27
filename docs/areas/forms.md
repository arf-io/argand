# Forms

Ask a person for a name, a number, a secret, a choice and a yes, and hear
back only when all of it holds up. A form lists its fields, checks each one
when the person leaves it, says what is wrong right under the field, and will
not be sent until nothing is.

## In a scene

```json
{"op":"form","id":"signup","submit":"Join",
 "fields":[
  {"name":"name","label":"Name","hint":"as on the door","required":true,"minLength":3},
  {"name":"password","label":"Password","kind":"secret","minLength":8},
  {"name":"again","label":"Again","kind":"secret","sameAs":"password"},
  {"name":"age","label":"Age","kind":"number","whole":true,"minimum":0,"maximum":150},
  {"name":"colour","label":"Colour","kind":"choice","choices":["Red","Green","Blue"]},
  {"name":"news","label":"Letters from us","kind":"toggle"},
  {"name":"notes","label":"Notes","kind":"lines","rows":3}]}
```

A field is one of six kinds:

| `kind` | What it is |
| --- | --- |
| `text` | One line. This is what a field is when it says nothing. |
| `secret` | One line shown as dots. It is never copied or cut, and no snapshot holds it. |
| `lines` | Several rows; `rows` says how many are shown, four when it says nothing. |
| `number` | One line that must read as a number: `42`, `-3.5`, `+7`, `.5`, `1e3`. |
| `choice` | One of `choices`. |
| `toggle` | Yes or no. |

Labels stand beside their fields, and above them where the form is too
narrow for that. A form that is taller than its room moves its fields closer
together, then scrolls, and shows at its right edge which part is in view.
It scrolls itself, so give it room of its own and not a viewport.

## Keys

- **Tab** and **Shift+Tab** go from field to field, and leave the form at
  its ends for whatever comes next on the screen.
- **Up** and **Down** do the same where the field has no use for them; in a
  field of several rows they move through its rows first.
- **Enter** goes on to the next field, and sends the form from the last one
  and from its button. In a field of several rows it breaks the line, and
  Control+Enter sends.
- **Left**, **Right** and **Space** change a choice; a letter goes to the
  next entry that begins with it. **Space** flips a toggle.
- **Escape** asks to cancel.

In a text field everything a person expects works: whole characters however
wide they are, right to left, Shift with a move to select, Control or Alt
with the arrows for a word, Control+Backspace for a word gone, Control+Z and
Control+Y, a double press for a word and a triple one for the line, a held
press to select, and copy, cut and paste where the program lets its keys
through ([links and copying](links-and-copy.md)).

## Rules

| Field | Rule |
| --- | --- |
| `required` | A text must hold something that is not a blank; a toggle must be on. |
| `minLength`, `maxLength` | Characters as a person counts them: a letter with its accent is one, and so is an emoji made of several. |
| `minimum`, `maximum`, `whole` | A number's range, ends included, and no fraction. |
| `sameAs` | The text of another field, by its name. |

A field that is not required and left empty passes. The sentences are stock
English: "Required", "At least 3 characters", "At most 12 characters", "A
number is required", "A whole number is required", "At least 0", "At most
150", "Does not match", "One field needs a look", "3 fields need a look".
`messages` gives the form sentences of its own, with
`{n}` where the number goes, and a field's `message` is said for whatever
stock rule that field fails.

## What a person sees

A form says where you are, what is right, what is wrong and what is missing.
It says it with marks and letters, and then once more with color. Turn the
colors off and nothing is lost.

- The label of the field you are in is bold and brighter than the others.
- What is still to be written on has a line under it, as on paper.
- `!` at the end of a field: this is wrong, and the sentence below says why. A
  small tick: this was looked at and is right. No mark: nobody has looked yet.
- After a try that did not pass, a line above the button says "3 fields need a
  look". It counts down as you mend them. Enter or a press on it takes you to the
  first one, on whatever step it is.
- The button is quiet while something is missing, and bold once every rule
  passes. It has an arrow at each side while it is the one that Enter presses.

In a scene the colors are the palette's own, by their roles: `$bad` for what is
wrong, `$good` for what is right. `style` gives a form others.

## What it tells you

| Event | Value | Payload |
| --- | --- | --- |
| `form-changed` | the field's number | `field`, and its `text` (or `on` for a toggle; a secret's text is left out) |
| `form-submitted` | -1 | `values`: every field by its name, a toggle as true or false |
| `form-refused` | the first wrong field's number | `field` and `error` |
| `form-cancelled` | -1 | |
| `form-stepped` | the step shown now | |

A later command for the same form keeps what the fields of the same name
and kind hold, so `text`, `selected` and `on` say what a field starts with.

## Steps

```json
{"op":"form","id":"order","steps":["Who","Where"],
 "fields":[
  {"name":"first","label":"First","required":true},
  {"name":"street","label":"Street","required":true,"step":1}]}
```

With `steps` the form shows one step at a time under "1 / 2" and its title,
with Back and Next beside the button. Next checks the step it leaves, and
the last step's button checks them all and shows the step of the first
field that is wrong.

## In an application

Include [`<argand/form.h>`](../../include/argand/form.h) and mount with
`argand_form_mount`. Read a field with `argand_form_get`, which gives its
name, kind, text, chosen entry, state and what is wrong with it;
`argand_form_field` finds a field by its name. `argand_form_set` sets what a
field holds without telling anybody, as a program does when it fills a form
in. Read what a person did with `argand_tree_peek_intent` and
`argand_form_event_decode`.

Two things only a program can know:

- A rule of its own: a field's `check` callback is asked after the stock
  rules pass, and answers with a message or with nothing.
- A fact from elsewhere, such as a name that is taken:
  `argand_form_set_error` puts a message under a field, which stays until
  the person changes the field.

`argand_form_check` checks everything without sending, `argand_form_go`
moves the form's place to a field and shows it, and `argand_form_configure`
replaces the fields and keeps what those of the same name and kind hold.

| Setting | Stock value |
| --- | --- |
| Fields | 256 |
| Bytes of one text | 4,096 |
| Entries of one choice | 1,024 |
| Rows shown of a field of several rows | 4 |
| Columns of a field, on a screen that has more | 60 (`fieldColumns`) |

Typing or pasting that would make a text longer than its bytes is not
taken.

## Not yet

Text that an input method is still composing is not shown in the field; a
terminal composes by itself and sends finished text, which works. A choice
shows one entry at a time and has no list that opens. There is no date, time
or file field.

The [form consumer](../../tests/consumer/form.c) runs every case on this
page.
