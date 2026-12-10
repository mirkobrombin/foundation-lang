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
