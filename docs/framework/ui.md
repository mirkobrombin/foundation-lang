# `foundation.ui`

`foundation.ui` defines the first-party interface for native application windows. Applications
choose a provider package explicitly; the base runtime does not link a window system or rendering
library.

The SDK includes `foundation.ui.sdl`, an optional SDL3 and Nuklear provider. Importing that package
adds its native sources and SDL3 link requirement through `foundation.package`.

```text
dependency foundation.ui.sdl 1.15.0 sdk providers/sdl
```

```foundation
package example

import foundation.ui
import foundation.ui.sdl

fn main() i32 {
    const opened = sdl.Open("Example", 960, 640) else { return 1 }
    var window = opened
    window.SetTheme(.Dark) else { return 1 }
    window.SetAccent(ui.Color {
        Red = 95
        Green = 221
        Blue = 122
        Alpha = 255
    }) else { return 1 }

    while true {
        const frame = window.BeginFrame() else { return 1 }
        match frame {
            Closing: { return 0 }
            Active: {}
            Idle: {}
        }
        if window.BeginRoot() {
            window.Titlebar("Example", "ready")
            window.Row(36.0, 1)
            window.Label("Hello, Foundation", .Primary, false)
            window.EndRoot()
        }
        window.EndFrame() else { return 1 }
    }
    0
}
```

## Components

A program can also describe its components once and let the package keep them. This part of
`foundation.ui` makes web pages without a provider, and native windows with
`foundation.ui.window`. The calls of `Window`, described below, keep working beside it.

A program is a struct with its values and a function that draws them. A component that can be used
returns `true` in the drawing after somebody used it.

```foundation
fn draw(&order Order, &screen ui.Screen) void {
    screen.Card("Your order")
    discard screen.Switch("Gift wrap", &order.Wrapped)
    if screen.Button("Buy") { order.Paid = true }
    screen.End()
}
```

`Card`, `Column`, `Row`, `Line`, `Grid`, `Tabs`, `Table`, `TableRow`, `List`, `Tree`, `LongTable` and `Dialog` hold other
components until `End`. `Button`, `Switch`, `Check`, `Slider`, `Field`, `TextArea`, `Choice`, `Menu`, `Bars`,
`Calendar`, `Item` and `Head` can be used. `Title`, `Text`, `Note`, `Status`, `Message`, `Progress`
and `Cell` show something.

The package matches each component with the one of the drawing before by its kind and its order.
Give a name with `Key` to the components of a list that can change its order.

### Numbers, colors and tips

`Number` is a field for a number. Somebody writes it, goes up and down with the arrows, or presses it
and pulls to the side. A number outside of `Low` and `High` stays in the field in red, and the program
keeps the last good one:

```foundation
const height = ui.Number { Label = "Height" Low = 0.0 High = 4.0 Step = 0.1 Digits = 1 }
if height.Draw(&screen, &state.height) { move(&state) }
```

`ColorField` shows a color, and opens sliders for its hue, its saturation and its brightness and a field
for its code. The program keeps a `PickedColor`, made with `PickColor`, and reads its `Value`. `Words`
changes the labels, for a program in another language.

```foundation
const color = ui.ColorField { Label = "Light" }
if color.Draw(&screen, &state.color) { paint(state.color.Value) }
```

`Tip` explains the next component. The words show when the pointer or the keyboard rests on it for half
a second, and a screen reader says them after its name. Do not put there what somebody needs to go on: a
finger does not see it.

```foundation
screen.Tip("Puts another lamp in the room")
if screen.Button("Add") { add(&state) }
```

### Long lists, tables and trees

`List`, `LongTable` and `Tree` can have a hundred thousand rows. They take the number of all the rows
and of those that they show, and return the ones that the program has to draw:

```foundation
const rows = screen.List("Letters", len(state.letters), 12)
for row in rows.First..rows.Last {
    screen.Chosen(row == state.open)
    if screen.Item(state.letters[row].subject, state.letters[row].day) { state.open = row }
}
screen.End()
```

The rows all have the same height. A program draws each row of the range, in this order, and no
others. `Chosen` marks the next line of a list or a tree. `Reveal(row)` before the list brings a row
in sight.

A long table takes the shares of its columns. The first `TableRow` has the heads, which stay in
place. `TableChoice` opens a row that somebody can choose, and `TableRow` one to read:

```foundation
const rows = screen.LongTable("Flights", [3, 1], len(state.flights), 10)
screen.TableRow()
if screen.Head("City", state.byCity) { state.byCity = true }
if screen.Head("Gate", !state.byCity) { state.byCity = false }
screen.End()
for row in rows.First..rows.Last {
    if screen.TableChoice(row == state.chosen) { state.chosen = row }
    screen.Cell(state.flights[row].city)
    screen.Cell(state.flights[row].gate)
    screen.End()
}
screen.End()
```

In a tree the program counts the lines that are open now, and `TreeItem` says how deep each one is and
whether it is a `.Leaf`, `.Open` or `.Closed`. It returns `true` when somebody opens, closes or presses
the line.

In HTML the browser limits the height of a list: Firefox to about 400,000 rows, Chrome and Safari to
more. In a window a list can have as many rows as an `i32` counts.

### Dragging

`Drag` before a component gives it a value, and somebody can take the component to a place that
`Drop` has given a name to. `Drop` returns the value that came:

```foundation
const came = screen.Drop("done")
if came.IsSome() { finish(&state, came else { "" }) }
screen.Card("Done")
for name in state.finished {
    screen.Drag(name)
    discard screen.Button(name)
}
screen.End()
```

A row of a list can have both, so a list changes its order this way. A finger takes something after it
has rested on it. Alt with the arrow up or down takes what has the keyboard to the place before or
after, and Escape puts back what is on its way.

### Charts and code

`Bars` shows each value as a bar and `Curve` as a point of a line. Both take the names, the values and
the chosen one. `Code` is a field for a program, with the numbers of the lines and colors for words,
quoted texts, numbers and comments. The words are those that the program names:

```foundation
discard screen.Curve("Visits", ["Jan", "Feb", "Mar"], [12, 40, 25], &state.month)
if screen.Code("Program", 12, "fn const var for in return", &state.source) { check(&state) }
```

In `Code`, Enter keeps the space at the start of the line and adds some after an open brace, Tab moves the
chosen lines in, and Shift+Tab out. Somebody who comes with Tab and writes nothing goes on with
Tab, and after Escape the next Tab leaves the field.

### Tokens and looks

`Look` holds the colors and the shape that all components share. The tokens of one component
replace them for it.

```foundation
discard screen.Add(ui.Button {
    Label = "Delete"
    Tokens = ui.ButtonTokens { Fill = .Own(ui.Rgb(0xB3261E)) Effect = .Hold }
})
```

A button with the `.Hold` effect acts after somebody held it for one second. `.Light` lights the
place under the pointer. After a press, `.Wave` sends a wave from the place that was pressed, `.Burst`
throws pieces of the color of the button, and `.Fold` folds the button away and back when its text has
changed.

An app makes its own component with the `Component` contract. `delegate` keeps what it does not
change.

```foundation
struct BuyButton implements ui.Component {
    base ui.Button
    delegate base as ui.Component
}
```

For another shape, it changes the `Paint` of a button and draws with `Pressable`, or that of a card and
opens it with `Holder`. The button of a menu has its paint in `MenuUnder`. `Deep` gives both an upper
side and a right side of this many pixels, as a block has. They are lighter and darker than the front,
or have the colors in `Upper` and `Side`:

```foundation
fn Draw(self, &screen ui.Screen) bool {
    var paint = self.base.Paint(screen.LookNow())
    paint.Deep = 6
    paint.Side = .Some(ui.Rgb(0xB34A08))
    screen.Pressable(self.base.Label, "", paint)
}
```

A program can also draw a component by itself, for example over the scene of a game. `Own` gives the next
component a place in the frame, which then has no shapes for it, and `Touched` says what somebody does
with it. The pointer, the keyboard and screen readers work as for any other component:

```foundation
screen.Own(ui.Area { X = 20.0 Y = 80.0 Width = 96.0 Height = 76.0 })
if screen.Button("Red brick") { state.material = 3 }
const touch = screen.Touched()
drawTile(3, touch.Over || touch.Keyboard)
```

A field that somebody writes in has its text and its caret in the frame, and the program draws the box.
`Pad` and `Size` in `ControlTokens` say how much room is beside the text and how large the letters are. A
`Dialog` with a place of its own covers only that place.

`Looks` holds one look for a light ground and one for a dark one. It can come from a text, for example
from a file of its own:

```foundation
const base = ui.FoundationLooks()
const looks = base.With("light\naccent #0B66C3\ndark\naccent #7FC0FF") else { base }
screen.Look = looks.For(screen.Dark)
```

Each line has a name and a value: `accent`, `on-accent`, `surface`, `text` and `line` with a color as
`#0B66C3`, `radius` and `cut` with a number of pixels, and `slant` with `yes` or `no`. The lines before
`light` and `dark` are for both looks, and a line with `//` at its start is a comment. What the text
leaves out stays as it is in `base`. When a line is wrong, the `LookFault` says which one and why. `Text`
writes all the values.

A component that makes its own paint takes its colors from `screen.LookNow()`. It is the same as
`screen.Look`, except while the tools below change it.

### Tools next to a program

`ui.MountWithTools` in place of `ui.Mount`, `window.RunWithTools` in place of `window.Run` and
`window.PageWithTools` in place of `window.Page` show a program with its tools. The key F9 closes and
opens them.

- `Parts` lists the components of the program, each inside the one that holds it. Press one in the list,
  or `Choose on the program` and then the program itself, and the tools show its place and its colors.
- `Look` changes the colors and the shape of all components while the program runs, on a light and on a
  dark ground, and gives them as text.

```foundation
match window.RunWithTools<Order>("Your order", 1100, 760, newOrder(), draw, "order.look") {
    Ok(last): { print(last.State.Program.Name) }
    Err(error): { print(error.Words) }
}
```

The last argument is the path of a file with the look, or `""`. The window reads it twice a second, so a
change in an editor is soon on the screen, and `Save` writes what the tools have changed. A program that
uses `Mount`, `Run` or `Page` does not contain the tools.

### Pages and tests

`Mount` puts a program on a page, as [Foundation for the web](../javascript.md) explains.
`NewSession` runs it without a screen. A test presses components by their label and reads the
values.

```foundation
var session = ui.NewSession<Order>(newOrder(), false, draw)
discard session.Press("Gift wrap")
```

`Type` changes the text of a field or moves a slider, `PressKey` presses a key, and `Elapse` ends a time that
the program asked for with `Start`.

A drawing after an event runs twice: once so that the program can answer the event, and once to
show the answer. Change only the values of the program in the drawing function, or do other work
inside the `if` of the component that asks for it.

### Components in a window

The package `foundation.ui.window` shows the same program in a native window. It uses SDL 3.4 or
newer and its GPU interface: Vulkan on Linux, Metal on macOS, and Direct3D 12 or Vulkan on Windows.

```text
dependency foundation.ui.window 1.0.0 sdk providers/window
```

```foundation
import foundation.ui
import foundation.ui.window

fn main() i32 {
    match window.Run<Order>("Your order", 720, 640, $newOrder(), draw) {
        Ok(last): { return last.State.many }
        Err(error): {
            print(error.Words)
            return 1
        }
    }
}
```

`Run` returns when somebody closes the window, with the last values of the program. Ctrl+C in the
terminal and a request of the system to end the program close it too. A window that does not fit on
the screen opens as large as the screen allows. It has the light or the dark look of the system and
changes with it. Content that is taller than the window moves with the wheel.

`Picture` writes what a program shows to a PNG file. It opens no window and works on a computer
with no screen, so a test can compare the picture with one that it keeps.

### Text

A window shows Latin letters with the Inter font, and code with DejaVu Sans Mono. The letters of other
scripts and the emoji come from the fonts of the system: through Fontconfig on Linux, Core Text on
macOS and the folder of the fonts on Windows. The variable `FOUNDATION_FONTS` names a folder that is
used before them, so a program can bring its own fonts. On a canvas the browser draws these letters
with the `font-family` of the canvas.

A text with Arabic or Hebrew goes to the left and starts on the right side, also with numbers and Latin
words in it. Lines end where Unicode allows it. Thai, Lao, Khmer and Burmese have no spaces between
words, so a line of them ends at a space, or between two characters when nothing else fits.

`Field` has one line and `TextArea` more of them:

```foundation
if screen.TextArea("Note", "Write here", 4, &order.Note) { save(order) }
```

In both, the keyboard and the pointer put the caret and choose text as in the other programs of the
system: with Shift, by word with Control or Option, to the ends of a line, with two or three clicks, and
with the clipboard. Control+Z takes back a change and Control+Y does it again. Input methods show what
they are going to write under the caret.

`KeyPressed` gets the names of the keys that are held first, in this order: `"Control+Shift+z"`,
`"Alt+Enter"`, `"Shift+ArrowLeft"`. A key that writes a letter gives the letter itself, as `"a"` or
`"?"`. While somebody writes in a field, these letters are not keys of the program.

### Keyboard

Everything can be done without a pointer, with the same keys in a window, on a canvas and in HTML:

| Key | What it does |
| --- | --- |
| Tab, Shift+Tab | goes to the next component, or back. Tabs, a choice, bars, a calendar, a menu and a list are one stop each. |
| Arrows, Home, End | go from one part to another in these. In tabs, a choice and bars they also choose it. |
| Enter, space | use what has the keyboard. |
| Arrows, Page Up, Page Down, Home, End | move a slider. |
| Up, Down, Page Up, Page Down in a number | make it larger or smaller by one step. With Shift, and with the page keys, by ten. |
| Down or Up on the button of a menu | opens it, at its first or last command. |
| Arrows, Page Up, Page Down, Home, End in a list, a long table or a tree | go from row to row. The whole list is one stop. |
| Left and Right in a tree | close and open a line, or go to the one that it is under. |
| Alt+Up, Alt+Down | take what can be dragged to the place before or after. |
| A letter in a menu | goes to the next command that starts with it. |
| Escape | hides a tip, or closes the menu or the dialog on top, and the keyboard goes back to where it was. |

A dialog keeps the keyboard until it closes. A button with the effect `.Hold` acts after somebody has
held Enter or the space bar for one second.

### Screen readers

A window tells its components to the screen reader of the system: through AT-SPI on Linux, UI Automation
on Windows, and the accessibility of AppKit on macOS. On a canvas the browser does it. The package does
this without any call of the program, and a window does no work for it until a screen reader asks.

The name of a component is its label. Give `Field`, `Slider` and the others a label that says what they
are for, because a hint disappears when somebody writes. A `Status` is read aloud when its text changes.

`Session.Read` gives the same list for tests and for your own window. Each `Reading` has what the
component is, its name and value, the words of its tip, its place, and whether it is active, focused or on:

```foundation
const frame = session.Arrange(720.0, 640.0, measure)
for one in session.Read(frame) { print(one.Name) }
```

`PressElement`, `FocusElement`, `SetElement` and `Choose` do what a screen reader asks for.

### Components on a canvas

`window.Page` shows the same program on the canvas of a web page, when it is compiled to
WebAssembly. A program for a page has no `main`. It exports the function `foundation_page`:

```foundation
import foundation.ui
import foundation.ui.window

@target(freestanding)
extern c fn Page() void as foundation_page {
    window.Page<Order>(newOrder(), draw)
}
```

The same source can keep a `main` that is marked `@target(hosted)`, so one project gives a window
and a page. The manifest names the library:

```text
native_library c
native_name order
```

The script `providers/window/web/build.sh` of the SDK builds the page. It needs Clang and wasm-ld 21
or newer:

```sh
sh providers/window/web/build.sh PROJECT FOLDER
```

The folder gets `program.wasm`, `window.mjs`, `shaders.mjs`, `mono.ttf` and an `index.html`, which the
script leaves alone when there is one. `mono.ttf` has the letters of code, and the browser fetches it when
a text first needs them. Its license is in `DEJAVU-LICENSE.txt`. A page of your own calls `show(canvas,
'program.wasm')` from `window.mjs`. The browser needs WebGL 2, and the server has to send the file with
the type `application/wasm`.

A field of the canvas opens the keyboard of a phone, and input methods and the clipboard work in it.
`window.mjs` puts elements for screen readers over the canvas, with the names, the values and the places
of the components. They are made while the program runs, so a search engine finds no text in the page.
For a web page use the components as HTML, with `ui.Mount`. The canvas is for a program that has to look
the same as its window.

### Your own window

`Session.Arrange` gives the list of shapes that a program shows in a window of some size, from the
back to the front: boxes, areas with four sides, and lines of text. It needs a function that gives
the width of a text, and nothing else. A program that draws by itself, as a game does, can put
these shapes on its own screen.

```foundation
const frame = session.Arrange(720.0, 640.0, measure)
for shape in frame.Shapes { paint(shape) }
```

`PointerDown`, `PointerExtend`, `PointerMove`, `PointerUp`, `PointerLeave`, `Scroll`, `Write` and
`KeyDown` tell the session what somebody does. `PointerExtend` is a press with the key Shift, and `KeyUp`
says that a key goes up, which ends a hold. `Drag` is for a finger, which is never over a component
without pressing it. After a new frame, `Follow` finds what is under the pointer and brings the caret in
sight, and says whether the frame has to be made again.

`Caret` gives the place of the caret, for an input method. `Compose` shows its draft, `Selected` gives
the text to copy, `Cursor` what the pointer looks like, and `SetActive` says whether the window has the
keyboard. `Advance` lets time pass, and `Pause` says how long nothing will happen: zero
while something moves, and -1 when the program waits for somebody. A game calls `Refresh` in each picture. It
can keep its frame while `Advance` returns `false` and `Drawings` gives the same number, because then
nothing in it has changed.

### What moves

A window and a canvas move what the style sheet of the HTML components moves, with the same times
and curves: a button rises under the pointer and goes down when it is pressed, the knob of a switch
and the mark of a check go to their place, a message comes in, and the colors of another look come
in slowly. The effects of a button are the same too. When nothing moves, the program does no work.

`Glide` before a container slides its components to their new places when a drawing moves them. A new
one comes in while the others make room. Name them with `Key`, so that the package knows which is which:

```foundation
screen.Glide()
screen.Column()
for name in state.names {
    screen.Key(name)
    discard screen.Item(name, "")
}
screen.End()
```

`Spring` gives a number that goes to its target as if a spring pulled it, a little too far and back, and
`SpringCount` a whole number. The name says which spring it is:

```foundation
screen.Progress("Share", screen.SpringCount("share", state.share))
```

While a spring moves, the program draws itself again for each picture of the screen, so use it for a few
values.

Nothing moves for somebody who has asked the system for less movement, and every change is there at
once. `SetMotion` says the same for your own window and for tests. The system is asked on Windows,
on macOS, in browsers, and on Linux with the setting `enable-animations` of GNOME.

## Windows and frames

`Window` owns the native window, renderer, fonts, terminal state, edit buffers, textures, and input
queues. Dropping it releases those resources. `BeginFrame` returns `Active`, `Idle`, or `Closing`;
an idle result permits the application to avoid work until its own tasks or the platform produce
another event. `Wait` sleeps until native input arrives or a bounded polling interval expires, so
applications with external event sources do not need a busy loop.

All live windows are opened, driven, and dropped on one application UI thread. The SDL provider
routes events between windows on that thread; concurrent window calls are unsupported.

The drawing API uses immediate-mode rows and groups. Widget calls apply to the current row or group
between `BeginRoot` and `EndRoot`. The provider supplies client-side window controls and removes
rounded corners while maximized on platforms that support shaped windows.

`SetContentPadding` selects the horizontal and vertical inset used by later root regions.
`SetContentSpacing` controls the gap between root rows and columns. A shell can set both pairs to
zero and place its own padded groups beside edge-to-edge surfaces. Groups retain their normal
internal spacing.

`BeginCompactGroup` uses four horizontal logical pixels with no vertical inset and keeps
mouse-wheel scrolling without drawing a scrollbar.

`IconButton` draws provider-owned interface symbols. `CompactIconButton` uses titlebar-scale
geometry for dense action strips. `MonogramButton` draws a compact application or account mark
from caller-owned text and color, so rails can identify dynamic entries without adding product
symbols to the provider ABI. `ImageButton` uses a loaded surface as the mark while the provider
retains selection, hover, activation, and tooltip behavior.

`SetVisible` keeps window state alive while removing it from the desktop. `Raise` restores and
focuses it. A window can also own one system tray icon, append actions to its menu, and poll their
stable identifiers during the frame loop. Tray support may return `Unavailable` on platforms or
desktop sessions without a notification area.

`SecretEdit` uses the same bounded input contract as `Edit`. It masks the value and suppresses
clipboard copies. Provider-owned secret buffers are cleared when replaced or released.
`EditHint` keeps the same ownership and commit result while drawing guidance only when the field
is empty. `FormTextField` and `FormSecretField` place a label, input, and trailing gutter on the
shared form grid so settings and account screens do not reproduce alignment ratios.
`FormActionField` adds one adjacent semantic action to that grid and returns the edit and action
state together.

`Slider` edits an unsigned value between distinct inclusive bounds. The step must be positive and
the SDL provider accepts values through `2147483647`. Its result reports both the current value and
whether the user changed it during the frame.

## Surfaces

A surface carries RGBA8 pixels from a browser, remote desktop, game renderer, or another producer.
Each window can create up to 16 surfaces. Their textures, bounds, draw order, input queues, and
focus state remain independent.

```foundation
const surface = window.CreateSurface() else { return 1 }
window.UpdateSurface(surface, width, height, pixels) else { return 1 }
window.SetSurfaceInputMode(surface, .Embedded) else { return 1 }
window.DrawSurface(surface) else { return 1 }
```

`UpdateSurface` consumes the pixel buffer. `DrawSurface` preserves the source aspect ratio inside
the active cell. `DestroySurface` releases the provider resource; using its identifier afterward
returns `Invalid`.

`SurfaceSize` reports the logical cell assigned by the latest `DrawSurface` call. A browser or game
renderer can resize its viewport to that cell before producing the next frame.

`PollSurfaceInput` reports coordinates in the inclusive 0 through 32767 range, modifier state, and
committed UTF-8 text. Buttons and keys use the same Linux input-event wire representation as
`std.desktop`, so remote input can cross platform boundaries without rewriting the protocol.
The default `Captured` mode owns pointer and keyboard input until F8 or an explicit release. It is
suited to a remote desktop. `Embedded` mode retains keyboard focus after a click while clicks and
pointer motion outside the surface return to surrounding widgets. A `MouseLeave` event clears
provider hover state, and repeated key-down events remain visible to the consumer. Embedded mode is
suited to browsers, games, and other views hosted inside an application shell. A release emits
transitions for held keys and buttons. If the bounded input queue fills, the next poll returns
`Failed` after releasing focus and every held input.

## Terminal

The terminal widget accepts an owned byte stream, interprets UTF-8 and the supported ANSI terminal
sequences, and returns input plus its current row and column count. Input is collected by the
provider clipboard and text-input integration. The application remains responsible for the PTY or
remote transport and for forwarding resize events.

## Context menus

`BeginContextMenu` attaches a provider-owned menu to the preceding ordinary widget. Its item
count controls the popup height. A successful begin must be paired with `EndContextMenu` in the
same frame. `ContextMenuItem` accepts an enabled state and reports activation.

`BeginPopover` opens a non-blocking panel below the preceding ordinary widget. Clicking the
anchor again or clicking outside the panel closes it. A successful begin must be paired with
`EndPopover` in the same frame. The application controls whether it requests the popover on later
frames. `BeginNamedPopover` gives the panel a stable application identity so an open panel cannot
move to another anchor when the surrounding view changes.
`ClosePopover` closes the active panel after a selection or completed action.

## Selection controls

`Switch` draws a boolean control without inventing text labels or mutating application state.
`ToggleItem` combines a title, supporting text, and switch into one compact selectable settings
row. The full row activates the control, while the application retains ownership of its value.
`CheckItem` represents independent membership or inclusion. `RadioItem` represents one exclusive
option in a group. Both keep the full row clickable and expose selected and enabled states.
`ActionItem` uses the same row treatment for a trailing secondary, primary, or destructive action.
`ChoiceItem` presents a current value on the same compact row and acts as an anchor for a picker or
popover. `BeginChoicePopover` combines that row with a named anchored panel, keeps its open state in
the provider, and removes application-owned toggle state. `SectionHeading` applies the shared
heading, supporting-text, and spacing treatment used by settings pages.
`EmptyState` centers an interface symbol, title, and supporting text in the active cell for views
without content.
`Notice` presents short status or error feedback without turning it into another action.
`Segment` draws one item in a connected selection group. Adjacent segments declare `First`,
`Middle`, and `Last` positions; a standalone item uses `Single`. `Segmented` builds an equal-width
group from a borrowed string sequence and returns the selected index. These controls accept an
enabled state and report activation to the application.

`BeginPicker` opens a compact native choice list in the active cell. Each `PickerItem` reports
selection and accepts selected and enabled states. A successful begin must be paired with
`EndPicker` in the same frame. `BeginNamedPicker` preserves the same identity when other controls
are inserted, removed, or reordered and prevents an open choice list from transferring to another
view.

`NavigationItem` draws a compact destination for a sidebar or section list. `SidebarItem` adds a
semantic icon to the same destination pattern. `ListItem` draws a selectable title and supporting
detail without assigning file semantics. These controls expose selected and enabled states.
`ActionButton` separates visual role from enabled state through `Secondary`, `Primary`, and
`Destructive` styles. `Progress` draws a read-only bounded indicator. `BeginToolbarPopover`
combines a compact icon action and stable named popover for titlebar tools.

## File selection

`RequestOpenFileDialog` starts one asynchronous native file picker for a window.
`PollOpenFileDialog` reports `Pending` until the picker returns `Cancelled` or an owned
`Selected(path)` result. The terminal result is consumed by that poll, and the next poll returns
`Idle`. Closing the window discards the pending result without leaving callback storage dangling.
`RequestOpenFolderDialog` and `PollOpenFolderDialog` provide the same lifecycle for a native folder
selection. A window owns at most one active file or folder dialog.

## Provider boundary

The C header `foundation/ui.h` defines UI ABI 1.15. The provider reports the major in the upper 32
bits and the minor in the lower 32 bits. Clients accept the required major and a minor at least as
new as the contract they use. Existing functions and layouts remain stable under the Foundation
compatibility contract; compatible releases may append functions or provider capabilities. The
current provider is built only when `FOUNDATION_BUILD_SDL_PROVIDER=ON` or when an application
imports `foundation.ui.sdl`.
