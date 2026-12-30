# 0060: Long lists, dragging, charts and code in Foundation UI

Status: accepted

## User problem

A program that shows all its letters, flights or files with `Item` and `TableRow` makes one component for
each of them, in every drawing, also for those that nobody sees. There is also no tree, nothing can be
dragged, and a field shows a program as plain text.

## Design

`Screen.List`, `Screen.LongTable` and `Screen.Tree` take the number of all rows and return a range,
`Rows { First Last }`. The program draws only this range: the rows in sight and at least eight on each
side. All rows have the same height, so the package knows where each one is without asking for it.

`Drag(value)` and `Drop(name)` belong to the next component, as `Key` does. What is dragged is a text, so a
drop between two lists needs no shared type. `Drop` returns the value in the drawing after the drop.

`Curve` draws a line through values that `Bars` draws as bars, and has the same arguments. `Code` is a
component with its own tokens for the colors of words, quoted texts, numbers and comments. It takes the
words of the language from the program, and does not parse.

In HTML a list is an element that the browser scrolls, and its rows are elements. The room over and
under them is empty. The colors of `Code` are in a layer under a `textarea`.

## Compatibility

`Shape` gets the cases `Clip` and `Unclip`, and `Reads` gets `List`, `ListItem`, `Tree` and `TreeItem`. A
`match` on them without `_` in a program that draws its own window has to add these. Both types are new in
1.8. `Item` in a `List` has the same arguments and result as anywhere else.

## Diagnostics

These stop the program with a message that names the rule:

- a list with a row that is not its own, a table without its heads, a row with more texts than columns;
- more rows than the list asked for, except in the drawing that answers an event, because the answer can
  open a branch of a tree;
- `Drag` with an empty value, `Drop` with an empty name.

## Implementation

`foundation/ui/long.fn`, `carry.fn` and `code.fn` have the components, and `pointer.fn` the finger that
goes on after it leaves the screen. A window cuts the shapes of a list with the scissors of the graphics
card, one part for each `Clip`.

AT-SPI gets the interfaces `Table` and `TableCell`, UI Automation `Grid`, `Table`, `GridItem`, `TableItem`
and `SelectionItem`, and AppKit rows and columns. They count the rows that are not drawn.

## Tests

`ui-long.fn`, `ui-drag.fn` and `ui-code.fn` in `tests/cases/accept` run natively and in JavaScript.
`tests/projects/ui-big` has a list and a table of a hundred thousand rows. `providers.window.big` compares
its pictures, and `providers.window.page-big-use` uses it with the pointer, the wheel, a finger and the
keyboard, as HTML and on a canvas. The tests of the screen readers go through a list, a table and a tree.

## Alternatives

- A function for each row, called by the list, could have rows of different heights. It would need the
  values of the program inside a closure that lives in the list.
- Measuring all the rows once would allow different heights too, at the cost of a slow first drawing.
