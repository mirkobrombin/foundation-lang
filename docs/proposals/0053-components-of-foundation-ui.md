# 0053: Components of Foundation UI

Status: accepted

## User problem

`foundation.ui` draws native windows through a provider and has no output for web pages. A web
program changes the page by hand with selectors. An app cannot change the look of one component or
start from an existing one to make its own.

## Design

A program is a struct with its values and a function `fn(&State, &ui.Screen) void` that draws them.
The function runs again after every event. A component is a call, and one that can be used returns
`true` in the drawing after somebody used it.

`Screen` keeps the tree of the drawing before. A component goes on from the one with the same
parent, kind and key. The difference between the two trees is a short list of changes, and only
those reach the page.

An event draws twice. In the first drawing the component returns `true` and the program changes its
values. The second drawing shows them.

`Look` holds the values that components share. Tokens such as `ButtonTokens` replace them for one
component. `Component` is a contract with one method, so an app can wrap a component with
`delegate` and use it with `Screen.Add`.

`Mount` draws a program as HTML elements. Values become CSS variables, and one that comes from the
look stays a reference to it, so the CSS of the page can change it. `Session` runs a program without
a screen, for tests and for HTML that is made ahead of time.

`Session.Arrange` puts the components in a window of some size with the measures of the style sheet
and returns the shapes to draw. The provider `foundation.ui.window` draws that list with the GPU
interface of SDL 3. Boxes, areas with four sides and letters go through one pair of shaders, so a
window needs one draw call. The provider does not use Nuklear.

On WebAssembly the same provider has `window.Page`. The program keeps its session in a callback that
the page calls for every event, and the page draws the list of shapes with WebGL 2. The program
imports only the functions of [0054](0054-text-of-every-script.md) from the page. For this, `std.array`,
`std.memory`, `std.format`, `std.parse` and `foundation.ui` are available for the freestanding target, and `cCallback` works there.

Every public function of `foundation.browser` is now a function with the same name in
`runtime/js/browser.mjs`. The compiler no longer has a list of their names.

## Compatibility

The functions of `Window` stay as they are. The new types are `Screen`, `Look`, `Fill`, `Effect`,
`Paint`, `Component`, `Session`, `Frame`, `Shape`, `TextStyle` and one struct for each component with
tokens. The provider `foundation.ui.sdl` does not change.

## Diagnostics

`Mount` outside a browser stops with the message of the browser function that is missing. A drawing
that leaves a container open, or closes one that it did not open, stops with a message.

## Tests

`tests/cases/accept/ui-session.fn` uses every component without a window.
`tests/cases/accept/ui-frame.fn` checks places, shapes, pointer, keyboard, time and scrolling.
`providers.window.picture` compares a picture of a window with one that the repository keeps.
`providers.window.page` uses the WebAssembly program, checks its shapes, and checks that 2000 clicks
take no more memory.
`tests/javascript/ui.test.mjs` presses 300 buttons on a page that adds, hides and moves components,
and compares the page with a new drawing after each one.

## Alternatives

- Callbacks for every component need shared state, which ownership does not allow without a copy.
- A canvas on every web page hides the text from search engines and screen readers. It remains the
  way for programs compiled to WebAssembly.
