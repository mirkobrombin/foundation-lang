# Foundation for Vite

Import `.fn` modules in Vite and Astro. Vite compiles Foundation modules
during development and bundles the resulting JavaScript for production.

Install a [Foundation SDK](https://lang.foundation/#download) that provides
`foundationc emit-js`. Put `foundationc` on your `PATH` and set
`FOUNDATION_SDK_ROOT` to the SDK directory.

```sh
npm install -D @foundation-lang/vite
```

```js
import { defineConfig } from 'vite';
import { foundation } from '@foundation-lang/vite';

export default defineConfig({ plugins: [foundation()] });
```

In Astro, add `foundation()` under `vite.plugins`. See
[Foundation for JavaScript](https://lang.foundation/javascript/) for an
example of a TypeScript module and a Foundation module calling each other.

## Publish a Foundation library to npm

Create a `foundation.package` and an npm `package.json` in the same project.
Use the same version in both. The Foundation name can differ from the npm
name. For example, `shop.receipt` can be published as `@shop/receipt`.

Use the `foundation-pack` command installed by this plugin. It writes the
npm package to a new directory and leaves the source project untouched.

```sh
npx foundation-pack . ./npm-package
npm pack ./npm-package
npm publish ./npm-package --access public
```

The generated package includes the original Foundation manifest and sources,
JavaScript, a source map, and TypeScript declarations. To include extra
assets or JavaScript adapters, list their literal files or directories in
`package.json` under `files`. Relative JavaScript imports in the compiled entry
resolve from the npm package root.

### Import the package

Install the package with npm, pnpm, or another Vite-compatible package
manager.

```sh
npm install @shop/receipt
```

In JavaScript, TypeScript, or the frontmatter of an Astro component, import
from the npm name.

```ts
import { Receipt } from '@shop/receipt';
```

In a Vite-managed Foundation file, import the Foundation package name.
Declare the app's package at the top of the file.

```foundation
package app

import shop.receipt

fn Total() i32 { receipt.Receipt(4200).Cents }
```

The Foundation source is type-checked with the app, so the original struct
types and methods are available. The plugin uses the packages already
installed by your npm package manager.

If a library depends on another Foundation library distributed on npm,
declare the npm dependency in `package.json` and the Foundation dependency
in `foundation.package`:

```text
dependency shop.measure 1.0.0 registry npm
```

One Foundation build uses one installed version of each Foundation package.
If npm installs incompatible copies, align the versions in the consuming
app. SDK dependencies continue to work through the existing SDK directives.
