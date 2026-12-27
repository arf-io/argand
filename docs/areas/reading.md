# What the screen says

A screen is a picture. Now and then somebody needs the words: a person who
listens to it, a test that looks for a button by its name, a search, or a
program that has to tell what it shows. One call gives the visible screen as a
list, in the order a person reads it.

## In a program

```ts
scene.command([{ op: "form", id: "stay", submit: "Reserve", fields: [
  { name: "name", label: "Name", required: true },
  { name: "moon", label: "Full moon, please", kind: "toggle" }] }]);
scene.render({ columns: 40, rows: 12 });
console.log(scene.read().text);
```

```
form
  text field "Name", highlighted
  checkbox "Full moon, please"
  button "Reserve"
```

The same thing comes as a list. Each item has a role, a name, a value, its
states, how deep it lies, where it is on the screen, and its place among its
kind, such as the third of seven.

| | A tree | A scene |
| --- | --- | --- |
| C | `argand_tree_read` | `argand_tree_read(argand_scene_tree(scene), ...)` |
| Go | `tree.Read(false)` | `scene.Read(false)` |
| Rust | `tree.read(false)` | `scene.read(false)` |
| Python | `tree.read()` | `scene.tree.read()` |
| TypeScript | `tree.read()` | `scene.read()` |

- The answer is a copy. It stays as it is when the screen changes.
- Read after a publish or a render. Before the first one there is nothing to
  read, and the call says so.
- `front_only` leaves out what a dialog keeps the keys from. Without it those
  items are told, and marked `behind`.
- The text is the same for the same screen, so a test can keep it in a file and
  compare.

## Order

The order is that of the tree, which is the one the Tab key takes: a component
comes before what is in it, and what is in it stands in the order it was added.
What you see at the left was usually added first. If it was not, both Tab and
the reading go the other way, and the cure is to add it first.

Only what can be seen is told. What is scrolled out, has no room, or lies
wholly under something else is left out.

## Names

A button is called what it says. A slider, a picture or a model has no words of
its own, so give it some:

```json
{"op":"slider","id":"heat","maximum":30,"step":1,"value":21,"says":"Oven"}
```

```
slider "Oven" = "21"
```

`says` works on every element and changes nothing on the screen. An empty one
takes the name away. In a program it is `argand_tree_set_name`, or `SetName`,
`set_name` and `setName`.

## What is told

Every stock component tells its own parts: a table its headings, rows and cells,
a menu its entries and which of them open, a form its fields and which are
refused. The [readings of all of them](../../tests/fixtures/reading) are files in
the tests.

A component of your own gives the words it painted, without its lines and
blocks. Mount labels and buttons in it, and those tell themselves.

What stands in a password field is never told: the item is marked `secret` and
has no value.

## Not yet

- A component of your own cannot yet say its own roles and states.
- No host hands the reading to a screen reader by itself. A program can.
- A bar or a sparkline in a table on a row source reads as an empty cell.
- A drawing reads as an image, with the name you gave it or with none.

## Files

`include/argand/reading.h`. The tests are
[reading.c](../../tests/consumer/reading.c) and
[scene_reading.c](../../tests/consumer/scene_reading.c).
