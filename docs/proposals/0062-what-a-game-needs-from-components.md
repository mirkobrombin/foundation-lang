# 0062: Numbers, colors, tips and blocks in Foundation UI

Status: accepted

## User problem

An editor for games and the menu of a game draw their own controls today, because the package has no field
for a number that somebody can pull, no way to choose a color, no short explanation of a button, and no
panel with the sides of a block. Each program writes them again, and none of them works with the keyboard
or a screen reader.

## Design

- `Number` with `Label`, `Low`, `High`, `Step`, `Digits` and `Tokens`, and `Screen.Number` for a whole
  number. The value is an `f64` of the program. The text stays as somebody writes it, also when it is only
  half a number.
- `ColorField` with `Label`, `Words` and `Tokens`. It is made of a button, three sliders and a field, so
  the keyboard and a screen reader need nothing new. The program keeps a `PickedColor`, because a grey
  does not say which hue it had.
- `Tint` and `TintOf` turn a color into its hue, strength and brightness and back.
- `Screen.Tip(words)` belongs to the next component, as `Key` and `Drag` do.
- `Paint.Upper` and `Paint.Side` are the colors of the two sides that `Deep` shows. `CardTokens.Deep` gives
  a card the same shape. `Card.Paint` and `Screen.Holder` are for cards what `Button.Paint` and
  `Screen.Pressable` are for buttons.
- The sides of a block take room above it and on its right, so they never cover what is beside it.
- An open menu stays in the window: it moves to the side, and goes above its button when there is no
  room under it.
- `Screen.MenuUnder` is for menus what `Pressable` is for buttons. `ColorField.Deep` gives sides to its
  button.
- `Cursor.Sides` is the pointer over a number that can be pulled.
- `Reading.Help` has the words of the tip.

## Compatibility

A look with `Slant` off has no light across its buttons. All other names are new. A program that makes a
`Reading` or matches on `Cursor` by itself has to add the new field or case;
both came with this version.

## Diagnostics

No new compiler diagnostics. A number that cannot be read or is outside of its limits marks its field, as
`Wrong` does.

## Implementation

`foundation/ui/number.fn`, `tint.fn` and `tip.fn`. A number is a node of the kind `Field`, so writing,
choosing and input methods stay the same. Pulling sends steps and not values, and the drawing of the
program adds them. The text of a number comes from additions and multiplications only, so it is the same
in native programs, in WebAssembly and in JavaScript. The tip becomes the description of a component in
AT-SPI, its help text in UI Automation and AppKit, and `aria-description` on pages.

## Tests

`ui-number.fn` in `tests/cases/accept`, natively and in JavaScript. `providers.window.number` compares
pictures, and `providers.window.page-number-use` pulls, writes and rests on a button with the pointer, as
HTML and on a canvas.

## Alternatives

- `<input type="number">` has its own buttons in each browser, takes letters such as `e`, and cannot be
  pulled.
- A square for saturation and brightness is quicker with a pointer, and cannot be used with the keyboard
  in a way that a screen reader explains.
- The `title` attribute shows only for the pointer, and not in windows.
