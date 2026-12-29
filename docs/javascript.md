# Foundation for JavaScript

`foundationc emit-js` emits an ECMAScript module. You can import the module in
JavaScript or TypeScript. For a Vite app, use the SDK plugin to compile `.fn`
files as they are loaded. Vite resolves imports and bundles the result.

## Start a Vite project

Use a Foundation SDK that includes the JavaScript target and Node.js 20.19 or
22.12 and later. Put `foundationc` on your `PATH` and set
`FOUNDATION_SDK_ROOT` to the SDK directory.

```sh
node "$FOUNDATION_SDK_ROOT/share/foundation/vite/create.mjs" my-app
cd my-app
npm install
npm run dev
```

Open `src/main.fn`. Vite calls `Main` on page load. When you save, Vite loads
the updated module and calls `Main` again. The browser's debugger can set
breakpoints in Foundation source using the generated source map.

Use `npm run build` to bundle production files in `dist`.

## Add Foundation to existing Vite or Astro projects

Install the plugin from the SDK and add it to your project configuration.

```sh
npm install -D "$FOUNDATION_SDK_ROOT/share/foundation/vite"
```

```js
import { defineConfig } from 'vite';
import { foundation } from '@foundation-lang/vite';

export default defineConfig({ plugins: [foundation()] });
```

With Astro, add `foundation()` under `vite.plugins` in `astro.config.mjs`.
DOM operations belong in client scripts. Keep the `.astro` components for
markup and import Foundation modules in their `<script>` blocks.

## Use the DOM from Foundation

Import `foundation.browser` to call the SDK's browser bindings. The JavaScript
backend uses the SDK's DOM adapter. A Foundation callback can handle a form
submission and update the page.

```foundation
package app

import foundation.browser

fn greet(name String) void {
    browser.SetText("#greeting", 0, "Hello, " + name)
}

fn Main() void {
    browser.OnSubmit("#greet-form", "name", greet)
}
```

The example expects a form with id `greet-form`, an input named `name`, and an
element with id `greeting`.

## Put components on a page

`foundation.ui` draws components as HTML elements, with their values in CSS variables. `Mount` puts
a program in the element that a selector finds. The program draws itself again after every click,
key and change, and only what is different reaches the page.

```foundation
package counter

import foundation.ui
import std.format

struct Counter {
    many i32
}

fn draw(&counter Counter, &screen ui.Screen) void {
    screen.Text("Pressed " + format.I32(counter.many) + " times")
    if screen.Button("Press") { counter.many += 1 }
}

fn Main() void {
    ui.Mount<Counter>("#counter", Counter { many = 0 }, draw)
}
```

The plugin adds the style sheet of the package, `runtime/js/ui.css`, to the modules that call
`Mount`. The colors follow the light or dark setting of the system. To use other colors, change
the `--look-accent`, `--look-surface` and other `--look` variables in your CSS, or set
`screen.Look` in the program. `screen.Key` gives the next component a `data-key` attribute that
your CSS can select.

`NewSession` runs the same program without a page. Its `Html` method returns the HTML of the
components, so an Astro page can contain them before its scripts run. See
[foundation.ui](framework/ui.md#components) for the list of components.

## Call JavaScript or TypeScript

Declare a typed Foundation function and bind it to a named ESM export. Vite
can resolve relative modules and npm packages.

```foundation
package invoice

import foundation.javascript

@javascript.Import(module = "./money.ts", name = "formatTotal")
fn formatTotal(cents i32) String {
    discard cents
    panic("formatTotal requires JavaScript")
}

fn Receipt(cents i32) String {
    "Total " + formatTotal(cents)
}
```

```ts
const dollars = new Intl.NumberFormat('en-US', { style: 'currency', currency: 'USD' });

export function formatTotal(cents: number): string {
  return dollars.format(cents / 100);
}
```

The JavaScript backend binds the declaration to the named export. The function
body remains available to native targets.

## Call Foundation from JavaScript or TypeScript

Foundation exports public functions as named ECMAScript module exports.

```ts
import { Receipt } from './invoice.fn';

console.log(Receipt(2590));
```

To type-check a direct `.fn` import, generate a declaration alongside the source
and enable TypeScript's `allowArbitraryExtensions`.

```sh
foundationc emit-js invoice.fn -o invoice.mjs --source-map --declarations invoice.d.fn.ts
```

Strings and booleans use JavaScript primitives. Small integers and
floating-point values use `number`. Wide integers use `bigint`. Structs
cross the module boundary as objects with Foundation field names, arrays as
JavaScript arrays, and enum values as objects with a `tag` and an optional
`value`. For example, `Result<i32, String>` maps to
`{ tag: "Ok"; value: number } | { tag: "Err"; value: string }`.

A list crosses as a JavaScript array: a `[T]` parameter, and a `std.array`
array as a parameter or a result.

```foundation
fn Sorted(values [i32]) array.Array<i32> {
    var result = array.New<i32>()
    for value in values { result.Push(value) }
    result.Sort()
    result
}
```

```ts
Sorted([5, -3, 9]); // [-3, 5, 9]
```

The bridge checks values received from JavaScript and copies aggregate data
across the boundary. Foundation manages ownership and deterministic cleanup
inside the compiled module. The JavaScript engine manages its own heap and host
objects. Edit borrows and task or channel handles stay inside the module.

Contract dispatch, workflow steps, and task and channel operations use the
same Foundation intermediate representation as the native backends. A
Foundation export that can suspend returns a JavaScript `Promise`. Tasks
and channels use the host event loop. Native C imports and native parallel
worker pools require a native target.

## Use the standard library

`std.array`, `std.map`, `std.text`, `std.format` and `std.parse` work in the
emitted module. Numbers are written and read with the same rules as in a native
program, so `format.F64`, `format.Fixed` and `parse.F64` give the same text and
the same value. The functions of `std.math` that come from the C library use
the ones of the JavaScript engine, whose last digit can differ.

Your own `unsafe` code can use pointers to values, `moveInto` and `moveFrom`.
`sizeOf`, `pointerCast`, `copyMemory` and `setMemory` count bytes, which a
JavaScript value does not have, so the compiler reports `FDN4150` for them.

## Thread-local and task-local state

Each compiled module instance keeps its own thread-local values. Workers load separate
instances. A spawned task starts with an empty task-local table and keeps it across waits.
Outside a spawned task, calls share the module's root task. A module without a `main`
keeps root and thread state for the lifetime of that instance.

When a program uses local storage, its exported `main` returns a promise. Use `await main()`
to wait for the result and for cleanup, including when the program throws. Task-local
destructors run before the waiter resumes. Root task values drop before thread values.
Call the entry point once. The tables are closed after cleanup.

`With` and `Edit` invoke a function value. In a module with tasks, an export that calls
either visitor can return a promise. The generated TypeScript declarations show which
exports to await.
