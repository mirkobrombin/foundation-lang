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
