# 0063: Components that a program draws by itself

Status: proposed

## User problem

An editor or a game has parts that no package draws: a tile with the picture of a material, a key on a
time line, the line of a menu that leans with the scene. Until now such a program had to do everything
by itself: find what is under the pointer, move the keyboard from part to part, write in fields and
answer a screen reader. Most programs leave the last ones out.

## Design

```foundation
screen.Own(ui.Area { X = 20.0 Y = 80.0 Width = 96.0 Height = 76.0 })
if screen.Button("Red brick") { state.material = 3 }
const touch = screen.Touched()
drawTile(3, touch.Over || touch.Keyboard)
```

- `Screen.Own(place)` belongs to the next component, as `Key` and `Tip` do. The component has this place in
  the frame, over what is laid out, and the frame has no shapes for it. A later one is over an earlier
  one.
- `Screen.Touched()` returns a `Touch` for the component that was added last: whether the pointer is over
  it, whether it is held, whether the keyboard is on it, whether somebody writes in it and whether its tip
  has to show.
- A field that somebody writes in has its text, its caret and what they chose in the frame, and no box. The
  program draws the box under them. `ControlTokens` has `Pad` and `Size`, the room beside the text and how
  large the letters are, so that the text stays where the program draws it at other times.
- `Session.Leave()` takes the keyboard away from the field, for a program that ends the writing by itself.
- `Dialog` with a place of its own covers that place only, and has no title in the frame. The keyboard goes
  into it when it opens and back when it closes, so it fits the menus that a program draws.

The program draws while its function runs, or keeps what it has read for later. It draws again when
`PointerMove` returns true, or in each picture of a game.

## Compatibility

All names are new.

## Diagnostics

No new compiler diagnostics.

## Implementation

`foundation/ui/own.fn`. The place is part of the node, and the last step of the layout puts the component
there. In HTML the element has the same place with `position: absolute` and is transparent, so it works
over a canvas.

A game draws in every picture. `foundation/ui/again.fn` goes over the last drawing while each component is
the same, and builds only from the first one that is different. `Session.Drawings` counts a drawing of
`Refresh` only when something was, so a program can keep its frame until then.

## Tests

`ui-own.fn` in `tests/cases/accept` presses, writes, uses the keyboard and opens a dialog.
`ui-again.fn` changes a program 400 times and compares it each time with one that starts with the same
values.

## Alternatives

- A function that paints, given to the component, would need the drawing interface of each game in the
  package.
- Shapes with numbers in the frame, which the program replaces with its own drawing, split the code of one
  component over two places.
