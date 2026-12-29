# 0055: Keyboard and screen readers in Foundation UI

Status: proposed

## User problem

A component of Foundation UI could be pressed with the pointer, and most of them with Tab and Enter. A
menu, a calendar or a choice of three sizes needed one stop for each part. A native window and a canvas
said nothing to a screen reader, so somebody who does not see the screen could not use the program.

## Design

`foundation.ui` keeps the rules in one place, for windows, canvases and HTML. The parts of a group are one
stop of Tab, and the arrows go from one to another. A menu opens with the arrows and closes with Escape, a
dialog keeps the keyboard, and what closes gives it back to what opened it. The keys are those of the ARIA
Authoring Practices.

`Session.Read` gives the components of a frame as a list of `Reading`: what each one is, its name, value,
place and state, and which one holds it. `PressElement`, `FocusElement`, `SetElement` and `Choose` do what a
screen reader asks for. The number of an element stays the same between frames.

`foundation.ui.window` gives this list to the system, only when a screen reader asks for it:

- Linux: AT-SPI over D-Bus, in a thread of its own. `libdbus` is looked for when the program runs.
- Windows: a provider of UI Automation, which answers `WM_GETOBJECT`.
- macOS: one object of `NSAccessibilityElement` for each component.
- Canvas: elements with the same roles over the canvas, which nobody sees and which have the focus.

On HTML the browser needs nothing more than the elements that `ui.Mount` already makes. They get the
roles `radiogroup`, `radio` and `group`, and `tabindex="-1"` where the arrows go.

A window now also follows the size that the system gives to everything on Windows and X11, so its places
are right for a screen reader and its text is as large as in the other programs.

## Compatibility

`Session` gets `KeyUp`, `Read`, `Drawings`, `PressElement`, `FocusElement`, `SetElement` and `Choose`.
Nothing changes its meaning, and programs do not have to be changed. `Escape` closes only the menu or the
dialog on top. A part of a choice in HTML has `role="radio"` and `aria-checked`, where it had
`aria-pressed`: a style sheet that looks for the old name has to change.

## Diagnostics

A window without D-Bus, or on a system without a screen reader, works as before and says nothing.

## Implementation

The rules are in `foundation/ui/reach.fn` and the list in `reading.fn`. `providers/window/native/reader.c`
keeps the list for the three systems, and `reader_linux.c`, `reader_windows.c` and `reader_macos.c` give it
to them. `mirror` in `web/window.mjs` makes the elements over a canvas.

## Tests

`tests/cases/accept/ui-keys.fn` uses every component with keys, without a window, natively and in
JavaScript. `providers.window.page-access-keys` does 56 steps with the keyboard in a browser, as HTML and
on a canvas, and compares the trees that the browser gives to a screen reader. `providers.window.reader`
uses the window from another program: through AT-SPI, UI Automation and AXUIElement.

## Alternatives

- AccessKit does the same for the three systems, in Rust. The SDK would need a library for each system and
  a second description of the components.
- A tree that is always kept up to date costs work in every window, also when nobody asks for it.
