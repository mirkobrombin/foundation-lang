# 0064: Names for what a program paints

Status: proposed

## User problem

A game paints some things without a component: a map, the picture of an object, a gauge, the line of a
story. In Strata these are the calls of `web.Paper` and `screen.Canvas`, and in a window a `Surface`. A
screen reader finds nothing there. `Screen.Own` covers the parts that somebody can press or write in,
because each of them is a component. A picture, a value that only shows, and a group of such parts have
no component to give a name to.

## Design

```foundation
screen.Own(ui.Area { X = 20.0 Y = 80.0 Width = 320.0 Height = 240.0 })
screen.Painted(ui.Description { Name = "Map of the valley" Reads = .Group })
screen.Own(ui.Area { X = 140.0 Y = 120.0 Width = 24.0 Height = 24.0 })
if screen.Button("Tower, two guards") { state.goal = 2 }
screen.Own(ui.Area { X = 60.0 Y = 200.0 Width = 90.0 Height = 12.0 })
screen.Painted(ui.Description { Name = "Water" Reads = .Progress Now = 40 High = 100 })
screen.End()
screen.End()
```

- `Screen.Painted(description)` opens a component without shapes. `Own` before it gives the place. What
  follows until `End` is inside it, for the screen reader and for the keyboard.
- `Description` has `Name`, `Reads`, `Value`, `Help`, `Low`, `High`, `Now` and `On`, with the meaning that
  they have in `Reading`. All but `Name` have a default, and `Reads` starts as `.Group`.
- `Reads.Picture` is new, for a picture without parts.
- `Painted` takes the kinds that only show: `Group`, `Picture`, `Text`, `Heading`, `Status`, `Progress`,
  `List`, `ListItem`, `Table`, `Row`, `Head` and `Cell`. What somebody uses stays a component with `Own`,
  so that the keyboard reaches everything that the pointer does.
- `web.Paper` and `screen.Canvas` keep their functions. The names belong to the session that is drawn over
  them, so there is one tree and one order for the keyboard.

## Compatibility

`Painted`, `Description` and `Reads.Picture` are new. A program that matches on `Reads` without `_` has to
add the case.

## Diagnostics

No new compiler diagnostics. A kind that somebody uses, as `.Button`, is read as a group, and
`Session.Read` shows this in a test.

## Implementation

A node of a new role that has no shapes, as a component with `Own` has none. `Session.Read` takes its
kind from the description. The picture becomes `IMAGE` in AT-SPI, `Image` in UI Automation,
`NSAccessibilityImageRole` in AppKit and `role="img"` on pages.

## Tests

A program with the map above in `tests/cases/accept`, which prints what `Session.Read` gives, natively and
in JavaScript. The reader tests of the three systems look for the picture and for its parts.

## Alternatives

- A name on each call of `Paper` and `Canvas`. These calls draw single letters and boxes, many for one
  thing, and they know no order for the keyboard.
- A list of names beside the drawing. The program would keep two trees that have to agree.
- Only `Text` with `Own`. It gives a name and no group, picture or value.
