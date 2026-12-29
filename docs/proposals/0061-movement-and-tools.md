# 0061: Springs, sliding components and tools in Foundation UI

Status: proposed

## User problem

When a list changes its order, its lines jump to their new places and nobody can follow them. A program
that wants to show a number on its way to another one has to count the time by itself. Three effects of
buttons have names and show nothing. Who changes a color of the look has to build the program again, and
cannot see which component is where in a window.

## Design

`Screen.Glide()` belongs to the next container, as `Key` belongs to the next component. The package
compares the place of each component in two frames and lets a spring take it from one to the other. The
program describes only the result, and its values do not know about the movement.

`Screen.Spring(name, target) f32` and `Screen.SpringCount(name, target) i32` are for the values that a
program draws itself. The spring lives in the screen under its name for as long as each drawing asks for
it.

The effects `.Wave`, `.Burst` and `.Fold` show on HTML pages, on a canvas and in windows.

`Looks` is a pair of looks with a form as text. `With` reads a text over the values that are there, so a
file can have one line.

The tools are a program of the package that is drawn next to the one of the user, in the same session:
`WithTools<S>` holds both. They are in the program only when it starts with `ui.MountWithTools`,
`window.RunWithTools` or `window.PageWithTools`.

## Compatibility

The effects showed nothing before, and all other names are new. `Box` gets the fields `Wave` and
`Strength` with zero as their value, for a program that draws the shapes itself. `Progress` keeps its
value from 0 to 100, because a spring goes further.

## Diagnostics

No new compiler diagnostics. `Looks.With` returns a `LookFault` with the number of the line, and the tools
show it.

## Implementation

`foundation/ui/spring.fn`, `effect.fn`, `looks.fn` and `tools.fn`. A spring moves in steps of one
millisecond, so it goes the same way on slow and on fast screens. On a page of elements the browser moves
them with the same curve, and the program does not run meanwhile. The shader of the window draws the
wave. The native part of the window reads and writes the file of a look, and reads it again only in a
window with tools.

## Tests

`ui-spring.fn` and `ui-tools.fn` in `tests/cases/accept`. `providers.window.motion` and
`providers.window.tools` compare pictures. `providers.window.page-motion-use` checks that a page that has
come to rest asks the browser for nothing, and `providers.window.page-tools-use` uses the tools, both as
HTML and on a canvas.

## Alternatives

- Movement for every container, without `Glide`, would also move what a program only replaces.
- An inspector in a window of its own would need a second session and a way to bring the events of one to
  the other. The tools of a browser show elements and not components, and do not exist for a window.
- A look in JSON would need a parser in every program with a page.
