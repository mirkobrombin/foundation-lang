# Build for JavaScript with Foundation

Start with Foundation SDK 1.5.1 and Node.js 20.19 or later on the 20.x line, or Node.js 22.12 or later. A project can require a newer Node version through its own Vite or Astro dependencies. The SDK supplies the compiler and browser runtime. The npm packages supply the project generator and Vite plugin.

- [@foundation-lang/create-app](https://www.npmjs.com/package/@foundation-lang/create-app) generates a Vite project from either template.
- [@foundation-lang/vite](https://www.npmjs.com/package/@foundation-lang/vite) lets Vite import `.fn` files and bundle the compiled modules.
- [Download the Foundation SDK](/#download) for your operating system and CPU.

## Configure the SDK

Extract the SDK, then set `FOUNDATION_SDK_ROOT` to the extracted directory. The directory contains `bin`, `std`, and `runtime`. Add its `bin` directory to your path.

Use a POSIX shell on Linux or macOS.

```sh
export FOUNDATION_SDK_ROOT="$HOME/tools/foundation"
export PATH="$FOUNDATION_SDK_ROOT/bin:$PATH"
foundationc --version
```

Use PowerShell on Windows.

```powershell
$env:FOUNDATION_SDK_ROOT = "$HOME\tools\foundation"
$env:Path = "$env:FOUNDATION_SDK_ROOT\bin;$env:Path"
foundationc --version
```

You can set `FOUNDATIONC` to the path to a particular compiler executable. The plugin also accepts `compiler` and `sdkRoot` in `foundation({ compiler, sdkRoot })`.

## Start a Vite project

Pick your package manager in the [copyable command tabs](/javascript/#get-started). Here is the npm setup.

```sh
npm create @foundation-lang/app@latest my-app
cd my-app
npm install
npm run dev
```

The interactive generator offers **Foundation** and **Foundation + TypeScript**. To select the TypeScript template in a script, run `npm create @foundation-lang/app@latest my-app -- --template foundation-ts`. Use `--template foundation` for the Foundation template.

Open the address printed by Vite. Edit `src/main.fn` and save. Vite compiles the changed module, updates it in the browser, and calls the entry again. The starter's `index.html` loads it as a module.

```html
<script type="module" src="/src/main.fn?foundation-entry"></script>
```

The entry wrapper calls `Main` or `main`. For a page script that imports individual functions, use a plain `.fn` import.

If Yarn reports that a version is quarantined, it is still within the configured [minimum package age](https://yarnpkg.com/features/security). Retry once it reaches that age. The SDK also ships a local initializer at `share/foundation/vite/create.mjs`.

## Add Foundation to a Vite app

Install the plugin in the app you already have.

```sh
npm install -D @foundation-lang/vite
```

Add the plugin next to your existing plugins in `vite.config.mjs`.

```js
import { defineConfig } from 'vite';
import { foundation } from '@foundation-lang/vite';

export default defineConfig({
    plugins: [foundation()],
});
```

Create `src/receipt.fn`.

```foundation
import std.format

fn Receipt(cents i32) String {
    "Total in cents " + format.I32(cents)
}
```

Call it from `src/main.ts` or `src/main.js`.

```js
import { Receipt } from './receipt.fn';

console.log(Receipt(2590));
```

The same Vite plugin can be used alongside React, Vue, Svelte, or Solid. Import pure Foundation functions in your framework code. Keep browser operations inside the component's client lifecycle.

## Add Foundation to Astro

Use `vite.plugins` in `astro.config.mjs`.

```js
import { defineConfig } from 'astro/config';
import { foundation } from '@foundation-lang/vite';

export default defineConfig({
    vite: { plugins: [foundation()] },
});
```

Import a pure Foundation function in Astro frontmatter to use it while generating HTML. This example belongs in `src/pages/index.astro`.

```astro
---
import { Receipt } from '../receipt.fn';
---
<p>{Receipt(2590)}</p>
```

To bind events or update the DOM, import the Foundation function from an Astro `<script>` block. Use browser operations after the HTML they target is present. The Foundation site uses this approach for its own interactive examples.

## Use the browser SDK

`foundation.browser` is a Foundation SDK module backed by the browser runtime. The Vite plugin supplies the runtime when the module is imported.

```foundation
import foundation.browser

fn greet(name String) void {
    browser.SetText("#greeting", 0, "Hello, " + name)
}

fn Main() void {
    browser.OnSubmit("#greet-form", "name", greet)
}
```

```html
<form id="greet-form">
  <label>Name <input name="name" required></label>
  <button>Greet</button>
</form>
<p id="greeting"></p>
```

Load the Foundation file using `?foundation-entry` or import `Main` and call it in a client script. `SetText` sets text content. The zero selects the first element matching the selector. The SDK also has helpers for input and click events, attributes, clipboard actions, timers, and cloning HTML templates. Use a JavaScript or TypeScript import when you need a browser API that the SDK does not wrap.

## Call JavaScript or TypeScript from Foundation

Use `@javascript.Import` to give a named ECMAScript export a Foundation signature. Add it to `src/receipt.fn`.

```foundation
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

Provide the export in `src/money.ts`.

```ts
const dollars = new Intl.NumberFormat('en-US', { style: 'currency', currency: 'USD' });

export function formatTotal(cents: number): string {
    return dollars.format(cents / 100);
}
```

Vite resolves both relative imports and npm package names. Keep a native implementation in the annotated function if the same source also needs to run on a native backend.

## Publish a Foundation library to npm

[Foundation for Vite 0.2.0](https://www.npmjs.com/package/@foundation-lang/vite/v/0.2.0) includes `foundation-pack`. It prepares one npm package with the Foundation sources, compiled JavaScript, a source map, and TypeScript declarations. The project keeps its original files.

Put a `package.json` and a `foundation.package` next to each other. Use the same version in both. The npm name and the Foundation package name can differ.

```json
{
    "name": "@shop/receipt",
    "version": "0.1.0"
}
```

```text
format foundation.package/v1
name shop.receipt
version 0.1.0
language 1
source src
```

Add `src/receipt.fn`.

```foundation
package shop.receipt

struct Quote {
    Cents i32
}

fn Receipt(cents i32) Quote {
    Quote { Cents = cents }
}
```

Install the Vite tooling and prepare the package in a new directory. Inspect its contents before publishing.

```sh
npm install -D @foundation-lang/vite
npx foundation-pack . ./npm-package
npm pack ./npm-package
npm publish ./npm-package --access public
```

For extra assets or JavaScript adapters, list the literal files or directories under `files` in the author's `package.json`.

## Import an npm package from Foundation

Install the library in your Vite or Astro app.

```sh
npm install @shop/receipt
```

With the Foundation Vite plugin configured, use the library's Foundation name. The compiler checks the original types and methods with the rest of the app.

```foundation
package app

import shop.receipt

fn Total() i32 {
    const quote receipt.Quote = receipt.Receipt(4200)
    quote.Cents
}
```

In JavaScript, TypeScript, or the frontmatter of an Astro component, use the npm name.

```ts
import { Receipt } from '@shop/receipt';

const quote = Receipt(4200);
```

For a library that depends on another Foundation library distributed on npm, declare the npm dependency in `package.json` and add a Foundation dependency to `foundation.package`.

```text
dependency shop.measure 1.0.0 registry npm
```

Vite uses the packages your npm package manager installed. One Foundation build uses one installed version of each Foundation package. If the graph contains incompatible copies, align the versions in the app. For libraries written in JavaScript or TypeScript, use [`@javascript.Import`](#call-javascript-or-typescript-from-foundation).

## Type-check Foundation imports

Vite transforms the files for execution. For TypeScript editor support and `tsc --noEmit`, generate a declaration alongside each `.fn` file imported by TypeScript.

```sh
foundationc emit-js src/receipt.fn -o receipt.mjs \
  --source-map --declarations src/receipt.d.fn.ts
```

Add these options to your existing `tsconfig.json`.

```json
{
    "compilerOptions": {
        "module": "ESNext",
        "moduleResolution": "Bundler",
        "allowArbitraryExtensions": true,
        "strict": true
    }
}
```

With a direct import of `./receipt.fn`, TypeScript reads `receipt.d.fn.ts`. If you import the emitted `receipt.mjs` directly, generate `receipt.d.mts` beside it. Regenerate declarations when you change an exported function's signature.

| Foundation | JavaScript and TypeScript |
| --- | --- |
| `String`, `bool` | `string`, `boolean` |
| `i32`, `u32`, `f32`, `f64` | `number` |
| `i64`, `u64` | `bigint` |
| Struct, array | Object with Foundation field names, JavaScript array |
| Enum with payload | Object with `tag` and optional `value` |
| Export that can suspend | `Promise` |

For example, `Result<i32, String>` exports a union of `{ tag: "Ok"; value: number }` and `{ tag: "Err"; value: string }`. The bridge validates inputs and copies aggregates across the boundary. Foundation checks ownership and runs deterministic cleanup in its compiled modules. JavaScript still manages host objects and its own heap.

## Link multiple Foundation files

For a module that needs companion Foundation files, register its entry and the companion paths in the plugin. Use the same Foundation package declaration in both files.

```js
foundation({
    linked: {
        './src/receipt.fn': {
            package: 'shop.receipt',
            sources: ['./src/money.fn'],
        },
    },
})
```

The paths are relative to the Vite root. Give each source a unique filename. Vite watches the companion files, so an edit invalidates the linked entry too.

## Debug in browser DevTools

Run the development server and open the **Sources** panel. Make sure JavaScript source maps are enabled in DevTools. Find or search for the `.fn` filename, set a breakpoint, then trigger the event that calls that function. The browser runs JavaScript and uses the source map to show the original Foundation file and line.

For production, set `build.sourcemap: true` in Vite if you want to ship the maps. Maps can include your Foundation source. You can also keep them with your build artifacts for debugging without deploying them to the public site.

## Run a development REPL

Enable `foundation({ repl: true })` in a local Vite configuration. The plugin exposes a compiler endpoint at `POST /__foundation/repl` on the dev server. Send the Foundation source as the request body. The response carries the generated module in the `code` JSON field. Requests must come from the same localhost origin. The site uses it to run expressions in its development REPL. `emit-js --repl` supports expression sessions outside Vite as well. The production build has no compiler endpoint.

## Build and deploy

Run your project's production command, such as `npm run build`. Vite writes a deployable app to `dist`. Astro writes the output for the mode and adapter you configured. Install the SDK on your CI runner before building the site. A static deployment only needs the generated files.

To use the compiler without Vite, emit a module and import it in a JavaScript runtime.

```sh
foundationc emit-js src/receipt.fn -o receipt.mjs \
  --source-map --declarations receipt.d.mts
```

Use a pure Foundation file for standalone Node usage. If the file imports TypeScript or browser helpers, use a bundler that resolves those imports and the browser runtime.

## State across requests and workers

Use `@tasklocal` for a request counter that follows a Foundation task across waits. Each
`spawn` starts with fresh state. Calling an ordinary exported function twice from JavaScript
uses the same root task. For a separate context per request, export a `task` and await it
once per request.

Use `@threadlocal` for a cache shared by tasks in one module instance. A web worker loads
its own instance. In programs that use local state, call `await main()` to let the SDK finish
cleanup before the host continues.

Try the [counter example](/docs/stdlib/concurrent/#thread-local-and-task-local-counters)
and read the [lifetime rules](/docs/language/#thread-local-and-task-local-variables).

## Choose a native target when you need native APIs

The JavaScript backend supports Foundation's typed functions, ownership checks, state machines, contract dispatch, workflow steps, and asynchronous tasks and channels on the host event loop. Native C imports, raw memory operations, and native parallel worker pools require a native target. Read the [JavaScript backend reference](/docs/javascript/) for compiler flags and supported interoperability rules.
