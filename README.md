# Foundation website

The `website` branch contains the Astro source for [lang.foundation](https://lang.foundation/).
Use Node.js 24 to build or preview the site.

```sh
npm ci
npm run build
npm run check
npm run preview
```

GitHub Pages serves the static output in `dist/`. Pages use directory URLs. The previous HTML URLs redirect to their canonical pages.
The benchmark report and the book are imported as generated HTML.

Release links, metadata and the news feed share `src/site.mjs`. After adding a page or
changing its social preview, build once and run `python3 scripts/covers.py` with
Playwright and Chromium installed. Then rebuild to include the new images.

The Examples page runs the checked-in WebAssembly module directly in the browser.
To regenerate it and the ownership diagnostic, install Foundation SDK 1.4.0 or
a compatible SDK and Clang/LLD with the WebAssembly target. Then run

```sh
FOUNDATIONC=/path/to/foundationc CLANG=/path/to/clang sh scripts/build-examples.sh
npm run build
npm run check
```

The source panels on Examples use the same files as their downloads. The website
workflow runs those programs with the pinned SDK, including the HTTP example on
loopback port 8080. After building the site, run them locally with:

```sh
FOUNDATION_SDK_ROOT=/path/to/sdk python3 scripts/verify-sdk-examples.py
```

The Foundation Tour lives at `/tour/`. Lessons are grouped in `src/tour/lessons.mjs`.
Browser lessons use the Port Night compiler assets. Their editable function
returns text, and the download adds an SDK entry point. Hosted lessons use the
same source for the editor and download, and show the SDK command to run it.

Port Night builds programs in browser workers. The website workflow builds and
ships its Foundation compiler, Clang and LLD, and the reference language runtimes
under `public/port-runtime/`. For a local build with the event, install Go, Rust
with the `wasm32-unknown-unknown` target, Emscripten 4.0.21, and the Foundation SDK
version in `src/site.mjs`. Fetch the matching SDK tag and run

```sh
sh scripts/build-port.sh /path/to/build-directory
FOUNDATION_SDK_ROOT=/path/to/sdk sh scripts/build-port-compiler.sh /path/to/build-directory
npm run build
npm run preview
```
